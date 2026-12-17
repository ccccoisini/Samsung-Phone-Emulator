#pragma once

#include "Crypto.hpp"
#include "Types.hpp"

namespace Ec
{
    enum class Curve : Types::U32
    {
        P224 = 0,
        P256 = 1,
        P384 = 2,
        P521 = 3
    };

    static constexpr Types::U32 WEIERSTRASS_CURVE_COUNT = 4;
    static constexpr Types::U32 MAX_FIELD_BYTES = 66;
    static constexpr Types::U32 MAX_POINT_BYTES = 1 + MAX_FIELD_BYTES * 2;
    static constexpr Types::U32 MAX_SIGNATURE_BYTES = 144;
    static constexpr Types::U8 UNCOMPRESSED_POINT = 0x04;
    static constexpr Types::U32 SIGN_ATTEMPTS = 64;
    static constexpr Types::U32 HEDGE_ENTROPY_BYTES = 32;

    bool IsWeierstrass(Curve curve);
    Types::U32 FieldBytes(Curve curve);
    Types::U32 OrderBits(Curve curve);
    Types::U32 PointBytes(Curve curve);
    const char* CurveOid(Curve curve);
    bool CurveFromOid(const Types::U8* oid, Types::U32 length, Curve& curve);

    bool GenerateKey(Curve curve, Crypto::Drbg& drbg, Types::U8* privateKey, Types::U8* publicPoint);
    bool PublicFromPrivate(Curve curve, const Types::U8* privateKey, Types::U8* publicPoint);
    bool ValidatePrivate(Curve curve, const Types::U8* privateKey, Types::U32 length);
    bool ValidatePublic(Curve curve, const Types::U8* point, Types::U32 length);

    bool EcdsaSign(Curve curve, const Types::U8* privateKey, const Types::U8* digest, Types::U32 digestLength,
                   Crypto::Drbg& drbg, Types::U8* signature, Types::U32& signatureLength);
    bool EcdsaVerify(Curve curve, const Types::U8* point, Types::U32 pointLength, const Types::U8* digest, Types::U32 digestLength,
                     const Types::U8* signature, Types::U32 signatureLength);
    bool Ecdh(Curve curve, const Types::U8* privateKey, const Types::U8* peerPoint, Types::U32 peerLength,
              Types::U8* sharedSecret);
}
