#include "GpuMetal.hpp"

#include "Astc.hpp"
#include "GpuDump.hpp"
#include "GpuExec.hpp"
#include "GpuMetalMsl.hpp"
#include "GpuRegs.hpp"
#include "GpuTexture.hpp"
#include "Ir3Isa.hpp"
#include "Ir3Msl.hpp"
#include "Log.hpp"
#include "Memory.hpp"

#import <Metal/Metal.h>

#include <mach/mach_time.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

struct WrappedRegion
{
    Types::U8* base;
    Types::U64 length;
    Types::U64 serial;
    id<MTLBuffer> buffer;
};

struct PageRange
{
    Types::U32 index;
    Types::U32 count;
};

static constexpr Types::U64 SLOW_OPERATION_NANOS = 20000000ull;

static std::once_flag initialiseOnce;
static bool available;
static id<MTLDevice> device;
static id<MTLCommandQueue> queue;
static id<MTLComputePipelineState> copyPipeline;
static id<MTLComputePipelineState> fillPipeline;
static id<MTLBuffer> uploadBuffer;
static id<MTLBuffer> uploadRing[GpuMetal::UPLOAD_RING];
static Types::U64 uploadTickets[GpuMetal::UPLOAD_RING];
static Types::U32 uploadSlot;
static Types::U64 uploadUsed;
static bool writingBack;
static id<MTLBuffer> gmemBuffer;
static Types::U64 gmemBytes;
static id<MTLCommandBuffer> commandBuffer;
static id<MTLFence> orderFence;
static std::unordered_map<Types::U64, WrappedRegion> wrapped;
static Types::U64 wrappedGeneration;
static std::vector<id<MTLBuffer>> encoderResources;
static std::unordered_set<id<MTLBuffer>> encoderResourceSet;
static std::unordered_map<Types::U64, PageRange> pageRanges;

struct GeometryUpload
{
    Types::U64 planes;
    Types::U64 vertices;
    Types::U64 entries;
};

struct GpuGeometry
{
    id<MTLBuffer> planes;
    id<MTLBuffer> corners;
    id<MTLBuffer> entries;
    Types::U32 triangles;
    Types::U64 bytes;
};

static std::unordered_map<Types::U64, GpuGeometry> gpuGeometries;
static Types::U64 gpuGeometryBytes;

static std::unordered_map<Types::U64, GeometryUpload> geometryUploads;
static std::atomic<Types::U64> gpuNanos{0u};
static constexpr Types::U64 DECODED_PAGE_KEY = 0x5A5A000000000000ull;
static constexpr Types::U64 NATIVE_HASH_PRIME = 0x9FB21C651E98DF25ull;
static constexpr Types::U64 NATIVE_COPY_ALIGNMENT = 256ull;
static constexpr Types::U32 NATIVE_UNCHECKED = 0xFFFFFFFFu;
static constexpr Types::U64 NATIVE_VOLUME_KEY = 1ull << 48;
static constexpr Types::U32 NATIVE_ASTC_KEY = 0x10000u;
static constexpr Types::U32 NATIVE_PLANAR_KEY = 0x20000u;
static constexpr Types::U32 PLANAR_TEXEL_BYTES = 4u;

static Types::U32 AsBits32(float value)
{
    Types::U32 bits = 0;

    std::memcpy(&bits, &value, sizeof(bits));

    return bits;
}
static GpuMetal::Counters counters;
static Types::U32 refusalLog;

static Types::U64 AlignUp(Types::U64 value, Types::U64 alignment)
{
    return (value + alignment - 1ull) / alignment * alignment;
}

static double MediaSeconds()
{
    mach_timebase_info_data_t timebase = {};

    mach_timebase_info(&timebase);

    return static_cast<double>(mach_absolute_time()) * timebase.numer / timebase.denom / 1e9;
}

static Types::U64 HostNanos()
{
    return static_cast<Types::U64>(std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}

static void Refuse(const char* why)
{
    ++counters.refusals;

    if (refusalLog >= 16u) return;

    ++refusalLog;
    LOG_WARN(Log::Category::Device, "gpu metal: %s", why);
}

static id<MTLComputePipelineState> Pipeline(id<MTLLibrary> library, const char* name)
{
    NSError* error = nil;
    id<MTLFunction> function = [library newFunctionWithName:[NSString stringWithUTF8String:name]];

    if (!function) return nil;

    const Types::U64 start = HostNanos();
    id<MTLComputePipelineState> pipeline = [device newComputePipelineStateWithFunction:function error:&error];
    const Types::U64 elapsed = HostNanos() - start;

    [function release];
    counters.compileNanos += elapsed;

    if (!pipeline) LOG_WARN(Log::Category::Device, "gpu metal: pipeline %s failed: %s", name, [[error localizedDescription] UTF8String]);
    if (elapsed >= SLOW_OPERATION_NANOS)
    {
        LOG_INFO(Log::Category::Device, "gpu metal: compute pipeline %s took %.2f ms", name, static_cast<double>(elapsed) / 1e6);
    }

    return pipeline;
}

static void RegisterRamBanks()
{
    Types::U64 base = 0;
    Types::U64 size = 0;

    for (Types::U32 index = 0; Memory::BankAt(index, base, size); ++index)
    {
        Types::U8* host = static_cast<Types::U8*>(Memory::ResolveHost(base, size));

        if (host == nullptr) continue;
        if ((reinterpret_cast<Types::U64>(host) % GpuMetal::NO_COPY_ALIGNMENT) != 0ull || (size % GpuMetal::NO_COPY_ALIGNMENT) != 0ull) continue;

        GpuMemory::RegisterHostRegion(host, size);
    }
}

enum class ProfileKind : Types::U32
{
    Stage = 0,
    Copy,
    Fill,
    Prepass,
    Draw,
    Compute,
    Count
};

struct ProfileSpan
{
    ProfileKind kind;
    Types::U32 index;
    Types::U64 key;
};

struct ProgramCost
{
    Types::U64 nanos;
    Types::U64 draws;
    Types::U64 pixels;
};

static constexpr Types::U32 PROFILE_SAMPLES = 4096u;
static constexpr Types::U64 PROFILE_REPORT_NANOS = 5000000000ull;
static constexpr const char* PROFILE_NAMES[] = { "staging", "copy", "fill", "prepass", "draw", "compute" };

static id<MTLCounterSampleBuffer> profileBuffer;
static Types::U32 profileNext;
static std::vector<ProfileSpan> profileSpans;
static std::mutex profileMutex;
static Types::U64 profileNanos[static_cast<Types::U32>(ProfileKind::Count)];
static Types::U64 profileEncoders[static_cast<Types::U32>(ProfileKind::Count)];
static Types::U64 profileWindowStart;
static bool profileDraws;
static std::unordered_map<Types::U64, ProgramCost> programCosts;

static void CreateProfileBuffer()
{
    const char* mode = std::getenv(GpuMetal::PROFILE_ENV);

    if (mode == nullptr) return;
    if (![device supportsCounterSampling:MTLCounterSamplingPointAtStageBoundary]) return;

    profileDraws = std::strcmp(mode, "draws") == 0;

    for (id<MTLCounterSet> set in [device counterSets])
    {
        if (![[set name] isEqualToString:MTLCommonCounterSetTimestamp]) continue;

        MTLCounterSampleBufferDescriptor* descriptor = [[MTLCounterSampleBufferDescriptor alloc] init];
        NSError* error = nil;

        [descriptor setCounterSet:set];
        [descriptor setStorageMode:MTLStorageModeShared];
        [descriptor setSampleCount:PROFILE_SAMPLES];
        profileBuffer = [device newCounterSampleBufferWithDescriptor:descriptor error:&error];
        [descriptor release];

        if (!profileBuffer) LOG_WARN(Log::Category::Device, "gpu metal: %s", [[error localizedDescription] UTF8String]);
    }

    if (!profileBuffer) LOG_WARN(Log::Category::Device, "gpu metal: timestamp counters are unavailable for profiling");
}

static bool ProfileSlot(ProfileKind kind, NSUInteger& start)
{
    if (!profileBuffer) return false;
    if (profileNext + 2u > PROFILE_SAMPLES) profileNext = 0u;

    start = profileNext;
    profileNext += 2u;
    profileSpans.push_back(ProfileSpan{ kind, static_cast<Types::U32>(start), 0u });

    return true;
}

static void ProfileSpans(const std::vector<ProfileSpan>& spans)
{
    std::lock_guard<std::mutex> lock(profileMutex);

    for (const ProfileSpan& span : spans)
    {
        NSData* data = [profileBuffer resolveCounterRange:NSMakeRange(span.index, 2u)];

        if (!data || [data length] < 2u * sizeof(MTLCounterResultTimestamp)) continue;

        const MTLCounterResultTimestamp* samples = static_cast<const MTLCounterResultTimestamp*>([data bytes]);

        if (samples[1].timestamp <= samples[0].timestamp || samples[0].timestamp == MTLCounterErrorValue) continue;

        profileNanos[static_cast<Types::U32>(span.kind)] += samples[1].timestamp - samples[0].timestamp;
        ++profileEncoders[static_cast<Types::U32>(span.kind)];

        if ((span.kind != ProfileKind::Draw && span.kind != ProfileKind::Compute) || !profileDraws || span.key == 0u) continue;

        ProgramCost& cost = programCosts[span.key & ~0xFFFFFFFFull];

        cost.nanos += samples[1].timestamp - samples[0].timestamp;
        ++cost.draws;
        cost.pixels += span.key & 0xFFFFFFFFull;
    }
}

static void ReportProgramCosts()
{
    std::vector<std::pair<Types::U64, ProgramCost>> sorted(programCosts.begin(), programCosts.end());

    std::sort(sorted.begin(), sorted.end(), [](const auto& left, const auto& right) { return left.second.nanos > right.second.nanos; });

    for (std::size_t index = 0; index < sorted.size() && index < 10u; ++index)
    {
        const ProgramCost& cost = sorted[index].second;

        LOG_INFO(Log::Category::Device, "gpu metal: program 0x%08llx %.1f ms over %llu draws, %.2f ns per pixel",
                 static_cast<unsigned long long>(sorted[index].first >> 32), static_cast<double>(cost.nanos) / 1e6,
                 static_cast<unsigned long long>(cost.draws), cost.pixels != 0u ? static_cast<double>(cost.nanos) / static_cast<double>(cost.pixels) : 0.0);
    }

    programCosts.clear();
}

static void ReportProfile(Types::U64 now, bool force)
{
    std::lock_guard<std::mutex> lock(profileMutex);

    if (profileWindowStart == 0u) profileWindowStart = now;
    if (now - profileWindowStart < PROFILE_REPORT_NANOS && (!force || now == profileWindowStart)) return;

    const double seconds = static_cast<double>(now - profileWindowStart) / 1e9;
    char text[512];
    int used = 0;

    for (Types::U32 kind = 0; kind < static_cast<Types::U32>(ProfileKind::Count) && used < static_cast<int>(sizeof(text)); ++kind)
    {
        used += std::snprintf(text + used, sizeof(text) - static_cast<std::size_t>(used), " %s %.1f ms/s (%llu)", PROFILE_NAMES[kind],
                              static_cast<double>(profileNanos[kind]) / 1e6 / seconds, static_cast<unsigned long long>(profileEncoders[kind]));
        profileNanos[kind] = 0u;
        profileEncoders[kind] = 0u;
    }

    LOG_INFO(Log::Category::Device, "gpu metal: gpu time per second:%s", text);
    ReportProgramCosts();
    profileWindowStart = now;
}

static void Initialise()
{
    @autoreleasepool
    {
        device = MTLCreateSystemDefaultDevice();

        if (!device) return;

        queue = [device newCommandQueue];

        NSError* error = nil;
        MTLCompileOptions* options = [[MTLCompileOptions alloc] init];

        [options setLanguageVersion:MTLLanguageVersion3_1];

        id<MTLLibrary> library = [device newLibraryWithSource:[NSString stringWithUTF8String:GpuMetalMsl::SurfaceKernels()] options:options
                                                        error:&error];

        [options release];

        if (!library)
        {
            LOG_WARN(Log::Category::Device, "gpu metal: surface kernels failed to compile: %s", [[error localizedDescription] UTF8String]);

            return;
        }

        copyPipeline = Pipeline(library, "Dm2qCopySurface");
        fillPipeline = Pipeline(library, "Dm2qFillSurface");

        [library release];

        if (!copyPipeline || !fillPipeline) return;

        for (Types::U32 slot = 0; slot < GpuMetal::UPLOAD_RING; ++slot)
        {
            uploadRing[slot] = [device newBufferWithLength:GpuMetal::UPLOAD_BYTES options:MTLResourceStorageModeShared];

            if (!uploadRing[slot]) return;
        }

        uploadBuffer = uploadRing[0];
        orderFence = [device newFence];

        if (!orderFence) return;

        RegisterRamBanks();
        CreateProfileBuffer();
        available = true;
    }
}

bool GpuMetal::Enabled()
{
    static const bool requested = [] {
        const char* backend = std::getenv(GpuMetal::BACKEND_ENV);

        return backend != nullptr && std::strcmp(backend, "metal") == 0;
    }();

    if (!requested) return false;

    std::call_once(initialiseOnce, Initialise);

    return available;
}

Types::U8* GpuMetal::GmemStorage(Types::U64 bytes)
{
    if (!GpuMetal::Enabled()) return nullptr;

    if (gmemBuffer)
    {
        if (gmemBytes >= bytes) return static_cast<Types::U8*>([gmemBuffer contents]);

        return nullptr;
    }

    gmemBytes = AlignUp(bytes, GpuMetal::NO_COPY_ALIGNMENT);
    gmemBuffer = [device newBufferWithLength:gmemBytes options:MTLResourceStorageModeShared];

    if (!gmemBuffer) return nullptr;

    std::memset([gmemBuffer contents], 0, gmemBytes);

    return static_cast<Types::U8*>([gmemBuffer contents]);
}

static void DropStaleRegions()
{
    const Types::U64 generation = GpuMemory::HostRegionGeneration();

    if (generation == wrappedGeneration) return;

    wrappedGeneration = generation;

    for (auto entry = wrapped.begin(); entry != wrapped.end();)
    {
        GpuMemory::HostRegion region = {};

        if (GpuMemory::FindHostRegion(entry->second.base, region) && region.id == entry->second.serial)
        {
            ++entry;
            continue;
        }

        [entry->second.buffer release];
        entry = wrapped.erase(entry);
    }
}

static bool BufferFor(const Types::U8* host, id<MTLBuffer>& buffer, Types::U64& offset)
{
    if (gmemBuffer)
    {
        const Types::U8* gmem = static_cast<const Types::U8*>([gmemBuffer contents]);

        if (host >= gmem && host < gmem + gmemBytes)
        {
            buffer = gmemBuffer;
            offset = static_cast<Types::U64>(host - gmem);

            return true;
        }
    }

    const Types::U64 key = reinterpret_cast<Types::U64>(host) / GpuMetal::WRAP_WINDOW_BYTES;
    const auto found = wrapped.find(key);

    if (found != wrapped.end())
    {
        const WrappedRegion& entry = found->second;

        if (host < entry.base || host >= entry.base + entry.length)
        {
            Refuse("guest memory window straddles two host regions");

            return false;
        }

        buffer = entry.buffer;
        offset = static_cast<Types::U64>(host - entry.base);

        return true;
    }

    GpuMemory::HostRegion region = {};

    if (!GpuMemory::FindHostRegion(host, region)) return false;

    Types::U8* const regionEnd = region.base + region.length;
    Types::U8* const windowBase = std::max(region.base, reinterpret_cast<Types::U8*>(key * GpuMetal::WRAP_WINDOW_BYTES));
    Types::U8* const windowEnd = std::min(regionEnd, reinterpret_cast<Types::U8*>((key + 1ull) * GpuMetal::WRAP_WINDOW_BYTES));
    const Types::U64 length = static_cast<Types::U64>(windowEnd - windowBase);
    const Types::U64 start = HostNanos();
    id<MTLBuffer> fresh = [device newBufferWithBytesNoCopy:windowBase length:length options:MTLResourceStorageModeShared
                                               deallocator:nil];
    const Types::U64 elapsed = HostNanos() - start;

    if (elapsed >= SLOW_OPERATION_NANOS)
    {
        LOG_INFO(Log::Category::Device, "gpu metal: wrapping %llu bytes took %.2f ms", static_cast<unsigned long long>(length),
                 static_cast<double>(elapsed) / 1e6);
    }

    if (!fresh)
    {
        Refuse("guest memory could not be wrapped as a Metal buffer");

        return false;
    }

    WrappedRegion entry;
    entry.base = windowBase;
    entry.length = length;
    entry.serial = region.id;
    entry.buffer = fresh;
    wrapped.emplace(key, entry);

    buffer = fresh;
    offset = static_cast<Types::U64>(host - entry.base);

    return true;
}

static void UseResource(id<MTLBuffer> buffer)
{
    if (!encoderResourceSet.insert(buffer).second) return;

    encoderResources.push_back(buffer);
}

static const id<MTLResource>* EncoderResources()
{
    return reinterpret_cast<const id<MTLResource>*>(encoderResources.data());
}

static void Continue();

static bool Upload(Types::U64 bytes, Types::U64 alignment, Types::U64& offset)
{
    const Types::U64 start = AlignUp(uploadUsed, alignment);
    const Types::U64 limit = writingBack ? GpuMetal::UPLOAD_BYTES : GpuMetal::UPLOAD_BYTES - GpuMetal::UPLOAD_RESERVE;

    if (start + bytes > limit) return false;

    GpuMetal::WaitForTicket(uploadTickets[uploadSlot]);
    offset = start;
    uploadUsed = start + bytes;

    return true;
}

static id<MTLRenderCommandEncoder> openPass;
static id<MTLTexture> openAttachments[GpuDraw::MAX_TARGETS];
static bool openColorless;
static Types::U32 openWidth;
static Types::U32 openHeight;
static std::size_t openResourceCount;
static id<MTLComputeCommandEncoder> openCompute;
static std::size_t openComputeResourceCount;

static void CloseCompute()
{
    if (!openCompute) return;

    [openCompute updateFence:orderFence];
    [openCompute endEncoding];
    [openCompute release];
    openCompute = nil;
    openComputeResourceCount = 0;
}

static void ClosePass()
{
    CloseCompute();

    if (!openPass) return;

    [openPass updateFence:orderFence afterStages:MTLRenderStageFragment];
    [openPass endEncoding];
    [openPass release];
    openPass = nil;

    for (id<MTLTexture>& attachment : openAttachments) attachment = nil;

    openResourceCount = 0;
}

static void EnsureCommandBuffer()
{
    if (commandBuffer) return;

    GpuMetal::WaitForTicket(uploadTickets[uploadSlot]);
    commandBuffer = [[queue commandBuffer] retain];
    ++counters.commandBuffers;
}

static void Prefault(Types::U8* host, bool write)
{
    if (write)
    {
        __atomic_fetch_or(host, static_cast<Types::U8>(0u), __ATOMIC_RELAXED);

        return;
    }

    static_cast<void>(*static_cast<volatile const Types::U8*>(host));
}

static bool MapPages(const GpuMemory::Space& space, Types::U64 first, Types::U32 count, bool write, Types::U32& index)
{
    const Types::U64 key = first ^ (static_cast<Types::U64>(count) << 48) ^ (write ? (1ull << 63) : 0ull);
    const auto cached = pageRanges.find(key);

    if (cached != pageRanges.end())
    {
        index = cached->second.index;

        return true;
    }

    Types::U64 offset = 0;

    if (!Upload(static_cast<Types::U64>(count) * 8ull, 8ull, offset)) return false;

    Types::U64* entries = reinterpret_cast<Types::U64*>(static_cast<Types::U8*>([uploadBuffer contents]) + offset);

    for (Types::U32 page = 0; page < count; ++page)
    {
        const Types::U64 iova = first + static_cast<Types::U64>(page) * GpuMemory::PAGE_BYTES;
        Types::U8* host = space.page(space.opaque, iova, write);
        id<MTLBuffer> buffer = nil;
        Types::U64 within = 0;

        entries[page] = 0ull;

        if (host == nullptr || !BufferFor(host, buffer, within)) continue;

        Prefault(host, write);
        entries[page] = [buffer gpuAddress] + within;
        UseResource(buffer);
        ++counters.pagesMapped;
    }

    index = static_cast<Types::U32>(offset / 8ull);
    pageRanges.emplace(key, PageRange{ index, count });

    return true;
}

static bool Layout(const GpuMemory::Space& space, const Surface::View& view, bool write, GpuMetalMsl::SurfaceLayout& layout)
{
    if (view.splitChannels) return false;

    const bool tiled = view.desc.tileMode != Surface::TILE6_LINEAR;
    const Types::U64 rows = tiled ? AlignUp(view.desc.height, 4ull * view.blockHeight) : view.desc.height;
    const Types::U64 first = view.desc.address & ~GpuMemory::PAGE_OFFSET_MASK;
    const Types::U64 end = AlignUp(view.desc.address + rows * view.desc.pitch, GpuMemory::PAGE_BYTES);
    const Types::U64 count = (end - first) / GpuMemory::PAGE_BYTES;

    if (count == 0ull || count > 0x100000ull) return false;

    layout = {};
    layout.address = view.desc.address;
    layout.pageBase = first;
    layout.pageCount = static_cast<Types::U32>(count);
    layout.pitch = view.desc.pitch;
    layout.bytesPerPixel = view.bytesPerPixel;
    layout.tiled = tiled ? 1u : 0u;
    layout.blockWidth = view.blockWidth;
    layout.blockHeight = view.blockHeight;
    layout.macrotileStride = view.macrotileStride;
    layout.bankMask = view.bankMask;
    layout.bankShift = view.bankShift;
    layout.eightChannel = view.desc.bank.macrotile8Channel ? 1u : 0u;

    return MapPages(space, first, layout.pageCount, write, layout.pageIndex);
}

static id<MTLComputeCommandEncoder> NewComputeEncoder(ProfileKind kind)
{
    NSUInteger start = 0;

    if (!ProfileSlot(kind, start)) return [commandBuffer computeCommandEncoder];

    MTLComputePassDescriptor* descriptor = [MTLComputePassDescriptor computePassDescriptor];
    MTLComputePassSampleBufferAttachmentDescriptor* attachment = [[descriptor sampleBufferAttachments] objectAtIndexedSubscript:0];

    [attachment setSampleBuffer:profileBuffer];
    [attachment setStartOfEncoderSampleIndex:start];
    [attachment setEndOfEncoderSampleIndex:start + 1u];

    return [commandBuffer computeCommandEncoderWithDescriptor:descriptor];
}

static void Dispatch(id<MTLComputePipelineState> pipeline, Types::U64 paramsOffset, Types::U32 width, Types::U32 height, ProfileKind kind)
{
    EnsureCommandBuffer();

    if (profileBuffer || !openCompute)
    {
        ClosePass();
        openCompute = [NewComputeEncoder(kind) retain];
        [openCompute waitForFence:orderFence];
    }
    else
    {
        [openCompute memoryBarrierWithScope:MTLBarrierScopeBuffers | MTLBarrierScopeTextures];
    }

    id<MTLComputeCommandEncoder> encoder = openCompute;

    [encoder setComputePipelineState:pipeline];
    [encoder setBuffer:uploadBuffer offset:paramsOffset atIndex:0];
    [encoder setBuffer:uploadBuffer offset:0 atIndex:1];

    if (encoderResources.size() > openComputeResourceCount)
    {
        [encoder useResources:EncoderResources() + openComputeResourceCount count:encoderResources.size() - openComputeResourceCount
                        usage:MTLResourceUsageRead | MTLResourceUsageWrite];
        openComputeResourceCount = encoderResources.size();
    }

    [encoder dispatchThreads:MTLSizeMake(width, height, 1) threadsPerThreadgroup:MTLSizeMake(16, 16, 1)];

    if (profileBuffer) CloseCompute();
}

static bool Prepare()
{
    if (!GpuMetal::Enabled()) return false;

    if (!commandBuffer) DropStaleRegions();

    return true;
}

struct StagedTarget
{
    Types::U64 key;
    Types::U64 address;
    Types::U64 bytes;
    Types::U32 format;
    Types::U32 width;
    Types::U32 height;
    Types::U32 pitch;
    Surface::View view;
    GpuMetalMsl::SurfaceLayout guest;
    GpuMetalMsl::SurfaceLayout staging;
    id<MTLBuffer> buffer;
    id<MTLTexture> texture;
    bool loaded;
    bool dirty;
};

static std::deque<StagedTarget> staged;

struct WrittenRange
{
    Types::U64 address;
    Types::U64 bytes;
    Types::U64 generation;
};

static std::vector<WrittenRange> writtenRanges;
static std::vector<WrittenRange> writeHistory;

static Types::U64 metalWriteGeneration;

static void RecordWrite(std::vector<WrittenRange>& ranges, Types::U64 address, Types::U64 bytes)
{
    for (WrittenRange& range : ranges)
    {
        if (range.address == address)
        {
            if (bytes > range.bytes) range.bytes = bytes;

            range.generation = metalWriteGeneration;

            return;
        }
    }

    ranges.push_back(WrittenRange{ address, bytes, metalWriteGeneration });
}

static void NoteWritten(Types::U64 address, Types::U64 bytes)
{
    ++metalWriteGeneration;
    RecordWrite(writtenRanges, address, bytes);
    RecordWrite(writeHistory, address, bytes);
}

static Types::U64 LastWritten(Types::U64 address, Types::U64 bytes)
{
    Types::U64 last = 0u;

    for (const WrittenRange& range : writeHistory)
    {
        if (address < range.address + range.bytes && range.address < address + bytes) last = std::max(last, range.generation);
    }

    return last;
}

static constexpr Types::U64 DEFERRED_WRITE_BYTES = 64u;

struct DeferredWrite
{
    Types::U8* host;
    Types::U64 iova;
    Types::U32 bytes;
    Types::U8 data[DEFERRED_WRITE_BYTES];
};

struct InFlight
{
    Types::U64 ticket;
    std::vector<WrittenRange> ranges;
};

static std::deque<InFlight> inflight;
static std::vector<DeferredWrite> deferredWrites;
static std::atomic<Types::U64> completedTicket{0u};
static std::atomic<void (*)()> completionNotifier{nullptr};
static std::mutex completionMutex;
static std::condition_variable completionChanged;
static std::vector<Types::U64> finishedTickets;
static Types::U64 nextTicket;

static Types::U64 Mix(Types::U64 hash, Types::U64 value)
{
    hash ^= value + 0x9E3779B97F4A7C15ull + (hash << 6) + (hash >> 2);

    return hash;
}

static bool PixelFormat(Types::U32 format, Types::U32 swap, MTLPixelFormat& pixelFormat)
{
    const bool eightBit = format == Surface::FMT6_8_8_8_8_UNORM || format == Surface::FMT6_8_8_8_X8_UNORM;

    if (eightBit && swap == Surface::SWAP_WZYX) pixelFormat = MTLPixelFormatRGBA8Unorm;
    else if (eightBit && swap == Surface::SWAP_WXYZ) pixelFormat = MTLPixelFormatBGRA8Unorm;
    else if (swap != Surface::SWAP_WZYX) return false;
    else if (format == Surface::FMT6_10_10_10_2_UNORM || format == Surface::FMT6_10_10_10_2_UNORM_DEST) pixelFormat = MTLPixelFormatRGB10A2Unorm;
    else if (format == Surface::FMT6_8_UNORM) pixelFormat = MTLPixelFormatR8Unorm;
    else if (format == Surface::FMT6_16_UNORM) pixelFormat = MTLPixelFormatR16Unorm;
    else if (format == Surface::FMT6_16_16_UNORM) pixelFormat = MTLPixelFormatRG16Unorm;
    else if (format == Surface::FMT6_16_16_16_16_UNORM) pixelFormat = MTLPixelFormatRGBA16Unorm;
    else if (format == Surface::FMT6_16_FLOAT) pixelFormat = MTLPixelFormatR16Float;
    else if (format == Surface::FMT6_16_16_FLOAT) pixelFormat = MTLPixelFormatRG16Float;
    else if (format == Surface::FMT6_16_16_16_16_FLOAT) pixelFormat = MTLPixelFormatRGBA16Float;
    else if (format == Surface::FMT6_32_FLOAT) pixelFormat = MTLPixelFormatR32Float;
    else if (format == Surface::FMT6_32_32_FLOAT) pixelFormat = MTLPixelFormatRG32Float;
    else if (format == Surface::FMT6_32_32_32_32_FLOAT) pixelFormat = MTLPixelFormatRGBA32Float;
    else if (format == Surface::FMT6_11_11_10_FLOAT) pixelFormat = MTLPixelFormatRG11B10Float;
    else return false;

    return true;
}

static Types::U64 SurfaceBytes(const Surface::View& view)
{
    const bool tiled = view.desc.tileMode != Surface::TILE6_LINEAR;
    const Types::U64 rows = tiled ? AlignUp(view.desc.height, 4ull * view.blockHeight) : view.desc.height;

    return rows * view.desc.pitch;
}

static bool StagingLayout(StagedTarget& target, GpuMetalMsl::SurfaceLayout& layout)
{
    const Types::U64 count = AlignUp(static_cast<Types::U64>(target.pitch) * target.height, GpuMemory::PAGE_BYTES) / GpuMemory::PAGE_BYTES;
    Types::U64 offset = 0;

    if (!Upload(count * 8ull, 8ull, offset)) return false;

    Types::U64* entries = reinterpret_cast<Types::U64*>(static_cast<Types::U8*>([uploadBuffer contents]) + offset);

    for (Types::U64 page = 0; page < count; ++page) entries[page] = [target.buffer gpuAddress] + page * GpuMemory::PAGE_BYTES;

    UseResource(target.buffer);

    layout = {};
    layout.address = 0ull;
    layout.pageBase = 0ull;
    layout.pageCount = static_cast<Types::U32>(count);
    layout.pageIndex = static_cast<Types::U32>(offset / 8ull);
    layout.pitch = target.pitch;
    layout.bytesPerPixel = target.view.bytesPerPixel;
    layout.tiled = 0u;
    layout.blockWidth = 1u;
    layout.blockHeight = 1u;

    return true;
}

static bool EncodeCopy(const GpuMetalMsl::SurfaceLayout& source, const GpuMetalMsl::SurfaceLayout& destination, Types::U32 x, Types::U32 y,
                       Types::U32 width, Types::U32 height)
{
    GpuMetalMsl::CopyParams params = {};
    Types::U64 paramsOffset = 0;

    if (width == 0u || height == 0u) return true;
    if (!Upload(sizeof(params), 256ull, paramsOffset)) return false;

    params.source = source;
    params.destination = destination;
    params.sourceX = x;
    params.sourceY = y;
    params.destinationX = x;
    params.destinationY = y;
    params.width = width;
    params.height = height;
    params.sourceSamples = 1u;
    params.destinationSamples = 1u;
    params.mode = GpuMetalMsl::COPY_DUPLICATE;
    std::memcpy(static_cast<Types::U8*>([uploadBuffer contents]) + paramsOffset, &params, sizeof(params));
    Dispatch(copyPipeline, paramsOffset, width, height, ProfileKind::Stage);

    return true;
}

static bool WriteBack(StagedTarget& target)
{
    if (!target.dirty) return true;
    if (!EncodeCopy(target.staging, target.guest, 0u, 0u, target.width, target.height)) return false;

    NoteWritten(target.address, target.bytes);
    target.dirty = false;

    return true;
}

static bool SettleOverlaps(Types::U64 address, Types::U64 bytes, const StagedTarget* keep)
{
    for (StagedTarget& target : staged)
    {
        if (&target == keep || !target.loaded) continue;
        if (address >= target.address + target.bytes || target.address >= address + bytes) continue;
        if (!WriteBack(target)) return false;

        target.loaded = false;
    }

    return true;
}

static bool SettleView(const Surface::View& view)
{
    return SettleOverlaps(view.desc.address, SurfaceBytes(view), nullptr);
}

static void WriteBackAll()
{
    for (StagedTarget& target : staged)
    {
        if (target.loaded && !WriteBack(target)) Refuse("render target write-back did not fit in the upload buffer");
    }
}

static Types::U64 StageKey(const Surface::Desc& desc, Types::U32 swap)
{
    Types::U64 key = Mix(desc.address, desc.format | (swap << 8));

    key = Mix(key, (static_cast<Types::U64>(desc.width) << 32) | desc.height);

    return Mix(key, (static_cast<Types::U64>(desc.pitch) << 8) | (desc.tileMode << 4) | (desc.ubwc ? 1u : 0u));
}

static StagedTarget* FindStaged(Types::U64 key)
{
    StagedTarget* target = nullptr;

    for (StagedTarget& candidate : staged)
    {
        if (candidate.key == key) target = &candidate;
    }

    return target;
}

static bool LoadStaged(const GpuMemory::Space& space, StagedTarget& target, Types::U32 coveredWidth, Types::U32 coveredHeight)
{
    const Surface::Desc& desc = target.view.desc;

    if (!Types::IsOk(Surface::BeginRead(target.view, 0u, 0u, desc.width, desc.height))) return false;
    if (!Types::IsOk(Surface::BeginWrite(target.view, 0u, 0u, desc.width, desc.height))) return false;

    target.address = desc.address;
    target.bytes = SurfaceBytes(target.view);

    if (!SettleOverlaps(target.address, target.bytes, &target)) return false;
    if (!Layout(space, target.view, true, target.guest) || !StagingLayout(target, target.staging)) return false;
    coveredWidth = std::min(coveredWidth, target.width);
    coveredHeight = std::min(coveredHeight, target.height);

    if (!EncodeCopy(target.guest, target.staging, coveredWidth, 0u, target.width - coveredWidth, coveredHeight)) return false;
    if (!EncodeCopy(target.guest, target.staging, 0u, coveredHeight, target.width, target.height - coveredHeight)) return false;

    target.loaded = true;
    target.dirty = coveredWidth != 0u && coveredHeight != 0u;

    return true;
}

static StagedTarget* StagedFor(const GpuMemory::Space& space, const Surface::View& view, Types::U32 coveredWidth, Types::U32 coveredHeight)
{
    StagedTarget* target = FindStaged(StageKey(view.desc, view.desc.swap));

    if (target == nullptr || target->format != view.desc.format) return nullptr;
    if (target->loaded) return target;
    if (coveredWidth * 2u < target->width || coveredHeight * 2u < target->height) return nullptr;

    target->view = view;

    return LoadStaged(space, *target, coveredWidth, coveredHeight) ? target : nullptr;
}

static StagedTarget* StageTarget(const GpuMemory::Space& space, const GpuState::TargetPlan& plan)
{
    const Surface::Desc& desc = plan.target.desc;
    const Types::U64 key = StageKey(desc, plan.swap);
    StagedTarget* target = FindStaged(key);

    if (target == nullptr)
    {
        MTLPixelFormat pixelFormat = MTLPixelFormatInvalid;

        if (!PixelFormat(plan.format, plan.swap, pixelFormat)) return nullptr;

        const Types::U32 bytesPerPixel = GpuSurface::BytesPerPixel(plan.format);
        const Types::U64 alignment = [device minimumLinearTextureAlignmentForPixelFormat:pixelFormat];
        const Types::U32 pitch = static_cast<Types::U32>(AlignUp(static_cast<Types::U64>(desc.width) * bytesPerPixel, alignment));
        const Types::U64 length = AlignUp(static_cast<Types::U64>(pitch) * desc.height, GpuMemory::PAGE_BYTES);
        StagedTarget fresh = {};

        fresh.key = key;
        fresh.format = plan.format;
        fresh.width = desc.width;
        fresh.height = desc.height;
        fresh.pitch = pitch;
        fresh.buffer = [device newBufferWithLength:length options:MTLResourceStorageModeShared];

        if (!fresh.buffer) return nullptr;

        MTLTextureDescriptor* descriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:pixelFormat width:desc.width
                                                                                              height:desc.height mipmapped:NO];

        [descriptor setStorageMode:MTLStorageModeShared];
        [descriptor setUsage:MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead];
        fresh.texture = [fresh.buffer newTextureWithDescriptor:descriptor offset:0 bytesPerRow:pitch];

        if (!fresh.texture) return nullptr;

        staged.push_back(fresh);
        target = &staged.back();
    }

    if (target->loaded) return target;
    if (!GpuSurface::Open(plan.target, space, target->view, "render target")) return nullptr;

    return LoadStaged(space, *target, 0u, 0u) ? target : nullptr;
}

