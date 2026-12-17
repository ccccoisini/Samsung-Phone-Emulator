#pragma once

#include "Types.hpp"

namespace Attestation
{
    static constexpr Types::U32 MAX_DESCRIPTION_BYTES = 4096;
    static constexpr Types::U32 MAX_PARAMS = 64;
    static constexpr Types::U32 VERSION = 300;
    static constexpr Types::U32 KEYMASTER4_ATTESTATION_VERSION = 3;
    static constexpr Types::U32 KEYMASTER4_VERSION = 4;
    static constexpr Types::U32 SECURITY_LEVEL_SOFTWARE = 0;
    static constexpr Types::U32 SECURITY_LEVEL_TRUSTED_ENVIRONMENT = 1;
    static constexpr Types::U32 SECURITY_LEVEL_STRONGBOX = 2;
    static constexpr Types::U32 VERIFIED_BOOT_VERIFIED = 0;
    static constexpr Types::U32 TAG_NUMBER_MASK = 0x0FFFFFFF;
    static constexpr Types::U32 TAG_TYPE_MASK = 0xF0000000;
    static constexpr Types::U32 TAG_TYPE_ENUM_REP = 2u << 28;
    static constexpr Types::U32 TAG_TYPE_UINT_REP = 4u << 28;
    static constexpr Types::U32 TAG_TYPE_BOOL = 7u << 28;
    static constexpr Types::U32 TAG_TYPE_BYTES = 9u << 28;
    static constexpr Types::U32 TAG_TYPE_ULONG_REP = 10u << 28;
    static constexpr Types::U32 TAG_NUMBER_ROOT_OF_TRUST = 704;
    static constexpr Types::U32 TAG_NUMBER_CREATION_DATETIME = 701;
    static constexpr Types::U32 TAG_NUMBER_APPLICATION_ID = 709;

    struct Param
    {
        Types::U32 tag;
        Types::U64 integer;
        const Types::U8* bytes;
        Types::U32 length;
        bool hasBytes;
    };

    struct RootOfTrust
    {
        const Types::U8* bootKey;
        Types::U32 bootKeyLength;
        bool deviceLocked;
        Types::U32 bootState;
        const Types::U8* bootHash;
        Types::U32 bootHashLength;
    };

    struct Description
    {
        const Types::U8* challenge;
        Types::U32 challengeLength;
        const Types::U8* uniqueId;
        Types::U32 uniqueIdLength;
        const Param* params;
        Types::U32 count;
        Types::U32 securityLevel;
        Types::U32 attestationVersion;
        Types::U32 keymasterVersion;
        RootOfTrust rootOfTrust;
    };

    bool TagIsListed(Types::U32 tag);
    bool TagIsSoftwareEnforced(Types::U32 tag);
    bool BuildKeyDescription(const Description& description, Types::U8* output, Types::U32 capacity, Types::U32& length);
}
