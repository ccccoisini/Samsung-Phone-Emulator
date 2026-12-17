#include "IrisCodec.hpp"

#include "HostVideo.hpp"
#include "Log.hpp"
#include "Surface.hpp"
#include "VideoBitstream.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include <pthread.h>

struct Session
{
    Types::U32 id;
    bool open;
    Types::U32 codec;
    Types::U32 colorFormat;
    Types::U32 colorInfo;
    std::deque<IrisCodec::Buffer> inputs;
    std::deque<IrisCodec::Buffer> inputMeta;
    std::deque<IrisCodec::Buffer> awaitingMeta;
    std::deque<std::pair<Types::U64, std::vector<Types::U8>>> inputTags;
    std::vector<HostVideo::Frame> reorder;
    VideoBitstream::StreamInfo reported;
    std::deque<IrisCodec::Buffer> outputs;
    std::deque<IrisCodec::Buffer> outputMeta;
    bool inputStarted;
    bool outputStarted;
    bool outputMetaSeen;
    bool settingsSent;
    bool inputPaused;
    bool infoValid;
    bool drainPending;
    bool drainAcknowledged;
    Types::U32 drainPacketId;
    VideoBitstream::StreamInfo info;
    HostVideo::Decoder* decoder;
    Types::U32 framesDelivered;
    std::vector<std::pair<Types::U32, std::vector<Types::U8>>> parameterSets;
};

static Session sessions[IrisCodec::MAX_SESSIONS];
static std::deque<std::vector<Types::U32>> messages;
static IrisCodec::ReadFunction readMemory;
static IrisCodec::WriteFunction writeMemory;
static IrisCodec::ReadFunction readPixels;
static IrisCodec::WriteFunction writePixels;
static Types::U32 headerId;
static std::vector<Types::U8> bitstream;
static std::vector<Types::U8> frameBytes;
static bool traceMetadata;

struct QueuedPacket
{
    Types::U32 sessionId;
    std::vector<Types::U32> words;
};

static std::mutex stateMutex;
static std::mutex messageMutex;
static std::mutex queueMutex;
static std::condition_variable queueWake;
static std::condition_variable queueIdle;
static std::deque<QueuedPacket> packets;
static std::thread worker;
static std::atomic<bool> workerRunning(false);
static bool workerStop;
static bool workerBusy;
static bool workerDecoding;
static void (*notifyMessages)();

static void TraceMetadata(const Session& session, const IrisCodec::Buffer& buffer, Types::U32 port)
{
    Types::U32 words[IrisCodec::TRACE_METADATA_WORDS] = {};
    const Types::U32 count = std::min(IrisCodec::TRACE_METADATA_WORDS, (buffer.size + 3u) / 4u);
    char text[IrisCodec::TRACE_METADATA_WORDS * 9 + 1] = {};

    if (!readMemory(buffer.address + buffer.dataOffset, reinterpret_cast<Types::U8*>(words), count * 4u)) return;

    for (Types::U32 index = 0; index < count; ++index) std::snprintf(text + index * 9, 10, " %08x", words[index]);

    LOG_INFO(Log::Category::Device, "iris: trace session 0x%x port %u metadata %u at 0x%llx size %u:%s", session.id, port, buffer.index,
             static_cast<unsigned long long>(buffer.address), buffer.dataSize, text);
}

static constexpr Types::U32 AVC_LEVELS[][2] = {
    { 10, 0 }, { 9, 1 }, { 11, 2 }, { 12, 3 }, { 13, 4 }, { 20, 5 }, { 21, 6 }, { 22, 7 }, { 30, 8 }, { 31, 9 },
    { 32, 10 }, { 40, 11 }, { 41, 12 }, { 42, 13 }, { 50, 14 }, { 51, 15 }, { 52, 16 }, { 60, 17 }, { 61, 18 }, { 62, 19 }
};

static constexpr Types::U32 VP9_LEVELS[][2] = {
    { 10, 0 }, { 11, 1 }, { 20, 2 }, { 21, 3 }, { 30, 4 }, { 31, 5 }, { 40, 6 }, { 41, 7 }, { 50, 8 }, { 51, 9 }, { 60, 10 }, { 61, 11 }
};

static constexpr Types::U32 HEVC_LEVELS[][2] = {
    { 30, 0 }, { 60, 1 }, { 63, 2 }, { 90, 3 }, { 93, 4 }, { 120, 5 }, { 123, 6 }, { 150, 7 }, { 153, 8 }, { 156, 9 },
    { 180, 10 }, { 183, 11 }, { 186, 12 }
};

static Types::U32 Align(Types::U32 value, Types::U32 alignment)
{
    return (value + alignment - 1) / alignment * alignment;
}

static Session* Find(Types::U32 id)
{
    for (Session& session : sessions)
    {
        if (session.open && session.id == id) return &session;
    }

    return nullptr;
}

static void Close(Session& session)
{
    if (session.decoder) HostVideo::Destroy(session.decoder);

    session = Session();
}

static IrisCodec::Buffer ParseBuffer(const Types::U32* payload)
{
    IrisCodec::Buffer buffer = {};

    buffer.type = payload[0];
    buffer.index = payload[1];
    buffer.address = static_cast<Types::U64>(payload[2]) | (static_cast<Types::U64>(payload[3]) << 32);
    buffer.addressOffset = payload[4];
    buffer.size = payload[5];
    buffer.dataOffset = payload[6];
    buffer.dataSize = payload[7];
    buffer.timestamp = static_cast<Types::U64>(payload[8]) | (static_cast<Types::U64>(payload[9]) << 32);
    buffer.flags = payload[10];

    return buffer;
}

