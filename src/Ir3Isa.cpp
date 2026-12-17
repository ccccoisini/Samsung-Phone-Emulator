#include "Ir3Isa.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>

using Types::I32;
using Types::U16;
using Types::U32;
using Types::U64;
using Types::U8;

using Ir3Isa::Form;
using Ir3Isa::Instr;
using Ir3Isa::Op;
using Ir3Isa::Src;
using Ir3Isa::SrcKind;

struct Leaf
{
    Op op;
    const char* name;
    U32 genMin;
    U32 genMax;
    U64 mask;
    U64 match;
    Form form;
    U32 aux;
};

static const Leaf LEAVES[] = {
    { Op::Nop, "nop", 300, 65535, 0xe7f2e0f800000000ull, 0x0000000000000000ull, Form::Cat0Plain, 0 },
    { Op::End, "end", 300, 65535, 0xe7f2e0f800000000ull, 0x0300000000000000ull, Form::Cat0Plain, 0 },
    { Op::Ret, "ret", 300, 65535, 0xe7f2e0f800000000ull, 0x0200000000000000ull, Form::Cat0Plain, 0 },
    { Op::Emit, "emit", 300, 65535, 0xe7f2e0f800000000ull, 0x0380000000000000ull, Form::Cat0Plain, 0 },
    { Op::Cut, "cut", 300, 65535, 0xe7f2e0f800000000ull, 0x0400000000000000ull, Form::Cat0Plain, 0 },
    { Op::Chmask, "chmask", 300, 65535, 0xe7f2e0f800000000ull, 0x0480000000000000ull, Form::Cat0Plain, 0 },
    { Op::Chsh, "chsh", 300, 65535, 0xe7f2e0f800000000ull, 0x0500000000000000ull, Form::Cat0Plain, 0 },
    { Op::FlowRev, "flow_rev", 300, 65535, 0xe7f2e0f800000000ull, 0x0580000000000000ull, Form::Cat0Plain, 0 },
    { Op::Shpe, "shpe", 300, 65535, 0xe7f2e0f800000000ull, 0x0402000000000000ull, Form::Cat0Plain, 0 },
    { Op::Predt, "predt", 300, 65535, 0xe7f2e0f800000000ull, 0x0682000000000000ull, Form::Cat0Plain, 0 },
    { Op::Predf, "predf", 300, 65535, 0xe7f2e0f800000000ull, 0x0702000000000000ull, Form::Cat0Plain, 0 },
    { Op::Prede, "prede", 300, 65535, 0xe7f2e0f800000000ull, 0x0782000000000000ull, Form::Cat0Plain, 0 },
    { Op::Kill, "kill", 300, 65535, 0xe782e0ff00000000ull, 0x0280000000000000ull, Form::Cat0Kill, 0 },
    { Op::Jump, "jump", 300, 65535, 0xe782000000000000ull, 0x0100000000000000ull, Form::Cat0Immed, 0 },
    { Op::Call, "call", 300, 65535, 0xe782000000000000ull, 0x0180000000000000ull, Form::Cat0Immed, 0 },
    { Op::Bkt, "bkt", 300, 65535, 0xe782000000000000ull, 0x0002000000000000ull, Form::Cat0Immed, 0 },
    { Op::Getlast, "getlast", 600, 65535, 0xe782000000000000ull, 0x0202000000000000ull, Form::Cat0Getlast, 0 },
    { Op::Getone, "getone", 300, 65535, 0xe782000000000000ull, 0x0282000000000000ull, Form::Cat0Immed, 0 },
    { Op::Shps, "shps", 300, 65535, 0xe782000000000000ull, 0x0382000000000000ull, Form::Cat0Immed, 0 },
    { Op::Brac, "brac", 300, 65535, 0xe78200e000000000ull, 0x0080006000000000ull, Form::Cat0Brac, 0 },
    { Op::Brax, "brax", 300, 65535, 0xe78200e000000000ull, 0x008000c000000000ull, Form::Cat0Brax, 0 },
    { Op::Br, "br", 300, 65535, 0xe78200e000000000ull, 0x0080000000000000ull, Form::Cat0Branch1, 0 },
    { Op::Bany, "bany", 300, 65535, 0xe78200e000000000ull, 0x0080008000000000ull, Form::Cat0Branch1, 0 },
    { Op::Ball, "ball", 300, 65535, 0xe78200e000000000ull, 0x008000a000000000ull, Form::Cat0Branch1, 0 },
    { Op::Brao, "brao", 300, 65535, 0xe78200e000000000ull, 0x0080002000000000ull, Form::Cat0Branch2, 0 },
    { Op::Braa, "braa", 300, 65535, 0xe78200e000000000ull, 0x0080004000000000ull, Form::Cat0Branch2, 0 },
    { Op::MovImmed, "mov", 300, 65535, 0xe660000000000000ull, 0x2040000000000000ull, Form::Cat1Mov, 0 },
    { Op::MovConst, "mov", 300, 65535, 0xe6600000fffff800ull, 0x2020000000000000ull, Form::Cat1Mov, 0 },
    { Op::MovGpr, "mov", 300, 65535, 0xe6600000fffffb00ull, 0x2000000000000000ull, Form::Cat1Mov, 0 },
    { Op::MovsImmed, "movs", 300, 65535, 0xe6600000c07ffb00ull, 0x2000000080000000ull, Form::Cat1MovsImmed, 0 },
    { Op::MovsA0, "movs", 300, 65535, 0xe6600000fffffb00ull, 0x20000000c0000000ull, Form::Cat1MovsA0, 0 },
    { Op::MovRelgpr, "mov", 300, 65535, 0xe6600000fffffc00ull, 0x2000000000000800ull, Form::Cat1Mov, 0 },
    { Op::MovRelconst, "mov", 300, 65535, 0xe6600000fffffc00ull, 0x2000000000000c00ull, Form::Cat1Mov, 0 },
    { Op::Swz, "swz", 500, 65535, 0xe6620b00ff000000ull, 0x2400000000000000ull, Form::Cat1Swz, 0 },
    { Op::Gat, "gat", 500, 65535, 0xe6620b0000000000ull, 0x2400010000000000ull, Form::Cat1Gat, 0 },
    { Op::Sct, "sct", 500, 65535, 0xe6620b0000000000ull, 0x2400020000000000ull, Form::Cat1Sct, 0 },
    { Op::Movmsk, "movmsk", 300, 65535, 0xe67dc800ffffffffull, 0x260cc00000000000ull, Form::Cat1Movmsk, 0 },
    { Op::BaryF, "bary.f", 300, 65535, 0xe7e4000000000000ull, 0x4720000000000000ull, Form::Cat2Input, 0 },
    { Op::FlatB, "flat.b", 600, 65535, 0xe7e4000000000000ull, 0x4724000000000000ull, Form::Cat2Input, 0 },
    { Op::AddF, "add.f", 300, 65535, 0xe7e0000000000000ull, 0x4000000000000000ull, Form::Cat2Two, 0 },
    { Op::MinF, "min.f", 300, 65535, 0xe7e0000000000000ull, 0x4020000000000000ull, Form::Cat2Two, 0 },
    { Op::MaxF, "max.f", 300, 65535, 0xe7e0000000000000ull, 0x4040000000000000ull, Form::Cat2Two, 0 },
    { Op::MulF, "mul.f", 300, 65535, 0xe7e0000000000000ull, 0x4060000000000000ull, Form::Cat2Two, 0 },
    { Op::SignF, "sign.f", 300, 65535, 0xe7e0000000000000ull, 0x4080000000000000ull, Form::Cat2One, 0 },
    { Op::CmpsF, "cmps.f", 300, 65535, 0xe7e0000000000000ull, 0x40a0000000000000ull, Form::Cat2Cond, 0 },
    { Op::AbsnegF, "absneg.f", 300, 65535, 0xe7e0000000000000ull, 0x40c0000000000000ull, Form::Cat2One, 0 },
    { Op::CmpvF, "cmpv.f", 300, 65535, 0xe7e0000000000000ull, 0x40e0000000000000ull, Form::Cat2Cond, 0 },
    { Op::FloorF, "floor.f", 300, 65535, 0xe7e0000000000000ull, 0x4120000000000000ull, Form::Cat2One, 0 },
    { Op::CeilF, "ceil.f", 300, 65535, 0xe7e0000000000000ull, 0x4140000000000000ull, Form::Cat2One, 0 },
    { Op::RndneF, "rndne.f", 300, 65535, 0xe7e0000000000000ull, 0x4160000000000000ull, Form::Cat2One, 0 },
    { Op::RndazF, "rndaz.f", 300, 65535, 0xe7e0000000000000ull, 0x4180000000000000ull, Form::Cat2One, 0 },
    { Op::TruncF, "trunc.f", 300, 65535, 0xe7e0000000000000ull, 0x41a0000000000000ull, Form::Cat2One, 0 },
    { Op::AddU, "add.u", 300, 65535, 0xe7e0000000000000ull, 0x4200000000000000ull, Form::Cat2Two, 0 },
    { Op::AddS, "add.s", 300, 65535, 0xe7e0000000000000ull, 0x4220000000000000ull, Form::Cat2Two, 0 },
    { Op::SubU, "sub.u", 300, 65535, 0xe7e0000000000000ull, 0x4240000000000000ull, Form::Cat2Two, 0 },
    { Op::SubS, "sub.s", 300, 65535, 0xe7e0000000000000ull, 0x4260000000000000ull, Form::Cat2Two, 0 },
    { Op::CmpsU, "cmps.u", 300, 65535, 0xe7e0000000000000ull, 0x4280000000000000ull, Form::Cat2Cond, 0 },
    { Op::CmpsS, "cmps.s", 300, 65535, 0xe7e0000000000000ull, 0x42a0000000000000ull, Form::Cat2Cond, 0 },
    { Op::MinU, "min.u", 300, 65535, 0xe7e0000000000000ull, 0x42c0000000000000ull, Form::Cat2Two, 0 },
    { Op::MinS, "min.s", 300, 65535, 0xe7e0000000000000ull, 0x42e0000000000000ull, Form::Cat2Two, 0 },
    { Op::MaxU, "max.u", 300, 65535, 0xe7e0000000000000ull, 0x4300000000000000ull, Form::Cat2Two, 0 },
    { Op::MaxS, "max.s", 300, 65535, 0xe7e0000000000000ull, 0x4320000000000000ull, Form::Cat2Two, 0 },
    { Op::AbsnegS, "absneg.s", 300, 65535, 0xe7e0000000000000ull, 0x4340000000000000ull, Form::Cat2One, 0 },
    { Op::AndB, "and.b", 300, 65535, 0xe7e0000000000000ull, 0x4380000000000000ull, Form::Cat2Two, 0 },
    { Op::OrB, "or.b", 300, 65535, 0xe7e0000000000000ull, 0x43a0000000000000ull, Form::Cat2Two, 0 },
    { Op::NotB, "not.b", 300, 65535, 0xe7e0000000000000ull, 0x43c0000000000000ull, Form::Cat2One, 0 },
    { Op::XorB, "xor.b", 300, 65535, 0xe7e0000000000000ull, 0x43e0000000000000ull, Form::Cat2Two, 0 },
    { Op::CmpvU, "cmpv.u", 300, 65535, 0xe7e0000000000000ull, 0x4420000000000000ull, Form::Cat2Cond, 0 },
    { Op::CmpvS, "cmpv.s", 300, 65535, 0xe7e0000000000000ull, 0x4440000000000000ull, Form::Cat2Cond, 0 },
    { Op::MulFMul2, "mul.f.mul2", 700, 65535, 0xe7e0000000000000ull, 0x4460000000000000ull, Form::Cat2Cond, 0 },
    { Op::AddFMul2, "add.f.mul2", 700, 65535, 0xe7e0000000000000ull, 0x4480000000000000ull, Form::Cat2Cond, 0 },
    { Op::MulFDiv2, "mul.f.div2", 700, 65535, 0xe7e0000000000000ull, 0x44a0000000000000ull, Form::Cat2Cond, 0 },
    { Op::AddFDiv2, "add.f.div2", 700, 65535, 0xe7e0000000000000ull, 0x44c0000000000000ull, Form::Cat2Cond, 0 },
    { Op::MulU24, "mul.u24", 300, 65535, 0xe7e0000000000000ull, 0x4600000000000000ull, Form::Cat2Two, 0 },
    { Op::MulS24, "mul.s24", 300, 65535, 0xe7e0000000000000ull, 0x4620000000000000ull, Form::Cat2Two, 0 },
    { Op::MullU, "mull.u", 300, 65535, 0xe7e0000000000000ull, 0x4640000000000000ull, Form::Cat2Two, 0 },
    { Op::BfrevB, "bfrev.b", 300, 65535, 0xe7e0000000000000ull, 0x4660000000000000ull, Form::Cat2One, 0 },
    { Op::ClzS, "clz.s", 300, 65535, 0xe7e0000000000000ull, 0x4680000000000000ull, Form::Cat2One, 0 },
    { Op::ClzB, "clz.b", 300, 65535, 0xe7e0000000000000ull, 0x46a0000000000000ull, Form::Cat2One, 0 },
    { Op::ShlB, "shl.b", 300, 65535, 0xe7e0000000000000ull, 0x46c0000000000000ull, Form::Cat2Two, 0 },
    { Op::ShrB, "shr.b", 300, 65535, 0xe7e0000000000000ull, 0x46e0000000000000ull, Form::Cat2Two, 0 },
    { Op::AshrB, "ashr.b", 300, 65535, 0xe7e0000000000000ull, 0x4700000000000000ull, Form::Cat2Two, 0 },
    { Op::MgenB, "mgen.b", 300, 65535, 0xe7e0000000000000ull, 0x4740000000000000ull, Form::Cat2Two, 0 },
    { Op::GetbitB, "getbit.b", 300, 65535, 0xe7e0000000000000ull, 0x4760000000000000ull, Form::Cat2Two, 0 },
    { Op::Setrm, "setrm", 300, 65535, 0xe7e0000000000000ull, 0x4780000000000000ull, Form::Cat2One, 0 },
    { Op::CbitsB, "cbits.b", 300, 65535, 0xe7e0000000000000ull, 0x47a0000000000000ull, Form::Cat2One, 0 },
    { Op::Shb, "shb", 300, 65535, 0xe7e0000000000000ull, 0x47c0000000000000ull, Form::Cat2Two, 0 },
    { Op::Msad, "msad", 300, 65535, 0xe7e0000000000000ull, 0x47e0000000000000ull, Form::Cat2Two, 0 },
    { Op::MadU16, "mad.u16", 300, 65535, 0xe780000000002000ull, 0x6000000000000000ull, Form::Cat3, 0 },
    { Op::MadshU16, "madsh.u16", 300, 65535, 0xe780000000002000ull, 0x6080000000000000ull, Form::Cat3, 1 },
    { Op::MadS16, "mad.s16", 300, 65535, 0xe780000000002000ull, 0x6100000000000000ull, Form::Cat3, 0 },
    { Op::MadshM16, "madsh.m16", 300, 65535, 0xe780000000002000ull, 0x6180000000000000ull, Form::Cat3, 1 },
    { Op::MadU24, "mad.u24", 300, 65535, 0xe780000000002000ull, 0x6200000000000000ull, Form::Cat3, 1 },
    { Op::MadS24, "mad.s24", 300, 65535, 0xe780000000002000ull, 0x6280000000000000ull, Form::Cat3, 1 },
    { Op::MadF16, "mad.f16", 300, 65535, 0xe780000000002000ull, 0x6300000000000000ull, Form::Cat3, 0 },
    { Op::MadF32, "mad.f32", 300, 65535, 0xe780000000002000ull, 0x6380000000000000ull, Form::Cat3, 1 },
    { Op::SelB16, "sel.b16", 300, 65535, 0xe780000000002000ull, 0x6400000000000000ull, Form::Cat3, 0 },
    { Op::SelB32, "sel.b32", 300, 65535, 0xe780000000002000ull, 0x6480000000000000ull, Form::Cat3, 1 },
    { Op::SelS16, "sel.s16", 300, 65535, 0xe780000000002000ull, 0x6500000000000000ull, Form::Cat3, 0 },
    { Op::SelS32, "sel.s32", 300, 65535, 0xe780000000002000ull, 0x6580000000000000ull, Form::Cat3, 1 },
    { Op::SelF16, "sel.f16", 300, 65535, 0xe780000000002000ull, 0x6600000000000000ull, Form::Cat3, 0 },
    { Op::SelF32, "sel.f32", 300, 65535, 0xe780000000002000ull, 0x6680000000000000ull, Form::Cat3, 1 },
    { Op::SadS16, "sad.s16", 300, 65535, 0xe780000000002000ull, 0x6700000000000000ull, Form::Cat3, 0 },
    { Op::SadS32, "sad.s32", 300, 65535, 0xe780000000002000ull, 0x6780000000000000ull, Form::Cat3, 1 },
    { Op::MadF16Mul2, "mad.f16.mul2", 700, 65535, 0xe780000000002000ull, 0x6200000000002000ull, Form::Cat3, 0 },
    { Op::MadF32Mul2, "mad.f32.mul2", 700, 65535, 0xe780000000002000ull, 0x6280000000002000ull, Form::Cat3, 1 },
    { Op::MadF16Div2, "mad.f16.div2", 700, 65535, 0xe780000000002000ull, 0x6300000000002000ull, Form::Cat3, 0 },
    { Op::MadF32Div2, "mad.f32.div2", 700, 65535, 0xe780000000002000ull, 0x6380000000002000ull, Form::Cat3, 1 },
    { Op::Shrm, "shrm", 600, 65535, 0xe780000000002000ull, 0x6400000000002000ull, Form::Cat3Alt, 0 },
    { Op::Shlm, "shlm", 600, 65535, 0xe780000000002000ull, 0x6480000000002000ull, Form::Cat3Alt, 0 },
    { Op::Shrg, "shrg", 600, 65535, 0xe780000000002000ull, 0x6500000000002000ull, Form::Cat3Alt, 0 },
    { Op::Shlg, "shlg", 600, 65535, 0xe780000000002000ull, 0x6580000000002000ull, Form::Cat3Alt, 0 },
    { Op::Andg, "andg", 600, 65535, 0xe780000000002000ull, 0x6600000000002000ull, Form::Cat3Alt, 0 },
    { Op::Dp2acc, "dp2acc", 600, 799, 0xe780400000002000ull, 0x6680000000002000ull, Form::Cat3Dp, 0 },
    { Op::Dp4acc, "dp4acc", 600, 65535, 0xe780400000002000ull, 0x6680400000002000ull, Form::Cat3Dp, 0 },
    { Op::Wmm, "wmm", 600, 65535, 0xe780040000002000ull, 0x6700000000002000ull, Form::Cat3Wmm, 0 },
    { Op::WmmAccu, "wmm.accu", 600, 65535, 0xe780040000002000ull, 0x6700040000002000ull, Form::Cat3Wmm, 0 },
    { Op::Rcp, "rcp", 300, 65535, 0xe7e0000000000000ull, 0x8000000000000000ull, Form::Cat4, 0 },
    { Op::Rsq, "rsq", 300, 65535, 0xe7e0000000000000ull, 0x8020000000000000ull, Form::Cat4, 0 },
    { Op::Log2, "log2", 300, 65535, 0xe7e0000000000000ull, 0x8040000000000000ull, Form::Cat4, 0 },
    { Op::Exp2, "exp2", 300, 65535, 0xe7e0000000000000ull, 0x8060000000000000ull, Form::Cat4, 0 },
    { Op::Sin, "sin", 300, 65535, 0xe7e0000000000000ull, 0x8080000000000000ull, Form::Cat4, 0 },
    { Op::Cos, "cos", 300, 65535, 0xe7e0000000000000ull, 0x80a0000000000000ull, Form::Cat4, 0 },
    { Op::Sqrt, "sqrt", 300, 65535, 0xe7e0000000000000ull, 0x80c0000000000000ull, Form::Cat4, 0 },
    { Op::Hrsq, "hrsq", 300, 65535, 0xe7e0000000000000ull, 0x8120000000000000ull, Form::Cat4, 0 },
    { Op::Hlog2, "hlog2", 300, 65535, 0xe7e0000000000000ull, 0x8140000000000000ull, Form::Cat4, 0 },
    { Op::Hexp2, "hexp2", 300, 65535, 0xe7e0000000000000ull, 0x8160000000000000ull, Form::Cat4, 0 },
    { Op::Isam, "isam", 300, 65535, 0xe7c0000000000000ull, 0xa000000000000000ull, Form::Cat5Isam, 29 },
    { Op::ImgBindlessHof, "img_bindless.hof", 300, 65535, 0xe7f4000000040000ull, 0xa740000000000000ull, Form::Cat5Img, 29 },
    { Op::ImgBindlessPcmn, "img_bindless.pcmn", 300, 65535, 0xe7f4000000040000ull, 0xa744000000000000ull, Form::Cat5Img, 30 },
    { Op::ImgBindless, "img_bindless", 300, 65535, 0xe7f0000000040000ull, 0xa750000000000000ull, Form::Cat5Img, 26 },
    { Op::Isaml, "isaml", 300, 65535, 0xe7c0000000000000ull, 0xa040000000000000ull, Form::Cat5Tex, 30 },
    { Op::Isamm, "isamm", 300, 65535, 0xe7c0000000000000ull, 0xa080000000000000ull, Form::Cat5Tex, 29 },
    { Op::Sam, "sam", 300, 65535, 0xe7c0000000000000ull, 0xa0c0000000000000ull, Form::Cat5Tex, 29 },
    { Op::Samb, "samb", 300, 65535, 0xe7c0000000000000ull, 0xa100000000000000ull, Form::Cat5Tex, 30 },
    { Op::Saml, "saml", 300, 65535, 0xe7c0000000000000ull, 0xa140000000000000ull, Form::Cat5Tex, 30 },
    { Op::Samgq, "samgq", 300, 65535, 0xe7c0000000000000ull, 0xa180000000000000ull, Form::Cat5Tex, 29 },
    { Op::Getlod, "getlod", 300, 65535, 0xe7c0000000000000ull, 0xa1c0000000000000ull, Form::Cat5Tex, 29 },
    { Op::Conv, "conv", 300, 65535, 0xe7c0000000000000ull, 0xa200000000000000ull, Form::Cat5Tex, 30 },
    { Op::Convm, "convm", 300, 65535, 0xe7c0000000000000ull, 0xa240000000000000ull, Form::Cat5Tex, 30 },
    { Op::Getsize, "getsize", 300, 65535, 0xe7c0000000000000ull, 0xa280000000000000ull, Form::Cat5Tex, 25 },
    { Op::Getbuf, "getbuf", 300, 65535, 0xe7c0000000000000ull, 0xa2c0000000000000ull, Form::Cat5Tex, 24 },
    { Op::Getpos, "getpos", 300, 65535, 0xe7c0000000000000ull, 0xa300000000000000ull, Form::Cat5Tex, 25 },
    { Op::Getinfo, "getinfo", 300, 65535, 0xe7c0000000000000ull, 0xa340000000000000ull, Form::Cat5Tex, 24 },
    { Op::Dsx, "dsx", 300, 65535, 0xe7c0000000000000ull, 0xa380000000000000ull, Form::Cat5Tex, 17 },
    { Op::Dsy, "dsy", 300, 65535, 0xe7c0000000000000ull, 0xa3c0000000000000ull, Form::Cat5Tex, 17 },
    { Op::Gather4r, "gather4r", 300, 65535, 0xe7c0000000000000ull, 0xa400000000000000ull, Form::Cat5Tex, 29 },
    { Op::Gather4g, "gather4g", 300, 65535, 0xe7c0000000000000ull, 0xa440000000000000ull, Form::Cat5Tex, 29 },
    { Op::Gather4b, "gather4b", 300, 65535, 0xe7c0000000000000ull, 0xa480000000000000ull, Form::Cat5Tex, 29 },
    { Op::Gather4a, "gather4a", 300, 65535, 0xe7c0000000000000ull, 0xa4c0000000000000ull, Form::Cat5Tex, 29 },
    { Op::Samgp0, "samgp0", 300, 65535, 0xe7c0000000000000ull, 0xa500000000000000ull, Form::Cat5Tex, 29 },
    { Op::Samgp1, "samgp1", 300, 65535, 0xe7c0000000000000ull, 0xa540000000000000ull, Form::Cat5Tex, 29 },
    { Op::Samgp2, "samgp2", 300, 65535, 0xe7c0000000000000ull, 0xa580000000000000ull, Form::Cat5Tex, 29 },
    { Op::Samgp3, "samgp3", 300, 65535, 0xe7c0000000000000ull, 0xa5c0000000000000ull, Form::Cat5Tex, 29 },
    { Op::Dsxpp1, "dsxpp.1", 300, 65535, 0xe7c0000000000000ull, 0xa600000000000000ull, Form::Cat5Tex, 1 },
    { Op::Dsypp1, "dsypp.1", 300, 65535, 0xe7c0000000000000ull, 0xa640000000000000ull, Form::Cat5Tex, 1 },
    { Op::Rgetpos, "rgetpos", 300, 65535, 0xe7c0000000000000ull, 0xa680000000000000ull, Form::Cat5Tex, 17 },
    { Op::Rgetinfo, "rgetinfo", 300, 65535, 0xe7c0000000000000ull, 0xa6c0000000000000ull, Form::Cat5Tex, 16 },
    { Op::Tcinv, "tcinv", 300, 65535, 0xe7c0000000000000ull, 0xa700000000000000ull, Form::Cat5Tcinv, 0 },
    { Op::BrcstActive, "brcst.active", 600, 65535, 0xe7e4000000040000ull, 0xa7c0000000000000ull, Form::Cat5Brcst, 17 },
    { Op::QuadShuffleBrcst, "quad_shuffle.brcst", 600, 65535, 0xe7e40000001c0000ull, 0xa7e0000000000000ull, Form::Cat5Quad, 18 },
    { Op::QuadShuffleHoriz, "quad_shuffle.horiz", 600, 65535, 0xe7e40000001c0000ull, 0xa7e0000000080000ull, Form::Cat5Quad, 17 },
    { Op::QuadShuffleVert, "quad_shuffle.vert", 600, 65535, 0xe7e40000001c0000ull, 0xa7e0000000100000ull, Form::Cat5Quad, 17 },
    { Op::QuadShuffleDiag, "quad_shuffle.diag", 600, 65535, 0xe7e40000001c0000ull, 0xa7e0000000180000ull, Form::Cat5Quad, 17 },
    { Op::Ldg, "ldg", 300, 65535, 0xe7f00000c0c00001ull, 0xc000000000800001ull, Form::Cat6Ldg, 0 },
    { Op::LdgA, "ldg.a", 600, 699, 0xe7f00000c0c00001ull, 0xc000000000c00001ull, Form::Cat6LdgA, 0 },
    { Op::LdgA, "ldg.a", 700, 65535, 0xe7f00000c0c00001ull, 0xc000000000c00001ull, Form::Cat6LdgA, 0 },
    { Op::LdgK, "ldg.k", 600, 65535, 0xe7f0000000400001ull, 0xc010000000000001ull, Form::Cat6LdgK, 0 },
    { Op::Stg, "stg", 300, 65535, 0xe7f00000c0800000ull, 0xc0c0000000800000ull, Form::Cat6Stg, 0 },
    { Op::StgA, "stg.a", 600, 699, 0xe7f00000c0800000ull, 0xc0d0000000800000ull, Form::Cat6StgA, 0 },
    { Op::StgA, "stg.a", 700, 65535, 0xe7f00000c0c00000ull, 0xc0d0000000800000ull, Form::Cat6StgA, 0 },
    { Op::Ldl, "ldl", 300, 65535, 0xe7c0000000800001ull, 0xc040000000800001ull, Form::Cat6Ld, 0 },
    { Op::Ldp, "ldp", 300, 65535, 0xe7c0000000800001ull, 0xc080000000800001ull, Form::Cat6Ld, 0 },
    { Op::Ldlw, "ldlw", 300, 65535, 0xe7c0000000800001ull, 0xc280000000800001ull, Form::Cat6Ld, 0 },
    { Op::Ldlv, "ldlv", 300, 65535, 0xe7c0000000ffc001ull, 0xc7c0000000c00000ull, Form::Cat6Ldlv, 0 },
    { Op::Stl, "stl", 300, 65535, 0xe7c0010000800000ull, 0xc100010000800000ull, Form::Cat6St, 0 },
    { Op::Stp, "stp", 300, 65535, 0xe7c0010000800001ull, 0xc140010000800000ull, Form::Cat6St, 0 },
    { Op::Stlw, "stlw", 300, 65535, 0xe7c0010000800000ull, 0xc2c0010000800000ull, Form::Cat6St, 0 },
    { Op::Stc, "stc", 600, 65535, 0xe7c0000000ffc000ull, 0xc700000000800000ull, Form::Cat6Stc, 0 },
    { Op::Stsc, "stsc", 700, 65535, 0xe7f0000000c00000ull, 0xc740000000c00000ull, Form::Cat6Stsc, 0 },
    { Op::Resinfo, "resinfo", 300, 65535, 0xe7c0010000ffc000ull, 0xc3c0000000000000ull, Form::Cat6Resinfo, 0 },
    { Op::AtomicAdd, "atomic.add", 300, 65535, 0xe7f1fe00000001ffull, 0xc400000000000001ull, Form::Cat6AtomicLocal, 0 },
    { Op::AtomicSub, "atomic.sub", 300, 65535, 0xe7f1fe00000001ffull, 0xc440000000000001ull, Form::Cat6AtomicLocal, 0 },
    { Op::AtomicXchg, "atomic.xchg", 300, 65535, 0xe7f1fe00000001ffull, 0xc480000000000001ull, Form::Cat6AtomicLocal, 0 },
    { Op::AtomicInc, "atomic.inc", 300, 65535, 0xe7f1fe00000001ffull, 0xc4c0000000000001ull, Form::Cat6AtomicLocal, 0 },
    { Op::AtomicDec, "atomic.dec", 300, 65535, 0xe7f1fe00000001ffull, 0xc500000000000001ull, Form::Cat6AtomicLocal, 0 },
    { Op::AtomicCmpxchg, "atomic.cmpxchg", 300, 65535, 0xe7f1fe00000001ffull, 0xc540000000000001ull, Form::Cat6AtomicLocal, 0 },
    { Op::AtomicMin, "atomic.min", 300, 65535, 0xe7f1fe00000001ffull, 0xc580000000000001ull, Form::Cat6AtomicLocal, 0 },
    { Op::AtomicMax, "atomic.max", 300, 65535, 0xe7f1fe00000001ffull, 0xc5c0000000000001ull, Form::Cat6AtomicLocal, 0 },
    { Op::AtomicAnd, "atomic.and", 300, 65535, 0xe7f1fe00000001ffull, 0xc600000000000001ull, Form::Cat6AtomicLocal, 0 },
    { Op::AtomicOr, "atomic.or", 300, 65535, 0xe7f1fe00000001ffull, 0xc640000000000001ull, Form::Cat6AtomicLocal, 0 },
    { Op::AtomicXor, "atomic.xor", 300, 65535, 0xe7f1fe00000001ffull, 0xc680000000000001ull, Form::Cat6AtomicLocal, 0 },
    { Op::AtomicGAdd, "atomic.g.add", 600, 65535, 0xe7f1fe00000001ffull, 0xc410000000000001ull, Form::Cat6AtomicGlobal, 0 },
    { Op::AtomicGSub, "atomic.g.sub", 600, 65535, 0xe7f1fe00000001ffull, 0xc450000000000001ull, Form::Cat6AtomicGlobal, 0 },
    { Op::AtomicGXchg, "atomic.g.xchg", 600, 65535, 0xe7f1fe00000001ffull, 0xc490000000000001ull, Form::Cat6AtomicGlobal, 0 },
    { Op::AtomicGInc, "atomic.g.inc", 600, 65535, 0xe7f1fe00000001ffull, 0xc4d0000000000001ull, Form::Cat6AtomicGlobal, 0 },
    { Op::AtomicGDec, "atomic.g.dec", 600, 65535, 0xe7f1fe00000001ffull, 0xc510000000000001ull, Form::Cat6AtomicGlobal, 0 },
    { Op::AtomicGCmpxchg, "atomic.g.cmpxchg", 600, 65535, 0xe7f1fe00000001ffull, 0xc550000000000001ull, Form::Cat6AtomicGlobal, 0 },
    { Op::AtomicGMin, "atomic.g.min", 600, 65535, 0xe7f1fe00000001ffull, 0xc590000000000001ull, Form::Cat6AtomicGlobal, 0 },
    { Op::AtomicGMax, "atomic.g.max", 600, 65535, 0xe7f1fe00000001ffull, 0xc5d0000000000001ull, Form::Cat6AtomicGlobal, 0 },
    { Op::AtomicGAnd, "atomic.g.and", 600, 65535, 0xe7f1fe00000001ffull, 0xc610000000000001ull, Form::Cat6AtomicGlobal, 0 },
    { Op::AtomicGOr, "atomic.g.or", 600, 65535, 0xe7f1fe00000001ffull, 0xc650000000000001ull, Form::Cat6AtomicGlobal, 0 },
    { Op::AtomicGXor, "atomic.g.xor", 600, 65535, 0xe7f1fe00000001ffull, 0xc690000000000001ull, Form::Cat6AtomicGlobal, 0 },
    { Op::RayIntersection, "ray_intersection", 700, 65535, 0xe7c0000000000001ull, 0xc380000000000001ull, Form::Cat6Ray, 0 },
    { Op::LdcK, "ldc.k", 600, 65535, 0xe7f60100004fc030ull, 0xc036000000478000ull, Form::Cat6LdcK, 0 },
    { Op::Ldc, "ldc", 600, 65535, 0xe7f60100004fc030ull, 0xc026000000478000ull, Form::Cat6Ldc, 0 },
    { Op::Getspid, "getspid", 600, 65535, 0xe7e00100004fc031ull, 0xc020000000490000ull, Form::Cat6GetId, 0 },
    { Op::Getwid, "getwid", 600, 65535, 0xe7e00100004fc031ull, 0xc020000000494000ull, Form::Cat6GetId, 0 },
    { Op::Getfiberid, "getfiberid", 600, 65535, 0xe7e0010000cfc031ull, 0xc020000000c98000ull, Form::Cat6GetId, 0 },
    { Op::ResinfoB, "resinfo.b", 600, 65535, 0xe7e0010000ffc031ull, 0xc02000000063c000ull, Form::Cat6Ibo1Src, 0 },
    { Op::Resbase, "resbase", 600, 65535, 0xe7e0010000ffc031ull, 0xc020000000630000ull, Form::Cat6Ibo1Src, 0 },
    { Op::StibB, "stib.b", 600, 65535, 0xe0300000007fc001ull, 0xc020000000674000ull, Form::Cat6IboLoadStore, 0 },
    { Op::LdibB, "ldib.b", 600, 65535, 0xe0300000007fc000ull, 0xc020000000618000ull, Form::Cat6IboLoadStore, 0 },
    { Op::AtomicBAdd, "atomic.b.add", 600, 65535, 0xe7f0000000ffc030ull, 0xc030000000640000ull, Form::Cat6IboAtomic, 0 },
    { Op::AtomicBSub, "atomic.b.sub", 600, 65535, 0xe7f0000000ffc030ull, 0xc030000000644000ull, Form::Cat6IboAtomic, 0 },
    { Op::AtomicBXchg, "atomic.b.xchg", 600, 65535, 0xe7f0000000ffc030ull, 0xc030000000648000ull, Form::Cat6IboAtomic, 0 },
    { Op::AtomicBCmpxchg, "atomic.b.cmpxchg", 600, 65535, 0xe7f0000000ffc030ull, 0xc030000000654000ull, Form::Cat6IboAtomic, 0 },
    { Op::AtomicBMin, "atomic.b.min", 600, 65535, 0xe7f0000000ffc030ull, 0xc030000000658000ull, Form::Cat6IboAtomic, 0 },
    { Op::AtomicBMax, "atomic.b.max", 600, 65535, 0xe7f0000000ffc030ull, 0xc03000000065c000ull, Form::Cat6IboAtomic, 0 },
    { Op::AtomicBAnd, "atomic.b.and", 600, 65535, 0xe7f0000000ffc030ull, 0xc030000000660000ull, Form::Cat6IboAtomic, 0 },
    { Op::AtomicBOr, "atomic.b.or", 600, 65535, 0xe7f0000000ffc030ull, 0xc030000000664000ull, Form::Cat6IboAtomic, 0 },
    { Op::AtomicBXor, "atomic.b.xor", 600, 65535, 0xe7f0000000ffc030ull, 0xc030000000668000ull, Form::Cat6IboAtomic, 0 },
    { Op::Shfl, "shfl", 600, 65535, 0xe7f00000007ffe01ull, 0xc6e0000000000000ull, Form::Cat6Shfl, 0 },
    { Op::Bar, "bar", 300, 65535, 0xe782000000000000ull, 0xe002000000000000ull, Form::Cat7Barrier, 0 },
    { Op::Fence, "fence", 300, 65535, 0xe782000000000000ull, 0xe082000000000000ull, Form::Cat7Barrier, 0 },
    { Op::Sleep, "sleep", 300, 65535, 0xe780000000000000ull, 0xe100000000000000ull, Form::Cat7Sleep, 0 },
    { Op::Icinv, "icinv", 300, 65535, 0xe780000000000000ull, 0xe180000000000000ull, Form::Cat7Plain, 0 },
    { Op::Dccln, "dccln", 300, 65535, 0xe790000000000000ull, 0xe200000000000000ull, Form::Cat7Data, 0 },
    { Op::Dcinv, "dcinv", 300, 65535, 0xe790000000000000ull, 0xe280000000000000ull, Form::Cat7Data, 0 },
    { Op::Dcflu, "dcflu", 300, 65535, 0xe790000000000000ull, 0xe300000000000000ull, Form::Cat7Data, 0 },
    { Op::Ccinv, "ccinv", 700, 65535, 0xe7fa000000000000ull, 0xe2d2000000000000ull, Form::Cat7Plain, 0 },
    { Op::Lock, "lock", 700, 65535, 0xe7ffe00000000000ull, 0xe3c2000000000000ull, Form::Cat7Plain, 0 },
    { Op::Unlock, "unlock", 700, 65535, 0xe7ffe00000000000ull, 0xe3ca000000000000ull, Form::Cat7Plain, 0 },
    { Op::Alias, "alias", 700, 65535, 0xe780000000000000ull, 0xe400000000000000ull, Form::Cat7Alias, 0 },
};

