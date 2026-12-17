#pragma once

#include "Types.hpp"
#include "Irq.hpp"

#include <string>

namespace Ufs
{
    static constexpr Types::U32 MAX_SLOTS = 32;
    static constexpr Types::U32 MAX_TM_SLOTS = 8;
    static constexpr Types::U32 MAX_LUNS = 8;
    static constexpr Types::U32 NUM_LUNS = 6;
    static constexpr Types::U32 BLOCK_SIZE = 4096;
    static constexpr Types::U32 KEYSLOT_COUNT = 32;
    static constexpr Types::U64 HCE_READY_NANOS = 1000000ull;

    static constexpr Types::U64 REG_CAP = 0x00;
    static constexpr Types::U64 REG_VER = 0x08;
    static constexpr Types::U64 REG_HCPID = 0x10;
    static constexpr Types::U64 REG_HCMID = 0x14;
    static constexpr Types::U64 REG_AHIT = 0x18;
    static constexpr Types::U64 REG_IS = 0x20;
    static constexpr Types::U64 REG_IE = 0x24;
    static constexpr Types::U64 REG_HCS = 0x30;
    static constexpr Types::U64 REG_HCE = 0x34;
    static constexpr Types::U64 REG_UECPA = 0x38;
    static constexpr Types::U64 REG_UECDL = 0x3C;
    static constexpr Types::U64 REG_UECN = 0x40;
    static constexpr Types::U64 REG_UECT = 0x44;
    static constexpr Types::U64 REG_UECDME = 0x48;
    static constexpr Types::U64 REG_UTRIACR = 0x4C;
    static constexpr Types::U64 REG_UTRLBA = 0x50;
    static constexpr Types::U64 REG_UTRLBAU = 0x54;
    static constexpr Types::U64 REG_UTRLDBR = 0x58;
    static constexpr Types::U64 REG_UTRLCLR = 0x5C;
    static constexpr Types::U64 REG_UTRLRSR = 0x60;
    static constexpr Types::U64 REG_UTRLCNR = 0x64;
    static constexpr Types::U64 REG_UTMRLBA = 0x70;
    static constexpr Types::U64 REG_UTMRLBAU = 0x74;
    static constexpr Types::U64 REG_UTMRLDBR = 0x78;
    static constexpr Types::U64 REG_UTMRLCLR = 0x7C;
    static constexpr Types::U64 REG_UTMRLRSR = 0x80;
    static constexpr Types::U64 REG_UICCMD = 0x90;
    static constexpr Types::U64 REG_UICCMDARG1 = 0x94;
    static constexpr Types::U64 REG_UICCMDARG2 = 0x98;
    static constexpr Types::U64 REG_UICCMDARG3 = 0x9C;

    static constexpr Types::U64 REG_SYS1CLK_1US = 0xC0;
    static constexpr Types::U64 REG_TX_SYMBOL_CLK_NS_US = 0xC4;
    static constexpr Types::U64 REG_PA_ERR_CODE = 0xCC;
    static constexpr Types::U64 REG_PARAM0 = 0xD0;
    static constexpr Types::U64 REG_CFG0 = 0xD8;
    static constexpr Types::U64 REG_CFG1 = 0xDC;
    static constexpr Types::U64 REG_CFG2 = 0xE0;
    static constexpr Types::U64 REG_HW_VERSION = 0xE4;
    static constexpr Types::U64 REG_TEST_BUS = 0xE8;
    static constexpr Types::U64 REG_TEST_BUS_CTRL_0 = 0xEC;
    static constexpr Types::U64 REG_TEST_BUS_CTRL_1 = 0xF0;
    static constexpr Types::U64 REG_TEST_BUS_CTRL_2 = 0xF4;
    static constexpr Types::U64 REG_UNIPRO_CFG = 0xF8;

