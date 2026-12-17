#include "Astc.hpp"

#include <algorithm>
#include <cstring>

namespace
{
    constexpr Types::U32 FORMAT_FIRST = 0xC1u;
    constexpr Types::U32 FORMAT_LAST = 0xCEu;
    constexpr Types::U8 BLOCK_SIZES[FORMAT_LAST - FORMAT_FIRST + 1u][2] = { { 4u, 4u },  { 5u, 4u },  { 5u, 5u },   { 6u, 5u },   { 6u, 6u },
                                                                         { 8u, 5u },  { 8u, 6u },  { 8u, 8u },   { 10u, 5u },  { 10u, 6u },
                                                                         { 10u, 8u }, { 10u, 10u }, { 12u, 10u }, { 12u, 12u } };

    constexpr Types::U32 BLOCK_BITS = 128u;
    constexpr Types::U32 BLOCK_MODE_BITS = 11u;
    constexpr Types::U32 VOID_EXTENT_MASK = 0x1FFu;
    constexpr Types::U32 VOID_EXTENT_MODE = 0x1FCu;
    constexpr Types::U32 VOID_EXTENT_HDR = 0x200u;
    constexpr Types::U32 VOID_EXTENT_COLOR_OFFSET = 64u;
    constexpr Types::U32 VOID_EXTENT_COORDINATE_BITS = 13u;
    constexpr Types::U32 VOID_EXTENT_ALL_ONES = 0x1FFFu;
    constexpr Types::U32 MAX_WEIGHTS = 64u;
    constexpr Types::U32 MIN_WEIGHT_BITS = 24u;
    constexpr Types::U32 MAX_WEIGHT_BITS = 96u;
    constexpr Types::U32 MAX_PARTITIONS = 4u;
    constexpr Types::U32 MAX_COLOR_VALUES = 18u;
    constexpr Types::U32 MIN_COLOR_RANGE = 4u;
    constexpr Types::U32 SINGLE_PARTITION_COLOR_START = 17u;
    constexpr Types::U32 MULTI_PARTITION_COLOR_START = 29u;
    constexpr Types::U32 SMALL_BLOCK_TEXELS = 31u;
    constexpr Types::U32 WEIGHT_RANGE_HIGH_OFFSET = 6u;
    constexpr Types::U32 FULL_WEIGHT = 64u;
    constexpr Types::U16 ERROR_COLOR[4] = { 0xFFFFu, 0u, 0xFFFFu, 0xFFFFu };

    struct Range
    {
        Types::U32 maximum;
        Types::U32 trits;
        Types::U32 quints;
        Types::U32 bits;
    };

    constexpr Range RANGES[] = { { 1u, 0u, 0u, 1u },   { 2u, 1u, 0u, 0u },   { 3u, 0u, 0u, 2u },   { 4u, 0u, 1u, 0u },   { 5u, 1u, 0u, 1u },
                                 { 7u, 0u, 0u, 3u },   { 9u, 0u, 1u, 1u },   { 11u, 1u, 0u, 2u },  { 15u, 0u, 0u, 4u },  { 19u, 0u, 1u, 2u },
                                 { 23u, 1u, 0u, 3u },  { 31u, 0u, 0u, 5u },  { 39u, 0u, 1u, 3u },  { 47u, 1u, 0u, 4u },  { 63u, 0u, 0u, 6u },
                                 { 79u, 0u, 1u, 4u },  { 95u, 1u, 0u, 5u },  { 127u, 0u, 0u, 7u }, { 159u, 0u, 1u, 5u }, { 191u, 1u, 0u, 6u },
                                 { 255u, 0u, 0u, 8u } };

    constexpr Types::U32 RANGE_COUNT = sizeof(RANGES) / sizeof(RANGES[0]);

    struct BlockMode
    {
        Types::U32 width;
        Types::U32 height;
        Types::U32 range;
        bool dualPlane;
    };

    Types::U32 Bit(Types::U32 value, Types::U32 bit)
    {
        return (value >> bit) & 1u;
    }

    Types::U32 Bits(Types::U32 value, Types::U32 low, Types::U32 high)
    {
        return (value >> low) & ((1u << (high - low + 1u)) - 1u);
    }

    Types::U32 ReadBits(const Types::U8* data, Types::U32 offset, Types::U32 count, Types::U32 limit)
    {
        Types::U32 value = 0u;

        for (Types::U32 index = 0u; index < count; ++index)
        {
            const Types::U32 bit = offset + index;

            if (bit >= limit) break;

            value |= static_cast<Types::U32>((data[bit >> 3] >> (bit & 7u)) & 1u) << index;
        }

        return value;
    }

