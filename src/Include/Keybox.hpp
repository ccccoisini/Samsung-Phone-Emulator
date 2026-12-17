#pragma once

#include "Types.hpp"

namespace Keybox
{
    static constexpr Types::U32 MAX_FILE_BYTES = 256 * 1024;
    static constexpr Types::U32 MAX_KEY_BYTES = 4096;
    static constexpr Types::U32 MAX_CERTIFICATE_BYTES = 4096;
    static constexpr Types::U32 MAX_CERTIFICATES = 8;
    static constexpr Types::U32 DEVICE_ID_BYTES = 64;
    static constexpr Types::U32 DIGEST_BYTES = 32;

    static constexpr const char* KEY_TAG = "<Key";
    static constexpr const char* KEY_END_TAG = "</Key>";
    static constexpr const char* ALGORITHM_ATTRIBUTE = "algorithm=\"";
    static constexpr const char* DEVICE_ID_ATTRIBUTE = "DeviceID=\"";
    static constexpr const char* PRIVATE_KEY_TAG = "<PrivateKey";
    static constexpr const char* PRIVATE_KEY_END_TAG = "</PrivateKey>";
    static constexpr const char* CERTIFICATE_TAG = "<Certificate";
    static constexpr const char* CERTIFICATE_END_TAG = "</Certificate>";
    static constexpr const char* PEM_BEGIN = "-----BEGIN ";
    static constexpr const char* PEM_END = "-----END ";
    static constexpr const char* PEM_DASHES = "-----";
    static constexpr const char* PEM_EC_PRIVATE_KEY = "EC PRIVATE KEY";
    static constexpr const char* PEM_RSA_PRIVATE_KEY = "RSA PRIVATE KEY";
    static constexpr const char* PEM_PRIVATE_KEY = "PRIVATE KEY";
    static constexpr const char* PEM_CERTIFICATE = "CERTIFICATE";
    static constexpr const char* ALGORITHM_EC = "ecdsa";
    static constexpr const char* ALGORITHM_RSA = "rsa";

    struct Key
    {
        bool present;
        Types::U8 privateKey[MAX_KEY_BYTES];
        Types::U32 privateKeyLength;
        Types::U8 certificates[MAX_CERTIFICATES][MAX_CERTIFICATE_BYTES];
        Types::U32 certificateLengths[MAX_CERTIFICATES];
        Types::U32 certificateCount;
    };

    struct Data
    {
        char deviceId[DEVICE_ID_BYTES];
        Key ec;
        Key rsa;
        Types::U8 digest[DIGEST_BYTES];
        bool builtIn;
    };

    bool Base64Decode(const char* text, Types::U64 length, Types::U8* output, Types::U32 capacity, Types::U32& written);
    bool DecodePem(const char* text, Types::U64 length, const char* label, Types::U8* output, Types::U32 capacity,
                   Types::U32& written);
    bool Parse(const char* text, Types::U64 length, Data& data);
    bool Load(const char* path, Data& data);
    void BuiltIn(Data& data);
}
