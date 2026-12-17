#include "Decoder.hpp"

static constexpr Types::U8 REG_ZERO = 31;
static constexpr Types::U8 REG_LINK = 30;
static constexpr Types::U8 REG_PAC_HINT_DST = 17;
static constexpr Types::U8 REG_PAC_HINT_SRC = 16;

static constexpr Types::I64 MODIFIER_ZERO = 0;
static constexpr Types::I64 MODIFIER_SP = 1;

static constexpr Types::U32 TOP_LEVEL_SLOTS = 16;

static constexpr Types::U32 SYSREG_OP0_SHIFT = 14;
static constexpr Types::U32 SYSREG_OP1_SHIFT = 11;
static constexpr Types::U32 SYSREG_CRN_SHIFT = 7;
static constexpr Types::U32 SYSREG_CRM_SHIFT = 3;

static constexpr Types::U32 LS_STORE = 0;
static constexpr Types::U32 LS_LOAD = 1;
static constexpr Types::U32 LS_LOAD_SIGNED = 2;
static constexpr Types::U32 LS_PREFETCH = 3;
static constexpr Types::U32 LS_INVALID = 4;

static constexpr Types::U32 FP_SCALE_INVALID = 0xFFu;

using DecodeFunction = void (*)(Types::U32, Decoder::Instruction&);

static inline Types::U32 Bits(Types::U32 raw, Types::U32 hi, Types::U32 lo)
{
    return (raw >> lo) & ((Types::U32(1) << (hi - lo + 1)) - 1u);
}

static inline Types::U32 Bit(Types::U32 raw, Types::U32 index)
{
    return (raw >> index) & 1u;
}

static inline Types::I64 SignExtend(Types::U64 value, Types::U32 width)
{
    const Types::U64 widthMask = (Types::U64(1) << width) - 1u;
    const Types::U64 signMask = Types::U64(1) << (width - 1);

    value &= widthMask;

    return static_cast<Types::I64>((value ^ signMask) - signMask);
}

static inline Types::U32 HighestSetBit(Types::U32 value)
{
    return 31u - static_cast<Types::U32>(__builtin_clz(value));
}

static inline Types::U32 PackSysReg(Types::U32 op0, Types::U32 op1, Types::U32 crn, Types::U32 crm, Types::U32 op2)
{
    return (op0 << SYSREG_OP0_SHIFT) | (op1 << SYSREG_OP1_SHIFT) | (crn << SYSREG_CRN_SHIFT) | (crm << SYSREG_CRM_SHIFT) | op2;
}

static bool DecodeBitMask(Types::U32 n, Types::U32 immr, Types::U32 imms, bool is64Bit, Types::U64& result)
{
    if (!is64Bit && n != 0) return false;

    const Types::U32 combined = (n << 6) | (imms ^ 0x3Fu);
    if (combined == 0) return false;

    const Types::U32 length = HighestSetBit(combined);
    if (length < 1) return false;

    const Types::U32 esize = Types::U32(1) << length;
    const Types::U32 levels = esize - 1u;
    const Types::U32 s = imms & levels;
    const Types::U32 r = immr & levels;
    if (s == levels) return false;

    const Types::U64 elementMask = (esize == 64) ? ~Types::U64(0) : ((Types::U64(1) << esize) - 1u);
    const Types::U64 element = (s == 63) ? ~Types::U64(0) : ((Types::U64(1) << (s + 1u)) - 1u);
    const Types::U64 rotated = (r == 0) ? element : (((element >> r) | (element << (esize - r))) & elementMask);

    Types::U64 expanded = 0;
    for (Types::U32 offset = 0; offset < 64; offset += esize)
    {
        expanded |= rotated << offset;
    }

    if (!is64Bit) expanded &= 0xFFFFFFFFull;

    result = expanded;
    return true;
}

static void ResetInstruction(Types::U32 raw, Decoder::Instruction& out)
{
    out.raw = raw;
    out.op = Decoder::Op::Unknown;
    out.group = Decoder::Group::Unknown;
    out.rd = 0;
    out.rn = 0;
    out.rm = 0;
    out.ra = 0;
    out.rt2 = 0;
    out.immediate = 0;
    out.shiftAmount = 0;
    out.shiftType = Decoder::ShiftType::Lsl;
    out.extendType = Decoder::ExtendType::Uxtb;
    out.indexMode = Decoder::IndexMode::Offset;
    out.condition = 0;
    out.nzcv = 0;
    out.accessSize = 0;
    out.is64Bit = false;
    out.isSigned = false;
    out.setsFlags = false;
    out.acquire = false;
    out.release = false;
    out.sysRegEncoding = 0;
    out.elementSize = 0;
    out.elementCount = 0;
    out.index = 0;
    out.index2 = 0;
}

static void SetCommonRegisters(Types::U32 raw, Decoder::Instruction& out)
{
    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.rm = static_cast<Types::U8>(Bits(raw, 20, 16));
}

static void DecodePcRelative(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 immLo = Bits(raw, 30, 29);
    const Types::U32 immHi = Bits(raw, 23, 5);
    const Types::I64 offset = SignExtend((Types::U64(immHi) << 2) | immLo, 21);

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.is64Bit = true;

    if (Bit(raw, 31) != 0)
    {
        out.op = Decoder::Op::Adrp;
        out.immediate = offset << 12;
        return;
    }

    out.op = Decoder::Op::Adr;
    out.immediate = offset;
}

static void DecodeAddSubImmediate(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 isSub = Bit(raw, 30);
    const Types::U32 setsFlags = Bit(raw, 29);
    const Types::U32 shift = Bit(raw, 22);
    const Types::U32 imm12 = Bits(raw, 21, 10);

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.is64Bit = Bit(raw, 31) != 0;
    out.setsFlags = setsFlags != 0;
    out.shiftType = Decoder::ShiftType::Lsl;
    out.shiftAmount = static_cast<Types::U8>(shift ? 12 : 0);
    out.immediate = static_cast<Types::I64>(shift ? (Types::U64(imm12) << 12) : Types::U64(imm12));

    static const Decoder::Op ADD_SUB_IMM_OPS[4] =
    {
        Decoder::Op::AddImm,
        Decoder::Op::AddsImm,
        Decoder::Op::SubImm,
        Decoder::Op::SubsImm
    };

    out.op = ADD_SUB_IMM_OPS[(isSub << 1) | setsFlags];
}

static void DecodeAddSubImmediateTags(Types::U32 raw, Decoder::Instruction& out)
{
    out.group = Decoder::Group::MemoryTagging;

    if (Bit(raw, 31) == 0) return;
    if (Bit(raw, 29) != 0) return;
    if (Bit(raw, 22) != 0) return;
    if (Bits(raw, 15, 14) != 0) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.is64Bit = true;
    out.immediate = static_cast<Types::I64>(Types::U64(Bits(raw, 21, 16)) << 4);
    out.shiftAmount = static_cast<Types::U8>(Bits(raw, 13, 10));
    out.op = Bit(raw, 30) ? Decoder::Op::Subg : Decoder::Op::Addg;
}

static void DecodeLogicalImmediate(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opc = Bits(raw, 30, 29);
    const Types::U32 n = Bit(raw, 22);
    const Types::U32 immr = Bits(raw, 21, 16);
    const Types::U32 imms = Bits(raw, 15, 10);
    const bool is64Bit = Bit(raw, 31) != 0;

    Types::U64 mask = 0;
    if (!DecodeBitMask(n, immr, imms, is64Bit, mask)) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.is64Bit = is64Bit;
    out.immediate = static_cast<Types::I64>(mask);
    out.setsFlags = opc == 3;

    static const Decoder::Op LOGICAL_IMM_OPS[4] =
    {
        Decoder::Op::AndImm,
        Decoder::Op::OrrImm,
        Decoder::Op::EorImm,
        Decoder::Op::AndsImm
    };

    out.op = LOGICAL_IMM_OPS[opc];
}

static void DecodeMoveWide(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opc = Bits(raw, 30, 29);
    const Types::U32 hw = Bits(raw, 22, 21);
    const Types::U32 imm16 = Bits(raw, 20, 5);
    const bool is64Bit = Bit(raw, 31) != 0;

    if (opc == 1) return;
    if (!is64Bit && hw > 1) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.is64Bit = is64Bit;
    out.shiftAmount = static_cast<Types::U8>(hw * 16u);
    out.immediate = static_cast<Types::I64>(imm16);

    if (opc == 0) out.op = Decoder::Op::Movn;
    if (opc == 2) out.op = Decoder::Op::Movz;
    if (opc == 3) out.op = Decoder::Op::Movk;
}

static void DecodeBitfield(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opc = Bits(raw, 30, 29);
    const Types::U32 n = Bit(raw, 22);
    const Types::U32 immr = Bits(raw, 21, 16);
    const Types::U32 imms = Bits(raw, 15, 10);
    const bool is64Bit = Bit(raw, 31) != 0;

    if (opc == 3) return;
    if (n != (is64Bit ? 1u : 0u)) return;
    if (!is64Bit && (immr > 31 || imms > 31)) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.is64Bit = is64Bit;
    out.immediate = static_cast<Types::I64>(immr);
    out.shiftAmount = static_cast<Types::U8>(imms);
    out.isSigned = opc == 0;

    if (opc == 0) out.op = Decoder::Op::Sbfm;
    if (opc == 1) out.op = Decoder::Op::Bfm;
    if (opc == 2) out.op = Decoder::Op::Ubfm;
}

static void DecodeExtract(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 imms = Bits(raw, 15, 10);
    const bool is64Bit = Bit(raw, 31) != 0;

    if (Bits(raw, 30, 29) != 0) return;
    if (Bit(raw, 21) != 0) return;
    if (Bit(raw, 22) != (is64Bit ? 1u : 0u)) return;
    if (!is64Bit && imms > 31) return;

    SetCommonRegisters(raw, out);
    out.is64Bit = is64Bit;
    out.immediate = static_cast<Types::I64>(imms);
    out.shiftAmount = static_cast<Types::U8>(imms);
    out.op = Decoder::Op::Extr;
}

static void DecodeDataProcessingImmediate(Types::U32 raw, Decoder::Instruction& out)
{
    out.group = Decoder::Group::DataProcessingImmediate;

    switch (Bits(raw, 25, 23))
    {
        case 0:
        case 1: DecodePcRelative(raw, out); return;
        case 2: DecodeAddSubImmediate(raw, out); return;
        case 3: DecodeAddSubImmediateTags(raw, out); return;
        case 4: DecodeLogicalImmediate(raw, out); return;
        case 5: DecodeMoveWide(raw, out); return;
        case 6: DecodeBitfield(raw, out); return;
        default: DecodeExtract(raw, out); return;
    }
}

static void DecodeCompareAndBranch(Types::U32 raw, Decoder::Instruction& out)
{
    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.is64Bit = Bit(raw, 31) != 0;
    out.immediate = SignExtend(Bits(raw, 23, 5), 19) << 2;
    out.op = Bit(raw, 24) ? Decoder::Op::Cbnz : Decoder::Op::Cbz;
}

static void DecodeTestAndBranch(Types::U32 raw, Decoder::Instruction& out)
{
    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.is64Bit = Bit(raw, 31) != 0;
    out.shiftAmount = static_cast<Types::U8>((Bit(raw, 31) << 5) | Bits(raw, 23, 19));
    out.immediate = SignExtend(Bits(raw, 18, 5), 14) << 2;
    out.op = Bit(raw, 24) ? Decoder::Op::Tbnz : Decoder::Op::Tbz;
}

static void DecodeExceptionGeneration(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opc = Bits(raw, 23, 21);
    const Types::U32 ll = Bits(raw, 1, 0);

    if (Bits(raw, 4, 2) != 0) return;

    out.immediate = static_cast<Types::I64>(Bits(raw, 20, 5));

    if (opc == 0)
    {
        if (ll == 1) out.op = Decoder::Op::Svc;
        if (ll == 2) out.op = Decoder::Op::Hvc;
        if (ll == 3) out.op = Decoder::Op::Smc;
        return;
    }

    if (opc == 1 && ll == 0) out.op = Decoder::Op::Brk;
    if (opc == 2 && ll == 0) out.op = Decoder::Op::Hlt;
}

static void DecodeHint(Types::U32 raw, Decoder::Instruction& out)
{
    if (Bits(raw, 18, 16) != 3) return;
    if (Bits(raw, 4, 0) != REG_ZERO) return;

    const Types::U32 hint = (Bits(raw, 11, 8) << 3) | Bits(raw, 7, 5);

    switch (hint)
    {
        case 0: out.op = Decoder::Op::Nop; return;
        case 1: out.op = Decoder::Op::Yield; return;
        case 2: out.op = Decoder::Op::Wfe; return;
        case 3: out.op = Decoder::Op::Wfi; return;
        case 4: out.op = Decoder::Op::Sev; return;
        case 5: out.op = Decoder::Op::Sevl; return;
        case 7:
            out.op = Decoder::Op::Xpaci;
            out.rd = REG_LINK;
            out.rn = REG_LINK;
            return;
        default: break;
    }

    if (hint >= 8 && hint <= 15 && (hint & 1u) == 0)
    {
        out.rd = REG_PAC_HINT_DST;
        out.rn = REG_PAC_HINT_SRC;
        out.immediate = MODIFIER_ZERO;

        if (hint == 8) out.op = Decoder::Op::Pacia;
        if (hint == 10) out.op = Decoder::Op::Pacib;
        if (hint == 12) out.op = Decoder::Op::Autia;
        if (hint == 14) out.op = Decoder::Op::Autib;

        if (out.op != Decoder::Op::Unknown) return;
    }

    if (hint >= 24 && hint <= 31)
    {
        static const Decoder::Op PAC_HINT_OPS[4] =
        {
            Decoder::Op::Pacia,
            Decoder::Op::Pacib,
            Decoder::Op::Autia,
            Decoder::Op::Autib
        };

        out.op = PAC_HINT_OPS[(hint - 24) >> 1];
        out.rd = REG_LINK;
        out.rn = REG_ZERO;
        out.is64Bit = true;
        out.immediate = (hint & 1u) ? MODIFIER_SP : MODIFIER_ZERO;
        return;
    }

    if (hint >= 32 && hint <= 39 && (hint & 1u) == 0)
    {
        out.op = Decoder::Op::BtiHint;
        out.immediate = static_cast<Types::I64>((hint - 32) >> 1);
        return;
    }

    out.op = Decoder::Op::Nop;
}

static void DecodeBarrier(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 crm = Bits(raw, 11, 8);
    const Types::U32 op2 = Bits(raw, 7, 5);

    if (Bits(raw, 18, 16) != 3) return;
    if (Bits(raw, 4, 0) != REG_ZERO) return;

    out.immediate = static_cast<Types::I64>(crm);

    if (op2 == 2) out.op = Decoder::Op::Clrex;
    if (op2 == 4) out.op = Decoder::Op::Dsb;
    if (op2 == 5) out.op = Decoder::Op::Dmb;
    if (op2 == 6) out.op = Decoder::Op::Isb;
    if (op2 == 7 && crm == 0) out.op = Decoder::Op::Sb;
}

static void DecodeSystem(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 l = Bit(raw, 21);
    const Types::U32 op0 = Bits(raw, 20, 19);
    const Types::U32 op1 = Bits(raw, 18, 16);
    const Types::U32 crn = Bits(raw, 15, 12);
    const Types::U32 crm = Bits(raw, 11, 8);
    const Types::U32 op2 = Bits(raw, 7, 5);

    out.group = Decoder::Group::System;
    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.sysRegEncoding = PackSysReg(op0, op1, crn, crm, op2);
    out.is64Bit = true;

    if (op0 == 0)
    {
        if (l != 0) return;
        if (crn == 2) { DecodeHint(raw, out); return; }
        if (crn == 3) { DecodeBarrier(raw, out); return; }
        if (crn == 4)
        {
            if (Bits(raw, 4, 0) != REG_ZERO) return;
            out.op = Decoder::Op::MsrImm;
            out.immediate = static_cast<Types::I64>(crm);
            return;
        }
        return;
    }

    if (op0 == 1)
    {
        out.op = l ? Decoder::Op::Sysl : Decoder::Op::Sys;
        return;
    }

    out.op = l ? Decoder::Op::Mrs : Decoder::Op::Msr;
}

static void DecodeBranchRegister(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opc = Bits(raw, 24, 21);
    const Types::U32 op2 = Bits(raw, 20, 16);
    const Types::U32 op3 = Bits(raw, 15, 10);
    const Types::U32 op4 = Bits(raw, 4, 0);

    if (op2 != 31) return;

    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.rm = REG_ZERO;
    out.is64Bit = true;

    if (op3 != 0 && op3 != 2 && op3 != 3) return;

    if (opc == 8 || opc == 9)
    {
        if (op3 != 2 && op3 != 3) return;
        out.rm = static_cast<Types::U8>(op4);

        if (opc == 8) out.op = (op3 == 2) ? Decoder::Op::Braa : Decoder::Op::Brab;
        if (opc == 9) out.op = (op3 == 2) ? Decoder::Op::Blraa : Decoder::Op::Blrab;
        return;
    }

    if (op3 == 0 && op4 != 0) return;
    if (op3 != 0 && op4 != REG_ZERO) return;

    if (opc == 0)
    {
        if (op3 == 0) out.op = Decoder::Op::Br;
        if (op3 == 2) out.op = Decoder::Op::Braa;
        if (op3 == 3) out.op = Decoder::Op::Brab;
        return;
    }

    if (opc == 1)
    {
        if (op3 == 0) out.op = Decoder::Op::Blr;
        if (op3 == 2) out.op = Decoder::Op::Blraa;
        if (op3 == 3) out.op = Decoder::Op::Blrab;
        return;
    }

    if (opc == 2)
    {
        if (op3 == 0) out.op = Decoder::Op::Ret;
        if (op3 != 0 && out.rn != REG_ZERO) return;
        if (op3 == 2) { out.op = Decoder::Op::Retaa; out.rn = REG_LINK; }
        if (op3 == 3) { out.op = Decoder::Op::Retab; out.rn = REG_LINK; }
        return;
    }

    if (opc == 4)
    {
        if (out.rn != REG_ZERO) return;
        if (op3 == 0) out.op = Decoder::Op::Eret;
        if (op3 == 2) out.op = Decoder::Op::Eretaa;
        if (op3 == 3) out.op = Decoder::Op::Eretab;
        out.rn = REG_LINK;
        return;
    }
}

static void DecodeBranchSystem(Types::U32 raw, Decoder::Instruction& out)
{
    out.group = Decoder::Group::Branch;

    if ((raw & 0x7C000000u) == 0x14000000u)
    {
        out.immediate = SignExtend(Bits(raw, 25, 0), 26) << 2;
        out.is64Bit = true;
        out.op = Bit(raw, 31) ? Decoder::Op::Bl : Decoder::Op::B;
        return;
    }

    if ((raw & 0x7E000000u) == 0x34000000u)
    {
        DecodeCompareAndBranch(raw, out);
        return;
    }

    if ((raw & 0x7E000000u) == 0x36000000u)
    {
        DecodeTestAndBranch(raw, out);
        return;
    }

    if ((raw & 0xFE000000u) == 0x54000000u)
    {
        if (Bit(raw, 4) != 0) return;
        if (Bit(raw, 24) != 0) return;
        out.condition = static_cast<Types::U8>(Bits(raw, 3, 0));
        out.immediate = SignExtend(Bits(raw, 23, 5), 19) << 2;
        out.is64Bit = true;
        out.op = Decoder::Op::BCond;
        return;
    }

    if ((raw & 0xFF000000u) == 0xD4000000u)
    {
        out.group = Decoder::Group::System;
        DecodeExceptionGeneration(raw, out);
        return;
    }

    if ((raw & 0xFFC00000u) == 0xD5000000u)
    {
        DecodeSystem(raw, out);
        return;
    }

    if ((raw & 0xFE000000u) == 0xD6000000u)
    {
        DecodeBranchRegister(raw, out);
        return;
    }
}

