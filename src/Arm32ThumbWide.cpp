#include "Arm32Internal.hpp"

#include <atomic>
#include <bit>

static Types::U32 ExpandImmediate(Arm32::State& state, Types::U32 value, bool flags)
{
    if ((value >> 10) == 0)
    {
        const Types::U32 byte = value & 255;
        switch ((value >> 8) & 3)
        {
            case 0: return byte;
            case 1: return byte | (byte << 16);
            case 2: return (byte << 8) | (byte << 24);
            case 3: return byte * 0x01010101U;
        }
    }
    const Types::U32 result = std::rotr(0x80U | (value & 127), static_cast<int>((value >> 7) & 31));
    if (flags) state.cpsr = (state.cpsr & ~Arm32Internal::FLAG_C) | ((result >> 31) ? Arm32Internal::FLAG_C : 0);
    return result;
}

static bool WideData(Arm32Internal::Context& context, Types::U32 op, Types::U32 rd, Types::U32 rn,
                     Types::U32 right, bool flags)
{
    using Arm32Internal::Data;
    const Types::U32 left = rn == 15 ? 0 : context.state.r[rn];
    Types::U32 mapped = 0;
    switch (op)
    {
        case 0: mapped = rd == 15 ? 8 : 0; break;
        case 1: mapped = 14; break;
        case 2: mapped = rn == 15 ? 13 : 12; break;
        case 3:
            if (rn == 15) mapped = 15;
            else
            {
                Arm32Internal::WriteRegister(context, rd, left | ~right);
                if (flags) Arm32Internal::SetNz(context.state, left | ~right);
                return true;
            }
            break;
        case 4: mapped = rd == 15 ? 9 : 1; break;
        case 8: mapped = rd == 15 ? 11 : 4; break;
        case 10: mapped = 5; break;
        case 11: mapped = 6; break;
        case 13: mapped = rd == 15 ? 10 : 2; break;
        case 14: mapped = 3; break;
        default: return false;
    }
    return Data(context, mapped, rd, left, right, flags);
}

