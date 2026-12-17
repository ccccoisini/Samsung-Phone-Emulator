#include "Ir3Msl.hpp"

#include "Ir3Isa.hpp"

#include <cstdio>
#include <cstring>
#include <utility>
#include <vector>

using Types::U16;
using Types::U32;
using Types::U64;

using Ir3::Inst;
using Ir3::Operand;
using Ir3::Program;
using Ir3Isa::Form;
using Ir3Isa::Instr;
using Ir3Isa::Op;
using Ir3Isa::Src;
using Ir3Isa::SrcKind;

static constexpr U32 SHARED_FIRST = Ir3::SHARED_FIRST_COMPONENT;
static constexpr U32 HALF_LIMIT = Ir3::HALF_LIMIT;
static constexpr U32 DESC_MODE_BINDLESS_A1_UNIFORM = 1u;
static constexpr U32 DESC_MODE_BINDLESS_A1_NONUNIFORM = 3u;
static constexpr U32 BINDLESS_A1_BASE_MASK = 7u;
static constexpr U32 BINDLESS_A1_INDEX_SHIFT = 3u;
static constexpr U32 DESC_MODE_BINDLESS_UNIFORM = 5u;
static constexpr U32 DESC_MODE_BINDLESS_IMM = 6u;
static constexpr U32 DESC_MODE_BINDLESS_A1_IMM = 7u;
static constexpr std::size_t ALIAS_ENTRIES = 16u;
static constexpr const char* REPEAT_HEADER = "{ const uint rr = 0u;";
static constexpr U32 ATOMIC_TYPE_U64 = 6u;
static constexpr U32 PRIVATE_SLACK = 16u;
static constexpr U32 GETLAST_CLUSTER = 8u;

static const char* const RUNTIME = R"MSL(
#include <metal_stdlib>
using namespace metal;

#ifdef DM2Q_NATIVE_ONLY
constant bool dm2q_all_native [[function_constant(0)]];
#else
#define DM2Q_NATIVE_ONLY false
#endif

#ifndef DM2Q_SHARED
#define DM2Q_SHARED threadgroup
#endif

#ifndef DM2Q_SHARED_REGS
#define DM2Q_SHARED_REGS DM2Q_SHARED
#endif

#ifndef DM2Q_CONST_SPACE
#define DM2Q_CONST_SPACE device
#endif

#ifdef DM2Q_CONSTS_READONLY
#define DM2Q_CONST_STORE(index, value) ((void)(value))
#else
#define DM2Q_CONST_STORE(index, value) (s.consts[index] = (value))
#endif

#ifndef DM2Q_VARYING
#define DM2Q_VARYING constant
#endif

#ifdef DM2Q_FULL_COUNT
#define DM2Q_FULL_LIMIT DM2Q_FULL_COUNT
#define DM2Q_MERGED_FLAG (DM2Q_MERGED_REGS != 0)
#else
#define DM2Q_FULL_LIMIT s.params[3]
#define DM2Q_MERGED_FLAG (s.params[4] != 0u)
#endif

struct Dm2qState
{
    thread uint* full;
#ifdef DM2Q_HIGH_REGS
    thread uint* high;
#endif
    thread ushort* hreg;
    DM2Q_SHARED_REGS uint* sharedFull;
    DM2Q_SHARED_REGS ushort* sharedHalf;
    DM2Q_CONST_SPACE uint* consts;
    DM2Q_VARYING uint* varyings;
    device uint* globalMem;
    DM2Q_SHARED uint* localMem;
    thread uint* privateMem;
    constant uint* params;
    device atomic_uint* log;
#ifdef DM2Q_SAMPLING
    device const ulong* pages;
    constant Dm2qSamplingTables* tables;
    thread const array<texture2d_array<float>, 32>* nativeTextures;
    thread const array<texture3d<float>, 32>* nativeVolumes;
    thread const array<sampler, 16>* nativeSamplers;
#endif
#ifdef DM2Q_COMPUTE
    constant Dm2qImage* images;
    threadgroup uint* exchange;
    threadgroup uint* ballots;
    uint localSize;
    uint localIndex;
    uint waveBase;
    uint simdIndex;
    uint simdLane;
    uint simdCount;
    uint activeLo;
    uint activeHi;
    uint execLo;
    uint execHi;
#endif
    ushort a0;
    ushort a1;
    uchar p0[4];
    uchar predMask;
    uchar predMode;
    uint lane;
    uint laneCount;
    uint firstLane;
    uint status;
    uint failedPc;
    uint aliasValid;
    uint aliasValue[16];
    uint rtAliasValid;
    uint rtAliasValue[32];
};

inline bool dm2q_shared_full(uint comp) { return comp >= 192u && comp <= 223u; }
inline bool dm2q_shared_half(uint h) { return h >= 192u && h < 256u; }
inline uint dm2q_half_to_full(uint h) { return h < 192u ? (h >> 1) : (192u + ((h - 192u) >> 1)); }

inline thread uint* dm2q_private_slot(thread Dm2qState& s, uint comp)
{
#ifdef DM2Q_HIGH_REGS
    if (comp >= 224u) return comp < 256u ? &s.high[comp - 224u] : nullptr;
#endif
    if (comp >= DM2Q_FULL_LIMIT) return nullptr;
    return &s.full[comp];
}

inline uint dm2q_read_full(thread Dm2qState& s, uint comp)
{
    if (dm2q_shared_full(comp)) return s.sharedFull[comp - 192u];

    thread uint* slot = dm2q_private_slot(s, comp);

    if (slot == nullptr) { s.status = 5u; return 0u; }

    return *slot;
}

inline ushort dm2q_read_half(thread Dm2qState& s, uint h)
{
    if (h >= 256u) { s.status = 5u; return 0u; }
    if (DM2Q_MERGED_FLAG)
    {
        uint word = dm2q_read_full(s, dm2q_half_to_full(h));
        return (h & 1u) ? ushort(word >> 16) : ushort(word);
    }
    if (dm2q_shared_half(h)) return s.sharedHalf[h - 192u];
    return s.hreg[h];
}

inline void dm2q_store_half_raw(thread Dm2qState& s, uint h, uint value)
{
    if (DM2Q_MERGED_FLAG)
    {
        uint comp = dm2q_half_to_full(h);
        if (dm2q_shared_full(comp))
        {
            DM2Q_SHARED_REGS uint* slot = &s.sharedFull[comp - 192u];
            if (h & 1u) *slot = (*slot & 0x0000ffffu) | ((value & 0xffffu) << 16);
            else *slot = (*slot & 0xffff0000u) | (value & 0xffffu);
        }
        else
        {
            thread uint* slot = dm2q_private_slot(s, comp);
            if (slot == nullptr) { s.status = 5u; return; }
            if (h & 1u) *slot = (*slot & 0x0000ffffu) | ((value & 0xffffu) << 16);
            else *slot = (*slot & 0xffff0000u) | (value & 0xffffu);
        }
        return;
    }
    if (dm2q_shared_half(h)) s.sharedHalf[h - 192u] = ushort(value);
    else s.hreg[h] = ushort(value);
}

inline void dm2q_write_full(thread Dm2qState& s, uint comp, uint value)
{
    if (!dm2q_shared_full(comp))
    {
        thread uint* slot = dm2q_private_slot(s, comp);

        if (slot == nullptr) { s.status = 5u; return; }

        *slot = value;
        return;
    }
#if !defined(DM2Q_FRAGMENT) && !defined(DM2Q_PRIVATE_SHARED)
    if (s.lane != s.firstLane) return;
#endif
    s.sharedFull[comp - 192u] = value;
}

inline void dm2q_write_half(thread Dm2qState& s, uint h, uint value)
{
    if (h >= 256u) { s.status = 5u; return; }
    if (!dm2q_shared_half(h)) { dm2q_store_half_raw(s, h, value); return; }
#if !defined(DM2Q_FRAGMENT) && !defined(DM2Q_PRIVATE_SHARED)
    if (s.lane != s.firstLane) return;
#endif
    dm2q_store_half_raw(s, h, value);
}

inline uint dm2q_sample_source(thread Dm2qState& s, uint comp, bool isHalf)
{
    return isHalf ? ((comp < 256u) ? uint(dm2q_read_half(s, comp)) : 0u) : ((dm2q_shared_full(comp) || dm2q_private_slot(s, comp) != nullptr) ? dm2q_read_full(s, comp) : 0u);
}

#ifdef DM2Q_COMPUTE
inline uint dm2q_first_bit(uint lo, uint hi)
{
    if (lo != 0u) return ctz(lo);
    if (hi != 0u) return 32u + ctz(hi);

    return 0xffffffffu;
}

inline void dm2q_wave_masks(thread Dm2qState& s, bool active, bool exec)
{
    uint activeBits = uint(ulong(simd_vote::vote_t(simd_ballot(active))));
    uint execBits = uint(ulong(simd_vote::vote_t(simd_ballot(exec))));

    if (s.simdLane == 0u)
    {
        s.ballots[s.simdIndex * 2u] = activeBits;
        s.ballots[s.simdIndex * 2u + 1u] = execBits;
    }

    threadgroup_barrier(mem_flags::mem_threadgroup);

    uint first = (s.waveBase >> 5);
    bool second = first + 1u < s.simdCount;

    s.activeLo = s.ballots[first * 2u];
    s.execLo = s.ballots[first * 2u + 1u];
    s.activeHi = second ? s.ballots[first * 2u + 2u] : 0u;
    s.execHi = second ? s.ballots[first * 2u + 3u] : 0u;
}

inline uint2 dm2q_wave_ballot(thread Dm2qState& s, bool bit)
{
    uint bits = uint(ulong(simd_vote::vote_t(simd_ballot(bit))));

    threadgroup_barrier(mem_flags::mem_threadgroup);

    if (s.simdLane == 0u) s.exchange[s.simdIndex] = bits;

    threadgroup_barrier(mem_flags::mem_threadgroup);

    uint first = (s.waveBase >> 5);
    uint2 result = uint2(s.exchange[first], first + 1u < s.simdCount ? s.exchange[first + 1u] : 0u);

    threadgroup_barrier(mem_flags::mem_threadgroup);

    return result;
}

inline bool dm2q_mask_bit(uint lo, uint hi, uint lane)
{
    return lane < 32u ? ((lo >> lane) & 1u) != 0u : ((hi >> (lane - 32u)) & 1u) != 0u;
}

inline uint dm2q_wave_exchange(thread Dm2qState& s, uint value, uint sourceLane)
{
    threadgroup_barrier(mem_flags::mem_threadgroup);
    s.exchange[s.localIndex] = value;
    threadgroup_barrier(mem_flags::mem_threadgroup);

    uint result = s.exchange[s.waveBase + sourceLane];

    threadgroup_barrier(mem_flags::mem_threadgroup);

    return result;
}

inline uint dm2q_local_load(thread Dm2qState& s, int address, uint bytes)
{
    if (address < 0 || uint(address) + bytes > s.localSize) { s.status = 5u; return 0u; }

    uint offset = uint(address);
    uint word = s.localMem[offset >> 2];

    if (bytes == 2u) return (word >> ((offset & 2u) * 8u)) & 0xffffu;
    if ((offset & 3u) == 0u) return word;

    uint next = s.localMem[(offset >> 2) + 1u];
    uint shift = (offset & 3u) * 8u;

    return (word >> shift) | (next << (32u - shift));
}

inline void dm2q_local_store(thread Dm2qState& s, int address, uint bytes, uint value)
{
    if (address < 0 || uint(address) + bytes > s.localSize) { s.status = 5u; return; }

    uint offset = uint(address);

    if (bytes == 4u && (offset & 3u) == 0u)
    {
        s.localMem[offset >> 2] = value;
        return;
    }

    for (uint byte = 0u; byte < bytes; ++byte)
    {
        uint at = offset + byte;
        threadgroup atomic_uint* target = reinterpret_cast<threadgroup atomic_uint*>(&s.localMem[at >> 2]);
        uint shift = (at & 3u) * 8u;
        uint bits = (value >> (byte * 8u)) & 0xffu;

        atomic_fetch_and_explicit(target, ~(0xffu << shift), memory_order_relaxed);
        atomic_fetch_or_explicit(target, bits << shift, memory_order_relaxed);
    }
}

inline uint dm2q_local_atomic(thread Dm2qState& s, uint op, bool signedType, int address, uint value, uint compare)
{
    if (address < 0 || uint(address) + 4u > s.localSize) { s.status = 5u; return 0u; }

    threadgroup atomic_uint* word = reinterpret_cast<threadgroup atomic_uint*>(&s.localMem[uint(address) >> 2]);
    threadgroup atomic_int* signedWord = reinterpret_cast<threadgroup atomic_int*>(&s.localMem[uint(address) >> 2]);

    switch (op)
    {
        case 0u: return atomic_fetch_add_explicit(word, value, memory_order_relaxed);
        case 1u: return atomic_fetch_sub_explicit(word, value, memory_order_relaxed);
        case 2u: return atomic_exchange_explicit(word, value, memory_order_relaxed);
        case 3u: return atomic_fetch_add_explicit(word, 1u, memory_order_relaxed);
        case 4u: return atomic_fetch_sub_explicit(word, 1u, memory_order_relaxed);
        case 5u:
        {
            uint expected = compare;

            while (!atomic_compare_exchange_weak_explicit(word, &expected, value, memory_order_relaxed, memory_order_relaxed))
            {
                if (expected != compare) break;
            }

            return expected;
        }
        case 6u: return signedType ? uint(atomic_fetch_min_explicit(signedWord, int(value), memory_order_relaxed))
                                   : atomic_fetch_min_explicit(word, value, memory_order_relaxed);
        case 7u: return signedType ? uint(atomic_fetch_max_explicit(signedWord, int(value), memory_order_relaxed))
                                   : atomic_fetch_max_explicit(word, value, memory_order_relaxed);
        case 8u: return atomic_fetch_and_explicit(word, value, memory_order_relaxed);
        case 9u: return atomic_fetch_or_explicit(word, value, memory_order_relaxed);
        default: return atomic_fetch_xor_explicit(word, value, memory_order_relaxed);
    }
}
#endif

inline uint dm2q_read_const(thread Dm2qState& s, int index)
{
    return index >= 0 && uint(index) < s.params[0] ? s.consts[index] : 0u;
}

inline uint dm2q_flush32(uint bits) { return bits; }
inline uint dm2q_flush16(uint bits) { return (bits & 0x7c00u) == 0u ? (bits & 0x8000u) : (bits & 0xffffu); }

inline float dm2q_h2f(uint bits)
{
    uint sign = (bits >> 15) & 1u;
    uint exponent = (bits >> 10) & 0x1fu;
    uint mantissa = bits & 0x3ffu;
    uint out = sign << 31;
    if (exponent == 0x1fu) out |= 0x7f800000u | (mantissa << 13);
    else if (exponent != 0u) out |= ((exponent + 112u) << 23) | (mantissa << 13);
    else if (mantissa != 0u)
    {
        uint m = mantissa;
        uint e = 113u;
        while ((m & 0x400u) == 0u) { m <<= 1; --e; }
        out |= (e << 23) | ((m & 0x3ffu) << 13);
    }
    return as_type<float>(out);
}

inline float dm2q_round_mag(float value, uint mode, bool negative)
{
    float floorValue = floor(value);
    uint effective = mode;
    if (mode == 2u) effective = negative ? 0u : 3u;
    else if (mode == 3u) effective = negative ? 3u : 0u;
    if (effective == 0u) return floorValue;
    if (effective == 3u) return ceil(value);
    float fraction = value - floorValue;
    if (fraction > 0.5f) return floorValue + 1.0f;
    if (fraction < 0.5f) return floorValue;
    return (fmod(floorValue, 2.0f) == 0.0f) ? floorValue : floorValue + 1.0f;
}

