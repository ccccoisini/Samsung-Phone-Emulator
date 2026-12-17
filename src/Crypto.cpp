#include "Crypto.hpp"

#include <cstring>
#include <sys/random.h>
#include <unistd.h>

#if defined(__ARM_FEATURE_AES) || defined(__ARM_FEATURE_CRYPTO)
#include <arm_neon.h>
#endif

static constexpr Types::U32 SHA256_ROUNDS = 64;
static constexpr Types::U32 SHA512_ROUNDS = 80;
static constexpr Types::U32 SHA1_ROUNDS = 80;
static constexpr Types::U32 MD5_ROUNDS = 64;

static const Types::U32 SHA256_CONSTANTS[SHA256_ROUNDS] =
{
    0x428A2F98, 0x71374491, 0xB5C0FBCF, 0xE9B5DBA5, 0x3956C25B, 0x59F111F1, 0x923F82A4, 0xAB1C5ED5,
    0xD807AA98, 0x12835B01, 0x243185BE, 0x550C7DC3, 0x72BE5D74, 0x80DEB1FE, 0x9BDC06A7, 0xC19BF174,
    0xE49B69C1, 0xEFBE4786, 0x0FC19DC6, 0x240CA1CC, 0x2DE92C6F, 0x4A7484AA, 0x5CB0A9DC, 0x76F988DA,
    0x983E5152, 0xA831C66D, 0xB00327C8, 0xBF597FC7, 0xC6E00BF3, 0xD5A79147, 0x06CA6351, 0x14292967,
    0x27B70A85, 0x2E1B2138, 0x4D2C6DFC, 0x53380D13, 0x650A7354, 0x766A0ABB, 0x81C2C92E, 0x92722C85,
    0xA2BFE8A1, 0xA81A664B, 0xC24B8B70, 0xC76C51A3, 0xD192E819, 0xD6990624, 0xF40E3585, 0x106AA070,
    0x19A4C116, 0x1E376C08, 0x2748774C, 0x34B0BCB5, 0x391C0CB3, 0x4ED8AA4A, 0x5B9CCA4F, 0x682E6FF3,
    0x748F82EE, 0x78A5636F, 0x84C87814, 0x8CC70208, 0x90BEFFFA, 0xA4506CEB, 0xBEF9A3F7, 0xC67178F2
};

static const Types::U64 SHA512_CONSTANTS[SHA512_ROUNDS] =
{
    0x428A2F98D728AE22ull, 0x7137449123EF65CDull, 0xB5C0FBCFEC4D3B2Full, 0xE9B5DBA58189DBBCull,
    0x3956C25BF348B538ull, 0x59F111F1B605D019ull, 0x923F82A4AF194F9Bull, 0xAB1C5ED5DA6D8118ull,
    0xD807AA98A3030242ull, 0x12835B0145706FBEull, 0x243185BE4EE4B28Cull, 0x550C7DC3D5FFB4E2ull,
    0x72BE5D74F27B896Full, 0x80DEB1FE3B1696B1ull, 0x9BDC06A725C71235ull, 0xC19BF174CF692694ull,
    0xE49B69C19EF14AD2ull, 0xEFBE4786384F25E3ull, 0x0FC19DC68B8CD5B5ull, 0x240CA1CC77AC9C65ull,
    0x2DE92C6F592B0275ull, 0x4A7484AA6EA6E483ull, 0x5CB0A9DCBD41FBD4ull, 0x76F988DA831153B5ull,
    0x983E5152EE66DFABull, 0xA831C66D2DB43210ull, 0xB00327C898FB213Full, 0xBF597FC7BEEF0EE4ull,
    0xC6E00BF33DA88FC2ull, 0xD5A79147930AA725ull, 0x06CA6351E003826Full, 0x142929670A0E6E70ull,
    0x27B70A8546D22FFCull, 0x2E1B21385C26C926ull, 0x4D2C6DFC5AC42AEDull, 0x53380D139D95B3DFull,
    0x650A73548BAF63DEull, 0x766A0ABB3C77B2A8ull, 0x81C2C92E47EDAEE6ull, 0x92722C851482353Bull,
    0xA2BFE8A14CF10364ull, 0xA81A664BBC423001ull, 0xC24B8B70D0F89791ull, 0xC76C51A30654BE30ull,
    0xD192E819D6EF5218ull, 0xD69906245565A910ull, 0xF40E35855771202Aull, 0x106AA07032BBD1B8ull,
    0x19A4C116B8D2D0C8ull, 0x1E376C085141AB53ull, 0x2748774CDF8EEB99ull, 0x34B0BCB5E19B48A8ull,
    0x391C0CB3C5C95A63ull, 0x4ED8AA4AE3418ACBull, 0x5B9CCA4F7763E373ull, 0x682E6FF3D6B2B8A3ull,
    0x748F82EE5DEFB2FCull, 0x78A5636F43172F60ull, 0x84C87814A1F0AB72ull, 0x8CC702081A6439ECull,
    0x90BEFFFA23631E28ull, 0xA4506CEBDE82BDE9ull, 0xBEF9A3F7B2C67915ull, 0xC67178F2E372532Bull,
    0xCA273ECEEA26619Cull, 0xD186B8C721C0C207ull, 0xEADA7DD6CDE0EB1Eull, 0xF57D4F7FEE6ED178ull,
    0x06F067AA72176FBAull, 0x0A637DC5A2C898A6ull, 0x113F9804BEF90DAEull, 0x1B710B35131C471Bull,
    0x28DB77F523047D84ull, 0x32CAAB7B40C72493ull, 0x3C9EBE0A15C9BEBCull, 0x431D67C49C100D4Cull,
    0x4CC5D4BECB3E42B6ull, 0x597F299CFC657E2Aull, 0x5FCB6FAB3AD6FAECull, 0x6C44198C4A475817ull
};

static const Types::U32 SHA224_INITIAL[8] =
{
    0xC1059ED8, 0x367CD507, 0x3070DD17, 0xF70E5939, 0xFFC00B31, 0x68581511, 0x64F98FA7, 0xBEFA4FA4
};

