#include "Rsa.hpp"

#include <cstring>

using SignedWide = __int128;

static const Types::U8 DIGEST_INFO_MD5[] =
{
    0x30, 0x20, 0x30, 0x0C, 0x06, 0x08, 0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x02, 0x05, 0x05, 0x00, 0x04, 0x10
};

static const Types::U8 DIGEST_INFO_SHA1[] =
{
    0x30, 0x21, 0x30, 0x09, 0x06, 0x05, 0x2B, 0x0E, 0x03, 0x02, 0x1A, 0x05, 0x00, 0x04, 0x14
};

static const Types::U8 DIGEST_INFO_SHA224[] =
{
    0x30, 0x2D, 0x30, 0x0D, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x04, 0x05, 0x00, 0x04, 0x1C
};

static const Types::U8 DIGEST_INFO_SHA256[] =
{
    0x30, 0x31, 0x30, 0x0D, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x01, 0x05, 0x00, 0x04, 0x20
};

static const Types::U8 DIGEST_INFO_SHA384[] =
{
    0x30, 0x41, 0x30, 0x0D, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x02, 0x05, 0x00, 0x04, 0x30
};

static const Types::U8 DIGEST_INFO_SHA512[] =
{
    0x30, 0x51, 0x30, 0x0D, 0x06, 0x09, 0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x03, 0x05, 0x00, 0x04, 0x40
};

static constexpr Types::U32 PSS_PREFIX_ZERO_BYTES = 8;
static constexpr Types::U8 PSS_TRAILER = 0xBC;

static Types::U64 InverseU64(Types::U64 value, Types::U64 modulus)
{
    SignedWide oldRemainder = static_cast<SignedWide>(value % modulus);
    SignedWide remainder = static_cast<SignedWide>(modulus);
    SignedWide oldCoefficient = 1;
    SignedWide coefficient = 0;

    while (remainder != 0)
    {
        const SignedWide quotient = oldRemainder / remainder;
        const SignedWide nextRemainder = oldRemainder - quotient * remainder;
        const SignedWide nextCoefficient = oldCoefficient - quotient * coefficient;

        oldRemainder = remainder;
        remainder = nextRemainder;
        oldCoefficient = coefficient;
        coefficient = nextCoefficient;
    }

    SignedWide result = oldCoefficient % static_cast<SignedWide>(modulus);

    if (result < 0) result += static_cast<SignedWide>(modulus);

    return static_cast<Types::U64>(result);
}

static Types::U64 SmallExponent(const BigNum::Number& exponent)
{
    return exponent.limbs[0];
}

Types::U32 Rsa::ModulusBytes(Types::U32 bits)
{
    return (bits + 7) / 8;
}

bool Rsa::KeySizeSupported(Types::U32 bits)
{
    return bits >= Rsa::MIN_BITS && bits <= Rsa::MAX_BITS && bits % 8 == 0;
}

