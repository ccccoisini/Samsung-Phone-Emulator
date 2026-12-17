#include "A64Emitter.hpp"

static constexpr Types::U32 IMM26_MASK = 0x03FFFFFFu;
static constexpr Types::U32 IMM19_MASK = 0x0007FFFFu;
static constexpr Types::U32 IMM14_MASK = 0x00003FFFu;
static constexpr Types::I32 IMM26_LIMIT = 1 << 25;
static constexpr Types::I32 IMM19_LIMIT = 1 << 18;
static constexpr Types::I32 IMM14_LIMIT = 1 << 13;

static Types::U32 Sf(bool wide)
{
    return wide ? 0x80000000u : 0u;
}

static Types::U32 Bits(bool wide)
{
    return wide ? 64u : 32u;
}

void A64Emitter::Init(A64Emitter::Buffer& buffer, Types::U32* words, Types::U32 capacity)
{
    buffer.words = words;
    buffer.capacity = capacity;
    buffer.length = 0;
    buffer.failed = false;
}

void A64Emitter::Emit(A64Emitter::Buffer& buffer, Types::U32 word)
{
    if (buffer.length >= buffer.capacity)
    {
        buffer.failed = true;
        return;
    }

    buffer.words[buffer.length++] = word;
}

bool A64Emitter::Ok(const A64Emitter::Buffer& buffer)
{
    return !buffer.failed;
}

void A64Emitter::InitLabel(A64Emitter::Label& label)
{
    label.position = 0;
    label.bound = false;
    label.fixupCount = 0;
}

static bool Patch(A64Emitter::Buffer& buffer, Types::U32 at, A64Emitter::FixupKind kind, Types::I32 delta)
{
    Types::U32& word = buffer.words[at];

    switch (kind)
    {
        case A64Emitter::FixupKind::Imm26:
            if (delta < -IMM26_LIMIT || delta >= IMM26_LIMIT) return false;
            word = (word & ~IMM26_MASK) | (static_cast<Types::U32>(delta) & IMM26_MASK);
            return true;

        case A64Emitter::FixupKind::Imm19:
            if (delta < -IMM19_LIMIT || delta >= IMM19_LIMIT) return false;
            word = (word & ~(IMM19_MASK << 5)) | ((static_cast<Types::U32>(delta) & IMM19_MASK) << 5);
            return true;

        case A64Emitter::FixupKind::Imm14:
            if (delta < -IMM14_LIMIT || delta >= IMM14_LIMIT) return false;
            word = (word & ~(IMM14_MASK << 5)) | ((static_cast<Types::U32>(delta) & IMM14_MASK) << 5);
            return true;

        case A64Emitter::FixupKind::Adr:
        {
            const Types::I32 bytes = delta * 4;

            if (bytes < -(1 << 20) || bytes >= (1 << 20)) return false;

            const Types::U32 value = static_cast<Types::U32>(bytes);

            word = (word & 0x9F00001Fu) | ((value & 3u) << 29) | (((value >> 2) & IMM19_MASK) << 5);
            return true;
        }
    }

    return false;
}

void A64Emitter::Bind(A64Emitter::Buffer& buffer, A64Emitter::Label& label)
{
    label.position = buffer.length;
    label.bound = true;

    for (Types::U32 index = 0; index < label.fixupCount; ++index)
    {
        const Types::U32 at = label.fixups[index];
        const Types::I32 delta = static_cast<Types::I32>(label.position) - static_cast<Types::I32>(at);

        if (!Patch(buffer, at, label.kinds[index], delta)) buffer.failed = true;
    }

    label.fixupCount = 0;
}

static void EmitBranch(A64Emitter::Buffer& buffer, Types::U32 word, A64Emitter::FixupKind kind, A64Emitter::Label& label)
{
    const Types::U32 at = buffer.length;

    A64Emitter::Emit(buffer, word);

    if (buffer.failed) return;

    if (label.bound)
    {
        const Types::I32 delta = static_cast<Types::I32>(label.position) - static_cast<Types::I32>(at);

        if (!Patch(buffer, at, kind, delta)) buffer.failed = true;

        return;
    }

    if (label.fixupCount == A64Emitter::MAX_FIXUPS)
    {
        buffer.failed = true;
        return;
    }

    label.fixups[label.fixupCount] = at;
    label.kinds[label.fixupCount] = kind;
    ++label.fixupCount;
}

