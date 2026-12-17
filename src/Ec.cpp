#include "Ec.hpp"

#include "BigNum.hpp"
#include "Der.hpp"

#include <cstring>

struct CurveParameters
{
    const char* prime;
    const char* b;
    const char* order;
    const char* generatorX;
    const char* generatorY;
    const char* oid;
    Types::U32 fieldBytes;
};

static const CurveParameters PARAMETERS[Ec::WEIERSTRASS_CURVE_COUNT] =
{
    {
        "ffffffffffffffffffffffffffffffff000000000000000000000001",
        "b4050a850c04b3abf54132565044b0b7d7bfd8ba270b39432355ffb4",
        "ffffffffffffffffffffffffffff16a2e0b8f03e13dd29455c5c2a3d",
        "b70e0cbd6bb4bf7f321390b94a03c1d356c21122343280d6115c1d21",
        "bd376388b5f723fb4c22dfe6cd4375a05a07476444d5819985007e34",
        "1.3.132.0.33",
        28
    },
    {
        "ffffffff00000001000000000000000000000000ffffffffffffffffffffffff",
        "5ac635d8aa3a93e7b3ebbd55769886bc651d06b0cc53b0f63bce3c3e27d2604b",
        "ffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551",
        "6b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c296",
        "4fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5",
        "1.2.840.10045.3.1.7",
        32
    },
    {
        "fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffeffffffff0000000000000000ffffffff",
        "b3312fa7e23ee7e4988e056be3f82d19181d9c6efe8141120314088f5013875ac656398d8a2ed19d2a85c8edd3ec2aef",
        "ffffffffffffffffffffffffffffffffffffffffffffffffc7634d81f4372ddf581a0db248b0a77aecec196accc52973",
        "aa87ca22be8b05378eb1c71ef320ad746e1d3b628ba79b9859f741e082542a385502f25dbf55296c3a545e3872760ab7",
        "3617de4a96262c6f5d9e98bf9292dc29f8f41dbd289a147ce9da3113b5f0b8c00a60b1ce1d7e819d7a431d7c90ea0e5f",
        "1.3.132.0.34",
        48
    },
    {
        "01ffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff"
        "ffffffffffffff",
        "0051953eb9618e1c9a1f929a21a0b68540eea2da725b99b315f3b8b489918ef109e156193951ec7e937b1652c0bd3bb1bf073573df883d2c34f1ef"
        "451fd46b503f00",
        "01fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffa51868783bf2f966b7fcc0148f709a5d03bb5c9b8899c47ae"
        "bb6fb71e91386409",
        "00c6858e06b70404e9cd9e3ecb662395b4429c648139053fb521f828af606b4d3dbaa14b5e77efe75928fe1dc127a2ffa8de3348b3c1856a429b"
        "f97e7e31c2e5bd66",
        "011839296a789a3bc0045c8a5fb42c7d1bd998f54449579b446817afbd17273e662c97ee72995ef42640c550b9013fad0761353c7086a272c240"
        "88be94769fd16650",
        "1.3.132.0.35",
        66
    }
};

struct WeierstrassCurve
{
    BigNum::Montgomery field;
    BigNum::Montgomery order;
    BigNum::Number b;
    BigNum::Number generatorX;
    BigNum::Number generatorY;
    Types::U32 fieldBytes;
    Types::U32 orderBits;
    bool ready;
};

struct ProjectivePoint
{
    BigNum::Number x;
    BigNum::Number y;
    BigNum::Number z;
};

static WeierstrassCurve gCurves[Ec::WEIERSTRASS_CURVE_COUNT];

static Types::U32 HexNibble(char symbol)
{
    if (symbol >= '0' && symbol <= '9') return static_cast<Types::U32>(symbol - '0');
    if (symbol >= 'a' && symbol <= 'f') return static_cast<Types::U32>(symbol - 'a' + 10);

    return static_cast<Types::U32>(symbol - 'A' + 10);
}

