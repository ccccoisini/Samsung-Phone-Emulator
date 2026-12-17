#pragma once

#include "GpuExec.hpp"
#include "GpuMemory.hpp"
#include "Types.hpp"

namespace GpuDraw
{
    static constexpr Types::U32 MAX_LOCATIONS = 128u;
    static constexpr Types::U32 MAX_DECODES = 32u;
    static constexpr Types::U32 MAX_OUTPUTS = 32u;
    static constexpr Types::U32 MAX_TARGETS = 8u;
    static constexpr Types::U32 MAX_PREFETCHES = 4u;
    static constexpr Types::U32 COMPUTE_STEP_LIMIT = 1u << 28;
    static constexpr Types::U32 QUADS_PER_GROUP = 16u;
    static constexpr Types::U32 SUBPIXEL_BITS = 8u;
    static constexpr Types::U32 FRAG_COORD_SUBPIXEL_SHIFT = 4u;
    static constexpr Types::U32 FRAG_COORD_CENTER = 8u;
    static constexpr Types::U32 PROGRAM_CACHE_LIMIT = 4096u;
    static constexpr float W_EPSILON = 1.0e-6f;
    static constexpr const char* DEBUG_PIXEL_ENV = "DM2Q_GPU_DEBUG_PIXEL";
    static constexpr float WINDOW_LIMIT = 4194304.0f;
    static constexpr Types::U32 MIN_BAND_ROWS = 32u;
    static constexpr Types::U32 BANDS_PER_THREAD = 3u;
    static constexpr Types::U32 CONSTLEN_MASK = 0xFFu;
    static constexpr Types::U32 CONSTLEN_DWORDS = 16u;
    static constexpr Types::U32 CONST_UPLOAD_ALIGNMENT = 64u;
    static constexpr Types::U32 METAL_VERTEX_MIN_JOBS = 4096u;
    static constexpr Types::U32 GPU_GEOMETRY_MIN_VERTICES = 64u;
    static constexpr Types::U32 METAL_VERTEX_GROUP = 64u;
    static constexpr Types::U64 METAL_VERTEX_MAX_JOBS = 1ull << 26;
    static constexpr Types::U32 VFD_REGISTER_SPAN = 0x100u;
    static constexpr Types::U32 SP_VS_REGISTER_SPAN = 0x27u;
    static constexpr Types::U64 PASS_CACHE_BYTES = 768ull * 1024ull * 1024ull;
    static constexpr Types::U64 GPU_GEOMETRY_CACHE_BYTES = 2048ull * 1024ull * 1024ull;
    static constexpr Types::U64 TRANSIENT_GEOMETRY = 2ull;

    static constexpr Types::U32 PRIM_POINTLIST = 1u;
    static constexpr Types::U32 PRIM_LINELIST = 2u;
    static constexpr Types::U32 PRIM_LINESTRIP = 3u;
    static constexpr Types::U32 PRIM_TRILIST = 4u;
    static constexpr Types::U32 PRIM_TRIFAN = 5u;
    static constexpr Types::U32 PRIM_TRISTRIP = 6u;
    static constexpr Types::U32 PRIM_LINELOOP = 7u;
    static constexpr Types::U32 PRIM_RECTLIST = 8u;
    static constexpr Types::U32 PRIM_POINTLIST_PSIZE = 9u;

    enum class Failure : Types::U8
    {
        None = 0,
        Primitive,
        IndexSource,
        VertexFormat,
        VertexProgram,
        FragmentProgram,
        VertexShader,
        FragmentShader,
        Target,
        Multisample,
        Blend,
        FragmentInput,
        Texture,
        Stencil,
        Count
    };

    static constexpr Types::U32 FAILURE_COUNT = static_cast<Types::U32>(Failure::Count);

    enum class GeometryDecline : Types::U8
    {
        Unsupported = 0,
        Topology,
        Empty,
        Refused,
        Targets,
        Program,
        FragmentInput,
        Stencil,
        Build,
        Draw,
        Small,
        Count
    };

    static constexpr Types::U32 GEOMETRY_DECLINE_COUNT = static_cast<Types::U32>(GeometryDecline::Count);

    struct Counters
    {
        Types::U64 draws;
        Types::U64 completed;
        Types::U64 failed;
        Types::U64 vertices;
        Types::U64 verticesGpu;
        Types::U64 primitives;
        Types::U64 clippedPrimitives;
        Types::U64 fragments;
        Types::U64 fragmentsWritten;
        Types::U64 shaderFailures;
        Types::U64 depthIgnored;
        Types::U64 stencilIgnored;
        Types::U64 fragmentShaderDisabled;
        Types::U64 vertexFetchOutOfBounds;
        Types::U64 dispatches;
        Types::U64 dispatchFailures;
        Types::U64 computeInvocations;
        Types::U64 vertexNanos;
        Types::U64 rasterNanos;
        Types::U64 computeNanos;
        Types::U64 passCached;
        Types::U64 failures[FAILURE_COUNT];
        Types::U64 geometryDeclines[GEOMETRY_DECLINE_COUNT];
    };

    bool Execute(GpuExec::Context& context, const GpuMemory::Space& space, const GpuExec::Draw& draw);
    bool Dispatch(GpuExec::Context& context, const GpuMemory::Space& space, const GpuExec::Dispatch& dispatch);
    void TrimPrograms();

    void DepthScale(const float z[3], Types::I64 area, float scaled[3]);
    float InterpolateDepth(const float scaled[3], Types::I64 edge1, Types::I64 edge2);

    const char* FailureName(Failure failure);
    const char* GeometryDeclineName(GeometryDecline decline);
    const Counters& Totals();
    void ResetTotals();
}