bool GpuMetal::Fill(const GpuMemory::Space& space, Surface::View& view, Types::U32 x, Types::U32 y, Types::U32 width, Types::U32 height,
                    const Types::U8* packed, Types::U32 byteMask)
{
    if (!Prepare()) return false;
    if (width == 0u || height == 0u) return true;

    const bool covering = x == 0u && y == 0u && (byteMask & ((1u << view.bytesPerPixel) - 1u)) == ((1u << view.bytesPerPixel) - 1u);
    StagedTarget* target = StagedFor(space, view, covering ? width : 0u, covering ? height : 0u);

    if (target == nullptr && !SettleView(view)) return false;
    if (target != nullptr && !SettleOverlaps(target->address, target->bytes, target)) return false;

    for (Types::U32 attempt = 0; attempt < 2u; ++attempt)
    {
        GpuMetalMsl::FillParams params = {};
        Types::U64 paramsOffset = 0;
        const bool laidOut = target != nullptr ? (params.destination = target->staging, true) : Layout(space, view, true, params.destination);

        if (laidOut && Upload(sizeof(params), 256ull, paramsOffset))
        {
            params.x = x;
            params.y = y;
            params.width = width;
            params.height = height;
            params.byteMask = byteMask;
            std::memcpy(params.packed, packed, view.bytesPerPixel);
            std::memcpy(static_cast<Types::U8*>([uploadBuffer contents]) + paramsOffset, &params, sizeof(params));
            Dispatch(fillPipeline, paramsOffset, width, height, ProfileKind::Fill);

            if (target != nullptr) target->dirty = true;
            else NoteWritten(view.desc.address, SurfaceBytes(view));

            ++counters.fills;

            return true;
        }

        Continue();
    }

    Refuse("fill did not fit in the upload buffer");

    return false;
}

bool GpuMetal::Copy(const GpuMemory::Space& space, Surface::View& source, Types::U32 sourceX, Types::U32 sourceY, Surface::View& destination,
                    Types::U32 destinationX, Types::U32 destinationY, Types::U32 width, Types::U32 height, Types::U32 sourceSamples,
                    Types::U32 destinationSamples, Types::U32 mode)
{
    if (!Prepare()) return false;
    if (width == 0u || height == 0u) return true;
    if (source.bytesPerPixel != destination.bytesPerPixel || source.bytesPerPixel > 16u) return false;
    if (!SettleView(source) || !SettleView(destination)) return false;

    for (Types::U32 attempt = 0; attempt < 2u; ++attempt)
    {
        GpuMetalMsl::CopyParams params = {};
        Types::U64 paramsOffset = 0;

        if (Layout(space, source, false, params.source) && Layout(space, destination, true, params.destination) &&
            Upload(sizeof(params), 256ull, paramsOffset))
        {
            params.sourceX = sourceX;
            params.sourceY = sourceY;
            params.destinationX = destinationX;
            params.destinationY = destinationY;
            params.width = width;
            params.height = height;
            params.sourceSamples = sourceSamples;
            params.destinationSamples = destinationSamples;
            params.mode = mode;
            std::memcpy(static_cast<Types::U8*>([uploadBuffer contents]) + paramsOffset, &params, sizeof(params));
            Dispatch(copyPipeline, paramsOffset, width, height, ProfileKind::Copy);
            NoteWritten(destination.desc.address, SurfaceBytes(destination));
            ++counters.copies;

            return true;
        }

        Continue();
    }

    Refuse("copy did not fit in the upload buffer");

    return false;
}

enum class ProgramState : Types::U8
{
    Compiling = 0,
    Ready,
    Failed
};

struct ProgramEntry
{
    ProgramState state;
    bool ready;
    bool hasPreamble;
    Types::U32 outstanding;
    id<MTLLibrary> library;
    id<MTLLibrary> prepassLibrary;
    id<MTLFunction> vertex;
    id<MTLFunction> fragment;
    id<MTLComputePipelineState> prepass;
};

static id<MTLFunction> SpecializedFragment(id<MTLLibrary> library, bool nativeOnly)
{
    if (!library) return nil;

    MTLFunctionConstantValues* values = [[MTLFunctionConstantValues alloc] init];
    NSError* error = nil;

    [values setConstantValue:&nativeOnly type:MTLDataTypeBool atIndex:0];

    id<MTLFunction> function = [library newFunctionWithName:@"Dm2qFragment" constantValues:values error:&error];

    [values release];

    if (!function) LOG_WARN(Log::Category::Device, "gpu metal: fragment specialization failed: %s", [[error localizedDescription] UTF8String]);

    return function;
}

static std::unordered_map<const void*, id<MTLFunction>> nativeFragments;

static id<MTLFunction> NativeFragment(const ProgramEntry& program)
{
    const auto found = nativeFragments.find(program.library);

    if (found != nativeFragments.end()) return found->second;

    id<MTLFunction> function = SpecializedFragment(program.library, true);

    nativeFragments.emplace(program.library, function);

    return function;
}

struct CompiledLibrary
{
    Types::U64 key;
    bool prepass;
    id<MTLLibrary> library;
};

static std::mutex compiledMutex;
static std::vector<CompiledLibrary> compiledLibraries;

static constexpr Types::U32 DUAL_SOURCE_FLAG = 1u << 8;

static std::unordered_map<Types::U64, ProgramEntry> programs;
static std::unordered_map<Types::U64, id<MTLRenderPipelineState>> pipelines;
static std::unordered_map<Types::U64, id<MTLTexture>> gmemTextures;
static std::unordered_map<std::string, Types::U64> refusalReasons;
static Types::U32 drawRefusalLog;

static bool RefuseDraw(const char* why, Types::U64 detail)
{
    ++counters.drawRefusals;

    const bool first = ++refusalReasons[why] == 1u;

    if (first || (drawRefusalLog < 32u && std::strcmp(why, "fragment program still compiling") != 0))
    {
        ++drawRefusalLog;
        LOG_WARN(Log::Category::Device, "gpu metal: draw left to software: %s (0x%llx)", why, static_cast<unsigned long long>(detail));
    }

    return false;
}

static bool HasPreamble(const Ir3::Program& program)
{
    for (const Ir3Isa::Instr& instr : program.decoded)
    {
        if (instr.op == Ir3Isa::Op::Shps) return true;
    }

    return false;
}

static void DumpProgram(const Ir3::Program& program, Types::U64 key, const std::string& source)
{
    static const char* directory = std::getenv(GpuMetal::DUMP_ENV);

    if (directory == nullptr) return;

    char path[1024];

    std::snprintf(path, sizeof(path), "%s/%016llx.msl", directory, static_cast<unsigned long long>(key));

    std::FILE* file = std::fopen(path, "w");

    if (file == nullptr) return;

    std::fputs(source.c_str(), file);
    std::fputs("\n/*\n", file);

    for (std::size_t pc = 0; pc < program.decoded.size(); ++pc)
    {
        char text[256];

        Ir3Isa::Disassemble(program.decoded[pc], text, sizeof(text));
        std::fprintf(file, "%4zu: %s\n", pc, text);
    }

    std::fputs("*/\n", file);
    std::fclose(file);
}

static void CompileAsync(Types::U64 cacheKey, bool prepass, const std::string& source)
{
    MTLCompileOptions* options = [[MTLCompileOptions alloc] init];

    [options setLanguageVersion:MTLLanguageVersion3_1];
    [options setMathMode:MTLMathModeRelaxed];
    [options setMathFloatingPointFunctions:MTLMathFloatingPointFunctionsFast];
    ++counters.compiles;

    [device newLibraryWithSource:[NSString stringWithUTF8String:source.c_str()] options:options
               completionHandler:^(id<MTLLibrary> library, NSError* error) {
                   if (!library) LOG_WARN(Log::Category::Device, "gpu metal: shader compilation failed: %s", [[error localizedDescription] UTF8String]);

                   std::lock_guard<std::mutex> lock(compiledMutex);

                   compiledLibraries.push_back(CompiledLibrary{ cacheKey, prepass, [library retain] });
               }];

    [options release];
}

static void CollectCompiled()
{
    std::vector<CompiledLibrary> arrived;

    {
        std::lock_guard<std::mutex> lock(compiledMutex);

        arrived.swap(compiledLibraries);
    }

    for (const CompiledLibrary& compiled : arrived)
    {
        const auto found = programs.find(compiled.key);

        if (found == programs.end() || found->second.state != ProgramState::Compiling)
        {
            [compiled.library release];
            continue;
        }

        ProgramEntry& entry = found->second;

        if (!compiled.library) entry.state = ProgramState::Failed;
        else if (compiled.prepass) entry.prepassLibrary = compiled.library;
        else entry.library = compiled.library;

        if (entry.outstanding > 0u) --entry.outstanding;
        if (entry.state == ProgramState::Failed || entry.outstanding != 0u) continue;

        entry.vertex = [entry.library newFunctionWithName:@"Dm2qVertex"];
        entry.fragment = SpecializedFragment(entry.library, false);

        if (entry.prepassLibrary) entry.prepass = Pipeline(entry.prepassLibrary, "Dm2qPrepass");

        const bool complete = entry.vertex && entry.fragment && (!entry.hasPreamble || entry.prepass);

        entry.state = complete ? ProgramState::Ready : ProgramState::Failed;
        entry.ready = complete;
    }
}

static void AwaitCompile(const ProgramEntry& entry, Types::U64 limitNanos)
{
    const Types::U64 start = HostNanos();

    while (entry.state == ProgramState::Compiling && HostNanos() - start < limitNanos)
    {
        std::this_thread::sleep_for(std::chrono::microseconds(200));
        CollectCompiled();
    }
}

static Types::U64 CompileWait()
{
    static const bool synchronous = std::getenv(GpuMetal::SYNC_COMPILE_ENV) != nullptr;

    return synchronous ? ~0ull : GpuMetal::FRAGMENT_COMPILE_WAIT_NANOS;
}

static bool ConstsReadOnly(const Ir3::Program* program)
{
    if (program == nullptr) return true;

    bool preamble = false;

    for (const Ir3Isa::Instr& instr : program->decoded) preamble = preamble || instr.op == Ir3Isa::Op::Shps;

    for (const Ir3Isa::Instr& instr : program->decoded)
    {
        if (instr.op == Ir3Isa::Op::Shpe) preamble = false;
        if (!preamble && (instr.op == Ir3Isa::Op::Stc || instr.op == Ir3Isa::Op::LdcK)) return false;
    }

    return true;
}

static GpuMetalMsl::FragmentLayout LayoutFor(const GpuMetal::DrawRequest& request)
{
    const GpuState::Setup& setup = *request.setup;
    GpuMetalMsl::FragmentLayout layout = {};

    layout.regidNone = GpuRegs::REGID_NONE;

    for (Types::U32 kind = 0; kind < 6u; ++kind) layout.ij[kind] = setup.ij[kind];

    layout.fragCoordRegid = setup.fragCoordRegid;
    layout.fragDepthRegid = setup.fragDepthRegid;
    layout.faceRegid = setup.faceRegid;
    layout.depthOutputRegid = setup.depthOutputRegid;
    layout.prefetchCount = std::min(setup.prefetchCount, GpuMetalMsl::PREFETCH_SLOTS);

    for (Types::U32 index = 0; index < layout.prefetchCount; ++index)
    {
        const GpuState::Prefetch& prefetch = setup.prefetches[index];

        layout.prefetchSource[index] = prefetch.source;
        layout.prefetchDestination[index] = prefetch.destination;
        layout.prefetchMask[index] = prefetch.mask;
        layout.prefetchHalf[index] = prefetch.half ? 1u : 0u;
    }

    for (Types::U32 index = 0; index < request.targetCount && index < GpuMetalMsl::OUTPUT_SLOTS; ++index)
    {
        Types::U32 bits[4] = {};
        Types::U32 numeric = Surface::NUMERIC_FLOAT;

        layout.outputRegid[index] = request.targets[index].outputRegid;
        layout.outputHalf[index] = request.targets[index].outputHalf ? 1u : 0u;
        layout.outputUnorm[index] = Surface::ComponentLayout(request.targets[index].format, bits, numeric) && numeric == Surface::NUMERIC_UNORM ? 1u : 0u;
    }

    layout.constsReadOnly = ConstsReadOnly(request.program) ? 1u : 0u;

    return layout;
}

static const ProgramEntry* ProgramFor(const Ir3::Program& program, Types::U64 key, bool merged, Types::U32 outputMask,
                                      const GpuMetalMsl::FragmentLayout& layout)
{
    const Types::U64 cacheKey = Mix(Mix(key, outputMask), GpuMetalMsl::LayoutKey(layout));

    CollectCompiled();

    const auto found = programs.find(cacheKey);

    if (found != programs.end())
    {
        if (found->second.state == ProgramState::Compiling) AwaitCompile(found->second, CompileWait());
        if (found->second.state == ProgramState::Compiling) RefuseDraw("fragment program still compiling", key);
        if (found->second.state == ProgramState::Failed) RefuseDraw("fragment program not translatable or compilable", key);

        return found->second.ready ? &found->second : nullptr;
    }

    ProgramEntry entry = {};
    const bool empty = program.code.empty();
    const bool hasPreamble = !empty && HasPreamble(program);

    entry.state = ProgramState::Failed;
    programs.emplace(cacheKey, entry);

    Ir3Msl::Options options = {};
    Ir3Msl::Output output;

    options.name = "fragment";
    options.fragment = true;
    options.sampling = true;
    output.fullComponents = 1u;
    output.privateComponents = 1u;

    if (!empty && !Ir3Msl::Translate(program, options, output))
    {
        RefuseDraw(output.unsupportedReason != nullptr ? output.unsupportedReason : "translation failed", output.firstUnsupported);
        DumpProgram(program, key, std::string());

        return nullptr;
    }

    Ir3Msl::Options prepassOptions = {};
    Ir3Msl::Output prepassOutput;

    prepassOptions.name = "prepass";
    prepassOptions.preambleOnly = true;
    prepassOptions.sampling = true;

    if (hasPreamble && !Ir3Msl::Translate(program, prepassOptions, prepassOutput))
    {
        RefuseDraw(prepassOutput.unsupportedReason != nullptr ? prepassOutput.unsupportedReason : "preamble translation failed",
                   prepassOutput.firstUnsupported);

        return nullptr;
    }

    const std::string source = GpuMetalMsl::FragmentSource(output.source, output.privateComponents, merged, outputMask & 0xFFu,
                                                           (outputMask & DUAL_SOURCE_FLAG) != 0u, layout);

    DumpProgram(program, key, source);

    ProgramEntry& stored = programs[cacheKey];

    stored.state = ProgramState::Compiling;
    stored.hasPreamble = hasPreamble;
    stored.outstanding = hasPreamble ? 2u : 1u;

    CompileAsync(cacheKey, false, source);

    if (hasPreamble) CompileAsync(cacheKey, true, GpuMetalMsl::PrepassSource(prepassOutput.source, prepassOutput.privateComponents, merged));

    AwaitCompile(stored, CompileWait());

    if (stored.state != ProgramState::Compiling) return stored.ready ? &stored : nullptr;

    RefuseDraw("fragment program still compiling", key);

    return nullptr;
}