bool Rsa::CompleteKey(Rsa::PrivateKey& key)
{
    if (BigNum::BitLength(key.publicExponent) > 64) return false;

    const Types::U64 exponent = SmallExponent(key.publicExponent);

    if (exponent < 3 || (exponent & 1ull) == 0) return false;
    if (!BigNum::IsOdd(key.primeP) || !BigNum::IsOdd(key.primeQ)) return false;

    BigNum::Number product;

    if (!BigNum::Mul(product, key.primeP, key.primeQ)) return false;

    if (BigNum::IsZero(key.modulus)) key.modulus = product;
    if (BigNum::Compare(product, key.modulus) != 0) return false;

    BigNum::Number pLessOne = key.primeP;
    BigNum::Number qLessOne = key.primeQ;

    BigNum::SubU64(pLessOne, 1);
    BigNum::SubU64(qLessOne, 1);

    if (BigNum::IsZero(key.privateExponent))
    {
        BigNum::Number totient;

        if (!BigNum::Mul(totient, pLessOne, qLessOne)) return false;

        const Types::U64 residue = BigNum::ModU64(totient, exponent);

        if (BigNum::GcdU64(residue, exponent) != 1) return false;

        const Types::U64 multiplier = (exponent - InverseU64(residue, exponent)) % exponent;

        BigNum::Number factor;
        BigNum::Number numerator;

        BigNum::SetU64(factor, multiplier);

        if (!BigNum::Mul(numerator, totient, factor)) return false;

        BigNum::AddU64(numerator, 1);

        if (BigNum::DivU64(key.privateExponent, numerator, exponent) != 0) return false;
    }

    if (!BigNum::Mod(key.exponentP, key.privateExponent, pLessOne)) return false;
    if (!BigNum::Mod(key.exponentQ, key.privateExponent, qLessOne)) return false;

    BigNum::Montgomery primeContext;
    BigNum::Number qReduced;

    if (!BigNum::MontgomeryInit(primeContext, key.primeP)) return false;

    BigNum::Mod(qReduced, key.primeQ, key.primeP);

    if (BigNum::IsZero(qReduced)) return false;

    BigNum::ModInversePrime(primeContext, key.coefficient, qReduced);

    key.bits = BigNum::BitLength(key.modulus);

    return true;
}

bool Rsa::GenerateKey(Types::U32 bits, Types::U64 publicExponent, Crypto::Drbg& drbg, Rsa::PrivateKey& key)
{
    if (!Rsa::KeySizeSupported(bits)) return false;
    if (publicExponent < 3 || (publicExponent & 1ull) == 0) return false;

    const Types::U32 firstBits = (bits + 1) / 2;
    const Types::U32 secondBits = bits - firstBits;

    for (Types::U32 attempt = 0; attempt < Rsa::KEY_GENERATION_ATTEMPTS; ++attempt)
    {
        std::memset(&key, 0, sizeof(key));

        if (!BigNum::GeneratePrime(key.primeP, firstBits, publicExponent, drbg)) return false;
        if (!BigNum::GeneratePrime(key.primeQ, secondBits, publicExponent, drbg)) return false;

        if (BigNum::Compare(key.primeP, key.primeQ) < 0)
        {
            const BigNum::Number swapped = key.primeP;

            key.primeP = key.primeQ;
            key.primeQ = swapped;
        }

        BigNum::Number distance;

        BigNum::Sub(distance, key.primeP, key.primeQ);

        if (secondBits > Rsa::PRIME_DISTANCE_MARGIN_BITS &&
            BigNum::BitLength(distance) <= secondBits - Rsa::PRIME_DISTANCE_MARGIN_BITS) continue;

        BigNum::SetU64(key.publicExponent, publicExponent);

        if (!Rsa::CompleteKey(key)) continue;
        if (key.bits != bits) continue;

        return true;
    }

    std::memset(&key, 0, sizeof(key));

    return false;
}

void Rsa::PublicFromPrivate(const Rsa::PrivateKey& key, Rsa::PublicKey& publicKey)
{
    publicKey.modulus = key.modulus;
    publicKey.exponent = key.publicExponent;
    publicKey.bits = key.bits;
}

bool Rsa::RawPublic(const Rsa::PublicKey& key, const Types::U8* input, Types::U32 length, Types::U8* output)
{
    const Types::U32 modulusBytes = Rsa::ModulusBytes(key.bits);

    if (length != modulusBytes) return false;

    BigNum::Number value;
    BigNum::Montgomery context;
    BigNum::Number result;

    if (!BigNum::FromBytes(value, input, length)) return false;
    if (BigNum::Compare(value, key.modulus) >= 0) return false;
    if (!BigNum::MontgomeryInit(context, key.modulus)) return false;

    BigNum::ModExp(context, result, value, key.exponent, BigNum::BitLength(key.exponent));

    return BigNum::ToBytes(result, output, modulusBytes);
}

