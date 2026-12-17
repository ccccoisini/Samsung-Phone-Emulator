#pragma once

#include "Types.hpp"

namespace Pm4
{
    static constexpr Types::U32 TYPE4_HEADER = 0x4u;
    static constexpr Types::U32 TYPE7_HEADER = 0x7u;
    static constexpr Types::U32 TYPE4_COUNT_MASK = 0x7Fu;
    static constexpr Types::U32 TYPE4_REGISTER_MASK = 0x7FFFFu;
    static constexpr Types::U32 TYPE7_COUNT_MASK = 0x3FFFu;
    static constexpr Types::U32 TYPE7_OPCODE_MASK = 0x7Fu;

    static constexpr Types::U32 OPCODE_COUNT = 128u;
    static constexpr Types::U32 EVENT_COUNT = 256u;
    static constexpr Types::U32 MARKER_COUNT = 16u;
    static constexpr Types::U32 PRIMITIVE_COUNT = 64u;
    static constexpr Types::U32 STATE_BLOCK_COUNT = 16u;
    static constexpr Types::U32 STATE_TYPE_COUNT = 4u;
    static constexpr Types::U32 STATE_SOURCE_COUNT = 4u;
    static constexpr Types::U32 REGISTER_COUNT = 0x10000u;

    static constexpr Types::U32 MAX_DEPTH = 8u;
    static constexpr Types::U32 MAX_PAYLOAD_DWORDS = TYPE7_COUNT_MASK;
    static constexpr Types::U32 MAX_REGIONS = 4096u;
    static constexpr Types::U32 IB_SIZE_MASK = 0xFFFFFu;
    static constexpr Types::U32 AMBLE_SIZE_MASK = 0xFFFFu;

    static constexpr Types::U32 CP_NOP = 0x10u;
    static constexpr Types::U32 CP_THREAD_CONTROL = 0x17u;
    static constexpr Types::U32 CP_DRAW_INDX = 0x22u;
    static constexpr Types::U32 CP_DRAW_AUTO = 0x24u;
    static constexpr Types::U32 CP_DRAW_INDIRECT = 0x28u;
    static constexpr Types::U32 CP_DRAW_INDX_INDIRECT = 0x29u;
    static constexpr Types::U32 CP_DRAW_INDIRECT_MULTI = 0x2Au;
    static constexpr Types::U32 CP_BLIT = 0x2Cu;
    static constexpr Types::U32 CP_SET_BIN_DATA5_OFFSET = 0x2Eu;
    static constexpr Types::U32 CP_SET_BIN_DATA5 = 0x2Fu;
    static constexpr Types::U32 CP_LOAD_STATE6_GEOM = 0x32u;
    static constexpr Types::U32 CP_EXEC_CS = 0x33u;
    static constexpr Types::U32 CP_LOAD_STATE6_FRAG = 0x34u;
    static constexpr Types::U32 CP_LOAD_STATE6 = 0x36u;
    static constexpr Types::U32 CP_INDIRECT_BUFFER_PFD = 0x37u;
    static constexpr Types::U32 CP_DRAW_INDX_OFFSET = 0x38u;
    static constexpr Types::U32 CP_INDIRECT_BUFFER = 0x3Fu;
    static constexpr Types::U32 CP_EXEC_CS_INDIRECT = 0x41u;
    static constexpr Types::U32 CP_SET_DRAW_STATE = 0x43u;
    static constexpr Types::U32 CP_EVENT_WRITE7 = 0x46u;
    static constexpr Types::U32 CP_START_BIN = 0x50u;
    static constexpr Types::U32 CP_END_BIN = 0x51u;
    static constexpr Types::U32 CP_SET_AMBLE = 0x55u;
    static constexpr Types::U32 CP_INDIRECT_BUFFER_CHAIN = 0x57u;
    static constexpr Types::U32 CP_CONTEXT_REG_BUNCH = 0x5Cu;
    static constexpr Types::U32 CP_NON_CONTEXT_REG_BUNCH = 0x5Du;
    static constexpr Types::U32 CP_SET_MODE = 0x63u;
    static constexpr Types::U32 CP_SET_MARKER = 0x65u;
    static constexpr Types::U32 CP_FIXED_STRIDE_DRAW_TABLE = 0x7Fu;

    static constexpr Types::U32 MAX_BINS = 256u;
    static constexpr Types::U32 DRAW_TABLE_STRIDE_SHIFT = 20u;

    static constexpr Types::U32 DRAW_STATE_COUNT_MASK = 0xFFFFu;
    static constexpr Types::U32 DRAW_STATE_DISABLE = 1u << 17;
    static constexpr Types::U32 DRAW_STATE_DISABLE_ALL_GROUPS = 1u << 18;
    static constexpr Types::U32 DRAW_STATE_BINNING = 1u << 20;
    static constexpr Types::U32 DRAW_STATE_GMEM = 1u << 21;
    static constexpr Types::U32 DRAW_STATE_SYSMEM = 1u << 22;

    static constexpr Types::U32 MARKER_IFPC_SELECT = 1u << 8;
    static constexpr Types::U32 MARKER_MODE_MASK = 0xFu;

