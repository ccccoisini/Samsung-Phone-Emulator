#include "Pm4.hpp"

struct AddressRegister
{
    Types::U32 low;
    Pm4::RegionKind kind;
    Types::U32 window;
    Types::U64 clearMask;
};

static constexpr AddressRegister ADDRESS_REGISTERS[] = {
    { 0xA81Cu, Pm4::RegionKind::Shader, Pm4::SHADER_WINDOW_BYTES, 0x0ull },
    { 0xA834u, Pm4::RegionKind::Shader, Pm4::SHADER_WINDOW_BYTES, 0x0ull },
    { 0xA85Cu, Pm4::RegionKind::Shader, Pm4::SHADER_WINDOW_BYTES, 0x0ull },
    { 0xA88Du, Pm4::RegionKind::Shader, Pm4::SHADER_WINDOW_BYTES, 0x0ull },
    { 0xA983u, Pm4::RegionKind::Shader, Pm4::SHADER_WINDOW_BYTES, 0x0ull },
    { 0xA9B4u, Pm4::RegionKind::Shader, Pm4::SHADER_WINDOW_BYTES, 0x0ull },
    { 0xA8A0u, Pm4::RegionKind::Descriptors, Pm4::DESCRIPTOR_WINDOW_BYTES, 0x0ull },
    { 0xA8A2u, Pm4::RegionKind::Descriptors, Pm4::DESCRIPTOR_WINDOW_BYTES, 0x0ull },
    { 0xA8A4u, Pm4::RegionKind::Descriptors, Pm4::DESCRIPTOR_WINDOW_BYTES, 0x0ull },
    { 0xA8A6u, Pm4::RegionKind::Descriptors, Pm4::DESCRIPTOR_WINDOW_BYTES, 0x0ull },
    { 0xA8A8u, Pm4::RegionKind::Descriptors, Pm4::DESCRIPTOR_WINDOW_BYTES, 0x0ull },
    { 0xA8AAu, Pm4::RegionKind::Descriptors, Pm4::DESCRIPTOR_WINDOW_BYTES, 0x0ull },
    { 0xA8ACu, Pm4::RegionKind::Descriptors, Pm4::DESCRIPTOR_WINDOW_BYTES, 0x0ull },
    { 0xA8AEu, Pm4::RegionKind::Descriptors, Pm4::DESCRIPTOR_WINDOW_BYTES, 0x0ull },
    { 0xA9E0u, Pm4::RegionKind::Descriptors, Pm4::DESCRIPTOR_WINDOW_BYTES, 0x0ull },
    { 0xA9E2u, Pm4::RegionKind::Descriptors, Pm4::DESCRIPTOR_WINDOW_BYTES, 0x0ull },
    { 0xA9E4u, Pm4::RegionKind::Descriptors, Pm4::DESCRIPTOR_WINDOW_BYTES, 0x0ull },
    { 0xA9E6u, Pm4::RegionKind::Descriptors, Pm4::DESCRIPTOR_WINDOW_BYTES, 0x0ull },
    { 0xAB1Au, Pm4::RegionKind::Descriptors, Pm4::UAV_WINDOW_BYTES, 0x0ull },
    { 0xA9F8u, Pm4::RegionKind::Descriptors, Pm4::UAV_WINDOW_BYTES, 0x0ull },
    { 0xAB0Au, Pm4::RegionKind::Bindless, Pm4::BINDLESS_WINDOW_BYTES, 0x3ull },
    { 0xAB0Cu, Pm4::RegionKind::Bindless, Pm4::BINDLESS_WINDOW_BYTES, 0x3ull },
    { 0xAB0Eu, Pm4::RegionKind::Bindless, Pm4::BINDLESS_WINDOW_BYTES, 0x3ull },
    { 0xAB10u, Pm4::RegionKind::Bindless, Pm4::BINDLESS_WINDOW_BYTES, 0x3ull },
    { 0xAB12u, Pm4::RegionKind::Bindless, Pm4::BINDLESS_WINDOW_BYTES, 0x3ull },
    { 0xAB14u, Pm4::RegionKind::Bindless, Pm4::BINDLESS_WINDOW_BYTES, 0x3ull },
    { 0xAB16u, Pm4::RegionKind::Bindless, Pm4::BINDLESS_WINDOW_BYTES, 0x3ull },
    { 0xAB18u, Pm4::RegionKind::Bindless, Pm4::BINDLESS_WINDOW_BYTES, 0x3ull },
    { 0xA9E8u, Pm4::RegionKind::Bindless, Pm4::BINDLESS_WINDOW_BYTES, 0x3ull },
    { 0xA9EAu, Pm4::RegionKind::Bindless, Pm4::BINDLESS_WINDOW_BYTES, 0x3ull },
    { 0xA9ECu, Pm4::RegionKind::Bindless, Pm4::BINDLESS_WINDOW_BYTES, 0x3ull },
    { 0xA9EEu, Pm4::RegionKind::Bindless, Pm4::BINDLESS_WINDOW_BYTES, 0x3ull },
    { 0xA9F0u, Pm4::RegionKind::Bindless, Pm4::BINDLESS_WINDOW_BYTES, 0x3ull },
    { 0xA9F2u, Pm4::RegionKind::Bindless, Pm4::BINDLESS_WINDOW_BYTES, 0x3ull },
    { 0xA9F4u, Pm4::RegionKind::Bindless, Pm4::BINDLESS_WINDOW_BYTES, 0x3ull },
    { 0xA9F6u, Pm4::RegionKind::Bindless, Pm4::BINDLESS_WINDOW_BYTES, 0x3ull },
};

