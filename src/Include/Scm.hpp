#pragma once

#include "Types.hpp"
#include "CpuState.hpp"
#include "DeviceIds.hpp"
#include "HwVault.hpp"

namespace Scm
{
    static constexpr Types::U32 ICE_KEY_BYTES = 64;
    static constexpr Types::U32 ICE_NUM_KEYSLOTS = 32;
    static constexpr Types::U32 ICE_MAX_SLOTS = ICE_NUM_KEYSLOTS * 2;

    static constexpr Types::U32 WRAPPED_KEY_BYTES = 100;
    static constexpr Types::U32 WRAPPED_NONCE_BYTES = 12;
    static constexpr Types::U32 WRAPPED_TAG_BYTES = 16;
    static constexpr Types::U32 KEYMINT_MAGIC = 0x51494345;
    static constexpr Types::U32 KEYMINT_VERSION = 1;
    static constexpr Types::U32 KEYMINT_MASTER_KEY_BYTES = 32;
    static constexpr Types::U8 KEYMINT_MASTER_KEY_FILL = 0x42;

    static constexpr Types::U32 SHA256_DIGEST_BYTES = 32;

    enum class ObjectType : Types::U8
    {
        None = 0,
        Root,
        ClientEnv,
        AppController,
        KeyMintTa,
        ListenerRegistrar,
        Generic,
        HwVaultTa,
        QtiKeymasterTa
    };

    struct IceKeySlot
    {
        bool active;
        Types::U32 keySize;
        Types::U32 cipher;
        Types::U32 dataUnitSize;
        Types::U8 key[ICE_KEY_BYTES];
    };

    static constexpr Types::U64 FUNCTION_ID_MASK = 0xFFFFFFFFULL;
    static constexpr Types::U32 OWNER_SHIFT = 24;
    static constexpr Types::U32 OWNER_MASK = 0x3F;
    static constexpr Types::U32 SERVICE_SHIFT = 8;
    static constexpr Types::U32 SERVICE_MASK = 0xFF;
    static constexpr Types::U32 COMMAND_MASK = 0xFF;
    static constexpr Types::U32 ARGUMENT_COUNT_MASK = 0xF;
    static constexpr Types::U32 ARGUMENTS_IN_REGISTERS = 4;

    static constexpr Types::U32 OWNER_ARCHITECTURE = 0x00;
    static constexpr Types::U32 OWNER_SIP = 0x02;
    static constexpr Types::U32 OWNER_OEM = 0x03;
    static constexpr Types::U32 OWNER_STANDARD_SECURE = 0x04;
    static constexpr Types::U32 OWNER_TRUSTED_APP = 48;
    static constexpr Types::U32 OWNER_TRUSTED_APP_RESERVED = 49;
    static constexpr Types::U32 OWNER_TRUSTED_OS = 50;
    static constexpr Types::U32 OWNER_MAX = 63;

    static constexpr Types::U32 SVC_BOOT = 0x01;
    static constexpr Types::U32 SVC_PIL = 0x02;
    static constexpr Types::U32 SVC_UTIL = 0x03;
    static constexpr Types::U32 SVC_TZ = 0x04;
    static constexpr Types::U32 SVC_IO = 0x05;
    static constexpr Types::U32 SVC_INFO = 0x06;
    static constexpr Types::U32 SVC_PWR = 0x09;
    static constexpr Types::U32 SVC_MP = 0x0C;
    static constexpr Types::U32 SVC_DCVS = 0x0D;
    static constexpr Types::U32 SVC_OCMEM = 0x0F;
    static constexpr Types::U32 SVC_ES = 0x10;
    static constexpr Types::U32 SVC_HDCP = 0x11;
    static constexpr Types::U32 SVC_LMH = 0x13;
    static constexpr Types::U32 SVC_SMMU_PROGRAM = 0x15;
    static constexpr Types::U32 SVC_QDSS = 0x16;
    static constexpr Types::U32 SVC_CAMERA = 0x18;
    static constexpr Types::U32 SVC_RTIC = 0x19;
    static constexpr Types::U32 SVC_TSENS = 0x1E;
    static constexpr Types::U32 SVC_WAITQ = 0x24;

    static constexpr Types::U32 INFO_IS_CALL_AVAIL = 0x01;
    static constexpr Types::U32 INFO_GET_FEAT_VERSION = 0x03;

    static constexpr Types::U32 FEAT_DIAG_ID = 0x06;
    static constexpr Types::U32 FEAT_TZ_DBG_ETM_ID = 0x08;
    static constexpr Types::U32 FEAT_LOG_ID = 0x0A;
    static constexpr Types::U32 FEAT_MP_CP_ID = 0x0C;
    static constexpr Types::U64 FEAT_LOG_VERSION = 1;
    static constexpr Types::U64 FEAT_ABSENT_VERSION = 0;

