#include "Arm32JitInternal.hpp"

#include <bit>

using namespace Arm32JitInternal;

static constexpr Types::U32 SHIFT_LSL = 0;
static constexpr Types::U32 SHIFT_LSR = 1;
static constexpr Types::U32 SHIFT_ASR = 2;
static constexpr Types::U32 SHIFT_ROR = 3;

static constexpr Types::U32 OP_AND = 0;
static constexpr Types::U32 OP_EOR = 1;
static constexpr Types::U32 OP_SUB = 2;
static constexpr Types::U32 OP_RSB = 3;
static constexpr Types::U32 OP_ADD = 4;
static constexpr Types::U32 OP_ADC = 5;
static constexpr Types::U32 OP_SBC = 6;
static constexpr Types::U32 OP_RSC = 7;
static constexpr Types::U32 OP_TST = 8;
static constexpr Types::U32 OP_TEQ = 9;
static constexpr Types::U32 OP_CMP = 10;
static constexpr Types::U32 OP_CMN = 11;
static constexpr Types::U32 OP_ORR = 12;
static constexpr Types::U32 OP_MOV = 13;
static constexpr Types::U32 OP_BIC = 14;
static constexpr Types::U32 OP_MVN = 15;
static constexpr Types::U32 OP_ORN = 16;

bool Arm32JitInternal::EmitImmediateShift(Translation& t, Types::U32 destination, Types::U32 source, Types::U32 type,
                                          Types::U32 amount, Types::U32 carryDestination)
{
    const bool wantCarry = carryDestination != NO_REGISTER;

    switch (type)
    {
        case SHIFT_LSL:
            if (amount == 0)
            {
                A64Emitter::MovReg(t.buffer, false, destination, source);
                return false;
            }

            if (wantCarry) A64Emitter::Ubfx(t.buffer, false, carryDestination, source, 32 - amount, 1);

            A64Emitter::LslImm(t.buffer, false, destination, source, amount);
            return wantCarry;

        case SHIFT_LSR:
            if (amount == 0)
            {
                if (wantCarry) A64Emitter::Ubfx(t.buffer, false, carryDestination, source, 31, 1);

                A64Emitter::Movz(t.buffer, false, destination, 0, 0);
                return wantCarry;
            }

            if (wantCarry) A64Emitter::Ubfx(t.buffer, false, carryDestination, source, amount - 1, 1);

            A64Emitter::LsrImm(t.buffer, false, destination, source, amount);
            return wantCarry;

        case SHIFT_ASR:
            if (amount == 0) amount = 32;

            if (wantCarry) A64Emitter::Ubfx(t.buffer, false, carryDestination, source, amount - 1, 1);

            A64Emitter::AsrImm(t.buffer, false, destination, source, amount == 32 ? 31 : amount);
            return wantCarry;

        default:
            if (amount == 0)
            {
                A64Emitter::MrsNzcv(t.buffer, FLAGS_TEMP);
                A64Emitter::Ubfx(t.buffer, false, FLAGS_TEMP, FLAGS_TEMP, 29, 1);

                if (wantCarry) A64Emitter::Ubfx(t.buffer, false, carryDestination, source, 0, 1);

                A64Emitter::LsrImm(t.buffer, false, destination, source, 1);
                A64Emitter::Bfi(t.buffer, false, destination, FLAGS_TEMP, 31, 1);
                return wantCarry;
            }

            if (wantCarry) A64Emitter::Ubfx(t.buffer, false, carryDestination, source, amount - 1, 1);

            A64Emitter::RorImm(t.buffer, false, destination, source, amount);
            return wantCarry;
    }
}