static void EncodeBuffer(const IrisCodec::Buffer& buffer, Types::U32* payload)
{
    std::memset(payload, 0, IrisCodec::BUFFER_WORDS * 4);

    payload[0] = buffer.type;
    payload[1] = buffer.index;
    payload[2] = static_cast<Types::U32>(buffer.address);
    payload[3] = static_cast<Types::U32>(buffer.address >> 32);
    payload[4] = buffer.addressOffset;
    payload[5] = buffer.size;
    payload[6] = buffer.dataOffset;
    payload[7] = buffer.dataSize;
    payload[8] = static_cast<Types::U32>(buffer.timestamp);
    payload[9] = static_cast<Types::U32>(buffer.timestamp >> 32);
    payload[10] = buffer.flags;
}

static void BeginMessage(std::vector<Types::U32>& message, Types::U32 sessionId)
{
    message.assign(IrisCodec::HEADER_WORDS, 0u);
    message[1] = sessionId;
    message[2] = ++headerId;
}

static void AddPacket(std::vector<Types::U32>& message, Types::U32 type, Types::U32 flags, Types::U32 payloadInfo, Types::U32 port,
                      Types::U32 packetId, const Types::U32* payload, Types::U32 payloadWords)
{
    const Types::U32 start = static_cast<Types::U32>(message.size());

    message.resize(start + IrisCodec::PACKET_WORDS + payloadWords, 0u);
    message[start + 0] = (IrisCodec::PACKET_WORDS + payloadWords) * 4u;
    message[start + 1] = type;
    message[start + 2] = flags;
    message[start + 3] = payloadInfo;
    message[start + 4] = port;
    message[start + 5] = packetId;

    for (Types::U32 index = 0; index < payloadWords; ++index) message[start + IrisCodec::PACKET_WORDS + index] = payload[index];

    ++message[7];
}

static void FinishMessage(std::vector<Types::U32>& message)
{
    message[0] = static_cast<Types::U32>(message.size() * 4u);

    std::lock_guard<std::mutex> lock(messageMutex);

    messages.push_back(message);
}

static void Acknowledge(Types::U32 sessionId, Types::U32 type, Types::U32 port, Types::U32 packetId)
{
    std::vector<Types::U32> message;

    BeginMessage(message, sessionId);
    AddPacket(message, type, IrisCodec::FW_FLAG_SUCCESS, IrisCodec::PAYLOAD_NONE, port, packetId, nullptr, 0);
    FinishMessage(message);
}

static void AddBufferPacket(std::vector<Types::U32>& message, const IrisCodec::Buffer& buffer, Types::U32 port)
{
    Types::U32 payload[IrisCodec::BUFFER_WORDS];

    EncodeBuffer(buffer, payload);
    AddPacket(message, IrisCodec::CMD_BUFFER, IrisCodec::FW_FLAG_SUCCESS, IrisCodec::PAYLOAD_STRUCTURE, port, 0, payload,
              IrisCodec::BUFFER_WORDS);
}

static bool TakeMeta(std::deque<IrisCodec::Buffer>& queue, Types::U32 index, IrisCodec::Buffer& meta)
{
    const auto found = std::find_if(queue.begin(), queue.end(), [index](const IrisCodec::Buffer& buffer) { return buffer.index == index; });

    if (found == queue.end()) return false;

    meta = *found;
    queue.erase(found);

    return true;
}

static void ReturnInput(Session& session, IrisCodec::Buffer buffer, bool waitForMeta)
{
    std::vector<Types::U32> message;
    IrisCodec::Buffer meta = {};
    const bool paired = TakeMeta(session.inputMeta, buffer.index, meta);

    if (!paired && waitForMeta)
    {
        session.awaitingMeta.push_back(buffer);
        return;
    }

    if (paired && (buffer.flags & IrisCodec::BUF_HOST_FLAG_CODEC_CONFIG) == 0 && meta.dataSize != 0)
    {
        std::vector<Types::U8> bytes(std::min(meta.dataSize, IrisCodec::MAX_METADATA_BYTES));

        if (readMemory(meta.address + meta.dataOffset, bytes.data(), bytes.size()))
        {
            session.inputTags.emplace_back(buffer.timestamp, std::move(bytes));

            if (session.inputTags.size() > IrisCodec::MAX_PENDING_TAGS) session.inputTags.pop_front();
        }
    }

    BeginMessage(message, session.id);

    if (paired) AddBufferPacket(message, meta, IrisCodec::PORT_BITSTREAM);

    buffer.flags &= IrisCodec::BUF_FW_FLAG_CODEC_CONFIG;
    AddBufferPacket(message, buffer, IrisCodec::PORT_BITSTREAM);
    FinishMessage(message);
}

