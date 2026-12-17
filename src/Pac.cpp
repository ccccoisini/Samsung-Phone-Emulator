#include "Pac.hpp"

static constexpr bool TBI_FOR_DATA = true;
static constexpr bool TBI_FOR_INSTRUCTION = true;

static constexpr Types::U32 PAC_BOTTOM_BIT = Types::VA_BITS;
static constexpr Types::U32 PAC_SELECT_BIT = 55;
static constexpr Types::U32 PAC_TOP_BIT_TBI = 54;
static constexpr Types::U32 PAC_TOP_BIT_PLAIN = 63;
static constexpr Types::U32 PAC_ERROR_BIT = 53;

static constexpr Types::U64 ONE = 1;
static constexpr Types::U64 ERROR_FIELD_MASK = Types::U64(3) << PAC_ERROR_BIT;
static constexpr Types::U64 ERROR_CODE_KEY_A = 1;
static constexpr Types::U64 ERROR_CODE_KEY_B = 2;

static constexpr Types::U64 DOMAIN_IA = 0x9E3779B97F4A7C15ull;
static constexpr Types::U64 DOMAIN_IB = 0xBF58476D1CE4E5B9ull;
static constexpr Types::U64 DOMAIN_DA = 0x94D049BB133111EBull;
static constexpr Types::U64 DOMAIN_DB = 0xD6E8FEB86659FD93ull;
static constexpr Types::U64 DOMAIN_GA = 0xC2B2AE3D27D4EB4Full;

static Types::U64 DomainOf(Pac::Key key)
{
    if (key == Pac::Key::Ia) return DOMAIN_IA;
    if (key == Pac::Key::Ib) return DOMAIN_IB;
    if (key == Pac::Key::Da) return DOMAIN_DA;
    if (key == Pac::Key::Db) return DOMAIN_DB;

    return DOMAIN_GA;
}

static bool IsDataKey(Pac::Key key)
{
    return key == Pac::Key::Da || key == Pac::Key::Db;
}

static bool IsKeyB(Pac::Key key)
{
    return key == Pac::Key::Ib || key == Pac::Key::Db;
}

static Types::U32 TopBitFor(bool isData)
{
    if (isData) return TBI_FOR_DATA ? PAC_TOP_BIT_TBI : PAC_TOP_BIT_PLAIN;

    return TBI_FOR_INSTRUCTION ? PAC_TOP_BIT_TBI : PAC_TOP_BIT_PLAIN;
}

static Types::U64 FieldMaskFor(bool isData)
{
    const Types::U32 topBit = TopBitFor(isData);
    if (topBit < PAC_BOTTOM_BIT) return 0;

    const Types::U32 width = (topBit - PAC_BOTTOM_BIT) + 1;
    Types::U64 mask = (width >= 64) ? ~Types::U64(0) : (((ONE << width) - 1) << PAC_BOTTOM_BIT);
    mask &= ~(ONE << PAC_SELECT_BIT);

    return mask;
}

static void LoadKey(const CpuState::Core& core, Pac::Key key, Types::U64& lo, Types::U64& hi)
{
    if (key == Pac::Key::Ia)
    {
        lo = core.pac.apiaLo;
        hi = core.pac.apiaHi;
        return;
    }

    if (key == Pac::Key::Ib)
    {
        lo = core.pac.apibLo;
        hi = core.pac.apibHi;
        return;
    }

    if (key == Pac::Key::Da)
    {
        lo = core.pac.apdaLo;
        hi = core.pac.apdaHi;
        return;
    }

    if (key == Pac::Key::Db)
    {
        lo = core.pac.apdbLo;
        hi = core.pac.apdbHi;
        return;
    }

    lo = core.pac.apgaLo;
    hi = core.pac.apgaHi;
}

