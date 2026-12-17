#include "PmicPbs.hpp"

#include "Log.hpp"

#include <cstring>

static constexpr Types::U32 CORE_COUNT = static_cast<Types::U32>(sizeof(PmicPbs::CORES) / sizeof(PmicPbs::CORES[0]));

static_assert(CORE_COUNT <= PmicPbs::MAX_CORES, "every PBS core needs a state slot");

static PmicPbs::Core cores[PmicPbs::MAX_CORES];

static Types::I32 FindCore(Types::U32 sid, Types::U32 periph)
{
    for (Types::U32 index = 0; index < CORE_COUNT; ++index)
    {
        if (PmicPbs::CORES[index].sid == sid && PmicPbs::CORES[index].periph == periph) return static_cast<Types::I32>(index);
    }

    return -1;
}

static Types::U32 CoreRamBytes(const PmicPbs::CoreSpec& spec)
{
    return spec.ramBytes > PmicPbs::MAX_RAM_BYTES ? PmicPbs::MAX_RAM_BYTES : spec.ramBytes;
}

static Types::U32 CoreRamStart(const PmicPbs::CoreSpec& spec)
{
    return (static_cast<Types::U32>(PmicPbs::ROM_SIZE_UNITS) << (PmicPbs::ROM_SIZE_SHIFT & 3u)) * PmicPbs::SIZE_UNIT_BYTES;
}

static bool RamIndex(const PmicPbs::CoreSpec& spec, Types::U32 address, Types::U32& index)
{
    const Types::U32 start = CoreRamStart(spec);

    if (address < start) return false;

    index = address - start;

    return index + PmicPbs::WORD_BYTES <= CoreRamBytes(spec);
}

static void CommitWrite(Types::U32 slot)
{
    PmicPbs::Core& core = cores[slot];
    Types::U32 index = 0;

    if (RamIndex(PmicPbs::CORES[slot], core.address, index)) std::memcpy(core.ram + index, core.writeLatch, PmicPbs::WORD_BYTES);

    core.address = static_cast<Types::U16>(core.address + PmicPbs::WORD_BYTES);
}

static void FetchRead(Types::U32 slot)
{
    PmicPbs::Core& core = cores[slot];
    Types::U32 index = 0;

    std::memset(core.readLatch, 0, sizeof(core.readLatch));

    if (RamIndex(PmicPbs::CORES[slot], core.address, index)) std::memcpy(core.readLatch, core.ram + index, PmicPbs::WORD_BYTES);
}

void PmicPbs::Reset()
{
    std::memset(cores, 0, sizeof(cores));
}

void PmicPbs::SeedRegisters(Types::U32 sid, Types::U32 periph, Types::U8* regs)
{
    const Types::I32 slot = FindCore(sid, periph);
    if (slot < 0) return;

    regs[PmicPbs::REG_REVISION1] = PmicPbs::REVISION_MINOR;
    regs[PmicPbs::REG_REVISION2] = PmicPbs::REVISION_MAJOR;
    regs[PmicPbs::REG_PERIPH_TYPE] = PmicPbs::TYPE_VALUE;
    regs[PmicPbs::REG_PERIPH_SUBTYPE] = PmicPbs::SUBTYPE_VALUE;
    regs[PmicPbs::REG_INSTANCE_COUNT] = PmicPbs::INSTANCE_COUNT;
    regs[PmicPbs::REG_RAM_BASE] = 0;
    regs[PmicPbs::REG_RAM_SIZE_UNITS] = PmicPbs::ROM_SIZE_UNITS;
    regs[PmicPbs::REG_RAM_SIZE_SHIFT] = PmicPbs::ROM_SIZE_SHIFT;
}

bool PmicPbs::Owns(Types::U32 sid, Types::U32 periph)
{
    return FindCore(sid, periph) >= 0;
}