static bool TexelFormat(Types::U32 format, Types::U32& texel)
{
    if (format == Surface::FMT6_8_8_8_8_UNORM || format == Surface::FMT6_8_8_8_X8_UNORM) texel = GpuMetalMsl::TEXEL_RGBA8;
    else if (format == Surface::FMT6_10_10_10_2_UNORM || format == Surface::FMT6_10_10_10_2_UNORM_DEST) texel = GpuMetalMsl::TEXEL_RGB10_A2;
    else if (format == Surface::FMT6_8_UNORM) texel = GpuMetalMsl::TEXEL_R8;
    else return false;

    return true;
}

static bool PackedFormat(Types::U32 format, GpuMetalMsl::TextureEntry& entry)
{
    Types::U32 bits[4] = {};
    Types::U32 numeric = 0u;
    const Types::U32 components = Surface::ComponentCount(format);
    const Types::U32 bytes = Surface::BytesPerPixel(format);

    if (!Surface::ComponentLayout(format, bits, numeric) || components == 0u || bytes == 0u || bytes > 16u) return false;
    if (numeric == Surface::NUMERIC_UINT || numeric == Surface::NUMERIC_SINT) return false;

    entry.format = GpuMetalMsl::TEXEL_PACKED;
    entry.rawComponents = components;
    entry.packedBits = 0u;
    entry.packedBytes = bytes;

    for (Types::U32 component = 0; component < components; ++component)
    {
        if (bits[component] == 0u || bits[component] > 32u) return false;
        if (numeric == Surface::NUMERIC_FLOAT && bits[component] != 16u && bits[component] != 32u) return false;

        entry.packedBits |= bits[component] << (component * 8u);
    }

    if (format == Surface::FMT6_A8_UNORM) entry.packedNumeric = GpuMetalMsl::PACKED_ALPHA;
    else if (numeric == Surface::NUMERIC_SNORM) entry.packedNumeric = GpuMetalMsl::PACKED_SNORM;
    else if (numeric == Surface::NUMERIC_FLOAT) entry.packedNumeric = GpuMetalMsl::PACKED_FLOAT;
    else if (numeric == Surface::NUMERIC_SMALL_FLOAT) entry.packedNumeric = GpuMetalMsl::PACKED_SMALL_FLOAT;
    else entry.packedNumeric = GpuMetalMsl::PACKED_UNORM;

    return true;
}

static void BufferLayout(Types::U32 format, GpuMetalMsl::TextureEntry& entry)
{
    Types::U32 bits[4] = {};
    Types::U32 numeric = 0u;

    entry.rawComponents = 0u;
    entry.rawBits = 0u;
    entry.rawSigned = 0u;
    entry.packedBits = 0u;
    entry.packedNumeric = GpuMetalMsl::PACKED_UNORM;

    if (!Surface::ComponentLayout(format, bits, numeric)) return;

    entry.rawComponents = std::min(Surface::ComponentCount(format), 4u);

    for (Types::U32 component = 0; component < entry.rawComponents; ++component) entry.packedBits |= std::min(bits[component], 32u) << (component * 8u);

    if (numeric == Surface::NUMERIC_UINT || numeric == Surface::NUMERIC_SINT)
    {
        entry.rawBits = 1u;
        entry.rawSigned = numeric == Surface::NUMERIC_SINT ? 1u : 0u;
    }
    else if (numeric == Surface::NUMERIC_SNORM) entry.packedNumeric = GpuMetalMsl::PACKED_SNORM;
    else if (numeric == Surface::NUMERIC_FLOAT) entry.packedNumeric = GpuMetalMsl::PACKED_FLOAT;
    else if (numeric == Surface::NUMERIC_SMALL_FLOAT) entry.packedNumeric = GpuMetalMsl::PACKED_SMALL_FLOAT;
}

static bool BlendFactor(Types::U32 factor, MTLBlendFactor& out)
{
    static const MTLBlendFactor FACTORS[17] = {
        MTLBlendFactorZero, MTLBlendFactorOne, MTLBlendFactorZero, MTLBlendFactorZero, MTLBlendFactorSourceColor,
        MTLBlendFactorOneMinusSourceColor, MTLBlendFactorSourceAlpha, MTLBlendFactorOneMinusSourceAlpha, MTLBlendFactorDestinationColor,
        MTLBlendFactorOneMinusDestinationColor, MTLBlendFactorDestinationAlpha, MTLBlendFactorOneMinusDestinationAlpha,
        MTLBlendFactorBlendColor, MTLBlendFactorOneMinusBlendColor, MTLBlendFactorBlendAlpha, MTLBlendFactorOneMinusBlendAlpha,
        MTLBlendFactorSourceAlphaSaturated
    };

    static const MTLBlendFactor DUAL_FACTORS[4] = { MTLBlendFactorSource1Color, MTLBlendFactorOneMinusSource1Color,
                                                    MTLBlendFactorSource1Alpha, MTLBlendFactorOneMinusSource1Alpha };

    if (factor >= 20u && factor <= 23u)
    {
        out = DUAL_FACTORS[factor - 20u];

        return true;
    }

    if (factor > 16u || factor == 2u || factor == 3u) return false;

    out = FACTORS[factor];

    return true;
}

static bool UsesDualSource(const GpuState::TargetPlan& plan)
{
    if ((plan.control & 3u) == 0u) return false;

    const Types::U32 factors[4] = { plan.blend & 0x1Fu, (plan.blend >> 8) & 0x1Fu, (plan.blend >> 16) & 0x1Fu, (plan.blend >> 24) & 0x1Fu };

    for (Types::U32 factor : factors)
    {
        if (factor >= 20u && factor <= 23u) return true;
    }

    return false;
}

static bool BlendOperation(Types::U32 operation, MTLBlendOperation& out)
{
    static const MTLBlendOperation OPERATIONS[5] = { MTLBlendOperationAdd, MTLBlendOperationSubtract, MTLBlendOperationReverseSubtract,
                                                     MTLBlendOperationMin, MTLBlendOperationMax };

    if (operation > 4u) return false;

    out = OPERATIONS[operation];

    return true;
}

static bool ConfigureAttachment(MTLRenderPipelineColorAttachmentDescriptor* attachment, const GpuState::TargetPlan& plan)
{
    MTLPixelFormat pixelFormat = MTLPixelFormatInvalid;

    if (!PixelFormat(plan.format, plan.swap, pixelFormat)) return false;

    const Types::U32 enable = (plan.control >> 7) & 0xFu;
    MTLColorWriteMask mask = MTLColorWriteMaskNone;

    if ((enable & 1u) != 0u) mask |= MTLColorWriteMaskRed;
    if ((enable & 2u) != 0u) mask |= MTLColorWriteMaskGreen;
    if ((enable & 4u) != 0u) mask |= MTLColorWriteMaskBlue;
    if ((enable & 8u) != 0u) mask |= MTLColorWriteMaskAlpha;

    [attachment setPixelFormat:pixelFormat];
    [attachment setWriteMask:mask];

    if ((plan.control & 3u) == 0u)
    {
        [attachment setBlendingEnabled:NO];

        return true;
    }

    MTLBlendFactor rgbSource = MTLBlendFactorOne;
    MTLBlendFactor rgbDestination = MTLBlendFactorZero;
    MTLBlendFactor alphaSource = MTLBlendFactorOne;
    MTLBlendFactor alphaDestination = MTLBlendFactorZero;
    MTLBlendOperation rgbOperation = MTLBlendOperationAdd;
    MTLBlendOperation alphaOperation = MTLBlendOperationAdd;

    if ((plan.control & 1u) != 0u)
    {
        if (!BlendFactor(plan.blend & 0x1Fu, rgbSource) || !BlendFactor((plan.blend >> 8) & 0x1Fu, rgbDestination) ||
            !BlendOperation((plan.blend >> 5) & 7u, rgbOperation))
        {
            return false;
        }
    }

    if ((plan.control & 2u) != 0u)
    {
        if (!BlendFactor((plan.blend >> 16) & 0x1Fu, alphaSource) || !BlendFactor((plan.blend >> 24) & 0x1Fu, alphaDestination) ||
            !BlendOperation((plan.blend >> 21) & 7u, alphaOperation))
        {
            return false;
        }
    }

    [attachment setBlendingEnabled:YES];
    [attachment setSourceRGBBlendFactor:rgbSource];
    [attachment setDestinationRGBBlendFactor:rgbDestination];
    [attachment setRgbBlendOperation:rgbOperation];
    [attachment setSourceAlphaBlendFactor:alphaSource];
    [attachment setDestinationAlphaBlendFactor:alphaDestination];
    [attachment setAlphaBlendOperation:alphaOperation];

    return true;
}

static id<MTLRenderPipelineState> PipelineFor(const GpuMetal::DrawRequest& request, const ProgramEntry& program, Types::U32 outputMask,
                                              bool nativeOnly)
{
    id<MTLFunction> fragment = nativeOnly ? NativeFragment(program) : program.fragment;

    if (!fragment) return nil;

    Types::U64 key = Mix(Mix(request.programKey, outputMask), reinterpret_cast<Types::U64>(fragment));

    for (Types::U32 index = 0; index < request.targetCount; ++index)
    {
        const GpuState::TargetPlan& plan = request.targets[index];

        if (((outputMask >> index) & 1u) == 0u) continue;

        key = Mix(key, (static_cast<Types::U64>(plan.format | (plan.swap << 8)) << 32) | plan.control);
        key = Mix(key, plan.blend + (static_cast<Types::U64>(index) << 40));
    }

    const auto found = pipelines.find(key);

    if (found != pipelines.end()) return found->second;

    MTLRenderPipelineDescriptor* descriptor = [[MTLRenderPipelineDescriptor alloc] init];

    [descriptor setVertexFunction:program.vertex];
    [descriptor setFragmentFunction:fragment];

    for (Types::U32 index = 0; index < request.targetCount; ++index)
    {
        const GpuState::TargetPlan& plan = request.targets[index];

        if (((outputMask >> index) & 1u) == 0u) continue;

        if (!ConfigureAttachment([[descriptor colorAttachments] objectAtIndexedSubscript:index], plan))
        {
            [descriptor release];
            pipelines.emplace(key, nil);

            return nil;
        }
    }

    NSError* error = nil;
    const Types::U64 start = HostNanos();
    id<MTLRenderPipelineState> pipeline = [device newRenderPipelineStateWithDescriptor:descriptor error:&error];
    const Types::U64 elapsed = HostNanos() - start;

    [descriptor release];
    counters.compileNanos += elapsed;

    if (!pipeline)
    {
        LOG_WARN(Log::Category::Device, "gpu metal: render pipeline for 0x%016llx with outputs 0x%x failed: %s", static_cast<unsigned long long>(request.programKey),
                 outputMask, [[error localizedDescription] UTF8String]);

        for (Types::U32 index = 0; index < request.targetCount; ++index)
        {
            const GpuState::TargetPlan& plan = request.targets[index];

            if (((outputMask >> index) & 1u) == 0u) continue;

            LOG_WARN(Log::Category::Device, "gpu metal:   attachment %u format 0x%x swap %u control 0x%x blend 0x%x", index, plan.format, plan.swap, plan.control,
                     plan.blend);
        }
    }
    if (elapsed >= SLOW_OPERATION_NANOS)
    {
        LOG_INFO(Log::Category::Device, "gpu metal: render pipeline for 0x%016llx took %.2f ms",
                 static_cast<unsigned long long>(request.programKey), static_cast<double>(elapsed) / 1e6);
    }

    pipelines.emplace(key, pipeline);

    return pipeline;
}

static id<MTLTexture> GmemTexture(const GpuState::TargetPlan& plan)
{
    const Types::U64 offset = plan.target.desc.address - GpuExec::GMEM_IOVA;
    const Types::U64 key = Mix(Mix(offset, plan.target.desc.width),
                               (static_cast<Types::U64>(plan.target.desc.height) << 16) | plan.format | (static_cast<Types::U64>(plan.swap) << 12));
    const auto found = gmemTextures.find(key);

    if (found != gmemTextures.end()) return found->second;

    MTLPixelFormat pixelFormat = MTLPixelFormatInvalid;

    if (!PixelFormat(plan.format, plan.swap, pixelFormat)) return nil;

    const Types::U64 end = offset + static_cast<Types::U64>(plan.target.desc.pitch) * plan.target.desc.height;

    if (!gmemBuffer || end > gmemBytes) return nil;
    if ((plan.target.desc.pitch % [device minimumLinearTextureAlignmentForPixelFormat:pixelFormat]) != 0u) return nil;

    MTLTextureDescriptor* descriptor = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:pixelFormat width:plan.target.desc.width
                                                                                          height:plan.target.desc.height mipmapped:NO];

    [descriptor setStorageMode:MTLStorageModeShared];
    [descriptor setUsage:MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead];

    id<MTLTexture> texture = [gmemBuffer newTextureWithDescriptor:descriptor offset:offset bytesPerRow:plan.target.desc.pitch];

    gmemTextures.emplace(key, texture);

    return texture;
}

struct TextureSources
{
    bool usedTexture[GpuMetalMsl::TEXTURE_SLOTS];
    bool usedSampler[GpuMetalMsl::SAMPLER_SLOTS];
    Types::U64 textureIova[GpuMetalMsl::TEXTURE_SLOTS];
    Types::U64 samplerOfTexture[GpuMetalMsl::TEXTURE_SLOTS];
    Types::U64 samplerIova[GpuMetalMsl::SAMPLER_SLOTS];
};

static Types::U64 BindlessIova(const GpuState::Setup& setup, Types::U32 base, Types::U32 index)
{
    const Types::U64 set = setup.bindlessBases[base % GpuExec::BINDLESS_SETS];
    const Types::U64 stride = (2ull << (set & 3ull)) * 4ull;

    return (set & ~3ull) + static_cast<Types::U64>(index) * stride;
}

static void UseSlot(TextureSources& sources, Types::U32 textureSlot, Types::U64 textureIova, Types::U32 samplerSlot, Types::U64 samplerIova)
{
    sources.usedTexture[textureSlot] = true;
    sources.usedSampler[samplerSlot] = true;
    sources.textureIova[textureSlot] = textureIova;
    sources.samplerOfTexture[textureSlot] = samplerIova;
    sources.samplerIova[samplerSlot] = samplerIova;
}

static bool FreeSlot(const bool* used, Types::U32 count, Types::U32& slot)
{
    for (slot = 0; slot < count; ++slot)
    {
        if (!used[slot]) return true;
    }

    return false;
}

static bool UsedTextures(const Ir3::Program& program, const GpuState::Setup& setup, TextureSources& sources, GpuMetalMsl::FragmentInterface& face)
{
    sources = {};

    for (const Ir3Isa::Instr& instr : program.decoded)
    {
        if (instr.cat != 5 || instr.s2enBindless) continue;
        const bool gather = instr.op == Ir3Isa::Op::Gather4r || instr.op == Ir3Isa::Op::Gather4g || instr.op == Ir3Isa::Op::Gather4b ||
                            instr.op == Ir3Isa::Op::Gather4a;

        if (instr.op != Ir3Isa::Op::Sam && instr.op != Ir3Isa::Op::Samb && instr.op != Ir3Isa::Op::Saml && instr.op != Ir3Isa::Op::Isam && !gather) continue;
        if (instr.tex >= GpuMetalMsl::TEXTURE_SLOTS || instr.samp >= GpuMetalMsl::SAMPLER_SLOTS) continue;

        UseSlot(sources, instr.tex, setup.psTextures + static_cast<Types::U64>(instr.tex) * 64ull, instr.samp,
                setup.psSamplers + static_cast<Types::U64>(instr.samp) * 16ull);
    }

    Ir3Msl::Bindings bindings;

    if (!Ir3Msl::AssignBindings(program, bindings)) return RefuseDraw("too many bindless textures", bindings.count);

    for (Types::U32 index = 0; index < bindings.count; ++index)
    {
        const Ir3Msl::Binding& binding = bindings.entries[index];

        UseSlot(sources, binding.textureSlot, BindlessIova(setup, binding.base, binding.texture), binding.samplerSlot,
                BindlessIova(setup, binding.samplerBase, binding.sampler));
    }

    for (Types::U32 index = 0; index < setup.prefetchCount && index < GpuMetalMsl::PREFETCH_SLOTS; ++index)
    {
        const GpuState::Prefetch& prefetch = setup.prefetches[index];
        Types::U32 textureSlot = prefetch.texture;
        Types::U32 samplerSlot = prefetch.sampler;

        if (prefetch.bindless)
        {
            if (!FreeSlot(sources.usedTexture, GpuMetalMsl::TEXTURE_SLOTS, textureSlot) ||
                !FreeSlot(sources.usedSampler, GpuMetalMsl::SAMPLER_SLOTS, samplerSlot))
            {
                return RefuseDraw("no free slot for a bindless prefetch", index);
            }

            UseSlot(sources, textureSlot, BindlessIova(setup, prefetch.texture, prefetch.textureIndex), samplerSlot,
                    BindlessIova(setup, prefetch.sampler, prefetch.samplerIndex));
        }
        else
        {
            if (textureSlot >= GpuMetalMsl::TEXTURE_SLOTS || samplerSlot >= GpuMetalMsl::SAMPLER_SLOTS) return RefuseDraw("prefetch slot", index);

            UseSlot(sources, textureSlot, setup.psTextures + static_cast<Types::U64>(textureSlot) * 64ull, samplerSlot,
                    setup.psSamplers + static_cast<Types::U64>(samplerSlot) * 16ull);
        }

        face.prefetchTexture[index] = textureSlot;
        face.prefetchSampler[index] = samplerSlot;
    }

    return true;
}

static bool BindUbos(const GpuMemory::Space& space, const GpuMetal::DrawRequest& request, GpuMetalMsl::FragmentInterface& face)
{
    for (Types::U32 slot = 0; slot < request.uboCount && slot < GpuMetalMsl::UBO_SLOTS; ++slot)
    {
        GpuMetalMsl::UboEntry& entry = face.ubos[slot];
        const Types::U64 address = request.uboAddress[slot];
        const Types::U64 size = request.uboSize[slot];

        entry = {};

        if (address == 0ull || size == 0ull) continue;

        const Types::U64 first = address & ~GpuMemory::PAGE_OFFSET_MASK;
        const Types::U64 end = AlignUp(address + size, GpuMemory::PAGE_BYTES);
        const Types::U64 count = (end - first) / GpuMemory::PAGE_BYTES;

        if (count > 0x10000ull) return RefuseDraw("uniform buffer too large", size);

        Types::U32 index = 0;

        if (!MapPages(space, first, static_cast<Types::U32>(count), false, index)) return RefuseDraw("uniform buffer pages", address);

        entry.addressLow = static_cast<Types::U32>(address);
        entry.addressHigh = static_cast<Types::U32>(address >> 32);
        entry.pageBaseLow = static_cast<Types::U32>(first);
        entry.pageBaseHigh = static_cast<Types::U32>(first >> 32);
        entry.size = static_cast<Types::U32>(std::min<Types::U64>(size, 0xFFFFFFFFull));
        entry.pageIndex = index;
        entry.pageCount = static_cast<Types::U32>(count);
        entry.valid = 1u;
    }

    return true;
}

static bool PendingGpuWrites(Types::U64 iova, Types::U64 bytes);

struct DecodedTexture
{
    Types::U64 hash;
    Types::U32 checkedSubmission;
    Types::U64 checkedGeneration;
    id<MTLBuffer> buffer;
    Types::U64 bytes;
    Types::U64 layerStride;
    Types::U64 levelOffset[GpuTexture::MAX_LEVELS];
    Types::U32 levelPitch[GpuTexture::MAX_LEVELS];
};

static std::unordered_map<Types::U64, DecodedTexture> decodedTextures;
static std::atomic<Types::U64> decodedBytes{0};

static Types::U64 HashWords(const std::vector<Types::U8>& data, Types::U64 hash)
{
    const Types::U64 words = data.size() / 8u;

    for (Types::U64 index = 0; index < words; ++index)
    {
        Types::U64 word = 0;

        std::memcpy(&word, data.data() + index * 8u, 8u);
        hash = (hash ^ word) * 0x100000001B3ull;
    }

    for (Types::U64 index = words * 8u; index < data.size(); ++index) hash = (hash ^ data[index]) * 0x100000001B3ull;

    return hash;
}

static void EvictDecoded(Types::U32 submission, Types::U64 needed)
{
    if (decodedBytes + needed <= GpuMetal::DECODED_TEXTURE_BUDGET) return;

    std::vector<std::pair<Types::U32, Types::U64>> candidates;

    for (const auto& entry : decodedTextures)
    {
        if (entry.second.buffer != nil && entry.second.checkedSubmission != submission)
            candidates.emplace_back(entry.second.checkedSubmission, entry.first);
    }

    std::sort(candidates.begin(), candidates.end());

    for (const auto& candidate : candidates)
    {
        if (decodedBytes + needed <= GpuMetal::DECODED_TEXTURE_BUDGET) break;

        const auto entry = decodedTextures.find(candidate.second);
        decodedBytes -= entry->second.bytes;
        [entry->second.buffer release];
        decodedTextures.erase(entry);
    }
}

static const DecodedTexture* DecodedFor(GpuTexture::Bound& bound, Types::U32 submission)
{
    const Surface::Desc& base = bound.descriptor.desc;
    const Types::U64 key = Mix(Mix(Mix(base.address, base.format), static_cast<Types::U64>(base.width) | (static_cast<Types::U64>(base.height) << 32)),
                               bound.levelCount | (bound.descriptor.srgb ? 0x100u : 0u) | (static_cast<Types::U64>(bound.layers) << 16));
    const Types::U32 layers = std::max(bound.layers, 1u);
    const Surface::View& lastLevel = bound.levels[bound.levelCount - 1u].view;
    const Types::U64 span = lastLevel.desc.address + SurfaceBytes(lastLevel) - base.address + static_cast<Types::U64>(layers - 1u) * bound.descriptor.arrayPitch;
    const Types::U64 generation = GpuMemory::WriteGeneration() + LastWritten(base.address, span);

    if (PendingGpuWrites(base.address, span)) return nullptr;

    DecodedTexture& entry = decodedTextures[key];

    if (entry.buffer != nil && entry.checkedSubmission == submission && entry.checkedGeneration == generation) return &entry;

    std::vector<std::vector<Types::U8>> blocks(static_cast<std::size_t>(bound.levelCount) * layers);
    Types::U64 hash = 0xCBF29CE484222325ull;
    Types::U64 layerStride = 0;

    for (Types::U32 level = 0; level < bound.levelCount; ++level)
    {
        layerStride += AlignUp(static_cast<Types::U64>(bound.levels[level].width) * bound.levels[level].height * 8ull, GpuMemory::PAGE_BYTES);
    }

    for (Types::U32 layer = 0; layer < layers; ++layer)
    {
        for (Types::U32 level = 0; level < bound.levelCount; ++level)
        {
            Surface::View view = bound.levels[level].view;
            const Types::U32 width = view.desc.width;
            const Types::U32 height = view.desc.height;
            std::vector<Types::U8>& data = blocks[static_cast<std::size_t>(layer) * bound.levelCount + level];

            view.desc.address += static_cast<Types::U64>(layer) * bound.descriptor.arrayPitch;
            data.resize(static_cast<std::size_t>(width) * height * Astc::BLOCK_BYTES);

            if (!Types::IsOk(Surface::ReadPixels(view, 0u, 0u, width, height, data.data(), static_cast<Types::U64>(width) * Astc::BLOCK_BYTES)))
            {
                return nullptr;
            }

            hash = HashWords(data, hash);
        }
    }

    const Types::U64 total = layerStride * layers;

    if (entry.buffer != nil && entry.hash == hash)
    {
        entry.checkedSubmission = submission;
        entry.checkedGeneration = generation;

        return &entry;
    }

    if (entry.buffer != nil)
    {
        decodedBytes -= entry.bytes;
        [entry.buffer release];
        entry.buffer = nil;
    }

    entry.checkedSubmission = submission;
    EvictDecoded(submission, total);
    if (decodedBytes + total > GpuMetal::DECODED_TEXTURE_BUDGET) return nullptr;

    entry.buffer = [device newBufferWithLength:total options:MTLResourceStorageModeShared];

    if (entry.buffer == nil) return nullptr;

    entry.bytes = total;
    entry.layerStride = layerStride;
    decodedBytes += total;

    Types::U8* contents = static_cast<Types::U8*>([entry.buffer contents]);
    Types::U16 texels[GpuTexture::MAX_BLOCK_TEXELS][4];
    Types::U64 levelStart = 0;

    for (Types::U32 level = 0; level < bound.levelCount; ++level)
    {
        entry.levelOffset[level] = levelStart;
        entry.levelPitch[level] = bound.levels[level].width * 8u;
        levelStart += AlignUp(static_cast<Types::U64>(bound.levels[level].width) * bound.levels[level].height * 8ull, GpuMemory::PAGE_BYTES);
    }

    for (Types::U32 index = 0; index < blocks.size(); ++index)
    {
        const Types::U32 layer = index / bound.levelCount;
        const Types::U32 level = index % bound.levelCount;
        const Types::U32 width = bound.levels[level].width;
        const Types::U32 height = bound.levels[level].height;
        const Types::U32 blocksX = bound.levels[level].view.desc.width;
        const Types::U32 blocksY = bound.levels[level].view.desc.height;
        const Types::U64 offset = static_cast<Types::U64>(layer) * layerStride + entry.levelOffset[level];

        for (Types::U32 blockY = 0; blockY < blocksY; ++blockY)
        {
            for (Types::U32 blockX = 0; blockX < blocksX; ++blockX)
            {
                const Types::U8* block = blocks[index].data() + (static_cast<std::size_t>(blockY) * blocksX + blockX) * Astc::BLOCK_BYTES;

                Astc::DecodeBlock(block, bound.blockWidth, bound.blockHeight, bound.descriptor.srgb, texels);

                for (Types::U32 row = 0; row < bound.blockHeight; ++row)
                {
                    const Types::U32 y = blockY * bound.blockHeight + row;

                    if (y >= height) break;

                    for (Types::U32 column = 0; column < bound.blockWidth; ++column)
                    {
                        const Types::U32 x = blockX * bound.blockWidth + column;

                        if (x >= width) break;

                        std::memcpy(contents + offset + static_cast<Types::U64>(y) * entry.levelPitch[level] + static_cast<Types::U64>(x) * 8u,
                                    texels[row * bound.blockWidth + column], 8u);
                    }
                }
            }
        }
    }

    entry.hash = hash;
    entry.checkedSubmission = submission;
    entry.checkedGeneration = generation;

    return &entry;
}

