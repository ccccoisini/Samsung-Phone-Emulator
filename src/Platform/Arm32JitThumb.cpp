#include "Arm32JitInternal.hpp"

using namespace Arm32JitInternal;

static constexpr Types::U32 CONDITION_ALWAYS = 14;
static constexpr Types::U32 CONDITION_SUPERVISOR = 15;

static constexpr Types::U32 OP_SUB = 2;
static constexpr Types::U32 OP_RSB = 3;
static constexpr Types::U32 OP_ADD = 4;
static constexpr Types::U32 OP_CMP = 10;
static constexpr Types::U32 OP_MOV = 13;

static Types::U32 Bits(Types::U32 value, Types::U32 low, Types::U32 count)
{
    return (value >> low) & ((1u << count) - 1u);
}

static bool Bit(Types::U32 value, Types::U32 index)
{
    return ((value >> index) & 1u) != 0;
}

static Types::U32 LiteralBase(const Translation& t)
{
    return (t.pc + 4) & ~3u;
}

static bool TranslateShiftImmediate(Translation& t, Types::U32 instruction, bool setFlags)
{
    const bool carryKnown = EmitImmediateShift(t, TEMP0, HostRegister(Bits(instruction, 3, 3)), Bits(instruction, 11, 2), Bits(instruction, 6, 5),
                                               setFlags ? TEMP1 : NO_REGISTER);

    return EmitDataProcessing(t, OP_MOV, setFlags, Bits(instruction, 0, 3), 0, TEMP0, TEMP1, carryKnown);
}

static bool TranslateAddSubtract(Translation& t, Types::U32 instruction, bool setFlags)
{
    const Types::U32 value = Bits(instruction, 6, 3);
    Types::U32 operand = HostRegister(value);

    if (Bit(instruction, 10))
    {
        A64Emitter::MovImm32(t.buffer, TEMP0, value);
        operand = TEMP0;
    }

    return EmitDataProcessing(t, Bit(instruction, 9) ? OP_SUB : OP_ADD, setFlags, Bits(instruction, 0, 3), Bits(instruction, 3, 3), operand, TEMP1,
                              false);
}

static bool TranslateImmediate(Translation& t, Types::U32 instruction, bool setFlags)
{
    static constexpr Types::U32 OPERATIONS[4] = { OP_MOV, OP_CMP, OP_ADD, OP_SUB };

    const Types::U32 operation = Bits(instruction, 11, 2);
    const Types::U32 rd = Bits(instruction, 8, 3);

    A64Emitter::MovImm32(t.buffer, TEMP0, Bits(instruction, 0, 8));

    return EmitDataProcessing(t, OPERATIONS[operation], setFlags || operation == 1, rd, rd, TEMP0, TEMP1, false);
}

static bool TranslateRegisterData(Translation& t, Types::U32 instruction, bool setFlags)
{
    const Types::U32 operation = Bits(instruction, 6, 4);
    const Types::U32 rd = Bits(instruction, 0, 3);
    const Types::U32 rm = Bits(instruction, 3, 3);

    if (operation == 2 || operation == 3 || operation == 4 || operation == 7)
    {
        const Types::U32 type = operation == 7 ? 3 : operation - 2;
        const bool carryKnown = EmitRegisterShift(t, TEMP0, HostRegister(rd), type, HostRegister(rm), setFlags ? TEMP1 : NO_REGISTER);

        return EmitDataProcessing(t, OP_MOV, setFlags, rd, 0, TEMP0, TEMP1, carryKnown);
    }

    if (operation == 13)
    {
        A64Emitter::Madd(t.buffer, false, HostRegister(rd), HostRegister(rd), HostRegister(rm), A64Emitter::ZR);

        if (setFlags) EmitLogicalFlags(t, HostRegister(rd), NO_REGISTER, false);

        return true;
    }

    if (operation == 9) return EmitDataProcessing(t, OP_RSB, setFlags, rd, rm, A64Emitter::ZR, TEMP1, false);

    const bool compare = operation == 8 || operation == 10 || operation == 11;

    return EmitDataProcessing(t, operation, setFlags || compare, rd, rd, HostRegister(rm), TEMP1, false);
}

static bool TranslateHighRegister(Translation& t, Types::U32 instruction)
{
    const Types::U32 operation = Bits(instruction, 8, 2);
    const Types::U32 target = Bits(instruction, 0, 3) | (Bit(instruction, 7) ? 8u : 0u);
    const Types::U32 source = Bits(instruction, 3, 4);

    if (operation == 3)
    {
        if (source == 15) return false;

        A64Emitter::MovReg(t.buffer, false, TEMP0, HostRegister(source));

        if (Bit(instruction, 7)) A64Emitter::MovImm32(t.buffer, HostRegister(14), (t.pc + 2) | 1u);

        EmitRegisterBranchExit(t, TEMP0, true);

        return true;
    }

    const Types::U32 value = ReadGuest(t, source, TEMP2);

    if (operation == 1)
    {
        const Types::U32 left = ReadGuest(t, target, TEMP3);

        A64Emitter::SubReg(t.buffer, false, true, A64Emitter::ZR, left, value, A64Emitter::Shift::Lsl, 0);

        return true;
    }

    if (operation == 0)
    {
        const Types::U32 left = ReadGuest(t, target, TEMP3);
        const Types::U32 destination = target == 15 ? TEMP0 : HostRegister(target);

        A64Emitter::AddReg(t.buffer, false, false, destination, left, value, A64Emitter::Shift::Lsl, 0);

        if (target == 15) EmitRegisterBranchExit(t, TEMP0, false);

        return true;
    }

    if (target == 15)
    {
        A64Emitter::MovReg(t.buffer, false, TEMP0, value);
        EmitRegisterBranchExit(t, TEMP0, false);

        return true;
    }

    A64Emitter::MovReg(t.buffer, false, HostRegister(target), value);

    return true;
}