static void ReduceIntoMontgomery(const BigNum::Montgomery& context, BigNum::Number& result, const BigNum::Number& value)
{
    if (BigNum::ReduceWideToMontgomery(context, result, value)) return;

    BigNum::Number reduced;

    BigNum::Mod(reduced, value, context.modulus);
    BigNum::ToMontgomery(context, result, reduced);
}

bool Rsa::RawPrivate(const Rsa::PrivateKey& key, const Types::U8* input, Types::U32 length, Types::U8* output)
{
    const Types::U32 modulusBytes = Rsa::ModulusBytes(key.bits);

    if (length != modulusBytes) return false;

    BigNum::Number value;

    if (!BigNum::FromBytes(value, input, length)) return false;
    if (BigNum::Compare(value, key.modulus) >= 0) return false;

    BigNum::Montgomery primeP;
    BigNum::Montgomery primeQ;

    if (!BigNum::MontgomeryInit(primeP, key.primeP)) return false;
    if (!BigNum::MontgomeryInit(primeQ, key.primeQ)) return false;

    BigNum::Number baseP;
    BigNum::Number baseQ;
    BigNum::Number firstMontgomery;
    BigNum::Number secondMontgomery;
    BigNum::Number second;

    ReduceIntoMontgomery(primeP, baseP, value);
    ReduceIntoMontgomery(primeQ, baseQ, value);

    BigNum::ModExpMontgomery(primeP, firstMontgomery, baseP, key.exponentP, primeP.bits);
    BigNum::ModExpMontgomery(primeQ, secondMontgomery, baseQ, key.exponentQ, primeQ.bits);
    BigNum::FromMontgomery(primeQ, second, secondMontgomery);

    BigNum::Number secondInP;
    BigNum::Number difference;
    BigNum::Number correction;

    ReduceIntoMontgomery(primeP, secondInP, second);
    BigNum::ModSub(primeP, difference, firstMontgomery, secondInP);
    BigNum::MontgomeryMultiply(primeP, correction, difference, key.coefficient);

    BigNum::Number result;

    if (!BigNum::Mul(result, correction, key.primeQ)) return false;

    BigNum::Add(result, result, second);

    Crypto::SecureZero(&baseP, sizeof(baseP));
    Crypto::SecureZero(&baseQ, sizeof(baseQ));
    Crypto::SecureZero(&firstMontgomery, sizeof(firstMontgomery));
    Crypto::SecureZero(&secondMontgomery, sizeof(secondMontgomery));

    BigNum::Montgomery modulusContext;
    BigNum::Number check;

    if (!BigNum::MontgomeryInit(modulusContext, key.modulus)) return false;

    BigNum::ModExp(modulusContext, check, result, key.publicExponent, BigNum::BitLength(key.publicExponent));

    if (BigNum::Compare(check, value) != 0) return false;

    return BigNum::ToBytes(result, output, modulusBytes);
}

bool Rsa::ValidateKey(const Rsa::PrivateKey& key, Crypto::Drbg& drbg)
{
    if (!Rsa::KeySizeSupported(key.bits)) return false;

    BigNum::Number product;

    if (!BigNum::Mul(product, key.primeP, key.primeQ)) return false;
    if (BigNum::Compare(product, key.modulus) != 0) return false;

    BigNum::Number probe;
    Types::U8 input[Rsa::MAX_MODULUS_BYTES];
    Types::U8 signature[Rsa::MAX_MODULUS_BYTES];
    Types::U8 recovered[Rsa::MAX_MODULUS_BYTES];
    const Types::U32 modulusBytes = Rsa::ModulusBytes(key.bits);

    if (!BigNum::RandomRange(probe, key.modulus, drbg)) return false;

    BigNum::ToBytes(probe, input, modulusBytes);

    Rsa::PublicKey publicKey;

    Rsa::PublicFromPrivate(key, publicKey);

    if (!Rsa::RawPrivate(key, input, modulusBytes, signature)) return false;
    if (!Rsa::RawPublic(publicKey, signature, modulusBytes, recovered)) return false;

    return std::memcmp(input, recovered, modulusBytes) == 0;
}