    Types::U8 ReverseByte(Types::U8 value)
    {
        Types::U8 reversed = 0u;

        for (Types::U32 bit = 0u; bit < 8u; ++bit) reversed = static_cast<Types::U8>(reversed | (((value >> bit) & 1u) << (7u - bit)));

        return reversed;
    }

    Types::U32 SequenceBits(const Range& range, Types::U32 count)
    {
        if (range.trits != 0u) return (8u * count + 4u) / 5u + count * range.bits;
        if (range.quints != 0u) return (7u * count + 2u) / 3u + count * range.bits;

        return count * range.bits;
    }

    void DecodeTrits(Types::U32 packed, Types::U32 trits[5])
    {
        Types::U32 c = 0u;

        if (Bits(packed, 2u, 4u) == 7u)
        {
            c = (Bits(packed, 5u, 7u) << 2) | Bits(packed, 0u, 1u);
            trits[4] = 2u;
            trits[3] = 2u;
        }
        else
        {
            c = Bits(packed, 0u, 4u);

            if (Bits(packed, 5u, 6u) == 3u)
            {
                trits[4] = 2u;
                trits[3] = Bit(packed, 7u);
            }
            else
            {
                trits[4] = Bit(packed, 7u);
                trits[3] = Bits(packed, 5u, 6u);
            }
        }

        if (Bits(c, 0u, 1u) == 3u)
        {
            trits[2] = 2u;
            trits[1] = Bit(c, 4u);
            trits[0] = (Bit(c, 3u) << 1) | (Bit(c, 2u) & (Bit(c, 3u) ^ 1u));
        }
        else if (Bits(c, 2u, 3u) == 3u)
        {
            trits[2] = 2u;
            trits[1] = 2u;
            trits[0] = Bits(c, 0u, 1u);
        }
        else
        {
            trits[2] = Bit(c, 4u);
            trits[1] = Bits(c, 2u, 3u);
            trits[0] = (Bit(c, 1u) << 1) | (Bit(c, 0u) & (Bit(c, 1u) ^ 1u));
        }
    }

    void DecodeQuints(Types::U32 packed, Types::U32 quints[3])
    {
        if (Bits(packed, 1u, 2u) == 3u && Bits(packed, 5u, 6u) == 0u)
        {
            const Types::U32 low = Bit(packed, 0u);

            quints[2] = (low << 2) | ((Bit(packed, 4u) & (low ^ 1u)) << 1) | (Bit(packed, 3u) & (low ^ 1u));
            quints[1] = 4u;
            quints[0] = 4u;

            return;
        }

        Types::U32 c = 0u;

        if (Bits(packed, 1u, 2u) == 3u)
        {
            quints[2] = 4u;
            c = (Bits(packed, 3u, 4u) << 3) | ((Bits(packed, 5u, 6u) ^ 3u) << 1) | Bit(packed, 0u);
        }
        else
        {
            quints[2] = Bits(packed, 5u, 6u);
            c = Bits(packed, 0u, 4u);
        }

        if (Bits(c, 0u, 2u) == 5u)
        {
            quints[1] = 4u;
            quints[0] = Bits(c, 3u, 4u);
        }
        else
        {
            quints[1] = Bits(c, 3u, 4u);
            quints[0] = Bits(c, 0u, 2u);
        }
    }