static bool TranslateLoadLiteral(Translation& t, Types::U32 instruction)
{
    A64Emitter::MovImm32(t.buffer, TEMP0, LiteralBase(t) + Bits(instruction, 0, 8) * 4);

    return EmitTransfer(t, true, 4, false, Bits(instruction, 8, 3), NO_REGISTER, TEMP0, TEMP0);
}

static bool TranslateRegisterOffset(Translation& t, Types::U32 instruction)
{
    static constexpr Types::U32 SIZES[8] = { 4, 2, 1, 1, 4, 2, 1, 2 };

    const Types::U32 operation = Bits(instruction, 9, 3);

    A64Emitter::AddReg(t.buffer, false, false, TEMP0, HostRegister(Bits(instruction, 3, 3)), HostRegister(Bits(instruction, 6, 3)),
                       A64Emitter::Shift::Lsl, 0);

    return EmitTransfer(t, operation >= 3, SIZES[operation], operation == 3 || operation == 7, Bits(instruction, 0, 3), NO_REGISTER, TEMP0,
                        TEMP0);
}

static bool TranslateImmediateOffset(Translation& t, Types::U32 instruction)
{
    const Types::U32 bytes = (instruction & 0xF000u) == 0x8000u ? 2u : Bit(instruction, 12) ? 1u : 4u;

    A64Emitter::AddImm(t.buffer, false, false, TEMP0, HostRegister(Bits(instruction, 3, 3)), Bits(instruction, 6, 5) * bytes, false);

    return EmitTransfer(t, Bit(instruction, 11), bytes, false, Bits(instruction, 0, 3), NO_REGISTER, TEMP0, TEMP0);
}

static bool TranslateStackOffset(Translation& t, Types::U32 instruction)
{
    A64Emitter::AddImm(t.buffer, false, false, TEMP0, HostRegister(13), Bits(instruction, 0, 8) * 4, false);

    return EmitTransfer(t, Bit(instruction, 11), 4, false, Bits(instruction, 8, 3), NO_REGISTER, TEMP0, TEMP0);
}

static bool TranslateAddress(Translation& t, Types::U32 instruction)
{
    const Types::U32 rd = HostRegister(Bits(instruction, 8, 3));
    const Types::U32 offset = Bits(instruction, 0, 8) * 4;

    if (Bit(instruction, 11)) A64Emitter::AddImm(t.buffer, false, false, rd, HostRegister(13), offset, false);
    else A64Emitter::MovImm32(t.buffer, rd, LiteralBase(t) + offset);

    return true;
}

static bool TranslateAdjustStack(Translation& t, Types::U32 instruction)
{
    const Types::U32 offset = Bits(instruction, 0, 7) * 4;

    if (Bit(instruction, 7)) A64Emitter::SubImm(t.buffer, false, false, HostRegister(13), HostRegister(13), offset, false);
    else A64Emitter::AddImm(t.buffer, false, false, HostRegister(13), HostRegister(13), offset, false);

    return true;
}

static bool TranslateCompareBranch(Translation& t, Types::U32 instruction)
{
    if (t.itState != 0) return false;

    const Types::U32 target = t.pc + 4 + (Bits(instruction, 3, 5) << 1) + (Bit(instruction, 9) ? 0x40u : 0u);
    const Types::U32 rn = HostRegister(Bits(instruction, 0, 3));

    A64Emitter::Label skip;

    A64Emitter::InitLabel(skip);

    if (Bit(instruction, 11)) A64Emitter::Cbz(t.buffer, false, rn, skip);
    else A64Emitter::Cbnz(t.buffer, false, rn, skip);

    EmitBranchExit(t, target);
    A64Emitter::Bind(t.buffer, skip);

    return true;
}

static bool TranslateExtend(Translation& t, Types::U32 instruction)
{
    const Types::U32 rd = HostRegister(Bits(instruction, 0, 3));
    const Types::U32 rm = HostRegister(Bits(instruction, 3, 3));

    switch (Bits(instruction, 6, 2))
    {
        case 0:
            A64Emitter::Sbfm(t.buffer, false, rd, rm, 0, 15);
            return true;

        case 1:
            A64Emitter::Sbfm(t.buffer, false, rd, rm, 0, 7);
            return true;

        case 2:
            A64Emitter::Ubfm(t.buffer, false, rd, rm, 0, 15);
            return true;

        default:
            A64Emitter::Ubfm(t.buffer, false, rd, rm, 0, 7);
            return true;
    }
}