    static constexpr Types::U64 REG_CCAP = 0x100;
    static constexpr Types::U64 REG_CRYPTOCAP_BASE = 0x104;
    static constexpr Types::U64 REG_QCOM_CAP = 0x208;
    static constexpr Types::U64 REG_CRYPTOCFG_BASE = 0x500;
    static constexpr Types::U64 REG_CRYPTOCFG_SIZE = 128;

    static constexpr Types::U32 CAP_CRYPTO = 1u << 28;
    static constexpr Types::U32 CAP_64BIT = 1u << 24;
    static constexpr Types::U32 CAP_VALUE = ((MAX_SLOTS - 1u) << 0) | ((MAX_TM_SLOTS - 1u) << 16) | CAP_64BIT | CAP_CRYPTO;
    static constexpr Types::U32 VER_VALUE = 0x00000300u;
    static constexpr Types::U32 HCPID_VALUE = 0x51435031u;
    static constexpr Types::U32 HCMID_VALUE = 0x000017CBu;
    static constexpr Types::U32 HW_VERSION_VALUE = 0x40000000u;
    static constexpr Types::U32 TX_SYMBOL_CLK_VALUE = 0x0000001Au;
    static constexpr Types::U32 PARAM0_VALUE = 0x00000040u;
    static constexpr Types::U32 PARAM0_HS_GEAR_SHIFT = 4;
    static constexpr Types::U32 PARAM0_HS_GEAR_MASK = 0x7u;
    static constexpr Types::U32 QCOM_CAP_VALUE = 0x1u;
    static constexpr Types::U32 CCAP_VALUE = 1u | ((KEYSLOT_COUNT - 1u) << 8) | ((REG_CRYPTOCFG_BASE / 0x100u) << 24);
    static constexpr Types::U32 CRYPTOCAP_VALUE = 0x00u | (0x08u << 8) | (0x03u << 16);

    static constexpr Types::U64 ICE_REG_CONTROL = 0x0000;
    static constexpr Types::U64 ICE_REG_RESET = 0x0004;
    static constexpr Types::U64 ICE_REG_VERSION = 0x0008;
    static constexpr Types::U64 ICE_REG_FUSE_SETTING = 0x0010;
    static constexpr Types::U64 ICE_REG_PARAMETERS_1 = 0x0014;
    static constexpr Types::U64 ICE_REG_PARAMETERS_2 = 0x0018;
    static constexpr Types::U64 ICE_REG_PARAMETERS_3 = 0x001C;
    static constexpr Types::U64 ICE_REG_PARAMETERS_4 = 0x0020;
    static constexpr Types::U64 ICE_REG_PARAMETERS_5 = 0x0024;
    static constexpr Types::U64 ICE_REG_BIST_STATUS = 0x0070;
    static constexpr Types::U64 ICE_REG_ADVANCED_CONTROL = 0x1000;
    static constexpr Types::U64 ICE_REG_ENDIAN_SWAP = 0x1004;
    static constexpr Types::U64 ICE_REG_LUT_CRYPTOCFG_BASE = 0x4040;
    static constexpr Types::U64 ICE_REG_LUT_CRYPTOCFG_STRIDE = 0x80;
    static constexpr Types::U32 ICE_VERSION_VALUE = 0x03000000u;
    static constexpr Types::U32 ICE_MAJOR_SHIFT = 24;

    static constexpr Types::U32 IS_UTRCS = 1u << 0;
    static constexpr Types::U32 IS_UDEPRI = 1u << 1;
    static constexpr Types::U32 IS_UE = 1u << 2;
    static constexpr Types::U32 IS_UTMS = 1u << 3;
    static constexpr Types::U32 IS_UPMS = 1u << 4;
    static constexpr Types::U32 IS_UHXS = 1u << 5;
    static constexpr Types::U32 IS_UHES = 1u << 6;
    static constexpr Types::U32 IS_ULLS = 1u << 7;
    static constexpr Types::U32 IS_ULSS = 1u << 8;
    static constexpr Types::U32 IS_UTMRCS = 1u << 9;
    static constexpr Types::U32 IS_UCCS = 1u << 10;

