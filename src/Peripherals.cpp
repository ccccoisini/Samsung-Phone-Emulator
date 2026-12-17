#include "Peripherals.hpp"

#include "BootChain.hpp"
#include "Clock.hpp"
#include "Devices.hpp"
#include "Gic.hpp"
#include "Log.hpp"
#include "Memory.hpp"
#include "Mmio.hpp"
#include "Smem.hpp"
#include "SocMap.hpp"

#include <cstring>

static_assert(Peripherals::DOORBELL_SINK_SLOTS >= Devices::MODULE_COUNT,
    "every device module must be able to hold an ipcc doorbell subscription at the same time, so the slot table has "
    "to be at least as large as Devices::MODULE_COUNT; adding a module without growing it would make the last "
    "registration fail at bring-up");

static constexpr Types::U32 MAX_REGIONS = 20u;
static constexpr Types::U64 PRNG_SEED_INITIAL = 0x9E3779B97F4A7C15ull;
static constexpr Types::U64 PRNG_MULTIPLIER = 0x2545F4914F6CDD1Dull;

struct QupBlock
{
    Types::U32 regs[Peripherals::QUP_REG_WORDS];
};

struct AossBlock
{
    Types::U32 ucoreLinkStateAck;
    Types::U32 ucoreChStateAck;
    Types::U32 mcoreLinkState;
    Types::U32 mcoreChState;
    Types::U8 ucoreMbox[Peripherals::AOSS_MBOX_SIZE];
    Types::U8 mcoreMbox[Peripherals::AOSS_MBOX_SIZE];
};

struct IpccBlock
{
    Types::U32 pending[Peripherals::IPCC_PENDING_MAX];
    Types::U32 pendingCount;
};

struct TsensBlock
{
    Types::U32 sensorCount;
    Types::U32 srotCtrl;
    Types::U32 intEnable;
    Types::U32 upLowStatus;
    Types::U32 upLowMask;
    Types::U32 criticalStatus;
    Types::U32 criticalMask;
    Types::I32 sensorDecic[Peripherals::TSENS_MAX_SENSORS];
    Types::U32 upLowThreshold[Peripherals::TSENS_MAX_SENSORS];
    Types::U32 criticalThreshold[Peripherals::TSENS_MAX_SENSORS];
};

struct RegionRecord
{
    const char* name;
    Types::GuestPhys base;
    Types::U64 size;
};

static QupBlock qupBlocks[Peripherals::QUP_INSTANCE_COUNT];
static Types::U32 ufsPhyRegs[Peripherals::UFS_PHY_REG_WORDS];
static Types::U32 secNocRegs[SocMap::SEC_NOC_SIZE / 4ull];
static Types::U32 prngConfig;
static Types::U32 prngLfsrCfg;
static Types::U64 prngSeed = PRNG_SEED_INITIAL;
static Types::U32 hwspinlockLocks[Peripherals::HWSPINLOCK_NUM_LOCKS];
static AossBlock aoss;
static IpccBlock ipcc;
static TsensBlock tsensBlocks[Peripherals::TSENS_INSTANCE_COUNT];
static Types::U32 llccStatus[Peripherals::LLCC_SLICE_COUNT];
static Peripherals::LlccRegister llccBroadcast[Peripherals::LLCC_BROADCAST_STORE_SLOTS];
static Types::U32 llccBroadcastCount = 0;

static Irq::Line aossLine = Irq::INVALID_LINE;
static Irq::Line ipccLine = Irq::INVALID_LINE;
static Irq::Line tsensUpLowLines[Peripherals::TSENS_INSTANCE_COUNT];
static Irq::Line tsensCriticalLines[Peripherals::TSENS_INSTANCE_COUNT];

struct DoorbellSinkSlot
{
    Peripherals::DoorbellSink sink;
    void* context;
};

static DoorbellSinkSlot doorbellSinks[Peripherals::DOORBELL_SINK_SLOTS] = {};
static Types::U32 doorbellSinkCount = 0;

static RegionRecord registeredRegions[MAX_REGIONS];
static Types::U32 registeredCount;
static bool registered;

static Types::U8 cmdDbBlob[SocMap::CMD_DB_SIZE];
static bool cmdDbSeeded;
static Types::U64 cmdDbBytesUsed;
static Types::U32 cmdDbEntryCount;

static const Types::U32 IPCC_KNOWN_IDS[Peripherals::IPCC_KNOWN_ID_COUNT] =
{
    0x00000000u,
    0x00020000u,
    0x00020002u,
    0x00030000u,
    0x00030002u,
    0x00060000u,
    0x00060002u,
    0x00100000u,
    0x00100001u,
    0x00170000u,
};

static const char* const CMD_DB_BCM_NODES[] =
{
    "ACV", "CE0", "CN0", "CN1", "CO0", "LP0", "MC0", "MM0", "MM1",
    "QUP0", "QUP1", "QUP2", "SH0", "SH1", "SN0", "SN1", "SN2", "SN3", "SN7",
    "MC4", "SH5",
};

static const char* const CMD_DB_ARC_NODES[] =
{
    "xo.lvl", "cx.lvl", "mx.lvl", "mmcx.lvl", "mxc.lvl", "nsp.lvl", "ebi.lvl",
    "lcx.lvl", "lmx.lvl", "gfx.lvl", "mss.lvl", "ddr.lvl", "IP0",
};

static const char* const CMD_DB_VRM_NODES[] =
{
    "ldob1", "ldob2", "ldob4", "ldob5", "ldob6", "ldob7", "ldob8",
    "ldob9", "ldob10", "ldob11", "ldob12", "ldob13", "ldob14",
    "ldob15", "ldob16", "ldob17", "bobb1", "bobb2", "ldoc1",
    "ldoc3", "ldod1", "smpe4", "smpe5", "ldoe1", "ldoe2",
    "ldoe3", "smpf4", "ldof1", "ldof2", "ldof3", "smpg1",
    "smpg2", "smpg3", "smpg4", "smpg5", "smpg6", "ldog1",
    "ldog2", "ldog3", "ldok1", "ldok2", "ldok3", "ldok4",
    "ldok5", "ldok6", "ldok7", "ldol3", "ldol4", "ldol5",
    "ldol6", "ldol7", "ldom1", "ldom2", "ldom3", "ldom4",
    "ldom5", "ldom6", "ldom7", "ldon1", "ldon2", "ldon3",
    "ldon4", "ldon5", "ldon6", "ldon7",
    "clka1", "clka2", "clka3", "clka4", "clka5", "clka6", "clka7", "clka8",
};

static const Types::U16 CMD_DB_ARC_LEVELS[Peripherals::CMD_DB_ARC_LEVEL_COUNT] =
{
    16, 48, 64, 96, 128, 192, 256, 320, 384, 416
};

static constexpr Types::U32 CMD_DB_BCM_COUNT = static_cast<Types::U32>(sizeof(CMD_DB_BCM_NODES) / sizeof(CMD_DB_BCM_NODES[0]));
static constexpr Types::U32 CMD_DB_ARC_COUNT = static_cast<Types::U32>(sizeof(CMD_DB_ARC_NODES) / sizeof(CMD_DB_ARC_NODES[0]));
static constexpr Types::U32 CMD_DB_VRM_COUNT = static_cast<Types::U32>(sizeof(CMD_DB_VRM_NODES) / sizeof(CMD_DB_VRM_NODES[0]));

static Types::U64 AccessWidth(Types::AccessSize size)
{
    const Types::U64 width = static_cast<Types::U64>(size);

    return width > 8ull ? 8ull : width;
}

static Types::U64 MaskToWidth(Types::U64 value, Types::U64 width)
{
    if (width >= 8ull) return value;

    return value & ((1ull << (width * 8ull)) - 1ull);
}

static Types::U32 NextRandomWord()
{
    Types::U32 word = 0;

    while (word == 0)
    {
        prngSeed ^= prngSeed >> 12;
        prngSeed ^= prngSeed << 25;
        prngSeed ^= prngSeed >> 27;
        word = static_cast<Types::U32>((prngSeed * PRNG_MULTIPLIER) >> 32);
    }

    return word;
}

static Types::U32 GuestRead32(Types::GuestPhys address)
{
    Types::Status status = Types::Status::Ok;
    const Types::U64 value = Memory::ReadPhys(address, Types::AccessSize::Word, status);

    if (!Types::IsOk(status)) return 0;

    return static_cast<Types::U32>(value);
}

