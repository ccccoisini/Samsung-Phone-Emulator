#include "Arm32Internal.hpp"

#include <cstring>

static Types::U32 ReadSingle(const Arm32::State& state, Types::U32 index)
{
    return static_cast<Types::U32>(state.d[index / 2] >> ((index & 1) * 32));
}

static void WriteSingle(Arm32::State& state, Types::U32 index, Types::U32 value)
{
    const Types::U32 shift = (index & 1) * 32;
    state.d[index / 2] = (state.d[index / 2] & ~(0xFFFFFFFFULL << shift)) | (Types::U64(value) << shift);
}

bool Arm32Internal::ExecuteFloating(Arm32Internal::Context& context, Types::U32 instruction)
{
    if (ExecuteNeon(context, instruction)) return true;
    auto& state = context.state;
    if (!state.floatingEnabled)
    {
        if ((instruction & 0x0E000E00) != 0x0C000A00 && (instruction & 0x0F000E00) != 0x0E000A00) return false;
        context.result = Arm32::Result::FloatingTrap;
        return true;
    }
    if (ExecuteVfp(context, instruction)) return true;
    const Types::U32 bits = instruction & 0x0FFFFFFF;
    const Types::U32 rn = (instruction >> 16) & 15;
    const Types::U32 rt = (instruction >> 12) & 15;
    const bool load = instruction & (1U << 20);
    if ((bits & 0x0F000F10) == 0x0E000B10)
    {
        if (rt == 15) return false;
        const Types::U32 reg = rn | ((instruction >> 3) & 16);
        const Types::U32 width = instruction & (1U << 22) ? 8 : instruction & 32 ? 16 : 32;
        const Types::U64 mask = (1ULL << width) - 1;
        if (!load && (instruction & (1U << 23)))
        {
            const bool quad = instruction & (1U << 21);
            if (quad && (reg & 1)) return false;
            Types::U64 value = 0;
            for (Types::U32 shift = 0; shift < 64; shift += width) value |= (state.r[rt] & mask) << shift;
            state.d[reg] = value;
            if (quad) state.d[reg + 1] = value;
        }
        else
        {
            const Types::U32 lane = width == 8 ? ((instruction >> 19) & 4) | ((instruction >> 5) & 3) :
                                    width == 16 ? ((instruction >> 20) & 2) | ((instruction >> 6) & 1) : (instruction >> 21) & 1;
            if (load)
            {
                Types::U32 value = static_cast<Types::U32>((state.d[reg] >> (lane * width)) & mask);
                if (!(instruction & (1U << 23)) && width != 32)
                    value = static_cast<Types::I32>(value << (32 - width)) >> (32 - width);
                state.r[rt] = value;
            }
            else state.d[reg] = (state.d[reg] & ~(mask << (lane * width))) | ((state.r[rt] & mask) << (lane * width));
        }
        return true;
    }
    if ((bits & 0x0FE00FFF) == 0x0EE00A10 && rn == 1)
    {
        if (load)
        {
            if (rt == 15) state.cpsr = (state.cpsr & 0x0FFFFFFF) | (state.fpscr & 0xF0000000);
            else state.r[rt] = state.fpscr;
        }
        else
        {
            if (rt == 15) return false;
            state.fpscr = state.r[rt];
        }
        return true;
    }
    if ((bits & 0x0FE00F7F) == 0x0E000A10)
    {
        if (rt == 15) return false;
        const Types::U32 single = rn * 2 + ((instruction >> 7) & 1);
        if (load) state.r[rt] = ReadSingle(state, single);
        else WriteSingle(state, single, state.r[rt]);
        return true;
    }
    if ((bits & 0x0FE00FD0) == 0x0C400B10)
    {
        if (rt == 15 || rn == 15) return false;
        const Types::U32 reg = (instruction & 15) | ((instruction >> 1) & 16);
        if (load)
        {
            state.r[rt] = static_cast<Types::U32>(state.d[reg]);
            state.r[rn] = static_cast<Types::U32>(state.d[reg] >> 32);
        }
        else state.d[reg] = state.r[rt] | (Types::U64(state.r[rn]) << 32);
        return true;
    }
    if ((bits & 0x0E000E00) != 0x0C000A00) return false;
    const bool wide = instruction & 0x100;
    const Types::U32 reg = wide ? rt | ((instruction >> 18) & 16) : rt * 2 + ((instruction >> 22) & 1);
    const bool before = instruction & (1U << 24);
    const bool up = instruction & (1U << 23);
    const bool writeback = instruction & (1U << 21);
    const Types::U32 bytes = (instruction & 255) * 4;
    const Types::U32 base = ReadRegister(context, rn) & (rn == 15 ? ~3U : ~0U);
    const Types::U32 count = before && !writeback ? 1 : bytes / (wide ? 8 : 4);
    if (!count || reg + count > 32 || (wide && count != 1 && (bytes & 7))) return false;
    Types::U32 address = before && !writeback ? (up ? base + bytes : base - bytes) : up ? base : base - bytes;
    for (Types::U32 index = 0; index < count; ++index)
    {
        Types::U64 value = 0;
        if (load)
        {
            if (!Load(context, address, wide ? 8 : 4, value)) return true;
            if (wide) state.d[reg + index] = value;
            else WriteSingle(state, reg + index, static_cast<Types::U32>(value));
        }
        else
        {
            value = wide ? state.d[reg + index] : ReadSingle(state, reg + index);
            if (!Store(context, address, wide ? 8 : 4, value)) return true;
        }
        address += wide ? 8 : 4;
    }
    if (writeback && rn != 15) state.r[rn] = up ? base + bytes : base - bytes;
    return true;
}