static bool TranslateReverse(Translation& t, Types::U32 instruction)
{
    const Types::U32 rd = HostRegister(Bits(instruction, 0, 3));
    const Types::U32 rm = HostRegister(Bits(instruction, 3, 3));

    switch (Bits(instruction, 6, 2))
    {
        case 0:
            A64Emitter::Rev(t.buffer, false, rd, rm);
            return true;

        case 1:
            A64Emitter::Rev16(t.buffer, false, rd, rm);
            return true;

        case 3:
            A64Emitter::Rev16(t.buffer, false, rd, rm);
            A64Emitter::Sbfm(t.buffer, false, rd, rd, 0, 15);
            return true;

        default:
            return false;
    }
}

static bool TranslateStackMultiple(Translation& t, Types::U32 instruction)
{
    const bool load = Bit(instruction, 11);
    const Types::U32 registers = Bits(instruction, 0, 8) | (Bit(instruction, 8) ? 1u << (load ? 15 : 14) : 0u);

    return EmitMultiple(t, 13, registers, load, !load, load, true);
}

static bool TranslateIfThen(Translation& t, Types::U32 instruction)
{
    if ((instruction & 0xFu) == 0) return true;

    const Types::U32 firstCondition = Bits(instruction, 4, 4);

    if (t.itState != 0 || firstCondition >= CONDITION_ALWAYS) return false;

    t.itState = instruction & 0xFFu;

    return true;
}

static bool TranslateConditionalBranch(Translation& t, Types::U32 instruction)
{
    const Types::U32 condition = Bits(instruction, 8, 4);

    if (condition == CONDITION_SUPERVISOR)
    {
        EmitSupervisorCall(t, Bits(instruction, 0, 8));
        return true;
    }

    if (condition == CONDITION_ALWAYS || t.itState != 0) return false;

    const Types::I32 offset = static_cast<Types::I32>(static_cast<Types::I8>(instruction & 0xFFu)) * 2;
    const Types::U32 target = t.pc + 4 + static_cast<Types::U32>(offset);

    A64Emitter::Label skip;

    A64Emitter::InitLabel(skip);
    A64Emitter::BCond(t.buffer, A64Emitter::Invert(static_cast<A64Emitter::Cond>(condition)), skip);
    EmitBranchExit(t, target);
    A64Emitter::Bind(t.buffer, skip);

    return true;
}

static bool TranslateBranch(Translation& t, Types::U32 instruction)
{
    const Types::I32 offset = static_cast<Types::I32>(instruction << 21) >> 20;

    EmitBranchExit(t, t.pc + 4 + static_cast<Types::U32>(offset));

    return true;
}

bool Arm32JitInternal::TranslateThumb(Translation& t)
{
    const Types::U32 instruction = t.instruction;
    const bool setFlags = t.itState == 0;

    if ((instruction & 0xF800u) < 0x1800u) return TranslateShiftImmediate(t, instruction, setFlags);
    if ((instruction & 0xF800u) == 0x1800u) return TranslateAddSubtract(t, instruction, setFlags);
    if ((instruction & 0xE000u) == 0x2000u) return TranslateImmediate(t, instruction, setFlags);
    if ((instruction & 0xFC00u) == 0x4000u) return TranslateRegisterData(t, instruction, setFlags);
    if ((instruction & 0xFC00u) == 0x4400u) return TranslateHighRegister(t, instruction);
    if ((instruction & 0xF800u) == 0x4800u) return TranslateLoadLiteral(t, instruction);
    if ((instruction & 0xF000u) == 0x5000u) return TranslateRegisterOffset(t, instruction);
    if ((instruction & 0xE000u) == 0x6000u || (instruction & 0xF000u) == 0x8000u) return TranslateImmediateOffset(t, instruction);
    if ((instruction & 0xF000u) == 0x9000u) return TranslateStackOffset(t, instruction);
    if ((instruction & 0xF000u) == 0xA000u) return TranslateAddress(t, instruction);
    if ((instruction & 0xFF00u) == 0xB000u) return TranslateAdjustStack(t, instruction);
    if ((instruction & 0xF500u) == 0xB100u) return TranslateCompareBranch(t, instruction);
    if ((instruction & 0xFF00u) == 0xB200u) return TranslateExtend(t, instruction);
    if ((instruction & 0xFE00u) == 0xB400u || (instruction & 0xFE00u) == 0xBC00u) return TranslateStackMultiple(t, instruction);
    if ((instruction & 0xFF00u) == 0xBA00u) return TranslateReverse(t, instruction);
    if ((instruction & 0xFF00u) == 0xBF00u) return TranslateIfThen(t, instruction);
    if ((instruction & 0xF000u) == 0xC000u)
    {
        return EmitMultiple(t, Bits(instruction, 8, 3), Bits(instruction, 0, 8), Bit(instruction, 11), false, true, true);
    }
    if ((instruction & 0xF000u) == 0xD000u) return TranslateConditionalBranch(t, instruction);
    if ((instruction & 0xF800u) == 0xE000u) return TranslateBranch(t, instruction);

    return false;
}