static Types::U32 ClassifyLoadStore(Types::U32 size, Types::U32 opc, Decoder::Instruction& out)
{
    out.accessSize = static_cast<Types::U8>(1u << size);

    if (opc == 0)
    {
        out.is64Bit = size == 3;
        return LS_STORE;
    }

    if (opc == 1)
    {
        out.is64Bit = size == 3;
        return LS_LOAD;
    }

    if (size == 3)
    {
        if (opc == 2) return LS_PREFETCH;
        return LS_INVALID;
    }

    if (size == 2 && opc == 3) return LS_INVALID;

    out.isSigned = true;
    out.is64Bit = opc == 2;
    return LS_LOAD_SIGNED;
}

static void SetScaledLoadStoreOp(Types::U32 kind, Decoder::Instruction& out)
{
    if (kind == LS_STORE) out.op = Decoder::Op::StrImm;
    if (kind == LS_LOAD) out.op = Decoder::Op::LdrImm;
    if (kind == LS_LOAD_SIGNED) out.op = Decoder::Op::LdrsImm;
    if (kind == LS_PREFETCH) out.op = Decoder::Op::Prfm;
}

static void SetUnscaledLoadStoreOp(Types::U32 kind, Decoder::Instruction& out)
{
    if (kind == LS_PREFETCH)
    {
        out.op = Decoder::Op::Prfm;
        return;
    }

    if (kind == LS_STORE)
    {
        out.op = (out.accessSize == 1) ? Decoder::Op::Sturb : Decoder::Op::Stur;
        return;
    }

    if (kind == LS_LOAD_SIGNED && out.accessSize == 4)
    {
        out.op = Decoder::Op::Ldursw;
        return;
    }

    if (kind == LS_LOAD_SIGNED)
    {
        out.op = Decoder::Op::LdrsImm;
        return;
    }

    if (kind == LS_LOAD)
    {
        out.op = (out.accessSize == 1) ? Decoder::Op::Ldurb : Decoder::Op::Ldur;
    }
}

static void SetUnprivilegedLoadStoreOp(Types::U32 kind, Decoder::Instruction& out)
{
    if (kind == LS_STORE)
    {
        if (out.accessSize == 1) out.op = Decoder::Op::Sttrb;
        if (out.accessSize == 2) out.op = Decoder::Op::Sttrh;
        if (out.accessSize >= 4) out.op = Decoder::Op::Sttr;
        return;
    }

    if (kind == LS_LOAD)
    {
        if (out.accessSize == 1) out.op = Decoder::Op::Ldtrb;
        if (out.accessSize == 2) out.op = Decoder::Op::Ldtrh;
        if (out.accessSize >= 4) out.op = Decoder::Op::Ldtr;
        return;
    }

    if (kind != LS_LOAD_SIGNED) return;

    if (out.accessSize == 1) out.op = Decoder::Op::Ldtrsb;
    if (out.accessSize == 2) out.op = Decoder::Op::Ldtrsh;
    if (out.accessSize == 4) out.op = Decoder::Op::Ldtrsw;
}

static void DecodeAtomicMemory(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 size = Bits(raw, 31, 30);
    const Types::U32 acquire = Bit(raw, 23);
    const Types::U32 release = Bit(raw, 22);
    const Types::U32 o3 = Bit(raw, 15);
    const Types::U32 opc = Bits(raw, 14, 12);

    SetCommonRegisters(raw, out);
    out.accessSize = static_cast<Types::U8>(1u << size);
    out.is64Bit = size == 3;
    out.acquire = acquire != 0;
    out.release = release != 0;
    out.indexMode = Decoder::IndexMode::Offset;

    if (o3 == 0)
    {
        static const Decoder::Op ATOMIC_OPS[8] =
        {
            Decoder::Op::LdAdd,
            Decoder::Op::LdClr,
            Decoder::Op::LdEor,
            Decoder::Op::LdSet,
            Decoder::Op::LdSmax,
            Decoder::Op::LdSmin,
            Decoder::Op::LdUmax,
            Decoder::Op::LdUmin
        };

        out.op = ATOMIC_OPS[opc];
        out.isSigned = opc == 4 || opc == 5;
        return;
    }

    if (opc == 0)
    {
        out.op = Decoder::Op::Swp;
        return;
    }

    if (opc == 4 && acquire != 0 && release == 0 && out.rm == REG_ZERO)
    {
        out.op = Decoder::Op::Ldapr;
        out.acquire = true;
    }
}

static void DecodeLoadStorePac(Types::U32 raw, Decoder::Instruction& out)
{
    if (Bits(raw, 31, 30) != 3) return;

    const Types::U32 imm9 = Bits(raw, 20, 12);
    const Types::U32 signBit = Bit(raw, 22);

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.accessSize = 8;
    out.is64Bit = true;
    out.immediate = SignExtend((Types::U64(signBit) << 9) | imm9, 10) << 3;
    out.indexMode = Bit(raw, 11) ? Decoder::IndexMode::PreIndex : Decoder::IndexMode::Offset;
    out.op = Bit(raw, 23) ? Decoder::Op::Ldrab : Decoder::Op::Ldraa;
}

static void DecodeLoadStoreRegisterOffset(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 size = Bits(raw, 31, 30);
    const Types::U32 opc = Bits(raw, 23, 22);
    const Types::U32 option = Bits(raw, 15, 13);

    if ((option & 2u) == 0) return;

    const Types::U32 kind = ClassifyLoadStore(size, opc, out);
    if (kind == LS_INVALID) return;

    SetCommonRegisters(raw, out);
    out.extendType = static_cast<Decoder::ExtendType>(option);
    out.shiftAmount = static_cast<Types::U8>(Bit(raw, 12) ? size : 0u);
    out.indexMode = Decoder::IndexMode::RegisterOffset;

    if (kind == LS_STORE) out.op = Decoder::Op::StrReg;
    if (kind == LS_LOAD) out.op = Decoder::Op::LdrReg;
    if (kind == LS_LOAD_SIGNED) out.op = Decoder::Op::LdrsReg;
    if (kind == LS_PREFETCH) out.op = Decoder::Op::Prfm;
}

static void DecodeLoadStoreRegister(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 size = Bits(raw, 31, 30);
    const Types::U32 opc = Bits(raw, 23, 22);

    if (Bit(raw, 24) != 0)
    {
        const Types::U32 kind = ClassifyLoadStore(size, opc, out);
        if (kind == LS_INVALID) return;

        out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
        out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
        out.immediate = static_cast<Types::I64>(Types::U64(Bits(raw, 21, 10)) << size);
        out.indexMode = Decoder::IndexMode::Offset;
        SetScaledLoadStoreOp(kind, out);
        return;
    }

    const Types::U32 mode = Bits(raw, 11, 10);

    if (Bit(raw, 21) != 0)
    {
        if (mode == 0) { DecodeAtomicMemory(raw, out); return; }
        if (mode == 2) { DecodeLoadStoreRegisterOffset(raw, out); return; }
        DecodeLoadStorePac(raw, out);
        return;
    }

    const Types::U32 kind = ClassifyLoadStore(size, opc, out);
    if (kind == LS_INVALID) return;
    if (kind == LS_PREFETCH && mode != 0) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.immediate = SignExtend(Bits(raw, 20, 12), 9);

    if (mode == 1)
    {
        out.indexMode = Decoder::IndexMode::PostIndex;
        SetScaledLoadStoreOp(kind, out);
        return;
    }

    if (mode == 3)
    {
        out.indexMode = Decoder::IndexMode::PreIndex;
        SetScaledLoadStoreOp(kind, out);
        return;
    }

    if (mode == 2)
    {
        out.indexMode = Decoder::IndexMode::Unscaled;
        SetUnprivilegedLoadStoreOp(kind, out);
        return;
    }

    out.indexMode = Decoder::IndexMode::Unscaled;
    SetUnscaledLoadStoreOp(kind, out);
}

static void DecodeLoadStorePair(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opc = Bits(raw, 31, 30);
    const Types::U32 mode = Bits(raw, 24, 23);
    const Types::U32 isLoad = Bit(raw, 22);

    if (opc == 3) return;

    if (opc == 1 && isLoad == 0)
    {
        out.group = Decoder::Group::MemoryTagging;
        return;
    }

    if (opc == 1 && mode == 0) return;

    const Types::U32 scale = (opc == 2) ? 3u : 2u;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.rt2 = static_cast<Types::U8>(Bits(raw, 14, 10));
    out.immediate = SignExtend(Bits(raw, 21, 15), 7) << scale;
    out.accessSize = static_cast<Types::U8>(1u << scale);
    out.is64Bit = opc != 0;
    out.isSigned = opc == 1;

    if (mode == 1) out.indexMode = Decoder::IndexMode::PostIndex;
    if (mode == 3) out.indexMode = Decoder::IndexMode::PreIndex;

    if (isLoad == 0)
    {
        out.op = Decoder::Op::Stp;
        return;
    }

    out.op = (opc == 1) ? Decoder::Op::Ldpsw : Decoder::Op::Ldp;
}

static void DecodeLoadLiteral(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opc = Bits(raw, 31, 30);

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.immediate = SignExtend(Bits(raw, 23, 5), 19) << 2;
    out.indexMode = Decoder::IndexMode::Literal;

    if (opc == 0)
    {
        out.accessSize = 4;
        out.op = Decoder::Op::LdrLiteral;
        return;
    }

    if (opc == 1)
    {
        out.accessSize = 8;
        out.is64Bit = true;
        out.op = Decoder::Op::LdrLiteral;
        return;
    }

    if (opc == 2)
    {
        out.accessSize = 4;
        out.is64Bit = true;
        out.isSigned = true;
        out.op = Decoder::Op::LdrswLiteral;
        return;
    }

    out.accessSize = 8;
    out.op = Decoder::Op::Prfm;
}

static void DecodeLoadStoreExclusive(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 size = Bits(raw, 31, 30);
    const Types::U32 o2 = Bit(raw, 23);
    const Types::U32 isLoad = Bit(raw, 22);
    const Types::U32 o1 = Bit(raw, 21);
    const Types::U32 o0 = Bit(raw, 15);

    SetCommonRegisters(raw, out);
    out.rt2 = static_cast<Types::U8>(Bits(raw, 14, 10));
    out.accessSize = static_cast<Types::U8>(1u << size);
    out.is64Bit = size == 3;

    if (o2 == 0 && o1 == 0)
    {
        out.acquire = isLoad != 0 && o0 != 0;
        out.release = isLoad == 0 && o0 != 0;

        if (isLoad != 0) out.op = o0 ? Decoder::Op::Ldaxr : Decoder::Op::Ldxr;
        if (isLoad == 0) out.op = o0 ? Decoder::Op::Stlxr : Decoder::Op::Stxr;
        return;
    }

    if (o2 == 0 && o1 != 0)
    {
        out.accessSize = Bit(raw, 30) ? 8 : 4;
        out.is64Bit = Bit(raw, 30) != 0;

        if (Bit(raw, 31) != 0)
        {
            out.acquire = isLoad != 0 && o0 != 0;
            out.release = isLoad == 0 && o0 != 0;
            out.op = isLoad ? Decoder::Op::Ldxp : Decoder::Op::Stxp;
            return;
        }

        if (Bits(raw, 14, 10) != REG_ZERO) return;
        if ((out.rm & 1u) != 0 || (out.rd & 1u) != 0) return;

        out.acquire = isLoad != 0;
        out.release = o0 != 0;
        out.op = Decoder::Op::Casp;
        return;
    }

    if (o1 == 0)
    {
        if (Bits(raw, 20, 16) != REG_ZERO) return;
        if (Bits(raw, 14, 10) != REG_ZERO) return;
        if (o0 == 0) return;

        if (isLoad != 0)
        {
            out.acquire = true;
            out.op = Decoder::Op::Ldar;
            return;
        }

        out.release = true;
        out.op = Decoder::Op::Stlr;
        return;
    }

    if (Bits(raw, 14, 10) != REG_ZERO) return;

    out.acquire = isLoad != 0;
    out.release = o0 != 0;
    out.op = Decoder::Op::Cas;
}

static void DecodeLoadStoreOrdered(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 size = Bits(raw, 31, 30);
    const Types::U32 opc = Bits(raw, 23, 22);

    if (Bits(raw, 11, 10) != 0) return;

    const Types::U32 kind = ClassifyLoadStore(size, opc, out);
    if (kind == LS_INVALID) return;
    if (kind == LS_PREFETCH) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.immediate = SignExtend(Bits(raw, 20, 12), 9);
    out.indexMode = Decoder::IndexMode::Unscaled;

    if (kind == LS_STORE)
    {
        out.release = true;
        out.op = Decoder::Op::Stlr;
        return;
    }

    out.acquire = true;
    out.op = (kind == LS_LOAD_SIGNED) ? Decoder::Op::LdrsImm : Decoder::Op::Ldapr;
}

static Types::U32 FpAccessScale(Types::U32 size, Types::U32 opc)
{
    if ((opc & 2u) != 0)
    {
        if (size != 0) return FP_SCALE_INVALID;
        return 4;
    }

    return size;
}

static void DecodeLoadStoreFpPair(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opc = Bits(raw, 31, 30);
    const Types::U32 mode = Bits(raw, 24, 23);
    const Types::U32 isLoad = Bit(raw, 22);

    if (opc == 3) return;

    const Types::U32 scale = opc + 2u;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.rt2 = static_cast<Types::U8>(Bits(raw, 14, 10));
    out.immediate = SignExtend(Bits(raw, 21, 15), 7) << scale;
    out.accessSize = static_cast<Types::U8>(1u << scale);
    out.is64Bit = scale >= 3;

    if (mode == 1) out.indexMode = Decoder::IndexMode::PostIndex;
    if (mode == 3) out.indexMode = Decoder::IndexMode::PreIndex;

    out.op = isLoad ? Decoder::Op::FpLdp : Decoder::Op::FpStp;
}

static void DecodeLoadStoreFpRegister(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 size = Bits(raw, 31, 30);
    const Types::U32 opc = Bits(raw, 23, 22);
    const Types::U32 scale = FpAccessScale(size, opc);

    if (scale == FP_SCALE_INVALID) return;

    const bool isLoad = (opc & 1u) != 0;
    const Decoder::Op op = isLoad ? Decoder::Op::FpLdr : Decoder::Op::FpStr;

    out.accessSize = static_cast<Types::U8>(1u << scale);
    out.is64Bit = scale >= 3;
    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));

    if (Bit(raw, 24) != 0)
    {
        out.immediate = static_cast<Types::I64>(Types::U64(Bits(raw, 21, 10)) << scale);
        out.indexMode = Decoder::IndexMode::Offset;
        out.op = op;
        return;
    }

    const Types::U32 mode = Bits(raw, 11, 10);

    if (Bit(raw, 21) != 0)
    {
        if (mode != 2) return;

        const Types::U32 option = Bits(raw, 15, 13);
        if ((option & 2u) == 0) return;

        out.rm = static_cast<Types::U8>(Bits(raw, 20, 16));
        out.extendType = static_cast<Decoder::ExtendType>(option);
        out.shiftAmount = static_cast<Types::U8>(Bit(raw, 12) ? scale : 0u);
        out.indexMode = Decoder::IndexMode::RegisterOffset;
        out.op = op;
        return;
    }

    if (mode == 2) return;

    out.immediate = SignExtend(Bits(raw, 20, 12), 9);

    if (mode == 0) out.indexMode = Decoder::IndexMode::Unscaled;
    if (mode == 1) out.indexMode = Decoder::IndexMode::PostIndex;
    if (mode == 3) out.indexMode = Decoder::IndexMode::PreIndex;

    out.op = op;
}

static void DecodeLoadLiteralFp(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opc = Bits(raw, 31, 30);

    if (opc == 3) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.immediate = SignExtend(Bits(raw, 23, 5), 19) << 2;
    out.indexMode = Decoder::IndexMode::Literal;
    out.accessSize = static_cast<Types::U8>(1u << (opc + 2u));
    out.is64Bit = opc >= 1;
    out.op = Decoder::Op::FpLdrLiteral;
}

static void DecodeSimdLoadStoreStructures(Types::U32 raw, Decoder::Instruction& out);

static void DecodeLoadStore(Types::U32 raw, Decoder::Instruction& out)
{
    const bool isVector = Bit(raw, 26) != 0;

    out.group = isVector ? Decoder::Group::SimdFp : Decoder::Group::LoadStore;

    switch (Bits(raw, 29, 28))
    {
        case 0:
        {
            if (isVector)
            {
                DecodeSimdLoadStoreStructures(raw, out);
                return;
            }

            if (Bits(raw, 25, 24) != 0) return;
            DecodeLoadStoreExclusive(raw, out);
            return;
        }
        case 1:
        {
            if (Bit(raw, 24) == 0)
            {
                if (isVector) DecodeLoadLiteralFp(raw, out);
                if (!isVector) DecodeLoadLiteral(raw, out);
                return;
            }

            if (isVector) return;

            if (Bit(raw, 21) == 0)
            {
                DecodeLoadStoreOrdered(raw, out);
                return;
            }

            if (Bits(raw, 31, 30) == 3) out.group = Decoder::Group::MemoryTagging;
            return;
        }
        case 2:
        {
            if (isVector) DecodeLoadStoreFpPair(raw, out);
            if (!isVector) DecodeLoadStorePair(raw, out);
            return;
        }
        default:
        {
            if (isVector) DecodeLoadStoreFpRegister(raw, out);
            if (!isVector) DecodeLoadStoreRegister(raw, out);
            return;
        }
    }
}

static void DecodeLogicalShiftedRegister(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opc = Bits(raw, 30, 29);
    const Types::U32 shift = Bits(raw, 23, 22);
    const Types::U32 n = Bit(raw, 21);
    const Types::U32 imm6 = Bits(raw, 15, 10);
    const bool is64Bit = Bit(raw, 31) != 0;

    if (!is64Bit && imm6 > 31) return;

    SetCommonRegisters(raw, out);
    out.is64Bit = is64Bit;
    out.shiftType = static_cast<Decoder::ShiftType>(shift);
    out.shiftAmount = static_cast<Types::U8>(imm6);
    out.setsFlags = opc == 3;

    static const Decoder::Op LOGICAL_SHIFTED_OPS[8] =
    {
        Decoder::Op::AndShifted,
        Decoder::Op::BicShifted,
        Decoder::Op::OrrShifted,
        Decoder::Op::OrnShifted,
        Decoder::Op::EorShifted,
        Decoder::Op::EonShifted,
        Decoder::Op::AndsShifted,
        Decoder::Op::BicsShifted
    };

    out.op = LOGICAL_SHIFTED_OPS[(opc << 1) | n];
}

static void DecodeAddSubShiftedRegister(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 isSub = Bit(raw, 30);
    const Types::U32 setsFlags = Bit(raw, 29);
    const Types::U32 shift = Bits(raw, 23, 22);
    const Types::U32 imm6 = Bits(raw, 15, 10);
    const bool is64Bit = Bit(raw, 31) != 0;

    if (shift == 3) return;
    if (!is64Bit && imm6 > 31) return;

    SetCommonRegisters(raw, out);
    out.is64Bit = is64Bit;
    out.shiftType = static_cast<Decoder::ShiftType>(shift);
    out.shiftAmount = static_cast<Types::U8>(imm6);
    out.setsFlags = setsFlags != 0;

    static const Decoder::Op ADD_SUB_SHIFTED_OPS[4] =
    {
        Decoder::Op::AddShifted,
        Decoder::Op::AddsShifted,
        Decoder::Op::SubShifted,
        Decoder::Op::SubsShifted
    };

    out.op = ADD_SUB_SHIFTED_OPS[(isSub << 1) | setsFlags];
}

static void DecodeAddSubExtendedRegister(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 isSub = Bit(raw, 30);
    const Types::U32 setsFlags = Bit(raw, 29);
    const Types::U32 option = Bits(raw, 15, 13);
    const Types::U32 imm3 = Bits(raw, 12, 10);

    if (Bits(raw, 23, 22) != 0) return;
    if (imm3 > 4) return;

    SetCommonRegisters(raw, out);
    out.is64Bit = Bit(raw, 31) != 0;
    out.extendType = static_cast<Decoder::ExtendType>(option);
    out.shiftAmount = static_cast<Types::U8>(imm3);
    out.setsFlags = setsFlags != 0;

    static const Decoder::Op ADD_SUB_EXTENDED_OPS[4] =
    {
        Decoder::Op::AddExtended,
        Decoder::Op::AddsExtended,
        Decoder::Op::SubExtended,
        Decoder::Op::SubsExtended
    };

    out.op = ADD_SUB_EXTENDED_OPS[(isSub << 1) | setsFlags];
}

