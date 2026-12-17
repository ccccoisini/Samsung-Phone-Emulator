#include "HsUart.hpp"

#include "Gic.hpp"
#include "Irq.hpp"
#include "Log.hpp"
#include "Memory.hpp"
#include "Mmio.hpp"
#include "Smmu.hpp"
#include "SocMap.hpp"
#include "Tlmm.hpp"

#include <cstring>
#include <vector>

struct HsUartState
{
    Types::U32 registers[HsUart::REGISTER_WORDS];
    Types::U32 mIrq;
    Types::U32 sIrq;
    Types::U32 txDmaStatus;
    Types::U32 rxDmaStatus;
    Types::U32 txDmaEnable;
    Types::U32 rxDmaEnable;
    Types::U32 geniStatus;
    Types::U32 rxLength;
    Types::U32 rxLengthIn;
    Types::U32 rxArmed;
    Types::U32 wakePending;
    Types::U32 interruptLevel;
    Types::U64 bytesTransmitted;
    Types::U64 bytesReceived;
    Types::U64 wakePulses;
};

static constexpr Types::U64 DMA_PAGE_BYTES = 0x1000;

static HsUartState state;
static HsUart::Config activeConfig;
static Irq::Line interruptLine = Irq::INVALID_LINE;
static bool initialised = false;

static Types::U32 Stored(Types::U64 offset)
{
    return state.registers[offset / 4];
}

static void Store(Types::U64 offset, Types::U32 value)
{
    state.registers[offset / 4] = value;
}

static Types::U64 Address(Types::U64 low, Types::U64 high)
{
    return static_cast<Types::U64>(Stored(low)) | (static_cast<Types::U64>(Stored(high)) << 32);
}

static void ClearState()
{
    std::memset(&state, 0, sizeof(state));
}

static void UpdateInterrupt()
{
    const Types::U32 gate = Stored(HsUart::SE_IRQ_EN);
    bool pending = false;

    if ((gate & HsUart::SE_IRQ_M) != 0 && (state.mIrq & Stored(HsUart::SE_GENI_M_IRQ_EN)) != 0) pending = true;
    if ((gate & HsUart::SE_IRQ_S) != 0 && (state.sIrq & Stored(HsUart::SE_GENI_S_IRQ_EN)) != 0) pending = true;
    if ((gate & HsUart::SE_IRQ_TX_DMA) != 0 && (state.txDmaStatus & state.txDmaEnable) != 0) pending = true;
    if ((gate & HsUart::SE_IRQ_RX_DMA) != 0 && (state.rxDmaStatus & state.rxDmaEnable) != 0) pending = true;

    state.interruptLevel = pending ? 1u : 0u;

    if (interruptLine != Irq::INVALID_LINE) Irq::SetLevel(interruptLine, pending);
}

static bool DmaAccess(Types::U64 address, Types::U8* buffer, Types::U32 length, bool write)
{
    while (length != 0)
    {
        const Types::U32 room = static_cast<Types::U32>(DMA_PAGE_BYTES - (address & (DMA_PAGE_BYTES - 1)));
        const Types::U32 chunk = length < room ? length : room;
        Types::GuestPhys physical = address;

        if (activeConfig.streamId != HsUart::NO_STREAM)
        {
            Types::GuestPhys translated = 0;
            const Smmu::Mapping mapping = Smmu::TranslateStream(activeConfig.streamId, address, translated);

            if (mapping == Smmu::Mapping::Faulted) return false;
            if (mapping == Smmu::Mapping::Translated) physical = translated;
        }

        const Types::Status status = write ? Memory::WriteBlock(physical, buffer, chunk) : Memory::ReadBlock(physical, buffer, chunk);

        if (!Types::IsOk(status)) return false;

        address += chunk;
        buffer += chunk;
        length -= chunk;
    }

    return true;
}

static bool ClockRunning()
{
    return (Stored(HsUart::GENI_SER_M_CLK_CFG) & HsUart::SER_CLK_DIVIDER_MASK) != 0;
}

static bool ReadyToReceive()
{
    const Types::U32 rfr = Stored(HsUart::SE_UART_MANUAL_RFR);

    if ((rfr & HsUart::MANUAL_RFR_ENABLE) != 0 && (rfr & HsUart::MANUAL_RFR_NOT_READY) != 0) return false;

    return ClockRunning() && (state.geniStatus & HsUart::S_GENI_CMD_ACTIVE) != 0;
}