bool Arm32JitInternal::EmitRegisterShift(Translation& t, Types::U32 destination, Types::U32 source, Types::U32 type,
                                         Types::U32 amountSource, Types::U32 carryDestination)
{
    const bool wantCarry = carryDestination != NO_REGISTER;

    A64Emitter::Ubfx(t.buffer, false, SCRATCH0, amountSource, 0, 8);

    if (type == SHIFT_ROR)
    {
        A64Emitter::ShiftVariable(t.buffer, false, A64Emitter::Shift::Ror, destination, source, SCRATCH0);

        if (wantCarry) A64Emitter::Ubfx(t.buffer, false, carryDestination, destination, 31, 1);
    }
    else
    {
        A64Emitter::Label inRange;

        A64Emitter::InitLabel(inRange);
        A64Emitter::Ubfx(t.buffer, false, SCRATCH1, SCRATCH0, 6, 2);
        A64Emitter::Cbz(t.buffer, false, SCRATCH1, inRange);
        A64Emitter::Movz(t.buffer, false, SCRATCH0, 63, 0);
        A64Emitter::Bind(t.buffer, inRange);

        if (type == SHIFT_LSL)
        {
            A64Emitter::MovReg(t.buffer, false, SCRATCH1, source);
            A64Emitter::ShiftVariable(t.buffer, true, A64Emitter::Shift::Lsl, SCRATCH1, SCRATCH1, SCRATCH0);

            if (wantCarry) A64Emitter::Ubfx(t.buffer, true, carryDestination, SCRATCH1, 32, 1);
        }
        else
        {
            if (type == SHIFT_ASR) A64Emitter::Sbfm(t.buffer, true, SCRATCH1, source, 0, 31);
            else A64Emitter::MovReg(t.buffer, false, SCRATCH1, source);

            A64Emitter::LslImm(t.buffer, true, SCRATCH1, SCRATCH1, 1);
            A64Emitter::ShiftVariable(t.buffer, true, type == SHIFT_ASR ? A64Emitter::Shift::Asr : A64Emitter::Shift::Lsr, SCRATCH1,
                                      SCRATCH1, SCRATCH0);

            if (wantCarry) A64Emitter::Ubfx(t.buffer, false, carryDestination, SCRATCH1, 0, 1);

            A64Emitter::LsrImm(t.buffer, true, SCRATCH1, SCRATCH1, 1);
        }

        A64Emitter::MovReg(t.buffer, false, destination, SCRATCH1);
    }

    if (!wantCarry) return false;

    A64Emitter::Label shifted;

    A64Emitter::InitLabel(shifted);
    A64Emitter::Cbnz(t.buffer, false, SCRATCH0, shifted);
    A64Emitter::MrsNzcv(t.buffer, carryDestination);
    A64Emitter::Ubfx(t.buffer, false, carryDestination, carryDestination, 29, 1);
    A64Emitter::Bind(t.buffer, shifted);

    return true;
}

void Arm32JitInternal::EmitWideFlags(Translation& t, Types::U32 result)
{
    A64Emitter::MrsNzcv(t.buffer, FLAGS_TEMP);
    A64Emitter::AndReg(t.buffer, true, true, A64Emitter::ZR, result, result, A64Emitter::Shift::Lsl, 0);
    A64Emitter::MrsNzcv(t.buffer, CALL_TEMP);
    A64Emitter::LsrImm(t.buffer, false, FLAGS_TEMP, FLAGS_TEMP, 28);
    A64Emitter::Bfi(t.buffer, false, CALL_TEMP, FLAGS_TEMP, 28, 2);
    A64Emitter::MsrNzcv(t.buffer, CALL_TEMP);
}

static void EmitLogical(Translation& t, Types::U32 operation, Types::U32 destination, Types::U32 left, Types::U32 right)
{
    switch (operation)
    {
        case OP_AND:
        case OP_TST:
            A64Emitter::AndReg(t.buffer, false, false, destination, left, right, A64Emitter::Shift::Lsl, 0);
            return;

        case OP_EOR:
        case OP_TEQ:
            A64Emitter::EorReg(t.buffer, false, destination, left, right, A64Emitter::Shift::Lsl, 0);
            return;

        case OP_ORR:
            A64Emitter::OrrReg(t.buffer, false, destination, left, right, A64Emitter::Shift::Lsl, 0);
            return;

        case OP_ORN:
            A64Emitter::OrnReg(t.buffer, false, destination, left, right, A64Emitter::Shift::Lsl, 0);
            return;

        case OP_MOV:
            A64Emitter::MovReg(t.buffer, false, destination, right);
            return;

        case OP_BIC:
            A64Emitter::BicReg(t.buffer, false, false, destination, left, right, A64Emitter::Shift::Lsl, 0);
            return;

        default:
            A64Emitter::OrnReg(t.buffer, false, destination, A64Emitter::ZR, right, A64Emitter::Shift::Lsl, 0);
            return;
    }
}