A64Emitter::Cond A64Emitter::Invert(A64Emitter::Cond condition)
{
    return static_cast<A64Emitter::Cond>(static_cast<Types::U32>(condition) ^ 1u);
}

static void AddSubImm(A64Emitter::Buffer& buffer, Types::U32 base, bool wide, bool flags, Types::U32 rd, Types::U32 rn,
                      Types::U32 imm12, bool shifted)
{
    if (imm12 > 0xFFFu)
    {
        buffer.failed = true;
        return;
    }

    A64Emitter::Emit(buffer, base | Sf(wide) | (flags ? 0x20000000u : 0u) | (shifted ? 0x00400000u : 0u) | (imm12 << 10) |
                             (rn << 5) | rd);
}

void A64Emitter::AddImm(A64Emitter::Buffer& buffer, bool wide, bool flags, Types::U32 rd, Types::U32 rn, Types::U32 imm12,
                        bool shifted)
{
    AddSubImm(buffer, 0x11000000u, wide, flags, rd, rn, imm12, shifted);
}

void A64Emitter::SubImm(A64Emitter::Buffer& buffer, bool wide, bool flags, Types::U32 rd, Types::U32 rn, Types::U32 imm12,
                        bool shifted)
{
    AddSubImm(buffer, 0x51000000u, wide, flags, rd, rn, imm12, shifted);
}

static void ShiftedReg(A64Emitter::Buffer& buffer, Types::U32 base, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm,
                       A64Emitter::Shift shift, Types::U32 amount)
{
    if (amount >= Bits(wide))
    {
        buffer.failed = true;
        return;
    }

    A64Emitter::Emit(buffer, base | Sf(wide) | (static_cast<Types::U32>(shift) << 22) | (rm << 16) | (amount << 10) | (rn << 5) | rd);
}

void A64Emitter::AddReg(A64Emitter::Buffer& buffer, bool wide, bool flags, Types::U32 rd, Types::U32 rn, Types::U32 rm,
                        A64Emitter::Shift shift, Types::U32 amount)
{
    if (shift == A64Emitter::Shift::Ror)
    {
        buffer.failed = true;
        return;
    }

    ShiftedReg(buffer, 0x0B000000u | (flags ? 0x20000000u : 0u), wide, rd, rn, rm, shift, amount);
}

void A64Emitter::SubReg(A64Emitter::Buffer& buffer, bool wide, bool flags, Types::U32 rd, Types::U32 rn, Types::U32 rm,
                        A64Emitter::Shift shift, Types::U32 amount)
{
    if (shift == A64Emitter::Shift::Ror)
    {
        buffer.failed = true;
        return;
    }

    ShiftedReg(buffer, 0x4B000000u | (flags ? 0x20000000u : 0u), wide, rd, rn, rm, shift, amount);
}

void A64Emitter::AddExt(A64Emitter::Buffer& buffer, bool wide, bool flags, Types::U32 rd, Types::U32 rn, Types::U32 rm,
                        A64Emitter::Extend extend, Types::U32 amount)
{
    if (amount > 4)
    {
        buffer.failed = true;
        return;
    }

    A64Emitter::Emit(buffer, 0x0B200000u | Sf(wide) | (flags ? 0x20000000u : 0u) | (rm << 16) |
                             (static_cast<Types::U32>(extend) << 13) | (amount << 10) | (rn << 5) | rd);
}

void A64Emitter::Adc(A64Emitter::Buffer& buffer, bool wide, bool flags, Types::U32 rd, Types::U32 rn, Types::U32 rm)
{
    A64Emitter::Emit(buffer, 0x1A000000u | Sf(wide) | (flags ? 0x20000000u : 0u) | (rm << 16) | (rn << 5) | rd);
}

void A64Emitter::Sbc(A64Emitter::Buffer& buffer, bool wide, bool flags, Types::U32 rd, Types::U32 rn, Types::U32 rm)
{
    A64Emitter::Emit(buffer, 0x5A000000u | Sf(wide) | (flags ? 0x20000000u : 0u) | (rm << 16) | (rn << 5) | rd);
}