    static constexpr Types::U32 PIL_PAS_INIT_IMAGE = 0x01;
    static constexpr Types::U32 PIL_PAS_MEM_SETUP = 0x02;
    static constexpr Types::U32 PIL_PAS_AUTH_AND_RESET = 0x05;
    static constexpr Types::U32 PIL_PAS_SHUTDOWN = 0x06;
    static constexpr Types::U32 PIL_PAS_IS_SUPPORTED = 0x07;
    static constexpr Types::U32 PIL_PAS_MSS_RESET = 0x0A;

    static constexpr Types::U32 MP_RESTORE_SEC_CFG = 0x02;
    static constexpr Types::U32 MP_IOMMU_SECURE_PTBL_SIZE = 0x03;
    static constexpr Types::U32 MP_IOMMU_SECURE_PTBL_INIT = 0x04;
    static constexpr Types::U32 MP_VIDEO_VAR = 0x08;
    static constexpr Types::U32 MP_MEM_PROTECT_REGION_ID = 0x10;
    static constexpr Types::U32 MP_MEM_PROTECT_LOCK_ID2_FLAT = 0x11;
    static constexpr Types::U32 MP_IOMMU_SECURE_MAP2_FLAT = 0x12;
    static constexpr Types::U32 MP_IOMMU_SECURE_UNMAP2_FLAT = 0x13;
    static constexpr Types::U32 MP_ASSIGN = 0x16;
    static constexpr Types::U32 MP_CMD_SD_CTRL = 0x18;
    static constexpr Types::U32 MP_CP_SMMU_APERTURE_ID = 0x1B;
    static constexpr Types::U32 MP_SHM_BRIDGE_ENABLE = 0x1C;
    static constexpr Types::U32 MP_SHM_BRIDGE_DELETE = 0x1D;
    static constexpr Types::U32 MP_SHM_BRIDGE_CREATE = 0x1E;
    static constexpr Types::U32 MP_SMMU_PREPARE_ATOS_ID = 0x21;
    static constexpr Types::U32 MP_MPU_LOCK_NS_REGION = 0x25;
    static constexpr Types::U64 MP_IOMMU_SECURE_PTBL_SIZE_BYTES = 0x20000;
    static constexpr Types::U64 MP_FIRST_SHM_BRIDGE_HANDLE = 1;

    static constexpr Types::U32 DCVS_RESET = 0x07;
    static constexpr Types::U32 DCVS_UPDATE = 0x08;
    static constexpr Types::U32 DCVS_INIT = 0x09;
    static constexpr Types::U32 DCVS_UPDATE_V2 = 0x0A;
    static constexpr Types::U32 DCVS_INIT_V2 = 0x0B;
    static constexpr Types::U32 DCVS_INIT_CA_V2 = 0x0C;
    static constexpr Types::U32 DCVS_UPDATE_CA_V2 = 0x0D;

    static constexpr Types::U32 ES_INVALIDATE_ICE_KEY = 0x03;
    static constexpr Types::U32 ES_SET_ICE_KEY = 0x04;
    static constexpr Types::U32 ES_CONFIG_SET_ICE_KEY_V2 = 0x05;
    static constexpr Types::U32 ES_CLEAR_ICE_KEY = 0x06;
    static constexpr Types::U32 ES_DERIVE_RAW_SECRET = 0x07;

    static constexpr Types::U32 TSENS_INIT_ID = 0x05;
    static constexpr Types::U32 RTIC_NOTIFY_KERNEL_BOOTUP = 0x07;

    static constexpr Types::U32 OEM_SVC_POWER = 0x09;
    static constexpr Types::U32 OEM_POWER_REBOOT = 0x22;
    static constexpr Types::U32 OEM_POWER_CUSTOM_REBOOT = 0x23;

    static constexpr Types::U32 TOS_SVC_APP_MGR = 0x01;
    static constexpr Types::U32 TOS_SVC_SMCINVOKE = 0x06;

    static constexpr Types::U32 TOS_APP_START = 0x01;
    static constexpr Types::U32 TOS_APP_SHUTDOWN = 0x02;
    static constexpr Types::U32 TOS_APP_LOOKUP = 0x03;
    static constexpr Types::U32 TOS_APP_GET_STATE = 0x04;
    static constexpr Types::U32 TOS_APP_REGION_NOTIFY = 0x05;
    static constexpr Types::U32 TOS_APP_REGISTER_LOG = 0x06;
    static constexpr Types::U32 TOS_APP_LOAD_SERVICES = 0x07;
    static constexpr Types::U32 TOS_APP_UNLOAD_SERVICES = 0x08;
    static constexpr Types::U32 TOS_QUERY_ENCR_LOG_FEAT_ID = 0x0B;
    static constexpr Types::U32 TOS_REQUEST_ENCR_LOG_ID = 0x0C;

    static constexpr Types::U32 TOS_SMCINVOKE_INVOKE_LEGACY = 0x00;
    static constexpr Types::U32 TOS_SMCINVOKE_CB_RSP = 0x01;
    static constexpr Types::U32 TOS_SMCINVOKE_INVOKE = 0x02;

