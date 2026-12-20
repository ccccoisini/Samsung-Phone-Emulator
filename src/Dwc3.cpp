#include "Dwc3.hpp"

#include "Gic.hpp"
#include "Irq.hpp"
#include "Log.hpp"
#include "Memory.hpp"
#include "Mmio.hpp"
#include "Smmu.hpp"
#include "SocMap.hpp"

#include <cstring>
#include <cstdlib>

struct Dwc3State
{
    Types::U32 core[Dwc3::CORE_WORDS];
    Types::U32 glue[Dwc3::GLUE_WORDS];
    Dwc3::Endpoint endpoints[Dwc3::ENDPOINT_COUNT];
    Types::U32 eventWrite;
    Types::U32 eventPending;
    Types::U32 attached;
    Types::U32 connected;
    Types::U32 controlPhase;
    Types::U32 controlIn;
    Types::U32 controlLength;
    Types::U64 eventsWritten;
    Types::U64 eventsDropped;
};

struct Trb
{
    Types::U32 bpl;
    Types::U32 bph;
    Types::U32 size;
    Types::U32 ctrl;
};

static constexpr Types::U64 DMA_PAGE_BYTES = 0x1000;

static Dwc3State state;
static Dwc3::Config activeConfig;
static Irq::Line interruptLine = Irq::INVALID_LINE;
static Irq::Line powerLine = Irq::INVALID_LINE;
static bool initialised = false;

static bool TraceEnabled()
{
    static const bool enabled = std::getenv("DM2Q_TRACE_USB") != nullptr;
    return enabled;
}

static void TraceRegister(const char* operation, Types::U64 offset, Types::U32 value)
{
    if (TraceEnabled())
        LOG_INFO(Log::Category::Device, "dwc3 trace: %s 0x%llx=0x%08x attached=%u connected=%u pending=%u",
                 operation, static_cast<unsigned long long>(offset), value, state.attached, state.connected, state.eventPending);
}

static Types::U32 Core(Types::U64 offset)
{
    return state.core[(offset - Dwc3::CORE_START) / 4];
}

static void SetCore(Types::U64 offset, Types::U32 value)
{
    state.core[(offset - Dwc3::CORE_START) / 4] = value;
}

static Types::U32 Glue(Types::U64 offset)
{
    return state.glue[(offset - Dwc3::GLUE_START) / 4];
}

static void SetGlue(Types::U64 offset, Types::U32 value)
{
    state.glue[(offset - Dwc3::GLUE_START) / 4] = value;
}