static constexpr U32 LEAF_COUNT = sizeof(LEAVES) / sizeof(LEAVES[0]);

static const char* const TYPE_NAMES[8] = { "f16", "f32", "u16", "u32", "s16", "s32", "u8", "u8_32" };
static const char* const ATOMIC_TYPE_NAMES[8] = { "f16", "f32", "u16", "u32", "s16", "s32", "u64", "u8_32" };
static const char* const COND_NAMES[6] = { "lt", "le", "gt", "ge", "eq", "ne" };
static const char* const ROUND_NAMES[4] = { "", "(even)", "(pos_infinity)", "(neg_infinity)" };
static const char* const ABSNEG_NAMES[4] = { "", "(neg)", "(abs)", "(absneg)" };
static const char* const SWIZ_NAMES = "xyzw";
static const char* const WRMASK_NAMES[16] = { "", "x", "y", "xy", "z", "xz", "yz", "xyz", "w", "xw", "yw", "xyw", "zw", "xzw", "yzw", "xyzw" };
static const char* const FLUT_NAMES[12] = { "(0.0)", "(0.5)", "(1.0)", "(2.0)", "(e)", "(pi)", "(1/pi)", "(1/log2(e))", "(log2(e))",
                                            "(1/log2(10))", "(log2(10))", "(4.0)" };