    static constexpr Types::U32 QSEE_RESULT_SUCCESS = 0;
    static constexpr Types::U32 QSEE_RESULT_FAILURE = 0xFFFFFFFF;
    static constexpr Types::U32 QSEE_RESP_TYPE_APP_ID = 0xEE01;
    static constexpr Types::U32 QSEE_KEYMINT_APP_ID = 100;
    static constexpr Types::U32 QSEE_GATEKEEPER_APP_ID = 101;
    static constexpr Types::U32 QSEE_KEYMASTER64_APP_ID = 102;
    static constexpr Types::U32 QSEE_SKEYMASTER_APP_ID = 103;

    static constexpr Types::I32 RET_SUCCESS = 0;
    static constexpr Types::I32 RET_ERROR = -1;
    static constexpr Types::I32 RET_EINVAL_ARG = -2;
    static constexpr Types::I32 RET_EINVAL_ADDR = -3;
    static constexpr Types::I32 RET_EOPNOTSUPP = -4;
    static constexpr Types::I32 RET_ENOMEM = -5;

    static constexpr Types::I32 OBJECT_OK = 0;
    static constexpr Types::I32 OBJECT_ERROR = 1;
    static constexpr Types::I32 OBJECT_ERROR_INVALID = 2;
    static constexpr Types::I32 OBJECT_ERROR_SIZE_IN = 3;
    static constexpr Types::I32 OBJECT_ERROR_SIZE_OUT = 4;
    static constexpr Types::I32 OBJECT_ERROR_BADOBJ = -92;
    static constexpr Types::I32 OBJECT_ERROR_NOSLOTS = -93;
    static constexpr Types::I32 OBJECT_ERROR_UNAVAIL = -96;

    static constexpr Types::U32 OBJECT_OP_RELEASE = 0xFFFF;
    static constexpr Types::U32 OBJECT_OP_RETAIN = 0xFFFE;

    static constexpr Types::U32 CLIENT_ENV_OP_OPEN = 0;
    static constexpr Types::U32 CLIENT_ENV_OP_REGISTER_LEGACY = 1;
    static constexpr Types::U32 CLIENT_ENV_OP_REGISTER = 2;
    static constexpr Types::U32 CLIENT_ENV_OP_REGISTER_WITH_WHITELIST = 3;
    static constexpr Types::U32 CLIENT_ENV_OP_NOTIFY_DOMAIN_CHANGE = 4;
    static constexpr Types::U32 CLIENT_ENV_OP_REGISTER_WITH_CREDS = 5;
    static constexpr Types::U32 CLIENT_ENV_OP_LOAD_CMNLIB = 6;
    static constexpr Types::U32 CLIENT_ENV_OP_CONFIG_TA_REGION = 7;
    static constexpr Types::U32 CLIENT_ENV_OP_ADCI_ACCEPT = 8;
    static constexpr Types::U32 CLIENT_ENV_OP_ADCI_SHUTDOWN = 9;

    static constexpr Types::U32 SMCINVOKE_TZ_OBJ_NULL = 0;
    static constexpr Types::U32 SMCINVOKE_TZ_ROOT_OBJ = 1;
    static constexpr Types::U32 SMCINVOKE_FIRST_HANDLE = 2;
    static constexpr Types::U32 SMCINVOKE_MAX_OBJECTS = 512;
    static constexpr Types::U32 SMCINVOKE_RESULT_DONE = 0;
    static constexpr Types::U32 SMCINVOKE_RESULT_INBOUND_REQ = 3;
    static constexpr Types::U32 SMCINVOKE_HEADER_BYTES = 12;
    static constexpr Types::U32 SMCINVOKE_ARG_BYTES = 8;
    static constexpr Types::U32 SMCINVOKE_MAX_BUFFER_BYTES = 4 * 1024 * 1024;
    static constexpr Types::U32 ICE_MAX_WRAPPED_KEY_BYTES = 256 * 1024;

    static constexpr Types::U32 SMCINVOKE_UID_QSEECOM_COMPAT_APP_LOADER = 122;
    static constexpr Types::U32 SMCINVOKE_UID_QSEECOM_LISTENER_REG = 87;

    static constexpr Types::U32 LISTENER_REG_OP_REGISTER = 0;