static void ParseHex(const char* hex, BigNum::Number& value)
{
    Types::U8 bytes[Ec::MAX_FIELD_BYTES * 2];
    const Types::U32 length = static_cast<Types::U32>(std::strlen(hex)) / 2;

    for (Types::U32 index = 0; index < length; ++index)
    {
        bytes[index] = static_cast<Types::U8>((HexNibble(hex[index * 2]) << 4) | HexNibble(hex[index * 2 + 1]));
    }

    BigNum::FromBytes(value, bytes, length);
}

static void ConditionalSwap(BigNum::Number& left, BigNum::Number& right, Types::U32 limbs, Types::U64 swap)
{
    const Types::U64 mask = 0ull - (swap & 1ull);

    for (Types::U32 index = 0; index < limbs; ++index)
    {
        const Types::U64 difference = (left.limbs[index] ^ right.limbs[index]) & mask;

        left.limbs[index] ^= difference;
        right.limbs[index] ^= difference;
    }
}

static const WeierstrassCurve* PrepareCurve(Ec::Curve curve)
{
    const Types::U32 index = static_cast<Types::U32>(curve);

    if (index >= Ec::WEIERSTRASS_CURVE_COUNT) return nullptr;

    WeierstrassCurve& context = gCurves[index];

    if (context.ready) return &context;

    const CurveParameters& parameters = PARAMETERS[index];

    BigNum::Number prime;
    BigNum::Number order;
    BigNum::Number value;

    ParseHex(parameters.prime, prime);
    ParseHex(parameters.order, order);

    if (!BigNum::MontgomeryInit(context.field, prime)) return nullptr;
    if (!BigNum::MontgomeryInit(context.order, order)) return nullptr;

    ParseHex(parameters.b, value);
    BigNum::ToMontgomery(context.field, context.b, value);
    ParseHex(parameters.generatorX, value);
    BigNum::ToMontgomery(context.field, context.generatorX, value);
    ParseHex(parameters.generatorY, value);
    BigNum::ToMontgomery(context.field, context.generatorY, value);

    context.fieldBytes = parameters.fieldBytes;
    context.orderBits = BigNum::BitLength(order);
    context.ready = true;

    return &context;
}

static void Triple(const BigNum::Montgomery& field, BigNum::Number& result, const BigNum::Number& value)
{
    BigNum::Number doubled;

    BigNum::ModAdd(field, doubled, value, value);
    BigNum::ModAdd(field, result, doubled, value);
}