static const char* const MODE_NAMES[3] = { "imm", "uniform", "nonuniform" };
static const char* const ALIAS_SCOPE_NAMES[4] = { "tex", "rt", "mem", "mem" };

static U32 Bits(U64 raw, U32 low, U32 high)
{
    const U32 width = high - low + 1u;
    const U64 mask = (width >= 64u) ? ~0ull : ((1ull << width) - 1ull);

    return static_cast<U32>((raw >> low) & mask);
}

static bool Bit(U64 raw, U32 pos)
{
    return ((raw >> pos) & 1ull) != 0ull;
}

static I32 SignExtend(U32 value, U32 width)
{
    const U32 shift = 32u - width;

    return static_cast<I32>(value << shift) >> shift;
}

bool Ir3Isa::TypeIsHalf(U32 type)
{
    return type == TYPE_F16 || type == TYPE_U16 || type == TYPE_S16 || type == TYPE_U8;
}

static bool Cat1TypeIsHalf(U32 type)
{
    return Ir3Isa::TypeIsHalf(type) || type == Ir3Isa::TYPE_U8_32;
}

static float HalfBitsToFloat(U32 bits)
{
    const U32 sign = (bits >> 15) & 1u;
    const U32 exponent = (bits >> 10) & 0x1fu;
    const U32 mantissa = bits & 0x3ffu;
    U32 out = sign << 31;

    if (exponent == 0x1fu)
    {
        out |= 0x7f800000u | (mantissa << 13);
    }
    else if (exponent != 0u)
    {
        out |= ((exponent + 112u) << 23) | (mantissa << 13);
    }
    else if (mantissa != 0u)
    {
        U32 m = mantissa;
        U32 e = 113u;

        while ((m & 0x400u) == 0u)
        {
            m <<= 1;
            --e;
        }

        out |= (e << 23) | ((m & 0x3ffu) << 13);
    }

    float result;
    std::memcpy(&result, &out, sizeof(result));

    return result;
}

struct Writer
{
    char* out;
    U32 capacity;
    U32 length;
};

static void Put(Writer& writer, const char* text)
{
    while (*text != '\0')
    {
        if (writer.length + 1u < writer.capacity) writer.out[writer.length] = *text;
        ++writer.length;
        ++text;
    }

    if (writer.capacity != 0u) writer.out[(writer.length < writer.capacity) ? writer.length : writer.capacity - 1u] = '\0';
}