static bool DecodedLayout(const DecodedTexture& decoded, Types::U32 level, GpuMetalMsl::SurfaceLayout& layout)
{
    const Types::U64 count = decoded.bytes / GpuMemory::PAGE_BYTES;
    const Types::U64 key = [decoded.buffer gpuAddress] ^ (count << 48) ^ DECODED_PAGE_KEY;
    const auto cached = pageRanges.find(key);
    Types::U64 offset = 0;

    if (cached != pageRanges.end())
    {
        offset = static_cast<Types::U64>(cached->second.index) * 8ull;
    }
    else
    {
        if (!Upload(count * 8ull, 8ull, offset)) return false;

        Types::U64* entries = reinterpret_cast<Types::U64*>(static_cast<Types::U8*>([uploadBuffer contents]) + offset);

        for (Types::U64 page = 0; page < count; ++page) entries[page] = [decoded.buffer gpuAddress] + page * GpuMemory::PAGE_BYTES;

        pageRanges.emplace(key, PageRange{ static_cast<Types::U32>(offset / 8ull), static_cast<Types::U32>(count) });
    }

    UseResource(decoded.buffer);

    layout = {};
    layout.address = decoded.levelOffset[level];
    layout.pageBase = 0ull;
    layout.pageCount = static_cast<Types::U32>(count);
    layout.pageIndex = static_cast<Types::U32>(offset / 8ull);
    layout.pitch = decoded.levelPitch[level];
    layout.bytesPerPixel = 8u;
    layout.blockWidth = 1u;
    layout.blockHeight = 1u;

    return true;
}

static bool ExtendLayers(const GpuMemory::Space& space, Types::U32 layers, Types::U64 arrayPitch, GpuMetalMsl::SurfaceLayout& layout)
{
    if (layers <= 1u) return true;

    const Types::U64 layerEnd = layout.pageBase + static_cast<Types::U64>(layout.pageCount) * GpuMemory::PAGE_BYTES;
    const Types::U64 end = AlignUp(layerEnd + static_cast<Types::U64>(layers - 1u) * arrayPitch, GpuMemory::PAGE_BYTES);
    const Types::U64 count = (end - layout.pageBase) / GpuMemory::PAGE_BYTES;

    if (count > 0x100000ull) return false;
    if (!SettleOverlaps(layout.pageBase, end - layout.pageBase, nullptr)) return false;
    if (!MapPages(space, layout.pageBase, static_cast<Types::U32>(count), false, layout.pageIndex)) return false;

    layout.pageCount = static_cast<Types::U32>(count);

    return true;
}

struct NativeTexture
{
    id<MTLTexture> texture;
    Types::U64 bytes;
    Types::U64 hash;
    bool valid;
    Types::U32 checkedSubmission;
    Types::U64 checkedMetal;
    Types::U64 refreshedMetal;
    Types::U32 lastSubmission;
};

struct NativeCopy
{
    Types::U64 offset;
    Types::U32 pitch;
    Types::U32 width;
    Types::U32 height;
    Types::U32 level;
    Types::U32 layer;
};

static std::unordered_map<Types::U64, NativeTexture> nativeTextures;
static std::vector<id<MTLBuffer>> transientBuffers;

static id<MTLBuffer> TransientBuffer(Types::U64 bytes)
{
    return [device newBufferWithLength:std::max<Types::U64>(bytes, 16u) options:MTLResourceStorageModeShared];
}

static void RetireTransient(id<MTLBuffer> buffer)
{
    transientBuffers.push_back(buffer);
}
static std::unordered_map<Types::U64, id<MTLSamplerState>> samplerStates;
static std::atomic<Types::U64> nativeBytes{0};

static bool NativePixelFormat(Types::U32 format, bool srgb, MTLPixelFormat& pixelFormat)
{
    struct Mapping
    {
        Types::U32 format;
        MTLPixelFormat linear;
        MTLPixelFormat srgb;
    };

    static const Mapping MAPPINGS[] = {
        { Surface::FMT6_8_8_8_8_UNORM, MTLPixelFormatRGBA8Unorm, MTLPixelFormatRGBA8Unorm_sRGB },
        { Surface::FMT6_8_8_8_X8_UNORM, MTLPixelFormatRGBA8Unorm, MTLPixelFormatRGBA8Unorm_sRGB },
        { Surface::FMT6_8_8_8_8_SNORM, MTLPixelFormatRGBA8Snorm, MTLPixelFormatInvalid },
        { Surface::FMT6_10_10_10_2_UNORM, MTLPixelFormatRGB10A2Unorm, MTLPixelFormatInvalid },
        { Surface::FMT6_10_10_10_2_UNORM_DEST, MTLPixelFormatRGB10A2Unorm, MTLPixelFormatInvalid },
        { Surface::FMT6_8_UNORM, MTLPixelFormatR8Unorm, MTLPixelFormatR8Unorm_sRGB },
        { Surface::FMT6_8_8_UNORM, MTLPixelFormatRG8Unorm, MTLPixelFormatRG8Unorm_sRGB },
        { Surface::FMT6_A8_UNORM, MTLPixelFormatA8Unorm, MTLPixelFormatInvalid },
        { Surface::FMT6_16_UNORM, MTLPixelFormatR16Unorm, MTLPixelFormatInvalid },
        { Surface::FMT6_16_16_UNORM, MTLPixelFormatRG16Unorm, MTLPixelFormatInvalid },
        { Surface::FMT6_16_16_16_16_UNORM, MTLPixelFormatRGBA16Unorm, MTLPixelFormatInvalid },
        { Surface::FMT6_16_FLOAT, MTLPixelFormatR16Float, MTLPixelFormatInvalid },
        { Surface::FMT6_16_16_FLOAT, MTLPixelFormatRG16Float, MTLPixelFormatInvalid },
        { Surface::FMT6_16_16_16_16_FLOAT, MTLPixelFormatRGBA16Float, MTLPixelFormatInvalid },
        { Surface::FMT6_11_11_10_FLOAT, MTLPixelFormatRG11B10Float, MTLPixelFormatInvalid },
        { Surface::FMT6_32_FLOAT, MTLPixelFormatR32Float, MTLPixelFormatInvalid },
        { Surface::FMT6_32_32_FLOAT, MTLPixelFormatRG32Float, MTLPixelFormatInvalid },
        { Surface::FMT6_32_32_32_32_FLOAT, MTLPixelFormatRGBA32Float, MTLPixelFormatInvalid },
        { Surface::FMT6_Z24_UNORM_S8_UINT, MTLPixelFormatRGBA8Unorm, MTLPixelFormatInvalid },
    };

    for (const Mapping& mapping : MAPPINGS)
    {
        if (mapping.format != format) continue;

        const bool wideFloat = format == Surface::FMT6_32_FLOAT || format == Surface::FMT6_32_32_FLOAT || format == Surface::FMT6_32_32_32_32_FLOAT;

        if (wideFloat && ![device supports32BitFloatFiltering]) return false;

        pixelFormat = srgb ? mapping.srgb : mapping.linear;

        return pixelFormat != MTLPixelFormatInvalid;
    }

    return false;
}

static Types::U64 HashGuest(const GpuMemory::Space& space, Types::U64 address, Types::U64 bytes)
{
    Types::U64 lanes[4] = { 0x9E3779B97F4A7C15ull, 0xC2B2AE3D27D4EB4Full, 0x165667B19E3779F9ull, 0x27D4EB2F165667C5ull };
    Types::U64 cursor = address;
    const Types::U64 end = address + bytes;

    while (cursor < end)
    {
        const Types::U64 page = cursor & ~GpuMemory::PAGE_OFFSET_MASK;
        const Types::U64 chunkEnd = std::min(page + GpuMemory::PAGE_BYTES, end);
        const Types::U8* host = space.page(space.opaque, page, false);

        if (host == nullptr)
        {
            lanes[0] = (lanes[0] ^ page) * NATIVE_HASH_PRIME;
            cursor = chunkEnd;

            continue;
        }

        const Types::U8* data = host + (cursor - page);
        const Types::U64 length = chunkEnd - cursor;
        Types::U64 offset = 0;

        for (; offset + 32u <= length; offset += 32u)
        {
            for (Types::U32 lane = 0; lane < 4u; ++lane)
            {
                Types::U64 word = 0;

                std::memcpy(&word, data + offset + lane * 8u, 8u);
                lanes[lane] = ((lanes[lane] ^ word) * NATIVE_HASH_PRIME) ^ (lanes[lane] >> 29);
            }
        }

        for (; offset < length; ++offset) lanes[3] = (lanes[3] ^ data[offset]) * NATIVE_HASH_PRIME;

        cursor = chunkEnd;
    }

    return Mix(Mix(Mix(lanes[0], lanes[1]), lanes[2]), lanes[3]) ^ bytes;
}

static bool LinearLayout(id<MTLBuffer> buffer, Types::U64 offset, Types::U32 pitch, Types::U32 bytesPerPixel, Types::U32 height,
                         GpuMetalMsl::SurfaceLayout& layout)
{
    const Types::U64 first = offset & ~GpuMemory::PAGE_OFFSET_MASK;
    const Types::U64 end = AlignUp(offset + static_cast<Types::U64>(pitch) * height, GpuMemory::PAGE_BYTES);
    const Types::U64 count = (end - first) / GpuMemory::PAGE_BYTES;
    Types::U64 entriesOffset = 0;

    if (!Upload(count * 8ull, 8ull, entriesOffset)) return false;

    Types::U64* entries = reinterpret_cast<Types::U64*>(static_cast<Types::U8*>([uploadBuffer contents]) + entriesOffset);

    for (Types::U64 page = 0; page < count; ++page) entries[page] = [buffer gpuAddress] + first + page * GpuMemory::PAGE_BYTES;

    UseResource(buffer);

    layout = {};
    layout.address = offset;
    layout.pageBase = first;
    layout.pageCount = static_cast<Types::U32>(count);
    layout.pageIndex = static_cast<Types::U32>(entriesOffset / 8ull);
    layout.pitch = pitch;
    layout.bytesPerPixel = bytesPerPixel;
    layout.tiled = 0u;
    layout.blockWidth = 1u;
    layout.blockHeight = 1u;

    return true;
}

static void EncodeNativeCopies(id<MTLBuffer> source, id<MTLTexture> texture, const std::vector<NativeCopy>& copies)
{
    EnsureCommandBuffer();
    ClosePass();

    id<MTLBlitCommandEncoder> blit = [commandBuffer blitCommandEncoder];

    [blit waitForFence:orderFence];

    const bool volume = [texture textureType] == MTLTextureType3D;

    for (const NativeCopy& copy : copies)
    {
        [blit copyFromBuffer:source sourceOffset:copy.offset sourceBytesPerRow:copy.pitch
            sourceBytesPerImage:volume ? static_cast<NSUInteger>(copy.pitch) * copy.height : 0u sourceSize:MTLSizeMake(copy.width, copy.height, 1)
                      toTexture:texture destinationSlice:volume ? 0u : copy.layer destinationLevel:copy.level
              destinationOrigin:MTLOriginMake(0, 0, volume ? copy.layer : 0u)];
    }

    [blit updateFence:orderFence];
    [blit endEncoding];
}

static Types::U64 LinearBytes(const GpuTexture::Bound& bound, Types::U32 bytesPerPixel)
{
    Types::U64 bytes = 0;

    for (Types::U32 level = 0; level < bound.levelCount; ++level)
    {
        bytes += AlignUp(static_cast<Types::U64>(bound.levels[level].width) * bound.levels[level].height * bytesPerPixel, NATIVE_COPY_ALIGNMENT);
    }

    return bytes * std::max(bound.layers, 1u);
}

static bool RefreshFromGuest(const GpuMemory::Space& space, const GpuTexture::Bound& bound, NativeTexture& entry, Types::U32 bytesPerPixel)
{
    const Types::U32 layers = std::max(bound.layers, 1u);
    std::vector<NativeCopy> copies;
    Types::U64 offset = 0;
    for (Types::U32 level = 0; level < bound.levelCount; ++level)
    {
        if (!SettleView(bound.levels[level].view)) return false;
    }

    id<MTLBuffer> staging = TransientBuffer(LinearBytes(bound, bytesPerPixel));

    if (!staging) return false;

    for (Types::U32 layer = 0; layer < layers; ++layer)
    {
        for (Types::U32 level = 0; level < bound.levelCount; ++level)
        {
            Surface::View view = bound.levels[level].view;
            const Types::U32 width = bound.levels[level].width;
            const Types::U32 height = bound.levels[level].height;
            const Types::U32 pitch = width * bytesPerPixel;
            GpuMetalMsl::SurfaceLayout guest;
            GpuMetalMsl::SurfaceLayout linear;

            view.desc.address += static_cast<Types::U64>(layer) * bound.descriptor.arrayPitch;

            if (view.bytesPerPixel != bytesPerPixel || !Layout(space, view, false, guest) ||
                !LinearLayout(staging, offset, pitch, bytesPerPixel, height, linear) || !EncodeCopy(guest, linear, 0u, 0u, width, height))
            {
                RetireTransient(staging);

                return false;
            }

            copies.push_back(NativeCopy{ offset, pitch, width, height, level, layer });
            offset += AlignUp(static_cast<Types::U64>(pitch) * height, NATIVE_COPY_ALIGNMENT);
        }
    }

    EncodeNativeCopies(staging, entry.texture, copies);
    RetireTransient(staging);

    return true;
}

static bool RefreshFromDecoded(const GpuTexture::Bound& bound, const DecodedTexture& decoded, NativeTexture& entry)
{
    const Types::U32 layers = std::max(bound.layers, 1u);
    std::vector<NativeCopy> copies;

    if (!bound.descriptor.srgb)
    {
        for (Types::U32 layer = 0; layer < layers; ++layer)
        {
            for (Types::U32 level = 0; level < bound.levelCount; ++level)
            {
                const Types::U64 offset = static_cast<Types::U64>(layer) * decoded.layerStride + decoded.levelOffset[level];

                copies.push_back(NativeCopy{ offset, decoded.levelPitch[level], bound.levels[level].width, bound.levels[level].height, level, layer });
            }
        }

        EncodeNativeCopies(decoded.buffer, entry.texture, copies);

        return true;
    }

    id<MTLBuffer> staging = TransientBuffer(LinearBytes(bound, 4u));

    if (!staging) return false;

    const Types::U8* source = static_cast<const Types::U8*>([decoded.buffer contents]);
    Types::U8* target = static_cast<Types::U8*>([staging contents]);
    Types::U64 offset = 0;

    for (Types::U32 layer = 0; layer < layers; ++layer)
    {
        for (Types::U32 level = 0; level < bound.levelCount; ++level)
        {
            const Types::U32 width = bound.levels[level].width;
            const Types::U32 height = bound.levels[level].height;
            const Types::U64 base = static_cast<Types::U64>(layer) * decoded.layerStride + decoded.levelOffset[level];

            for (Types::U32 y = 0; y < height; ++y)
            {
                const Types::U8* row = source + base + static_cast<Types::U64>(y) * decoded.levelPitch[level];
                Types::U8* out = target + offset + static_cast<Types::U64>(y) * width * 4u;

                for (Types::U32 value = 0; value < width * 4u; ++value) out[value] = row[value * 2u + 1u];
            }

            copies.push_back(NativeCopy{ offset, width * 4u, width, height, level, layer });
            offset += AlignUp(static_cast<Types::U64>(width) * height * 4u, NATIVE_COPY_ALIGNMENT);
        }
    }

    EncodeNativeCopies(staging, entry.texture, copies);
    RetireTransient(staging);

    return true;
}

static void EvictNative(Types::U32 submission, Types::U64 needed)
{
    if (nativeBytes + needed <= GpuMetal::NATIVE_TEXTURE_BUDGET) return;

    std::vector<std::pair<Types::U32, Types::U64>> candidates;

    for (const auto& entry : nativeTextures)
    {
        if (entry.second.lastSubmission != submission) candidates.emplace_back(entry.second.lastSubmission, entry.first);
    }

    std::sort(candidates.begin(), candidates.end());

    for (const auto& candidate : candidates)
    {
        if (nativeBytes + needed <= GpuMetal::NATIVE_TEXTURE_BUDGET) break;

        const auto entry = nativeTextures.find(candidate.second);
        nativeBytes -= entry->second.bytes;
        [entry->second.texture release];
        nativeTextures.erase(entry);
    }
}

static bool SameMapping(const Surface::View& left, const Surface::View& right)
{
    return left.desc.address == right.desc.address && left.desc.pitch == right.desc.pitch && left.desc.tileMode == right.desc.tileMode &&
           left.desc.ubwc == right.desc.ubwc && left.bytesPerPixel == right.bytesPerPixel && left.blockWidth == right.blockWidth &&
           left.blockHeight == right.blockHeight && left.macrotileStride == right.macrotileStride && left.bankMask == right.bankMask &&
           left.bankShift == right.bankShift && left.desc.bank.macrotile8Channel == right.desc.bank.macrotile8Channel && !left.splitChannels &&
           !right.splitChannels;
}

static const StagedTarget* RenderedSource(const GpuTexture::Bound& bound)
{
    if (bound.gmem || bound.buffer || bound.compressed || bound.volume || bound.cube || bound.levelCount != 1u || bound.layers > 1u) return nullptr;

    for (const StagedTarget& target : staged)
    {
        if (!target.loaded || !SameMapping(target.view, bound.view)) continue;
        if (bound.view.desc.width > target.width || bound.view.desc.height > target.height) continue;

        return &target;
    }

    return nullptr;
}

static id<MTLTexture> NativeTextureFor(const GpuMemory::Space& space, const GpuTexture::Bound& bound, const DecodedTexture* decoded,
                                       const StagedTarget* rendered, Types::U32 submission)
{
    if (bound.gmem || bound.buffer || bound.levelCount == 0u || (bound.compressed && decoded == nullptr)) return nil;
    if (bound.volume && bound.levelCount != 1u) return nil;

    const Surface::Desc& base = bound.descriptor.desc;
    const bool srgb = bound.descriptor.srgb;
    MTLPixelFormat pixelFormat = MTLPixelFormatInvalid;
    Types::U32 bytesPerPixel = 0u;

    if (bound.compressed)
    {
        pixelFormat = srgb ? MTLPixelFormatRGBA8Unorm_sRGB : MTLPixelFormatRGBA16Unorm;
        bytesPerPixel = srgb ? 4u : 8u;
    }
    else
    {
        if (!NativePixelFormat(base.format, srgb, pixelFormat)) return nil;

        bytesPerPixel = Surface::BytesPerPixel(base.format);
    }

    const Types::U32 layers = std::max(bound.layers, 1u);
    Types::U64 key = Mix(Mix(base.address, base.format | (srgb ? 0x100u : 0u) | (bound.compressed ? 0x200u : 0u)),
                         static_cast<Types::U64>(base.width) | (static_cast<Types::U64>(base.height) << 32));

    key = Mix(Mix(key, bound.levelCount | (static_cast<Types::U64>(layers) << 16) | (bound.volume ? NATIVE_VOLUME_KEY : 0u)),
              bound.descriptor.arrayPitch);
    key = Mix(key, (static_cast<Types::U64>(base.pitch) << 8) | (base.tileMode << 4) | (base.ubwc ? 1u : 0u));

    NativeTexture& entry = nativeTextures[key];

    entry.lastSubmission = submission;

    if (!entry.texture)
    {
        const Types::U64 bytes = LinearBytes(bound, bytesPerPixel);

        EvictNative(submission, bytes);
        if (nativeBytes + bytes > GpuMetal::NATIVE_TEXTURE_BUDGET) return nil;

        MTLTextureDescriptor* descriptor = [[MTLTextureDescriptor alloc] init];

        [descriptor setTextureType:bound.volume ? MTLTextureType3D : MTLTextureType2DArray];
        [descriptor setPixelFormat:pixelFormat];
        [descriptor setWidth:base.width];
        [descriptor setHeight:base.height];

        if (bound.volume) [descriptor setDepth:layers];
        else [descriptor setArrayLength:layers];

        [descriptor setMipmapLevelCount:bound.levelCount];
        [descriptor setStorageMode:MTLStorageModePrivate];
        [descriptor setUsage:MTLTextureUsageShaderRead];

        entry.texture = [device newTextureWithDescriptor:descriptor];
        [descriptor release];

        if (!entry.texture)
        {
            nativeTextures.erase(key);

            return nil;
        }

        entry.bytes = bytes;
        entry.valid = false;
        nativeBytes += bytes;
    }

    if (rendered != nullptr)
    {
        EncodeNativeCopies(rendered->buffer, entry.texture, { NativeCopy{ 0u, rendered->pitch, base.width, base.height, 0u, 0u } });

        entry.valid = true;
        entry.hash = 0u;
        entry.checkedSubmission = NATIVE_UNCHECKED;
        entry.refreshedMetal = metalWriteGeneration;

        return entry.texture;
    }

    if (bound.compressed)
    {
        if (entry.valid && entry.hash == decoded->hash) return entry.texture;
        if (!RefreshFromDecoded(bound, *decoded, entry)) return nil;

        entry.valid = true;
        entry.hash = decoded->hash;

        return entry.texture;
    }

    const Surface::View& lastLevel = bound.levels[bound.levelCount - 1u].view;
    const Types::U64 span = lastLevel.desc.address + SurfaceBytes(lastLevel) - base.address + static_cast<Types::U64>(layers - 1u) * bound.descriptor.arrayPitch;

    const Types::U64 lastWritten = LastWritten(base.address, span);

    if (PendingGpuWrites(base.address, span))
    {
        if (entry.valid && entry.refreshedMetal >= lastWritten) return entry.texture;
        if (!RefreshFromGuest(space, bound, entry, bytesPerPixel)) return nil;

        entry.valid = true;
        entry.hash = 0u;
        entry.checkedSubmission = NATIVE_UNCHECKED;
        entry.refreshedMetal = metalWriteGeneration;

        return entry.texture;
    }

    if (entry.valid && entry.checkedSubmission == submission && entry.checkedMetal >= lastWritten) return entry.texture;

    const Types::U64 hash = HashGuest(space, base.address, span);

    if (!entry.valid || hash != entry.hash)
    {
        if (!RefreshFromGuest(space, bound, entry, bytesPerPixel)) return nil;
    }

    entry.valid = true;
    entry.hash = hash;
    entry.checkedSubmission = submission;
    entry.checkedMetal = metalWriteGeneration;
    entry.refreshedMetal = metalWriteGeneration;

    return entry.texture;
}

static bool AstcPixelFormat(Types::U32 blockWidth, Types::U32 blockHeight, bool srgb, MTLPixelFormat& pixelFormat)
{
    struct Mapping
    {
        Types::U32 width;
        Types::U32 height;
        MTLPixelFormat linear;
        MTLPixelFormat srgb;
    };

    static const Mapping MAPPINGS[] = {
        { 4u, 4u, MTLPixelFormatASTC_4x4_LDR, MTLPixelFormatASTC_4x4_sRGB },
        { 5u, 4u, MTLPixelFormatASTC_5x4_LDR, MTLPixelFormatASTC_5x4_sRGB },
        { 5u, 5u, MTLPixelFormatASTC_5x5_LDR, MTLPixelFormatASTC_5x5_sRGB },
        { 6u, 5u, MTLPixelFormatASTC_6x5_LDR, MTLPixelFormatASTC_6x5_sRGB },
        { 6u, 6u, MTLPixelFormatASTC_6x6_LDR, MTLPixelFormatASTC_6x6_sRGB },
        { 8u, 5u, MTLPixelFormatASTC_8x5_LDR, MTLPixelFormatASTC_8x5_sRGB },
        { 8u, 6u, MTLPixelFormatASTC_8x6_LDR, MTLPixelFormatASTC_8x6_sRGB },
        { 8u, 8u, MTLPixelFormatASTC_8x8_LDR, MTLPixelFormatASTC_8x8_sRGB },
        { 10u, 5u, MTLPixelFormatASTC_10x5_LDR, MTLPixelFormatASTC_10x5_sRGB },
        { 10u, 6u, MTLPixelFormatASTC_10x6_LDR, MTLPixelFormatASTC_10x6_sRGB },
        { 10u, 8u, MTLPixelFormatASTC_10x8_LDR, MTLPixelFormatASTC_10x8_sRGB },
        { 10u, 10u, MTLPixelFormatASTC_10x10_LDR, MTLPixelFormatASTC_10x10_sRGB },
        { 12u, 10u, MTLPixelFormatASTC_12x10_LDR, MTLPixelFormatASTC_12x10_sRGB },
        { 12u, 12u, MTLPixelFormatASTC_12x12_LDR, MTLPixelFormatASTC_12x12_sRGB },
    };

    for (const Mapping& mapping : MAPPINGS)
    {
        if (mapping.width != blockWidth || mapping.height != blockHeight) continue;

        pixelFormat = srgb ? mapping.srgb : mapping.linear;

        return true;
    }

    return false;
}

