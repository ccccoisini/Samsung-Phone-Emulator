#pragma once

#include "Types.hpp"

namespace Max77705
{
    static constexpr Types::U8 PMIC_ADDRESS = 0x66;
    static constexpr Types::U8 USBC_ADDRESS = 0x25;
    static constexpr Types::U8 CHARGER_ADDRESS = 0x69;
    static constexpr Types::U8 FUELGAUGE_ADDRESS = 0x36;
    static constexpr Types::U8 DEBUG_ADDRESS = 0x62;

    static constexpr Types::U32 REGISTER_COUNT = 256;
    static constexpr Types::U32 IRQ_GPIO = 133;

    static constexpr Types::U32 PMIC_REG_PMICID1 = 0x00;
    static constexpr Types::U32 PMIC_REG_PMICREV = 0x01;
    static constexpr Types::U32 PMIC_REG_INTSRC = 0x22;
    static constexpr Types::U32 PMIC_REG_INTSRC_MASK = 0x23;
    static constexpr Types::U32 PMIC_REG_SYSTEM_INT = 0x24;
    static constexpr Types::U32 PMIC_REG_SYSTEM_INT_MASK = 0x26;

    static constexpr Types::U32 PMICID1_VALUE = 0x05;
    static constexpr Types::U32 PMICREV_VALUE = 0x03;
    static constexpr Types::U32 INTSRC_MASK_VALUE = 0xFF;
    static constexpr Types::U32 SYSTEM_INT_MASK_VALUE = 0xFF;

    static constexpr Types::U32 INTSRC_CHG = 1u << 0;
    static constexpr Types::U32 INTSRC_TOP = 1u << 1;
    static constexpr Types::U32 INTSRC_FG = 1u << 2;
    static constexpr Types::U32 INTSRC_USBC = 1u << 3;

    static constexpr Types::U32 USBC_REG_UIC_HW_REV = 0x00;
    static constexpr Types::U32 USBC_REG_UIC_FW_REV = 0x01;
    static constexpr Types::U32 USBC_REG_UIC_INT = 0x02;
    static constexpr Types::U32 USBC_REG_CC_INT = 0x03;
    static constexpr Types::U32 USBC_REG_PD_INT = 0x04;
    static constexpr Types::U32 USBC_REG_VDM_INT = 0x05;
    static constexpr Types::U32 USBC_REG_USBC_STATUS1 = 0x06;
    static constexpr Types::U32 USBC_REG_USBC_STATUS2 = 0x07;
    static constexpr Types::U32 USBC_REG_BC_STATUS = 0x08;
    static constexpr Types::U32 USBC_REG_UIC_FW_MINOR = 0x09;
    static constexpr Types::U32 USBC_REG_CC_STATUS0 = 0x0A;
    static constexpr Types::U32 USBC_REG_CC_STATUS1 = 0x0B;
    static constexpr Types::U32 USBC_REG_PD_STATUS0 = 0x0C;
    static constexpr Types::U32 USBC_REG_PD_STATUS1 = 0x0D;
    static constexpr Types::U32 USBC_REG_UIC_INT_M = 0x0E;
    static constexpr Types::U32 USBC_REG_CC_INT_M = 0x0F;
    static constexpr Types::U32 USBC_REG_PD_INT_M = 0x10;
    static constexpr Types::U32 USBC_REG_VDM_INT_M = 0x11;
    static constexpr Types::U32 USBC_REG_OPCODE_WRITE = 0x21;
    static constexpr Types::U32 USBC_REG_OPCODE_WRITE_END = 0x41;
    static constexpr Types::U32 USBC_REG_OPCODE_READ = 0x51;
    static constexpr Types::U32 OPCODE_BYTES = 32;

    static constexpr Types::U32 UIC_HW_REV_VALUE = 0x05;
    static constexpr Types::U32 UIC_FW_REV_VALUE = 0x70;
    static constexpr Types::U32 UIC_FW_MINOR_VALUE = 0x60;
    static constexpr Types::U32 USBC_INT_MASK_VALUE = 0xFF;