void A64Emitter::AndReg(A64Emitter::Buffer& buffer, bool wide, bool flags, Types::U32 rd, Types::U32 rn, Types::U32 rm,
                        A64Emitter::Shift shift, Types::U32 amount)
{
    ShiftedReg(buffer, flags ? 0x6A000000u : 0x0A000000u, wide, rd, rn, rm, shift, amount);
}

void A64Emitter::BicReg(A64Emitter::Buffer& buffer, bool wide, bool flags, Types::U32 rd, Types::U32 rn, Types::U32 rm,
                        A64Emitter::Shift shift, Types::U32 amount)
{
    ShiftedReg(buffer, flags ? 0x6A200000u : 0x0A200000u, wide, rd, rn, rm, shift, amount);
}

void A64Emitter::OrrReg(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm, A64Emitter::Shift shift,
                        Types::U32 amount)
{
    ShiftedReg(buffer, 0x2A000000u, wide, rd, rn, rm, shift, amount);
}

void A64Emitter::OrnReg(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm, A64Emitter::Shift shift,
                        Types::U32 amount)
{
    ShiftedReg(buffer, 0x2A200000u, wide, rd, rn, rm, shift, amount);
}

void A64Emitter::EorReg(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm, A64Emitter::Shift shift,
                        Types::U32 amount)
{
    ShiftedReg(buffer, 0x4A000000u, wide, rd, rn, rm, shift, amount);
}

void A64Emitter::EonReg(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm, A64Emitter::Shift shift,
                        Types::U32 amount)
{
    ShiftedReg(buffer, 0x4A200000u, wide, rd, rn, rm, shift, amount);
}

void A64Emitter::MovReg(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rm)
{
    A64Emitter::OrrReg(buffer, wide, rd, A64Emitter::ZR, rm, A64Emitter::Shift::Lsl, 0);
}

static void MoveWide(A64Emitter::Buffer& buffer, Types::U32 base, bool wide, Types::U32 rd, Types::U32 imm16, Types::U32 halfword)
{
    if (imm16 > 0xFFFFu || halfword >= (wide ? 4u : 2u))
    {
        buffer.failed = true;
        return;
    }

    A64Emitter::Emit(buffer, base | Sf(wide) | (halfword << 21) | (imm16 << 5) | rd);
}

void A64Emitter::Movz(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 imm16, Types::U32 halfword)
{
    MoveWide(buffer, 0x52800000u, wide, rd, imm16, halfword);
}

void A64Emitter::Movn(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 imm16, Types::U32 halfword)
{
    MoveWide(buffer, 0x12800000u, wide, rd, imm16, halfword);
}

void A64Emitter::Movk(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 imm16, Types::U32 halfword)
{
    MoveWide(buffer, 0x72800000u, wide, rd, imm16, halfword);
}

void A64Emitter::MovImm32(A64Emitter::Buffer& buffer, Types::U32 rd, Types::U32 value)
{
    if ((value & 0xFFFF0000u) == 0xFFFF0000u)
    {
        A64Emitter::Movn(buffer, false, rd, (~value) & 0xFFFFu, 0);
        return;
    }

    A64Emitter::Movz(buffer, false, rd, value & 0xFFFFu, 0);

    if ((value >> 16) != 0) A64Emitter::Movk(buffer, false, rd, value >> 16, 1);
}

void A64Emitter::MovImm64(A64Emitter::Buffer& buffer, Types::U32 rd, Types::U64 value)
{
    bool started = false;

    for (Types::U32 halfword = 0; halfword < 4; ++halfword)
    {
        const Types::U32 part = static_cast<Types::U32>(value >> (halfword * 16)) & 0xFFFFu;

        if (part == 0) continue;

        if (started) A64Emitter::Movk(buffer, true, rd, part, halfword);
        else A64Emitter::Movz(buffer, true, rd, part, halfword);

        started = true;
    }

    if (!started) A64Emitter::Movz(buffer, true, rd, 0, 0);
}