static bool DmaAccess(Types::U64 address, Types::U8* buffer, Types::U32 length, bool write)
{
    while (length != 0)
    {
        const Types::U32 room = static_cast<Types::U32>(DMA_PAGE_BYTES - (address & (DMA_PAGE_BYTES - 1)));
        const Types::U32 chunk = length < room ? length : room;
        Types::GuestPhys physical = address;

        if (activeConfig.streamId != Dwc3::NO_STREAM)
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

static void UpdateInterrupt()
{
    const bool masked = (Core(Dwc3::GEVNTSIZ0) & Dwc3::GEVNTSIZ_INTMASK) != 0;
    const bool level = state.eventPending != 0 && !masked;

    if (interruptLine != Irq::INVALID_LINE) Irq::SetLevel(interruptLine, level);
}

static void UpdatePowerInterrupt()
{
    const bool level = (Glue(Dwc3::PWR_EVNT_IRQ_STAT) & Glue(Dwc3::PWR_EVNT_IRQ_MASK)) != 0;

    if (powerLine != Irq::INVALID_LINE) Irq::SetLevel(powerLine, level);
}

static void RaisePowerEvent(Types::U32 bits)
{
    SetGlue(Dwc3::PWR_EVNT_IRQ_STAT, Glue(Dwc3::PWR_EVNT_IRQ_STAT) | bits);
    UpdatePowerInterrupt();
}

static Types::U32 EventBufferBytes()
{
    return Core(Dwc3::GEVNTSIZ0) & Dwc3::GEVNTSIZ_SIZE_MASK;
}

static Types::U64 EventBufferAddress()
{
    return static_cast<Types::U64>(Core(Dwc3::GEVNTADRLO0)) | (static_cast<Types::U64>(Core(Dwc3::GEVNTADRHI0)) << 32);
}

static void PostEvent(Types::U32 event)
{
    const Types::U32 bytes = EventBufferBytes();
    const Types::U64 base = EventBufferAddress();

    if (bytes < Dwc3::EVENT_BYTES || base == 0 || state.eventPending + Dwc3::EVENT_BYTES > bytes)
    {
        ++state.eventsDropped;
        LOG_WARN(Log::Category::Device, "dwc3: event 0x%08x dropped (buffer %u bytes, %u pending)", event, bytes, state.eventPending);
        return;
    }

    if (state.eventWrite + Dwc3::EVENT_BYTES > bytes) state.eventWrite = 0;

    Types::U8 raw[Dwc3::EVENT_BYTES];

    for (Types::U32 index = 0; index < Dwc3::EVENT_BYTES; ++index) raw[index] = static_cast<Types::U8>(event >> (index * 8));

    if (!DmaAccess(base + state.eventWrite, raw, Dwc3::EVENT_BYTES, true))
    {
        ++state.eventsDropped;
        LOG_WARN(Log::Category::Device, "dwc3: event buffer 0x%llx not writable", static_cast<unsigned long long>(base));
        return;
    }

    state.eventWrite = (state.eventWrite + Dwc3::EVENT_BYTES) % bytes;
    state.eventPending += Dwc3::EVENT_BYTES;
    ++state.eventsWritten;
    UpdateInterrupt();
}

static void PostDeviceEvent(Types::U32 type, Types::U32 info, Types::U32 enableBit)
{
    if ((Core(Dwc3::DEVTEN) & enableBit) == 0) return;

    PostEvent(1u | (type << 8) | ((info & 0xFFu) << 16));
}

static void PostEndpointEvent(Types::U32 physical, Types::U32 type, Types::U32 status, Types::U32 parameters)
{
    PostEvent((physical << 1) | (type << 6) | ((status & 0xFu) << 12) | ((parameters & 0xFFFFu) << 16));
}

static Types::U32 LinkState()
{
    if (state.connected == 0) return Dwc3::LINK_STATE_DISCONNECTED;

    return Dwc3::LINK_STATE_ON;
}

static Types::U32 ComposeDsts()
{
    Types::U32 value = Dwc3::DSTS_RXFIFOEMPTY | (LinkState() << Dwc3::DSTS_USBLNKST_SHIFT) | Dwc3::DSTS_HIGHSPEED;

    if ((Core(Dwc3::DCTL) & Dwc3::DCTL_RUN_STOP) == 0) value |= Dwc3::DSTS_DEVCTRLHLT | Dwc3::DSTS_COREIDLE;
    // No link leaves the enabled controller idle, even before software halts it.
    else if (state.connected == 0) value |= Dwc3::DSTS_COREIDLE;

    return value;
}

static void ClearEndpoints()
{
    std::memset(state.endpoints, 0, sizeof(state.endpoints));
}

static void ResetDevice()
{
    SetCore(Dwc3::DCFG, 0);
    SetCore(Dwc3::DEVTEN, 0);
    SetCore(Dwc3::DALEPENA, 0);
    SetCore(Dwc3::DCTL, Core(Dwc3::DCTL) & ~(Dwc3::DCTL_RUN_STOP | Dwc3::DCTL_CSFTRST | Dwc3::DCTL_LSFTRST));
    ClearEndpoints();
    state.connected = 0;
    state.controlPhase = static_cast<Types::U32>(Dwc3::ControlPhase::Idle);
}

static void ResetCore()
{
    std::memset(state.core, 0, sizeof(state.core));
    ClearEndpoints();
    state.eventWrite = 0;
    state.eventPending = 0;
    state.connected = 0;
    state.controlPhase = static_cast<Types::U32>(Dwc3::ControlPhase::Idle);

    SetCore(Dwc3::GSNPSID, Dwc3::GSNPSID_VALUE);
    SetCore(Dwc3::VER_NUMBER, Dwc3::VER_NUMBER_VALUE);
    SetCore(Dwc3::VER_TYPE, Dwc3::VER_TYPE_VALUE);
    SetCore(Dwc3::GHWPARAMS0, Dwc3::GHWPARAMS0_VALUE);
    SetCore(Dwc3::GHWPARAMS1, Dwc3::GHWPARAMS1_VALUE);
    SetCore(Dwc3::GHWPARAMS2, Dwc3::GHWPARAMS2_VALUE);
    SetCore(Dwc3::GHWPARAMS3, Dwc3::GHWPARAMS3_VALUE);
    SetCore(Dwc3::GHWPARAMS4, Dwc3::GHWPARAMS4_VALUE);
    SetCore(Dwc3::GHWPARAMS5, Dwc3::GHWPARAMS5_VALUE);
    SetCore(Dwc3::GHWPARAMS6, Dwc3::GHWPARAMS6_VALUE);
    SetCore(Dwc3::GHWPARAMS7, Dwc3::GHWPARAMS7_VALUE);
    SetCore(Dwc3::GHWPARAMS8, Dwc3::GHWPARAMS8_VALUE);
    SetCore(Dwc3::GCTL, Dwc3::PRTCAP_DEVICE << Dwc3::GCTL_PRTCAPDIR_SHIFT);

    for (Types::U32 index = 0; index < Dwc3::ENDPOINT_COUNT / 2; ++index)
    {
        SetCore(Dwc3::GTXFIFOSIZ0 + index * 4, (index * Dwc3::TX_FIFO_DEPTH) << 16 | Dwc3::TX_FIFO_DEPTH);
    }

    SetCore(Dwc3::GRXFIFOSIZ0, Dwc3::RX_FIFO_DEPTH);
    UpdateInterrupt();
}

static void ClearState()
{
    std::memset(&state, 0, sizeof(state));
    ResetCore();
}

static bool ReadTrb(Types::U64 address, Trb& trb)
{
    Types::U8 raw[Dwc3::TRB_BYTES];

    if (!DmaAccess(address, raw, Dwc3::TRB_BYTES, false)) return false;

    std::memcpy(&trb, raw, sizeof(trb));

    return true;
}

static bool WriteTrbStatus(Types::U64 address, const Trb& trb)
{
    Types::U8 raw[8];

    std::memcpy(raw, &trb.size, 4);
    std::memcpy(raw + 4, &trb.ctrl, 4);

    return DmaAccess(address + 8, raw, sizeof(raw), true);
}

static Types::U32 TrbType(const Trb& trb)
{
    return (trb.ctrl >> Dwc3::TRB_TYPE_SHIFT) & Dwc3::TRB_TYPE_MASK;
}

static Types::U64 TrbBuffer(const Trb& trb)
{
    return static_cast<Types::U64>(trb.bpl) | (static_cast<Types::U64>(trb.bph) << 32);
}

static bool FetchTrb(Dwc3::Endpoint& endpoint, Trb& trb)
{
    for (Types::U32 step = 0; step < Dwc3::TRB_WALK_LIMIT; ++step)
    {
        if (!ReadTrb(endpoint.trbAddress, trb)) return false;
        if ((trb.ctrl & Dwc3::TRB_HWO) == 0) return false;
        if (TrbType(trb) != Dwc3::TRB_LINK) return true;

        endpoint.trbAddress = TrbBuffer(trb);
        endpoint.trbOffset = 0;
    }

    return false;
}

static void SkipChain(Dwc3::Endpoint& endpoint, const Trb& finished)
{
    if ((finished.ctrl & Dwc3::TRB_CHN) == 0) return;

    Trb trb = {};

    for (Types::U32 step = 0; step < Dwc3::TRB_WALK_LIMIT; ++step)
    {
        if (!FetchTrb(endpoint, trb)) return;

        endpoint.trbAddress += Dwc3::TRB_BYTES;

        if ((trb.ctrl & Dwc3::TRB_CHN) == 0) return;
    }
}

static void CompleteTrb(Types::U32 physical, Trb& trb, Types::U32 remaining, bool shortPacket)
{
    Dwc3::Endpoint& endpoint = state.endpoints[physical];
    const Types::U64 address = endpoint.trbAddress;

    trb.size = (trb.size & ~Dwc3::TRB_SIZE_MASK) | (remaining & Dwc3::TRB_SIZE_MASK);
    trb.ctrl &= ~Dwc3::TRB_HWO;
    WriteTrbStatus(address, trb);

    endpoint.trbAddress += Dwc3::TRB_BYTES;
    endpoint.trbOffset = 0;
    endpoint.notReadySent = 0;

    if (shortPacket) SkipChain(endpoint, trb);

    const bool last = (trb.ctrl & Dwc3::TRB_LST) != 0;
    const bool chainedOn = (trb.ctrl & Dwc3::TRB_CHN) != 0 && !shortPacket;
    Types::U32 status = 0;

    if ((trb.ctrl & Dwc3::TRB_IOC) != 0) status |= Dwc3::EP_STATUS_IOC;
    if (shortPacket) status |= Dwc3::EP_STATUS_SHORT;

    if (last && !chainedOn)
    {
        endpoint.started = 0;
        status |= Dwc3::EP_STATUS_LST;

        if ((endpoint.eventEnable & Dwc3::EPCFG_XFER_COMPLETE_EN) != 0 || physical < 2)
        {
            PostEndpointEvent(physical, Dwc3::EP_EVENT_XFER_COMPLETE, status, 0);
        }

        return;
    }

    const bool interrupt = (trb.ctrl & Dwc3::TRB_IOC) != 0 || (shortPacket && (trb.ctrl & Dwc3::TRB_ISP_IMI) != 0);

    if (!interrupt) return;

    if ((endpoint.eventEnable & Dwc3::EPCFG_XFER_IN_PROGRESS_EN) != 0)
    {
        PostEndpointEvent(physical, Dwc3::EP_EVENT_XFER_IN_PROGRESS, status, 0);
        return;
    }

    PostEndpointEvent(physical, Dwc3::EP_EVENT_XFER_COMPLETE, status, 0);
}

static void SignalNotReady(Types::U32 physical, Types::U32 status)
{
    Dwc3::Endpoint& endpoint = state.endpoints[physical];

    if (endpoint.notReadySent != 0) return;

    endpoint.notReadySent = 1;

    if (physical >= 2 && (endpoint.eventEnable & Dwc3::EPCFG_XFER_NOT_READY_EN) == 0) return;
    if (physical >= 2 && endpoint.started != 0) status |= Dwc3::EP_STATUS_TRANSFER_ACTIVE;

    PostEndpointEvent(physical, Dwc3::EP_EVENT_XFER_NOT_READY, status, 0);
}

static Types::U32 ControlStatusBits()
{
    if (state.controlPhase == static_cast<Types::U32>(Dwc3::ControlPhase::Status)) return Dwc3::EP_STATUS_CONTROL_STATUS;

    return Dwc3::EP_STATUS_CONTROL_DATA;
}

static void AdvanceControl(Types::U32 physical, const Trb& trb)
{
    if (physical > 1) return;

    const Types::U32 type = TrbType(trb);

    if (type == Dwc3::TRB_CONTROL_STATUS2 || type == Dwc3::TRB_CONTROL_STATUS3)
    {
        state.controlPhase = static_cast<Types::U32>(Dwc3::ControlPhase::Idle);
        return;
    }

    if (type == Dwc3::TRB_CONTROL_DATA && (trb.ctrl & Dwc3::TRB_CHN) == 0)
    {
        state.controlPhase = static_cast<Types::U32>(Dwc3::ControlPhase::Status);
        state.endpoints[0].notReadySent = 0;
        state.endpoints[1].notReadySent = 0;
    }
}

static bool TrbMatchesPhase(Types::U32 physical, const Trb& trb)
{
    if (physical > 1) return true;

    const Types::U32 type = TrbType(trb);

    if (state.controlPhase == static_cast<Types::U32>(Dwc3::ControlPhase::Status))
    {
        return type == Dwc3::TRB_CONTROL_STATUS2 || type == Dwc3::TRB_CONTROL_STATUS3;
    }

    if (state.controlPhase == static_cast<Types::U32>(Dwc3::ControlPhase::Data)) return type == Dwc3::TRB_CONTROL_DATA;

    return false;
}

static void StartTransfer(Types::U32 physical, Types::U32 command, Types::U64 trbAddress)
{
    Dwc3::Endpoint& endpoint = state.endpoints[physical];

    endpoint.started = 1;
    endpoint.trbAddress = trbAddress;
    endpoint.trbOffset = 0;
    endpoint.notReadySent = 0;

    const Types::U64 offset = Dwc3::DEPCMDPAR2_0 + physical * Dwc3::DEPCMD_STRIDE + Dwc3::DEPCMD_OFFSET;
    const Types::U32 resource = (physical & 0x7Fu) << Dwc3::CMD_PARAM_SHIFT;

    SetCore(offset, (command & ~(Dwc3::CMD_ACTIVE | (0x7Fu << Dwc3::CMD_PARAM_SHIFT))) | resource);
}

static void EndpointCommand(Types::U32 physical, Types::U32 command)
{
    const Types::U64 base = Dwc3::DEPCMDPAR2_0 + physical * Dwc3::DEPCMD_STRIDE;
    const Types::U32 parameter0 = Core(base + Dwc3::DEPCMDPAR0_OFFSET);
    const Types::U32 parameter1 = Core(base + Dwc3::DEPCMDPAR1_OFFSET);
    const Types::U32 type = command & Dwc3::CMD_TYPE_MASK;
    Dwc3::Endpoint& endpoint = state.endpoints[physical];

    SetCore(base + Dwc3::DEPCMD_OFFSET, command & ~Dwc3::CMD_ACTIVE);

    switch (type)
    {
        case Dwc3::CMD_SET_EP_CONFIG:
            endpoint.configured = 1;
            endpoint.maxPacket = (parameter0 >> Dwc3::EPCFG_MAX_PACKET_SHIFT) & Dwc3::EPCFG_MAX_PACKET_MASK;
            endpoint.eventEnable = parameter1;
            break;
        case Dwc3::CMD_SET_STALL:
            endpoint.stalled = 1;
            break;
        case Dwc3::CMD_CLEAR_STALL:
            endpoint.stalled = 0;
            break;
        case Dwc3::CMD_START_TRANSFER:
            StartTransfer(physical, command, (static_cast<Types::U64>(parameter0) << 32) | parameter1);
            break;
        case Dwc3::CMD_UPDATE_TRANSFER:
            endpoint.notReadySent = 0;
            break;
        case Dwc3::CMD_END_TRANSFER:
            endpoint.started = 0;
            endpoint.trbOffset = 0;
            endpoint.notReadySent = 0;
            break;
        default:
            break;
    }

    if ((command & Dwc3::CMD_IOC) != 0)
    {
        PostEndpointEvent(physical, Dwc3::EP_EVENT_COMMAND_COMPLETE, 0, type << 8);
    }
}

static void Connect()
{
    if (state.connected != 0) return;
    if (state.attached == 0) return;
    // The board withdraws VBUS before stopping the peripheral. A live host
    // cable and RUN_STOP alone cannot reconnect the device during that interval.
    if ((Glue(Dwc3::QSCRATCH_HS_PHY_CTRL) & Dwc3::HS_PHY_VBUS_VALID) == 0) return;
    if ((Core(Dwc3::DCTL) & Dwc3::DCTL_RUN_STOP) == 0) return;

    state.connected = 1;
    state.controlPhase = static_cast<Types::U32>(Dwc3::ControlPhase::Idle);
    SetCore(Dwc3::DCFG, Core(Dwc3::DCFG) & ~Dwc3::DCFG_DEVADDR_MASK);
    PostDeviceEvent(Dwc3::DEVICE_EVENT_RESET, 0, Dwc3::DEVTEN_USBRSTEN);
    PostDeviceEvent(Dwc3::DEVICE_EVENT_CONNECT_DONE, 0, Dwc3::DEVTEN_CONNECTDONEEN);
    LOG_INFO(Log::Category::Device, "dwc3: host attached, bus reset and high-speed connect done");
}

static void Disconnect()
{
    if (state.connected == 0) return;

    state.connected = 0;
    state.controlPhase = static_cast<Types::U32>(Dwc3::ControlPhase::Idle);
    PostDeviceEvent(Dwc3::DEVICE_EVENT_DISCONNECT, 0, Dwc3::DEVTEN_DISCONNEVTEN);
    LOG_INFO(Log::Category::Device, "dwc3: host detached");
}

static void WriteDctl(Types::U32 value)
{
    const Types::U32 previous = Core(Dwc3::DCTL);

    if ((value & (Dwc3::DCTL_CSFTRST | Dwc3::DCTL_LSFTRST)) != 0)
    {
        Disconnect();
        ResetDevice();
        SetCore(Dwc3::DCTL, value & ~(Dwc3::DCTL_CSFTRST | Dwc3::DCTL_LSFTRST | Dwc3::DCTL_RUN_STOP));
        return;
    }

    SetCore(Dwc3::DCTL, value);

    const bool wasRunning = (previous & Dwc3::DCTL_RUN_STOP) != 0;
    const bool running = (value & Dwc3::DCTL_RUN_STOP) != 0;

    if (!wasRunning && running) LOG_INFO(Log::Category::Device, "dwc3: device controller running");
    if (wasRunning && !running) LOG_INFO(Log::Category::Device, "dwc3: device controller halted");

    if (running) Connect();
    if (!running && state.connected != 0)
    {
        state.connected = 0;
        state.controlPhase = static_cast<Types::U32>(Dwc3::ControlPhase::Idle);
    }
}

static void WritePhyConfig(Types::U64 offset, Types::U32 value)
{
    const Types::U32 previous = Core(offset);

    SetCore(offset, value);

    if (offset == Dwc3::GUSB2PHYCFG0)
    {
        if ((value & Dwc3::GUSB2PHYCFG_SUSPHY) != 0 && (previous & Dwc3::GUSB2PHYCFG_SUSPHY) == 0) RaisePowerEvent(Dwc3::PWR_EVNT_LPM_IN_L2);
        if ((value & Dwc3::GUSB2PHYCFG_SUSPHY) == 0 && (previous & Dwc3::GUSB2PHYCFG_SUSPHY) != 0) RaisePowerEvent(Dwc3::PWR_EVNT_LPM_OUT_L2);
        return;
    }

    if ((value & Dwc3::GUSB3PIPECTL_SUSPHY) != 0 && (previous & Dwc3::GUSB3PIPECTL_SUSPHY) == 0) RaisePowerEvent(Dwc3::PWR_EVNT_POWERDOWN_IN_P3);
    if ((value & Dwc3::GUSB3PIPECTL_SUSPHY) == 0 && (previous & Dwc3::GUSB3PIPECTL_SUSPHY) != 0) RaisePowerEvent(Dwc3::PWR_EVNT_POWERDOWN_OUT_P3);
}

static Types::U32 ReadCore(Types::U64 offset)
{
    if (offset == Dwc3::DSTS) return ComposeDsts();
    if (offset == Dwc3::GEVNTCOUNT0) return state.eventPending;

    if (offset == Dwc3::GSTS)
    {
        const Types::U32 mode = (Core(Dwc3::GCTL) & Dwc3::GCTL_PRTCAPDIR_MASK) >> Dwc3::GCTL_PRTCAPDIR_SHIFT;

        return mode == Dwc3::PRTCAP_HOST ? 1u : 0u;
    }

    return Core(offset);
}

static void WriteCore(Types::U64 offset, Types::U32 value)
{
    if (offset == Dwc3::DCTL || offset == Dwc3::GCTL || offset == Dwc3::GUSB2PHYCFG0 || offset == Dwc3::GUSB3PIPECTL0)
        TraceRegister("write", offset, value);
    if (offset == Dwc3::GSNPSID || offset == Dwc3::VER_NUMBER || offset == Dwc3::VER_TYPE) return;
    if (offset >= Dwc3::GHWPARAMS0 && offset <= Dwc3::GHWPARAMS7) return;
    if (offset == Dwc3::GHWPARAMS8 || offset == Dwc3::DSTS) return;

    if (offset == Dwc3::DCTL)
    {
        WriteDctl(value);
        return;
    }

    if (offset == Dwc3::GUSB2PHYCFG0 || offset == Dwc3::GUSB3PIPECTL0)
    {
        WritePhyConfig(offset, value);
        return;
    }

    if (offset == Dwc3::GEVNTCOUNT0)
    {
        const Types::U32 consumed = value & Dwc3::GEVNTCOUNT_MASK;

        state.eventPending = consumed >= state.eventPending ? 0 : state.eventPending - consumed;
        UpdateInterrupt();
        return;
    }

    if (offset == Dwc3::GEVNTADRLO0 || offset == Dwc3::GEVNTADRHI0)
    {
        SetCore(offset, value);
        state.eventWrite = 0;
        state.eventPending = 0;
        UpdateInterrupt();
        return;
    }

    if (offset == Dwc3::GEVNTSIZ0)
    {
        SetCore(offset, value);
        UpdateInterrupt();
        return;
    }

    if (offset == Dwc3::DGCMD)
    {
        SetCore(offset, value & ~Dwc3::CMD_ACTIVE);
        return;
    }

    if (offset >= Dwc3::DEPCMDPAR2_0 && offset < Dwc3::DEPCMD_END)
    {
        const Types::U32 physical = static_cast<Types::U32>((offset - Dwc3::DEPCMDPAR2_0) / Dwc3::DEPCMD_STRIDE);

        if ((offset & (Dwc3::DEPCMD_STRIDE - 1)) == Dwc3::DEPCMD_OFFSET && (value & Dwc3::CMD_ACTIVE) != 0 && physical < Dwc3::ENDPOINT_COUNT)
        {
            EndpointCommand(physical, value);
            return;
        }

        SetCore(offset, value);
        return;
    }

    SetCore(offset, value);
}

static void WriteGlue(Types::U64 offset, Types::U32 value)
{
    if (offset == Dwc3::PWR_EVNT_IRQ_STAT || offset == Dwc3::PWR_EVNT_IRQ_MASK || offset == Dwc3::QSCRATCH_HS_PHY_CTRL)
        TraceRegister("write", offset, value);
    if (offset == Dwc3::PWR_EVNT_IRQ_STAT)
    {
        SetGlue(offset, Glue(offset) & ~value);
        UpdatePowerInterrupt();
        return;
    }

    SetGlue(offset, value);

    if (offset == Dwc3::QSCRATCH_HS_PHY_CTRL)
    {
        if ((value & Dwc3::HS_PHY_VBUS_VALID) != 0) Connect();
        else Disconnect();
    }

    if (offset == Dwc3::PWR_EVNT_IRQ_MASK) UpdatePowerInterrupt();
}

static Types::U64 MmioRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    (void)context;

    return Dwc3::Read(offset, size, status);
}

static void MmioWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    (void)context;

    Dwc3::Write(offset, value, size, status);
}