static void DecodeAddSubWithCarry(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 isSub = Bit(raw, 30);
    const Types::U32 setsFlags = Bit(raw, 29);

    if (Bits(raw, 15, 10) != 0) return;

    SetCommonRegisters(raw, out);
    out.is64Bit = Bit(raw, 31) != 0;
    out.setsFlags = setsFlags != 0;

    static const Decoder::Op CARRY_OPS[4] =
    {
        Decoder::Op::Adc,
        Decoder::Op::Adcs,
        Decoder::Op::Sbc,
        Decoder::Op::Sbcs
    };

    out.op = CARRY_OPS[(isSub << 1) | setsFlags];
}

static void DecodeFlagManipulation(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opcode = Bits(raw, 15, 10);

    if (Bit(raw, 30) != 0) return;
    if (Bit(raw, 29) == 0) return;

    if (Bit(raw, 31) != 0)
    {
        if (Bits(raw, 14, 10) != 1) return;
        if (Bit(raw, 4) != 0) return;

        out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
        out.immediate = static_cast<Types::I64>(Bits(raw, 20, 15));
        out.nzcv = static_cast<Types::U8>(Bits(raw, 3, 0));
        out.is64Bit = true;
        out.setsFlags = true;
        out.op = Decoder::Op::Rmif;
        return;
    }

    if (opcode != 2 && opcode != 18) return;
    if (Bits(raw, 20, 16) != 0) return;
    if (Bits(raw, 4, 0) != 13) return;

    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.setsFlags = true;
    out.op = (opcode == 2) ? Decoder::Op::Setf8 : Decoder::Op::Setf16;
}

static void DecodeConditionalCompare(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 isCompare = Bit(raw, 30);
    const Types::U32 isImmediate = Bit(raw, 11);

    if (Bit(raw, 29) == 0) return;
    if (Bit(raw, 10) != 0) return;
    if (Bit(raw, 4) != 0) return;

    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.condition = static_cast<Types::U8>(Bits(raw, 15, 12));
    out.nzcv = static_cast<Types::U8>(Bits(raw, 3, 0));
    out.is64Bit = Bit(raw, 31) != 0;
    out.setsFlags = true;

    if (isImmediate != 0)
    {
        out.immediate = static_cast<Types::I64>(Bits(raw, 20, 16));
        out.op = isCompare ? Decoder::Op::CcmpImm : Decoder::Op::CcmnImm;
        return;
    }

    out.rm = static_cast<Types::U8>(Bits(raw, 20, 16));
    out.op = isCompare ? Decoder::Op::CcmpReg : Decoder::Op::CcmnReg;
}

static void DecodeConditionalSelect(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 op = Bit(raw, 30);
    const Types::U32 op2 = Bits(raw, 11, 10);

    if (Bit(raw, 29) != 0) return;
    if (op2 > 1) return;

    SetCommonRegisters(raw, out);
    out.condition = static_cast<Types::U8>(Bits(raw, 15, 12));
    out.is64Bit = Bit(raw, 31) != 0;

    static const Decoder::Op SELECT_OPS[4] =
    {
        Decoder::Op::Csel,
        Decoder::Op::Csinc,
        Decoder::Op::Csinv,
        Decoder::Op::Csneg
    };

    out.op = SELECT_OPS[(op << 1) | op2];
}

static void DecodeDataProcessingThreeSource(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 op31 = Bits(raw, 23, 21);
    const Types::U32 o0 = Bit(raw, 15);
    const bool is64Bit = Bit(raw, 31) != 0;

    if (Bits(raw, 30, 29) != 0) return;

    SetCommonRegisters(raw, out);
    out.ra = static_cast<Types::U8>(Bits(raw, 14, 10));
    out.is64Bit = is64Bit;

    if (op31 == 0)
    {
        out.op = o0 ? Decoder::Op::Msub : Decoder::Op::Madd;
        return;
    }

    if (!is64Bit) return;

    if (op31 == 1)
    {
        out.isSigned = true;
        out.op = o0 ? Decoder::Op::Smsubl : Decoder::Op::Smaddl;
        return;
    }

    if (op31 == 2 && o0 == 0)
    {
        out.isSigned = true;
        out.op = Decoder::Op::Smulh;
        return;
    }

    if (op31 == 5)
    {
        out.op = o0 ? Decoder::Op::Umsubl : Decoder::Op::Umaddl;
        return;
    }

    if (op31 == 6 && o0 == 0) out.op = Decoder::Op::Umulh;
}

static void DecodeDataProcessingTwoSource(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opcode = Bits(raw, 15, 10);
    const Types::U32 setsFlags = Bit(raw, 29);
    const bool is64Bit = Bit(raw, 31) != 0;

    SetCommonRegisters(raw, out);
    out.is64Bit = is64Bit;

    if (opcode == 0 && is64Bit)
    {
        out.group = Decoder::Group::MemoryTagging;
        out.setsFlags = setsFlags != 0;
        out.op = setsFlags ? Decoder::Op::Subps : Decoder::Op::Subp;
        return;
    }

    if (setsFlags != 0) return;

    if (is64Bit && opcode == 4)
    {
        out.group = Decoder::Group::MemoryTagging;
        out.op = Decoder::Op::Irg;
        return;
    }

    if (is64Bit && opcode == 5)
    {
        out.group = Decoder::Group::MemoryTagging;
        out.op = Decoder::Op::Gmi;
        return;
    }

    if (is64Bit && opcode == 12)
    {
        out.op = Decoder::Op::Pacga;
        return;
    }

    if (opcode == 2)
    {
        out.op = Decoder::Op::Udiv;
        return;
    }

    if (opcode == 3)
    {
        out.isSigned = true;
        out.op = Decoder::Op::Sdiv;
        return;
    }

    if (opcode >= 8 && opcode <= 11)
    {
        static const Decoder::Op SHIFT_OPS[4] =
        {
            Decoder::Op::Lslv,
            Decoder::Op::Lsrv,
            Decoder::Op::Asrv,
            Decoder::Op::Rorv
        };

        out.op = SHIFT_OPS[opcode - 8];
        return;
    }

    if (opcode >= 16 && opcode <= 23)
    {
        const Types::U32 sizeField = opcode & 3u;

        if (sizeField == 3 && !is64Bit) return;
        if (sizeField != 3 && is64Bit) return;

        out.accessSize = static_cast<Types::U8>(1u << sizeField);
        out.op = (opcode & 4u) ? Decoder::Op::Crc32c : Decoder::Op::Crc32;
    }
}

static void DecodePointerAuthOneSource(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opcode = Bits(raw, 15, 10);

    if (Bit(raw, 31) == 0) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.is64Bit = true;
    out.immediate = MODIFIER_ZERO;

    if (opcode == 16 || opcode == 17)
    {
        if (Bits(raw, 9, 5) != REG_ZERO) return;
        out.rn = out.rd;
        out.op = (opcode == 16) ? Decoder::Op::Xpaci : Decoder::Op::Xpacd;
        return;
    }

    if (opcode > 15) return;

    static const Decoder::Op PAC_OPS[8] =
    {
        Decoder::Op::Pacia,
        Decoder::Op::Pacib,
        Decoder::Op::Pacda,
        Decoder::Op::Pacdb,
        Decoder::Op::Autia,
        Decoder::Op::Autib,
        Decoder::Op::Autda,
        Decoder::Op::Autdb
    };

    if ((opcode & 8u) != 0 && Bits(raw, 9, 5) != REG_ZERO) return;

    out.op = PAC_OPS[opcode & 7u];

    if ((opcode & 8u) != 0) out.rn = REG_ZERO;
}

static void DecodeDataProcessingOneSource(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opcode2 = Bits(raw, 20, 16);
    const Types::U32 opcode = Bits(raw, 15, 10);
    const bool is64Bit = Bit(raw, 31) != 0;

    if (Bit(raw, 29) != 0) return;

    if (opcode2 == 1)
    {
        DecodePointerAuthOneSource(raw, out);
        return;
    }

    if (opcode2 != 0) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.is64Bit = is64Bit;

    if (opcode == 0)
    {
        out.op = Decoder::Op::Rbit;
        return;
    }

    if (opcode == 1)
    {
        out.op = Decoder::Op::Rev16;
        return;
    }

    if (opcode == 2)
    {
        out.op = is64Bit ? Decoder::Op::Rev32 : Decoder::Op::Rev;
        return;
    }

    if (opcode == 3)
    {
        if (!is64Bit) return;
        out.op = Decoder::Op::Rev;
        return;
    }

    if (opcode == 4)
    {
        out.op = Decoder::Op::Clz;
        return;
    }

    if (opcode == 5) out.op = Decoder::Op::Cls;
}

static void DecodeDataProcessingRegister(Types::U32 raw, Decoder::Instruction& out)
{
    out.group = Decoder::Group::DataProcessingRegister;

    const Types::U32 op1 = Bit(raw, 28);
    const Types::U32 op2 = Bits(raw, 24, 21);

    if (op1 == 0)
    {
        if ((op2 & 8u) == 0)
        {
            DecodeLogicalShiftedRegister(raw, out);
            return;
        }

        if ((op2 & 1u) == 0)
        {
            DecodeAddSubShiftedRegister(raw, out);
            return;
        }

        DecodeAddSubExtendedRegister(raw, out);
        return;
    }

    if ((op2 & 8u) != 0)
    {
        DecodeDataProcessingThreeSource(raw, out);
        return;
    }

    if (op2 == 0)
    {
        if (Bits(raw, 15, 10) == 0)
        {
            DecodeAddSubWithCarry(raw, out);
            return;
        }

        DecodeFlagManipulation(raw, out);
        return;
    }

    if (op2 == 2)
    {
        DecodeConditionalCompare(raw, out);
        return;
    }

    if (op2 == 4)
    {
        DecodeConditionalSelect(raw, out);
        return;
    }

    if (op2 == 6)
    {
        if (Bit(raw, 30) != 0)
        {
            DecodeDataProcessingOneSource(raw, out);
            return;
        }

        DecodeDataProcessingTwoSource(raw, out);
    }
}

static Types::U32 LowestSetBit(Types::U32 value)
{
    return static_cast<Types::U32>(__builtin_ctz(value));
}

static bool DecodeVectorIndex(Types::U32 imm5, Types::U32& size, Types::U32& index)
{
    if ((imm5 & 0x1Fu) == 0) return false;

    size = LowestSetBit(imm5 & 0x1Fu);
    if (size > 3) return false;

    index = imm5 >> (size + 1);

    return true;
}

static void SetArrangement(Decoder::Instruction& out, Types::U32 size, bool wide)
{
    out.elementSize = static_cast<Types::U8>(1u << size);
    out.is64Bit = wide;
    out.elementCount = static_cast<Types::U8>((wide ? 16u : 8u) >> size);
}

static Types::U64 ExpandHalfImmediate(Types::U32 imm8)
{
    const Types::U32 sign = (imm8 >> 7) & 1u;
    const Types::U32 high = (imm8 >> 6) & 1u;
    const Types::U32 exponent = ((high ^ 1u) << 4) | (high << 3) | (high << 2) | ((imm8 >> 4) & 3u);
    const Types::U32 fraction = (imm8 & 0xFu) << 6;

    return (Types::U64(sign) << 15) | (Types::U64(exponent) << 10) | Types::U64(fraction);
}

static Types::U64 ExpandModifiedImmediate(Types::U32 cmode, Types::U32 op, Types::U32 imm8)
{
    const Types::U32 selector = cmode >> 1;

    if (selector <= 3)
    {
        const Types::U64 word = Types::U64(imm8) << (8u * selector);
        return word | (word << 32);
    }

    if (selector <= 5)
    {
        const Types::U64 half = Types::U64(imm8) << (8u * (selector & 1u));
        return half | (half << 16) | (half << 32) | (half << 48);
    }

    if (selector == 6)
    {
        const Types::U64 word = ((cmode & 1u) == 0)
            ? ((Types::U64(imm8) << 8) | 0xFFull)
            : ((Types::U64(imm8) << 16) | 0xFFFFull);
        return word | (word << 32);
    }

    if ((cmode & 1u) == 0)
    {
        if (op == 0)
        {
            Types::U64 result = imm8;
            result |= result << 8;
            result |= result << 16;
            result |= result << 32;
            return result;
        }

        Types::U64 expanded = 0;
        for (Types::U32 bit = 0; bit < 8; ++bit)
        {
            if (((imm8 >> bit) & 1u) != 0) expanded |= 0xFFull << (bit * 8);
        }
        return expanded;
    }

    if (op == 0)
    {
        const Types::U64 single = (Types::U64(imm8 & 0x80u) << 24) | (Types::U64((imm8 & 0x40u) != 0 ? 0x3Eu : 0x40u) << 24)
            | (Types::U64(imm8 & 0x3Fu) << 19);
        return single | (single << 32);
    }

    return (Types::U64(imm8 & 0x80u) << 56) | (Types::U64((imm8 & 0x40u) != 0 ? 0x3FCull : 0x400ull) << 52)
        | (Types::U64(imm8 & 0x3Fu) << 48);
}

static void DecodeSimdModifiedImmediate(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 cmode = Bits(raw, 15, 12);
    const Types::U32 op = Bit(raw, 29);
    const Types::U32 o2 = Bit(raw, 11);
    const Types::U32 imm8 = (Bits(raw, 18, 16) << 5) | Bits(raw, 9, 5);
    const bool wide = Bit(raw, 30) != 0;

    if (o2 != 0 && (cmode != 15 || op != 0)) return;
    if (cmode == 15 && op != 0 && (o2 != 0 || !wide)) return;
    if (cmode == 14 && op != 0 && o2 != 0) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.is64Bit = wide;
    out.elementSize = 8;
    out.elementCount = wide ? 2 : 1;
    out.immediate = static_cast<Types::I64>(ExpandModifiedImmediate(cmode, op, imm8));

    const bool logical = (cmode & 1u) != 0 && (cmode >> 1) <= 5;

    if (logical)
    {
        out.op = (op != 0) ? Decoder::Op::BicVecImm : Decoder::Op::OrrVecImm;
        return;
    }

    if (cmode == 15 && o2 == 0)
    {
        out.op = Decoder::Op::FmovVecImm;
        return;
    }

    if (cmode == 15 && o2 != 0) return;

    out.op = (op != 0 && cmode != 14) ? Decoder::Op::MvniVec : Decoder::Op::MoviVec;
}

static void DecodeSimdCopy(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 imm5 = Bits(raw, 20, 16);
    const Types::U32 imm4 = Bits(raw, 14, 11);
    const Types::U32 op = Bit(raw, 29);
    const bool wide = Bit(raw, 30) != 0;

    Types::U32 size = 0;
    Types::U32 index = 0;
    if (!DecodeVectorIndex(imm5, size, index)) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.index = static_cast<Types::U8>(index);
    SetArrangement(out, size, wide);

    if (op != 0)
    {
        if (!wide) return;

        out.index2 = static_cast<Types::U8>(imm4 >> size);
        out.op = Decoder::Op::InsElement;
        return;
    }

    if (imm4 == 0)
    {
        if (size == 3 && !wide) return;
        out.op = Decoder::Op::DupElement;
        return;
    }

    if (imm4 == 1)
    {
        if (size == 3 && !wide) return;
        out.op = Decoder::Op::DupGeneral;
        return;
    }

    if (imm4 == 3)
    {
        if (!wide) return;
        out.elementCount = 1;
        out.op = Decoder::Op::InsGeneral;
        return;
    }

    if (imm4 == 5)
    {
        if (size == 3) return;
        if (size == 2 && !wide) return;
        out.is64Bit = wide;
        out.elementCount = 1;
        out.op = Decoder::Op::Smov;
        return;
    }

    if (imm4 != 7) return;

    if (size == 3 && !wide) return;
    if (size != 3 && wide) return;

    out.is64Bit = size == 3;
    out.elementCount = 1;
    out.op = Decoder::Op::Umov;
}

struct SimdTableEntry
{
    Decoder::Op op;
    Types::U8 sizeMask;
};

static const SimdTableEntry THREE_SAME_SIGNED[24] =
{
    { Decoder::Op::ShaddVec, 0x7 },
    { Decoder::Op::SqaddVec, 0xF },
    { Decoder::Op::SrhaddVec, 0x7 },
    { Decoder::Op::Unknown, 0x0 },
    { Decoder::Op::ShsubVec, 0x7 },
    { Decoder::Op::SqsubVec, 0xF },
    { Decoder::Op::CmgtVec, 0xF },
    { Decoder::Op::CmgeVec, 0xF },
    { Decoder::Op::SshlVec, 0xF },
    { Decoder::Op::SqshlVec, 0xF },
    { Decoder::Op::SrshlVec, 0xF },
    { Decoder::Op::SqrshlVec, 0xF },
    { Decoder::Op::SmaxVec, 0x7 },
    { Decoder::Op::SminVec, 0x7 },
    { Decoder::Op::SabdVec, 0x7 },
    { Decoder::Op::SabaVec, 0x7 },
    { Decoder::Op::AddVec, 0xF },
    { Decoder::Op::CmtstVec, 0xF },
    { Decoder::Op::MlaVec, 0x7 },
    { Decoder::Op::MulVec, 0x7 },
    { Decoder::Op::SmaxpVec, 0x7 },
    { Decoder::Op::SminpVec, 0x7 },
    { Decoder::Op::SqdmulhVec, 0x6 },
    { Decoder::Op::AddpVec, 0xF },
};

static const SimdTableEntry THREE_SAME_UNSIGNED[24] =
{
    { Decoder::Op::UhaddVec, 0x7 },
    { Decoder::Op::UqaddVec, 0xF },
    { Decoder::Op::UrhaddVec, 0x7 },
    { Decoder::Op::Unknown, 0x0 },
    { Decoder::Op::UhsubVec, 0x7 },
    { Decoder::Op::UqsubVec, 0xF },
    { Decoder::Op::CmhiVec, 0xF },
    { Decoder::Op::CmhsVec, 0xF },
    { Decoder::Op::UshlVec, 0xF },
    { Decoder::Op::UqshlVec, 0xF },
    { Decoder::Op::UrshlVec, 0xF },
    { Decoder::Op::UqrshlVec, 0xF },
    { Decoder::Op::UmaxVec, 0x7 },
    { Decoder::Op::UminVec, 0x7 },
    { Decoder::Op::UabdVec, 0x7 },
    { Decoder::Op::UabaVec, 0x7 },
    { Decoder::Op::SubVec, 0xF },
    { Decoder::Op::CmeqVec, 0xF },
    { Decoder::Op::MlsVec, 0x7 },
    { Decoder::Op::PmulVec, 0x1 },
    { Decoder::Op::UmaxpVec, 0x7 },
    { Decoder::Op::UminpVec, 0x7 },
    { Decoder::Op::SqrdmulhVec, 0x6 },
    { Decoder::Op::Unknown, 0x0 },
};

static const Decoder::Op THREE_SAME_LOGIC[8] =
{
    Decoder::Op::AndVec,
    Decoder::Op::BicVec,
    Decoder::Op::OrrVec,
    Decoder::Op::OrnVec,
    Decoder::Op::EorVec,
    Decoder::Op::BslVec,
    Decoder::Op::BitVec,
    Decoder::Op::BifVec
};

