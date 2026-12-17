#include "FactoryKeys.hpp"

#include "Log.hpp"
#include "Scm.hpp"
#include "SoftAttestation.hpp"

#include <cstdio>

static bool WriteFile(const char* directory, const char* name, const Types::U8* data, Types::U32 length)
{
    char path[FactoryKeys::MAX_PATH_BYTES];

    if (std::snprintf(path, sizeof(path), "%s/%s", directory, name) >= static_cast<int>(sizeof(path))) return false;

    FILE* file = std::fopen(path, "wb");

    if (file == nullptr)
    {
        LOG_ERROR(Log::Category::General, "factory: cannot create %s", path);
        return false;
    }

    const bool written = std::fwrite(data, 1, length, file) == length;

    std::fclose(file);

    return written;
}

static bool WriteKey(const char* directory, Types::U32 algorithm, const SoftAttestation::Blob& key, const char* keyName,
                     const char* certificatePrefix)
{
    static Types::U8 wrapped[Scm::KEYMINT_MAX_BLOB_BYTES];
    Types::U32 wrappedLength = 0;

    if (!Scm::WrapAttestationKey(algorithm, key.data, key.length, wrapped, sizeof(wrapped), wrappedLength)) return false;
    if (!WriteFile(directory, keyName, wrapped, wrappedLength)) return false;

    for (Types::U32 index = 0; index < SoftAttestation::CHAIN_LENGTH; ++index)
    {
        const SoftAttestation::Blob certificate = algorithm == Scm::KM_ALGORITHM_EC ? SoftAttestation::EcCertificate(index)
                                                                                    : SoftAttestation::RsaCertificate(index);
        char name[64];

        std::snprintf(name, sizeof(name), "%s%u.der", certificatePrefix, index);

        if (!WriteFile(directory, name, certificate.data, certificate.length)) return false;
    }

    return true;
}

bool FactoryKeys::WriteAttestationFiles(const char* directory)
{
    if (!WriteKey(directory, Scm::KM_ALGORITHM_EC, SoftAttestation::EcPrivateKey(), "GAK_EC.private", "gakeccert")) return false;

    return WriteKey(directory, Scm::KM_ALGORITHM_RSA, SoftAttestation::RsaPrivateKey(), "GAK_RSA.private", "gakrsacert");
}