Dwc3::Config Dwc3::DefaultConfig()
{
    Dwc3::Config config;

    config.base = SocMap::USB_DWC3_BASE;
    config.interruptId = static_cast<Types::U32>(SocMap::USB_DWC3_IRQ);
    config.powerInterruptId = static_cast<Types::U32>(SocMap::USB_PWR_EVENT_IRQ);
    config.streamId = SocMap::USB_DWC3_STREAM_ID;
    config.registerMmio = true;

    return config;
}

Types::Status Dwc3::Initialise(const Dwc3::Config& config)
{
    if (initialised) Dwc3::Shutdown();

    activeConfig = config;
    ClearState();

    interruptLine = Irq::Allocate(Gic::SPI_BASE + config.interruptId, "dwc3");
    powerLine = Irq::Allocate(Gic::SPI_BASE + config.powerInterruptId, "dwc3-pwr-event");

    if (interruptLine == Irq::INVALID_LINE) LOG_WARN(Log::Category::Device, "dwc3: no interrupt line available");

    if (config.registerMmio)
    {
        Mmio::Region region;
        region.base = config.base;
        region.size = Dwc3::REGION_SIZE;
        region.read = MmioRead;
        region.write = MmioWrite;
        region.context = nullptr;
        region.name = "dwc3";

        const Types::Status status = Mmio::Register(region);

        if (!Types::IsOk(status))
        {
            LOG_ERROR(Log::Category::Device, "dwc3: mmio registration failed (%s)", Types::StatusName(status));
            return status;
        }
    }

    initialised = true;

    LOG_INFO(Log::Category::Device, "dwc3: DWC_usb31 1.90a at 0x%llx irq %u pwr irq %u stream 0x%x",
             static_cast<unsigned long long>(config.base), config.interruptId, config.powerInterruptId, config.streamId);

    return Types::Status::Ok;
}