bool Rsa::DigestInfoPrefix(Crypto::Digest digest, const Types::U8*& prefix, Types::U32& length)
{
    switch (digest)
    {
        case Crypto::Digest::Md5: prefix = DIGEST_INFO_MD5; length = sizeof(DIGEST_INFO_MD5); return true;
        case Crypto::Digest::Sha1: prefix = DIGEST_INFO_SHA1; length = sizeof(DIGEST_INFO_SHA1); return true;
        case Crypto::Digest::Sha224: prefix = DIGEST_INFO_SHA224; length = sizeof(DIGEST_INFO_SHA224); return true;
        case Crypto::Digest::Sha256: prefix = DIGEST_INFO_SHA256; length = sizeof(DIGEST_INFO_SHA256); return true;
        case Crypto::Digest::Sha384: prefix = DIGEST_INFO_SHA384; length = sizeof(DIGEST_INFO_SHA384); return true;
        case Crypto::Digest::Sha512: prefix = DIGEST_INFO_SHA512; length = sizeof(DIGEST_INFO_SHA512); return true;
        default: prefix = nullptr; length = 0; return digest == Crypto::Digest::None;
    }
}

static bool BuildPkcs1SignatureBlock(Types::U32 modulusBytes, Crypto::Digest digest, const Types::U8* hash, Types::U32 hashLength,
                                     Types::U8* block)
{
    const Types::U8* prefix = nullptr;
    Types::U32 prefixLength = 0;

    if (!Rsa::DigestInfoPrefix(digest, prefix, prefixLength)) return false;
    if (digest != Crypto::Digest::None && hashLength != Crypto::DigestBytes(digest)) return false;

    const Types::U32 payloadLength = prefixLength + hashLength;

    if (payloadLength + Rsa::PKCS1_OVERHEAD_BYTES > modulusBytes) return false;

    const Types::U32 paddingLength = modulusBytes - 3 - payloadLength;

    block[0] = 0x00;
    block[1] = 0x01;
    std::memset(block + 2, 0xFF, paddingLength);
    block[2 + paddingLength] = 0x00;

    if (prefixLength != 0) std::memcpy(block + 3 + paddingLength, prefix, prefixLength);

    std::memcpy(block + 3 + paddingLength + prefixLength, hash, hashLength);

    return true;
}

bool Rsa::SignPkcs1(const Rsa::PrivateKey& key, Crypto::Digest digest, const Types::U8* hash, Types::U32 hashLength,
                    Types::U8* signature)
{
    const Types::U32 modulusBytes = Rsa::ModulusBytes(key.bits);

    Types::U8 block[Rsa::MAX_MODULUS_BYTES];

    if (!BuildPkcs1SignatureBlock(modulusBytes, digest, hash, hashLength, block)) return false;

    return Rsa::RawPrivate(key, block, modulusBytes, signature);
}

bool Rsa::VerifyPkcs1(const Rsa::PublicKey& key, Crypto::Digest digest, const Types::U8* hash, Types::U32 hashLength,
                      const Types::U8* signature, Types::U32 signatureLength)
{
    const Types::U32 modulusBytes = Rsa::ModulusBytes(key.bits);

    Types::U8 expected[Rsa::MAX_MODULUS_BYTES];
    Types::U8 recovered[Rsa::MAX_MODULUS_BYTES];

    if (signatureLength != modulusBytes) return false;
    if (!BuildPkcs1SignatureBlock(modulusBytes, digest, hash, hashLength, expected)) return false;
    if (!Rsa::RawPublic(key, signature, signatureLength, recovered)) return false;

    return Crypto::ConstantTimeEqual(expected, recovered, modulusBytes);
}

static bool PssHash(Crypto::Digest digest, const Types::U8* hash, const Types::U8* salt, Types::U32 saltLength, Types::U8* output)
{
    Types::U8 zeros[PSS_PREFIX_ZERO_BYTES];
    Crypto::HashContext context;

    std::memset(zeros, 0, sizeof(zeros));

    if (!Crypto::HashInit(context, digest)) return false;

    Crypto::HashUpdate(context, zeros, sizeof(zeros));
    Crypto::HashUpdate(context, hash, Crypto::DigestBytes(digest));
    Crypto::HashUpdate(context, salt, saltLength);
    Crypto::HashFinal(context, output);

    return true;
}