static void GuestWrite32(Types::GuestPhys address, Types::U32 value)
{
    Types::Status status = Types::Status::Ok;
    Memory::WritePhys(address, value, Types::AccessSize::Word, status);
}

static bool GuestWrite32Changed(Types::GuestPhys address, Types::U32 value)
{
    if (GuestRead32(address) == value) return false;

    GuestWrite32(address, value);

    return true;
}

static void PutLittle(Types::U8* buffer, Types::U64 offset, Types::U64 value, Types::U32 bytes)
{
    for (Types::U32 index = 0; index < bytes; ++index)
    {
        buffer[offset + index] = static_cast<Types::U8>((value >> (index * 8u)) & 0xFFull);
    }
}

static Types::U64 GetLittle(const Types::U8* buffer, Types::U64 offset, Types::U32 bytes)
{
    Types::U64 value = 0;

    for (Types::U32 index = 0; index < bytes; ++index)
    {
        value |= static_cast<Types::U64>(buffer[offset + index]) << (index * 8u);
    }

    return value;
}

static Types::U64 QupRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    const QupBlock* block = static_cast<const QupBlock*>(context);
    const Types::U64 index = offset / 4ull;

    status = Types::Status::Ok;

    if (offset == Peripherals::QUP_HW_VERSION_OFFSET) return Peripherals::QUP_HW_VERSION_VALUE;
    if (index >= Peripherals::QUP_REG_WORDS) return 0;

    return MaskToWidth(block->regs[index], AccessWidth(size));
}

static void QupWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    QupBlock* block = static_cast<QupBlock*>(context);
    const Types::U64 index = offset / 4ull;

    status = Types::Status::Ok;

    if (index >= Peripherals::QUP_REG_WORDS) return;

    block->regs[index] = static_cast<Types::U32>(value);
}

static Types::U64 SecNocRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;

    if (offset >= SocMap::SEC_NOC_SIZE) return 0;

    return MaskToWidth(secNocRegs[offset / 4ull], AccessWidth(size));
}

static void SecNocWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;

    if (offset >= SocMap::SEC_NOC_SIZE) return;

    secNocRegs[offset / 4ull] = static_cast<Types::U32>(value);
}

static Types::U64 UfsPhyRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    const Types::U64 index = offset / 4ull;

    status = Types::Status::Ok;

    if (offset == Peripherals::UFS_PHY_PCS_READY_STATUS) return Peripherals::UFS_PHY_PCS_READY;
    if (index >= Peripherals::UFS_PHY_REG_WORDS) return 0;

    return MaskToWidth(ufsPhyRegs[index], AccessWidth(size));
}

static void UfsPhyWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    const Types::U64 index = offset / 4ull;

    status = Types::Status::Ok;

    if (index >= Peripherals::UFS_PHY_REG_WORDS) return;

    ufsPhyRegs[index] = static_cast<Types::U32>(value);

    if (offset != Peripherals::UFS_PHY_PHY_START) return;
    if ((value & 1ull) == 0) return;

    ufsPhyRegs[Peripherals::UFS_PHY_PCS_READY_STATUS / 4ull] = Peripherals::UFS_PHY_PCS_READY;
}

static Types::U64 PrngRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;

    if (offset == Peripherals::PRNG_DATA_OUT) return NextRandomWord();
    if (offset == Peripherals::PRNG_STATUS) return Peripherals::PRNG_STATUS_DATA_AVAIL;
    if (offset == Peripherals::PRNG_LFSR_CFG) return MaskToWidth(prngLfsrCfg, AccessWidth(size));
    if (offset == Peripherals::PRNG_CONFIG) return MaskToWidth(prngConfig, AccessWidth(size));

    return 0;
}

static void PrngWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;

    if (offset == Peripherals::PRNG_LFSR_CFG)
    {
        prngLfsrCfg = static_cast<Types::U32>(value);
        return;
    }

    if (offset == Peripherals::PRNG_CONFIG) prngConfig = static_cast<Types::U32>(value);
}

static Types::U64 HwspinlockRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    const Types::U64 lock = offset / Peripherals::HWSPINLOCK_STRIDE;

    status = Types::Status::Ok;

    if (lock >= Peripherals::HWSPINLOCK_NUM_LOCKS) return 0;

    return MaskToWidth(hwspinlockLocks[lock], AccessWidth(size));
}

static void HwspinlockWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    const Types::U64 lock = offset / Peripherals::HWSPINLOCK_STRIDE;
    const Types::U32 claim = static_cast<Types::U32>(value);

    status = Types::Status::Ok;

    if (lock >= Peripherals::HWSPINLOCK_NUM_LOCKS) return;
    if (claim != 0 && hwspinlockLocks[lock] != 0 && hwspinlockLocks[lock] != claim) return;

    hwspinlockLocks[lock] = claim;
}

static void AossKick()
{
    if (aossLine == Irq::INVALID_LINE) return;

    Irq::SetLevel(aossLine, false);
    Irq::Pulse(aossLine);
}

static Types::U64 AossRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    const Types::U64 width = AccessWidth(size);

    status = Types::Status::Ok;

    if (offset == Peripherals::AOSS_DESC_MAGIC) return Peripherals::QMP_MAGIC;
    if (offset == Peripherals::AOSS_DESC_VERSION) return Peripherals::QMP_VERSION;
    if (offset == Peripherals::AOSS_DESC_FEATURES) return 0;
    if (offset == Peripherals::AOSS_UCORE_LINK_STATE) return Peripherals::QMP_STATE_UP;
    if (offset == Peripherals::AOSS_UCORE_LINK_STATE_ACK) return MaskToWidth(aoss.ucoreLinkStateAck, width);
    if (offset == Peripherals::AOSS_UCORE_CH_STATE) return Peripherals::QMP_STATE_UP;
    if (offset == Peripherals::AOSS_UCORE_CH_STATE_ACK) return MaskToWidth(aoss.ucoreChStateAck, width);
    if (offset == Peripherals::AOSS_UCORE_MBOX_SIZE) return Peripherals::AOSS_MBOX_SIZE;
    if (offset == Peripherals::AOSS_UCORE_MBOX_OFFSET) return Peripherals::AOSS_MBOX_OFFSET;
    if (offset == Peripherals::AOSS_MCORE_LINK_STATE) return MaskToWidth(aoss.mcoreLinkState, width);
    if (offset == Peripherals::AOSS_MCORE_LINK_STATE_ACK) return MaskToWidth(aoss.mcoreLinkState, width);
    if (offset == Peripherals::AOSS_MCORE_CH_STATE) return MaskToWidth(aoss.mcoreChState, width);
    if (offset == Peripherals::AOSS_MCORE_CH_STATE_ACK) return MaskToWidth(aoss.mcoreChState, width);
    if (offset == Peripherals::AOSS_MCORE_MBOX_SIZE) return Peripherals::AOSS_MBOX_SIZE;
    if (offset == Peripherals::AOSS_MCORE_MBOX_OFFSET) return Peripherals::AOSS_MBOX_OFFSET + Peripherals::AOSS_MBOX_SIZE;

    if (offset >= Peripherals::AOSS_MBOX_OFFSET && offset < Peripherals::AOSS_MBOX_OFFSET + Peripherals::AOSS_MBOX_SIZE)
    {
        const Types::U64 index = offset - Peripherals::AOSS_MBOX_OFFSET;
        if (width > Peripherals::AOSS_MBOX_SIZE - index) return 0;

        return GetLittle(aoss.ucoreMbox, index, static_cast<Types::U32>(width));
    }

    if (offset >= Peripherals::AOSS_MBOX_OFFSET + Peripherals::AOSS_MBOX_SIZE
        && offset < Peripherals::AOSS_MBOX_OFFSET + Peripherals::AOSS_MBOX_SIZE * 2ull)
    {
        const Types::U64 index = offset - Peripherals::AOSS_MBOX_OFFSET - Peripherals::AOSS_MBOX_SIZE;
        if (width > Peripherals::AOSS_MBOX_SIZE - index) return 0;

        return GetLittle(aoss.mcoreMbox, index, static_cast<Types::U32>(width));
    }

    return 0;
}