static Decoder::Op FloatingThreeSameOp(Types::U32 unsignedBit, Types::U32 opcode, Types::U32 alternate)
{
    if (unsignedBit == 0)
    {
        if (opcode == 0x18) return alternate ? Decoder::Op::FminnmVec : Decoder::Op::FmaxnmVec;
        if (opcode == 0x19) return alternate ? Decoder::Op::FmlsVec : Decoder::Op::FmlaVec;
        if (opcode == 0x1A) return alternate ? Decoder::Op::FsubVec : Decoder::Op::FaddVec;
        if (opcode == 0x1B && alternate == 0) return Decoder::Op::FmulxVec;
        if (opcode == 0x1C && alternate == 0) return Decoder::Op::FcmeqVec;
        if (opcode == 0x1E) return alternate ? Decoder::Op::FminVec : Decoder::Op::FmaxVec;
        if (opcode == 0x1F) return alternate ? Decoder::Op::FrsqrtsVec : Decoder::Op::FrecpsVec;
        return Decoder::Op::Unknown;
    }

    if (opcode == 0x1A) return alternate ? Decoder::Op::FabdVec : Decoder::Op::FaddpVec;
    if (opcode == 0x1B && alternate == 0) return Decoder::Op::FmulVec;
    if (opcode == 0x1C) return alternate ? Decoder::Op::FcmgtVec : Decoder::Op::FcmgeVec;
    if (opcode == 0x1D) return alternate ? Decoder::Op::FacgtVec : Decoder::Op::FacgeVec;
    if (opcode == 0x1E) return alternate ? Decoder::Op::FminpVec : Decoder::Op::FmaxpVec;
    if (opcode == 0x1F && alternate == 0) return Decoder::Op::FdivVec;

    return Decoder::Op::Unknown;
}

static void DecodeSimdThreeSame(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 size = Bits(raw, 23, 22);
    const Types::U32 opcode = Bits(raw, 15, 11);
    const Types::U32 unsignedBit = Bit(raw, 29);
    const bool wide = Bit(raw, 30) != 0;

    SetCommonRegisters(raw, out);

    if (opcode == 3)
    {
        SetArrangement(out, 0, wide);
        out.op = THREE_SAME_LOGIC[(unsignedBit << 2) | size];
        return;
    }

    if (opcode >= 0x18)
    {
        const Types::U32 sizeBit = Bit(raw, 22);
        const Decoder::Op op = FloatingThreeSameOp(unsignedBit, opcode, Bit(raw, 23));

        if (op == Decoder::Op::Unknown) return;
        if (sizeBit != 0 && !wide) return;

        SetArrangement(out, sizeBit ? 3u : 2u, wide);
        out.op = op;
        return;
    }

    if (opcode >= 24) return;

    const SimdTableEntry entry = unsignedBit ? THREE_SAME_UNSIGNED[opcode] : THREE_SAME_SIGNED[opcode];

    if (entry.op == Decoder::Op::Unknown) return;
    if (((entry.sizeMask >> size) & 1u) == 0) return;
    if (size == 3 && !wide) return;

    SetArrangement(out, size, wide);
    out.op = entry.op;
}

static Decoder::Op TwoRegisterMiscOp(Types::U32 unsignedBit, Types::U32 opcode, Types::U32 size, Types::U8& sizeMask, bool& floating)
{
    sizeMask = 0xF;
    floating = false;

    if (unsignedBit == 0)
    {
        switch (opcode)
        {
            case 0x00: sizeMask = 0x7; return Decoder::Op::Rev64Vec;
            case 0x01: sizeMask = 0x1; return Decoder::Op::Rev16Vec;
            case 0x02: sizeMask = 0x7; return Decoder::Op::SaddlpVec;
            case 0x04: sizeMask = 0x7; return Decoder::Op::ClsVec;
            case 0x05: sizeMask = 0x1; return Decoder::Op::CntVec;
            case 0x06: sizeMask = 0x7; return Decoder::Op::SadalpVec;
            case 0x07: return Decoder::Op::SqabsVec;
            case 0x08: return Decoder::Op::CmgtZeroVec;
            case 0x09: return Decoder::Op::CmeqZeroVec;
            case 0x0A: return Decoder::Op::CmltZeroVec;
            case 0x0B: return Decoder::Op::AbsVec;
            case 0x0C: sizeMask = 0xC; floating = true; return Decoder::Op::FcmgtZeroVec;
            case 0x0D: sizeMask = 0xC; floating = true; return Decoder::Op::FcmeqZeroVec;
            case 0x0E: sizeMask = 0xC; floating = true; return Decoder::Op::FcmltZeroVec;
            case 0x0F: sizeMask = 0xC; floating = true; return Decoder::Op::FabsVec;
            case 0x12: sizeMask = 0x7; return Decoder::Op::XtnVec;
            case 0x14: sizeMask = 0x7; return Decoder::Op::SqxtnVec;
            case 0x16: sizeMask = 0x3; floating = true; return Decoder::Op::FcvtnVec;
            case 0x17: sizeMask = 0x3; floating = true; return Decoder::Op::FcvtlVec;
            case 0x18: floating = true; return (size < 2) ? Decoder::Op::FrintNVec : Decoder::Op::FrintPVec;
            case 0x19: floating = true; return (size < 2) ? Decoder::Op::FrintMVec : Decoder::Op::FrintZVec;
            case 0x1A: floating = true; return (size < 2) ? Decoder::Op::FcvtnsVec : Decoder::Op::FcvtpsVec;
            case 0x1B: floating = true; return (size < 2) ? Decoder::Op::FcvtmsVec : Decoder::Op::FcvtzsVec;
            case 0x1C: sizeMask = 0x3; floating = true; return Decoder::Op::FcvtasVec;
            case 0x1D: floating = true; return (size < 2) ? Decoder::Op::ScvtfVec : Decoder::Op::FrecpeVec;
            case 0x1E: sizeMask = 0x3; floating = true; return Decoder::Op::Frint32ZVec;
            case 0x1F: sizeMask = 0x3; floating = true; return Decoder::Op::Frint64ZVec;
            default: return Decoder::Op::Unknown;
        }
    }

    switch (opcode)
    {
        case 0x00: sizeMask = 0x3; return Decoder::Op::Rev32Vec;
        case 0x02: sizeMask = 0x7; return Decoder::Op::UaddlpVec;
        case 0x04: sizeMask = 0x7; return Decoder::Op::ClzVec;
        case 0x05: sizeMask = 0x3; return (size == 0) ? Decoder::Op::NotVec : Decoder::Op::RbitVec;
        case 0x06: sizeMask = 0x7; return Decoder::Op::UadalpVec;
        case 0x07: return Decoder::Op::SqnegVec;
        case 0x08: return Decoder::Op::CmgeZeroVec;
        case 0x09: return Decoder::Op::CmleZeroVec;
        case 0x0B: return Decoder::Op::NegVec;
        case 0x0C: sizeMask = 0xC; floating = true; return Decoder::Op::FcmgeZeroVec;
        case 0x0D: sizeMask = 0xC; floating = true; return Decoder::Op::FcmleZeroVec;
        case 0x0F: sizeMask = 0xC; floating = true; return Decoder::Op::FnegVec;
        case 0x12: sizeMask = 0x7; return Decoder::Op::SqxtunVec;
        case 0x13: sizeMask = 0x7; return Decoder::Op::ShllVec;
        case 0x14: sizeMask = 0x7; return Decoder::Op::UqxtnVec;
        case 0x18: sizeMask = 0x3; floating = true; return Decoder::Op::FrintAVec;
        case 0x19: floating = true; return (size < 2) ? Decoder::Op::FrintXVec : Decoder::Op::FrintIVec;
        case 0x1A: floating = true; return (size < 2) ? Decoder::Op::FcvtnuVec : Decoder::Op::FcvtpuVec;
        case 0x1B: floating = true; return (size < 2) ? Decoder::Op::FcvtmuVec : Decoder::Op::FcvtzuVec;
        case 0x1C: sizeMask = 0x3; floating = true; return Decoder::Op::FcvtauVec;
        case 0x1D: floating = true; return (size < 2) ? Decoder::Op::UcvtfVec : Decoder::Op::FrsqrteVec;
        case 0x1E: sizeMask = 0x3; floating = true; return Decoder::Op::Frint32XVec;
        case 0x1F:
            if (size < 2)
            {
                sizeMask = 0x3;
                floating = true;
                return Decoder::Op::Frint64XVec;
            }

            sizeMask = 0xC;
            floating = true;
            return Decoder::Op::FsqrtVec;
        default: return Decoder::Op::Unknown;
    }
}

static void DecodeSimdTwoRegisterMisc(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 size = Bits(raw, 23, 22);
    const Types::U32 opcode = Bits(raw, 16, 12);
    const Types::U32 unsignedBit = Bit(raw, 29);
    const bool wide = Bit(raw, 30) != 0;

    Types::U8 sizeMask = 0xF;
    bool floating = false;

    const Decoder::Op op = TwoRegisterMiscOp(unsignedBit, opcode, size, sizeMask, floating);
    if (op == Decoder::Op::Unknown) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));

    if (floating)
    {
        if (((sizeMask >> size) & 1u) == 0) return;

        const Types::U32 sizeBit = Bit(raw, 22);
        const bool widensOrNarrows = op == Decoder::Op::FcvtlVec || op == Decoder::Op::FcvtnVec;

        if (sizeBit != 0 && !wide && !widensOrNarrows) return;

        SetArrangement(out, sizeBit ? 3u : 2u, wide);
        out.op = op;
        return;
    }

    if (((sizeMask >> size) & 1u) == 0) return;
    if (size == 3 && !wide) return;

    SetArrangement(out, size, wide);

    if (op == Decoder::Op::XtnVec) out.elementCount = static_cast<Types::U8>(8u >> size);

    out.op = op;
}

static void DecodeSimdThreeSameFp16(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opcode = Bits(raw, 15, 11);
    const Types::U32 unsignedBit = Bit(raw, 29);
    const bool wide = Bit(raw, 30) != 0;

    if (opcode > 7) return;

    const Decoder::Op op = FloatingThreeSameOp(unsignedBit, opcode + 0x18u, Bit(raw, 23));
    if (op == Decoder::Op::Unknown) return;

    SetCommonRegisters(raw, out);
    SetArrangement(out, 1, wide);
    out.op = op;
}

static void DecodeSimdTwoRegisterMiscFp16(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opcode = Bits(raw, 16, 12);
    const Types::U32 unsignedBit = Bit(raw, 29);
    const Types::U32 selector = Bit(raw, 23);
    const bool wide = Bit(raw, 30) != 0;

    if (Bit(raw, 22) == 0) return;

    Types::U8 sizeMask = 0xF;
    bool floating = false;

    const Decoder::Op op = TwoRegisterMiscOp(unsignedBit, opcode, selector ? 2u : 0u, sizeMask, floating);

    if (op == Decoder::Op::Unknown || !floating) return;
    if (op == Decoder::Op::FcvtnVec || op == Decoder::Op::FcvtlVec) return;
    if (((sizeMask >> (selector ? 2u : 0u)) & 1u) == 0) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    SetArrangement(out, 1, wide);
    out.op = op;
}

static void DecodeSimdAcrossLanes(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 size = Bits(raw, 23, 22);
    const Types::U32 opcode = Bits(raw, 16, 12);
    const Types::U32 unsignedBit = Bit(raw, 29);
    const bool wide = Bit(raw, 30) != 0;

    if (opcode == 0x0C || opcode == 0x0F)
    {
        const bool minimum = Bit(raw, 23) != 0;

        Decoder::Op reduction = Decoder::Op::Unknown;

        if (opcode == 0x0C) reduction = minimum ? Decoder::Op::FminnmvVec : Decoder::Op::FmaxnmvVec;
        if (opcode == 0x0F) reduction = minimum ? Decoder::Op::FminvVec : Decoder::Op::FmaxvVec;

        if (Bit(raw, 22) != 0) return;
        if (unsignedBit != 0 && !wide) return;

        out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
        out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
        out.elementSize = static_cast<Types::U8>(unsignedBit ? 4u : 2u);
        out.elementCount = static_cast<Types::U8>((wide ? 16u : 8u) / out.elementSize);
        out.is64Bit = wide;
        out.op = reduction;
        return;
    }

    if (size == 3) return;
    if (size == 2 && !wide) return;

    Decoder::Op op = Decoder::Op::Unknown;

    if (unsignedBit == 0)
    {
        if (opcode == 0x03) op = Decoder::Op::SaddlvVec;
        if (opcode == 0x0A) op = Decoder::Op::SmaxvVec;
        if (opcode == 0x1A) op = Decoder::Op::SminvVec;
        if (opcode == 0x1B) op = Decoder::Op::AddvVec;
    }
    else
    {
        if (opcode == 0x03) op = Decoder::Op::UaddlvVec;
        if (opcode == 0x0A) op = Decoder::Op::UmaxvVec;
        if (opcode == 0x1A) op = Decoder::Op::UminvVec;
    }

    if (op == Decoder::Op::Unknown) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    SetArrangement(out, size, wide);
    out.op = op;
}

static void DecodeSimdShiftImmediate(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 immh = Bits(raw, 22, 19);
    const Types::U32 immb = Bits(raw, 18, 16);
    const Types::U32 opcode = Bits(raw, 15, 11);
    const Types::U32 unsignedBit = Bit(raw, 29);
    const bool wide = Bit(raw, 30) != 0;

    if (immh == 0) return;

    const Types::U32 sizeIndex = HighestSetBit(immh);
    const Types::U32 elementBits = 8u << sizeIndex;
    const Types::U32 immhb = (immh << 3) | immb;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));

    if (opcode == 0x1C || opcode == 0x1F)
    {
        if (sizeIndex == 0) return;
        if (sizeIndex == 3 && !wide) return;

        Decoder::Op convert = Decoder::Op::Unknown;

        if (opcode == 0x1C) convert = unsignedBit ? Decoder::Op::UcvtfFixedVec : Decoder::Op::ScvtfFixedVec;
        if (opcode == 0x1F) convert = unsignedBit ? Decoder::Op::FcvtzuFixedVec : Decoder::Op::FcvtzsFixedVec;

        out.immediate = static_cast<Types::I64>((2u * elementBits) - immhb);
        SetArrangement(out, sizeIndex, wide);
        out.op = convert;
        return;
    }

    Decoder::Op op = Decoder::Op::Unknown;
    bool rightShift = true;
    bool narrowing = false;
    bool widening = false;

    if (unsignedBit == 0)
    {
        if (opcode == 0x00) op = Decoder::Op::SshrVec;
        if (opcode == 0x02) op = Decoder::Op::SsraVec;
        if (opcode == 0x04) op = Decoder::Op::SrshrVec;
        if (opcode == 0x06) op = Decoder::Op::SrsraVec;
        if (opcode == 0x0A) { op = Decoder::Op::ShlVec; rightShift = false; }
        if (opcode == 0x0E) { op = Decoder::Op::SqshlImmVec; rightShift = false; }
        if (opcode == 0x10) { op = Decoder::Op::ShrnVec; narrowing = true; }
        if (opcode == 0x11) { op = Decoder::Op::RshrnVec; narrowing = true; }
        if (opcode == 0x12) { op = Decoder::Op::SqshrnVec; narrowing = true; }
        if (opcode == 0x13) { op = Decoder::Op::SqrshrnVec; narrowing = true; }
        if (opcode == 0x14) { op = Decoder::Op::SshllVec; rightShift = false; widening = true; }
    }
    else
    {
        if (opcode == 0x00) op = Decoder::Op::UshrVec;
        if (opcode == 0x02) op = Decoder::Op::UsraVec;
        if (opcode == 0x04) op = Decoder::Op::UrshrVec;
        if (opcode == 0x06) op = Decoder::Op::UrsraVec;
        if (opcode == 0x08) op = Decoder::Op::SriVec;
        if (opcode == 0x0A) { op = Decoder::Op::SliVec; rightShift = false; }
        if (opcode == 0x0C) { op = Decoder::Op::SqshluImmVec; rightShift = false; }
        if (opcode == 0x0E) { op = Decoder::Op::UqshlImmVec; rightShift = false; }
        if (opcode == 0x10) { op = Decoder::Op::SqshrunVec; narrowing = true; }
        if (opcode == 0x11) { op = Decoder::Op::SqrshrunVec; narrowing = true; }
        if (opcode == 0x12) { op = Decoder::Op::UqshrnVec; narrowing = true; }
        if (opcode == 0x13) { op = Decoder::Op::UqrshrnVec; narrowing = true; }
        if (opcode == 0x14) { op = Decoder::Op::UshllVec; rightShift = false; widening = true; }
    }

    if (op == Decoder::Op::Unknown) return;
    if ((narrowing || widening) && sizeIndex == 3) return;
    if (!narrowing && !widening && sizeIndex == 3 && !wide) return;

    out.immediate = (rightShift || narrowing)
        ? static_cast<Types::I64>((2u * elementBits) - immhb)
        : static_cast<Types::I64>(immhb - elementBits);

    SetArrangement(out, sizeIndex, wide);

    if (narrowing || widening) out.elementCount = static_cast<Types::U8>(8u / (elementBits / 8u));

    out.op = op;
}

static void DecodeSimdThreeSameExtra(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opcode = Bits(raw, 14, 11);
    const Types::U32 size = Bits(raw, 23, 22);
    const Types::U32 unsignedBit = Bit(raw, 29);
    const bool wide = Bit(raw, 30) != 0;

    Decoder::Op op = Decoder::Op::Unknown;

    if (unsignedBit != 0 && opcode >= 8 && opcode <= 14)
    {
        if (size == 0) return;
        if (size == 3 && !wide) return;

        if (opcode <= 11)
        {
            SetArrangement(out, size, wide);
            SetCommonRegisters(raw, out);
            out.immediate = static_cast<Types::I64>(Bits(raw, 12, 11)) * 90;
            out.op = Decoder::Op::FcmlaVec;
            return;
        }

        if ((opcode & 1u) != 0) return;

        SetArrangement(out, size, wide);
        SetCommonRegisters(raw, out);
        out.immediate = (Bit(raw, 12) != 0) ? 270 : 90;
        out.op = Decoder::Op::FcaddVec;
        return;
    }

    if (size != 2) return;

    if (opcode == 2) op = unsignedBit ? Decoder::Op::UdotVec : Decoder::Op::SdotVec;
    if (opcode == 3 && unsignedBit == 0) op = Decoder::Op::UsdotVec;
    if (opcode == 4 && wide) op = unsignedBit ? Decoder::Op::UmmlaVec : Decoder::Op::SmmlaVec;
    if (opcode == 5 && wide && unsignedBit == 0) op = Decoder::Op::UsmmlaVec;

    if (op == Decoder::Op::Unknown) return;

    SetCommonRegisters(raw, out);
    out.elementSize = 4;
    out.elementCount = static_cast<Types::U8>(wide ? 4u : 2u);
    out.is64Bit = wide;
    out.op = op;
}