bool Rsa::SignPss(const Rsa::PrivateKey& key, Crypto::Digest digest, const Types::U8* hash, Types::U32 saltLength,
                  Crypto::Drbg& drbg, Types::U8* signature)
{
    const Types::U32 hashLength = Crypto::DigestBytes(digest);
    const Types::U32 modulusBytes = Rsa::ModulusBytes(key.bits);
    const Types::U32 encodedBits = key.bits - 1;
    const Types::U32 encodedLength = (encodedBits + 7) / 8;

    if (hashLength == 0) return false;
    if (encodedLength < hashLength + saltLength + 2) return false;

    Types::U8 salt[Rsa::MAX_MODULUS_BYTES];
    Types::U8 digestOfMessage[Crypto::MAX_DIGEST_BYTES];

    if (saltLength != 0 && !Crypto::DrbgGenerate(drbg, salt, saltLength, nullptr, 0)) return false;
    if (!PssHash(digest, hash, salt, saltLength, digestOfMessage)) return false;

    const Types::U32 dataLength = encodedLength - hashLength - 1;

    Types::U8 encoded[Rsa::MAX_MODULUS_BYTES];
    Types::U8 mask[Rsa::MAX_MODULUS_BYTES];

    std::memset(encoded, 0, sizeof(encoded));
    encoded[dataLength - saltLength - 1] = 0x01;
    std::memcpy(encoded + dataLength - saltLength, salt, saltLength);

    if (!Crypto::Mgf1(digest, digestOfMessage, hashLength, mask, dataLength)) return false;

    for (Types::U32 index = 0; index < dataLength; ++index) encoded[index] = static_cast<Types::U8>(encoded[index] ^ mask[index]);

    encoded[0] = static_cast<Types::U8>(encoded[0] & (0xFFu >> (8 * encodedLength - encodedBits)));
    std::memcpy(encoded + dataLength, digestOfMessage, hashLength);
    encoded[encodedLength - 1] = PSS_TRAILER;

    Types::U8 block[Rsa::MAX_MODULUS_BYTES];
    const Types::U32 leading = modulusBytes - encodedLength;

    std::memset(block, 0, leading);
    std::memcpy(block + leading, encoded, encodedLength);

    return Rsa::RawPrivate(key, block, modulusBytes, signature);
}

bool Rsa::VerifyPss(const Rsa::PublicKey& key, Crypto::Digest digest, const Types::U8* hash, Types::U32 saltLength,
                    const Types::U8* signature, Types::U32 signatureLength)
{
    const Types::U32 hashLength = Crypto::DigestBytes(digest);
    const Types::U32 modulusBytes = Rsa::ModulusBytes(key.bits);
    const Types::U32 encodedBits = key.bits - 1;
    const Types::U32 encodedLength = (encodedBits + 7) / 8;

    if (hashLength == 0 || signatureLength != modulusBytes) return false;
    if (encodedLength < hashLength + saltLength + 2) return false;

    Types::U8 block[Rsa::MAX_MODULUS_BYTES];

    if (!Rsa::RawPublic(key, signature, signatureLength, block)) return false;

    const Types::U32 leading = modulusBytes - encodedLength;

    for (Types::U32 index = 0; index < leading; ++index)
    {
        if (block[index] != 0) return false;
    }

    const Types::U8* encoded = block + leading;

    if (encoded[encodedLength - 1] != PSS_TRAILER) return false;

    const Types::U32 dataLength = encodedLength - hashLength - 1;
    const Types::U8 topMask = static_cast<Types::U8>(0xFFu >> (8 * encodedLength - encodedBits));

    if ((encoded[0] & ~topMask) != 0) return false;

    Types::U8 data[Rsa::MAX_MODULUS_BYTES];

    if (!Crypto::Mgf1(digest, encoded + dataLength, hashLength, data, dataLength)) return false;

    for (Types::U32 index = 0; index < dataLength; ++index) data[index] = static_cast<Types::U8>(data[index] ^ encoded[index]);

    data[0] = static_cast<Types::U8>(data[0] & topMask);

    const Types::U32 separator = dataLength - saltLength - 1;

    for (Types::U32 index = 0; index < separator; ++index)
    {
        if (data[index] != 0) return false;
    }

    if (data[separator] != 0x01) return false;

    Types::U8 expected[Crypto::MAX_DIGEST_BYTES];

    if (!PssHash(digest, hash, data + dataLength - saltLength, saltLength, expected)) return false;

    return Crypto::ConstantTimeEqual(expected, encoded + dataLength, hashLength);
}