static void ReturnOutput(Session& session, IrisCodec::Buffer buffer, Types::U32 pictureType)
{
    std::vector<Types::U32> message;
    IrisCodec::Buffer meta = {};

    BeginMessage(message, session.id);

    if (pictureType != 0)
    {
        AddPacket(message, IrisCodec::PROP_PICTURE_TYPE, IrisCodec::FW_FLAG_SUCCESS, IrisCodec::PAYLOAD_U32, IrisCodec::PORT_RAW, 0, &pictureType,
                  1);
    }

    if (TakeMeta(session.outputMeta, buffer.index, meta))
    {
        const auto tag = std::find_if(session.inputTags.begin(), session.inputTags.end(),
                                      [&buffer](const std::pair<Types::U64, std::vector<Types::U8>>& entry) { return entry.first == buffer.timestamp; });

        meta.dataOffset = 0;
        meta.dataSize = 0;

        if (pictureType != 0 && tag != session.inputTags.end() && tag->second.size() <= meta.size &&
            writeMemory(meta.address, tag->second.data(), tag->second.size()))
        {
            meta.dataSize = static_cast<Types::U32>(tag->second.size());
            session.inputTags.erase(tag);
        }

        AddBufferPacket(message, meta, IrisCodec::PORT_RAW);
    }

    AddBufferPacket(message, buffer, IrisCodec::PORT_RAW);
    FinishMessage(message);
}

static Types::U32 MapLevel(Types::U32 codec, Types::U32 level)
{
    if (codec == IrisCodec::CODEC_VP9)
    {
        for (const auto& entry : VP9_LEVELS)
        {
            if (entry[0] == level) return entry[1];
        }

        return 11u;
    }

    if (codec == IrisCodec::CODEC_HEVC)
    {
        for (const auto& entry : HEVC_LEVELS)
        {
            if (entry[0] == level) return entry[1];
        }

        return 12u;
    }

    for (const auto& entry : AVC_LEVELS)
    {
        if (entry[0] == level) return entry[1];
    }

    return 19u;
}

static Types::U32 MapProfile(Types::U32 codec, Types::U32 profile)
{
    if (codec == IrisCodec::CODEC_VP9) return profile;
    if (codec == IrisCodec::CODEC_HEVC) return profile == 2 ? 1u : profile == 3 ? 2u : 0u;
    if (profile == 66) return 0u;
    if (profile == 77) return 2u;

    return 4u;
}

static bool StreamChanged(const VideoBitstream::StreamInfo& before, const VideoBitstream::StreamInfo& after)
{
    return before.codedWidth != after.codedWidth || before.codedHeight != after.codedHeight || before.cropLeft != after.cropLeft ||
           before.cropTop != after.cropTop || before.cropRight != after.cropRight || before.cropBottom != after.cropBottom ||
           before.bitDepth != after.bitDepth || before.progressive != after.progressive;
}

static void SendSettingsChange(Session& session)
{
    const VideoBitstream::StreamInfo& info = session.info;
    std::vector<Types::U32> message;
    const Types::U32 resolution = (info.codedWidth << 16) | info.codedHeight;
    const Types::U32 crop[2] = { (info.cropLeft << 16) | info.cropTop, (info.cropRight << 16) | info.cropBottom };
    const Types::U32 codedFrames = info.progressive ? 1u : 0u;
    const Types::U32 minimum = std::max(IrisCodec::MIN_OUTPUT_BUFFERS, std::max(info.dpbFrames, info.reorderFrames + 1u) + 1u);
    const Types::U32 profile = MapProfile(session.codec, info.profile);
    const Types::U32 level = MapLevel(session.codec, info.level);
    const Types::U32 port = IrisCodec::PORT_BITSTREAM;
    const Types::U32 flags = IrisCodec::FW_FLAG_SUCCESS;

    BeginMessage(message, session.id);
    AddPacket(message, IrisCodec::PROP_BITSTREAM_RESOLUTION, flags, IrisCodec::PAYLOAD_U32, port, 0, &resolution, 1);
    AddPacket(message, IrisCodec::PROP_CROP_OFFSETS, flags, IrisCodec::PAYLOAD_64_PACKED, port, 0, crop, 2);
    AddPacket(message, IrisCodec::PROP_CODED_FRAMES, flags, IrisCodec::PAYLOAD_U32, port, 0, &codedFrames, 1);
    AddPacket(message, IrisCodec::PROP_FW_MIN_OUTPUT_COUNT, flags, IrisCodec::PAYLOAD_U32, port, 0, &minimum, 1);
    AddPacket(message, IrisCodec::PROP_PIC_ORDER_CNT_TYPE, flags, IrisCodec::PAYLOAD_U32, port, 0, &info.pocType, 1);
    AddPacket(message, IrisCodec::PROP_PROFILE, flags, IrisCodec::PAYLOAD_U32_ENUM, port, 0, &profile, 1);
    AddPacket(message, IrisCodec::PROP_LEVEL, flags, IrisCodec::PAYLOAD_U32_ENUM, port, 0, &level, 1);
    AddPacket(message, IrisCodec::PROP_SIGNAL_COLOR_INFO, flags, IrisCodec::PAYLOAD_32_PACKED, port, 0, &session.colorInfo, 1);
    AddPacket(message, IrisCodec::CMD_SETTINGS_CHANGE, flags, IrisCodec::PAYLOAD_NONE, port, 0, nullptr, 0);
    FinishMessage(message);

    LOG_INFO(Log::Category::Device, "iris: session 0x%x stream %ux%u crop %u,%u,%u,%u profile %u level %u reorder %u dpb %u min output %u, settings change sent",
             session.id, info.codedWidth, info.codedHeight, info.cropLeft, info.cropTop, info.cropRight, info.cropBottom, info.profile, info.level,
             info.reorderFrames, info.dpbFrames, minimum);
}