    static constexpr Types::I32 KEYMINT_CMD_ADD_RNG_ENTROPY = 1;
    static constexpr Types::I32 KEYMINT_CMD_GEN_KEY = 2;
    static constexpr Types::I32 KEYMINT_CMD_GET_KEY_CHARACTERISTICS = 3;
    static constexpr Types::I32 KEYMINT_CMD_IMPORT_KEY = 4;
    static constexpr Types::I32 KEYMINT_CMD_EXPORT_KEY = 5;
    static constexpr Types::I32 KEYMINT_CMD_BEGIN = 8;
    static constexpr Types::I32 KEYMINT_CMD_UPDATE = 9;
    static constexpr Types::I32 KEYMINT_CMD_FINISH = 10;
    static constexpr Types::I32 KEYMINT_CMD_ABORT = 11;
    static constexpr Types::I32 KEYMINT_CMD_DELETE_KEY = 12;
    static constexpr Types::I32 KEYMINT_CMD_DELETE_ALL_KEYS = 13;
    static constexpr Types::I32 KEYMINT_CMD_OPEN_CONNECTION = 15;
    static constexpr Types::I32 KEYMINT_CMD_UPGRADE_KEY = 16;
    static constexpr Types::I32 KEYMINT_CMD_IMPORT_WRAPPED_KEY = 25;
    static constexpr Types::I32 KEYMINT_CMD_GET_SHARED_SECRET_PARAMS = 26;
    static constexpr Types::I32 KEYMINT_CMD_COMPUTE_SHARED_SECRET = 27;
    static constexpr Types::I32 KEYMINT_CMD_GENERATE_TIMESTAMP = 28;
    static constexpr Types::I32 KEYMINT_CMD_DEVICE_LOCKED = 35;
    static constexpr Types::I32 KEYMINT_CMD_EARLY_BOOT_ENDED = 36;
    static constexpr Types::I32 KEYMINT_CMD_GET_ROOT_OF_TRUST = 41;
    static constexpr Types::I32 KEYMINT_CMD_ATTEST_EXISTING_KEY = 0x515;
    static constexpr Types::U32 ROOT_OF_TRUST_CHALLENGE_BYTES = 16;
    static constexpr Types::U32 ROOT_OF_TRUST_CAPACITY = 256;
    static constexpr Types::U64 CBOR_TAG_ROOT_OF_TRUST = 40001;
    static constexpr Types::U8 COSE_ALGORITHM_HMAC_256 = 5;
    static constexpr const char* COSE_MAC0_CONTEXT = "MAC0";
    static constexpr Types::I32 GATEKEEPER_CMD_ENROLL = 0x201;
    static constexpr Types::I32 GATEKEEPER_CMD_VERIFY = 0x202;

    static constexpr Types::I32 GATEKEEPER_ERROR_INVALID = -1;
    static constexpr Types::I32 GATEKEEPER_ERROR_RETRY = -300;
    static constexpr Types::U32 GATEKEEPER_HANDLE_BYTES = 58;
    static constexpr Types::U8 GATEKEEPER_HANDLE_VERSION = 2;
    static constexpr Types::U32 GATEKEEPER_SALT_BYTES = 8;
    static constexpr Types::U32 GATEKEEPER_HANDLE_METADATA_BYTES = 17;
    static constexpr Types::U32 GATEKEEPER_HANDLE_SALT_OFFSET = 17;
    static constexpr Types::U32 GATEKEEPER_HANDLE_SIGNATURE_OFFSET = 25;
    static constexpr Types::U32 GATEKEEPER_HANDLE_HARDWARE_OFFSET = 57;
    static constexpr Types::U32 GATEKEEPER_MAX_PASSWORD_BYTES = 1024;
    static constexpr Types::U32 GATEKEEPER_FAILURE_SLOTS = 16;
    static constexpr Types::U32 GATEKEEPER_FREE_ATTEMPTS = 5;
    static constexpr Types::U64 GATEKEEPER_THROTTLE_MS = 30000;
    static constexpr Types::U32 AUTH_TOKEN_BYTES = 69;
    static constexpr Types::U32 AUTH_TOKEN_MAC_OFFSET = 37;
    static constexpr Types::U32 HW_AUTH_PASSWORD = 1;
    static constexpr const char* GATEKEEPER_KEY_LABEL = "gatekeeper password key";

    static constexpr Types::I32 KEYMINT_INDATA_VERSION = 3;
    static constexpr Types::I32 KEYMINT_INDATA_KEYMASTER_VERSION = 100;

