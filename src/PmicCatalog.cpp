#include "PmicCatalog.hpp"

static constexpr Types::U32 RANGE_COUNT = static_cast<Types::U32>(sizeof(PmicCatalog::RANGES) / sizeof(PmicCatalog::RANGES[0]));

static bool Covers(const PmicCatalog::PeripheralRange& range, Types::U32 sid, Types::U32 periph)
{
    if (range.sid != PmicCatalog::ANY_SID && range.sid != sid) return false;
    if (periph < range.first || periph > range.last) return false;

    return (periph - range.first) % range.step == 0;
}

static bool IsRegulator(Types::U8 type)
{
    return type == PmicCatalog::TYPE_LDO || type == PmicCatalog::TYPE_BUCK_FTS || type == PmicCatalog::TYPE_BOB;
}

static const PmicCatalog::PeripheralRange* Find(Types::U32 sid, Types::U32 periph)
{
    const PmicCatalog::PeripheralRange* found = nullptr;

    for (Types::U32 index = 0; index < RANGE_COUNT; ++index)
    {
        if (Covers(PmicCatalog::RANGES[index], sid, periph)) found = &PmicCatalog::RANGES[index];
    }

    return found;
}

bool PmicCatalog::Write(Types::U32 sid, Types::U32 periph, Types::U8 reg, Types::U8 value, Types::U8* regs)
{
    if (reg != PmicCatalog::REG_EN_CTL) return false;

    const PmicCatalog::PeripheralRange* range = Find(sid, periph);
    if (range == nullptr || !IsRegulator(range->type)) return false;

    const bool enabled = (value & PmicCatalog::EN_CTL_ENABLE) != 0;

    regs[PmicCatalog::REG_EN_CTL] = value;
    regs[PmicCatalog::REG_STATUS1] = enabled ? PmicCatalog::STATUS1_VREG_READY : 0;
    regs[PmicCatalog::REG_STATUS3] = enabled ? PmicCatalog::STATUS3_READY : 0;

    return true;
}

void PmicCatalog::Apply(Types::U32 sid, Types::U32 periph, Types::U8* regs)
{
    for (Types::U32 index = 0; index < RANGE_COUNT; ++index)
    {
        const PmicCatalog::PeripheralRange& range = PmicCatalog::RANGES[index];
        if (!Covers(range, sid, periph)) continue;

        regs[PmicCatalog::REG_DIG_MINOR] = static_cast<Types::U8>(range.digitalRevision & 0x0Fu);
        regs[PmicCatalog::REG_DIG_MAJOR] = static_cast<Types::U8>(range.digitalRevision >> 4);
        regs[PmicCatalog::REG_ANA_MINOR] = range.analogMinor;
        regs[PmicCatalog::REG_ANA_MAJOR] = 0;
        regs[PmicCatalog::REG_TYPE] = range.type;
        regs[PmicCatalog::REG_SUBTYPE] = range.subtype;

        if (IsRegulator(range.type))
        {
            regs[PmicCatalog::REG_EN_CTL] = PmicCatalog::EN_CTL_ENABLE;
            regs[PmicCatalog::REG_STATUS1] = PmicCatalog::STATUS1_VREG_READY;
            regs[PmicCatalog::REG_STATUS3] = PmicCatalog::STATUS3_READY;
        }

        Types::U16 limit = 0;
        if (range.type == PmicCatalog::TYPE_LDO) limit = PmicCatalog::ULS_LDO_MILLIVOLTS;
        if (range.type == PmicCatalog::TYPE_BUCK_FTS) limit = PmicCatalog::ULS_SMPS_MILLIVOLTS;
        if (limit == 0) continue;

        regs[PmicCatalog::REG_ULS_VSET_LB] = static_cast<Types::U8>(limit & 0xFFu);
        regs[PmicCatalog::REG_ULS_VSET_UB] = static_cast<Types::U8>(limit >> 8);

        if (range.type != PmicCatalog::TYPE_BUCK_FTS) continue;

        regs[PmicCatalog::REG_FTS_VMAX_LB] = static_cast<Types::U8>(limit & 0xFFu);
        regs[PmicCatalog::REG_FTS_VMAX_UB] = static_cast<Types::U8>(limit >> 8);
    }
}