static void DecodeSimdIndexedElement(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 size = Bits(raw, 23, 22);
    const Types::U32 opcode = Bits(raw, 15, 12);
    const Types::U32 unsignedBit = Bit(raw, 29);
    const Types::U32 lowBit = Bit(raw, 21);
    const Types::U32 highBit = Bit(raw, 11);
    const Types::U32 modifier = Bit(raw, 20);
    const bool wide = Bit(raw, 30) != 0;

    Decoder::Op op = Decoder::Op::Unknown;
    bool widening = false;
    bool floating = false;

    if (unsignedBit != 0 && (opcode & 9u) == 1u)
    {
        if (size != 1 && size != 2) return;
        if (size == 2 && (!wide || lowBit != 0)) return;

        out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
        out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
        out.elementSize = static_cast<Types::U8>(1u << size);
        out.elementCount = static_cast<Types::U8>((wide ? 16u : 8u) >> size);
        out.is64Bit = wide;
        out.immediate = static_cast<Types::I64>(Bits(raw, 14, 13)) * 90;

        if (size == 1)
        {
            out.rm = static_cast<Types::U8>(Bits(raw, 19, 16));
            out.index = static_cast<Types::U8>((highBit << 1) | lowBit);
        }
        else
        {
            out.rm = static_cast<Types::U8>(Bits(raw, 20, 16));
            out.index = static_cast<Types::U8>(highBit);
        }

        out.op = Decoder::Op::FcmlaElem;
        return;
    }

    if (unsignedBit == 0)
    {
        if (opcode == 1) { op = Decoder::Op::FmlaElem; floating = true; }
        if (opcode == 2) { op = Decoder::Op::SmlalElem; widening = true; }
        if (opcode == 3) { op = Decoder::Op::SqdmlalElem; widening = true; }
        if (opcode == 5) { op = Decoder::Op::FmlsElem; floating = true; }
        if (opcode == 6) { op = Decoder::Op::SmlslElem; widening = true; }
        if (opcode == 7) { op = Decoder::Op::SqdmlslElem; widening = true; }
        if (opcode == 8) op = Decoder::Op::MulElem;
        if (opcode == 9) { op = Decoder::Op::FmulElem; floating = true; }
        if (opcode == 10) { op = Decoder::Op::SmullElem; widening = true; }
        if (opcode == 11) { op = Decoder::Op::SqdmullElem; widening = true; }
        if (opcode == 12) op = Decoder::Op::SqdmulhElem;
        if (opcode == 13) op = Decoder::Op::SqrdmulhElem;
        if (opcode == 14) op = Decoder::Op::SdotElem;
    }
    else
    {
        if (opcode == 0) op = Decoder::Op::MlaElem;
        if (opcode == 2) { op = Decoder::Op::UmlalElem; widening = true; }
        if (opcode == 4) op = Decoder::Op::MlsElem;
        if (opcode == 6) { op = Decoder::Op::UmlslElem; widening = true; }
        if (opcode == 9) { op = Decoder::Op::FmulxElem; floating = true; }
        if (opcode == 10) { op = Decoder::Op::UmullElem; widening = true; }
        if (opcode == 14) op = Decoder::Op::UdotElem;
    }

    if (op == Decoder::Op::Unknown) return;

    if (op == Decoder::Op::SdotElem || op == Decoder::Op::UdotElem)
    {
        if (size != 2) return;

        SetCommonRegisters(raw, out);
        out.rm = static_cast<Types::U8>(Bits(raw, 20, 16));
        out.index = static_cast<Types::U8>((highBit << 1) | lowBit);
        out.elementSize = 4;
        out.elementCount = static_cast<Types::U8>(wide ? 4u : 2u);
        out.is64Bit = wide;
        out.op = op;
        return;
    }

    Types::U32 elementIndex = 0;
    Types::U32 elementSize = 0;

    if (floating)
    {
        if (size == 0)
        {
            elementSize = 2;
            elementIndex = (highBit << 2) | (lowBit << 1) | modifier;
            out.rm = static_cast<Types::U8>(Bits(raw, 19, 16));
        }
        else if (size == 2)
        {
            elementSize = 4;
            elementIndex = (highBit << 1) | lowBit;
            out.rm = static_cast<Types::U8>(Bits(raw, 20, 16));
        }
        else if (size == 3)
        {
            if (lowBit != 0) return;
            elementSize = 8;
            elementIndex = highBit;
            out.rm = static_cast<Types::U8>(Bits(raw, 20, 16));
        }
        else
        {
            return;
        }
    }
    else if (size == 1)
    {
        elementSize = 2;
        elementIndex = (highBit << 2) | (lowBit << 1) | modifier;
        out.rm = static_cast<Types::U8>(Bits(raw, 19, 16));
    }
    else if (size == 2)
    {
        elementSize = 4;
        elementIndex = (highBit << 1) | lowBit;
        out.rm = static_cast<Types::U8>(Bits(raw, 20, 16));
    }
    else
    {
        return;
    }

    if (floating && elementSize == 8 && !wide) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.index = static_cast<Types::U8>(elementIndex);
    out.elementSize = static_cast<Types::U8>(elementSize);
    out.is64Bit = wide;
    out.elementCount = widening
        ? static_cast<Types::U8>(8u / elementSize)
        : static_cast<Types::U8>((wide ? 16u : 8u) / elementSize);
    out.op = op;
}

static void DecodeSimdPermute(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 size = Bits(raw, 23, 22);
    const Types::U32 opcode = Bits(raw, 14, 12);
    const bool wide = Bit(raw, 30) != 0;

    static const Decoder::Op PERMUTE_OPS[8] =
    {
        Decoder::Op::Unknown,
        Decoder::Op::Uzp1Vec,
        Decoder::Op::Trn1Vec,
        Decoder::Op::Zip1Vec,
        Decoder::Op::Unknown,
        Decoder::Op::Uzp2Vec,
        Decoder::Op::Trn2Vec,
        Decoder::Op::Zip2Vec
    };

    if (PERMUTE_OPS[opcode] == Decoder::Op::Unknown) return;
    if (size == 3 && !wide) return;

    SetCommonRegisters(raw, out);
    SetArrangement(out, size, wide);
    out.op = PERMUTE_OPS[opcode];
}

static void DecodeSimdExtract(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 imm4 = Bits(raw, 14, 11);
    const bool wide = Bit(raw, 30) != 0;

    if (Bits(raw, 23, 22) != 0) return;
    if (!wide && imm4 >= 8) return;

    SetCommonRegisters(raw, out);
    SetArrangement(out, 0, wide);
    out.index = static_cast<Types::U8>(imm4);
    out.op = Decoder::Op::ExtVec;
}

static void DecodeSimdTableLookup(Types::U32 raw, Decoder::Instruction& out)
{
    const bool wide = Bit(raw, 30) != 0;

    if (Bits(raw, 23, 22) != 0) return;

    SetCommonRegisters(raw, out);
    SetArrangement(out, 0, wide);
    out.elementCount = static_cast<Types::U8>(Bits(raw, 14, 13) + 1u);
    out.op = Bit(raw, 12) ? Decoder::Op::TbxVec : Decoder::Op::TblVec;
}

static void DecodeSimdThreeDifferent(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 size = Bits(raw, 23, 22);
    const Types::U32 opcode = Bits(raw, 15, 12);
    const Types::U32 unsignedBit = Bit(raw, 29);
    const bool wide = Bit(raw, 30) != 0;

    if (opcode == 14)
    {
        if (unsignedBit != 0) return;
        if (size != 0 && size != 3) return;

        SetCommonRegisters(raw, out);
        out.elementSize = static_cast<Types::U8>(1u << size);
        out.elementCount = static_cast<Types::U8>(8u >> size);
        out.is64Bit = wide;
        out.op = Decoder::Op::PmullVec;
        return;
    }

    if (size == 3) return;

    Decoder::Op op = Decoder::Op::Unknown;

    if (unsignedBit == 0)
    {
        if (opcode == 0) op = Decoder::Op::SaddlVec;
        if (opcode == 1) op = Decoder::Op::SaddwVec;
        if (opcode == 2) op = Decoder::Op::SsublVec;
        if (opcode == 3) op = Decoder::Op::SsubwVec;
        if (opcode == 4) op = Decoder::Op::AddhnVec;
        if (opcode == 5) op = Decoder::Op::SabalVec;
        if (opcode == 6) op = Decoder::Op::SubhnVec;
        if (opcode == 7) op = Decoder::Op::SabdlVec;
        if (opcode == 8) op = Decoder::Op::SmlalVec;
        if (opcode == 9 && size != 0) op = Decoder::Op::SqdmlalVec;
        if (opcode == 10) op = Decoder::Op::SmlslVec;
        if (opcode == 11 && size != 0) op = Decoder::Op::SqdmlslVec;
        if (opcode == 12) op = Decoder::Op::SmullVec;
        if (opcode == 13 && size != 0) op = Decoder::Op::SqdmullVec;
    }
    else
    {
        if (opcode == 0) op = Decoder::Op::UaddlVec;
        if (opcode == 1) op = Decoder::Op::UaddwVec;
        if (opcode == 2) op = Decoder::Op::UsublVec;
        if (opcode == 3) op = Decoder::Op::UsubwVec;
        if (opcode == 4) op = Decoder::Op::RaddhnVec;
        if (opcode == 5) op = Decoder::Op::UabalVec;
        if (opcode == 6) op = Decoder::Op::RsubhnVec;
        if (opcode == 7) op = Decoder::Op::UabdlVec;
        if (opcode == 8) op = Decoder::Op::UmlalVec;
        if (opcode == 10) op = Decoder::Op::UmlslVec;
        if (opcode == 12) op = Decoder::Op::UmullVec;
    }

    if (op == Decoder::Op::Unknown) return;

    SetCommonRegisters(raw, out);
    out.elementSize = static_cast<Types::U8>(1u << size);
    out.elementCount = static_cast<Types::U8>(8u >> size);
    out.is64Bit = wide;
    out.op = op;
}

static Decoder::Op ScalarThreeSameFloatingOp(Types::U32 unsignedBit, Types::U32 opcode, Types::U32 alternate)
{
    if (unsignedBit == 0)
    {
        if (opcode == 0x1B && alternate == 0) return Decoder::Op::FmulxVec;
        if (opcode == 0x1C && alternate == 0) return Decoder::Op::FcmeqVec;
        if (opcode == 0x1F) return alternate ? Decoder::Op::FrsqrtsVec : Decoder::Op::FrecpsVec;

        return Decoder::Op::Unknown;
    }

    if (opcode == 0x1A && alternate != 0) return Decoder::Op::FabdVec;
    if (opcode == 0x1C) return alternate ? Decoder::Op::FcmgtVec : Decoder::Op::FcmgeVec;
    if (opcode == 0x1D) return alternate ? Decoder::Op::FacgtVec : Decoder::Op::FacgeVec;

    return Decoder::Op::Unknown;
}

static Decoder::Op ScalarThreeSameIntegerOp(Types::U32 unsignedBit, Types::U32 opcode, Types::U8& sizeMask)
{
    sizeMask = 0xF;

    switch (opcode)
    {
        case 0x01: return unsignedBit ? Decoder::Op::UqaddVec : Decoder::Op::SqaddVec;
        case 0x05: return unsignedBit ? Decoder::Op::UqsubVec : Decoder::Op::SqsubVec;
        case 0x06: sizeMask = 0x8; return unsignedBit ? Decoder::Op::CmhiScalar : Decoder::Op::CmgtScalar;
        case 0x07: sizeMask = 0x8; return unsignedBit ? Decoder::Op::CmhsScalar : Decoder::Op::CmgeScalar;
        case 0x08: sizeMask = 0x8; return unsignedBit ? Decoder::Op::UshlVec : Decoder::Op::SshlVec;
        case 0x09: return unsignedBit ? Decoder::Op::UqshlVec : Decoder::Op::SqshlVec;
        case 0x0A: sizeMask = 0x8; return unsignedBit ? Decoder::Op::UrshlVec : Decoder::Op::SrshlVec;
        case 0x0B: return unsignedBit ? Decoder::Op::UqrshlVec : Decoder::Op::SqrshlVec;
        case 0x10: sizeMask = 0x8; return unsignedBit ? Decoder::Op::SubScalar : Decoder::Op::AddScalar;
        case 0x11: sizeMask = 0x8; return unsignedBit ? Decoder::Op::CmeqScalar : Decoder::Op::CmtstScalar;
        case 0x16: sizeMask = 0x6; return unsignedBit ? Decoder::Op::SqrdmulhVec : Decoder::Op::SqdmulhVec;
        default: break;
    }

    return Decoder::Op::Unknown;
}

static void DecodeSimdScalarThreeSame(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opcode = Bits(raw, 15, 11);
    const Types::U32 unsignedBit = Bit(raw, 29);
    const Types::U32 size = Bits(raw, 23, 22);

    if (opcode >= 0x18)
    {
        const Decoder::Op op = ScalarThreeSameFloatingOp(unsignedBit, opcode, Bit(raw, 23));

        if (op == Decoder::Op::Unknown) return;

        SetCommonRegisters(raw, out);
        out.elementSize = static_cast<Types::U8>(Bit(raw, 22) ? 8u : 4u);
        out.elementCount = 1;
        out.op = op;
        return;
    }

    Types::U8 sizeMask = 0;
    const Decoder::Op op = ScalarThreeSameIntegerOp(unsignedBit, opcode, sizeMask);

    if (op == Decoder::Op::Unknown) return;
    if (((sizeMask >> size) & 1u) == 0) return;

    SetCommonRegisters(raw, out);
    out.elementSize = static_cast<Types::U8>(1u << size);
    out.elementCount = 1;
    out.op = op;
}

static void DecodeSimdScalarTwoRegisterMisc(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opcode = Bits(raw, 16, 12);
    const Types::U32 size = Bits(raw, 23, 22);
    const Types::U32 unsignedBit = Bit(raw, 29);

    Decoder::Op op = Decoder::Op::Unknown;

    if (size == 3)
    {
        if (opcode == 0x08) op = unsignedBit ? Decoder::Op::CmgeZeroVec : Decoder::Op::CmgtZeroVec;
        if (opcode == 0x09) op = unsignedBit ? Decoder::Op::CmleZeroVec : Decoder::Op::CmeqZeroVec;
        if (opcode == 0x0A && unsignedBit == 0) op = Decoder::Op::CmltZeroVec;
        if (opcode == 0x0B) op = unsignedBit ? Decoder::Op::NegScalar : Decoder::Op::AbsScalar;
    }

    if (op == Decoder::Op::Unknown && size >= 2)
    {
        if (opcode == 0x0C) op = unsignedBit ? Decoder::Op::FcmgeZeroVec : Decoder::Op::FcmgtZeroVec;
        if (opcode == 0x0D) op = unsignedBit ? Decoder::Op::FcmleZeroVec : Decoder::Op::FcmeqZeroVec;
        if (opcode == 0x0E && unsignedBit == 0) op = Decoder::Op::FcmltZeroVec;
        if (opcode == 0x1A) op = unsignedBit ? Decoder::Op::FcvtpuVec : Decoder::Op::FcvtpsVec;
        if (opcode == 0x1B) op = unsignedBit ? Decoder::Op::FcvtzuVec : Decoder::Op::FcvtzsVec;
        if (opcode == 0x1D) op = unsignedBit ? Decoder::Op::FrsqrteVec : Decoder::Op::FrecpeVec;
    }

    if (op == Decoder::Op::Unknown && size < 2)
    {
        if (opcode == 0x1A) op = unsignedBit ? Decoder::Op::FcvtnuVec : Decoder::Op::FcvtnsVec;
        if (opcode == 0x1B) op = unsignedBit ? Decoder::Op::FcvtmuVec : Decoder::Op::FcvtmsVec;
        if (opcode == 0x1C) op = unsignedBit ? Decoder::Op::FcvtauVec : Decoder::Op::FcvtasVec;
        if (opcode == 0x1D) op = unsignedBit ? Decoder::Op::UcvtfVec : Decoder::Op::ScvtfVec;
    }

    if (op == Decoder::Op::Unknown) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.elementSize = static_cast<Types::U8>(((size & 1u) != 0) ? 8u : 4u);
    out.elementCount = 1;
    out.op = op;
}

static void DecodeSimdScalarPairwise(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opcode = Bits(raw, 16, 12);
    const Types::U32 size = Bits(raw, 23, 22);

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.elementCount = 1;

    if (Bit(raw, 29) == 0 && size == 3 && opcode == 0x1B)
    {
        out.elementSize = 8;
        out.op = Decoder::Op::AddpScalar;
        return;
    }

    if (opcode != 0x0C && opcode != 0x0D && opcode != 0x0F) return;

    const bool halfPrecision = Bit(raw, 29) == 0;
    const bool minimum = Bit(raw, 23) != 0;

    if (halfPrecision && Bit(raw, 22) != 0) return;
    if (opcode == 0x0D && minimum) return;

    Decoder::Op op = Decoder::Op::FaddpScalar;

    if (opcode == 0x0C) op = minimum ? Decoder::Op::FminnmpScalar : Decoder::Op::FmaxnmpScalar;
    if (opcode == 0x0F) op = minimum ? Decoder::Op::FminpScalar : Decoder::Op::FmaxpScalar;

    out.elementSize = static_cast<Types::U8>(halfPrecision ? 2u : (Bit(raw, 22) ? 8u : 4u));
    out.op = op;
}

static void DecodeSimdScalarShiftImmediate(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 immh = Bits(raw, 22, 19);
    const Types::U32 immb = Bits(raw, 18, 16);
    const Types::U32 opcode = Bits(raw, 15, 11);
    const Types::U32 unsignedBit = Bit(raw, 29);

    if (immh == 0) return;

    if (opcode == 0x1C || opcode == 0x1F)
    {
        const Types::U32 sizeIndex = HighestSetBit(immh);

        if (sizeIndex == 0) return;

        const Types::U32 elementBits = 8u << sizeIndex;

        Decoder::Op convert = Decoder::Op::Unknown;

        if (opcode == 0x1C) convert = unsignedBit ? Decoder::Op::UcvtfFixedVec : Decoder::Op::ScvtfFixedVec;
        if (opcode == 0x1F) convert = unsignedBit ? Decoder::Op::FcvtzuFixedVec : Decoder::Op::FcvtzsFixedVec;

        out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
        out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
        out.elementSize = static_cast<Types::U8>(elementBits / 8u);
        out.elementCount = 1;
        out.immediate = static_cast<Types::I64>((2u * elementBits) - ((immh << 3) | immb));
        out.op = convert;
        return;
    }

    if ((immh & 8u) == 0) return;

    const Types::U32 immhb = (immh << 3) | immb;

    Decoder::Op op = Decoder::Op::Unknown;
    bool rightShift = true;

    if (unsignedBit == 0 && opcode == 0x00) op = Decoder::Op::SshrScalar;
    if (unsignedBit != 0 && opcode == 0x00) op = Decoder::Op::UshrScalar;
    if (opcode == 0x0A && unsignedBit == 0) { op = Decoder::Op::ShlScalar; rightShift = false; }

    if (op == Decoder::Op::Unknown) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.elementSize = 8;
    out.elementCount = 1;
    out.immediate = rightShift ? static_cast<Types::I64>(128u - immhb) : static_cast<Types::I64>(immhb - 64u);
    out.op = op;
}

static void DecodeSimdScalarIndexedElement(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 size = Bits(raw, 23, 22);
    const Types::U32 opcode = Bits(raw, 15, 12);
    const Types::U32 unsignedBit = Bit(raw, 29);
    const Types::U32 lowBit = Bit(raw, 21);
    const Types::U32 highBit = Bit(raw, 11);
    const Types::U32 modifier = Bit(raw, 20);

    Decoder::Op op = Decoder::Op::Unknown;

    if (unsignedBit == 0)
    {
        if (opcode == 1) op = Decoder::Op::FmlaElem;
        if (opcode == 5) op = Decoder::Op::FmlsElem;
        if (opcode == 9) op = Decoder::Op::FmulElem;
    }
    else
    {
        if (opcode == 9) op = Decoder::Op::FmulxElem;
    }

    if (op == Decoder::Op::Unknown) return;

    Types::U32 elementSize = 0;
    Types::U32 elementIndex = 0;

    if (size == 0)
    {
        elementSize = 2;
        elementIndex = (highBit << 2) | (lowBit << 1) | modifier;
        out.rm = static_cast<Types::U8>(Bits(raw, 19, 16));
    }
    else if (size == 2)
    {
        elementSize = 4;
        elementIndex = (highBit << 1) | lowBit;
        out.rm = static_cast<Types::U8>(Bits(raw, 20, 16));
    }
    else if (size == 3)
    {
        if (lowBit != 0) return;

        elementSize = 8;
        elementIndex = highBit;
        out.rm = static_cast<Types::U8>(Bits(raw, 20, 16));
    }
    else
    {
        return;
    }

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.index = static_cast<Types::U8>(elementIndex);
    out.elementSize = static_cast<Types::U8>(elementSize);
    out.elementCount = 1;
    out.op = op;
}

static void DecodeSimdScalarCopy(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 imm5 = Bits(raw, 20, 16);

    if (Bit(raw, 29) != 0) return;
    if (Bits(raw, 14, 11) != 0) return;

    Types::U32 size = 0;
    Types::U32 index = 0;
    if (!DecodeVectorIndex(imm5, size, index)) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.elementSize = static_cast<Types::U8>(1u << size);
    out.elementCount = 1;
    out.index = static_cast<Types::U8>(index);
    out.op = Decoder::Op::DupElement;
}

static void DecodeCryptoAes(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opcode = Bits(raw, 16, 12);

    if (Bits(raw, 23, 22) != 0) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.elementSize = 1;
    out.elementCount = 16;
    out.is64Bit = true;

    if (opcode == 4) out.op = Decoder::Op::Aese;
    if (opcode == 5) out.op = Decoder::Op::Aesd;
    if (opcode == 6) out.op = Decoder::Op::Aesmc;
    if (opcode == 7) out.op = Decoder::Op::Aesimc;
}