static void PointAdd(const WeierstrassCurve& curve, ProjectivePoint& result, const ProjectivePoint& left,
                     const ProjectivePoint& right)
{
    const BigNum::Montgomery& field = curve.field;

    BigNum::Number xx;
    BigNum::Number yy;
    BigNum::Number zz;
    BigNum::Number sumLeft;
    BigNum::Number sumRight;
    BigNum::Number pairs;
    BigNum::Number xyPairs;
    BigNum::Number yzPairs;
    BigNum::Number xzPairs;

    BigNum::MontgomeryMultiply(field, xx, left.x, right.x);
    BigNum::MontgomeryMultiply(field, yy, left.y, right.y);
    BigNum::MontgomeryMultiply(field, zz, left.z, right.z);

    BigNum::ModAdd(field, sumLeft, left.x, left.y);
    BigNum::ModAdd(field, sumRight, right.x, right.y);
    BigNum::MontgomeryMultiply(field, xyPairs, sumLeft, sumRight);
    BigNum::ModAdd(field, pairs, xx, yy);
    BigNum::ModSub(field, xyPairs, xyPairs, pairs);

    BigNum::ModAdd(field, sumLeft, left.y, left.z);
    BigNum::ModAdd(field, sumRight, right.y, right.z);
    BigNum::MontgomeryMultiply(field, yzPairs, sumLeft, sumRight);
    BigNum::ModAdd(field, pairs, yy, zz);
    BigNum::ModSub(field, yzPairs, yzPairs, pairs);

    BigNum::ModAdd(field, sumLeft, left.x, left.z);
    BigNum::ModAdd(field, sumRight, right.x, right.z);
    BigNum::MontgomeryMultiply(field, xzPairs, sumLeft, sumRight);
    BigNum::ModAdd(field, pairs, xx, zz);
    BigNum::ModSub(field, xzPairs, xzPairs, pairs);

    BigNum::Number bzz;
    BigNum::Number bzzPart;
    BigNum::Number bzzTriple;
    BigNum::Number yyMinus;
    BigNum::Number yyPlus;
    BigNum::Number zzTriple;
    BigNum::Number bxz;
    BigNum::Number bxzPart;
    BigNum::Number bxzTriple;
    BigNum::Number xxTriple;
    BigNum::Number xxMinusZz;

    BigNum::MontgomeryMultiply(field, bzz, curve.b, zz);
    BigNum::ModSub(field, bzzPart, xzPairs, bzz);
    Triple(field, bzzTriple, bzzPart);
    BigNum::ModSub(field, yyMinus, yy, bzzTriple);
    BigNum::ModAdd(field, yyPlus, yy, bzzTriple);

    Triple(field, zzTriple, zz);
    BigNum::MontgomeryMultiply(field, bxz, curve.b, xzPairs);
    BigNum::ModAdd(field, pairs, zzTriple, xx);
    BigNum::ModSub(field, bxzPart, bxz, pairs);
    Triple(field, bxzTriple, bxzPart);

    Triple(field, xxTriple, xx);
    BigNum::ModSub(field, xxMinusZz, xxTriple, zzTriple);

    BigNum::Number first;
    BigNum::Number second;

    BigNum::MontgomeryMultiply(field, first, yyPlus, xyPairs);
    BigNum::MontgomeryMultiply(field, second, yzPairs, bxzTriple);
    BigNum::ModSub(field, result.x, first, second);

    BigNum::MontgomeryMultiply(field, first, yyPlus, yyMinus);
    BigNum::MontgomeryMultiply(field, second, xxMinusZz, bxzTriple);
    BigNum::ModAdd(field, result.y, first, second);

    BigNum::MontgomeryMultiply(field, first, yyMinus, yzPairs);
    BigNum::MontgomeryMultiply(field, second, xyPairs, xxMinusZz);
    BigNum::ModAdd(field, result.z, first, second);
}

static void Identity(const WeierstrassCurve& curve, ProjectivePoint& point)
{
    BigNum::Zero(point.x);
    point.y = curve.field.one;
    BigNum::Zero(point.z);
}

static void ScalarMultiply(const WeierstrassCurve& curve, ProjectivePoint& result, const ProjectivePoint& point,
                           const BigNum::Number& scalar)
{
    ProjectivePoint low;
    ProjectivePoint high = point;

    Identity(curve, low);

    const Types::U32 limbs = curve.field.limbs;

    for (Types::U32 bit = curve.orderBits; bit > 0; --bit)
    {
        const Types::U64 set = BigNum::TestBit(scalar, bit - 1) ? 1ull : 0ull;

        ConditionalSwap(low.x, high.x, limbs, set);
        ConditionalSwap(low.y, high.y, limbs, set);
        ConditionalSwap(low.z, high.z, limbs, set);

        PointAdd(curve, high, low, high);
        PointAdd(curve, low, low, low);

        ConditionalSwap(low.x, high.x, limbs, set);
        ConditionalSwap(low.y, high.y, limbs, set);
        ConditionalSwap(low.z, high.z, limbs, set);
    }

    result = low;
}

static void GeneratorPoint(const WeierstrassCurve& curve, ProjectivePoint& point)
{
    point.x = curve.generatorX;
    point.y = curve.generatorY;
    point.z = curve.field.one;
}

