#pragma once

#include "Types.hpp"

namespace A64Emitter
{
    static constexpr Types::U32 ZR = 31;
    static constexpr Types::U32 SP = 31;
    static constexpr Types::U32 LR = 30;
    static constexpr Types::U32 MAX_FIXUPS = 64;

    enum class Cond : Types::U32
    {
        Eq = 0, Ne = 1, Hs = 2, Lo = 3, Mi = 4, Pl = 5, Vs = 6, Vc = 7,
        Hi = 8, Ls = 9, Ge = 10, Lt = 11, Gt = 12, Le = 13, Al = 14, Nv = 15
    };

    enum class Shift : Types::U32
    {
        Lsl = 0, Lsr = 1, Asr = 2, Ror = 3
    };

    enum class Extend : Types::U32
    {
        Uxtb = 0, Uxth = 1, Uxtw = 2, Uxtx = 3, Sxtb = 4, Sxth = 5, Sxtw = 6, Sxtx = 7
    };

    enum class Size : Types::U32
    {
        Byte = 0, Half = 1, Word = 2, Double = 3
    };

    enum class PairMode : Types::U32
    {
        Post = 1, Offset = 2, Pre = 3
    };

    enum class FixupKind : Types::U8
    {
        Imm26 = 0, Imm19 = 1, Imm14 = 2, Adr = 3
    };

    struct Buffer
    {
        Types::U32* words;
        Types::U32 capacity;
        Types::U32 length;
        bool failed;
    };

    struct Label
    {
        Types::U32 position;
        bool bound;
        Types::U32 fixupCount;
        Types::U32 fixups[MAX_FIXUPS];
        FixupKind kinds[MAX_FIXUPS];
    };

    void Init(Buffer& buffer, Types::U32* words, Types::U32 capacity);
    void Emit(Buffer& buffer, Types::U32 word);
    bool Ok(const Buffer& buffer);

    void InitLabel(Label& label);
    void Bind(Buffer& buffer, Label& label);

    Cond Invert(Cond condition);

    void AddImm(Buffer& buffer, bool wide, bool flags, Types::U32 rd, Types::U32 rn, Types::U32 imm12, bool shifted);
    void SubImm(Buffer& buffer, bool wide, bool flags, Types::U32 rd, Types::U32 rn, Types::U32 imm12, bool shifted);
    void AddReg(Buffer& buffer, bool wide, bool flags, Types::U32 rd, Types::U32 rn, Types::U32 rm, Shift shift, Types::U32 amount);
    void SubReg(Buffer& buffer, bool wide, bool flags, Types::U32 rd, Types::U32 rn, Types::U32 rm, Shift shift, Types::U32 amount);
    void AddExt(Buffer& buffer, bool wide, bool flags, Types::U32 rd, Types::U32 rn, Types::U32 rm, Extend extend, Types::U32 amount);
    void Adc(Buffer& buffer, bool wide, bool flags, Types::U32 rd, Types::U32 rn, Types::U32 rm);
    void Sbc(Buffer& buffer, bool wide, bool flags, Types::U32 rd, Types::U32 rn, Types::U32 rm);

    void AndReg(Buffer& buffer, bool wide, bool flags, Types::U32 rd, Types::U32 rn, Types::U32 rm, Shift shift, Types::U32 amount);
    void BicReg(Buffer& buffer, bool wide, bool flags, Types::U32 rd, Types::U32 rn, Types::U32 rm, Shift shift, Types::U32 amount);
    void OrrReg(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm, Shift shift, Types::U32 amount);
    void OrnReg(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm, Shift shift, Types::U32 amount);
    void EorReg(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm, Shift shift, Types::U32 amount);
    void EonReg(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm, Shift shift, Types::U32 amount);
    void MovReg(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rm);

    void Movz(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 imm16, Types::U32 halfword);
    void Movn(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 imm16, Types::U32 halfword);
    void Movk(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 imm16, Types::U32 halfword);
    void MovImm32(Buffer& buffer, Types::U32 rd, Types::U32 value);
    void MovImm64(Buffer& buffer, Types::U32 rd, Types::U64 value);