static void AossWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    const Types::U64 width = AccessWidth(size);

    status = Types::Status::Ok;

    if (offset == Peripherals::AOSS_UCORE_LINK_STATE_ACK)
    {
        aoss.ucoreLinkStateAck = static_cast<Types::U32>(value);
        return;
    }

    if (offset == Peripherals::AOSS_UCORE_CH_STATE_ACK)
    {
        aoss.ucoreChStateAck = static_cast<Types::U32>(value);
        return;
    }

    if (offset == Peripherals::AOSS_MCORE_LINK_STATE)
    {
        aoss.mcoreLinkState = static_cast<Types::U32>(value);

        if (aoss.mcoreLinkState == Peripherals::QMP_STATE_UP) AossKick();

        return;
    }

    if (offset == Peripherals::AOSS_MCORE_CH_STATE)
    {
        aoss.mcoreChState = static_cast<Types::U32>(value);

        if (aoss.mcoreChState == Peripherals::QMP_STATE_UP) AossKick();

        return;
    }

    if (offset < Peripherals::AOSS_MBOX_OFFSET + Peripherals::AOSS_MBOX_SIZE) return;
    if (offset >= Peripherals::AOSS_MBOX_OFFSET + Peripherals::AOSS_MBOX_SIZE * 2ull) return;

    const Types::U64 index = offset - Peripherals::AOSS_MBOX_OFFSET - Peripherals::AOSS_MBOX_SIZE;
    if (width > Peripherals::AOSS_MBOX_SIZE - index) return;

    PutLittle(aoss.mcoreMbox, index, value, static_cast<Types::U32>(width));

    if (index != 0) return;

    std::memset(aoss.ucoreMbox, 0, sizeof(aoss.ucoreMbox));
    std::memset(aoss.mcoreMbox, 0, sizeof(aoss.mcoreMbox));
    AossKick();
}

static void IpccUpdateIrq()
{
    if (ipccLine == Irq::INVALID_LINE) return;

    Irq::SetLevel(ipccLine, ipcc.pendingCount > 0);
}

static void IpccRaisePending(Types::U32 packedId)
{
    for (Types::U32 index = 0; index < ipcc.pendingCount; ++index)
    {
        if (ipcc.pending[index] != packedId) continue;

        IpccUpdateIrq();
        return;
    }

    if (ipcc.pendingCount == Peripherals::IPCC_PENDING_MAX)
    {
        LOG_WARN(Log::Category::Device, "ipcc: doorbell queue full, dropping 0x%08x", packedId);
        return;
    }

    ipcc.pending[ipcc.pendingCount] = packedId;
    ipcc.pendingCount = ipcc.pendingCount + 1;

    IpccUpdateIrq();
}

static void IpccDropPending(Types::U32 index)
{
    for (Types::U32 slot = index; slot + 1 < ipcc.pendingCount; ++slot)
    {
        ipcc.pending[slot] = ipcc.pending[slot + 1];
    }

    ipcc.pendingCount = ipcc.pendingCount - 1;
}

static bool TmeRemoteStep()
{
    const Types::GuestPhys descriptor = Peripherals::TmeDescriptorAddress();

    if (GuestRead32(descriptor) != Peripherals::QMP_MAGIC)
    {
        LOG_WARN(Log::Category::Device, "ipcc: TME QMP descriptor magic missing at 0x%llx",
                 static_cast<unsigned long long>(descriptor));
        return false;
    }

    bool progress = false;

    if (GuestWrite32Changed(descriptor + Peripherals::AOSS_MCORE_LINK_STATE_ACK, Peripherals::QMP_STATE_UP)) progress = true;

    if (GuestRead32(descriptor + Peripherals::AOSS_MCORE_CH_STATE) == Peripherals::QMP_STATE_UP)
    {
        if (GuestWrite32Changed(descriptor + Peripherals::AOSS_MCORE_CH_STATE_ACK, Peripherals::QMP_STATE_UP)) progress = true;
        if (GuestWrite32Changed(descriptor + Peripherals::AOSS_UCORE_CH_STATE, Peripherals::QMP_STATE_UP)) progress = true;
    }

    const Types::U32 requestSize = GuestRead32(descriptor + Peripherals::TME_MCORE_MBOX_OFFSET);
    if (requestSize == 0) return progress;
    if (requestSize >= Peripherals::TME_MBOX_SIZE - 4ull) return progress;

    Types::U8 buffer[Peripherals::TME_ECHO_LIMIT];
    const Types::U32 copied = requestSize < Peripherals::TME_ECHO_LIMIT ? requestSize : Peripherals::TME_ECHO_LIMIT;

    if (!Types::IsOk(Memory::ReadBlock(descriptor + Peripherals::TME_MCORE_MBOX_OFFSET + 4ull, buffer, copied))) return progress;
    if (!Types::IsOk(Memory::WriteBlock(descriptor + Peripherals::TME_UCORE_MBOX_OFFSET + 4ull, buffer, copied))) return progress;

    GuestWrite32(descriptor + Peripherals::TME_UCORE_MBOX_OFFSET, copied);
    GuestWrite32(descriptor + Peripherals::TME_MCORE_MBOX_OFFSET, 0);

    return true;
}

static Types::U64 IpccRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;

    if (offset != Peripherals::IPCC_RECV_ID) return 0;
    if (ipcc.pendingCount == 0) return MaskToWidth(Peripherals::IPCC_NO_PENDING, AccessWidth(size));

    return MaskToWidth(ipcc.pending[0], AccessWidth(size));
}

static void IpccWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;

    if (offset == Peripherals::IPCC_SEND_ID)
    {
        const Types::U32 packedId = static_cast<Types::U32>(value);
        const Types::U32 clientId = packedId >> Peripherals::IPCC_CLIENT_SHIFT;
        const Types::U32 signalId = packedId & Peripherals::IPCC_SIGNAL_MASK;

        if (clientId == Peripherals::IPCC_CLIENT_TME && signalId == Peripherals::IPCC_SIGNAL_GLINK_QMP)
        {
            if (TmeRemoteStep()) IpccRaisePending(packedId);
        }

        if (!Peripherals::IpccIdIsKnown(packedId))
        {
            LOG_WARN(Log::Category::Device, "ipcc: doorbell for unmapped client %u signal %u (packed 0x%08x)",
                     clientId, signalId, packedId);
        }

        for (Types::U32 index = 0; index < doorbellSinkCount; ++index)
        {
            if (!doorbellSinks[index].sink) continue;

            doorbellSinks[index].sink(doorbellSinks[index].context, clientId, signalId);
        }

        return;
    }

    if (offset == Peripherals::IPCC_RECV_SIGNAL_ENABLE) return;
    if (offset == Peripherals::IPCC_RECV_SIGNAL_DISABLE) return;

    if (offset == Peripherals::IPCC_RECV_SIGNAL_CLEAR)
    {
        for (Types::U32 index = 0; index < ipcc.pendingCount; ++index)
        {
            if (ipcc.pending[index] != static_cast<Types::U32>(value)) continue;

            IpccDropPending(index);
            break;
        }

        IpccUpdateIrq();
        return;
    }

    if (offset != Peripherals::IPCC_CLIENT_CLEAR) return;

    Types::U32 index = 0;
    while (index < ipcc.pendingCount)
    {
        if ((ipcc.pending[index] >> Peripherals::IPCC_CLIENT_SHIFT) == static_cast<Types::U32>(value))
        {
            IpccDropPending(index);
            continue;
        }

        ++index;
    }

    IpccUpdateIrq();
}

static Types::U64 TsensSrotRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    const TsensBlock* block = static_cast<const TsensBlock*>(context);

    status = Types::Status::Ok;

    if (offset == Peripherals::TSENS_SROT_HW_VER)
    {
        return static_cast<Types::U64>(Peripherals::TSENS_VERSION_MAJOR) << Peripherals::TSENS_HW_VER_MAJOR_SHIFT;
    }

    if (offset == Peripherals::TSENS_SROT_CTRL) return MaskToWidth(block->srotCtrl, AccessWidth(size));

    return 0;
}

static void TsensSrotWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    TsensBlock* block = static_cast<TsensBlock*>(context);

    status = Types::Status::Ok;

    if (offset != Peripherals::TSENS_SROT_CTRL) return;

    block->srotCtrl = static_cast<Types::U32>(value) & ~Peripherals::TSENS_SROT_SW_RESET;
    block->srotCtrl |= Peripherals::TSENS_SROT_ENABLE;
}

