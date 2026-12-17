#pragma once

#include "Types.hpp"

namespace SpKeymaster
{
    static constexpr Types::U32 CMD_GENERATE_KEY = 0x508u;
    static constexpr Types::U32 CMD_GET_KEY_CHARACTERISTICS = 0x509u;
    static constexpr Types::U32 CMD_IMPORT_KEY = 0x50Bu;
    static constexpr Types::U32 CMD_EXPORT_KEY = 0x50Cu;
    static constexpr Types::U32 CMD_DELETE_KEY = 0x50Du;
    static constexpr Types::U32 CMD_BEGIN = 0x50Fu;
    static constexpr Types::U32 CMD_UPDATE = 0x511u;
    static constexpr Types::U32 CMD_FINISH = 0x512u;
    static constexpr Types::U32 CMD_ABORT = 0x513u;
    static constexpr Types::U32 CMD_UPGRADE_KEY = 0x514u;
    static constexpr Types::U32 CMD_ATTEST_KEY = 0x515u;
    static constexpr Types::U32 CMD_IMPORT_WRAPPED_KEY = 0x517u;
    static constexpr Types::U32 CMD_CONFIGURE = 0x2116u;
    static constexpr Types::U32 CMD_DESTROY_ATTESTATION_IDS = 0x2704u;
    static constexpr Types::U32 CMD_GET_HMAC_SHARING_PARAMETERS = 0x2706u;
    static constexpr Types::U32 CMD_COMPUTE_SHARED_HMAC = 0x2707u;

    static constexpr Types::U32 TAG_USER_SECURE_ID = 0xA00001F6u;
    static constexpr Types::U32 TAG_INCLUDE_UNIQUE_ID = 0x700000CAu;
    static constexpr Types::U32 TAG_MIN_SECONDS_BETWEEN_OPS = 0x30000193u;
    static constexpr Types::U32 TAG_MAX_USES_PER_BOOT = 0x30000194u;
    static constexpr Types::U32 TAG_USER_AUTH_TYPE = 0x100001F8u;
    static constexpr Types::U32 TAG_AUTH_TIMEOUT = 0x300001F9u;
    static constexpr Types::U32 TAG_ROLLBACK_RESISTANCE = 0x7000012Fu;
    static constexpr Types::U32 TAG_TRUSTED_USER_PRESENCE_REQUIRED = 0x700001FBu;
    static constexpr Types::U32 TAG_TRUSTED_CONFIRMATION_REQUIRED = 0x700001FCu;
    static constexpr Types::U32 TAG_ACTIVE_DATETIME = 0x60000190u;
    static constexpr Types::U32 TAG_ORIGINATION_EXPIRE_DATETIME = 0x60000191u;
    static constexpr Types::U32 TAG_USAGE_EXPIRE_DATETIME = 0x60000192u;
    static constexpr Types::U32 TAG_USER_ID = 0x300001F5u;
    static constexpr Types::U32 TAG_ALLOW_WHILE_ON_BODY = 0x700001FAu;
    static constexpr Types::U32 TAG_UNLOCKED_DEVICE_REQUIRED = 0x700001FDu;

    static constexpr Types::U32 PARAM_ENTRY_BYTES = 12u;
    static constexpr Types::U32 MAX_PARAMS = 64u;
    static constexpr Types::U32 TAG_AUTH_TOKEN = 0x900003EAu;
    static constexpr Types::U32 TZTM_BYTES = 36u;
    static constexpr Types::U32 MAX_INPUT_BYTES = 0x2000u;