static bool ReadBitstream(const IrisCodec::Buffer& buffer)
{
    const Types::U32 bytes = std::min(buffer.dataSize, IrisCodec::MAX_BITSTREAM_BYTES);

    bitstream.resize(bytes);

    return bytes == 0 || readMemory(buffer.address + buffer.dataOffset, bitstream.data(), bytes);
}

static bool ScanParameterSets(Session& session, bool& hasSlices)
{
    const bool hevc = session.codec == IrisCodec::CODEC_HEVC;
    std::vector<VideoBitstream::Nal> nals;

    hasSlices = false;
    VideoBitstream::SplitAnnexB(bitstream.data(), bitstream.size(), hevc, nals);

    for (const VideoBitstream::Nal& nal : nals)
    {
        if (VideoBitstream::IsSlice(nal, hevc)) hasSlices = true;

        if (VideoBitstream::IsParameterSet(nal, hevc))
        {
            const auto existing = std::find_if(session.parameterSets.begin(), session.parameterSets.end(),
                                               [&nal](const std::pair<Types::U32, std::vector<Types::U8>>& entry) { return entry.first == nal.type; });
            const std::vector<Types::U8> bytes(nal.data, nal.data + nal.bytes);

            if (existing != session.parameterSets.end()) existing->second = bytes;
            else session.parameterSets.emplace_back(nal.type, bytes);
        }

        const bool sps = hevc ? nal.type == VideoBitstream::HEVC_NAL_SPS : nal.type == VideoBitstream::AVC_NAL_SPS;

        if (!sps) continue;

        VideoBitstream::StreamInfo info = {};
        const bool parsed = hevc ? VideoBitstream::ParseHevcSps(nal.data, nal.bytes, info) : VideoBitstream::ParseAvcSps(nal.data, nal.bytes, info);

        if (!parsed) continue;

        session.info = info;
        session.infoValid = true;
    }

    return true;
}

static void ScanVp9(Session& session, const IrisCodec::Buffer& buffer, bool& hasFrames)
{
    std::vector<VideoBitstream::Vp9Frame> frames;

    hasFrames = false;

    if ((buffer.flags & IrisCodec::BUF_HOST_FLAG_CODEC_CONFIG) != 0 || bitstream.empty()) return;

    VideoBitstream::SplitVp9Superframe(bitstream.data(), bitstream.size(), frames);

    for (const VideoBitstream::Vp9Frame& frame : frames)
    {
        VideoBitstream::Vp9Header header;

        if (!VideoBitstream::ParseVp9Header(frame.data, frame.bytes, header)) continue;

        hasFrames = true;

        if (!header.sizePresent) continue;

        VideoBitstream::StreamInfo info = {};

        info.codedWidth = header.width;
        info.codedHeight = header.height;
        info.profile = header.profile;
        info.level = VideoBitstream::Vp9Level(header.width, header.height);
        info.bitDepth = header.bitDepth;
        info.progressive = true;
        session.info = info;
        session.infoValid = true;
    }
}

static HostVideo::Codec DecoderCodec(Types::U32 codec)
{
    if (codec == IrisCodec::CODEC_HEVC) return HostVideo::Codec::Hevc;
    if (codec == IrisCodec::CODEC_VP9) return HostVideo::Codec::Vp9;

    return HostVideo::Codec::Avc;
}

static Types::U32 FrameLayout(const Session& session, Types::U32& lumaStride, Types::U32& lumaLines, Types::U32& chromaOffset)
{
    const Types::U32 width = session.info.codedWidth;
    const Types::U32 height = session.info.codedHeight;

    lumaStride = Align(width, 128);
    lumaLines = Align(height, 32);
    chromaOffset = Align(lumaStride * lumaLines, 4096);

    return chromaOffset + Align(lumaStride * Align((height + 1) / 2, 16), 4096);
}

static Types::Status SurfaceRead(void*, Types::U64 address, void* destination, Types::U64 length)
{
    return readPixels(address, static_cast<Types::U8*>(destination), length) ? Types::Status::Ok : Types::Status::InvalidArgument;
}

static Types::Status SurfaceWrite(void*, Types::U64 address, const void* source, Types::U64 length)
{
    return writePixels(address, static_cast<const Types::U8*>(source), length) ? Types::Status::Ok : Types::Status::InvalidArgument;
}

static Types::U64 UbwcPlaneBytes(Types::U32 width, Types::U32 height, Types::U32 metaBlockWidth, Types::U32 pitch, Types::U32 scanlines)
{
    const Types::U64 metaPitch = Align((width + metaBlockWidth - 1u) / metaBlockWidth, Surface::UBWC_META_PITCH_ALIGNMENT);
    const Types::U64 metaRows = Align((height + Surface::YUV_META_BLOCK_HEIGHT - 1u) / Surface::YUV_META_BLOCK_HEIGHT, Surface::UBWC_META_HEIGHT_ALIGNMENT);

    return Align(static_cast<Types::U32>(metaPitch * metaRows), IrisCodec::UBWC_PLANE_ALIGNMENT) +
           Align(pitch * scanlines, IrisCodec::UBWC_PLANE_ALIGNMENT);
}