static Types::U32 ExpandImmediate(Types::U32 value)
{
    if ((value >> 10) == 0)
    {
        const Types::U32 byte = value & 255u;

        switch ((value >> 8) & 3u)
        {
            case 0: return byte;
            case 1: return byte | (byte << 16);
            case 2: return (byte << 8) | (byte << 24);
            default: return byte * 0x01010101u;
        }
    }

    const Types::U32 rotation = (value >> 7) & 31u;
    const Types::U32 unrotated = 0x80u | (value & 127u);

    return (unrotated >> rotation) | (unrotated << ((32 - rotation) & 31u));
}

static Types::U32 WideOperation(Types::U32 operation, Types::U32 rd, Types::U32 rn)
{
    switch (operation)
    {
        case 0: return rd == 15 ? 8 : 0;
        case 1: return 14;
        case 2: return rn == 15 ? 13 : 12;
        case 3: return rn == 15 ? 15 : 16;
        case 4: return rd == 15 ? 9 : 1;
        case 8: return rd == 15 ? 11 : 4;
        case 10: return 5;
        case 11: return 6;
        case 13: return rd == 15 ? 10 : 2;
        case 14: return 3;
        default: return NO_REGISTER;
    }
}

static bool EmitWideData(Translation& t, Types::U32 operation, bool setFlags, Types::U32 rd, Types::U32 rn, Types::U32 operand,
                         bool carryKnown)
{
    const Types::U32 mapped = WideOperation(operation, rd, rn);

    if (mapped == NO_REGISTER) return false;

    const bool compare = mapped >= 8 && mapped <= 11;
    const bool usesFirst = mapped != 13 && mapped != 15;

    if (usesFirst && rn == 15) return false;
    if (compare && !setFlags) return true;

    return EmitDataProcessing(t, mapped, setFlags, rd, rn, operand, TEMP1, carryKnown);
}

static bool TranslateWideBranch(Translation& t, Types::U32 first, Types::U32 second)
{
    const Types::U32 form = second & 0xD000u;
    const Types::U32 sign = Bits(first, 10, 1);
    const Types::U32 j1 = Bits(second, 13, 1);
    const Types::U32 j2 = Bits(second, 11, 1);

    if (form == 0x8000u && Bits(first, 6, 4) < CONDITION_ALWAYS)
    {
        if (t.itState != 0) return false;

        const Types::U32 bits = (sign << 20) | (j2 << 19) | (j1 << 18) | ((first & 63u) << 12) | ((second & 0x7FFu) << 1);
        const Types::U32 target = t.pc + 4 + static_cast<Types::U32>(static_cast<Types::I32>(bits << 11) >> 11);

        A64Emitter::Label skip;

        A64Emitter::InitLabel(skip);
        A64Emitter::BCond(t.buffer, A64Emitter::Invert(static_cast<A64Emitter::Cond>(Bits(first, 6, 4))), skip);
        EmitBranchExit(t, target);
        A64Emitter::Bind(t.buffer, skip);

        return true;
    }

    if (form == 0x9000u || form == 0xD000u || form == 0xC000u)
    {
        const Types::U32 bits = (sign << 24) | ((j1 ^ sign ^ 1u) << 23) | ((j2 ^ sign ^ 1u) << 22) | ((first & 0x3FFu) << 12) |
                                ((second & 0x7FFu) << 1);
        const Types::U32 offset = static_cast<Types::U32>(static_cast<Types::I32>(bits << 7) >> 7);

        if (form != 0x9000u) A64Emitter::MovImm32(t.buffer, HostRegister(14), (t.pc + 4) | 1u);

        if (form != 0xC000u)
        {
            EmitBranchExit(t, (t.pc + 4 + offset) & ~1u);
            return true;
        }

        EmitExit(t, Arm32::Result::Continue, (LiteralBase(t) + offset) & ~3u, t.index - t.retiredBase + 1, ModeBits(false, ItAfter(t)));
        t.branched = true;

        return true;
    }

    if (first == 0xF3BFu && (second & 0xFF00u) == 0x8F00u)
    {
        const Types::U32 kind = second & 0xF0u;

        if (kind != 0x40u && kind != 0x50u && kind != 0x60u) return false;

        A64Emitter::DmbInnerShareable(t.buffer);

        return true;
    }

    return first == 0xF3AFu && second == 0x8000u;
}

static bool TranslateWideImmediateData(Translation& t, Types::U32 first, Types::U32 second)
{
    const Types::U32 operation = Bits(first, 5, 4);
    const bool setFlags = Bit(first, 4);
    const Types::U32 encoded = ((first & 0x400u) << 1) | ((second >> 4) & 0x700u) | (second & 255u);
    const Types::U32 value = ExpandImmediate(encoded);
    const bool carryKnown = setFlags && operation < 8 && (encoded >> 10) != 0;

    A64Emitter::MovImm32(t.buffer, TEMP0, value);

    if (carryKnown) A64Emitter::Movz(t.buffer, false, TEMP1, value >> 31, 0);

    return EmitWideData(t, operation, setFlags, Bits(second, 8, 4), Bits(first, 0, 4), TEMP0, carryKnown);
}