    void DecodeSequence(const Types::U8* data, Types::U32 offset, const Range& range, Types::U32 count, Types::U32* out)
    {
        const Types::U32 limit = offset + SequenceBits(range, count);
        const Types::U32 bits = range.bits;
        Types::U32 position = offset;
        Types::U32 decoded = 0u;

        if (range.trits != 0u)
        {
            static constexpr Types::U32 TRIT_BITS[5] = { 2u, 2u, 1u, 2u, 1u };

            while (decoded < count)
            {
                Types::U32 low[5] = {};
                Types::U32 packed = 0u;
                Types::U32 packedShift = 0u;

                for (Types::U32 index = 0u; index < 5u; ++index)
                {
                    low[index] = ReadBits(data, position, bits, limit);
                    position += bits;
                    packed |= ReadBits(data, position, TRIT_BITS[index], limit) << packedShift;
                    position += TRIT_BITS[index];
                    packedShift += TRIT_BITS[index];
                }

                Types::U32 trits[5] = {};

                DecodeTrits(packed, trits);

                for (Types::U32 index = 0u; index < 5u && decoded < count; ++index) out[decoded++] = (trits[index] << bits) | low[index];
            }

            return;
        }

        if (range.quints != 0u)
        {
            static constexpr Types::U32 QUINT_BITS[3] = { 3u, 2u, 2u };

            while (decoded < count)
            {
                Types::U32 low[3] = {};
                Types::U32 packed = 0u;
                Types::U32 packedShift = 0u;

                for (Types::U32 index = 0u; index < 3u; ++index)
                {
                    low[index] = ReadBits(data, position, bits, limit);
                    position += bits;
                    packed |= ReadBits(data, position, QUINT_BITS[index], limit) << packedShift;
                    position += QUINT_BITS[index];
                    packedShift += QUINT_BITS[index];
                }

                Types::U32 quints[3] = {};

                DecodeQuints(packed, quints);

                for (Types::U32 index = 0u; index < 3u && decoded < count; ++index) out[decoded++] = (quints[index] << bits) | low[index];
            }

            return;
        }

        for (Types::U32 index = 0u; index < count; ++index)
        {
            out[index] = ReadBits(data, position, bits, limit);
            position += bits;
        }
    }

    Types::U32 Replicate(Types::U32 value, Types::U32 fromBits, Types::U32 toBits)
    {
        if (fromBits == 0u) return 0u;

        Types::U32 result = 0u;
        Types::I32 shift = static_cast<Types::I32>(toBits) - static_cast<Types::I32>(fromBits);

        while (shift > -static_cast<Types::I32>(fromBits))
        {
            result |= shift >= 0 ? value << shift : value >> -shift;
            shift -= static_cast<Types::I32>(fromBits);
        }

        return result & ((1u << toBits) - 1u);
    }

    Types::U32 UnquantizeColor(const Range& range, Types::U32 value)
    {
        const Types::U32 bits = range.bits;

        if (range.trits == 0u && range.quints == 0u) return Replicate(value, bits, 8u);

        const Types::U32 low = value & ((1u << bits) - 1u);
        const Types::U32 digit = value >> bits;
        const Types::U32 a = (low & 1u) != 0u ? 0x1FFu : 0u;
        const Types::U32 b = Bit(low, 1u);
        const Types::U32 c = Bit(low, 2u);
        const Types::U32 d = Bit(low, 3u);
        const Types::U32 e = Bit(low, 4u);
        const Types::U32 f = Bit(low, 5u);
        Types::U32 base = 0u;
        Types::U32 scale = 0u;

        if (range.trits != 0u)
        {
            switch (bits)
            {
                case 1u: base = 0u; scale = 204u; break;
                case 2u: base = (b << 8) | (b << 4) | (b << 2) | (b << 1); scale = 93u; break;
                case 3u: base = (c << 8) | (b << 7) | (c << 3) | (b << 2) | (c << 1) | b; scale = 44u; break;
                case 4u: base = (d << 8) | (c << 7) | (b << 6) | (d << 2) | (c << 1) | b; scale = 22u; break;
                case 5u: base = (e << 8) | (d << 7) | (c << 6) | (b << 5) | (e << 1) | d; scale = 11u; break;
                default: base = (f << 8) | (e << 7) | (d << 6) | (c << 5) | (b << 4) | f; scale = 5u; break;
            }
        }
        else
        {
            switch (bits)
            {
                case 1u: base = 0u; scale = 113u; break;
                case 2u: base = (b << 8) | (b << 3) | (b << 2); scale = 54u; break;
                case 3u: base = (c << 8) | (b << 7) | (c << 2) | (b << 1) | c; scale = 26u; break;
                case 4u: base = (d << 8) | (c << 7) | (b << 6) | (d << 1) | c; scale = 13u; break;
                default: base = (e << 8) | (d << 7) | (c << 6) | (b << 5) | e; scale = 6u; break;
            }
        }

        Types::U32 result = digit * scale + base;

        result ^= a;

        return (a & 0x80u) | (result >> 2);
    }