    static constexpr Types::U32 UIC_INT_APCMDRES = 1u << 7;
    static constexpr Types::U32 UIC_INT_SYSMSG = 1u << 6;
    static constexpr Types::U32 UIC_INT_VBUSDET = 1u << 5;
    static constexpr Types::U32 UIC_INT_CHGTYP = 1u << 1;
    static constexpr Types::U32 CC_INT_CCISTAT = 1u << 2;
    static constexpr Types::U32 CC_INT_CCSTAT = 1u << 0;
    static constexpr Types::U32 PD_INT_DATAROLE = 1u << 5;

    static constexpr Types::U32 BC_STATUS_VBUSDET = 1u << 7;
    static constexpr Types::U32 BC_STATUS_CHGTYP_SDP = 1u;
    static constexpr Types::U32 USBC_STATUS1_UIDADC_OPEN = 7u;
    static constexpr Types::U32 USBC_STATUS1_VBADC_5V = 4u << 3;
    static constexpr Types::U32 CC_STATUS0_SINK = 1u;
    static constexpr Types::U32 CC_STATUS0_CCISTAT_DEFAULT = 1u << 4;
    static constexpr Types::U32 CC_STATUS0_CCPINSTAT_CC1 = 1u << 6;

    static constexpr Types::U32 CHG_REG_INT = 0xB0;
    static constexpr Types::U32 CHG_REG_INT_MASK = 0xB1;
    static constexpr Types::U32 CHG_REG_INT_OK = 0xB2;
    static constexpr Types::U32 CHG_REG_DETAILS_00 = 0xB3;
    static constexpr Types::U32 CHG_REG_DETAILS_01 = 0xB4;
    static constexpr Types::U32 CHG_REG_DETAILS_02 = 0xB5;
    static constexpr Types::U32 CHG_REG_CNFG_00 = 0xB7;
    static constexpr Types::U32 CHG_REG_CNFG_12 = 0xC3;

    static constexpr Types::U32 CHG_INT_OK_VALUE = 0x1C;
    static constexpr Types::U32 CHG_DETAILS_00_VALUE = 0x00;
    static constexpr Types::U32 CHG_DETAILS_01_VALUE = 0x35;
    static constexpr Types::U32 CHG_DETAILS_02_VALUE = 0x00;
    static constexpr Types::U32 CHG_CNFG_00_VALUE = 0x04;
    static constexpr Types::U32 CHG_INT_MASK_VALUE = 0xFF;
    static constexpr Types::U32 CHG_CNFG_12_VALUE = 0x60;
    static constexpr Types::U32 CHG_INT_CHGIN = 1u << 6;
    static constexpr Types::U32 CHG_INT_OK_CHGIN = 1u << 6;
    static constexpr Types::U32 CHG_DETAILS_00_CHGIN_VALID = 3u << 5;