    void ShiftVariable(Buffer& buffer, bool wide, Shift shift, Types::U32 rd, Types::U32 rn, Types::U32 rm);
    void Udiv(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm);
    void Sdiv(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm);

    void Sbfm(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 immr, Types::U32 imms);
    void Bfm(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 immr, Types::U32 imms);
    void Ubfm(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 immr, Types::U32 imms);
    void Extr(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm, Types::U32 lsb);
    void LslImm(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 amount);
    void LsrImm(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 amount);
    void AsrImm(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 amount);
    void RorImm(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 amount);
    void Ubfx(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 lsb, Types::U32 width);
    void Sbfx(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 lsb, Types::U32 width);
    void Bfi(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 lsb, Types::U32 width);

    void Csel(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm, Cond condition);
    void Csinc(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm, Cond condition);
    void Csinv(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm, Cond condition);
    void Csneg(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm, Cond condition);
    void Cset(Buffer& buffer, bool wide, Types::U32 rd, Cond condition);

    void Madd(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm, Types::U32 ra);
    void Msub(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm, Types::U32 ra);
    void Smaddl(Buffer& buffer, Types::U32 rd, Types::U32 rn, Types::U32 rm, Types::U32 ra);
    void Umaddl(Buffer& buffer, Types::U32 rd, Types::U32 rn, Types::U32 rm, Types::U32 ra);

    void Clz(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn);
    void Rbit(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn);
    void Rev(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn);
    void Rev16(Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn);

    void LoadImm(Buffer& buffer, Size size, Types::U32 rt, Types::U32 rn, Types::U32 offset);
    void StoreImm(Buffer& buffer, Size size, Types::U32 rt, Types::U32 rn, Types::U32 offset);
    void LoadSignedImm(Buffer& buffer, Size size, bool wide, Types::U32 rt, Types::U32 rn, Types::U32 offset);
    void LoadReg(Buffer& buffer, Size size, Types::U32 rt, Types::U32 rn, Types::U32 rm, Extend extend, bool scaled);
    void StoreReg(Buffer& buffer, Size size, Types::U32 rt, Types::U32 rn, Types::U32 rm, Extend extend, bool scaled);
    void LoadSignedReg(Buffer& buffer, Size size, bool wide, Types::U32 rt, Types::U32 rn, Types::U32 rm, Extend extend, bool scaled);
    void LoadPair(Buffer& buffer, bool wide, PairMode mode, Types::U32 rt, Types::U32 rt2, Types::U32 rn, Types::I32 offset);
    void StorePair(Buffer& buffer, bool wide, PairMode mode, Types::U32 rt, Types::U32 rt2, Types::U32 rn, Types::I32 offset);

    void B(Buffer& buffer, Label& label);
    void Bl(Buffer& buffer, Label& label);
    void BCond(Buffer& buffer, Cond condition, Label& label);
    void Cbz(Buffer& buffer, bool wide, Types::U32 rt, Label& label);
    void Cbnz(Buffer& buffer, bool wide, Types::U32 rt, Label& label);
    void Tbz(Buffer& buffer, Types::U32 rt, Types::U32 bit, Label& label);
    void Tbnz(Buffer& buffer, Types::U32 rt, Types::U32 bit, Label& label);
    void Adr(Buffer& buffer, Types::U32 rd, Label& label);
    void Br(Buffer& buffer, Types::U32 rn);
    void Blr(Buffer& buffer, Types::U32 rn);
    void Ret(Buffer& buffer, Types::U32 rn);

    void MrsNzcv(Buffer& buffer, Types::U32 rt);
    void MsrNzcv(Buffer& buffer, Types::U32 rt);
    void DmbInnerShareable(Buffer& buffer);
    void DsbInnerShareable(Buffer& buffer);
    void Isb(Buffer& buffer);
    void Nop(Buffer& buffer);
    void Brk(Buffer& buffer, Types::U32 imm16);

    void LoadAcquireExclusive(Buffer& buffer, Size size, Types::U32 rt, Types::U32 rn);
    void StoreReleaseExclusive(Buffer& buffer, Size size, Types::U32 rs, Types::U32 rt, Types::U32 rn);
    void CompareSwapAcquireRelease(Buffer& buffer, Size size, Types::U32 rs, Types::U32 rt, Types::U32 rn);
}