static constexpr Types::U32 ADDRESS_REGISTER_COUNT = sizeof(ADDRESS_REGISTERS) / sizeof(ADDRESS_REGISTERS[0]);

static constexpr Types::U32 REGION_SLOTS = 8192u;

static_assert(REGION_SLOTS > Pm4::MAX_REGIONS, "the region hash must stay sparser than the region list");
static_assert((REGION_SLOTS & (REGION_SLOTS - 1u)) == 0u, "the region hash is indexed with a mask");

struct RegionSlot
{
    Types::U64 iova;
    Types::U32 bytes;
    Types::U32 generation;
    Pm4::RegionKind kind;
};

struct WalkState
{
    const Pm4::Reader* reader;
    Pm4::Walk* walk;
};

static Pm4::Totals totals;
static Types::U32 shadow[Pm4::REGISTER_COUNT];
static Types::U32 payload[Pm4::MAX_DEPTH + 2u][Pm4::MAX_PAYLOAD_DWORDS];
static RegionSlot regionSlots[REGION_SLOTS];
static Types::U32 regionGeneration;

static const char* const OPCODE_NAMES[Pm4::OPCODE_COUNT] = {
    nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
    nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
    "CP_NOP", "CP_RECORD_PFP_TIMESTAMP", "CP_WAIT_MEM_WRITES", "CP_WAIT_FOR_ME",
    "CP_WAIT_TIMESTAMP", "CP_GLOBAL_TIMESTAMP", "CP_LOCAL_TIMESTAMP", "CP_THREAD_CONTROL",
    "CP_RESOURCE_LIST", "CP_DRAW_PRED_ENABLE_GLOBAL", "CP_DRAW_PRED_ENABLE_LOCAL", "CP_BV_BR_COUNT_OPS",
    "CP_MODIFY_TIMESTAMP", "CP_SKIP_IB2_ENABLE_GLOBAL", nullptr, "CP_RESET_CONTEXT_STATE",
    nullptr, "CP_REG_RMW", "CP_DRAW_INDX", "CP_SKIP_IB2_ENABLE_LOCAL",
    "CP_DRAW_AUTO", "CP_SET_STATE", "CP_WAIT_FOR_IDLE", "CP_SKIP_IB_MODE",
    "CP_DRAW_INDIRECT", "CP_DRAW_INDX_INDIRECT", "CP_DRAW_INDIRECT_MULTI", nullptr,
    "CP_BLIT", "CP_SET_UNK_BIN_DATA", "CP_SET_BIN_DATA5_OFFSET", "CP_SET_BIN_DATA5",
    nullptr, "CP_RUN_OPENCL", "CP_LOAD_STATE6_GEOM", "CP_EXEC_CS",
    "CP_LOAD_STATE6_FRAG", "CP_SET_SUBDRAW_SIZE", "CP_LOAD_STATE6", "CP_INDIRECT_BUFFER_PFD",
    "CP_DRAW_INDX_OFFSET", "CP_REG_TEST", "CP_CCHE_INVALIDATE", "CP_INVALIDATE_STATE",
    "CP_WAIT_REG_MEM", "CP_MEM_WRITE", "CP_REG_TO_MEM", "CP_INDIRECT_BUFFER",
    "CP_INTERRUPT", "CP_EXEC_CS_INDIRECT", "CP_MEM_TO_REG", "CP_SET_DRAW_STATE",
    "CP_COND_EXEC", "CP_COND_WRITE5", "CP_EVENT_WRITE7", "CP_COND_REG_EXEC",
    "CP_ME_INIT", "CP_MEM_TO_OC_MEM", "CP_REG_TO_SCRATCH", "CP_SET_DRAW_INIT_FLAGS",
    "CP_SCRATCH_WRITE", "CP_SCRATCH_TO_REG", "CP_DRAW_PRED_SET", "CP_MEM_WRITE_CNTR",
    "CP_START_BIN", "CP_END_BIN", "CP_WAIT_REG_EQ", "CP_SMMU_TABLE_UPDATE",
    "CP_CONTEXT_SWITCH", "CP_SET_AMBLE", "CP_SET_PSEUDO_REG", "CP_INDIRECT_BUFFER_CHAIN",
    nullptr, nullptr, nullptr, nullptr,
    "CP_CONTEXT_REG_BUNCH", "CP_NON_CONTEXT_REG_BUNCH", "CP_CONTEXT_UPDATE", "CP_SET_PROTECTED_MODE",
    nullptr, nullptr, "CP_WHERE_AM_I", "CP_SET_MODE",
    "CP_SET_VISIBILITY_OVERRIDE", "CP_SET_MARKER", "CP_SET_SECURE_MODE", nullptr,
    nullptr, nullptr, nullptr, "CP_CONTEXT_SWITCH_YIELD",
    "CP_SCOPE_CNTL", "CP_REG_WRITE", nullptr, "CP_BOOTSTRAP_UCODE",
    "CP_WAIT_TWO_REGS", "CP_TEST_TWO_MEMS", "CP_REG_TO_MEM_OFFSET_REG", "CP_MEM_TO_MEM",
    "CP_REG_TO_MEM_OFFSET_MEM", "CP_MEMCPY", nullptr, nullptr,
    "CP_REG_WR_NO_CTXT", nullptr, nullptr, nullptr,
    nullptr, nullptr, nullptr, "CP_FIXED_STRIDE_DRAW_TABLE",
};

