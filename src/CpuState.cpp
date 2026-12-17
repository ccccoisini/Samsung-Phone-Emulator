#include "CpuState.hpp"

#include <cstring>

static constexpr Types::U32 GPR_COUNT = 31;
static constexpr Types::U32 ZERO_REGISTER = 31;
static constexpr Types::U32 EL_MASK = 3;
static constexpr Types::U8 DAIF_MASK_ALL = 0x0F;
static constexpr Types::U32 CONDITION_MASK = 0x0F;
static constexpr Types::U32 CONDITION_ALWAYS = 0x0F;
static constexpr Types::U32 NZCV_N_SHIFT = 31;
static constexpr Types::U32 NZCV_Z_SHIFT = 30;
static constexpr Types::U32 NZCV_C_SHIFT = 29;
static constexpr Types::U32 NZCV_V_SHIFT = 28;

void CpuState::Reset(Core& core, Types::U32 coreIndex)
{
    std::memset(&core, 0, sizeof(Core));

    core.coreIndex = coreIndex;
    core.currentEl = static_cast<Types::U8>(Types::ExceptionLevel::El2);
    core.spSel = 1;
    core.daif = DAIF_MASK_ALL;
    core.instructionsRetired = 0;
    core.exitRequest = 0;
}

Types::U64 CpuState::ReadGpr(const Core& core, Types::U32 n)
{
    if (n >= GPR_COUNT) return 0;

    return core.x[n];
}

void CpuState::WriteGpr(Core& core, Types::U32 n, Types::U64 value)
{
    if (n >= GPR_COUNT) return;

    core.x[n] = value;
}

Types::U64 CpuState::ReadGprOrSp(const Core& core, Types::U32 n)
{
    if (n == ZERO_REGISTER) return ReadCurrentSp(core);
    if (n > ZERO_REGISTER) return 0;

    return core.x[n];
}

void CpuState::WriteGprOrSp(Core& core, Types::U32 n, Types::U64 value)
{
    if (n == ZERO_REGISTER)
    {
        WriteCurrentSp(core, value);
        return;
    }

    if (n > ZERO_REGISTER) return;

    core.x[n] = value;
}

Types::U64 CpuState::ReadCurrentSp(const Core& core)
{
    if (core.spSel == 0) return core.sp[0];

    return core.sp[core.currentEl & EL_MASK];
}

void CpuState::WriteCurrentSp(Core& core, Types::U64 value)
{
    if (core.spSel == 0)
    {
        core.sp[0] = value;
        return;
    }

    core.sp[core.currentEl & EL_MASK] = value;
}

Types::ExceptionLevel CpuState::CurrentExceptionLevel(const Core& core)
{
    return static_cast<Types::ExceptionLevel>(core.currentEl & EL_MASK);
}

Types::U32 CpuState::PackNzcv(const Core& core)
{
    Types::U32 nzcv = 0;

    if (core.flags.n != 0) nzcv |= Types::U32(1) << NZCV_N_SHIFT;
    if (core.flags.z != 0) nzcv |= Types::U32(1) << NZCV_Z_SHIFT;
    if (core.flags.c != 0) nzcv |= Types::U32(1) << NZCV_C_SHIFT;
    if (core.flags.v != 0) nzcv |= Types::U32(1) << NZCV_V_SHIFT;

    return nzcv;
}

void CpuState::UnpackNzcv(Core& core, Types::U32 nzcv)
{
    core.flags.n = static_cast<Types::U8>((nzcv >> NZCV_N_SHIFT) & 1);
    core.flags.z = static_cast<Types::U8>((nzcv >> NZCV_Z_SHIFT) & 1);
    core.flags.c = static_cast<Types::U8>((nzcv >> NZCV_C_SHIFT) & 1);
    core.flags.v = static_cast<Types::U8>((nzcv >> NZCV_V_SHIFT) & 1);
}

bool CpuState::TestCondition(const Core& core, Types::U32 condition)
{
    const Types::U32 code = condition & CONDITION_MASK;
    const bool n = core.flags.n != 0;
    const bool z = core.flags.z != 0;
    const bool c = core.flags.c != 0;
    const bool v = core.flags.v != 0;

    bool result = true;

    switch (code >> 1)
    {
        case 0: result = z; break;
        case 1: result = c; break;
        case 2: result = n; break;
        case 3: result = v; break;
        case 4: result = c && !z; break;
        case 5: result = n == v; break;
        case 6: result = (n == v) && !z; break;
        default: result = true; break;
    }

    if ((code & 1) != 0 && code != CONDITION_ALWAYS)
    {
        return !result;
    }

    return result;
}