static void PutIf(Writer& writer, bool condition, const char* text)
{
    if (condition) Put(writer, text);
}

static void PutFormat(Writer& writer, const char* format, long long value)
{
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), format, value);
    Put(writer, buffer);
}

static void PutUnsigned(Writer& writer, U64 value)
{
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%llu", static_cast<unsigned long long>(value));
    Put(writer, buffer);
}

static void PutSigned(Writer& writer, long long value)
{
    PutFormat(writer, "%lld", value);
}

static void PutHex(Writer& writer, U64 value)
{
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%llx", static_cast<unsigned long long>(value));
    Put(writer, buffer);
}

static void PutFloatField(Writer& writer, U32 bits, bool half)
{
    const float value = half ? HalfBitsToFloat(bits) : [&]() { float f; std::memcpy(&f, &bits, sizeof(f)); return f; }();
    char buffer[64];

    if (std::isnan(value))
    {
        const bool negative = half ? ((bits >> 15) & 1u) != 0u : ((bits >> 31) & 1u) != 0u;
        Put(writer, negative ? "-nan" : "nan");
        return;
    }

    if (value == std::trunc(value) && std::isfinite(value))
    {
        std::snprintf(buffer, sizeof(buffer), "%.1f", static_cast<double>(value));
    }
    else
    {
        std::snprintf(buffer, sizeof(buffer), half ? "%.5g" : "%.9g", static_cast<double>(value));
    }

    Put(writer, buffer);
}

static void PutSwiz(Writer& writer, U32 swiz)
{
    char text[3] = { '.', SWIZ_NAMES[swiz & 3u], '\0' };
    Put(writer, text);
}

static void PutEnum(Writer& writer, const char* const* names, U32 count, U32 value)
{
    if (value < count)
    {
        Put(writer, names[value]);
        return;
    }

    PutUnsigned(writer, value);
}

static void PutRegGpr(Writer& writer, U32 num)
{
    const U32 gpr = num >> 2;

    if (gpr == Ir3Isa::REG_A0)
    {
        Put(writer, "a0");
    }
    else if (gpr == Ir3Isa::REG_P0)
    {
        Put(writer, "p0");
    }
    else
    {
        Put(writer, "r");
        PutUnsigned(writer, gpr);
    }

    PutSwiz(writer, num);
}

static void PutPlainGpr(Writer& writer, const char* prefix, U32 num)
{
    Put(writer, prefix);
    PutUnsigned(writer, num >> 2);
    PutSwiz(writer, num);
}

static void PutConst(Writer& writer, U32 num)
{
    Put(writer, "c");
    PutUnsigned(writer, num >> 2);
    PutSwiz(writer, num);
}

static void PutRelative(Writer& writer, const char* file, I32 offset, bool alwaysOffset)
{
    Put(writer, file);
    Put(writer, "<a0.x");

    if (offset != 0 || alwaysOffset)
    {
        Put(writer, " + ");
        PutSigned(writer, offset);
    }

    Put(writer, ">");
}

static Src MakeSrc(SrcKind kind)
{
    Src src;
    std::memset(&src, 0, sizeof(src));
    src.kind = kind;

    return src;
}

static Src GprSrc(U32 num)
{
    Src src = MakeSrc(SrcKind::Gpr);
    src.num = static_cast<U16>(num);

    return src;
}

static Src DecodeMultisrc(U32 bits, bool full, bool repeat)
{
    const U32 select = (bits >> 11) & 7u;
    Src src = MakeSrc(SrcKind::Invalid);

    if (select == 0u)
    {
        if (((bits >> 8) & 3u) == 0u)
        {
            src = GprSrc(bits & 0xffu);
            src.last = ((bits >> 10) & 1u) != 0u;
        }
    }
    else if (select == 2u || select == 6u)
    {
        src = MakeSrc(SrcKind::Const);
        src.num = static_cast<U16>(bits & 0x7ffu);
    }
    else if (select == 1u)
    {
        src = MakeSrc(((bits >> 10) & 1u) ? SrcKind::RelConst : SrcKind::RelGpr);
        src.offset = SignExtend(bits & 0x3ffu, 10u);
    }
    else if (select == 4u)
    {
        src = MakeSrc(SrcKind::Immed);
        src.imm = bits & 0x7ffu;
        src.offset = SignExtend(bits & 0x7ffu, 11u);
    }
    else if (select == 5u)
    {
        src = MakeSrc(SrcKind::Flut);
        src.num = static_cast<U16>(bits & 0x3ffu);
        src.half = ((bits >> 10) & 1u) != 0u;
    }

    if (src.kind != SrcKind::Flut) src.half = !full;
    src.neg = ((bits >> 14) & 1u) != 0u;
    src.abs = ((bits >> 15) & 1u) != 0u;
    src.repeat = repeat;

    return src;
}

static void PutMultisrc(Writer& writer, const Src& src)
{
    const char* absneg = ABSNEG_NAMES[(src.neg ? 1u : 0u) | (src.abs ? 2u : 0u)];

    switch (src.kind)
    {
        case SrcKind::Gpr:
            PutIf(writer, src.last, "(last)");
            Put(writer, absneg);
            PutIf(writer, src.repeat, "(r)");
            PutIf(writer, src.half, "h");
            PutRegGpr(writer, src.num);
            break;
        case SrcKind::Const:
            Put(writer, absneg);
            PutIf(writer, src.repeat, "(r)");
            PutIf(writer, src.half, "h");
            PutConst(writer, src.num);
            break;
        case SrcKind::RelGpr:
        case SrcKind::RelConst:
            Put(writer, absneg);
            PutIf(writer, src.repeat, "(r)");
            PutIf(writer, src.half, "h");
            PutRelative(writer, src.kind == SrcKind::RelGpr ? "r" : "c", src.offset, false);
            break;
        case SrcKind::Immed:
            Put(writer, absneg);
            PutIf(writer, src.repeat, "(r)");

            if (src.half)
            {
                Put(writer, "h(");
                PutSigned(writer, src.offset);
                Put(writer, ")");
            }
            else
            {
                PutSigned(writer, src.offset);
            }

            break;
        case SrcKind::Flut:
            Put(writer, absneg);
            PutIf(writer, src.repeat, "(r)");
            PutIf(writer, src.half, "h");
            PutEnum(writer, FLUT_NAMES, 12u, src.num);
            break;
        default:
            break;
    }
}

static Src DecodeCat3Src(U32 bits, bool half, bool immEncoding, bool& warning)
{
    const U32 select = (bits >> 11) & 3u;
    Src src = MakeSrc(SrcKind::Invalid);

    if (select == 0u)
    {
        if (((bits >> 8) & 3u) == 0u)
        {
            src = GprSrc(bits & 0xffu);
            src.last = ((bits >> 10) & 1u) != 0u;
        }
    }
    else if (select == 1u)
    {
        src = MakeSrc(((bits >> 10) & 1u) ? SrcKind::RelConst : SrcKind::RelGpr);
        src.offset = SignExtend(bits & 0x3ffu, 10u);
    }
    else if (immEncoding)
    {
        src = MakeSrc(SrcKind::Immed);
        src.imm = bits & 0xfffu;
        src.offset = static_cast<I32>(src.imm);
    }
    else
    {
        src = MakeSrc(SrcKind::Const);
        src.num = static_cast<U16>(bits & 0x7ffu);
        if (select == 3u) warning = true;
    }

    src.half = half;

    return src;
}

static void PutCat3Src(Writer& writer, const Src& src)
{
    switch (src.kind)
    {
        case SrcKind::Gpr:
            PutIf(writer, src.last, "(last)");
            PutIf(writer, src.half, "h");
            PutRegGpr(writer, src.num);
            break;
        case SrcKind::Const:
            PutIf(writer, src.half, "h");
            PutConst(writer, src.num);
            break;
        case SrcKind::Immed:
            PutUnsigned(writer, src.imm);
            break;
        case SrcKind::RelGpr:
        case SrcKind::RelConst:
            PutIf(writer, src.half, "h");
            PutRelative(writer, src.kind == SrcKind::RelGpr ? "r" : "c", src.offset, true);
            break;
        default:
            break;
    }
}

static void DecodeCat0(Instr& instr)
{
    const U64 raw = instr.raw;

    instr.immed = static_cast<I32>(Bits(raw, 0, 31));
    instr.repeat = static_cast<U8>(Bits(raw, 40, 42));
    instr.ss = Bit(raw, 44);
    instr.eq = Bit(raw, 48);
    instr.jp = Bit(raw, 59);
    instr.sy = Bit(raw, 60);
    instr.eolm = Bit(raw, 32);
    instr.eogm = Bit(raw, 33);
    instr.eostsc = Bit(raw, 34);
    instr.inv1 = Bit(raw, 52);
    instr.comp1 = static_cast<U8>(Bits(raw, 53, 54));
    instr.inv2 = Bit(raw, 45);
    instr.comp2 = static_cast<U8>(Bits(raw, 46, 47));
    instr.index = static_cast<U8>(Bits(raw, 32, 36));
    instr.clusterSize = static_cast<U16>(2u << Bits(raw, 52, 54));

    if (instr.form == Form::Cat0Brax) instr.warning = true;
}

static void PrintCat0(Writer& writer, const Instr& instr)
{
    if (instr.form == Form::Cat0Brax) return;

    PutIf(writer, instr.sy, "(sy)");
    PutIf(writer, instr.ss, "(ss)");

    switch (instr.form)
    {
        case Form::Cat0Plain:
            PutIf(writer, instr.eq, "(eq)");
            PutIf(writer, instr.jp, "(jp)");
            PutIf(writer, instr.eolm, "(eolm)");
            PutIf(writer, instr.eogm, "(eogm)");
            PutIf(writer, instr.eostsc, "(eostsc)");

            if (instr.repeat != 0u)
            {
                Put(writer, "(rpt");
                PutUnsigned(writer, instr.repeat);
                Put(writer, ")");
            }

            Put(writer, instr.name);
            break;
        case Form::Cat0Kill:
            PutIf(writer, instr.eq, "(eq)");
            PutIf(writer, instr.jp, "(jp)");
            Put(writer, instr.name);
            Put(writer, " ");
            PutIf(writer, instr.inv1, "!");
            Put(writer, "p0");
            PutSwiz(writer, instr.comp1);
            break;
        case Form::Cat0Immed:
            PutIf(writer, instr.jp, "(jp)");
            Put(writer, instr.name);
            Put(writer, " #");
            PutSigned(writer, instr.immed);
            break;
        case Form::Cat0Getlast:
            PutIf(writer, instr.jp, "(jp)");
            Put(writer, instr.name);
            Put(writer, ".w");
            PutUnsigned(writer, instr.clusterSize);
            Put(writer, " #");
            PutSigned(writer, instr.immed);
            break;
        case Form::Cat0Brac:
            PutIf(writer, instr.eq, "(eq)");
            PutIf(writer, instr.jp, "(jp)");
            Put(writer, instr.name);
            Put(writer, ".");
            PutUnsigned(writer, instr.index);
            Put(writer, " #");
            PutSigned(writer, instr.immed);
            break;
        case Form::Cat0Branch1:
        case Form::Cat0Branch2:
            PutIf(writer, instr.eq, "(eq)");
            PutIf(writer, instr.jp, "(jp)");
            Put(writer, instr.name);
            Put(writer, " ");
            PutIf(writer, instr.inv1, "!");
            Put(writer, "p0");
            PutSwiz(writer, instr.comp1);

            if (instr.form == Form::Cat0Branch2)
            {
                Put(writer, ", ");
                PutIf(writer, instr.inv2, "!");
                Put(writer, "p0");
                PutSwiz(writer, instr.comp2);
            }

            Put(writer, ", #");
            PutSigned(writer, instr.immed);
            break;
        default:
            break;
    }
}

static void DecodeCat1Dst(Instr& instr)
{
    const U32 raw = Bits(instr.raw, 32, 39);

    if (Bit(instr.raw, 49))
    {
        instr.dst = MakeSrc(SrcKind::RelGpr);
        instr.dst.offset = static_cast<I32>(raw);
    }
    else
    {
        instr.dst = GprSrc(raw);
    }

    instr.dst.half = Cat1TypeIsHalf(instr.dstType);
}

static void PutCat1Dst(Writer& writer, const Src& dst)
{
    PutIf(writer, dst.half, "h");

    if (dst.kind == SrcKind::RelGpr)
    {
        PutRelative(writer, "r", dst.offset, false);
        return;
    }

    PutRegGpr(writer, dst.num);
}