    static constexpr Types::U64 BLOB_MAGIC = 0x4B4D4B44ull;
    static constexpr Types::U64 BLOB_VERSION = 0x0000000400000001ull;
    static constexpr Types::U32 BLOB_MIN_BYTES = 0x18Bu;
    static constexpr Types::U32 BLOB_TEE_COUNT = 0x18u;
    static constexpr Types::U32 BLOB_PURPOSES = 0x1Cu;
    static constexpr Types::U32 BLOB_PURPOSE_COUNT = 0x30u;
    static constexpr Types::U32 BLOB_ALGORITHM = 0x34u;
    static constexpr Types::U32 BLOB_KEY_SIZE = 0x39u;
    static constexpr Types::U32 BLOB_BLOCK_MODES = 0x3Eu;
    static constexpr Types::U32 BLOB_BLOCK_MODE_COUNT = 0x52u;
    static constexpr Types::U32 BLOB_DIGESTS = 0x56u;
    static constexpr Types::U32 BLOB_DIGEST_COUNT = 0x76u;
    static constexpr Types::U32 BLOB_PADDINGS = 0x7Au;
    static constexpr Types::U32 BLOB_PADDING_COUNT = 0x9Au;
    static constexpr Types::U32 BLOB_CALLER_NONCE = 0x9Eu;
    static constexpr Types::U32 BLOB_MIN_MAC_LENGTH = 0x9Fu;
    static constexpr Types::U32 BLOB_EC_CURVE = 0xA4u;
    static constexpr Types::U32 BLOB_RSA_EXPONENT = 0xA9u;
    static constexpr Types::U32 BLOB_INCLUDE_UNIQUE_ID = 0xB2u;
    static constexpr Types::U32 BLOB_USAGE_REQUIREMENTS = 0xB3u;
    static constexpr Types::U32 BLOB_MIN_SECONDS_BETWEEN_OPS = 0xB8u;
    static constexpr Types::U32 BLOB_MAX_USES_PER_BOOT = 0xBDu;
    static constexpr Types::U32 BLOB_ALL_USERS = 0xC2u;
    static constexpr Types::U32 BLOB_SECURE_IDS = 0xC3u;
    static constexpr Types::U32 BLOB_SECURE_ID_COUNT = 0xEBu;
    static constexpr Types::U32 BLOB_NO_AUTH_REQUIRED = 0xEFu;
    static constexpr Types::U32 BLOB_USER_AUTH_TYPE = 0xF0u;
    static constexpr Types::U32 BLOB_AUTH_TIMEOUT = 0xF5u;
    static constexpr Types::U32 BLOB_ALL_APPLICATIONS = 0xFAu;
    static constexpr Types::U32 BLOB_EXPORTABLE = 0xFBu;
    static constexpr Types::U32 BLOB_ORIGIN = 0xFCu;
    static constexpr Types::U32 BLOB_ROLLBACK_RESISTANCE = 0x101u;
    static constexpr Types::U32 BLOB_OS_VERSION = 0x102u;
    static constexpr Types::U32 BLOB_OS_PATCHLEVEL = 0x107u;
    static constexpr Types::U32 BLOB_SW_COUNT = 0x111u;
    static constexpr Types::U32 BLOB_ACTIVE_DATETIME = 0x115u;
    static constexpr Types::U32 BLOB_ORIGINATION_EXPIRE = 0x11Eu;
    static constexpr Types::U32 BLOB_USAGE_EXPIRE = 0x127u;
    static constexpr Types::U32 BLOB_USER_ID = 0x130u;
    static constexpr Types::U32 BLOB_ALLOW_WHILE_ON_BODY = 0x135u;
    static constexpr Types::U32 BLOB_CREATION_DATETIME = 0x136u;
    static constexpr Types::U32 BLOB_HARDWARE_TYPE = 0x13Fu;
    static constexpr Types::U32 BLOB_TRUSTED_USER_PRESENCE = 0x143u;
    static constexpr Types::U32 BLOB_TRUSTED_CONFIRMATION = 0x144u;
    static constexpr Types::U32 BLOB_VENDOR_PATCHLEVEL = 0x145u;
    static constexpr Types::U32 BLOB_VENDOR_PATCHLEVEL_FLAG = 0x149u;
    static constexpr Types::U32 BLOB_BOOT_PATCHLEVEL = 0x14Au;
    static constexpr Types::U32 BLOB_BOOT_PATCHLEVEL_FLAG = 0x14Eu;
    static constexpr Types::U32 BLOB_UNLOCKED_DEVICE_REQUIRED = 0x158u;
    static constexpr Types::U32 BLOB_INNER_LENGTH = 0x190u;
    static constexpr Types::U32 BLOB_INNER = 0x194u;
    static constexpr Types::U32 BLOB_MAC_BYTES = 32u;
    static constexpr Types::U32 MAX_PURPOSES = 5u;
    static constexpr Types::U32 MAX_BLOCK_MODES = 5u;
    static constexpr Types::U32 MAX_DIGESTS = 8u;
    static constexpr Types::U32 MAX_PADDINGS = 8u;
    static constexpr Types::U32 MAX_SECURE_IDS = 5u;
    static constexpr Types::U32 HARDWARE_TYPE_STRONGBOX = 2u;

    static constexpr Types::U32 MAX_INNER_BLOB_BYTES = 4096u;
    static constexpr Types::U32 MAX_BLOB_BYTES = BLOB_INNER + MAX_INNER_BLOB_BYTES + BLOB_MAC_BYTES;
    static constexpr Types::U32 MAX_OPERATIONS = 16u;
    static constexpr Types::U32 SECRET_BYTES = 32u;
    static constexpr Types::U32 SHARING_RECORD_BYTES = 64u;
    static constexpr Types::U32 MAX_SHARING_PARTICIPANTS = 8u;
    static constexpr Types::U32 CBOR_LABEL_SEED = 41u;
    static constexpr Types::U32 CBOR_LABEL_NONCE = 42u;
    static constexpr Types::U32 CBOR_LABEL_PARAMETERS = 43u;
    static constexpr Types::U32 CBOR_LABEL_SHARING_CHECK = 44u;
    static constexpr Types::U32 CBOR_LABEL_PARAM_COUNT = 22u;

    static constexpr Types::I32 ERROR_OK = 0;
    static constexpr Types::I32 ERROR_INVALID_INPUT_LENGTH = -21;
    static constexpr Types::I32 ERROR_INVALID_OPERATION_HANDLE = -28;
    static constexpr Types::I32 ERROR_VERIFICATION_FAILED = -30;
    static constexpr Types::I32 ERROR_INVALID_KEY_BLOB = -33;
    static constexpr Types::I32 ERROR_INVALID_ARGUMENT = -38;
    static constexpr Types::I32 ERROR_HARDWARE_TYPE_UNAVAILABLE = -68;
    static constexpr Types::I32 ERROR_UNIMPLEMENTED = -100;
    static constexpr Types::I32 ERROR_UNKNOWN = -1000;

    static constexpr const char* DEVICE_KEY_LABEL = "SPSS sp_keymaster key blob encryption key";
    static constexpr const char* SHARING_NONCE_LABEL = "SPSS sp_keymaster hmac sharing nonce";
    static constexpr const char* SHARED_MAC_LABEL = "KeymasterSharedMac";
    static constexpr const char* SHARING_CHECK_LABEL = "Keymaster HMAC Verification";

    void Reset();
    void SetPresharedSecret(const Types::U8* secret);
    bool HasPresharedSecret();

    bool Serve(const Types::U8* request, Types::U32 requestLength, Types::U8* response, Types::U32 capacity, Types::U32& used);

    Types::U32 LiveOperations();
    Types::U32 RequestCount();
    Types::I32 LastError();
}
