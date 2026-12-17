#include "Max77705.hpp"

#include "Log.hpp"
#include "Tlmm.hpp"

#include <cstring>

struct RegisterSeed
{
    Types::U32 reg;
    Types::U32 value;
};

static constexpr RegisterSeed FUELGAUGE_MODEL_DATA[Max77705::FG_MODEL_DATA_COUNT] = {
    { 0x02, 0x7F80 }, { 0x12, 0x3C00 }, { 0x1E, 0x0247 }, { 0x21, 0x6200 },
    { 0x22, 0x1E00 }, { 0x2A, 0x023C }, { 0x2C, 0xE3E1 }, { 0x2D, 0x290E },
    { 0x2E, 0x0400 }, { 0x2F, 0x0001 }, { 0x32, 0x0F00 }, { 0x33, 0xFFFF },
    { 0x37, 0x05E0 }, { 0x42, 0x0D00 }, { 0xB4, 0x7F80 }, { 0xB8, 0x0000 },
    { 0xB9, 0x006B }, { 0xBA, 0x090C }
};

static Max77705::State state;

static Types::U32 BlockIndex(Max77705::Block block)
{
    return static_cast<Types::U32>(block);
}

static bool BlockFor(Types::U8 address, Max77705::Block& block)
{
    if (address == Max77705::PMIC_ADDRESS) block = Max77705::Block::Pmic;
    else if (address == Max77705::USBC_ADDRESS) block = Max77705::Block::Usbc;
    else if (address == Max77705::CHARGER_ADDRESS) block = Max77705::Block::Charger;
    else if (address == Max77705::FUELGAUGE_ADDRESS) block = Max77705::Block::Fuelgauge;
    else if (address == Max77705::DEBUG_ADDRESS) block = Max77705::Block::Debug;
    else return false;

    return true;
}

static Types::U32 FuelgaugeDefault(Types::U32 reg)
{
    switch (reg)
    {
        case Max77705::FG_SOCREP_REG:
        case Max77705::FG_SOCMIX_REG:
        case Max77705::FG_SOCAV_REG:
        case Max77705::FG_VFSOC_REG:
            return Max77705::FG_SOC_VALUE;
        case Max77705::FG_VCELL_REG:
        case Max77705::FG_AVR_VCELL_REG:
        case Max77705::FG_VFOCV_REG:
        case Max77705::FG_OCV_REG:
            return Max77705::FG_VCELL_VALUE;
        case Max77705::FG_TEMPERATURE_REG:
        case Max77705::FG_AVR_TEMPERATURE_REG:
            return Max77705::FG_TEMPERATURE_VALUE;
        case Max77705::FG_CURRENT_REG:
        case Max77705::FG_AVG_CURRENT_REG:
            return Max77705::FG_CURRENT_VALUE;
        case Max77705::FG_FULLCAP_REG:
        case Max77705::FG_FULLCAP_REP_REG:
        case Max77705::FG_FULLCAP_NOM_REG:
        case Max77705::FG_DESIGNCAP_REG:
            return Max77705::FG_CAPACITY_VALUE;
        case Max77705::FG_REMCAP_REP_REG:
        case Max77705::FG_REMCAP_MIX_REG:
        case Max77705::FG_REMCAP_AV_REG:
            return Max77705::FG_REMCAP_VALUE;
        case Max77705::FG_VEMPTY_REG: return Max77705::FG_VEMPTY_VALUE;
        case Max77705::FG_ISYS_REG:
        case Max77705::FG_AVGISYS_REG:
            return Max77705::FG_ISYS_VALUE;
        case Max77705::FG_VSYS_REG: return Max77705::FG_VSYS_VALUE;
        case Max77705::FG_RCOMP_REG: return Max77705::FG_RCOMP_VALUE;
        case Max77705::FG_TEMPCO_REG: return Max77705::FG_TEMPCO_VALUE;
        case Max77705::FG_DQACC_REG: return Max77705::FG_DQACC_VALUE;
        case Max77705::FG_DPACC_REG: return Max77705::FG_DPACC_VALUE;
        case Max77705::FG_INIT_RESULT_REG: return Max77705::FG_MODEL_DATA_VERSION;
        default:
            break;
    }

    for (Types::U32 index = 0; index < Max77705::FG_MODEL_DATA_COUNT; ++index)
    {
        if (FUELGAUGE_MODEL_DATA[index].reg == reg) return FUELGAUGE_MODEL_DATA[index].value;
    }

    return 0;
}