inline uint dm2q_f2h(float value, uint mode, bool flush)
{
    uint sign = (as_type<uint>(value) >> 31) ? 0x8000u : 0u;
    if (isnan(value)) return sign | 0x7e00u;
    if (isinf(value)) return sign | 0x7c00u;
    float magnitude = fabs(value);
    if (magnitude == 0.0f) return sign;
    int exponent = 0;
    frexp(magnitude, exponent);
    int unbiased = exponent - 1;
    if (unbiased < -14)
    {
        float quantum = dm2q_round_mag(ldexp(magnitude, 24), mode, sign != 0u);
        if (quantum >= 1024.0f) return sign | 0x0400u;
        if (flush) return sign;
        return sign | uint(quantum);
    }
    float quantum = dm2q_round_mag(ldexp(magnitude, 10 - unbiased), mode, sign != 0u);
    if (quantum >= 2048.0f) { quantum = 1024.0f; ++unbiased; }
    if (unbiased > 15) return sign | ((mode == 0u) ? 0x7bffu : 0x7c00u);
    return sign | (uint(unbiased + 15) << 10) | (uint(quantum) - 1024u);
}

inline float dm2q_saturate(float value)
{
    if (isnan(value)) return 0.0f;
    return clamp(value, 0.0f, 1.0f);
}

inline float dm2q_read_float(uint raw, uchar flags, bool full)
{
    float value = full ? as_type<float>(dm2q_flush32(raw)) : dm2q_h2f(dm2q_flush16(raw & 0xffffu));
    if (flags & 2u) value = fabs(value);
    if (flags & 1u) value = -value;
    return value;
}

inline uint dm2q_pack_float(thread Dm2qState& s, uint dstKind, float value, bool sat, bool full)
{
    if (sat) value = dm2q_saturate(value);
    if (full)
    {
        uint bits = dm2q_flush32(as_type<uint>(value));
        bool dstHalf = (dstKind == 2u) || (dstKind == 8u);
        if (dstHalf) return dm2q_f2h(as_type<float>(bits), 0u, true);
        return bits;
    }
    uint h = dm2q_f2h(value, 1u, true);
    bool dstFull = (dstKind == 1u) || (dstKind == 7u);
    if (dstFull) return as_type<uint>(dm2q_h2f(h));
    return h;
}

inline int dm2q_sign_extend(uint value, uint width)
{
    uint shift = 32u - width;
    return int(value << shift) >> shift;
}

inline uint dm2q_width_mask(bool full) { return full ? 0xffffffffu : 0xffffu; }

inline void dm2q_report(thread Dm2qState& s, uint pc)
{
    if (s.status != 0u && s.failedPc == 0xffffffffu) s.failedPc = pc;
}

inline bool dm2q_type_float(uint t) { return t == 0u || t == 1u; }
inline bool dm2q_type_signed(uint t) { return t == 4u || t == 5u; }
inline bool dm2q_type_half(uint t) { return t == 0u || t == 2u || t == 4u; }
inline uint dm2q_type_width(uint t) { if (t == 6u) return 8u; return dm2q_type_half(t) ? 16u : 32u; }

inline uint dm2q_convert(uint raw, uint srcType, uint dstType, uint round, bool sat)
{
    if (srcType == dstType)
    {
        if (!sat || !dm2q_type_float(srcType)) return raw;
        if (srcType == 1u) return dm2q_flush32(as_type<uint>(dm2q_saturate(as_type<float>(dm2q_flush32(raw)))));
        return dm2q_f2h(dm2q_saturate(dm2q_h2f(dm2q_flush16(raw))), 1u, true);
    }

    if (dm2q_type_float(srcType))
    {
        float value = (srcType == 1u) ? as_type<float>(dm2q_flush32(raw)) : dm2q_h2f(dm2q_flush16(raw & 0xffffu));
        if (dm2q_type_float(dstType))
        {
            if (sat) value = dm2q_saturate(value);
            if (dstType == 0u) return dm2q_f2h(value, round, true);
            return dm2q_flush32(as_type<uint>(value));
        }
        if (isnan(value)) return 0u;
        float rounded = value;
        if (!isinf(value)) rounded = copysign(dm2q_round_mag(fabs(value), round, value < 0.0f), value);
        uint width = dm2q_type_width(dstType);
        bool isSigned = dm2q_type_signed(dstType);
        float lo = isSigned ? -ldexp(1.0f, int(width) - 1) : 0.0f;
        float hi = isSigned ? ldexp(1.0f, int(width) - 1) - 1.0f : ldexp(1.0f, int(width)) - 1.0f;
        rounded = clamp(rounded, lo, hi);
        uint mask = (width == 32u) ? 0xffffffffu : ((1u << width) - 1u);
        return uint(int(rounded)) & mask;
    }

    long value;
    if (srcType == 6u)
    {
        value = dm2q_type_signed(dstType) ? long(int(char(raw & 0xffu))) : long(raw & 0xffu);
    }
    else if (dm2q_type_signed(srcType))
    {
        value = (dm2q_type_width(srcType) == 16u) ? long(dm2q_sign_extend(raw & 0xffffu, 16u)) : long(int(raw));
    }
    else
    {
        value = (dm2q_type_width(srcType) == 16u) ? long(raw & 0xffffu) : long(raw);
    }

    if (dm2q_type_float(dstType))
    {
        if (dstType == 0u) return dm2q_f2h(float(value), round, true);
        return as_type<uint>(float(value));
    }

    uint width = dm2q_type_width(dstType);
    uint mask = (width == 32u) ? 0xffffffffu : ((1u << width) - 1u);
    if (!sat) return uint(value) & mask;
    bool isSigned = dm2q_type_signed(dstType);
    long lo = isSigned ? -(1L << (width - 1u)) : 0L;
    long hi = isSigned ? (1L << (width - 1u)) - 1L : long(mask);
    value = clamp(value, lo, hi);
    return uint(value) & mask;
}
)MSL";

static const char* const TEST_ENVIRONMENT = R"MSL(
struct Dm2qSampleRecord
{
    uint op;
    uint wrmask;
    uint type;
    uint texIndex;
    uint sampIndex;
    uint src[8];
};

kernel void Dm2qNoopSampler(device const uint* in [[buffer(0)]], device uint* out [[buffer(1)]], uint id [[thread_position_in_grid]])
{
    out[id] = in[id];
}
)MSL";

struct Emitter
{
    std::string body;
    const Program* program;
    const Ir3Msl::Options* options;
    bool branches;
    bool predication;
    bool aliases;
    bool simdWaves;
    std::vector<std::pair<U32, bool>> pendingAliases;
    std::size_t repeatStart;
    U32 repeatCount;
    const Inst* latched;
    U32 firstUnsupported;
    const char* unsupportedReason;
    Ir3Msl::Bindings bindings;
};

static void Line(Emitter& emitter, const char* text)
{
    emitter.body += "        ";
    emitter.body += text;
    emitter.body += "\n";
}

static bool Compute(const Emitter& emitter)
{
    return emitter.options != nullptr && emitter.options->compute;
}

static void Reject(Emitter& emitter, U32 pc, const char* reason)
{
    if (emitter.firstUnsupported != 0xffffffffu) return;

    emitter.firstUnsupported = pc;
    emitter.unsupportedReason = reason;
}

static std::string Uint(U64 value)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%lluu", static_cast<unsigned long long>(value));

    return text;
}

static bool LatchedRegister(const Operand& operand)
{
    return operand.kind == Ir3::OPERAND_FULL || operand.kind == Ir3::OPERAND_HALF;
}

static std::string ReadOperandExpr(Emitter& emitter, U32 pc, const Operand& operand, const char* repeat)
{
    const std::string inc = std::string("(") + repeat + ")";
    const std::string incFlag = std::string("((") + Uint(operand.flags) + " & 4u) ? " + inc + " : 0u)";

    for (U32 source = 0; emitter.latched != nullptr && source < 3u; ++source)
    {
        if (&operand == &emitter.latched->src[source] && LatchedRegister(operand)) return "dm2q_latch" + Uint(source) + "[" + inc + "]";
    }

    switch (operand.kind)
    {
        case Ir3::OPERAND_FULL:
            return "dm2q_read_full(s, " + Uint(operand.index) + " + " + incFlag + ")";
        case Ir3::OPERAND_HALF:
            return "uint(dm2q_read_half(s, " + Uint(operand.index) + " + " + incFlag + "))";
        case Ir3::OPERAND_CONST:
            return "dm2q_read_const(s, int(" + Uint(operand.index) + " + " + incFlag + "))";
        case Ir3::OPERAND_CONST_HALF_F:
            return "dm2q_f2h(as_type<float>(dm2q_read_const(s, int(" + Uint(operand.index) + " + " + incFlag + "))), 1u, true)";
        case Ir3::OPERAND_CONST_HALF_I:
            return "(dm2q_read_const(s, int(" + Uint(operand.index) + " + " + incFlag + ")) & 0xffffu)";
        case Ir3::OPERAND_IMM:
            return Uint(operand.value) + " + " + incFlag;
        case Ir3::OPERAND_REL_FULL:
            return "dm2q_read_full(s, uint(int(short(s.a0)) + int(" + Uint(operand.value) + ") + int(" + incFlag + ")))";
        case Ir3::OPERAND_REL_HALF:
            return "uint(dm2q_read_half(s, uint(int(short(s.a0)) + int(" + Uint(operand.value) + ") + int(" + incFlag + "))))";
        case Ir3::OPERAND_REL_CONST:
            return "dm2q_read_const(s, int(short(s.a0)) + int(" + Uint(operand.value) + ") + int(" + incFlag + "))";
        case Ir3::OPERAND_REL_CONST_HALF_F:
            return "dm2q_f2h(as_type<float>(dm2q_read_const(s, int(short(s.a0)) + int(" + Uint(operand.value) + "))), 1u, true)";
        case Ir3::OPERAND_REL_CONST_HALF_I:
            return "(dm2q_read_const(s, int(short(s.a0)) + int(" + Uint(operand.value) + ")) & 0xffffu)";
        case Ir3::OPERAND_P0:
            return "uint(s.p0[" + Uint(operand.index & 3u) + "])";
        case Ir3::OPERAND_A0:
            return "uint(s.a0)";
        case Ir3::OPERAND_A1:
            return "uint(s.a1)";
        default:
            Reject(emitter, pc, "translator: operand read out of range");
            return "0u";
    }
}

static std::string WriteOperandStmt(Emitter& emitter, U32 pc, const Operand& operand, const char* repeat, const std::string& value)
{
    const std::string inc = std::string("(") + repeat + ")";

    switch (operand.kind)
    {
        case Ir3::OPERAND_FULL:
            return "dm2q_write_full(s, " + Uint(operand.index) + " + " + inc + ", " + value + ");";
        case Ir3::OPERAND_HALF:
            return "dm2q_write_half(s, " + Uint(operand.index) + " + " + inc + ", (" + value + ") & 0xffffu);";
        case Ir3::OPERAND_REL_FULL:
            return "dm2q_write_full(s, uint(int(short(s.a0)) + int(" + Uint(operand.value) + ") + int(" + inc + ")), " + value + ");";
        case Ir3::OPERAND_REL_HALF:
            return "dm2q_write_half(s, uint(int(short(s.a0)) + int(" + Uint(operand.value) + ") + int(" + inc + ")), (" + value +
                   ") & 0xffffu);";
        case Ir3::OPERAND_P0:
            emitter.predication = true;
            return "s.p0[(" + Uint(operand.index) + " + " + inc + ") & 3u] = uchar((" + value + ") != 0u);";
        case Ir3::OPERAND_A0:
            return "s.a0 = ushort(" + value + ");";
        case Ir3::OPERAND_A1:
            return "s.a1 = ushort(" + value + ");";
        default:
            Reject(emitter, pc, "translator: operand write out of range");
            return "";
    }
}

static bool DstIsFull(const Operand& dst)
{
    return dst.kind == Ir3::OPERAND_FULL || dst.kind == Ir3::OPERAND_REL_FULL;
}

static bool DstIsHalf(const Operand& dst)
{
    return dst.kind == Ir3::OPERAND_HALF || dst.kind == Ir3::OPERAND_REL_HALF;
}

static std::string ReadIntExpr(Emitter& emitter, U32 pc, const Operand& operand, const char* repeat, bool full, U32 cls)
{
    const std::string raw = "(" + ReadOperandExpr(emitter, pc, operand, repeat) + " & " + (full ? "0xffffffffu" : "0xffffu") + ")";

    if (cls == 2u)
    {
        if (operand.flags & Ir3::OPERAND_FLAG_NEG) return "((~" + raw + ") & " + (full ? "0xffffffffu" : "0xffffu") + ")";
        return raw;
    }

    if (cls == 3u)
    {
        std::string signed32 = full ? ("int(" + raw + ")") : ("dm2q_sign_extend(" + raw + ", 16u)");
        std::string result = signed32;
        if (operand.flags & Ir3::OPERAND_FLAG_ABS) result = "abs(" + result + ")";
        if (operand.flags & Ir3::OPERAND_FLAG_NEG) result = "(-(" + result + "))";
        return "(uint(" + result + ") & " + (full ? "0xffffffffu" : "0xffffu") + ")";
    }

    return raw;
}

static std::string ReadFloatExpr(Emitter& emitter, U32 pc, const Operand& operand, const char* repeat, bool full)
{
    return "dm2q_read_float(" + ReadOperandExpr(emitter, pc, operand, repeat) + ", " + Uint(operand.flags) + ", " + (full ? "true" : "false") +
           ")";
}

static std::string WriteFloatStmt(Emitter& emitter, U32 pc, const Inst& inst, const char* repeat, const std::string& value, bool full)
{
    const std::string packed = "dm2q_pack_float(s, " + Uint(inst.dst.kind) + ", " + value + ", " +
                               ((inst.flags & Ir3::INST_FLAG_SAT) ? "true" : "false") + ", " + (full ? "true" : "false") + ")";

    return WriteOperandStmt(emitter, pc, inst.dst, repeat, packed);
}

static std::string WriteIntStmt(Emitter& emitter, U32 pc, const Inst& inst, const char* repeat, const std::string& value, bool full)
{
    if (full && DstIsHalf(inst.dst)) return WriteOperandStmt(emitter, pc, inst.dst, repeat, "(" + value + ") & 0xffffu");

    if (!full && DstIsFull(inst.dst))
    {
        const std::string wide = (inst.flags & Ir3::INST_FLAG_SIGNED)
                                     ? ("uint(dm2q_sign_extend((" + value + ") & 0xffffu, 16u))")
                                     : ("((" + value + ") & 0xffffu)");
        return WriteOperandStmt(emitter, pc, inst.dst, repeat, wide);
    }

    const bool wideMask = full || !DstIsHalf(inst.dst);
    return WriteOperandStmt(emitter, pc, inst.dst, repeat, "(" + value + ") & " + (wideMask ? "0xffffffffu" : "0xffffu"));
}

static const char* CompareFloat(U32 cond)
{
    switch (cond)
    {
        case Ir3Isa::COND_LT: return "<";
        case Ir3Isa::COND_LE: return "<=";
        case Ir3Isa::COND_GT: return ">";
        case Ir3Isa::COND_GE: return ">=";
        case Ir3Isa::COND_EQ: return "==";
        default: return "!=";
    }
}