static id<MTLTexture> NativeAstcFor(const GpuTexture::Bound& bound, Types::U32 submission)
{
    const Surface::Desc& base = bound.descriptor.desc;
    MTLPixelFormat pixelFormat = MTLPixelFormatInvalid;

    if (bound.gmem || bound.volume || bound.levelCount == 0u) return nil;
    if (!AstcPixelFormat(bound.blockWidth, bound.blockHeight, bound.descriptor.srgb, pixelFormat)) return nil;

    const Types::U32 layers = std::max(bound.layers, 1u);
    const Surface::View& lastLevel = bound.levels[bound.levelCount - 1u].view;
    const Types::U64 span = lastLevel.desc.address + SurfaceBytes(lastLevel) - base.address + static_cast<Types::U64>(layers - 1u) * bound.descriptor.arrayPitch;

    if (PendingGpuWrites(base.address, span)) return nil;

    Types::U64 key = Mix(Mix(base.address, base.format | NATIVE_ASTC_KEY | (bound.descriptor.srgb ? 0x100u : 0u)),
                         static_cast<Types::U64>(base.width) | (static_cast<Types::U64>(base.height) << 32));

    key = Mix(Mix(key, bound.levelCount | (static_cast<Types::U64>(layers) << 16)), bound.descriptor.arrayPitch);

    NativeTexture& entry = nativeTextures[key];

    entry.lastSubmission = submission;

    if (entry.texture && entry.valid && entry.checkedSubmission == submission && entry.checkedMetal >= LastWritten(base.address, span)) return entry.texture;

    Types::U64 total = 0;

    for (Types::U32 level = 0; level < bound.levelCount; ++level)
    {
        const Surface::View& view = bound.levels[level].view;

        total += AlignUp(static_cast<Types::U64>(view.desc.width) * view.desc.height * Astc::BLOCK_BYTES, NATIVE_COPY_ALIGNMENT);
    }

    total *= layers;

    if (!entry.texture)
    {
        EvictNative(submission, total);
        if (nativeBytes + total > GpuMetal::NATIVE_TEXTURE_BUDGET) return nil;

        MTLTextureDescriptor* descriptor = [[MTLTextureDescriptor alloc] init];

        [descriptor setTextureType:MTLTextureType2DArray];
        [descriptor setPixelFormat:pixelFormat];
        [descriptor setWidth:base.width];
        [descriptor setHeight:base.height];
        [descriptor setArrayLength:layers];
        [descriptor setMipmapLevelCount:bound.levelCount];
        [descriptor setStorageMode:MTLStorageModePrivate];
        [descriptor setUsage:MTLTextureUsageShaderRead];

        entry.texture = [device newTextureWithDescriptor:descriptor];
        [descriptor release];

        if (!entry.texture)
        {
            nativeTextures.erase(key);

            return nil;
        }

        entry.bytes = total;
        entry.valid = false;
        nativeBytes += entry.bytes;
    }

    std::vector<NativeCopy> copies;
    std::vector<Types::U8> blocks;
    std::vector<Types::U8> packed(total);
    Types::U64 hash = 0xCBF29CE484222325ull;
    Types::U64 offset = 0;

    for (Types::U32 layer = 0; layer < layers; ++layer)
    {
        for (Types::U32 level = 0; level < bound.levelCount; ++level)
        {
            Surface::View view = bound.levels[level].view;
            const Types::U32 blocksX = view.desc.width;
            const Types::U32 blocksY = view.desc.height;
            const Types::U32 pitch = blocksX * Astc::BLOCK_BYTES;

            view.desc.address += static_cast<Types::U64>(layer) * bound.descriptor.arrayPitch;
            blocks.resize(static_cast<std::size_t>(pitch) * blocksY);

            if (!Types::IsOk(Surface::ReadPixels(view, 0u, 0u, blocksX, blocksY, blocks.data(), pitch))) return nil;

            hash = HashWords(blocks, hash);
            copies.push_back(NativeCopy{ offset, pitch, bound.levels[level].width, bound.levels[level].height, level, layer });

            if (offset + blocks.size() <= total) std::memcpy(packed.data() + offset, blocks.data(), blocks.size());

            offset += AlignUp(static_cast<Types::U64>(blocks.size()), NATIVE_COPY_ALIGNMENT);
        }
    }

    if (!entry.valid || hash != entry.hash)
    {
        id<MTLBuffer> staging = TransientBuffer(total);

        if (!staging) return nil;

        std::memcpy([staging contents], packed.data(), total);
        EncodeNativeCopies(staging, entry.texture, copies);
        RetireTransient(staging);
    }

    entry.valid = true;
    entry.hash = hash;
    entry.checkedSubmission = submission;
    entry.checkedMetal = metalWriteGeneration;

    return entry.texture;
}

static id<MTLTexture> NativePlanarFor(const GpuTexture::Bound& bound, Types::U32 submission)
{
    const Surface::Desc& base = bound.descriptor.desc;
    const Surface::View& chromaView = bound.chroma;
    const Types::U64 first = std::min(bound.levels[0].view.desc.flagAddress != 0u ? bound.levels[0].view.desc.flagAddress : base.address, base.address);
    const Types::U64 span = chromaView.desc.address + SurfaceBytes(chromaView) - first;

    if (!bound.planar || PendingGpuWrites(first, span)) return nil;

    const Types::U64 key = Mix(Mix(base.address, base.format | NATIVE_PLANAR_KEY), static_cast<Types::U64>(base.width) | (static_cast<Types::U64>(base.height) << 32));
    NativeTexture& entry = nativeTextures[key];

    entry.lastSubmission = submission;

    if (entry.texture && entry.valid && entry.checkedSubmission == submission && entry.checkedMetal >= LastWritten(first, span)) return entry.texture;

    const Types::U32 width = base.width;
    const Types::U32 height = base.height;
    const Types::U32 chromaWidth = chromaView.desc.width;
    const Types::U32 chromaHeight = chromaView.desc.height;
    const Types::U64 total = static_cast<Types::U64>(width) * height * PLANAR_TEXEL_BYTES;

    if (!entry.texture)
    {
        EvictNative(submission, total);
        if (nativeBytes + total > GpuMetal::NATIVE_TEXTURE_BUDGET) return nil;

        MTLTextureDescriptor* descriptor = [[MTLTextureDescriptor alloc] init];

        [descriptor setTextureType:MTLTextureType2DArray];
        [descriptor setPixelFormat:MTLPixelFormatRGBA8Unorm];
        [descriptor setWidth:width];
        [descriptor setHeight:height];
        [descriptor setArrayLength:1];
        [descriptor setMipmapLevelCount:1];
        [descriptor setStorageMode:MTLStorageModePrivate];
        [descriptor setUsage:MTLTextureUsageShaderRead];

        entry.texture = [device newTextureWithDescriptor:descriptor];
        [descriptor release];

        if (!entry.texture)
        {
            nativeTextures.erase(key);

            return nil;
        }

        entry.bytes = total;
        entry.valid = false;
        nativeBytes += entry.bytes;
    }

    Surface::View luma = bound.levels[0].view;
    Surface::View chroma = bound.chroma;
    std::vector<Types::U8> lumaBytes(static_cast<std::size_t>(width) * height);
    std::vector<Types::U8> chromaBytes(static_cast<std::size_t>(chromaWidth) * chromaHeight * 2u);

    if (!Types::IsOk(Surface::ReadPixels(luma, 0u, 0u, width, height, lumaBytes.data(), width))) return nil;
    if (!Types::IsOk(Surface::ReadPixels(chroma, 0u, 0u, chromaWidth, chromaHeight, chromaBytes.data(), chromaWidth * 2u))) return nil;

    const Types::U64 hash = HashWords(chromaBytes, HashWords(lumaBytes, 0xCBF29CE484222325ull));

    if (!entry.valid || hash != entry.hash)
    {
        id<MTLBuffer> staging = TransientBuffer(total);

        if (!staging) return nil;

        Types::U8* texels = static_cast<Types::U8*>([staging contents]);

        for (Types::U32 y = 0; y < height; ++y)
        {
            const Types::U8* lumaRow = lumaBytes.data() + static_cast<std::size_t>(y) * width;
            const Types::U8* chromaRow = chromaBytes.data() + static_cast<std::size_t>(std::min(y / 2u, chromaHeight - 1u)) * chromaWidth * 2u;
            Types::U8* out = texels + static_cast<std::size_t>(y) * width * PLANAR_TEXEL_BYTES;

            for (Types::U32 x = 0; x < width; ++x)
            {
                const Types::U32 cx = std::min(x / 2u, chromaWidth - 1u);

                out[x * 4u] = lumaRow[x];
                out[x * 4u + 1u] = chromaRow[cx * 2u];
                out[x * 4u + 2u] = chromaRow[cx * 2u + 1u];
                out[x * 4u + 3u] = 0xFFu;
            }
        }

        std::vector<NativeCopy> copies = { NativeCopy{ 0u, width * PLANAR_TEXEL_BYTES, width, height, 0u, 0u } };

        EncodeNativeCopies(staging, entry.texture, copies);
        RetireTransient(staging);
    }

    entry.valid = true;
    entry.hash = hash;
    entry.checkedSubmission = submission;
    entry.checkedMetal = metalWriteGeneration;

    return entry.texture;
}

static MTLSamplerAddressMode AddressMode(Types::U32 wrap)
{
    if (wrap == 0u) return MTLSamplerAddressModeRepeat;
    if (wrap == 2u) return MTLSamplerAddressModeMirrorRepeat;
    if (wrap == 3u) return MTLSamplerAddressModeClampToBorderColor;
    if (wrap == 4u) return MTLSamplerAddressModeMirrorClampToEdge;

    return MTLSamplerAddressModeClampToEdge;
}

static id<MTLSamplerState> NativeSampler(const GpuTexture::Sampler& sampler)
{
    if (sampler.unnormalized) return nil;

    Types::U64 key = Mix(Mix(sampler.wrapS | (sampler.wrapT << 8) | (sampler.wrapR << 16), (sampler.magLinear ? 1u : 0u) |
                                                                                            (sampler.minLinear ? 2u : 0u) |
                                                                                            (sampler.mipLinear ? 4u : 0u)),
                         (static_cast<Types::U64>(AsBits32(sampler.minLod)) << 32) | AsBits32(sampler.maxLod));
    const auto found = samplerStates.find(key);

    if (found != samplerStates.end()) return found->second;

    MTLSamplerDescriptor* descriptor = [[MTLSamplerDescriptor alloc] init];
    const float minLod = std::max(sampler.minLod, 0.0f);

    [descriptor setMinFilter:sampler.minLinear ? MTLSamplerMinMagFilterLinear : MTLSamplerMinMagFilterNearest];
    [descriptor setMagFilter:sampler.magLinear ? MTLSamplerMinMagFilterLinear : MTLSamplerMinMagFilterNearest];
    [descriptor setMipFilter:sampler.mipLinear ? MTLSamplerMipFilterLinear : MTLSamplerMipFilterNearest];
    [descriptor setSAddressMode:AddressMode(sampler.wrapS)];
    [descriptor setTAddressMode:AddressMode(sampler.wrapT)];
    [descriptor setRAddressMode:AddressMode(sampler.wrapR)];
    [descriptor setBorderColor:MTLSamplerBorderColorTransparentBlack];
    [descriptor setLodMinClamp:minLod];
    [descriptor setLodMaxClamp:std::max(sampler.maxLod, minLod)];

    id<MTLSamplerState> state = [device newSamplerStateWithDescriptor:descriptor];

    [descriptor release];
    samplerStates.emplace(key, state);

    return state;
}

static bool LayeredUbwcReady(const GpuMemory::Space& space, const Surface::Desc& desc, Types::U32 layers, Types::U64 arrayPitch,
                             Types::U64 flagArrayPitch, bool write)
{
    if (flagArrayPitch == 0u || arrayPitch == 0u) return false;

    for (Types::U32 layer = 0; layer < layers; ++layer)
    {
        GpuSurface::Target target = {};
        Surface::View view;

        target.desc = desc;
        target.desc.address += static_cast<Types::U64>(layer) * arrayPitch;
        target.desc.flagAddress += static_cast<Types::U64>(layer) * flagArrayPitch;
        target.gmem = false;

        if (!GpuSurface::Open(target, space, view, "layered surface")) return false;
        if (write && !Types::IsOk(Surface::BeginRead(view, 0u, 0u, desc.width, desc.height))) return false;
        if (write && !Types::IsOk(Surface::BeginWrite(view, 0u, 0u, desc.width, desc.height))) return false;
    }

    return true;
}

static Types::U32 FetchedSlots(const Ir3::Program& program)
{
    static Ir3Msl::Bindings bindings;
    Types::U32 slots = 0u;

    if (!Ir3Msl::AssignBindings(program, bindings)) return ~0u;

    for (Types::U32 pc = 0; pc < program.decoded.size(); ++pc)
    {
        const Ir3Isa::Instr& instr = program.decoded[pc];

        if (instr.op != Ir3Isa::Op::Isam && instr.op != Ir3Isa::Op::Isaml) continue;

        Types::U32 slot = instr.tex;

        if (instr.s2enBindless)
        {
            const Ir3Msl::Binding* binding = Ir3Msl::FindBinding(bindings, program, pc);

            if (binding == nullptr) return ~0u;

            slot = binding->textureSlot;
        }

        if (slot < 32u) slots |= 1u << slot;
    }

    return slots;
}

static bool BindTextures(const GpuMemory::Space& space, const GpuMetal::DrawRequest& request, GpuMetalMsl::FragmentInterface& face,
                         bool& readsGmem, id<MTLTexture>* boundTextures, id<MTLSamplerState>* boundSamplers)
{
    static TextureSources sources;
    Types::U32 nextLevel = 0u;

    readsGmem = false;

    if (request.program == nullptr) return true;
    if (!UsedTextures(*request.program, *request.setup, sources, face)) return false;

    const Types::U32 fetchedSlots = FetchedSlots(*request.program);

    for (Types::U32 slot = 0; slot < GpuMetalMsl::TEXTURE_SLOTS; ++slot)
    {
        if (!sources.usedTexture[slot]) continue;

        static GpuTexture::Bound bound;

        if (!GpuTexture::Bind(space, sources.textureIova[slot], sources.samplerOfTexture[slot], request.setup->textureWindowOffset, bound))
        {
            return RefuseDraw("texture refused by the descriptor or surface", slot);
        }

        if ((bound.volume || bound.layers > 1u) && bound.descriptor.desc.ubwc)
        {
            for (Types::U32 level = 0; level < bound.levelCount; ++level)
            {
                if (!LayeredUbwcReady(space, bound.levels[level].view.desc, std::max(bound.layers, 1u), bound.descriptor.arrayPitch,
                                      bound.descriptor.flagArrayPitch, false))
                {
                    return RefuseDraw("layered UBWC texture", slot);
                }
            }
        }
        if (bound.gmem && bound.compressed) return RefuseDraw("compressed texture read from gmem", slot);
        if (bound.gmem) readsGmem = true;

        GpuMetalMsl::TextureEntry& entry = face.textures[slot];

        if (bound.planar)
        {
            if (((fetchedSlots >> slot) & 1u) != 0u || !NativeSampler(bound.sampler)) return RefuseDraw("fetched two-plane texture", slot);

            id<MTLTexture> planar = NativePlanarFor(bound, request.submission);

            if (!planar) return RefuseDraw("two-plane texture", slot);

            entry = {};
            entry.format = GpuMetalMsl::TEXEL_DECODED16;
            entry.width = bound.descriptor.desc.width;
            entry.height = bound.descriptor.desc.height;
            entry.layers = 1u;
            entry.levelCount = 1u;
            entry.firstLevel = GpuMetalMsl::LEVEL_SLOTS;
            entry.valid = 1u;
            entry.native = 1u;

            for (Types::U32 component = 0; component < 4u; ++component) entry.swizzle[component] = bound.descriptor.swizzle[component];

            boundTextures[slot] = planar;

            continue;
        }

        if (bound.compressed)
        {
            if (((fetchedSlots >> slot) & 1u) == 0u && NativeSampler(bound.sampler))
            {
                const Types::U64 uploadStart = HostNanos();
                id<MTLTexture> astc = NativeAstcFor(bound, request.submission);

                counters.decodeNanos += HostNanos() - uploadStart;

                if (astc)
                {
                    entry = {};
                    entry.format = GpuMetalMsl::TEXEL_DECODED16;
                    entry.width = bound.descriptor.desc.width;
                    entry.height = bound.descriptor.desc.height;
                    entry.srgb = bound.descriptor.srgb ? 1u : 0u;
                    entry.layers = std::max(bound.layers, 1u);
                    entry.volume = bound.cube ? GpuMetalMsl::TEXTURE_CUBE : 0u;
                    entry.levelCount = bound.levelCount;
                    entry.firstLevel = GpuMetalMsl::LEVEL_SLOTS;
                    entry.valid = 1u;
                    entry.native = 1u;

                    for (Types::U32 component = 0; component < 4u; ++component) entry.swizzle[component] = bound.descriptor.swizzle[component];

                    boundTextures[slot] = astc;

                    continue;
                }
            }

            if (nextLevel + bound.levelCount > GpuMetalMsl::LEVEL_SLOTS) return RefuseDraw("too many texture levels", nextLevel);

            const Types::U64 decodeStart = HostNanos();
            const DecodedTexture* decoded = DecodedFor(bound, request.submission);

            counters.decodeNanos += HostNanos() - decodeStart;

            if (decoded == nullptr) return RefuseDraw("compressed texture decode", slot);

            entry = {};
            entry.format = GpuMetalMsl::TEXEL_DECODED16;
            entry.width = bound.descriptor.desc.width;
            entry.height = bound.descriptor.desc.height;
            entry.srgb = bound.descriptor.srgb ? 1u : 0u;
            entry.layers = std::max(bound.layers, 1u);
            entry.volume = bound.cube ? GpuMetalMsl::TEXTURE_CUBE : (bound.volume ? GpuMetalMsl::TEXTURE_VOLUME : 0u);
            entry.arrayPitchLow = static_cast<Types::U32>(decoded->layerStride);
            entry.arrayPitchHigh = static_cast<Types::U32>(decoded->layerStride >> 32);
            entry.firstLevel = nextLevel;
            entry.levelCount = bound.levelCount;

            for (Types::U32 component = 0; component < 4u; ++component) entry.swizzle[component] = bound.descriptor.swizzle[component];

            for (Types::U32 level = 0; level < bound.levelCount; ++level)
            {
                GpuMetalMsl::LevelEntry& levelEntry = face.levels[nextLevel++];

                if (!DecodedLayout(*decoded, level, levelEntry.layout)) return RefuseDraw("compressed texture pages", level);

                levelEntry.width = bound.levels[level].width;
                levelEntry.height = bound.levels[level].height;
            }

            entry.layout = face.levels[entry.firstLevel].layout;
            entry.valid = 1u;
            boundTextures[slot] = NativeTextureFor(space, bound, decoded, nullptr, request.submission);
            entry.native = boundTextures[slot] ? 1u : 0u;

            continue;
        }

        if (bound.buffer)
        {
            const Types::U64 texelBytes = Surface::BytesPerPixel(bound.descriptor.desc.format);
            const Types::U64 start = bound.descriptor.desc.address + static_cast<Types::U64>(bound.descriptor.startOffset) * texelBytes;
            const Types::U64 bytes = static_cast<Types::U64>(bound.descriptor.elements) * texelBytes;
            const Types::U64 first = start & ~GpuMemory::PAGE_OFFSET_MASK;
            const Types::U64 count = (AlignUp(start + bytes, GpuMemory::PAGE_BYTES) - first) / GpuMemory::PAGE_BYTES;

            if (texelBytes == 0ull || bytes == 0ull || bytes > 0xFFFFFFFFull || count > 0x100000ull) return RefuseDraw("buffer texture size", bytes);
            if (!SettleOverlaps(start, bytes, nullptr)) return RefuseDraw("buffer texture write-back", slot);

            entry.layout = {};
            entry.layout.address = start;
            entry.layout.pageBase = first;
            entry.layout.pageCount = static_cast<Types::U32>(count);
            entry.layout.pitch = static_cast<Types::U32>(bytes);
            entry.layout.bytesPerPixel = 1u;
            entry.layout.blockWidth = 1u;
            entry.layout.blockHeight = 1u;

            if (!MapPages(space, first, entry.layout.pageCount, false, entry.layout.pageIndex)) return RefuseDraw("buffer texture pages", slot);

            entry.format = GpuMetalMsl::TEXEL_BUFFER;
            entry.width = static_cast<Types::U32>(bytes);
            entry.height = 1u;
            entry.valid = 1u;
            entry.packedBytes = static_cast<Types::U32>(texelBytes);
            BufferLayout(bound.descriptor.desc.format, entry);

            for (Types::U32 component = 0; component < 4u; ++component) entry.swizzle[component] = bound.descriptor.swizzle[component];

            continue;
        }

        Types::U32 rawBits = 0u;

        entry.rawBits = 0u;
        entry.rawComponents = 0u;
        entry.rawSigned = 0u;

        if (Surface::IsIntegerFormat(bound.descriptor.desc.format))
        {
            Types::U32 bits[4] = {};
            Types::U32 numeric = 0u;
            const Types::U32 bytes = Surface::BytesPerPixel(bound.descriptor.desc.format);

            if (!Surface::ComponentLayout(bound.descriptor.desc.format, bits, numeric) || bytes == 0u || bytes > 16u)
            {
                return RefuseDraw("texture format", bound.descriptor.desc.format);
            }

            entry.format = GpuMetalMsl::TEXEL_RAW;
            entry.rawBits = Surface::UniformComponentBits(bound.descriptor.desc.format, rawBits) ? rawBits : 0u;
            entry.rawComponents = Surface::ComponentCount(bound.descriptor.desc.format);
            entry.rawSigned = Surface::IsSignedIntegerFormat(bound.descriptor.desc.format) ? 1u : 0u;
            entry.packedBytes = bytes;
            entry.packedBits = 0u;

            for (Types::U32 component = 0; component < entry.rawComponents && component < 4u; ++component)
            {
                entry.packedBits |= bits[component] << (component * 8u);
            }
        }
        else if (!TexelFormat(bound.descriptor.desc.format, entry.format) && !PackedFormat(bound.descriptor.desc.format, entry))
        {
            return RefuseDraw("texture format", bound.descriptor.desc.format);
        }
        const StagedTarget* rendered = RenderedSource(bound);

        if (rendered != nullptr && !SettleOverlaps(bound.view.desc.address, SurfaceBytes(bound.view), rendered))
        {
            return RefuseDraw("texture write-back", slot);
        }

        if (rendered == nullptr && !SettleView(bound.view)) return RefuseDraw("texture write-back", slot);
        if (!Layout(space, bound.view, false, entry.layout)) return RefuseDraw("texture pages", slot);

        entry.layers = std::max(bound.layers, 1u);
        entry.volume = bound.cube ? GpuMetalMsl::TEXTURE_CUBE : (bound.volume ? GpuMetalMsl::TEXTURE_VOLUME : 0u);
        entry.arrayPitchLow = static_cast<Types::U32>(bound.descriptor.arrayPitch);
        entry.arrayPitchHigh = static_cast<Types::U32>(bound.descriptor.arrayPitch >> 32);

        if (!ExtendLayers(space, entry.layers, bound.descriptor.arrayPitch, entry.layout)) return RefuseDraw("texture pages", slot);
        if (nextLevel + bound.levelCount > GpuMetalMsl::LEVEL_SLOTS) return RefuseDraw("too many texture levels", nextLevel);

        entry.firstLevel = nextLevel;
        entry.levelCount = bound.levelCount;

        for (Types::U32 level = 0; level < bound.levelCount; ++level)
        {
            GpuMetalMsl::LevelEntry& levelEntry = face.levels[nextLevel++];

            const Surface::View& levelView = bound.levels[level].view;

            if ((rendered == nullptr && !SettleView(levelView)) || !Layout(space, levelView, false, levelEntry.layout) ||
                !ExtendLayers(space, entry.layers, bound.descriptor.arrayPitch, levelEntry.layout))
            {
                return RefuseDraw("texture level pages", level);
            }

            levelEntry.width = bound.levels[level].width;
            levelEntry.height = bound.levels[level].height;
        }

        entry.width = bound.descriptor.desc.width;
        entry.height = bound.descriptor.desc.height;
        entry.srgb = bound.descriptor.srgb ? 1u : 0u;
        entry.valid = 1u;

        for (Types::U32 component = 0; component < 4u; ++component)
        {
            const Types::U32 swizzle = bound.descriptor.swizzle[component];

            const bool swapped = swizzle < 4u && Surface::ComponentCount(bound.descriptor.desc.format) >= 3u;

            entry.swizzle[component] = swapped ? Surface::SwapSource(bound.descriptor.desc.swap, swizzle) : swizzle;
        }

        boundTextures[slot] = NativeTextureFor(space, bound, nullptr, rendered, request.submission);

        if (!boundTextures[slot] && rendered != nullptr)
        {
            if (!SettleView(bound.view)) return RefuseDraw("texture write-back", slot);

            boundTextures[slot] = NativeTextureFor(space, bound, nullptr, nullptr, request.submission);
        }

        entry.native = !boundTextures[slot] ? 0u : (bound.descriptor.desc.format == Surface::FMT6_Z24_UNORM_S8_UINT ? 2u : 1u);

        if (std::getenv(GpuMetal::TRACE_ENV) != nullptr)
        {
            LOG_INFO(Log::Category::Device,
                     "gpu metal:   texture %u at 0x%llx format 0x%x %ux%u tile %u ubwc %u flags %u swizzle %u%u%u%u native %u gmem %u volume %u srgb %u",
                     slot, static_cast<unsigned long long>(bound.descriptor.desc.address), bound.descriptor.desc.format, entry.width,
                     entry.height, bound.descriptor.desc.tileMode, bound.descriptor.desc.ubwc ? 1u : 0u,
                     static_cast<Types::U32>(bound.view.flags), entry.swizzle[0], entry.swizzle[1], entry.swizzle[2], entry.swizzle[3], entry.native,
                     bound.gmem ? 1u : 0u, bound.volume ? 1u : 0u, bound.descriptor.srgb ? 1u : 0u);
        }
    }

    for (Types::U32 slot = 0; slot < GpuMetalMsl::SAMPLER_SLOTS; ++slot)
    {
        if (!sources.usedSampler[slot]) continue;

        Types::U32 words[GpuTexture::SAMPLER_DWORDS];

        if (!GpuMemory::Read(space, sources.samplerIova[slot], words, sizeof(words)))
        {
            return RefuseDraw("sampler unreadable", slot);
        }

        const GpuTexture::Sampler sampler = GpuTexture::DecodeSampler(words);
        GpuMetalMsl::SamplerEntry& entry = face.samplers[slot];

        if (std::getenv(GpuMetal::TRACE_ENV) != nullptr)
        {
            LOG_INFO(Log::Category::Device, "gpu metal:   sampler %u wrap %u,%u mag %u min %u unnormalized %u bias %.3f", slot, sampler.wrapS,
                     sampler.wrapT, sampler.magLinear ? 1u : 0u, sampler.minLinear ? 1u : 0u, sampler.unnormalized ? 1u : 0u,
                     static_cast<double>(sampler.lodBias));
        }

        entry.wrapS = sampler.wrapS;
        entry.wrapT = sampler.wrapT;
        entry.magLinear = sampler.magLinear ? 1u : 0u;
        entry.minLinear = sampler.minLinear ? 1u : 0u;
        entry.unnormalized = sampler.unnormalized ? 1u : 0u;
        entry.lodBias = sampler.lodBias;
        entry.wrapR = sampler.wrapR;
        entry.mipLinear = sampler.mipLinear ? 1u : 0u;
        entry.minLod = sampler.minLod;
        entry.maxLod = sampler.maxLod;
        entry.native = GpuMetalMsl::NATIVE_NONE;

        id<MTLSamplerState> state = NativeSampler(sampler);

        if (!state) continue;

        for (Types::U32 index = 0; index < GpuMetalMsl::NATIVE_SAMPLER_SLOTS; ++index)
        {
            if (boundSamplers[index] && boundSamplers[index] != state) continue;

            boundSamplers[index] = state;
            entry.native = index;

            break;
        }
    }

    return true;
}