static Types::U32 OddParity(Types::U32 value)
{
    const Types::U32 folded = value ^ (value >> 4) ^ (value >> 8) ^ (value >> 12) ^ (value >> 16) ^ (value >> 20) ^
                              (value >> 24) ^ (value >> 28);

    return (0x9669u >> (folded & 0xFu)) & 1u;
}

bool Pm4::IsType4Header(Types::U32 header)
{
    if ((header >> 28) != Pm4::TYPE4_HEADER) return false;

    const Types::U32 reg = (header >> 8) & Pm4::TYPE4_REGISTER_MASK;
    const Types::U32 count = header & Pm4::TYPE4_COUNT_MASK;

    if (((header >> 27) & 1u) != OddParity(reg)) return false;

    return ((header >> 7) & 1u) == OddParity(count);
}

bool Pm4::IsType7Header(Types::U32 header)
{
    if ((header >> 28) != Pm4::TYPE7_HEADER) return false;
    if ((header & 0x0F000000u) != 0u) return false;

    const Types::U32 opcode = (header >> 16) & Pm4::TYPE7_OPCODE_MASK;
    const Types::U32 count = header & Pm4::TYPE7_COUNT_MASK;

    if (((header >> 23) & 1u) != OddParity(opcode)) return false;

    return ((header >> 15) & 1u) == OddParity(count);
}