static void PulseWake()
{
    if (activeConfig.wakeGpio >= Tlmm::NUM_GPIOS) return;

    Tlmm::SetInput(activeConfig.wakeGpio, false);
    Tlmm::SetInput(activeConfig.wakeGpio, true);
    ++state.wakePulses;
}

static void DeliverReceive()
{
    if (activeConfig.pending == nullptr || activeConfig.take == nullptr) return;

    const Types::U32 available = activeConfig.pending();

    if (available == 0)
    {
        state.wakePending = 0;
        return;
    }

    if (!ReadyToReceive())
    {
        if (!ClockRunning() && state.wakePending == 0)
        {
            state.wakePending = 1;
            PulseWake();
        }
        return;
    }

    if (state.rxArmed == 0 || Stored(HsUart::SE_GENI_DMA_MODE_EN) == 0) return;

    const Types::U32 room = state.rxLength - state.rxLengthIn;

    if (room == 0) return;

    std::vector<Types::U8> bytes(available < room ? available : room, 0);
    const Types::U32 taken = activeConfig.take(bytes.data(), static_cast<Types::U32>(bytes.size()));

    if (taken == 0) return;

    const Types::U64 address = Address(HsUart::SE_DMA_RX_PTR_L, HsUart::SE_DMA_RX_PTR_H) + state.rxLengthIn;

    state.wakePending = 0;
    state.rxArmed = 0;

    if (!DmaAccess(address, bytes.data(), taken, true))
    {
        LOG_WARN(Log::Category::Device, "hsuart: rx dma to 0x%llx faulted", static_cast<unsigned long long>(address));
        state.rxDmaStatus |= HsUart::DMA_BUS_ERROR | HsUart::DMA_DONE;
        UpdateInterrupt();
        return;
    }

    state.rxLengthIn += taken;
    state.bytesReceived += taken;
    state.rxDmaStatus |= HsUart::DMA_DONE | HsUart::DMA_EOT;

    UpdateInterrupt();
}

static void StartTransmitDma(Types::U32 length)
{
    Store(HsUart::SE_DMA_TX_LEN, length);

    if ((state.geniStatus & HsUart::M_GENI_CMD_ACTIVE) == 0 || Stored(HsUart::SE_GENI_DMA_MODE_EN) == 0) return;
    if (length == 0 || length > HsUart::MAX_DMA_BYTES) return;

    std::vector<Types::U8> bytes(length, 0);
    const Types::U64 address = Address(HsUart::SE_DMA_TX_PTR_L, HsUart::SE_DMA_TX_PTR_H);

    if (!DmaAccess(address, bytes.data(), length, false))
    {
        LOG_WARN(Log::Category::Device, "hsuart: tx dma from 0x%llx faulted", static_cast<unsigned long long>(address));
        state.txDmaStatus |= HsUart::DMA_BUS_ERROR | HsUart::DMA_DONE;
        state.geniStatus &= ~HsUart::M_GENI_CMD_ACTIVE;
        UpdateInterrupt();
        return;
    }

    state.bytesTransmitted += length;
    state.txDmaStatus |= HsUart::DMA_DONE | HsUart::DMA_EOT;
    state.mIrq |= HsUart::M_CMD_DONE;
    state.geniStatus &= ~HsUart::M_GENI_CMD_ACTIVE;

    UpdateInterrupt();

    if (activeConfig.transmit != nullptr) activeConfig.transmit(bytes.data(), length);

    DeliverReceive();
}

static void StartMainCommand(Types::U32 value)
{
    const Types::U32 opcode = (value >> HsUart::OPCODE_SHIFT) & HsUart::OPCODE_MASK;

    Store(HsUart::SE_GENI_M_CMD0, value);

    if (opcode == HsUart::UART_START_TX)
    {
        state.geniStatus |= HsUart::M_GENI_CMD_ACTIVE;
        UpdateInterrupt();
        return;
    }

    if (opcode == HsUart::UART_START_BREAK || opcode == HsUart::UART_STOP_BREAK) state.mIrq |= HsUart::M_CMD_DONE;

    UpdateInterrupt();
}

static void StartSecondaryCommand(Types::U32 value)
{
    const Types::U32 opcode = (value >> HsUart::OPCODE_SHIFT) & HsUart::OPCODE_MASK;

    Store(HsUart::SE_GENI_S_CMD0, value);

    if (opcode == HsUart::UART_START_READ) state.geniStatus |= HsUart::S_GENI_CMD_ACTIVE;

    UpdateInterrupt();
    DeliverReceive();
}