    static constexpr Types::I32 KEYMINT_ERROR_OK = 0;
    static constexpr Types::I32 KEYMINT_ERROR_UNSUPPORTED_PURPOSE = -2;
    static constexpr Types::I32 KEYMINT_ERROR_INCOMPATIBLE_PURPOSE = -3;
    static constexpr Types::I32 KEYMINT_ERROR_UNSUPPORTED_ALGORITHM = -4;
    static constexpr Types::I32 KEYMINT_ERROR_UNSUPPORTED_KEY_SIZE = -6;
    static constexpr Types::I32 KEYMINT_ERROR_UNSUPPORTED_BLOCK_MODE = -7;
    static constexpr Types::I32 KEYMINT_ERROR_UNSUPPORTED_MAC_LENGTH = -9;
    static constexpr Types::I32 KEYMINT_ERROR_UNSUPPORTED_PADDING_MODE = -10;
    static constexpr Types::I32 KEYMINT_ERROR_INCOMPATIBLE_PADDING_MODE = -11;
    static constexpr Types::I32 KEYMINT_ERROR_UNSUPPORTED_DIGEST = -12;
    static constexpr Types::I32 KEYMINT_ERROR_INCOMPATIBLE_DIGEST = -13;
    static constexpr Types::I32 KEYMINT_ERROR_UNSUPPORTED_EC_CURVE = -61;
    static constexpr Types::I32 KEYMINT_ERROR_UNSUPPORTED_KEY_FORMAT = -17;
    static constexpr Types::I32 KEYMINT_ERROR_INVALID_INPUT_LENGTH = -21;
    static constexpr Types::I32 KEYMINT_ERROR_INVALID_OPERATION_HANDLE = -28;
    static constexpr Types::I32 KEYMINT_ERROR_VERIFICATION_FAILED = -30;
    static constexpr Types::I32 KEYMINT_ERROR_INVALID_KEY_BLOB = -33;
    static constexpr Types::I32 KEYMINT_ERROR_INVALID_ARGUMENT = -38;
    static constexpr Types::I32 KEYMINT_ERROR_CANNOT_ATTEST_IDS = -66;
    static constexpr Types::I32 KEYMINT_ERROR_TOO_MANY_OPERATIONS = -31;
    static constexpr Types::I32 KEYMINT_ERROR_INCOMPATIBLE_ALGORITHM = -5;
    static constexpr Types::I32 KEYMINT_ERROR_UNIMPLEMENTED = -100;
    static constexpr Types::I32 KEYMINT_ERROR_UNKNOWN = -1000;

    static constexpr Types::U32 KM_TAG_TYPE_MASK = 0xF0000000;
    static constexpr Types::U32 KM_TAG_TYPE_ENUM = 1u << 28;
    static constexpr Types::U32 KM_TAG_TYPE_ENUM_REP = 2u << 28;
    static constexpr Types::U32 KM_TAG_TYPE_UINT = 3u << 28;
    static constexpr Types::U32 KM_TAG_TYPE_UINT_REP = 4u << 28;
    static constexpr Types::U32 KM_TAG_TYPE_ULONG = 5u << 28;
    static constexpr Types::U32 KM_TAG_TYPE_DATE = 6u << 28;
    static constexpr Types::U32 KM_TAG_TYPE_BOOL = 7u << 28;
    static constexpr Types::U32 KM_TAG_TYPE_BIGNUM = 8u << 28;
    static constexpr Types::U32 KM_TAG_TYPE_BYTES = 9u << 28;
    static constexpr Types::U32 KM_TAG_TYPE_ULONG_REP = 10u << 28;

    static constexpr Types::U32 KM_TAG_PURPOSE = KM_TAG_TYPE_ENUM_REP | 1;
    static constexpr Types::U32 KM_TAG_ALGORITHM = KM_TAG_TYPE_ENUM | 2;
    static constexpr Types::U32 KM_TAG_KEY_SIZE = KM_TAG_TYPE_UINT | 3;
    static constexpr Types::U32 KM_TAG_BLOCK_MODE = KM_TAG_TYPE_ENUM_REP | 4;
    static constexpr Types::U32 KM_TAG_DIGEST = KM_TAG_TYPE_ENUM_REP | 5;
    static constexpr Types::U32 KM_TAG_PADDING = KM_TAG_TYPE_ENUM_REP | 6;
    static constexpr Types::U32 KM_TAG_CALLER_NONCE = KM_TAG_TYPE_BOOL | 7;
    static constexpr Types::U32 KM_TAG_MIN_MAC_LENGTH = KM_TAG_TYPE_UINT | 8;
    static constexpr Types::U32 KM_TAG_NO_AUTH_REQUIRED = KM_TAG_TYPE_BOOL | 503;
    static constexpr Types::U32 KM_TAG_APPLICATION_ID = KM_TAG_TYPE_BYTES | 601;
    static constexpr Types::U32 KM_TAG_APPLICATION_DATA = KM_TAG_TYPE_BYTES | 700;
    static constexpr Types::U32 KM_TAG_CREATION_DATETIME = KM_TAG_TYPE_DATE | 701;
    static constexpr Types::U32 KM_TAG_ORIGIN = KM_TAG_TYPE_ENUM | 702;
    static constexpr Types::U32 KM_TAG_ROOT_OF_TRUST = KM_TAG_TYPE_BYTES | 704;
    static constexpr Types::U32 KM_TAG_OS_VERSION = KM_TAG_TYPE_UINT | 705;
    static constexpr Types::U32 KM_TAG_OS_PATCHLEVEL = KM_TAG_TYPE_UINT | 706;
    static constexpr Types::U32 KM_TAG_UNIQUE_ID = KM_TAG_TYPE_BYTES | 707;
    static constexpr Types::U32 KM_TAG_ATTESTATION_CHALLENGE = KM_TAG_TYPE_BYTES | 708;
    static constexpr Types::U32 KM_TAG_ATTESTATION_APPLICATION_ID = KM_TAG_TYPE_BYTES | 709;
    static constexpr Types::U32 KM_TAG_ATTESTATION_ID_BRAND = KM_TAG_TYPE_BYTES | 710;
    static constexpr Types::U32 KM_TAG_ATTESTATION_ID_MODEL = KM_TAG_TYPE_BYTES | 717;
    static constexpr Types::U32 KM_TAG_ATTESTATION_ID_SECOND_IMEI = KM_TAG_TYPE_BYTES | 723;
    static constexpr Types::U32 KM_TAG_VENDOR_PATCHLEVEL = KM_TAG_TYPE_UINT | 718;
    static constexpr Types::U32 KM_TAG_BOOT_PATCHLEVEL = KM_TAG_TYPE_UINT | 719;
    static constexpr Types::U32 KM_TAG_STORAGE_KEY = KM_TAG_TYPE_BOOL | 722;
    static constexpr Types::U32 KM_TAG_ASSOCIATED_DATA = KM_TAG_TYPE_BYTES | 1000;
    static constexpr Types::U32 KM_TAG_NONCE = KM_TAG_TYPE_BYTES | 1001;
    static constexpr Types::U32 KM_TAG_MAC_LENGTH = KM_TAG_TYPE_UINT | 1003;
    static constexpr Types::U32 KM_TAG_RESET_SINCE_ID_ROTATION = KM_TAG_TYPE_BOOL | 1004;
    static constexpr Types::U32 KM_TAG_CERTIFICATE_SERIAL = KM_TAG_TYPE_BIGNUM | 1006;
    static constexpr Types::U32 KM_TAG_CERTIFICATE_SUBJECT = KM_TAG_TYPE_BYTES | 1007;
    static constexpr Types::U32 KM_TAG_CERTIFICATE_NOT_BEFORE = KM_TAG_TYPE_DATE | 1008;
    static constexpr Types::U32 KM_TAG_CERTIFICATE_NOT_AFTER = KM_TAG_TYPE_DATE | 1009;