static void OpenRepeat(Emitter& emitter, const Inst& inst)
{
    if ((inst.flags & Ir3::INST_FLAG_LATCH) != 0u)
    {
        Line(emitter, "{");

        for (U32 source = 0; source < 3u; ++source)
        {
            if (!LatchedRegister(inst.src[source])) continue;

            const std::string name = "dm2q_latch" + Uint(source);

            Line(emitter, ("uint " + name + "[" + Uint(inst.repeat + 1u) + "];").c_str());

            for (U32 iteration = 0; iteration <= inst.repeat; ++iteration)
            {
                const std::string index = Uint(iteration);

                Line(emitter, (name + "[" + index + "] = " + ReadOperandExpr(emitter, 0u, inst.src[source], index.c_str()) + ";").c_str());
            }
        }

        emitter.latched = &inst;
    }

    emitter.repeatStart = emitter.body.size();
    emitter.repeatCount = inst.repeat;
    Line(emitter, REPEAT_HEADER);
}

static void CloseRepeat(Emitter& emitter)
{
    Line(emitter, "}");

    const std::string iteration = emitter.body.substr(emitter.repeatStart);
    const std::size_t header = iteration.find(REPEAT_HEADER);

    for (U32 index = 1u; index <= emitter.repeatCount; ++index)
    {
        std::string copy = iteration;

        copy.replace(header, std::strlen(REPEAT_HEADER), "{ const uint rr = " + Uint(index) + ";");
        emitter.body += copy;
    }

    emitter.repeatCount = 0u;

    if (emitter.latched == nullptr) return;

    emitter.latched = nullptr;
    Line(emitter, "}");
}

static void EmitLane(Emitter& emitter, const std::string& stmt)
{
    Line(emitter, ("if (exec) { " + stmt + " }").c_str());
}

static void OutsideCompute(Emitter& emitter, U32 pc, const char* reason)
{
    if (emitter.options != nullptr && emitter.options->preambleOnly)
    {
        EmitLane(emitter, "s.status = 5u;");
        return;
    }

    Reject(emitter, pc, reason);
}

static void EmitCat2(Emitter& emitter, U32 pc, const Inst& inst)
{
    const Op op = static_cast<Op>(inst.exec);
    const bool full = (inst.flags & Ir3::INST_FLAG_FULL) != 0u;
    const Operand& a = inst.src[0];
    const Operand& b = inst.src[1];

    OpenRepeat(emitter, inst);

    auto floatBinary = [&](const char* expr) {
        Line(emitter, ("float x = " + ReadFloatExpr(emitter, pc, a, "rr", full) + ";").c_str());
        Line(emitter, ("float y = " + ReadFloatExpr(emitter, pc, b, "rr", full) + ";").c_str());
        EmitLane(emitter, WriteFloatStmt(emitter, pc, inst, "rr", expr, full));
    };

    switch (op)
    {
        case Op::AddF: floatBinary("(x + y)"); break;
        case Op::MulF: floatBinary("(x * y)"); break;
        case Op::MinF: floatBinary("(isnan(x) ? y : (isnan(y) ? x : ((x == 0.0f && y == 0.0f) ? (signbit(x) ? x : y) : min(x, y))))"); break;
        case Op::MaxF: floatBinary("(isnan(x) ? y : (isnan(y) ? x : ((x == 0.0f && y == 0.0f) ? (signbit(x) ? y : x) : max(x, y))))"); break;
        case Op::SignF:
            Line(emitter, ("float x = " + ReadFloatExpr(emitter, pc, a, "rr", full) + ";").c_str());
            EmitLane(emitter, WriteFloatStmt(emitter, pc, inst, "rr", "((x > 0.0f) ? 1.0f : ((x < 0.0f) ? -1.0f : x))", full));
            break;
        case Op::AbsnegF:
            Line(emitter, ("float x = " + ReadFloatExpr(emitter, pc, a, "rr", full) + ";").c_str());
            EmitLane(emitter, WriteFloatStmt(emitter, pc, inst, "rr", "x", full));
            break;
        case Op::FloorF:
        case Op::CeilF:
        case Op::TruncF:
        {
            Line(emitter, ("float x = " + ReadFloatExpr(emitter, pc, a, "rr", full) + ";").c_str());
            const char* fn = op == Op::FloorF ? "floor(x)" : (op == Op::CeilF ? "ceil(x)" : "trunc(x)");
            EmitLane(emitter, WriteFloatStmt(emitter, pc, inst, "rr", fn, full));
            break;
        }
        case Op::RndneF:
            Line(emitter, ("float x = " + ReadFloatExpr(emitter, pc, a, "rr", full) + ";").c_str());
            EmitLane(emitter, WriteFloatStmt(emitter, pc, inst, "rr", "rint(x)", full));
            break;
        case Op::RndazF:
            Line(emitter, ("float x = " + ReadFloatExpr(emitter, pc, a, "rr", full) + ";").c_str());
            EmitLane(emitter, WriteFloatStmt(emitter, pc, inst, "rr", "round(x)", full));
            break;
        case Op::CmpsF:
        case Op::CmpvF:
        {
            const std::string truth = op == Op::CmpvF ? "0xffffffffu" : "1u";
            Line(emitter, ("float x = " + ReadFloatExpr(emitter, pc, a, "rr", full) + ";").c_str());
            Line(emitter, ("float y = " + ReadFloatExpr(emitter, pc, b, "rr", full) + ";").c_str());
            const std::string cmp = std::string("(x ") + CompareFloat(inst.cond) + " y) ? " + truth + " : 0u";
            EmitLane(emitter, WriteOperandStmt(emitter, pc, inst.dst, "rr", cmp));
            break;
        }
        case Op::CmpsU:
        case Op::CmpsS:
        case Op::CmpvU:
        case Op::CmpvS:
        {
            const bool sign = op == Op::CmpsS || op == Op::CmpvS;
            const std::string truth = op == Op::CmpvU || op == Op::CmpvS ? "0xffffffffu" : "1u";
            Line(emitter, ("uint x = " + ReadIntExpr(emitter, pc, a, "rr", full, 1u) + ";").c_str());
            Line(emitter, ("uint y = " + ReadIntExpr(emitter, pc, b, "rr", full, 1u) + ";").c_str());
            std::string cmp;
            if (!sign)
            {
                cmp = std::string("(x ") + CompareFloat(inst.cond) + " y) ? " + truth + " : 0u";
            }
            else
            {
                const std::string sx = full ? "int(x)" : "dm2q_sign_extend(x, 16u)";
                const std::string sy = full ? "int(y)" : "dm2q_sign_extend(y, 16u)";
                cmp = "(" + sx + " " + CompareFloat(inst.cond) + " " + sy + ") ? " + truth + " : 0u";
            }
            EmitLane(emitter, WriteOperandStmt(emitter, pc, inst.dst, "rr", cmp));
            break;
        }
        case Op::AddU:
        case Op::AddS:
        case Op::SubU:
        case Op::SubS:
        {
            const bool sign = op == Op::AddS || op == Op::SubS;
            const bool sub = op == Op::SubU || op == Op::SubS;
            Line(emitter, ("uint x = " + ReadIntExpr(emitter, pc, a, "rr", full, 1u) + ";").c_str());
            Line(emitter, ("uint y = " + ReadIntExpr(emitter, pc, b, "rr", full, 1u) + ";").c_str());
            const std::string wx = sign ? (full ? "long(int(x))" : "long(dm2q_sign_extend(x, 16u))") : "long(x)";
            const std::string wy = sign ? (full ? "long(int(y))" : "long(dm2q_sign_extend(y, 16u))") : "long(y)";
            Line(emitter, ("long wide = " + wx + (sub ? " - " : " + ") + wy + ";").c_str());
            std::string result = "uint(wide) & " + std::string(full ? "0xffffffffu" : "0xffffu");
            if (inst.flags & Ir3::INST_FLAG_EI) result = "uint(wide >> 1) & " + std::string(full ? "0xffffffffu" : "0xffffu");
            EmitLane(emitter, WriteIntStmt(emitter, pc, inst, "rr", result, full));
            break;
        }
        case Op::MinU:
        case Op::MinS:
        case Op::MaxU:
        case Op::MaxS:
        {
            const bool uns = op == Op::MinU || op == Op::MaxU;
            const bool isMin = op == Op::MinU || op == Op::MinS;
            Line(emitter, ("uint x = " + ReadIntExpr(emitter, pc, a, "rr", full, 1u) + ";").c_str());
            Line(emitter, ("uint y = " + ReadIntExpr(emitter, pc, b, "rr", full, 1u) + ";").c_str());
            std::string result;
            if (uns)
            {
                result = std::string("((x < y) == ") + (isMin ? "true" : "false") + ") ? x : y";
            }
            else
            {
                const std::string sx = full ? "int(x)" : "dm2q_sign_extend(x, 16u)";
                const std::string sy = full ? "int(y)" : "dm2q_sign_extend(y, 16u)";
                result = "((" + sx + " < " + sy + ") == " + (isMin ? "true" : "false") + ") ? x : y";
            }
            EmitLane(emitter, WriteIntStmt(emitter, pc, inst, "rr", result, full));
            break;
        }
        case Op::AbsnegS:
            EmitLane(emitter, WriteIntStmt(emitter, pc, inst, "rr", ReadIntExpr(emitter, pc, a, "rr", full, 3u), full));
            break;
        case Op::AndB:
        case Op::OrB:
        case Op::XorB:
        {
            const U32 bitClass = (inst.flags & Ir3::INST_FLAG_SAT) != 0u ? 3u : 2u;

            Line(emitter, ("uint x = " + ReadIntExpr(emitter, pc, a, "rr", full, bitClass) + ";").c_str());
            Line(emitter, ("uint y = " + ReadIntExpr(emitter, pc, b, "rr", full, bitClass) + ";").c_str());
            const char* fn = op == Op::AndB ? "(x & y)" : (op == Op::OrB ? "(x | y)" : "(x ^ y)");
            EmitLane(emitter, WriteIntStmt(emitter, pc, inst, "rr", fn, full));
            break;
        }
        case Op::NotB:
            EmitLane(emitter, WriteIntStmt(emitter, pc, inst, "rr", "(~" + ReadIntExpr(emitter, pc, a, "rr", full, 2u) + ") & " +
                                                                         std::string(full ? "0xffffffffu" : "0xffffu"),
                                           full));
            break;
        case Op::ShlB:
        case Op::ShrB:
        case Op::AshrB:
        case Op::GetbitB:
        {
            const U32 width = full ? 32u : 16u;
            Line(emitter, ("uint x = " + ReadIntExpr(emitter, pc, a, "rr", full, 2u) + ";").c_str());
            Line(emitter, ("uint sh = " + ReadIntExpr(emitter, pc, b, "rr", full, 2u) + " & " + Uint(width - 1u) + ";").c_str());
            std::string result;
            if (op == Op::GetbitB) result = "(x >> sh) & 1u";
            else if (op == Op::ShlB) result = "(x << sh) & " + std::string(full ? "0xffffffffu" : "0xffffu");
            else if (op == Op::ShrB) result = "x >> sh";
            else result = "uint((" + std::string(full ? "int(x)" : "dm2q_sign_extend(x, 16u)") + ") >> sh) & " +
                          std::string(full ? "0xffffffffu" : "0xffffu");
            EmitLane(emitter, WriteIntStmt(emitter, pc, inst, "rr", result, full));
            break;
        }
        case Op::MulU24:
        case Op::MulS24:
        case Op::MullU:
        {
            Line(emitter, ("uint x = " + ReadIntExpr(emitter, pc, a, "rr", full, 1u) + ";").c_str());
            Line(emitter, ("uint y = " + ReadIntExpr(emitter, pc, b, "rr", full, 1u) + ";").c_str());
            std::string result;
            if (op == Op::MulU24) result = "(x & 0xffffffu) * (y & 0xffffffu)";
            else if (op == Op::MulS24) result = "uint(long(dm2q_sign_extend(x & 0xffffffu, 24u)) * long(dm2q_sign_extend(y & 0xffffffu, 24u)))";
            else result = "(x & 0xffffu) * (y & 0xffffu)";
            EmitLane(emitter, WriteOperandStmt(emitter, pc, inst.dst, "rr", result));
            break;
        }
        case Op::BfrevB:
        case Op::ClzB:
        case Op::ClzS:
        case Op::CbitsB:
        {
            const U32 width = full ? 32u : 16u;
            Line(emitter, ("uint x = " + ReadIntExpr(emitter, pc, a, "rr", full, 2u) + ";").c_str());
            std::string result;
            if (op == Op::BfrevB) result = "reverse_bits(x) >> " + Uint(32u - width);
            else if (op == Op::ClzB) result = "(x == 0u ? 0xffffffffu : (clz(x) - " + Uint(32u - width) + ")) & " +
                                              std::string(full ? "0xffffffffu" : "0xffffu");
            else if (op == Op::CbitsB) result = "uint(popcount(x))";
            else
            {
                Line(emitter, ("uint sm = (x >> " + Uint(width - 1u) + ") != 0u ? " + std::string(full ? "0xffffffffu" : "0xffffu") + " : 0u;").c_str());
                Line(emitter, ("uint xv = (x ^ sm) & " + std::string(full ? "0xffffffffu" : "0xffffu") + ";").c_str());
                result = "(xv == 0u ? 0xffffffffu : (clz(xv) - " + Uint(32u - width) + ")) & " + std::string(full ? "0xffffffffu" : "0xffffu");
            }
            EmitLane(emitter, WriteIntStmt(emitter, pc, inst, "rr", result, full));
            break;
        }
        case Op::BaryF:
        case Op::FlatB:
        {
            Line(emitter, ("uint inloc = " + ReadOperandExpr(emitter, pc, a, "rr") + ";").c_str());
            Line(emitter, "if (exec && (s.varyings == 0 || inloc >= s.params[1])) { s.status = 5u; }");
            if (op == Op::FlatB)
            {
                const std::string plane = "s.varyings[inloc * 3u]";
                const std::string value = DstIsHalf(inst.dst) ? "(" + plane + " & 0xffffu)" : plane;
                EmitLane(emitter, "if (s.status == 0u) { " + WriteOperandStmt(emitter, pc, inst.dst, "rr", value) + " }");
            }
            else
            {
                Line(emitter, ("float ii = as_type<float>(dm2q_flush32(dm2q_read_full(s, " + Uint(b.index) + ")));").c_str());
                Line(emitter, ("float jj = as_type<float>(dm2q_flush32(dm2q_read_full(s, " + Uint(b.index + 1u) + ")));").c_str());
                Line(emitter, "float p0 = as_type<float>(dm2q_flush32(s.varyings[inloc * 3u]));");
                Line(emitter, "float p1 = as_type<float>(dm2q_flush32(s.varyings[inloc * 3u + 1u]));");
                Line(emitter, "float p2 = as_type<float>(dm2q_flush32(s.varyings[inloc * 3u + 2u]));");
                EmitLane(emitter, "if (s.status == 0u) { " + WriteFloatStmt(emitter, pc, inst, "rr", "(p0 + ii * p1 + jj * p2)", true) + " }");
            }
            break;
        }
        default:
            Reject(emitter, pc, inst.reason != nullptr ? inst.reason : Ir3Isa::OpName(op));
            break;
    }

    CloseRepeat(emitter);
}