static Types::U64 TsensTmRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    const TsensBlock* block = static_cast<const TsensBlock*>(context);
    const Types::U64 width = AccessWidth(size);
    const Types::U64 span = static_cast<Types::U64>(Peripherals::TSENS_MAX_SENSORS) * 4ull;

    status = Types::Status::Ok;

    if (offset == Peripherals::TSENS_TM_INT_EN) return MaskToWidth(block->intEnable, width);
    if (offset == Peripherals::TSENS_TM_UPLOW_INT_STATUS) return MaskToWidth(block->upLowStatus, width);
    if (offset == Peripherals::TSENS_TM_UPLOW_INT_MASK) return MaskToWidth(block->upLowMask, width);
    if (offset == Peripherals::TSENS_TM_CRIT_INT_STATUS) return MaskToWidth(block->criticalStatus, width);
    if (offset == Peripherals::TSENS_TM_CRIT_INT_MASK) return MaskToWidth(block->criticalMask, width);
    if (offset == Peripherals::TSENS_TM_TRDY) return Peripherals::TSENS_TRDY_READY;

    if (offset >= Peripherals::TSENS_TM_SENSOR_STATUS && offset < Peripherals::TSENS_TM_SENSOR_STATUS + span)
    {
        const Types::U64 sensor = (offset - Peripherals::TSENS_TM_SENSOR_STATUS) / 4ull;
        if (sensor >= block->sensorCount) return 0;

        const Types::U32 temperature = static_cast<Types::U32>(block->sensorDecic[sensor]) & Peripherals::TSENS_SN_TEMP_MASK;

        return MaskToWidth(Peripherals::TSENS_SN_VALID | temperature, width);
    }

    if (offset >= Peripherals::TSENS_TM_UPLOW_THRESHOLD && offset < Peripherals::TSENS_TM_UPLOW_THRESHOLD + span)
    {
        const Types::U64 sensor = (offset - Peripherals::TSENS_TM_UPLOW_THRESHOLD) / 4ull;
        if (sensor >= block->sensorCount) return 0;

        return MaskToWidth(block->upLowThreshold[sensor], width);
    }

    if (offset >= Peripherals::TSENS_TM_CRIT_THRESHOLD && offset < Peripherals::TSENS_TM_CRIT_THRESHOLD + span)
    {
        const Types::U64 sensor = (offset - Peripherals::TSENS_TM_CRIT_THRESHOLD) / 4ull;
        if (sensor >= block->sensorCount) return 0;

        return MaskToWidth(block->criticalThreshold[sensor], width);
    }

    return 0;
}

static void TsensTmWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    TsensBlock* block = static_cast<TsensBlock*>(context);
    const Types::U64 span = static_cast<Types::U64>(Peripherals::TSENS_MAX_SENSORS) * 4ull;
    const Types::U32 word = static_cast<Types::U32>(value);

    status = Types::Status::Ok;

    if (offset == Peripherals::TSENS_TM_INT_EN)
    {
        block->intEnable = word;
        return;
    }

    if (offset == Peripherals::TSENS_TM_UPLOW_INT_CLEAR)
    {
        block->upLowStatus &= ~word;
        return;
    }

    if (offset == Peripherals::TSENS_TM_UPLOW_INT_MASK)
    {
        block->upLowMask = word;
        return;
    }

    if (offset == Peripherals::TSENS_TM_CRIT_INT_CLEAR)
    {
        block->criticalStatus &= ~word;
        return;
    }

    if (offset == Peripherals::TSENS_TM_CRIT_INT_MASK)
    {
        block->criticalMask = word;
        return;
    }

    if (offset >= Peripherals::TSENS_TM_UPLOW_THRESHOLD && offset < Peripherals::TSENS_TM_UPLOW_THRESHOLD + span)
    {
        const Types::U64 sensor = (offset - Peripherals::TSENS_TM_UPLOW_THRESHOLD) / 4ull;
        if (sensor >= block->sensorCount) return;

        block->upLowThreshold[sensor] = word;
        return;
    }

    if (offset < Peripherals::TSENS_TM_CRIT_THRESHOLD) return;
    if (offset >= Peripherals::TSENS_TM_CRIT_THRESHOLD + span) return;

    const Types::U64 sensor = (offset - Peripherals::TSENS_TM_CRIT_THRESHOLD) / 4ull;
    if (sensor >= block->sensorCount) return;

    block->criticalThreshold[sensor] = word;
}

static Peripherals::LlccRegister* FindBroadcastRegister(Types::U64 offset, bool create)
{
    for (Types::U32 index = 0; index < llccBroadcastCount; ++index)
    {
        if (llccBroadcast[index].offset == offset) return &llccBroadcast[index];
    }

    if (!create || llccBroadcastCount >= Peripherals::LLCC_BROADCAST_STORE_SLOTS) return nullptr;

    Peripherals::LlccRegister& entry = llccBroadcast[llccBroadcastCount];
    entry.offset = static_cast<Types::U32>(offset);
    entry.value = 0;
    llccBroadcastCount = llccBroadcastCount + 1;

    return &entry;
}

static Types::U32 BroadcastValue(Types::U64 offset)
{
    const Peripherals::LlccRegister* entry = FindBroadcastRegister(offset, false);
    Types::U32 value = entry != nullptr ? entry->value : 0;

    for (Types::U32 index = 0; index < Peripherals::LLCC_STATUS_RULE_COUNT; ++index)
    {
        const Peripherals::LlccStatusRule& rule = Peripherals::LLCC_STATUS_RULES[index];
        if (rule.offset == offset) value = (value | rule.set) & ~rule.clear;
    }

    return value;
}

static bool IsSliceRegister(Types::U64 offset)
{
    const Types::U64 slice = offset / Peripherals::LLCC_SLICE_STRIDE;
    const Types::U64 reg = offset % Peripherals::LLCC_SLICE_STRIDE;

    return slice < Peripherals::LLCC_SLICE_COUNT && (reg == Peripherals::LLCC_ACT_CTRL || reg == Peripherals::LLCC_STATUS);
}

static void ActivateLcpRegion(Types::U64 offset, Types::U32 value)
{
    if (offset < Peripherals::LLCC_LCP_FIRST || offset > Peripherals::LLCC_LCP_LAST) return;
    if ((offset & Peripherals::LLCC_LCP_REGION_MASK) != Peripherals::LLCC_LCP_ACTIVATE || (value & 1u) == 0) return;

    const Types::U64 statusOffset = offset - Peripherals::LLCC_LCP_ACTIVATE + Peripherals::LLCC_LCP_STATUS;

    for (Types::U32 bank = 0; bank < Peripherals::LLCC_BANK_COUNT; ++bank)
    {
        const Types::GuestPhys address = SocMap::LLCC_BASE_BASE + bank * Peripherals::LLCC_BANK_STRIDE + statusOffset;
        Types::Status status = Types::Status::Ok;
        const Types::U64 current = Mmio::Read(address, Types::AccessSize::Word, status);

        if (Types::IsOk(status)) Mmio::Write(address, current | Peripherals::LLCC_LCP_DONE, Types::AccessSize::Word, status);
    }
}

static Types::U64 LlccRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;

    const Types::U64 slice = offset / Peripherals::LLCC_SLICE_STRIDE;
    const Types::U64 reg = offset % Peripherals::LLCC_SLICE_STRIDE;

    if (slice < Peripherals::LLCC_SLICE_COUNT && reg == Peripherals::LLCC_STATUS) return llccStatus[slice];
    if (IsSliceRegister(offset)) return 0;

    return BroadcastValue(offset);
}

static Types::U64 LlccAndRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    return LlccRead(context, offset, size, status);
}

static void LlccAndWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;
}

static void LlccWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;

    const Types::U64 slice = offset / Peripherals::LLCC_SLICE_STRIDE;
    const Types::U64 reg = offset % Peripherals::LLCC_SLICE_STRIDE;

    if (!IsSliceRegister(offset))
    {
        Peripherals::LlccRegister* entry = FindBroadcastRegister(offset, true);
        if (entry != nullptr) entry->value = static_cast<Types::U32>(value);

        ActivateLcpRegion(offset, static_cast<Types::U32>(value));

        return;
    }

    if (reg != Peripherals::LLCC_ACT_CTRL) return;
    if ((value & Peripherals::LLCC_ACT_TRIGGER) == 0) return;

    const Types::U32 opcode = static_cast<Types::U32>(value >> Peripherals::LLCC_OPCODE_SHIFT) & Peripherals::LLCC_OPCODE_MASK;

    if (opcode == Peripherals::LLCC_OPCODE_ACTIVATE)
        llccStatus[slice] = Peripherals::LLCC_STATUS_ACTIVE | Peripherals::LLCC_STATUS_ACT_COMPLETE;
    if (opcode == Peripherals::LLCC_OPCODE_DEACTIVATE)
        llccStatus[slice] = Peripherals::LLCC_STATUS_DEACTIVE | Peripherals::LLCC_STATUS_ACT_COMPLETE;
}

