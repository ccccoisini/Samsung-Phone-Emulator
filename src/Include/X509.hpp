#pragma once

#include "Crypto.hpp"
#include "KeyFormats.hpp"
#include "Rsa.hpp"
#include "Types.hpp"

namespace X509
{
    static constexpr Types::U32 MAX_CERTIFICATE_BYTES = 8192;
    static constexpr Types::U32 MAX_NAME_BYTES = 512;
    static constexpr Types::U32 MAX_SERIAL_BYTES = 20;
    static constexpr const char* OID_COMMON_NAME = "2.5.4.3";
    static constexpr const char* OID_ECDSA_WITH_SHA256 = "1.2.840.10045.4.3.2";
    static constexpr const char* OID_SHA256_WITH_RSA = "1.2.840.113549.1.1.11";
    static constexpr const char* OID_KEY_USAGE = "2.5.29.15";
    static constexpr const char* OID_KEY_ATTESTATION = "1.3.6.1.4.1.11129.2.1.17";

    static constexpr Types::U8 KEY_USAGE_DIGITAL_SIGNATURE = 0x80;
    static constexpr Types::U8 KEY_USAGE_KEY_ENCIPHERMENT = 0x20;
    static constexpr Types::U8 KEY_USAGE_DATA_ENCIPHERMENT = 0x10;
    static constexpr Types::U8 KEY_USAGE_KEY_AGREEMENT = 0x08;
    static constexpr Types::U8 KEY_USAGE_KEY_CERT_SIGN = 0x04;

    enum class SignerType : Types::U32
    {
        None = 0,
        Ec = 1,
        Rsa = 2
    };

    struct Signer
    {
        SignerType type;
        KeyFormats::EcKey ec;
        Rsa::PrivateKey rsa;
    };

    struct Fields
    {
        const Types::U8* serial;
        Types::U32 serialLength;
        const Types::U8* issuer;
        Types::U32 issuerLength;
        const Types::U8* subject;
        Types::U32 subjectLength;
        Types::I64 notBefore;
        Types::I64 notAfter;
        const Types::U8* publicInfo;
        Types::U32 publicInfoLength;
        Types::U8 keyUsage;
        const Types::U8* attestation;
        Types::U32 attestationLength;
    };

    bool BuildName(const char* commonName, Types::U8* output, Types::U32 capacity, Types::U32& length);
    bool CertificateSubject(const Types::U8* certificate, Types::U32 length, const Types::U8*& subject, Types::U32& subjectLength);
    bool Build(const Fields& fields, const Signer& signer, Crypto::Drbg& drbg, Types::U8* output, Types::U32 capacity,
               Types::U32& length);
}