static void DecodeCryptoThreeRegister(Types::U32 raw, Decoder::Instruction& out)
{
    static const Decoder::Op CRYPTO_THREE_OPS[8] =
    {
        Decoder::Op::Sha1c,
        Decoder::Op::Sha1p,
        Decoder::Op::Sha1m,
        Decoder::Op::Sha1su0,
        Decoder::Op::Sha256h,
        Decoder::Op::Sha256h2,
        Decoder::Op::Sha256su1,
        Decoder::Op::Unknown
    };

    if (Bits(raw, 23, 22) != 0) return;

    const Decoder::Op op = CRYPTO_THREE_OPS[Bits(raw, 14, 12)];
    if (op == Decoder::Op::Unknown) return;

    SetCommonRegisters(raw, out);
    out.elementSize = 4;
    out.elementCount = 4;
    out.is64Bit = true;
    out.op = op;
}

static void DecodeCryptoTwoRegister(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opcode = Bits(raw, 16, 12);

    if (Bits(raw, 23, 22) != 0) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.elementSize = 4;
    out.elementCount = 4;
    out.is64Bit = true;

    if (opcode == 0) out.op = Decoder::Op::Sha1h;
    if (opcode == 1) out.op = Decoder::Op::Sha1su1;
    if (opcode == 2) out.op = Decoder::Op::Sha256su0;
}

static void SetCryptoDoubleWordShape(Decoder::Instruction& out)
{
    out.elementSize = 8;
    out.elementCount = 2;
    out.is64Bit = true;
}

static void DecodeCryptoSha3(Types::U32 raw, Decoder::Instruction& out)
{
    if ((raw & 0xFFC08000u) == 0xCE000000u)
    {
        SetCommonRegisters(raw, out);
        SetCryptoDoubleWordShape(out);
        out.ra = static_cast<Types::U8>(Bits(raw, 14, 10));
        out.op = (Bit(raw, 21) != 0) ? Decoder::Op::Bcax : Decoder::Op::Eor3;
        return;
    }

    if ((raw & 0xFFE00000u) == 0xCE800000u)
    {
        SetCommonRegisters(raw, out);
        SetCryptoDoubleWordShape(out);
        out.immediate = static_cast<Types::I64>(Bits(raw, 15, 10));
        out.op = Decoder::Op::Xar;
        return;
    }

    if ((raw & 0xFFFFFC00u) == 0xCEC08000u)
    {
        out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
        out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
        SetCryptoDoubleWordShape(out);
        out.op = Decoder::Op::Sha512su0;
        return;
    }

    if ((raw & 0xFFE0F000u) != 0xCE608000u) return;

    static const Decoder::Op SHA512_THREE_OPS[4] =
    {
        Decoder::Op::Sha512h,
        Decoder::Op::Sha512h2,
        Decoder::Op::Sha512su1,
        Decoder::Op::Rax1
    };

    SetCommonRegisters(raw, out);
    SetCryptoDoubleWordShape(out);
    out.op = SHA512_THREE_OPS[Bits(raw, 11, 10)];
}

static bool FloatingElementSize(Types::U32 type, Types::U8& elementSize)
{
    if (type == 0) { elementSize = 4; return true; }
    if (type == 1) { elementSize = 8; return true; }
    if (type == 3) { elementSize = 2; return true; }

    return false;
}

static void DecodeFpConversion(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 rmode = Bits(raw, 20, 19);
    const Types::U32 opcode = Bits(raw, 18, 16);
    const Types::U32 type = Bits(raw, 23, 22);
    const bool wide = Bit(raw, 31) != 0;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.is64Bit = wide;

    if (rmode == 1 && (opcode == 6 || opcode == 7) && type == 2 && wide)
    {
        out.elementSize = 8;
        out.index = 1;
        out.op = (opcode == 6) ? Decoder::Op::FmovToGeneral : Decoder::Op::FmovFromGeneral;
        return;
    }

    if (!FloatingElementSize(type, out.elementSize)) return;

    if (rmode == 3 && opcode == 6 && type == 1 && !wide)
    {
        out.op = Decoder::Op::FjcvtzsScalar;
        return;
    }

    if (opcode == 6 || opcode == 7)
    {
        if (rmode != 0) return;
        if (type == 0 && wide) return;
        if (type == 1 && !wide) return;

        out.index = 0;
        out.op = (opcode == 6) ? Decoder::Op::FmovToGeneral : Decoder::Op::FmovFromGeneral;
        return;
    }

    if (opcode == 2 && rmode == 0) { out.isSigned = true; out.op = Decoder::Op::ScvtfScalar; return; }
    if (opcode == 3 && rmode == 0) { out.op = Decoder::Op::UcvtfScalar; return; }
    if (opcode == 4 && rmode == 0) { out.isSigned = true; out.op = Decoder::Op::FcvtasScalar; return; }
    if (opcode == 5 && rmode == 0) { out.op = Decoder::Op::FcvtauScalar; return; }

    if (opcode > 1) return;

    out.isSigned = opcode == 0;

    static const Decoder::Op ROUND_SIGNED[4] =
    {
        Decoder::Op::FcvtnsScalar,
        Decoder::Op::FcvtpsScalar,
        Decoder::Op::FcvtmsScalar,
        Decoder::Op::FcvtzsScalar
    };

    static const Decoder::Op ROUND_UNSIGNED[4] =
    {
        Decoder::Op::FcvtnuScalar,
        Decoder::Op::FcvtpuScalar,
        Decoder::Op::FcvtmuScalar,
        Decoder::Op::FcvtzuScalar
    };

    out.op = (opcode == 0) ? ROUND_SIGNED[rmode] : ROUND_UNSIGNED[rmode];
}

static void DecodeFpDataProcessingOne(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opcode = Bits(raw, 20, 15);
    const Types::U32 type = Bits(raw, 23, 22);

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));

    if (!FloatingElementSize(type, out.elementSize)) return;

    if (opcode == 4 || opcode == 5 || opcode == 7)
    {
        Types::U8 destination = 4;

        if (opcode == 5) destination = 8;
        if (opcode == 7) destination = 2;
        if (destination == out.elementSize) return;

        out.index = destination;
        out.op = Decoder::Op::FcvtScalar;
        return;
    }

    static const Decoder::Op ONE_SOURCE_OPS[16] =
    {
        Decoder::Op::FmovScalarReg,
        Decoder::Op::FabsScalar,
        Decoder::Op::FnegScalar,
        Decoder::Op::FsqrtScalar,
        Decoder::Op::Unknown,
        Decoder::Op::Unknown,
        Decoder::Op::Unknown,
        Decoder::Op::Unknown,
        Decoder::Op::FrintNScalar,
        Decoder::Op::FrintPScalar,
        Decoder::Op::FrintMScalar,
        Decoder::Op::FrintZScalar,
        Decoder::Op::FrintAScalar,
        Decoder::Op::Unknown,
        Decoder::Op::FrintXScalar,
        Decoder::Op::FrintIScalar
    };

    if (opcode >= 16 && opcode <= 19)
    {
        if (out.elementSize == 2) return;

        static const Decoder::Op ROUND_TO_INTEGRAL_OPS[4] =
        {
            Decoder::Op::Frint32ZScalar,
            Decoder::Op::Frint32XScalar,
            Decoder::Op::Frint64ZScalar,
            Decoder::Op::Frint64XScalar
        };

        out.op = ROUND_TO_INTEGRAL_OPS[opcode - 16];
        return;
    }

    if (opcode >= 16) return;

    out.op = ONE_SOURCE_OPS[opcode];
}

static void DecodeFpDataProcessingTwo(Types::U32 raw, Decoder::Instruction& out)
{
    static const Decoder::Op TWO_SOURCE_OPS[16] =
    {
        Decoder::Op::FmulScalar,
        Decoder::Op::FdivScalar,
        Decoder::Op::FaddScalar,
        Decoder::Op::FsubScalar,
        Decoder::Op::FmaxScalar,
        Decoder::Op::FminScalar,
        Decoder::Op::FmaxnmScalar,
        Decoder::Op::FminnmScalar,
        Decoder::Op::FnmulScalar,
        Decoder::Op::Unknown,
        Decoder::Op::Unknown,
        Decoder::Op::Unknown,
        Decoder::Op::Unknown,
        Decoder::Op::Unknown,
        Decoder::Op::Unknown,
        Decoder::Op::Unknown
    };

    SetCommonRegisters(raw, out);

    if (!FloatingElementSize(Bits(raw, 23, 22), out.elementSize)) return;

    out.op = TWO_SOURCE_OPS[Bits(raw, 15, 12)];
}

static void DecodeFpDataProcessingThree(Types::U32 raw, Decoder::Instruction& out)
{
    static const Decoder::Op THREE_SOURCE_OPS[4] =
    {
        Decoder::Op::FmaddScalar,
        Decoder::Op::FmsubScalar,
        Decoder::Op::FnmaddScalar,
        Decoder::Op::FnmsubScalar
    };

    SetCommonRegisters(raw, out);
    out.ra = static_cast<Types::U8>(Bits(raw, 14, 10));

    if (!FloatingElementSize(Bits(raw, 23, 22), out.elementSize)) return;

    out.op = THREE_SOURCE_OPS[(Bit(raw, 21) << 1) | Bit(raw, 15)];
}

static void DecodeFpCompare(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opcode2 = Bits(raw, 4, 0);

    if (Bits(raw, 15, 14) != 0) return;
    if ((opcode2 & 7u) != 0) return;

    SetCommonRegisters(raw, out);

    if (!FloatingElementSize(Bits(raw, 23, 22), out.elementSize)) return;

    out.setsFlags = true;
    out.index = static_cast<Types::U8>((opcode2 >> 3) & 1u);
    out.op = ((opcode2 & 16u) != 0) ? Decoder::Op::FcmpeScalar : Decoder::Op::FcmpScalar;
}

static void DecodeFpConditional(Types::U32 raw, Decoder::Instruction& out)
{
    SetCommonRegisters(raw, out);
    out.condition = static_cast<Types::U8>(Bits(raw, 15, 12));

    if (!FloatingElementSize(Bits(raw, 23, 22), out.elementSize)) return;

    if (Bits(raw, 11, 10) == 3)
    {
        out.op = Decoder::Op::FcselScalar;
        return;
    }

    out.nzcv = static_cast<Types::U8>(Bits(raw, 3, 0));
    out.setsFlags = true;
    out.op = Bit(raw, 4) ? Decoder::Op::FccmpeScalar : Decoder::Op::FccmpScalar;
}

static void DecodeFpImmediate(Types::U32 raw, Decoder::Instruction& out)
{
    if (Bits(raw, 9, 5) != 0) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));

    if (!FloatingElementSize(Bits(raw, 23, 22), out.elementSize)) return;

    const Types::U32 imm8 = Bits(raw, 20, 13);

    out.immediate = (out.elementSize == 2)
        ? static_cast<Types::I64>(ExpandHalfImmediate(imm8))
        : static_cast<Types::I64>(ExpandModifiedImmediate(15, (out.elementSize == 8) ? 1u : 0u, imm8));
    out.op = Decoder::Op::FmovScalarImm;
}

static void DecodeFpFixedPointConversion(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 type = Bits(raw, 23, 22);
    const Types::U32 rmode = Bits(raw, 20, 19);
    const Types::U32 opcode = Bits(raw, 18, 16);
    const Types::U32 scale = Bits(raw, 15, 10);
    const bool wide = Bit(raw, 31) != 0;

    if (!wide && (scale & 0x20u) == 0) return;
    if (rmode != 0 && rmode != 3) return;
    if (rmode == 0 && opcode != 2 && opcode != 3) return;
    if (rmode == 3 && opcode != 0 && opcode != 1) return;

    Types::U8 elementSize = 0;

    if (!FloatingElementSize(type, elementSize)) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.elementSize = elementSize;
    out.is64Bit = wide;
    out.immediate = static_cast<Types::I64>(64u - scale);

    if (rmode == 0)
    {
        out.isSigned = opcode == 2;
        out.op = (opcode == 2) ? Decoder::Op::ScvtfScalar : Decoder::Op::UcvtfScalar;
        return;
    }

    out.isSigned = opcode == 0;
    out.op = (opcode == 0) ? Decoder::Op::FcvtzsScalar : Decoder::Op::FcvtzuScalar;
}

static void DecodeFpScalar(Types::U32 raw, Decoder::Instruction& out)
{
    if (Bit(raw, 21) == 0)
    {
        DecodeFpFixedPointConversion(raw, out);
        return;
    }

    if (Bits(raw, 15, 10) == 0)
    {
        DecodeFpConversion(raw, out);
        return;
    }

    if (Bit(raw, 31) != 0) return;

    const Types::U32 mode = Bits(raw, 11, 10);

    if (mode == 1 || mode == 3) { DecodeFpConditional(raw, out); return; }
    if (mode == 2) { DecodeFpDataProcessingTwo(raw, out); return; }

    if (Bit(raw, 12) != 0) { DecodeFpImmediate(raw, out); return; }
    if (Bit(raw, 13) != 0) { DecodeFpCompare(raw, out); return; }
    if (Bit(raw, 14) != 0) { DecodeFpDataProcessingOne(raw, out); return; }
}

static void DecodeSimdLoadStoreMultiple(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opcode = Bits(raw, 15, 12);
    const Types::U32 size = Bits(raw, 11, 10);
    const Types::U32 isLoad = Bit(raw, 22);
    const bool wide = Bit(raw, 30) != 0;

    Types::U32 registers = 0;
    Types::U32 structures = 1;

    if (opcode == 0) { registers = 4; structures = 4; }
    if (opcode == 2) { registers = 4; structures = 1; }
    if (opcode == 4) { registers = 3; structures = 3; }
    if (opcode == 6) { registers = 3; structures = 1; }
    if (opcode == 7) { registers = 1; structures = 1; }
    if (opcode == 8) { registers = 2; structures = 2; }
    if (opcode == 10) { registers = 2; structures = 1; }

    if (registers == 0) return;
    if (structures > 1 && size == 3 && !wide) return;

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.elementSize = static_cast<Types::U8>(1u << size);
    out.elementCount = static_cast<Types::U8>(registers);
    out.index2 = static_cast<Types::U8>(structures);
    out.is64Bit = wide;
    out.accessSize = static_cast<Types::U8>(wide ? 16u : 8u);

    if (Bit(raw, 23) != 0)
    {
        out.rm = static_cast<Types::U8>(Bits(raw, 20, 16));
        out.indexMode = Decoder::IndexMode::PostIndex;
        out.immediate = static_cast<Types::I64>(registers) * static_cast<Types::I64>(out.accessSize);
    }

    static const Decoder::Op LOAD_OPS[4] =
    {
        Decoder::Op::Ld1Multiple,
        Decoder::Op::Ld2Multiple,
        Decoder::Op::Ld3Multiple,
        Decoder::Op::Ld4Multiple
    };

    static const Decoder::Op STORE_OPS[4] =
    {
        Decoder::Op::St1Multiple,
        Decoder::Op::St2Multiple,
        Decoder::Op::St3Multiple,
        Decoder::Op::St4Multiple
    };

    out.op = isLoad ? LOAD_OPS[structures - 1] : STORE_OPS[structures - 1];
}

static void DecodeSimdLoadStoreSingle(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 opcode = Bits(raw, 15, 13);
    const Types::U32 selectBit = Bit(raw, 12);
    const Types::U32 size = Bits(raw, 11, 10);
    const Types::U32 replicate = Bit(raw, 21);
    const Types::U32 isLoad = Bit(raw, 22);
    const bool wide = Bit(raw, 30) != 0;

    const Types::U32 structures = (((opcode & 1u) << 1) | replicate) + 1u;

    Types::U32 scale = opcode >> 1;
    Types::U32 index = 0;

    if (scale == 3)
    {
        if (isLoad == 0) return;
        if (selectBit != 0) return;

        scale = size;

        out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
        out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
        out.elementSize = static_cast<Types::U8>(1u << scale);
        out.elementCount = static_cast<Types::U8>(structures);
        out.is64Bit = wide;
        out.accessSize = static_cast<Types::U8>(1u << scale);

        if (Bit(raw, 23) != 0)
        {
            out.rm = static_cast<Types::U8>(Bits(raw, 20, 16));
            out.indexMode = Decoder::IndexMode::PostIndex;
            out.immediate = static_cast<Types::I64>(structures) * static_cast<Types::I64>(out.accessSize);
        }

        static const Decoder::Op REPLICATE_OPS[4] =
        {
            Decoder::Op::Ld1Replicate,
            Decoder::Op::Ld2Replicate,
            Decoder::Op::Ld3Replicate,
            Decoder::Op::Ld4Replicate
        };

        out.op = REPLICATE_OPS[structures - 1];
        return;
    }

    if (scale == 0)
    {
        index = (Bit(raw, 30) << 3) | (selectBit << 2) | size;
    }
    else if (scale == 1)
    {
        if ((size & 1u) != 0) return;
        index = (Bit(raw, 30) << 2) | (selectBit << 1) | (size >> 1);
    }
    else
    {
        if ((size & 2u) != 0) return;

        if ((size & 1u) != 0)
        {
            if (selectBit != 0) return;
            scale = 3;
            index = Bit(raw, 30);
        }
        else
        {
            index = (Bit(raw, 30) << 1) | selectBit;
        }
    }

    out.rd = static_cast<Types::U8>(Bits(raw, 4, 0));
    out.rn = static_cast<Types::U8>(Bits(raw, 9, 5));
    out.elementSize = static_cast<Types::U8>(1u << scale);
    out.elementCount = static_cast<Types::U8>(structures);
    out.index = static_cast<Types::U8>(index);
    out.is64Bit = wide;
    out.accessSize = static_cast<Types::U8>(1u << scale);

    if (Bit(raw, 23) != 0)
    {
        out.rm = static_cast<Types::U8>(Bits(raw, 20, 16));
        out.indexMode = Decoder::IndexMode::PostIndex;
        out.immediate = static_cast<Types::I64>(structures) * static_cast<Types::I64>(out.accessSize);
    }

    static const Decoder::Op SINGLE_LOAD_OPS[4] =
    {
        Decoder::Op::Ld1Single,
        Decoder::Op::Ld2Single,
        Decoder::Op::Ld3Single,
        Decoder::Op::Ld4Single
    };

    static const Decoder::Op SINGLE_STORE_OPS[4] =
    {
        Decoder::Op::St1Single,
        Decoder::Op::St2Single,
        Decoder::Op::St3Single,
        Decoder::Op::St4Single
    };

    out.op = isLoad ? SINGLE_LOAD_OPS[structures - 1] : SINGLE_STORE_OPS[structures - 1];
}

static void DecodeSimdLoadStoreStructures(Types::U32 raw, Decoder::Instruction& out)
{
    if (Bit(raw, 31) != 0 || Bits(raw, 27, 26) != 3) return;

    if (Bit(raw, 24) != 0)
    {
        if (Bit(raw, 23) == 0 && Bits(raw, 20, 16) != 0) return;
        DecodeSimdLoadStoreSingle(raw, out);
        return;
    }

    if (Bit(raw, 21) != 0) return;
    if (Bit(raw, 23) == 0 && Bits(raw, 20, 16) != 0) return;

    DecodeSimdLoadStoreMultiple(raw, out);
}

