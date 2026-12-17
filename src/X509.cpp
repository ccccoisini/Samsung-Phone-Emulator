#include "X509.hpp"

#include "Der.hpp"
#include "Ec.hpp"

#include <cstring>

static Types::U8 UnusedBits(Types::U8 value)
{
    if (value == 0) return 0;

    Types::U8 unused = 0;

    while ((value & (1u << unused)) == 0) ++unused;

    return unused;
}

static bool WriteSignatureAlgorithm(Der::Writer& writer, X509::SignerType type)
{
    Der::Begin(writer, Der::SEQUENCE);

    if (type == X509::SignerType::Rsa)
    {
        Der::Oid(writer, X509::OID_SHA256_WITH_RSA);
        Der::Null(writer);
    }
    else
    {
        Der::Oid(writer, X509::OID_ECDSA_WITH_SHA256);
    }

    return Der::End(writer);
}

static bool WriteExtensions(Der::Writer& writer, const X509::Fields& fields)
{
    if (fields.keyUsage == 0 && fields.attestationLength == 0) return true;

    Der::BeginContext(writer, 3);
    Der::Begin(writer, Der::SEQUENCE);

    if (fields.keyUsage != 0)
    {
        const Types::U8 bits[2] = { UnusedBits(fields.keyUsage), fields.keyUsage };
        Types::U8 encoded[4];
        Der::Writer inner;

        Der::Init(inner, encoded, sizeof(encoded));
        Der::Primitive(inner, Der::BIT_STRING, bits, sizeof(bits));

        if (!Der::Ok(inner)) return false;

        Der::Begin(writer, Der::SEQUENCE);
        Der::Oid(writer, X509::OID_KEY_USAGE);
        Der::Boolean(writer, true);
        Der::OctetString(writer, encoded, inner.length);
        Der::End(writer);
    }

    if (fields.attestationLength != 0)
    {
        Der::Begin(writer, Der::SEQUENCE);
        Der::Oid(writer, X509::OID_KEY_ATTESTATION);
        Der::OctetString(writer, fields.attestation, fields.attestationLength);
        Der::End(writer);
    }

    Der::End(writer);

    return Der::End(writer);
}

static bool BuildTbs(const X509::Fields& fields, X509::SignerType type, Types::U8* output, Types::U32 capacity, Types::U32& length)
{
    Der::Writer writer;

    Der::Init(writer, output, capacity);
    Der::Begin(writer, Der::SEQUENCE);
    Der::BeginContext(writer, 0);
    Der::Integer(writer, 2);
    Der::End(writer);
    Der::UnsignedInteger(writer, fields.serial, fields.serialLength);
    WriteSignatureAlgorithm(writer, type);
    Der::Raw(writer, fields.issuer, fields.issuerLength);
    Der::Begin(writer, Der::SEQUENCE);
    Der::Time(writer, fields.notBefore);
    Der::Time(writer, fields.notAfter);
    Der::End(writer);
    Der::Raw(writer, fields.subject, fields.subjectLength);
    Der::Raw(writer, fields.publicInfo, fields.publicInfoLength);

    if (!WriteExtensions(writer, fields)) return false;

    Der::End(writer);

    if (!Der::Ok(writer)) return false;

    length = writer.length;

    return true;
}

static bool SignTbs(const X509::Signer& signer, const Types::U8* tbs, Types::U32 tbsLength, Crypto::Drbg& drbg,
                    Types::U8* signature, Types::U32& signatureLength)
{
    Types::U8 digest[Crypto::SHA256_DIGEST_BYTES];

    signatureLength = 0;

    if (signer.type == X509::SignerType::None) return true;
    if (!Crypto::Hash(Crypto::Digest::Sha256, tbs, tbsLength, digest)) return false;

    if (signer.type == X509::SignerType::Ec)
    {
        return Ec::EcdsaSign(signer.ec.curve, signer.ec.privateKey, digest, sizeof(digest), drbg, signature, signatureLength);
    }

    if (!Rsa::SignPkcs1(signer.rsa, Crypto::Digest::Sha256, digest, sizeof(digest), signature)) return false;

    signatureLength = Rsa::ModulusBytes(signer.rsa.bits);

    return true;
}

bool X509::BuildName(const char* commonName, Types::U8* output, Types::U32 capacity, Types::U32& length)
{
    Der::Writer writer;

    Der::Init(writer, output, capacity);
    Der::Begin(writer, Der::SEQUENCE);
    Der::Begin(writer, Der::SET);
    Der::Begin(writer, Der::SEQUENCE);
    Der::Oid(writer, X509::OID_COMMON_NAME);
    Der::Utf8String(writer, commonName);
    Der::End(writer);
    Der::End(writer);
    Der::End(writer);

    if (!Der::Ok(writer)) return false;

    length = writer.length;

    return true;
}

bool X509::CertificateSubject(const Types::U8* certificate, Types::U32 length, const Types::U8*& subject, Types::U32& subjectLength)
{
    Der::Cursor outer;
    Der::Cursor body;
    Der::Cursor tbs;
    Der::Element element;

    Der::Open(outer, certificate, length);

    if (!Der::Next(outer, element) || !Der::IsUniversal(element, Der::SEQUENCE)) return false;
    if (!Der::Enter(element, body)) return false;
    if (!Der::Next(body, element) || !Der::IsUniversal(element, Der::SEQUENCE)) return false;
    if (!Der::Enter(element, tbs)) return false;
    if (!Der::Peek(tbs, element)) return false;
    if (Der::IsContext(element, 0) && !Der::Next(tbs, element)) return false;

    for (Types::U32 skipped = 0; skipped < 4; ++skipped)
    {
        if (!Der::Next(tbs, element)) return false;
    }

    if (!Der::Next(tbs, element) || !Der::IsUniversal(element, Der::SEQUENCE)) return false;

    subject = element.encoded;
    subjectLength = element.encodedLength;

    return true;
}

bool X509::Build(const X509::Fields& fields, const X509::Signer& signer, Crypto::Drbg& drbg, Types::U8* output,
                 Types::U32 capacity, Types::U32& length)
{
    static Types::U8 tbs[X509::MAX_CERTIFICATE_BYTES];
    Types::U32 tbsLength = 0;
    Types::U8 signature[Rsa::MAX_MODULUS_BYTES];
    Types::U32 signatureLength = 0;

    if (!BuildTbs(fields, signer.type, tbs, sizeof(tbs), tbsLength)) return false;
    if (!SignTbs(signer, tbs, tbsLength, drbg, signature, signatureLength)) return false;

    Der::Writer writer;

    Der::Init(writer, output, capacity);
    Der::Begin(writer, Der::SEQUENCE);
    Der::Raw(writer, tbs, tbsLength);
    WriteSignatureAlgorithm(writer, signer.type);
    Der::BitString(writer, signature, signatureLength);
    Der::End(writer);

    if (!Der::Ok(writer)) return false;

    length = writer.length;

    return true;
}