static Types::U32 DefaultRegister(Max77705::Block block, Types::U32 reg)
{
    if (block == Max77705::Block::Pmic)
    {
        if (reg == Max77705::PMIC_REG_PMICID1) return Max77705::PMICID1_VALUE;
        if (reg == Max77705::PMIC_REG_PMICREV) return Max77705::PMICREV_VALUE;
        if (reg == Max77705::PMIC_REG_INTSRC_MASK) return Max77705::INTSRC_MASK_VALUE;
        if (reg == Max77705::PMIC_REG_SYSTEM_INT_MASK) return Max77705::SYSTEM_INT_MASK_VALUE;

        return 0;
    }

    if (block == Max77705::Block::Usbc)
    {
        if (reg == Max77705::USBC_REG_UIC_HW_REV) return Max77705::UIC_HW_REV_VALUE;
        if (reg == Max77705::USBC_REG_UIC_FW_REV) return Max77705::UIC_FW_REV_VALUE;
        if (reg == Max77705::USBC_REG_UIC_FW_MINOR) return Max77705::UIC_FW_MINOR_VALUE;
        if (reg >= Max77705::USBC_REG_UIC_INT_M && reg <= Max77705::USBC_REG_VDM_INT_M) return Max77705::USBC_INT_MASK_VALUE;

        return 0;
    }

    if (block == Max77705::Block::Charger)
    {
        if (reg == Max77705::PMIC_REG_PMICREV) return Max77705::PMICREV_VALUE;
        if (reg == Max77705::CHG_REG_INT_MASK) return Max77705::CHG_INT_MASK_VALUE;
        if (reg == Max77705::CHG_REG_INT_OK) return Max77705::CHG_INT_OK_VALUE;
        if (reg == Max77705::CHG_REG_DETAILS_00) return Max77705::CHG_DETAILS_00_VALUE;
        if (reg == Max77705::CHG_REG_DETAILS_01) return Max77705::CHG_DETAILS_01_VALUE;
        if (reg == Max77705::CHG_REG_DETAILS_02) return Max77705::CHG_DETAILS_02_VALUE;
        if (reg == Max77705::CHG_REG_CNFG_00) return Max77705::CHG_CNFG_00_VALUE;
        if (reg == Max77705::CHG_REG_CNFG_12) return Max77705::CHG_CNFG_12_VALUE;

        return 0;
    }

    if (block == Max77705::Block::Fuelgauge) return FuelgaugeDefault(reg);

    return 0;
}

static Types::U32 Stored(Max77705::Block block, Types::U32 reg)
{
    const Types::U32 index = BlockIndex(block);

    if (state.written[index][reg] != 0) return state.registers[index][reg];

    return DefaultRegister(block, reg);
}

static void Store(Max77705::Block block, Types::U32 reg, Types::U32 value)
{
    const Types::U32 index = BlockIndex(block);

    state.registers[index][reg] = static_cast<Types::U16>(value);
    state.written[index][reg] = 1;
}

static Types::U32 PendingUsbc()
{
    Types::U32 pending = 0;

    for (Types::U32 offset = 0; offset < 4; ++offset)
    {
        const Types::U32 latched = Stored(Max77705::Block::Usbc, Max77705::USBC_REG_UIC_INT + offset);
        const Types::U32 mask = Stored(Max77705::Block::Usbc, Max77705::USBC_REG_UIC_INT_M + offset);

        pending |= latched & ~mask & 0xFFu;
    }

    return pending;
}

static Types::U32 InterruptSources()
{
    Types::U32 sources = 0;

    if (PendingUsbc() != 0) sources |= Max77705::INTSRC_USBC;

    const Types::U32 charger = Stored(Max77705::Block::Charger, Max77705::CHG_REG_INT) & ~Stored(Max77705::Block::Charger, Max77705::CHG_REG_INT_MASK);

    if ((charger & 0xFFu) != 0) sources |= Max77705::INTSRC_CHG;

    return sources;
}

