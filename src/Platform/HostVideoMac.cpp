#include "HostVideo.hpp"

#include "Log.hpp"
#include "VideoBitstream.hpp"

#include <CoreMedia/CoreMedia.h>
#include <CoreVideo/CoreVideo.h>
#include <VideoToolbox/VideoToolbox.h>

#include <cstring>
#include <deque>
#include <mutex>

struct HostVideo::Decoder
{
    HostVideo::Codec codec;
    std::vector<Types::U8> vps;
    std::vector<Types::U8> sps;
    std::vector<Types::U8> pps;
    VideoBitstream::Vp9Header vp9;
    bool vp9Valid;
    bool parametersChanged;
    CMVideoFormatDescriptionRef format;
    VTDecompressionSessionRef session;
    std::mutex mutex;
    std::deque<HostVideo::Frame> frames;
    Types::U32 errors;
};

static void OutputCallback(void* context, void*, OSStatus status, VTDecodeInfoFlags, CVImageBufferRef image, CMTime presentation, CMTime)
{
    HostVideo::Decoder& decoder = *static_cast<HostVideo::Decoder*>(context);

    if (status != noErr || !image)
    {
        if (decoder.errors++ < 8) LOG_WARN(Log::Category::Device, "hostvideo: frame decode failed with status %d", static_cast<int>(status));
        return;
    }

    HostVideo::Frame frame;

    CVPixelBufferLockBaseAddress(image, kCVPixelBufferLock_ReadOnly);

    frame.width = static_cast<Types::U32>(CVPixelBufferGetWidth(image));
    frame.height = static_cast<Types::U32>(CVPixelBufferGetHeight(image));
    frame.timestamp = static_cast<Types::U64>(presentation.value);
    frame.lumaStride = static_cast<Types::U32>(CVPixelBufferGetBytesPerRowOfPlane(image, 0));
    frame.chromaStride = static_cast<Types::U32>(CVPixelBufferGetBytesPerRowOfPlane(image, 1));

    const auto* luma = static_cast<const Types::U8*>(CVPixelBufferGetBaseAddressOfPlane(image, 0));
    const auto* chroma = static_cast<const Types::U8*>(CVPixelBufferGetBaseAddressOfPlane(image, 1));
    const size_t lumaBytes = static_cast<size_t>(frame.lumaStride) * CVPixelBufferGetHeightOfPlane(image, 0);
    const size_t chromaBytes = static_cast<size_t>(frame.chromaStride) * CVPixelBufferGetHeightOfPlane(image, 1);

    frame.luma.assign(luma, luma + lumaBytes);
    frame.chroma.assign(chroma, chroma + chromaBytes);

    CVPixelBufferUnlockBaseAddress(image, kCVPixelBufferLock_ReadOnly);

    std::lock_guard<std::mutex> lock(decoder.mutex);
    decoder.frames.push_back(std::move(frame));
}

static void Invalidate(HostVideo::Decoder& decoder)
{
    if (decoder.session)
    {
        VTDecompressionSessionWaitForAsynchronousFrames(decoder.session);
        VTDecompressionSessionInvalidate(decoder.session);
        CFRelease(decoder.session);
        decoder.session = nullptr;
    }

    if (decoder.format)
    {
        CFRelease(decoder.format);
        decoder.format = nullptr;
    }
}

static Types::U8 Vp9Matrix(Types::U32 colorSpace)
{
    static constexpr Types::U8 MATRICES[8] = { 2u, 6u, 1u, 6u, 7u, 9u, 2u, 0u };

    return MATRICES[colorSpace & 7u];
}

static OSStatus CreateVp9Format(HostVideo::Decoder& decoder)
{
    const VideoBitstream::Vp9Header& header = decoder.vp9;
    const Types::U8 chroma = header.subsamplingX == 0 ? 3u : header.subsamplingY == 0 ? 2u : 1u;
    const Types::U8 record[HostVideo::VP9_CONFIG_RECORD_BYTES] = {
        1u, 0u, 0u, 0u, static_cast<Types::U8>(header.profile), static_cast<Types::U8>(VideoBitstream::Vp9Level(header.width, header.height)),
        static_cast<Types::U8>((header.bitDepth << 4) | (chroma << 1) | (header.fullRange ? 1u : 0u)), 2u, 2u, Vp9Matrix(header.colorSpace), 0u, 0u
    };
    CFDataRef data = CFDataCreate(kCFAllocatorDefault, record, sizeof(record));
    const void* atomKeys[1] = { CFSTR("vpcC") };
    const void* atomValues[1] = { data };
    CFDictionaryRef atoms = CFDictionaryCreate(kCFAllocatorDefault, atomKeys, atomValues, 1, &kCFTypeDictionaryKeyCallBacks,
                                               &kCFTypeDictionaryValueCallBacks);
    const void* keys[2] = { kCMFormatDescriptionExtension_SampleDescriptionExtensionAtoms, kCMFormatDescriptionExtension_FullRangeVideo };
    const void* values[2] = { atoms, header.fullRange ? kCFBooleanTrue : kCFBooleanFalse };
    CFDictionaryRef extensions = CFDictionaryCreate(kCFAllocatorDefault, keys, values, 2, &kCFTypeDictionaryKeyCallBacks,
                                                    &kCFTypeDictionaryValueCallBacks);
    const OSStatus status = CMVideoFormatDescriptionCreate(kCFAllocatorDefault, kCMVideoCodecType_VP9, static_cast<int32_t>(header.width),
                                                           static_cast<int32_t>(header.height), extensions, &decoder.format);

    CFRelease(extensions);
    CFRelease(atoms);
    CFRelease(data);

    return status;
}