static const Types::U8 AES_SBOX[256] = {
    0x63, 0x7C, 0x77, 0x7B, 0xF2, 0x6B, 0x6F, 0xC5, 0x30, 0x01, 0x67, 0x2B, 0xFE, 0xD7, 0xAB, 0x76,
    0xCA, 0x82, 0xC9, 0x7D, 0xFA, 0x59, 0x47, 0xF0, 0xAD, 0xD4, 0xA2, 0xAF, 0x9C, 0xA4, 0x72, 0xC0,
    0xB7, 0xFD, 0x93, 0x26, 0x36, 0x3F, 0xF7, 0xCC, 0x34, 0xA5, 0xE5, 0xF1, 0x71, 0xD8, 0x31, 0x15,
    0x04, 0xC7, 0x23, 0xC3, 0x18, 0x96, 0x05, 0x9A, 0x07, 0x12, 0x80, 0xE2, 0xEB, 0x27, 0xB2, 0x75,
    0x09, 0x83, 0x2C, 0x1A, 0x1B, 0x6E, 0x5A, 0xA0, 0x52, 0x3B, 0xD6, 0xB3, 0x29, 0xE3, 0x2F, 0x84,
    0x53, 0xD1, 0x00, 0xED, 0x20, 0xFC, 0xB1, 0x5B, 0x6A, 0xCB, 0xBE, 0x39, 0x4A, 0x4C, 0x58, 0xCF,
    0xD0, 0xEF, 0xAA, 0xFB, 0x43, 0x4D, 0x33, 0x85, 0x45, 0xF9, 0x02, 0x7F, 0x50, 0x3C, 0x9F, 0xA8,
    0x51, 0xA3, 0x40, 0x8F, 0x92, 0x9D, 0x38, 0xF5, 0xBC, 0xB6, 0xDA, 0x21, 0x10, 0xFF, 0xF3, 0xD2,
    0xCD, 0x0C, 0x13, 0xEC, 0x5F, 0x97, 0x44, 0x17, 0xC4, 0xA7, 0x7E, 0x3D, 0x64, 0x5D, 0x19, 0x73,
    0x60, 0x81, 0x4F, 0xDC, 0x22, 0x2A, 0x90, 0x88, 0x46, 0xEE, 0xB8, 0x14, 0xDE, 0x5E, 0x0B, 0xDB,
    0xE0, 0x32, 0x3A, 0x0A, 0x49, 0x06, 0x24, 0x5C, 0xC2, 0xD3, 0xAC, 0x62, 0x91, 0x95, 0xE4, 0x79,
    0xE7, 0xC8, 0x37, 0x6D, 0x8D, 0xD5, 0x4E, 0xA9, 0x6C, 0x56, 0xF4, 0xEA, 0x65, 0x7A, 0xAE, 0x08,
    0xBA, 0x78, 0x25, 0x2E, 0x1C, 0xA6, 0xB4, 0xC6, 0xE8, 0xDD, 0x74, 0x1F, 0x4B, 0xBD, 0x8B, 0x8A,
    0x70, 0x3E, 0xB5, 0x66, 0x48, 0x03, 0xF6, 0x0E, 0x61, 0x35, 0x57, 0xB9, 0x86, 0xC1, 0x1D, 0x9E,
    0xE1, 0xF8, 0x98, 0x11, 0x69, 0xD9, 0x8E, 0x94, 0x9B, 0x1E, 0x87, 0xE9, 0xCE, 0x55, 0x28, 0xDF,
    0x8C, 0xA1, 0x89, 0x0D, 0xBF, 0xE6, 0x42, 0x68, 0x41, 0x99, 0x2D, 0x0F, 0xB0, 0x54, 0xBB, 0x16
};

struct AesBlock
{
    Types::U8 bytes[16];
};

static AesBlock MakeBlock(Types::U64 low, Types::U64 high)
{
    AesBlock block;

    for (Types::U32 index = 0; index < 8; ++index)
    {
        block.bytes[index] = static_cast<Types::U8>(low >> (index * 8));
        block.bytes[index + 8] = static_cast<Types::U8>(high >> (index * 8));
    }

    return block;
}

static Types::U64 BlockHalf(const AesBlock& block, Types::U32 offset)
{
    Types::U64 value = 0;

    for (Types::U32 index = 0; index < 8; ++index)
    {
        value |= static_cast<Types::U64>(block.bytes[offset + index]) << (index * 8);
    }

    return value;
}

static Types::U8 XTime(Types::U8 value)
{
    const Types::U8 shifted = static_cast<Types::U8>(value << 1);
    if ((value & 0x80) != 0) return static_cast<Types::U8>(shifted ^ 0x1B);

    return shifted;
}

