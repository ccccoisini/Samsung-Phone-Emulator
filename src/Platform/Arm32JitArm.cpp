#include "Arm32JitInternal.hpp"

using namespace Arm32JitInternal;

static Types::U32 Bits(Types::U32 value, Types::U32 low, Types::U32 count)
{
    return (value >> low) & ((1u << count) - 1u);
}

static bool Bit(Types::U32 value, Types::U32 index)
{
    return ((value >> index) & 1u) != 0;
}

static bool TranslateBranch(Translation& t, Types::U32 instruction)
{
    const Types::I32 offset = static_cast<Types::I32>(instruction << 8) >> 6;
    const Types::U32 target = t.pc + 8 + static_cast<Types::U32>(offset);

    if (Bit(instruction, 24)) A64Emitter::MovImm32(t.buffer, HostRegister(14), t.pc + 4);

    EmitBranchExit(t, target);

    return true;
}

static bool TranslateBranchExchange(Translation& t, Types::U32 instruction)
{
    const Types::U32 rm = Bits(instruction, 0, 4);

    if (rm == 15) return false;

    A64Emitter::MovReg(t.buffer, false, TEMP0, HostRegister(rm));

    if (Bit(instruction, 5)) A64Emitter::MovImm32(t.buffer, HostRegister(14), t.pc + 4);

    EmitRegisterBranchExit(t, TEMP0, true);

    return true;
}

static bool TranslateWideMove(Translation& t, Types::U32 instruction)
{
    const Types::U32 rd = Bits(instruction, 12, 4);
    const Types::U32 immediate = (Bits(instruction, 16, 4) << 12) | Bits(instruction, 0, 12);

    if (rd == 15) return false;

    if (Bit(instruction, 22)) A64Emitter::Movk(t.buffer, false, HostRegister(rd), immediate, 1);
    else A64Emitter::MovImm32(t.buffer, HostRegister(rd), immediate);

    return true;
}

static bool TranslateDataProcessing(Translation& t, Types::U32 instruction)
{
    const Types::U32 operation = Bits(instruction, 21, 4);
    const bool setFlags = Bit(instruction, 20);

    if (operation >= 8 && operation <= 11 && !setFlags) return false;

    bool carryKnown = false;

    if (Bit(instruction, 25))
    {
        const Types::U32 rotation = Bits(instruction, 8, 4) * 2;
        const Types::U32 value = rotation == 0 ? Bits(instruction, 0, 8)
                                               : (Bits(instruction, 0, 8) >> rotation) | (Bits(instruction, 0, 8) << (32 - rotation));

        A64Emitter::MovImm32(t.buffer, TEMP0, value);

        if (rotation != 0)
        {
            A64Emitter::Movz(t.buffer, false, TEMP1, value >> 31, 0);
            carryKnown = true;
        }
    }
    else if (Bit(instruction, 4))
    {
        const Types::U32 rm = Bits(instruction, 0, 4);
        const Types::U32 rs = Bits(instruction, 8, 4);

        if (rm == 15 || rs == 15 || Bits(instruction, 16, 4) == 15) return false;

        carryKnown = EmitRegisterShift(t, TEMP0, HostRegister(rm), Bits(instruction, 5, 2), HostRegister(rs), setFlags ? TEMP1 : NO_REGISTER);
    }
    else
    {
        const Types::U32 source = ReadGuest(t, Bits(instruction, 0, 4), TEMP2);

        carryKnown = EmitImmediateShift(t, TEMP0, source, Bits(instruction, 5, 2), Bits(instruction, 7, 5), setFlags ? TEMP1 : NO_REGISTER);
    }

    return EmitDataProcessing(t, operation, setFlags, Bits(instruction, 12, 4), Bits(instruction, 16, 4), TEMP0, TEMP1, carryKnown);
}

static void EmitOffsetAddress(Translation& t, Types::U32 destination, Types::U32 base, Types::U32 offset, bool up)
{
    if (up) A64Emitter::AddReg(t.buffer, false, false, destination, base, offset, A64Emitter::Shift::Lsl, 0);
    else A64Emitter::SubReg(t.buffer, false, false, destination, base, offset, A64Emitter::Shift::Lsl, 0);
}