bool Rsa::EncryptPkcs1(const Rsa::PublicKey& key, const Types::U8* message, Types::U32 length, Crypto::Drbg& drbg,
                       Types::U8* output)
{
    const Types::U32 modulusBytes = Rsa::ModulusBytes(key.bits);

    if (length + Rsa::PKCS1_OVERHEAD_BYTES > modulusBytes) return false;

    Types::U8 block[Rsa::MAX_MODULUS_BYTES];
    const Types::U32 paddingLength = modulusBytes - 3 - length;

    block[0] = 0x00;
    block[1] = 0x02;

    if (!Crypto::DrbgGenerate(drbg, block + 2, paddingLength, nullptr, 0)) return false;

    for (Types::U32 index = 0; index < paddingLength; ++index)
    {
        while (block[2 + index] == 0)
        {
            if (!Crypto::DrbgGenerate(drbg, block + 2 + index, 1, nullptr, 0)) return false;
        }
    }

    block[2 + paddingLength] = 0x00;
    std::memcpy(block + 3 + paddingLength, message, length);

    return Rsa::RawPublic(key, block, modulusBytes, output);
}

bool Rsa::DecryptPkcs1(const Rsa::PrivateKey& key, const Types::U8* input, Types::U32 length, Types::U8* message,
                       Types::U32& messageLength)
{
    const Types::U32 modulusBytes = Rsa::ModulusBytes(key.bits);

    Types::U8 block[Rsa::MAX_MODULUS_BYTES];

    if (length != modulusBytes) return false;
    if (!Rsa::RawPrivate(key, input, length, block)) return false;

    Types::U32 valid = (block[0] == 0x00 ? 1u : 0u) & (block[1] == 0x02 ? 1u : 0u);
    Types::U32 separator = 0;
    Types::U32 found = 0;

    for (Types::U32 index = 2; index < modulusBytes; ++index)
    {
        const Types::U32 isZero = block[index] == 0 ? 1u : 0u;
        const Types::U32 first = isZero & (found ^ 1u);

        separator |= first * index;
        found |= isZero;
    }

    valid &= found;
    valid &= separator >= 2 + Rsa::PKCS1_MIN_PADDING_BYTES ? 1u : 0u;

    if (valid == 0) return false;

    messageLength = modulusBytes - separator - 1;
    std::memcpy(message, block + separator + 1, messageLength);

    Crypto::SecureZero(block, sizeof(block));

    return true;
}

