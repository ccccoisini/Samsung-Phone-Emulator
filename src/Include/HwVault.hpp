#pragma once

#include "Types.hpp"

namespace HwVault
{
    static constexpr const char* APP_NAME = "hwvault";

    static constexpr Types::U32 HEADER_BYTES = 8;
    static constexpr Types::U32 MESSAGE_MAX_BYTES = 0x14000;
    static constexpr Types::U32 MAX_ITEMS = 16;

    static constexpr Types::U32 ITEM_INTEGER = 0x01000000;
    static constexpr Types::U32 ITEM_BYTES = 0x02000000;
    static constexpr Types::U32 ITEM_TYPE_MASK = 0xFF000000;

    static constexpr Types::U32 CMD_SIGN_REQUEST_FOR_SECNVM_GET = 10004;
    static constexpr Types::U32 CMD_VERIFY_RESPONSE_FOR_SECNVM_GET = 10005;
    static constexpr Types::U32 CMD_SIGN_REQUEST_FOR_SECNVM_PUT = 10006;
    static constexpr Types::U32 CMD_SIGN_REQUEST_FOR_SECNVM_DELETE = 10007;
    static constexpr Types::U32 CMD_GENERATE_HWVAULT_ROT = 10011;
    static constexpr Types::U32 CMD_SET_HWVAULT_ROT = 10012;
    static constexpr Types::U32 CMD_WEAVER_INIT = 10021;
    static constexpr Types::U32 CMD_WEAVER_GET_CONFIG = 10022;
    static constexpr Types::U32 CMD_WEAVER_UPDATE = 10025;
    static constexpr Types::U32 CMD_GET_THROTTLE_TIME = 10032;
    static constexpr Types::U32 CMD_WEAVER_SET_FEATURE = 10037;
    static constexpr Types::U32 CMD_KV1_GET_RANDOM = 10080;
    static constexpr Types::U32 CMD_KV1_PUT_CRED = 10081;
    static constexpr Types::U32 CMD_KV1_GET_CRED = 10082;
    static constexpr Types::U32 CMD_KV1_DEL_CRED = 10083;
    static constexpr Types::U32 CMD_KV1_FACTORY_RESET = 10084;
    static constexpr Types::U32 CMD_KV1_ENHANCED_WEAVER_READ = 10086;
    static constexpr Types::U32 CMD_KV1_ENHANCED_WEAVER_WRITE = 10087;
    static constexpr Types::U32 CMD_KV1_ENHANCED_WEAVER_MIGRATION = 10088;
    static constexpr Types::U32 CMD_KV1_SET_MIGRATION_DATA = 10089;
    static constexpr Types::U32 CMD_KV1_GET_MIGRATION_DATA = 10090;
    static constexpr Types::U32 CMD_KV2_GET_INFO = 10101;
    static constexpr Types::U32 CMD_KV2_GET_APP_INFO = 10104;
    static constexpr Types::U32 CMD_KV2_INIT = 10107;
    static constexpr Types::U32 CMD_KV2_DEINIT = 10108;
    static constexpr Types::U32 CMD_KV_FW_UPDATE_WITH_MANIFEST = 10113;
    static constexpr Types::U32 CMD_RESPONSE = 10120;