static bool EmitIndexedTransfer(Translation& t, bool load, Types::U32 bytes, bool signExtend, Types::U32 rt, Types::U32 rn, bool pre,
                                bool up, bool writeback)
{
    const Types::U32 base = ReadGuest(t, rn, TEMP1);

    EmitOffsetAddress(t, TEMP3, base, TEMP2, up);

    const Types::U32 address = pre ? TEMP3 : base;

    if (!pre) A64Emitter::MovReg(t.buffer, false, TEMP0, base);

    return EmitTransfer(t, load, bytes, signExtend, rt, writeback ? rn : NO_REGISTER, pre ? address : TEMP0, TEMP3);
}

static bool TranslateSingleTransfer(Translation& t, Types::U32 instruction)
{
    const bool registerOffset = Bit(instruction, 25);
    const bool pre = Bit(instruction, 24);
    const bool up = Bit(instruction, 23);
    const bool byte = Bit(instruction, 22);
    const bool writebackBit = Bit(instruction, 21);
    const bool load = Bit(instruction, 20);
    const Types::U32 rn = Bits(instruction, 16, 4);
    const Types::U32 rt = Bits(instruction, 12, 4);
    const bool writeback = !pre || writebackBit;

    if (registerOffset && Bit(instruction, 4)) return false;
    if (!pre && writebackBit) return false;
    if (load && rt == 15) return false;
    if (writeback && (rn == 15 || rn == rt)) return false;

    if (registerOffset)
    {
        const Types::U32 rm = Bits(instruction, 0, 4);
        const Types::U32 type = Bits(instruction, 5, 2);
        const Types::U32 amount = Bits(instruction, 7, 5);

        if (rm == 15 || (type == 3 && amount == 0)) return false;

        EmitImmediateShift(t, TEMP2, HostRegister(rm), type, amount, NO_REGISTER);
    }
    else
    {
        A64Emitter::MovImm32(t.buffer, TEMP2, Bits(instruction, 0, 12));
    }

    return EmitIndexedTransfer(t, load, byte ? 1 : 4, false, rt, rn, pre, up, writeback);
}

static bool TranslateExtraTransfer(Translation& t, Types::U32 instruction)
{
    const Types::U32 kind = Bits(instruction, 5, 2);
    const bool pre = Bit(instruction, 24);
    const bool up = Bit(instruction, 23);
    const bool immediate = Bit(instruction, 22);
    const bool writebackBit = Bit(instruction, 21);
    const bool load = Bit(instruction, 20);
    const Types::U32 rn = Bits(instruction, 16, 4);
    const Types::U32 rt = Bits(instruction, 12, 4);
    const bool writeback = !pre || writebackBit;

    if (!pre && writebackBit) return false;
    if (kind != 1 && !load) return false;
    if (rt == 15) return false;
    if (writeback && (rn == 15 || rn == rt)) return false;

    if (immediate)
    {
        A64Emitter::MovImm32(t.buffer, TEMP2, (Bits(instruction, 8, 4) << 4) | Bits(instruction, 0, 4));
    }
    else
    {
        const Types::U32 rm = Bits(instruction, 0, 4);

        if (rm == 15) return false;

        A64Emitter::MovReg(t.buffer, false, TEMP2, HostRegister(rm));
    }

    const Types::U32 bytes = kind == 2 ? 1 : 2;
    const bool signExtend = kind != 1;

    return EmitIndexedTransfer(t, load, bytes, signExtend, rt, rn, pre, up, writeback);
}