    static constexpr Types::U32 IE_WRITABLE_MASK = 0x00071FFFu;

    static constexpr Types::U32 HCS_DP = 1u << 0;
    static constexpr Types::U32 HCS_UTRLRDY = 1u << 1;
    static constexpr Types::U32 HCS_UTMRLRDY = 1u << 2;
    static constexpr Types::U32 HCS_UCRDY = 1u << 3;
    static constexpr Types::U32 HCS_UPMCRS_MASK = 0x7u << 8;
    static constexpr Types::U32 HCS_UPMCRS_PWR_LOCAL = 0x1u << 8;

    static constexpr Types::U32 HCE_ENABLE = 1u << 0;
    static constexpr Types::U32 HCE_CRYPTO_GENERAL_ENABLE = 1u << 1;

    static constexpr Types::U32 UIC_DME_GET = 0x01;
    static constexpr Types::U32 UIC_DME_SET = 0x02;
    static constexpr Types::U32 UIC_DME_PEER_GET = 0x03;
    static constexpr Types::U32 UIC_DME_PEER_SET = 0x04;
    static constexpr Types::U32 UIC_DME_POWERON = 0x10;
    static constexpr Types::U32 UIC_DME_POWEROFF = 0x11;
    static constexpr Types::U32 UIC_DME_ENABLE = 0x12;
    static constexpr Types::U32 UIC_DME_RESET = 0x14;
    static constexpr Types::U32 UIC_DME_ENDPOINTRESET = 0x15;
    static constexpr Types::U32 UIC_DME_LINKSTARTUP = 0x16;
    static constexpr Types::U32 UIC_DME_HIBERNATE_ENTER = 0x17;
    static constexpr Types::U32 UIC_DME_HIBERNATE_EXIT = 0x18;

    static constexpr Types::U32 MIB_PA_PWRMODE = 0x1571;
    static constexpr Types::U32 MIB_STORE_SLOTS = 96;
    static constexpr Types::U32 MIB_PEER_FLAG = 1u << 31;
    static constexpr Types::U32 MIB_SELECTOR_SHIFT = 16;

    struct MibEntry
    {
        Types::U32 key;
        Types::U32 value;
        Types::U32 used;
    };

    static constexpr Types::U32 UPIU_NOP_OUT = 0x00;
    static constexpr Types::U32 UPIU_COMMAND = 0x01;
    static constexpr Types::U32 UPIU_QUERY_REQ = 0x16;
    static constexpr Types::U32 UPIU_NOP_IN = 0x20;
    static constexpr Types::U32 UPIU_RESPONSE = 0x21;
    static constexpr Types::U32 UPIU_TASK_MGMT_RSP = 0x24;
    static constexpr Types::U32 UPIU_QUERY_RSP = 0x36;

    static constexpr Types::U32 SCSI_TEST_UNIT_READY = 0x00;
    static constexpr Types::U32 SCSI_REQUEST_SENSE = 0x03;
    static constexpr Types::U32 SCSI_INQUIRY = 0x12;
    static constexpr Types::U32 SCSI_MODE_SENSE_6 = 0x1A;
    static constexpr Types::U32 SCSI_START_STOP = 0x1B;
    static constexpr Types::U32 SCSI_READ_CAPACITY_10 = 0x25;
    static constexpr Types::U32 SCSI_READ_10 = 0x28;
    static constexpr Types::U32 SCSI_WRITE_10 = 0x2A;
    static constexpr Types::U32 SCSI_SYNCHRONIZE_CACHE = 0x35;
    static constexpr Types::U32 SCSI_UNMAP = 0x42;
    static constexpr Types::U32 SCSI_MODE_SENSE_10 = 0x5A;
    static constexpr Types::U32 SCSI_READ_16 = 0x88;
    static constexpr Types::U32 SCSI_WRITE_16 = 0x8A;
    static constexpr Types::U32 SCSI_READ_CAPACITY_16 = 0x9E;
    static constexpr Types::U32 SCSI_REPORT_LUNS = 0xA0;