static bool ToAffine(const WeierstrassCurve& curve, const ProjectivePoint& point, BigNum::Number& x, BigNum::Number& y)
{
    BigNum::Number z;

    BigNum::FromMontgomery(curve.field, z, point.z);

    if (BigNum::IsZero(z)) return false;

    BigNum::Number inverse;
    BigNum::Number inverseMontgomery;
    BigNum::Number coordinate;

    BigNum::ModInversePrime(curve.field, inverse, z);
    BigNum::ToMontgomery(curve.field, inverseMontgomery, inverse);

    BigNum::MontgomeryMultiply(curve.field, coordinate, point.x, inverseMontgomery);
    BigNum::FromMontgomery(curve.field, x, coordinate);

    BigNum::MontgomeryMultiply(curve.field, coordinate, point.y, inverseMontgomery);
    BigNum::FromMontgomery(curve.field, y, coordinate);

    return true;
}

static bool OnCurve(const WeierstrassCurve& curve, const BigNum::Number& xMontgomery, const BigNum::Number& yMontgomery)
{
    const BigNum::Montgomery& field = curve.field;

    BigNum::Number left;
    BigNum::Number right;
    BigNum::Number square;
    BigNum::Number tripleX;

    BigNum::MontgomeryMultiply(field, left, yMontgomery, yMontgomery);
    BigNum::MontgomeryMultiply(field, square, xMontgomery, xMontgomery);
    BigNum::MontgomeryMultiply(field, right, square, xMontgomery);
    Triple(field, tripleX, xMontgomery);
    BigNum::ModSub(field, right, right, tripleX);
    BigNum::ModAdd(field, right, right, curve.b);

    return BigNum::Compare(left, right) == 0;
}

static bool DecodePoint(const WeierstrassCurve& curve, const Types::U8* bytes, Types::U32 length, ProjectivePoint& point)
{
    if (length != 1 + curve.fieldBytes * 2) return false;
    if (bytes[0] != Ec::UNCOMPRESSED_POINT) return false;

    BigNum::Number x;
    BigNum::Number y;

    BigNum::FromBytes(x, bytes + 1, curve.fieldBytes);
    BigNum::FromBytes(y, bytes + 1 + curve.fieldBytes, curve.fieldBytes);

    if (BigNum::Compare(x, curve.field.modulus) >= 0) return false;
    if (BigNum::Compare(y, curve.field.modulus) >= 0) return false;

    BigNum::ToMontgomery(curve.field, point.x, x);
    BigNum::ToMontgomery(curve.field, point.y, y);
    point.z = curve.field.one;

    return OnCurve(curve, point.x, point.y);
}

static bool EncodePoint(const WeierstrassCurve& curve, const ProjectivePoint& point, Types::U8* output)
{
    BigNum::Number x;
    BigNum::Number y;

    if (!ToAffine(curve, point, x, y)) return false;

    output[0] = Ec::UNCOMPRESSED_POINT;
    BigNum::ToBytes(x, output + 1, curve.fieldBytes);
    BigNum::ToBytes(y, output + 1 + curve.fieldBytes, curve.fieldBytes);

    return true;
}

static bool LoadPrivate(const WeierstrassCurve& curve, const Types::U8* privateKey, Types::U32 length, BigNum::Number& scalar)
{
    if (length == 0 || length > curve.fieldBytes) return false;
    if (!BigNum::FromBytes(scalar, privateKey, length)) return false;
    if (BigNum::IsZero(scalar)) return false;

    return BigNum::Compare(scalar, curve.order.modulus) < 0;
}

bool Ec::IsWeierstrass(Ec::Curve curve)
{
    return static_cast<Types::U32>(curve) < Ec::WEIERSTRASS_CURVE_COUNT;
}

Types::U32 Ec::FieldBytes(Ec::Curve curve)
{
    if (!Ec::IsWeierstrass(curve)) return 0;

    return PARAMETERS[static_cast<Types::U32>(curve)].fieldBytes;
}