static void DecodeSimdFpDataProcessing(Types::U32 raw, Decoder::Instruction& out)
{
    const Types::U32 family = Bits(raw, 28, 25);

    if (family == 0xF && Bit(raw, 30) == 0)
    {
        if (Bit(raw, 29) != 0) return;

        if (Bit(raw, 24) != 0)
        {
            if (Bit(raw, 31) != 0) return;

            DecodeFpDataProcessingThree(raw, out);
            return;
        }

        DecodeFpScalar(raw, out);
        return;
    }

    if ((raw & 0xFF000000u) == 0xCE000000u)
    {
        DecodeCryptoSha3(raw, out);
        return;
    }

    if (Bit(raw, 31) != 0) return;

    if (family == 0xF)
    {
        if ((raw & 0xFF3E0C00u) == 0x5E280800u) { DecodeCryptoTwoRegister(raw, out); return; }
        if ((raw & 0xFF208C00u) == 0x5E000000u) { DecodeCryptoThreeRegister(raw, out); return; }
        if ((raw & 0xDFE08400u) == 0x5E000400u) { DecodeSimdScalarCopy(raw, out); return; }
        if ((raw & 0xDF200400u) == 0x5E200400u) { DecodeSimdScalarThreeSame(raw, out); return; }
        if ((raw & 0xDF3E0C00u) == 0x5E300800u) { DecodeSimdScalarPairwise(raw, out); return; }
        if ((raw & 0xDF3E0C00u) == 0x5E200800u) { DecodeSimdScalarTwoRegisterMisc(raw, out); return; }
        if ((raw & 0xDF800400u) == 0x5F000400u) { DecodeSimdScalarShiftImmediate(raw, out); return; }
        if ((raw & 0xDF000400u) == 0x5F000000u) { DecodeSimdScalarIndexedElement(raw, out); return; }
        return;
    }

    if (family != 7) return;

    if ((raw & 0xFF3E0C00u) == 0x4E280800u) { DecodeCryptoAes(raw, out); return; }
    if ((raw & 0x9FF80400u) == 0x0F000400u) { DecodeSimdModifiedImmediate(raw, out); return; }
    if ((raw & 0x9F800400u) == 0x0F000400u) { DecodeSimdShiftImmediate(raw, out); return; }
    if ((raw & 0x9FE08400u) == 0x0E000400u) { DecodeSimdCopy(raw, out); return; }
    if ((raw & 0x9F200400u) == 0x0E200400u) { DecodeSimdThreeSame(raw, out); return; }
    if ((raw & 0x9F208400u) == 0x0E008400u) { DecodeSimdThreeSameExtra(raw, out); return; }
    if ((raw & 0x9F600400u) == 0x0E400400u) { DecodeSimdThreeSameFp16(raw, out); return; }
    if ((raw & 0x9F3E0C00u) == 0x0E380800u) { DecodeSimdTwoRegisterMiscFp16(raw, out); return; }
    if ((raw & 0x9F000400u) == 0x0F000000u) { DecodeSimdIndexedElement(raw, out); return; }
    if ((raw & 0x9F200C00u) == 0x0E200000u) { DecodeSimdThreeDifferent(raw, out); return; }
    if ((raw & 0x9F3E0C00u) == 0x0E300800u) { DecodeSimdAcrossLanes(raw, out); return; }
    if ((raw & 0x9F3E0C00u) == 0x0E200800u) { DecodeSimdTwoRegisterMisc(raw, out); return; }
    if ((raw & 0xBF208C00u) == 0x0E000000u) { DecodeSimdTableLookup(raw, out); return; }
    if ((raw & 0xBF208C00u) == 0x0E000800u) { DecodeSimdPermute(raw, out); return; }
    if ((raw & 0xBF208400u) == 0x2E000000u) { DecodeSimdExtract(raw, out); return; }
}

static void DecodeSimdFp(Types::U32 raw, Decoder::Instruction& out)
{
    out.group = Decoder::Group::SimdFp;

    DecodeSimdFpDataProcessing(raw, out);
}

static void DecodeSve(Types::U32 raw, Decoder::Instruction& out)
{
    out.group = Decoder::Group::Sve;
}

static void DecodeReserved(Types::U32 raw, Decoder::Instruction& out)
{
    if (Bits(raw, 31, 16) != 0) return;

    out.immediate = static_cast<Types::I64>(Bits(raw, 15, 0));
    out.op = Decoder::Op::Udf;
}

static void DecodeUnallocated(Types::U32 raw, Decoder::Instruction& out)
{
    out.group = Decoder::Group::Unknown;
}

static const DecodeFunction TOP_LEVEL_TABLE[TOP_LEVEL_SLOTS] =
{
    DecodeReserved,
    DecodeUnallocated,
    DecodeSve,
    DecodeUnallocated,
    DecodeLoadStore,
    DecodeDataProcessingRegister,
    DecodeLoadStore,
    DecodeSimdFp,
    DecodeDataProcessingImmediate,
    DecodeDataProcessingImmediate,
    DecodeBranchSystem,
    DecodeBranchSystem,
    DecodeLoadStore,
    DecodeDataProcessingRegister,
    DecodeLoadStore,
    DecodeSimdFp
};

static constexpr Types::U32 DECODE_CACHE_SLOTS = 2048;
static constexpr Types::U32 DECODE_CACHE_MASK = DECODE_CACHE_SLOTS - 1;
static constexpr Types::U32 DECODE_CACHE_MIX = 2654435761u;

struct alignas(64) DecodeLine
{
    Types::U32 tag;
    bool valid;
    Decoder::Instruction instruction;
};

static DecodeLine decodeCache[DECODE_CACHE_SLOTS];

static Types::U32 DecodeSlot(Types::U32 raw)
{
    return ((raw * DECODE_CACHE_MIX) >> 13) & DECODE_CACHE_MASK;
}

Types::Status Decoder::Initialise()
{
    for (Types::U32 index = 0; index < TOP_LEVEL_SLOTS; ++index)
    {
        if (TOP_LEVEL_TABLE[index] == nullptr) return Types::Status::Fault;
    }

    for (Types::U32 index = 0; index < DECODE_CACHE_SLOTS; ++index)
    {
        decodeCache[index].valid = false;
    }

    return Types::Status::Ok;
}

const Decoder::Instruction* Decoder::DecodeCached(Types::U32 raw)
{
    DecodeLine& line = decodeCache[DecodeSlot(raw)];

    if (line.valid && line.tag == raw) return &line.instruction;

    Instruction decoded = {};

    ResetInstruction(raw, decoded);

    TOP_LEVEL_TABLE[Bits(raw, 28, 25)](raw, decoded);

    if (decoded.op != Op::Unknown) decoded.group = GroupOf(decoded.op);

    line.instruction = decoded;
    line.tag = raw;
    line.valid = true;

    return &line.instruction;
}

Types::Status Decoder::Decode(Types::U32 raw, Instruction& instruction)
{
    instruction = *Decoder::DecodeCached(raw);

    return Types::Status::Ok;
}

Decoder::Group Decoder::GroupOf(Op op)
{
    if (op > Op::SimdFpStart && op < Op::SveStart) return Group::SimdFp;

    switch (op)
    {
        case Op::Adr:
        case Op::Adrp:
        case Op::AddImm:
        case Op::AddsImm:
        case Op::SubImm:
        case Op::SubsImm:
        case Op::AndImm:
        case Op::OrrImm:
        case Op::EorImm:
        case Op::AndsImm:
        case Op::Movn:
        case Op::Movz:
        case Op::Movk:
        case Op::Sbfm:
        case Op::Bfm:
        case Op::Ubfm:
        case Op::Extr:
            return Group::DataProcessingImmediate;

        case Op::AddShifted:
        case Op::AddsShifted:
        case Op::SubShifted:
        case Op::SubsShifted:
        case Op::AddExtended:
        case Op::AddsExtended:
        case Op::SubExtended:
        case Op::SubsExtended:
        case Op::AndShifted:
        case Op::BicShifted:
        case Op::OrrShifted:
        case Op::OrnShifted:
        case Op::EorShifted:
        case Op::EonShifted:
        case Op::AndsShifted:
        case Op::BicsShifted:
        case Op::Adc:
        case Op::Adcs:
        case Op::Sbc:
        case Op::Sbcs:
        case Op::CcmnImm:
        case Op::CcmpImm:
        case Op::CcmnReg:
        case Op::CcmpReg:
        case Op::Csel:
        case Op::Csinc:
        case Op::Csinv:
        case Op::Csneg:
        case Op::Madd:
        case Op::Msub:
        case Op::Smaddl:
        case Op::Smsubl:
        case Op::Umaddl:
        case Op::Umsubl:
        case Op::Smulh:
        case Op::Umulh:
        case Op::Udiv:
        case Op::Sdiv:
        case Op::Lslv:
        case Op::Lsrv:
        case Op::Asrv:
        case Op::Rorv:
        case Op::Rbit:
        case Op::Rev16:
        case Op::Rev32:
        case Op::Rev:
        case Op::Clz:
        case Op::Cls:
        case Op::Crc32:
        case Op::Crc32c:
        case Op::Rmif:
        case Op::Setf8:
        case Op::Setf16:
            return Group::DataProcessingRegister;

        case Op::B:
        case Op::Bl:
        case Op::BCond:
        case Op::Cbz:
        case Op::Cbnz:
        case Op::Tbz:
        case Op::Tbnz:
        case Op::Br:
        case Op::Blr:
        case Op::Ret:
        case Op::Braa:
        case Op::Brab:
        case Op::Blraa:
        case Op::Blrab:
        case Op::Retaa:
        case Op::Retab:
        case Op::Eret:
        case Op::Eretaa:
        case Op::Eretab:
            return Group::Branch;

        case Op::Svc:
        case Op::Hvc:
        case Op::Smc:
        case Op::Brk:
        case Op::Hlt:
        case Op::Nop:
        case Op::Yield:
        case Op::Wfe:
        case Op::Wfi:
        case Op::Sev:
        case Op::Sevl:
        case Op::Dsb:
        case Op::Dmb:
        case Op::Isb:
        case Op::Sb:
        case Op::Clrex:
        case Op::Msr:
        case Op::Mrs:
        case Op::MsrImm:
        case Op::Sys:
        case Op::Sysl:
        case Op::BtiHint:
            return Group::System;

        case Op::LdrLiteral:
        case Op::LdrswLiteral:
        case Op::StrImm:
        case Op::LdrImm:
        case Op::LdrsImm:
        case Op::StrReg:
        case Op::LdrReg:
        case Op::LdrsReg:
        case Op::Sturb:
        case Op::Ldurb:
        case Op::Stur:
        case Op::Ldur:
        case Op::Ldursw:
        case Op::Stp:
        case Op::Ldp:
        case Op::Ldpsw:
        case Op::Stxr:
        case Op::Ldxr:
        case Op::Stlxr:
        case Op::Ldaxr:
        case Op::Stlr:
        case Op::Ldar:
        case Op::Ldapr:
        case Op::Cas:
        case Op::Casp:
        case Op::Swp:
        case Op::LdAdd:
        case Op::LdClr:
        case Op::LdEor:
        case Op::LdSet:
        case Op::LdSmax:
        case Op::LdSmin:
        case Op::LdUmax:
        case Op::LdUmin:
        case Op::Prfm:
        case Op::Stxp:
        case Op::Ldxp:
        case Op::Ldraa:
        case Op::Ldrab:
        case Op::Ldtr:
        case Op::Ldtrb:
        case Op::Ldtrh:
        case Op::Ldtrsb:
        case Op::Ldtrsh:
        case Op::Ldtrsw:
        case Op::Sttr:
        case Op::Sttrb:
        case Op::Sttrh:
            return Group::LoadStore;

        case Op::Pacia:
        case Op::Pacib:
        case Op::Pacda:
        case Op::Pacdb:
        case Op::Pacga:
        case Op::Autia:
        case Op::Autib:
        case Op::Autda:
        case Op::Autdb:
        case Op::Xpaci:
        case Op::Xpacd:
            return Group::PointerAuth;

        case Op::Irg:
        case Op::Addg:
        case Op::Subg:
        case Op::Gmi:
        case Op::Subp:
        case Op::Subps:
            return Group::MemoryTagging;

        case Op::Udf:
            return Group::Unknown;

        default:
            return Group::Unknown;
    }
}