static void WriteUbwcFrame(Session& session, const IrisCodec::Buffer& buffer, const HostVideo::Frame& frame, Types::U32& bytes)
{
    const Types::U32 width = session.info.codedWidth;
    const Types::U32 height = session.info.codedHeight;
    const Types::U32 pitch = Align(width, IrisCodec::UBWC_STRIDE_ALIGNMENT);
    const Types::U64 lumaBytes = UbwcPlaneBytes(width, height, Surface::YUV_LUMA_META_BLOCK_WIDTH, pitch, Align(height, IrisCodec::UBWC_SCANLINE_ALIGNMENT));
    const Types::U64 chromaBytes = UbwcPlaneBytes((width + 1u) / 2u, (height + 1u) / 2u, Surface::YUV_CHROMA_META_BLOCK_WIDTH, pitch,
                                                  Align((height + 1u) / 2u, IrisCodec::UBWC_SCANLINE_ALIGNMENT));
    const Surface::Access access = { SurfaceRead, SurfaceWrite, nullptr, nullptr };
    Surface::Desc lumaDesc;
    Surface::Desc chromaDesc;
    Surface::View luma;
    Surface::View chroma;

    bytes = static_cast<Types::U32>(std::min<Types::U64>(lumaBytes + chromaBytes, buffer.size));

    Surface::YuvPlanes(buffer.address + buffer.dataOffset, buffer.address + buffer.dataOffset + lumaBytes, width, height, pitch, Surface::TILE6_3, true,
                       lumaDesc, chromaDesc);

    if (lumaBytes + chromaBytes > buffer.size || !Types::IsOk(Surface::Open(lumaDesc, access, luma)) ||
        !Types::IsOk(Surface::Open(chromaDesc, access, chroma)))
    {
        LOG_WARN(Log::Category::Device, "iris: session 0x%x cannot lay out a %ux%u UBWC frame in a %u byte buffer at 0x%llx+0x%x: %s", session.id, width,
                 height, buffer.size, static_cast<unsigned long long>(buffer.address), buffer.dataOffset,
                 lumaBytes + chromaBytes > buffer.size ? "buffer too small" : Surface::LastError());

        return;
    }

    const Types::U32 rows = std::min(frame.height, height);
    const Types::U32 columns = std::min(frame.width, width);

    Surface::WritePixels(luma, 0u, 0u, columns, rows, frame.luma.data(), frame.lumaStride);
    Surface::WritePixels(chroma, 0u, 0u, (columns + 1u) / 2u, (rows + 1u) / 2u, frame.chroma.data(), frame.chromaStride);
}

static void WriteFrame(Session& session, const IrisCodec::Buffer& buffer, const HostVideo::Frame& frame, Types::U32& bytes)
{
    if (session.colorFormat == IrisCodec::COLOR_FORMAT_NV12_UBWC)
    {
        WriteUbwcFrame(session, buffer, frame, bytes);

        return;
    }

    Types::U32 lumaStride = 0;
    Types::U32 lumaLines = 0;
    Types::U32 chromaOffset = 0;

    bytes = std::min(FrameLayout(session, lumaStride, lumaLines, chromaOffset), buffer.size);
    frameBytes.assign(bytes, 0u);

    const Types::U32 left = session.info.cropLeft;
    const Types::U32 top = session.info.cropTop;
    const Types::U32 rows = std::min(frame.height, lumaLines - std::min(lumaLines, top));
    const Types::U32 columns = std::min(frame.width, lumaStride - std::min(lumaStride, left));

    for (Types::U32 row = 0; row < rows; ++row)
    {
        const Types::U64 target = static_cast<Types::U64>(top + row) * lumaStride + left;

        if (target + columns > bytes) break;

        std::memcpy(frameBytes.data() + target, frame.luma.data() + static_cast<size_t>(row) * frame.lumaStride, columns);
    }

    for (Types::U32 row = 0; row < (rows + 1) / 2; ++row)
    {
        const Types::U64 target = chromaOffset + static_cast<Types::U64>(top / 2 + row) * lumaStride + (left & ~1u);

        if (target + columns > bytes) break;

        std::memcpy(frameBytes.data() + target, frame.chroma.data() + static_cast<size_t>(row) * frame.chromaStride, columns);
    }

    writePixels(buffer.address + buffer.dataOffset, frameBytes.data(), bytes);
}

static std::deque<IrisCodec::Buffer>::iterator ReadyOutput(Session& session)
{
    if (!session.outputMetaSeen) return session.outputs.begin();

    return std::find_if(session.outputs.begin(), session.outputs.end(), [&session](const IrisCodec::Buffer& output) {
        return std::any_of(session.outputMeta.begin(), session.outputMeta.end(),
                           [&output](const IrisCodec::Buffer& meta) { return meta.index == output.index; });
    });
}