bool Arm32JitInternal::EmitDataProcessing(Translation& t, Types::U32 operation, bool setFlags, Types::U32 rd, Types::U32 rn,
                                          Types::U32 operand, Types::U32 carry, bool carryKnown)
{
    const bool compare = operation >= OP_TST && operation <= OP_CMN;

    if (!compare && rd == 15) return false;

    const bool usesFirst = operation != OP_MOV && operation != OP_MVN;
    const Types::U32 left = usesFirst ? ReadGuest(t, rn, TEMP3) : A64Emitter::ZR;
    const Types::U32 destination = compare ? TEMP4 : HostRegister(rd);

    switch (operation)
    {
        case OP_SUB:
            A64Emitter::SubReg(t.buffer, false, setFlags, destination, left, operand, A64Emitter::Shift::Lsl, 0);
            return true;

        case OP_RSB:
            A64Emitter::SubReg(t.buffer, false, setFlags, destination, operand, left, A64Emitter::Shift::Lsl, 0);
            return true;

        case OP_ADD:
            A64Emitter::AddReg(t.buffer, false, setFlags, destination, left, operand, A64Emitter::Shift::Lsl, 0);
            return true;

        case OP_ADC:
            A64Emitter::Adc(t.buffer, false, setFlags, destination, left, operand);
            return true;

        case OP_SBC:
            A64Emitter::Sbc(t.buffer, false, setFlags, destination, left, operand);
            return true;

        case OP_RSC:
            A64Emitter::Sbc(t.buffer, false, setFlags, destination, operand, left);
            return true;

        case OP_CMP:
            A64Emitter::SubReg(t.buffer, false, true, A64Emitter::ZR, left, operand, A64Emitter::Shift::Lsl, 0);
            return true;

        case OP_CMN:
            A64Emitter::AddReg(t.buffer, false, true, A64Emitter::ZR, left, operand, A64Emitter::Shift::Lsl, 0);
            return true;

        default:
            break;
    }

    EmitLogical(t, operation, destination, left, operand);

    if (setFlags) EmitLogicalFlags(t, destination, carry, carryKnown);

    return true;
}

bool Arm32JitInternal::EmitMultiple(Translation& t, Types::U32 base, Types::U32 registers, bool load, bool before, bool up,
                                    bool writeback)
{
    if (registers == 0 || base == 15) return false;

    const Types::U32 bytes = static_cast<Types::U32>(std::popcount(registers)) * 4;
    Types::I32 offset = up ? (before ? 4 : 0) : static_cast<Types::I32>(before ? 0 : 4) - static_cast<Types::I32>(bytes);

    A64Emitter::StoreImm(t.buffer, A64Emitter::Size::Word, HostRegister(base), A64Emitter::SP, BASE_SLOT_OFFSET);

    for (Types::U32 guest = 0; guest < 16; ++guest)
    {
        if ((registers & (1u << guest)) == 0) continue;

        A64Emitter::LoadImm(t.buffer, A64Emitter::Size::Word, TEMP0, A64Emitter::SP, BASE_SLOT_OFFSET);

        if (offset > 0) A64Emitter::AddImm(t.buffer, false, false, TEMP0, TEMP0, static_cast<Types::U32>(offset), false);
        if (offset < 0) A64Emitter::SubImm(t.buffer, false, false, TEMP0, TEMP0, static_cast<Types::U32>(-offset), false);

        if (load)
        {
            EmitLoad(t, TEMP4, TEMP0, 4, false);
            WriteGuest(t, guest, TEMP4);
        }
        else
        {
            EmitStore(t, ReadGuest(t, guest, TEMP4), TEMP0, 4);
        }

        offset += 4;
    }

    if (writeback && !(load && (registers & (1u << base)) != 0))
    {
        if (up) A64Emitter::AddImm(t.buffer, false, false, HostRegister(base), HostRegister(base), bytes, false);
        else A64Emitter::SubImm(t.buffer, false, false, HostRegister(base), HostRegister(base), bytes, false);
    }

    if (load && (registers & 0x8000u) != 0) EmitRegisterBranchExit(t, TEMP4, true);

    return true;
}

bool Arm32JitInternal::EmitTransfer(Translation& t, bool load, Types::U32 bytes, bool signExtend, Types::U32 rt, Types::U32 rn,
                                    Types::U32 address, Types::U32 writebackValue)
{
    const bool writeback = rn != NO_REGISTER;

    if (writeback) A64Emitter::StoreImm(t.buffer, A64Emitter::Size::Word, writebackValue, A64Emitter::SP, FRAME_SLOT_OFFSET);

    if (load)
    {
        EmitLoad(t, TEMP4, address, bytes, signExtend);
        WriteGuest(t, rt, TEMP4);
    }
    else
    {
        EmitStore(t, ReadGuest(t, rt, TEMP4), address, bytes);
    }

    if (!writeback) return true;

    A64Emitter::LoadImm(t.buffer, A64Emitter::Size::Word, TEMP0, A64Emitter::SP, FRAME_SLOT_OFFSET);
    WriteGuest(t, rn, TEMP0);

    return true;
}
