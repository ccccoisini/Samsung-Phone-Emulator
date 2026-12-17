#pragma once

#include "Types.hpp"

namespace Crypto
{
    enum class Digest : Types::U32
    {
        None = 0,
        Md5 = 1,
        Sha1 = 2,
        Sha224 = 3,
        Sha256 = 4,
        Sha384 = 5,
        Sha512 = 6
    };

    static constexpr Types::U32 MD5_DIGEST_BYTES = 16;
    static constexpr Types::U32 SHA1_DIGEST_BYTES = 20;
    static constexpr Types::U32 SHA224_DIGEST_BYTES = 28;
    static constexpr Types::U32 SHA256_DIGEST_BYTES = 32;
    static constexpr Types::U32 SHA384_DIGEST_BYTES = 48;
    static constexpr Types::U32 SHA512_DIGEST_BYTES = 64;
    static constexpr Types::U32 MAX_DIGEST_BYTES = 64;

    static constexpr Types::U32 SMALL_BLOCK_BYTES = 64;
    static constexpr Types::U32 LARGE_BLOCK_BYTES = 128;
    static constexpr Types::U32 MAX_BLOCK_BYTES = 128;

    static constexpr Types::U32 AES_BLOCK_BYTES = 16;
    static constexpr Types::U32 AES_MAX_ROUNDS = 14;
    static constexpr Types::U32 AES_ROUND_KEY_BYTES = (AES_MAX_ROUNDS + 1) * AES_BLOCK_BYTES;

    static constexpr Types::U32 DRBG_KEY_BYTES = SHA256_DIGEST_BYTES;
    static constexpr Types::U32 DRBG_MIN_ENTROPY_BYTES = 32;
    static constexpr Types::U64 DRBG_RESEED_INTERVAL = 1ull << 32;
    static constexpr Types::U32 DRBG_MAX_REQUEST_BYTES = 65536;

    static constexpr Types::U32 HOST_ENTROPY_CHUNK_BYTES = 256;

    struct HashContext
    {
        Digest digest;
        Types::U32 state32[8];
        Types::U64 state64[8];
        Types::U64 length;
        Types::U32 bufferLength;
        Types::U8 buffer[MAX_BLOCK_BYTES];
    };

    struct HmacContext
    {
        HashContext inner;
        HashContext outer;
    };

    struct AesKeySchedule
    {
        Types::U32 rounds;
        Types::U8 roundKeys[AES_ROUND_KEY_BYTES];
    };

    struct Drbg
    {
        Types::U8 key[DRBG_KEY_BYTES];
        Types::U8 value[DRBG_KEY_BYTES];
        Types::U64 reseedCounter;
        bool instantiated;
    };

    Types::U32 DigestBytes(Digest digest);
    Types::U32 BlockBytes(Digest digest);
    bool DigestSupported(Digest digest);

    bool HashInit(HashContext& context, Digest digest);
    void HashUpdate(HashContext& context, const Types::U8* data, Types::U64 length);
    void HashFinal(HashContext& context, Types::U8* digest);
    bool Hash(Digest digest, const Types::U8* data, Types::U64 length, Types::U8* output);

    bool HmacInit(HmacContext& context, Digest digest, const Types::U8* key, Types::U32 keyLength);
    void HmacUpdate(HmacContext& context, const Types::U8* data, Types::U64 length);
    void HmacFinal(HmacContext& context, Types::U8* mac);
    bool Hmac(Digest digest, const Types::U8* key, Types::U32 keyLength, const Types::U8* data, Types::U64 length,
              Types::U8* mac);

    bool Mgf1(Digest digest, const Types::U8* seed, Types::U32 seedLength, Types::U8* mask, Types::U32 maskLength);

    bool AesExpandKey(const Types::U8* key, Types::U32 keyLength, AesKeySchedule& schedule);
    void AesEncryptBlock(const AesKeySchedule& schedule, const Types::U8* input, Types::U8* output);
    void AesDecryptBlock(const AesKeySchedule& schedule, const Types::U8* input, Types::U8* output);

    void GhashMultiply(Types::U8* accumulator, const Types::U8* subkey);
    void GhashAbsorb(Types::U8* accumulator, const Types::U8* subkey, const Types::U8* block, Types::U32 length);
    void GcmIncrementCounter(Types::U8* counter);

    bool DrbgInstantiate(Drbg& drbg, const Types::U8* entropy, Types::U32 entropyLength, const Types::U8* personalization,
                         Types::U32 personalizationLength);
    bool DrbgGenerate(Drbg& drbg, Types::U8* output, Types::U32 length, const Types::U8* additional,
                      Types::U32 additionalLength);

    bool HostEntropy(Types::U8* output, Types::U32 length);

    bool ConstantTimeEqual(const Types::U8* left, const Types::U8* right, Types::U32 length);
    void SecureZero(void* data, Types::U64 length);
}