    static constexpr Types::U32 KM_ALGORITHM_RSA = 1;
    static constexpr Types::U32 KM_ALGORITHM_EC = 3;
    static constexpr Types::U32 KM_ALGORITHM_AES = 32;
    static constexpr Types::U32 KM_ALGORITHM_TRIPLE_DES = 33;
    static constexpr Types::U32 KM_ALGORITHM_HMAC = 128;

    static constexpr Types::U32 KM_BLOCK_MODE_ECB = 1;
    static constexpr Types::U32 KM_BLOCK_MODE_CBC = 2;
    static constexpr Types::U32 KM_BLOCK_MODE_CTR = 3;
    static constexpr Types::U32 KM_BLOCK_MODE_GCM = 32;

    static constexpr Types::U32 KM_PADDING_NONE = 1;
    static constexpr Types::U32 KM_PADDING_RSA_OAEP = 2;
    static constexpr Types::U32 KM_PADDING_RSA_PSS = 3;
    static constexpr Types::U32 KM_PADDING_RSA_PKCS1_ENCRYPT = 4;
    static constexpr Types::U32 KM_PADDING_RSA_PKCS1_SIGN = 5;
    static constexpr Types::U32 KM_PADDING_PKCS7 = 64;

    static constexpr Types::U32 KM_DIGEST_NONE = 0;
    static constexpr Types::U32 KM_DIGEST_SHA1 = 2;
    static constexpr Types::U32 KM_DIGEST_SHA256 = 4;
    static constexpr Types::U32 KM_DIGEST_SHA512 = 6;

    static constexpr Types::U32 KM_PURPOSE_ENCRYPT = 0;
    static constexpr Types::U32 KM_PURPOSE_DECRYPT = 1;
    static constexpr Types::U32 KM_PURPOSE_SIGN = 2;
    static constexpr Types::U32 KM_PURPOSE_VERIFY = 3;
    static constexpr Types::U32 KM_PURPOSE_AGREE_KEY = 6;
    static constexpr Types::U32 KM_PURPOSE_ATTEST_KEY = 7;

    static constexpr Types::U32 KM_EC_CURVE_P521 = 3;

