#pragma once

#include "BigNum.hpp"
#include "Crypto.hpp"
#include "Types.hpp"

namespace Rsa
{
    static constexpr Types::U32 MIN_BITS = 512;
    static constexpr Types::U32 MAX_BITS = BigNum::MAX_BITS;
    static constexpr Types::U32 MAX_MODULUS_BYTES = MAX_BITS / 8;
    static constexpr Types::U64 DEFAULT_PUBLIC_EXPONENT = 65537;
    static constexpr Types::U32 PRIME_DISTANCE_MARGIN_BITS = 100;
    static constexpr Types::U32 KEY_GENERATION_ATTEMPTS = 64;
    static constexpr Types::U32 PKCS1_MIN_PADDING_BYTES = 8;
    static constexpr Types::U32 PKCS1_OVERHEAD_BYTES = 11;

    struct PublicKey
    {
        BigNum::Number modulus;
        BigNum::Number exponent;
        Types::U32 bits;
    };

    struct PrivateKey
    {
        BigNum::Number modulus;
        BigNum::Number publicExponent;
        BigNum::Number privateExponent;
        BigNum::Number primeP;
        BigNum::Number primeQ;
        BigNum::Number exponentP;
        BigNum::Number exponentQ;
        BigNum::Number coefficient;
        Types::U32 bits;
    };

    Types::U32 ModulusBytes(Types::U32 bits);
    bool KeySizeSupported(Types::U32 bits);

    bool GenerateKey(Types::U32 bits, Types::U64 publicExponent, Crypto::Drbg& drbg, PrivateKey& key);
    bool CompleteKey(PrivateKey& key);
    bool ValidateKey(const PrivateKey& key, Crypto::Drbg& drbg);
    void PublicFromPrivate(const PrivateKey& key, PublicKey& publicKey);

    bool RawPublic(const PublicKey& key, const Types::U8* input, Types::U32 length, Types::U8* output);
    bool RawPrivate(const PrivateKey& key, const Types::U8* input, Types::U32 length, Types::U8* output);

    bool DigestInfoPrefix(Crypto::Digest digest, const Types::U8*& prefix, Types::U32& length);

    bool SignPkcs1(const PrivateKey& key, Crypto::Digest digest, const Types::U8* hash, Types::U32 hashLength, Types::U8* signature);
    bool VerifyPkcs1(const PublicKey& key, Crypto::Digest digest, const Types::U8* hash, Types::U32 hashLength,
                     const Types::U8* signature, Types::U32 signatureLength);

    bool SignPss(const PrivateKey& key, Crypto::Digest digest, const Types::U8* hash, Types::U32 saltLength, Crypto::Drbg& drbg,
                 Types::U8* signature);
    bool VerifyPss(const PublicKey& key, Crypto::Digest digest, const Types::U8* hash, Types::U32 saltLength,
                   const Types::U8* signature, Types::U32 signatureLength);

    bool EncryptPkcs1(const PublicKey& key, const Types::U8* message, Types::U32 length, Crypto::Drbg& drbg, Types::U8* output);
    bool DecryptPkcs1(const PrivateKey& key, const Types::U8* input, Types::U32 length, Types::U8* message,
                      Types::U32& messageLength);

    bool EncryptOaep(const PublicKey& key, Crypto::Digest digest, Crypto::Digest maskDigest, const Types::U8* message,
                     Types::U32 length, Crypto::Drbg& drbg, Types::U8* output);
    bool DecryptOaep(const PrivateKey& key, Crypto::Digest digest, Crypto::Digest maskDigest, const Types::U8* input,
                     Types::U32 length, Types::U8* message, Types::U32& messageLength);
}