static Types::U64 SleepCounterRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;

    if (offset != 0) return 0;

    const Types::U64 nanos = Clock::GuestNanos();
    const Types::U64 seconds = nanos / Peripherals::NANOS_PER_SECOND;
    const Types::U64 remainder = nanos % Peripherals::NANOS_PER_SECOND;
    const Types::U64 ticks = seconds * SocMap::SLEEP_COUNTER_HZ + (remainder * SocMap::SLEEP_COUNTER_HZ) / Peripherals::NANOS_PER_SECOND;

    return ticks & 0xFFFFFFFFull;
}

static void SleepCounterWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;
}

static Types::Status AddRegion(const char* name, Types::GuestPhys base, Types::U64 size, Mmio::ReadHandler read,
                               Mmio::WriteHandler write, void* context)
{
    if (registeredCount >= MAX_REGIONS) return Types::Status::OutOfMemory;

    Mmio::Region region;
    region.base = base;
    region.size = size;
    region.read = read;
    region.write = write;
    region.context = context;
    region.name = name;

    const Types::Status status = Mmio::Register(region);
    if (!Types::IsOk(status))
    {
        LOG_ERROR(Log::Category::Device, "peripherals: %s registration failed (%s)", name, Types::StatusName(status));
        return status;
    }

    registeredRegions[registeredCount].name = name;
    registeredRegions[registeredCount].base = base;
    registeredRegions[registeredCount].size = size;
    registeredCount = registeredCount + 1;

    return Types::Status::Ok;
}

static Types::U64 BuildCmdDbEntry(Types::U64 entryOffset, const char* id, Types::U32 address, Types::U32 length,
                                  Types::U32 dataOffset)
{
    const Types::U64 nameLength = std::strlen(id);

    std::memset(cmdDbBlob + entryOffset, 0, 8);
    std::memcpy(cmdDbBlob + entryOffset, id, nameLength > 8ull ? 8ull : nameLength);

    PutLittle(cmdDbBlob, entryOffset + 8ull, 0, 4);
    PutLittle(cmdDbBlob, entryOffset + 12ull, 0, 4);
    PutLittle(cmdDbBlob, entryOffset + 16ull, address, 4);
    PutLittle(cmdDbBlob, entryOffset + 20ull, length, 2);
    PutLittle(cmdDbBlob, entryOffset + 22ull, dataOffset, 2);

    return entryOffset + Peripherals::CMD_DB_ENTRY_SIZE;
}

static void BuildCmdDbSection(Types::U32 slaveId, Types::U32 slot, Types::U64 headerOffset, Types::U64 dataOffset,
                              Types::U32 count)
{
    const Types::U64 base = Peripherals::CMD_DB_RSC_HDR_OFFSET + static_cast<Types::U64>(slot) * Peripherals::CMD_DB_RSC_HDR_SIZE;

    PutLittle(cmdDbBlob, base + 0ull, slaveId, 2);
    PutLittle(cmdDbBlob, base + 2ull, headerOffset - Peripherals::CMD_DB_DATA_OFFSET, 2);
    PutLittle(cmdDbBlob, base + 4ull, dataOffset - Peripherals::CMD_DB_DATA_OFFSET, 2);
    PutLittle(cmdDbBlob, base + 6ull, count, 2);
    PutLittle(cmdDbBlob, base + 8ull, 0, 2);
}

static void BuildCmdDb()
{
    std::memset(cmdDbBlob, 0, sizeof(cmdDbBlob));

    PutLittle(cmdDbBlob, 0ull, Peripherals::CMD_DB_VERSION, 4);
    PutLittle(cmdDbBlob, 4ull, Peripherals::CMD_DB_MAGIC, 4);

    const Types::U32 totalEntries = CMD_DB_BCM_COUNT + CMD_DB_ARC_COUNT + CMD_DB_VRM_COUNT;
    const Types::U32 arcBytes = Peripherals::CMD_DB_ARC_LEVEL_COUNT * 2u;

    Types::U64 entryOffset = Peripherals::CMD_DB_DATA_OFFSET;
    Types::U64 headerOffset = entryOffset;
    Types::U64 dataOffset = entryOffset + static_cast<Types::U64>(totalEntries) * Peripherals::CMD_DB_ENTRY_SIZE
                          + Peripherals::CMD_DB_SECTION_PAD;

    BuildCmdDbSection(Peripherals::CMD_DB_HW_BCM, 0, headerOffset, dataOffset, CMD_DB_BCM_COUNT);

    for (Types::U32 index = 0; index < CMD_DB_BCM_COUNT; ++index)
    {
        const Types::U32 address = (Peripherals::CMD_DB_HW_BCM << 16) | (index * 4u);
        const Types::U32 auxOffset = index * Peripherals::CMD_DB_BCM_AUX_SIZE;

        entryOffset = BuildCmdDbEntry(entryOffset, CMD_DB_BCM_NODES[index], address, Peripherals::CMD_DB_BCM_AUX_SIZE,
                                      auxOffset);

        PutLittle(cmdDbBlob, dataOffset + auxOffset + 0ull, 1000ull * (index + 1u), 4);
        PutLittle(cmdDbBlob, dataOffset + auxOffset + 4ull, 16ull, 2);
        PutLittle(cmdDbBlob, dataOffset + auxOffset + 6ull, index, 1);
        PutLittle(cmdDbBlob, dataOffset + auxOffset + 7ull, 0ull, 1);
    }

    headerOffset = entryOffset;
    dataOffset = dataOffset + static_cast<Types::U64>(CMD_DB_BCM_COUNT) * Peripherals::CMD_DB_BCM_AUX_SIZE
               + Peripherals::CMD_DB_SECTION_PAD;

    BuildCmdDbSection(Peripherals::CMD_DB_HW_ARC, 1, headerOffset, dataOffset, CMD_DB_ARC_COUNT);

    for (Types::U32 index = 0; index < CMD_DB_ARC_COUNT; ++index)
    {
        const Types::U32 address = (Peripherals::CMD_DB_HW_ARC << 16) | (index * 4u);
        const Types::U32 levelOffset = index * arcBytes;

        entryOffset = BuildCmdDbEntry(entryOffset, CMD_DB_ARC_NODES[index], address, arcBytes, levelOffset);

        for (Types::U32 level = 0; level < Peripherals::CMD_DB_ARC_LEVEL_COUNT; ++level)
        {
            PutLittle(cmdDbBlob, dataOffset + levelOffset + level * 2ull, CMD_DB_ARC_LEVELS[level], 2);
        }
    }

    headerOffset = entryOffset;
    dataOffset = dataOffset + static_cast<Types::U64>(CMD_DB_ARC_COUNT) * arcBytes + Peripherals::CMD_DB_SECTION_PAD;

    BuildCmdDbSection(Peripherals::CMD_DB_HW_VRM, 2, headerOffset, dataOffset, CMD_DB_VRM_COUNT);

    for (Types::U32 index = 0; index < CMD_DB_VRM_COUNT; ++index)
    {
        const Types::U32 address = (Peripherals::CMD_DB_HW_VRM << 16) | (index * 0x10u);

        entryOffset = BuildCmdDbEntry(entryOffset, CMD_DB_VRM_NODES[index], address, 0, 0);
    }

    cmdDbEntryCount = totalEntries;
    cmdDbBytesUsed = dataOffset;
}

static Types::Status SeedCmdDb()
{
    cmdDbSeeded = false;

    if (BootChain::Enabled()) return Types::Status::Ok;

    if (!Memory::IsRam(SocMap::CMD_DB_BASE))
    {
        LOG_WARN(Log::Category::Device, "peripherals: cmd-db carve-out is not backed by ram, blob not seeded");
        return Types::Status::Ok;
    }

    BuildCmdDb();

    const Types::Status status = Memory::WriteBlock(SocMap::CMD_DB_BASE, cmdDbBlob, sizeof(cmdDbBlob));
    if (!Types::IsOk(status))
    {
        LOG_ERROR(Log::Category::Device, "peripherals: cmd-db seed failed (%s)", Types::StatusName(status));
        return status;
    }

    cmdDbSeeded = true;

    LOG_INFO(Log::Category::Device, "peripherals: cmd-db seeded at 0x%llx with %u entries, %llu bytes used",
             static_cast<unsigned long long>(SocMap::CMD_DB_BASE), cmdDbEntryCount,
             static_cast<unsigned long long>(cmdDbBytesUsed));

    return Types::Status::Ok;
}

