#pragma once

#include "Types.hpp"

namespace Ir3Isa
{
    static constexpr Types::U32 GEN_A6XX = 6u;
    static constexpr Types::U32 GEN_A7XX = 7u;

    static constexpr Types::U32 REG_A0 = 61u;
    static constexpr Types::U32 REG_P0 = 62u;
    static constexpr Types::U32 REG_SHARED_FIRST = 48u;

    static constexpr Types::U32 TYPE_F16 = 0u;
    static constexpr Types::U32 TYPE_F32 = 1u;
    static constexpr Types::U32 TYPE_U16 = 2u;
    static constexpr Types::U32 TYPE_U32 = 3u;
    static constexpr Types::U32 TYPE_S16 = 4u;
    static constexpr Types::U32 TYPE_S32 = 5u;
    static constexpr Types::U32 TYPE_U8 = 6u;
    static constexpr Types::U32 TYPE_U8_32 = 7u;

    static constexpr Types::U32 COND_LT = 0u;
    static constexpr Types::U32 COND_LE = 1u;
    static constexpr Types::U32 COND_GT = 2u;
    static constexpr Types::U32 COND_GE = 3u;
    static constexpr Types::U32 COND_EQ = 4u;
    static constexpr Types::U32 COND_NE = 5u;

    static constexpr Types::U32 ROUND_ZERO = 0u;
    static constexpr Types::U32 ROUND_EVEN = 1u;
    static constexpr Types::U32 ROUND_POS_INF = 2u;
    static constexpr Types::U32 ROUND_NEG_INF = 3u;

    static constexpr Types::U32 DISASM_CAPACITY = 256u;

    enum class Op : Types::U16
    {
        Invalid = 0,
        Nop, End, Ret, Emit, Cut, Chmask, Chsh, FlowRev, Shpe, Predt, Predf, Prede, Kill, Jump, Call, Bkt, Getlast, Getone, Shps,
        Brac, Brax, Br, Bany, Ball, Brao, Braa,
        MovImmed, MovConst, MovGpr, MovsImmed, MovsA0, MovRelgpr, MovRelconst, Swz, Gat, Sct, Movmsk,
        BaryF, FlatB, AddF, MinF, MaxF, MulF, SignF, CmpsF, AbsnegF, CmpvF, FloorF, CeilF, RndneF, RndazF, TruncF,
        AddU, AddS, SubU, SubS, CmpsU, CmpsS, MinU, MinS, MaxU, MaxS, AbsnegS, AndB, OrB, NotB, XorB, CmpvU, CmpvS,
        MulFMul2, AddFMul2, MulFDiv2, AddFDiv2, MulU24, MulS24, MullU, BfrevB, ClzS, ClzB, ShlB, ShrB, AshrB, MgenB,
        GetbitB, Setrm, CbitsB, Shb, Msad,
        MadU16, MadshU16, MadS16, MadshM16, MadU24, MadS24, MadF16, MadF32, SelB16, SelB32, SelS16, SelS32, SelF16, SelF32,
        SadS16, SadS32, MadF16Mul2, MadF32Mul2, MadF16Div2, MadF32Div2, Shrm, Shlm, Shrg, Shlg, Andg, Dp2acc, Dp4acc, Wmm,
        WmmAccu,
        Rcp, Rsq, Log2, Exp2, Sin, Cos, Sqrt, Hrsq, Hlog2, Hexp2,
        Isam, ImgBindlessHof, ImgBindlessPcmn, ImgBindless, Isaml, Isamm, Sam, Samb, Saml, Samgq, Getlod, Conv, Convm,
        Getsize, Getbuf, Getpos, Getinfo, Dsx, Dsy, Gather4r, Gather4g, Gather4b, Gather4a, Samgp0, Samgp1, Samgp2, Samgp3,
        Dsxpp1, Dsypp1, Rgetpos, Rgetinfo, Tcinv, BrcstActive, QuadShuffleBrcst, QuadShuffleHoriz, QuadShuffleVert,
        QuadShuffleDiag,
        Ldg, LdgA, LdgK, Stg, StgA, Ldl, Ldp, Ldlw, Ldlv, Stl, Stp, Stlw, Stc, Stsc, Resinfo,
        AtomicAdd, AtomicSub, AtomicXchg, AtomicInc, AtomicDec, AtomicCmpxchg, AtomicMin, AtomicMax, AtomicAnd, AtomicOr,
        AtomicXor,
        AtomicGAdd, AtomicGSub, AtomicGXchg, AtomicGInc, AtomicGDec, AtomicGCmpxchg, AtomicGMin, AtomicGMax, AtomicGAnd,
        AtomicGOr, AtomicGXor,
        RayIntersection, LdcK, Ldc, Getspid, Getwid, Getfiberid, ResinfoB, Resbase, StibB, LdibB,
        AtomicBAdd, AtomicBSub, AtomicBXchg, AtomicBCmpxchg, AtomicBMin, AtomicBMax, AtomicBAnd, AtomicBOr, AtomicBXor,
        Shfl,
        Bar, Fence, Sleep, Icinv, Dccln, Dcinv, Dcflu, Ccinv, Lock, Unlock, Alias,
        Count
    };