    static constexpr Types::U32 STATE_SOURCE_DIRECT = 0u;
    static constexpr Types::U32 STATE_SOURCE_BINDLESS = 1u;
    static constexpr Types::U32 STATE_SOURCE_INDIRECT = 2u;
    static constexpr Types::U32 STATE_TYPE_SHADER = 0u;
    static constexpr Types::U32 STATE_TYPE_CONSTANTS = 1u;
    static constexpr Types::U32 STATE_TYPE_UBO = 2u;
    static constexpr Types::U32 STATE_TYPE_UAV = 3u;
    static constexpr Types::U32 STATE_BLOCK_FIRST_SHADER = 0x8u;
    static constexpr Types::U32 STATE_BLOCK_LAST_SHADER = 0xDu;
    static constexpr Types::U32 STATE_BLOCK_UAV = 0xEu;
    static constexpr Types::U32 STATE_BLOCK_CS_UAV = 0xFu;

    static constexpr Types::U32 SHADER_UNIT_BYTES = 128u;
    static constexpr Types::U32 CONSTANT_UNIT_BYTES = 16u;
    static constexpr Types::U32 UBO_UNIT_BYTES = 8u;
    static constexpr Types::U32 DESCRIPTOR_UNIT_BYTES = 64u;
    static constexpr Types::U32 SAMPLER_UNIT_BYTES = 16u;

    static constexpr Types::U32 SHADER_WINDOW_BYTES = 0x8000u;
    static constexpr Types::U32 DESCRIPTOR_WINDOW_BYTES = 0x2000u;
    static constexpr Types::U32 BINDLESS_WINDOW_BYTES = 0x4000u;
    static constexpr Types::U32 UAV_WINDOW_BYTES = 0x1000u;

    enum class RegionKind : Types::U8
    {
        Ib = 0,
        DrawState,
        Amble,
        LoadState,
        Shader,
        Descriptors,
        Bindless,
        Count
    };

    struct Region
    {
        Types::U64 iova;
        Types::U32 bytes;
        RegionKind kind;
        Types::U8 depth;
        Types::U16 reserved;
    };

    using ReadFunction = bool (*)(void* opaque, Types::U64 iova, Types::U32* words, Types::U32 count);
    using PacketFunction = void (*)(void* opaque, Types::U64 iova, Types::U32 header, Types::U32 depth);

    struct Reader
    {
        ReadFunction read;
        PacketFunction packet;
        void* opaque;
    };

    struct IbEntry
    {
        Types::U64 iova;
        Types::U32 bytes;
    };

    struct Walk
    {
        Types::U32 packets4;
        Types::U32 packets7;
        Types::U32 draws;
        Types::U32 indices;
        Types::U32 dispatches;
        Types::U32 blits;
        Types::U32 ibs;
        Types::U32 drawStateGroups;
        Types::U32 drawStateBinning;
        Types::U32 drawStateGmem;
        Types::U32 drawStateSysmem;
        Types::U32 loadStates;
        Types::U32 binPackets;
        Types::U32 setModePackets;
        Types::U32 markerModes;
        Types::U32 maxDepth;
        Types::U32 malformed;
        Types::U32 unreadable;
        Types::U32 depthOverflows;
        Types::U32 repeatedBuffers;
        Types::U32 droppedRegions;
        Types::U32 dwordsDecoded;
        Types::U32 regionCount;
        Region regions[MAX_REGIONS];
    };

    struct Totals
    {
        Types::U64 submissions;
        Types::U64 packets4;
        Types::U64 packets7;
        Types::U64 draws;
        Types::U64 dispatches;
        Types::U64 blits;
        Types::U64 ibs;
        Types::U64 drawStateGroups;
        Types::U64 loadStates;
        Types::U64 malformed;
        Types::U64 unreadable;
        Types::U64 depthOverflows;
        Types::U64 registerWritesOutOfRange;
        Types::U32 maxDepth;
        Types::U32 maxDrawsPerSubmission;
        Types::U64 opcodes[OPCODE_COUNT];
        Types::U64 events[EVENT_COUNT];
        Types::U64 markers[MARKER_COUNT];
        Types::U64 primitives[PRIMITIVE_COUNT];
        Types::U64 loadStateBlocks[STATE_BLOCK_COUNT][STATE_TYPE_COUNT];
        Types::U64 loadStateSources[STATE_SOURCE_COUNT];
        Types::U32 registerWrites[REGISTER_COUNT];
    };

    void WalkSubmission(const Reader& reader, const IbEntry* ibs, Types::U32 count, Walk& walk);

    const Totals& CurrentTotals();
    void ResetTotals();

    const char* OpcodeName(Types::U32 opcode);
    const char* RegionKindName(RegionKind kind);

    bool IsType4Header(Types::U32 header);
    bool IsType7Header(Types::U32 header);
    Types::U32 MakeType4Header(Types::U32 reg, Types::U32 count);
    Types::U32 MakeType7Header(Types::U32 opcode, Types::U32 count);

    Types::U32 LoadStateBytes(Types::U32 block, Types::U32 type, Types::U32 units);
}