static void ResetState()
{
    std::memset(qupBlocks, 0, sizeof(qupBlocks));
    std::memset(ufsPhyRegs, 0, sizeof(ufsPhyRegs));
    std::memset(secNocRegs, 0, sizeof(secNocRegs));
    std::memset(hwspinlockLocks, 0, sizeof(hwspinlockLocks));
    std::memset(&aoss, 0, sizeof(aoss));
    std::memset(&ipcc, 0, sizeof(ipcc));

    ufsPhyRegs[Peripherals::UFS_PHY_PCS_READY_STATUS / 4ull] = Peripherals::UFS_PHY_PCS_READY;

    prngConfig = Peripherals::PRNG_CONFIG_HW_ENABLE;
    prngLfsrCfg = Peripherals::PRNG_LFSR_CFG_CLOCKS;
    prngSeed = PRNG_SEED_INITIAL;

    const Types::U32 sensorCounts[Peripherals::TSENS_INSTANCE_COUNT] =
    {
        SocMap::TSENS0_SENSORS,
        SocMap::TSENS1_SENSORS,
        SocMap::TSENS2_SENSORS,
    };

    for (Types::U32 instance = 0; instance < Peripherals::TSENS_INSTANCE_COUNT; ++instance)
    {
        TsensBlock& block = tsensBlocks[instance];

        std::memset(&block, 0, sizeof(block));

        block.sensorCount = sensorCounts[instance];
        block.srotCtrl = Peripherals::TSENS_SROT_ENABLE;

        for (Types::U32 sensor = 0; sensor < Peripherals::TSENS_MAX_SENSORS; ++sensor)
        {
            block.sensorDecic[sensor] = Peripherals::TSENS_DEFAULT_DECIC;
        }
    }
}

Types::Status Peripherals::RegisterAll()
{
    if (registered) return Types::Status::Ok;

    ResetState();

    registeredCount = 0;

    aossLine = Irq::Allocate(Gic::SPI_BASE + static_cast<Types::U32>(SocMap::AOSS_QMP_IRQ), "aoss-qmp");
    ipccLine = Irq::Allocate(Gic::SPI_BASE + static_cast<Types::U32>(SocMap::IPCC_IRQ), "ipcc");

    const Types::U32 upLowIrqs[Peripherals::TSENS_INSTANCE_COUNT] =
    {
        static_cast<Types::U32>(SocMap::TSENS0_TM_IRQ),
        static_cast<Types::U32>(SocMap::TSENS1_TM_IRQ),
        static_cast<Types::U32>(SocMap::TSENS2_TM_IRQ),
    };

    const Types::U32 criticalIrqs[Peripherals::TSENS_INSTANCE_COUNT] =
    {
        static_cast<Types::U32>(SocMap::TSENS0_CRIT_IRQ),
        static_cast<Types::U32>(SocMap::TSENS1_CRIT_IRQ),
        static_cast<Types::U32>(SocMap::TSENS2_CRIT_IRQ),
    };

    static const char* const TSENS_UPLOW_NAMES[Peripherals::TSENS_INSTANCE_COUNT] =
    {
        "tsens0-uplow", "tsens1-uplow", "tsens2-uplow"
    };

    static const char* const TSENS_CRIT_NAMES[Peripherals::TSENS_INSTANCE_COUNT] =
    {
        "tsens0-critical", "tsens1-critical", "tsens2-critical"
    };

    for (Types::U32 instance = 0; instance < Peripherals::TSENS_INSTANCE_COUNT; ++instance)
    {
        tsensUpLowLines[instance] = Irq::Allocate(Gic::SPI_BASE + upLowIrqs[instance], TSENS_UPLOW_NAMES[instance]);
        tsensCriticalLines[instance] = Irq::Allocate(Gic::SPI_BASE + criticalIrqs[instance], TSENS_CRIT_NAMES[instance]);
    }

    static const char* const QUP_NAMES[Peripherals::QUP_INSTANCE_COUNT] =
    {
        "qupv3-1-wrapper", "qupv3-2-wrapper", "qupv3-0-i2c-hub-wrapper"
    };

    const Types::GuestPhys qupBases[Peripherals::QUP_INSTANCE_COUNT] =
    {
        SocMap::QUPV3_1_WRAPPER_BASE,
        SocMap::QUPV3_2_WRAPPER_BASE,
        SocMap::QUPV3_0_I2C_HUB_WRAPPER_BASE,
    };

    const Types::U64 qupSizes[Peripherals::QUP_INSTANCE_COUNT] =
    {
        SocMap::QUPV3_1_WRAPPER_SIZE,
        SocMap::QUPV3_2_WRAPPER_SIZE,
        SocMap::QUPV3_0_I2C_HUB_WRAPPER_SIZE,
    };

    for (Types::U32 instance = 0; instance < Peripherals::QUP_INSTANCE_COUNT; ++instance)
    {
        const Types::Status status = AddRegion(QUP_NAMES[instance], qupBases[instance], qupSizes[instance], QupRead,
                                               QupWrite, &qupBlocks[instance]);
        if (!Types::IsOk(status)) return status;
    }

    Types::Status status = AddRegion("ufs-phy", SocMap::UFS_PHY_BASE, SocMap::UFS_PHY_SIZE, UfsPhyRead, UfsPhyWrite, nullptr);
    if (!Types::IsOk(status)) return status;

    status = AddRegion("prng", SocMap::PRNG_BASE, SocMap::PRNG_SIZE, PrngRead, PrngWrite, nullptr);
    if (!Types::IsOk(status)) return status;

    status = AddRegion("sec-noc", SocMap::SEC_NOC_BASE, SocMap::SEC_NOC_SIZE, SecNocRead, SecNocWrite, nullptr);
    if (!Types::IsOk(status)) return status;

    status = AddRegion("sec-prng", SocMap::SEC_PRNG_BASE, SocMap::SEC_PRNG_SIZE, PrngRead, PrngWrite, nullptr);
    if (!Types::IsOk(status)) return status;

    status = AddRegion("hwspinlock", SocMap::HWSPINLOCK_BASE, SocMap::HWSPINLOCK_SIZE, HwspinlockRead, HwspinlockWrite,
                       nullptr);
    if (!Types::IsOk(status)) return status;

    status = AddRegion("aoss-qmp", SocMap::AOSS_QMP_BASE, SocMap::AOSS_QMP_SIZE, AossRead, AossWrite, nullptr);
    if (!Types::IsOk(status)) return status;

    status = AddRegion("ipcc", SocMap::IPCC_BASE, SocMap::IPCC_SIZE, IpccRead, IpccWrite, nullptr);
    if (!Types::IsOk(status)) return status;

    std::memset(llccStatus, 0, sizeof(llccStatus));
    std::memset(llccBroadcast, 0, sizeof(llccBroadcast));
    llccBroadcastCount = 0;
    status = AddRegion("llcc-broadcast", SocMap::LLCC_BROADCAST_BASE, SocMap::LLCC_BROADCAST_SIZE, LlccRead, LlccWrite, nullptr);
    if (!Types::IsOk(status)) return status;

    status = AddRegion("llcc-broadcast-and", SocMap::LLCC_BROADCAST_AND_BASE, SocMap::LLCC_BROADCAST_AND_SIZE, LlccAndRead, LlccAndWrite, nullptr);
    if (!Types::IsOk(status)) return status;

    status = AddRegion("sleep-counter", SocMap::SLEEP_COUNTER_BASE, SocMap::SLEEP_COUNTER_SIZE, SleepCounterRead, SleepCounterWrite, nullptr);
    if (!Types::IsOk(status)) return status;

    static const char* const TSENS_TM_NAMES[Peripherals::TSENS_INSTANCE_COUNT] =
    {
        "tsens0-tm", "tsens1-tm", "tsens2-tm"
    };

    static const char* const TSENS_SROT_NAMES[Peripherals::TSENS_INSTANCE_COUNT] =
    {
        "tsens0-srot", "tsens1-srot", "tsens2-srot"
    };

    const Types::GuestPhys tmBases[Peripherals::TSENS_INSTANCE_COUNT] =
    {
        SocMap::TSENS0_TM_BASE, SocMap::TSENS1_TM_BASE, SocMap::TSENS2_TM_BASE
    };

    const Types::U64 tmSizes[Peripherals::TSENS_INSTANCE_COUNT] =
    {
        SocMap::TSENS0_TM_SIZE, SocMap::TSENS1_TM_SIZE, SocMap::TSENS2_TM_SIZE
    };

    const Types::GuestPhys srotBases[Peripherals::TSENS_INSTANCE_COUNT] =
    {
        SocMap::TSENS0_SROT_BASE, SocMap::TSENS1_SROT_BASE, SocMap::TSENS2_SROT_BASE
    };

    const Types::U64 srotSizes[Peripherals::TSENS_INSTANCE_COUNT] =
    {
        SocMap::TSENS0_SROT_SIZE, SocMap::TSENS1_SROT_SIZE, SocMap::TSENS2_SROT_SIZE
    };

    for (Types::U32 instance = 0; instance < Peripherals::TSENS_INSTANCE_COUNT; ++instance)
    {
        status = AddRegion(TSENS_TM_NAMES[instance], tmBases[instance], tmSizes[instance], TsensTmRead, TsensTmWrite,
                           &tsensBlocks[instance]);
        if (!Types::IsOk(status)) return status;

        status = AddRegion(TSENS_SROT_NAMES[instance], srotBases[instance], srotSizes[instance], TsensSrotRead,
                           TsensSrotWrite, &tsensBlocks[instance]);
        if (!Types::IsOk(status)) return status;
    }

    status = SeedCmdDb();
    if (!Types::IsOk(status)) return status;

    registered = true;

    LOG_INFO(Log::Category::Device, "peripherals: %u regions registered", registeredCount);

    return Types::Status::Ok;
}