Types::U32 Pm4::MakeType4Header(Types::U32 reg, Types::U32 count)
{
    const Types::U32 maskedRegister = reg & 0x3FFFFu;
    const Types::U32 maskedCount = count & Pm4::TYPE4_COUNT_MASK;

    return (Pm4::TYPE4_HEADER << 28) | maskedCount | (OddParity(maskedCount) << 7) | (maskedRegister << 8) |
           (OddParity(maskedRegister) << 27);
}

Types::U32 Pm4::MakeType7Header(Types::U32 opcode, Types::U32 count)
{
    const Types::U32 maskedOpcode = opcode & Pm4::TYPE7_OPCODE_MASK;
    const Types::U32 maskedCount = count & Pm4::TYPE7_COUNT_MASK;

    return (Pm4::TYPE7_HEADER << 28) | maskedCount | (OddParity(maskedCount) << 15) | (maskedOpcode << 16) |
           (OddParity(maskedOpcode) << 23);
}

Types::U32 Pm4::LoadStateBytes(Types::U32 block, Types::U32 type, Types::U32 units)
{
    const bool shaderBlock = block >= Pm4::STATE_BLOCK_FIRST_SHADER && block <= Pm4::STATE_BLOCK_LAST_SHADER;
    const bool uavBlock = block == Pm4::STATE_BLOCK_UAV || block == Pm4::STATE_BLOCK_CS_UAV;

    if (uavBlock) return units * Pm4::DESCRIPTOR_UNIT_BYTES;
    if (type == Pm4::STATE_TYPE_UBO) return units * Pm4::UBO_UNIT_BYTES;
    if (type == Pm4::STATE_TYPE_UAV) return units * Pm4::DESCRIPTOR_UNIT_BYTES;

    if (shaderBlock)
    {
        if (type == Pm4::STATE_TYPE_SHADER) return units * Pm4::SHADER_UNIT_BYTES;

        return units * Pm4::CONSTANT_UNIT_BYTES;
    }

    if (type == Pm4::STATE_TYPE_SHADER) return units * Pm4::SAMPLER_UNIT_BYTES;

    return units * Pm4::DESCRIPTOR_UNIT_BYTES;
}

const char* Pm4::OpcodeName(Types::U32 opcode)
{
    if (opcode >= Pm4::OPCODE_COUNT) return "CP_INVALID";

    const char* name = OPCODE_NAMES[opcode];

    return name != nullptr ? name : "CP_UNNAMED";
}

const char* Pm4::RegionKindName(Pm4::RegionKind kind)
{
    if (kind == Pm4::RegionKind::Ib) return "ib";
    if (kind == Pm4::RegionKind::DrawState) return "draw-state";
    if (kind == Pm4::RegionKind::Amble) return "amble";
    if (kind == Pm4::RegionKind::LoadState) return "load-state";
    if (kind == Pm4::RegionKind::Shader) return "shader";
    if (kind == Pm4::RegionKind::Descriptors) return "descriptors";
    if (kind == Pm4::RegionKind::Bindless) return "bindless";

    return "unknown";
}

const Pm4::Totals& Pm4::CurrentTotals()
{
    return totals;
}

void Pm4::ResetTotals()
{
    totals = {};

    for (Types::U32 index = 0; index < Pm4::REGISTER_COUNT; ++index) shadow[index] = 0;
}

static Types::U32 RegionHash(Types::U64 iova, Types::U32 bytes, Pm4::RegionKind kind)
{
    Types::U64 mixed = iova ^ (static_cast<Types::U64>(bytes) << 40) ^ (static_cast<Types::U64>(kind) << 58);

    mixed ^= mixed >> 33;
    mixed *= 0xFF51AFD7ED558CCDull;
    mixed ^= mixed >> 33;

    return static_cast<Types::U32>(mixed) & (REGION_SLOTS - 1u);
}