Types::U32 Ec::OrderBits(Ec::Curve curve)
{
    const WeierstrassCurve* context = PrepareCurve(curve);

    return context == nullptr ? 0 : context->orderBits;
}

Types::U32 Ec::PointBytes(Ec::Curve curve)
{
    if (!Ec::IsWeierstrass(curve)) return 0;

    return 1 + Ec::FieldBytes(curve) * 2;
}

const char* Ec::CurveOid(Ec::Curve curve)
{
    if (!Ec::IsWeierstrass(curve)) return nullptr;

    return PARAMETERS[static_cast<Types::U32>(curve)].oid;
}

bool Ec::CurveFromOid(const Types::U8* oid, Types::U32 length, Ec::Curve& curve)
{
    for (Types::U32 index = 0; index < Ec::WEIERSTRASS_CURVE_COUNT; ++index)
    {
        Types::U8 encoded[Der::MAX_OID_BYTES];
        const Types::U32 encodedLength = Der::EncodeOid(PARAMETERS[index].oid, encoded, sizeof(encoded));

        if (encodedLength != length || std::memcmp(encoded, oid, length) != 0) continue;

        curve = static_cast<Ec::Curve>(index);

        return true;
    }

    return false;
}

bool Ec::ValidatePrivate(Ec::Curve curve, const Types::U8* privateKey, Types::U32 length)
{
    const WeierstrassCurve* context = PrepareCurve(curve);

    if (context == nullptr) return false;

    BigNum::Number scalar;

    return LoadPrivate(*context, privateKey, length, scalar);
}

bool Ec::ValidatePublic(Ec::Curve curve, const Types::U8* point, Types::U32 length)
{
    const WeierstrassCurve* context = PrepareCurve(curve);

    if (context == nullptr) return false;

    ProjectivePoint decoded;

    return DecodePoint(*context, point, length, decoded);
}

bool Ec::PublicFromPrivate(Ec::Curve curve, const Types::U8* privateKey, Types::U8* publicPoint)
{
    const WeierstrassCurve* context = PrepareCurve(curve);

    if (context == nullptr) return false;

    BigNum::Number scalar;

    if (!LoadPrivate(*context, privateKey, context->fieldBytes, scalar)) return false;

    ProjectivePoint generator;
    ProjectivePoint product;

    GeneratorPoint(*context, generator);
    ScalarMultiply(*context, product, generator, scalar);

    const bool encoded = EncodePoint(*context, product, publicPoint);

    Crypto::SecureZero(&scalar, sizeof(scalar));

    return encoded;
}

bool Ec::GenerateKey(Ec::Curve curve, Crypto::Drbg& drbg, Types::U8* privateKey, Types::U8* publicPoint)
{
    const WeierstrassCurve* context = PrepareCurve(curve);

    if (context == nullptr) return false;

    BigNum::Number scalar;

    if (!BigNum::RandomRange(scalar, context->order.modulus, drbg)) return false;

    BigNum::ToBytes(scalar, privateKey, context->fieldBytes);
    Crypto::SecureZero(&scalar, sizeof(scalar));

    return Ec::PublicFromPrivate(curve, privateKey, publicPoint);
}

static void DigestToScalar(const WeierstrassCurve& curve, const Types::U8* digest, Types::U32 digestLength, BigNum::Number& scalar)
{
    const Types::U32 orderBytes = (curve.orderBits + 7) / 8;
    const Types::U32 taken = digestLength < orderBytes ? digestLength : orderBytes;

    BigNum::FromBytes(scalar, digest, taken);

    if (taken * 8 > curve.orderBits) BigNum::ShiftRight(scalar, taken * 8 - curve.orderBits);

    if (BigNum::Compare(scalar, curve.order.modulus) >= 0) BigNum::Sub(scalar, scalar, curve.order.modulus);
}