void Peripherals::Shutdown()
{
    ResetState();

    registeredCount = 0;
    registered = false;
    cmdDbSeeded = false;
    cmdDbBytesUsed = 0;
    cmdDbEntryCount = 0;

    for (Types::U32 index = 0; index < Peripherals::DOORBELL_SINK_SLOTS; ++index) doorbellSinks[index] = {};

    doorbellSinkCount = 0;

    aossLine = Irq::INVALID_LINE;
    ipccLine = Irq::INVALID_LINE;

    for (Types::U32 instance = 0; instance < Peripherals::TSENS_INSTANCE_COUNT; ++instance)
    {
        tsensUpLowLines[instance] = Irq::INVALID_LINE;
        tsensCriticalLines[instance] = Irq::INVALID_LINE;
    }
}

Types::U32 Peripherals::RegionCount()
{
    return registeredCount;
}

const char* Peripherals::RegionName(Types::U32 index)
{
    if (index >= registeredCount) return nullptr;

    return registeredRegions[index].name;
}

bool Peripherals::RegionExtent(Types::U32 index, Types::GuestPhys& base, Types::U64& size)
{
    if (index >= registeredCount) return false;

    base = registeredRegions[index].base;
    size = registeredRegions[index].size;

    return true;
}

Irq::Line Peripherals::AossInterruptLine()
{
    return aossLine;
}

Irq::Line Peripherals::IpccInterruptLine()
{
    return ipccLine;
}

Irq::Line Peripherals::TsensUpperLowerLine(Types::U32 instance)
{
    if (instance >= Peripherals::TSENS_INSTANCE_COUNT) return Irq::INVALID_LINE;

    return tsensUpLowLines[instance];
}

Irq::Line Peripherals::TsensCriticalLine(Types::U32 instance)
{
    if (instance >= Peripherals::TSENS_INSTANCE_COUNT) return Irq::INVALID_LINE;

    return tsensCriticalLines[instance];
}

Types::Status Peripherals::AddDoorbellSink(Peripherals::DoorbellSink sink, void* context)
{
    if (!sink) return Types::Status::InvalidArgument;

    for (Types::U32 index = 0; index < doorbellSinkCount; ++index)
    {
        if (doorbellSinks[index].sink == sink && doorbellSinks[index].context == context) return Types::Status::Ok;
    }

    if (doorbellSinkCount >= Peripherals::DOORBELL_SINK_SLOTS)
    {
        LOG_ERROR(Log::Category::Device, "ipcc: no free doorbell sink slot, %u subscribers already registered",
                  doorbellSinkCount);

        return Types::Status::OutOfMemory;
    }

    doorbellSinks[doorbellSinkCount].sink = sink;
    doorbellSinks[doorbellSinkCount].context = context;
    doorbellSinkCount = doorbellSinkCount + 1u;

    return Types::Status::Ok;
}

void Peripherals::RemoveDoorbellSink(Peripherals::DoorbellSink sink, void* context)
{
    for (Types::U32 index = 0; index < doorbellSinkCount; ++index)
    {
        if (doorbellSinks[index].sink != sink) continue;
        if (doorbellSinks[index].context != context) continue;

        for (Types::U32 shift = index + 1u; shift < doorbellSinkCount; ++shift)
        {
            doorbellSinks[shift - 1u] = doorbellSinks[shift];
        }

        doorbellSinkCount = doorbellSinkCount - 1u;
        doorbellSinks[doorbellSinkCount].sink = nullptr;
        doorbellSinks[doorbellSinkCount].context = nullptr;

        return;
    }
}

Types::U32 Peripherals::DoorbellSinkCount()
{
    return doorbellSinkCount;
}

bool Peripherals::SignalAp(Types::U32 clientId, Types::U32 signalId)
{
    if (!registered) return false;

    IpccRaisePending((clientId << Peripherals::IPCC_CLIENT_SHIFT) | (signalId & Peripherals::IPCC_SIGNAL_MASK));

    return true;
}

Types::U32 Peripherals::IpccPendingCount()
{
    return ipcc.pendingCount;
}

Types::U32 Peripherals::IpccPendingAt(Types::U32 index)
{
    if (index >= ipcc.pendingCount) return Peripherals::IPCC_NO_PENDING;

    return ipcc.pending[index];
}

bool Peripherals::IpccIdIsKnown(Types::U32 packedId)
{
    for (Types::U32 index = 0; index < Peripherals::IPCC_KNOWN_ID_COUNT; ++index)
    {
        if (IPCC_KNOWN_IDS[index] == packedId) return true;
    }

    return false;
}

Types::U32 Peripherals::HwspinlockOwner(Types::U32 lock)
{
    if (lock >= Peripherals::HWSPINLOCK_NUM_LOCKS) return 0;

    return hwspinlockLocks[lock];
}

Types::U32 Peripherals::TsensSensorCount(Types::U32 instance)
{
    if (instance >= Peripherals::TSENS_INSTANCE_COUNT) return 0;

    return tsensBlocks[instance].sensorCount;
}

bool Peripherals::SetTsensTemperature(Types::U32 instance, Types::U32 sensor, Types::I32 deciCelsius)
{
    if (instance >= Peripherals::TSENS_INSTANCE_COUNT) return false;
    if (sensor >= tsensBlocks[instance].sensorCount) return false;

    tsensBlocks[instance].sensorDecic[sensor] = deciCelsius;

    return true;
}

Types::GuestPhys Peripherals::TmeDescriptorAddress()
{
    return SocMap::SMEM_BASE + Smem::GLOBAL_PARTITION_OFFSET + Smem::QMP_TME_DATA_OFFSET;
}

Types::U32 Peripherals::LlccSliceStatus(Types::U32 slice)
{
    if (slice >= Peripherals::LLCC_SLICE_COUNT) return 0;

    return llccStatus[slice];
}

bool Peripherals::CmdDbSeeded()
{
    return cmdDbSeeded;
}

Types::U64 Peripherals::CmdDbBytesUsed()
{
    return cmdDbBytesUsed;
}

Types::U32 Peripherals::CmdDbEntryCount()
{
    return cmdDbEntryCount;
}