static bool AddRegion(WalkState& state, Types::U64 iova, Types::U32 bytes, Pm4::RegionKind kind, Types::U32 depth)
{
    Pm4::Walk& walk = *state.walk;
    Types::U32 slot = RegionHash(iova, bytes, kind);

    for (Types::U32 probe = 0; probe < REGION_SLOTS; ++probe)
    {
        RegionSlot& entry = regionSlots[slot];

        if (entry.generation != regionGeneration)
        {
            if (walk.regionCount >= Pm4::MAX_REGIONS)
            {
                ++walk.droppedRegions;

                return false;
            }

            entry.iova = iova;
            entry.bytes = bytes;
            entry.kind = kind;
            entry.generation = regionGeneration;

            Pm4::Region& region = walk.regions[walk.regionCount++];
            region.iova = iova;
            region.bytes = bytes;
            region.kind = kind;
            region.depth = static_cast<Types::U8>(depth);
            region.reserved = 0;

            return true;
        }

        if (entry.iova == iova && entry.bytes == bytes && entry.kind == kind) return false;

        slot = (slot + 1u) & (REGION_SLOTS - 1u);
    }

    ++walk.droppedRegions;

    return false;
}

static void WalkBuffer(WalkState& state, Types::U64 iova, Types::U32 dwords, Types::U32 depth, Pm4::RegionKind kind);

static void CaptureAddressRegisters(WalkState& state, Types::U32 first, Types::U32 count, Types::U32 depth)
{
    const Types::U32 last = first + count;

    for (Types::U32 index = 0; index < ADDRESS_REGISTER_COUNT; ++index)
    {
        const AddressRegister& entry = ADDRESS_REGISTERS[index];

        if (entry.low + 1u < first || entry.low >= last) continue;

        const Types::U64 address = (static_cast<Types::U64>(shadow[entry.low]) |
                                    (static_cast<Types::U64>(shadow[entry.low + 1u]) << 32)) & ~entry.clearMask;

        if (address == 0ull) continue;

        AddRegion(state, address, entry.window, entry.kind, depth);
    }
}

static void WriteRegister(Types::U32 reg, Types::U32 value)
{
    if (reg >= Pm4::REGISTER_COUNT)
    {
        ++totals.registerWritesOutOfRange;

        return;
    }

    ++totals.registerWrites[reg];
    shadow[reg] = value;
}

static void HandleIndirect(WalkState& state, const Types::U32* words, Types::U32 count, Types::U32 depth,
                           Types::U32 sizeMask, Pm4::RegionKind kind)
{
    if (count < 3u)
    {
        ++state.walk->malformed;

        return;
    }

    const Types::U64 address = static_cast<Types::U64>(words[0]) | (static_cast<Types::U64>(words[1]) << 32);
    const Types::U32 size = words[2] & sizeMask;

    if (kind == Pm4::RegionKind::Ib) ++state.walk->ibs;

    WalkBuffer(state, address, size, depth, kind);
}

static void HandleDrawState(WalkState& state, const Types::U32* words, Types::U32 count, Types::U32 depth)
{
    Pm4::Walk& walk = *state.walk;

    for (Types::U32 index = 0; index + 2u < count; index += 3u)
    {
        const Types::U32 control = words[index];
        const Types::U64 address = static_cast<Types::U64>(words[index + 1u]) |
                                   (static_cast<Types::U64>(words[index + 2u]) << 32);
        const Types::U32 dwords = control & Pm4::DRAW_STATE_COUNT_MASK;

        if ((control & (Pm4::DRAW_STATE_DISABLE | Pm4::DRAW_STATE_DISABLE_ALL_GROUPS)) != 0u) continue;
        if (dwords == 0u || address == 0ull) continue;

        ++walk.drawStateGroups;

        if ((control & Pm4::DRAW_STATE_BINNING) != 0u) ++walk.drawStateBinning;
        if ((control & Pm4::DRAW_STATE_GMEM) != 0u) ++walk.drawStateGmem;
        if ((control & Pm4::DRAW_STATE_SYSMEM) != 0u) ++walk.drawStateSysmem;

        WalkBuffer(state, address, dwords, depth + 1u, Pm4::RegionKind::DrawState);
    }
}