void A64Emitter::ShiftVariable(A64Emitter::Buffer& buffer, bool wide, A64Emitter::Shift shift, Types::U32 rd, Types::U32 rn,
                               Types::U32 rm)
{
    A64Emitter::Emit(buffer, 0x1AC02000u | Sf(wide) | (static_cast<Types::U32>(shift) << 10) | (rm << 16) | (rn << 5) | rd);
}

void A64Emitter::Udiv(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm)
{
    A64Emitter::Emit(buffer, 0x1AC00800u | Sf(wide) | (rm << 16) | (rn << 5) | rd);
}

void A64Emitter::Sdiv(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm)
{
    A64Emitter::Emit(buffer, 0x1AC00C00u | Sf(wide) | (rm << 16) | (rn << 5) | rd);
}

static void Bitfield(A64Emitter::Buffer& buffer, Types::U32 base, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 immr,
                     Types::U32 imms)
{
    if (immr >= Bits(wide) || imms >= Bits(wide))
    {
        buffer.failed = true;
        return;
    }

    A64Emitter::Emit(buffer, base | Sf(wide) | (wide ? 0x00400000u : 0u) | (immr << 16) | (imms << 10) | (rn << 5) | rd);
}

void A64Emitter::Sbfm(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 immr, Types::U32 imms)
{
    Bitfield(buffer, 0x13000000u, wide, rd, rn, immr, imms);
}

void A64Emitter::Bfm(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 immr, Types::U32 imms)
{
    Bitfield(buffer, 0x33000000u, wide, rd, rn, immr, imms);
}

void A64Emitter::Ubfm(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 immr, Types::U32 imms)
{
    Bitfield(buffer, 0x53000000u, wide, rd, rn, immr, imms);
}

void A64Emitter::Extr(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm, Types::U32 lsb)
{
    if (lsb >= Bits(wide))
    {
        buffer.failed = true;
        return;
    }

    A64Emitter::Emit(buffer, 0x13800000u | Sf(wide) | (wide ? 0x00400000u : 0u) | (rm << 16) | (lsb << 10) | (rn << 5) | rd);
}

void A64Emitter::LslImm(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 amount)
{
    const Types::U32 bits = Bits(wide);

    A64Emitter::Ubfm(buffer, wide, rd, rn, (bits - amount) % bits, bits - 1 - amount);
}

void A64Emitter::LsrImm(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 amount)
{
    A64Emitter::Ubfm(buffer, wide, rd, rn, amount, Bits(wide) - 1);
}

void A64Emitter::AsrImm(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 amount)
{
    A64Emitter::Sbfm(buffer, wide, rd, rn, amount, Bits(wide) - 1);
}

void A64Emitter::RorImm(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 amount)
{
    A64Emitter::Extr(buffer, wide, rd, rn, rn, amount);
}

void A64Emitter::Ubfx(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 lsb, Types::U32 width)
{
    A64Emitter::Ubfm(buffer, wide, rd, rn, lsb, lsb + width - 1);
}

void A64Emitter::Sbfx(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 lsb, Types::U32 width)
{
    A64Emitter::Sbfm(buffer, wide, rd, rn, lsb, lsb + width - 1);
}

void A64Emitter::Bfi(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 lsb, Types::U32 width)
{
    const Types::U32 bits = Bits(wide);

    A64Emitter::Bfm(buffer, wide, rd, rn, (bits - lsb) % bits, width - 1);
}

static void Conditional(A64Emitter::Buffer& buffer, Types::U32 base, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm,
                        A64Emitter::Cond condition)
{
    A64Emitter::Emit(buffer, base | Sf(wide) | (rm << 16) | (static_cast<Types::U32>(condition) << 12) | (rn << 5) | rd);
}

void A64Emitter::Csel(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm, A64Emitter::Cond condition)
{
    Conditional(buffer, 0x1A800000u, wide, rd, rn, rm, condition);
}

void A64Emitter::Csinc(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm, A64Emitter::Cond condition)
{
    Conditional(buffer, 0x1A800400u, wide, rd, rn, rm, condition);
}

void A64Emitter::Csinv(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm, A64Emitter::Cond condition)
{
    Conditional(buffer, 0x5A800000u, wide, rd, rn, rm, condition);
}