static void DecodeCat1(Instr& instr)
{
    const U64 raw = instr.raw;

    instr.sat = Bit(raw, 42);
    instr.ss = Bit(raw, 44);
    instr.ul = Bit(raw, 45);
    instr.round = static_cast<U8>(Bits(raw, 55, 56));
    instr.jp = Bit(raw, 59);
    instr.sy = Bit(raw, 60);
    instr.dstType = static_cast<U8>(Bits(raw, 46, 48));
    instr.srcType = static_cast<U8>(Bits(raw, 50, 52));
    instr.repeat = static_cast<U8>(Bits(raw, 40, 41));

    const bool srcHalf = Cat1TypeIsHalf(instr.srcType);
    const bool dstHalf = Cat1TypeIsHalf(instr.dstType);
    const bool srcR = Bit(raw, 43);

    switch (instr.form)
    {
        case Form::Cat1Mov:
        case Form::Cat1MovsImmed:
        case Form::Cat1MovsA0:
        {
            DecodeCat1Dst(instr);
            const U32 rawDst = Bits(raw, 32, 39);
            instr.isMova = rawDst == 0xf4u && instr.srcType == Ir3Isa::TYPE_S16 && instr.dstType == Ir3Isa::TYPE_S16;
            instr.isMova1 = !instr.isMova && rawDst == 0xf5u && instr.srcType == Ir3Isa::TYPE_U16 &&
                            instr.dstType == Ir3Isa::TYPE_U16;
            if (instr.form != Form::Cat1Mov) instr.isMova = instr.isMova1 = false;

            Src& src = instr.src[0];

            if (instr.op == Op::MovImmed)
            {
                src = MakeSrc(SrcKind::Immed);
                src.imm = Bits(raw, 0, 31);
            }
            else if (instr.op == Op::MovConst)
            {
                src = MakeSrc(SrcKind::Const);
                src.num = static_cast<U16>(Bits(raw, 0, 10));
            }
            else if (instr.op == Op::MovRelgpr || instr.op == Op::MovRelconst)
            {
                src = MakeSrc(instr.op == Op::MovRelgpr ? SrcKind::RelGpr : SrcKind::RelConst);
                src.offset = SignExtend(Bits(raw, 0, 9), 10u);
            }
            else
            {
                src = GprSrc(Bits(raw, 0, 7));
                src.last = Bit(raw, 10);
            }

            src.half = srcHalf;
            src.repeat = srcR;
            instr.invocation = static_cast<U8>(Bits(raw, 23, 29));
            break;
        }
        case Form::Cat1Swz:
        case Form::Cat1Gat:
        case Form::Cat1Sct:
        {
            instr.dsts[0] = GprSrc(Bits(raw, 32, 39));
            instr.src[0] = GprSrc(Bits(raw, 0, 7));

            if (instr.form == Form::Cat1Swz)
            {
                instr.src[1] = GprSrc(Bits(raw, 8, 15));
                instr.dsts[1] = GprSrc(Bits(raw, 16, 23));
            }
            else if (instr.form == Form::Cat1Gat)
            {
                instr.src[1] = GprSrc(Bits(raw, 8, 15));
                instr.src[2] = GprSrc(Bits(raw, 16, 23));
                instr.src[3] = GprSrc(Bits(raw, 24, 31));
            }
            else
            {
                instr.dsts[1] = GprSrc(Bits(raw, 8, 15));
                instr.dsts[2] = GprSrc(Bits(raw, 16, 23));
                instr.dsts[3] = GprSrc(Bits(raw, 24, 31));
            }

            for (U32 index = 0; index < 4u; ++index)
            {
                instr.src[index].half = srcHalf;
                instr.dsts[index].half = dstHalf;
            }

            instr.repeat = 0u;
            break;
        }
        case Form::Cat1Movmsk:
            DecodeCat1Dst(instr);
            instr.dst.half = false;
            instr.size = (static_cast<U32>(instr.repeat) + 1u) * 32u;
            break;
        default:
            break;
    }
}

static void PutCat1Src(Writer& writer, const Instr& instr)
{
    const Src& src = instr.src[0];

    switch (src.kind)
    {
        case SrcKind::Immed:
            switch (instr.srcType)
            {
                case Ir3Isa::TYPE_F16:
                    Put(writer, "h(");
                    PutFloatField(writer, src.imm & 0xffffu, true);
                    Put(writer, ")");
                    break;
                case Ir3Isa::TYPE_F32:
                    Put(writer, "(");
                    PutFloatField(writer, src.imm, false);
                    Put(writer, ")");
                    break;
                case Ir3Isa::TYPE_U32:
                    if (src.imm > 0x1000u)
                    {
                        Put(writer, "0x");
                        PutHex(writer, src.imm);
                    }
                    else
                    {
                        PutUnsigned(writer, src.imm);
                    }
                    break;
                case Ir3Isa::TYPE_S16:
                    PutSigned(writer, SignExtend(src.imm & 0xffffu, 16u));
                    break;
                case Ir3Isa::TYPE_S32:
                    PutSigned(writer, static_cast<I32>(src.imm));
                    break;
                default:
                    PutUnsigned(writer, src.imm);
                    break;
            }
            break;
        case SrcKind::Const:
            PutIf(writer, src.repeat, "(r)");
            PutIf(writer, src.half, "h");
            PutConst(writer, src.num);
            break;
        case SrcKind::Gpr:
            PutIf(writer, src.last, "(last)");
            PutIf(writer, src.repeat, "(r)");
            PutIf(writer, src.half, "h");
            PutRegGpr(writer, src.num);
            break;
        case SrcKind::RelGpr:
        case SrcKind::RelConst:
            PutIf(writer, src.repeat, "(r)");
            PutIf(writer, src.half, "h");
            PutRelative(writer, src.kind == SrcKind::RelGpr ? "r" : "c", src.offset, false);
            break;
        default:
            break;
    }
}

static void PutRepeat2(Writer& writer, U32 repeat)
{
    if (repeat == 0u) return;

    Put(writer, "(rpt");
    PutUnsigned(writer, repeat);
    Put(writer, ")");
}

static void PutCat1Types(Writer& writer, const Instr& instr)
{
    Put(writer, TYPE_NAMES[instr.srcType]);
    Put(writer, TYPE_NAMES[instr.dstType]);
    Put(writer, " ");
    Put(writer, ROUND_NAMES[instr.round]);
    PutIf(writer, instr.sat, "(sat)");
}

static void PutHalfReg(Writer& writer, const Src& src)
{
    PutIf(writer, src.half, "h");
    PutRegGpr(writer, src.num);
}

static void PrintCat1(Writer& writer, const Instr& instr)
{
    PutIf(writer, instr.sy, "(sy)");
    PutIf(writer, instr.ss, "(ss)");
    PutIf(writer, instr.jp, "(jp)");

    switch (instr.form)
    {
        case Form::Cat1Mov:
            PutRepeat2(writer, instr.repeat);
            PutIf(writer, instr.ul, "(ul)");

            if (instr.isMova || instr.isMova1)
            {
                Put(writer, instr.isMova ? "mova" : "mova1");
                PutIf(writer, instr.src[0].repeat, ".u");
                Put(writer, " ");
                Put(writer, ROUND_NAMES[instr.round]);
                PutIf(writer, instr.sat, "(sat)");
                Put(writer, instr.isMova ? "a0.x, " : "a1.x, ");
                PutCat1Src(writer, instr);
                break;
            }

            Put(writer, instr.srcType != instr.dstType ? "cov." : "mov.");
            PutCat1Types(writer, instr);
            PutCat1Dst(writer, instr.dst);
            Put(writer, ", ");
            PutCat1Src(writer, instr);
            break;
        case Form::Cat1MovsImmed:
        case Form::Cat1MovsA0:
            PutRepeat2(writer, instr.repeat);
            PutIf(writer, instr.ul, "(ul)");
            Put(writer, "movs.");
            PutCat1Types(writer, instr);
            PutCat1Dst(writer, instr.dst);
            Put(writer, ", ");
            PutCat1Src(writer, instr);

            if (instr.form == Form::Cat1MovsImmed)
            {
                Put(writer, ", ");
                PutUnsigned(writer, instr.invocation);
            }
            else
            {
                Put(writer, ", a0.x");
            }

            break;
        case Form::Cat1Swz:
        case Form::Cat1Gat:
        case Form::Cat1Sct:
            PutIf(writer, instr.ul, "(ul)");
            Put(writer, instr.name);
            Put(writer, ".");
            PutCat1Types(writer, instr);
            PutHalfReg(writer, instr.dsts[0]);

            if (instr.form == Form::Cat1Swz)
            {
                Put(writer, ", ");
                PutHalfReg(writer, instr.dsts[1]);
                Put(writer, ", ");
                PutHalfReg(writer, instr.src[0]);
                Put(writer, ", ");
                PutHalfReg(writer, instr.src[1]);
            }
            else if (instr.form == Form::Cat1Gat)
            {
                for (U32 index = 0; index < 4u; ++index)
                {
                    Put(writer, ", ");
                    PutHalfReg(writer, instr.src[index]);
                }
            }
            else
            {
                for (U32 index = 1; index < 4u; ++index)
                {
                    Put(writer, ", ");
                    PutHalfReg(writer, instr.dsts[index]);
                }

                Put(writer, ", ");
                PutHalfReg(writer, instr.src[0]);
            }

            break;
        case Form::Cat1Movmsk:
            PutIf(writer, instr.ul, "(ul)");
            Put(writer, "movmsk.w");
            PutUnsigned(writer, instr.size);
            Put(writer, " ");
            PutCat1Dst(writer, instr.dst);
            break;
        default:
            break;
    }
}

static void DecodeCat2(Instr& instr)
{
    const U64 raw = instr.raw;
    const bool src1R = Bit(raw, 43);
    const bool src2R = Bit(raw, 51);

    instr.repeat = static_cast<U8>(Bits(raw, 40, 41));
    instr.sat = Bit(raw, 42);
    instr.ss = Bit(raw, 44);
    instr.ul = Bit(raw, 45);
    instr.dstConv = Bit(raw, 46);
    instr.ei = Bit(raw, 47);
    instr.cond = static_cast<U8>(Bits(raw, 48, 50));
    instr.full = Bit(raw, 52);
    instr.jp = Bit(raw, 59);
    instr.sy = Bit(raw, 60);

    const U32 rawDst = Bits(raw, 32, 39);
    instr.dst = GprSrc(rawDst);
    instr.dstHalf = (instr.full == instr.dstConv) && rawDst <= 0xf7u;
    instr.dst.half = instr.dstHalf;

    const bool nopMode = (src1R || src2R) && instr.repeat == 0u;
    instr.nop = nopMode ? static_cast<U8>((src1R ? 1u : 0u) | (src2R ? 2u : 0u)) : 0u;

    instr.src[0] = DecodeMultisrc(Bits(raw, 0, 15), instr.full, nopMode ? false : src1R);

    if (instr.form != Form::Cat2One) instr.src[1] = DecodeMultisrc(Bits(raw, 16, 31), instr.full, nopMode ? false : src2R);
    if (instr.src[0].kind == SrcKind::Invalid || instr.src[1].kind == SrcKind::Invalid) instr.warning = true;
}

static void PutCat2Dst(Writer& writer, const Instr& instr)
{
    PutIf(writer, instr.dstHalf, "h");

    const U32 gpr = instr.dst.num >> 2;

    if (gpr == Ir3Isa::REG_A0)
    {
        Put(writer, "up0");
        PutSwiz(writer, instr.dst.num);
        return;
    }

    PutRegGpr(writer, instr.dst.num);
}

static void PutNop(Writer& writer, U32 nop)
{
    Put(writer, "(nop");
    PutUnsigned(writer, nop);
    Put(writer, ") ");
}

static void PrintCat2(Writer& writer, const Instr& instr)
{
    const bool nopMode = instr.nop != 0u;

    PutIf(writer, instr.sy, "(sy)");
    PutIf(writer, instr.ss, "(ss)");
    PutIf(writer, instr.jp, "(jp)");

    const bool satFirst = instr.form == Form::Cat2Cond || instr.form == Form::Cat2Input;

    if (satFirst) PutIf(writer, instr.sat, "(sat)");

    if (nopMode)
    {
        PutNop(writer, instr.nop);
    }
    else
    {
        PutRepeat2(writer, instr.repeat);
    }

    PutIf(writer, instr.ul, "(ul)");
    Put(writer, instr.name);

    if (instr.form == Form::Cat2Cond)
    {
        Put(writer, ".");
        PutEnum(writer, COND_NAMES, 6u, instr.cond);
    }

    Put(writer, " ");

    if (!satFirst) PutIf(writer, instr.sat, "(sat)");

    PutIf(writer, instr.ei, "(ei)");
    PutCat2Dst(writer, instr);
    Put(writer, ", ");
    PutMultisrc(writer, instr.src[0]);

    if (instr.form == Form::Cat2One) return;

    Put(writer, ", ");
    PutMultisrc(writer, instr.src[1]);
}

static void DecodeCat3(Instr& instr, U32 aux)
{
    const U64 raw = instr.raw;
    const bool src1R = Bit(raw, 43);
    const bool src2R = Bit(raw, 15);

    instr.repeat = static_cast<U8>(Bits(raw, 40, 41));
    instr.ss = Bit(raw, 44);
    instr.ul = Bit(raw, 45);
    instr.dstConv = Bit(raw, 46);
    instr.jp = Bit(raw, 59);
    instr.sy = Bit(raw, 60);

    const bool nopMode = (src1R || src2R) && instr.repeat == 0u;
    instr.nop = nopMode ? static_cast<U8>((src1R ? 1u : 0u) | (src2R ? 2u : 0u)) : 0u;

    const U32 rawDst = Bits(raw, 32, 39);
    bool src1Imm = false;
    bool src3Imm = false;

    switch (instr.form)
    {
        case Form::Cat3:
            instr.full = aux != 0u;
            instr.sat = Bit(raw, 42);
            instr.dstHalf = (instr.full == instr.dstConv) && rawDst <= 0xf7u;
            break;
        case Form::Cat3Alt:
            instr.full = Bit(raw, 42);
            instr.sat = false;
            instr.dstHalf = (instr.full == instr.dstConv) && rawDst <= 0xf7u;
            instr.immEncoding = true;
            src1Imm = true;
            src3Imm = true;
            break;
        case Form::Cat3Dp:
            instr.full = true;
            instr.sat = Bit(raw, 42);
            instr.dstHalf = false;
            instr.signedness = static_cast<U8>(Bit(raw, 14));
            instr.pack = static_cast<U8>(Bit(raw, 30));
            break;
        case Form::Cat3Wmm:
            instr.full = Bit(raw, 31);
            instr.sat = false;
            instr.dstHalf = !Bit(raw, 46);
            src3Imm = true;
            break;
        default:
            break;
    }

    const bool half = !instr.full;

    instr.dst = GprSrc(rawDst);
    instr.dst.half = instr.dstHalf;
    instr.src[0] = DecodeCat3Src(Bits(raw, 0, 12), half, src1Imm, instr.warning);
    instr.src[1] = GprSrc(Bits(raw, 47, 54));
    instr.src[1].half = half;
    instr.src[2] = DecodeCat3Src(Bits(raw, 16, 28), half, src3Imm, instr.warning);

    if ((instr.form == Form::Cat3Dp || instr.form == Form::Cat3Wmm) && instr.src[0].kind == SrcKind::Const) instr.warning = true;
    if (instr.form == Form::Cat3Dp && instr.src[2].kind == SrcKind::Const) instr.warning = true;

    if (instr.form != Form::Cat3Dp) instr.src[0].neg = Bit(raw, 14);
    if (instr.form != Form::Cat3Dp) instr.src[1].neg = Bit(raw, 30);
    if (instr.form != Form::Cat3Wmm) instr.src[2].neg = Bit(raw, 31);

    instr.src[0].repeat = !nopMode && src1R;
    instr.src[1].repeat = !nopMode && src2R;
    instr.src[2].repeat = Bit(raw, 29);

    if (instr.src[0].kind == SrcKind::Invalid || instr.src[2].kind == SrcKind::Invalid) instr.warning = true;
}