    enum class Form : Types::U8
    {
        None = 0,
        Cat0Plain, Cat0Kill, Cat0Immed, Cat0Getlast, Cat0Brac, Cat0Brax, Cat0Branch1, Cat0Branch2,
        Cat1Mov, Cat1MovsImmed, Cat1MovsA0, Cat1Swz, Cat1Gat, Cat1Sct, Cat1Movmsk,
        Cat2One, Cat2Two, Cat2Cond, Cat2Input,
        Cat3, Cat3Alt, Cat3Dp, Cat3Wmm,
        Cat4,
        Cat5Tex, Cat5Isam, Cat5Img, Cat5Tcinv, Cat5Brcst, Cat5Quad,
        Cat6Ldg, Cat6LdgA, Cat6LdgK, Cat6Stg, Cat6StgA, Cat6Ld, Cat6Ldlv, Cat6St, Cat6Stc, Cat6Stsc, Cat6Resinfo,
        Cat6AtomicLocal, Cat6AtomicGlobal, Cat6Ray, Cat6LdcK, Cat6Ldc, Cat6GetId, Cat6Ibo1Src, Cat6IboLoadStore,
        Cat6IboAtomic, Cat6Shfl,
        Cat7Barrier, Cat7Data, Cat7Sleep, Cat7Plain, Cat7Alias
    };

    enum class SrcKind : Types::U8
    {
        None = 0,
        Gpr,
        Const,
        Immed,
        Flut,
        RelGpr,
        RelConst,
        ConstA1,
        Rt,
        Invalid
    };

    struct Src
    {
        SrcKind kind;
        bool half;
        bool neg;
        bool abs;
        bool repeat;
        bool last;
        Types::U16 num;
        Types::I32 offset;
        Types::U32 imm;
    };

    struct Instr
    {
        Types::U64 raw;
        Op op;
        Form form;
        Types::U8 cat;
        Types::U8 gen;
        bool valid;
        bool warning;
        const char* name;

        bool sy;
        bool ss;
        bool jp;
        bool ul;
        bool sat;
        bool eq;
        bool ei;
        Types::U8 repeat;
        Types::U8 nop;

        Types::I32 immed;
        bool inv1;
        bool inv2;
        Types::U8 comp1;
        Types::U8 comp2;
        Types::U8 index;
        bool eolm;
        bool eogm;
        bool eostsc;

        Types::U8 srcType;
        Types::U8 dstType;
        Types::U8 round;
        bool isMova;
        bool isMova1;
        Types::U8 invocation;

        Types::U8 cond;
        bool full;
        bool dstConv;
        bool dstHalf;
        bool immEncoding;
        Types::U8 signedness;
        Types::U8 pack;

        Types::U8 type;
        Types::U8 wrmask;
        bool is3d;
        bool isArray;
        bool offsetFlag;
        bool projFlag;
        bool svFlag;
        bool oneD;
        bool clp;
        bool rck;
        bool s2enBindless;
        Types::U8 descMode;
        Types::U8 base;
        Types::U8 samp;
        Types::U8 tex;
        Types::U8 numSrc;
        bool hasSamp;
        bool hasTex;
        bool hasType;
        bool srcImmOffset;
        Types::U8 matchMode;
        Types::U16 clusterSize;

        bool typed;
        Types::U8 dim;
        Types::U8 typeSize;
        Types::U8 mode;
        bool bindless;
        bool hasOffset;
        bool uFlag;
        Types::U8 shflMode;
        Types::U8 srcShift;
        Types::U32 size;
        Types::I32 offset;

        bool barrierG;
        bool barrierL;
        bool barrierR;
        bool barrierW;
        Types::U8 dataType;
        Types::U8 aliasScope;
        Types::U8 aliasType;
        Types::U8 aliasTypeSize;
        Types::U8 aliasTableSize;
        Types::U8 aliasSrcType;

        Src dst;
        Src dsts[4];
        Src src[5];
    };

    const char* OpName(Op op);
    bool Decode(Types::U64 raw, Types::U32 gen, Instr& out);
    Types::U32 Disassemble(const Instr& instr, char* out, Types::U32 capacity);
    Types::U32 DisassembleWord(Types::U64 raw, Types::U32 gen, char* out, Types::U32 capacity);
    bool TypeIsHalf(Types::U32 type);
}