static void MainCommandControl(Types::U32 value)
{
    if ((value & HsUart::GENI_CMD_CANCEL) != 0)
    {
        state.geniStatus &= ~HsUart::M_GENI_CMD_ACTIVE;
        state.mIrq |= HsUart::M_CMD_CANCEL | HsUart::M_CMD_DONE;
    }

    if ((value & HsUart::GENI_CMD_ABORT) != 0)
    {
        state.geniStatus &= ~HsUart::M_GENI_CMD_ACTIVE;
        state.mIrq |= HsUart::M_CMD_ABORT | HsUart::M_CMD_DONE;
    }

    UpdateInterrupt();
}

static void SecondaryCommandControl(Types::U32 value)
{
    if ((value & HsUart::GENI_CMD_CANCEL) != 0)
    {
        state.geniStatus &= ~HsUart::S_GENI_CMD_ACTIVE;
        state.sIrq |= HsUart::S_CMD_CANCEL | HsUart::S_CMD_DONE;
    }

    if ((value & HsUart::GENI_CMD_ABORT) != 0)
    {
        state.geniStatus &= ~HsUart::S_GENI_CMD_ACTIVE;
        state.sIrq |= HsUart::S_CMD_ABORT | HsUart::S_CMD_DONE;
    }

    UpdateInterrupt();
}

static Types::U64 ReadRegister(Types::U64 offset)
{
    switch (offset)
    {
        case HsUart::SE_GENI_STATUS: return state.geniStatus;
        case HsUart::GENI_IF_DISABLE_RO: return 0;
        case HsUart::GENI_FW_REVISION_RO: return HsUart::FW_REVISION_VALUE;
        case HsUart::GENI_FW_S_REVISION_RO: return HsUart::FW_S_REVISION_VALUE;
        case HsUart::SE_GENI_M_IRQ_STATUS: return state.mIrq;
        case HsUart::SE_GENI_S_IRQ_STATUS: return state.sIrq;
        case HsUart::SE_GENI_M_CMD_CTRL_REG: return 0;
        case HsUart::SE_GENI_S_CMD_CTRL_REG: return 0;
        case HsUart::SE_GENI_TX_FIFO_STATUS: return 0;
        case HsUart::SE_GENI_RX_FIFO_STATUS: return 0;
        case HsUart::SE_GENI_IOS: return HsUart::IOS_CTS_ASSERTED_RX_IDLE;
        case HsUart::SE_DMA_TX_IRQ_STAT: return state.txDmaStatus;
        case HsUart::SE_DMA_TX_IRQ_EN: return state.txDmaEnable;
        case HsUart::SE_DMA_TX_LEN_IN: return 0;
        case HsUart::SE_DMA_RX_IRQ_STAT: return state.rxDmaStatus;
        case HsUart::SE_DMA_RX_IRQ_EN: return state.rxDmaEnable;
        case HsUart::SE_DMA_RX_LEN_IN: return state.rxLengthIn;
        case HsUart::SE_HW_PARAM_0: return HsUart::HW_PARAM_0_VALUE;
        case HsUart::SE_HW_PARAM_1: return HsUart::HW_PARAM_1_VALUE;
        case HsUart::SE_DMA_DEBUG_REG0: return 0;
        default: break;
    }

    if (offset >= HsUart::SE_GENI_TX_FIFO && offset < HsUart::SE_GENI_RX_FIFO_END) return 0;

    return Stored(offset);
}

