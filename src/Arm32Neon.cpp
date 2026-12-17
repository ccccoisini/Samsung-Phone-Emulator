#include "Arm32Internal.hpp"

#include <bit>
#include <cfenv>
#include <cmath>

#pragma STDC FENV_ACCESS ON

static float ReadNeonFloat(Arm32::State& state, Types::U32 bits)
{
    if ((bits & 0x7F800000) == 0 && (bits & 0x7FFFFF))
    {
        state.fpscr |= 128;
        bits &= 0x80000000;
    }
    if ((bits & 0x7F800000) == 0x7F800000 && (bits & 0x7FFFFF) && !(bits & 0x400000)) state.fpscr |= 1;
    return std::bit_cast<float>(bits);
}

static float RoundNeonFloat(Arm32::State& state, float value)
{
    if (std::fpclassify(value) != FP_SUBNORMAL) return value;
    state.fpscr |= 8;
    return std::copysign(0.0F, value);
}

bool Arm32Internal::ExecuteNeon(Arm32Internal::Context& context, Types::U32 instruction)
{
    if (context.state.cpsr & FLAG_T)
    {
        const Types::U32 prefix = instruction >> 24;
        if (prefix == 0xEF || prefix == 0xFF)
            instruction = (instruction & 0xFFFFFF) | 0xF2000000 | ((instruction >> 4) & 0x1000000);
        else if (prefix == 0xF9) instruction = (instruction & 0xFFFFFF) | 0xF4000000;
        else return false;
    }
    if ((instruction & 0xFE000000) != 0xF2000000 && (instruction & 0xFF000000) != 0xF4000000) return false;
    auto& state = context.state;
    if (!state.floatingEnabled)
    {
        context.result = Arm32::Result::FloatingTrap;
        return true;
    }
    const Types::U32 vd = ((instruction >> 12) & 15) | ((instruction >> 18) & 16);
    const Types::U32 vn = ((instruction >> 16) & 15) | ((instruction >> 3) & 16);
    const Types::U32 vm = (instruction & 15) | ((instruction >> 1) & 16);
    const bool quad = instruction & 64;
    const Types::U32 floatingOp = instruction & 0xFFB00F10;
    if (floatingOp == 0xF2000D00 || floatingOp == 0xF2200D00 || floatingOp == 0xF3000D10 ||
        floatingOp == 0xF2000D10 || floatingOp == 0xF2200D10 || floatingOp == 0xF2000C10 || floatingOp == 0xF2200C10)
    {
        if (quad && ((vd | vn | vm) & 1)) return false;
        std::fenv_t environment;
        std::fegetenv(&environment);
        std::fesetround(FE_TONEAREST);
        std::feclearexcept(FE_ALL_EXCEPT);
        Types::U64 output[2] = {};
        for (Types::U32 index = 0; index < (quad ? 2U : 1U); ++index)
        {
            for (Types::U32 lane = 0; lane < 2; ++lane)
            {
                const float left = ReadNeonFloat(state, static_cast<Types::U32>(state.d[vn + index] >> (lane * 32)));
                const float right = ReadNeonFloat(state, static_cast<Types::U32>(state.d[vm + index] >> (lane * 32)));
                float value = 0;
                if (floatingOp == 0xF2000D00) value = left + right;
                else if (floatingOp == 0xF2200D00) value = left - right;
                else if (floatingOp == 0xF3000D10) value = left * right;
                else
                {
                    const float old = ReadNeonFloat(state, static_cast<Types::U32>(state.d[vd + index] >> (lane * 32)));
                    if ((floatingOp & 0xF00) == 0xC00) value = std::fma(floatingOp & 0x200000 ? -left : left, right, old);
                    else
                    {
                        volatile float product = RoundNeonFloat(state, left * right);
                        value = floatingOp & 0x200000 ? old - product : old + product;
                    }
                }
                value = RoundNeonFloat(state, value);
                const Types::U32 bits = std::isnan(value) ? 0x7FC00000U : std::bit_cast<Types::U32>(value);
                output[index] |= Types::U64(bits) << (lane * 32);
            }
        }
        const int exceptions = std::fetestexcept(FE_ALL_EXCEPT);
        if (exceptions & FE_INVALID) state.fpscr |= 1;
        if (exceptions & FE_OVERFLOW) state.fpscr |= 4;
        if (exceptions & FE_UNDERFLOW) state.fpscr |= 8;
        if (exceptions & FE_INEXACT) state.fpscr |= 16;
        std::fesetenv(&environment);
        state.d[vd] = output[0];
        if (quad) state.d[vd + 1] = output[1];
        return true;
    }
    const Types::U32 compareOp = instruction & 0xFFB00F10;
    if (compareOp == 0xF2000E00 || compareOp == 0xF3000E00 || compareOp == 0xF3200E00 || compareOp == 0xF3000E10 ||
        compareOp == 0xF3200E10)
    {
        if (quad && ((vd | vn | vm) & 1)) return false;
        const bool equal = compareOp == 0xF2000E00;
        const bool absolute = compareOp & 0x10;
        const bool strict = compareOp & 0x200000;
        Types::U64 output[2] = {};
        for (Types::U32 index = 0; index < (quad ? 2U : 1U); ++index)
        {
            for (Types::U32 lane = 0; lane < 2; ++lane)
            {
                float left = ReadNeonFloat(state, static_cast<Types::U32>(state.d[vn + index] >> (lane * 32)));
                float right = ReadNeonFloat(state, static_cast<Types::U32>(state.d[vm + index] >> (lane * 32)));
                if (absolute)
                {
                    left = std::fabs(left);
                    right = std::fabs(right);
                }
                const bool unordered = std::isnan(left) || std::isnan(right);
                if (unordered && !equal) state.fpscr |= 1;
                if (unordered) continue;

                const bool result = equal ? left == right : strict ? left > right : left >= right;
                if (result) output[index] |= 0xFFFFFFFFULL << (lane * 32);
            }
        }
        state.d[vd] = output[0];
        if (quad) state.d[vd + 1] = output[1];
        return true;
    }
    if ((instruction & 0xFFBF0E10) == 0xF3BB0600)
    {
        if (quad && ((vd | vm) & 1)) return false;
        const bool unsignedValue = instruction & 128;
        const bool toInteger = instruction & 256;
        std::fenv_t environment;
        std::fegetenv(&environment);
        std::fesetround(FE_TONEAREST);
        Types::U64 output[2] = {};
        for (Types::U32 index = 0; index < (quad ? 2U : 1U); ++index)
        {
            for (Types::U32 lane = 0; lane < 2; ++lane)
            {
                const Types::U32 bits = static_cast<Types::U32>(state.d[vm + index] >> (lane * 32));
                Types::U32 result = 0;
                if (!toInteger)
                {
                    const double value = unsignedValue ? static_cast<double>(bits) : static_cast<Types::I32>(bits);
                    const float rounded = static_cast<float>(value);
                    result = std::bit_cast<Types::U32>(rounded);
                    if (static_cast<double>(rounded) != value) state.fpscr |= 16;
                }
                else
                {
                    double value = std::bit_cast<float>(bits);
                    if ((bits & 0x7F800000) == 0 && (bits & 0x7FFFFF))
                    {
                        state.fpscr |= 128;
                        value = 0;
                    }
                    const double rounded = std::trunc(value);
                    const double minimum = unsignedValue ? 0 : -2147483648.0;
                    const double maximum = unsignedValue ? 4294967295.0 : 2147483647.0;
                    if (std::isnan(value)) state.fpscr |= 1;
                    else if (rounded < minimum || rounded > maximum)
                    {
                        state.fpscr |= 1;
                        result = rounded < minimum ? (unsignedValue ? 0 : 0x80000000U) : (unsignedValue ? 0xFFFFFFFFU : 0x7FFFFFFFU);
                    }
                    else
                    {
                        result = unsignedValue ? static_cast<Types::U32>(rounded) : static_cast<Types::I32>(rounded);
                        if (rounded != value) state.fpscr |= 16;
                    }
                }
                output[index] |= Types::U64(result) << (lane * 32);
            }
        }
        std::fesetenv(&environment);
        state.d[vd] = output[0];
        if (quad) state.d[vd + 1] = output[1];
        return true;
    }
    if ((instruction & 0xFEB80090) == 0xF2800010)
    {
        const Types::U32 mode = (instruction >> 8) & 15;
        const Types::U32 byte = (instruction & 15) | ((instruction >> 12) & 0x70) | ((instruction >> 17) & 0x80);
        const bool invert = instruction & 32;
        Types::U64 value = 0;
        if (mode < 8) value = Types::U64(byte) << ((mode >> 1) * 8);
        else if (mode < 12) value = (byte << (((mode >> 1) & 1) * 8)) * 0x00010001U;
        else if (mode == 12) value = (byte << 8) | 255;
        else if (mode == 13) value = (byte << 16) | 65535;
        else if (mode == 14 && !invert) value = byte * 0x01010101U;
        else if (mode == 14)
        {
            for (Types::U32 index = 0; index < 8; ++index)
                if (byte & (1U << index)) value |= 255ULL << (index * 8);
        }
        else return false;
        if (mode != 14 || !invert) value |= value << 32;
        if (quad && (vd & 1)) return false;
        for (Types::U32 index = 0; index < (quad ? 2U : 1U); ++index)
        {
            if (mode < 12 && (mode & 1))
                state.d[vd + index] = invert ? state.d[vd + index] & ~value : state.d[vd + index] | value;
            else state.d[vd + index] = invert && mode != 14 ? ~value : value;
        }
        return true;
    }
    if ((instruction & 0xFE800F10) == 0xF2800A10)
    {
        const Types::U32 immediate = (instruction >> 16) & 63;
        const Types::U32 width = immediate & 32 ? 32 : immediate & 16 ? 16 : immediate & 8 ? 8 : 0;
        if (!width || (vd & 1) || (instruction & 0xC0)) return false;
        const Types::U32 shift = immediate - width;
        const Types::U64 mask = (1ULL << width) - 1;
        const Types::U64 wideMask = width == 32 ? ~0ULL : (1ULL << (width * 2)) - 1;
        Types::U64 output[2] = {};
        for (Types::U32 lane = 0; lane < 64 / width; ++lane)
        {
            Types::U64 value = (state.d[vm] >> (lane * width)) & mask;
            if (!(instruction & (1U << 24))) value = static_cast<Types::I64>(value << (64 - width)) >> (64 - width);
            const Types::U32 position = lane * width * 2;
            output[position / 64] |= ((value << shift) & wideMask) << (position % 64);
        }
        state.d[vd] = output[0];
        state.d[vd + 1] = output[1];
        return true;
    }
    if ((instruction & 0xFE800010) == 0xF2800010)
    {
        const Types::U32 immediate = ((instruction >> 16) & 63) | (instruction & 128 ? 64 : 0);
        const Types::U32 width = immediate & 64 ? 64 : immediate & 32 ? 32 : immediate & 16 ? 16 : immediate & 8 ? 8 : 0;
        const Types::U32 op = (instruction >> 8) & 15;
        const bool unsignedLanes = instruction & (1U << 24);
        if (!width || (op > 5 && op != 8)) return false;
        if (op == 8)
        {
            if (width == 64 || (vm & 1) || unsignedLanes) return false;
            const Types::U32 amount = width * 2 - immediate;
            const Types::U64 mask = (1ULL << width) - 1;
            Types::U64 value = 0;
            for (Types::U32 lane = 0; lane < 64 / width; ++lane)
            {
                const Types::U32 position = lane * width * 2;
                const Types::U64 source = state.d[vm + position / 64] >> (position % 64);
                const Types::U64 sourceMask = width == 32 ? ~0ULL : (1ULL << (width * 2)) - 1;
                unsigned __int128 rounded = source & sourceMask;
                if (quad) rounded += 1ULL << (amount - 1);
                value |= (static_cast<Types::U64>(rounded >> amount) & mask) << (lane * width);
            }
            state.d[vd] = value;
            return true;
        }
        if (quad && ((vd | vm) & 1)) return false;
        const Types::U32 amount = op == 5 ? immediate - width : width * 2 - immediate;
        const Types::U64 mask = width == 64 ? ~0ULL : (1ULL << width) - 1;
        for (Types::U32 index = 0; index < (quad ? 2U : 1U); ++index)
        {
            Types::U64 value = 0;
            for (Types::U32 shift = 0; shift < 64; shift += width)
            {
                const Types::U64 source = (state.d[vm + index] >> shift) & mask;
                const Types::U64 old = (state.d[vd + index] >> shift) & mask;
                Types::U64 lane = 0;
                if (op == 5)
                {
                    lane = source << amount;
                    if (unsignedLanes && amount) lane |= old & ((1ULL << amount) - 1);
                }
                else if (op == 4)
                {
                    lane = amount == 64 ? old : (old & (mask << (width - amount))) | (source >> amount);
                }
                else
                {
                    __int128 extended = unsignedLanes ? static_cast<__int128>(source) :
                                        static_cast<Types::I64>(source << (64 - width)) >> (64 - width);
                    if (op & 2) extended += static_cast<__int128>(1) << (amount - 1);
                    lane = static_cast<Types::U64>(extended >> amount);
                    if (op & 1) lane += old;
                }
                value |= (lane & mask) << shift;
            }
            state.d[vd + index] = value;
        }
        return true;
    }
    if ((instruction & 0xFFB00010) == 0xF2B00000)
    {
        const Types::U32 bytes = quad ? 16 : 8;
        const Types::U32 offset = (instruction >> 8) & 15;
        if (offset >= bytes || (quad && ((vd | vn | vm) & 1))) return false;
        Types::U64 output[2] = {};
        for (Types::U32 lane = 0; lane < bytes; ++lane)
        {
            const Types::U32 position = offset + lane;
            const Types::U32 reg = position < bytes ? vn + position / 8 : vm + (position - bytes) / 8;
            const Types::U64 byte = (state.d[reg] >> ((position & 7) * 8)) & 255;
            output[lane / 8] |= byte << ((lane & 7) * 8);
        }
        state.d[vd] = output[0];
        if (quad) state.d[vd + 1] = output[1];
        return true;
    }
    if ((instruction & 0xFFB00F10) == 0xF3B00C00)
    {
        const Types::U32 immediate = (instruction >> 16) & 15;
        const Types::U32 width = immediate & 1 ? 8 : immediate & 2 ? 16 : immediate & 4 ? 32 : 0;
        if (!width || (quad && (vd & 1))) return false;
        const Types::U32 lane = immediate / (width / 4);
        const Types::U64 source = (state.d[vm] >> (lane * width)) & ((1ULL << width) - 1);
        Types::U64 value = 0;
        for (Types::U32 shift = 0; shift < 64; shift += width) value |= source << shift;
        state.d[vd] = value;
        if (quad) state.d[vd + 1] = value;
        return true;
    }
    if ((instruction & 0xFFB00C10) == 0xF3B00800)
    {
        const Types::U32 count = ((instruction >> 8) & 3) + 1;
        if (vn + count > 32) return false;
        Types::U64 value = 0;
        for (Types::U32 lane = 0; lane < 8; ++lane)
        {
            const Types::U32 offset = (state.d[vm] >> (lane * 8)) & 255;
            const Types::U64 byte = offset < count * 8 ? state.d[vn + offset / 8] >> ((offset & 7) * 8) :
                                    quad ? state.d[vd] >> (lane * 8) : 0;
            value |= (byte & 255) << (lane * 8);
        }
        state.d[vd] = value;
        return true;
    }
    if ((instruction & 0xFFB30010) == 0xF3B20000)
    {
        const Types::U32 op = (instruction >> 7) & 31;
        const Types::U32 width = 8U << ((instruction >> 18) & 3);
        if (op == 6)
        {
            if (width == 64 || quad || (vd & 1)) return false;
            const Types::U64 source = state.d[vm];
            const Types::U64 mask = (1ULL << width) - 1;
            Types::U64 output[2] = {};
            for (Types::U32 lane = 0; lane < 64 / width; ++lane)
            {
                const Types::U32 position = lane * width * 2;
                output[position / 64] |= ((source >> (lane * width)) & mask) << ((position % 64) + width);
            }
            state.d[vd] = output[0];
            state.d[vd + 1] = output[1];
            return true;
        }
        if (width == 64 || op > 5) return false;
        const Types::U64 mask = (1ULL << width) - 1;
        if (op >= 4)
        {
            if (vm & 1) return false;
            Types::U64 value = 0;
            for (Types::U32 lane = 0; lane < 64 / width; ++lane)
            {
                const Types::U32 position = lane * width * 2;
                const Types::U64 sourceMask = width == 32 ? ~0ULL : (1ULL << (width * 2)) - 1;
                const Types::U64 raw = (state.d[vm + position / 64] >> (position % 64)) & sourceMask;
                Types::U64 narrowed = raw & mask;
                if (op == 5 || quad)
                {
                    const bool unsignedInput = op == 5 && quad;
                    const bool unsignedOutput = quad;
                    const __int128 source = unsignedInput ? static_cast<__int128>(raw) :
                                            static_cast<Types::I64>(raw << (64 - width * 2)) >> (64 - width * 2);
                    const __int128 minimum = unsignedOutput ? 0 : -(1LL << (width - 1));
                    const __int128 maximum = unsignedOutput ? mask : (1ULL << (width - 1)) - 1;
                    const __int128 clamped = source < minimum ? minimum : source > maximum ? maximum : source;
                    if (clamped != source) state.fpscr |= 1U << 27;
                    narrowed = static_cast<Types::U64>(clamped) & mask;
                }
                value |= narrowed << (lane * width);
            }
            state.d[vd] = value;
            return true;
        }
        if (quad && ((vd | vm) & 1)) return false;
        const Types::U32 lanes = (quad ? 128 : 64) / width;
        Types::U64 inputs[32] = {}, outputs[32] = {};
        for (Types::U32 lane = 0; lane < lanes; ++lane)
        {
            const Types::U32 position = lane * width;
            inputs[lane] = (state.d[vd + position / 64] >> (position % 64)) & mask;
            inputs[lanes + lane] = (state.d[vm + position / 64] >> (position % 64)) & mask;
        }
        for (Types::U32 lane = 0; lane < lanes; ++lane)
        {
            if (op == 0)
            {
                outputs[lane] = inputs[lanes + lane];
                outputs[lanes + lane] = inputs[lane];
            }
            if (op == 1)
            {
                outputs[lane] = inputs[(lane & 1 ? lanes : 0) + (lane & ~1U)];
                outputs[lanes + lane] = inputs[(lane & 1 ? lanes : 0) + (lane & ~1U) + 1];
            }
            if (op == 2)
            {
                outputs[lane] = inputs[lane * 2];
                outputs[lanes + lane] = inputs[lane * 2 + 1];
            }
            if (op == 3)
            {
                outputs[lane * 2] = inputs[lane];
                outputs[lane * 2 + 1] = inputs[lanes + lane];
            }
        }
        Types::U64 result[4] = {};
        for (Types::U32 lane = 0; lane < lanes * 2; ++lane) result[lane * width / 64] |= outputs[lane] << (lane * width % 64);
        for (Types::U32 index = 0; index < (quad ? 2U : 1U); ++index)
        {
            state.d[vd + index] = result[index];
            state.d[vm + index] = result[(quad ? 2 : 1) + index];
        }
        return true;
    }
    if ((instruction & 0xFFB30010) == 0xF3B00000)
    {
        const Types::U32 op = (instruction >> 7) & 31;
        const Types::U32 width = 8U << ((instruction >> 18) & 3);
        if (quad && ((vd | vm) & 1)) return false;
        if (op == 4 || op == 5 || op == 12 || op == 13)
        {
            if (width == 64) return false;
            const Types::U64 mask = (1ULL << width) - 1;
            const Types::U64 resultMask = width == 32 ? ~0ULL : (1ULL << (width * 2)) - 1;
            for (Types::U32 index = 0; index < (quad ? 2U : 1U); ++index)
            {
                const Types::U64 source = state.d[vm + index];
                Types::U64 output = 0;
                for (Types::U32 shift = 0; shift < 64; shift += width * 2)
                {
                    Types::U64 left = (source >> shift) & mask;
                    Types::U64 right = (source >> (shift + width)) & mask;
                    if (!(op & 1))
                    {
                        left = static_cast<Types::I64>(left << (64 - width)) >> (64 - width);
                        right = static_cast<Types::I64>(right << (64 - width)) >> (64 - width);
                    }
                    Types::U64 sum = left + right;
                    if (op & 8) sum += (state.d[vd + index] >> shift) & resultMask;
                    output |= (sum & resultMask) << shift;
                }
                state.d[vd + index] = output;
            }
            return true;
        }
        if (op > 2 && op != 9 && op != 10 && op != 11) return false;
        const Types::U32 block = op < 3 ? 64U >> op : 64;
        if (width >= block && op < 3) return false;
        if (width == 64 || (op == 10 && width != 8)) return false;
        const Types::U64 mask = (1ULL << width) - 1;
        for (Types::U32 index = 0; index < (quad ? 2U : 1U); ++index)
        {
            Types::U64 value = 0;
            for (Types::U32 shift = 0; shift < 64; shift += width)
            {
                Types::U64 lane = (state.d[vm + index] >> shift) & mask;
                const Types::U32 position = op < 3 ? shift / block * block + block - width - shift % block : shift;
                if (op == 9) lane = std::countl_zero(lane) - (64 - width);
                if (op == 10) lane = std::popcount(lane);
                if (op == 11) lane = (~lane) & mask;
                value |= lane << position;
            }
            state.d[vd + index] = value;
        }
        return true;
    }
    if ((instruction & 0xFE800050) == 0xF2800040 && (instruction & 0x300000) != 0x300000)
    {
        const Types::U32 op = (instruction >> 8) & 15;
        const Types::U32 width = 8U << ((instruction >> 20) & 3);
        const bool wide = op == 2 || op == 6 || op == 10;
        const bool high = instruction & (1U << 24);
        if (width == 8 || (!wide && op != 0 && op != 4 && op != 8)) return false;
        if ((wide || high) && (vd & 1)) return false;
        if (!wide && high && (vn & 1)) return false;
        const Types::U32 sourceReg = instruction & (width == 16 ? 7 : 15);
        const Types::U32 sourceLane = width == 16 ? ((instruction >> 3) & 1) | ((instruction >> 4) & 2) : (instruction >> 5) & 1;
        const Types::U64 mask = (1ULL << width) - 1;
        Types::U64 scalar = (state.d[sourceReg] >> (sourceLane * width)) & mask;
        if (wide && !high) scalar = static_cast<Types::I64>(scalar << (64 - width)) >> (64 - width);
        const Types::U32 resultWidth = wide ? width * 2 : width;
        const Types::U64 resultMask = resultWidth == 64 ? ~0ULL : (1ULL << resultWidth) - 1;
        const Types::U32 lanes = (wide || !high ? 64 : 128) / width;
        Types::U64 output[2] = {};
        for (Types::U32 lane = 0; lane < lanes; ++lane)
        {
            Types::U64 left = (state.d[vn + lane * width / 64] >> (lane * width % 64)) & mask;
            if (wide && !high) left = static_cast<Types::I64>(left << (64 - width)) >> (64 - width);
            const Types::U32 position = lane * resultWidth;
            Types::U64 value = left * scalar;
            if (op != 8 && op != 10)
            {
                const Types::U64 old = (state.d[vd + position / 64] >> (position % 64)) & resultMask;
                value = op == 4 || op == 6 ? old - value : old + value;
            }
            output[position / 64] |= (value & resultMask) << (position % 64);
        }
        state.d[vd] = output[0];
        if (wide || high) state.d[vd + 1] = output[1];
        return true;
    }
    if ((instruction & 0xFE800010) == 0xF2800000 && (instruction & 0x300000) != 0x300000)
    {
        const Types::U32 op = (instruction >> 8) & 15;
        const Types::U32 width = 8U << ((instruction >> 20) & 3);
        const bool wideLeft = op == 1 || op == 3;
        if ((vd & 1) || (wideLeft && (vn & 1)) || width == 64 || (op > 3 && op != 8 && op != 10 && op != 12 && op != 14)) return false;
        if (op == 14 && (instruction & (1U << 24))) return false;
        if (op == 14 && width == 32)
        {
            unsigned __int128 product = 0;
            for (Types::U32 bit = 0; bit < 64; ++bit)
                if ((state.d[vm] >> bit) & 1) product ^= static_cast<unsigned __int128>(state.d[vn]) << bit;
            state.d[vd] = static_cast<Types::U64>(product);
            state.d[vd + 1] = static_cast<Types::U64>(product >> 64);
            return true;
        }
        if (op == 14 && width != 8) return false;
        const Types::U64 mask = (1ULL << width) - 1;
        const Types::U64 wideMask = width == 32 ? ~0ULL : (1ULL << (width * 2)) - 1;
        const bool unsignedLanes = instruction & (1U << 24);
        Types::U64 output[2] = {};
        for (Types::U32 lane = 0; lane < 64 / width; ++lane)
        {
            const Types::U32 index = lane * width * 2 / 64;
            const Types::U32 shift = lane * width * 2 % 64;
            Types::U64 left = wideLeft ? (state.d[vn + index] >> shift) & wideMask : (state.d[vn] >> (lane * width)) & mask;
            Types::U64 right = (state.d[vm] >> (lane * width)) & mask;
            if (!unsignedLanes && op != 14)
            {
                if (!wideLeft) left = static_cast<Types::I64>(left << (64 - width)) >> (64 - width);
                right = static_cast<Types::I64>(right << (64 - width)) >> (64 - width);
            }
            Types::U64 value = op <= 1 ? left + right : op <= 3 ? left - right : left * right;
            if (op == 14)
            {
                value = 0;
                for (Types::U32 bit = 0; bit < 8; ++bit)
                    if ((right >> bit) & 1) value ^= left << bit;
            }
            if (op == 8 || op == 10)
            {
                const Types::U64 old = (state.d[vd + index] >> shift) & wideMask;
                value = op == 8 ? old + value : old - value;
            }
            output[index] |= (value & wideMask) << shift;
        }
        state.d[vd] = output[0];
        state.d[vd + 1] = output[1];
        return true;
    }
    if ((instruction & 0xFFBF0410) == 0xF3B90400)
    {
        const Types::U32 op = (instruction >> 7) & 7;
        if (op == 5 || (quad && ((vd | vm) & 1))) return false;
        Types::U64 output[2] = {};
        for (Types::U32 index = 0; index < (quad ? 2U : 1U); ++index)
        {
            for (Types::U32 lane = 0; lane < 2; ++lane)
            {
                const Types::U32 bits = static_cast<Types::U32>(state.d[vm + index] >> (lane * 32));
                Types::U32 result = 0;
                if (op == 6) result = bits & 0x7FFFFFFFU;
                else if (op == 7) result = bits ^ 0x80000000U;
                else
                {
                    const float value = ReadNeonFloat(state, bits);
                    if (std::isnan(value) && op != 2) state.fpscr |= 1;
                    const bool pass = !std::isnan(value) &&
                                      (op == 0 ? value > 0 : op == 1 ? value >= 0 : op == 2 ? value == 0 : op == 3 ? value <= 0 : value < 0);
                    result = pass ? 0xFFFFFFFFU : 0;
                }
                output[index] |= Types::U64(result) << (lane * 32);
            }
        }
        state.d[vd] = output[0];
        if (quad) state.d[vd + 1] = output[1];
        return true;
    }
    if ((instruction & 0xFFB30010) == 0xF3B10000)
    {
        const Types::U32 op = (instruction >> 7) & 31;
        const Types::U32 width = 8U << ((instruction >> 18) & 3);
        if (width == 64 || (op > 4 && op != 6 && op != 7) || (quad && ((vd | vm) & 1))) return false;
        const Types::U64 mask = (1ULL << width) - 1;
        for (Types::U32 index = 0; index < (quad ? 2U : 1U); ++index)
        {
            Types::U64 value = 0;
            for (Types::U32 shift = 0; shift < 64; shift += width)
            {
                const Types::U64 raw = (state.d[vm + index] >> shift) & mask;
                const Types::I64 lane = static_cast<Types::I64>(raw << (64 - width)) >> (64 - width);
                Types::U64 output = 0;
                if (op == 6) output = lane < 0 ? -lane : lane;
                else if (op == 7) output = -lane;
                else
                {
                    const bool pass = op == 0 ? lane > 0 : op == 1 ? lane >= 0 : op == 2 ? lane == 0 : op == 3 ? lane <= 0 : lane < 0;
                    output = pass ? mask : 0;
                }
                value |= (output & mask) << shift;
            }
            state.d[vd + index] = value;
        }
        return true;
    }
    if ((instruction & 0xFE800F10) == 0xF2000110)
    {
        if (quad && ((vd | vn | vm) & 1)) return false;
        const Types::U32 kind = ((instruction >> 20) & 3) | ((instruction >> 22) & 4);
        for (Types::U32 index = 0; index < (quad ? 2U : 1U); ++index)
        {
            const Types::U64 left = state.d[vn + index], right = state.d[vm + index], old = state.d[vd + index];
            Types::U64 value = 0;
            switch (kind)
            {
                case 0: value = left & right; break;
                case 1: value = left & ~right; break;
                case 2: value = left | right; break;
                case 3: value = left | ~right; break;
                case 4: value = left ^ right; break;
                case 5: value = (old & left) | (~old & right); break;
                case 6: value = (old & ~right) | (left & right); break;
                case 7: value = (old & right) | (left & ~right); break;
            }
            state.d[vd + index] = value;
        }
        return true;
    }
    if ((instruction & 0xFF800F10) == 0xF2000B10 || (instruction & 0xFE800F00) == 0xF2000A00)
    {
        const Types::U32 width = 8U << ((instruction >> 20) & 3);
        if (quad || width == 64) return false;
        const bool add = (instruction & 0xF00) == 0xB00;
        const bool minimum = instruction & 16;
        const bool unsignedLanes = instruction & (1U << 24);
        const Types::U64 mask = (1ULL << width) - 1;
        const Types::U64 sources[] = {state.d[vn], state.d[vm]};
        Types::U64 output = 0;
        for (Types::U32 lane = 0; lane < 64 / width; ++lane)
        {
            const Types::U32 position = lane * width * 2;
            const Types::U64 source = sources[position / 64];
            const Types::U64 left = (source >> (position % 64)) & mask;
            const Types::U64 right = (source >> ((position % 64) + width)) & mask;
            const Types::I64 signedLeft = static_cast<Types::I64>(left << (64 - width)) >> (64 - width);
            const Types::I64 signedRight = static_cast<Types::I64>(right << (64 - width)) >> (64 - width);
            const bool greater = unsignedLanes ? left > right : signedLeft > signedRight;
            const Types::U64 value = add ? left + right : greater != minimum ? left : right;
            output |= (value & mask) << (lane * width);
        }
        state.d[vd] = output;
        return true;
    }
    if ((instruction & 0xFE800E00) == 0xF2000400)
    {
        if (quad && ((vd | vn | vm) & 1)) return false;
        const Types::U32 width = 8U << ((instruction >> 20) & 3);
        const bool unsignedValue = instruction & (1U << 24);
        const bool saturate = instruction & 16;
        const bool round = instruction & 256;
        const Types::U64 mask = width == 64 ? ~0ULL : (1ULL << width) - 1;
        const __int128 minimum = unsignedValue ? 0 : -(static_cast<__int128>(1) << (width - 1));
        const __int128 maximum = unsignedValue ? static_cast<__int128>(mask) : (static_cast<__int128>(1) << (width - 1)) - 1;
        Types::U64 output[2] = {};
        for (Types::U32 index = 0; index < (quad ? 2U : 1U); ++index)
        {
            for (Types::U32 lane = 0; lane < 64 / width; ++lane)
            {
                const Types::U32 position = lane * width;
                const Types::I32 amount = static_cast<Types::I8>(state.d[vn + index] >> position);
                const Types::U64 raw = (state.d[vm + index] >> position) & mask;
                const __int128 source = unsignedValue ? static_cast<__int128>(raw) :
                                        static_cast<Types::I64>(raw << (64 - width)) >> (64 - width);
                __int128 value = 0;
                if (amount < 0)
                {
                    const Types::U32 shift = -amount;
                    if (shift <= width) value = (source + (round ? static_cast<__int128>(1) << (shift - 1) : 0)) >> shift;
                    else value = !round && source < 0 ? -1 : 0;
                }
                else if (static_cast<Types::U32>(amount) < width) value = source * (static_cast<__int128>(1) << amount);
                else if (saturate && source) value = source < 0 ? minimum - 1 : maximum + 1;
                if (saturate && (value < minimum || value > maximum))
                {
                    state.fpscr |= 1U << 27;
                    value = value < minimum ? minimum : maximum;
                }
                output[index] |= (static_cast<Types::U64>(value) & mask) << position;
            }
        }
        state.d[vd] = output[0];
        if (quad) state.d[vd + 1] = output[1];
        return true;
    }
    if ((instruction & 0xFE800000) == 0xF2000000)
    {
        const Types::U32 op = (instruction >> 8) & 15;
        if (op != 3 && op != 6 && op != 8 && op != 9) return false;
        if (quad && ((vd | vn | vm) & 1)) return false;
        const Types::U32 width = 8U << ((instruction >> 20) & 3);
        const Types::U64 mask = width == 64 ? ~0ULL : (1ULL << width) - 1;
        const bool unsignedLanes = instruction & (1U << 24);
        const bool variant = instruction & 16;
        if (op == 9 && (width == 64 || (variant && unsignedLanes))) return false;
        for (Types::U32 index = 0; index < (quad ? 2U : 1U); ++index)
        {
            Types::U64 value = 0;
            for (Types::U32 shift = 0; shift < 64; shift += width)
            {
                const Types::U64 left = (state.d[vn + index] >> shift) & mask;
                const Types::U64 right = (state.d[vm + index] >> shift) & mask;
                const Types::I64 signedLeft = static_cast<Types::I64>(left << (64 - width)) >> (64 - width);
                const Types::I64 signedRight = static_cast<Types::I64>(right << (64 - width)) >> (64 - width);
                const bool greater = unsignedLanes ? left > right : signedLeft > signedRight;
                Types::U64 lane = 0;
                if (op == 8 && !variant) lane = unsignedLanes ? left - right : left + right;
                else if (op == 8) lane = (unsignedLanes ? left == right : (left & right) != 0) ? mask : 0;
                else if (op == 9)
                {
                    const Types::U64 product = left * right;
                    const Types::U64 old = (state.d[vd + index] >> shift) & mask;
                    lane = variant ? product : unsignedLanes ? old - product : old + product;
                }
                else if (op == 3) lane = greater || (variant && left == right) ? mask : 0;
                else lane = greater != variant ? left : right;
                value |= (lane & mask) << shift;
            }
            state.d[vd + index] = value;
        }
        return true;
    }
    if ((instruction & 0xFF900000) == 0xF4800000)
    {
        const Types::U32 kind = (instruction >> 8) & 15;
        const bool replicate = kind >= 12;
        const Types::U32 size = replicate ? (instruction >> 6) & 3 : kind >> 2;
        if (size == 3) return false;
        const Types::U32 bytes = 1U << size;
        const Types::U32 count = (kind & 3) + 1;
        const Types::U32 lane = ((instruction >> 5) & 7) >> size;
        const Types::U32 stride = replicate ? (instruction & 32 ? 2 : 1) :
                                  size && (instruction & (16U << size)) ? 2 : 1;
        const Types::U32 rn = (instruction >> 16) & 15;
        const Types::U32 rm = instruction & 15;
        const bool load = instruction & (1U << 21);
        if (rn == 15 || vd + (count - 1) * stride >= 32 || (replicate && !load)) return false;
        const Types::U32 base = state.r[rn];
        const Types::U64 mask = (1ULL << (bytes * 8)) - 1;
        for (Types::U32 index = 0; index < count; ++index)
        {
            const Types::U32 reg = vd + index * stride;
            if (load)
            {
                Types::U64 value = 0;
                if (!Load(context, base + index * bytes, bytes, value)) return true;
                if (replicate)
                {
                    Types::U64 lanes = 0;
                    for (Types::U32 shift = 0; shift < 64; shift += bytes * 8) lanes |= value << shift;
                    state.d[reg] = lanes;
                    if (count == 1 && stride == 2 && reg < 31) state.d[reg + 1] = lanes;
                }
                else state.d[reg] = (state.d[reg] & ~(mask << (lane * bytes * 8))) | (value << (lane * bytes * 8));
            }
            else if (!Store(context, base + index * bytes, bytes, state.d[reg] >> (lane * bytes * 8))) return true;
        }
        if (rm != 15) state.r[rn] = base + (rm == 13 ? count * bytes : state.r[rm]);
        return true;
    }
    if ((instruction & 0xFF900000) == 0xF4000000)
    {
        const Types::U32 kind = (instruction >> 8) & 15;
        Types::U32 structures = 1, registers = 1, stride = 1;
        switch (kind)
        {
            case 0: structures = 4; break;
            case 1: structures = 4; stride = 2; break;
            case 2: registers = 4; break;
            case 3: structures = 2; registers = 2; stride = 2; break;
            case 4: structures = 3; break;
            case 5: structures = 3; stride = 2; break;
            case 6: registers = 3; break;
            case 7: break;
            case 8: structures = 2; break;
            case 9: structures = 2; stride = 2; break;
            case 10: registers = 2; break;
            default: return false;
        }
        const Types::U32 rn = (instruction >> 16) & 15;
        const Types::U32 rm = instruction & 15;
        const Types::U32 bytes = 1U << ((instruction >> 6) & 3);
        if (rn == 15 || vd + (structures - 1) * stride + registers > 32 || (structures > 1 && bytes == 8)) return false;
        const bool load = instruction & (1U << 21);
        const Types::U32 base = state.r[rn];
        Types::U32 offset = 0;
        Types::U64 values[4] = {};
        for (Types::U32 group = 0; group < registers; ++group)
        {
            for (Types::U32 lane = 0; lane < 8 / bytes; ++lane)
            {
                for (Types::U32 structure = 0; structure < structures; ++structure)
                {
                    const Types::U32 reg = vd + structure * stride + group;
                    if (load)
                    {
                        Types::U64 value = 0;
                        if (!Load(context, base + offset, bytes, value)) return true;
                        values[group * structures + structure] |= value << (lane * bytes * 8);
                    }
                    else if (!Store(context, base + offset, bytes, state.d[reg] >> (lane * bytes * 8))) return true;
                    offset += bytes;
                }
            }
        }
        if (load)
        {
            for (Types::U32 group = 0; group < registers; ++group)
                for (Types::U32 structure = 0; structure < structures; ++structure)
                    state.d[vd + structure * stride + group] = values[group * structures + structure];
        }
        if (rm != 15) state.r[rn] = base + (rm == 13 ? offset : state.r[rm]);
        return true;
    }
    return false;
}