static void PrintCat3(Writer& writer, const Instr& instr)
{
    const bool nopMode = instr.nop != 0u;
    const bool dp = instr.form == Form::Cat3Dp;

    PutIf(writer, instr.sy, "(sy)");
    PutIf(writer, instr.ss, "(ss)");
    PutIf(writer, instr.jp, "(jp)");

    if (nopMode)
    {
        PutNop(writer, instr.nop);
    }
    else if (!dp)
    {
        PutRepeat2(writer, instr.repeat);
    }

    PutIf(writer, instr.ul, "(ul)");
    Put(writer, instr.name);

    if (dp)
    {
        Put(writer, instr.signedness ? ".mixed" : ".unsigned");
        Put(writer, instr.pack ? ".high" : ".low");
    }

    Put(writer, " ");
    PutIf(writer, instr.sat, "(sat)");
    PutIf(writer, instr.dstHalf, "h");
    PutRegGpr(writer, instr.dst.num);
    Put(writer, ", ");

    PutIf(writer, instr.src[0].neg, "(neg)");
    PutIf(writer, instr.src[0].repeat, "(r)");
    PutCat3Src(writer, instr.src[0]);
    Put(writer, ", ");

    PutIf(writer, instr.src[1].neg, "(neg)");
    PutIf(writer, instr.src[1].repeat, "(r)");
    PutIf(writer, instr.src[1].half && !dp, "h");
    PutRegGpr(writer, instr.src[1].num);
    Put(writer, ", ");

    PutIf(writer, instr.src[2].neg, "(neg)");
    PutIf(writer, instr.src[2].repeat && (!nopMode || dp), "(r)");
    PutCat3Src(writer, instr.src[2]);
}

static void DecodeCat4(Instr& instr)
{
    const U64 raw = instr.raw;

    instr.repeat = static_cast<U8>(Bits(raw, 40, 41));
    instr.sat = Bit(raw, 42);
    instr.ss = Bit(raw, 44);
    instr.ul = Bit(raw, 45);
    instr.dstConv = Bit(raw, 46);
    instr.full = Bit(raw, 52);
    instr.jp = Bit(raw, 59);
    instr.sy = Bit(raw, 60);

    const U32 rawDst = Bits(raw, 32, 39);
    instr.dst = GprSrc(rawDst);
    instr.dstHalf = (instr.full == instr.dstConv) && rawDst <= 0xf7u;
    instr.dst.half = instr.dstHalf;
    instr.src[0] = DecodeMultisrc(Bits(raw, 0, 15), instr.full, Bit(raw, 43));

    if (instr.src[0].kind == SrcKind::Invalid) instr.warning = true;
}

static void PrintCat4(Writer& writer, const Instr& instr)
{
    PutIf(writer, instr.sy, "(sy)");
    PutIf(writer, instr.ss, "(ss)");
    PutIf(writer, instr.jp, "(jp)");
    PutIf(writer, instr.sat, "(sat)");
    PutRepeat2(writer, instr.repeat);
    PutIf(writer, instr.ul, "(ul)");
    Put(writer, instr.name);
    Put(writer, " ");
    PutIf(writer, instr.dstHalf, "h");
    PutRegGpr(writer, instr.dst.num);
    Put(writer, ", ");
    PutMultisrc(writer, instr.src[0]);
}

static bool DescModeIsBindless(U32 mode)
{
    return mode == 1u || mode == 2u || mode == 3u || mode == 5u || mode == 6u || mode == 7u;
}

static bool DescModeUsesA1(U32 mode)
{
    return mode == 1u || mode == 3u || mode == 7u;
}

static void DecodeCat5(Instr& instr, U32 aux)
{
    const U64 raw = instr.raw;

    instr.jp = Bit(raw, 59);
    instr.sy = Bit(raw, 60);

    if (instr.form == Form::Cat5Tcinv) return;

    instr.full = Bit(raw, 0);
    instr.type = static_cast<U8>(Bits(raw, 44, 46));
    instr.wrmask = static_cast<U8>(Bits(raw, 40, 43));
    instr.is3d = Bit(raw, 48);
    instr.isArray = Bit(raw, 49);
    instr.s2enBindless = Bit(raw, 51);
    instr.numSrc = static_cast<U8>(aux & 3u);
    instr.hasSamp = (aux & 4u) != 0u;
    instr.hasTex = (aux & 8u) != 0u;
    instr.hasType = (aux & 16u) != 0u;
    instr.rck = instr.type == 7u;
    instr.dst = GprSrc(Bits(raw, 32, 39));
    instr.dst.half = Ir3Isa::TypeIsHalf(instr.type);

    switch (instr.form)
    {
        case Form::Cat5Tex:
            instr.clp = Bit(raw, 18);
            instr.svFlag = Bit(raw, 50);
            instr.offsetFlag = Bit(raw, 52);
            instr.projFlag = Bit(raw, 53);
            break;
        case Form::Cat5Isam:
            instr.oneD = !Bit(raw, 18);
            instr.svFlag = Bit(raw, 50);
            instr.offsetFlag = Bit(raw, 52);
            instr.srcImmOffset = Bit(raw, 53);
            break;
        case Form::Cat5Img:
            instr.matchMode = static_cast<U8>(Bit(raw, 50));
            break;
        case Form::Cat5Brcst:
            instr.offsetFlag = Bit(raw, 52);
            instr.clusterSize = static_cast<U16>(2u << Bits(raw, 19, 20));
            break;
        case Form::Cat5Quad:
            instr.offsetFlag = Bit(raw, 52);
            break;
        default:
            break;
    }

    const bool half = !instr.full;

    if (instr.numSrc > 0u)
    {
        instr.src[0] = GprSrc(Bits(raw, 1, 8));
        instr.src[0].half = half;
    }
    else if (Bits(raw, 1, 8) != 0u)
    {
        instr.warning = true;
    }

    const U32 src2Bits = Bits(raw, 9, 16);

    if (instr.offsetFlag || instr.clp || instr.numSrc > 1u)
    {
        instr.src[1] = GprSrc(src2Bits);
        instr.src[1].half = half;
    }
    else if (instr.srcImmOffset)
    {
        instr.src[1] = MakeSrc(SrcKind::Immed);
        instr.src[1].imm = src2Bits;
    }
    else if (src2Bits != 0u)
    {
        instr.warning = true;
    }

    const bool texBase = instr.form == Form::Cat5Tex || instr.form == Form::Cat5Isam || instr.form == Form::Cat5Img;

    if (texBase && instr.s2enBindless)
    {
        instr.descMode = static_cast<U8>(Bits(raw, 29, 31));
        instr.base = static_cast<U8>((Bits(raw, 19, 20) << 1) | (Bit(raw, 47) ? 1u : 0u));
        instr.bindless = DescModeIsBindless(instr.descMode);

        const U32 src3 = Bits(raw, 21, 28);

        if (instr.descMode < 6u)
        {
            instr.src[2] = GprSrc(src3);
            instr.src[2].half = !instr.bindless;
        }
        else if (DescModeUsesA1(instr.descMode))
        {
            if (instr.gen < 7u)
            {
                instr.samp = static_cast<U8>(src3);
            }
            else
            {
                instr.tex = static_cast<U8>(src3);
            }
        }
        else
        {
            instr.samp = static_cast<U8>(src3 & 0xfu);
            instr.tex = static_cast<U8>(src3 >> 4);
        }

        return;
    }

    instr.samp = static_cast<U8>(Bits(raw, 21, 24));
    instr.tex = static_cast<U8>(Bits(raw, 25, 31));

    if (!instr.hasSamp && instr.samp != 0u) instr.warning = true;
    if (!instr.hasTex && instr.tex != 0u) instr.warning = true;
    if (Bit(raw, 47)) instr.warning = true;
    if (texBase && Bits(raw, 19, 20) != 0u) instr.warning = true;
}

static void PutCat5Type(Writer& writer, const Instr& instr)
{
    Put(writer, " ");

    if (instr.hasType && instr.type != 7u)
    {
        Put(writer, "(");
        Put(writer, TYPE_NAMES[instr.type]);
        Put(writer, ")");
    }

    Put(writer, "(");
    Put(writer, WRMASK_NAMES[instr.wrmask]);
    Put(writer, ")");
    PutIf(writer, instr.dst.half, "h");
    PutRegGpr(writer, instr.dst.num);
}

static void PutCat5Srcs(Writer& writer, const Instr& instr)
{
    if (instr.src[0].kind == SrcKind::Gpr)
    {
        Put(writer, ", ");
        PutHalfReg(writer, instr.src[0]);
    }

    if (instr.src[1].kind == SrcKind::Gpr)
    {
        Put(writer, ", ");
        PutHalfReg(writer, instr.src[1]);
    }
    else if (instr.src[1].kind == SrcKind::Immed && instr.src[1].imm != 0u)
    {
        Put(writer, "+");
        PutUnsigned(writer, instr.src[1].imm);
    }
}

static void PrintCat5(Writer& writer, const Instr& instr)
{
    PutIf(writer, instr.sy, "(sy)");
    PutIf(writer, instr.jp, "(jp)");
    Put(writer, instr.name);

    if (instr.form == Form::Cat5Tcinv) return;

    if (instr.form == Form::Cat5Brcst)
    {
        Put(writer, ".w");
        PutUnsigned(writer, instr.clusterSize);
        PutCat5Type(writer, instr);

        if (instr.src[0].kind == SrcKind::Gpr)
        {
            Put(writer, ", ");
            PutHalfReg(writer, instr.src[0]);
        }

        return;
    }

    if (instr.form == Form::Cat5Quad)
    {
        PutCat5Type(writer, instr);
        PutCat5Srcs(writer, instr);
        return;
    }

    const bool s2en = instr.s2enBindless && (instr.form == Form::Cat5Tex || instr.form == Form::Cat5Isam || instr.form == Form::Cat5Img);

    PutIf(writer, instr.is3d, ".3d");
    PutIf(writer, instr.isArray, ".a");
    PutIf(writer, instr.offsetFlag, ".o");
    PutIf(writer, instr.projFlag, ".p");

    if (instr.form == Form::Cat5Tex) PutIf(writer, instr.svFlag, ".s");
    if (instr.form == Form::Cat5Isam) PutIf(writer, instr.svFlag, ".v");

    if (s2en)
    {
        if (instr.op == Op::ImgBindless) Put(writer, instr.matchMode ? ".ssd" : ".sad");

        PutIf(writer, instr.descMode < 6u, ".s2en");
        PutIf(writer, instr.descMode == 0u || instr.descMode == 1u || instr.descMode == 5u, ".uniform");
        PutIf(writer, instr.descMode == 2u || instr.descMode == 3u || instr.descMode == 4u, ".nonuniform");

        if (instr.bindless)
        {
            Put(writer, ".base");
            PutUnsigned(writer, instr.base);
        }
    }

    PutIf(writer, instr.oneD, ".1d");
    PutIf(writer, instr.clp, ".clp");
    PutIf(writer, instr.rck, ".rck");
    PutCat5Type(writer, instr);
    PutCat5Srcs(writer, instr);

    if (!s2en)
    {
        if (instr.hasSamp)
        {
            Put(writer, ", s#");
            PutUnsigned(writer, instr.samp);
        }

        if (instr.hasTex)
        {
            Put(writer, ", t#");
            PutUnsigned(writer, instr.tex);
        }

        return;
    }

    if (instr.descMode < 6u)
    {
        Put(writer, ", ");
        PutHalfReg(writer, instr.src[2]);
    }
    else if (DescModeUsesA1(instr.descMode))
    {
        if (instr.gen < 7u && instr.hasSamp)
        {
            Put(writer, ", s#");
            PutUnsigned(writer, instr.samp);
        }

        if (instr.gen >= 7u && instr.hasTex)
        {
            Put(writer, ", t#");
            PutUnsigned(writer, instr.tex);
        }
    }
    else
    {
        if (instr.hasSamp)
        {
            Put(writer, ", s#");
            PutUnsigned(writer, instr.samp);
        }

        if (instr.hasTex)
        {
            Put(writer, ", t#");
            PutUnsigned(writer, instr.tex);
        }
    }

    PutIf(writer, DescModeUsesA1(instr.descMode), ", a1.x");
}

static Src Cat6Src(U32 bits, bool immediate)
{
    if (immediate)
    {
        Src src = MakeSrc(SrcKind::Immed);
        src.imm = bits;

        return src;
    }

    return GprSrc(bits);
}

static Src ConstOrGpr(U32 bits, bool isConst)
{
    Src src = GprSrc(bits);
    if (isConst) src.kind = SrcKind::Const;

    return src;
}

static Src ConstDst(U32 bits)
{
    Src src = MakeSrc(((bits >> 8) & 1u) ? SrcKind::ConstA1 : SrcKind::Const);
    src.num = static_cast<U16>(bits & 0xffu);

    return src;
}

static void PutCat6Src(Writer& writer, const Src& src)
{
    if (src.kind == SrcKind::Immed)
    {
        PutUnsigned(writer, src.imm);
        return;
    }

    PutPlainGpr(writer, src.kind == SrcKind::Const ? "c" : "r", src.num);
}

static void PutConstDst(Writer& writer, const Src& src)
{
    if (src.kind == SrcKind::ConstA1)
    {
        Put(writer, "a1.x");
        if (src.num != 0u) PutFormat(writer, "+%lld", src.num);
        return;
    }

    PutUnsigned(writer, src.num);
}

static void PutOffset(Writer& writer, I32 offset)
{
    if (offset != 0) PutFormat(writer, "%+lld", offset);
}

static void PutUoffset(Writer& writer, U32 offset)
{
    if (offset != 0u) PutFormat(writer, "+%lld", offset);
}

static U32 TypeShift(U32 type)
{
    if (type >= 6u) return 0u;

    return Ir3Isa::TypeIsHalf(type) ? 1u : 2u;
}