void Dwc3::Shutdown()
{
    if (interruptLine != Irq::INVALID_LINE) Irq::SetLevel(interruptLine, false);
    if (powerLine != Irq::INVALID_LINE) Irq::SetLevel(powerLine, false);

    interruptLine = Irq::INVALID_LINE;
    powerLine = Irq::INVALID_LINE;
    std::memset(&state, 0, sizeof(state));
    initialised = false;
}

void Dwc3::Reset()
{
    const Types::U32 attached = state.attached;

    ClearState();
    state.attached = attached;
    UpdatePowerInterrupt();
}

bool Dwc3::IsInitialised()
{
    return initialised;
}

Types::U32 Dwc3::RegionCount()
{
    return initialised && activeConfig.registerMmio ? 1u : 0u;
}

Types::U64 Dwc3::Read(Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    (void)size;

    status = Types::Status::Ok;

    if (offset >= Dwc3::REGION_SIZE)
    {
        status = Types::Status::Unmapped;
        return 0;
    }

    const Types::U64 aligned = offset & ~static_cast<Types::U64>(3);
    const Types::U32 shift = static_cast<Types::U32>((offset & 3) * 8);
    Types::U32 value = 0;

    if (aligned >= Dwc3::CORE_START && aligned < Dwc3::CORE_END) value = ReadCore(aligned);
    if (aligned >= Dwc3::GLUE_START && aligned < Dwc3::GLUE_END) value = Glue(aligned);

    if (TraceEnabled() && aligned == Dwc3::DSTS)
    {
        static Types::U32 previous = ~0u;
        if (value != previous) { TraceRegister("read", aligned, value); previous = value; }
    }

    return value >> shift;
}