static void WriteRegister(Types::U64 offset, Types::U32 value)
{
    switch (offset)
    {
        case HsUart::SE_GENI_M_CMD0:
            StartMainCommand(value);
            return;
        case HsUart::SE_GENI_S_CMD0:
            StartSecondaryCommand(value);
            return;
        case HsUart::SE_GENI_M_CMD_CTRL_REG:
            MainCommandControl(value);
            return;
        case HsUart::SE_GENI_S_CMD_CTRL_REG:
            SecondaryCommandControl(value);
            return;
        case HsUart::SE_GENI_M_IRQ_CLEAR:
            state.mIrq &= ~value;
            UpdateInterrupt();
            return;
        case HsUart::SE_GENI_S_IRQ_CLEAR:
            state.sIrq &= ~value;
            UpdateInterrupt();
            return;
        case HsUart::SE_DMA_TX_IRQ_CLR:
            state.txDmaStatus &= ~value;
            UpdateInterrupt();
            return;
        case HsUart::SE_DMA_RX_IRQ_CLR:
            state.rxDmaStatus &= ~value;
            UpdateInterrupt();
            return;
        case HsUart::SE_DMA_TX_IRQ_EN:
            state.txDmaEnable = value;
            UpdateInterrupt();
            return;
        case HsUart::SE_DMA_TX_IRQ_EN_SET:
            state.txDmaEnable |= value;
            UpdateInterrupt();
            return;
        case HsUart::SE_DMA_TX_IRQ_EN_CLR:
            state.txDmaEnable &= ~value;
            UpdateInterrupt();
            return;
        case HsUart::SE_DMA_RX_IRQ_EN:
            state.rxDmaEnable = value;
            UpdateInterrupt();
            return;
        case HsUart::SE_DMA_RX_IRQ_EN_SET:
            state.rxDmaEnable |= value;
            UpdateInterrupt();
            return;
        case HsUart::SE_DMA_RX_IRQ_EN_CLR:
            state.rxDmaEnable &= ~value;
            UpdateInterrupt();
            return;
        case HsUart::SE_DMA_TX_LEN:
            StartTransmitDma(value & HsUart::TX_TRANS_LEN_MASK);
            return;
        case HsUart::SE_DMA_RX_LEN:
            Store(offset, value);
            state.rxLength = value & HsUart::TX_TRANS_LEN_MASK;
            state.rxLengthIn = 0;
            state.rxArmed = state.rxLength != 0 ? 1u : 0u;
            DeliverReceive();
            return;
        case HsUart::SE_DMA_TX_FSM_RST:
            state.txDmaStatus |= HsUart::DMA_RESET_DONE;
            UpdateInterrupt();
            return;
        case HsUart::SE_DMA_RX_FSM_RST:
            state.rxArmed = 0;
            state.rxLengthIn = 0;
            state.rxDmaStatus |= HsUart::DMA_RESET_DONE;
            UpdateInterrupt();
            return;
        case HsUart::SE_GENI_STATUS:
        case HsUart::GENI_IF_DISABLE_RO:
        case HsUart::GENI_FW_REVISION_RO:
        case HsUart::GENI_FW_S_REVISION_RO:
        case HsUart::SE_DMA_RX_LEN_IN:
        case HsUart::SE_DMA_TX_LEN_IN:
        case HsUart::SE_HW_PARAM_0:
        case HsUart::SE_HW_PARAM_1:
            return;
        default:
            break;
    }

    if (offset >= HsUart::SE_GENI_TX_FIFO && offset < HsUart::SE_GENI_RX_FIFO_END) return;

    Store(offset, value);

    if (offset == HsUart::SE_IRQ_EN || offset == HsUart::SE_GENI_M_IRQ_EN || offset == HsUart::SE_GENI_S_IRQ_EN) UpdateInterrupt();
    if (offset == HsUart::SE_UART_MANUAL_RFR || offset == HsUart::GENI_SER_M_CLK_CFG) DeliverReceive();
}

static Types::U64 MmioRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    (void)context;

    return HsUart::Read(offset, size, status);
}

static void MmioWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    (void)context;

    HsUart::Write(offset, value, size, status);
}

HsUart::Config HsUart::DefaultConfig()
{
    HsUart::Config config;

    config.base = SocMap::HSUART_SE14_BASE;
    config.interruptId = static_cast<Types::U32>(SocMap::HSUART_SE14_IRQ);
    config.streamId = SocMap::QUPV3_2_STREAM_ID;
    config.wakeGpio = SocMap::HSUART_SE14_WAKE_GPIO;
    config.registerMmio = true;
    config.transmit = nullptr;
    config.pending = nullptr;
    config.take = nullptr;

    return config;
}