bool Arm32Internal::ExecuteThumbWide(Arm32Internal::Context& context, Types::U32 instruction)
{
    if ((instruction & 0xFF100000) == 0xF9000000) return ExecuteNeon(context, instruction);
    auto& state = context.state;
    const Types::U32 first = instruction >> 16;
    const Types::U32 second = instruction & 0xFFFF;
    const Types::U32 rn = first & 15;
    const Types::U32 rd = (second >> 8) & 15;
    const Types::U32 rt = second >> 12;
    const Types::U32 rm = second & 15;
    if ((instruction & 0xFFFFF0FF) == 0xF3EF8000)
    {
        if (rd == 15) return false;
        state.r[rd] = state.cpsr & 0xF80F0000;
        return true;
    }
    if ((first & 0xFFF0) == 0xF380 && (second & 0xF3FF) == 0x8000)
    {
        if (rn == 15) return false;
        const Types::U32 mask = (second & 0x800 ? 0xF8000000 : 0) | (second & 0x400 ? 0xF0000 : 0);
        state.cpsr = (state.cpsr & ~mask) | (state.r[rn] & mask);
        return true;
    }
    if ((first & 0xF800) == 0xF000 && (second & 0x8000))
    {
        const Types::U32 form = second & 0xD000;
        const Types::U32 sign = (first >> 10) & 1;
        const Types::U32 j1 = (second >> 13) & 1;
        const Types::U32 j2 = (second >> 11) & 1;
        if (form == 0x8000 && ((first >> 6) & 15) < 14)
        {
            const Types::U32 bits = (sign << 20) | (j2 << 19) | (j1 << 18) | ((first & 63) << 12) | ((second & 0x7FF) << 1);
            if (Condition(state.cpsr, (first >> 6) & 15)) context.nextPc = context.pc + 4 + (static_cast<Types::I32>(bits << 11) >> 11);
            return true;
        }
        if (form == 0x9000 || form == 0xD000 || form == 0xC000)
        {
            const Types::U32 bits = (sign << 24) | ((!(j1 ^ sign)) << 23) | ((!(j2 ^ sign)) << 22) |
                                   ((first & 0x3FF) << 12) | ((second & 0x7FF) << 1);
            const Types::I32 offset = static_cast<Types::I32>(bits << 7) >> 7;
            if (form != 0x9000) state.r[14] = (context.pc + 4) | 1;
            const Types::U32 base = form == 0xC000 ? (context.pc + 4) & ~3U : context.pc + 4;
            WriteRegister(context, 15, (base + offset) | (form == 0xC000 ? 0 : 1), true);
            return true;
        }
        if (first == 0xF3BF && (second & 0xFF00) == 0x8F00)
        {
            if ((second & 0xF0) == 0x20) state.exclusiveBytes = 0;
            else std::atomic_thread_fence(std::memory_order_seq_cst);
            return (second & 0xF0) == 0x20 || (second & 0xF0) == 0x40 || (second & 0xF0) == 0x50 || (second & 0xF0) == 0x60;
        }
        if (first == 0xF3AF && second == 0x8000) return true;
        return false;
    }
    if ((first & 0xFA00) == 0xF000 && !(second & 0x8000))
    {
        const Types::U32 op = (first >> 5) & 15;
        const bool flags = first & 0x10;
        const Types::U32 immediate = ((first & 0x400) << 1) | ((second >> 4) & 0x700) | (second & 255);
        const Types::U32 right = ExpandImmediate(state, immediate, flags && op < 8);
        return WideData(context, op, rd, rn, right, flags);
    }
    if ((first & 0xFBF0) == 0xF240 || (first & 0xFBF0) == 0xF2C0)
    {
        const Types::U32 immediate = (rn << 12) | ((first & 0x400) << 1) | ((second >> 4) & 0x700) | (second & 255);
        state.r[rd] = (first & 0x80) ? (state.r[rd] & 0xFFFF) | (immediate << 16) : immediate;
        return rd != 15;
    }
    if ((first & 0xFBF0) == 0xF200 || (first & 0xFBF0) == 0xF2A0)
    {
        const Types::U32 immediate = ((first & 0x400) << 1) | ((second >> 4) & 0x700) | (second & 255);
        const Types::U32 base = rn == 15 ? (context.pc + 4) & ~3U : state.r[rn];
        state.r[rd] = first & 0x80 ? base - immediate : base + immediate;
        return rd != 15;
    }
    if ((first & 0xFFF0) == 0xF340 || (first & 0xFFF0) == 0xF3C0)
    {
        const Types::U32 lsb = ((second >> 10) & 0x1C) | ((second >> 6) & 3);
        const Types::U32 width = (second & 31) + 1;
        if (lsb + width > 32 || rd == 15 || rn == 15) return false;
        const Types::U32 value = state.r[rn] >> lsb;
        if (first & 0x80) state.r[rd] = value & (width == 32 ? ~0U : (1U << width) - 1);
        else state.r[rd] = static_cast<Types::I32>(value << (32 - width)) >> (32 - width);
        return true;
    }
    if ((first & 0xFFF0) == 0xF360)
    {
        const Types::U32 lsb = ((second >> 10) & 0x1C) | ((second >> 6) & 3);
        const Types::U32 msb = second & 31;
        if (msb < lsb || rd == 15) return false;
        const Types::U32 width = msb - lsb + 1;
        const Types::U32 mask = width == 32 ? ~0U : ((1U << width) - 1) << lsb;
        state.r[rd] = (state.r[rd] & ~mask) | ((rn == 15 ? 0 : state.r[rn] << lsb) & mask);
        return true;
    }
    if ((first & 0xFFF0) == 0xEAC0 && !(second & 0x8010))
    {
        if (rd == 15 || rn == 15 || rm == 15) return false;
        const Types::U32 amount = ((second >> 10) & 0x1C) | ((second >> 6) & 3);
        state.r[rd] = Arm32Internal::PackHalfwords(state, state.r[rn], state.r[rm], amount, second & 0x20);
        return true;
    }
    if ((first & 0xFE00) == 0xEA00)
    {
        const Types::U32 op = (first >> 5) & 15;
        const bool flags = first & 0x10;
        const Types::U32 amount = ((second >> 10) & 0x1C) | ((second >> 6) & 3);
        const Types::U32 right = Shift(state, state.r[rm], (second >> 4) & 3, amount, true, flags && op < 8);
        return WideData(context, op, rd, rn, right, flags);
    }
    if ((first & 0xFE40) == 0xE800)
        return Multiple(context, rn, second, first & 0x10, first & 0x100, !(first & 0x100), first & 0x20);
    if ((first & 0xFFF0) == 0xE850)
    {
        const Types::U32 address = state.r[rn] + (second & 255) * 4;
        Types::U64 value = 0;
        if (!Load(context, address, 4, value)) return true;
        state.r[rt] = static_cast<Types::U32>(value);
        state.exclusiveAddress = address;
        state.exclusiveValue = value;
        state.exclusiveBytes = 4;
        return true;
    }
    if ((first & 0xFFF0) == 0xE840)
    {
        const Types::U32 address = state.r[rn] + (second & 255) * 4;
        bool success = false;
        if (!StoreExclusive(context, address, 4, state.r[rt], success)) return true;
        state.r[rd] = success ? 0 : 1;
        return true;
    }
    if ((first & 0xFFF0) == 0xE8D0 && (second & 0xFFE0) == 0xF000)
    {
        Types::U64 offset = 0;
        const Types::U32 bytes = second & 0x10 ? 2 : 1;
        if (!Load(context, ReadRegister(context, rn) + state.r[rm] * bytes, bytes, offset)) return true;
        context.nextPc = context.pc + 4 + static_cast<Types::U32>(offset) * 2;
        return true;
    }
    if ((first & 0xFFE0) == 0xE8C0 && (second & 0x70) == 0x70)
    {
        const bool load = first & 0x10;
        if (rn == 15 || rt == 15 || rd == 15 || (load && rm != 15) || (!load && rm == 15)) return false;
        const Types::U32 address = state.r[rn];
        Types::U64 value = 0;
        if (load)
        {
            if (!Load(context, address, 8, value)) return true;
            if (second & 0x80) std::atomic_thread_fence(std::memory_order_acquire);
            state.r[rt] = static_cast<Types::U32>(value);
            state.r[rd] = static_cast<Types::U32>(value >> 32);
            state.exclusiveAddress = address;
            state.exclusiveValue = value;
            state.exclusiveBytes = 8;
        }
        else
        {
            bool success = false;
            const Types::U64 replacement = state.r[rt] | (Types::U64(state.r[rd]) << 32);
            if (!StoreExclusive(context, address, 8, replacement, success)) return true;
            state.r[rm] = success ? 0 : 1;
        }
        return true;
    }
    if ((first & 0xFFE0) == 0xE8C0 && (second & 0xF00) == 0xF00)
    {
        const Types::U32 kind = (second >> 4) & 15;
        const bool load = first & 0x10;
        const bool exclusive = kind >= 12 || kind == 4 || kind == 5;
        if (kind != 4 && kind != 5 && kind != 8 && kind != 9 && kind != 10 && kind != 12 && kind != 13 && kind != 14)
            return false;
        if (rn == 15 || rt == 15 || (load && rm != 15)) return false;
        const Types::U32 bytes = 1U << (kind & 3);
        const Types::U32 address = state.r[rn];
        Types::U64 value = 0;
        if (load)
        {
            if (!Load(context, address, bytes, value)) return true;
            if (kind >= 8) std::atomic_thread_fence(std::memory_order_acquire);
            state.r[rt] = static_cast<Types::U32>(value);
            if (exclusive)
            {
                state.exclusiveAddress = address;
                state.exclusiveValue = value;
                state.exclusiveBytes = bytes;
            }
        }
        else if (!exclusive)
        {
            if (rm != 15) return false;
            std::atomic_thread_fence(std::memory_order_release);
            Store(context, address, bytes, state.r[rt]);
        }
        else
        {
            if (rm == 15) return false;
            bool success = false;
            if (!StoreExclusive(context, address, bytes, state.r[rt], success)) return true;
            state.r[rm] = success ? 0 : 1;
        }
        return true;
    }
    if ((first & 0xFE40) == 0xE840)
    {
        if (!(first & 0x120)) return false;
        const bool before = first & 0x100;
        const bool up = first & 0x80;
        const bool writeback = first & 0x20;
        const bool load = first & 0x10;
        const Types::U32 base = rn == 15 ? (context.pc + 4) & ~3U : state.r[rn];
        const Types::U32 offset = (second & 255) * 4;
        const Types::U32 adjusted = up ? base + offset : base - offset;
        const Types::U32 address = before ? adjusted : base;
        if (!Transfer(context, address, rt, 4, load) || !Transfer(context, address + 4, rd, 4, load)) return true;
        if (writeback) state.r[rn] = adjusted;
        return true;
    }
    if ((first & 0xFE00) == 0xF800)
    {
        const Types::U32 kind = (first >> 5) & 3;
        if (kind > 2) return false;
        const bool load = first & 0x10;
        const bool sign = first & 0x100;
        const Types::U32 bytes = 1U << kind;
        const Types::U32 base = rn == 15 ? (context.pc + 4) & ~3U : state.r[rn];
        Types::U32 address = base;
        Types::U32 adjusted = base;
        bool writeback = false;
        if ((first & 0x80) || rn == 15)
        {
            address = (first & 0x80) ? base + (second & 0xFFF) : base - (second & 0xFFF);
        }
        else if (second & 0x800)
        {
            adjusted = second & 0x200 ? base + (second & 255) : base - (second & 255);
            address = second & 0x400 ? adjusted : base;
            writeback = second & 0x100;
        }
        else address += state.r[rm] << ((second >> 4) & 3);
        if (rt == 15 && bytes != 4) return load;
        if (!Transfer(context, address, rt, bytes, load, sign)) return true;
        if (writeback) state.r[rn] = adjusted;
        return true;
    }
    if ((first & 0xFFE0) == 0xFAC0 && (second & 0xF0C0) == 0xF080)
    {
        const Types::U32 size = (second >> 4) & 3;
        if (size == 3 || rd == 15 || rn == 15 || rm == 15) return false;
        state.r[rd] = Crc(state.r[rn], state.r[rm], 1U << size, first & 16);
        return true;
    }
    if ((first & 0xFFA0) == 0xFA80 && (second & 0xF080) == 0xF000)
    {
        const Types::U32 kind = (second >> 4) & 3;
        if (kind == 3 || rn == 15 || rm == 15 || rd == 15) return false;
        const Types::U32 width = first & 0x10 ? 16 : 8;
        const Types::U32 mask = (1U << width) - 1;
        const bool subtract = first & 0x40;
        const bool unsignedLanes = second & 0x40;
        Types::U32 value = 0, ge = 0;
        for (Types::U32 shift = 0; shift < 32; shift += width)
        {
            Types::I32 left = (state.r[rn] >> shift) & mask;
            Types::I32 right = (state.r[rm] >> shift) & mask;
            if (!unsignedLanes)
            {
                left = static_cast<Types::I32>(Types::U32(left) << (32 - width)) >> (32 - width);
                right = static_cast<Types::I32>(Types::U32(right) << (32 - width)) >> (32 - width);
            }
            Types::I32 lane = subtract ? left - right : left + right;
            if (kind == 1)
            {
                const Types::I32 minimum = unsignedLanes ? 0 : -(1 << (width - 1));
                const Types::I32 maximum = unsignedLanes ? static_cast<Types::I32>(mask) : (1 << (width - 1)) - 1;
                lane = lane < minimum ? minimum : lane > maximum ? maximum : lane;
            }
            if (kind == 2) lane >>= 1;
            value |= (static_cast<Types::U32>(lane) & mask) << shift;
            const bool pass = unsignedLanes && !subtract ? lane > static_cast<Types::I32>(mask) : lane >= 0;
            if (pass) ge |= (width == 16 ? 3U : 1U) << (shift / 8);
        }
        state.r[rd] = value;
        if (kind == 0) state.cpsr = (state.cpsr & ~0xF0000U) | (ge << 16);
        return true;
    }
    if ((first & 0xFFF0) == 0xFAA0 && (second & 0xF0F0) == 0xF080)
    {
        Types::U32 value = 0;
        for (Types::U32 byte = 0; byte < 4; ++byte)
        {
            const Types::U32 source = state.cpsr & (1U << (16 + byte)) ? state.r[rn] : state.r[rm];
            value |= source & (255U << (byte * 8));
        }
        state.r[rd] = value;
        return true;
    }
    if ((first & 0xFF80) == 0xFA00 && (second & 0xF0F0) == 0xF000)
    {
        const bool flags = first & 0x10;
        state.r[rd] = Shift(state, state.r[rn], (first >> 5) & 3, state.r[rm] & 255, false, flags);
        if (flags) SetNz(state, state.r[rd]);
        return true;
    }
    if ((first & 0xFFF0) == 0xFAB0 && (second & 0xF0F0) == 0xF080)
    {
        state.r[rd] = std::countl_zero(state.r[rm]);
        return rn == rm;
    }
    if ((first & 0xFFF0) == 0xFA90 && (second & 0xF0C0) == 0xF080)
    {
        const Types::U32 op = (second >> 4) & 3;
        Types::U32 value = state.r[rm];
        if (op == 2)
        {
            value = ((value >> 1) & 0x55555555) | ((value & 0x55555555) << 1);
            value = ((value >> 2) & 0x33333333) | ((value & 0x33333333) << 2);
            value = ((value >> 4) & 0x0F0F0F0F) | ((value & 0x0F0F0F0F) << 4);
        }
        value = ((value & 0x00FF00FF) << 8) | ((value & 0xFF00FF00) >> 8);
        if (op == 0 || op == 2) value = std::rotr(value, 16);
        if (op == 3) value = static_cast<Types::I32>(static_cast<Types::I16>(value));
        state.r[rd] = value;
        return true;
    }
    if ((first & 0xFF80) == 0xFA00 && (second & 0xF0C0) == 0xF080)
    {
        const Types::U32 op = (first >> 4) & 7;
        const Types::U32 value = std::rotr(state.r[rm], static_cast<int>(((second >> 4) & 3) * 8));
        Types::U32 extended = 0;
        if (op == 0) extended = static_cast<Types::I32>(static_cast<Types::I16>(value));
        else if (op == 1) extended = value & 0xFFFF;
        else if (op == 4) extended = static_cast<Types::I32>(static_cast<Types::I8>(value));
        else if (op == 5) extended = value & 255;
        else return false;
        state.r[rd] = extended + (rn == 15 ? 0 : state.r[rn]);
        return true;
    }
    if ((first & 0xFFF0) == 0xFB10 || (first & 0xFFF0) == 0xFB30)
    {
        const bool word = first & 0x20;
        if (rd == 15 || rn == 15 || rm == 15 || (second & (word ? 0xE0 : 0xC0))) return false;
        const Types::I32 left = word ? static_cast<Types::I32>(state.r[rn]) :
                               static_cast<Types::I16>(state.r[rn] >> (second & 32 ? 16 : 0));
        const Types::I32 right = static_cast<Types::I16>(state.r[rm] >> (second & 16 ? 16 : 0));
        Types::I64 value = Types::I64(left) * right;
        if (word) value >>= 16;
        if (rt != 15)
        {
            value += static_cast<Types::I32>(state.r[rt]);
            if (value < -2147483648LL || value > 2147483647LL) state.cpsr |= 1U << 27;
        }
        state.r[rd] = static_cast<Types::U32>(value);
        return true;
    }
    if ((first & 0xFFF0) == 0xFB50 || (first & 0xFFF0) == 0xFB60)
    {
        const bool subtract = (first & 0xFFF0) == 0xFB60;
        if (rd == 15 || rn == 15 || rm == 15 || (subtract && rt == 15) || (second & 0xE0)) return false;
        const Types::U64 product = static_cast<Types::U64>(Types::I64(static_cast<Types::I32>(state.r[rn])) *
                                                         static_cast<Types::I32>(state.r[rm]));
        const Types::U64 accumulator = rt == 15 ? 0 : Types::U64(state.r[rt]) << 32;
        Types::U64 value = subtract ? accumulator - product : accumulator + product;
        if (second & 16) value += 0x80000000ULL;
        state.r[rd] = static_cast<Types::U32>(value >> 32);
        return true;
    }
    if ((first & 0xFFF0) == 0xFB00)
    {
        const Types::U32 product = state.r[rn] * state.r[rm];
        const Types::U32 accumulator = rt == 15 ? 0 : state.r[rt];
        state.r[rd] = second & 0x10 ? accumulator - product : accumulator + product;
        return true;
    }
    if (((first & 0xFFF0) == 0xFB90 || (first & 0xFFF0) == 0xFBB0) && (second & 0xF0F0) == 0xF0F0)
    {
        const Types::U32 left = state.r[rn];
        const Types::U32 right = state.r[rm];
        if (!right) state.r[rd] = 0;
        else if (first & 0x20) state.r[rd] = left / right;
        else state.r[rd] = static_cast<Types::U32>(Types::I64(static_cast<Types::I32>(left)) / static_cast<Types::I32>(right));
        return true;
    }
    if ((first & 0xFFF0) == 0xFBE0 && (second & 0xF0) == 0x60)
    {
        if (rd == 15 || rt == 15 || rn == 15 || rm == 15 || rd == rt) return false;
        const Types::U64 value = Types::U64(state.r[rn]) * state.r[rm] + state.r[rt] + state.r[rd];
        state.r[rt] = static_cast<Types::U32>(value);
        state.r[rd] = static_cast<Types::U32>(value >> 32);
        return true;
    }
    if ((first & 0xFF80) == 0xFB80)
    {
        const Types::U32 op = (first >> 4) & 7;
        if ((second & 0xF0) || (op != 0 && op != 2 && op != 4 && op != 6)) return false;
        Types::U64 product = (op & 2) ? Types::U64(state.r[rn]) * state.r[rm] :
            Types::U64(Types::I64(static_cast<Types::I32>(state.r[rn])) * static_cast<Types::I32>(state.r[rm]));
        if (op & 4) product += (Types::U64(state.r[rd]) << 32) | state.r[rt];
        state.r[rt] = static_cast<Types::U32>(product);
        state.r[rd] = static_cast<Types::U32>(product >> 32);
        return true;
    }
    if ((instruction & 0xFFFF0FFF) == 0xEE1D0F70)
    {
        state.r[rt] = state.tls;
        return rt != 15;
    }
    if (ExecuteCounter(context, instruction)) return true;
    if ((first & 0xEC00) == 0xEC00) return ExecuteFloating(context, instruction);
    return false;
}