bool Rsa::EncryptOaep(const Rsa::PublicKey& key, Crypto::Digest digest, Crypto::Digest maskDigest, const Types::U8* message,
                      Types::U32 length, Crypto::Drbg& drbg, Types::U8* output)
{
    const Types::U32 hashLength = Crypto::DigestBytes(digest);
    const Types::U32 modulusBytes = Rsa::ModulusBytes(key.bits);

    if (hashLength == 0 || !Crypto::DigestSupported(maskDigest)) return false;
    if (modulusBytes < 2 * hashLength + 2 || length > modulusBytes - 2 * hashLength - 2) return false;

    const Types::U32 dataLength = modulusBytes - hashLength - 1;

    Types::U8 block[Rsa::MAX_MODULUS_BYTES];
    Types::U8 mask[Rsa::MAX_MODULUS_BYTES];
    Types::U8* seed = block + 1;
    Types::U8* data = block + 1 + hashLength;

    std::memset(block, 0, sizeof(block));

    if (!Crypto::Hash(digest, nullptr, 0, data)) return false;

    data[dataLength - length - 1] = 0x01;
    std::memcpy(data + dataLength - length, message, length);

    if (!Crypto::DrbgGenerate(drbg, seed, hashLength, nullptr, 0)) return false;
    if (!Crypto::Mgf1(maskDigest, seed, hashLength, mask, dataLength)) return false;

    for (Types::U32 index = 0; index < dataLength; ++index) data[index] = static_cast<Types::U8>(data[index] ^ mask[index]);

    if (!Crypto::Mgf1(maskDigest, data, dataLength, mask, hashLength)) return false;

    for (Types::U32 index = 0; index < hashLength; ++index) seed[index] = static_cast<Types::U8>(seed[index] ^ mask[index]);

    return Rsa::RawPublic(key, block, modulusBytes, output);
}

bool Rsa::DecryptOaep(const Rsa::PrivateKey& key, Crypto::Digest digest, Crypto::Digest maskDigest, const Types::U8* input,
                      Types::U32 length, Types::U8* message, Types::U32& messageLength)
{
    const Types::U32 hashLength = Crypto::DigestBytes(digest);
    const Types::U32 modulusBytes = Rsa::ModulusBytes(key.bits);

    if (hashLength == 0 || !Crypto::DigestSupported(maskDigest)) return false;
    if (length != modulusBytes || modulusBytes < 2 * hashLength + 2) return false;

    Types::U8 block[Rsa::MAX_MODULUS_BYTES];
    Types::U8 mask[Rsa::MAX_MODULUS_BYTES];

    if (!Rsa::RawPrivate(key, input, length, block)) return false;

    const Types::U32 dataLength = modulusBytes - hashLength - 1;
    Types::U8* seed = block + 1;
    Types::U8* data = block + 1 + hashLength;

    if (!Crypto::Mgf1(maskDigest, data, dataLength, mask, hashLength)) return false;

    for (Types::U32 index = 0; index < hashLength; ++index) seed[index] = static_cast<Types::U8>(seed[index] ^ mask[index]);

    if (!Crypto::Mgf1(maskDigest, seed, hashLength, mask, dataLength)) return false;

    for (Types::U32 index = 0; index < dataLength; ++index) data[index] = static_cast<Types::U8>(data[index] ^ mask[index]);

    Types::U8 labelHash[Crypto::MAX_DIGEST_BYTES];

    Crypto::Hash(digest, nullptr, 0, labelHash);

    Types::U32 valid = block[0] == 0 ? 1u : 0u;

    valid &= Crypto::ConstantTimeEqual(labelHash, data, hashLength) ? 1u : 0u;

    Types::U32 separator = 0;
    Types::U32 found = 0;
    Types::U32 badPadding = 0;

    for (Types::U32 index = hashLength; index < dataLength; ++index)
    {
        const Types::U32 isOne = data[index] == 0x01 ? 1u : 0u;
        const Types::U32 isZero = data[index] == 0x00 ? 1u : 0u;
        const Types::U32 searching = found ^ 1u;

        separator |= (isOne & searching) * index;
        badPadding |= searching & (isOne ^ 1u) & (isZero ^ 1u);
        found |= isOne;
    }

    valid &= found & (badPadding ^ 1u);

    Crypto::SecureZero(mask, sizeof(mask));

    if (valid == 0)
    {
        Crypto::SecureZero(block, sizeof(block));

        return false;
    }

    messageLength = dataLength - separator - 1;
    std::memcpy(message, data + separator + 1, messageLength);

    Crypto::SecureZero(block, sizeof(block));

    return true;
}
