#pragma once

#include "Crypto.hpp"
#include "Types.hpp"

namespace BigNum
{
    static constexpr Types::U32 LIMB_BITS = 64;
    static constexpr Types::U32 MAX_BITS = 4096;
    static constexpr Types::U32 MAX_LIMBS = MAX_BITS / LIMB_BITS;
    static constexpr Types::U32 WIDE_LIMBS = MAX_LIMBS * 2 + 2;
    static constexpr Types::U32 MAX_BYTES = WIDE_LIMBS * 8;

    static constexpr Types::U32 SMALL_PRIME_COUNT = 2048;
    static constexpr Types::U32 EXPONENT_WINDOW_BITS = 4;
    static constexpr Types::U32 EXPONENT_TABLE_SIZE = 1u << EXPONENT_WINDOW_BITS;
    static constexpr Types::U32 RANDOM_RANGE_ATTEMPTS = 256;
    static constexpr Types::U32 PRIME_SEARCH_ATTEMPTS = 4096;
    static constexpr Types::U32 PRIME_SEARCH_SPAN = 1u << 16;

    struct Number
    {
        Types::U64 limbs[WIDE_LIMBS];
    };

    struct Montgomery
    {
        Number modulus;
        Number rSquared;
        Number rCubed;
        Number one;
        Types::U64 inverse;
        Types::U32 limbs;
        Types::U32 bits;
    };

    void Zero(Number& value);
    void SetU64(Number& value, Types::U64 small);
    bool FromBytes(Number& value, const Types::U8* bytes, Types::U32 length);
    bool ToBytes(const Number& value, Types::U8* bytes, Types::U32 length);
    Types::U32 ByteLength(const Number& value);

    Types::U32 BitLength(const Number& value);
    bool TestBit(const Number& value, Types::U32 bit);
    void SetBit(Number& value, Types::U32 bit);
    bool IsZero(const Number& value);
    bool IsOdd(const Number& value);
    bool EqualsU64(const Number& value, Types::U64 small);
    int Compare(const Number& left, const Number& right);

    Types::U64 Add(Number& result, const Number& left, const Number& right);
    Types::U64 Sub(Number& result, const Number& left, const Number& right);
    Types::U64 AddU64(Number& value, Types::U64 small);
    Types::U64 SubU64(Number& value, Types::U64 small);
    bool Mul(Number& result, const Number& left, const Number& right);
    void ShiftLeft(Number& value, Types::U32 bits);
    void ShiftRight(Number& value, Types::U32 bits);
    bool Mod(Number& result, const Number& value, const Number& modulus);
    Types::U64 DivU64(Number& quotient, const Number& value, Types::U64 divisor);
    Types::U64 ModU64(const Number& value, Types::U64 divisor);

    bool MontgomeryInit(Montgomery& context, const Number& modulus);
    void MontgomeryMultiply(const Montgomery& context, Number& result, const Number& left, const Number& right);
    void ToMontgomery(const Montgomery& context, Number& result, const Number& value);
    bool ReduceWideToMontgomery(const Montgomery& context, Number& result, const Number& value);
    void FromMontgomery(const Montgomery& context, Number& result, const Number& value);

    void ModAdd(const Montgomery& context, Number& result, const Number& left, const Number& right);
    void ModSub(const Montgomery& context, Number& result, const Number& left, const Number& right);
    void ModMultiply(const Montgomery& context, Number& result, const Number& left, const Number& right);
    void ModExp(const Montgomery& context, Number& result, const Number& base, const Number& exponent, Types::U32 exponentBits);
    void ModExpMontgomery(const Montgomery& context, Number& result, const Number& baseMontgomery, const Number& exponent,
                          Types::U32 exponentBits);
    void ModInversePrime(const Montgomery& context, Number& result, const Number& value);

    bool RandomBits(Number& value, Types::U32 bits, Crypto::Drbg& drbg);
    bool RandomRange(Number& value, const Number& upper, Crypto::Drbg& drbg);

    bool IsProbablePrime(const Number& candidate, Types::U32 rounds, Crypto::Drbg& drbg);
    Types::U32 MillerRabinRounds(Types::U32 bits);
    bool GeneratePrime(Number& prime, Types::U32 bits, Types::U64 publicExponent, Crypto::Drbg& drbg);
    Types::U64 GcdU64(Types::U64 left, Types::U64 right);
}