static bool Prepare(HostVideo::Decoder& decoder)
{
    if (decoder.session && !decoder.parametersChanged) return true;
    if (decoder.codec == HostVideo::Codec::Vp9 && !decoder.vp9Valid) return false;
    if (decoder.codec != HostVideo::Codec::Vp9 && (decoder.sps.empty() || decoder.pps.empty())) return false;
    if (decoder.codec == HostVideo::Codec::Hevc && decoder.vps.empty()) return false;

    Invalidate(decoder);
    decoder.parametersChanged = false;

    OSStatus status = noErr;

    if (decoder.codec == HostVideo::Codec::Vp9)
    {
        status = CreateVp9Format(decoder);
    }
    else if (decoder.codec == HostVideo::Codec::Avc)
    {
        const uint8_t* sets[2] = { decoder.sps.data(), decoder.pps.data() };
        const size_t sizes[2] = { decoder.sps.size(), decoder.pps.size() };

        status = CMVideoFormatDescriptionCreateFromH264ParameterSets(kCFAllocatorDefault, 2, sets, sizes, 4, &decoder.format);
    }
    else
    {
        const uint8_t* sets[3] = { decoder.vps.data(), decoder.sps.data(), decoder.pps.data() };
        const size_t sizes[3] = { decoder.vps.size(), decoder.sps.size(), decoder.pps.size() };

        status = CMVideoFormatDescriptionCreateFromHEVCParameterSets(kCFAllocatorDefault, 3, sets, sizes, 4, nullptr, &decoder.format);
    }

    if (status != noErr)
    {
        LOG_WARN(Log::Category::Device, "hostvideo: parameter sets were refused (%d)", static_cast<int>(status));
        return false;
    }

    const int pixelFormat = kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange;
    CFNumberRef number = CFNumberCreate(kCFAllocatorDefault, kCFNumberIntType, &pixelFormat);
    const void* keys[1] = { kCVPixelBufferPixelFormatTypeKey };
    const void* values[1] = { number };
    CFDictionaryRef attributes = CFDictionaryCreate(kCFAllocatorDefault, keys, values, 1, &kCFTypeDictionaryKeyCallBacks,
                                                    &kCFTypeDictionaryValueCallBacks);
    VTDecompressionOutputCallbackRecord callback = { OutputCallback, &decoder };

    status = VTDecompressionSessionCreate(kCFAllocatorDefault, decoder.format, nullptr, attributes, &callback, &decoder.session);

    CFRelease(attributes);
    CFRelease(number);

    if (status != noErr)
    {
        LOG_WARN(Log::Category::Device, "hostvideo: decoder session could not be created (%d)", static_cast<int>(status));
        decoder.session = nullptr;
        return false;
    }

    return true;
}

static void Remember(std::vector<Types::U8>& slot, const VideoBitstream::Nal& nal, bool& changed)
{
    if (slot.size() == nal.bytes && std::memcmp(slot.data(), nal.data, nal.bytes) == 0) return;

    slot.assign(nal.data, nal.data + nal.bytes);
    changed = true;
}

bool HostVideo::Available()
{
    return true;
}

HostVideo::Decoder* HostVideo::Create(HostVideo::Codec codec)
{
    static std::once_flag supplemental;

    if (codec == HostVideo::Codec::Vp9) std::call_once(supplemental, []() { VTRegisterSupplementalVideoDecoderIfAvailable(kCMVideoCodecType_VP9); });

    auto* decoder = new HostVideo::Decoder();

    decoder->codec = codec;
    decoder->vp9Valid = false;
    decoder->parametersChanged = true;
    decoder->format = nullptr;
    decoder->session = nullptr;
    decoder->errors = 0;

    return decoder;
}

void HostVideo::Destroy(HostVideo::Decoder* decoder)
{
    if (!decoder) return;

    Invalidate(*decoder);
    delete decoder;
}