    Types::U32 UnquantizeWeight(const Range& range, Types::U32 value)
    {
        static constexpr Types::U32 TRIT_ONLY[3] = { 0u, 32u, 63u };
        static constexpr Types::U32 QUINT_ONLY[5] = { 0u, 16u, 32u, 47u, 63u };
        const Types::U32 bits = range.bits;
        Types::U32 result = 0u;

        if (range.trits == 0u && range.quints == 0u)
        {
            result = Replicate(value, bits, 6u);
        }
        else if (bits == 0u)
        {
            result = range.trits != 0u ? TRIT_ONLY[value] : QUINT_ONLY[value];
        }
        else
        {
            const Types::U32 low = value & ((1u << bits) - 1u);
            const Types::U32 digit = value >> bits;
            const Types::U32 a = (low & 1u) != 0u ? 0x7Fu : 0u;
            const Types::U32 b = Bit(low, 1u);
            const Types::U32 c = Bit(low, 2u);
            Types::U32 base = 0u;
            Types::U32 scale = 0u;

            if (range.trits != 0u)
            {
                if (bits == 1u) scale = 50u;
                else if (bits == 2u) { base = (b << 6) | (b << 2) | b; scale = 23u; }
                else { base = (c << 6) | (b << 5) | (c << 1) | b; scale = 11u; }
            }
            else
            {
                if (bits == 1u) scale = 28u;
                else { base = (b << 6) | (b << 1); scale = 13u; }
            }

            result = digit * scale + base;
            result ^= a;
            result = (a & 0x20u) | (result >> 2);
        }

        return result > 32u ? result + 1u : result;
    }

    bool DecodeBlockMode(Types::U32 mode, BlockMode& decoded)
    {
        Types::U32 precision = 0u;
        Types::U32 high = 0u;

        decoded.dualPlane = false;

        if ((mode & 3u) != 0u)
        {
            precision = Bit(mode, 4u) | ((mode & 3u) << 1);
            high = Bit(mode, 9u);
            decoded.dualPlane = Bit(mode, 10u) != 0u;

            const Types::U32 a = Bits(mode, 5u, 6u);
            const Types::U32 b = Bits(mode, 7u, 8u);

            switch (Bits(mode, 2u, 3u))
            {
                case 0u: decoded.width = b + 4u; decoded.height = a + 2u; break;
                case 1u: decoded.width = b + 8u; decoded.height = a + 2u; break;
                case 2u: decoded.width = a + 2u; decoded.height = b + 8u; break;
                default:
                    if (Bit(mode, 8u) != 0u)
                    {
                        decoded.width = Bit(mode, 7u) + 2u;
                        decoded.height = a + 2u;
                    }
                    else
                    {
                        decoded.width = a + 2u;
                        decoded.height = Bit(mode, 7u) + 6u;
                    }
                    break;
            }
        }
        else
        {
            if ((mode & 0xFu) == 0u) return false;

            precision = Bit(mode, 4u) | (Bits(mode, 2u, 3u) << 1);
            high = Bit(mode, 9u);
            decoded.dualPlane = Bit(mode, 10u) != 0u;

            const Types::U32 a = Bits(mode, 5u, 6u);

            switch (Bits(mode, 7u, 8u))
            {
                case 0u: decoded.width = 12u; decoded.height = a + 2u; break;
                case 1u: decoded.width = a + 2u; decoded.height = 12u; break;
                case 2u:
                    decoded.width = a + 6u;
                    decoded.height = Bits(mode, 9u, 10u) + 6u;
                    high = 0u;
                    decoded.dualPlane = false;
                    break;
                default:
                    if (a == 0u)
                    {
                        decoded.width = 6u;
                        decoded.height = 10u;
                    }
                    else if (a == 1u)
                    {
                        decoded.width = 10u;
                        decoded.height = 6u;
                    }
                    else
                    {
                        return false;
                    }
                    break;
            }
        }

        if (precision < 2u) return false;

        decoded.range = precision - 2u + (high != 0u ? WEIGHT_RANGE_HIGH_OFFSET : 0u);

        return true;
    }

    Types::U32 Hash52(Types::U32 value)
    {
        value ^= value >> 15;
        value -= value << 17;
        value += value << 7;
        value += value << 4;
        value ^= value >> 5;
        value += value << 16;
        value ^= value >> 7;
        value ^= value >> 3;
        value ^= value << 6;
        value ^= value >> 17;

        return value;
    }