    static constexpr Types::U32 KM_TAG_EC_CURVE = KM_TAG_TYPE_ENUM | 10;
    static constexpr Types::U32 KM_TAG_RSA_PUBLIC_EXPONENT = KM_TAG_TYPE_ULONG | 200;
    static constexpr Types::U32 KM_TAG_RSA_OAEP_MGF_DIGEST = KM_TAG_TYPE_ENUM_REP | 203;
    static constexpr Types::U32 KM_TAG_SAMSUNG_GAK_RSA = KM_TAG_TYPE_BYTES | 0x13FD;
    static constexpr Types::U32 KM_TAG_SAMSUNG_GAK_EC = KM_TAG_TYPE_BYTES | 0x13FE;
    static constexpr Types::U32 KM_TAG_SAMSUNG_GAK_RSA_CERT = KM_TAG_TYPE_BYTES | 0x1400;
    static constexpr Types::U32 KM_TAG_SAMSUNG_GAK_EC_CERT = KM_TAG_TYPE_BYTES | 0x1403;
    static constexpr Types::U32 KM_TAG_SAMSUNG_PROVISION_FIRST = KM_TAG_TYPE_BYTES | 0x13FA;
    static constexpr Types::U32 KM_TAG_SAMSUNG_PROVISION_LAST = KM_TAG_TYPE_BYTES | 0x141B;
    static constexpr Types::U32 KM_SAMSUNG_CHAIN_CERTIFICATES = 3;
    static constexpr Types::U32 KM_TAG_SAMSUNG_DEVICE_IDS = KM_TAG_TYPE_BYTES | 0x1411;
    static constexpr Types::U32 KM_TAG_SAMSUNG_DEVICE_ID_FIRST = KM_TAG_TYPE_BYTES | 0x1412;
    static constexpr Types::U32 KM_DEVICE_IDS_VERSION = 1;
    static constexpr Types::U32 KM_DEVICE_ID_REQUEST_TAGS = 8;
    static constexpr Types::U32 KM_DEVICE_ID_NO_SLOT = 0xFFFFFFFF;
    static constexpr Types::U32 KM_MAX_DEVICE_IDS_BYTES = 4096;
    static constexpr const char* KM_DEVICE_IDS_KEY_LABEL = "DM2Q-DEVICE-IDS-HBK";
    static constexpr Types::U32 KM_TAG_SAMSUNG_ATTEST_KEY = KM_TAG_TYPE_BYTES | 0x14B4;
    static constexpr Types::U32 KM_TAG_SAMSUNG_ATTEST_ISSUER = KM_TAG_TYPE_BYTES | 0x14B5;

    static constexpr Types::U32 KM_ORIGIN_GENERATED = 0;
    static constexpr Types::U32 KM_ORIGIN_IMPORTED = 2;

    static constexpr Types::U64 KM_KEY_FORMAT_X509 = 0;
    static constexpr Types::U64 KM_KEY_FORMAT_PKCS8 = 1;
    static constexpr Types::U64 KM_KEY_FORMAT_RAW = 3;
    static constexpr Types::U64 KM_KEY_FORMAT_STORAGE_EPHEMERAL = 255;

    static constexpr Types::U32 KM_SECURITY_LEVEL_TRUSTED_ENVIRONMENT = 1;

    static constexpr Types::U32 KEYMINT_MAX_PARAMS = 64;
    static constexpr Types::U32 KEYMINT_PARAM_ARENA_BYTES = 8192;
    static constexpr Types::U32 KEYMINT_MAX_KEY_BYTES = 2560;
    static constexpr Types::U32 KEYMINT_MAX_BLOB_BYTES = 4096;
    static constexpr Types::U32 KEYMINT_MAX_ASYMMETRIC_INPUT = 1024;
    static constexpr Types::U32 KEYMINT_DRBG_ENTROPY_BYTES = 48;
    static constexpr Types::U64 KEYMINT_DEFAULT_NOT_AFTER_SECONDS = 253402300799ull;
    static constexpr Types::U32 KEYMINT_MAX_OPERATIONS = 16;
    static constexpr Types::U32 KEYMINT_BLOB_MAGIC = 0x424D4B53;
    static constexpr Types::U32 KEYMINT_BLOB_VERSION = 2;
    static constexpr Types::U32 KEYMINT_BLOB_HEADER_BYTES = 32;
    static constexpr Types::U32 KEYMINT_BLOB_NONCE_BYTES = 16;
    static constexpr Types::U32 KEYMINT_HAL_BLOB_SUFFIX_BYTES = 32;
    static constexpr Types::U32 KEYMINT_MAX_TAG_BYTES = 16;
    static constexpr Types::U32 KEYMINT_GCM_MIN_MAC_BITS = 96;
    static constexpr Types::U32 KEYMINT_GCM_NONCE_BYTES = 12;
    static constexpr Types::U32 KEYMINT_SHARED_SECRET_NONCE_BYTES = 32;
    static constexpr Types::U32 KEYMINT_OS_VERSION = 130000;
    static constexpr Types::U32 KEYMINT_OS_PATCHLEVEL = 202312;
    static constexpr Types::U32 KEYMINT_VENDOR_PATCHLEVEL = 20231201;
    static constexpr Types::U32 KEYMINT_BOOT_PATCHLEVEL = 20231201;

    static constexpr Types::U32 KEYMINT_LEGACY_ERROR = 0xFFFFFF9C;

    static constexpr Types::U32 LOG_REPEAT_LIMIT = 16;

    static constexpr Types::U32 PAS_SINK_SLOTS = 32;

    using PasSink = void (*)(void* context, Types::U32 pasId, bool start);

    Types::Status Initialise();
    void Shutdown();

    Types::Status AddPasSink(PasSink sink, void* context);
    void RemovePasSink(PasSink sink, void* context);
    Types::U32 PasSinkCount();