    static constexpr Types::U32 QUERY_NOP = 0x00;
    static constexpr Types::U32 QUERY_READ_DESC = 0x01;
    static constexpr Types::U32 QUERY_WRITE_DESC = 0x02;
    static constexpr Types::U32 QUERY_READ_ATTR = 0x03;
    static constexpr Types::U32 QUERY_WRITE_ATTR = 0x04;
    static constexpr Types::U32 QUERY_READ_FLAG = 0x05;
    static constexpr Types::U32 QUERY_SET_FLAG = 0x06;
    static constexpr Types::U32 QUERY_CLEAR_FLAG = 0x07;
    static constexpr Types::U32 QUERY_TOGGLE_FLAG = 0x08;

    static constexpr Types::U32 DESC_IDN_DEVICE = 0x00;
    static constexpr Types::U32 DESC_IDN_CONFIGURATION = 0x01;
    static constexpr Types::U32 DESC_IDN_UNIT = 0x02;
    static constexpr Types::U32 DESC_IDN_INTERCONNECT = 0x04;
    static constexpr Types::U32 DESC_IDN_STRING = 0x05;
    static constexpr Types::U32 DESC_IDN_GEOMETRY = 0x07;
    static constexpr Types::U32 DESC_IDN_POWER = 0x08;
    static constexpr Types::U32 DESC_IDN_HEALTH = 0x09;

    static constexpr Types::U32 DESC_LEN_DEVICE = 0x59;
    static constexpr Types::U32 DESC_LEN_CONFIGURATION = 0xE6;
    static constexpr Types::U32 CONFIG_HEADER_BYTES = 0x16;
    static constexpr Types::U32 CONFIG_UNIT_BYTES = 0x1A;
    static constexpr Types::U32 CONFIG_UNIT_COUNT = 8;
    static constexpr Types::U32 CONFIG_BOOT_ENABLE_OFFSET = 0x03;
    static constexpr Types::U32 CONFIG_UNIT_LU_ENABLE = 0x00;
    static constexpr Types::U32 CONFIG_UNIT_BOOT_LUN_ID = 0x01;
    static constexpr Types::U32 CONFIG_UNIT_ALLOC_UNITS = 0x04;
    static constexpr Types::U32 CONFIG_UNIT_LOGICAL_BLOCK_SIZE = 0x09;
    static constexpr Types::U32 DEVICE_UD0_BASE_OFFSET_OFFSET = 0x1A;
    static constexpr Types::U32 DEVICE_UD_CONFIG_LENGTH_OFFSET = 0x1B;
    static constexpr Types::U32 LOGICAL_BLOCK_SIZE_4K = 0x0C;
    static constexpr Types::U64 ALLOCATION_UNIT_BYTES = 0x200000;
    static constexpr Types::U32 DESC_LEN_UNIT = 0x2D;
    static constexpr Types::U32 DESC_LEN_GEOMETRY = 0x57;
    static constexpr Types::U32 DESC_LEN_POWER = 0x62;
    static constexpr Types::U32 DESC_LEN_HEALTH = 0x25;
    static constexpr Types::U32 DESC_LEN_STRING = 0x04;

    static constexpr Types::U32 GEOMETRY_MAX_NUM_LU_OFFSET = 0x0C;
    static constexpr Types::U32 GEOMETRY_MAX_NUM_LU_EIGHT = 0x00;
    static constexpr Types::U32 GEOMETRY_MAX_NUM_LU_THIRTYTWO = 0x01;

