#include "Arm32Internal.hpp"

#include <bit>

bool Arm32Internal::ExecuteThumb(Arm32Internal::Context& context, Types::U16 instruction)
{
    auto& state = context.state;
    const Types::U32 rd = instruction & 7;
    const Types::U32 rn = (instruction >> 3) & 7;
    const bool flags = !(state.cpsr & 0x0600FC00);
    if ((instruction & 0xF800) < 0x1800)
    {
        const Types::U32 value = Shift(state, state.r[rn], (instruction >> 11) & 3, (instruction >> 6) & 31, true, flags);
        state.r[rd] = value;
        if (flags) SetNz(state, value);
        return true;
    }
    if ((instruction & 0xF800) == 0x1800)
    {
        const Types::U32 right = instruction & 0x400 ? (instruction >> 6) & 7 : state.r[(instruction >> 6) & 7];
        state.r[rd] = instruction & 0x200 ? Add(state, state.r[rn], ~right, true, flags) : Add(state, state.r[rn], right, false, flags);
        return true;
    }
    if ((instruction & 0xE000) == 0x2000)
    {
        const Types::U32 target = (instruction >> 8) & 7;
        const Types::U32 op = (instruction >> 11) & 3;
        const Types::U32 value = instruction & 255;
        if (op == 0)
        {
            state.r[target] = value;
            if (flags) SetNz(state, value);
        }
        if (op == 1) Add(state, state.r[target], ~value, true, true);
        if (op == 2) state.r[target] = Add(state, state.r[target], value, false, flags);
        if (op == 3) state.r[target] = Add(state, state.r[target], ~value, true, flags);
        return true;
    }
    if ((instruction & 0xFC00) == 0x4000)
    {
        const Types::U32 op = (instruction >> 6) & 15;
        if (op == 2 || op == 3 || op == 4 || op == 7)
        {
            state.r[rd] = Shift(state, state.r[rd], op == 7 ? 3 : op - 2, state.r[rn] & 255, false, flags);
            if (flags) SetNz(state, state.r[rd]);
            return true;
        }
        if (op == 13)
        {
            state.r[rd] *= state.r[rn];
            if (flags) SetNz(state, state.r[rd]);
            return true;
        }
        if (op == 9)
        {
            state.r[rd] = Add(state, 0, ~state.r[rn], true, flags);
            return true;
        }
        const Types::U32 mapped = op == 10 ? 10 : op == 11 ? 11 : op;
        return Data(context, mapped, rd, state.r[rd], state.r[rn], op == 8 || op == 10 || op == 11 || flags);
    }
    if ((instruction & 0xFC00) == 0x4400)
    {
        const Types::U32 target = rd | ((instruction >> 4) & 8);
        const Types::U32 source = (instruction >> 3) & 15;
        const Types::U32 op = (instruction >> 8) & 3;
        const Types::U32 value = ReadRegister(context, source);
        if (op == 0) WriteRegister(context, target, ReadRegister(context, target) + value);
        if (op == 1) Add(state, ReadRegister(context, target), ~value, true, true);
        if (op == 2) WriteRegister(context, target, value);
        if (op == 3)
        {
            if (instruction & 0x80) state.r[14] = (context.pc + 2) | 1;
            WriteRegister(context, 15, value, true);
        }
        return true;
    }
    if ((instruction & 0xF800) == 0x4800)
    {
        Transfer(context, ((context.pc + 4) & ~3U) + (instruction & 255) * 4, (instruction >> 8) & 7, 4, true);
        return true;
    }
    if ((instruction & 0xF000) == 0x5000)
    {
        const Types::U32 op = (instruction >> 9) & 7;
        const Types::U32 bytes = op == 0 || op == 4 ? 4 : op == 1 || op == 5 || op == 7 ? 2 : 1;
        Transfer(context, state.r[rn] + state.r[(instruction >> 6) & 7], rd, bytes, op >= 3, op == 3 || op == 7);
        return true;
    }
    if ((instruction & 0xE000) == 0x6000 || (instruction & 0xF000) == 0x8000)
    {
        const Types::U32 bytes = (instruction & 0xF000) == 0x8000 ? 2 : instruction & 0x1000 ? 1 : 4;
        Transfer(context, state.r[rn] + ((instruction >> 6) & 31) * bytes, rd, bytes, instruction & 0x800);
        return true;
    }
    if ((instruction & 0xF000) == 0x9000)
    {
        Transfer(context, state.r[13] + (instruction & 255) * 4, (instruction >> 8) & 7, 4, instruction & 0x800);
        return true;
    }
    if ((instruction & 0xF000) == 0xA000)
    {
        state.r[(instruction >> 8) & 7] = (instruction & 0x800 ? state.r[13] : (context.pc + 4) & ~3U) + (instruction & 255) * 4;
        return true;
    }
    if ((instruction & 0xFF00) == 0xB000)
    {
        const Types::U32 offset = (instruction & 127) * 4;
        state.r[13] = instruction & 0x80 ? state.r[13] - offset : state.r[13] + offset;
        return true;
    }
    if ((instruction & 0xF500) == 0xB100)
    {
        if ((state.r[rd] != 0) == ((instruction & 0x800) != 0))
            context.nextPc = context.pc + 4 + ((instruction >> 2) & 0x3E) + ((instruction >> 3) & 0x40);
        return true;
    }
    if ((instruction & 0xFF00) == 0xB200)
    {
        const Types::U32 op = (instruction >> 6) & 3;
        const Types::U32 value = state.r[rn];
        if (op == 0) state.r[rd] = static_cast<Types::I32>(static_cast<Types::I16>(value));
        if (op == 1) state.r[rd] = static_cast<Types::I32>(static_cast<Types::I8>(value));
        if (op == 2) state.r[rd] = value & 0xFFFF;
        if (op == 3) state.r[rd] = value & 255;
        return true;
    }
    if ((instruction & 0xFE00) == 0xB400 || (instruction & 0xFE00) == 0xBC00)
    {
        const bool load = instruction & 0x800;
        const Types::U32 registers = (instruction & 255) | ((instruction & 0x100) ? 1U << (load ? 15 : 14) : 0);
        return Multiple(context, 13, registers, load, !load, load, true);
    }
    if ((instruction & 0xFF00) == 0xBA00)
    {
        const Types::U32 op = (instruction >> 6) & 3;
        const Types::U32 value = state.r[rn];
        const Types::U32 swapped = ((value & 0x00FF00FF) << 8) | ((value & 0xFF00FF00) >> 8);
        if (op == 0) state.r[rd] = std::rotr(swapped, 16);
        if (op == 1) state.r[rd] = swapped;
        if (op == 3) state.r[rd] = static_cast<Types::I32>(static_cast<Types::I16>(swapped));
        return op != 2;
    }
    if ((instruction & 0xFF00) == 0xBF00)
    {
        const Types::U32 it = instruction & 255;
        if (!(it & 15)) return true;
        if ((it >> 4) >= 14 || (state.cpsr & 0x0600FC00)) return false;
        state.cpsr = (state.cpsr & ~0x0600FC00U) | ((it & 3) << 25) | ((it & 0xFC) << 8);
        return true;
    }
    if ((instruction & 0xF000) == 0xC000)
        return Multiple(context, (instruction >> 8) & 7, instruction & 255, instruction & 0x800, false, true, true);
    if ((instruction & 0xF000) == 0xD000)
    {
        const Types::U32 condition = (instruction >> 8) & 15;
        if (condition == 15)
        {
            state.immediate = instruction & 255;
            context.result = Arm32::Result::SupervisorCall;
            return true;
        }
        if (condition == 14) return false;
        if (Condition(state.cpsr, condition)) context.nextPc = context.pc + 4 + static_cast<Types::I8>(instruction) * 2;
        return true;
    }
    if ((instruction & 0xF800) == 0xE000)
    {
        context.nextPc = context.pc + 4 + (static_cast<Types::I32>(Types::U32(instruction) << 21) >> 20);
        return true;
    }
    return false;
}