static bool EncodeSignature(const WeierstrassCurve& curve, const BigNum::Number& r, const BigNum::Number& s, Types::U8* output,
                            Types::U32& length)
{
    Types::U8 bytes[Ec::MAX_FIELD_BYTES];
    Der::Writer writer;

    Der::Init(writer, output, Ec::MAX_SIGNATURE_BYTES);
    Der::Begin(writer, Der::SEQUENCE);
    BigNum::ToBytes(r, bytes, curve.fieldBytes);
    Der::UnsignedInteger(writer, bytes, curve.fieldBytes);
    BigNum::ToBytes(s, bytes, curve.fieldBytes);
    Der::UnsignedInteger(writer, bytes, curve.fieldBytes);
    Der::End(writer);

    length = writer.length;

    return Der::Ok(writer);
}

static bool DecodeSignature(const WeierstrassCurve& curve, const Types::U8* signature, Types::U32 length, BigNum::Number& r,
                            BigNum::Number& s)
{
    Der::Cursor outer;
    Der::Cursor inner;
    Der::Element element;

    Der::Open(outer, signature, length);

    if (!Der::Next(outer, element) || !Der::IsUniversal(element, Der::SEQUENCE)) return false;
    if (!Der::AtEnd(outer)) return false;
    if (!Der::Enter(element, inner)) return false;

    const Types::U8* bytes = nullptr;
    Types::U32 byteLength = 0;

    if (!Der::Next(inner, element) || !Der::IsUniversal(element, Der::INTEGER)) return false;
    if (!Der::ReadUnsigned(element, bytes, byteLength) || byteLength > curve.fieldBytes) return false;

    BigNum::FromBytes(r, bytes, byteLength);

    if (!Der::Next(inner, element) || !Der::IsUniversal(element, Der::INTEGER)) return false;
    if (!Der::ReadUnsigned(element, bytes, byteLength) || byteLength > curve.fieldBytes) return false;

    BigNum::FromBytes(s, bytes, byteLength);

    return Der::AtEnd(inner);
}

bool Ec::EcdsaSign(Ec::Curve curve, const Types::U8* privateKey, const Types::U8* digest, Types::U32 digestLength,
                   Crypto::Drbg& drbg, Types::U8* signature, Types::U32& signatureLength)
{
    const WeierstrassCurve* context = PrepareCurve(curve);

    if (context == nullptr) return false;

    BigNum::Number secret;

    if (!LoadPrivate(*context, privateKey, context->fieldBytes, secret)) return false;

    BigNum::Number message;

    DigestToScalar(*context, digest, digestLength, message);

    Types::U8 seed[Ec::HEDGE_ENTROPY_BYTES + Ec::MAX_FIELD_BYTES * 2];
    Types::U8 messageBytes[Ec::MAX_FIELD_BYTES];

    if (!Crypto::DrbgGenerate(drbg, seed, Ec::HEDGE_ENTROPY_BYTES, nullptr, 0)) return false;

    std::memcpy(seed + Ec::HEDGE_ENTROPY_BYTES, privateKey, context->fieldBytes);
    BigNum::ToBytes(message, messageBytes, context->fieldBytes);
    std::memcpy(seed + Ec::HEDGE_ENTROPY_BYTES + context->fieldBytes, messageBytes, context->fieldBytes);

    Crypto::Drbg nonceSource;

    std::memset(&nonceSource, 0, sizeof(nonceSource));

    const bool seeded = Crypto::DrbgInstantiate(nonceSource, seed, Ec::HEDGE_ENTROPY_BYTES + context->fieldBytes * 2, nullptr, 0);

    Crypto::SecureZero(seed, sizeof(seed));

    if (!seeded) return false;

    ProjectivePoint generator;

    GeneratorPoint(*context, generator);

    bool signedOk = false;

    for (Types::U32 attempt = 0; attempt < Ec::SIGN_ATTEMPTS && !signedOk; ++attempt)
    {
        BigNum::Number nonce;

        if (!BigNum::RandomRange(nonce, context->order.modulus, nonceSource)) break;

        ProjectivePoint commitment;
        BigNum::Number x;
        BigNum::Number y;
        BigNum::Number r;

        ScalarMultiply(*context, commitment, generator, nonce);

        if (!ToAffine(*context, commitment, x, y)) continue;

        BigNum::Mod(r, x, context->order.modulus);

        if (BigNum::IsZero(r)) continue;

        BigNum::Number product;
        BigNum::Number sum;
        BigNum::Number nonceInverse;
        BigNum::Number s;

        BigNum::ModMultiply(context->order, product, r, secret);
        BigNum::ModAdd(context->order, sum, message, product);
        BigNum::ModInversePrime(context->order, nonceInverse, nonce);
        BigNum::ModMultiply(context->order, s, nonceInverse, sum);

        Crypto::SecureZero(&nonce, sizeof(nonce));
        Crypto::SecureZero(&nonceInverse, sizeof(nonceInverse));

        if (BigNum::IsZero(s)) continue;

        signedOk = EncodeSignature(*context, r, s, signature, signatureLength);
    }

    Crypto::SecureZero(&secret, sizeof(secret));
    Crypto::SecureZero(&nonceSource, sizeof(nonceSource));

    return signedOk;
}

