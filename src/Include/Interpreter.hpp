#pragma once

#include "Types.hpp"
#include "CpuState.hpp"
#include "Decoder.hpp"

namespace Interpreter
{
    Types::Status Initialise();
    void Shutdown();
    void SetWriteWatch(Types::U64 address);

    Types::Status Step(CpuState::Core& core);

    Types::Status Execute(CpuState::Core& core, const Decoder::Instruction& instruction);

    Types::U64 InstructionsExecuted(const CpuState::Core& core);

    void ClearExclusiveMonitor(CpuState::Core& core);

    bool HasExclusiveMonitor(const CpuState::Core& core);

    Types::U64 SystemSequence();
    bool WriteAdvancesSystemSequence(Types::U32 raw);

    struct SavedState
    {
        Types::U64 exclusiveAddress[Types::NUM_CORES];
        Types::U64 exclusiveSize[Types::NUM_CORES];
        Types::U8 exclusiveValid[Types::NUM_CORES];
        Types::U64 systemSequence;
        Types::U64 tagSeed;
    };

    void SaveState(SavedState& state);
    void RestoreState(const SavedState& state);
}