void A64Emitter::Csneg(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm, A64Emitter::Cond condition)
{
    Conditional(buffer, 0x5A800400u, wide, rd, rn, rm, condition);
}

void A64Emitter::Cset(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, A64Emitter::Cond condition)
{
    A64Emitter::Csinc(buffer, wide, rd, A64Emitter::ZR, A64Emitter::ZR, A64Emitter::Invert(condition));
}

void A64Emitter::Madd(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm, Types::U32 ra)
{
    A64Emitter::Emit(buffer, 0x1B000000u | Sf(wide) | (rm << 16) | (ra << 10) | (rn << 5) | rd);
}

void A64Emitter::Msub(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn, Types::U32 rm, Types::U32 ra)
{
    A64Emitter::Emit(buffer, 0x1B008000u | Sf(wide) | (rm << 16) | (ra << 10) | (rn << 5) | rd);
}

void A64Emitter::Smaddl(A64Emitter::Buffer& buffer, Types::U32 rd, Types::U32 rn, Types::U32 rm, Types::U32 ra)
{
    A64Emitter::Emit(buffer, 0x9B200000u | (rm << 16) | (ra << 10) | (rn << 5) | rd);
}

void A64Emitter::Umaddl(A64Emitter::Buffer& buffer, Types::U32 rd, Types::U32 rn, Types::U32 rm, Types::U32 ra)
{
    A64Emitter::Emit(buffer, 0x9BA00000u | (rm << 16) | (ra << 10) | (rn << 5) | rd);
}

void A64Emitter::Clz(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn)
{
    A64Emitter::Emit(buffer, 0x5AC01000u | Sf(wide) | (rn << 5) | rd);
}

void A64Emitter::Rbit(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn)
{
    A64Emitter::Emit(buffer, 0x5AC00000u | Sf(wide) | (rn << 5) | rd);
}

void A64Emitter::Rev(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn)
{
    A64Emitter::Emit(buffer, (wide ? 0xDAC00C00u : 0x5AC00800u) | (rn << 5) | rd);
}

void A64Emitter::Rev16(A64Emitter::Buffer& buffer, bool wide, Types::U32 rd, Types::U32 rn)
{
    A64Emitter::Emit(buffer, 0x5AC00400u | Sf(wide) | (rn << 5) | rd);
}

static void LoadStoreImm(A64Emitter::Buffer& buffer, A64Emitter::Size size, Types::U32 opc, Types::U32 rt, Types::U32 rn,
                         Types::U32 offset)
{
    const Types::U32 scale = static_cast<Types::U32>(size);

    if ((offset & ((1u << scale) - 1)) != 0 || (offset >> scale) > 0xFFFu)
    {
        buffer.failed = true;
        return;
    }

    A64Emitter::Emit(buffer, 0x39000000u | (scale << 30) | (opc << 22) | ((offset >> scale) << 10) | (rn << 5) | rt);
}

void A64Emitter::LoadImm(A64Emitter::Buffer& buffer, A64Emitter::Size size, Types::U32 rt, Types::U32 rn, Types::U32 offset)
{
    LoadStoreImm(buffer, size, 1, rt, rn, offset);
}

void A64Emitter::StoreImm(A64Emitter::Buffer& buffer, A64Emitter::Size size, Types::U32 rt, Types::U32 rn, Types::U32 offset)
{
    LoadStoreImm(buffer, size, 0, rt, rn, offset);
}

void A64Emitter::LoadSignedImm(A64Emitter::Buffer& buffer, A64Emitter::Size size, bool wide, Types::U32 rt, Types::U32 rn,
                               Types::U32 offset)
{
    if (size == A64Emitter::Size::Double || (size == A64Emitter::Size::Word && !wide))
    {
        buffer.failed = true;
        return;
    }

    LoadStoreImm(buffer, size, wide ? 2 : 3, rt, rn, offset);
}