void Dwc3::Write(Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    (void)size;

    status = Types::Status::Ok;

    if (offset >= Dwc3::REGION_SIZE)
    {
        status = Types::Status::Unmapped;
        return;
    }

    const Types::U64 aligned = offset & ~static_cast<Types::U64>(3);
    const Types::U32 word = static_cast<Types::U32>(value & 0xFFFFFFFFull);

    if (aligned >= Dwc3::CORE_START && aligned < Dwc3::CORE_END) WriteCore(aligned, word);
    if (aligned >= Dwc3::GLUE_START && aligned < Dwc3::GLUE_END) WriteGlue(aligned, word);
}

void Dwc3::SetAttached(bool attached)
{
    state.attached = attached ? 1u : 0u;

    if (attached)
    {
        Connect();
        return;
    }

    Disconnect();
}

bool Dwc3::Attached()
{
    return state.attached != 0;
}

bool Dwc3::Running()
{
    return (Core(Dwc3::DCTL) & Dwc3::DCTL_RUN_STOP) != 0;
}

bool Dwc3::Connected()
{
    return state.connected != 0;
}

Types::U32 Dwc3::Address()
{
    return (Core(Dwc3::DCFG) & Dwc3::DCFG_DEVADDR_MASK) >> Dwc3::DCFG_DEVADDR_SHIFT;
}