bool PmicPbs::Read(Types::U32 sid, Types::U32 periph, Types::U8 reg, Types::U8& value)
{
    const Types::I32 slot = FindCore(sid, periph);
    if (slot < 0) return false;

    PmicPbs::Core& core = cores[slot];

    if (reg == PmicPbs::REG_MEM_INTF_ADDR_LSB)
    {
        value = static_cast<Types::U8>(core.address & 0xFFu);
        return true;
    }

    if (reg == PmicPbs::REG_MEM_INTF_ADDR_MSB)
    {
        value = static_cast<Types::U8>(core.address >> 8);
        return true;
    }

    if (reg == PmicPbs::REG_MEM_INTF_GRANT)
    {
        value = (core.request & PmicPbs::REQUEST_BIT) != 0 ? PmicPbs::GRANT_BIT : 0;
        return true;
    }

    if (reg >= PmicPbs::REG_MEM_INTF_RD_DATA0 && reg <= PmicPbs::REG_MEM_INTF_RD_DATA3)
    {
        if (reg == PmicPbs::REG_MEM_INTF_RD_DATA0) FetchRead(static_cast<Types::U32>(slot));

        value = core.readLatch[reg - PmicPbs::REG_MEM_INTF_RD_DATA0];

        if (reg == PmicPbs::REG_MEM_INTF_RD_DATA3) core.address = static_cast<Types::U16>(core.address + PmicPbs::WORD_BYTES);

        return true;
    }

    return false;
}

bool PmicPbs::Write(Types::U32 sid, Types::U32 periph, Types::U8 reg, Types::U8 value)
{
    const Types::I32 slot = FindCore(sid, periph);
    if (slot < 0) return false;

    PmicPbs::Core& core = cores[slot];

    if (reg == PmicPbs::REG_MEM_INTF_ADDR_LSB)
    {
        core.address = static_cast<Types::U16>((core.address & 0xFF00u) | value);
        return true;
    }

    if (reg == PmicPbs::REG_MEM_INTF_ADDR_MSB)
    {
        core.address = static_cast<Types::U16>((core.address & 0x00FFu) | (static_cast<Types::U16>(value) << 8));
        LOG_DEBUG(Log::Category::Device, "pbs: sid %u periph 0x%x memory interface address 0x%04x", sid, periph, core.address);
        return true;
    }

    if (reg == PmicPbs::REG_MEM_INTF_REQUEST)
    {
        core.request = value;
        return true;
    }

    if (reg >= PmicPbs::REG_MEM_INTF_WR_DATA0 && reg <= PmicPbs::REG_MEM_INTF_WR_DATA3)
    {
        core.writeLatch[reg - PmicPbs::REG_MEM_INTF_WR_DATA0] = value;

        if (reg == PmicPbs::REG_MEM_INTF_WR_DATA3) CommitWrite(static_cast<Types::U32>(slot));

        return true;
    }

    return false;
}

Types::U32 PmicPbs::RamBytes(Types::U32 sid, Types::U32 periph)
{
    const Types::I32 slot = FindCore(sid, periph);

    return slot < 0 ? 0 : CoreRamBytes(PmicPbs::CORES[slot]);
}

Types::U32 PmicPbs::RamStart(Types::U32 sid, Types::U32 periph)
{
    const Types::I32 slot = FindCore(sid, periph);

    return slot < 0 ? 0 : CoreRamStart(PmicPbs::CORES[slot]);
}

bool PmicPbs::PeekWord(Types::U32 sid, Types::U32 periph, Types::U32 address, Types::U32& word)
{
    const Types::I32 slot = FindCore(sid, periph);
    Types::U32 index = 0;

    if (slot < 0 || !RamIndex(PmicPbs::CORES[slot], address, index)) return false;

    std::memcpy(&word, cores[slot].ram + index, sizeof(word));

    return true;
}

void PmicPbs::SaveState(PmicPbs::SavedState& destination)
{
    std::memcpy(destination.cores, cores, sizeof(cores));
}

void PmicPbs::RestoreState(const PmicPbs::SavedState& source)
{
    std::memcpy(cores, source.cores, sizeof(cores));
}
