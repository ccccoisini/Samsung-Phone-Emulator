#pragma once

#include "Irq.hpp"
#include "Types.hpp"

namespace Peripherals
{
    static constexpr Types::U32 QUP_INSTANCE_COUNT = 3;
    static constexpr Types::U64 NANOS_PER_SECOND = 1000000000ULL;
    static constexpr Types::U64 QUP_HW_VERSION_OFFSET = 0x0004ull;
    static constexpr Types::U32 QUP_HW_VERSION_VALUE = 0x60000000u;
    static constexpr Types::U32 QUP_REG_WORDS = 0x800u;

    static constexpr Types::U32 HWSPINLOCK_NUM_LOCKS = 32u;
    static constexpr Types::U64 HWSPINLOCK_STRIDE = 0x1000ull;
    static constexpr Types::U32 HWSPINLOCK_APPS_PROC_ID = 1u;
    static constexpr Types::U32 HWSPINLOCK_SMEM_LOCK = 3u;

    static constexpr Types::U64 PRNG_DATA_OUT = 0x0000ull;
    static constexpr Types::U64 PRNG_STATUS = 0x0004ull;
    static constexpr Types::U64 PRNG_LFSR_CFG = 0x0100ull;
    static constexpr Types::U64 PRNG_CONFIG = 0x0104ull;
    static constexpr Types::U32 PRNG_STATUS_DATA_AVAIL = 1u << 0;
    static constexpr Types::U32 PRNG_CONFIG_HW_ENABLE = 1u << 1;
    static constexpr Types::U32 PRNG_LFSR_CFG_CLOCKS = 0x0000DDDDu;

    static constexpr Types::U32 UFS_PHY_REG_WORDS = 0x800u;
    static constexpr Types::U64 UFS_PHY_PHY_START = 0x0400ull;
    static constexpr Types::U64 UFS_PHY_POWER_DOWN_CONTROL = 0x0404ull;
    static constexpr Types::U64 UFS_PHY_SW_RESET = 0x0408ull;
    static constexpr Types::U64 UFS_PHY_LINECFG_DISABLE = 0x057Cull;
    static constexpr Types::U64 UFS_PHY_PCS_READY_STATUS = 0x05A8ull;
    static constexpr Types::U32 UFS_PHY_PCS_READY = 1u << 0;

    static constexpr Types::U32 QMP_MAGIC = 0x4D41494Cu;
    static constexpr Types::U32 QMP_VERSION = 1u;
    static constexpr Types::U32 QMP_STATE_UP = 0x0000FFFFu;

    static constexpr Types::U64 AOSS_DESC_MAGIC = 0x00ull;
    static constexpr Types::U64 AOSS_DESC_VERSION = 0x04ull;
    static constexpr Types::U64 AOSS_DESC_FEATURES = 0x08ull;
    static constexpr Types::U64 AOSS_UCORE_LINK_STATE = 0x0Cull;
    static constexpr Types::U64 AOSS_UCORE_LINK_STATE_ACK = 0x10ull;
    static constexpr Types::U64 AOSS_UCORE_CH_STATE = 0x14ull;
    static constexpr Types::U64 AOSS_UCORE_CH_STATE_ACK = 0x18ull;
    static constexpr Types::U64 AOSS_UCORE_MBOX_SIZE = 0x1Cull;
    static constexpr Types::U64 AOSS_UCORE_MBOX_OFFSET = 0x20ull;
    static constexpr Types::U64 AOSS_MCORE_LINK_STATE = 0x24ull;
    static constexpr Types::U64 AOSS_MCORE_LINK_STATE_ACK = 0x28ull;
    static constexpr Types::U64 AOSS_MCORE_CH_STATE = 0x2Cull;
    static constexpr Types::U64 AOSS_MCORE_CH_STATE_ACK = 0x30ull;
    static constexpr Types::U64 AOSS_MCORE_MBOX_SIZE = 0x34ull;
    static constexpr Types::U64 AOSS_MCORE_MBOX_OFFSET = 0x38ull;
    static constexpr Types::U64 AOSS_MBOX_OFFSET = 0x40ull;
    static constexpr Types::U64 AOSS_MBOX_SIZE = 0x80ull;

