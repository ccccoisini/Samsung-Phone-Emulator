#pragma once

#include "Arm32.hpp"
#include "CpuState.hpp"
#include <Hypervisor/Hypervisor.h>

namespace Arm32Hvf
{
    struct ThreadState
    {
        Types::U64 returnAddresses[4];
        Types::U64 stateAddresses[4];
        Types::U64 savedState;
        Types::U64 entryState;
        Types::U64 entryAddress;
        Types::U64 guestDebugControl;
        Types::U64 guestBreakpoints[16][2];
        Types::U32 returnCount;
        bool savedStateValid;
        Arm32::State arm;
    };

    void CaptureThread(ThreadState& destination);
    void RestoreThread(const ThreadState& source);
    bool Enable(hv_vcpu_t cpu);
    bool ConfigureReturns(hv_vcpu_t cpu, Types::U64 kernelOffset);
    bool WillInterpret(hv_vcpu_t cpu);
    bool HandleReturn(hv_vcpu_t cpu, CpuState::Core& core);
    bool IsReturnAddress(Types::U64 address);
    bool DebugRegister(hv_vcpu_t cpu, Types::U32 encoding, bool read, Types::U64& value);
    const char* LastError();
    void Report(Types::U32 coreIndex);
}
