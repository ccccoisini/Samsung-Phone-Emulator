#pragma once

#include "Types.hpp"
#include "CpuState.hpp"

namespace WorldSwitch
{
    enum class World : Types::U8
    {
        Off = 0,
        Secure = 1,
        NonSecure = 2
    };

    struct NonSecureRegs
    {
        Types::U64 x[31];
        Types::U64 pc;
        Types::U64 cpsr;
    };

    using MmuSync = void (*)(CpuState::Core& core);

    Types::Status Initialise(Types::U32 coreCount);
    void Shutdown();

    void SetMmuSync(MmuSync sync);

    Types::U32 CoreCount();

    World WorldOf(Types::U32 coreIndex);
    void SetWorld(Types::U32 coreIndex, World world);

    CpuState::Core& SecureState(Types::U32 coreIndex);
    void BindSecureCore(Types::U32 coreIndex, CpuState::Core* core);

    void CaptureNonSecure(Types::U32 coreIndex, NonSecureRegs& regs);

    void EnterMonitorFromSmc(Types::U32 coreIndex, const NonSecureRegs& regs, Types::U64 syndrome);
    void EnterMonitorFromFiq(Types::U32 coreIndex, const NonSecureRegs& regs);

    Types::Status RunSecure(Types::U32 coreIndex, Types::U32 maxSteps);

    Types::Status ServiceSmc(Types::U32 coreIndex, NonSecureRegs& regs, Types::U64 syndrome, Types::U32 maxSteps);
}