static void LoadStoreReg(A64Emitter::Buffer& buffer, A64Emitter::Size size, Types::U32 opc, Types::U32 rt, Types::U32 rn,
                         Types::U32 rm, A64Emitter::Extend extend, bool scaled)
{
    const Types::U32 option = static_cast<Types::U32>(extend);

    if (option != 2 && option != 3 && option != 6 && option != 7)
    {
        buffer.failed = true;
        return;
    }

    A64Emitter::Emit(buffer, 0x38200800u | (static_cast<Types::U32>(size) << 30) | (opc << 22) | (rm << 16) | (option << 13) |
                             (scaled ? 0x1000u : 0u) | (rn << 5) | rt);
}

void A64Emitter::LoadReg(A64Emitter::Buffer& buffer, A64Emitter::Size size, Types::U32 rt, Types::U32 rn, Types::U32 rm,
                         A64Emitter::Extend extend, bool scaled)
{
    LoadStoreReg(buffer, size, 1, rt, rn, rm, extend, scaled);
}

void A64Emitter::StoreReg(A64Emitter::Buffer& buffer, A64Emitter::Size size, Types::U32 rt, Types::U32 rn, Types::U32 rm,
                          A64Emitter::Extend extend, bool scaled)
{
    LoadStoreReg(buffer, size, 0, rt, rn, rm, extend, scaled);
}

void A64Emitter::LoadSignedReg(A64Emitter::Buffer& buffer, A64Emitter::Size size, bool wide, Types::U32 rt, Types::U32 rn,
                               Types::U32 rm, A64Emitter::Extend extend, bool scaled)
{
    if (size == A64Emitter::Size::Double || (size == A64Emitter::Size::Word && !wide))
    {
        buffer.failed = true;
        return;
    }

    LoadStoreReg(buffer, size, wide ? 2 : 3, rt, rn, rm, extend, scaled);
}

static void Pair(A64Emitter::Buffer& buffer, bool load, bool wide, A64Emitter::PairMode mode, Types::U32 rt, Types::U32 rt2,
                 Types::U32 rn, Types::I32 offset)
{
    const Types::I32 scale = wide ? 8 : 4;

    if (offset % scale != 0 || offset / scale < -64 || offset / scale > 63)
    {
        buffer.failed = true;
        return;
    }

    const Types::U32 imm7 = static_cast<Types::U32>(offset / scale) & 0x7Fu;

    A64Emitter::Emit(buffer, 0x28000000u | (wide ? 0x80000000u : 0u) | (static_cast<Types::U32>(mode) << 23) |
                             (load ? 0x00400000u : 0u) | (imm7 << 15) | (rt2 << 10) | (rn << 5) | rt);
}

void A64Emitter::LoadPair(A64Emitter::Buffer& buffer, bool wide, A64Emitter::PairMode mode, Types::U32 rt, Types::U32 rt2,
                          Types::U32 rn, Types::I32 offset)
{
    Pair(buffer, true, wide, mode, rt, rt2, rn, offset);
}

void A64Emitter::StorePair(A64Emitter::Buffer& buffer, bool wide, A64Emitter::PairMode mode, Types::U32 rt, Types::U32 rt2,
                           Types::U32 rn, Types::I32 offset)
{
    Pair(buffer, false, wide, mode, rt, rt2, rn, offset);
}

void A64Emitter::B(A64Emitter::Buffer& buffer, A64Emitter::Label& label)
{
    EmitBranch(buffer, 0x14000000u, A64Emitter::FixupKind::Imm26, label);
}

void A64Emitter::Bl(A64Emitter::Buffer& buffer, A64Emitter::Label& label)
{
    EmitBranch(buffer, 0x94000000u, A64Emitter::FixupKind::Imm26, label);
}

void A64Emitter::BCond(A64Emitter::Buffer& buffer, A64Emitter::Cond condition, A64Emitter::Label& label)
{
    EmitBranch(buffer, 0x54000000u | static_cast<Types::U32>(condition), A64Emitter::FixupKind::Imm19, label);
}

void A64Emitter::Cbz(A64Emitter::Buffer& buffer, bool wide, Types::U32 rt, A64Emitter::Label& label)
{
    EmitBranch(buffer, 0x34000000u | Sf(wide) | rt, A64Emitter::FixupKind::Imm19, label);
}