static void HandleLoadState(WalkState& state, const Types::U32* words, Types::U32 count, Types::U32 depth)
{
    Pm4::Walk& walk = *state.walk;

    if (count < 1u)
    {
        ++walk.malformed;

        return;
    }

    const Types::U32 control = words[0];
    const Types::U32 type = (control >> 14) & 0x3u;
    const Types::U32 source = (control >> 16) & 0x3u;
    const Types::U32 block = (control >> 18) & 0xFu;
    const Types::U32 units = (control >> 22) & 0x3FFu;

    ++walk.loadStates;
    ++totals.loadStateBlocks[block][type];
    ++totals.loadStateSources[source];

    if (source != Pm4::STATE_SOURCE_INDIRECT) return;

    if (count < 3u)
    {
        ++walk.malformed;

        return;
    }

    const Types::U64 address = static_cast<Types::U64>(words[1] & ~0x3u) | (static_cast<Types::U64>(words[2]) << 32);
    const Types::U32 bytes = Pm4::LoadStateBytes(block, type, units);

    if (address == 0ull || bytes == 0u) return;

    const bool program = type == Pm4::STATE_TYPE_SHADER && block >= Pm4::STATE_BLOCK_FIRST_SHADER &&
                         block <= Pm4::STATE_BLOCK_LAST_SHADER;

    AddRegion(state, address, bytes, program ? Pm4::RegionKind::Shader : Pm4::RegionKind::LoadState, depth);
}

static void HandleStartBin(WalkState& state, const Types::U32* words, Types::U32 count, Types::U32 depth)
{
    Pm4::Walk& walk = *state.walk;

    ++walk.binPackets;

    if (count < 4u)
    {
        ++walk.malformed;

        return;
    }

    const Types::U32 bins = words[0] < Pm4::MAX_BINS ? words[0] : Pm4::MAX_BINS;
    const Types::U64 prefix = static_cast<Types::U64>(words[1]) | (static_cast<Types::U64>(words[2]) << 32);
    const Types::U32 prefixDwords = words[3] & Pm4::IB_SIZE_MASK;

    for (Types::U32 bin = 0; bin < bins; ++bin)
    {
        ++walk.ibs;

        WalkBuffer(state, prefix + static_cast<Types::U64>(bin) * prefixDwords * 4ull, prefixDwords, depth + 1u,
                   Pm4::RegionKind::Ib);
    }
}

static void HandleDrawTable(WalkState& state, const Types::U32* words, Types::U32 count, Types::U32 depth)
{
    if (count < 4u)
    {
        ++state.walk->malformed;

        return;
    }

    const Types::U64 table = static_cast<Types::U64>(words[0]) | (static_cast<Types::U64>(words[1]) << 32);
    const Types::U32 stride = words[2] >> Pm4::DRAW_TABLE_STRIDE_SHIFT;
    const Types::U64 total = static_cast<Types::U64>(stride) * words[3];

    ++state.walk->ibs;

    WalkBuffer(state, table, total > Pm4::IB_SIZE_MASK ? Pm4::IB_SIZE_MASK : static_cast<Types::U32>(total), depth + 1u,
               Pm4::RegionKind::Ib);
}

static void HandleRegisterBunch(WalkState& state, const Types::U32* words, Types::U32 count, Types::U32 skip,
                                Types::U32 depth)
{
    for (Types::U32 index = skip; index + 1u < count; index += 2u)
    {
        WriteRegister(words[index], words[index + 1u]);

        if (words[index] < Pm4::REGISTER_COUNT) CaptureAddressRegisters(state, words[index], 1u, depth);
    }
}