static void EmitCat3(Emitter& emitter, U32 pc, const Inst& inst)
{
    const Op op = static_cast<Op>(inst.exec);
    const bool full = (inst.flags & Ir3::INST_FLAG_FULL) != 0u;

    OpenRepeat(emitter, inst);

    switch (op)
    {
        case Op::MadF32:
        case Op::MadF16:
            Line(emitter, ("float x = " + ReadFloatExpr(emitter, pc, inst.src[0], "rr", full) + ";").c_str());
            Line(emitter, ("float y = " + ReadFloatExpr(emitter, pc, inst.src[1], "rr", full) + ";").c_str());
            Line(emitter, ("float z = " + ReadFloatExpr(emitter, pc, inst.src[2], "rr", full) + ";").c_str());
            EmitLane(emitter, WriteFloatStmt(emitter, pc, inst, "rr", "(x * y + z)", full));
            break;
        case Op::MadU24:
        case Op::MadS24:
        {
            Line(emitter, ("uint x = " + ReadIntExpr(emitter, pc, inst.src[0], "rr", true, 1u) + ";").c_str());
            Line(emitter, ("uint y = " + ReadIntExpr(emitter, pc, inst.src[1], "rr", true, 1u) + ";").c_str());
            Line(emitter, ("uint z = " + ReadIntExpr(emitter, pc, inst.src[2], "rr", true, 1u) + ";").c_str());
            const std::string product = op == Op::MadU24
                                            ? "(x & 0xffffffu) * (y & 0xffffffu)"
                                            : "uint(long(dm2q_sign_extend(x & 0xffffffu, 24u)) * long(dm2q_sign_extend(y & 0xffffffu, 24u)))";
            EmitLane(emitter, WriteOperandStmt(emitter, pc, inst.dst, "rr", "(" + product + ") + z"));
            break;
        }
        case Op::MadshM16:
        case Op::MadshU16:
        {
            Line(emitter, ("uint x = " + ReadIntExpr(emitter, pc, inst.src[0], "rr", true, 1u) + ";").c_str());
            Line(emitter, ("uint y = " + ReadIntExpr(emitter, pc, inst.src[1], "rr", true, 1u) + ";").c_str());
            Line(emitter, ("uint z = " + ReadIntExpr(emitter, pc, inst.src[2], "rr", true, 1u) + ";").c_str());
            const std::string product = op == Op::MadshM16 ? "(x & 0xffffu) * (y >> 16)" : "(x >> 16) * (y & 0xffffu)";
            EmitLane(emitter, WriteOperandStmt(emitter, pc, inst.dst, "rr", "((" + product + ") << 16) + z"));
            break;
        }
        case Op::SelB16:
        case Op::SelB32:
        {
            Line(emitter, ("uint cond = " + ReadIntExpr(emitter, pc, inst.src[1], "rr", full, 1u) + ";").c_str());
            const std::string chosenA = ReadOperandExpr(emitter, pc, inst.src[0], "rr");
            const std::string chosenC = ReadOperandExpr(emitter, pc, inst.src[2], "rr");
            const std::string mask = full ? "0xffffffffu" : "0xffffu";
            Line(emitter, ("uint value = (cond != 0u) ? ((" + chosenA + ") & " + mask + ") : ((" + chosenC + ") & " + mask + ");").c_str());
            if (inst.src[0].flags & Ir3::OPERAND_FLAG_NEG)
                Line(emitter, ("if (cond != 0u) value ^= " + std::string(full ? "0x80000000u" : "0x8000u") + ";").c_str());
            if (inst.src[2].flags & Ir3::OPERAND_FLAG_NEG)
                Line(emitter, ("if (cond == 0u) value ^= " + std::string(full ? "0x80000000u" : "0x8000u") + ";").c_str());
            EmitLane(emitter, WriteIntStmt(emitter, pc, inst, "rr", "value", full));
            break;
        }
        case Op::SelS16:
        case Op::SelS32:
        case Op::SelF16:
        case Op::SelF32:
        {
            if (op == Op::SelF16 || op == Op::SelF32)
            {
                Line(emitter, ("bool positive = " + ReadFloatExpr(emitter, pc, inst.src[1], "rr", full) + " > 0.0f;").c_str());
            }
            else
            {
                Line(emitter, ("uint cond = " + ReadIntExpr(emitter, pc, inst.src[1], "rr", full, 3u) + ";").c_str());
                Line(emitter, (std::string("bool positive = ") + (full ? "int(cond) > 0;" : "dm2q_sign_extend(cond, 16u) > 0;")).c_str());
            }

            const std::string chosenA = ReadOperandExpr(emitter, pc, inst.src[0], "rr");
            const std::string chosenC = ReadOperandExpr(emitter, pc, inst.src[2], "rr");
            const std::string mask = full ? "0xffffffffu" : "0xffffu";
            const std::string sign = full ? "0x80000000u" : "0x8000u";
            Line(emitter, ("uint value = positive ? ((" + chosenA + ") & " + mask + ") : ((" + chosenC + ") & " + mask + ");").c_str());
            if (inst.src[0].flags & Ir3::OPERAND_FLAG_NEG) Line(emitter, ("if (positive) value ^= " + sign + ";").c_str());
            if (inst.src[2].flags & Ir3::OPERAND_FLAG_NEG) Line(emitter, ("if (!positive) value ^= " + sign + ";").c_str());
            EmitLane(emitter, WriteIntStmt(emitter, pc, inst, "rr", "value", full));
            break;
        }
        default:
            Reject(emitter, pc, inst.reason != nullptr ? inst.reason : Ir3Isa::OpName(op));
            break;
    }

    CloseRepeat(emitter);
}

static void EmitCat4(Emitter& emitter, U32 pc, const Inst& inst)
{
    const Op op = static_cast<Op>(inst.exec);
    const bool full = (inst.flags & Ir3::INST_FLAG_FULL) != 0u;

    OpenRepeat(emitter, inst);
    Line(emitter, ("float x = " + ReadFloatExpr(emitter, pc, inst.src[0], "rr", full) + ";").c_str());

    const char* expr = "sqrt(x)";
    switch (op)
    {
        case Op::Rcp: expr = "(1.0f / x)"; break;
        case Op::Rsq:
        case Op::Hrsq: expr = "(1.0f / sqrt(x))"; break;
        case Op::Log2:
        case Op::Hlog2: expr = "log2(x)"; break;
        case Op::Exp2:
        case Op::Hexp2: expr = "exp2(x)"; break;
        case Op::Sin: expr = "sin(x)"; break;
        case Op::Cos: expr = "cos(x)"; break;
        default: expr = "sqrt(x)"; break;
    }

    EmitLane(emitter, WriteFloatStmt(emitter, pc, inst, "rr", expr, full));
    CloseRepeat(emitter);
}

static void EmitMov(Emitter& emitter, U32 pc, const Inst& inst)
{
    OpenRepeat(emitter, inst);
    Line(emitter, ("uint raw = " + ReadOperandExpr(emitter, pc, inst.src[0], "rr") + ";").c_str());
    Line(emitter, ("uint value = dm2q_convert(raw, " + Uint(inst.srcType) + ", " + Uint(inst.dstType) + ", " + Uint(inst.round) + ", " +
                   ((inst.flags & Ir3::INST_FLAG_SAT) ? "true" : "false") + ");")
                      .c_str());
    EmitLane(emitter, WriteOperandStmt(emitter, pc, inst.dst, "rr", "value"));
    CloseRepeat(emitter);
}

static void EmitParallelMov(Emitter& emitter, U32 pc, const Inst& inst, const Instr& instr)
{
    const bool srcHalf = Ir3Isa::TypeIsHalf(inst.srcType);
    const bool dstHalf = Ir3Isa::TypeIsHalf(inst.dstType);
    U32 srcNums[4] = { 0u, 0u, 0u, 0u };
    U32 dstNums[4] = { 0u, 0u, 0u, 0u };
    U32 count = 0u;

    if (instr.form == Form::Cat1Swz)
    {
        srcNums[0] = instr.src[0].num;
        srcNums[1] = instr.src[1].num;
        dstNums[0] = instr.dsts[0].num;
        dstNums[1] = instr.dsts[1].num;
        count = 2u;
    }
    else if (instr.form == Form::Cat1Gat)
    {
        for (U32 index = 0; index < 4u; ++index)
        {
            srcNums[index] = instr.src[index].num;
            dstNums[index] = instr.dsts[0].num + index;
        }
        count = 4u;
    }
    else
    {
        for (U32 index = 0; index < 4u; ++index)
        {
            srcNums[index] = instr.src[0].num + index;
            dstNums[index] = instr.dsts[index].num;
        }
        count = 4u;
    }

    const std::string read = srcHalf ? "uint(dm2q_read_half(s, " : "dm2q_read_full(s, ";
    const std::string close = srcHalf ? "))" : ")";
    const char* convertFlags = (inst.flags & Ir3::INST_FLAG_SAT) ? "true" : "false";

    for (U32 index = 0; index < count; ++index)
    {
        Line(emitter, ("uint raw" + Uint(index) + " = " + read + Uint(srcNums[index]) + close + ";").c_str());
    }

    for (U32 index = 0; index < count; ++index)
    {
        const std::string value = "dm2q_convert(raw" + Uint(index) + ", " + Uint(inst.srcType) + ", " + Uint(inst.dstType) + ", " +
                                  Uint(inst.round) + ", " + convertFlags + ")";
        const std::string write = dstHalf ? ("dm2q_write_half(s, " + Uint(dstNums[index]) + ", (" + value + ") & 0xffffu);")
                                          : ("dm2q_write_full(s, " + Uint(dstNums[index]) + ", " + value + ");");
        EmitLane(emitter, write);
    }
}

static bool FetchSlot(Emitter& emitter, U32 pc, const Instr& instr, U32& textureSlot)
{
    textureSlot = instr.tex;

    if (instr.s2enBindless)
    {
        const Ir3Msl::Binding* binding = Ir3Msl::FindBinding(emitter.bindings, *emitter.program, pc);

        if (binding == nullptr)
        {
            Reject(emitter, pc, "translator: indirect or unbindable texture instruction");
            return false;
        }

        textureSlot = binding->textureSlot;
    }

    if (instr.src[0].kind != SrcKind::Gpr)
    {
        Reject(emitter, pc, "translator: texture coordinates not in registers");
        return false;
    }

    return true;
}

static std::string SampleSource(const Emitter& emitter, U32 comp, bool half)
{
    std::string value = "dm2q_sample_source(s, " + Uint(comp) + ", " + (half ? "true" : "false") + ")";

    for (std::size_t entry = 0; entry < emitter.pendingAliases.size(); ++entry)
    {
        if (emitter.pendingAliases[entry].first != comp || emitter.pendingAliases[entry].second != half) continue;

        value = "(((s.aliasValid >> " + Uint(static_cast<U32>(entry)) + ") & 1u) != 0u ? s.aliasValue[" + Uint(static_cast<U32>(entry)) + "] : " + value + ")";
    }

    return value;
}

static void ResetAliases(Emitter& emitter)
{
    emitter.pendingAliases.clear();
    Line(emitter, "s.aliasValid = 0u;");
}

static std::string FetchCoordinate(const Emitter& emitter, const Instr& instr, U32 index)
{
    const std::string raw = SampleSource(emitter, instr.src[0].num + index, !instr.full);

    return instr.full ? "int(" + raw + ")" : "int(short(ushort(" + raw + " & 0xffffu)))";
}

static void EmitTexelFetch(Emitter& emitter, U32 pc, const Instr& instr)
{
    U32 textureSlot = 0u;

    if (!FetchSlot(emitter, pc, instr, textureSlot)) return;

    const bool layered = instr.is3d || instr.isArray;
    const bool resultHalf = Ir3Isa::TypeIsHalf(instr.type);
    const bool integerResult = instr.type != Ir3Isa::TYPE_F16 && instr.type != Ir3Isa::TYPE_F32;

    Line(emitter, "uint4 fetchedRaw;");
    Line(emitter, "float4 fetchedValue;");
    Line(emitter, ("dm2q_fetch(s, " + Uint(textureSlot) + ", " + FetchCoordinate(emitter, instr, 0u) + ", " + FetchCoordinate(emitter, instr, 1u) + ", " +
                   (layered ? FetchCoordinate(emitter, instr, 2u) : std::string("0")) + ", fetchedRaw, fetchedValue);")
                      .c_str());

    for (U32 component = 0; component < 4u; ++component)
    {
        if ((instr.wrmask & (1u << component)) == 0u) continue;

        const U32 dst = instr.dst.num + component;
        const std::string rawValue = "fetchedRaw[" + Uint(component) + "]";
        const std::string floatValue = "fetchedValue[" + Uint(component) + "]";

        if (integerResult && resultHalf) EmitLane(emitter, "dm2q_write_half(s, " + Uint(dst) + ", " + rawValue + " & 0xffffu);");
        else if (integerResult) EmitLane(emitter, "dm2q_write_full(s, " + Uint(dst) + ", " + rawValue + ");");
        else if (resultHalf) EmitLane(emitter, "dm2q_write_half(s, " + Uint(dst) + ", dm2q_f2h(" + floatValue + ", 0u, false));");
        else EmitLane(emitter, "dm2q_write_full(s, " + Uint(dst) + ", as_type<uint>(" + floatValue + "));");
    }
}

static void EmitBufferFetch(Emitter& emitter, U32 pc, const Instr& instr)
{
    U32 textureSlot = 0u;

    if (!FetchSlot(emitter, pc, instr, textureSlot)) return;

    const bool resultHalf = Ir3Isa::TypeIsHalf(instr.type);
    const U32 offset = instr.src[1].kind == SrcKind::Immed ? instr.src[1].imm : 0u;

    Line(emitter, ("int element = " + FetchCoordinate(emitter, instr, 0u) + " + " + std::to_string(offset) + ";").c_str());

    for (U32 component = 0; component < 4u; ++component)
    {
        if ((instr.wrmask & (1u << component)) == 0u) continue;

        const U32 dst = instr.dst.num + component;
        const std::string value =
            "dm2q_buffer_element(s, " + Uint(textureSlot) + ", element + " + std::to_string(component) + ", " + (resultHalf ? "2u" : "4u") + ")";

        if (resultHalf) EmitLane(emitter, "dm2q_write_half(s, " + Uint(dst) + ", " + value + " & 0xffffu);");
        else EmitLane(emitter, "dm2q_write_full(s, " + Uint(dst) + ", " + value + ");");
    }
}