bool Ec::EcdsaVerify(Ec::Curve curve, const Types::U8* point, Types::U32 pointLength, const Types::U8* digest,
                     Types::U32 digestLength, const Types::U8* signature, Types::U32 signatureLength)
{
    const WeierstrassCurve* context = PrepareCurve(curve);

    if (context == nullptr) return false;

    ProjectivePoint publicPoint;

    if (!DecodePoint(*context, point, pointLength, publicPoint)) return false;

    BigNum::Number r;
    BigNum::Number s;

    if (!DecodeSignature(*context, signature, signatureLength, r, s)) return false;
    if (BigNum::IsZero(r) || BigNum::Compare(r, context->order.modulus) >= 0) return false;
    if (BigNum::IsZero(s) || BigNum::Compare(s, context->order.modulus) >= 0) return false;

    BigNum::Number message;
    BigNum::Number inverse;
    BigNum::Number first;
    BigNum::Number second;

    DigestToScalar(*context, digest, digestLength, message);
    BigNum::ModInversePrime(context->order, inverse, s);
    BigNum::ModMultiply(context->order, first, message, inverse);
    BigNum::ModMultiply(context->order, second, r, inverse);

    ProjectivePoint generator;
    ProjectivePoint left;
    ProjectivePoint right;
    ProjectivePoint sum;

    GeneratorPoint(*context, generator);
    ScalarMultiply(*context, left, generator, first);
    ScalarMultiply(*context, right, publicPoint, second);
    PointAdd(*context, sum, left, right);

    BigNum::Number x;
    BigNum::Number y;
    BigNum::Number reduced;

    if (!ToAffine(*context, sum, x, y)) return false;

    BigNum::Mod(reduced, x, context->order.modulus);

    return BigNum::Compare(reduced, r) == 0;
}

bool Ec::Ecdh(Ec::Curve curve, const Types::U8* privateKey, const Types::U8* peerPoint, Types::U32 peerLength,
              Types::U8* sharedSecret)
{
    const WeierstrassCurve* context = PrepareCurve(curve);

    if (context == nullptr) return false;

    BigNum::Number scalar;
    ProjectivePoint peer;

    if (!LoadPrivate(*context, privateKey, context->fieldBytes, scalar)) return false;
    if (!DecodePoint(*context, peerPoint, peerLength, peer)) return false;

    ProjectivePoint product;
    BigNum::Number x;
    BigNum::Number y;

    ScalarMultiply(*context, product, peer, scalar);
    Crypto::SecureZero(&scalar, sizeof(scalar));

    if (!ToAffine(*context, product, x, y)) return false;

    BigNum::ToBytes(x, sharedSecret, context->fieldBytes);

    return true;
}

