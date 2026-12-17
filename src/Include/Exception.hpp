#pragma once

#include "Types.hpp"
#include "CpuState.hpp"

namespace Exception
{
    enum class Kind : Types::U8
    {
        Synchronous = 0,
        Irq,
        Fiq,
        SError
    };

    enum class SyndromeClass : Types::U8
    {
        Unknown = 0x00,
        WfiWfe = 0x01,
        SimdFpAccess = 0x07,
        IllegalExecution = 0x0E,
        Svc64 = 0x15,
        Hvc64 = 0x16,
        Smc64 = 0x17,
        SysRegTrap = 0x18,
        SveAccess = 0x19,
        PointerAuthFailure = 0x1C,
        InstructionAbortLowerEl = 0x20,
        InstructionAbortSameEl = 0x21,
        PcAlignment = 0x22,
        DataAbortLowerEl = 0x24,
        DataAbortSameEl = 0x25,
        SpAlignment = 0x26,
        BranchTarget = 0x0D,
        Brk = 0x3C
    };

    Types::Status Initialise();
    void Shutdown();

    void SetEl3Implemented(bool implemented);
    bool El3Implemented();
    bool IsSecure(const CpuState::Core& core);

    void Raise(CpuState::Core& core, Kind kind, SyndromeClass syndromeClass, Types::U32 iss, Types::U64 faultAddress);

    void RaiseDataAbort(CpuState::Core& core, Types::GuestVirt address, Types::AccessType accessType, Types::U32 faultStatusCode);
    void RaiseInstructionAbort(CpuState::Core& core, Types::GuestVirt address, Types::U32 faultStatusCode);
    void RaiseUndefined(CpuState::Core& core);

    void SetPendingIrq(Types::U32 coreIndex, bool pending);
    void SetPendingFiq(Types::U32 coreIndex, bool pending);

    bool HasPendingInterrupt(const CpuState::Core& core);
    void DeliverPending(CpuState::Core& core);

    Types::Status Eret(CpuState::Core& core);

    Types::U64 PackPstate(const CpuState::Core& core);
    void ApplyPstate(CpuState::Core& core, Types::U64 pstate);

    struct SavedState
    {
        Types::U8 pendingIrq[Types::NUM_CORES];
        Types::U8 pendingFiq[Types::NUM_CORES];
        Types::U8 dit[Types::NUM_CORES];
        Types::U8 il[Types::NUM_CORES];
        Types::U32 pendingExit[Types::NUM_CORES];
    };

    void SaveState(SavedState& state);
    void RestoreState(const SavedState& state);
}
