#pragma once

#include "Types.hpp"

namespace PmicCatalog
{
    static constexpr Types::U8 REG_DIG_MINOR = 0x00;
    static constexpr Types::U8 REG_DIG_MAJOR = 0x01;
    static constexpr Types::U8 REG_ANA_MINOR = 0x02;
    static constexpr Types::U8 REG_ANA_MAJOR = 0x03;
    static constexpr Types::U8 REG_TYPE = 0x04;
    static constexpr Types::U8 REG_SUBTYPE = 0x05;
    static constexpr Types::U8 REG_ULS_VSET_LB = 0x68;
    static constexpr Types::U8 REG_ULS_VSET_UB = 0x69;
    static constexpr Types::U8 REG_FTS_VMAX_LB = 0x39;
    static constexpr Types::U8 REG_FTS_VMAX_UB = 0x3A;
    static constexpr Types::U8 REG_STATUS1 = 0x08;
    static constexpr Types::U8 REG_STATUS3 = 0x0A;
    static constexpr Types::U8 REG_EN_CTL = 0x46;

    static constexpr Types::U8 EN_CTL_ENABLE = 0x80;
    static constexpr Types::U8 STATUS1_VREG_READY = 0x80;
    static constexpr Types::U8 STATUS3_READY = 0x01;

    static constexpr Types::U16 ULS_LDO_MILLIVOLTS = 3300;
    static constexpr Types::U16 ULS_SMPS_MILLIVOLTS = 2400;

    static constexpr Types::U8 TYPE_CHARGER = 0x02;
    static constexpr Types::U8 TYPE_LDO = 0x04;
    static constexpr Types::U8 TYPE_CLOCK = 0x06;
    static constexpr Types::U8 TYPE_MISC = 0x07;
    static constexpr Types::U8 TYPE_BCL = 0x09;
    static constexpr Types::U8 TYPE_FUEL_GAUGE = 0x0D;
    static constexpr Types::U8 TYPE_BUCK_FTS = 0x1C;
    static constexpr Types::U8 TYPE_BOB = 0x29;
    static constexpr Types::U8 TYPE_SDAM = 0x2E;

    static constexpr Types::U8 SUBTYPE_CHARGER_CHGR = 0xA8;
    static constexpr Types::U8 SUBTYPE_BCL = 0x07;
    static constexpr Types::U8 SUBTYPE_FUEL_GAUGE = 0x05;
    static constexpr Types::U8 SUBTYPE_FTS525 = 0x11;
    static constexpr Types::U8 SUBTYPE_LDO515 = 0x50;
    static constexpr Types::U8 SUBTYPE_BOB = 0x01;
    static constexpr Types::U8 SUBTYPE_SDAM = 0x01;
    static constexpr Types::U8 SUBTYPE_MISC = 0x01;
    static constexpr Types::U8 SUBTYPE_CLOCK_XO = 0x01;
    static constexpr Types::U8 SUBTYPE_CLOCK_SLEEP = 0x01;
    static constexpr Types::U8 SUBTYPE_CLOCK_RF = 0x08;
    static constexpr Types::U8 SUBTYPE_CLOCK_LN_BB = 0x09;
    static constexpr Types::U8 SUBTYPE_CLOCK_DIV = 0x05;
    static constexpr Types::U8 SUBTYPE_CLOCK_DIST = 0x0F;

    static constexpr Types::U8 REVISION_0_0 = 0x00;
    static constexpr Types::U8 REVISION_1_0 = 0x10;
    static constexpr Types::U8 REVISION_2_0 = 0x20;
    static constexpr Types::U8 REVISION_5_1 = 0x51;

    static constexpr Types::U8 SMPS_STRIDE = 3;
    static constexpr Types::U8 BOB_STRIDE = 2;
    static constexpr Types::U8 ANY_SID = 0xFF;

    struct PeripheralRange
    {
        Types::U8 sid;
        Types::U8 first;
        Types::U8 last;
        Types::U8 step;
        Types::U8 type;
        Types::U8 subtype;
        Types::U8 digitalRevision;
        Types::U8 analogMinor;
    };