static void DeliverFrames(Session& session, bool draining)
{
    if (!session.decoder || !session.outputStarted) return;

    HostVideo::Frame frame;

    while (HostVideo::TakeFrame(session.decoder, frame)) session.reorder.push_back(std::move(frame));

    const std::size_t window = draining ? 0u : session.info.reorderFrames;

    while (session.reorder.size() > window && ReadyOutput(session) != session.outputs.end())
    {
        const auto earliest = std::min_element(session.reorder.begin(), session.reorder.end(),
                                               [](const HostVideo::Frame& a, const HostVideo::Frame& b) { return a.timestamp < b.timestamp; });

        frame = std::move(*earliest);
        session.reorder.erase(earliest);

        const auto ready = ReadyOutput(session);
        IrisCodec::Buffer buffer = *ready;
        Types::U32 bytes = 0;

        session.outputs.erase(ready);
        WriteFrame(session, buffer, frame, bytes);

        buffer.dataOffset = 0;
        buffer.dataSize = bytes;
        buffer.timestamp = frame.timestamp;
        buffer.flags = 0;

        ReturnOutput(session, buffer, session.framesDelivered == 0 ? IrisCodec::PICTURE_IDR : IrisCodec::PICTURE_P);
        ++session.framesDelivered;

        if (traceMetadata)
        {
            LOG_INFO(Log::Category::Device, "iris: trace session 0x%x frame %u ts %llu %ux%u into output %u at 0x%llx bytes %u, %zu held", session.id,
                     session.framesDelivered, static_cast<unsigned long long>(frame.timestamp), frame.width, frame.height, buffer.index,
                     static_cast<unsigned long long>(buffer.address), bytes, session.reorder.size());
        }
    }
}

static void FinishDrain(Session& session)
{
    if (!session.drainPending || !session.inputs.empty()) return;

    if (!session.drainAcknowledged)
    {
        session.drainAcknowledged = true;
        session.inputPaused = true;
        Acknowledge(session.id, IrisCodec::CMD_DRAIN, IrisCodec::PORT_BITSTREAM, session.drainPacketId);
    }

    if (session.outputs.empty()) return;

    if (session.decoder)
    {
        HostVideo::Flush(session.decoder);
        DeliverFrames(session, true);

        if (HostVideo::PendingFrames(session.decoder) != 0 || !session.reorder.empty()) return;
    }

    const auto ready = ReadyOutput(session);

    if (ready == session.outputs.end()) return;

    IrisCodec::Buffer buffer = *ready;

    session.outputs.erase(ready);
    buffer.dataOffset = 0;
    buffer.dataSize = 0;
    buffer.flags = IrisCodec::BUF_FW_FLAG_LAST;
    ReturnOutput(session, buffer, 0);

    session.drainPending = false;
    session.drainAcknowledged = false;
}

static void Process(Session& session)
{
    const bool vp9 = session.codec == IrisCodec::CODEC_VP9;

    while (session.inputStarted && !session.inputPaused && !session.inputs.empty())
    {
        const IrisCodec::Buffer buffer = session.inputs.front();
        bool hasSlices = false;

        if (!ReadBitstream(buffer))
        {
            LOG_WARN(Log::Category::Device, "iris: session 0x%x bitstream at 0x%llx is unreachable", session.id,
                     static_cast<unsigned long long>(buffer.address));
        }

        if (vp9) ScanVp9(session, buffer, hasSlices);
        else ScanParameterSets(session, hasSlices);

        if (session.infoValid && (!session.settingsSent || StreamChanged(session.reported, session.info)))
        {
            SendSettingsChange(session);
            session.reported = session.info;
            session.settingsSent = true;
            session.inputPaused = true;
        }

        if (hasSlices && !session.outputStarted) break;

        if (hasSlices && !bitstream.empty())
        {
            if (!session.decoder)
            {
                session.decoder = HostVideo::Create(DecoderCodec(session.codec));

                if (session.decoder && !session.parameterSets.empty())
                {
                    static constexpr Types::U8 START_CODE[4] = { 0, 0, 0, 1 };
                    std::vector<Types::U8> annexB;

                    for (const auto& entry : session.parameterSets)
                    {
                        annexB.insert(annexB.end(), START_CODE, START_CODE + 4);
                        annexB.insert(annexB.end(), entry.second.begin(), entry.second.end());
                    }

                    HostVideo::Decode(session.decoder, annexB.data(), annexB.size(), buffer.timestamp);
                }
            }

            if (session.decoder) HostVideo::Decode(session.decoder, bitstream.data(), bitstream.size(), buffer.timestamp);
        }
        else if (session.decoder && !bitstream.empty() && !vp9)
        {
            HostVideo::Decode(session.decoder, bitstream.data(), bitstream.size(), buffer.timestamp);
        }

        session.inputs.pop_front();
        ReturnInput(session, buffer, true);
    }

    DeliverFrames(session, false);
    FinishDrain(session);
}

static void ReturnAwaiting(Session& session)
{
    while (!session.awaitingMeta.empty())
    {
        const IrisCodec::Buffer buffer = session.awaitingMeta.front();

        session.awaitingMeta.pop_front();
        ReturnInput(session, buffer, false);
    }
}

static void ReturnAll(Session& session, Types::U32 port)
{
    std::deque<IrisCodec::Buffer>& queue = port == IrisCodec::PORT_RAW ? session.outputs : session.inputs;

    if (port != IrisCodec::PORT_RAW) ReturnAwaiting(session);

    while (!queue.empty())
    {
        IrisCodec::Buffer buffer = queue.front();

        queue.pop_front();

        if (port == IrisCodec::PORT_RAW)
        {
            buffer.dataSize = 0;
            buffer.flags = 0;
            ReturnOutput(session, buffer, 0);
        }
        else
        {
            ReturnInput(session, buffer, false);
        }
    }

    std::deque<IrisCodec::Buffer>& metas = port == IrisCodec::PORT_RAW ? session.outputMeta : session.inputMeta;

    while (!metas.empty())
    {
        std::vector<Types::U32> message;

        BeginMessage(message, session.id);
        AddBufferPacket(message, metas.front(), port);
        FinishMessage(message);
        metas.pop_front();
    }
}