    static constexpr Types::U32 DEVICE_SPEC_VERSION_OFFSET = 0x10;
    static constexpr Types::U32 SPEC_VERSION_UFS_4_0 = 0x0400;
    static constexpr Types::U32 GEOMETRY_RAW_CAPACITY_OFFSET = 0x04;
    static constexpr Types::U32 GEOMETRY_MIN_ADDR_BLOCK_SIZE_OFFSET = 0x12;
    static constexpr Types::U32 RAW_CAPACITY_UNIT_BYTES = 512;
    static constexpr Types::U32 DEVICE_EXT_FEATURES_OFFSET = 0x4F;
    static constexpr Types::U32 DEVICE_WB_PRESERVE_USER_SPACE_OFFSET = 0x53;
    static constexpr Types::U32 DEVICE_WB_BUFFER_TYPE_OFFSET = 0x54;
    static constexpr Types::U32 DEVICE_WB_SHARED_ALLOC_UNITS_OFFSET = 0x55;
    static constexpr Types::U32 GEOMETRY_WB_MAX_ALLOC_UNITS_OFFSET = 0x4F;
    static constexpr Types::U32 GEOMETRY_WB_MAX_LUS_OFFSET = 0x53;
    static constexpr Types::U32 GEOMETRY_WB_CAP_ADJ_FACTOR_OFFSET = 0x54;
    static constexpr Types::U32 GEOMETRY_WB_REDUCTION_TYPES_OFFSET = 0x55;
    static constexpr Types::U32 GEOMETRY_WB_BUFFER_TYPES_OFFSET = 0x56;
    static constexpr Types::U32 EXT_FEATURE_WRITE_BOOSTER = 0x100;
    static constexpr Types::U32 WB_BUFFER_TYPE_SHARED = 0x01;
    static constexpr Types::U32 WB_ALLOC_UNITS = 0x800;
    static constexpr Types::U32 WB_CAP_ADJ_FACTOR = 0x03;
    static constexpr Types::U32 ATTR_WB_AVAILABLE_BUFFER = 0x1D;
    static constexpr Types::U32 ATTR_BOOT_LUN_ENABLE = 0x00;
    static constexpr Types::U32 DEVICE_BOOT_ENABLE_OFFSET = 0x08;
    static constexpr Types::U32 UNIT_BOOT_LUN_ID_OFFSET = 0x04;
    static constexpr Types::U32 BOOT_LUN_A = 1;
    static constexpr Types::U32 BOOT_LUN_B = 2;
    static constexpr Types::U32 ATTR_WB_LIFETIME_ESTIMATE = 0x1E;
    static constexpr Types::U32 ATTR_WB_CURRENT_BUFFER = 0x1F;
    static constexpr Types::U32 WB_AVAILABLE_FULL = 0x0A;
    static constexpr Types::U32 WB_LIFETIME_NEW = 0x01;

    static constexpr Types::U32 UTRD_SIZE = 32;
    static constexpr Types::U32 UTMRD_SIZE = 80;
    static constexpr Types::U32 PRDT_ENTRY_SIZE = 16;
    static constexpr Types::U32 UPIU_BUFFER_SIZE = 256;
    static constexpr Types::U32 UTRD_CRYPTO_ENABLE = 0x00800000u;
    static constexpr Types::U32 UTRD_CRYPTO_SLOT_MASK = 0xFFu;
    static constexpr Types::U32 PRDT_SIZE_MASK = 0x3FFFFu;
    static constexpr Types::U64 DISCARD_ALIGNMENT = 4096;

    static constexpr Types::U32 OCS_SUCCESS = 0x00;
    static constexpr Types::U32 OCS_INVALID_CMD_TABLE_ATTR = 0x01;

    static constexpr Types::U32 SENSE_KEY_MEDIUM_ERROR = 0x03;
    static constexpr Types::U32 SENSE_KEY_ILLEGAL_REQUEST = 0x05;
    static constexpr Types::U32 ASC_WRITE_FAULT = 0x03;
    static constexpr Types::U32 ASC_UNRECOVERED_READ_ERROR = 0x11;
    static constexpr Types::U32 ASC_INVALID_OPCODE = 0x20;
    static constexpr Types::U32 ASC_LBA_OUT_OF_RANGE = 0x21;
    static constexpr Types::U32 ASC_INVALID_FIELD_IN_CDB = 0x24;
    static constexpr Types::U32 ASC_LU_NOT_SUPPORTED = 0x25;

