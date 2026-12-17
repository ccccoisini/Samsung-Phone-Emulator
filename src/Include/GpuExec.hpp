#pragma once

#include "GpuMemory.hpp"
#include "Pm4.hpp"
#include "Types.hpp"

namespace GpuExec
{
    static constexpr Types::U32 REGISTER_COUNT = 0x10000u;
    static constexpr Types::U32 GROUP_COUNT = 64u;
    static constexpr Types::U32 STAGE_COUNT = 6u;
    static constexpr Types::U32 STAGE_VS = 0u;
    static constexpr Types::U32 STAGE_PS = 4u;
    static constexpr Types::U32 STAGE_CS = 5u;
    static constexpr Types::U32 CONST_DWORDS = 16384u;
    static constexpr Types::U32 OC_MEM_DWORDS = 64u;
    static constexpr Types::U32 UBO_SLOTS = 64u;
    static constexpr Types::U32 BINDLESS_SETS = 8u;
    static constexpr Types::U32 CONTEXT_SLOTS = 256u;
    static constexpr Types::U32 MAX_DEPTH = 8u;
    static constexpr Types::U32 MAX_IB_DWORDS = 0x100000u;
    static constexpr Types::U32 MAX_BINS = 256u;
    static constexpr Types::U64 GMEM_BYTES = 3ull * 1024ull * 1024ull;
    static constexpr Types::U64 GMEM_IOVA = 0x7F00000000000000ull;

    static constexpr Types::U32 MODE_BINNING = 1u;
    static constexpr Types::U32 MODE_GMEM = 2u;
    static constexpr Types::U32 MODE_SYSMEM = 4u;
    static constexpr Types::U32 THREAD_BR = 1u;

    static constexpr Types::U32 MARKER_DIRECT_RENDER = 1u;
    static constexpr Types::U32 MARKER_BIN_VISIBILITY = 2u;
    static constexpr Types::U32 MARKER_BLIT2DSCALE = 12u;

    static constexpr Types::U32 CP_MEM_WRITE = 0x3Du;
    static constexpr Types::U32 CP_REG_TO_MEM = 0x3Eu;
    static constexpr Types::U32 CP_REG_TEST = 0x39u;
    static constexpr Types::U32 CP_COND_EXEC = 0x44u;
    static constexpr Types::U32 CP_COND_WRITE5 = 0x45u;
    static constexpr Types::U32 CP_COND_REG_EXEC = 0x47u;
    static constexpr Types::U32 CP_MEM_TO_OC_MEM = 0x49u;
    static constexpr Types::U32 CP_MEM_TO_MEM = 0x73u;
    static constexpr Types::U32 CP_REG_RMW = 0x21u;
    static constexpr Types::U32 CP_MEM_TO_REG = 0x42u;

    static constexpr Types::U32 EVENT_CCU_RESOLVE = 0x1Eu;

    static constexpr Types::U32 CP_ALWAYS_ON_COUNTER_LO = 0x980u;
    static constexpr Types::U32 CP_ALWAYS_ON_CONTEXT_HI = 0x983u;

    enum class Issue : Types::U8
    {
        UnknownOpcode = 0,
        UnsupportedDraw,
        MultipleBins,
        DepthOverflow,
        UnreadableBuffer,
        MalformedPacket,
        UnsupportedLoadState,
        UnsupportedEventWrite,
        UnsupportedCondition,
        UnmodelledRegisterRead,
        MemoryFault,
        UnsupportedCompute,
        RegisterOutOfRange,
        Count
    };

    static constexpr Types::U32 ISSUE_COUNT = static_cast<Types::U32>(Issue::Count);

    struct DrawGroup
    {
        Types::U64 iova;
        Types::U32 dwords;
        Types::U32 mask;
    };

    struct Context
    {
        Types::U32 regs[REGISTER_COUNT];
        DrawGroup groups[GROUP_COUNT];
        Types::U32 consts[STAGE_COUNT][CONST_DWORDS];
        Types::U64 ubos[STAGE_COUNT][UBO_SLOTS];
        Types::U32 ocMem[OC_MEM_DWORDS];
        bool used;
    };

    struct Draw
    {
        Types::U32 opcode;
        Types::U32 initiator;
        Types::U32 instances;
        Types::U32 indices;
        Types::U32 firstIndex;
        Types::U64 indexBase;
        Types::U32 maxIndices;
        Types::U32 marker;
        Types::U32 mask;
        Types::U32 submission;
        Types::U32 ordinal;
        bool offsetsFromPacket;
        Types::U32 vertexOffset;
        Types::U32 firstInstance;
        Types::U32 drawIndex;
        Types::U64 indirectIova;
        Types::U32 pass;
        Types::U32 bin;
        Types::U32 bins;
        Types::U32 binOrdinal;
    };

    struct Dispatch
    {
        Types::U32 opcode;
        Types::U32 groups[3];
        Types::U64 indirectIova;
        Types::U32 marker;
        Types::U32 mask;
        Types::U32 submission;
        Types::U32 ordinal;
    };

    static constexpr Types::U32 MAX_MULTI_DRAWS = 65536u;
    static constexpr Types::U32 MAX_DRAW_TABLE_ENTRIES = 65536u;

    struct Event
    {
        Types::U32 kind;
        Types::U32 value;
        Types::U32 marker;
        Types::U32 mask;
        const Types::U32* payload;
        Types::U32 count;
    };

    static constexpr Types::U32 EVENT_KIND_DRAW = 0u;
    static constexpr Types::U32 EVENT_KIND_RESOLVE = 1u;
    static constexpr Types::U32 EVENT_KIND_BLIT = 2u;

    using DrawFunction = void (*)(void* opaque, Context& context, const GpuMemory::Space& space, const Draw& draw);
    using EventFunction = void (*)(void* opaque, Context& context, const GpuMemory::Space& space, const Event& event);
    using DispatchFunction = void (*)(void* opaque, Context& context, const GpuMemory::Space& space, const Dispatch& dispatch);

    struct Handlers
    {
        DrawFunction draw;
        EventFunction event;
        DispatchFunction dispatch;
        void* opaque;
    };

    struct Result
    {
        Types::U32 packets;
        Types::U32 draws;
        Types::U32 dispatches;
        Types::U32 binningDrawsSkipped;
        Types::U32 resolves;
        Types::U32 blits;
        Types::U32 memoryWrites;
        Types::U32 skippedByPredicate;
        Types::U32 unsetPredicateTests;
        Types::U32 bins;
        Types::U32 maxDepth;
        Types::U32 issues[ISSUE_COUNT];
    };

    Context* ContextFor(Types::U32 context);
    void ResetContext(Types::U32 context);
    void ResetAll();

    Types::U8* Gmem();

    void SetObserver(const Handlers& handlers);
    void ClearObserver();
    void SetPipelineEnabled(bool enabled);
    void SetAsyncCompletion(bool enabled);

    Result Execute(Types::U32 context, const GpuMemory::Space& space, const Pm4::IbEntry* ibs, Types::U32 count,
                   Types::U32 submission);

    const Result& Totals();
    void ResetTotals();
    const char* IssueName(Issue issue);
}
