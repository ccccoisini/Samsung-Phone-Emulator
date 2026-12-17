#pragma once

#include "GpuDraw.hpp"
#include "GpuMemory.hpp"
#include "GpuMetalMsl.hpp"
#include "GpuState.hpp"
#include "Ir3.hpp"
#include "Ir3Msl.hpp"
#include "Surface.hpp"
#include "Types.hpp"

#include <vector>

namespace GpuMetal
{
    static constexpr const char* TRACE_ENV = "DM2Q_GPU_METAL_TRACE";
    static constexpr const char* SOFTWARE_ENV = "DM2Q_GPU_METAL_SOFTWARE";
    static constexpr const char* DUMP_ENV = "DM2Q_GPU_METAL_DUMP";
    static constexpr const char* SYNC_COMPILE_ENV = "DM2Q_GPU_METAL_SYNC_COMPILE";
    static constexpr const char* SYNC_ENV = "DM2Q_GPU_METAL_SYNC";
    static constexpr const char* PROFILE_ENV = "DM2Q_GPU_METAL_PROFILE";

    struct DrawRequest
    {
        Types::U32 submission;
        Types::U32 ordinal;
        const GpuState::Setup* setup;
        const std::vector<GpuState::Triangle>* triangles;
        const std::vector<Types::U32>* planes;
        Types::U32 planeStride;
        GpuState::Rect area;
        const Ir3::Program* program;
        Types::U64 programKey;
        bool merged;
        const Types::U32* consts;
        Types::U32 constDwords;
        Types::U32 booleanMask;
        GpuState::TargetPlan targets[GpuDraw::MAX_TARGETS];
        Types::U32 targetCount;
        bool stencil;
        bool stencilSysmem;
        Types::U64 stencilAddress;
        Types::U32 stencilPitch;
        Types::U32 stencilBytes;
        bool depth;
        bool depthSysmem;
        Types::U32 depthFormat;
        Types::U64 depthAddress;
        Types::U32 depthPitch;
        const std::vector<float>* depthBias;
        Types::U64 geometryKey;
        GpuState::TargetPlan depthStencilPlan;
        Types::U32 passWidth;
        Types::U32 passHeight;
        Types::I32 passOffsetX;
        Types::I32 passOffsetY;
        Types::U64 uboAddress[Ir3Msl::UBO_SLOTS];
        Types::U64 uboSize[Ir3Msl::UBO_SLOTS];
        Types::U32 uboCount;
        Types::U64 gpuGeometry;
        bool preambleDone;
    };

    struct DispatchRequest
    {
        Types::U32 submission;
        Types::U32 ordinal;
        const GpuState::Setup* setup;
        const Ir3::Program* program;
        Types::U64 programKey;
        bool merged;
        const Types::U32* consts;
        Types::U32 constDwords;
        Types::U32 booleanMask;
        Types::U64 uboAddress[Ir3Msl::UBO_SLOTS];
        Types::U64 uboSize[Ir3Msl::UBO_SLOTS];
        Types::U32 uboCount;
        Types::U64 imageDescriptors[Ir3Msl::IMAGE_SLOTS];
        Types::U32 imageCount;
        GpuMetalMsl::ComputeLayout layout;
        Types::U32 groups[3];
        const Types::U32* vertexIo;
        const Types::U32* vertexIn;
        Types::U32* vertexOut;
        const GpuMetalMsl::VertexFetch* vertexFetch;
    };

    bool Dispatch(const GpuMemory::Space& space, const DispatchRequest& request);

    struct GeometryRequest
    {
        DispatchRequest vertex;
        const Types::U32* slots;
        Types::U32 slotCount;
        GpuMetalMsl::SetupParams params;
        const GpuMetalMsl::SetupTable* table;
        Types::U64 key;
    };

    bool GeometrySupported();
    bool BuildGeometry(const GpuMemory::Space& space, const GeometryRequest& request);
    bool HasGeometry(Types::U64 key);
    Types::U64 GeometryBytes();
    void ReleaseGuestResources();
    Types::U64 NativeTextureBytes();
    Types::U64 DecodedTextureBytes();
    void ReleaseGeometry(Types::U64 key);
    void ReleaseAllGeometry();