    bool Owns(Types::U64 functionId);
    bool Service(CpuState::Core& core);

    Types::U32 OwnerOf(Types::U64 functionId);
    Types::U32 ServiceOf(Types::U64 functionId);
    Types::U32 CommandOf(Types::U64 functionId);

    bool IsCallAvailable(Types::U64 functionId);
    Types::U64 FeatureVersion(Types::U64 featureId);

    Types::U32 IceMapSlot(Types::U32 guestSlot);
    bool ReadIceSlot(Types::U32 slot, IceKeySlot& slotOut);
    void ClearIceSlots();
    bool IceTransform(Types::U32 slot, Types::U64 dataUnit, Types::U32 dataUnitBytes, Types::U8* data,
                      Types::U64 length, bool encrypt);
    bool IceTransformKey(const IceKeySlot& key, Types::U64 dataUnit, Types::U32 dataUnitBytes, Types::U8* data,
                         Types::U64 length, bool encrypt);

    ObjectType ObjectTypeOf(Types::U32 handle);
    bool ObjectActive(Types::U32 handle);

    Types::U32 PackCounts(Types::U32 bufferIn, Types::U32 bufferOut, Types::U32 objectIn, Types::U32 objectOut);

    Types::U64 CallCount();
    Types::U64 LastFunctionId();

    Types::U32 KeyMintLiveOperations();
    void KeyMintAbortAllOperations();
    bool KeyMintServeRequest(const Types::U8* request, Types::U32 requestLength, Types::U8* response,
                             Types::U32 responseCapacity, Types::U32& responseLength);
    bool WrapAttestationKey(Types::U32 algorithm, const Types::U8* der, Types::U32 length, Types::U8* blob, Types::U32 capacity,
                            Types::U32& blobLength);
    bool BuildDeviceIds(const DeviceIds::Values& values, Types::U8* blob, Types::U32 capacity, Types::U32& blobLength);

    void StrongBoxEnter(const Types::U8* deviceKey);
    void StrongBoxLeave();
    bool InStrongBoxDomain();
    void KeyMintPresharedSecret(Types::U8* secret);

    bool IsInitialised();

    static constexpr Types::U32 SNAPSHOT_QSEE_APP_COUNT = 4;
    static constexpr Types::U32 SNAPSHOT_NO_PENDING_APP = SNAPSHOT_QSEE_APP_COUNT;

    struct SavedIceSlot
    {
        Types::U32 active;
        Types::U32 keySize;
        Types::U32 cipher;
        Types::U32 dataUnitSize;
        Types::U8 key[ICE_KEY_BYTES];
    };

    struct SavedObject
    {
        Types::U32 refCount;
        Types::U32 type;
        Types::U32 active;
        Types::U32 reserved;
    };

    struct SavedOperation
    {
        Types::U64 handle;
        Types::U64 aadLength;
        Types::U64 dataLength;
        Types::U64 hashLength;
        Types::U32 active;
        Types::U32 purpose;
        Types::U32 algorithm;
        Types::U32 blockMode;
        Types::U32 padding;
        Types::U32 digest;
        Types::U32 macBits;
        Types::U32 keyLength;
        Types::U32 blockLength;
        Types::U32 holdLength;
        Types::U32 aadFinished;
        Types::U32 hashBufferLength;
        Types::U32 hashState[8];
        Types::U8 key[KEYMINT_MAX_KEY_BYTES];
        Types::U8 hashSubkey[16];
        Types::U8 initialCounter[16];
        Types::U8 counter[16];
        Types::U8 ghash[16];
        Types::U8 block[16];
        Types::U8 hold[16];
        Types::U8 hashBuffer[64];
    };

    struct SavedState
    {
        Types::U64 nextShmBridgeHandle;
        Types::U64 randomState;
        Types::U64 callCount;
        Types::U64 lastFunctionId;
        Types::U32 nextHandle;
        Types::U32 unsupportedLogged;
        Types::U32 invokeErrorsLogged;
        Types::U32 pendingLoadIndex;
        Types::U32 initialised;
        Types::U32 appLoaded[SNAPSHOT_QSEE_APP_COUNT];
        SavedIceSlot iceSlots[ICE_MAX_SLOTS];
        SavedObject objects[SMCINVOKE_MAX_OBJECTS];
        Types::U8 masterKey[KEYMINT_MASTER_KEY_BYTES];
        Types::U8 sessionKey[KEYMINT_MASTER_KEY_BYTES];
        Types::U64 nextOperationHandle;
        Types::U64 reportedOsVersion;
        Types::U64 reportedOsPatchlevel;
        Types::U64 reportedVendorPatchlevel;
        Types::U64 reportedBootPatchlevel;
        SavedOperation operations[KEYMINT_MAX_OPERATIONS];
        HwVault::State hwVault;
        Types::U8 invokeBuffer[SMCINVOKE_MAX_BUFFER_BYTES];
    };

    void SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