static void HandleBuffer(Session& session, Types::U32 port, Types::U32 packetId, const Types::U32* payload)
{
    IrisCodec::Buffer buffer = ParseBuffer(payload);

    if ((buffer.flags & IrisCodec::BUF_HOST_FLAG_RELEASE) != 0)
    {
        std::vector<Types::U32> message;

        auto& queue = buffer.type == IrisCodec::BUFFER_RAW ? session.outputs : session.inputs;
        queue.erase(std::remove_if(queue.begin(), queue.end(), [&](const IrisCodec::Buffer& queued) { return queued.address == buffer.address; }),
                    queue.end());

        buffer.flags = IrisCodec::BUF_FW_FLAG_RELEASE_DONE;
        BeginMessage(message, session.id);
        AddBufferPacket(message, buffer, port);
        FinishMessage(message);

        return;
    }

    if (traceMetadata && buffer.type == IrisCodec::BUFFER_METADATA) TraceMetadata(session, buffer, port);

    if (buffer.type == IrisCodec::BUFFER_BITSTREAM && port == IrisCodec::PORT_BITSTREAM)
    {
        session.inputs.push_back(buffer);
    }
    else if (buffer.type == IrisCodec::BUFFER_METADATA && port == IrisCodec::PORT_BITSTREAM)
    {
        const auto waiting = std::find_if(session.awaitingMeta.begin(), session.awaitingMeta.end(),
                                          [&buffer](const IrisCodec::Buffer& input) { return input.index == buffer.index; });

        session.inputMeta.push_back(buffer);

        if (waiting != session.awaitingMeta.end())
        {
            const IrisCodec::Buffer input = *waiting;

            session.awaitingMeta.erase(waiting);
            ReturnInput(session, input, false);
        }
    }
    else if (buffer.type == IrisCodec::BUFFER_RAW && port == IrisCodec::PORT_RAW)
    {
        session.outputs.push_back(buffer);

        return;
    }
    else if (buffer.type == IrisCodec::BUFFER_METADATA && port == IrisCodec::PORT_RAW)
    {
        session.outputMeta.push_back(buffer);
        session.outputMetaSeen = true;
    }
    else return;

    Process(session);
}

static void HandleProperty(Session& session, Types::U32 type, Types::U32 port, const Types::U32* payload, Types::U32 payloadWords)
{
    if (payloadWords == 0) return;
    if (type == IrisCodec::PROP_CODEC) session.codec = payload[0];
    if (type == IrisCodec::PROP_COLOR_FORMAT && port == IrisCodec::PORT_RAW) session.colorFormat = payload[0];
    if (type == IrisCodec::PROP_SIGNAL_COLOR_INFO) session.colorInfo = payload[0];
}

static void HandleOpen(Types::U32 packetId, const Types::U32* payload, Types::U32 payloadWords)
{
    if (payloadWords == 0) return;

    const Types::U32 id = payload[0];
    Session* session = Find(id);

    if (!session)
    {
        for (Session& candidate : sessions)
        {
            if (candidate.open) continue;

            session = &candidate;
            break;
        }
    }

    if (!session)
    {
        LOG_WARN(Log::Category::Device, "iris: no room for session 0x%x", id);
        return;
    }

    Close(*session);
    session->open = true;
    session->id = id;
    session->codec = IrisCodec::CODEC_AVC;

    Acknowledge(id, IrisCodec::CMD_OPEN, IrisCodec::PORT_NONE, packetId);
}

void IrisCodec::SetTrace(bool enabled)
{
    traceMetadata = enabled;
}

void IrisCodec::Configure(IrisCodec::ReadFunction read, IrisCodec::WriteFunction write, IrisCodec::ReadFunction pixelRead,
                          IrisCodec::WriteFunction pixelWrite)
{
    readMemory = read;
    writeMemory = write;
    readPixels = pixelRead;
    writePixels = pixelWrite;
}

void IrisCodec::Reset()
{
    IrisCodec::Drain();

    std::lock_guard<std::mutex> state(stateMutex);

    for (Session& session : sessions) Close(session);

    std::lock_guard<std::mutex> lock(messageMutex);

    messages.clear();
}