static void EmitRealSample(Emitter& emitter, U32 pc, const Instr& instr)
{
    const Op op = instr.op;

    if (op == Op::Isam && instr.svFlag && !instr.is3d && !instr.isArray)
    {
        EmitBufferFetch(emitter, pc, instr);
        return;
    }

    if (op == Op::Isam && !instr.svFlag)
    {
        EmitTexelFetch(emitter, pc, instr);
        return;
    }

    const bool gather = op == Op::Gather4r || op == Op::Gather4g || op == Op::Gather4b || op == Op::Gather4a;

    if (op != Op::Sam && op != Op::Samb && op != Op::Saml && !gather)
    {
        Reject(emitter, pc, "translator: unsupported texture instruction");
        return;
    }

    U32 textureSlot = instr.tex;
    U32 samplerSlot = instr.samp;

    if (instr.s2enBindless)
    {
        const Ir3Msl::Binding* binding = Ir3Msl::FindBinding(emitter.bindings, *emitter.program, pc);

        if (binding == nullptr)
        {
            Reject(emitter, pc, "translator: indirect or unbindable texture instruction");
            return;
        }

        textureSlot = binding->textureSlot;
        samplerSlot = binding->samplerSlot;
    }

    if (instr.src[0].kind != SrcKind::Gpr)
    {
        Reject(emitter, pc, "translator: texture coordinates not in registers");
        return;
    }

    const bool srcHalf = !instr.full;
    const bool resultHalf = Ir3Isa::TypeIsHalf(instr.type);
    const auto coordinate = [&](U32 index) {
        const std::string raw = SampleSource(emitter, instr.src[0].num + index, srcHalf);

        return srcHalf ? ("dm2q_h2f(" + raw + " & 0xffffu)") : ("as_type<float>(" + raw + ")");
    };

    Line(emitter, ("float su = " + coordinate(0u) + ";").c_str());
    Line(emitter, ("float sv = " + coordinate(1u) + ";").c_str());

    if (instr.src[1].kind == SrcKind::Gpr)
    {
        const std::string raw = SampleSource(emitter, instr.src[1].num, srcHalf);

        Line(emitter, ("float extra = " + (srcHalf ? ("dm2q_h2f(" + raw + " & 0xffffu)") : ("as_type<float>(" + raw + ")")) + ";").c_str());
    }
    else
    {
        Line(emitter, "float extra = 0.0f;");
    }

    Line(emitter, ("float sr = " + ((instr.is3d || instr.isArray) ? coordinate(2u) : std::string("0.0f")) + ";").c_str());
    Line(emitter, ("float sa = " + ((instr.is3d && instr.isArray) ? coordinate(3u) : std::string("0.0f")) + ";").c_str());

    if (gather)
    {
        const U32 component = static_cast<U32>(op) - static_cast<U32>(Op::Gather4r);

        Line(emitter, ("float4 sampled = dm2q_gather(s, " + Uint(textureSlot) + ", " + Uint(samplerSlot) + ", su, sv, sr, sa, " + Uint(component) + ");").c_str());
    }
    else
    {
        if (op == Op::Saml) Line(emitter, "float lod = extra;");
        else if (emitter.options != nullptr && emitter.options->vertex) Line(emitter, "float lod = 0.0f;");
        else Line(emitter, ("float lod = dm2q_quad_lod(s.tables, " + Uint(textureSlot) + ", su, sv);").c_str());

        if (op == Op::Samb) Line(emitter, "lod += extra;");

        Line(emitter, ("float4 sampled = dm2q_sample3(s, " + Uint(textureSlot) + ", " + Uint(samplerSlot) + ", su, sv, sr, sa, lod);").c_str());
    }

    for (U32 component = 0; component < 4u; ++component)
    {
        if ((instr.wrmask & (1u << component)) == 0u) continue;

        const U32 dst = instr.dst.num + component;
        const std::string value = "sampled[" + Uint(component) + "]";

        if (resultHalf) EmitLane(emitter, "dm2q_write_half(s, " + Uint(dst) + ", dm2q_f2h(" + value + ", 0u, false));");
        else EmitLane(emitter, "dm2q_write_full(s, " + Uint(dst) + ", as_type<uint>(" + value + "));");
    }
}

static void EmitAlias(Emitter& emitter, U32 pc, const Instr& instr)
{
    emitter.aliases = true;

    if (instr.aliasScope >= 2u)
    {
        Reject(emitter, pc, "translator: alias.mem");
        return;
    }

    const Src& src = instr.src[0];
    const bool half = instr.aliasTypeSize == 0u;

    if (instr.aliasScope == 1u)
    {
        if (src.kind == SrcKind::Gpr)
        {
            Reject(emitter, pc, "translator: alias.rt from a GPR");
            return;
        }

        if (instr.dst.num >= 32u) return;

        const std::string value = src.kind == SrcKind::Const ? "dm2q_read_const(s, " + std::to_string(src.num) + ")" : Uint(src.imm);

        Line(emitter, ("if (simd_any(exec)) { s.rtAliasValid |= " + Uint(1ull << instr.dst.num) + "; s.rtAliasValue[" + Uint(instr.dst.num) +
                       "] = (" + value + ")" + (half ? " & 0xffffu" : "") + "; }")
                          .c_str());
        return;
    }

    std::string value;

    if (src.kind == SrcKind::Gpr) value = half ? "uint(dm2q_read_half(s, " + Uint(src.num) + "))" : "dm2q_read_full(s, " + Uint(src.num) + ")";
    else if (src.kind == SrcKind::Const) value = "(dm2q_read_const(s, " + std::to_string(src.num) + ")" + (half ? " & 0xffffu)" : ")");
    else value = Uint(half ? (src.imm & 0xffffu) : src.imm);

    if (emitter.pendingAliases.size() >= ALIAS_ENTRIES) return;

    const U32 entry = static_cast<U32>(emitter.pendingAliases.size());

    emitter.pendingAliases.emplace_back(instr.dst.num, half);
    EmitLane(emitter, "s.aliasValid |= " + Uint(1u << entry) + "; s.aliasValue[" + Uint(entry) + "] = " + value + ";");
}

static void EmitSample(Emitter& emitter, U32 pc, const Instr& instr)
{
    static const U32 HALF_VALUES[4] = { 0x3800u, 0x3400u, 0x3a00u, 0x3c00u };
    const bool half = Ir3Isa::TypeIsHalf(instr.type);

    if (emitter.options != nullptr && emitter.options->sampling)
    {
        EmitRealSample(emitter, pc, instr);
        ResetAliases(emitter);
        return;
    }

    if (emitter.options == nullptr || !emitter.options->fixedSamples)
    {
        Reject(emitter, pc, "texture instruction without sampling");
        return;
    }

    for (U32 component = 0; component < 4u; ++component)
    {
        if ((instr.wrmask & (1u << component)) == 0u) continue;

        const U32 dst = instr.dst.num + component;
        std::string value;

        if (half)
        {
            value = Uint(HALF_VALUES[component]);
            EmitLane(emitter, "dm2q_write_half(s, " + Uint(dst) + ", " + value + ");");
        }
        else
        {
            char bits[16];
            const float sampled = 0.25f * static_cast<float>(component + 1u);
            U32 asBits;
            std::memcpy(&asBits, &sampled, sizeof(asBits));
            std::snprintf(bits, sizeof(bits), "%uu", asBits);
            EmitLane(emitter, "dm2q_write_full(s, " + Uint(dst) + ", " + bits + ");");
        }
    }
}

static void EmitQuad(Emitter& emitter, U32 pc, const Instr& instr)
{
    const Op op = instr.op;

    if (op != Op::Dsx && op != Op::Dsy)
    {
        Reject(emitter, pc, "translator: unsupported quad instruction");
        return;
    }

    const bool srcHalf = !instr.full;
    const bool dstHalf = Ir3Isa::TypeIsHalf(instr.type);
    const char* neighbour = op == Op::Dsx ? "1u" : "2u";

    for (U32 component = 0; component < 4u; ++component)
    {
        if ((instr.wrmask & (1u << component)) == 0u) continue;

        const U32 src = instr.src[0].num + component;
        const U32 dst = instr.dst.num + component;
        const std::string read = srcHalf ? ("dm2q_h2f(dm2q_flush16(uint(dm2q_read_half(s, " + Uint(src) + ")) & 0xffffu))")
                                         : ("as_type<float>(dm2q_flush32(dm2q_read_full(s, " + Uint(src) + ")))");

        Line(emitter, ("float v" + Uint(component) + " = " + read + ";").c_str());
        Line(emitter, ("float base" + Uint(component) + " = quad_broadcast(v" + Uint(component) + ", 0u);").c_str());
        Line(emitter, ("float to" + Uint(component) + " = quad_broadcast(v" + Uint(component) + ", " + neighbour + ");").c_str());
        Line(emitter, ("float diff" + Uint(component) + " = to" + Uint(component) + " - base" + Uint(component) + ";").c_str());

        if (dstHalf)
        {
            EmitLane(emitter, "dm2q_write_half(s, " + Uint(dst) + ", dm2q_f2h(diff" + Uint(component) + ", 1u, true));");
        }
        else
        {
            EmitLane(emitter, "dm2q_write_full(s, " + Uint(dst) + ", dm2q_flush32(as_type<uint>(diff" + Uint(component) + ")));");
        }
    }
}

static void EmitStc(Emitter& emitter, U32 pc, const Instr& instr)
{
    const U32 base = (instr.dst.kind == SrcKind::ConstA1) ? 0xffffffffu : 0u;

    Line(emitter, "if (exec && lane == s.firstLane) {");

    for (U32 component = 0; component < instr.size; ++component)
    {
        std::string dest;
        if (base == 0xffffffffu) dest = "uint(s.a1) + " + Uint(instr.dst.num + component);
        else dest = Uint(instr.dst.num + component);

        Line(emitter, ("    if (" + dest + " < s.params[0]) DM2Q_CONST_STORE(" + dest + ", dm2q_read_full(s, " + Uint(instr.src[0].num + component) +
                       "));")
                          .c_str());
    }

    Line(emitter, "}");
}

static std::string Cat6Value(const Src& src)
{
    if (src.kind == SrcKind::Immed) return Uint(src.imm);

    return "dm2q_read_full(s, " + Uint(src.num) + ")";
}

static void EmitLdc(Emitter& emitter, U32 pc, const Instr& instr)
{
    U32 slot = 0u;

    if (emitter.options == nullptr || !emitter.options->sampling || !Ir3Msl::FindUbo(emitter.bindings, instr, slot))
    {
        Reject(emitter, pc, "translator: ldc without a bindable UBO");
        return;
    }

    if (instr.src[0].kind != SrcKind::Immed && instr.src[0].kind != SrcKind::Gpr)
    {
        Reject(emitter, pc, "translator: ldc offset not in a register or immediate");
        return;
    }

    const std::string byteOffset = "(" + Cat6Value(instr.src[0]) + ") * 16u + " + Uint(static_cast<U32>(instr.offset) * 4u);

    if (instr.op == Op::Ldc)
    {
        for (U32 component = 0; component < instr.typeSize; ++component)
        {
            EmitLane(emitter, "dm2q_write_full(s, " + Uint(instr.dst.num + component) + ", dm2q_ubo_read(s, " + Uint(slot) + ", " + byteOffset +
                                  " + " + Uint(component * 4u) + "));");
        }

        return;
    }

    const std::string vec4Offset = "(" + Cat6Value(instr.src[0]) + ") * 16u";

    Line(emitter, "if (exec && lane == s.firstLane) {");
    Line(emitter, ("    for (uint dword = 0u; dword < " + Uint(instr.size * 4u) + "; ++dword) {").c_str());
    Line(emitter, "        uint dest = uint(s.a1) + dword;");
    Line(emitter, ("        if (dest < s.params[0]) DM2Q_CONST_STORE(dest, dm2q_ubo_read(s, " + Uint(slot) + ", " + vec4Offset + " + dword * 4u));").c_str());
    Line(emitter, "    }");
    Line(emitter, "}");
}

static bool EmitFlow(Emitter& emitter, U32 pc, const Inst& inst, const Instr& instr)
{
    const Op op = static_cast<Op>(inst.exec);
    const std::string fall = Uint(pc + 1u);
    const std::string target = Uint(inst.target);

    auto branchTaken = [&]() {
        const U32 comp1 = inst.cond & 3u;
        const U32 comp2 = (inst.cond >> 2) & 3u;
        const bool inv1 = (inst.flags & Ir3::INST_FLAG_INV1) != 0u;
        const bool inv2 = (inst.flags & Ir3::INST_FLAG_INV2) != 0u;
        const std::string first = "((s.p0[" + Uint(comp1) + "] != 0u) != " + (inv1 ? "true" : "false") + ")";
        const std::string second = "((s.p0[" + Uint(comp2) + "] != 0u) != " + (inv2 ? "true" : "false") + ")";

        if (op == Op::Brao) return "(" + first + " || " + second + ")";
        if (op == Op::Braa) return "(" + first + " && " + second + ")";
        return first;
    };

    emitter.branches = true;

    switch (op)
    {
        case Op::Jump:
            Line(emitter, ("if (active) tpc = " + target + "; else tpc = tpc;").c_str());
            return true;
        case Op::Br:
        case Op::Brao:
        case Op::Braa:
            Line(emitter, ("if (active) tpc = (" + branchTaken() + ") ? " + target + " : " + fall + ";").c_str());
            return true;
        case Op::Bany:
        case Op::Ball:
        {
            if (Compute(emitter))
            {
                Line(emitter, ("bool bit = active && " + branchTaken() + ";").c_str());
                Line(emitter, "uint2 votes = dm2q_wave_ballot(s, bit);");

                if (op == Op::Bany) Line(emitter, "bool reduced = votes.x != 0u || votes.y != 0u;");
                else Line(emitter, "bool reduced = votes.x == s.activeLo && votes.y == s.activeHi;");

                Line(emitter, ("if (active) tpc = reduced ? " + target + " : " + fall + ";").c_str());
                return true;
            }

            const char* reduce = op == Op::Bany ? "simd_any" : "simd_all";
            Line(emitter, ("bool bit = active && " + branchTaken() + ";").c_str());
            Line(emitter, ("bool reduced = " + std::string(reduce) + "(active ? bit : " + (op == Op::Bany ? "false" : "true") + ");").c_str());
            Line(emitter, ("if (active) tpc = reduced ? " + target + " : " + fall + ";").c_str());
            return true;
        }
        case Op::Brac:
            Line(emitter, ("bool cf = ((s.params[2] >> " + Uint(instr.index & 31u) + ") & 1u) != 0u;").c_str());
            Line(emitter, ("if (active) tpc = cf ? " + target + " : " + fall + ";").c_str());
            return true;
        case Op::Getone:
            if (Compute(emitter) && !emitter.simdWaves)
            {
                Line(emitter, "uint lowest = dm2q_first_bit(s.activeLo, s.activeHi);");
                Line(emitter, ("if (active) tpc = (lane != lowest) ? " + target + " : " + fall + ";").c_str());
                return true;
            }

            Line(emitter, ("if (active) tpc = (lane != s.firstLane) ? " + target + " : " + fall + ";").c_str());
            return true;
        case Op::Getlast:
        {
            if (!Compute(emitter))
            {
                OutsideCompute(emitter, pc, "translator: getlast outside compute");
                Line(emitter, "if (active) tstate = 1u;");
                return true;
            }

            const std::string cluster = Uint(GETLAST_CLUSTER);

            Line(emitter, ("uint group = dm2q_first_bit(s.activeLo, s.activeHi) / " + cluster + ";").c_str());
            Line(emitter, ("uint shift = group * " + cluster + ";").c_str());
            Line(emitter, "uint bits = uint(((ulong(s.activeHi) << 32 | ulong(s.activeLo)) >> shift) & 0xfful);");
            Line(emitter, "uint last = bits != 0u ? shift + 31u - clz(bits) : 0xffffffffu;");
            Line(emitter, ("bool taken = active && lane / " + cluster + " == group && lane != last;").c_str());
            Line(emitter, ("if (active) tpc = taken ? " + target + " : " + fall + ";").c_str());
            return true;
        }
        case Op::Shps:
            Line(emitter, ("if (active) tpc = (s.params[5] != 0u) ? " + target + " : " + fall + ";").c_str());
            return true;
        case Op::Kill:
            Line(emitter, ("if (active && " + branchTaken() + ") { tstate = 2u; } else if (active) { tpc = " + fall + "; }").c_str());
            return true;
        case Op::End:
            Line(emitter, "if (active) tstate = 1u;");
            return true;
        case Op::Predt:
        case Op::Predf:
            Line(emitter, "if (active) { s.predMask = s.p0[0]; }");
            Line(emitter, ("if (active) s.predMode = " + std::string(op == Op::Predt ? "1u" : "2u") + ";").c_str());
            Line(emitter, ("if (active) tpc = " + fall + ";").c_str());
            return true;
        case Op::Prede:
            Line(emitter, "if (active) s.predMode = 0u;");
            Line(emitter, ("if (active) tpc = " + fall + ";").c_str());
            return true;
        default:
            return false;
    }
}

static std::string ReadRegister(U32 component, bool half)
{
    return half ? "uint(dm2q_read_half(s, " + Uint(component) + "))" : "dm2q_read_full(s, " + Uint(component) + ")";
}