    static constexpr Types::U32 TAG_RET_VALUE = 0x01000001;
    static constexpr Types::U32 TAG_SECNVM_INDEX = 0x01000005;
    static constexpr Types::U32 TAG_SECNVM_CRED = 0x02010006;
    static constexpr Types::U32 TAG_SECNVM_HEADER = 0x02000007;
    static constexpr Types::U32 TAG_SECNVM_SSP_AUTH = 0x02000008;
    static constexpr Types::U32 TAG_SECNVM_SE_AUTH = 0x02000009;
    static constexpr Types::U32 TAG_SECNVM_RANDOM = 0x0200000A;
    static constexpr Types::U32 TAG_NONCE = 0x0200000B;
    static constexpr Types::U32 TAG_SECNVM_PERSISTENT = 0x0100000E;
    static constexpr Types::U32 TAG_HWVAULT_ROT = 0x0200000F;
    static constexpr Types::U32 TAG_WEAVER_KEY = 0x020000C8;
    static constexpr Types::U32 TAG_WEAVER_VALUE = 0x020000C9;
    static constexpr Types::U32 TAG_WEAVER_TIME_OUT = 0x010000CA;
    static constexpr Types::U32 TAG_WEAVER_FAILURE_COUNT = 0x010000CB;
    static constexpr Types::U32 TAG_WEAVER_SLOT_INDEX = 0x010000CC;
    static constexpr Types::U32 TAG_WEAVER_RESULT = 0x010000CD;
    static constexpr Types::U32 TAG_WEAVER_CONFIG = 0x020000CE;
    static constexpr Types::U32 TAG_WEAVER_MIGRATION_STATUS = 0x020000CF;
    static constexpr Types::U32 TAG_WEAVER_FEATURE_ID = 0x010000D0;
    static constexpr Types::U32 TAG_WEAVER_FEATURE_VALUE = 0x010000D1;
    static constexpr Types::U32 TAG_KV2_BL_VERSION = 0x02000190;
    static constexpr Types::U32 TAG_KV2_FW_VERSION = 0x02000191;
    static constexpr Types::U32 TAG_KV2_CRYPTO_VERSION = 0x02000192;
    static constexpr Types::U32 TAG_KV2_HW_VERSION = 0x02000193;
    static constexpr Types::U32 TAG_KV2_KEY_FLAG = 0x02000194;
    static constexpr Types::U32 TAG_KV2_CHANNEL = 0x01000195;
    static constexpr Types::U32 TAG_KV2_APP_INDEX = 0x01000196;
    static constexpr Types::U32 TAG_KV2_FIRMWARE = 0x02000197;
    static constexpr Types::U32 TAG_KV_FW_AUTHSECRET = 0x0201019A;
    static constexpr Types::U32 TAG_KV_FW_MANIFEST = 0x0200019C;

    static constexpr Types::U32 RESULT_OK = 0;
    static constexpr Types::U32 ERROR_INVALID_ARGUMENT = 2;
    static constexpr Types::U32 ERROR_ALLOCATION_FAILURE = 3;
    static constexpr Types::U32 ERROR_UNKNOWN = 1000;
    static constexpr Types::U32 GRDG_ERROR_BIAS = 10000;
    static constexpr Types::I32 SE_WRONG_PARAMETERS = -30;
    static constexpr Types::I32 SE_SECURITY_NOT_SATISFIED = -32;
    static constexpr Types::I32 SE_NOT_FOUND = -36;

    static constexpr Types::U32 MIGRATION_BYTES = 16;
    static constexpr Types::U32 VERSION_BYTES = 16;
    static constexpr Types::U32 APP_INFO_BYTES = 256;
    static constexpr Types::U8 KEY_FLAG_PROVISIONED = 2;

    static constexpr Types::U32 NONCE_BYTES = 32;
    static constexpr Types::U32 AUTH_BYTES = 32;
    static constexpr Types::U32 HEADER_SECNVM_BYTES = 77;
    static constexpr Types::U32 KEY_BYTES = 32;
    static constexpr Types::U32 ROT_BYTES = 32;
    static constexpr Types::U32 WRAPPED_ROT_BYTES = 16 + ROT_BYTES + AUTH_BYTES;
    static constexpr Types::U32 VOLATILE_SLOTS = 14;
    static constexpr Types::U32 PERSISTENT_SLOTS = 2;
    static constexpr Types::U32 VOLATILE_CREDENTIAL_BYTES = 2048;
    static constexpr Types::U32 PERSISTENT_CREDENTIAL_BYTES = 3072;
    static constexpr Types::U32 FIRMWARE_COMPONENTS = 3;

    struct Credential
    {
        Types::U32 length;
        Types::U8 data[PERSISTENT_CREDENTIAL_BYTES];
    };

    struct Store
    {
        Types::U8 deviceKey[KEY_BYTES];
        Types::U8 versions[FIRMWARE_COMPONENTS][VERSION_BYTES];
        Credential persistent[PERSISTENT_SLOTS];
        Credential volatileSlots[VOLATILE_SLOTS];
    };

    struct State
    {
        Types::U32 initialized;
        Types::U32 sequence;
        Types::U32 weaverActive;
        Types::U32 weaverCache;
        Types::U32 migrationSet;
        Types::U32 nonceValid;
        Types::U32 rotSet;
        Types::U8 migration[MIGRATION_BYTES];
        Types::U8 nonce[NONCE_BYTES];
        Types::U8 rot[ROT_BYTES];
    };

    bool Attach(const char* diskPath, bool readOnly);
    void Reset();
    bool Serve(const Types::U8* request, Types::U32 requestBytes, Types::U8* response, Types::U32 responseCapacity,
               Types::U32& responseBytes);
    void SaveState(State& state);
    bool RestoreState(const State& state);
}