static void DecodeCat6(Instr& instr)
{
    const U64 raw = instr.raw;

    instr.jp = Bit(raw, 59);
    instr.sy = Bit(raw, 60);
    instr.type = static_cast<U8>(Bits(raw, 49, 51));

    switch (instr.form)
    {
        case Form::Cat6Ldg:
            instr.dst = GprSrc(Bits(raw, 32, 39));
            instr.src[0] = ConstOrGpr(Bits(raw, 14, 21), false);
            instr.offset = SignExtend(Bits(raw, 1, 13), 13u);
            instr.size = Bits(raw, 24, 26);
            break;
        case Form::Cat6LdgA:
            instr.dst = GprSrc(Bits(raw, 32, 39));
            instr.size = Bits(raw, 24, 26);
            instr.src[1] = GprSrc(Bits(raw, 1, 8));

            if (instr.gen < 7u)
            {
                instr.src[0] = ConstOrGpr(Bits(raw, 14, 21), false);
                instr.offset = static_cast<I32>(Bits(raw, 9, 10));
                instr.srcShift = static_cast<U8>(Bits(raw, 12, 13));
                if (Bit(raw, 11)) instr.warning = true;
            }
            else
            {
                instr.src[0] = ConstOrGpr(Bits(raw, 14, 21), Bit(raw, 13));
                instr.offset = static_cast<I32>(Bits(raw, 41, 48));
            }

            break;
        case Form::Cat6LdgK:
            instr.dst = ConstDst(Bits(raw, 32, 40));
            instr.src[0] = ConstOrGpr(Bits(raw, 14, 21), false);
            instr.offset = SignExtend(Bits(raw, 1, 13), 13u);
            instr.src[1] = Bit(raw, 23) ? Cat6Src(Bits(raw, 24, 31) + 1u, true) : GprSrc(Bits(raw, 24, 31));
            break;
        case Form::Cat6Stg:
            instr.src[0] = ConstOrGpr(Bits(raw, 41, 48), false);
            instr.src[2] = GprSrc(Bits(raw, 1, 8));
            instr.offset = SignExtend((Bits(raw, 9, 13) << 8) | Bits(raw, 32, 39), 13u);
            instr.size = Bits(raw, 24, 26);
            break;
        case Form::Cat6StgA:
            instr.src[2] = GprSrc(Bits(raw, 1, 8));
            instr.src[1] = GprSrc(Bits(raw, 32, 39));
            instr.size = Bits(raw, 24, 26);

            if (instr.gen < 7u)
            {
                instr.src[0] = ConstOrGpr(Bits(raw, 41, 48), false);
                instr.offset = static_cast<I32>(Bits(raw, 9, 10));
                instr.srcShift = static_cast<U8>(Bits(raw, 12, 13));
                if (Bit(raw, 11)) instr.warning = true;
            }
            else
            {
                instr.src[0] = ConstOrGpr(Bits(raw, 41, 48), Bit(raw, 13));
                instr.offset = static_cast<I32>(Bits(raw, 14, 21));
            }

            break;
        case Form::Cat6Ld:
            instr.dst = GprSrc(Bits(raw, 32, 39));
            instr.src[0] = GprSrc(Bits(raw, 14, 21));
            instr.offset = SignExtend(Bits(raw, 1, 13), 13u);
            instr.size = Bits(raw, 24, 31);
            break;
        case Form::Cat6Ldlv:
            instr.dst = GprSrc(Bits(raw, 32, 39));
            instr.offset = static_cast<I32>(Bits(raw, 1, 13));
            instr.size = Bits(raw, 24, 31);
            break;
        case Form::Cat6St:
            instr.dst = GprSrc(Bits(raw, 41, 48));
            instr.src[0] = GprSrc(Bits(raw, 1, 8));
            instr.offset = SignExtend((Bits(raw, 9, 13) << 8) | Bits(raw, 32, 39), 13u);
            instr.size = Bits(raw, 24, 31);
            break;
        case Form::Cat6Stc:
            instr.dst = ConstDst(Bits(raw, 32, 40));
            instr.src[0] = GprSrc(Bits(raw, 1, 8));
            instr.size = Bits(raw, 24, 26);
            break;
        case Form::Cat6Stsc:
            instr.dst = MakeSrc(SrcKind::Const);
            instr.dst.num = static_cast<U16>((Bits(raw, 9, 13) << 8) | Bits(raw, 32, 39));
            instr.src[0] = Cat6Src(Bits(raw, 1, 8), true);
            instr.size = Bits(raw, 24, 31);
            if (Bit(raw, 40)) instr.warning = true;
            break;
        case Form::Cat6Resinfo:
            instr.dst = GprSrc(Bits(raw, 32, 39));
            instr.dim = static_cast<U8>(Bits(raw, 9, 10) + 1u);
            instr.src[0] = Cat6Src(Bits(raw, 41, 48), Bit(raw, 53));
            break;
        case Form::Cat6AtomicLocal:
        case Form::Cat6AtomicGlobal:
            instr.dst = GprSrc(Bits(raw, 32, 39));
            instr.dim = static_cast<U8>(Bits(raw, 9, 10) + 1u);
            instr.typed = Bit(raw, 11);
            instr.typeSize = static_cast<U8>(Bits(raw, 12, 13) + 1u);
            instr.src[0] = Cat6Src(Bits(raw, 14, 21), Bit(raw, 22));
            instr.src[1] = Cat6Src(Bits(raw, 24, 31), Bit(raw, 23));
            break;
        case Form::Cat6Ray:
            instr.dst = GprSrc(Bits(raw, 32, 39));
            instr.src[0] = ConstOrGpr(Bits(raw, 14, 21), Bit(raw, 13));
            instr.src[1] = GprSrc(Bits(raw, 1, 8));
            instr.src[2] = GprSrc(Bits(raw, 24, 31));
            instr.src[3] = GprSrc(Bits(raw, 41, 48));
            break;
        case Form::Cat6LdcK:
        case Form::Cat6Ldc:
        case Form::Cat6GetId:
        case Form::Cat6Ibo1Src:
        case Form::Cat6IboLoadStore:
        case Form::Cat6IboAtomic:
            instr.base = static_cast<U8>(Bits(raw, 1, 3));
            instr.mode = static_cast<U8>(Bits(raw, 6, 7));
            instr.bindless = Bit(raw, 8);
            instr.typeSize = static_cast<U8>(Bits(raw, 12, 13) + 1u);
            instr.dim = static_cast<U8>(Bits(raw, 9, 10) + 1u);
            instr.typed = Bit(raw, 11);

            if (instr.form == Form::Cat6LdcK || instr.form == Form::Cat6Ldc)
            {
                instr.src[0] = Cat6Src(Bits(raw, 24, 31), Bit(raw, 23));
                instr.src[1] = Cat6Src(Bits(raw, 41, 48), instr.mode == 0u);
                instr.size = Bits(raw, 32, 39) + 1u;
                instr.offset = static_cast<I32>(Bits(raw, 9, 10));
                instr.uFlag = Bit(raw, 11);
                instr.dst = GprSrc(Bits(raw, 32, 39));
            }
            else if (instr.form == Form::Cat6GetId)
            {
                instr.dst = GprSrc(Bits(raw, 32, 39));
            }
            else if (instr.form == Form::Cat6Ibo1Src)
            {
                instr.dst = GprSrc(Bits(raw, 32, 39));
                instr.src[0] = Cat6Src(Bits(raw, 41, 48), instr.mode == 0u);
            }
            else
            {
                instr.src[0] = GprSrc(Bits(raw, 32, 39));
                instr.src[1] = GprSrc(Bits(raw, 24, 31));
                instr.src[2] = Cat6Src(Bits(raw, 41, 48), instr.mode == 0u);
                instr.rck = Bit(raw, 40);

                if (instr.form == Form::Cat6IboLoadStore)
                {
                    instr.hasOffset = Bit(raw, 23);
                    instr.offset = static_cast<I32>((Bits(raw, 4, 5) << 5) | Bits(raw, 54, 58));
                    if (!instr.hasOffset && instr.offset != 0) instr.warning = true;
                }
            }

            break;
        case Form::Cat6Shfl:
            instr.dst = GprSrc(Bits(raw, 32, 39));
            instr.src[0] = GprSrc(Bits(raw, 1, 8));
            instr.src[1] = Cat6Src(Bits(raw, 24, 31), Bit(raw, 23));
            instr.shflMode = static_cast<U8>(Bits(raw, 45, 47));
            break;
        default:
            break;
    }
}

static void PutCat6Head(Writer& writer, const Instr& instr)
{
    PutIf(writer, instr.sy, "(sy)");
    PutIf(writer, instr.jp, "(jp)");
    Put(writer, instr.name);
}

static void PutTypeHalf(Writer& writer, const Instr& instr)
{
    PutIf(writer, Ir3Isa::TypeIsHalf(instr.type), "h");
}

static void PutA6xxModeBase(Writer& writer, const Instr& instr)
{
    PutEnum(writer, MODE_NAMES, 3u, instr.mode);

    if (!instr.bindless) return;

    Put(writer, ".base");
    PutUnsigned(writer, instr.base);
}

static void PutGlobalAddressA6(Writer& writer, const Instr& instr)
{
    const U32 typeShift = TypeShift(instr.type);
    const U32 fullShift = typeShift + instr.srcShift;

    Put(writer, "g[");
    PutCat6Src(writer, instr.src[0]);
    Put(writer, "+");

    if (typeShift == 0u)
    {
        PutRegGpr(writer, instr.src[1].num);
        PutUoffset(writer, static_cast<U32>(instr.offset));
    }
    else if (instr.offset == 0)
    {
        Put(writer, "(");
        PutRegGpr(writer, instr.src[1].num);
        Put(writer, "<<");
        PutUnsigned(writer, fullShift);
        Put(writer, ")");
    }
    else if (instr.srcShift == 0u)
    {
        Put(writer, "((");
        PutRegGpr(writer, instr.src[1].num);
        PutUoffset(writer, static_cast<U32>(instr.offset));
        Put(writer, ")<<");
        PutUnsigned(writer, typeShift);
        Put(writer, ")");
    }
    else
    {
        Put(writer, "(((");
        PutRegGpr(writer, instr.src[1].num);
        Put(writer, "<<");
        PutUnsigned(writer, instr.srcShift);
        Put(writer, ")");
        PutUoffset(writer, static_cast<U32>(instr.offset));
        Put(writer, ")<<");
        PutUnsigned(writer, typeShift);
        Put(writer, ")");
    }

    Put(writer, "]");
}

static void PutGlobalAddressA7(Writer& writer, const Instr& instr)
{
    Put(writer, "g[");
    PutCat6Src(writer, instr.src[0]);
    Put(writer, "+");
    PutRegGpr(writer, instr.src[1].num);
    Put(writer, "+");
    PutUnsigned(writer, static_cast<U32>(instr.offset));
    Put(writer, "]");
}

static void PutTypedHead(Writer& writer, const Instr& instr, const char* const* typeNames)
{
    PutCat6Head(writer, instr);
    Put(writer, instr.typed ? ".typed." : ".untyped.");
    PutUnsigned(writer, instr.dim);
    Put(writer, "d.");
    Put(writer, typeNames[instr.type]);
}