static std::string WriteRegister(U32 component, bool half, const std::string& value)
{
    return half ? "dm2q_write_half(s, " + Uint(component) + ", (" + value + ") & 0xffffu);" : "dm2q_write_full(s, " + Uint(component) + ", " + value + ");";
}

static void EmitLocalMemory(Emitter& emitter, U32 pc, const Instr& instr)
{
    if (!Compute(emitter) || instr.op == Op::Ldp || instr.op == Op::Stp)
    {
        OutsideCompute(emitter, pc, "translator: memory access outside compute");
        return;
    }

    const bool load = instr.op == Op::Ldl || instr.op == Op::Ldlw;
    const bool half = Ir3Isa::TypeIsHalf(instr.type);
    const U32 bytes = half ? 2u : 4u;
    const U32 address = load ? instr.src[0].num : instr.dst.num;

    Line(emitter, ("int dm2qAddress = int(dm2q_read_full(s, " + Uint(address) + ")) + " + std::to_string(instr.offset) + ";").c_str());

    for (U32 component = 0; component < instr.size; ++component)
    {
        const std::string at = "dm2qAddress + " + Uint(component * bytes);

        if (load)
        {
            EmitLane(emitter, WriteRegister(instr.dst.num + component, half, "dm2q_local_load(s, " + at + ", " + Uint(bytes) + ")"));
        }
        else
        {
            EmitLane(emitter, "dm2q_local_store(s, " + at + ", " + Uint(bytes) + ", " + ReadRegister(instr.src[0].num + component, half) + ");");
        }
    }
}

static U32 LocalAtomicCode(Op op)
{
    switch (op)
    {
        case Op::AtomicAdd: return 0u;
        case Op::AtomicSub: return 1u;
        case Op::AtomicXchg: return 2u;
        case Op::AtomicInc: return 3u;
        case Op::AtomicDec: return 4u;
        case Op::AtomicCmpxchg: return 5u;
        case Op::AtomicMin: return 6u;
        case Op::AtomicMax: return 7u;
        case Op::AtomicAnd: return 8u;
        case Op::AtomicOr: return 9u;
        default: return 10u;
    }
}

static void EmitLocalAtomic(Emitter& emitter, U32 pc, const Instr& instr)
{
    if (!Compute(emitter))
    {
        OutsideCompute(emitter, pc, "translator: local atomic outside compute");
        return;
    }

    const bool pair = instr.op == Op::AtomicCmpxchg && instr.src[1].kind == SrcKind::Gpr;
    const bool signedType = instr.type == Ir3Isa::TYPE_S32 || instr.type == Ir3Isa::TYPE_S16;
    const std::string compare = pair ? "dm2q_read_full(s, " + Uint(instr.src[1].num + 1u) + ")" : "0u";

    EmitLane(emitter, "dm2q_write_full(s, " + Uint(instr.dst.num) + ", dm2q_local_atomic(s, " + Uint(LocalAtomicCode(instr.op)) + ", " +
                          (signedType ? "true" : "false") + ", int(" + Cat6Value(instr.src[0]) + "), " + Cat6Value(instr.src[1]) + ", " + compare +
                          "));");
}

static void EmitShuffle(Emitter& emitter, U32 pc, const Instr& instr)
{
    if (!Compute(emitter))
    {
        OutsideCompute(emitter, pc, "translator: shuffle outside compute");
        return;
    }

    const bool half = Ir3Isa::TypeIsHalf(instr.type);
    std::string source;

    switch (instr.shflMode)
    {
        case 1u: source = "int(lane ^ dm2qDelta)"; break;
        case 2u: source = "int(lane) - int(dm2qDelta)"; break;
        case 3u: source = "int(lane) + int(dm2qDelta)"; break;
        case 6u: source = "int((lane + s.laneCount - (dm2qDelta % s.laneCount)) % s.laneCount)"; break;
        case 7u: source = "int((lane + dm2qDelta) % s.laneCount)"; break;
        default:
            Reject(emitter, pc, "translator: invalid shuffle mode");
            return;
    }

    Line(emitter, ("uint dm2qDelta = " + Cat6Value(instr.src[1]) + ";").c_str());
    Line(emitter, ("int dm2qSource = " + source + ";").c_str());
    Line(emitter, "uint dm2qFrom = (dm2qSource >= 0 && dm2qSource < int(s.laneCount)) ? uint(dm2qSource) : lane;");
    Line(emitter, ("uint dm2qShuffled = dm2q_wave_exchange(s, " + ReadRegister(instr.src[0].num, half) + ", dm2qFrom);").c_str());
    EmitLane(emitter, WriteRegister(instr.dst.num, half, "dm2qShuffled"));
}

static void EmitMoveMask(Emitter& emitter, U32 pc, const Instr& instr)
{
    if (!Compute(emitter))
    {
        OutsideCompute(emitter, pc, "translator: movmsk outside compute");
        return;
    }

    for (U32 index = 0; index <= instr.repeat; ++index)
    {
        const std::string word = index == 0u ? "s.activeLo" : (index == 1u ? "s.activeHi" : "0u");

        EmitLane(emitter, "dm2q_write_full(s, " + Uint(instr.dst.num + index) + ", " + word + ");");
    }
}

static void EmitBroadcast(Emitter& emitter, U32 pc, const Instr& instr)
{
    if (!Compute(emitter))
    {
        OutsideCompute(emitter, pc, "translator: broadcast outside compute");
        return;
    }

    const bool srcHalf = !instr.full;
    const bool dstHalf = Ir3Isa::TypeIsHalf(instr.type);
    const U32 cluster = std::max<U32>(instr.clusterSize, 2u);
    const U32 half = cluster / 2u;

    Line(emitter, ("uint dm2qFirstOfCluster = (lane / " + Uint(cluster) + ") * " + Uint(cluster) + ";").c_str());
    Line(emitter, "uint dm2qSourceLane = 0xffffffffu;");
    Line(emitter, ("for (uint dm2qOffset = " + Uint(half) + "; dm2qOffset > 0u; --dm2qOffset)").c_str());
    Line(emitter, "{");
    Line(emitter, "    uint dm2qCandidate = dm2qFirstOfCluster + dm2qOffset - 1u;");
    Line(emitter, "    if (dm2qCandidate < s.laneCount && dm2q_mask_bit(s.execLo, s.execHi, dm2qCandidate)) { dm2qSourceLane = dm2qCandidate; break; }");
    Line(emitter, "}");
    Line(emitter, ("bool dm2qReceiver = dm2qSourceLane != 0xffffffffu && lane >= dm2qFirstOfCluster + " + Uint(half) + ";").c_str());

    for (U32 component = 0; component < 4u; ++component)
    {
        if ((instr.wrmask & (1u << component)) == 0u) continue;

        const std::string value = "dm2qBroadcast" + Uint(component);

        Line(emitter, ("uint " + value + " = dm2q_wave_exchange(s, " + ReadRegister(instr.src[0].num + component, srcHalf) +
                       ", dm2qSourceLane != 0xffffffffu ? dm2qSourceLane : lane);")
                          .c_str());
        EmitLane(emitter, "if (dm2qReceiver) " + WriteRegister(instr.dst.num + component, dstHalf, value));
    }
}

static U32 ImageAtomicCode(Op op)
{
    switch (op)
    {
        case Op::AtomicBAdd: return 0u;
        case Op::AtomicBSub: return 1u;
        case Op::AtomicBXchg: return 2u;
        case Op::AtomicBCmpxchg: return 5u;
        case Op::AtomicBMin: return 6u;
        case Op::AtomicBMax: return 7u;
        case Op::AtomicBAnd: return 8u;
        case Op::AtomicBOr: return 9u;
        default: return 10u;
    }
}

static void EmitImage(Emitter& emitter, U32 pc, const Instr& instr)
{
    U32 slot = 0u;

    if (!Compute(emitter))
    {
        OutsideCompute(emitter, pc, "translator: image access outside compute");
        return;
    }

    if (!Ir3Msl::FindImage(emitter.bindings, *emitter.program, pc, slot))
    {
        Reject(emitter, pc, "translator: indirect or unbindable image instruction");
        return;
    }

    const Op op = instr.op;
    const bool half = Ir3Isa::TypeIsHalf(instr.type);
    const std::string image = Uint(slot);

    if (op == Op::ResinfoB)
    {
        Line(emitter, ("uint3 dm2qInfo = dm2q_image_info(s, " + image + ");").c_str());

        for (U32 component = 0; component < 3u; ++component)
        {
            EmitLane(emitter, "dm2q_write_full(s, " + Uint(instr.dst.num + component) + ", dm2qInfo[" + Uint(component) + "]);");
        }

        return;
    }

    std::string coords = "uint4(";

    for (U32 axis = 0; axis < 4u; ++axis)
    {
        std::string value = axis < instr.dim ? "dm2q_read_full(s, " + Uint(instr.src[1].num + axis) + ")" : "0u";

        if (axis == 0u && instr.hasOffset) value += " + " + Uint(static_cast<U32>(instr.offset));

        coords += (axis == 0u ? "" : ", ") + value;
    }

    coords += ")";

    const std::string typed = instr.typed ? "true" : "false";
    const std::string common = image + ", " + typed + ", " + Uint(instr.type) + ", " + Uint(instr.dim) + ", " + coords;

    if (op == Op::LdibB)
    {
        Line(emitter, "uint4 dm2qLoaded = uint4(0u);");
        EmitLane(emitter, "dm2qLoaded = dm2q_image_load(s, " + common + ", " + Uint(instr.typeSize) + ");");

        for (U32 component = 0; component < instr.typeSize && component < 4u; ++component)
        {
            EmitLane(emitter, WriteRegister(instr.src[0].num + component, half, "dm2qLoaded[" + Uint(component) + "]"));
        }

        return;
    }

    if (op == Op::StibB)
    {
        std::string values = "uint4(";

        for (U32 component = 0; component < 4u; ++component)
        {
            const std::string value = component < instr.typeSize ? ReadRegister(instr.src[0].num + component, half) : "0u";

            values += (component == 0u ? "" : ", ") + value;
        }

        values += ")";
        EmitLane(emitter, "dm2q_image_store(s, " + common + ", " + Uint(instr.typeSize) + ", " + values + ");");

        return;
    }

    if (instr.type == ATOMIC_TYPE_U64)
    {
        Reject(emitter, pc, "translator: 64-bit image atomic");
        return;
    }

    const std::string operands = "dm2q_read_full(s, " + Uint(instr.src[0].num + 1u) + "), dm2q_read_full(s, " + Uint(instr.src[0].num + 2u) + ")";

    EmitLane(emitter, "dm2q_write_full(s, " + Uint(instr.src[0].num) + ", dm2q_image_atomic(s, " + common + ", " + Uint(ImageAtomicCode(op)) +
                          ", " + operands + "));");
}

static bool EmitInstruction(Emitter& emitter, U32 pc, const Inst& inst, const Instr& instr)
{
    const Op op = static_cast<Op>(inst.exec);

    switch (op)
    {
        case Op::Invalid:
            Reject(emitter, pc, inst.reason != nullptr ? inst.reason : "translator: invalid instruction");
            return false;
        case Op::Shpe:
            if (emitter.options == nullptr || !emitter.options->preambleOnly) return false;

            Line(emitter, "if (active) tstate = 1u;");
            return true;
        case Op::Bar:
        case Op::Fence:
            if (Compute(emitter)) Line(emitter, "threadgroup_barrier(mem_flags::mem_threadgroup | mem_flags::mem_device);");
            return false;
        case Op::Nop:
        case Op::Tcinv:
        case Op::Sleep:
        case Op::Icinv:
        case Op::Dccln:
        case Op::Dcinv:
        case Op::Dcflu:
        case Op::Ccinv:
        case Op::Lock:
        case Op::Unlock:
            return false;
        case Op::Ldl:
        case Op::Stl:
        case Op::Ldlw:
        case Op::Stlw:
        case Op::Ldp:
        case Op::Stp:
            EmitLocalMemory(emitter, pc, instr);
            return false;
        case Op::AtomicAdd:
        case Op::AtomicSub:
        case Op::AtomicXchg:
        case Op::AtomicInc:
        case Op::AtomicDec:
        case Op::AtomicCmpxchg:
        case Op::AtomicMin:
        case Op::AtomicMax:
        case Op::AtomicAnd:
        case Op::AtomicOr:
        case Op::AtomicXor:
            EmitLocalAtomic(emitter, pc, instr);
            return false;
        case Op::LdibB:
        case Op::StibB:
        case Op::ResinfoB:
        case Op::AtomicBAdd:
        case Op::AtomicBSub:
        case Op::AtomicBXchg:
        case Op::AtomicBCmpxchg:
        case Op::AtomicBMin:
        case Op::AtomicBMax:
        case Op::AtomicBAnd:
        case Op::AtomicBOr:
        case Op::AtomicBXor:
            EmitImage(emitter, pc, instr);
            return false;
        case Op::Shfl:
            EmitShuffle(emitter, pc, instr);
            return false;
        case Op::Movmsk:
            EmitMoveMask(emitter, pc, instr);
            return false;
        case Op::BrcstActive:
            EmitBroadcast(emitter, pc, instr);
            return false;
        case Op::Getlast:
        case Op::Jump:
        case Op::Br:
        case Op::Brao:
        case Op::Braa:
        case Op::Bany:
        case Op::Ball:
        case Op::Brac:
        case Op::Getone:
        case Op::Shps:
        case Op::Kill:
        case Op::End:
        case Op::Predt:
        case Op::Predf:
        case Op::Prede:
            return EmitFlow(emitter, pc, inst, instr);
        case Op::MovImmed:
        case Op::MovConst:
        case Op::MovGpr:
        case Op::MovRelgpr:
        case Op::MovRelconst:
            EmitMov(emitter, pc, inst);
            return false;
        case Op::Swz:
        case Op::Gat:
        case Op::Sct:
            EmitParallelMov(emitter, pc, inst, instr);
            return false;
        case Op::Rcp:
        case Op::Rsq:
        case Op::Log2:
        case Op::Exp2:
        case Op::Sin:
        case Op::Cos:
        case Op::Sqrt:
        case Op::Hrsq:
        case Op::Hlog2:
        case Op::Hexp2:
            EmitCat4(emitter, pc, inst);
            return false;
        case Op::Stc:
            EmitStc(emitter, pc, instr);
            return false;
        case Op::Ldc:
        case Op::LdcK:
            EmitLdc(emitter, pc, instr);
            return false;
        case Op::Getfiberid:
            EmitLane(emitter, "dm2q_write_full(s, " + Uint(instr.dst.num) + ", lane);");
            return false;
        case Op::Alias:
            EmitAlias(emitter, pc, instr);
            return false;
        case Op::Dsx:
        case Op::Dsy:
        case Op::Dsxpp1:
        case Op::Dsypp1:
        case Op::QuadShuffleBrcst:
        case Op::QuadShuffleHoriz:
        case Op::QuadShuffleVert:
        case Op::QuadShuffleDiag:
            EmitQuad(emitter, pc, instr);
            ResetAliases(emitter);
            return false;
        default:
            if (instr.cat == 2)
            {
                EmitCat2(emitter, pc, inst);
                return false;
            }
            if (instr.cat == 3)
            {
                EmitCat3(emitter, pc, inst);
                return false;
            }
            if (instr.cat == 5)
            {
                EmitSample(emitter, pc, instr);
                return false;
            }
            Reject(emitter, pc, inst.reason != nullptr ? inst.reason : "translator: unsupported instruction");
            return false;
    }
}

const char* Ir3Msl::Runtime()
{
    return RUNTIME;
}

const char* Ir3Msl::TestEnvironment()
{
    return TEST_ENVIRONMENT;
}

Types::U32 Ir3Msl::TestHash(Types::U32 value)
{
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    value ^= value >> 16;

    return value;
}