Types::Status HsUart::Initialise(const HsUart::Config& config)
{
    if (initialised) HsUart::Shutdown();

    activeConfig = config;
    ClearState();

    interruptLine = Irq::Allocate(Gic::SPI_BASE + config.interruptId, "hsuart-se14");

    if (interruptLine == Irq::INVALID_LINE) LOG_WARN(Log::Category::Device, "hsuart: no interrupt line available");

    if (config.registerMmio)
    {
        Mmio::Region region;
        region.base = config.base;
        region.size = HsUart::REGION_SIZE;
        region.read = MmioRead;
        region.write = MmioWrite;
        region.context = nullptr;
        region.name = "hsuart-se14";

        const Types::Status status = Mmio::Register(region);

        if (!Types::IsOk(status))
        {
            LOG_ERROR(Log::Category::Device, "hsuart: mmio registration failed (%s)", Types::StatusName(status));
            return status;
        }
    }

    if (config.wakeGpio < Tlmm::NUM_GPIOS) Tlmm::SetInputIdle(config.wakeGpio, true);

    initialised = true;

    LOG_INFO(Log::Category::Device, "hsuart: geni hs uart at 0x%llx irq %u stream 0x%x wake gpio %u",
             static_cast<unsigned long long>(config.base), config.interruptId, config.streamId, config.wakeGpio);

    return Types::Status::Ok;
}

void HsUart::Shutdown()
{
    if (interruptLine != Irq::INVALID_LINE) Irq::SetLevel(interruptLine, false);

    interruptLine = Irq::INVALID_LINE;
    ClearState();
    initialised = false;
}

void HsUart::Reset()
{
    ClearState();
    UpdateInterrupt();
}

bool HsUart::IsInitialised()
{
    return initialised;
}

Types::U64 HsUart::Read(Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    (void)size;

    status = Types::Status::Ok;

    if (offset >= HsUart::REGION_SIZE)
    {
        status = Types::Status::Unmapped;
        return 0;
    }

    return ReadRegister(offset & ~static_cast<Types::U64>(3));
}

void HsUart::Write(Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    (void)size;

    status = Types::Status::Ok;

    if (offset >= HsUart::REGION_SIZE)
    {
        status = Types::Status::Unmapped;
        return;
    }

    WriteRegister(offset & ~static_cast<Types::U64>(3), static_cast<Types::U32>(value & 0xFFFFFFFFull));
}

void HsUart::Service()
{
    if (!initialised) return;

    DeliverReceive();
}

bool HsUart::InterruptLevel()
{
    return state.interruptLevel != 0;
}

bool HsUart::ReceiveArmed()
{
    return state.rxArmed != 0 && ReadyToReceive();
}

bool HsUart::Suspended()
{
    return !ClockRunning();
}

Types::U64 HsUart::BytesTransmitted()
{
    return state.bytesTransmitted;
}

Types::U64 HsUart::BytesReceived()
{
    return state.bytesReceived;
}

Types::U64 HsUart::WakePulses()
{
    return state.wakePulses;
}

void HsUart::SaveState(HsUart::SavedState& saved)
{
    std::memcpy(saved.registers, state.registers, sizeof(saved.registers));
    saved.mIrq = state.mIrq;
    saved.sIrq = state.sIrq;
    saved.txDmaStatus = state.txDmaStatus;
    saved.rxDmaStatus = state.rxDmaStatus;
    saved.txDmaEnable = state.txDmaEnable;
    saved.rxDmaEnable = state.rxDmaEnable;
    saved.geniStatus = state.geniStatus;
    saved.rxLength = state.rxLength;
    saved.rxLengthIn = state.rxLengthIn;
    saved.rxArmed = state.rxArmed;
    saved.wakePending = state.wakePending;
    saved.interruptLevel = state.interruptLevel;
    saved.bytesTransmitted = state.bytesTransmitted;
    saved.bytesReceived = state.bytesReceived;
    saved.wakePulses = state.wakePulses;
}

bool HsUart::RestoreState(const HsUart::SavedState& saved)
{
    if (saved.rxLengthIn > saved.rxLength) return false;

    std::memcpy(state.registers, saved.registers, sizeof(state.registers));
    state.mIrq = saved.mIrq;
    state.sIrq = saved.sIrq;
    state.txDmaStatus = saved.txDmaStatus;
    state.rxDmaStatus = saved.rxDmaStatus;
    state.txDmaEnable = saved.txDmaEnable;
    state.rxDmaEnable = saved.rxDmaEnable;
    state.geniStatus = saved.geniStatus;
    state.rxLength = saved.rxLength;
    state.rxLengthIn = saved.rxLengthIn;
    state.rxArmed = saved.rxArmed;
    state.wakePending = saved.wakePending;
    state.bytesTransmitted = saved.bytesTransmitted;
    state.bytesReceived = saved.bytesReceived;
    state.wakePulses = saved.wakePulses;

    UpdateInterrupt();

    return state.interruptLevel == saved.interruptLevel;
}