static bool TranslateMultiply(Translation& t, Types::U32 instruction)
{
    const Types::U32 rd = Bits(instruction, 16, 4);
    const Types::U32 ra = Bits(instruction, 12, 4);
    const Types::U32 rs = Bits(instruction, 8, 4);
    const Types::U32 rm = Bits(instruction, 0, 4);
    const Types::U32 kind = Bits(instruction, 21, 3);
    const bool setFlags = Bit(instruction, 20);

    if (rd == 15 || ra == 15 || rs == 15 || rm == 15) return false;

    if (kind <= 1)
    {
        A64Emitter::Madd(t.buffer, false, HostRegister(rd), HostRegister(rm), HostRegister(rs), kind == 1 ? HostRegister(ra) : A64Emitter::ZR);

        if (setFlags) EmitLogicalFlags(t, HostRegister(rd), NO_REGISTER, false);

        return true;
    }

    if (kind == 3)
    {
        if (setFlags) return false;

        A64Emitter::Msub(t.buffer, false, HostRegister(rd), HostRegister(rm), HostRegister(rs), HostRegister(ra));

        return true;
    }

    if (kind < 4 || rd == ra) return false;

    Types::U32 accumulator = A64Emitter::ZR;

    if (Bit(instruction, 21))
    {
        A64Emitter::LslImm(t.buffer, true, SCRATCH0, HostRegister(rd), 32);
        A64Emitter::OrrReg(t.buffer, true, SCRATCH0, SCRATCH0, HostRegister(ra), A64Emitter::Shift::Lsl, 0);
        accumulator = SCRATCH0;
    }

    if (Bit(instruction, 22)) A64Emitter::Smaddl(t.buffer, SCRATCH1, HostRegister(rm), HostRegister(rs), accumulator);
    else A64Emitter::Umaddl(t.buffer, SCRATCH1, HostRegister(rm), HostRegister(rs), accumulator);

    A64Emitter::MovReg(t.buffer, false, HostRegister(ra), SCRATCH1);
    A64Emitter::LsrImm(t.buffer, true, HostRegister(rd), SCRATCH1, 32);

    if (setFlags) EmitWideFlags(t, SCRATCH1);

    return true;
}

static bool TranslateCountLeadingZeros(Translation& t, Types::U32 instruction)
{
    const Types::U32 rd = Bits(instruction, 12, 4);
    const Types::U32 rm = Bits(instruction, 0, 4);

    if (rd == 15 || rm == 15) return false;

    A64Emitter::Clz(t.buffer, false, HostRegister(rd), HostRegister(rm));

    return true;
}

static bool TranslateExtend(Translation& t, Types::U32 instruction)
{
    const Types::U32 kind = Bits(instruction, 20, 2);
    const Types::U32 rd = Bits(instruction, 12, 4);
    const Types::U32 rn = Bits(instruction, 16, 4);
    const Types::U32 rm = Bits(instruction, 0, 4);
    const Types::U32 rotation = Bits(instruction, 10, 2) * 8;
    const bool unsignedValue = Bit(instruction, 22);

    if (kind < 2 || rd == 15 || rm == 15) return false;

    Types::U32 source = HostRegister(rm);

    if (rotation != 0)
    {
        A64Emitter::RorImm(t.buffer, false, SCRATCH0, source, rotation);
        source = SCRATCH0;
    }

    const Types::U32 top = kind == 2 ? 7 : 15;
    const Types::U32 destination = rn == 15 ? HostRegister(rd) : SCRATCH1;

    if (unsignedValue) A64Emitter::Ubfm(t.buffer, false, destination, source, 0, top);
    else A64Emitter::Sbfm(t.buffer, false, destination, source, 0, top);

    if (rn != 15) A64Emitter::AddReg(t.buffer, false, false, HostRegister(rd), HostRegister(rn), SCRATCH1, A64Emitter::Shift::Lsl, 0);

    return true;
}

static bool TranslateBitfieldExtract(Translation& t, Types::U32 instruction)
{
    const Types::U32 rd = Bits(instruction, 12, 4);
    const Types::U32 rm = Bits(instruction, 0, 4);
    const Types::U32 lsb = Bits(instruction, 7, 5);
    const Types::U32 width = Bits(instruction, 16, 5) + 1;

    if (lsb + width > 32 || rd == 15 || rm == 15) return false;

    if (Bit(instruction, 22)) A64Emitter::Ubfx(t.buffer, false, HostRegister(rd), HostRegister(rm), lsb, width);
    else A64Emitter::Sbfx(t.buffer, false, HostRegister(rd), HostRegister(rm), lsb, width);

    return true;
}

static bool TranslateBitfieldInsert(Translation& t, Types::U32 instruction)
{
    const Types::U32 rd = Bits(instruction, 12, 4);
    const Types::U32 rm = Bits(instruction, 0, 4);
    const Types::U32 lsb = Bits(instruction, 7, 5);
    const Types::U32 msb = Bits(instruction, 16, 5);

    if (msb < lsb || rd == 15) return false;

    A64Emitter::Bfi(t.buffer, false, HostRegister(rd), rm == 15 ? A64Emitter::ZR : HostRegister(rm), lsb, msb - lsb + 1);

    return true;
}