    static constexpr PeripheralRange RANGES[] =
    {
        { ANY_SID, 0x09, 0x09, 1, TYPE_MISC, SUBTYPE_MISC, REVISION_5_1, 0 },
        { ANY_SID, 0x51, 0x51, 1, TYPE_CLOCK, SUBTYPE_CLOCK_SLEEP, REVISION_2_0, 0 },
        { ANY_SID, 0x5E, 0x5E, 1, TYPE_CLOCK, SUBTYPE_CLOCK_DIST, REVISION_2_0, 1 },

        { 0x0, 0x50, 0x50, 1, TYPE_CLOCK, SUBTYPE_CLOCK_XO, REVISION_2_0, 0 },
        { 0x0, 0x54, 0x58, 1, TYPE_CLOCK, SUBTYPE_CLOCK_RF, REVISION_2_0, 0 },
        { 0x0, 0x59, 0x5B, 1, TYPE_CLOCK, SUBTYPE_CLOCK_LN_BB, REVISION_2_0, 0 },
        { 0x0, 0x5C, 0x5C, 1, TYPE_CLOCK, SUBTYPE_CLOCK_DIV, REVISION_2_0, 0 },
        { 0x0, 0x70, 0xB7, 1, TYPE_SDAM, SUBTYPE_SDAM, REVISION_1_0, 0 },

        { 0x1, 0xE4, 0xE6, BOB_STRIDE, TYPE_BOB, SUBTYPE_BOB, REVISION_0_0, 0 },
        { 0x1, 0xC1, 0xD1, 1, TYPE_LDO, SUBTYPE_LDO515, REVISION_2_0, 0 },

        { 0x2, 0x9B, 0xAA, SMPS_STRIDE, TYPE_BUCK_FTS, SUBTYPE_FTS525, REVISION_2_0, 0 },
        { 0x2, 0xC1, 0xC3, 1, TYPE_LDO, SUBTYPE_LDO515, REVISION_2_0, 0 },
        { 0x3, 0x9B, 0xB0, SMPS_STRIDE, TYPE_BUCK_FTS, SUBTYPE_FTS525, REVISION_2_0, 0 },
        { 0x3, 0xC1, 0xC3, 1, TYPE_LDO, SUBTYPE_LDO515, REVISION_2_0, 0 },
        { 0x4, 0x9B, 0xAA, SMPS_STRIDE, TYPE_BUCK_FTS, SUBTYPE_FTS525, REVISION_2_0, 0 },
        { 0x4, 0xC1, 0xC3, 1, TYPE_LDO, SUBTYPE_LDO515, REVISION_2_0, 0 },
        { 0x5, 0x9B, 0xB0, SMPS_STRIDE, TYPE_BUCK_FTS, SUBTYPE_FTS525, REVISION_2_0, 0 },
        { 0x5, 0xC1, 0xC3, 1, TYPE_LDO, SUBTYPE_LDO515, REVISION_2_0, 0 },
        { 0x6, 0x9B, 0xAA, SMPS_STRIDE, TYPE_BUCK_FTS, SUBTYPE_FTS525, REVISION_2_0, 0 },
        { 0x6, 0xC1, 0xC3, 1, TYPE_LDO, SUBTYPE_LDO515, REVISION_2_0, 0 },

        { 0x7, 0x26, 0x26, 1, TYPE_CHARGER, SUBTYPE_CHARGER_CHGR, REVISION_2_0, 0 },
        { 0x7, 0x47, 0x48, 1, TYPE_BCL, SUBTYPE_BCL, REVISION_0_0, 0 },
        { 0x7, 0x4F, 0x4F, 1, TYPE_FUEL_GAUGE, SUBTYPE_FUEL_GAUGE, REVISION_1_0, 0 },

        { 0xA, 0xC1, 0xC7, 1, TYPE_LDO, SUBTYPE_LDO515, REVISION_2_0, 0 },
        { 0xB, 0xC1, 0xC7, 1, TYPE_LDO, SUBTYPE_LDO515, REVISION_2_0, 0 },
        { 0xC, 0x40, 0x46, 1, TYPE_LDO, SUBTYPE_LDO515, REVISION_2_0, 0 },
        { 0xD, 0x40, 0x46, 1, TYPE_LDO, SUBTYPE_LDO515, REVISION_2_0, 0 },
    };

    void Apply(Types::U32 sid, Types::U32 periph, Types::U8* regs);
    bool Write(Types::U32 sid, Types::U32 periph, Types::U8 reg, Types::U8 value, Types::U8* regs);
}
