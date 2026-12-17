#include "Attestation.hpp"

#include "Der.hpp"

static constexpr Types::U32 LISTED_TAG_NUMBERS[] = { 1,   2,   3,   5,   6,   10,  200, 203, 303, 305, 400, 401, 402,
                                                     405, 503, 504, 505, 506, 507, 508, 509, 701, 702, 705, 706, 709,
                                                     710, 711, 712, 713, 714, 715, 716, 717, 718, 719, 720, 723 };
static constexpr Types::U32 TAG_NUMBER_ORIGIN = 702;

static Types::U32 TagNumber(Types::U32 tag)
{
    return tag & Attestation::TAG_NUMBER_MASK;
}

static bool TagIsRepeated(Types::U32 tag)
{
    const Types::U32 type = tag & Attestation::TAG_TYPE_MASK;

    return type == Attestation::TAG_TYPE_ENUM_REP || type == Attestation::TAG_TYPE_UINT_REP || type == Attestation::TAG_TYPE_ULONG_REP;
}

static bool WriteRootOfTrust(Der::Writer& writer, const Attestation::RootOfTrust& rootOfTrust)
{
    Der::BeginContext(writer, Attestation::TAG_NUMBER_ROOT_OF_TRUST);
    Der::Begin(writer, Der::SEQUENCE);
    Der::OctetString(writer, rootOfTrust.bootKey, rootOfTrust.bootKeyLength);
    Der::Boolean(writer, rootOfTrust.deviceLocked);
    Der::Enumerated(writer, rootOfTrust.bootState);
    Der::OctetString(writer, rootOfTrust.bootHash, rootOfTrust.bootHashLength);
    Der::End(writer);

    return Der::End(writer);
}

static bool WriteValue(Der::Writer& writer, const Attestation::Param& param)
{
    const Types::U32 type = param.tag & Attestation::TAG_TYPE_MASK;

    if (type == Attestation::TAG_TYPE_BOOL) return Der::Null(writer);
    if (type == Attestation::TAG_TYPE_BYTES) return Der::OctetString(writer, param.bytes, param.length);

    return Der::Integer(writer, static_cast<Types::I64>(param.integer));
}

static bool WriteEntry(Der::Writer& writer, const Attestation::Description& description, Types::U32 number, bool software)
{
    bool opened = false;
    bool repeated = false;

    for (Types::U32 index = 0; index < description.count; ++index)
    {
        const Attestation::Param& param = description.params[index];

        if (TagNumber(param.tag) != number) continue;
        if (Attestation::TagIsSoftwareEnforced(param.tag) != software) continue;

        if (!opened)
        {
            repeated = TagIsRepeated(param.tag);
            opened = true;
            Der::BeginContext(writer, number);

            if (repeated) Der::BeginSetOf(writer);
        }

        if (!WriteValue(writer, param)) return false;
        if (!repeated) break;
    }

    if (!opened) return true;
    if (repeated) Der::End(writer);

    return Der::End(writer);
}

static bool WriteAuthorizationList(Der::Writer& writer, const Attestation::Description& description, bool software)
{
    Der::Begin(writer, Der::SEQUENCE);

    for (const Types::U32 number : LISTED_TAG_NUMBERS)
    {
        if (!WriteEntry(writer, description, number, software)) return false;
        if (software || number != TAG_NUMBER_ORIGIN) continue;
        if (!WriteRootOfTrust(writer, description.rootOfTrust)) return false;
    }

    return Der::End(writer);
}

bool Attestation::TagIsListed(Types::U32 tag)
{
    const Types::U32 number = TagNumber(tag);

    for (const Types::U32 listed : LISTED_TAG_NUMBERS)
    {
        if (listed == number) return true;
    }

    return false;
}

bool Attestation::TagIsSoftwareEnforced(Types::U32 tag)
{
    const Types::U32 number = TagNumber(tag);

    return number == Attestation::TAG_NUMBER_CREATION_DATETIME || number == Attestation::TAG_NUMBER_APPLICATION_ID;
}

bool Attestation::BuildKeyDescription(const Attestation::Description& description, Types::U8* output, Types::U32 capacity,
                                      Types::U32& length)
{
    Der::Writer writer;

    Der::Init(writer, output, capacity);
    Der::Begin(writer, Der::SEQUENCE);
    const Types::U32 attestationVersion = description.attestationVersion != 0 ? description.attestationVersion : Attestation::VERSION;
    const Types::U32 keymasterVersion = description.keymasterVersion != 0 ? description.keymasterVersion : Attestation::VERSION;

    Der::Integer(writer, attestationVersion);
    Der::Enumerated(writer, description.securityLevel);
    Der::Integer(writer, keymasterVersion);
    Der::Enumerated(writer, description.securityLevel);
    Der::OctetString(writer, description.challenge, description.challengeLength);
    Der::OctetString(writer, description.uniqueId, description.uniqueIdLength);

    if (!WriteAuthorizationList(writer, description, true)) return false;
    if (!WriteAuthorizationList(writer, description, false)) return false;

    Der::End(writer);

    if (!Der::Ok(writer)) return false;

    length = writer.length;

    return true;
}