    Types::U32 SelectPartition(Types::U32 seed, Types::U32 x, Types::U32 y, Types::U32 partitions, bool smallBlock)
    {
        if (smallBlock)
        {
            x <<= 1;
            y <<= 1;
        }

        seed += (partitions - 1u) * 1024u;

        const Types::U32 random = Hash52(seed);
        Types::U32 seeds[8];

        for (Types::U32 index = 0u; index < 8u; ++index)
        {
            const Types::U32 part = (random >> (4u * index)) & 0xFu;

            seeds[index] = part * part;
        }

        Types::U32 shift1 = 0u;
        Types::U32 shift2 = 0u;

        if ((seed & 1u) != 0u)
        {
            shift1 = (seed & 2u) != 0u ? 4u : 5u;
            shift2 = partitions == 3u ? 6u : 5u;
        }
        else
        {
            shift1 = partitions == 3u ? 6u : 5u;
            shift2 = (seed & 2u) != 0u ? 4u : 5u;
        }

        for (Types::U32 index = 0u; index < 8u; ++index) seeds[index] >>= (index & 1u) != 0u ? shift2 : shift1;

        Types::U32 a = (seeds[0] * x + seeds[1] * y + (random >> 14)) & 0x3Fu;
        Types::U32 b = (seeds[2] * x + seeds[3] * y + (random >> 10)) & 0x3Fu;
        Types::U32 c = (seeds[4] * x + seeds[5] * y + (random >> 6)) & 0x3Fu;
        Types::U32 d = (seeds[6] * x + seeds[7] * y + (random >> 2)) & 0x3Fu;

        if (partitions < 4u) d = 0u;
        if (partitions < 3u) c = 0u;

        if (a >= b && a >= c && a >= d) return 0u;
        if (b >= c && b >= d) return 1u;
        if (c >= d) return 2u;

        return 3u;
    }

    Types::I32 Clamp255(Types::I32 value)
    {
        return std::min(std::max(value, 0), 255);
    }

    void TransferSigned(Types::I32& a, Types::I32& b)
    {
        b >>= 1;
        b |= a & 0x80;
        a >>= 1;
        a &= 0x3F;

        if ((a & 0x20) != 0) a -= 0x40;
    }

    void BlueContract(Types::I32 color[4])
    {
        color[0] = (color[0] + color[2]) >> 1;
        color[1] = (color[1] + color[2]) >> 1;
    }

    void Set(Types::I32 color[4], Types::I32 r, Types::I32 g, Types::I32 b, Types::I32 a)
    {
        color[0] = r;
        color[1] = g;
        color[2] = b;
        color[3] = a;
    }

    bool DecodeUnclampedEndpoints(Types::U32 mode, const Types::U32* raw, Types::I32 first[4], Types::I32 second[4])
    {
        Types::I32 v[8];

        for (Types::U32 index = 0u; index < 8u; ++index) v[index] = static_cast<Types::I32>(raw[index]);

        switch (mode)
        {
            case 0u:
                Set(first, v[0], v[0], v[0], 255);
                Set(second, v[1], v[1], v[1], 255);
                return true;
            case 1u:
            {
                const Types::I32 low = (v[0] >> 2) | (v[1] & 0xC0);
                const Types::I32 high = std::min(low + (v[1] & 0x3F), 255);

                Set(first, low, low, low, 255);
                Set(second, high, high, high, 255);
                return true;
            }
            case 4u:
                Set(first, v[0], v[0], v[0], v[2]);
                Set(second, v[1], v[1], v[1], v[3]);
                return true;
            case 5u:
                TransferSigned(v[1], v[0]);
                TransferSigned(v[3], v[2]);
                Set(first, v[0], v[0], v[0], v[2]);
                Set(second, v[0] + v[1], v[0] + v[1], v[0] + v[1], v[2] + v[3]);
                return true;
            case 6u:
                Set(first, (v[0] * v[3]) >> 8, (v[1] * v[3]) >> 8, (v[2] * v[3]) >> 8, 255);
                Set(second, v[0], v[1], v[2], 255);
                return true;
            case 8u:
                if (v[1] + v[3] + v[5] >= v[0] + v[2] + v[4])
                {
                    Set(first, v[0], v[2], v[4], 255);
                    Set(second, v[1], v[3], v[5], 255);
                }
                else
                {
                    Set(first, v[1], v[3], v[5], 255);
                    Set(second, v[0], v[2], v[4], 255);
                    BlueContract(first);
                    BlueContract(second);
                }
                return true;
            case 9u:
                TransferSigned(v[1], v[0]);
                TransferSigned(v[3], v[2]);
                TransferSigned(v[5], v[4]);

                if (v[1] + v[3] + v[5] >= 0)
                {
                    Set(first, v[0], v[2], v[4], 255);
                    Set(second, v[0] + v[1], v[2] + v[3], v[4] + v[5], 255);
                }
                else
                {
                    Set(first, v[0] + v[1], v[2] + v[3], v[4] + v[5], 255);
                    Set(second, v[0], v[2], v[4], 255);
                    BlueContract(first);
                    BlueContract(second);
                }
                return true;
            case 10u:
                Set(first, (v[0] * v[3]) >> 8, (v[1] * v[3]) >> 8, (v[2] * v[3]) >> 8, v[4]);
                Set(second, v[0], v[1], v[2], v[5]);
                return true;
            case 12u:
                if (v[1] + v[3] + v[5] >= v[0] + v[2] + v[4])
                {
                    Set(first, v[0], v[2], v[4], v[6]);
                    Set(second, v[1], v[3], v[5], v[7]);
                }
                else
                {
                    Set(first, v[1], v[3], v[5], v[7]);
                    Set(second, v[0], v[2], v[4], v[6]);
                    BlueContract(first);
                    BlueContract(second);
                }
                return true;
            case 13u:
                TransferSigned(v[1], v[0]);
                TransferSigned(v[3], v[2]);
                TransferSigned(v[5], v[4]);
                TransferSigned(v[7], v[6]);

                if (v[1] + v[3] + v[5] >= 0)
                {
                    Set(first, v[0], v[2], v[4], v[6]);
                    Set(second, v[0] + v[1], v[2] + v[3], v[4] + v[5], v[6] + v[7]);
                }
                else
                {
                    Set(first, v[0] + v[1], v[2] + v[3], v[4] + v[5], v[6] + v[7]);
                    Set(second, v[0], v[2], v[4], v[6]);
                    BlueContract(first);
                    BlueContract(second);
                }
                return true;
            default:
                return false;
        }
    }