Dwc3::ControlPhase Dwc3::Phase()
{
    return static_cast<Dwc3::ControlPhase>(state.controlPhase);
}

Types::U32 Dwc3::MaxPacket(Types::U32 physical)
{
    if (physical < 2) return Dwc3::CONTROL_MAX_PACKET;
    if (physical >= Dwc3::ENDPOINT_COUNT) return 0;

    return state.endpoints[physical].maxPacket;
}

Dwc3::Packet Dwc3::Setup(const Types::U8* setup)
{
    if (state.connected == 0) return Dwc3::Packet::Detached;

    Dwc3::Endpoint& endpoint = state.endpoints[0];
    Trb trb = {};

    if (endpoint.started == 0 || !FetchTrb(endpoint, trb) || TrbType(trb) != Dwc3::TRB_CONTROL_SETUP) return Dwc3::Packet::NotReady;

    if (!DmaAccess(TrbBuffer(trb), const_cast<Types::U8*>(setup), Dwc3::SETUP_BYTES, true)) return Dwc3::Packet::NotReady;

    state.endpoints[0].stalled = 0;
    state.endpoints[1].stalled = 0;
    state.endpoints[0].notReadySent = 0;
    state.endpoints[1].notReadySent = 0;
    state.controlLength = static_cast<Types::U32>(setup[6]) | (static_cast<Types::U32>(setup[7]) << 8);
    state.controlIn = (setup[0] & 0x80u) != 0 ? 1u : 0u;
    state.controlPhase = static_cast<Types::U32>(state.controlLength != 0 ? Dwc3::ControlPhase::Data : Dwc3::ControlPhase::Status);

    const Types::U32 size = trb.size & Dwc3::TRB_SIZE_MASK;

    CompleteTrb(0, trb, size > Dwc3::SETUP_BYTES ? size - Dwc3::SETUP_BYTES : 0, false);

    return Dwc3::Packet::Ok;
}