bool Peripherals::CmdDbLookup(const char* id, Types::U32& address, Types::U32& length, Types::U32& offset)
{
    if (!id) return false;
    if (!cmdDbSeeded) return false;

    Types::U8 header[Peripherals::CMD_DB_DATA_OFFSET];
    if (!Types::IsOk(Memory::ReadBlock(SocMap::CMD_DB_BASE, header, sizeof(header)))) return false;
    if (GetLittle(header, 4ull, 4) != Peripherals::CMD_DB_MAGIC) return false;

    Types::U8 name[8];
    const Types::U64 nameLength = std::strlen(id);

    std::memset(name, 0, sizeof(name));
    std::memcpy(name, id, nameLength > 8ull ? 8ull : nameLength);

    for (Types::U32 slot = 0; slot < Peripherals::CMD_DB_MAX_SLAVE_ID; ++slot)
    {
        const Types::U64 base = Peripherals::CMD_DB_RSC_HDR_OFFSET + static_cast<Types::U64>(slot) * Peripherals::CMD_DB_RSC_HDR_SIZE;
        const Types::U64 slaveId = GetLittle(header, base + 0ull, 2);
        if (slaveId == 0) continue;

        const Types::U64 headerOffset = GetLittle(header, base + 2ull, 2);
        const Types::U64 count = GetLittle(header, base + 6ull, 2);

        for (Types::U64 entry = 0; entry < count; ++entry)
        {
            const Types::GuestPhys entryAddress = SocMap::CMD_DB_BASE + Peripherals::CMD_DB_DATA_OFFSET + headerOffset
                                                + entry * Peripherals::CMD_DB_ENTRY_SIZE;
            Types::U8 record[Peripherals::CMD_DB_ENTRY_SIZE];

            if (!Types::IsOk(Memory::ReadBlock(entryAddress, record, sizeof(record)))) return false;
            if (std::memcmp(record, name, sizeof(name)) != 0) continue;

            address = static_cast<Types::U32>(GetLittle(record, 16ull, 4));
            length = static_cast<Types::U32>(GetLittle(record, 20ull, 2));
            offset = static_cast<Types::U32>(GetLittle(record, 22ull, 2));

            return true;
        }
    }

    return false;
}

static_assert(Peripherals::SNAPSHOT_CMD_DB_BYTES == SocMap::CMD_DB_SIZE,
    "Peripherals::SavedState carries the whole CMD_DB blob, so a change to SocMap::CMD_DB_SIZE must bump the Peripherals "
    "snapshot module version and this constant together");

void Peripherals::SaveState(Peripherals::SavedState& saved)
{
    saved.prngSeed = prngSeed;
    saved.prngConfig = prngConfig;
    saved.prngLfsrCfg = prngLfsrCfg;
    saved.cmdDbBytesUsed = cmdDbBytesUsed;
    saved.cmdDbEntryCount = cmdDbEntryCount;
    saved.cmdDbSeeded = cmdDbSeeded ? 1u : 0u;
    saved.reserved = 0;
    std::memcpy(saved.llccStatus, llccStatus, sizeof(llccStatus));
    std::memcpy(saved.llccBroadcast, llccBroadcast, sizeof(llccBroadcast));
    saved.llccBroadcastCount = llccBroadcastCount;

    for (Types::U32 instance = 0; instance < Peripherals::QUP_INSTANCE_COUNT; ++instance)
    {
        for (Types::U32 word = 0; word < Peripherals::QUP_REG_WORDS; ++word)
        {
            saved.qupRegs[instance][word] = qupBlocks[instance].regs[word];
        }
    }

    for (Types::U32 word = 0; word < Peripherals::UFS_PHY_REG_WORDS; ++word) saved.ufsPhyRegs[word] = ufsPhyRegs[word];

    for (Types::U32 lock = 0; lock < Peripherals::HWSPINLOCK_NUM_LOCKS; ++lock)
    {
        saved.hwspinlockLocks[lock] = hwspinlockLocks[lock];
    }

    saved.aossUcoreLinkStateAck = aoss.ucoreLinkStateAck;
    saved.aossUcoreChStateAck = aoss.ucoreChStateAck;
    saved.aossMcoreLinkState = aoss.mcoreLinkState;
    saved.aossMcoreChState = aoss.mcoreChState;

    for (Types::U64 index = 0; index < Peripherals::AOSS_MBOX_SIZE; ++index)
    {
        saved.aossUcoreMbox[index] = aoss.ucoreMbox[index];
        saved.aossMcoreMbox[index] = aoss.mcoreMbox[index];
    }

    for (Types::U32 index = 0; index < Peripherals::IPCC_PENDING_MAX; ++index) saved.ipccPending[index] = ipcc.pending[index];

    saved.ipccPendingCount = ipcc.pendingCount;

    for (Types::U32 instance = 0; instance < Peripherals::TSENS_INSTANCE_COUNT; ++instance)
    {
        const TsensBlock& block = tsensBlocks[instance];
        Peripherals::SavedTsens& entry = saved.tsens[instance];

        entry.sensorCount = block.sensorCount;
        entry.srotCtrl = block.srotCtrl;
        entry.intEnable = block.intEnable;
        entry.upLowStatus = block.upLowStatus;
        entry.upLowMask = block.upLowMask;
        entry.criticalStatus = block.criticalStatus;
        entry.criticalMask = block.criticalMask;
        entry.reserved = 0;

        for (Types::U32 sensor = 0; sensor < Peripherals::TSENS_MAX_SENSORS; ++sensor)
        {
            entry.sensorDecic[sensor] = block.sensorDecic[sensor];
            entry.upLowThreshold[sensor] = block.upLowThreshold[sensor];
            entry.criticalThreshold[sensor] = block.criticalThreshold[sensor];
        }
    }

    for (Types::U32 index = 0; index < Peripherals::SNAPSHOT_CMD_DB_BYTES; ++index) saved.cmdDbBlob[index] = cmdDbBlob[index];
}

bool Peripherals::RestoreState(const Peripherals::SavedState& saved)
{
    if (saved.ipccPendingCount > Peripherals::IPCC_PENDING_MAX) return false;

    prngSeed = saved.prngSeed;
    prngConfig = saved.prngConfig;
    prngLfsrCfg = saved.prngLfsrCfg;
    cmdDbBytesUsed = saved.cmdDbBytesUsed;
    cmdDbEntryCount = saved.cmdDbEntryCount;
    cmdDbSeeded = saved.cmdDbSeeded != 0;
    std::memcpy(llccStatus, saved.llccStatus, sizeof(llccStatus));
    std::memcpy(llccBroadcast, saved.llccBroadcast, sizeof(llccBroadcast));
    llccBroadcastCount = saved.llccBroadcastCount <= Peripherals::LLCC_BROADCAST_STORE_SLOTS ? saved.llccBroadcastCount : 0;

    for (Types::U32 instance = 0; instance < Peripherals::QUP_INSTANCE_COUNT; ++instance)
    {
        for (Types::U32 word = 0; word < Peripherals::QUP_REG_WORDS; ++word)
        {
            qupBlocks[instance].regs[word] = saved.qupRegs[instance][word];
        }
    }

    for (Types::U32 word = 0; word < Peripherals::UFS_PHY_REG_WORDS; ++word) ufsPhyRegs[word] = saved.ufsPhyRegs[word];

    for (Types::U32 lock = 0; lock < Peripherals::HWSPINLOCK_NUM_LOCKS; ++lock)
    {
        hwspinlockLocks[lock] = saved.hwspinlockLocks[lock];
    }

    aoss.ucoreLinkStateAck = saved.aossUcoreLinkStateAck;
    aoss.ucoreChStateAck = saved.aossUcoreChStateAck;
    aoss.mcoreLinkState = saved.aossMcoreLinkState;
    aoss.mcoreChState = saved.aossMcoreChState;

    for (Types::U64 index = 0; index < Peripherals::AOSS_MBOX_SIZE; ++index)
    {
        aoss.ucoreMbox[index] = saved.aossUcoreMbox[index];
        aoss.mcoreMbox[index] = saved.aossMcoreMbox[index];
    }

    for (Types::U32 index = 0; index < Peripherals::IPCC_PENDING_MAX; ++index) ipcc.pending[index] = saved.ipccPending[index];

    ipcc.pendingCount = saved.ipccPendingCount;

    for (Types::U32 instance = 0; instance < Peripherals::TSENS_INSTANCE_COUNT; ++instance)
    {
        TsensBlock& block = tsensBlocks[instance];
        const Peripherals::SavedTsens& entry = saved.tsens[instance];

        block.sensorCount = entry.sensorCount;
        block.srotCtrl = entry.srotCtrl;
        block.intEnable = entry.intEnable;
        block.upLowStatus = entry.upLowStatus;
        block.upLowMask = entry.upLowMask;
        block.criticalStatus = entry.criticalStatus;
        block.criticalMask = entry.criticalMask;

        for (Types::U32 sensor = 0; sensor < Peripherals::TSENS_MAX_SENSORS; ++sensor)
        {
            block.sensorDecic[sensor] = entry.sensorDecic[sensor];
            block.upLowThreshold[sensor] = entry.upLowThreshold[sensor];
            block.criticalThreshold[sensor] = entry.criticalThreshold[sensor];
        }
    }

    for (Types::U32 index = 0; index < Peripherals::SNAPSHOT_CMD_DB_BYTES; ++index) cmdDbBlob[index] = saved.cmdDbBlob[index];

    return true;
}