static bool TranslateWideShiftedData(Translation& t, Types::U32 first, Types::U32 second)
{
    const Types::U32 operation = Bits(first, 5, 4);
    const bool setFlags = Bit(first, 4);
    const Types::U32 rm = Bits(second, 0, 4);

    if (rm == 15 || WideOperation(operation, Bits(second, 8, 4), Bits(first, 0, 4)) == NO_REGISTER) return false;

    const Types::U32 amount = ((second >> 10) & 0x1Cu) | ((second >> 6) & 3u);
    const bool carryKnown = EmitImmediateShift(t, TEMP0, HostRegister(rm), Bits(second, 4, 2), amount,
                                               setFlags && operation < 8 ? TEMP1 : NO_REGISTER);

    return EmitWideData(t, operation, setFlags, Bits(second, 8, 4), Bits(first, 0, 4), TEMP0, carryKnown);
}

static bool TranslateWideMove(Translation& t, Types::U32 first, Types::U32 second)
{
    const Types::U32 rd = Bits(second, 8, 4);
    const Types::U32 value = (Bits(first, 0, 4) << 12) | ((first & 0x400u) << 1) | ((second >> 4) & 0x700u) | (second & 255u);

    if (rd == 15) return false;

    if (Bit(first, 7)) A64Emitter::Movk(t.buffer, false, HostRegister(rd), value, 1);
    else A64Emitter::MovImm32(t.buffer, HostRegister(rd), value);

    return true;
}

static bool TranslateWideAddress(Translation& t, Types::U32 first, Types::U32 second)
{
    const Types::U32 rd = Bits(second, 8, 4);
    const Types::U32 rn = Bits(first, 0, 4);
    const Types::U32 value = ((first & 0x400u) << 1) | ((second >> 4) & 0x700u) | (second & 255u);
    const bool subtract = Bit(first, 7);

    if (rd == 15) return false;

    if (rn == 15) A64Emitter::MovImm32(t.buffer, HostRegister(rd), subtract ? LiteralBase(t) - value : LiteralBase(t) + value);
    else if (subtract) A64Emitter::SubImm(t.buffer, false, false, HostRegister(rd), HostRegister(rn), value, false);
    else A64Emitter::AddImm(t.buffer, false, false, HostRegister(rd), HostRegister(rn), value, false);

    return true;
}

static bool TranslateWideBitfield(Translation& t, Types::U32 first, Types::U32 second)
{
    const Types::U32 rd = Bits(second, 8, 4);
    const Types::U32 rn = Bits(first, 0, 4);
    const Types::U32 lsb = ((second >> 10) & 0x1Cu) | ((second >> 6) & 3u);

    if ((first & 0xFFF0u) == 0xF360u)
    {
        const Types::U32 msb = second & 31u;

        if (msb < lsb || rd == 15) return false;

        A64Emitter::Bfi(t.buffer, false, HostRegister(rd), rn == 15 ? A64Emitter::ZR : HostRegister(rn), lsb, msb - lsb + 1);

        return true;
    }

    const Types::U32 width = (second & 31u) + 1;

    if (lsb + width > 32 || rd == 15 || rn == 15) return false;

    if (Bit(first, 7)) A64Emitter::Ubfx(t.buffer, false, HostRegister(rd), HostRegister(rn), lsb, width);
    else A64Emitter::Sbfx(t.buffer, false, HostRegister(rd), HostRegister(rn), lsb, width);

    return true;
}

static bool TranslateWideTable(Translation& t, Types::U32 first, Types::U32 second)
{
    const Types::U32 rm = Bits(second, 0, 4);
    const bool half = Bit(second, 4);

    if (rm == 15) return false;

    const Types::U32 base = ReadGuest(t, Bits(first, 0, 4), TEMP1);

    A64Emitter::AddReg(t.buffer, false, false, TEMP0, base, HostRegister(rm), A64Emitter::Shift::Lsl, half ? 1 : 0);
    EmitLoad(t, TEMP4, TEMP0, half ? 2 : 1, false);
    A64Emitter::MovImm32(t.buffer, TEMP0, t.pc + 4);
    A64Emitter::AddReg(t.buffer, false, false, TEMP0, TEMP0, TEMP4, A64Emitter::Shift::Lsl, 1);
    EmitRegisterBranchExit(t, TEMP0, false);

    return true;
}