static void UpdateLine()
{
    const Types::U32 enabled = InterruptSources() & ~Stored(Max77705::Block::Pmic, Max77705::PMIC_REG_INTSRC_MASK) & 0x0Fu;
    const bool low = enabled != 0;

    state.lineLow = low ? 1u : 0u;
    Tlmm::SetInput(Max77705::IRQ_GPIO, !low);
}

static void Latch(Max77705::Block block, Types::U32 reg, Types::U32 bits)
{
    Store(block, reg, Stored(block, reg) | bits);
}

static Types::U32 StatusRegister(Types::U32 reg, bool& computed)
{
    const bool attached = state.cable != 0;

    computed = true;

    if (reg == Max77705::USBC_REG_USBC_STATUS1) return attached ? (Max77705::USBC_STATUS1_VBADC_5V | Max77705::USBC_STATUS1_UIDADC_OPEN) : 0;
    if (reg == Max77705::USBC_REG_BC_STATUS) return attached ? (Max77705::BC_STATUS_VBUSDET | Max77705::BC_STATUS_CHGTYP_SDP) : 0;

    if (reg == Max77705::USBC_REG_CC_STATUS0)
    {
        if (!attached) return 0;

        return Max77705::CC_STATUS0_CCPINSTAT_CC1 | Max77705::CC_STATUS0_CCISTAT_DEFAULT | Max77705::CC_STATUS0_SINK;
    }

    if (reg == Max77705::USBC_REG_PD_STATUS1) return 0;

    computed = false;

    return 0;
}

static Types::U32 ReadRegister(Max77705::Block block, Types::U32 reg)
{
    if (block == Max77705::Block::Pmic && reg == Max77705::PMIC_REG_INTSRC) return InterruptSources();

    if (block == Max77705::Block::Usbc)
    {
        bool computed = false;
        const Types::U32 status = StatusRegister(reg, computed);

        if (computed) return status;

        if (reg >= Max77705::USBC_REG_UIC_INT && reg <= Max77705::USBC_REG_VDM_INT)
        {
            const Types::U32 value = Stored(block, reg);

            Store(block, reg, 0);
            UpdateLine();

            return value;
        }
    }

    if (block == Max77705::Block::Charger)
    {
        if (reg == Max77705::CHG_REG_INT)
        {
            const Types::U32 value = Stored(block, reg);

            Store(block, reg, 0);
            UpdateLine();

            return value;
        }

        if (reg == Max77705::CHG_REG_INT_OK)
        {
            const Types::U32 value = Stored(block, reg) & ~Max77705::CHG_INT_OK_CHGIN;

            return state.cable != 0 ? value | Max77705::CHG_INT_OK_CHGIN : value;
        }

        if (reg == Max77705::CHG_REG_DETAILS_00)
        {
            const Types::U32 value = Stored(block, reg) & ~Max77705::CHG_DETAILS_00_CHGIN_VALID;

            return state.cable != 0 ? value | Max77705::CHG_DETAILS_00_CHGIN_VALID : value;
        }
    }

    return Stored(block, reg);
}

static void AnswerOpcode()
{
    const Types::U32 opcode = Stored(Max77705::Block::Usbc, Max77705::USBC_REG_OPCODE_WRITE);

    Store(Max77705::Block::Usbc, Max77705::USBC_REG_OPCODE_READ, opcode);

    for (Types::U32 index = 1; index <= Max77705::OPCODE_BYTES; ++index)
    {
        Store(Max77705::Block::Usbc, Max77705::USBC_REG_OPCODE_READ + index, 0);
    }

    ++state.commandsAnswered;
    Latch(Max77705::Block::Usbc, Max77705::USBC_REG_UIC_INT, Max77705::UIC_INT_APCMDRES);
}

static void WriteRegister(Max77705::Block block, Types::U32 reg, Types::U32 value)
{
    if (block == Max77705::Block::Pmic && reg == Max77705::PMIC_REG_INTSRC) return;

    Store(block, reg, value);

    if (block == Max77705::Block::Usbc && reg == Max77705::USBC_REG_OPCODE_WRITE_END) AnswerOpcode();
}