static const Types::U32 SHA256_INITIAL[8] =
{
    0x6A09E667, 0xBB67AE85, 0x3C6EF372, 0xA54FF53A, 0x510E527F, 0x9B05688C, 0x1F83D9AB, 0x5BE0CD19
};

static const Types::U64 SHA384_INITIAL[8] =
{
    0xCBBB9D5DC1059ED8ull, 0x629A292A367CD507ull, 0x9159015A3070DD17ull, 0x152FECD8F70E5939ull,
    0x67332667FFC00B31ull, 0x8EB44A8768581511ull, 0xDB0C2E0D64F98FA7ull, 0x47B5481DBEFA4FA4ull
};

static const Types::U64 SHA512_INITIAL[8] =
{
    0x6A09E667F3BCC908ull, 0xBB67AE8584CAA73Bull, 0x3C6EF372FE94F82Bull, 0xA54FF53A5F1D36F1ull,
    0x510E527FADE682D1ull, 0x9B05688C2B3E6C1Full, 0x1F83D9ABFB41BD6Bull, 0x5BE0CD19137E2179ull
};

static const Types::U32 SHA1_INITIAL[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };

static const Types::U32 MD5_INITIAL[4] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476 };

static const Types::U32 MD5_SHIFTS[MD5_ROUNDS] =
{
    7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
    5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
    4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
    6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21
};

static const Types::U32 MD5_CONSTANTS[MD5_ROUNDS] =
{
    0xD76AA478, 0xE8C7B756, 0x242070DB, 0xC1BDCEEE, 0xF57C0FAF, 0x4787C62A, 0xA8304613, 0xFD469501,
    0x698098D8, 0x8B44F7AF, 0xFFFF5BB1, 0x895CD7BE, 0x6B901122, 0xFD987193, 0xA679438E, 0x49B40821,
    0xF61E2562, 0xC040B340, 0x265E5A51, 0xE9B6C7AA, 0xD62F105D, 0x02441453, 0xD8A1E681, 0xE7D3FBC8,
    0x21E1CDE6, 0xC33707D6, 0xF4D50D87, 0x455A14ED, 0xA9E3E905, 0xFCEFA3F8, 0x676F02D9, 0x8D2A4C8A,
    0xFFFA3942, 0x8771F681, 0x6D9D6122, 0xFDE5380C, 0xA4BEEA44, 0x4BDECFA9, 0xF6BB4B60, 0xBEBFBC70,
    0x289B7EC6, 0xEAA127FA, 0xD4EF3085, 0x04881D05, 0xD9D4D039, 0xE6DB99E5, 0x1FA27CF8, 0xC4AC5665,
    0xF4292244, 0x432AFF97, 0xAB9423A7, 0xFC93A039, 0x655B59C3, 0x8F0CCC92, 0xFFEFF47D, 0x85845DD1,
    0x6FA87E4F, 0xFE2CE6E0, 0xA3014314, 0x4E0811A1, 0xF7537E82, 0xBD3AF235, 0x2AD7D2BB, 0xEB86D391
};