static bool TranslateWideDual(Translation& t, Types::U32 first, Types::U32 second)
{
    const Types::U32 rn = Bits(first, 0, 4);
    const Types::U32 rt = Bits(second, 12, 4);
    const Types::U32 rt2 = Bits(second, 8, 4);
    const bool before = Bit(first, 8);
    const bool up = Bit(first, 7);
    const bool writeback = Bit(first, 5);
    const bool load = Bit(first, 4);
    const Types::U32 offset = (second & 255u) * 4;

    if ((first & 0x120u) == 0 || rt == 15 || rt2 == 15 || (writeback && rn == 15)) return false;

    if (rn == 15)
    {
        A64Emitter::MovImm32(t.buffer, TEMP3, up ? LiteralBase(t) + offset : LiteralBase(t) - offset);
        A64Emitter::MovImm32(t.buffer, TEMP0, before ? (up ? LiteralBase(t) + offset : LiteralBase(t) - offset) : LiteralBase(t));
    }
    else
    {
        if (up) A64Emitter::AddImm(t.buffer, false, false, TEMP3, HostRegister(rn), offset, false);
        else A64Emitter::SubImm(t.buffer, false, false, TEMP3, HostRegister(rn), offset, false);

        A64Emitter::MovReg(t.buffer, false, TEMP0, before ? TEMP3 : HostRegister(rn));
    }

    A64Emitter::StoreImm(t.buffer, A64Emitter::Size::Word, TEMP3, A64Emitter::SP, FRAME_SLOT_OFFSET);
    A64Emitter::StoreImm(t.buffer, A64Emitter::Size::Word, TEMP0, A64Emitter::SP, BASE_SLOT_OFFSET);

    for (Types::U32 index = 0; index < 2; ++index)
    {
        const Types::U32 guest = index == 0 ? rt : rt2;

        if (index != 0)
        {
            A64Emitter::LoadImm(t.buffer, A64Emitter::Size::Word, TEMP0, A64Emitter::SP, BASE_SLOT_OFFSET);
            A64Emitter::AddImm(t.buffer, false, false, TEMP0, TEMP0, 4, false);
        }

        if (load)
        {
            EmitLoad(t, TEMP4, TEMP0, 4, false);
            WriteGuest(t, guest, TEMP4);
        }
        else
        {
            EmitStore(t, HostRegister(guest), TEMP0, 4);
        }
    }

    if (writeback)
    {
        A64Emitter::LoadImm(t.buffer, A64Emitter::Size::Word, TEMP0, A64Emitter::SP, FRAME_SLOT_OFFSET);
        WriteGuest(t, rn, TEMP0);
    }

    return true;
}

static bool TranslateWideSingle(Translation& t, Types::U32 first, Types::U32 second)
{
    const Types::U32 kind = Bits(first, 5, 2);
    const bool load = Bit(first, 4);
    const bool signExtend = Bit(first, 8);
    const Types::U32 rn = Bits(first, 0, 4);
    const Types::U32 rt = Bits(second, 12, 4);

    if (kind > 2) return false;

    const Types::U32 bytes = 1u << kind;

    if (rt == 15 && bytes != 4) return load;

    Types::U32 address = TEMP0;
    Types::U32 writebackRegister = NO_REGISTER;

    if (Bit(first, 7) || rn == 15)
    {
        const Types::U32 offset = second & 0xFFFu;

        if (rn == 15) A64Emitter::MovImm32(t.buffer, TEMP0, Bit(first, 7) ? LiteralBase(t) + offset : LiteralBase(t) - offset);
        else A64Emitter::AddImm(t.buffer, false, false, TEMP0, HostRegister(rn), offset, false);
    }
    else if (Bit(second, 11))
    {
        const Types::U32 offset = second & 255u;

        if (Bit(second, 9)) A64Emitter::AddImm(t.buffer, false, false, TEMP3, HostRegister(rn), offset, false);
        else A64Emitter::SubImm(t.buffer, false, false, TEMP3, HostRegister(rn), offset, false);

        address = Bit(second, 10) ? TEMP3 : HostRegister(rn);

        if (Bit(second, 8)) writebackRegister = rn;
    }
    else
    {
        const Types::U32 rm = Bits(second, 0, 4);

        if (rm == 15) return false;

        A64Emitter::AddReg(t.buffer, false, false, TEMP0, HostRegister(rn), HostRegister(rm), A64Emitter::Shift::Lsl, Bits(second, 4, 2));
    }

    if (!EmitTransfer(t, load, bytes, signExtend, rt, writebackRegister, address, TEMP3)) return false;

    if (load && rt == 15) EmitRegisterBranchExit(t, TEMP4, true);

    return true;
}

static bool TranslateWideRegisterShift(Translation& t, Types::U32 first, Types::U32 second)
{
    const Types::U32 rd = Bits(second, 8, 4);
    const Types::U32 rn = Bits(first, 0, 4);
    const Types::U32 rm = Bits(second, 0, 4);
    const bool setFlags = Bit(first, 4);

    if (rd == 15 || rn == 15 || rm == 15) return false;

    const bool carryKnown = EmitRegisterShift(t, TEMP0, HostRegister(rn), Bits(first, 5, 2), HostRegister(rm), setFlags ? TEMP1 : NO_REGISTER);

    return EmitDataProcessing(t, OP_MOV, setFlags, rd, 0, TEMP0, TEMP1, carryKnown);
}