static void PrintCat6(Writer& writer, const Instr& instr)
{
    switch (instr.form)
    {
        case Form::Cat6Ldg:
        case Form::Cat6LdgA:
            PutCat6Head(writer, instr);
            Put(writer, ".");
            Put(writer, TYPE_NAMES[instr.type]);
            Put(writer, " ");
            PutTypeHalf(writer, instr);
            PutRegGpr(writer, instr.dst.num);
            Put(writer, ", ");

            if (instr.form == Form::Cat6Ldg)
            {
                Put(writer, "g[");
                PutCat6Src(writer, instr.src[0]);
                PutOffset(writer, instr.offset);
                Put(writer, "]");
            }
            else if (instr.gen < 7u)
            {
                PutGlobalAddressA6(writer, instr);
            }
            else
            {
                PutGlobalAddressA7(writer, instr);
            }

            Put(writer, ", ");
            PutUnsigned(writer, instr.size);
            break;
        case Form::Cat6LdgK:
            PutCat6Head(writer, instr);
            Put(writer, ".");
            Put(writer, TYPE_NAMES[instr.type]);
            Put(writer, " c[");
            PutConstDst(writer, instr.dst);
            Put(writer, "], g[");
            PutCat6Src(writer, instr.src[0]);
            PutOffset(writer, instr.offset);
            Put(writer, "], ");
            PutCat6Src(writer, instr.src[1]);
            break;
        case Form::Cat6Stg:
        case Form::Cat6StgA:
            PutCat6Head(writer, instr);
            Put(writer, ".");
            Put(writer, TYPE_NAMES[instr.type]);
            Put(writer, " ");

            if (instr.form == Form::Cat6Stg)
            {
                Put(writer, "g[");
                PutCat6Src(writer, instr.src[0]);
                PutOffset(writer, instr.offset);
                Put(writer, "]");
            }
            else if (instr.gen < 7u)
            {
                PutGlobalAddressA6(writer, instr);
            }
            else
            {
                PutGlobalAddressA7(writer, instr);
            }

            Put(writer, ", ");
            PutTypeHalf(writer, instr);
            PutRegGpr(writer, instr.src[2].num);
            Put(writer, ", ");
            PutUnsigned(writer, instr.size);
            break;
        case Form::Cat6Ld:
            PutCat6Head(writer, instr);
            Put(writer, ".");
            Put(writer, TYPE_NAMES[instr.type]);
            Put(writer, " ");
            if (instr.op == Op::Ldp) PutTypeHalf(writer, instr);
            PutRegGpr(writer, instr.dst.num);
            Put(writer, instr.op == Op::Ldp ? ", p[" : ", l[");
            PutRegGpr(writer, instr.src[0].num);
            PutOffset(writer, instr.offset);
            Put(writer, "], ");
            PutUnsigned(writer, instr.size);
            break;
        case Form::Cat6Ldlv:
            PutCat6Head(writer, instr);
            Put(writer, ".");
            Put(writer, TYPE_NAMES[instr.type]);
            Put(writer, " ");
            PutRegGpr(writer, instr.dst.num);
            Put(writer, ", l[");
            PutUnsigned(writer, static_cast<U32>(instr.offset));
            Put(writer, "], ");
            PutUnsigned(writer, instr.size);
            break;
        case Form::Cat6St:
            PutCat6Head(writer, instr);
            Put(writer, ".");
            Put(writer, TYPE_NAMES[instr.type]);
            Put(writer, instr.op == Op::Stp ? " p[" : " l[");
            PutRegGpr(writer, instr.dst.num);
            PutOffset(writer, instr.offset);
            Put(writer, "], ");
            PutRegGpr(writer, instr.src[0].num);
            Put(writer, ", ");
            PutUnsigned(writer, instr.size);
            break;
        case Form::Cat6Stc:
        case Form::Cat6Stsc:
            PutCat6Head(writer, instr);
            Put(writer, ".");
            Put(writer, TYPE_NAMES[instr.type]);
            Put(writer, " c[");
            PutConstDst(writer, instr.dst);
            Put(writer, "], ");

            if (instr.form == Form::Cat6Stc)
            {
                PutRegGpr(writer, instr.src[0].num);
            }
            else
            {
                PutCat6Src(writer, instr.src[0]);
            }

            Put(writer, ", ");
            PutUnsigned(writer, instr.size);
            break;
        case Form::Cat6Resinfo:
            PutCat6Head(writer, instr);
            Put(writer, ".");
            Put(writer, TYPE_NAMES[instr.type]);
            Put(writer, ".");
            PutUnsigned(writer, instr.dim);
            Put(writer, "d ");
            PutRegGpr(writer, instr.dst.num);
            Put(writer, ", g[");
            PutCat6Src(writer, instr.src[0]);
            Put(writer, "]");
            break;
        case Form::Cat6AtomicLocal:
        case Form::Cat6AtomicGlobal:
            PutTypedHead(writer, instr, instr.form == Form::Cat6AtomicLocal ? TYPE_NAMES : ATOMIC_TYPE_NAMES);
            Put(writer, ".");
            PutUnsigned(writer, instr.typeSize);

            if (instr.form == Form::Cat6AtomicLocal)
            {
                Put(writer, ".l ");
                PutRegGpr(writer, instr.dst.num);
                Put(writer, ", l[");
                PutCat6Src(writer, instr.src[0]);
                Put(writer, "], ");
            }
            else
            {
                Put(writer, ".g ");
                PutRegGpr(writer, instr.dst.num);
                Put(writer, ", ");
                PutCat6Src(writer, instr.src[0]);
                Put(writer, ", ");
            }

            PutCat6Src(writer, instr.src[1]);
            break;
        case Form::Cat6Ray:
            PutCat6Head(writer, instr);
            Put(writer, " ");
            PutRegGpr(writer, instr.dst.num);
            Put(writer, ", [");
            PutCat6Src(writer, instr.src[0]);
            Put(writer, "], ");
            PutRegGpr(writer, instr.src[1].num);
            Put(writer, ", ");
            PutRegGpr(writer, instr.src[2].num);
            Put(writer, ", ");
            PutRegGpr(writer, instr.src[3].num);
            break;
        case Form::Cat6LdcK:
            PutIf(writer, instr.sy, "(sy)");
            PutIf(writer, instr.jp, "(jp)");
            Put(writer, "ldc.");
            PutUnsigned(writer, instr.size);
            Put(writer, ".k.");
            PutA6xxModeBase(writer, instr);
            Put(writer, " c[a1.x], ");
            PutCat6Src(writer, instr.src[0]);
            Put(writer, ", ");
            PutCat6Src(writer, instr.src[1]);
            break;
        case Form::Cat6Ldc:
            PutCat6Head(writer, instr);
            PutIf(writer, instr.uFlag, ".u");
            Put(writer, ".offset");
            PutUnsigned(writer, static_cast<U32>(instr.offset));
            Put(writer, ".");
            PutUnsigned(writer, instr.typeSize);
            Put(writer, ".");
            PutA6xxModeBase(writer, instr);
            Put(writer, " ");
            PutRegGpr(writer, instr.dst.num);
            Put(writer, ", ");
            PutCat6Src(writer, instr.src[0]);
            Put(writer, ", ");
            PutCat6Src(writer, instr.src[1]);
            break;
        case Form::Cat6GetId:
            PutCat6Head(writer, instr);
            Put(writer, ".");
            Put(writer, TYPE_NAMES[instr.type]);
            Put(writer, " ");
            PutRegGpr(writer, instr.dst.num);
            break;
        case Form::Cat6Ibo1Src:
            PutTypedHead(writer, instr, TYPE_NAMES);
            Put(writer, ".");
            PutUnsigned(writer, instr.typeSize);
            Put(writer, ".");
            PutA6xxModeBase(writer, instr);
            Put(writer, " ");
            PutRegGpr(writer, instr.dst.num);
            Put(writer, ", ");
            PutCat6Src(writer, instr.src[0]);
            break;
        case Form::Cat6IboLoadStore:
        case Form::Cat6IboAtomic:
            PutTypedHead(writer, instr, instr.form == Form::Cat6IboAtomic ? ATOMIC_TYPE_NAMES : TYPE_NAMES);
            if (instr.form == Form::Cat6IboLoadStore) PutIf(writer, instr.rck, ".rck");
            Put(writer, ".");
            PutUnsigned(writer, instr.typeSize);
            Put(writer, ".");
            PutA6xxModeBase(writer, instr);
            Put(writer, " ");
            if (instr.form == Form::Cat6IboLoadStore) PutTypeHalf(writer, instr);
            PutRegGpr(writer, instr.src[0].num);
            Put(writer, ", ");
            PutRegGpr(writer, instr.src[1].num);
            if (instr.form == Form::Cat6IboLoadStore) PutUoffset(writer, static_cast<U32>(instr.offset));
            Put(writer, ", ");
            PutCat6Src(writer, instr.src[2]);
            break;
        case Form::Cat6Shfl:
        {
            static const char* const SHFL_NAMES[8] = { nullptr, "xor", "up", "down", nullptr, nullptr, "rup", "rdown" };

            PutCat6Head(writer, instr);
            Put(writer, ".");

            if (SHFL_NAMES[instr.shflMode] != nullptr)
            {
                Put(writer, SHFL_NAMES[instr.shflMode]);
            }
            else
            {
                PutUnsigned(writer, instr.shflMode);
            }

            Put(writer, ".");
            Put(writer, TYPE_NAMES[instr.type]);
            Put(writer, " ");
            PutTypeHalf(writer, instr);
            PutRegGpr(writer, instr.dst.num);
            Put(writer, ", ");
            PutTypeHalf(writer, instr);
            PutRegGpr(writer, instr.src[0].num);
            Put(writer, ", ");
            PutCat6Src(writer, instr.src[1]);
            break;
        }
        default:
            break;
    }
}

static void DecodeCat7(Instr& instr)
{
    const U64 raw = instr.raw;

    instr.ss = Bit(raw, 44);
    instr.jp = Bit(raw, 59);
    instr.sy = Bit(raw, 60);
    instr.barrierW = Bit(raw, 51);
    instr.barrierR = Bit(raw, 52);
    instr.barrierL = Bit(raw, 53);
    instr.barrierG = Bit(raw, 54);
    instr.dataType = static_cast<U8>(Bit(raw, 51));

    if (instr.form != Form::Cat7Alias) return;

    instr.aliasTableSize = static_cast<U8>(Bits(raw, 40, 43));
    instr.aliasScope = static_cast<U8>((Bit(raw, 49) ? 2u : 0u) | (Bit(raw, 47) ? 1u : 0u));
    instr.aliasType = static_cast<U8>(Bit(raw, 48));
    instr.aliasTypeSize = static_cast<U8>(Bit(raw, 50));
    instr.aliasSrcType = static_cast<U8>(Bits(raw, 51, 52));

    const bool halfSize = instr.aliasTypeSize == 0u;

    if (instr.aliasScope == 1u)
    {
        instr.dst = MakeSrc(SrcKind::Rt);
        instr.dst.num = static_cast<U16>(Bits(raw, 32, 36));
    }
    else
    {
        instr.dst = GprSrc(Bits(raw, 32, 39));
        instr.dst.half = halfSize;
    }

    if (instr.aliasSrcType == 0u)
    {
        instr.src[0] = GprSrc(Bits(raw, 0, 7));
        if (Bits(raw, 8, 31) != 0u) instr.warning = true;
    }
    else if (instr.aliasSrcType == 1u)
    {
        instr.src[0] = MakeSrc(SrcKind::Const);
        instr.src[0].num = static_cast<U16>(Bits(raw, 0, 10));
        if (Bits(raw, 11, 31) != 0u) instr.warning = true;
    }
    else
    {
        instr.src[0] = MakeSrc(SrcKind::Immed);
        instr.src[0].imm = Bits(raw, 0, 31);
    }

    instr.src[0].half = halfSize;
}

static void PrintCat7(Writer& writer, const Instr& instr)
{
    PutIf(writer, instr.sy, "(sy)");
    PutIf(writer, instr.ss, "(ss)");
    PutIf(writer, instr.jp, "(jp)");
    Put(writer, instr.name);

    switch (instr.form)
    {
        case Form::Cat7Barrier:
            PutIf(writer, instr.barrierG, ".g");
            PutIf(writer, instr.barrierL, ".l");
            PutIf(writer, instr.barrierR, ".r");
            PutIf(writer, instr.barrierW, ".w");
            break;
        case Form::Cat7Data:
            Put(writer, instr.dataType ? ".all" : ".shr");
            break;
        case Form::Cat7Sleep:
            Put(writer, instr.dataType ? ".l" : ".s");
            break;
        case Form::Cat7Alias:
        {
            const Src& src = instr.src[0];

            Put(writer, ".");
            Put(writer, ALIAS_SCOPE_NAMES[instr.aliasScope]);
            Put(writer, ".");
            Put(writer, instr.aliasType ? "b" : "f");
            Put(writer, instr.aliasTypeSize ? "32" : "16");
            Put(writer, ".");
            PutUnsigned(writer, instr.aliasTableSize);
            Put(writer, " ");

            if (instr.dst.kind == SrcKind::Rt)
            {
                PutPlainGpr(writer, "rt", instr.dst.num);
            }
            else
            {
                PutHalfReg(writer, instr.dst);
            }

            Put(writer, ", ");

            if (src.kind == SrcKind::Gpr)
            {
                PutHalfReg(writer, src);
            }
            else if (src.kind == SrcKind::Const)
            {
                PutIf(writer, src.half, "h");
                PutConst(writer, src.num);
            }
            else if (instr.aliasType == 0u && instr.aliasTypeSize == 0u)
            {
                Put(writer, "h(");
                PutFloatField(writer, src.imm & 0xffffu, true);
                Put(writer, ")");
            }
            else if (instr.aliasType == 0u)
            {
                Put(writer, "(");
                PutFloatField(writer, src.imm, false);
                Put(writer, ")");
            }
            else if (instr.aliasTypeSize == 0u)
            {
                Put(writer, "h(0x");
                PutHex(writer, src.imm & 0xffffu);
                Put(writer, ")");
            }
            else
            {
                Put(writer, "(0x");
                PutHex(writer, src.imm);
                Put(writer, ")");
            }

            break;
        }
        default:
            break;
    }
}

const char* Ir3Isa::OpName(Op op)
{
    for (U32 index = 0; index < LEAF_COUNT; ++index)
    {
        if (LEAVES[index].op == op) return LEAVES[index].name;
    }

    return "invalid";
}

bool Ir3Isa::Decode(U64 raw, U32 gen, Instr& out)
{
    std::memset(&out, 0, sizeof(out));
    out.raw = raw;
    out.gen = static_cast<U8>(gen);
    out.cat = static_cast<U8>(raw >> 61);
    out.op = Op::Invalid;
    out.name = "invalid";

    const U32 genId = gen * 100u;
    const Leaf* found = nullptr;

    for (U32 index = 0; index < LEAF_COUNT; ++index)
    {
        const Leaf& leaf = LEAVES[index];

        if (genId < leaf.genMin || genId > leaf.genMax) continue;
        if ((raw & leaf.mask) != leaf.match) continue;

        if (found != nullptr) return false;

        found = &leaf;
    }

    if (found == nullptr) return false;

    out.op = found->op;
    out.form = found->form;
    out.name = found->name;
    out.valid = true;

    switch (out.cat)
    {
        case 0:
            DecodeCat0(out);
            break;
        case 1:
            DecodeCat1(out);
            break;
        case 2:
            DecodeCat2(out);
            break;
        case 3:
            DecodeCat3(out, found->aux);
            break;
        case 4:
            DecodeCat4(out);
            break;
        case 5:
            DecodeCat5(out, found->aux);
            break;
        case 6:
            DecodeCat6(out);
            break;
        default:
            DecodeCat7(out);
            break;
    }

    return true;
}

Types::U32 Ir3Isa::Disassemble(const Instr& instr, char* out, U32 capacity)
{
    Writer writer = { out, capacity, 0u };

    if (capacity != 0u) out[0] = '\0';

    if (!instr.valid)
    {
        char buffer[48];
        std::snprintf(buffer, sizeof(buffer), "raw 0x%X%X", static_cast<U32>(instr.raw), static_cast<U32>(instr.raw >> 32));
        Put(writer, buffer);

        return writer.length;
    }

    switch (instr.cat)
    {
        case 0:
            PrintCat0(writer, instr);
            break;
        case 1:
            PrintCat1(writer, instr);
            break;
        case 2:
            PrintCat2(writer, instr);
            break;
        case 3:
            PrintCat3(writer, instr);
            break;
        case 4:
            PrintCat4(writer, instr);
            break;
        case 5:
            PrintCat5(writer, instr);
            break;
        case 6:
            PrintCat6(writer, instr);
            break;
        default:
            PrintCat7(writer, instr);
            break;
    }

    return writer.length;
}

Types::U32 Ir3Isa::DisassembleWord(U64 raw, U32 gen, char* out, U32 capacity)
{
    Instr instr;
    Decode(raw, gen, instr);

    return Disassemble(instr, out, capacity);
}