    static constexpr Types::U64 IPCC_SEND_ID = 0x0Cull;
    static constexpr Types::U64 IPCC_RECV_ID = 0x10ull;
    static constexpr Types::U64 IPCC_RECV_SIGNAL_ENABLE = 0x14ull;
    static constexpr Types::U64 IPCC_RECV_SIGNAL_DISABLE = 0x18ull;
    static constexpr Types::U64 IPCC_RECV_SIGNAL_CLEAR = 0x1Cull;
    static constexpr Types::U64 IPCC_CLIENT_CLEAR = 0x38ull;
    static constexpr Types::U32 IPCC_NO_PENDING = 0xFFFFFFFFu;
    static constexpr Types::U32 IPCC_PENDING_MAX = 16u;
    static constexpr Types::U32 IPCC_CLIENT_SHIFT = 16u;
    static constexpr Types::U32 IPCC_SIGNAL_MASK = 0xFFFFu;
    static constexpr Types::U32 IPCC_CLIENT_TME = 23u;
    static constexpr Types::U32 IPCC_SIGNAL_GLINK_QMP = 0u;
    static constexpr Types::U32 IPCC_KNOWN_ID_COUNT = 10u;

    static constexpr Types::U64 TME_UCORE_MBOX_OFFSET = 0x0100ull;
    static constexpr Types::U64 TME_MCORE_MBOX_OFFSET = 0x0900ull;
    static constexpr Types::U64 TME_MBOX_SIZE = 0x0800ull;
    static constexpr Types::U32 TME_ECHO_LIMIT = 256u;

    static constexpr Types::U32 LLCC_SLICE_COUNT = 64u;
    static constexpr Types::U64 LLCC_SLICE_STRIDE = 0x1000ull;
    static constexpr Types::U64 LLCC_ACT_CTRL = 0x0ull;
    static constexpr Types::U64 LLCC_STATUS = 0x4ull;
    static constexpr Types::U32 LLCC_ACT_TRIGGER = 0x1u;
    static constexpr Types::U32 LLCC_OPCODE_SHIFT = 1u;
    static constexpr Types::U32 LLCC_OPCODE_MASK = 0x3u;
    static constexpr Types::U32 LLCC_OPCODE_ACTIVATE = 1u;
    static constexpr Types::U32 LLCC_OPCODE_DEACTIVATE = 2u;
    static constexpr Types::U32 LLCC_STATUS_ACTIVE = 0x1u;
    static constexpr Types::U32 LLCC_STATUS_DEACTIVE = 0x2u;
    static constexpr Types::U32 LLCC_STATUS_ACT_COMPLETE = 0x10u;
    static constexpr Types::U32 LLCC_BROADCAST_STORE_SLOTS = 256u;
    struct LlccRegister
    {
        Types::U32 offset;
        Types::U32 value;
    };

    struct LlccStatusRule
    {
        Types::U32 offset;
        Types::U32 set;
        Types::U32 clear;
    };

    static constexpr LlccStatusRule LLCC_STATUS_RULES[] =
    {
        { 0x23308u, 0x1u, 0x2u },
        { 0x22408u, 0x10000000u, 0 },
    };

    static constexpr Types::U64 LLCC_LCP_FIRST = 0xB0000ull;
    static constexpr Types::U64 LLCC_LCP_LAST = 0xBFFFFull;
    static constexpr Types::U64 LLCC_LCP_REGION_MASK = 0xFFFull;
    static constexpr Types::U64 LLCC_LCP_ACTIVATE = 0x054ull;
    static constexpr Types::U64 LLCC_LCP_STATUS = 0x058ull;
    static constexpr Types::U32 LLCC_LCP_DONE = 1u << 4;
    static constexpr Types::U32 LLCC_BANK_COUNT = 4;
    static constexpr Types::U64 LLCC_BANK_STRIDE = 0x200000ull;