static bool TranslateWideMisc(Translation& t, Types::U32 first, Types::U32 second)
{
    const Types::U32 rd = Bits(second, 8, 4);
    const Types::U32 rn = Bits(first, 0, 4);
    const Types::U32 rm = Bits(second, 0, 4);

    if (rd == 15 || rm == 15) return false;

    if ((first & 0xFFF0u) == 0xFAB0u)
    {
        if (rn != rm) return false;

        A64Emitter::Clz(t.buffer, false, HostRegister(rd), HostRegister(rm));

        return true;
    }

    if (rn == 15) return false;

    switch (Bits(second, 4, 2))
    {
        case 0:
            A64Emitter::Rev(t.buffer, false, HostRegister(rd), HostRegister(rm));
            return true;

        case 1:
            A64Emitter::Rev16(t.buffer, false, HostRegister(rd), HostRegister(rm));
            return true;

        case 2:
            A64Emitter::Rbit(t.buffer, false, HostRegister(rd), HostRegister(rm));
            return true;

        default:
            A64Emitter::Rev16(t.buffer, false, HostRegister(rd), HostRegister(rm));
            A64Emitter::Sbfm(t.buffer, false, HostRegister(rd), HostRegister(rd), 0, 15);
            return true;
    }
}

static bool TranslateWideExtend(Translation& t, Types::U32 first, Types::U32 second)
{
    const Types::U32 operation = Bits(first, 4, 3);
    const Types::U32 rd = Bits(second, 8, 4);
    const Types::U32 rn = Bits(first, 0, 4);
    const Types::U32 rm = Bits(second, 0, 4);
    const Types::U32 rotation = Bits(second, 4, 2) * 8;

    if ((operation != 0 && operation != 1 && operation != 4 && operation != 5) || rd == 15 || rm == 15) return false;

    Types::U32 source = HostRegister(rm);

    if (rotation != 0)
    {
        A64Emitter::RorImm(t.buffer, false, SCRATCH0, source, rotation);
        source = SCRATCH0;
    }

    const Types::U32 top = operation >= 4 ? 7 : 15;
    const Types::U32 destination = rn == 15 ? HostRegister(rd) : SCRATCH1;

    if ((operation & 1u) != 0) A64Emitter::Ubfm(t.buffer, false, destination, source, 0, top);
    else A64Emitter::Sbfm(t.buffer, false, destination, source, 0, top);

    if (rn != 15) A64Emitter::AddReg(t.buffer, false, false, HostRegister(rd), HostRegister(rn), SCRATCH1, A64Emitter::Shift::Lsl, 0);

    return true;
}

static bool TranslateWideMultiply(Translation& t, Types::U32 first, Types::U32 second)
{
    const Types::U32 rd = Bits(second, 8, 4);
    const Types::U32 rn = Bits(first, 0, 4);
    const Types::U32 rm = Bits(second, 0, 4);
    const Types::U32 ra = Bits(second, 12, 4);

    if (rd == 15 || rn == 15 || rm == 15) return false;

    const Types::U32 accumulator = ra == 15 ? A64Emitter::ZR : HostRegister(ra);

    if (Bit(second, 4)) A64Emitter::Msub(t.buffer, false, HostRegister(rd), HostRegister(rn), HostRegister(rm), accumulator);
    else A64Emitter::Madd(t.buffer, false, HostRegister(rd), HostRegister(rn), HostRegister(rm), accumulator);

    return true;
}

static bool TranslateWideDivide(Translation& t, Types::U32 first, Types::U32 second)
{
    const Types::U32 rd = Bits(second, 8, 4);
    const Types::U32 rn = Bits(first, 0, 4);
    const Types::U32 rm = Bits(second, 0, 4);

    if (rd == 15 || rn == 15 || rm == 15) return false;

    if (Bit(first, 5)) A64Emitter::Udiv(t.buffer, false, HostRegister(rd), HostRegister(rn), HostRegister(rm));
    else A64Emitter::Sdiv(t.buffer, false, HostRegister(rd), HostRegister(rn), HostRegister(rm));

    return true;
}

static bool TranslateWideLongMultiply(Translation& t, Types::U32 first, Types::U32 second)
{
    const Types::U32 operation = Bits(first, 4, 3);
    const Types::U32 high = Bits(second, 8, 4);
    const Types::U32 low = Bits(second, 12, 4);
    const Types::U32 rn = Bits(first, 0, 4);
    const Types::U32 rm = Bits(second, 0, 4);

    if ((second & 0xF0u) != 0 || (operation & 1u) != 0) return false;
    if (high == 15 || low == 15 || rn == 15 || rm == 15 || high == low) return false;

    Types::U32 accumulator = A64Emitter::ZR;

    if ((operation & 4u) != 0)
    {
        A64Emitter::LslImm(t.buffer, true, SCRATCH0, HostRegister(high), 32);
        A64Emitter::OrrReg(t.buffer, true, SCRATCH0, SCRATCH0, HostRegister(low), A64Emitter::Shift::Lsl, 0);
        accumulator = SCRATCH0;
    }

    if ((operation & 2u) != 0) A64Emitter::Umaddl(t.buffer, SCRATCH1, HostRegister(rn), HostRegister(rm), accumulator);
    else A64Emitter::Smaddl(t.buffer, SCRATCH1, HostRegister(rn), HostRegister(rm), accumulator);

    A64Emitter::MovReg(t.buffer, false, HostRegister(low), SCRATCH1);
    A64Emitter::LsrImm(t.buffer, true, HostRegister(high), SCRATCH1, 32);

    return true;
}

