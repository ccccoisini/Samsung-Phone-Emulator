#pragma once

#include "Types.hpp"

namespace SoftAttestation
{
    static constexpr Types::U32 CHAIN_LENGTH = 2;

    struct Blob
    {
        const Types::U8* data;
        Types::U32 length;
    };

    Blob EcPrivateKey();
    Blob EcCertificate(Types::U32 index);
    Blob RsaPrivateKey();
    Blob RsaCertificate(Types::U32 index);
}
