#pragma once

#include "Arm32.hpp"
#include "CpuState.hpp"
#include "Types.hpp"

namespace Arm32Jit
{
    static constexpr Types::U32 MAX_BLOCK_INSTRUCTIONS = 64;
    static constexpr Types::U64 CODE_BYTES = 32ull << 20;
    static constexpr Types::U32 BLOCK_TABLE_SIZE = 1u << 16;
    static constexpr Types::U32 BLOCK_PROBE_LIMIT = 8;
    static constexpr Types::U32 MAX_BLOCK_WORDS = 16384;
    static constexpr const char* ENABLE_ENV = "DM2Q_ARM32_JIT";
    static constexpr const char* TRACE_ENV = "DM2Q_ARM32_JIT_TRACE";

    struct Stats
    {
        Types::U64 blocksTranslated;
        Types::U64 instructionsTranslated;
        Types::U64 instructionsFallback;
        Types::U64 blockRuns;
        Types::U64 lookupMisses;
        Types::U64 flushes;
        Types::U64 codeBytes;
    };

    bool Enabled();
    Arm32::Result Run(Arm32::State& state, CpuState::Core& core, Types::U64 instructionBudget, Types::U64 deadlineNanos,
                      Arm32::CounterSource counter);
    void FlushThread();
    const Stats& ThreadStats();
    void Report(Types::U32 coreIndex);
}