    static constexpr const char* COMPUTE_SOFTWARE_ENV = "DM2Q_GPU_METAL_COMPUTE_SOFTWARE";
    static constexpr Types::U64 MAX_FETCH_PAGES = 0x40000ull;
    static constexpr Types::U32 MAX_COMPUTE_THREADS = 1024u;
    static constexpr Types::U64 COMPUTE_COMPILE_WAIT_NANOS = 3000000000ull;
    static constexpr Types::U64 FRAGMENT_COMPILE_WAIT_NANOS = 250000000ull;
    static constexpr const char* BACKEND_ENV = "DM2Q_GPU_BACKEND";
    static constexpr Types::U64 UPLOAD_BYTES = 64ull * 1024ull * 1024ull;
    static constexpr Types::U64 DECODED_TEXTURE_BUDGET = 256ull * 1024ull * 1024ull;
    static constexpr Types::U64 NATIVE_TEXTURE_BUDGET = 768ull * 1024ull * 1024ull;
    static constexpr Types::U64 UPLOAD_RESERVE = 4ull * 1024ull * 1024ull;
    static constexpr Types::U64 NO_COPY_ALIGNMENT = 16384ull;
    static constexpr Types::U64 WRAP_WINDOW_BYTES = 1024ull * 1024ull;

    struct Counters
    {
        Types::U64 commandBuffers;
        Types::U64 flushes;
        Types::U64 continuations;
        Types::U64 kicks;
        Types::U64 vertexDispatches;
        Types::U64 geometryBuilds;
        Types::U64 geometryTriangles;
        Types::U64 fills;
        Types::U64 copies;
        Types::U64 draws;
        Types::U64 drawRefusals;
        Types::U64 refusals;
        Types::U64 pagesMapped;
        Types::U64 compiles;
        Types::U64 compileNanos;
        Types::U64 waitNanos;
        Types::U64 gpuNanos;
        Types::U64 encodeNanos;
        Types::U64 decodeNanos;
        Types::U64 vertexDraws;
        Types::U64 geometryReused;
        Types::U64 dispatches;
    };

    bool Draw(const GpuMemory::Space& space, const DrawRequest& request);

    bool Enabled();
    Types::U8* GmemStorage(Types::U64 bytes);

    bool Fill(const GpuMemory::Space& space, Surface::View& view, Types::U32 x, Types::U32 y, Types::U32 width, Types::U32 height,
              const Types::U8* packed, Types::U32 byteMask);
    bool Copy(const GpuMemory::Space& space, Surface::View& source, Types::U32 sourceX, Types::U32 sourceY, Surface::View& destination,
              Types::U32 destinationX, Types::U32 destinationY, Types::U32 width, Types::U32 height, Types::U32 sourceSamples,
              Types::U32 destinationSamples, Types::U32 mode);

    static constexpr Types::U32 UPLOAD_RING = 3u;

    bool Pending();
    bool PendingWrites(Types::U64 iova, Types::U64 bytes);
    void Flush();
    bool Read(const GpuMemory::Space& space, Types::U64 iova, void* data, Types::U64 bytes);
    void SetCompletionNotifier(void (*notifier)());
    Types::U64 Submit();
    void Kick();
    bool Completed(Types::U64 ticket);

    struct TicketTiming
    {
        Types::U64 ticket;
        Types::U64 committedNanos;
        Types::U64 gpuStartNanos;
        Types::U64 gpuEndNanos;
        Types::U64 handledNanos;
    };

    bool Timing(Types::U64 ticket, TicketTiming& timing);
    void WaitForTicket(Types::U64 ticket);
    bool DeferWrite(const GpuMemory::Space& space, Types::U64 iova, const void* data, Types::U64 bytes);

    const Counters& Totals();
    void ResetTotals();
    void ReportRefusals();
}