Types::U32 Ir3Msl::TestHash2(Types::U32 first, Types::U32 second)
{
    return Ir3Msl::TestHash(first * 0x9e3779b1u + second + 0x632be5abu);
}

static bool IsFlow(const Inst& inst)
{
    switch (static_cast<Op>(inst.exec))
    {
        case Op::Jump:
        case Op::Br:
        case Op::Brao:
        case Op::Braa:
        case Op::Bany:
        case Op::Ball:
        case Op::Brac:
        case Op::Getone:
        case Op::Getlast:
        case Op::Shps:
        case Op::Kill:
        case Op::End:
        case Op::Predt:
        case Op::Predf:
        case Op::Prede:
            return true;
        default:
            return false;
    }
}

static std::vector<bool> BlockLeaders(const Program& program, U32 count)
{
    std::vector<bool> leaders(count + 1u, false);

    leaders[0] = true;
    leaders[count] = true;

    for (U32 pc = 0; pc < count; ++pc)
    {
        const Inst& inst = program.code[pc];

        if (!IsFlow(inst)) continue;

        leaders[pc + 1u] = true;

        if (inst.target < count) leaders[inst.target] = true;
    }

    return leaders;
}

static void EmitCases(Emitter& emitter, const Program& program, U32 count)
{
    const std::vector<bool> leaders = BlockLeaders(program, count);
    U32 pc = 0;

    while (pc < count)
    {
        Line(emitter, ("    case " + Uint(pc) + ":").c_str());
        Line(emitter, "    {");

        bool flow = false;

        do
        {
            Line(emitter, "{");
            flow = EmitInstruction(emitter, pc, program.code[pc], program.decoded[pc]);
            Line(emitter, "}");
            ++pc;
        } while (!flow && !leaders[pc]);

        if (!flow) Line(emitter, ("if (active) tpc = " + Uint(pc) + ";").c_str());

        Line(emitter, "        break;");
        Line(emitter, "    }");
    }
}

static U32 PrivateOperand(const Src& operand, bool mergedRegs)
{
    if (operand.kind == SrcKind::RelGpr) return SHARED_FIRST;
    if (operand.kind != SrcKind::Gpr) return 0u;

    const U32 gpr = operand.num >> 2;

    if (gpr == Ir3Isa::REG_P0 || gpr == Ir3Isa::REG_A0) return 0u;

    const U32 component = operand.half ? (mergedRegs ? operand.num / 2u : 0u) : operand.num;

    return component < SHARED_FIRST ? component + 1u : 0u;
}

static U32 PrivateComponents(const Program& program)
{
    U32 used = 0u;

    for (const Instr& instr : program.decoded)
    {
        U32 instrUsed = PrivateOperand(instr.dst, program.mergedRegs);

        for (const Src& destination : instr.dsts) instrUsed = std::max(instrUsed, PrivateOperand(destination, program.mergedRegs));
        for (const Src& source : instr.src) instrUsed = std::max(instrUsed, PrivateOperand(source, program.mergedRegs));

        if (instrUsed != 0u) used = std::max(used, instrUsed + instr.repeat);
    }

    return std::max(std::min(used + PRIVATE_SLACK, SHARED_FIRST), 1u);
}

static bool FinishTranslation(Emitter& emitter, const Program& program, const Ir3Msl::Options& options, Ir3Msl::Output& output)
{
    output.source = emitter.body;
    output.name = options.name != nullptr ? options.name : "shader";
    output.fullComponents = program.fullComponents;
    output.privateComponents = PrivateComponents(program);
    output.halfComponents = program.mergedRegs ? 0u : HALF_LIMIT;
    output.mergedRegs = program.mergedRegs;
    output.branches = emitter.branches;
    output.predication = emitter.predication;
    output.aliases = emitter.aliases;
    output.simdWaves = emitter.simdWaves;
    output.firstUnsupported = emitter.firstUnsupported;
    output.unsupportedReason = emitter.unsupportedReason;

    return emitter.firstUnsupported == 0xffffffffu;
}

static bool SamplesTexture(const Instr& instr)
{
    return instr.cat == 5 && (instr.op == Op::Sam || instr.op == Op::Samb || instr.op == Op::Saml || instr.op == Op::Isam || instr.op == Op::Gather4r ||
                              instr.op == Op::Gather4g || instr.op == Op::Gather4b || instr.op == Op::Gather4a);
}

static bool BindlessImmediate(const Instr& instr)
{
    return instr.s2enBindless && instr.bindless && instr.descMode == DESC_MODE_BINDLESS_IMM;
}

static bool TakeSlot(U32& used, U32& slot)
{
    for (slot = 0u; slot < Ir3Msl::BINDING_SLOTS; ++slot)
    {
        if (((used >> slot) & 1u) != 0u) continue;

        used |= 1u << slot;

        return true;
    }

    return false;
}

static bool OverlapsFull(const Src& dst, U32 width, U32 component)
{
    if (dst.kind == SrcKind::RelGpr) return true;
    if (dst.kind != SrcKind::Gpr) return false;

    const U32 first = dst.half ? dst.num / 2u : dst.num;
    const U32 count = dst.half ? (width + 1u) / 2u + 1u : width;

    return component >= first && component < first + count;
}

static bool WritesFull(const Instr& instr, U32 component)
{
    if (instr.cat == 5 && instr.dst.kind == SrcKind::Gpr)
    {
        for (U32 bit = 0; bit < 4u; ++bit)
        {
            if (((instr.wrmask >> bit) & 1u) == 0u) continue;

            const U32 written = instr.dst.num + bit;

            if ((instr.dst.half ? written / 2u : written) == component) return true;
        }

        return false;
    }

    const U32 width = instr.cat == 6 ? 8u : static_cast<U32>(instr.repeat) + 1u;

    if (OverlapsFull(instr.dst, width, component)) return true;

    for (const Src& dst : instr.dsts)
    {
        if (OverlapsFull(dst, width, component)) return true;
    }

    return false;
}

static bool ImmediateBefore(const Ir3::Program& program, U32 pc, U32 component, U32& value)
{
    for (U32 at = pc; at-- > 0u;)
    {
        const Instr& instr = program.decoded[at];

        if (instr.cat == 0 && instr.op != Op::Nop) return false;

        const bool plainImmediate = instr.op == Op::MovImmed && instr.dst.kind == SrcKind::Gpr && !instr.dst.half && instr.repeat == 0u &&
                                    instr.srcType == instr.dstType && !Ir3Isa::TypeIsHalf(instr.dstType) && instr.src[0].kind == SrcKind::Immed;

        if (plainImmediate && instr.dst.num == component)
        {
            value = instr.src[0].imm;

            return true;
        }

        if (WritesFull(instr, component) || instr.jp) return false;
    }

    return false;
}

static bool ResolvedImage(const Ir3::Program& program, U32 pc, U32& index)
{
    const Instr& instr = program.decoded[pc];
    const Src& source = instr.op == Op::ResinfoB ? instr.src[0] : instr.src[2];

    if (source.kind == SrcKind::Immed)
    {
        index = source.imm;

        return true;
    }

    if (source.kind != SrcKind::Gpr || source.half) return false;

    return ImmediateBefore(program, pc, source.num, index);
}

static bool A1Before(const Ir3::Program& program, U32 pc, U32& value)
{
    for (U32 at = pc; at-- > 0u;)
    {
        const Instr& instr = program.decoded[at];

        if (instr.cat == 0 && instr.op != Op::Nop) return false;
        if (!instr.isMova1) continue;
        if (instr.src[0].kind != SrcKind::Immed) return false;

        value = instr.src[0].imm & 0xFFFFu;

        return true;
    }

    return false;
}

static bool ResolvedTexture(const Ir3::Program& program, U32 pc, U32& texture, U32& sampler, U32& samplerBase)
{
    const Instr& instr = program.decoded[pc];
    U32 a1 = 0u;

    samplerBase = instr.base;

    if (BindlessImmediate(instr))
    {
        texture = instr.tex;
        sampler = instr.samp;

        return true;
    }

    if (instr.s2enBindless && instr.bindless && instr.descMode == DESC_MODE_BINDLESS_A1_IMM && instr.gen >= 7u)
    {
        texture = instr.tex;
        sampler = 0u;

        if (instr.op == Op::Isam) return true;
        if (!A1Before(program, pc, a1)) return false;

        sampler = a1 >> BINDLESS_A1_INDEX_SHIFT;
        samplerBase = a1 & BINDLESS_A1_BASE_MASK;

        return true;
    }

    if (!instr.s2enBindless || !instr.bindless) return false;

    const bool a1Mode = instr.descMode == DESC_MODE_BINDLESS_A1_UNIFORM || instr.descMode == DESC_MODE_BINDLESS_A1_NONUNIFORM;

    if (instr.descMode != DESC_MODE_BINDLESS_UNIFORM && !a1Mode) return false;
    if (instr.src[2].kind != SrcKind::Gpr || instr.src[2].half) return false;
    if (a1Mode)
    {
        if (!A1Before(program, pc, a1)) return false;

        samplerBase = a1 & BINDLESS_A1_BASE_MASK;
    }

    return ImmediateBefore(program, pc, instr.src[2].num, texture) && ImmediateBefore(program, pc, instr.src[2].num + 1u, sampler);
}

const Ir3Msl::Binding* Ir3Msl::FindBinding(const Bindings& bindings, const Ir3::Program& program, Types::U32 pc)
{
    U32 texture = 0u;
    U32 sampler = 0u;
    U32 samplerBase = 0u;

    if (!ResolvedTexture(program, pc, texture, sampler, samplerBase)) return nullptr;

    const Instr& instr = program.decoded[pc];

    for (U32 index = 0; index < bindings.count; ++index)
    {
        const Binding& binding = bindings.entries[index];

        if (binding.base == instr.base && binding.samplerBase == samplerBase && binding.texture == texture && binding.sampler == sampler) return &binding;
    }

    return nullptr;
}

bool Ir3Msl::AssignBindings(const Program& program, Bindings& bindings)
{
    bindings = {};

    for (const Instr& instr : program.decoded)
    {
        if (!SamplesTexture(instr) || instr.s2enBindless) continue;
        if (instr.tex < BINDING_SLOTS) bindings.usedTextures |= 1u << instr.tex;
        if (instr.samp < BINDING_SLOTS) bindings.usedSamplers |= 1u << instr.samp;
    }

    for (U32 pc = 0; pc < program.decoded.size(); ++pc)
    {
        const Instr& instr = program.decoded[pc];
        U32 texture = 0u;
        U32 sampler = 0u;
        U32 samplerBase = 0u;

        if (!SamplesTexture(instr) || !ResolvedTexture(program, pc, texture, sampler, samplerBase) || FindBinding(bindings, program, pc) != nullptr)
        {
            continue;
        }

        if (bindings.count == BINDING_SLOTS) return false;

        Binding& binding = bindings.entries[bindings.count];

        binding.base = instr.base;
        binding.samplerBase = samplerBase;
        binding.texture = texture;
        binding.sampler = sampler;

        if (!TakeSlot(bindings.usedTextures, binding.textureSlot) || !TakeSlot(bindings.usedSamplers, binding.samplerSlot)) return false;

        ++bindings.count;
    }

    for (const Instr& instr : program.decoded)
    {
        if ((instr.op != Op::Ldc && instr.op != Op::LdcK) || instr.src[1].kind != SrcKind::Immed) continue;

        Types::U32 slot = 0u;

        if (FindUbo(bindings, instr, slot)) continue;
        if (bindings.uboCount == UBO_SLOTS) return false;

        UboBinding& ubo = bindings.ubos[bindings.uboCount];

        ubo.bindless = instr.bindless;
        ubo.base = instr.base;
        ubo.index = instr.src[1].imm;
        ++bindings.uboCount;
    }

    for (U32 pc = 0; pc < program.decoded.size(); ++pc)
    {
        const Instr& instr = program.decoded[pc];
        U32 index = 0u;
        U32 slot = 0u;

        if (!IsImageOp(instr.op) || !ResolvedImage(program, pc, index) || FindImage(bindings, program, pc, slot)) continue;
        if (bindings.imageCount == IMAGE_SLOTS) return false;

        ImageBinding& image = bindings.images[bindings.imageCount];

        image.bindless = instr.bindless;
        image.base = instr.base;
        image.index = index;
        ++bindings.imageCount;
    }

    return true;
}

bool Ir3Msl::IsImageOp(Op op)
{
    switch (op)
    {
        case Op::LdibB:
        case Op::StibB:
        case Op::ResinfoB:
        case Op::AtomicBAdd:
        case Op::AtomicBSub:
        case Op::AtomicBXchg:
        case Op::AtomicBCmpxchg:
        case Op::AtomicBMin:
        case Op::AtomicBMax:
        case Op::AtomicBAnd:
        case Op::AtomicBOr:
        case Op::AtomicBXor:
            return true;
        default:
            return false;
    }
}

bool Ir3Msl::FindImage(const Bindings& bindings, const Program& program, Types::U32 pc, Types::U32& slot)
{
    const Instr& instr = program.decoded[pc];
    U32 index = 0u;

    if (!ResolvedImage(program, pc, index)) return false;

    for (Types::U32 entry = 0; entry < bindings.imageCount; ++entry)
    {
        const ImageBinding& image = bindings.images[entry];

        if (image.bindless != instr.bindless || image.base != instr.base || image.index != index) continue;

        slot = entry;

        return true;
    }

    return false;
}

bool Ir3Msl::FindUbo(const Bindings& bindings, const Instr& instr, Types::U32& slot)
{
    if (instr.src[1].kind != SrcKind::Immed) return false;

    for (Types::U32 index = 0; index < bindings.uboCount; ++index)
    {
        const UboBinding& ubo = bindings.ubos[index];

        if (ubo.bindless != instr.bindless || ubo.base != instr.base || ubo.index != instr.src[1].imm) continue;

        slot = index;

        return true;
    }

    return false;
}

struct LoopRegion
{
    U32 header;
    U32 latch;
};

static bool BranchTarget(const Inst& inst, U32 count, U32& target)
{
    if (!IsFlow(inst) || inst.target >= count) return false;

    target = inst.target;

    return true;
}

static bool StructuredLoops(const Program& program, U32 count, std::vector<LoopRegion>& loops)
{
    loops.clear();

    for (U32 pc = 0; pc < count; ++pc)
    {
        U32 target = 0u;

        if (!BranchTarget(program.code[pc], count, target) || target > pc) continue;

        bool merged = false;

        for (LoopRegion& loop : loops)
        {
            if (loop.header != target) continue;

            loop.latch = std::max(loop.latch, pc);
            merged = true;
        }

        if (!merged) loops.push_back(LoopRegion{ target, pc });
    }

    for (const LoopRegion& first : loops)
    {
        for (const LoopRegion& second : loops)
        {
            const bool disjoint = first.latch < second.header || second.latch < first.header;
            const bool nested = (first.header <= second.header && second.latch <= first.latch) ||
                                (second.header <= first.header && first.latch <= second.latch);

            if (!disjoint && !nested) return false;
        }
    }

    for (U32 pc = 0; pc < count; ++pc)
    {
        U32 target = 0u;

        if (!BranchTarget(program.code[pc], count, target)) continue;

        for (const LoopRegion& loop : loops)
        {
            const bool sourceInside = pc >= loop.header && pc <= loop.latch;
            const bool targetInside = target >= loop.header && target <= loop.latch;

            if (!sourceInside && targetInside && target != loop.header) return false;
            if (target < pc && !(target == loop.header && sourceInside) && targetInside) return false;
        }

        if (target <= pc)
        {
            bool closes = false;

            for (const LoopRegion& loop : loops) closes = closes || (loop.header == target && pc <= loop.latch);

            if (!closes) return false;
        }
    }

    return true;
}

