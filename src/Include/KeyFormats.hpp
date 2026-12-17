#pragma once

#include "Ec.hpp"
#include "Rsa.hpp"
#include "Types.hpp"

namespace KeyFormats
{
    static constexpr Types::U32 MAX_PRIVATE_DER_BYTES = 2560;
    static constexpr Types::U32 MAX_PUBLIC_INFO_BYTES = 640;
    static constexpr const char* OID_EC_PUBLIC_KEY = "1.2.840.10045.2.1";
    static constexpr const char* OID_RSA_ENCRYPTION = "1.2.840.113549.1.1.1";

    enum class KeyType : Types::U32
    {
        Ec = 0,
        Rsa = 1
    };

    struct EcKey
    {
        Ec::Curve curve;
        Types::U8 privateKey[Ec::MAX_FIELD_BYTES];
        Types::U8 publicPoint[Ec::MAX_POINT_BYTES];
    };

    bool EncodeEcPrivate(const EcKey& key, Types::U8* output, Types::U32 capacity, Types::U32& length);
    bool DecodeEcPrivate(const Types::U8* der, Types::U32 length, bool haveCurve, Ec::Curve curve, EcKey& key);

    bool EncodeRsaPrivate(const Rsa::PrivateKey& key, Types::U8* output, Types::U32 capacity, Types::U32& length);
    bool DecodeRsaPrivate(const Types::U8* der, Types::U32 length, Rsa::PrivateKey& key);

    bool DecodePkcs8(const Types::U8* der, Types::U32 length, KeyType& type, Ec::Curve& curve, const Types::U8*& inner,
                     Types::U32& innerLength);

    bool EncodeEcPublicInfo(Ec::Curve curve, const Types::U8* point, Types::U8* output, Types::U32 capacity, Types::U32& length);
    bool EncodeRsaPublicInfo(const Rsa::PublicKey& key, Types::U8* output, Types::U32 capacity, Types::U32& length);
    bool DecodeEcPublicInfo(const Types::U8* der, Types::U32 length, Ec::Curve& curve, const Types::U8*& point,
                            Types::U32& pointLength);
}