    static constexpr Types::U32 WLUN_BOOT = 0xB0;
    static constexpr Types::U32 WLUN_RPMB = 0xC4;
    static constexpr Types::U32 WLUN_DEVICE = 0xD0;
    static constexpr Types::U32 WLUN_REPORT_LUNS = 0x81;

    static constexpr const char* BACKING_PATH_ENV = "DM2Q_UFS_IMAGE";

    struct Config
    {
        Types::GuestPhys base;
        Types::U64 size;
        Types::U32 interruptId;
        bool registerMmio;
        const char* backingPath;
        bool readOnly;
        Types::GuestPhys iceBase;
        Types::U64 iceSize;
    };

    Config DefaultConfig();

    Types::Status Initialise(const Config& config);
    void Shutdown();
    void Reset();

    Types::Status AttachBacking(const char* path, bool readOnly);
    void DetachBacking();
    bool BackingAttached();
    void SettleEnable();
    Types::Status UsePartitionedLuns();
    const char* BackingPath();

    Irq::Line InterruptLine();
    bool InterruptPending();

    Types::U64 Read(Types::U64 offset, Types::AccessSize size, Types::Status& status);
    void Write(Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status);

    Types::U64 IceRead(Types::U64 offset, Types::AccessSize size, Types::Status& status);
    void IceWrite(Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status);
    Types::U32 IceVersion();
    Types::U32 IceKeyslotConfig(Types::U32 slot);

    Types::U32 InterruptStatus();
    Types::U32 InterruptEnable();
    Types::U32 ControllerStatus();
    Types::U32 DoorbellRegister();

    bool LunPresent(Types::U32 lun);
    Types::U64 LunBlockCount(Types::U32 lun);
    Types::U32 KeyslotCount();
    Types::U32 MaxHsGear();
    Types::U32 DescriptorLength(Types::U32 idn);

    Types::U64 TransfersCompleted();
    Types::U64 BytesRead();
    Types::U64 BytesWritten();

    struct WorkerStats
    {
        Types::U64 asyncTransfers;
        Types::U64 workerNanos;
        Types::U64 transfersCompleted;
        Types::U64 bytesRead;
        Types::U64 bytesWritten;
        Types::U64 discardedBytes;
        Types::U64 punchedBytes;
        Types::U64 unmapCommands;
        Types::U64 unsupportedCommands;
        Types::U64 uicCommands;
        Types::U64 powerModeChanges;
        Types::U32 queuePeak;
    };

    void UsageLine(std::string& out);

    void StartWorker();
    void StopWorker();
    void Drain();
    bool WorkerActive();
    WorkerStats Stats();

    struct SavedLogicalUnit
    {
        Types::U64 sizeBytes;
        Types::U64 blockCount;
        Types::U32 blockSize;
        Types::U32 present;
    };

    struct SavedState
    {
        Types::U64 hceReadyNanos;
        Types::U64 utrlba;
        Types::U64 utmrlba;
        Types::U64 transfersCompleted;
        Types::U64 bytesRead;
        Types::U64 bytesWritten;
        Types::U32 hcs;
        Types::U32 hce;
        Types::U32 hceShadow;
        Types::U32 hcePending;
        Types::U32 is;
        Types::U32 ie;
        Types::U32 ahit;
        Types::U32 utrldbr;
        Types::U32 utrlrsr;
        Types::U32 utrlcnr;
        Types::U32 utmrldbr;
        Types::U32 utmrlrsr;
        Types::U32 uiccmd;
        Types::U32 uiccmdarg1;
        Types::U32 uiccmdarg2;
        Types::U32 uiccmdarg3;
        Types::U32 sys1clk1us;
        Types::U32 cfg0;
        Types::U32 cfg1;
        Types::U32 cfg2;
        Types::U32 uniproCfg;
        Types::U32 iceCryptoCfg[KEYSLOT_COUNT];
        SavedLogicalUnit lus[MAX_LUNS];
        MibEntry mib[MIB_STORE_SLOTS];
    };

    void SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