static void EmitStructuredRange(Emitter& emitter, const Program& program, const std::vector<bool>& leaders, const std::vector<LoopRegion>& loops,
                                U32 begin, U32 end, U32 skipHeader, U32& loopId)
{
    U32 pc = begin;

    while (pc < end)
    {
        const LoopRegion* outer = nullptr;

        for (const LoopRegion& loop : loops)
        {
            if (loop.header != pc || pc == skipHeader || loop.latch >= end) continue;
            if (outer == nullptr || loop.latch > outer->latch) outer = &loop;
        }

        if (outer != nullptr)
        {
            const std::string guard = "dm2qLoop" + std::to_string(loopId++);

            Line(emitter, ("for (uint " + guard + " = 0u; " + guard + " < DM2Q_BLOCK_LIMIT; ++" + guard + ")").c_str());
            Line(emitter, "{");
            Line(emitter, ("if (!simd_any(tstate == 0u && tpc >= " + Uint(outer->header) + " && tpc <= " + Uint(outer->latch) + ")) break;").c_str());
            EmitStructuredRange(emitter, program, leaders, loops, outer->header, outer->latch + 1u, outer->header, loopId);
            Line(emitter, "}");

            pc = outer->latch + 1u;

            continue;
        }

        const std::string start = Uint(pc);

        Line(emitter, ("if (simd_any(tstate == 0u && tpc == " + start + "))").c_str());
        Line(emitter, "{");
        Line(emitter, ("bool active = tstate == 0u && tpc == " + start + ";").c_str());
        Line(emitter, "bool exec = active;");
        Line(emitter, "if (s.predMode == 1u) exec = active && (s.predMask != 0u);");
        Line(emitter, "if (s.predMode == 2u) exec = active && (s.predMask == 0u);");
        Line(emitter, "uint dm2qFirst = simd_min(exec ? lane : 0xffffffffu);");
        Line(emitter, "if (dm2qFirst == 0xffffffffu) dm2qFirst = simd_min(active ? lane : 0xffffffffu);");
        Line(emitter, "s.firstLane = dm2qFirst;");

        bool flow = false;

        do
        {
            Line(emitter, "{");
            flow = EmitInstruction(emitter, pc, program.code[pc], program.decoded[pc]);
            Line(emitter, "}");
            ++pc;
        } while (!flow && pc < end && !leaders[pc]);

        if (!flow) Line(emitter, ("if (active) tpc = " + Uint(pc) + ";").c_str());

        Line(emitter, "}");
    }
}

static bool WaveScoped(const Program& program)
{
    bool preamble = false;

    for (const Instr& instr : program.decoded) preamble = preamble || instr.op == Op::Shps;

    for (const Instr& instr : program.decoded)
    {
        switch (instr.op)
        {
            case Op::Shpe:
                preamble = false;
                break;
            case Op::Getone:
                if (!preamble) return true;
                break;
            case Op::Bar:
            case Op::Fence:
            case Op::Bany:
            case Op::Ball:
            case Op::Getlast:
            case Op::Shfl:
            case Op::Movmsk:
            case Op::BrcstActive:
                return true;
            default:
                break;
        }
    }

    return false;
}

bool Ir3Msl::Translate(const Program& program, const Options& options, Output& output)
{
    Emitter emitter;
    emitter.program = &program;
    emitter.options = &options;
    emitter.branches = false;
    emitter.predication = false;
    emitter.aliases = false;
    emitter.simdWaves = false;
    emitter.repeatStart = 0u;
    emitter.repeatCount = 0u;
    emitter.latched = nullptr;
    emitter.firstUnsupported = 0xffffffffu;
    emitter.unsupportedReason = nullptr;

    if (!AssignBindings(program, emitter.bindings)) emitter.bindings.count = 0u;

    const U32 count = static_cast<U32>(program.code.size());
    std::vector<LoopRegion> loops;

    const bool simdCompute = options.compute && !WaveScoped(program);

    if ((options.fragment || simdCompute) && StructuredLoops(program, count, loops))
    {
        const std::vector<bool> leaders = BlockLeaders(program, count);
        U32 loopId = 0u;

        emitter.simdWaves = options.compute;
        EmitStructuredRange(emitter, program, leaders, loops, 0u, count, count, loopId);
        Line(emitter, "if (tstate == 0u) tstate = 1u;");
        Line(emitter, "if (simd_any(s.status != 0u)) dm2q_report(s, tpc);");

        return FinishTranslation(emitter, program, options, output);
    }

    if (simdCompute)
    {
        emitter.simdWaves = true;
        Line(emitter, "s.firstLane = lane;");
        Line(emitter, "for (uint guard = 0u; guard < DM2Q_BLOCK_LIMIT; ++guard)");
        Line(emitter, "{");
        Line(emitter, "    if (tstate != 0u) break;");
        Line(emitter, "    uint execpc = tpc;");
        Line(emitter, "    bool active = true;");
        Line(emitter, "    bool exec = active;");
        Line(emitter, "    if (s.predMode == 1u) exec = s.predMask != 0u;");
        Line(emitter, "    if (s.predMode == 2u) exec = s.predMask == 0u;");
        Line(emitter, "    switch (execpc)");
        Line(emitter, "    {");
        EmitCases(emitter, program, count);
        Line(emitter, "    default: tstate = 1u; break;");
        Line(emitter, "    }");
        Line(emitter, "    if (s.status != 0u) { dm2q_report(s, execpc); break; }");
        Line(emitter, "}");

        return FinishTranslation(emitter, program, options, output);
    }

    if (options.fragment)
    {
        Line(emitter, "for (uint guard = 0u; guard < DM2Q_BLOCK_LIMIT; ++guard)");
        Line(emitter, "{");
        Line(emitter, "    bool running = tstate == 0u;");
        Line(emitter, "    uint execpc = simd_min(running ? tpc : 0xffffffffu);");
        Line(emitter, "    if (execpc == 0xffffffffu) break;");
        Line(emitter, "    bool active = running && (tpc == execpc);");
        Line(emitter, "    bool exec = active;");
        Line(emitter, "    if (s.predMode == 1u) exec = active && (s.predMask != 0u);");
        Line(emitter, "    if (s.predMode == 2u) exec = active && (s.predMask == 0u);");
        Line(emitter, "    uint dm2qFirst = simd_min(exec ? lane : 0xffffffffu);");
        Line(emitter, "    if (dm2qFirst == 0xffffffffu) dm2qFirst = simd_min(active ? lane : 0xffffffffu);");
        Line(emitter, "    s.firstLane = dm2qFirst;");
        Line(emitter, "    switch (execpc)");
        Line(emitter, "    {");
        EmitCases(emitter, program, count);
        Line(emitter, "    default: if (active) tstate = 1u; break;");
        Line(emitter, "    }");
        Line(emitter, "    if (simd_any(s.status != 0u)) { dm2q_report(s, execpc); break; }");
        Line(emitter, "}");

        return FinishTranslation(emitter, program, options, output);
    }

    if (options.compute)
    {
        Line(emitter, "for (uint guard = 0u; guard < DM2Q_BLOCK_LIMIT; ++guard)");
        Line(emitter, "{");
        Line(emitter, "    bool running = tstate == 0u;");
        Line(emitter, "    uint mine = simd_min(running ? tpc : 0xffffffffu);");
        Line(emitter, "    bool failing = simd_any(s.status != 0u);");
        Line(emitter, "    if (s.simdLane == 0u) { dm2qSchedule[s.simdIndex] = mine; dm2qFailure[s.simdIndex] = failing ? 1u : 0u; }");
        Line(emitter, "    threadgroup_barrier(mem_flags::mem_threadgroup);");
        Line(emitter, "    uint execpc = 0xffffffffu;");
        Line(emitter, "    bool failed = false;");
        Line(emitter, "    for (uint dm2qI = 0u; dm2qI < s.simdCount; ++dm2qI) { execpc = min(execpc, dm2qSchedule[dm2qI]); failed = failed || dm2qFailure[dm2qI] != 0u; }");
        Line(emitter, "    if (failed) { if (s.status != 0u) dm2q_report(s, tpc); break; }");
        Line(emitter, "    if (execpc == 0xffffffffu) break;");
        Line(emitter, "    bool active = running && (tpc == execpc);");
        Line(emitter, "    bool exec = active;");
        Line(emitter, "    if (s.predMode == 1u) exec = active && (s.predMask != 0u);");
        Line(emitter, "    if (s.predMode == 2u) exec = active && (s.predMask == 0u);");
        Line(emitter, "    dm2q_wave_masks(s, active, exec);");
        Line(emitter, "    uint dm2qFirst = dm2q_first_bit(s.execLo, s.execHi);");
        Line(emitter, "    s.firstLane = dm2qFirst != 0xffffffffu ? dm2qFirst : dm2q_first_bit(s.activeLo, s.activeHi);");
        Line(emitter, "    switch (execpc)");
        Line(emitter, "    {");
        EmitCases(emitter, program, count);
        Line(emitter, "    default: if (active) tstate = 1u; break;");
        Line(emitter, "    }");
        Line(emitter, "}");

        return FinishTranslation(emitter, program, options, output);
    }

    Line(emitter, ("threadgroup uint dm2qPcShared[" + Uint(Ir3::MAX_LANES) + "];").c_str());
    Line(emitter, "for (uint guard = 0u; guard < DM2Q_BLOCK_LIMIT; ++guard)");
    Line(emitter, "{");
    Line(emitter, "    bool running = tstate == 0u;");
    Line(emitter, "    uint mypc = running ? tpc : 0xffffffffu;");
    Line(emitter, "    dm2qPcShared[lane] = mypc;");
    Line(emitter, "    threadgroup_barrier(mem_flags::mem_threadgroup);");
    Line(emitter, "    uint execpc = 0xffffffffu;");
    Line(emitter, "    for (uint dm2qI = 0u; dm2qI < s.laneCount; ++dm2qI) execpc = min(execpc, dm2qPcShared[dm2qI]);");
    Line(emitter, "    threadgroup_barrier(mem_flags::mem_threadgroup);");
    Line(emitter, "    if (execpc == 0xffffffffu) break;");
    Line(emitter, "    bool active = running && (tpc == execpc);");
    Line(emitter, "    bool exec = active;");
    Line(emitter, "    if (s.predMode == 1u) exec = active && (s.predMask != 0u);");
    Line(emitter, "    if (s.predMode == 2u) exec = active && (s.predMask == 0u);");
    Line(emitter, "    dm2qPcShared[lane] = exec ? lane : 0xffffffffu;");
    Line(emitter, "    threadgroup_barrier(mem_flags::mem_threadgroup);");
    Line(emitter, "    uint dm2qFirst = 0xffffffffu;");
    Line(emitter, "    for (uint dm2qI = 0u; dm2qI < s.laneCount; ++dm2qI) dm2qFirst = min(dm2qFirst, dm2qPcShared[dm2qI]);");
    Line(emitter, "    threadgroup_barrier(mem_flags::mem_threadgroup);");
    Line(emitter, "    if (dm2qFirst == 0xffffffffu)");
    Line(emitter, "    {");
    Line(emitter, "        dm2qPcShared[lane] = active ? lane : 0xffffffffu;");
    Line(emitter, "        threadgroup_barrier(mem_flags::mem_threadgroup);");
    Line(emitter, "        dm2qFirst = 0xffffffffu;");
    Line(emitter, "        for (uint dm2qI = 0u; dm2qI < s.laneCount; ++dm2qI) dm2qFirst = min(dm2qFirst, dm2qPcShared[dm2qI]);");
    Line(emitter, "        threadgroup_barrier(mem_flags::mem_threadgroup);");
    Line(emitter, "    }");
    Line(emitter, "    s.firstLane = dm2qFirst;");
    Line(emitter, "    switch (execpc)");
    Line(emitter, "    {");

    EmitCases(emitter, program, count);

    Line(emitter, "    default: if (active) tstate = 1u; break;");
    Line(emitter, "    }");
    Line(emitter, "    if (s.status != 0u) { dm2q_report(s, execpc); break; }");
    Line(emitter, "    threadgroup_barrier(mem_flags::mem_threadgroup);");
    Line(emitter, "}");

    return FinishTranslation(emitter, program, options, output);
}

std::string Ir3Msl::TestKernel(const Output& output, const char* kernelName)
{
    std::string source;

    source += "#define DM2Q_BLOCK_LIMIT ";
    source += Uint(Ir3Msl::DEFAULT_BLOCK_LIMIT);
    source += "\n";
    source += "kernel void ";
    source += kernelName;
    source += "(\n";
    source += "    device uint* fullIn [[buffer(0)]],\n";
    source += "    device uint* fullOut [[buffer(1)]],\n";
    source += "    device uint* consts [[buffer(2)]],\n";
    source += "    constant uint* varyings [[buffer(3)]],\n";
    source += "    constant uint* params [[buffer(4)]],\n";
    source += "    uint lane [[thread_position_in_threadgroup]],\n";
    source += "    uint waveIndex [[threadgroup_position_in_grid]],\n";
    source += "    uint laneCount [[threads_per_threadgroup]])\n";
    const std::string fullCount = Uint(output.fullComponents == 0u ? 1u : output.fullComponents);
    const std::string halfCount = Uint(output.mergedRegs ? 1u : HALF_LIMIT);

    source += "{\n";
    source += "    threadgroup uint sharedFull[32];\n";
    source += "    threadgroup ushort sharedHalf[64];\n";
    source += "    uint invocation = waveIndex * laneCount + lane;\n";
    source += "    thread uint full[" + fullCount + "];\n";
    source += "    thread ushort hreg[" + halfCount + "];\n";
    source += "    for (uint i = 0u; i < " + fullCount + "; ++i) full[i] = fullIn[invocation * " + fullCount + " + i];\n";
    if (!output.mergedRegs) source += "    for (uint i = 0u; i < " + Uint(HALF_LIMIT) + "; ++i) hreg[i] = 0u;\n";
    source += "    if (lane == 0u) { for (uint k = 0u; k < 32u; ++k) sharedFull[k] = (192u + k < " + fullCount +
              ") ? full[192u + k] : 0u; for (uint k = 0u; k < 64u; ++k) sharedHalf[k] = 0u; }\n";
    source += "    Dm2qState s;\n";
    source += "    s.full = full; s.hreg = hreg; s.sharedFull = sharedFull; s.sharedHalf = sharedHalf;\n";
    source += "    s.consts = consts; s.varyings = varyings; s.globalMem = fullOut; s.localMem = sharedFull;\n";
    source += "    s.privateMem = full; s.params = params; s.log = nullptr;\n";
    source += "    s.a0 = 0u; s.a1 = 0u; s.p0[0] = 0u; s.p0[1] = 0u; s.p0[2] = 0u; s.p0[3] = 0u;\n";
    source += "    s.predMask = 0u; s.predMode = 0u; s.lane = lane; s.laneCount = laneCount;\n";
    source += "    s.firstLane = 0u; s.status = 0u; s.failedPc = 0xffffffffu; s.aliasValid = 0u; s.rtAliasValid = 0u;\n";
    source += "    uint tpc = 0u; uint tstate = 0u;\n";
    source += "    threadgroup_barrier(mem_flags::mem_threadgroup);\n";
    source += output.source;
    source += "    threadgroup_barrier(mem_flags::mem_threadgroup);\n";
    source += "    for (uint i = 0u; i < " + fullCount +
              "; ++i) fullOut[invocation * " + fullCount + " + i] = (i >= 192u && i <= 223u) ? sharedFull[i - 192u] : full[i];\n";
    source += "}\n";

    return source;
}