bool HostVideo::Decode(HostVideo::Decoder* decoder, const Types::U8* annexB, Types::U64 bytes, Types::U64 timestamp)
{
    if (!decoder) return false;

    const bool hevc = decoder->codec == HostVideo::Codec::Hevc;
    std::vector<VideoBitstream::Nal> nals;
    std::vector<Types::U8> sample;

    if (decoder->codec == HostVideo::Codec::Vp9)
    {
        std::vector<VideoBitstream::Vp9Frame> frames;

        VideoBitstream::SplitVp9Superframe(annexB, bytes, frames);

        for (const VideoBitstream::Vp9Frame& frame : frames)
        {
            VideoBitstream::Vp9Header header;

            if (!VideoBitstream::ParseVp9Header(frame.data, frame.bytes, header) || !header.sizePresent || !header.keyFrame) continue;

            const VideoBitstream::Vp9Header& known = decoder->vp9;

            if (!decoder->vp9Valid || known.width != header.width || known.height != header.height || known.profile != header.profile ||
                known.bitDepth != header.bitDepth || known.subsamplingX != header.subsamplingX || known.subsamplingY != header.subsamplingY)
            {
                decoder->parametersChanged = true;
            }

            decoder->vp9 = header;
            decoder->vp9Valid = true;
        }

        sample.assign(annexB, annexB + bytes);
    }
    else
    {
        VideoBitstream::SplitAnnexB(annexB, bytes, hevc, nals);
    }

    for (const VideoBitstream::Nal& nal : nals)
    {
        if (hevc && nal.type == VideoBitstream::HEVC_NAL_VPS) Remember(decoder->vps, nal, decoder->parametersChanged);
        else if (hevc && nal.type == VideoBitstream::HEVC_NAL_SPS) Remember(decoder->sps, nal, decoder->parametersChanged);
        else if (hevc && nal.type == VideoBitstream::HEVC_NAL_PPS) Remember(decoder->pps, nal, decoder->parametersChanged);
        else if (!hevc && nal.type == VideoBitstream::AVC_NAL_SPS) Remember(decoder->sps, nal, decoder->parametersChanged);
        else if (!hevc && nal.type == VideoBitstream::AVC_NAL_PPS) Remember(decoder->pps, nal, decoder->parametersChanged);
        else
        {
            const Types::U32 length = static_cast<Types::U32>(nal.bytes);
            const Types::U8 prefix[4] = { static_cast<Types::U8>(length >> 24), static_cast<Types::U8>(length >> 16), static_cast<Types::U8>(length >> 8),
                                          static_cast<Types::U8>(length) };

            sample.insert(sample.end(), prefix, prefix + 4);
            sample.insert(sample.end(), nal.data, nal.data + nal.bytes);
        }
    }

    if (sample.empty()) return true;

    if (!Prepare(*decoder))
    {
        if (decoder->errors++ < 8) LOG_WARN(Log::Category::Device, "hostvideo: a frame arrived without usable parameter sets");

        return false;
    }

    CMBlockBufferRef block = nullptr;
    OSStatus status = CMBlockBufferCreateWithMemoryBlock(kCFAllocatorDefault, nullptr, sample.size(), kCFAllocatorDefault, nullptr, 0, sample.size(),
                                                         kCMBlockBufferAssureMemoryNowFlag, &block);

    if (status == noErr) status = CMBlockBufferReplaceDataBytes(sample.data(), block, 0, sample.size());

    CMSampleBufferRef buffer = nullptr;
    const CMSampleTimingInfo timing = { kCMTimeInvalid, CMTimeMake(static_cast<int64_t>(timestamp), 1), kCMTimeInvalid };
    const size_t sampleSize = sample.size();

    if (status == noErr)
    {
        status = CMSampleBufferCreateReady(kCFAllocatorDefault, block, decoder->format, 1, 1, &timing, 1, &sampleSize, &buffer);
    }

    if (status == noErr)
    {
        const VTDecodeFrameFlags flags = kVTDecodeFrame_EnableAsynchronousDecompression;

        status = VTDecompressionSessionDecodeFrame(decoder->session, buffer, flags, nullptr, nullptr);
    }

    if (buffer) CFRelease(buffer);
    if (block) CFRelease(block);

    if (status != noErr && decoder->errors++ < 8)
    {
        LOG_WARN(Log::Category::Device, "hostvideo: a frame could not be submitted (%d)", static_cast<int>(status));
    }

    return status == noErr;
}

void HostVideo::Flush(HostVideo::Decoder* decoder)
{
    if (!decoder || !decoder->session) return;

    VTDecompressionSessionFinishDelayedFrames(decoder->session);
    VTDecompressionSessionWaitForAsynchronousFrames(decoder->session);
}

bool HostVideo::TakeFrame(HostVideo::Decoder* decoder, HostVideo::Frame& frame)
{
    if (!decoder) return false;

    std::lock_guard<std::mutex> lock(decoder->mutex);

    if (decoder->frames.empty()) return false;

    frame = std::move(decoder->frames.front());
    decoder->frames.pop_front();

    return true;
}

Types::U32 HostVideo::PendingFrames(HostVideo::Decoder* decoder)
{
    if (!decoder) return 0;

    std::lock_guard<std::mutex> lock(decoder->mutex);

    return static_cast<Types::U32>(decoder->frames.size());
}