void A64Emitter::Cbnz(A64Emitter::Buffer& buffer, bool wide, Types::U32 rt, A64Emitter::Label& label)
{
    EmitBranch(buffer, 0x35000000u | Sf(wide) | rt, A64Emitter::FixupKind::Imm19, label);
}

static Types::U32 TestBitFields(Types::U32 rt, Types::U32 bit)
{
    return ((bit >> 5) << 31) | ((bit & 31u) << 19) | rt;
}

void A64Emitter::Tbz(A64Emitter::Buffer& buffer, Types::U32 rt, Types::U32 bit, A64Emitter::Label& label)
{
    EmitBranch(buffer, 0x36000000u | TestBitFields(rt, bit), A64Emitter::FixupKind::Imm14, label);
}

void A64Emitter::Tbnz(A64Emitter::Buffer& buffer, Types::U32 rt, Types::U32 bit, A64Emitter::Label& label)
{
    EmitBranch(buffer, 0x37000000u | TestBitFields(rt, bit), A64Emitter::FixupKind::Imm14, label);
}

void A64Emitter::Adr(A64Emitter::Buffer& buffer, Types::U32 rd, A64Emitter::Label& label)
{
    EmitBranch(buffer, 0x10000000u | rd, A64Emitter::FixupKind::Adr, label);
}

void A64Emitter::Br(A64Emitter::Buffer& buffer, Types::U32 rn)
{
    A64Emitter::Emit(buffer, 0xD61F0000u | (rn << 5));
}

void A64Emitter::Blr(A64Emitter::Buffer& buffer, Types::U32 rn)
{
    A64Emitter::Emit(buffer, 0xD63F0000u | (rn << 5));
}

void A64Emitter::Ret(A64Emitter::Buffer& buffer, Types::U32 rn)
{
    A64Emitter::Emit(buffer, 0xD65F0000u | (rn << 5));
}

void A64Emitter::MrsNzcv(A64Emitter::Buffer& buffer, Types::U32 rt)
{
    A64Emitter::Emit(buffer, 0xD53B4200u | rt);
}

void A64Emitter::MsrNzcv(A64Emitter::Buffer& buffer, Types::U32 rt)
{
    A64Emitter::Emit(buffer, 0xD51B4200u | rt);
}

void A64Emitter::DmbInnerShareable(A64Emitter::Buffer& buffer)
{
    A64Emitter::Emit(buffer, 0xD5033BBFu);
}

void A64Emitter::DsbInnerShareable(A64Emitter::Buffer& buffer)
{
    A64Emitter::Emit(buffer, 0xD5033B9Fu);
}

void A64Emitter::Isb(A64Emitter::Buffer& buffer)
{
    A64Emitter::Emit(buffer, 0xD5033FDFu);
}

void A64Emitter::Nop(A64Emitter::Buffer& buffer)
{
    A64Emitter::Emit(buffer, 0xD503201Fu);
}

void A64Emitter::Brk(A64Emitter::Buffer& buffer, Types::U32 imm16)
{
    A64Emitter::Emit(buffer, 0xD4200000u | ((imm16 & 0xFFFFu) << 5));
}

void A64Emitter::LoadAcquireExclusive(A64Emitter::Buffer& buffer, A64Emitter::Size size, Types::U32 rt, Types::U32 rn)
{
    A64Emitter::Emit(buffer, 0x085FFC00u | (static_cast<Types::U32>(size) << 30) | (rn << 5) | rt);
}

void A64Emitter::StoreReleaseExclusive(A64Emitter::Buffer& buffer, A64Emitter::Size size, Types::U32 rs, Types::U32 rt, Types::U32 rn)
{
    A64Emitter::Emit(buffer, 0x0800FC00u | (static_cast<Types::U32>(size) << 30) | (rs << 16) | (rn << 5) | rt);
}

void A64Emitter::CompareSwapAcquireRelease(A64Emitter::Buffer& buffer, A64Emitter::Size size, Types::U32 rs, Types::U32 rt,
                                           Types::U32 rn)
{
    A64Emitter::Emit(buffer, 0x08E0FC00u | (static_cast<Types::U32>(size) << 30) | (rs << 16) | (rn << 5) | rt);
}