void Max77705::Reset()
{
    std::memset(&state, 0, sizeof(state));
    UpdateLine();
}

bool Max77705::Handles(Types::U8 address)
{
    Max77705::Block block = Max77705::Block::Pmic;

    return BlockFor(address, block);
}

Types::U32 Max77705::Write(Types::U8 address, const Types::U8* bytes, Types::U32 length)
{
    Max77705::Block block = Max77705::Block::Pmic;

    if (!BlockFor(address, block) || length == 0) return length;

    const Types::U32 index = BlockIndex(block);
    const bool wide = block == Max77705::Block::Fuelgauge;
    Types::U32 reg = bytes[0];
    Types::U32 offset = 1;

    state.pointer[index] = reg;

    while (offset < length)
    {
        Types::U32 value = bytes[offset];

        if (wide)
        {
            if (offset + 1 >= length) break;

            value |= static_cast<Types::U32>(bytes[offset + 1]) << 8;
            offset += 2;
        }
        else
        {
            offset += 1;
        }

        WriteRegister(block, reg, value);
        reg = (reg + 1u) & 0xFFu;
    }

    UpdateLine();

    return length;
}

void Max77705::Read(Types::U8 address, Types::U8* bytes, Types::U32 length)
{
    Max77705::Block block = Max77705::Block::Pmic;

    if (!BlockFor(address, block))
    {
        std::memset(bytes, 0, length);
        return;
    }

    const Types::U32 index = BlockIndex(block);
    const bool wide = block == Max77705::Block::Fuelgauge;
    Types::U32 reg = state.pointer[index];
    Types::U32 offset = 0;

    while (offset < length)
    {
        const Types::U32 value = ReadRegister(block, reg);

        bytes[offset] = static_cast<Types::U8>(value & 0xFFu);
        ++offset;

        if (wide && offset < length)
        {
            bytes[offset] = static_cast<Types::U8>((value >> 8) & 0xFFu);
            ++offset;
        }

        reg = (reg + 1u) & 0xFFu;
    }

    UpdateLine();
}

Types::U32 Max77705::RegisterValue(Max77705::Block block, Types::U32 reg)
{
    if (reg >= Max77705::REGISTER_COUNT || block == Max77705::Block::Count) return 0;

    return Stored(block, reg);
}

void Max77705::SetCable(bool attached)
{
    const Types::U32 next = attached ? 1u : 0u;

    if (state.cable == next) return;

    state.cable = next;
    Latch(Max77705::Block::Usbc, Max77705::USBC_REG_UIC_INT, Max77705::UIC_INT_VBUSDET | Max77705::UIC_INT_CHGTYP);
    Latch(Max77705::Block::Usbc, Max77705::USBC_REG_CC_INT, Max77705::CC_INT_CCSTAT | Max77705::CC_INT_CCISTAT);
    Latch(Max77705::Block::Usbc, Max77705::USBC_REG_PD_INT, Max77705::PD_INT_DATAROLE);
    Latch(Max77705::Block::Charger, Max77705::CHG_REG_INT, Max77705::CHG_INT_CHGIN);
    UpdateLine();

    LOG_INFO(Log::Category::Device, "max77705: usb cable %s (cc sink, vbus %s, sdp)", attached ? "attached" : "detached",
             attached ? "valid" : "absent");
}

bool Max77705::CableAttached()
{
    return state.cable != 0;
}

bool Max77705::InterruptAsserted()
{
    return state.lineLow != 0;
}

Types::U32 Max77705::CommandsAnswered()
{
    return state.commandsAnswered;
}

void Max77705::SaveState(Max77705::State& saved)
{
    std::memcpy(&saved, &state, sizeof(saved));
}

bool Max77705::RestoreState(const Max77705::State& saved)
{
    for (Types::U32 index = 0; index < Max77705::BLOCK_COUNT; ++index)
    {
        if (saved.pointer[index] >= Max77705::REGISTER_COUNT) return false;
    }

    if (saved.cable > 1 || saved.lineLow > 1) return false;

    std::memcpy(&state, &saved, sizeof(state));
    UpdateLine();

    return true;
}