static bool TranslateReverse(Translation& t, Types::U32 instruction)
{
    const Types::U32 rd = Bits(instruction, 12, 4);
    const Types::U32 rm = Bits(instruction, 0, 4);

    if (rd == 15 || rm == 15) return false;

    const bool high = Bit(instruction, 22);
    const bool halves = Bit(instruction, 7);

    if (!high && !halves) A64Emitter::Rev(t.buffer, false, HostRegister(rd), HostRegister(rm));
    else if (!high) A64Emitter::Rev16(t.buffer, false, HostRegister(rd), HostRegister(rm));
    else if (!halves) A64Emitter::Rbit(t.buffer, false, HostRegister(rd), HostRegister(rm));
    else
    {
        A64Emitter::Rev16(t.buffer, false, HostRegister(rd), HostRegister(rm));
        A64Emitter::Sbfm(t.buffer, false, HostRegister(rd), HostRegister(rd), 0, 15);
    }

    return true;
}

static bool TranslateDivide(Translation& t, Types::U32 instruction)
{
    const Types::U32 rd = Bits(instruction, 16, 4);
    const Types::U32 rm = Bits(instruction, 0, 4);
    const Types::U32 rs = Bits(instruction, 8, 4);

    if (rd == 15 || rm == 15 || rs == 15) return false;

    if (Bit(instruction, 21)) A64Emitter::Udiv(t.buffer, false, HostRegister(rd), HostRegister(rm), HostRegister(rs));
    else A64Emitter::Sdiv(t.buffer, false, HostRegister(rd), HostRegister(rm), HostRegister(rs));

    return true;
}

static bool TranslateMultiple(Translation& t, Types::U32 instruction)
{
    if (Bit(instruction, 22)) return false;

    return EmitMultiple(t, Bits(instruction, 16, 4), Bits(instruction, 0, 16), Bit(instruction, 20), Bit(instruction, 24), Bit(instruction, 23),
                        Bit(instruction, 21));
}

bool Arm32JitInternal::TranslateArm(Translation& t)
{
    const Types::U32 instruction = t.instruction;

    if ((instruction & 0x0F000000u) == 0x0F000000u)
    {
        EmitSupervisorCall(t, Bits(instruction, 0, 24));
        return true;
    }

    if ((instruction & 0x0E000000u) == 0x0A000000u) return TranslateBranch(t, instruction);
    if ((instruction & 0x0FFFFFD0u) == 0x012FFF10u) return TranslateBranchExchange(t, instruction);
    if ((instruction & 0x0FB00000u) == 0x03000000u) return TranslateWideMove(t, instruction);
    if ((instruction & 0x0FD0F0F0u) == 0x0710F010u) return TranslateDivide(t, instruction);
    if ((instruction & 0x0FE00070u) == 0x07C00010u) return TranslateBitfieldInsert(t, instruction);
    if ((instruction & 0x0FA00070u) == 0x07A00050u) return TranslateBitfieldExtract(t, instruction);
    if ((instruction & 0x0FFFFFFFu) == 0x0320F000u) return true;
    if ((instruction & 0x0FFF0FFFu) == 0x0E1D0F70u)
    {
        const Types::U32 rd = Bits(instruction, 12, 4);

        if (rd == 15) return false;

        A64Emitter::LoadImm(t.buffer, A64Emitter::Size::Word, HostRegister(rd), STATE, TLS_OFFSET);

        return true;
    }
    if ((instruction & 0x0FFF0FF0u) == 0x016F0F10u) return TranslateCountLeadingZeros(t, instruction);
    if ((instruction & 0x0F8003F0u) == 0x06800070u) return TranslateExtend(t, instruction);
    if ((instruction & 0x0FBF0F70u) == 0x06BF0F30u) return TranslateReverse(t, instruction);
    if ((instruction & 0x0F0000F0u) == 0x00000090u) return TranslateMultiply(t, instruction);
    if ((instruction & 0x0E000000u) == 0x02000000u) return TranslateDataProcessing(t, instruction);
    if ((instruction & 0x0E000010u) == 0x00000000u) return TranslateDataProcessing(t, instruction);
    if ((instruction & 0x0E000090u) == 0x00000010u) return TranslateDataProcessing(t, instruction);
    if ((instruction & 0x0E000090u) == 0x00000090u && Bits(instruction, 5, 2) != 0) return TranslateExtraTransfer(t, instruction);
    if ((instruction & 0x0E000000u) == 0x08000000u) return TranslateMultiple(t, instruction);
    if ((instruction & 0x0C000000u) == 0x04000000u) return TranslateSingleTransfer(t, instruction);

    return false;
}