static bool HandleType7(WalkState& state, Types::U32 opcode, const Types::U32* words, Types::U32 count,
                        Types::U32 depth)
{
    Pm4::Walk& walk = *state.walk;

    ++totals.opcodes[opcode];

    switch (opcode)
    {
        case Pm4::CP_INDIRECT_BUFFER:
        case Pm4::CP_INDIRECT_BUFFER_PFD:
            HandleIndirect(state, words, count, depth + 1u, Pm4::IB_SIZE_MASK, Pm4::RegionKind::Ib);
            return true;
        case Pm4::CP_INDIRECT_BUFFER_CHAIN:
            HandleIndirect(state, words, count, depth, Pm4::IB_SIZE_MASK, Pm4::RegionKind::Ib);
            return false;
        case Pm4::CP_SET_AMBLE:
            HandleIndirect(state, words, count, depth + 1u, Pm4::AMBLE_SIZE_MASK, Pm4::RegionKind::Amble);
            return true;
        case Pm4::CP_SET_DRAW_STATE:
            HandleDrawState(state, words, count, depth);
            return true;
        case Pm4::CP_LOAD_STATE6_GEOM:
        case Pm4::CP_LOAD_STATE6_FRAG:
        case Pm4::CP_LOAD_STATE6:
            HandleLoadState(state, words, count, depth);
            return true;
        case Pm4::CP_CONTEXT_REG_BUNCH:
            HandleRegisterBunch(state, words, count, 0u, depth);
            return true;
        case Pm4::CP_NON_CONTEXT_REG_BUNCH:
            HandleRegisterBunch(state, words, count, 2u, depth);
            return true;
        case Pm4::CP_DRAW_INDX_OFFSET:
            ++walk.draws;
            if (count >= 1u) ++totals.primitives[words[0] & (Pm4::PRIMITIVE_COUNT - 1u)];
            if (count >= 3u) walk.indices += words[2];
            return true;
        case Pm4::CP_DRAW_INDX:
        case Pm4::CP_DRAW_AUTO:
        case Pm4::CP_DRAW_INDIRECT:
        case Pm4::CP_DRAW_INDX_INDIRECT:
        case Pm4::CP_DRAW_INDIRECT_MULTI:
            ++walk.draws;
            if (count >= 1u && opcode != Pm4::CP_DRAW_INDX) ++totals.primitives[words[0] & (Pm4::PRIMITIVE_COUNT - 1u)];
            return true;
        case Pm4::CP_EXEC_CS:
        case Pm4::CP_EXEC_CS_INDIRECT:
            ++walk.dispatches;
            return true;
        case Pm4::CP_BLIT:
            ++walk.blits;
            return true;
        case Pm4::CP_EVENT_WRITE7:
            if (count >= 1u) ++totals.events[words[0] & (Pm4::EVENT_COUNT - 1u)];
            return true;
        case Pm4::CP_SET_MARKER:
            if (count >= 1u && (words[0] & Pm4::MARKER_IFPC_SELECT) == 0u)
            {
                const Types::U32 mode = words[0] & Pm4::MARKER_MODE_MASK;

                walk.markerModes |= 1u << mode;
                ++totals.markers[mode];
            }
            return true;
        case Pm4::CP_SET_MODE:
            ++walk.setModePackets;
            return true;
        case Pm4::CP_START_BIN:
            HandleStartBin(state, words, count, depth);
            return true;
        case Pm4::CP_FIXED_STRIDE_DRAW_TABLE:
            HandleDrawTable(state, words, count, depth);
            return true;
        case Pm4::CP_SET_BIN_DATA5:
        case Pm4::CP_SET_BIN_DATA5_OFFSET:
        case Pm4::CP_END_BIN:
            ++walk.binPackets;
            return true;
        default:
            return true;
    }
}