static void AesEncryptRound(AesBlock& state, const AesBlock& roundKey)
{
    Types::U8 substituted[16];

    for (Types::U32 index = 0; index < 16; ++index)
    {
        const Types::U32 row = index & 3;
        const Types::U32 column = index >> 2;
        const Types::U32 source = (((column + row) & 3) << 2) | row;

        substituted[index] = AES_SBOX[state.bytes[source]];
    }

    for (Types::U32 column = 0; column < 4; ++column)
    {
        const Types::U32 base = column << 2;
        const Types::U8 a0 = substituted[base + 0];
        const Types::U8 a1 = substituted[base + 1];
        const Types::U8 a2 = substituted[base + 2];
        const Types::U8 a3 = substituted[base + 3];

        state.bytes[base + 0] = static_cast<Types::U8>(XTime(a0) ^ XTime(a1) ^ a1 ^ a2 ^ a3 ^ roundKey.bytes[base + 0]);
        state.bytes[base + 1] = static_cast<Types::U8>(a0 ^ XTime(a1) ^ XTime(a2) ^ a2 ^ a3 ^ roundKey.bytes[base + 1]);
        state.bytes[base + 2] = static_cast<Types::U8>(a0 ^ a1 ^ XTime(a2) ^ XTime(a3) ^ a3 ^ roundKey.bytes[base + 2]);
        state.bytes[base + 3] = static_cast<Types::U8>(XTime(a0) ^ a0 ^ a1 ^ a2 ^ XTime(a3) ^ roundKey.bytes[base + 3]);
    }
}

static Types::U64 MixKeyed(Types::U64 keyLo, Types::U64 keyHi, Types::U64 data, Types::U64 modifier, Types::U64 domain)
{
    const AesBlock roundKey = MakeBlock(keyLo, keyHi);
    const AesBlock tweak = MakeBlock(keyHi + domain, keyLo ^ domain);

    AesBlock state = MakeBlock(data + domain, modifier ^ domain);
    AesEncryptRound(state, roundKey);
    AesEncryptRound(state, tweak);
    AesEncryptRound(state, roundKey);
    AesEncryptRound(state, tweak);

    return BlockHalf(state, 0) ^ BlockHalf(state, 8);
}

static Types::U64 ComputeField(const CpuState::Core& core, Pac::Key key, Types::U64 stripped, Types::U64 modifier, Types::U64 mask)
{
    Types::U64 keyLo = 0;
    Types::U64 keyHi = 0;
    LoadKey(core, key, keyLo, keyHi);

    const Types::U64 hash = MixKeyed(keyLo, keyHi, stripped, modifier, DomainOf(key));

    return (hash << PAC_BOTTOM_BIT) & mask;
}

Types::Status Pac::Initialise()
{
    if (PAC_BOTTOM_BIT >= PAC_SELECT_BIT) return Types::Status::Unsupported;
    if (FieldMaskFor(true) == 0) return Types::Status::Unsupported;
    if (FieldMaskFor(false) == 0) return Types::Status::Unsupported;

    return Types::Status::Ok;
}

Types::U64 Pac::Strip(Types::U64 pointer, bool isData)
{
    const Types::U64 mask = FieldMaskFor(isData);
    if (((pointer >> PAC_SELECT_BIT) & 1) != 0) return pointer | mask;

    return pointer & ~mask;
}

Types::U64 Pac::Sign(const CpuState::Core& core, Types::U64 pointer, Types::U64 modifier, Pac::Key key)
{
    const bool isData = IsDataKey(key);
    const Types::U64 mask = FieldMaskFor(isData);
    const Types::U64 stripped = Pac::Strip(pointer, isData);

    return (stripped & ~mask) | ComputeField(core, key, stripped, modifier, mask);
}

Types::U64 Pac::Authenticate(const CpuState::Core& core, Types::U64 pointer, Types::U64 modifier, Pac::Key key, bool& valid)
{
    const bool isData = IsDataKey(key);
    const Types::U64 mask = FieldMaskFor(isData);
    const Types::U64 stripped = Pac::Strip(pointer, isData);
    const Types::U64 expected = ComputeField(core, key, stripped, modifier, mask);

    if ((pointer & mask) == expected)
    {
        valid = true;
        return stripped;
    }

    valid = false;
    const Types::U64 errorCode = IsKeyB(key) ? ERROR_CODE_KEY_B : ERROR_CODE_KEY_A;

    return (stripped & ~ERROR_FIELD_MASK) | (errorCode << PAC_ERROR_BIT);
}

Types::U64 Pac::ComputeGeneric(const CpuState::Core& core, Types::U64 value, Types::U64 modifier)
{
    Types::U64 keyLo = 0;
    Types::U64 keyHi = 0;
    LoadKey(core, Pac::Key::Ga, keyLo, keyHi);

    const Types::U64 hash = MixKeyed(keyLo, keyHi, value, modifier, DOMAIN_GA);

    return (hash & 0xFFFFFFFFull) << 32;
}