Dwc3::Packet Dwc3::InPacket(Types::U32 physical, Types::U8* buffer, Types::U32 capacity, Types::U32& length)
{
    length = 0;

    if (state.connected == 0) return Dwc3::Packet::Detached;
    if (physical >= Dwc3::ENDPOINT_COUNT || (physical & 1u) == 0) return Dwc3::Packet::Stalled;

    Dwc3::Endpoint& endpoint = state.endpoints[physical];

    if (endpoint.stalled != 0) return Dwc3::Packet::Stalled;

    Trb trb = {};

    if (endpoint.started == 0 || !FetchTrb(endpoint, trb) || !TrbMatchesPhase(physical, trb))
    {
        SignalNotReady(physical, physical < 2 ? ControlStatusBits() : 0);
        return Dwc3::Packet::NotReady;
    }

    const Types::U32 maxPacket = Dwc3::MaxPacket(physical) != 0 ? Dwc3::MaxPacket(physical) : capacity;
    const Types::U32 size = trb.size & Dwc3::TRB_SIZE_MASK;
    const Types::U32 left = size > endpoint.trbOffset ? size - endpoint.trbOffset : 0;
    Types::U32 count = left < maxPacket ? left : maxPacket;

    if (count > capacity) count = capacity;
    if (count != 0 && !DmaAccess(TrbBuffer(trb) + endpoint.trbOffset, buffer, count, false)) return Dwc3::Packet::NotReady;

    endpoint.trbOffset += count;
    length = count;

    if (endpoint.trbOffset >= size)
    {
        CompleteTrb(physical, trb, 0, false);
        AdvanceControl(physical, trb);
    }

    return Dwc3::Packet::Ok;
}