static void WalkBuffer(WalkState& state, Types::U64 iova, Types::U32 dwords, Types::U32 depth, Pm4::RegionKind kind)
{
    Pm4::Walk& walk = *state.walk;

    if (iova == 0ull || dwords == 0u) return;

    if (depth > Pm4::MAX_DEPTH)
    {
        ++walk.depthOverflows;

        return;
    }

    if (!AddRegion(state, iova, dwords * 4u, kind, depth))
    {
        ++walk.repeatedBuffers;

        return;
    }

    if (depth > walk.maxDepth) walk.maxDepth = depth;

    Types::U32* words = payload[depth];
    Types::U32 offset = 0;

    while (offset < dwords)
    {
        Types::U32 header = 0;

        if (!state.reader->read(state.reader->opaque, iova + static_cast<Types::U64>(offset) * 4ull, &header, 1u))
        {
            ++walk.unreadable;

            return;
        }

        const Types::U32 remaining = dwords - offset - 1u;
        const Types::U64 body = iova + static_cast<Types::U64>(offset + 1u) * 4ull;

        if (Pm4::IsType4Header(header))
        {
            const Types::U32 count = header & Pm4::TYPE4_COUNT_MASK;
            const Types::U32 reg = (header >> 8) & Pm4::TYPE4_REGISTER_MASK;

            if (count > remaining)
            {
                ++walk.malformed;

                return;
            }

            if (count != 0u && !state.reader->read(state.reader->opaque, body, words, count))
            {
                ++walk.unreadable;

                return;
            }

            ++walk.packets4;

            if (state.reader->packet != nullptr) state.reader->packet(state.reader->opaque, body - 4ull, header, depth);

            for (Types::U32 index = 0; index < count; ++index) WriteRegister(reg + index, words[index]);

            if (reg < Pm4::REGISTER_COUNT) CaptureAddressRegisters(state, reg, count, depth);

            walk.dwordsDecoded += 1u + count;
            offset += 1u + count;

            continue;
        }

        if (Pm4::IsType7Header(header))
        {
            const Types::U32 count = header & Pm4::TYPE7_COUNT_MASK;
            const Types::U32 opcode = (header >> 16) & Pm4::TYPE7_OPCODE_MASK;

            if (count > remaining)
            {
                ++walk.malformed;

                return;
            }

            if (count != 0u && !state.reader->read(state.reader->opaque, body, words, count))
            {
                ++walk.unreadable;

                return;
            }

            ++walk.packets7;
            walk.dwordsDecoded += 1u + count;

            if (state.reader->packet != nullptr) state.reader->packet(state.reader->opaque, body - 4ull, header, depth);
            offset += 1u + count;

            if (!HandleType7(state, opcode, words, count, depth)) return;

            continue;
        }

        ++walk.malformed;

        return;
    }
}

void Pm4::WalkSubmission(const Pm4::Reader& reader, const Pm4::IbEntry* ibs, Types::U32 count, Pm4::Walk& walk)
{
    walk.packets4 = 0;
    walk.packets7 = 0;
    walk.draws = 0;
    walk.indices = 0;
    walk.dispatches = 0;
    walk.blits = 0;
    walk.ibs = 0;
    walk.drawStateGroups = 0;
    walk.drawStateBinning = 0;
    walk.drawStateGmem = 0;
    walk.drawStateSysmem = 0;
    walk.loadStates = 0;
    walk.binPackets = 0;
    walk.setModePackets = 0;
    walk.markerModes = 0;
    walk.maxDepth = 0;
    walk.malformed = 0;
    walk.unreadable = 0;
    walk.depthOverflows = 0;
    walk.repeatedBuffers = 0;
    walk.droppedRegions = 0;
    walk.dwordsDecoded = 0;
    walk.regionCount = 0;

    ++regionGeneration;

    if (regionGeneration == 0u)
    {
        for (Types::U32 index = 0; index < REGION_SLOTS; ++index) regionSlots[index].generation = 0;

        regionGeneration = 1u;
    }

    if (reader.read == nullptr) return;

    WalkState state;
    state.reader = &reader;
    state.walk = &walk;

    for (Types::U32 index = 0; index < count; ++index)
    {
        ++walk.ibs;

        WalkBuffer(state, ibs[index].iova, ibs[index].bytes / 4u, 1u, Pm4::RegionKind::Ib);
    }

    ++totals.submissions;
    totals.packets4 += walk.packets4;
    totals.packets7 += walk.packets7;
    totals.draws += walk.draws;
    totals.dispatches += walk.dispatches;
    totals.blits += walk.blits;
    totals.ibs += walk.ibs;
    totals.drawStateGroups += walk.drawStateGroups;
    totals.loadStates += walk.loadStates;
    totals.malformed += walk.malformed;
    totals.unreadable += walk.unreadable;
    totals.depthOverflows += walk.depthOverflows;

    if (walk.maxDepth > totals.maxDepth) totals.maxDepth = walk.maxDepth;
    if (walk.draws > totals.maxDrawsPerSubmission) totals.maxDrawsPerSubmission = walk.draws;
}
