#include "Arm32Internal.hpp"

#include <atomic>
#include <bit>

bool Arm32Internal::ExecuteArm(Arm32Internal::Context& context, Types::U32 instruction)
{
    auto& state = context.state;
    const Types::U32 condition = instruction >> 28;
    if (condition != 15 && !Condition(state.cpsr, condition)) return true;
    const Types::U32 rd = (instruction >> 12) & 15;
    const Types::U32 rn = (instruction >> 16) & 15;
    const Types::U32 rm = instruction & 15;
    if ((instruction & 0xFE000000) == 0xFA000000)
    {
        const Types::I32 offset = static_cast<Types::I32>(instruction << 8) >> 6;
        state.r[14] = context.pc + 4;
        WriteRegister(context, 15, context.pc + 8 + offset + ((instruction >> 23) & 2) + 1, true);
        return true;
    }
    if (condition == 15)
    {
        if ((instruction & 0xFFFFFFF0) == 0xF57FF040 || (instruction & 0xFFFFFFF0) == 0xF57FF050 ||
            (instruction & 0xFFFFFFF0) == 0xF57FF060)
        {
            std::atomic_thread_fence(std::memory_order_seq_cst);
            return true;
        }
        if (instruction == 0xF57FF01F)
        {
            state.exclusiveBytes = 0;
            return true;
        }
        if ((instruction & 0xFD70F000) == 0xF550F000) return true;
        return ExecuteFloating(context, instruction);
    }
    if ((instruction & 0x0F900DF0) == 0x01000040)
    {
        const Types::U32 size = (instruction >> 21) & 3;
        if (size == 3 || rd == 15 || rn == 15 || rm == 15) return false;
        state.r[rd] = Crc(state.r[rn], state.r[rm], 1U << size, instruction & 512);
        return true;
    }
    if ((instruction & 0x0FFF0FFF) == 0x010F0000)
    {
        if (rd == 15) return false;
        state.r[rd] = state.cpsr & 0xF80F0000;
        return true;
    }
    if ((instruction & 0x0FF0FFF0) == 0x0120F000)
    {
        if (rm == 15) return false;
        const Types::U32 mask = (instruction & 0x80000 ? 0xF8000000 : 0) | (instruction & 0x40000 ? 0xF0000 : 0);
        state.cpsr = (state.cpsr & ~mask) | (state.r[rm] & mask);
        return true;
    }
    if ((instruction & 0x0FFFFFF0) == 0x012FFF10 || (instruction & 0x0FFFFFF0) == 0x012FFF30)
    {
        const Types::U32 target = ReadRegister(context, rm);
        if (instruction & 0x20) state.r[14] = context.pc + 4;
        WriteRegister(context, 15, target, true);
        return true;
    }
    if ((instruction & 0x0F000000) == 0x0F000000)
    {
        state.immediate = instruction & 0xFFFFFF;
        context.result = Arm32::Result::SupervisorCall;
        return true;
    }
    if ((instruction & 0x0E000000) == 0x0A000000)
    {
        if (instruction & (1U << 24)) state.r[14] = context.pc + 4;
        context.nextPc = context.pc + 8 + (static_cast<Types::I32>(instruction << 8) >> 6);
        return true;
    }
    if ((instruction & 0x0FF00000) == 0x03000000 || (instruction & 0x0FF00000) == 0x03400000)
    {
        const Types::U32 value = ((instruction >> 4) & 0xF000) | (instruction & 0xFFF);
        state.r[rd] = (instruction & (1U << 22)) ? (state.r[rd] & 0xFFFF) | (value << 16) : value;
        return rd != 15;
    }
    if ((instruction & 0x0FD0F0F0) == 0x0710F010)
    {
        const Types::U32 divisor = (instruction >> 8) & 15;
        if (rn == 15 || rm == 15 || divisor == 15) return false;
        const Types::U32 left = state.r[rm];
        const Types::U32 right = state.r[divisor];
        if (!right) state.r[rn] = 0;
        else if (instruction & 0x200000) state.r[rn] = left / right;
        else state.r[rn] = static_cast<Types::U32>(Types::I64(static_cast<Types::I32>(left)) / static_cast<Types::I32>(right));
        return true;
    }
    if ((instruction & 0x0FE00070) == 0x07C00010)
    {
        const Types::U32 lsb = (instruction >> 7) & 31;
        const Types::U32 msb = (instruction >> 16) & 31;
        if (msb < lsb || rd == 15) return false;
        const Types::U32 width = msb - lsb + 1;
        const Types::U32 mask = width == 32 ? ~0U : ((1U << width) - 1) << lsb;
        state.r[rd] = (state.r[rd] & ~mask) | ((rm == 15 ? 0 : state.r[rm] << lsb) & mask);
        return true;
    }
    if ((instruction & 0x0FA00070) == 0x07A00050)
    {
        const Types::U32 lsb = (instruction >> 7) & 31;
        const Types::U32 width = ((instruction >> 16) & 31) + 1;
        if (lsb + width > 32 || rd == 15 || rm == 15) return false;
        const Types::U32 value = state.r[rm] >> lsb;
        if (instruction & 0x400000) state.r[rd] = value & (width == 32 ? ~0U : (1U << width) - 1);
        else state.r[rd] = static_cast<Types::I32>(value << (32 - width)) >> (32 - width);
        return true;
    }
    if ((instruction & 0x0FFFFFFF) == 0x0320F000) return true;
    if ((instruction & 0x0FFF0FFF) == 0x0E1D0F70)
    {
        state.r[rd] = state.tls;
        return rd != 15;
    }
    if ((instruction & 0x0FFF0FF0) == 0x016F0F10)
    {
        state.r[rd] = std::countl_zero(state.r[rm]);
        return rd != 15 && rm != 15;
    }
    if ((instruction & 0x0F8003F0) == 0x06800070)
    {
        const Types::U32 kind = (instruction >> 20) & 3;
        if (kind == 1 || rd == 15 || rm == 15) return false;
        const bool unsignedValue = instruction & 0x400000;
        const Types::U32 value = std::rotr(state.r[rm], static_cast<int>(((instruction >> 10) & 3) * 8));
        const Types::U32 base = rn == 15 ? 0 : state.r[rn];
        if (kind == 0)
        {
            const Types::U32 low = unsignedValue ? value & 255 : static_cast<Types::I32>(static_cast<Types::I8>(value));
            const Types::U32 high = unsignedValue ? (value >> 16) & 255 : static_cast<Types::I32>(static_cast<Types::I8>(value >> 16));
            state.r[rd] = ((base + low) & 0xFFFF) | ((((base >> 16) + high) & 0xFFFF) << 16);
        }
        else
        {
            const Types::U32 extended = kind == 2 ? (unsignedValue ? value & 255 : static_cast<Types::I32>(static_cast<Types::I8>(value))) :
                                       unsignedValue ? value & 65535 : static_cast<Types::I32>(static_cast<Types::I16>(value));
            state.r[rd] = base + extended;
        }
        return true;
    }
    if ((instruction & 0x0FF00030) == 0x06800010)
    {
        if (rd == 15 || rn == 15 || rm == 15) return false;
        state.r[rd] = Arm32Internal::PackHalfwords(state, state.r[rn], state.r[rm], (instruction >> 7) & 31, instruction & 0x40);
        return true;
    }
    if ((instruction & 0x0FBF0F70) == 0x06BF0F30)
    {
        Types::U32 value = state.r[rm];
        const bool reverseBits = (instruction & (1U << 22)) && !(instruction & 128);
        if (reverseBits)
        {
            value = ((value >> 1) & 0x55555555) | ((value & 0x55555555) << 1);
            value = ((value >> 2) & 0x33333333) | ((value & 0x33333333) << 2);
            value = ((value >> 4) & 0x0F0F0F0F) | ((value & 0x0F0F0F0F) << 4);
        }
        value = ((value & 0x00FF00FF) << 8) | ((value & 0xFF00FF00) >> 8);
        if (!(instruction & 128)) value = std::rotr(value, 16);
        else if (instruction & (1U << 22)) value = static_cast<Types::I32>(static_cast<Types::I16>(value));
        state.r[rd] = value;
        return true;
    }
    if ((instruction & 0x0F900FFF) == 0x01900F9F || (instruction & 0x0F900DFF) == 0x01900C9F)
    {
        const Types::U32 kind = (instruction >> 21) & 3;
        const Types::U32 bytes = kind == 0 ? 4 : kind == 1 ? 8 : kind == 2 ? 1 : 2;
        const bool exclusive = ((instruction >> 8) & 15) != 12;
        if (rn == 15 || rd == 15 || (bytes == 8 && (!exclusive || (rd & 1) || rd >= 14))) return false;
        Types::U64 value = 0;
        const Types::U32 address = state.r[rn];
        if (!Load(context, address, bytes, value)) return true;
        if (((instruction >> 8) & 15) != 15) std::atomic_thread_fence(std::memory_order_acquire);
        if (exclusive)
        {
            state.exclusiveAddress = address;
            state.exclusiveValue = value;
            state.exclusiveBytes = bytes;
        }
        state.r[rd] = static_cast<Types::U32>(value);
        if (bytes == 8) state.r[rd + 1] = static_cast<Types::U32>(value >> 32);
        return true;
    }
    if ((instruction & 0x0F900FF0) == 0x01800F90 || (instruction & 0x0F900DF0) == 0x01800C90)
    {
        const Types::U32 kind = (instruction >> 21) & 3;
        const Types::U32 bytes = kind == 0 ? 4 : kind == 1 ? 8 : kind == 2 ? 1 : 2;
        if (((instruction >> 8) & 15) == 12)
        {
            if (rn == 15 || rm == 15 || rd != 15 || bytes == 8) return false;
            std::atomic_thread_fence(std::memory_order_release);
            Store(context, state.r[rn], bytes, state.r[rm]);
            return true;
        }
        if (rn == 15 || rd == 15 || rm == 15 || rd == rn || rd == rm ||
            (bytes == 8 && ((rm & 1) || rm >= 14 || rd == rm + 1))) return false;
        bool success = false;
        const Types::U64 replacement = state.r[rm] | (bytes == 8 ? Types::U64(state.r[rm + 1]) << 32 : 0);
        if (!StoreExclusive(context, state.r[rn], bytes, replacement, success)) return true;
        state.r[rd] = success ? 0 : 1;
        return true;
    }
    if ((instruction & 0x0FF000F0) == 0x00600090)
    {
        const Types::U32 rs = (instruction >> 8) & 15;
        if (rn == 15 || rd == 15 || rs == 15 || rm == 15) return false;
        state.r[rn] = state.r[rd] - state.r[rm] * state.r[rs];
        return true;
    }
    if ((instruction & 0x0FF000F0) == 0x00400090)
    {
        const Types::U32 rs = (instruction >> 8) & 15;
        if (rn == 15 || rd == 15 || rs == 15 || rm == 15 || rn == rd) return false;
        const Types::U64 value = Types::U64(state.r[rm]) * state.r[rs] + state.r[rd] + state.r[rn];
        state.r[rd] = static_cast<Types::U32>(value);
        state.r[rn] = static_cast<Types::U32>(value >> 32);
        return true;
    }
    if ((instruction & 0x0FC000F0) == 0x00000090)
    {
        const Types::U32 target = rn;
        const Types::U32 rs = (instruction >> 8) & 15;
        Types::U32 value = state.r[rm] * state.r[rs];
        if (instruction & (1U << 21)) value += state.r[rd];
        state.r[target] = value;
        if (instruction & (1U << 20)) SetNz(state, value);
        return true;
    }
    if ((instruction & 0x0F8000F0) == 0x00800090)
    {
        const Types::U32 rs = (instruction >> 8) & 15;
        Types::U64 value = (instruction & (1U << 22)) ?
            Types::U64(Types::I64(static_cast<Types::I32>(state.r[rm])) * static_cast<Types::I32>(state.r[rs])) :
            Types::U64(state.r[rm]) * state.r[rs];
        if (instruction & (1U << 21)) value += (Types::U64(state.r[rn]) << 32) | state.r[rd];
        state.r[rd] = static_cast<Types::U32>(value);
        state.r[rn] = static_cast<Types::U32>(value >> 32);
        if (instruction & (1U << 20))
            state.cpsr = (state.cpsr & ~(FLAG_N | FLAG_Z)) | ((value >> 32) & FLAG_N) | (value ? 0 : FLAG_Z);
        return true;
    }
    if ((instruction & 0x0E000090) == 0x00000090 && (instruction & 0x60))
    {
        const bool pre = instruction & (1U << 24);
        const bool up = instruction & (1U << 23);
        const bool load = instruction & (1U << 20);
        const Types::U32 kind = (instruction >> 5) & 3;
        const Types::U32 offset = instruction & (1U << 22) ? ((instruction >> 4) & 0xF0) | rm : ReadRegister(context, rm);
        const Types::U32 base = ReadRegister(context, rn);
        const Types::U32 adjusted = up ? base + offset : base - offset;
        const Types::U32 address = pre ? adjusted : base;
        if (!load && kind != 1)
        {
            if (rd >= 14 || (rd & 1)) return false;
            if (!Transfer(context, address, rd, 4, kind == 2) || !Transfer(context, address + 4, rd + 1, 4, kind == 2)) return true;
        }
        else if (!Transfer(context, address, rd, kind == 2 ? 1 : 2, load, kind != 1)) return true;
        if (!pre || (instruction & (1U << 21))) state.r[rn] = adjusted;
        return true;
    }
    if ((instruction & 0x0E000000) == 0x08000000)
    {
        if (instruction & (1U << 22)) return false;
        return Multiple(context, rn, instruction & 0xFFFF, instruction & (1U << 20), instruction & (1U << 24),
                        instruction & (1U << 23), instruction & (1U << 21));
    }
    if ((instruction & 0x0C000000) == 0x04000000)
    {
        const bool pre = instruction & (1U << 24);
        const bool up = instruction & (1U << 23);
        Types::U32 offset = instruction & 0xFFF;
        if (instruction & (1U << 25))
        {
            if (instruction & 0x10) return false;
            offset = Shift(state, ReadRegister(context, rm), (instruction >> 5) & 3, (instruction >> 7) & 31, true, false);
        }
        const Types::U32 base = ReadRegister(context, rn);
        const Types::U32 adjusted = up ? base + offset : base - offset;
        if (!Transfer(context, pre ? adjusted : base, rd, instruction & (1U << 22) ? 1 : 4, instruction & (1U << 20))) return true;
        if (!pre || (instruction & (1U << 21))) state.r[rn] = adjusted;
        return true;
    }
    if ((instruction & 0x0C000000) == 0)
    {
        const Types::U32 op = (instruction >> 21) & 15;
        const bool flags = instruction & (1U << 20);
        if (op >= 8 && op <= 11 && !flags) return false;
        const bool logical = op == 0 || op == 1 || op == 8 || op == 9 || op >= 12;
        Types::U32 right = 0;
        if (instruction & (1U << 25))
        {
            const Types::U32 rotation = ((instruction >> 8) & 15) * 2;
            right = std::rotr(instruction & 255, static_cast<int>(rotation));
            if (flags && logical && rotation) state.cpsr = (state.cpsr & ~FLAG_C) | ((right >> 31) ? FLAG_C : 0);
        }
        else
        {
            const bool byRegister = instruction & 0x10;
            const Types::U32 amount = byRegister ? state.r[(instruction >> 8) & 15] & 255 : (instruction >> 7) & 31;
            right = Shift(state, ReadRegister(context, rm), (instruction >> 5) & 3, amount, !byRegister, flags && logical);
        }
        if (rd == 15 && flags && (op < 8 || op > 11)) return false;
        return Data(context, op, rd, ReadRegister(context, rn), right, flags);
    }
    if (ExecuteCounter(context, instruction)) return true;
    return ExecuteFloating(context, instruction);
}