    bool DecodeEndpoints(Types::U32 mode, const Types::U32* raw, Types::I32 first[4], Types::I32 second[4])
    {
        if (!DecodeUnclampedEndpoints(mode, raw, first, second)) return false;

        for (Types::U32 channel = 0u; channel < 4u; ++channel)
        {
            first[channel] = Clamp255(first[channel]);
            second[channel] = Clamp255(second[channel]);
        }

        return true;
    }

    void FillError(Types::U32 texels, Types::U16 out[][4])
    {
        for (Types::U32 texel = 0u; texel < texels; ++texel) std::memcpy(out[texel], ERROR_COLOR, sizeof(ERROR_COLOR));
    }

    Types::U32 InfillWeight(const Types::U32* weights, Types::U32 plane, Types::U32 planes, Types::U32 gridWidth, Types::U32 gridHeight,
                            Types::U32 blockWidth, Types::U32 blockHeight, Types::U32 x, Types::U32 y)
    {
        const Types::U32 scaleX = (1024u + blockWidth / 2u) / (blockWidth - 1u);
        const Types::U32 scaleY = (1024u + blockHeight / 2u) / (blockHeight - 1u);
        const Types::U32 gridX = (scaleX * x * (gridWidth - 1u) + 32u) >> 6;
        const Types::U32 gridY = (scaleY * y * (gridHeight - 1u) + 32u) >> 6;
        const Types::U32 cellX = gridX >> 4;
        const Types::U32 cellY = gridY >> 4;
        const Types::U32 fractionX = gridX & 0xFu;
        const Types::U32 fractionY = gridY & 0xFu;
        const Types::U32 weight11 = (fractionX * fractionY + 8u) >> 4;
        const Types::U32 weight10 = fractionY - weight11;
        const Types::U32 weight01 = fractionX - weight11;
        const Types::U32 weight00 = 16u - fractionX - fractionY + weight11;
        const auto at = [&](Types::U32 column, Types::U32 row) {
            column = std::min(column, gridWidth - 1u);
            row = std::min(row, gridHeight - 1u);

            return weights[(row * gridWidth + column) * planes + plane];
        };

        return (at(cellX, cellY) * weight00 + at(cellX + 1u, cellY) * weight01 + at(cellX, cellY + 1u) * weight10 +
                at(cellX + 1u, cellY + 1u) * weight11 + 8u) >>
               4;
    }
}