template <typename T>
static bool UploadData(const T* data, Types::U64 bytes, Types::U64 alignment, Types::U64& offset)
{
    if (!Upload(bytes == 0u ? 16u : bytes, alignment, offset)) return false;
    if (bytes != 0u) std::memcpy(static_cast<Types::U8*>([uploadBuffer contents]) + offset, data, bytes);

    return true;
}

enum class EncodeResult : Types::U8
{
    Done = 0,
    Refused,
    Full
};

static bool AllNative(const Ir3::Program* program, Types::U32 prefetchCount, const GpuMetalMsl::FragmentInterface& face)
{
    static Ir3Msl::Bindings bindings;

    if (program == nullptr) return true;
    if (!Ir3Msl::AssignBindings(*program, bindings)) return false;

    for (Types::U32 index = 0; index < prefetchCount && index < GpuMetalMsl::PREFETCH_SLOTS; ++index)
    {
        const Types::U32 textureSlot = face.prefetchTexture[index];
        const Types::U32 samplerSlot = face.prefetchSampler[index];

        if (textureSlot >= GpuMetalMsl::TEXTURE_SLOTS || samplerSlot >= GpuMetalMsl::SAMPLER_SLOTS) return false;
        if (face.textures[textureSlot].valid != 0u && face.textures[textureSlot].native != 1u) return false;
        if (face.samplers[samplerSlot].native >= GpuMetalMsl::NATIVE_SAMPLER_SLOTS) return false;
    }

    for (Types::U32 pc = 0; pc < program->decoded.size(); ++pc)
    {
        const Ir3Isa::Instr& instr = program->decoded[pc];
        const Ir3Isa::Op op = instr.op;
        const bool gather = op == Ir3Isa::Op::Gather4r || op == Ir3Isa::Op::Gather4g || op == Ir3Isa::Op::Gather4b || op == Ir3Isa::Op::Gather4a;
        const bool sample = op == Ir3Isa::Op::Sam || op == Ir3Isa::Op::Samb || op == Ir3Isa::Op::Saml || gather;
        const bool fetch = op == Ir3Isa::Op::Isam || op == Ir3Isa::Op::Isaml;

        if (!sample && !fetch) continue;

        Types::U32 textureSlot = instr.tex;
        Types::U32 samplerSlot = instr.samp;

        if (instr.s2enBindless)
        {
            const Ir3Msl::Binding* binding = Ir3Msl::FindBinding(bindings, *program, pc);

            if (binding == nullptr) return false;

            textureSlot = binding->textureSlot;
            samplerSlot = binding->samplerSlot;
        }

        if (textureSlot >= GpuMetalMsl::TEXTURE_SLOTS || samplerSlot >= GpuMetalMsl::SAMPLER_SLOTS) return false;

        const GpuMetalMsl::TextureEntry& texture = face.textures[textureSlot];
        const GpuMetalMsl::SamplerEntry& sampler = face.samplers[samplerSlot];

        if (texture.valid == 0u || texture.format == GpuMetalMsl::TEXEL_BUFFER) continue;

        if (fetch)
        {
            if (texture.native == 0u) return false;

            continue;
        }

        const bool nearest = sampler.minLinear == 0u && sampler.magLinear == 0u && sampler.mipLinear == 0u;

        if (sampler.native >= GpuMetalMsl::NATIVE_SAMPLER_SLOTS) return false;
        if (texture.native != 1u && !(texture.native == 2u && nearest && !gather)) return false;
    }

    return true;
}

static bool UploadGeometry(const GpuMetal::DrawRequest& request, Types::U64& planesOffset, Types::U64& verticesOffset, Types::U64& entriesOffset)
{
    const GpuState::Setup& setup = *request.setup;
    const std::vector<GpuState::Triangle>& triangles = *request.triangles;
    const Types::U64 count = triangles.size();
    const double scale = static_cast<double>(1u << GpuDraw::SUBPIXEL_BITS);

    if (!UploadData(request.planes->data(), request.planes->size() * 4ull, 256ull, planesOffset)) return false;
    if (!Upload(std::max<Types::U64>(count * 48ull, 16ull), 256ull, verticesOffset)) return false;
    if (!Upload(std::max<Types::U64>(count * sizeof(GpuMetalMsl::TriangleEntry), 16ull), 256ull, entriesOffset)) return false;

    Types::U8* base = static_cast<Types::U8*>([uploadBuffer contents]);
    float* vertices = reinterpret_cast<float*>(base + verticesOffset);
    GpuMetalMsl::TriangleEntry* entries = reinterpret_cast<GpuMetalMsl::TriangleEntry*>(base + entriesOffset);

    for (std::size_t triangle = 0; triangle < count; ++triangle)
    {
        GpuMetalMsl::TriangleEntry& entry = entries[triangle];
        const float bias = request.depthBias != nullptr ? (*request.depthBias)[triangle] : 0.0f;

        for (Types::U32 corner = 0; corner < 3u; ++corner)
        {
            const GpuState::Vertex& vertex = triangles[triangle].vertex[corner];
            float* out = vertices + (triangle * 3u + corner) * 4u;

            out[0] = vertex.window[0];
            out[1] = vertex.window[1];
            out[2] = vertex.window[2];
            out[3] = vertex.clip[3];
            entry.vx[corner] = static_cast<Types::I32>(std::llround(static_cast<double>(vertex.window[0]) * scale));
            entry.vy[corner] = static_cast<Types::I32>(std::llround(static_cast<double>(vertex.window[1]) * scale));
            entry.inverseW[corner] = static_cast<float>(1.0 / static_cast<double>(vertex.clip[3]));
            entry.windowZ[corner] = vertex.window[2] + bias;
        }

        const Types::I64 area2 = (static_cast<Types::I64>(entry.vx[1]) - entry.vx[0]) * (static_cast<Types::I64>(entry.vy[2]) - entry.vy[0]) -
                                 (static_cast<Types::I64>(entry.vy[1]) - entry.vy[0]) * (static_cast<Types::I64>(entry.vx[2]) - entry.vx[0]);

        entry.backFacing = !setup.alwaysFront && (area2 > 0) != setup.frontClockwise ? 1u : 0u;
        GpuDraw::DepthScale(entry.windowZ, area2, entry.depthScale);
    }

    return true;
}

static bool StagesDepthStencil(const GpuMetal::DrawRequest& request)
{
    return request.depth ? request.depthSysmem : request.stencil && request.stencilSysmem;
}

static EncodeResult EncodeDraw(const GpuMemory::Space& space, const GpuMetal::DrawRequest& request, const ProgramEntry& program,
                               id<MTLRenderPipelineState> pipeline, Types::U32 outputMask)
{
    const GpuState::Setup& setup = *request.setup;
    const GpuState::TargetPlan* first = nullptr;
    const GpuGeometry* gpuGeometry = nullptr;

    if (request.gpuGeometry != 0u)
    {
        const auto found = gpuGeometries.find(request.gpuGeometry);

        if (found == gpuGeometries.end()) return EncodeResult::Refused;

        gpuGeometry = &found->second;
    }

    const Types::U64 triangleCount = gpuGeometry != nullptr ? gpuGeometry->triangles : request.triangles->size();

    for (Types::U32 index = 0; index < request.targetCount; ++index)
    {
        if (((outputMask >> index) & 1u) != 0u && first == nullptr) first = &request.targets[index];
    }

    if (first == nullptr && outputMask != 0u) return EncodeResult::Refused;

    const Types::I32 offsetX = first != nullptr ? first->offsetX : request.passOffsetX;
    const Types::I32 offsetY = first != nullptr ? first->offsetY : request.passOffsetY;
    static GpuMetalMsl::FragmentInterface face;

    face = {};

    bool readsGmem = false;
    id<MTLTexture> boundTextures[GpuMetalMsl::TEXTURE_SLOTS] = {};
    id<MTLSamplerState> boundSamplers[GpuMetalMsl::NATIVE_SAMPLER_SLOTS] = {};

    if (!BindTextures(space, request, face, readsGmem, boundTextures, boundSamplers) || !BindUbos(space, request, face)) return EncodeResult::Refused;

    if (AllNative(request.program, setup.prefetchCount, face))
    {
        id<MTLRenderPipelineState> native = PipelineFor(request, program, outputMask, true);

        if (native) pipeline = native;
    }

    for (Types::U32 kind = 0; kind < 6u; ++kind) face.ij[kind] = setup.ij[kind];

    face.fragCoordRegid = setup.fragCoordRegid;
    face.fragDepthRegid = setup.fragDepthRegid;
    face.depthMode = 0u;
    face.depthOutputRegid = setup.depthOutputRegid;

    StagedTarget* depthTarget = nullptr;

    if (StagesDepthStencil(request))
    {
        depthTarget = StageTarget(space, request.depthStencilPlan);

        if (depthTarget == nullptr)
        {
            RefuseDraw("system-memory depth buffer could not be staged", request.depthStencilPlan.target.desc.address);

            return EncodeResult::Refused;
        }
    }

    if (request.depth)
    {
        face.depthMode = request.depthFormat == GpuRegs::FMT6_16_UNORM ? 1u : (request.depthFormat == GpuRegs::FMT6_32_FLOAT ? 3u : 2u);
        face.depthBase = depthTarget != nullptr ? 0u : static_cast<Types::U32>(request.depthAddress - GpuExec::GMEM_IOVA);
        face.depthPitch = depthTarget != nullptr ? depthTarget->pitch : request.depthPitch;
        face.depthControl = setup.depthControl;
        face.depthClampMin = setup.depthClampMin;
        face.depthClampMax = setup.depthClampMax;
    }

    face.stencilBytes = 0u;
    face.faceRegid = setup.faceRegid;

    if (request.stencil)
    {
        const Types::U32 stencilBase = depthTarget != nullptr ? 0u : static_cast<Types::U32>(request.stencilAddress - GpuExec::GMEM_IOVA);

        face.stencilBytes = request.stencilBytes;
        face.stencilBase = stencilBase + request.stencilBytes - 1u;
        face.stencilPitch = depthTarget != nullptr ? depthTarget->pitch : request.stencilPitch;
        face.stencilControl = setup.stencilControl;
        face.stencilReference = setup.stencilReference;
        face.stencilMask = setup.stencilMask;
        face.stencilWriteMask = setup.stencilWriteMask;
    }

    face.offsetX = offsetX;
    face.offsetY = offsetY;
    face.planeStride = request.planeStride;
    face.prefetchCount = setup.prefetchCount;
    face.regidNone = GpuRegs::REGID_NONE;
    face.samples = setup.samples;

    for (Types::U32 index = 0; index < setup.prefetchCount && index < GpuMetalMsl::PREFETCH_SLOTS; ++index)
    {
        const GpuState::Prefetch& prefetch = setup.prefetches[index];

        face.prefetchSource[index] = prefetch.source;
        face.prefetchDestination[index] = prefetch.destination;
        face.prefetchMask[index] = prefetch.mask;
        face.prefetchHalf[index] = prefetch.half ? 1u : 0u;
    }

    for (Types::U32 index = 0; index < request.targetCount && index < GpuMetalMsl::OUTPUT_SLOTS; ++index)
    {
        face.outputRegid[index] = request.targets[index].outputRegid;
        face.outputHalf[index] = request.targets[index].outputHalf ? 1u : 0u;
    }

    id<MTLTexture> attachments[GpuDraw::MAX_TARGETS] = {};
    StagedTarget* stagedTargets[GpuDraw::MAX_TARGETS] = {};

    for (Types::U32 index = 0; index < request.targetCount; ++index)
    {
        const GpuState::TargetPlan& plan = request.targets[index];

        if (((outputMask >> index) & 1u) == 0u) continue;

        if (plan.sysmem)
        {
            stagedTargets[index] = StageTarget(space, plan);

            if (stagedTargets[index] == nullptr)
            {
                RefuseDraw("system-memory render target could not be staged", plan.target.desc.address);

                return EncodeResult::Refused;
            }

            attachments[index] = stagedTargets[index]->texture;
        }
        else
        {
            attachments[index] = GmemTexture(plan);
        }

        if (!attachments[index])
        {
            RefuseDraw("render target texture", plan.target.desc.address);

            return EncodeResult::Refused;
        }

        if ([attachments[index] width] != [attachments[first - request.targets] width] ||
            [attachments[index] height] != [attachments[first - request.targets] height])
        {
            RefuseDraw("render targets of different sizes", index);

            return EncodeResult::Refused;
        }
    }

    const Types::U32 width = first != nullptr ? static_cast<Types::U32>([attachments[first - request.targets] width]) : request.passWidth;
    const Types::U32 height = first != nullptr ? static_cast<Types::U32>([attachments[first - request.targets] height]) : request.passHeight;

    if (depthTarget != nullptr)
    {
        for (Types::U32 index = 0; index < request.targetCount; ++index)
        {
            if (((outputMask >> index) & 1u) == 0u || stagedTargets[index] != nullptr) continue;

            RefuseDraw("gmem render target with a system-memory depth buffer", index);

            return EncodeResult::Refused;
        }

        if (width > depthTarget->width || height > depthTarget->height || request.depthStencilPlan.offsetX != offsetX ||
            request.depthStencilPlan.offsetY != offsetY)
        {
            RefuseDraw("system-memory depth buffer does not cover the pass", request.depthStencilPlan.target.desc.address);

            return EncodeResult::Refused;
        }

        depthTarget->dirty = true;
    }

    Types::U64 planesOffset = 0;
    Types::U64 verticesOffset = 0;
    Types::U64 inverseWOffset = 0;
    const auto uploaded = request.geometryKey != 0u ? geometryUploads.find(request.geometryKey) : geometryUploads.end();

    if (gpuGeometry == nullptr && uploaded != geometryUploads.end())
    {
        planesOffset = uploaded->second.planes;
        verticesOffset = uploaded->second.vertices;
        inverseWOffset = uploaded->second.entries;
        ++counters.geometryReused;
    }
    else if (gpuGeometry == nullptr)
    {
        if (!UploadGeometry(request, planesOffset, verticesOffset, inverseWOffset)) return EncodeResult::Full;
        if (request.geometryKey != 0u) geometryUploads[request.geometryKey] = GeometryUpload{ planesOffset, verticesOffset, inverseWOffset };
    }

    const Types::U32 fullCount = request.program == nullptr || request.program->fullComponents == 0u ? 1u : request.program->fullComponents;
    const Types::U32 constDwords = std::min(std::max(request.constDwords, 1u), GpuExec::CONST_DWORDS);
    const Types::U32 params[Ir3Msl::PARAM_WORDS] = { constDwords, std::max(setup.locationCount, 1u), request.booleanMask, fullCount,
                                                     request.merged ? 1u : 0u, program.hasPreamble ? 1u : 0u };
    const Types::U32 prepassParams[Ir3Msl::PARAM_WORDS] = { constDwords, std::max(setup.locationCount, 1u), request.booleanMask, fullCount,
                                                            request.merged ? 1u : 0u, 0u };
    const Types::U32 samples = std::max(setup.samples, 1u);
    GpuMetalMsl::VertexParams vertexParams[4] = {};
    Types::U64 vertexParamsOffsets[4] = {};

    for (Types::U32 sample = 0; sample < samples; ++sample)
    {
        const float sampleX = static_cast<float>(setup.sampleX[sample]) / 256.0f;
        const float sampleY = static_cast<float>(setup.sampleY[sample]) / 256.0f;

        vertexParams[sample].width = static_cast<float>(width);
        vertexParams[sample].height = static_cast<float>(height);
        vertexParams[sample].offsetX = static_cast<float>(offsetX);
        vertexParams[sample].offsetY = static_cast<float>(offsetY);
        vertexParams[sample].scaleX = static_cast<float>(samples);
        vertexParams[sample].shiftX = samples == 1u ? 0.0f : static_cast<float>(sample) + 0.5f - static_cast<float>(samples) * sampleX;
        vertexParams[sample].shiftY = samples == 1u ? 0.0f : 0.5f - sampleY;
        vertexParams[sample].sample = sample;

        if (!UploadData(&vertexParams[sample], sizeof(vertexParams[sample]), 256ull, vertexParamsOffsets[sample])) return EncodeResult::Full;
    }

    Types::U64 constsOffset = 0;
    Types::U64 paramsOffset = 0;
    Types::U64 faceOffset = 0;
    Types::U64 prepassParamsOffset = 0;

    if (!UploadData(request.consts, static_cast<Types::U64>(constDwords) * 4ull, 256ull, constsOffset) ||
        !UploadData(params, sizeof(params), 256ull, paramsOffset) || !UploadData(&face, sizeof(face), 256ull, faceOffset) ||
        !UploadData(prepassParams, sizeof(prepassParams), 256ull, prepassParamsOffset))
    {
        return EncodeResult::Full;
    }

    EnsureCommandBuffer();

    if (program.hasPreamble && !request.preambleDone)
    {
        ClosePass();

        id<MTLComputeCommandEncoder> prepass = NewComputeEncoder(ProfileKind::Prepass);

        [prepass waitForFence:orderFence];
        [prepass setComputePipelineState:program.prepass];
        [prepass setBuffer:uploadBuffer offset:constsOffset atIndex:0];
        [prepass setBuffer:uploadBuffer offset:prepassParamsOffset atIndex:1];
        [prepass setBuffer:uploadBuffer offset:0 atIndex:2];
        [prepass setBuffer:uploadBuffer offset:faceOffset atIndex:3];

        [prepass useResources:EncoderResources() count:encoderResources.size() usage:MTLResourceUsageRead];
        [prepass dispatchThreads:MTLSizeMake(1, 1, 1) threadsPerThreadgroup:MTLSizeMake(1, 1, 1)];
        [prepass updateFence:orderFence];
        [prepass endEncoding];
    }

    bool reuse = openPass != nil && !profileDraws && !readsGmem;

    for (Types::U32 index = 0; index < GpuDraw::MAX_TARGETS; ++index)
    {
        const bool used = index < request.targetCount && ((outputMask >> index) & 1u) != 0u;
        id<MTLTexture> wanted = used ? attachments[index] : nil;

        if (openAttachments[index] != wanted) reuse = false;
        if (used && stagedTargets[index] != nullptr) stagedTargets[index]->dirty = true;
    }

    if ((outputMask == 0u) != openColorless) reuse = false;
    if (outputMask == 0u && (openWidth != width || openHeight != height)) reuse = false;

    const Types::I32 left = std::max(request.area.x1 - offsetX, 0);
    const Types::I32 top = std::max(request.area.y1 - offsetY, 0);
    const Types::I32 right = std::min(request.area.x2 - offsetX, static_cast<Types::I32>(width / samples) - 1);
    const Types::I32 bottom = std::min(request.area.y2 - offsetY, static_cast<Types::I32>(height) - 1);

    if (right < left || bottom < top) return EncodeResult::Done;

    if (!reuse)
    {
        ClosePass();

        MTLRenderPassDescriptor* pass = [MTLRenderPassDescriptor renderPassDescriptor];

        openColorless = outputMask == 0u;
        openWidth = width;
        openHeight = height;

        if (openColorless)
        {
            [pass setRenderTargetWidth:width];
            [pass setRenderTargetHeight:height];
            [pass setDefaultRasterSampleCount:1];
        }

        for (Types::U32 index = 0; index < request.targetCount; ++index)
        {
            if (((outputMask >> index) & 1u) == 0u) continue;

            MTLRenderPassColorAttachmentDescriptor* attachment = [[pass colorAttachments] objectAtIndexedSubscript:index];

            [attachment setTexture:attachments[index]];
            [attachment setLoadAction:MTLLoadActionLoad];
            [attachment setStoreAction:MTLStoreActionStore];
            openAttachments[index] = attachments[index];
        }

        NSUInteger sample = 0;

        if (ProfileSlot(ProfileKind::Draw, sample))
        {
            MTLRenderPassSampleBufferAttachmentDescriptor* profile = [[pass sampleBufferAttachments] objectAtIndexedSubscript:0];

            [profile setSampleBuffer:profileBuffer];
            [profile setStartOfVertexSampleIndex:sample];
            [profile setEndOfVertexSampleIndex:MTLCounterDontSample];
            [profile setStartOfFragmentSampleIndex:MTLCounterDontSample];
            [profile setEndOfFragmentSampleIndex:sample + 1u];

            const Types::U64 pixels = static_cast<Types::U64>(right - left + 1) * static_cast<Types::U64>(bottom - top + 1);

            profileSpans.back().key = (request.programKey & ~0xFFFFFFFFull) | std::min<Types::U64>(pixels, 0xFFFFFFFFull);
        }

        openPass = [[commandBuffer renderCommandEncoderWithDescriptor:pass] retain];
        [openPass waitForFence:orderFence beforeStages:MTLRenderStageVertex];
    }

    id<MTLRenderCommandEncoder> encoder = openPass;
    MTLViewport viewport = { 0.0, 0.0, static_cast<double>(width), static_cast<double>(height), 0.0, 1.0 };
    MTLScissorRect scissor = { static_cast<NSUInteger>(left) * samples, static_cast<NSUInteger>(top),
                               static_cast<NSUInteger>(right - left + 1) * samples, static_cast<NSUInteger>(bottom - top + 1) };

    [encoder setRenderPipelineState:pipeline];
    [encoder setViewport:viewport];
    [encoder setScissorRect:scissor];
    [encoder setBlendColorRed:setup.blendConstant[0] green:setup.blendConstant[1] blue:setup.blendConstant[2] alpha:setup.blendConstant[3]];
    [encoder setVertexBuffer:gpuGeometry != nullptr ? gpuGeometry->corners : uploadBuffer offset:verticesOffset atIndex:0];
    [encoder setFragmentBuffer:uploadBuffer offset:constsOffset atIndex:0];
    [encoder setFragmentBuffer:gpuGeometry != nullptr ? gpuGeometry->planes : uploadBuffer offset:planesOffset atIndex:1];
    [encoder setFragmentBuffer:uploadBuffer offset:paramsOffset atIndex:2];
    [encoder setFragmentBuffer:uploadBuffer offset:faceOffset atIndex:3];
    [encoder setFragmentBuffer:uploadBuffer offset:0 atIndex:4];
    [encoder setFragmentBuffer:gpuGeometry != nullptr ? gpuGeometry->entries : uploadBuffer offset:inverseWOffset atIndex:5];
    [encoder setFragmentBuffer:depthTarget != nullptr ? depthTarget->buffer : gmemBuffer offset:0 atIndex:6];

    for (Types::U32 slot = 0; slot < GpuMetalMsl::TEXTURE_SLOTS; ++slot)
    {
        if (!boundTextures[slot]) continue;

        const bool volume = [boundTextures[slot] textureType] == MTLTextureType3D;

        [encoder setFragmentTexture:boundTextures[slot] atIndex:volume ? slot + GpuMetalMsl::TEXTURE_SLOTS : slot];
    }

    for (Types::U32 index = 0; index < GpuMetalMsl::NATIVE_SAMPLER_SLOTS; ++index)
    {
        if (boundSamplers[index]) [encoder setFragmentSamplerState:boundSamplers[index] atIndex:index];
    }

    if (encoderResources.size() > openResourceCount)
    {
        [encoder useResources:EncoderResources() + openResourceCount count:encoderResources.size() - openResourceCount
                        usage:MTLResourceUsageRead
                       stages:MTLRenderStageFragment];
        openResourceCount = encoderResources.size();
    }

    for (Types::U32 sample = 0; sample < samples; ++sample)
    {
        [encoder setVertexBuffer:uploadBuffer offset:vertexParamsOffsets[sample] atIndex:1];
        [encoder drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:triangleCount * 3u];
    }

    return EncodeResult::Done;
}