bool Arm32JitInternal::TranslateThumbWide(Translation& t)
{
    const Types::U32 instruction = t.instruction;
    const Types::U32 first = instruction >> 16;
    const Types::U32 second = instruction & 0xFFFFu;

    if ((instruction & 0xFF100000u) == 0xF9000000u) return false;
    if ((instruction & 0xFFFFF0FFu) == 0xF3EF8000u) return false;
    if ((first & 0xFFF0u) == 0xF380u && (second & 0xF3FFu) == 0x8000u) return false;
    if ((first & 0xF800u) == 0xF000u && (second & 0x8000u) != 0) return TranslateWideBranch(t, first, second);
    if ((first & 0xFA00u) == 0xF000u) return TranslateWideImmediateData(t, first, second);
    if ((first & 0xFBF0u) == 0xF240u || (first & 0xFBF0u) == 0xF2C0u) return TranslateWideMove(t, first, second);
    if ((first & 0xFBF0u) == 0xF200u || (first & 0xFBF0u) == 0xF2A0u) return TranslateWideAddress(t, first, second);
    if ((first & 0xFFF0u) == 0xF340u || (first & 0xFFF0u) == 0xF3C0u || (first & 0xFFF0u) == 0xF360u)
    {
        return TranslateWideBitfield(t, first, second);
    }
    if ((first & 0xFFF0u) == 0xEAC0u && (second & 0x8010u) == 0) return false;
    if ((first & 0xFE00u) == 0xEA00u) return TranslateWideShiftedData(t, first, second);
    if ((first & 0xFE40u) == 0xE800u)
    {
        return EmitMultiple(t, Bits(first, 0, 4), second, Bit(first, 4), Bit(first, 8), !Bit(first, 8), Bit(first, 5));
    }
    if ((first & 0xFFF0u) == 0xE850u || (first & 0xFFF0u) == 0xE840u) return false;
    if ((first & 0xFFF0u) == 0xE8D0u && (second & 0xFFE0u) == 0xF000u) return TranslateWideTable(t, first, second);
    if ((first & 0xFFE0u) == 0xE8C0u) return false;
    if ((first & 0xFE40u) == 0xE840u) return TranslateWideDual(t, first, second);
    if ((first & 0xFE00u) == 0xF800u) return TranslateWideSingle(t, first, second);
    if ((first & 0xFFE0u) == 0xFAC0u && (second & 0xF0C0u) == 0xF080u) return false;
    if ((first & 0xFFA0u) == 0xFA80u && (second & 0xF080u) == 0xF000u) return false;
    if ((first & 0xFFF0u) == 0xFAA0u && (second & 0xF0F0u) == 0xF080u) return false;
    if ((first & 0xFF80u) == 0xFA00u && (second & 0xF0F0u) == 0xF000u) return TranslateWideRegisterShift(t, first, second);
    if ((first & 0xFFF0u) == 0xFAB0u && (second & 0xF0F0u) == 0xF080u) return TranslateWideMisc(t, first, second);
    if ((first & 0xFFF0u) == 0xFA90u && (second & 0xF0C0u) == 0xF080u) return TranslateWideMisc(t, first, second);
    if ((first & 0xFF80u) == 0xFA00u && (second & 0xF0C0u) == 0xF080u) return TranslateWideExtend(t, first, second);
    if ((first & 0xFFF0u) == 0xFB10u || (first & 0xFFF0u) == 0xFB30u || (first & 0xFFF0u) == 0xFB50u || (first & 0xFFF0u) == 0xFB60u)
    {
        return false;
    }
    if ((first & 0xFFF0u) == 0xFB00u) return TranslateWideMultiply(t, first, second);
    if (((first & 0xFFF0u) == 0xFB90u || (first & 0xFFF0u) == 0xFBB0u) && (second & 0xF0F0u) == 0xF0F0u)
    {
        return TranslateWideDivide(t, first, second);
    }
    if ((first & 0xFFF0u) == 0xFBE0u && (second & 0xF0u) == 0x60u) return false;
    if ((first & 0xFF80u) == 0xFB80u) return TranslateWideLongMultiply(t, first, second);
    if ((instruction & 0xFFFF0FFFu) == 0xEE1D0F70u)
    {
        const Types::U32 rt = Bits(second, 12, 4);

        if (rt == 15) return false;

        A64Emitter::LoadImm(t.buffer, A64Emitter::Size::Word, HostRegister(rt), STATE, TLS_OFFSET);

        return true;
    }

    return false;
}