static const Types::U8 AES_SBOX[256] =
{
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

static const Types::U8 AES_INVERSE_SBOX[256] =
{
    0x52, 0x09, 0x6A, 0xD5, 0x30, 0x36, 0xA5, 0x38, 0xBF, 0x40, 0xA3, 0x9E, 0x81, 0xF3, 0xD7, 0xFB,
    0x7C, 0xE3, 0x39, 0x82, 0x9B, 0x2F, 0xFF, 0x87, 0x34, 0x8E, 0x43, 0x44, 0xC4, 0xDE, 0xE9, 0xCB,
    0x54, 0x7B, 0x94, 0x32, 0xA6, 0xC2, 0x23, 0x3D, 0xEE, 0x4C, 0x95, 0x0B, 0x42, 0xFA, 0xC3, 0x4E,
    0x08, 0x2E, 0xA1, 0x66, 0x28, 0xD9, 0x24, 0xB2, 0x76, 0x5B, 0xA2, 0x49, 0x6D, 0x8B, 0xD1, 0x25,
    0x72, 0xF8, 0xF6, 0x64, 0x86, 0x68, 0x98, 0x16, 0xD4, 0xA4, 0x5C, 0xCC, 0x5D, 0x65, 0xB6, 0x92,
    0x6C, 0x70, 0x48, 0x50, 0xFD, 0xED, 0xB9, 0xDA, 0x5E, 0x15, 0x46, 0x57, 0xA7, 0x8D, 0x9D, 0x84,
    0x90, 0xD8, 0xAB, 0x00, 0x8C, 0xBC, 0xD3, 0x0A, 0xF7, 0xE4, 0x58, 0x05, 0xB8, 0xB3, 0x45, 0x06,
    0xD0, 0x2C, 0x1E, 0x8F, 0xCA, 0x3F, 0x0F, 0x02, 0xC1, 0xAF, 0xBD, 0x03, 0x01, 0x13, 0x8A, 0x6B,
    0x3A, 0x91, 0x11, 0x41, 0x4F, 0x67, 0xDC, 0xEA, 0x97, 0xF2, 0xCF, 0xCE, 0xF0, 0xB4, 0xE6, 0x73,
    0x96, 0xAC, 0x74, 0x22, 0xE7, 0xAD, 0x35, 0x85, 0xE2, 0xF9, 0x37, 0xE8, 0x1C, 0x75, 0xDF, 0x6E,
    0x47, 0xF1, 0x1A, 0x71, 0x1D, 0x29, 0xC5, 0x89, 0x6F, 0xB7, 0x62, 0x0E, 0xAA, 0x18, 0xBE, 0x1B,
    0xFC, 0x56, 0x3E, 0x4B, 0xC6, 0xD2, 0x79, 0x20, 0x9A, 0xDB, 0xC0, 0xFE, 0x78, 0xCD, 0x5A, 0xF4,
    0x1F, 0xDD, 0xA8, 0x33, 0x88, 0x07, 0xC7, 0x31, 0xB1, 0x12, 0x10, 0x59, 0x27, 0x80, 0xEC, 0x5F,
    0x60, 0x51, 0x7F, 0xA9, 0x19, 0xB5, 0x4A, 0x0D, 0x2D, 0xE5, 0x7A, 0x9F, 0x93, 0xC9, 0x9C, 0xEF,
    0xA0, 0xE0, 0x3B, 0x4D, 0xAE, 0x2A, 0xF5, 0xB0, 0xC8, 0xEB, 0xBB, 0x3C, 0x83, 0x53, 0x99, 0x61,
    0x17, 0x2B, 0x04, 0x7E, 0xBA, 0x77, 0xD6, 0x26, 0xE1, 0x69, 0x14, 0x63, 0x55, 0x21, 0x0C, 0x7D
};

static Types::U32 RotateRight32(Types::U32 value, Types::U32 amount)
{
    return (value >> amount) | (value << (32 - amount));
}

static Types::U32 RotateLeft32(Types::U32 value, Types::U32 amount)
{
    return (value << amount) | (value >> (32 - amount));
}

static Types::U64 RotateRight64(Types::U64 value, Types::U32 amount)
{
    return (value >> amount) | (value << (64 - amount));
}

static Types::U32 LoadBe32(const Types::U8* source)
{
    return (static_cast<Types::U32>(source[0]) << 24) | (static_cast<Types::U32>(source[1]) << 16) |
           (static_cast<Types::U32>(source[2]) << 8) | static_cast<Types::U32>(source[3]);
}

static Types::U32 LoadLe32(const Types::U8* source)
{
    return static_cast<Types::U32>(source[0]) | (static_cast<Types::U32>(source[1]) << 8) |
           (static_cast<Types::U32>(source[2]) << 16) | (static_cast<Types::U32>(source[3]) << 24);
}

static Types::U64 LoadBe64(const Types::U8* source)
{
    return (static_cast<Types::U64>(LoadBe32(source)) << 32) | static_cast<Types::U64>(LoadBe32(source + 4));
}

static void StoreBe32(Types::U8* destination, Types::U32 value)
{
    destination[0] = static_cast<Types::U8>(value >> 24);
    destination[1] = static_cast<Types::U8>(value >> 16);
    destination[2] = static_cast<Types::U8>(value >> 8);
    destination[3] = static_cast<Types::U8>(value);
}

static void StoreLe32(Types::U8* destination, Types::U32 value)
{
    destination[0] = static_cast<Types::U8>(value);
    destination[1] = static_cast<Types::U8>(value >> 8);
    destination[2] = static_cast<Types::U8>(value >> 16);
    destination[3] = static_cast<Types::U8>(value >> 24);
}

static void StoreBe64(Types::U8* destination, Types::U64 value)
{
    StoreBe32(destination, static_cast<Types::U32>(value >> 32));
    StoreBe32(destination + 4, static_cast<Types::U32>(value));
}

static void Md5Compress(Types::U32* state, const Types::U8* block)
{
    Types::U32 words[16];

    for (Types::U32 index = 0; index < 16; ++index) words[index] = LoadLe32(block + index * 4);

    Types::U32 a = state[0];
    Types::U32 b = state[1];
    Types::U32 c = state[2];
    Types::U32 d = state[3];

    for (Types::U32 index = 0; index < MD5_ROUNDS; ++index)
    {
        Types::U32 mixed = 0;
        Types::U32 wordIndex = 0;

        if (index < 16)
        {
            mixed = (b & c) | (~b & d);
            wordIndex = index;
        }
        else if (index < 32)
        {
            mixed = (d & b) | (~d & c);
            wordIndex = (5 * index + 1) % 16;
        }
        else if (index < 48)
        {
            mixed = b ^ c ^ d;
            wordIndex = (3 * index + 5) % 16;
        }
        else
        {
            mixed = c ^ (b | ~d);
            wordIndex = (7 * index) % 16;
        }

        const Types::U32 rotated = RotateLeft32(a + mixed + MD5_CONSTANTS[index] + words[wordIndex], MD5_SHIFTS[index]);

        a = d;
        d = c;
        c = b;
        b = b + rotated;
    }

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
}

static void Sha1Compress(Types::U32* state, const Types::U8* block)
{
    Types::U32 words[SHA1_ROUNDS];

    for (Types::U32 index = 0; index < 16; ++index) words[index] = LoadBe32(block + index * 4);

    for (Types::U32 index = 16; index < SHA1_ROUNDS; ++index)
    {
        words[index] = RotateLeft32(words[index - 3] ^ words[index - 8] ^ words[index - 14] ^ words[index - 16], 1);
    }

    Types::U32 a = state[0];
    Types::U32 b = state[1];
    Types::U32 c = state[2];
    Types::U32 d = state[3];
    Types::U32 e = state[4];

    for (Types::U32 index = 0; index < SHA1_ROUNDS; ++index)
    {
        Types::U32 mixed = 0;
        Types::U32 constant = 0;

        if (index < 20)
        {
            mixed = (b & c) | (~b & d);
            constant = 0x5A827999;
        }
        else if (index < 40)
        {
            mixed = b ^ c ^ d;
            constant = 0x6ED9EBA1;
        }
        else if (index < 60)
        {
            mixed = (b & c) | (b & d) | (c & d);
            constant = 0x8F1BBCDC;
        }
        else
        {
            mixed = b ^ c ^ d;
            constant = 0xCA62C1D6;
        }

        const Types::U32 next = RotateLeft32(a, 5) + mixed + e + constant + words[index];

        e = d;
        d = c;
        c = RotateLeft32(b, 30);
        b = a;
        a = next;
    }

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
}

static void Sha256Compress(Types::U32* state, const Types::U8* block)
{
    Types::U32 words[SHA256_ROUNDS];

    for (Types::U32 index = 0; index < 16; ++index) words[index] = LoadBe32(block + index * 4);

    for (Types::U32 index = 16; index < SHA256_ROUNDS; ++index)
    {
        const Types::U32 previous = words[index - 15];
        const Types::U32 recent = words[index - 2];
        const Types::U32 sigma0 = RotateRight32(previous, 7) ^ RotateRight32(previous, 18) ^ (previous >> 3);
        const Types::U32 sigma1 = RotateRight32(recent, 17) ^ RotateRight32(recent, 19) ^ (recent >> 10);

        words[index] = words[index - 16] + sigma0 + words[index - 7] + sigma1;
    }

    Types::U32 a = state[0];
    Types::U32 b = state[1];
    Types::U32 c = state[2];
    Types::U32 d = state[3];
    Types::U32 e = state[4];
    Types::U32 f = state[5];
    Types::U32 g = state[6];
    Types::U32 h = state[7];

    for (Types::U32 index = 0; index < SHA256_ROUNDS; ++index)
    {
        const Types::U32 sum1 = RotateRight32(e, 6) ^ RotateRight32(e, 11) ^ RotateRight32(e, 25);
        const Types::U32 choose = (e & f) ^ (~e & g);
        const Types::U32 temp1 = h + sum1 + choose + SHA256_CONSTANTS[index] + words[index];
        const Types::U32 sum0 = RotateRight32(a, 2) ^ RotateRight32(a, 13) ^ RotateRight32(a, 22);
        const Types::U32 majority = (a & b) ^ (a & c) ^ (b & c);
        const Types::U32 temp2 = sum0 + majority;

        h = g;
        g = f;
        f = e;
        e = d + temp1;
        d = c;
        c = b;
        b = a;
        a = temp1 + temp2;
    }

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
    state[5] += f;
    state[6] += g;
    state[7] += h;
}

static void Sha512Compress(Types::U64* state, const Types::U8* block)
{
    Types::U64 words[SHA512_ROUNDS];

    for (Types::U32 index = 0; index < 16; ++index) words[index] = LoadBe64(block + index * 8);

    for (Types::U32 index = 16; index < SHA512_ROUNDS; ++index)
    {
        const Types::U64 previous = words[index - 15];
        const Types::U64 recent = words[index - 2];
        const Types::U64 sigma0 = RotateRight64(previous, 1) ^ RotateRight64(previous, 8) ^ (previous >> 7);
        const Types::U64 sigma1 = RotateRight64(recent, 19) ^ RotateRight64(recent, 61) ^ (recent >> 6);

        words[index] = words[index - 16] + sigma0 + words[index - 7] + sigma1;
    }

    Types::U64 a = state[0];
    Types::U64 b = state[1];
    Types::U64 c = state[2];
    Types::U64 d = state[3];
    Types::U64 e = state[4];
    Types::U64 f = state[5];
    Types::U64 g = state[6];
    Types::U64 h = state[7];

    for (Types::U32 index = 0; index < SHA512_ROUNDS; ++index)
    {
        const Types::U64 sum1 = RotateRight64(e, 14) ^ RotateRight64(e, 18) ^ RotateRight64(e, 41);
        const Types::U64 choose = (e & f) ^ (~e & g);
        const Types::U64 temp1 = h + sum1 + choose + SHA512_CONSTANTS[index] + words[index];
        const Types::U64 sum0 = RotateRight64(a, 28) ^ RotateRight64(a, 34) ^ RotateRight64(a, 39);
        const Types::U64 majority = (a & b) ^ (a & c) ^ (b & c);
        const Types::U64 temp2 = sum0 + majority;

        h = g;
        g = f;
        f = e;
        e = d + temp1;
        d = c;
        c = b;
        b = a;
        a = temp1 + temp2;
    }

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
    state[5] += f;
    state[6] += g;
    state[7] += h;
}

static void CompressBlock(Crypto::HashContext& context, const Types::U8* block)
{
    switch (context.digest)
    {
        case Crypto::Digest::Md5: Md5Compress(context.state32, block); return;
        case Crypto::Digest::Sha1: Sha1Compress(context.state32, block); return;
        case Crypto::Digest::Sha224: Sha256Compress(context.state32, block); return;
        case Crypto::Digest::Sha256: Sha256Compress(context.state32, block); return;
        case Crypto::Digest::Sha384: Sha512Compress(context.state64, block); return;
        case Crypto::Digest::Sha512: Sha512Compress(context.state64, block); return;
        default: return;
    }
}

Types::U32 Crypto::DigestBytes(Crypto::Digest digest)
{
    switch (digest)
    {
        case Crypto::Digest::Md5: return Crypto::MD5_DIGEST_BYTES;
        case Crypto::Digest::Sha1: return Crypto::SHA1_DIGEST_BYTES;
        case Crypto::Digest::Sha224: return Crypto::SHA224_DIGEST_BYTES;
        case Crypto::Digest::Sha256: return Crypto::SHA256_DIGEST_BYTES;
        case Crypto::Digest::Sha384: return Crypto::SHA384_DIGEST_BYTES;
        case Crypto::Digest::Sha512: return Crypto::SHA512_DIGEST_BYTES;
        default: return 0;
    }
}

Types::U32 Crypto::BlockBytes(Crypto::Digest digest)
{
    switch (digest)
    {
        case Crypto::Digest::Md5: return Crypto::SMALL_BLOCK_BYTES;
        case Crypto::Digest::Sha1: return Crypto::SMALL_BLOCK_BYTES;
        case Crypto::Digest::Sha224: return Crypto::SMALL_BLOCK_BYTES;
        case Crypto::Digest::Sha256: return Crypto::SMALL_BLOCK_BYTES;
        case Crypto::Digest::Sha384: return Crypto::LARGE_BLOCK_BYTES;
        case Crypto::Digest::Sha512: return Crypto::LARGE_BLOCK_BYTES;
        default: return 0;
    }
}

bool Crypto::DigestSupported(Crypto::Digest digest)
{
    return Crypto::DigestBytes(digest) != 0;
}

bool Crypto::HashInit(Crypto::HashContext& context, Crypto::Digest digest)
{
    std::memset(&context, 0, sizeof(context));

    context.digest = digest;

    switch (digest)
    {
        case Crypto::Digest::Md5:
            std::memcpy(context.state32, MD5_INITIAL, sizeof(MD5_INITIAL));
            return true;

        case Crypto::Digest::Sha1:
            std::memcpy(context.state32, SHA1_INITIAL, sizeof(SHA1_INITIAL));
            return true;

        case Crypto::Digest::Sha224:
            std::memcpy(context.state32, SHA224_INITIAL, sizeof(SHA224_INITIAL));
            return true;

        case Crypto::Digest::Sha256:
            std::memcpy(context.state32, SHA256_INITIAL, sizeof(SHA256_INITIAL));
            return true;

        case Crypto::Digest::Sha384:
            std::memcpy(context.state64, SHA384_INITIAL, sizeof(SHA384_INITIAL));
            return true;

        case Crypto::Digest::Sha512:
            std::memcpy(context.state64, SHA512_INITIAL, sizeof(SHA512_INITIAL));
            return true;

        default:
            return false;
    }
}

void Crypto::HashUpdate(Crypto::HashContext& context, const Types::U8* data, Types::U64 length)
{
    const Types::U32 blockBytes = Crypto::BlockBytes(context.digest);

    if (blockBytes == 0 || length == 0) return;

    context.length += length;

    Types::U64 offset = 0;

    if (context.bufferLength != 0)
    {
        const Types::U32 room = blockBytes - context.bufferLength;
        const Types::U32 taken = length < room ? static_cast<Types::U32>(length) : room;

        std::memcpy(context.buffer + context.bufferLength, data, taken);
        context.bufferLength += taken;
        offset = taken;

        if (context.bufferLength < blockBytes) return;

        CompressBlock(context, context.buffer);
        context.bufferLength = 0;
    }

    while (length - offset >= blockBytes)
    {
        CompressBlock(context, data + offset);
        offset += blockBytes;
    }

    const Types::U32 remainder = static_cast<Types::U32>(length - offset);

    if (remainder == 0) return;

    std::memcpy(context.buffer, data + offset, remainder);
    context.bufferLength = remainder;
}

void Crypto::HashFinal(Crypto::HashContext& context, Types::U8* digest)
{
    const Types::U32 blockBytes = Crypto::BlockBytes(context.digest);

    if (blockBytes == 0) return;

    const Types::U32 lengthBytes = blockBytes == Crypto::LARGE_BLOCK_BYTES ? 16u : 8u;
    const Types::U32 remainder = context.bufferLength;
    const Types::U32 tailBlocks = (remainder + 1 + lengthBytes > blockBytes) ? 2u : 1u;
    const Types::U32 tailBytes = tailBlocks * blockBytes;
    const Types::U64 bitLength = context.length * 8;

    Types::U8 tail[Crypto::MAX_BLOCK_BYTES * 2];

    std::memset(tail, 0, sizeof(tail));
    if (remainder != 0) std::memcpy(tail, context.buffer, remainder);

    tail[remainder] = 0x80;

    if (context.digest == Crypto::Digest::Md5)
    {
        for (Types::U32 index = 0; index < 8; ++index)
        {
            tail[tailBytes - 8 + index] = static_cast<Types::U8>(bitLength >> (8 * index));
        }
    }
    else
    {
        StoreBe64(tail + tailBytes - 8, bitLength);

        if (lengthBytes == 16) StoreBe64(tail + tailBytes - 16, context.length >> 61);
    }

    for (Types::U32 block = 0; block < tailBlocks; ++block) CompressBlock(context, tail + block * blockBytes);

    Types::U8 full[Crypto::MAX_DIGEST_BYTES];

    switch (context.digest)
    {
        case Crypto::Digest::Md5:
            for (Types::U32 index = 0; index < 4; ++index) StoreLe32(full + index * 4, context.state32[index]);
            break;

        case Crypto::Digest::Sha384:
        case Crypto::Digest::Sha512:
            for (Types::U32 index = 0; index < 8; ++index) StoreBe64(full + index * 8, context.state64[index]);
            break;

        default:
            for (Types::U32 index = 0; index < 8; ++index) StoreBe32(full + index * 4, context.state32[index]);
            break;
    }

    std::memcpy(digest, full, Crypto::DigestBytes(context.digest));

    Crypto::SecureZero(full, sizeof(full));
    Crypto::SecureZero(tail, sizeof(tail));
}

bool Crypto::Hash(Crypto::Digest digest, const Types::U8* data, Types::U64 length, Types::U8* output)
{
    Crypto::HashContext context;

    if (!Crypto::HashInit(context, digest)) return false;

    Crypto::HashUpdate(context, data, length);
    Crypto::HashFinal(context, output);

    return true;
}

bool Crypto::HmacInit(Crypto::HmacContext& context, Crypto::Digest digest, const Types::U8* key, Types::U32 keyLength)
{
    const Types::U32 blockBytes = Crypto::BlockBytes(digest);

    if (blockBytes == 0) return false;

    Types::U8 block[Crypto::MAX_BLOCK_BYTES];

    std::memset(block, 0, sizeof(block));

    if (keyLength > blockBytes)
    {
        Crypto::Hash(digest, key, keyLength, block);
    }
    else if (keyLength != 0)
    {
        std::memcpy(block, key, keyLength);
    }

    Types::U8 pad[Crypto::MAX_BLOCK_BYTES];

    for (Types::U32 index = 0; index < blockBytes; ++index) pad[index] = static_cast<Types::U8>(block[index] ^ 0x36);

    Crypto::HashInit(context.inner, digest);
    Crypto::HashUpdate(context.inner, pad, blockBytes);

    for (Types::U32 index = 0; index < blockBytes; ++index) pad[index] = static_cast<Types::U8>(block[index] ^ 0x5C);

    Crypto::HashInit(context.outer, digest);
    Crypto::HashUpdate(context.outer, pad, blockBytes);

    Crypto::SecureZero(block, sizeof(block));
    Crypto::SecureZero(pad, sizeof(pad));

    return true;
}

void Crypto::HmacUpdate(Crypto::HmacContext& context, const Types::U8* data, Types::U64 length)
{
    Crypto::HashUpdate(context.inner, data, length);
}

void Crypto::HmacFinal(Crypto::HmacContext& context, Types::U8* mac)
{
    Types::U8 inner[Crypto::MAX_DIGEST_BYTES];

    Crypto::HashFinal(context.inner, inner);
    Crypto::HashUpdate(context.outer, inner, Crypto::DigestBytes(context.inner.digest));
    Crypto::HashFinal(context.outer, mac);

    Crypto::SecureZero(inner, sizeof(inner));
    Crypto::SecureZero(&context, sizeof(context));
}

bool Crypto::Hmac(Crypto::Digest digest, const Types::U8* key, Types::U32 keyLength, const Types::U8* data,
                  Types::U64 length, Types::U8* mac)
{
    Crypto::HmacContext context;

    if (!Crypto::HmacInit(context, digest, key, keyLength)) return false;

    Crypto::HmacUpdate(context, data, length);
    Crypto::HmacFinal(context, mac);

    return true;
}

bool Crypto::Mgf1(Crypto::Digest digest, const Types::U8* seed, Types::U32 seedLength, Types::U8* mask, Types::U32 maskLength)
{
    const Types::U32 digestBytes = Crypto::DigestBytes(digest);

    if (digestBytes == 0) return false;

    Types::U8 block[Crypto::MAX_DIGEST_BYTES];
    Types::U32 produced = 0;
    Types::U32 counter = 0;

    while (produced < maskLength)
    {
        Types::U8 counterBytes[4];
        Crypto::HashContext context;

        StoreBe32(counterBytes, counter);

        Crypto::HashInit(context, digest);
        Crypto::HashUpdate(context, seed, seedLength);
        Crypto::HashUpdate(context, counterBytes, sizeof(counterBytes));
        Crypto::HashFinal(context, block);

        const Types::U32 taken = maskLength - produced < digestBytes ? maskLength - produced : digestBytes;

        std::memcpy(mask + produced, block, taken);
        produced += taken;
        ++counter;
    }

    Crypto::SecureZero(block, sizeof(block));

    return true;
}

static Types::U8 GaloisDouble(Types::U8 value)
{
    const Types::U8 shifted = static_cast<Types::U8>(value << 1);

    return static_cast<Types::U8>((value & 0x80) != 0 ? (shifted ^ 0x1B) : shifted);
}

static Types::U8 GaloisMultiply(Types::U8 left, Types::U8 right)
{
    Types::U8 result = 0;
    Types::U8 running = left;

    for (Types::U32 index = 0; index < 8; ++index)
    {
        if ((right & (1u << index)) != 0) result = static_cast<Types::U8>(result ^ running);

        running = GaloisDouble(running);
    }

    return result;
}

static void AesAddRoundKey(Types::U8* state, const Types::U8* roundKey)
{
    for (Types::U32 index = 0; index < Crypto::AES_BLOCK_BYTES; ++index)
    {
        state[index] = static_cast<Types::U8>(state[index] ^ roundKey[index]);
    }
}

bool Crypto::AesExpandKey(const Types::U8* key, Types::U32 keyLength, Crypto::AesKeySchedule& schedule)
{
    if (keyLength != 16 && keyLength != 24 && keyLength != 32) return false;

    const Types::U32 keyWords = keyLength / 4;

    schedule.rounds = keyWords + 6;

    const Types::U32 totalWords = (schedule.rounds + 1) * 4;

    std::memset(schedule.roundKeys, 0, sizeof(schedule.roundKeys));
    std::memcpy(schedule.roundKeys, key, keyLength);

    Types::U8 roundConstant = 1;

    for (Types::U32 word = keyWords; word < totalWords; ++word)
    {
        Types::U8 temporary[4];

        std::memcpy(temporary, schedule.roundKeys + (word - 1) * 4, 4);

        if (word % keyWords == 0)
        {
            const Types::U8 first = temporary[0];

            temporary[0] = static_cast<Types::U8>(AES_SBOX[temporary[1]] ^ roundConstant);
            temporary[1] = AES_SBOX[temporary[2]];
            temporary[2] = AES_SBOX[temporary[3]];
            temporary[3] = AES_SBOX[first];

            roundConstant = GaloisDouble(roundConstant);
        }
        else if (keyWords > 6 && word % keyWords == 4)
        {
            for (Types::U32 index = 0; index < 4; ++index) temporary[index] = AES_SBOX[temporary[index]];
        }

        for (Types::U32 index = 0; index < 4; ++index)
        {
            schedule.roundKeys[word * 4 + index] =
                static_cast<Types::U8>(schedule.roundKeys[(word - keyWords) * 4 + index] ^ temporary[index]);
        }
    }

    return true;
}

#if defined(__ARM_FEATURE_AES) || defined(__ARM_FEATURE_CRYPTO)

void Crypto::AesEncryptBlock(const Crypto::AesKeySchedule& schedule, const Types::U8* input, Types::U8* output)
{
    uint8x16_t state = vld1q_u8(input);

    for (Types::U32 round = 0; round + 1 < schedule.rounds; ++round)
    {
        state = vaesmcq_u8(vaeseq_u8(state, vld1q_u8(schedule.roundKeys + round * Crypto::AES_BLOCK_BYTES)));
    }

    state = vaeseq_u8(state, vld1q_u8(schedule.roundKeys + (schedule.rounds - 1) * Crypto::AES_BLOCK_BYTES));
    state = veorq_u8(state, vld1q_u8(schedule.roundKeys + schedule.rounds * Crypto::AES_BLOCK_BYTES));

    vst1q_u8(output, state);
}

void Crypto::AesDecryptBlock(const Crypto::AesKeySchedule& schedule, const Types::U8* input, Types::U8* output)
{
    uint8x16_t state = vaesdq_u8(vld1q_u8(input), vld1q_u8(schedule.roundKeys + schedule.rounds * Crypto::AES_BLOCK_BYTES));

    for (Types::U32 round = schedule.rounds - 1; round >= 1; --round)
    {
        const uint8x16_t roundKey = vaesimcq_u8(vld1q_u8(schedule.roundKeys + round * Crypto::AES_BLOCK_BYTES));

        state = vaesdq_u8(vaesimcq_u8(state), roundKey);
    }

    state = veorq_u8(state, vld1q_u8(schedule.roundKeys));

    vst1q_u8(output, state);
}

#else

void Crypto::AesEncryptBlock(const Crypto::AesKeySchedule& schedule, const Types::U8* input, Types::U8* output)
{
    Types::U8 state[Crypto::AES_BLOCK_BYTES];

    std::memcpy(state, input, Crypto::AES_BLOCK_BYTES);
    AesAddRoundKey(state, schedule.roundKeys);

    for (Types::U32 round = 1; round <= schedule.rounds; ++round)
    {
        for (Types::U32 index = 0; index < Crypto::AES_BLOCK_BYTES; ++index) state[index] = AES_SBOX[state[index]];

        for (Types::U32 row = 1; row < 4; ++row)
        {
            Types::U8 shifted[4];

            for (Types::U32 column = 0; column < 4; ++column) shifted[column] = state[((column + row) % 4) * 4 + row];

            for (Types::U32 column = 0; column < 4; ++column) state[column * 4 + row] = shifted[column];
        }

        if (round != schedule.rounds)
        {
            for (Types::U32 column = 0; column < 4; ++column)
            {
                Types::U8* bytes = state + column * 4;
                const Types::U8 a0 = bytes[0];
                const Types::U8 a1 = bytes[1];
                const Types::U8 a2 = bytes[2];
                const Types::U8 a3 = bytes[3];

                bytes[0] = static_cast<Types::U8>(GaloisDouble(a0) ^ (GaloisDouble(a1) ^ a1) ^ a2 ^ a3);
                bytes[1] = static_cast<Types::U8>(a0 ^ GaloisDouble(a1) ^ (GaloisDouble(a2) ^ a2) ^ a3);
                bytes[2] = static_cast<Types::U8>(a0 ^ a1 ^ GaloisDouble(a2) ^ (GaloisDouble(a3) ^ a3));
                bytes[3] = static_cast<Types::U8>((GaloisDouble(a0) ^ a0) ^ a1 ^ a2 ^ GaloisDouble(a3));
            }
        }

        AesAddRoundKey(state, schedule.roundKeys + round * Crypto::AES_BLOCK_BYTES);
    }

    std::memcpy(output, state, Crypto::AES_BLOCK_BYTES);
}

void Crypto::AesDecryptBlock(const Crypto::AesKeySchedule& schedule, const Types::U8* input, Types::U8* output)
{
    Types::U8 state[Crypto::AES_BLOCK_BYTES];

    std::memcpy(state, input, Crypto::AES_BLOCK_BYTES);
    AesAddRoundKey(state, schedule.roundKeys + schedule.rounds * Crypto::AES_BLOCK_BYTES);

    for (Types::U32 round = schedule.rounds; round >= 1; --round)
    {
        for (Types::U32 row = 1; row < 4; ++row)
        {
            Types::U8 shifted[4];

            for (Types::U32 column = 0; column < 4; ++column) shifted[(column + row) % 4] = state[column * 4 + row];

            for (Types::U32 column = 0; column < 4; ++column) state[column * 4 + row] = shifted[column];
        }

        for (Types::U32 index = 0; index < Crypto::AES_BLOCK_BYTES; ++index) state[index] = AES_INVERSE_SBOX[state[index]];

        AesAddRoundKey(state, schedule.roundKeys + (round - 1) * Crypto::AES_BLOCK_BYTES);

        if (round == 1) continue;

        for (Types::U32 column = 0; column < 4; ++column)
        {
            Types::U8* bytes = state + column * 4;
            const Types::U8 a0 = bytes[0];
            const Types::U8 a1 = bytes[1];
            const Types::U8 a2 = bytes[2];
            const Types::U8 a3 = bytes[3];

            bytes[0] = static_cast<Types::U8>(GaloisMultiply(a0, 14) ^ GaloisMultiply(a1, 11) ^ GaloisMultiply(a2, 13) ^
                                              GaloisMultiply(a3, 9));
            bytes[1] = static_cast<Types::U8>(GaloisMultiply(a0, 9) ^ GaloisMultiply(a1, 14) ^ GaloisMultiply(a2, 11) ^
                                              GaloisMultiply(a3, 13));
            bytes[2] = static_cast<Types::U8>(GaloisMultiply(a0, 13) ^ GaloisMultiply(a1, 9) ^ GaloisMultiply(a2, 14) ^
                                              GaloisMultiply(a3, 11));
            bytes[3] = static_cast<Types::U8>(GaloisMultiply(a0, 11) ^ GaloisMultiply(a1, 13) ^ GaloisMultiply(a2, 9) ^
                                              GaloisMultiply(a3, 14));
        }
    }

    std::memcpy(output, state, Crypto::AES_BLOCK_BYTES);
}

#endif

void Crypto::GhashMultiply(Types::U8* accumulator, const Types::U8* subkey)
{
    Types::U8 product[Crypto::AES_BLOCK_BYTES];
    Types::U8 running[Crypto::AES_BLOCK_BYTES];

    std::memset(product, 0, sizeof(product));
    std::memcpy(running, subkey, sizeof(running));

    for (Types::U32 bit = 0; bit < 128; ++bit)
    {
        const Types::U32 byteIndex = bit / 8;
        const Types::U32 bitIndex = 7 - (bit % 8);
        const Types::U8 select = static_cast<Types::U8>(0u - ((accumulator[byteIndex] >> bitIndex) & 1u));

        for (Types::U32 index = 0; index < Crypto::AES_BLOCK_BYTES; ++index)
        {
            product[index] = static_cast<Types::U8>(product[index] ^ (running[index] & select));
        }

        const Types::U8 carry = static_cast<Types::U8>(0u - (running[Crypto::AES_BLOCK_BYTES - 1] & 1u));

        for (Types::U32 index = Crypto::AES_BLOCK_BYTES - 1; index > 0; --index)
        {
            running[index] = static_cast<Types::U8>((running[index] >> 1) | ((running[index - 1] & 1) << 7));
        }

        running[0] = static_cast<Types::U8>((running[0] >> 1) ^ (0xE1 & carry));
    }

    std::memcpy(accumulator, product, Crypto::AES_BLOCK_BYTES);
}

void Crypto::GhashAbsorb(Types::U8* accumulator, const Types::U8* subkey, const Types::U8* block, Types::U32 length)
{
    Types::U8 padded[Crypto::AES_BLOCK_BYTES];

    std::memset(padded, 0, sizeof(padded));
    if (length != 0) std::memcpy(padded, block, length);

    for (Types::U32 index = 0; index < Crypto::AES_BLOCK_BYTES; ++index)
    {
        accumulator[index] = static_cast<Types::U8>(accumulator[index] ^ padded[index]);
    }

    Crypto::GhashMultiply(accumulator, subkey);
}

void Crypto::GcmIncrementCounter(Types::U8* counter)
{
    for (Types::U32 index = Crypto::AES_BLOCK_BYTES; index > Crypto::AES_BLOCK_BYTES - 4; --index)
    {
        counter[index - 1] = static_cast<Types::U8>(counter[index - 1] + 1);

        if (counter[index - 1] != 0) return;
    }
}

static void DrbgUpdate(Crypto::Drbg& drbg, const Types::U8* first, Types::U32 firstLength, const Types::U8* second,
                       Types::U32 secondLength, const Types::U8* third, Types::U32 thirdLength)
{
    const bool provided = firstLength + secondLength + thirdLength != 0;

    for (Types::U8 round = 0; round < (provided ? 2 : 1); ++round)
    {
        Crypto::HmacContext context;

        Crypto::HmacInit(context, Crypto::Digest::Sha256, drbg.key, Crypto::DRBG_KEY_BYTES);
        Crypto::HmacUpdate(context, drbg.value, Crypto::DRBG_KEY_BYTES);
        Crypto::HmacUpdate(context, &round, 1);
        if (firstLength != 0) Crypto::HmacUpdate(context, first, firstLength);
        if (secondLength != 0) Crypto::HmacUpdate(context, second, secondLength);
        if (thirdLength != 0) Crypto::HmacUpdate(context, third, thirdLength);
        Crypto::HmacFinal(context, drbg.key);

        Crypto::Hmac(Crypto::Digest::Sha256, drbg.key, Crypto::DRBG_KEY_BYTES, drbg.value, Crypto::DRBG_KEY_BYTES, drbg.value);
    }
}

bool Crypto::DrbgInstantiate(Crypto::Drbg& drbg, const Types::U8* entropy, Types::U32 entropyLength,
                             const Types::U8* personalization, Types::U32 personalizationLength)
{
    if (entropyLength < Crypto::DRBG_MIN_ENTROPY_BYTES) return false;

    std::memset(drbg.key, 0x00, sizeof(drbg.key));
    std::memset(drbg.value, 0x01, sizeof(drbg.value));

    DrbgUpdate(drbg, entropy, entropyLength, personalization, personalizationLength, nullptr, 0);

    drbg.reseedCounter = 1;
    drbg.instantiated = true;

    return true;
}

bool Crypto::DrbgGenerate(Crypto::Drbg& drbg, Types::U8* output, Types::U32 length, const Types::U8* additional,
                          Types::U32 additionalLength)
{
    if (!drbg.instantiated) return false;
    if (length > Crypto::DRBG_MAX_REQUEST_BYTES) return false;
    if (drbg.reseedCounter > Crypto::DRBG_RESEED_INTERVAL) return false;

    if (additionalLength != 0) DrbgUpdate(drbg, additional, additionalLength, nullptr, 0, nullptr, 0);

    Types::U32 produced = 0;

    while (produced < length)
    {
        Crypto::Hmac(Crypto::Digest::Sha256, drbg.key, Crypto::DRBG_KEY_BYTES, drbg.value, Crypto::DRBG_KEY_BYTES, drbg.value);

        const Types::U32 taken = length - produced < Crypto::DRBG_KEY_BYTES ? length - produced : Crypto::DRBG_KEY_BYTES;

        std::memcpy(output + produced, drbg.value, taken);
        produced += taken;
    }

    DrbgUpdate(drbg, additional, additionalLength, nullptr, 0, nullptr, 0);

    ++drbg.reseedCounter;

    return true;
}

bool Crypto::HostEntropy(Types::U8* output, Types::U32 length)
{
    Types::U32 produced = 0;

    while (produced < length)
    {
        const Types::U32 chunk = length - produced < Crypto::HOST_ENTROPY_CHUNK_BYTES ? length - produced
                                                                                    : Crypto::HOST_ENTROPY_CHUNK_BYTES;

        if (getentropy(output + produced, chunk) != 0) return false;

        produced += chunk;
    }

    return true;
}

bool Crypto::ConstantTimeEqual(const Types::U8* left, const Types::U8* right, Types::U32 length)
{
    Types::U8 difference = 0;

    for (Types::U32 index = 0; index < length; ++index) difference = static_cast<Types::U8>(difference | (left[index] ^ right[index]));

    return difference == 0;
}

void Crypto::SecureZero(void* data, Types::U64 length)
{
    volatile Types::U8* bytes = static_cast<volatile Types::U8*>(data);

    for (Types::U64 index = 0; index < length; ++index) bytes[index] = 0;
}