static bool ForcedSoftware(const GpuMetal::DrawRequest& request)
{
    static const char* text = std::getenv(GpuMetal::SOFTWARE_ENV);

    if (text == nullptr) return false;

    for (const char* cursor = text; *cursor != '\0';)
    {
        char* end = nullptr;
        const unsigned long submission = std::strtoul(cursor, &end, 10);
        unsigned long ordinal = 0xFFFFFFFFul;

        if (end == cursor) return false;
        if (*end == ':') ordinal = std::strtoul(end + 1, &end, 10);
        if (submission == request.submission && (ordinal == 0xFFFFFFFFul || ordinal == request.ordinal)) return true;
        if (*end != ',') return false;

        cursor = end + 1;
    }

    return false;
}

static void TraceDraw(const GpuMetal::DrawRequest& request)
{
    static const bool enabled = std::getenv(GpuMetal::TRACE_ENV) != nullptr;

    if (!enabled) return;

    const GpuState::Setup& setup = *request.setup;

    LOG_INFO(Log::Category::Device,
             "gpu metal: draw %u.%u program %016llx triangles %zu locations %u prefetches %u ij %x %x %x %x %x %x frag %x targets %u "
             "output %x/%u control %x blend %x format %x sysmem %u",
             request.submission, request.ordinal, static_cast<unsigned long long>(request.programKey),
             request.gpuGeometry != 0u ? static_cast<std::size_t>(gpuGeometries[request.gpuGeometry].triangles) : request.triangles->size(),
             setup.locationCount, setup.prefetchCount, setup.ij[0], setup.ij[1], setup.ij[2], setup.ij[3], setup.ij[4], setup.ij[5],
             setup.fragCoordRegid, request.targetCount, request.targets[0].outputRegid, request.targets[0].outputHalf ? 1u : 0u,
             request.targets[0].control, request.targets[0].blend, request.targets[0].format, request.targets[0].sysmem ? 1u : 0u);

    static const GpuState::Vertex none = {};
    const bool haveVertex = request.gpuGeometry == 0u && !request.triangles->empty();
    const GpuState::Vertex& vertex = haveVertex ? (*request.triangles)[0].vertex[0] : none;

    LOG_INFO(Log::Category::Device, "gpu metal:   area %d,%d-%d,%d target %ux%u at 0x%llx offset %d,%d vertex %.2f,%.2f,%.3f w %.3f", request.area.x1,
             request.area.y1, request.area.x2, request.area.y2, request.targets[0].target.desc.width, request.targets[0].target.desc.height,
             static_cast<unsigned long long>(request.targets[0].target.desc.address), request.targets[0].offsetX, request.targets[0].offsetY,
             vertex.window[0], vertex.window[1], vertex.window[2], vertex.clip[3]);
}

static bool DrawEncoded(const GpuMemory::Space& space, const GpuMetal::DrawRequest& request);

bool GpuMetal::Draw(const GpuMemory::Space& space, const GpuMetal::DrawRequest& request)
{
    const Types::U64 started = HostNanos();
    const bool drawn = DrawEncoded(space, request);

    counters.encodeNanos += HostNanos() - started;

    return drawn;
}

static bool DrawEncoded(const GpuMemory::Space& space, const GpuMetal::DrawRequest& request)
{
    if (!Prepare()) return false;
    if (ForcedSoftware(request)) return false;

    TraceDraw(request);
    const bool stagedBuffer = StagesDepthStencil(request);
    const bool separateStencil = request.stencil && request.depth && request.stencilAddress != request.depthAddress;

    if (separateStencil && (request.depthSysmem || request.stencilSysmem)) return RefuseDraw("separate system-memory stencil buffer", request.stencilAddress);
    if (request.stencil && !stagedBuffer && (request.stencilAddress < GpuExec::GMEM_IOVA || !gmemBuffer)) return RefuseDraw("stencil buffer outside gmem", request.stencilAddress);
    if (request.depth && !stagedBuffer && (request.depthAddress < GpuExec::GMEM_IOVA || !gmemBuffer)) return RefuseDraw("depth buffer outside gmem", request.depthAddress);
    if (stagedBuffer && !request.depthStencilPlan.enabled) return RefuseDraw("system-memory depth buffer without a plan", request.depthAddress);
    if (request.setup->samples != 1u && stagedBuffer) return RefuseDraw("multisampled system-memory depth or stencil buffer", request.setup->samples);
    if (request.setup->prefetchCount > GpuMetalMsl::PREFETCH_SLOTS) return RefuseDraw("prefetch count", request.setup->prefetchCount);

    Types::U32 outputMask = 0u;
    Types::I32 offsetX = 0;
    Types::I32 offsetY = 0;
    bool haveOffset = false;

    for (Types::U32 index = 0; index < request.targetCount; ++index)
    {
        const GpuState::TargetPlan& plan = request.targets[index];

        if (!plan.enabled) continue;
        if (index >= GpuMetalMsl::OUTPUT_SLOTS) return RefuseDraw("render target index", index);
        if (plan.sysmem && request.setup->samples != 1u) return RefuseDraw("multisampled system-memory render target", index);

        MTLPixelFormat pixelFormat = MTLPixelFormatInvalid;

        if (!PixelFormat(plan.format, plan.swap, pixelFormat)) return RefuseDraw("render target format", plan.format);
        if (haveOffset && (plan.offsetX != offsetX || plan.offsetY != offsetY)) return RefuseDraw("render targets at different offsets", index);

        offsetX = plan.offsetX;
        offsetY = plan.offsetY;
        haveOffset = true;
        outputMask |= 1u << index;
    }

    if (outputMask == 0u && !request.depth && !request.stencil) return RefuseDraw("no enabled render target", 0u);
    if (outputMask == 0u && request.passWidth == 0u) return RefuseDraw("no pass size for a colorless draw", 0u);

    if ((outputMask & 1u) != 0u && UsesDualSource(request.targets[0]))
    {
        if (request.targetCount < 2u || request.targets[1].outputRegid == GpuRegs::REGID_NONE)
        {
            return RefuseDraw("dual-source blend without a second output", request.targets[0].blend);
        }

        outputMask = 1u | DUAL_SOURCE_FLAG;
    }

    static const Ir3::Program emptyProgram = {};
    const GpuMetalMsl::FragmentLayout layout = LayoutFor(request);
    const ProgramEntry* program = ProgramFor(request.program != nullptr ? *request.program : emptyProgram, request.programKey, request.merged,
                                             outputMask, layout);

    if (program == nullptr) return false;

    id<MTLRenderPipelineState> pipeline = PipelineFor(request, *program, outputMask, false);

    if (!pipeline) return RefuseDraw("render pipeline", request.programKey);

    for (Types::U32 attempt = 0; attempt < 2u; ++attempt)
    {
        const EncodeResult result = EncodeDraw(space, request, *program, pipeline, outputMask);

        if (result == EncodeResult::Refused) return false;

        if (result == EncodeResult::Done)
        {
            ++counters.draws;

            return true;
        }

        Continue();
    }

    return RefuseDraw("draw did not fit in the upload buffer", 0u);
}

struct ComputeEntry
{
    ProgramState state;
    bool ready;
    bool hasPreamble;
    id<MTLComputePipelineState> pipeline;
    id<MTLComputePipelineState> prepass;
};

struct CompiledCompute
{
    Types::U64 key;
    id<MTLComputePipelineState> pipeline;
    id<MTLComputePipelineState> prepass;
};

static std::unordered_map<Types::U64, ComputeEntry> computePrograms;
static std::mutex compiledComputeMutex;
static std::vector<CompiledCompute> compiledComputes;
static id<MTLBuffer> vertexInBuffer;
static id<MTLBuffer> vertexOutBuffer;
static id<MTLBuffer> lastVertexOutput;

struct BufferHold
{
    id<MTLBuffer> buffer;

    ~BufferHold()
    {
        [buffer release];
    }
};

static id<MTLComputePipelineState> setupPipeline;
static bool setupPipelineFailed;

static bool VertexBuffer(id<MTLBuffer>& buffer, Types::U64 bytes)
{
    const Types::U64 wanted = std::max<Types::U64>(bytes, 16ull);

    if (buffer && [buffer length] >= wanted) return true;
    if (buffer) [buffer release];

    buffer = [device newBufferWithLength:wanted options:MTLResourceStorageModeShared];

    return buffer != nil;
}

static id<MTLLibrary> CompileNow(const std::string& source)
{
    MTLCompileOptions* options = [[MTLCompileOptions alloc] init];
    NSError* error = nil;

    [options setLanguageVersion:MTLLanguageVersion3_1];
    [options setMathMode:MTLMathModeRelaxed];
    [options setMathFloatingPointFunctions:MTLMathFloatingPointFunctionsFast];
    ++counters.compiles;

    const Types::U64 start = HostNanos();
    id<MTLLibrary> library = [device newLibraryWithSource:[NSString stringWithUTF8String:source.c_str()] options:options error:&error];

    counters.compileNanos += HostNanos() - start;
    [options release];

    if (!library) LOG_WARN(Log::Category::Device, "gpu metal: compute compilation failed: %s", [[error localizedDescription] UTF8String]);

    return library;
}

static id<MTLComputePipelineState> BuildComputePipeline(const std::string& source, const char* name, Types::U64 programKey)
{
    MTLCompileOptions* options = [[MTLCompileOptions alloc] init];
    NSError* error = nil;
    const Types::U64 start = HostNanos();

    [options setLanguageVersion:MTLLanguageVersion3_1];
    [options setMathMode:MTLMathModeRelaxed];
    [options setMathFloatingPointFunctions:MTLMathFloatingPointFunctionsFast];

    id<MTLLibrary> library = [device newLibraryWithSource:[NSString stringWithUTF8String:source.c_str()] options:options error:&error];

    [options release];

    if (!library)
    {
        LOG_WARN(Log::Category::Device, "gpu metal: compute program 0x%llx compilation failed: %s", static_cast<unsigned long long>(programKey),
                 [[error localizedDescription] UTF8String]);

        return nil;
    }

    id<MTLFunction> function = [library newFunctionWithName:[NSString stringWithUTF8String:name]];
    id<MTLComputePipelineState> pipeline = function ? [device newComputePipelineStateWithFunction:function error:&error] : nil;
    const Types::U64 elapsed = HostNanos() - start;

    [function release];
    [library release];

    if (!pipeline)
    {
        LOG_WARN(Log::Category::Device, "gpu metal: compute program 0x%llx pipeline %s failed: %s", static_cast<unsigned long long>(programKey), name,
                 error ? [[error localizedDescription] UTF8String] : "missing entry point");
    }

    if (elapsed >= SLOW_OPERATION_NANOS)
    {
        LOG_INFO(Log::Category::Device, "gpu metal: compute program 0x%llx %s took %.2f ms", static_cast<unsigned long long>(programKey), name,
                 static_cast<double>(elapsed) / 1e6);
    }

    return pipeline;
}

static void CompileComputeAsync(Types::U64 key, Types::U64 programKey, const std::string& source, const std::string& prepassSource)
{
    const std::string main = source;
    const std::string preamble = prepassSource;

    counters.compiles += preamble.empty() ? 1u : 2u;

    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        id<MTLComputePipelineState> prepass = preamble.empty() ? nil : BuildComputePipeline(preamble, "Dm2qPrepass", programKey);
        id<MTLComputePipelineState> pipeline = preamble.empty() || prepass ? BuildComputePipeline(main, "Dm2qCompute", programKey) : nil;
        std::lock_guard<std::mutex> lock(compiledComputeMutex);

        compiledComputes.push_back(CompiledCompute{ key, pipeline, prepass });
    });
}

static void CollectCompiledCompute()
{
    std::vector<CompiledCompute> arrived;

    {
        std::lock_guard<std::mutex> lock(compiledComputeMutex);

        arrived.swap(compiledComputes);
    }

    for (const CompiledCompute& compiled : arrived)
    {
        const auto found = computePrograms.find(compiled.key);

        if (found == computePrograms.end() || found->second.state != ProgramState::Compiling)
        {
            [compiled.pipeline release];
            [compiled.prepass release];
            continue;
        }

        ComputeEntry& entry = found->second;
        const bool complete = compiled.pipeline && (!entry.hasPreamble || compiled.prepass);

        entry.pipeline = compiled.pipeline;
        entry.prepass = compiled.prepass;
        entry.state = complete ? ProgramState::Ready : ProgramState::Failed;
        entry.ready = complete;
    }
}

static const ComputeEntry* ComputeFor(const GpuMetal::DispatchRequest& request)
{
    const Types::U64 key = Mix(request.programKey, GpuMetalMsl::ComputeKey(request.layout));

    CollectCompiledCompute();

    const auto found = computePrograms.find(key);

    if (found != computePrograms.end())
    {
        if (found->second.state == ProgramState::Compiling) RefuseDraw("compute program still compiling", request.programKey);

        return found->second.ready ? &found->second : nullptr;
    }

    ComputeEntry& entry = computePrograms[key];
    const Ir3::Program& program = *request.program;
    Ir3Msl::Options options = {};
    Ir3Msl::Output output;

    entry = {};
    entry.state = ProgramState::Failed;
    options.name = "compute";
    options.compute = true;
    options.sampling = true;
    options.vertex = request.layout.vertex != 0u;

    if (!Ir3Msl::Translate(program, options, output))
    {
        RefuseDraw(output.unsupportedReason != nullptr ? output.unsupportedReason : "compute translation failed", output.firstUnsupported);

        return nullptr;
    }

    if (options.vertex && !output.simdWaves)
    {
        RefuseDraw("vertex shader with wave operations", request.programKey);

        return nullptr;
    }

    entry.hasPreamble = HasPreamble(program);

    std::string prepassSource;

    if (entry.hasPreamble)
    {
        Ir3Msl::Options prepassOptions = {};
        Ir3Msl::Output prepassOutput;

        prepassOptions.name = "prepass";
        prepassOptions.preambleOnly = true;
        prepassOptions.sampling = true;

        if (!Ir3Msl::Translate(program, prepassOptions, prepassOutput))
        {
            RefuseDraw(prepassOutput.unsupportedReason != nullptr ? prepassOutput.unsupportedReason : "compute preamble translation failed",
                       prepassOutput.firstUnsupported);

            return nullptr;
        }

        prepassSource = GpuMetalMsl::PrepassSource(prepassOutput.source, prepassOutput.privateComponents, request.merged);
    }

    const std::string source = GpuMetalMsl::ComputeSource(output.source, output.privateComponents, request.merged, output.simdWaves, request.layout);

    DumpProgram(program, request.programKey, source);

    entry.state = ProgramState::Compiling;
    CompileComputeAsync(key, request.programKey, source, prepassSource);

    const Types::U64 limit = std::getenv(GpuMetal::SYNC_COMPILE_ENV) != nullptr ? ~0ull : GpuMetal::COMPUTE_COMPILE_WAIT_NANOS;
    const Types::U64 start = HostNanos();

    while (entry.state == ProgramState::Compiling && HostNanos() - start < limit)
    {
        std::this_thread::sleep_for(std::chrono::microseconds(200));
        CollectCompiledCompute();
    }

    if (entry.state == ProgramState::Compiling) RefuseDraw("compute program still compiling", request.programKey);

    return entry.ready ? &entry : nullptr;
}

static bool BindImage(const GpuMemory::Space& space, Types::U64 descriptorIova, GpuMetalMsl::ImageEntry& entry)
{
    Types::U32 words[GpuTexture::DESCRIPTOR_DWORDS] = {};
    GpuTexture::Descriptor descriptor = {};

    entry = {};

    if (!GpuMemory::Read(space, descriptorIova, words, sizeof(words))) return RefuseDraw("image descriptor unreadable", descriptorIova);

    GpuTexture::DecodeDescriptor(words, descriptor);

    const Surface::Desc& desc = descriptor.desc;
    Types::U32 bits[4] = {};
    Types::U32 numeric = 0u;
    const Types::U32 bytes = Surface::BytesPerPixel(desc.format);

    if (desc.address == 0u || bytes == 0u || bytes > 16u) return RefuseDraw("image descriptor", desc.format);
    if (!Surface::ComponentLayout(desc.format, bits, numeric)) return RefuseDraw("image format", desc.format);

    entry.bytes = bytes;
    entry.components = Surface::ComponentCount(desc.format);
    entry.numeric = numeric;
    entry.swap = desc.swap;
    entry.alpha = desc.format == Surface::FMT6_A8_UNORM ? 1u : 0u;

    for (Types::U32 component = 0; component < entry.components && component < 4u; ++component) entry.packedBits |= bits[component] << (component * 8u);

    if (descriptor.type == GpuTexture::TYPE_BUFFER)
    {
        const Types::U64 span = (static_cast<Types::U64>(descriptor.startOffset) + descriptor.elements) * bytes;
        const Types::U64 first = desc.address & ~GpuMemory::PAGE_OFFSET_MASK;
        const Types::U64 count = (AlignUp(desc.address + std::max<Types::U64>(span, 1u), GpuMemory::PAGE_BYTES) - first) / GpuMemory::PAGE_BYTES;

        if (count > 0x100000ull) return RefuseDraw("image buffer size", span);
        if (!SettleOverlaps(desc.address, span, nullptr)) return RefuseDraw("image buffer write-back", desc.address);

        entry.layout.address = desc.address;
        entry.layout.pageBase = first;
        entry.layout.pageCount = static_cast<Types::U32>(count);
        entry.layout.pitch = static_cast<Types::U32>(std::min<Types::U64>(span, 0xFFFFFFFFull));
        entry.layout.bytesPerPixel = 1u;
        entry.layout.blockWidth = 1u;
        entry.layout.blockHeight = 1u;

        if (!MapPages(space, first, entry.layout.pageCount, true, entry.layout.pageIndex)) return RefuseDraw("image buffer pages", desc.address);

        entry.elements = descriptor.elements;
        entry.startOffset = descriptor.startOffset;
        entry.buffer = 1u;
        entry.valid = 1u;
        NoteWritten(desc.address, span);

        return true;
    }

    const Types::U32 depth = std::max(descriptor.depth, 1u);

    GpuSurface::Target target = {};
    Surface::View view;

    target.desc = desc;
    target.gmem = false;

    if (!GpuSurface::Open(target, space, view, "compute image")) return RefuseDraw("image surface", desc.address);
    if (view.splitChannels) return RefuseDraw("image with split channels", desc.format);

    GpuDump::NoteTarget(target);

    const Types::U64 bytesSpan = SurfaceBytes(view) + static_cast<Types::U64>(depth - 1u) * descriptor.arrayPitch;

    if (!SettleOverlaps(desc.address, bytesSpan, nullptr)) return RefuseDraw("image write-back", desc.address);

    if (desc.ubwc)
    {
        if (PendingGpuWrites(desc.address, bytesSpan)) GpuMetal::Flush();

        if (depth > 1u)
        {
            if (!LayeredUbwcReady(space, desc, depth, descriptor.arrayPitch, descriptor.flagArrayPitch, true))
            {
                return RefuseDraw("layered UBWC image", desc.address);
            }
        }
        else
        {
            if (!Types::IsOk(Surface::BeginRead(view, 0u, 0u, desc.width, desc.height))) return RefuseDraw("image read", desc.address);
            if (!Types::IsOk(Surface::BeginWrite(view, 0u, 0u, desc.width, desc.height))) return RefuseDraw("image write", desc.address);
        }
    }

    if (!Layout(space, view, true, entry.layout)) return RefuseDraw("image pages", desc.address);
    if (!ExtendLayers(space, depth, descriptor.arrayPitch, entry.layout)) return RefuseDraw("image layer pages", desc.address);

    entry.width = desc.width;
    entry.height = desc.height;
    entry.depth = depth;
    entry.arrayPitchLow = static_cast<Types::U32>(descriptor.arrayPitch);
    entry.arrayPitchHigh = static_cast<Types::U32>(descriptor.arrayPitch >> 32);
    entry.valid = 1u;
    NoteWritten(desc.address, bytesSpan);

    return true;
}

static bool MapRange(const GpuMemory::Space& space, Types::U64 address, Types::U64 bytes, Types::U64& pageBase, Types::U32& pageIndex,
                     Types::U32& pageCount)
{
    pageBase = address & ~GpuMemory::PAGE_OFFSET_MASK;
    pageIndex = 0u;
    pageCount = 0u;

    if (bytes == 0u) return true;

    const Types::U64 count = (AlignUp(address + bytes, GpuMemory::PAGE_BYTES) - pageBase) / GpuMemory::PAGE_BYTES;

    if (count > GpuMetal::MAX_FETCH_PAGES) return RefuseDraw("vertex buffer range", bytes);

    pageCount = static_cast<Types::U32>(count);

    return MapPages(space, pageBase, pageCount, false, pageIndex);
}

static bool MapFetch(const GpuMemory::Space& space, GpuMetalMsl::VertexFetch& fetch)
{
    const Types::U64 indexBytes = fetch.indexed != 0u ? static_cast<Types::U64>(fetch.count) * fetch.indexBytes : 0u;

    if (!MapRange(space, fetch.indexBase, indexBytes, fetch.indexPageBase, fetch.indexPageIndex, fetch.indexPageCount)) return false;

    for (Types::U32 index = 0; index < fetch.attributeCount && index < GpuMetalMsl::FETCH_ATTRIBUTES; ++index)
    {
        GpuMetalMsl::VertexAttribute& attribute = fetch.attributes[index];

        if (!MapRange(space, attribute.base, attribute.size, attribute.pageBase, attribute.pageIndex, attribute.pageCount)) return false;
    }

    return true;
}