static void HandlePacketLocked(Types::U32 sessionId, const Types::U32* packet, Types::U32 words)
{
    if (words < IrisCodec::PACKET_WORDS) return;

    const Types::U32 type = packet[1];
    const Types::U32 flags = packet[2];
    const Types::U32 port = packet[4];
    const Types::U32 packetId = packet[5];
    const Types::U32* payload = packet + IrisCodec::PACKET_WORDS;
    const Types::U32 payloadWords = words - IrisCodec::PACKET_WORDS;

    if (type == IrisCodec::CMD_OPEN)
    {
        HandleOpen(packetId, payload, payloadWords);
        return;
    }

    Session* session = Find(sessionId);

    if (!session) return;

    if (type >= IrisCodec::PROP_BEGIN && type <= IrisCodec::PROP_END)
    {
        HandleProperty(*session, type, port, payload, payloadWords);
        return;
    }

    switch (type)
    {
        case IrisCodec::CMD_BUFFER:
            if (payloadWords >= IrisCodec::BUFFER_WORDS) HandleBuffer(*session, port, packetId, payload);
            return;

        case IrisCodec::CMD_START:
            if (port == IrisCodec::PORT_RAW)
            {
                session->outputStarted = true;
            }
            else
            {
                session->inputStarted = true;
                session->inputPaused = false;
            }

            Acknowledge(sessionId, type, port, packetId);
            Process(*session);
            return;

        case IrisCodec::CMD_RESUME:
            if (port == IrisCodec::PORT_BITSTREAM) session->inputPaused = false;

            Acknowledge(sessionId, type, port, packetId);
            Process(*session);
            return;

        case IrisCodec::CMD_STOP:
            ReturnAll(*session, port);

            if (port == IrisCodec::PORT_RAW)
            {
                session->outputStarted = false;
            }
            else
            {
                session->inputStarted = false;
                session->inputPaused = false;
                session->drainPending = false;
                session->drainAcknowledged = false;
            }

            Acknowledge(sessionId, type, port, packetId);
            return;

        case IrisCodec::CMD_DRAIN:
            session->drainPending = true;
            session->drainPacketId = packetId;
            Process(*session);
            return;

        case IrisCodec::CMD_CLOSE:
            Close(*session);
            Acknowledge(sessionId, type, port, packetId);
            return;

        default:
            if ((flags & IrisCodec::HOST_FLAG_RESPONSE_REQUIRED) != 0) Acknowledge(sessionId, type, port, packetId);
            return;
    }
}

static bool PollSessions()
{
    bool decoding = false;

    for (Session& session : sessions)
    {
        if (!session.open) continue;

        ReturnAwaiting(session);

        if (!session.decoder) continue;

        Process(session);
        decoding = true;
    }

    return decoding;
}

void IrisCodec::HandlePacket(Types::U32 sessionId, const Types::U32* packet, Types::U32 words)
{
    if (!workerRunning.load(std::memory_order_acquire))
    {
        std::lock_guard<std::mutex> state(stateMutex);

        HandlePacketLocked(sessionId, packet, words);

        return;
    }

    {
        std::lock_guard<std::mutex> lock(queueMutex);

        packets.push_back({ sessionId, std::vector<Types::U32>(packet, packet + words) });
    }

    queueWake.notify_one();
}

void IrisCodec::Poll()
{
    if (workerRunning.load(std::memory_order_acquire)) return;

    std::lock_guard<std::mutex> state(stateMutex);

    PollSessions();
}

bool IrisCodec::TakeMessage(std::vector<Types::U32>& message)
{
    std::lock_guard<std::mutex> lock(messageMutex);

    if (messages.empty()) return false;

    message = std::move(messages.front());
    messages.pop_front();

    return true;
}

bool IrisCodec::Busy()
{
    {
        std::lock_guard<std::mutex> lock(queueMutex);

        if (!packets.empty() || workerBusy) return true;
    }

    std::lock_guard<std::mutex> lock(messageMutex);

    return !messages.empty();
}

static void NotifyMessages()
{
    bool pending = false;

    {
        std::lock_guard<std::mutex> lock(messageMutex);

        pending = !messages.empty();
    }

    if (pending && notifyMessages) notifyMessages();
}

static void WorkerLoop()
{
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INITIATED, 0);
    pthread_setname_np("iris-codec");

    const auto ready = []() { return workerStop || !packets.empty(); };
    std::unique_lock<std::mutex> lock(queueMutex);

    while (true)
    {
        if (workerDecoding) queueWake.wait_for(lock, std::chrono::microseconds(IrisCodec::WORKER_POLL_MICROS), ready);
        else queueWake.wait(lock, ready);

        if (workerStop && packets.empty()) break;

        std::deque<QueuedPacket> batch;

        batch.swap(packets);
        workerBusy = true;
        lock.unlock();

        {
            std::lock_guard<std::mutex> state(stateMutex);

            for (const QueuedPacket& packet : batch)
                HandlePacketLocked(packet.sessionId, packet.words.data(), static_cast<Types::U32>(packet.words.size()));

            workerDecoding = PollSessions();
        }

        NotifyMessages();

        lock.lock();
        workerBusy = false;

        if (packets.empty()) queueIdle.notify_all();
    }

    workerBusy = false;
    queueIdle.notify_all();
}

void IrisCodec::StartWorker(void (*notifier)())
{
    if (workerRunning.load(std::memory_order_acquire)) return;

    {
        std::lock_guard<std::mutex> lock(queueMutex);

        workerStop = false;
        workerBusy = false;
        workerDecoding = false;
        notifyMessages = notifier;
    }

    worker = std::thread(WorkerLoop);
    workerRunning.store(true, std::memory_order_release);
}

void IrisCodec::StopWorker()
{
    if (!workerRunning.load(std::memory_order_acquire)) return;

    IrisCodec::Drain();
    workerRunning.store(false, std::memory_order_release);

    {
        std::lock_guard<std::mutex> lock(queueMutex);

        workerStop = true;
    }

    queueWake.notify_all();

    if (worker.joinable()) worker.join();

    notifyMessages = nullptr;
}

void IrisCodec::Drain()
{
    if (!workerRunning.load(std::memory_order_acquire)) return;

    std::unique_lock<std::mutex> lock(queueMutex);

    queueIdle.wait(lock, []() { return packets.empty() && !workerBusy; });
}

bool IrisCodec::WorkerActive()
{
    return workerRunning.load(std::memory_order_acquire);
}