bool Astc::BlockSize(Types::U32 format, Types::U32& width, Types::U32& height)
{
    if (format < FORMAT_FIRST || format > FORMAT_LAST) return false;

    width = BLOCK_SIZES[format - FORMAT_FIRST][0];
    height = BLOCK_SIZES[format - FORMAT_FIRST][1];

    return true;
}

void Astc::DecodeBlock(const Types::U8* block, Types::U32 blockWidth, Types::U32 blockHeight, bool srgb, Types::U16 texels[][4])
{
    const Types::U32 texelCount = blockWidth * blockHeight;
    const Types::U32 mode = ReadBits(block, 0u, BLOCK_MODE_BITS, BLOCK_BITS);

    if ((mode & VOID_EXTENT_MASK) == VOID_EXTENT_MODE)
    {
        const Types::U32 lowS = ReadBits(block, 12u, VOID_EXTENT_COORDINATE_BITS, BLOCK_BITS);
        const Types::U32 highS = ReadBits(block, 25u, VOID_EXTENT_COORDINATE_BITS, BLOCK_BITS);
        const Types::U32 lowT = ReadBits(block, 38u, VOID_EXTENT_COORDINATE_BITS, BLOCK_BITS);
        const Types::U32 highT = ReadBits(block, 51u, VOID_EXTENT_COORDINATE_BITS, BLOCK_BITS);
        const bool unbounded = lowS == VOID_EXTENT_ALL_ONES && highS == VOID_EXTENT_ALL_ONES && lowT == VOID_EXTENT_ALL_ONES &&
                               highT == VOID_EXTENT_ALL_ONES;

        if ((mode & VOID_EXTENT_HDR) != 0u || ReadBits(block, 10u, 2u, BLOCK_BITS) != 3u || (!unbounded && (lowS >= highS || lowT >= highT)))
        {
            FillError(texelCount, texels);

            return;
        }

        Types::U16 color[4];

        for (Types::U32 channel = 0u; channel < 4u; ++channel)
        {
            color[channel] = static_cast<Types::U16>(ReadBits(block, VOID_EXTENT_COLOR_OFFSET + channel * 16u, 16u, BLOCK_BITS));
        }

        for (Types::U32 texel = 0u; texel < texelCount; ++texel) std::memcpy(texels[texel], color, sizeof(color));

        return;
    }

    BlockMode grid = {};

    if (!DecodeBlockMode(mode, grid) || grid.width > blockWidth || grid.height > blockHeight)
    {
        FillError(texelCount, texels);

        return;
    }

    const Types::U32 planes = grid.dualPlane ? 2u : 1u;
    const Types::U32 weightCount = grid.width * grid.height * planes;
    const Range& weightRange = RANGES[grid.range];
    const Types::U32 weightBits = SequenceBits(weightRange, weightCount);
    const Types::U32 partitions = ReadBits(block, 11u, 2u, BLOCK_BITS) + 1u;

    if (weightCount > MAX_WEIGHTS || weightBits < MIN_WEIGHT_BITS || weightBits > MAX_WEIGHT_BITS || (grid.dualPlane && partitions == MAX_PARTITIONS))
    {
        FillError(texelCount, texels);

        return;
    }

    Types::U32 modes[MAX_PARTITIONS] = {};
    Types::U32 seed = 0u;
    Types::U32 colorStart = SINGLE_PARTITION_COLOR_START;
    Types::U32 extraBits = 0u;

    if (partitions == 1u)
    {
        modes[0] = ReadBits(block, 13u, 4u, BLOCK_BITS);
    }
    else
    {
        seed = ReadBits(block, 13u, 10u, BLOCK_BITS);
        colorStart = MULTI_PARTITION_COLOR_START;

        const Types::U32 selector = ReadBits(block, 23u, 6u, BLOCK_BITS);

        if ((selector & 3u) == 0u)
        {
            for (Types::U32 partition = 0u; partition < partitions; ++partition) modes[partition] = selector >> 2;
        }
        else
        {
            extraBits = 3u * partitions - 4u;

            const Types::U32 baseClass = (selector & 3u) - 1u;
            const Types::U32 combined = (selector >> 2) | (ReadBits(block, BLOCK_BITS - weightBits - extraBits, extraBits, BLOCK_BITS) << 4);

            for (Types::U32 partition = 0u; partition < partitions; ++partition)
            {
                const Types::U32 classOffset = (combined >> partition) & 1u;
                const Types::U32 low = (combined >> (partitions + 2u * partition)) & 3u;

                modes[partition] = ((baseClass + classOffset) << 2) | low;
            }
        }
    }

    const Types::U32 planeBits = grid.dualPlane ? 2u : 0u;
    const Types::U32 component = grid.dualPlane ? ReadBits(block, BLOCK_BITS - weightBits - extraBits - planeBits, 2u, BLOCK_BITS) : 0u;
    Types::U32 colorCount = 0u;

    for (Types::U32 partition = 0u; partition < partitions; ++partition) colorCount += ((modes[partition] >> 2) + 1u) * 2u;

    const Types::I32 available = static_cast<Types::I32>(BLOCK_BITS) - static_cast<Types::I32>(weightBits + extraBits + planeBits + colorStart);

    if (colorCount > MAX_COLOR_VALUES || available <= 0)
    {
        FillError(texelCount, texels);

        return;
    }

    Types::I32 colorRange = -1;

    for (Types::I32 range = static_cast<Types::I32>(RANGE_COUNT) - 1; range >= 0; --range)
    {
        if (SequenceBits(RANGES[range], colorCount) <= static_cast<Types::U32>(available))
        {
            colorRange = range;
            break;
        }
    }

    if (colorRange < static_cast<Types::I32>(MIN_COLOR_RANGE))
    {
        FillError(texelCount, texels);

        return;
    }

    Types::U32 colors[MAX_COLOR_VALUES] = {};

    DecodeSequence(block, colorStart, RANGES[colorRange], colorCount, colors);

    for (Types::U32 index = 0u; index < colorCount; ++index) colors[index] = UnquantizeColor(RANGES[colorRange], colors[index]);

    Types::U8 reversed[Astc::BLOCK_BYTES];

    for (Types::U32 index = 0u; index < Astc::BLOCK_BYTES; ++index) reversed[index] = ReverseByte(block[Astc::BLOCK_BYTES - 1u - index]);

    Types::U32 weights[MAX_WEIGHTS] = {};

    DecodeSequence(reversed, 0u, weightRange, weightCount, weights);

    for (Types::U32 index = 0u; index < weightCount; ++index) weights[index] = UnquantizeWeight(weightRange, weights[index]);

    Types::I32 first[MAX_PARTITIONS][4] = {};
    Types::I32 second[MAX_PARTITIONS][4] = {};
    bool valid[MAX_PARTITIONS] = {};
    Types::U32 consumed = 0u;

    for (Types::U32 partition = 0u; partition < partitions; ++partition)
    {
        Types::U32 raw[8] = {};
        const Types::U32 values = ((modes[partition] >> 2) + 1u) * 2u;

        for (Types::U32 index = 0u; index < values; ++index) raw[index] = colors[consumed + index];

        consumed += values;
        valid[partition] = DecodeEndpoints(modes[partition], raw, first[partition], second[partition]);
    }

    const bool smallBlock = texelCount < SMALL_BLOCK_TEXELS;

    for (Types::U32 y = 0u; y < blockHeight; ++y)
    {
        for (Types::U32 x = 0u; x < blockWidth; ++x)
        {
            const Types::U32 partition = partitions == 1u ? 0u : SelectPartition(seed, x, y, partitions, smallBlock);

            if (!valid[partition])
            {
                std::memcpy(texels[y * blockWidth + x], ERROR_COLOR, sizeof(ERROR_COLOR));
                continue;
            }

            const Types::U32 plane0 = InfillWeight(weights, 0u, planes, grid.width, grid.height, blockWidth, blockHeight, x, y);
            const Types::U32 plane1 = grid.dualPlane ? InfillWeight(weights, 1u, planes, grid.width, grid.height, blockWidth, blockHeight, x, y) : 0u;
            Types::U16* texel = texels[y * blockWidth + x];

            for (Types::U32 channel = 0u; channel < 4u; ++channel)
            {
                const Types::U32 weight = grid.dualPlane && channel == component ? plane1 : plane0;
                const Types::U32 low = static_cast<Types::U32>(first[partition][channel]);
                const Types::U32 high = static_cast<Types::U32>(second[partition][channel]);
                const Types::U32 expandedLow = srgb ? ((low << 8) | 0x80u) : ((low << 8) | low);
                const Types::U32 expandedHigh = srgb ? ((high << 8) | 0x80u) : ((high << 8) | high);

                texel[channel] = static_cast<Types::U16>((expandedLow * (FULL_WEIGHT - weight) + expandedHigh * weight + 32u) >> 6);
            }
        }
    }
}