bool GpuMetal::Dispatch(const GpuMemory::Space& space, const GpuMetal::DispatchRequest& request)
{
    static const char* forced = std::getenv(GpuMetal::COMPUTE_SOFTWARE_ENV);

    if (!Prepare() || forced != nullptr || request.program == nullptr) return false;

    const Types::U64 started = HostNanos();
    const Types::U32 threads = request.layout.local[0] * request.layout.local[1] * request.layout.local[2];

    if (threads == 0u || threads > GpuMetal::MAX_COMPUTE_THREADS) return RefuseDraw("compute workgroup size", threads);

    const ComputeEntry* program = ComputeFor(request);

    if (program == nullptr) return false;
    if ([program->pipeline maxTotalThreadsPerThreadgroup] < threads) return RefuseDraw("compute workgroup exceeds pipeline limit", threads);

    const bool vertex = request.layout.vertex != 0u;
    const bool gpuFetch = request.layout.vertex == GpuMetalMsl::VERTEX_GPU_FETCH;

    if (gpuFetch && (request.vertexFetch == nullptr || request.vertexOut != nullptr)) return false;

    const Types::U32 vertexIoWords = vertex ? GpuMetalMsl::VERTEX_IO_HEADER + request.vertexIo[0] + request.vertexIo[1] : 0u;
    const Types::U64 inBytes = vertex ? static_cast<Types::U64>(request.vertexIo[0]) * request.vertexIo[2] * 4ull : 0ull;
    const Types::U64 outBytes = vertex ? static_cast<Types::U64>(request.vertexIo[1]) * request.vertexIo[2] * 4ull : 0ull;

    const bool readback = vertex && request.vertexOut != nullptr;
    id<MTLBuffer> inBuffer = nil;
    id<MTLBuffer> outBuffer = nil;

    if (readback)
    {
        if (!VertexBuffer(vertexInBuffer, inBytes) || !VertexBuffer(vertexOutBuffer, outBytes)) return RefuseDraw("vertex buffers", outBytes);
        if (inBytes != 0u) std::memcpy([vertexInBuffer contents], request.vertexIn, inBytes);

        inBuffer = [vertexInBuffer retain];
        outBuffer = [vertexOutBuffer retain];
    }
    else if (vertex)
    {
        inBuffer = inBytes != 0u ? [device newBufferWithBytes:request.vertexIn length:inBytes options:MTLResourceStorageModeShared]
                                 : [device newBufferWithLength:16u options:MTLResourceStorageModeShared];
        outBuffer = [device newBufferWithLength:std::max<Types::U64>(outBytes, 16u) options:MTLResourceStorageModePrivate];
    }

    const BufferHold inHold = { inBuffer };
    const BufferHold outHold = { outBuffer };

    if (vertex && (!inBuffer || !outBuffer)) return RefuseDraw("vertex buffers", outBytes);

    GpuMetal::DrawRequest draw = {};

    draw.submission = request.submission;
    draw.ordinal = request.ordinal;
    draw.setup = request.setup;
    draw.program = request.program;
    draw.programKey = request.programKey;
    draw.merged = request.merged;
    draw.uboCount = request.uboCount;

    for (Types::U32 slot = 0; slot < request.uboCount && slot < Ir3Msl::UBO_SLOTS; ++slot)
    {
        draw.uboAddress[slot] = request.uboAddress[slot];
        draw.uboSize[slot] = request.uboSize[slot];
    }

    for (Types::U32 attempt = 0; attempt < 2u; ++attempt)
    {
        static GpuMetalMsl::FragmentInterface face;
        static GpuMetalMsl::ImageEntry images[GpuMetalMsl::IMAGE_SLOTS];
        bool readsGmem = false;
        id<MTLTexture> boundTextures[GpuMetalMsl::TEXTURE_SLOTS] = {};
        id<MTLSamplerState> boundSamplers[GpuMetalMsl::NATIVE_SAMPLER_SLOTS] = {};

        face = {};

        if (!BindTextures(space, draw, face, readsGmem, boundTextures, boundSamplers) || !BindUbos(space, draw, face)) return false;
        if (readsGmem) return RefuseDraw("compute texture read from gmem", 0u);

        for (Types::U32 slot = 0; slot < request.imageCount && slot < GpuMetalMsl::IMAGE_SLOTS; ++slot)
        {
            if (!BindImage(space, request.imageDescriptors[slot], images[slot])) return false;
        }

        const Types::U32 constDwords = std::min(std::max(request.constDwords, 1u), GpuExec::CONST_DWORDS);
        const Types::U32 fullCount = request.program->fullComponents == 0u ? 1u : request.program->fullComponents;
        const Types::U32 params[Ir3Msl::PARAM_WORDS] = { constDwords, 1u, request.booleanMask, fullCount, request.merged ? 1u : 0u,
                                                         program->hasPreamble ? 1u : 0u };
        const Types::U32 prepassParams[Ir3Msl::PARAM_WORDS] = { constDwords, 1u, request.booleanMask, fullCount, request.merged ? 1u : 0u, 0u };
        Types::U64 constsOffset = 0;
        Types::U64 paramsOffset = 0;
        Types::U64 prepassParamsOffset = 0;
        Types::U64 faceOffset = 0;
        Types::U64 imagesOffset = 0;
        Types::U64 vertexIoOffset = 0;
        static GpuMetalMsl::VertexFetch fetch;

        if (gpuFetch) fetch = *request.vertexFetch;

        if ((gpuFetch && !MapFetch(space, fetch)) || !UploadData(request.consts, static_cast<Types::U64>(constDwords) * 4ull, 256ull, constsOffset) ||
            !UploadData(params, sizeof(params), 256ull, paramsOffset) || !UploadData(prepassParams, sizeof(prepassParams), 256ull, prepassParamsOffset) ||
            !UploadData(&face, sizeof(face), 256ull, faceOffset) || !UploadData(images, sizeof(images), 256ull, imagesOffset) ||
            (vertex && !UploadData(request.vertexIo, static_cast<Types::U64>(vertexIoWords) * 4ull, 256ull, vertexIoOffset)))
        {
            Continue();

            continue;
        }

        EnsureCommandBuffer();
        ClosePass();

        if (program->hasPreamble)
        {
            id<MTLComputeCommandEncoder> prepass = NewComputeEncoder(ProfileKind::Prepass);

            [prepass waitForFence:orderFence];
            [prepass setComputePipelineState:program->prepass];
            [prepass setBuffer:uploadBuffer offset:constsOffset atIndex:0];
            [prepass setBuffer:uploadBuffer offset:prepassParamsOffset atIndex:1];
            [prepass setBuffer:uploadBuffer offset:0 atIndex:2];
            [prepass setBuffer:uploadBuffer offset:faceOffset atIndex:3];
            [prepass useResources:EncoderResources() count:encoderResources.size() usage:MTLResourceUsageRead];
            [prepass dispatchThreads:MTLSizeMake(1, 1, 1) threadsPerThreadgroup:MTLSizeMake(1, 1, 1)];
            [prepass updateFence:orderFence];
            [prepass endEncoding];
        }

        const std::size_t spansBefore = profileSpans.size();
        id<MTLComputeCommandEncoder> encoder = NewComputeEncoder(ProfileKind::Compute);

        if (profileSpans.size() > spansBefore)
        {
            const Types::U64 invocations = static_cast<Types::U64>(request.groups[0]) * request.groups[1] * request.groups[2] * threads;

            profileSpans.back().key = (request.programKey & ~0xFFFFFFFFull) | std::min<Types::U64>(invocations, 0xFFFFFFFFull);
        }

        [encoder waitForFence:orderFence];
        [encoder setComputePipelineState:program->pipeline];
        [encoder setBuffer:uploadBuffer offset:constsOffset atIndex:0];
        [encoder setBuffer:uploadBuffer offset:paramsOffset atIndex:1];
        [encoder setBuffer:uploadBuffer offset:0 atIndex:2];
        [encoder setBuffer:uploadBuffer offset:faceOffset atIndex:3];
        [encoder setBuffer:uploadBuffer offset:imagesOffset atIndex:4];

        if (gpuFetch)
        {
            [encoder setBytes:&fetch length:sizeof(fetch) atIndex:5];
            [encoder setBuffer:outBuffer offset:0 atIndex:6];
            [encoder setBuffer:uploadBuffer offset:vertexIoOffset atIndex:7];
        }
        else if (vertex)
        {
            [encoder setBuffer:inBuffer offset:0 atIndex:5];
            [encoder setBuffer:outBuffer offset:0 atIndex:6];
            [encoder setBuffer:uploadBuffer offset:vertexIoOffset atIndex:7];
        }

        for (Types::U32 slot = 0; slot < GpuMetalMsl::TEXTURE_SLOTS; ++slot)
        {
            if (!boundTextures[slot]) continue;

            const bool volume = [boundTextures[slot] textureType] == MTLTextureType3D;

            [encoder setTexture:boundTextures[slot] atIndex:volume ? slot + GpuMetalMsl::TEXTURE_SLOTS : slot];
        }

        for (Types::U32 index = 0; index < GpuMetalMsl::NATIVE_SAMPLER_SLOTS; ++index)
        {
            if (boundSamplers[index]) [encoder setSamplerState:boundSamplers[index] atIndex:index];
        }

        [encoder useResources:EncoderResources() count:encoderResources.size() usage:MTLResourceUsageRead | MTLResourceUsageWrite];
        [encoder dispatchThreadgroups:MTLSizeMake(request.groups[0], request.groups[1], request.groups[2])
                threadsPerThreadgroup:MTLSizeMake(threads, 1, 1)];
        [encoder updateFence:orderFence];
        [encoder endEncoding];

        ++counters.dispatches;
        counters.encodeNanos += HostNanos() - started;

        if (readback)
        {
            GpuMetal::Flush();
            std::memcpy(request.vertexOut, [vertexOutBuffer contents], outBytes);
        }
        else if (vertex)
        {
            [lastVertexOutput release];
            lastVertexOutput = [outBuffer retain];
        }

        if (vertex) ++counters.vertexDispatches;

        return true;
    }

    return RefuseDraw("dispatch did not fit in the upload buffer", 0u);
}

static bool SetupPipelineReady()
{
    if (setupPipeline) return true;
    if (setupPipelineFailed) return false;

    id<MTLLibrary> library = CompileNow(GpuMetalMsl::SetupKernel());

    if (library)
    {
        setupPipeline = Pipeline(library, "Dm2qSetup");
        [library release];
    }

    setupPipelineFailed = !setupPipeline;

    return setupPipeline != nil;
}

bool GpuMetal::GeometrySupported()
{
    return Prepare() && SetupPipelineReady();
}

static void DropGeometry(GpuGeometry& geometry)
{
    [geometry.planes release];
    [geometry.corners release];
    [geometry.entries release];
    gpuGeometryBytes -= std::min(gpuGeometryBytes, geometry.bytes);
    geometry = {};
}

bool GpuMetal::BuildGeometry(const GpuMemory::Space& space, const GpuMetal::GeometryRequest& request)
{
    if (!Prepare() || request.table == nullptr || !SetupPipelineReady()) return false;
    if (request.slots == nullptr && request.params.identitySlots == 0u) return false;

    const GpuMetalMsl::SetupParams& params = request.params;
    const Types::U64 primitives = static_cast<Types::U64>(params.primitives) * params.instances;
    const Types::U64 slots = primitives * GpuMetalMsl::SETUP_SLOTS_PER_PRIMITIVE;
    static const bool traced = std::getenv(GpuMetal::TRACE_ENV) != nullptr;

    if (traced)
    {
        LOG_INFO(Log::Category::Device, "gpu metal: geometry for draw %u.%u vertex program %016llx primitives %u instances %u", request.vertex.submission,
                 request.vertex.ordinal, static_cast<unsigned long long>(request.vertex.programKey), params.primitives, params.instances);

        const GpuMetalMsl::VertexFetch* fetch = request.vertex.vertexFetch;

        for (Types::U32 index = 0; fetch != nullptr && index < fetch->attributeCount; ++index)
        {
            const GpuMetalMsl::VertexAttribute& attribute = fetch->attributes[index];
            Types::U32 data[8] = {};

            GpuMemory::Read(space, attribute.base + attribute.offset, data, sizeof(data));
            LOG_INFO(Log::Category::Device,
                     "gpu metal:   attribute %u at 0x%llx offset %u stride %u regid %u mask %x components %u bits %u numeric %u packed %u float %u swap %u: "
                     "%08x %08x %08x %08x %08x %08x %08x %08x",
                     index, static_cast<unsigned long long>(attribute.base), attribute.offset, attribute.stride, attribute.regid, attribute.mask,
                     attribute.components, attribute.bits, attribute.numeric, attribute.packed, attribute.toFloat, attribute.swap, data[0], data[1],
                     data[2], data[3], data[4], data[5], data[6], data[7]);
        }
    }

    if (primitives == 0u || primitives > 0xFFFFFFFFull / GpuMetalMsl::SETUP_SLOTS_PER_PRIMITIVE) return false;

    const Types::U64 planeBytes = std::max<Types::U64>(slots * params.planeStride * 4ull, 16ull);
    const Types::U64 cornerBytes = slots * 3ull * 16ull;
    const Types::U64 entryBytes = slots * GpuMetalMsl::TRIANGLE_ENTRY_WORDS * 4ull;

    [lastVertexOutput release];
    lastVertexOutput = nil;

    if (!GpuMetal::Dispatch(space, request.vertex) || !lastVertexOutput) return false;

    const BufferHold outputs = { lastVertexOutput };

    lastVertexOutput = nil;

    const BufferHold slotBuffer = { request.slots != nullptr ? [device newBufferWithBytes:request.slots
                                                                                    length:std::max<Types::U64>(request.slotCount * 4ull, 4ull)
                                                                                   options:MTLResourceStorageModeShared]
                                                             : [device newBufferWithLength:4u options:MTLResourceStorageModeShared] };
    GpuGeometry geometry = {};

    geometry.planes = [device newBufferWithLength:planeBytes options:MTLResourceStorageModePrivate];
    geometry.corners = [device newBufferWithLength:cornerBytes options:MTLResourceStorageModePrivate];
    geometry.entries = [device newBufferWithLength:entryBytes options:MTLResourceStorageModePrivate];
    geometry.triangles = static_cast<Types::U32>(slots);
    geometry.bytes = planeBytes + cornerBytes + entryBytes;

    if (!slotBuffer.buffer || !geometry.planes || !geometry.corners || !geometry.entries)
    {
        [geometry.planes release];
        [geometry.corners release];
        [geometry.entries release];

        return RefuseDraw("geometry buffers", geometry.bytes);
    }

    EnsureCommandBuffer();
    ClosePass();

    id<MTLComputeCommandEncoder> encoder = NewComputeEncoder(ProfileKind::Compute);

    [encoder waitForFence:orderFence];
    [encoder setComputePipelineState:setupPipeline];
    [encoder setBytes:&params length:sizeof(params) atIndex:0];
    [encoder setBuffer:outputs.buffer offset:0 atIndex:1];
    [encoder setBuffer:slotBuffer.buffer offset:0 atIndex:2];
    [encoder setBytes:request.table length:sizeof(GpuMetalMsl::SetupTable) atIndex:3];
    [encoder setBuffer:geometry.planes offset:0 atIndex:4];
    [encoder setBuffer:geometry.corners offset:0 atIndex:5];
    [encoder setBuffer:geometry.entries offset:0 atIndex:6];
    [encoder dispatchThreads:MTLSizeMake(static_cast<NSUInteger>(primitives), 1, 1) threadsPerThreadgroup:MTLSizeMake(GpuMetalMsl::SETUP_GROUP, 1, 1)];
    [encoder updateFence:orderFence];
    [encoder endEncoding];

    GpuMetal::ReleaseGeometry(request.key);
    gpuGeometries[request.key] = geometry;
    gpuGeometryBytes += geometry.bytes;
    ++counters.geometryBuilds;
    counters.geometryTriangles += primitives;

    return true;
}

bool GpuMetal::HasGeometry(Types::U64 key)
{
    return gpuGeometries.find(key) != gpuGeometries.end();
}

Types::U64 GpuMetal::GeometryBytes()
{
    return gpuGeometryBytes;
}

Types::U64 GpuMetal::NativeTextureBytes()
{
    return nativeBytes.load(std::memory_order_relaxed);
}

Types::U64 GpuMetal::DecodedTextureBytes()
{
    return decodedBytes.load(std::memory_order_relaxed);
}

void GpuMetal::ReleaseGeometry(Types::U64 key)
{
    const auto found = gpuGeometries.find(key);

    if (found == gpuGeometries.end()) return;

    DropGeometry(found->second);
    gpuGeometries.erase(found);
}

void GpuMetal::ReleaseAllGeometry()
{
    for (auto& entry : gpuGeometries) DropGeometry(entry.second);

    gpuGeometries.clear();
    gpuGeometryBytes = 0u;
}

void GpuMetal::ReleaseGuestResources()
{
    if (!device) return;

    const Types::U64 ticket = GpuMetal::Submit();
    GpuMetal::WaitForTicket(ticket != 0u ? ticket : nextTicket);

    for (auto& entry : nativeTextures) [entry.second.texture release];
    nativeTextures.clear();
    nativeBytes = 0u;

    for (auto& entry : decodedTextures)
    {
        if (entry.second.buffer != nil) [entry.second.buffer release];
    }
    decodedTextures.clear();
    decodedBytes = 0u;

    for (auto& entry : wrapped) [entry.second.buffer release];
    wrapped.clear();

    GpuMetal::ReleaseAllGeometry();
}

static bool Outstanding()
{
    if (commandBuffer || !writtenRanges.empty()) return true;

    for (const StagedTarget& target : staged)
    {
        if (target.loaded) return true;
    }

    return false;
}

bool GpuMetal::Pending()
{
    return Outstanding();
}

static bool PendingGpuWrites(Types::U64 iova, Types::U64 bytes);

bool GpuMetal::PendingWrites(Types::U64 iova, Types::U64 bytes)
{
    return PendingGpuWrites(iova, bytes);
}

static bool Overlaps(const std::vector<WrittenRange>& ranges, Types::U64 iova, Types::U64 bytes)
{
    for (const WrittenRange& range : ranges)
    {
        if (iova < range.address + range.bytes && range.address < iova + bytes) return true;
    }

    return false;
}

static bool WrittenByGpu(Types::U64 iova, Types::U64 bytes)
{
    if (Overlaps(writtenRanges, iova, bytes)) return true;

    for (const StagedTarget& target : staged)
    {
        if (target.loaded && iova < target.address + target.bytes && target.address < iova + bytes) return true;
    }

    return false;
}

static bool PendingGpuWrites(Types::U64 iova, Types::U64 bytes)
{
    if (WrittenByGpu(iova, bytes)) return true;

    for (const DeferredWrite& write : deferredWrites)
    {
        if (iova < write.iova + write.bytes && write.iova < iova + bytes) return true;
    }

    for (const InFlight& entry : inflight)
    {
        if (!GpuMetal::Completed(entry.ticket) && Overlaps(entry.ranges, iova, bytes)) return true;
    }

    return false;
}

static void WaitForOverlappingTickets(Types::U64 iova, Types::U64 bytes)
{
    for (auto entry = inflight.rbegin(); entry != inflight.rend(); ++entry)
    {
        if (GpuMetal::Completed(entry->ticket)) break;
        if (!Overlaps(entry->ranges, iova, bytes)) continue;

        GpuMetal::WaitForTicket(entry->ticket);

        break;
    }

    while (!inflight.empty() && GpuMetal::Completed(inflight.front().ticket)) inflight.pop_front();
}

bool GpuMetal::Read(const GpuMemory::Space& space, Types::U64 iova, void* data, Types::U64 bytes)
{
    if (WrittenByGpu(iova, bytes)) GpuMetal::Flush();

    WaitForOverlappingTickets(iova, bytes);

    if (!GpuMemory::Read(space, iova, data, bytes)) return false;

    Types::U8* out = static_cast<Types::U8*>(data);

    for (const DeferredWrite& write : deferredWrites)
    {
        const Types::U64 first = std::max(iova, write.iova);
        const Types::U64 end = std::min(iova + bytes, write.iova + write.bytes);

        if (first < end) std::memcpy(out + (first - iova), write.data + (first - write.iova), end - first);
    }

    return true;
}

bool GpuMetal::Completed(Types::U64 ticket)
{
    return ticket == 0u || completedTicket.load(std::memory_order_acquire) >= ticket;
}

void GpuMetal::WaitForTicket(Types::U64 ticket)
{
    if (GpuMetal::Completed(ticket)) return;

    const Types::U64 start = HostNanos();
    std::unique_lock<std::mutex> lock(completionMutex);

    completionChanged.wait(lock, [ticket]() { return completedTicket.load(std::memory_order_acquire) >= ticket; });

    const Types::U64 elapsed = HostNanos() - start;

    counters.waitNanos += elapsed;

    if (elapsed >= SLOW_OPERATION_NANOS)
    {
        LOG_INFO(Log::Category::Device, "gpu metal: waited %.2f ms for ticket %llu", static_cast<double>(elapsed) / 1e6,
                 static_cast<unsigned long long>(ticket));
    }
}

static void MarkCompleted(Types::U64 ticket)
{
    std::lock_guard<std::mutex> lock(completionMutex);

    finishedTickets.push_back(ticket);

    Types::U64 completed = completedTicket.load(std::memory_order_relaxed);
    bool advanced = true;

    while (advanced)
    {
        advanced = false;

        for (auto entry = finishedTickets.begin(); entry != finishedTickets.end(); ++entry)
        {
            if (*entry != completed + 1u) continue;

            completed = *entry;
            finishedTickets.erase(entry);
            advanced = true;

            break;
        }
    }

    completedTicket.store(completed, std::memory_order_release);
    completionChanged.notify_all();

    void (*notifier)() = completionNotifier.load(std::memory_order_acquire);

    if (notifier != nullptr) notifier();
}

void GpuMetal::SetCompletionNotifier(void (*notifier)())
{
    completionNotifier.store(notifier, std::memory_order_release);
}

static constexpr Types::U32 TICKET_TIMINGS = 256u;
static GpuMetal::TicketTiming ticketTimings[TICKET_TIMINGS];
static std::mutex ticketTimingMutex;

bool GpuMetal::Timing(Types::U64 ticket, GpuMetal::TicketTiming& timing)
{
    std::lock_guard<std::mutex> lock(ticketTimingMutex);

    timing = ticketTimings[ticket % TICKET_TIMINGS];

    return ticket != 0u && timing.ticket == ticket;
}

static Types::U64 Commit(std::vector<DeferredWrite>* writes)
{
    const Types::U64 ticket = ++nextTicket;
    std::vector<ProfileSpan>* spans = new std::vector<ProfileSpan>();
    std::vector<id<MTLBuffer>>* transient = new std::vector<id<MTLBuffer>>();

    spans->swap(profileSpans);
    transient->swap(transientBuffers);

    const double committed = MediaSeconds();

    [commandBuffer addCompletedHandler:^(id<MTLCommandBuffer> finished) {
        if ([finished status] == MTLCommandBufferStatusError)
        {
            LOG_WARN(Log::Category::Device, "gpu metal: command buffer failed: %s", [[[finished error] localizedDescription] UTF8String]);
        }

        const double handled = MediaSeconds();

        {
            std::lock_guard<std::mutex> lock(ticketTimingMutex);

            ticketTimings[ticket % TICKET_TIMINGS] = GpuMetal::TicketTiming{ ticket, static_cast<Types::U64>(committed * 1e9),
                                                                             static_cast<Types::U64>([finished GPUStartTime] * 1e9),
                                                                             static_cast<Types::U64>([finished GPUEndTime] * 1e9),
                                                                             static_cast<Types::U64>(handled * 1e9) };
        }

        gpuNanos.fetch_add(static_cast<Types::U64>(std::max(0.0, [finished GPUEndTime] - [finished GPUStartTime]) * 1e9), std::memory_order_relaxed);

        if ((handled - committed) * 1e9 >= static_cast<double>(SLOW_OPERATION_NANOS))
        {
            LOG_INFO(Log::Category::Device, "gpu metal: ticket %llu waited %.2f ms to start, ran %.2f ms, reported after %.2f ms",
                     static_cast<unsigned long long>(ticket), ([finished GPUStartTime] - committed) * 1e3,
                     ([finished GPUEndTime] - [finished GPUStartTime]) * 1e3, (handled - [finished GPUEndTime]) * 1e3);
        }

        for (const DeferredWrite& write : *writes) std::memcpy(write.host, write.data, write.bytes);

        delete writes;

        if (!spans->empty())
        {
            ProfileSpans(*spans);
            ReportProfile(HostNanos(), false);
        }

        delete spans;

        for (id<MTLBuffer> buffer : *transient) [buffer release];

        delete transient;
        MarkCompleted(ticket);
    }];

    [commandBuffer commit];

    uploadTickets[uploadSlot] = ticket;
    uploadSlot = (uploadSlot + 1u) % GpuMetal::UPLOAD_RING;
    uploadBuffer = uploadRing[uploadSlot];

    [commandBuffer release];
    commandBuffer = nil;
    uploadUsed = 0ull;
    pageRanges.clear();
    geometryUploads.clear();
    encoderResources.clear();
    encoderResourceSet.clear();

    return ticket;
}

static void Continue()
{
    if (!commandBuffer && uploadUsed == 0u) return;

    EnsureCommandBuffer();
    GpuMetal::Submit();
    ++counters.continuations;
}

Types::U64 GpuMetal::Submit()
{
    if (!Outstanding()) return GpuMetal::Completed(nextTicket) ? 0u : nextTicket;

    EnsureCommandBuffer();
    ClosePass();

    writingBack = true;
    WriteBackAll();
    writingBack = false;

    ClosePass();

    std::vector<DeferredWrite>* writes = new std::vector<DeferredWrite>();
    InFlight entry;

    entry.ranges = writtenRanges;

    for (const StagedTarget& target : staged)
    {
        if (target.loaded) entry.ranges.push_back(WrittenRange{ target.address, target.bytes, 0u });
    }

    for (const DeferredWrite& write : deferredWrites) entry.ranges.push_back(WrittenRange{ write.iova, write.bytes, 0u });

    writes->swap(deferredWrites);
    entry.ticket = Commit(writes);
    inflight.push_back(entry);
    writtenRanges.clear();

    for (StagedTarget& target : staged)
    {
        target.loaded = false;
        target.dirty = false;
    }

    ++counters.flushes;

    return entry.ticket;
}

void GpuMetal::Kick()
{
    if (!commandBuffer) return;

    ClosePass();
    [commandBuffer commit];
    [commandBuffer release];
    commandBuffer = nil;
    ++counters.kicks;
}

void GpuMetal::Flush()
{
    const Types::U64 ticket = GpuMetal::Submit();

    GpuMetal::WaitForTicket(ticket != 0u ? ticket : nextTicket);
    inflight.clear();
}

bool GpuMetal::DeferWrite(const GpuMemory::Space& space, Types::U64 iova, const void* data, Types::U64 bytes)
{
    if (!GpuMetal::Enabled()) return false;

    const bool busy = Outstanding() || !GpuMetal::Completed(nextTicket);

    if (!busy) return false;

    const Types::U8* source = static_cast<const Types::U8*>(data);

    std::vector<DeferredWrite> pieces;
    Types::U64 done = 0;

    while (done < bytes)
    {
        const Types::U64 address = iova + done;
        const Types::U64 page = address & ~GpuMemory::PAGE_OFFSET_MASK;
        const Types::U64 within = address - page;
        const Types::U64 chunk = std::min<Types::U64>(std::min<Types::U64>(GpuMemory::PAGE_BYTES - within, bytes - done), DEFERRED_WRITE_BYTES);
        Types::U8* host = space.page(space.opaque, page, true);

        if (host == nullptr) return false;

        DeferredWrite write;

        write.host = host + within;
        write.iova = address;
        write.bytes = static_cast<Types::U32>(chunk);
        std::memcpy(write.data, source + done, chunk);
        pieces.push_back(write);
        done += chunk;
    }

    deferredWrites.insert(deferredWrites.end(), pieces.begin(), pieces.end());
    ++metalWriteGeneration;
    EnsureCommandBuffer();

    return true;
}

const GpuMetal::Counters& GpuMetal::Totals()
{
    counters.gpuNanos = gpuNanos.load(std::memory_order_relaxed);

    return counters;
}

void GpuMetal::ResetTotals()
{
    counters = {};
    gpuNanos.store(0u, std::memory_order_relaxed);
    refusalLog = 0u;
    drawRefusalLog = 0u;
    refusalReasons.clear();
}

void GpuMetal::ReportRefusals()
{
    if (profileBuffer) ReportProfile(HostNanos(), true);

    for (const auto& reason : refusalReasons)
    {
        LOG_INFO(Log::Category::Device, "gpu metal: %llu draws left to software: %s", static_cast<unsigned long long>(reason.second),
                 reason.first.c_str());
    }
}
