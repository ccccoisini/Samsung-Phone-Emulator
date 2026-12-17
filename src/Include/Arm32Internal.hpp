#pragma once

#include "Arm32.hpp"

namespace Arm32Internal
{
    static constexpr Types::U32 FLAG_N = 1U << 31;
    static constexpr Types::U32 FLAG_Z = 1U << 30;
    static constexpr Types::U32 FLAG_C = 1U << 29;
    static constexpr Types::U32 FLAG_V = 1U << 28;
    static constexpr Types::U32 FLAG_T = 1U << 5;

    struct Context
    {
        Arm32::State& state;
        CpuState::Core& core;
        Types::U32 pc;
        Types::U32 nextPc;
        Arm32::Result result;
        Arm32::CounterSource counter;
    };

    bool Condition(Types::U32 cpsr, Types::U32 condition);
    Types::U32 ReadRegister(const Context& context, Types::U32 index);
    void WriteRegister(Context& context, Types::U32 index, Types::U32 value, bool exchange = false);
    void SetNz(Arm32::State& state, Types::U32 value);
    Types::U32 Add(Arm32::State& state, Types::U32 left, Types::U32 right, bool carry, bool flags);
    Types::U32 Shift(Arm32::State& state, Types::U32 value, Types::U32 kind, Types::U32 amount, bool immediate, bool flags);
    Types::U32 PackHalfwords(Arm32::State& state, Types::U32 first, Types::U32 second, Types::U32 amount, bool top);
    bool Load(Context& context, Types::U32 address, Types::U32 bytes, Types::U64& value);
    bool Store(Context& context, Types::U32 address, Types::U32 bytes, Types::U64 value);
    bool StoreExclusive(Context& context, Types::U32 address, Types::U32 bytes, Types::U64 value, bool& success);
    bool Transfer(Context& context, Types::U32 address, Types::U32 target, Types::U32 bytes, bool load, bool sign = false);
    bool Multiple(Context& context, Types::U32 base, Types::U32 registers, bool load, bool before, bool up, bool writeback);
    bool Data(Context& context, Types::U32 op, Types::U32 target, Types::U32 left, Types::U32 right, bool flags);
    Types::U32 Crc(Types::U32 accumulator, Types::U32 value, Types::U32 bytes, bool castagnoli);
    bool ExecuteCounter(Context& context, Types::U32 instruction);
    bool ExecuteArm(Context& context, Types::U32 instruction);
    bool ExecuteThumb(Context& context, Types::U16 instruction);
    bool ExecuteThumbWide(Context& context, Types::U32 instruction);
    bool ExecuteVfp(Context& context, Types::U32 instruction);
    bool ExecuteNeon(Context& context, Types::U32 instruction);
    bool ExecuteFloating(Context& context, Types::U32 instruction);
}