const char* Decoder::OpName(Op op)
{
    switch (op)
    {
        case Op::Unknown: return "unknown";
        case Op::Adr: return "adr";
        case Op::Adrp: return "adrp";
        case Op::AddImm: return "add_imm";
        case Op::AddsImm: return "adds_imm";
        case Op::SubImm: return "sub_imm";
        case Op::SubsImm: return "subs_imm";
        case Op::AndImm: return "and_imm";
        case Op::OrrImm: return "orr_imm";
        case Op::EorImm: return "eor_imm";
        case Op::AndsImm: return "ands_imm";
        case Op::Movn: return "movn";
        case Op::Movz: return "movz";
        case Op::Movk: return "movk";
        case Op::Sbfm: return "sbfm";
        case Op::Bfm: return "bfm";
        case Op::Ubfm: return "ubfm";
        case Op::Extr: return "extr";
        case Op::AddShifted: return "add_shifted";
        case Op::AddsShifted: return "adds_shifted";
        case Op::SubShifted: return "sub_shifted";
        case Op::SubsShifted: return "subs_shifted";
        case Op::AddExtended: return "add_extended";
        case Op::AddsExtended: return "adds_extended";
        case Op::SubExtended: return "sub_extended";
        case Op::SubsExtended: return "subs_extended";
        case Op::AndShifted: return "and_shifted";
        case Op::BicShifted: return "bic_shifted";
        case Op::OrrShifted: return "orr_shifted";
        case Op::OrnShifted: return "orn_shifted";
        case Op::EorShifted: return "eor_shifted";
        case Op::EonShifted: return "eon_shifted";
        case Op::AndsShifted: return "ands_shifted";
        case Op::BicsShifted: return "bics_shifted";
        case Op::Adc: return "adc";
        case Op::Adcs: return "adcs";
        case Op::Sbc: return "sbc";
        case Op::Sbcs: return "sbcs";
        case Op::CcmnImm: return "ccmn_imm";
        case Op::CcmpImm: return "ccmp_imm";
        case Op::CcmnReg: return "ccmn_reg";
        case Op::CcmpReg: return "ccmp_reg";
        case Op::Csel: return "csel";
        case Op::Csinc: return "csinc";
        case Op::Csinv: return "csinv";
        case Op::Csneg: return "csneg";
        case Op::Madd: return "madd";
        case Op::Msub: return "msub";
        case Op::Smaddl: return "smaddl";
        case Op::Smsubl: return "smsubl";
        case Op::Umaddl: return "umaddl";
        case Op::Umsubl: return "umsubl";
        case Op::Smulh: return "smulh";
        case Op::Umulh: return "umulh";
        case Op::Udiv: return "udiv";
        case Op::Sdiv: return "sdiv";
        case Op::Lslv: return "lslv";
        case Op::Lsrv: return "lsrv";
        case Op::Asrv: return "asrv";
        case Op::Rorv: return "rorv";
        case Op::Rbit: return "rbit";
        case Op::Rev16: return "rev16";
        case Op::Rev32: return "rev32";
        case Op::Rev: return "rev";
        case Op::Clz: return "clz";
        case Op::Cls: return "cls";
        case Op::Crc32: return "crc32";
        case Op::Crc32c: return "crc32c";
        case Op::B: return "b";
        case Op::Bl: return "bl";
        case Op::BCond: return "b_cond";
        case Op::Cbz: return "cbz";
        case Op::Cbnz: return "cbnz";
        case Op::Tbz: return "tbz";
        case Op::Tbnz: return "tbnz";
        case Op::Br: return "br";
        case Op::Blr: return "blr";
        case Op::Ret: return "ret";
        case Op::Braa: return "braa";
        case Op::Brab: return "brab";
        case Op::Blraa: return "blraa";
        case Op::Blrab: return "blrab";
        case Op::Retaa: return "retaa";
        case Op::Retab: return "retab";
        case Op::Eret: return "eret";
        case Op::Eretaa: return "eretaa";
        case Op::Eretab: return "eretab";
        case Op::Svc: return "svc";
        case Op::Hvc: return "hvc";
        case Op::Smc: return "smc";
        case Op::Brk: return "brk";
        case Op::Hlt: return "hlt";
        case Op::Nop: return "nop";
        case Op::Yield: return "yield";
        case Op::Wfe: return "wfe";
        case Op::Wfi: return "wfi";
        case Op::Sev: return "sev";
        case Op::Sevl: return "sevl";
        case Op::Dsb: return "dsb";
        case Op::Dmb: return "dmb";
        case Op::Isb: return "isb";
        case Op::Sb: return "sb";
        case Op::Clrex: return "clrex";
        case Op::Msr: return "msr";
        case Op::Mrs: return "mrs";
        case Op::MsrImm: return "msr_imm";
        case Op::Sys: return "sys";
        case Op::Sysl: return "sysl";
        case Op::LdrLiteral: return "ldr_literal";
        case Op::LdrswLiteral: return "ldrsw_literal";
        case Op::StrImm: return "str_imm";
        case Op::LdrImm: return "ldr_imm";
        case Op::LdrsImm: return "ldrs_imm";
        case Op::StrReg: return "str_reg";
        case Op::LdrReg: return "ldr_reg";
        case Op::LdrsReg: return "ldrs_reg";
        case Op::Sturb: return "sturb";
        case Op::Ldurb: return "ldurb";
        case Op::Stur: return "stur";
        case Op::Ldur: return "ldur";
        case Op::Ldursw: return "ldursw";
        case Op::Stp: return "stp";
        case Op::Ldp: return "ldp";
        case Op::Ldpsw: return "ldpsw";
        case Op::Stxr: return "stxr";
        case Op::Ldxr: return "ldxr";
        case Op::Stlxr: return "stlxr";
        case Op::Ldaxr: return "ldaxr";
        case Op::Stlr: return "stlr";
        case Op::Ldar: return "ldar";
        case Op::Ldapr: return "ldapr";
        case Op::Cas: return "cas";
        case Op::Casp: return "casp";
        case Op::Swp: return "swp";
        case Op::LdAdd: return "ldadd";
        case Op::LdClr: return "ldclr";
        case Op::LdEor: return "ldeor";
        case Op::LdSet: return "ldset";
        case Op::LdSmax: return "ldsmax";
        case Op::LdSmin: return "ldsmin";
        case Op::LdUmax: return "ldumax";
        case Op::LdUmin: return "ldumin";
        case Op::Prfm: return "prfm";
        case Op::Pacia: return "pacia";
        case Op::Pacib: return "pacib";
        case Op::Pacda: return "pacda";
        case Op::Pacdb: return "pacdb";
        case Op::Pacga: return "pacga";
        case Op::Autia: return "autia";
        case Op::Autib: return "autib";
        case Op::Autda: return "autda";
        case Op::Autdb: return "autdb";
        case Op::Xpaci: return "xpaci";
        case Op::Xpacd: return "xpacd";
        case Op::Irg: return "irg";
        case Op::Addg: return "addg";
        case Op::Subg: return "subg";
        case Op::Gmi: return "gmi";
        case Op::BtiHint: return "bti";
        case Op::Stxp: return "stxp";
        case Op::Ldxp: return "ldxp";
        case Op::Ldraa: return "ldraa";
        case Op::Ldrab: return "ldrab";
        case Op::Subp: return "subp";
        case Op::Subps: return "subps";
        case Op::Rmif: return "rmif";
        case Op::Setf8: return "setf8";
        case Op::Setf16: return "setf16";
        case Op::Udf: return "udf";
        case Op::Ldtr: return "ldtr";
        case Op::Ldtrb: return "ldtrb";
        case Op::Ldtrh: return "ldtrh";
        case Op::Ldtrsb: return "ldtrsb";
        case Op::Ldtrsh: return "ldtrsh";
        case Op::Ldtrsw: return "ldtrsw";
        case Op::Sttr: return "sttr";
        case Op::Sttrb: return "sttrb";
        case Op::Sttrh: return "sttrh";
        case Op::FpStr: return "fp_str";
        case Op::FpLdr: return "fp_ldr";
        case Op::FpLdrLiteral: return "fp_ldr_literal";
        case Op::FpStp: return "fp_stp";
        case Op::FpLdp: return "fp_ldp";
        case Op::MoviVec: return "movi_vec";
        case Op::MvniVec: return "mvni_vec";
        case Op::OrrVecImm: return "orr_vec_imm";
        case Op::BicVecImm: return "bic_vec_imm";
        case Op::FmovVecImm: return "fmov_vec_imm";
        case Op::DupElement: return "dup_element";
        case Op::DupGeneral: return "dup_general";
        case Op::InsGeneral: return "ins_general";
        case Op::InsElement: return "ins_element";
        case Op::Umov: return "umov";
        case Op::Smov: return "smov";
        case Op::AddVec: return "add_vec";
        case Op::SubVec: return "sub_vec";
        case Op::AndVec: return "and_vec";
        case Op::BicVec: return "bic_vec";
        case Op::OrrVec: return "orr_vec";
        case Op::OrnVec: return "orn_vec";
        case Op::EorVec: return "eor_vec";
        case Op::BslVec: return "bsl_vec";
        case Op::BitVec: return "bit_vec";
        case Op::BifVec: return "bif_vec";
        case Op::MulVec: return "mul_vec";
        case Op::MlaVec: return "mla_vec";
        case Op::MlsVec: return "mls_vec";
        case Op::PmulVec: return "pmul_vec";
        case Op::SmaxVec: return "smax_vec";
        case Op::SminVec: return "smin_vec";
        case Op::UmaxVec: return "umax_vec";
        case Op::UminVec: return "umin_vec";
        case Op::SmaxpVec: return "smaxp_vec";
        case Op::SminpVec: return "sminp_vec";
        case Op::UmaxpVec: return "umaxp_vec";
        case Op::UminpVec: return "uminp_vec";
        case Op::SabdVec: return "sabd_vec";
        case Op::UabdVec: return "uabd_vec";
        case Op::SabaVec: return "saba_vec";
        case Op::UabaVec: return "uaba_vec";
        case Op::CmeqVec: return "cmeq_vec";
        case Op::CmgtVec: return "cmgt_vec";
        case Op::CmgeVec: return "cmge_vec";
        case Op::CmhiVec: return "cmhi_vec";
        case Op::CmhsVec: return "cmhs_vec";
        case Op::CmtstVec: return "cmtst_vec";
        case Op::AddpVec: return "addp_vec";
        case Op::SshlVec: return "sshl_vec";
        case Op::UshlVec: return "ushl_vec";
        case Op::SqaddVec: return "sqadd_vec";
        case Op::UqaddVec: return "uqadd_vec";
        case Op::SqsubVec: return "sqsub_vec";
        case Op::UqsubVec: return "uqsub_vec";
        case Op::FaddVec: return "fadd_vec";
        case Op::FsubVec: return "fsub_vec";
        case Op::FmulVec: return "fmul_vec";
        case Op::FdivVec: return "fdiv_vec";
        case Op::FmaxVec: return "fmax_vec";
        case Op::FminVec: return "fmin_vec";
        case Op::FabdVec: return "fabd_vec";
        case Op::FcmeqVec: return "fcmeq_vec";
        case Op::FcmgeVec: return "fcmge_vec";
        case Op::FcmgtVec: return "fcmgt_vec";
        case Op::FmlaVec: return "fmla_vec";
        case Op::FmlsVec: return "fmls_vec";
        case Op::NotVec: return "not_vec";
        case Op::RbitVec: return "rbit_vec";
        case Op::NegVec: return "neg_vec";
        case Op::AbsVec: return "abs_vec";
        case Op::CntVec: return "cnt_vec";
        case Op::ClzVec: return "clz_vec";
        case Op::ClsVec: return "cls_vec";
        case Op::Rev16Vec: return "rev16_vec";
        case Op::Rev32Vec: return "rev32_vec";
        case Op::Rev64Vec: return "rev64_vec";
        case Op::CmeqZeroVec: return "cmeq_zero_vec";
        case Op::CmgtZeroVec: return "cmgt_zero_vec";
        case Op::CmgeZeroVec: return "cmge_zero_vec";
        case Op::CmleZeroVec: return "cmle_zero_vec";
        case Op::CmltZeroVec: return "cmlt_zero_vec";
        case Op::XtnVec: return "xtn_vec";
        case Op::SshllVec: return "sshll_vec";
        case Op::UshllVec: return "ushll_vec";
        case Op::FnegVec: return "fneg_vec";
        case Op::FabsVec: return "fabs_vec";
        case Op::FsqrtVec: return "fsqrt_vec";
        case Op::ScvtfVec: return "scvtf_vec";
        case Op::UcvtfVec: return "ucvtf_vec";
        case Op::FcvtzsVec: return "fcvtzs_vec";
        case Op::FcvtzuVec: return "fcvtzu_vec";
        case Op::AddvVec: return "addv_vec";
        case Op::SmaxvVec: return "smaxv_vec";
        case Op::SminvVec: return "sminv_vec";
        case Op::UmaxvVec: return "umaxv_vec";
        case Op::UminvVec: return "uminv_vec";
        case Op::SaddlvVec: return "saddlv_vec";
        case Op::UaddlvVec: return "uaddlv_vec";
        case Op::ShlVec: return "shl_vec";
        case Op::SshrVec: return "sshr_vec";
        case Op::UshrVec: return "ushr_vec";
        case Op::SsraVec: return "ssra_vec";
        case Op::UsraVec: return "usra_vec";
        case Op::SriVec: return "sri_vec";
        case Op::SliVec: return "sli_vec";
        case Op::ShrnVec: return "shrn_vec";
        case Op::Zip1Vec: return "zip1_vec";
        case Op::Zip2Vec: return "zip2_vec";
        case Op::Uzp1Vec: return "uzp1_vec";
        case Op::Uzp2Vec: return "uzp2_vec";
        case Op::Trn1Vec: return "trn1_vec";
        case Op::Trn2Vec: return "trn2_vec";
        case Op::ExtVec: return "ext_vec";
        case Op::TblVec: return "tbl_vec";
        case Op::TbxVec: return "tbx_vec";
        case Op::SmullVec: return "smull_vec";
        case Op::UmullVec: return "umull_vec";
        case Op::SmlalVec: return "smlal_vec";
        case Op::UmlalVec: return "umlal_vec";
        case Op::SmlslVec: return "smlsl_vec";
        case Op::UmlslVec: return "umlsl_vec";
        case Op::SaddlVec: return "saddl_vec";
        case Op::UaddlVec: return "uaddl_vec";
        case Op::SsublVec: return "ssubl_vec";
        case Op::UsublVec: return "usubl_vec";
        case Op::PmullVec: return "pmull_vec";
        case Op::AddScalar: return "add_scalar";
        case Op::SubScalar: return "sub_scalar";
        case Op::CmeqScalar: return "cmeq_scalar";
        case Op::CmgtScalar: return "cmgt_scalar";
        case Op::CmgeScalar: return "cmge_scalar";
        case Op::CmhiScalar: return "cmhi_scalar";
        case Op::CmhsScalar: return "cmhs_scalar";
        case Op::CmtstScalar: return "cmtst_scalar";
        case Op::NegScalar: return "neg_scalar";
        case Op::AbsScalar: return "abs_scalar";
        case Op::AddpScalar: return "addp_scalar";
        case Op::ShlScalar: return "shl_scalar";
        case Op::SshrScalar: return "sshr_scalar";
        case Op::UshrScalar: return "ushr_scalar";
        case Op::FaddScalar: return "fadd_scalar";
        case Op::FsubScalar: return "fsub_scalar";
        case Op::FmulScalar: return "fmul_scalar";
        case Op::FdivScalar: return "fdiv_scalar";
        case Op::FmaxScalar: return "fmax_scalar";
        case Op::FminScalar: return "fmin_scalar";
        case Op::FmaxnmScalar: return "fmaxnm_scalar";
        case Op::FminnmScalar: return "fminnm_scalar";
        case Op::FnmulScalar: return "fnmul_scalar";
        case Op::FabsScalar: return "fabs_scalar";
        case Op::FnegScalar: return "fneg_scalar";
        case Op::FsqrtScalar: return "fsqrt_scalar";
        case Op::FmovScalarReg: return "fmov_scalar_reg";
        case Op::FmovScalarImm: return "fmov_scalar_imm";
        case Op::FcvtScalar: return "fcvt_scalar";
        case Op::FrintNScalar: return "frint_n_scalar";
        case Op::FrintPScalar: return "frint_p_scalar";
        case Op::FrintMScalar: return "frint_m_scalar";
        case Op::FrintZScalar: return "frint_z_scalar";
        case Op::FrintAScalar: return "frint_a_scalar";
        case Op::FrintXScalar: return "frint_x_scalar";
        case Op::FrintIScalar: return "frint_i_scalar";
        case Op::FmaddScalar: return "fmadd_scalar";
        case Op::FmsubScalar: return "fmsub_scalar";
        case Op::FnmaddScalar: return "fnmadd_scalar";
        case Op::FnmsubScalar: return "fnmsub_scalar";
        case Op::FcmpScalar: return "fcmp_scalar";
        case Op::FcmpeScalar: return "fcmpe_scalar";
        case Op::FccmpScalar: return "fccmp_scalar";
        case Op::FccmpeScalar: return "fccmpe_scalar";
        case Op::FcselScalar: return "fcsel_scalar";
        case Op::FmovToGeneral: return "fmov_to_general";
        case Op::FmovFromGeneral: return "fmov_from_general";
        case Op::ScvtfScalar: return "scvtf_scalar";
        case Op::UcvtfScalar: return "ucvtf_scalar";
        case Op::FcvtzsScalar: return "fcvtzs_scalar";
        case Op::FcvtzuScalar: return "fcvtzu_scalar";
        case Op::FcvtasScalar: return "fcvtas_scalar";
        case Op::FcvtauScalar: return "fcvtau_scalar";
        case Op::FcvtmsScalar: return "fcvtms_scalar";
        case Op::FcvtmuScalar: return "fcvtmu_scalar";
        case Op::FcvtnsScalar: return "fcvtns_scalar";
        case Op::FcvtnuScalar: return "fcvtnu_scalar";
        case Op::FcvtpsScalar: return "fcvtps_scalar";
        case Op::FcvtpuScalar: return "fcvtpu_scalar";
        case Op::Aese: return "aese";
        case Op::Aesd: return "aesd";
        case Op::Aesmc: return "aesmc";
        case Op::Aesimc: return "aesimc";
        case Op::Sha1c: return "sha1c";
        case Op::Sha1p: return "sha1p";
        case Op::Sha1m: return "sha1m";
        case Op::Sha1h: return "sha1h";
        case Op::Sha1su0: return "sha1su0";
        case Op::Sha1su1: return "sha1su1";
        case Op::Sha256h: return "sha256h";
        case Op::Sha256h2: return "sha256h2";
        case Op::Sha256su0: return "sha256su0";
        case Op::Sha256su1: return "sha256su1";
        case Op::PmullScalar: return "pmull_scalar";
        case Op::Ld1Multiple: return "ld1_multiple";
        case Op::Ld2Multiple: return "ld2_multiple";
        case Op::Ld3Multiple: return "ld3_multiple";
        case Op::Ld4Multiple: return "ld4_multiple";
        case Op::St1Multiple: return "st1_multiple";
        case Op::St2Multiple: return "st2_multiple";
        case Op::St3Multiple: return "st3_multiple";
        case Op::St4Multiple: return "st4_multiple";
        case Op::Ld1Single: return "ld1_single";
        case Op::Ld2Single: return "ld2_single";
        case Op::Ld3Single: return "ld3_single";
        case Op::Ld4Single: return "ld4_single";
        case Op::St1Single: return "st1_single";
        case Op::St2Single: return "st2_single";
        case Op::St3Single: return "st3_single";
        case Op::St4Single: return "st4_single";
        case Op::Ld1Replicate: return "ld1_replicate";
        case Op::Ld2Replicate: return "ld2_replicate";
        case Op::Ld3Replicate: return "ld3_replicate";
        case Op::Ld4Replicate: return "ld4_replicate";
        case Op::SdotVec: return "sdot_vec";
        case Op::UdotVec: return "udot_vec";
        case Op::UsdotVec: return "usdot_vec";
        case Op::SmmlaVec: return "smmla_vec";
        case Op::UmmlaVec: return "ummla_vec";
        case Op::UsmmlaVec: return "usmmla_vec";
        case Op::MulElem: return "mul_elem";
        case Op::MlaElem: return "mla_elem";
        case Op::MlsElem: return "mls_elem";
        case Op::SmullElem: return "smull_elem";
        case Op::UmullElem: return "umull_elem";
        case Op::SmlalElem: return "smlal_elem";
        case Op::UmlalElem: return "umlal_elem";
        case Op::SmlslElem: return "smlsl_elem";
        case Op::UmlslElem: return "umlsl_elem";
        case Op::FmulElem: return "fmul_elem";
        case Op::FmlaElem: return "fmla_elem";
        case Op::FmlsElem: return "fmls_elem";
        case Op::FmulxElem: return "fmulx_elem";
        case Op::SqdmulhElem: return "sqdmulh_elem";
        case Op::SqrdmulhElem: return "sqrdmulh_elem";
        case Op::SqdmullElem: return "sqdmull_elem";
        case Op::SqdmlalElem: return "sqdmlal_elem";
        case Op::SqdmlslElem: return "sqdmlsl_elem";
        case Op::SdotElem: return "sdot_elem";
        case Op::UdotElem: return "udot_elem";
        case Op::ShaddVec: return "shadd_vec";
        case Op::UhaddVec: return "uhadd_vec";
        case Op::SrhaddVec: return "srhadd_vec";
        case Op::UrhaddVec: return "urhadd_vec";
        case Op::ShsubVec: return "shsub_vec";
        case Op::UhsubVec: return "uhsub_vec";
        case Op::SqshlVec: return "sqshl_vec";
        case Op::UqshlVec: return "uqshl_vec";
        case Op::SrshlVec: return "srshl_vec";
        case Op::UrshlVec: return "urshl_vec";
        case Op::SqrshlVec: return "sqrshl_vec";
        case Op::UqrshlVec: return "uqrshl_vec";
        case Op::SqdmulhVec: return "sqdmulh_vec";
        case Op::SqrdmulhVec: return "sqrdmulh_vec";
        case Op::SqabsVec: return "sqabs_vec";
        case Op::SqnegVec: return "sqneg_vec";
        case Op::SrshrVec: return "srshr_vec";
        case Op::UrshrVec: return "urshr_vec";
        case Op::SrsraVec: return "srsra_vec";
        case Op::UrsraVec: return "ursra_vec";
        case Op::SqshlImmVec: return "sqshl_imm_vec";
        case Op::UqshlImmVec: return "uqshl_imm_vec";
        case Op::SqshluImmVec: return "sqshlu_imm_vec";
        case Op::RshrnVec: return "rshrn_vec";
        case Op::SqshrnVec: return "sqshrn_vec";
        case Op::UqshrnVec: return "uqshrn_vec";
        case Op::SqrshrnVec: return "sqrshrn_vec";
        case Op::UqrshrnVec: return "uqrshrn_vec";
        case Op::SqshrunVec: return "sqshrun_vec";
        case Op::SqrshrunVec: return "sqrshrun_vec";
        case Op::SqxtnVec: return "sqxtn_vec";
        case Op::UqxtnVec: return "uqxtn_vec";
        case Op::SqxtunVec: return "sqxtun_vec";
        case Op::ShllVec: return "shll_vec";
        case Op::AddhnVec: return "addhn_vec";
        case Op::SubhnVec: return "subhn_vec";
        case Op::RaddhnVec: return "raddhn_vec";
        case Op::RsubhnVec: return "rsubhn_vec";
        case Op::SaddwVec: return "saddw_vec";
        case Op::UaddwVec: return "uaddw_vec";
        case Op::SsubwVec: return "ssubw_vec";
        case Op::UsubwVec: return "usubw_vec";
        case Op::SabdlVec: return "sabdl_vec";
        case Op::UabdlVec: return "uabdl_vec";
        case Op::SabalVec: return "sabal_vec";
        case Op::UabalVec: return "uabal_vec";
        case Op::SqdmullVec: return "sqdmull_vec";
        case Op::SqdmlalVec: return "sqdmlal_vec";
        case Op::SqdmlslVec: return "sqdmlsl_vec";
        case Op::SaddlpVec: return "saddlp_vec";
        case Op::UaddlpVec: return "uaddlp_vec";
        case Op::SadalpVec: return "sadalp_vec";
        case Op::UadalpVec: return "uadalp_vec";
        case Op::FaddpVec: return "faddp_vec";
        case Op::FmaxpVec: return "fmaxp_vec";
        case Op::FminpVec: return "fminp_vec";
        case Op::FmaxnmVec: return "fmaxnm_vec";
        case Op::FminnmVec: return "fminnm_vec";
        case Op::FmulxVec: return "fmulx_vec";
        case Op::FacgeVec: return "facge_vec";
        case Op::FacgtVec: return "facgt_vec";
        case Op::FrecpsVec: return "frecps_vec";
        case Op::FrsqrtsVec: return "frsqrts_vec";
        case Op::FrecpeVec: return "frecpe_vec";
        case Op::FrsqrteVec: return "frsqrte_vec";
        case Op::FcmgtZeroVec: return "fcmgt_zero_vec";
        case Op::FcmgeZeroVec: return "fcmge_zero_vec";
        case Op::FcmeqZeroVec: return "fcmeq_zero_vec";
        case Op::FcmleZeroVec: return "fcmle_zero_vec";
        case Op::FcmltZeroVec: return "fcmlt_zero_vec";
        case Op::FrintNVec: return "frint_n_vec";
        case Op::FrintPVec: return "frint_p_vec";
        case Op::FrintMVec: return "frint_m_vec";
        case Op::FrintZVec: return "frint_z_vec";
        case Op::FrintAVec: return "frint_a_vec";
        case Op::FrintXVec: return "frint_x_vec";
        case Op::FrintIVec: return "frint_i_vec";
        case Op::FcvtnVec: return "fcvtn_vec";
        case Op::FcvtlVec: return "fcvtl_vec";
        case Op::FcvtnsVec: return "fcvtns_vec";
        case Op::FcvtnuVec: return "fcvtnu_vec";
        case Op::FcvtmsVec: return "fcvtms_vec";
        case Op::FcvtmuVec: return "fcvtmu_vec";
        case Op::FcvtpsVec: return "fcvtps_vec";
        case Op::FcvtpuVec: return "fcvtpu_vec";
        case Op::FcvtasVec: return "fcvtas_vec";
        case Op::FcvtauVec: return "fcvtau_vec";
        case Op::FaddpScalar: return "faddp_scalar";

        case Op::Sha512h: return "sha512h";
        case Op::Sha512h2: return "sha512h2";
        case Op::Sha512su0: return "sha512su0";
        case Op::Sha512su1: return "sha512su1";
        case Op::Eor3: return "eor3";
        case Op::Bcax: return "bcax";
        case Op::Rax1: return "rax1";
        case Op::Xar: return "xar";

        case Op::FcmlaVec: return "fcmla_vec";
        case Op::FcaddVec: return "fcadd_vec";
        case Op::FcmlaElem: return "fcmla_elem";

        case Op::Frint32ZScalar: return "frint32z_scalar";
        case Op::Frint32XScalar: return "frint32x_scalar";
        case Op::Frint64ZScalar: return "frint64z_scalar";
        case Op::Frint64XScalar: return "frint64x_scalar";
        case Op::Frint32ZVec: return "frint32z_vec";
        case Op::Frint32XVec: return "frint32x_vec";
        case Op::Frint64ZVec: return "frint64z_vec";
        case Op::Frint64XVec: return "frint64x_vec";

        case Op::FjcvtzsScalar: return "fjcvtzs_scalar";

        case Op::ScvtfFixedVec: return "scvtf_fixed_vec";
        case Op::UcvtfFixedVec: return "ucvtf_fixed_vec";
        case Op::FcvtzsFixedVec: return "fcvtzs_fixed_vec";
        case Op::FcvtzuFixedVec: return "fcvtzu_fixed_vec";

        case Op::FmaxvVec: return "fmaxv_vec";
        case Op::FminvVec: return "fminv_vec";
        case Op::FmaxnmvVec: return "fmaxnmv_vec";
        case Op::FminnmvVec: return "fminnmv_vec";

        case Op::FmaxpScalar: return "fmaxp_scalar";
        case Op::FminpScalar: return "fminp_scalar";
        case Op::FmaxnmpScalar: return "fmaxnmp_scalar";
        case Op::FminnmpScalar: return "fminnmp_scalar";

        default: return "unknown";
    }
}