    static constexpr Types::U32 LLCC_STATUS_RULE_COUNT = static_cast<Types::U32>(sizeof(LLCC_STATUS_RULES) / sizeof(LLCC_STATUS_RULES[0]));

    static constexpr Types::U32 TSENS_INSTANCE_COUNT = 3u;
    static constexpr Types::U32 TSENS_MAX_SENSORS = 16u;
    static constexpr Types::I32 TSENS_DEFAULT_DECIC = 350;
    static constexpr Types::U64 TSENS_SROT_HW_VER = 0x0000ull;
    static constexpr Types::U64 TSENS_SROT_CTRL = 0x0004ull;
    static constexpr Types::U32 TSENS_SROT_ENABLE = 1u << 0;
    static constexpr Types::U32 TSENS_SROT_SW_RESET = 1u << 1;
    static constexpr Types::U32 TSENS_VERSION_MAJOR = 2u;
    static constexpr Types::U32 TSENS_HW_VER_MAJOR_SHIFT = 28u;
    static constexpr Types::U64 TSENS_TM_INT_EN = 0x0004ull;
    static constexpr Types::U64 TSENS_TM_UPLOW_INT_STATUS = 0x0008ull;
    static constexpr Types::U64 TSENS_TM_UPLOW_INT_CLEAR = 0x000Cull;
    static constexpr Types::U64 TSENS_TM_UPLOW_INT_MASK = 0x0010ull;
    static constexpr Types::U64 TSENS_TM_CRIT_INT_STATUS = 0x0014ull;
    static constexpr Types::U64 TSENS_TM_CRIT_INT_CLEAR = 0x0018ull;
    static constexpr Types::U64 TSENS_TM_CRIT_INT_MASK = 0x001Cull;
    static constexpr Types::U64 TSENS_TM_UPLOW_THRESHOLD = 0x0020ull;
    static constexpr Types::U64 TSENS_TM_CRIT_THRESHOLD = 0x0060ull;
    static constexpr Types::U64 TSENS_TM_SENSOR_STATUS = 0x00A0ull;
    static constexpr Types::U64 TSENS_TM_TRDY = 0x00E4ull;
    static constexpr Types::U32 TSENS_TRDY_READY = 1u << 0;
    static constexpr Types::U32 TSENS_SN_TEMP_MASK = 0x0FFFu;
    static constexpr Types::U32 TSENS_SN_MIN_STATUS = 1u << 16;
    static constexpr Types::U32 TSENS_SN_LOWER_STATUS = 1u << 17;
    static constexpr Types::U32 TSENS_SN_UPPER_STATUS = 1u << 18;
    static constexpr Types::U32 TSENS_SN_CRIT_STATUS = 1u << 19;
    static constexpr Types::U32 TSENS_SN_MAX_STATUS = 1u << 20;
    static constexpr Types::U32 TSENS_SN_VALID = 1u << 21;

    static constexpr Types::U32 CMD_DB_MAGIC = 0x0C0330DBu;
    static constexpr Types::U32 CMD_DB_VERSION = 0x00020002u;
    static constexpr Types::U32 CMD_DB_HW_ARC = 3u;
    static constexpr Types::U32 CMD_DB_HW_VRM = 4u;
    static constexpr Types::U32 CMD_DB_HW_BCM = 5u;
    static constexpr Types::U32 CMD_DB_MAX_SLAVE_ID = 8u;
    static constexpr Types::U64 CMD_DB_DATA_OFFSET = 144ull;
    static constexpr Types::U64 CMD_DB_RSC_HDR_OFFSET = 8ull;
    static constexpr Types::U64 CMD_DB_RSC_HDR_SIZE = 16ull;
    static constexpr Types::U64 CMD_DB_ENTRY_SIZE = 24ull;
    static constexpr Types::U64 CMD_DB_SECTION_PAD = 0x100ull;
    static constexpr Types::U32 CMD_DB_BCM_AUX_SIZE = 8u;
    static constexpr Types::U32 CMD_DB_ARC_LEVEL_COUNT = 10u;