    static constexpr Types::U32 FG_STATUS_REG = 0x00;
    static constexpr Types::U32 FG_REMCAP_REP_REG = 0x05;
    static constexpr Types::U32 FG_SOCREP_REG = 0x06;
    static constexpr Types::U32 FG_TEMPERATURE_REG = 0x08;
    static constexpr Types::U32 FG_VCELL_REG = 0x09;
    static constexpr Types::U32 FG_CURRENT_REG = 0x0A;
    static constexpr Types::U32 FG_AVG_CURRENT_REG = 0x0B;
    static constexpr Types::U32 FG_SOCMIX_REG = 0x0D;
    static constexpr Types::U32 FG_SOCAV_REG = 0x0E;
    static constexpr Types::U32 FG_REMCAP_MIX_REG = 0x0F;
    static constexpr Types::U32 FG_FULLCAP_REG = 0x10;
    static constexpr Types::U32 FG_AVR_TEMPERATURE_REG = 0x16;
    static constexpr Types::U32 FG_DESIGNCAP_REG = 0x18;
    static constexpr Types::U32 FG_AVR_VCELL_REG = 0x19;
    static constexpr Types::U32 FG_REMCAP_AV_REG = 0x1F;
    static constexpr Types::U32 FG_FULLCAP_NOM_REG = 0x23;
    static constexpr Types::U32 FG_FULLCAP_REP_REG = 0x35;
    static constexpr Types::U32 FG_VEMPTY_REG = 0x3A;
    static constexpr Types::U32 FG_ISYS_REG = 0x43;
    static constexpr Types::U32 FG_AVGISYS_REG = 0x4B;
    static constexpr Types::U32 FG_VSYS_REG = 0xB1;
    static constexpr Types::U32 FG_INIT_RESULT_REG = 0xB2;
    static constexpr Types::U32 FG_OCV_REG = 0xEE;
    static constexpr Types::U32 FG_VFOCV_REG = 0xFB;
    static constexpr Types::U32 FG_VFSOC_REG = 0xFF;
    static constexpr Types::U32 FG_RCOMP_REG = 0x38;
    static constexpr Types::U32 FG_TEMPCO_REG = 0x39;
    static constexpr Types::U32 FG_DQACC_REG = 0x45;
    static constexpr Types::U32 FG_DPACC_REG = 0x46;

    static constexpr Types::U32 FG_SOC_VALUE = 0x3E00;
    static constexpr Types::U32 FG_VCELL_VALUE = 0xC580;
    static constexpr Types::U32 FG_TEMPERATURE_VALUE = 0x1900;
    static constexpr Types::U32 FG_CURRENT_VALUE = 0xFE80;
    static constexpr Types::U32 FG_CAPACITY_VALUE = 0x0708;
    static constexpr Types::U32 FG_REMCAP_VALUE = 0x045C;
    static constexpr Types::U32 FG_VEMPTY_VALUE = 0xA561;
    static constexpr Types::U32 FG_VFOCV_VALUE = 0xC700;
    static constexpr Types::U32 FG_ISYS_VALUE = 0x0180;
    static constexpr Types::U32 FG_VSYS_VALUE = 0x6400;
    static constexpr Types::U32 FG_RCOMP_VALUE = 0x002F;
    static constexpr Types::U32 FG_TEMPCO_VALUE = 0x171F;
    static constexpr Types::U32 FG_DQACC_VALUE = 0x01C2;
    static constexpr Types::U32 FG_DPACC_VALUE = 0x3200;
    static constexpr Types::U32 FG_MODEL_DATA_VERSION = 0x0004;
    static constexpr Types::U32 FG_MODEL_DATA_COUNT = 18;

    enum class Block : Types::U32
    {
        Pmic = 0,
        Usbc,
        Charger,
        Fuelgauge,
        Debug,
        Count
    };

    static constexpr Types::U32 BLOCK_COUNT = static_cast<Types::U32>(Block::Count);

    struct State
    {
        Types::U16 registers[BLOCK_COUNT][REGISTER_COUNT];
        Types::U8 written[BLOCK_COUNT][REGISTER_COUNT];
        Types::U32 pointer[BLOCK_COUNT];
        Types::U32 cable;
        Types::U32 commandsAnswered;
        Types::U32 lineLow;
    };

    void Reset();
    bool Handles(Types::U8 address);

    Types::U32 Write(Types::U8 address, const Types::U8* bytes, Types::U32 length);
    void Read(Types::U8 address, Types::U8* bytes, Types::U32 length);

    Types::U32 RegisterValue(Block block, Types::U32 reg);

    void SetCable(bool attached);
    bool CableAttached();
    bool InterruptAsserted();
    Types::U32 CommandsAnswered();

    void SaveState(State& state);
    bool RestoreState(const State& state);
}
