#pragma once

#include "CpuState.hpp"
#include "Mmu.hpp"

namespace Arm32
{
    enum class Result : Types::U8
    {
        Continue,
        SupervisorCall,
        MemoryFault,
        FloatingTrap,
        Undefined
    };

    struct State
    {
        Types::U32 r[16];
        Types::U32 cpsr;
        Types::U32 tls;
        Types::U32 fpscr;
        bool floatingEnabled;
        Types::U64 d[32];
        Types::U32 instruction;
        Types::U32 instructionBytes;
        Types::U32 immediate;
        Types::U32 exclusiveAddress;
        Types::U64 exclusiveValue;
        Types::U32 exclusiveBytes;
        Types::U64 retired;
        bool physicalBus;
        Types::GuestPhys localAliasBase;
        Types::U32 localAliasSize;
        Mmu::FaultInfo fault;
        Mmu::FetchWindow fetchWindow;
    };

    using CounterSource = Types::U64 (*)();

    void Reset(State& state);
    Result Step(State& state, CpuState::Core& core, CounterSource counter = nullptr);
}