    static constexpr Types::U32 DOORBELL_SINK_SLOTS = 32;

    using DoorbellSink = void (*)(void* context, Types::U32 clientId, Types::U32 signalId);

    Types::Status RegisterAll();
    void Shutdown();

    Types::U32 RegionCount();
    const char* RegionName(Types::U32 index);
    bool RegionExtent(Types::U32 index, Types::GuestPhys& base, Types::U64& size);

    Irq::Line AossInterruptLine();
    Irq::Line IpccInterruptLine();
    Irq::Line TsensUpperLowerLine(Types::U32 instance);
    Irq::Line TsensCriticalLine(Types::U32 instance);

    Types::Status AddDoorbellSink(DoorbellSink sink, void* context);
    void RemoveDoorbellSink(DoorbellSink sink, void* context);
    Types::U32 DoorbellSinkCount();
    bool SignalAp(Types::U32 clientId, Types::U32 signalId);
    Types::U32 IpccPendingCount();
    Types::U32 IpccPendingAt(Types::U32 index);
    bool IpccIdIsKnown(Types::U32 packedId);

    Types::U32 HwspinlockOwner(Types::U32 lock);

    Types::U32 TsensSensorCount(Types::U32 instance);
    bool SetTsensTemperature(Types::U32 instance, Types::U32 sensor, Types::I32 deciCelsius);

    Types::GuestPhys TmeDescriptorAddress();
    Types::U32 LlccSliceStatus(Types::U32 slice);

    bool CmdDbSeeded();
    Types::U64 CmdDbBytesUsed();
    Types::U32 CmdDbEntryCount();
    bool CmdDbLookup(const char* id, Types::U32& address, Types::U32& length, Types::U32& offset);

    static constexpr Types::U32 SNAPSHOT_CMD_DB_BYTES = 0x20000u;

    struct SavedTsens
    {
        Types::U32 sensorCount;
        Types::U32 srotCtrl;
        Types::U32 intEnable;
        Types::U32 upLowStatus;
        Types::U32 upLowMask;
        Types::U32 criticalStatus;
        Types::U32 criticalMask;
        Types::U32 reserved;
        Types::I32 sensorDecic[TSENS_MAX_SENSORS];
        Types::U32 upLowThreshold[TSENS_MAX_SENSORS];
        Types::U32 criticalThreshold[TSENS_MAX_SENSORS];
    };

    struct SavedState
    {
        Types::U64 prngSeed;
        Types::U64 cmdDbBytesUsed;
        Types::U32 prngConfig;
        Types::U32 prngLfsrCfg;
        Types::U32 cmdDbEntryCount;
        Types::U32 cmdDbSeeded;
        Types::U32 qupRegs[QUP_INSTANCE_COUNT][QUP_REG_WORDS];
        Types::U32 ufsPhyRegs[UFS_PHY_REG_WORDS];
        Types::U32 hwspinlockLocks[HWSPINLOCK_NUM_LOCKS];
        Types::U32 aossUcoreLinkStateAck;
        Types::U32 aossUcoreChStateAck;
        Types::U32 aossMcoreLinkState;
        Types::U32 aossMcoreChState;
        Types::U32 ipccPending[IPCC_PENDING_MAX];
        Types::U32 ipccPendingCount;
        Types::U32 reserved;
        Types::U32 llccStatus[LLCC_SLICE_COUNT];
        LlccRegister llccBroadcast[LLCC_BROADCAST_STORE_SLOTS];
        Types::U32 llccBroadcastCount;
        SavedTsens tsens[TSENS_INSTANCE_COUNT];
        Types::U8 aossUcoreMbox[AOSS_MBOX_SIZE];
        Types::U8 aossMcoreMbox[AOSS_MBOX_SIZE];
        Types::U8 cmdDbBlob[SNAPSHOT_CMD_DB_BYTES];
    };

    void SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