Dwc3::Packet Dwc3::OutPacket(Types::U32 physical, const Types::U8* data, Types::U32 length)
{
    if (state.connected == 0) return Dwc3::Packet::Detached;
    if (physical >= Dwc3::ENDPOINT_COUNT || (physical & 1u) != 0) return Dwc3::Packet::Stalled;

    Dwc3::Endpoint& endpoint = state.endpoints[physical];

    if (endpoint.stalled != 0) return Dwc3::Packet::Stalled;

    Trb trb = {};

    if (endpoint.started == 0 || !FetchTrb(endpoint, trb) || !TrbMatchesPhase(physical, trb))
    {
        SignalNotReady(physical, physical < 2 ? ControlStatusBits() : 0);
        return Dwc3::Packet::NotReady;
    }

    const Types::U32 maxPacket = Dwc3::MaxPacket(physical) != 0 ? Dwc3::MaxPacket(physical) : length;
    const Types::U32 size = trb.size & Dwc3::TRB_SIZE_MASK;
    const Types::U32 room = size > endpoint.trbOffset ? size - endpoint.trbOffset : 0;
    const Types::U32 count = length < room ? length : room;

    if (count != 0 && !DmaAccess(TrbBuffer(trb) + endpoint.trbOffset, const_cast<Types::U8*>(data), count, true)) return Dwc3::Packet::NotReady;

    endpoint.trbOffset += count;

    const bool shortPacket = length < maxPacket;

    if (shortPacket || endpoint.trbOffset >= size)
    {
        CompleteTrb(physical, trb, size - endpoint.trbOffset, shortPacket && endpoint.trbOffset < size);
        AdvanceControl(physical, trb);
    }

    return Dwc3::Packet::Ok;
}

bool Dwc3::InterruptLevel()
{
    return state.eventPending != 0 && (Core(Dwc3::GEVNTSIZ0) & Dwc3::GEVNTSIZ_INTMASK) == 0;
}

bool Dwc3::PowerInterruptLevel()
{
    return (Glue(Dwc3::PWR_EVNT_IRQ_STAT) & Glue(Dwc3::PWR_EVNT_IRQ_MASK)) != 0;
}

Types::U64 Dwc3::EventsWritten()
{
    return state.eventsWritten;
}

Types::U64 Dwc3::EventsDropped()
{
    return state.eventsDropped;
}

void Dwc3::SaveState(Dwc3::SavedState& saved)
{
    std::memcpy(saved.core, state.core, sizeof(saved.core));
    std::memcpy(saved.glue, state.glue, sizeof(saved.glue));
    std::memcpy(saved.endpoints, state.endpoints, sizeof(saved.endpoints));
    saved.eventWrite = state.eventWrite;
    saved.eventPending = state.eventPending;
    saved.attached = state.attached;
    saved.connected = state.connected;
    saved.controlPhase = state.controlPhase;
    saved.controlIn = state.controlIn;
    saved.controlLength = state.controlLength;
    saved.eventsWritten = state.eventsWritten;
    saved.eventsDropped = state.eventsDropped;
}

bool Dwc3::RestoreState(const Dwc3::SavedState& saved)
{
    if (saved.controlPhase > static_cast<Types::U32>(Dwc3::ControlPhase::Status)) return false;

    std::memcpy(state.core, saved.core, sizeof(state.core));
    std::memcpy(state.glue, saved.glue, sizeof(state.glue));
    std::memcpy(state.endpoints, saved.endpoints, sizeof(state.endpoints));
    state.eventWrite = saved.eventWrite;
    state.eventPending = saved.eventPending;
    state.attached = saved.attached;
    state.connected = saved.connected;
    state.controlPhase = saved.controlPhase;
    state.controlIn = saved.controlIn;
    state.controlLength = saved.controlLength;
    state.eventsWritten = saved.eventsWritten;
    state.eventsDropped = saved.eventsDropped;
    UpdateInterrupt();
    UpdatePowerInterrupt();

    return true;
}
