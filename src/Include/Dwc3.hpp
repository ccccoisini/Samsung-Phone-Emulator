#pragma once

#include "Types.hpp"

namespace Dwc3
{
    static constexpr Types::U64 REGION_SIZE = 0x100000ull;

    static constexpr Types::U64 CORE_START = 0xC000ull;
    static constexpr Types::U64 CORE_END = 0xE000ull;
    static constexpr Types::U32 CORE_WORDS = static_cast<Types::U32>((CORE_END - CORE_START) / 4);
    static constexpr Types::U64 GLUE_START = 0xF8000ull;
    static constexpr Types::U64 GLUE_END = 0xFA000ull;
    static constexpr Types::U32 GLUE_WORDS = static_cast<Types::U32>((GLUE_END - GLUE_START) / 4);

    static constexpr Types::U64 GSBUSCFG0 = 0xC100;
    static constexpr Types::U64 GCTL = 0xC110;
    static constexpr Types::U64 GSTS = 0xC118;
    static constexpr Types::U64 GUCTL1 = 0xC11C;
    static constexpr Types::U64 GSNPSID = 0xC120;
    static constexpr Types::U64 GUID = 0xC128;
    static constexpr Types::U64 GUCTL = 0xC12C;
    static constexpr Types::U64 GHWPARAMS0 = 0xC140;
    static constexpr Types::U64 GHWPARAMS1 = 0xC144;
    static constexpr Types::U64 GHWPARAMS2 = 0xC148;
    static constexpr Types::U64 GHWPARAMS3 = 0xC14C;
    static constexpr Types::U64 GHWPARAMS4 = 0xC150;
    static constexpr Types::U64 GHWPARAMS5 = 0xC154;
    static constexpr Types::U64 GHWPARAMS6 = 0xC158;
    static constexpr Types::U64 GHWPARAMS7 = 0xC15C;
    static constexpr Types::U64 GDBGFIFOSPACE = 0xC160;
    static constexpr Types::U64 GDBGLTSSM = 0xC164;
    static constexpr Types::U64 VER_NUMBER = 0xC1A0;
    static constexpr Types::U64 VER_TYPE = 0xC1A4;
    static constexpr Types::U64 GUSB2PHYCFG0 = 0xC200;
    static constexpr Types::U64 GUSB3PIPECTL0 = 0xC2C0;
    static constexpr Types::U64 GTXFIFOSIZ0 = 0xC300;
    static constexpr Types::U64 GRXFIFOSIZ0 = 0xC380;
    static constexpr Types::U64 GEVNTADRLO0 = 0xC400;
    static constexpr Types::U64 GEVNTADRHI0 = 0xC404;
    static constexpr Types::U64 GEVNTSIZ0 = 0xC408;
    static constexpr Types::U64 GEVNTCOUNT0 = 0xC40C;
    static constexpr Types::U64 GHWPARAMS8 = 0xC600;
    static constexpr Types::U64 DCFG = 0xC700;
    static constexpr Types::U64 DCTL = 0xC704;
    static constexpr Types::U64 DEVTEN = 0xC708;
    static constexpr Types::U64 DSTS = 0xC70C;
    static constexpr Types::U64 DGCMDPAR = 0xC710;
    static constexpr Types::U64 DGCMD = 0xC714;
    static constexpr Types::U64 DALEPENA = 0xC720;
    static constexpr Types::U64 DEPCMDPAR2_0 = 0xC800;
    static constexpr Types::U64 DEPCMD_STRIDE = 0x10;
    static constexpr Types::U64 DEPCMDPAR1_OFFSET = 0x4;
    static constexpr Types::U64 DEPCMDPAR0_OFFSET = 0x8;
    static constexpr Types::U64 DEPCMD_OFFSET = 0xC;
    static constexpr Types::U64 DEPCMD_END = 0xCA00;
    static constexpr Types::U64 LINK_GDBGLTSSM0 = 0xD050;

    static constexpr Types::U64 QSCRATCH_HS_PHY_CTRL = 0xF8810;
    static constexpr Types::U64 QSCRATCH_SS_PHY_CTRL = 0xF8830;
    static constexpr Types::U32 HS_PHY_VBUS_VALID = 1u << 20;
    static constexpr Types::U64 PWR_EVNT_IRQ_STAT = 0xF8858;
    static constexpr Types::U64 PWR_EVNT_IRQ_MASK = 0xF885C;

    static constexpr Types::U32 GSNPSID_VALUE = 0x33310000u;
    static constexpr Types::U32 VER_NUMBER_VALUE = 0x3139302Au;
    static constexpr Types::U32 VER_TYPE_VALUE = 0x67612A2Au;
    static constexpr Types::U32 GHWPARAMS0_VALUE = 0x4020400Au;
    static constexpr Types::U32 GHWPARAMS1_VALUE = 0x0162493Bu;
    static constexpr Types::U32 GHWPARAMS2_VALUE = 0x12345678u;
    static constexpr Types::U32 GHWPARAMS3_VALUE = 0x10420085u;
    static constexpr Types::U32 GHWPARAMS4_VALUE = 0x47822004u;
    static constexpr Types::U32 GHWPARAMS5_VALUE = 0x04204108u;
    static constexpr Types::U32 GHWPARAMS6_VALUE = 0x0BF80020u;
    static constexpr Types::U32 GHWPARAMS7_VALUE = 0x0F002000u;
    static constexpr Types::U32 GHWPARAMS8_VALUE = 0x000007E8u;
    static constexpr Types::U32 TX_FIFO_DEPTH = 0x184u;
    static constexpr Types::U32 RX_FIFO_DEPTH = 0x305u;

    static constexpr Types::U32 GCTL_PRTCAPDIR_SHIFT = 12;
    static constexpr Types::U32 GCTL_PRTCAPDIR_MASK = 3u << GCTL_PRTCAPDIR_SHIFT;
    static constexpr Types::U32 PRTCAP_HOST = 1;
    static constexpr Types::U32 PRTCAP_DEVICE = 2;

    static constexpr Types::U32 GUSB2PHYCFG_SUSPHY = 1u << 6;
    static constexpr Types::U32 GUSB3PIPECTL_SUSPHY = 1u << 17;

    static constexpr Types::U32 GEVNTSIZ_INTMASK = 1u << 31;
    static constexpr Types::U32 GEVNTSIZ_SIZE_MASK = 0xFFFFu;
    static constexpr Types::U32 GEVNTCOUNT_MASK = 0xFFFCu;

    static constexpr Types::U32 DCTL_RUN_STOP = 1u << 31;
    static constexpr Types::U32 DCTL_CSFTRST = 1u << 30;
    static constexpr Types::U32 DCTL_LSFTRST = 1u << 29;

    static constexpr Types::U32 DCFG_DEVADDR_SHIFT = 3;
    static constexpr Types::U32 DCFG_DEVADDR_MASK = 0x7Fu << DCFG_DEVADDR_SHIFT;

    static constexpr Types::U32 DSTS_CONNECTSPD_MASK = 7u;
    static constexpr Types::U32 DSTS_HIGHSPEED = 0;
    static constexpr Types::U32 DSTS_RXFIFOEMPTY = 1u << 17;
    static constexpr Types::U32 DSTS_USBLNKST_SHIFT = 18;
    static constexpr Types::U32 DSTS_DEVCTRLHLT = 1u << 22;
    static constexpr Types::U32 DSTS_COREIDLE = 1u << 23;
    static constexpr Types::U32 LINK_STATE_ON = 0;
    static constexpr Types::U32 LINK_STATE_SUSPEND = 3;
    static constexpr Types::U32 LINK_STATE_DISCONNECTED = 4;

    static constexpr Types::U32 DEVTEN_DISCONNEVTEN = 1u << 0;
    static constexpr Types::U32 DEVTEN_USBRSTEN = 1u << 1;
    static constexpr Types::U32 DEVTEN_CONNECTDONEEN = 1u << 2;
    static constexpr Types::U32 DEVTEN_ULSTCNGEN = 1u << 3;

    static constexpr Types::U32 DEVICE_EVENT_DISCONNECT = 0;
    static constexpr Types::U32 DEVICE_EVENT_RESET = 1;
    static constexpr Types::U32 DEVICE_EVENT_CONNECT_DONE = 2;
    static constexpr Types::U32 DEVICE_EVENT_LINK_STATUS_CHANGE = 3;

    static constexpr Types::U32 CMD_ACTIVE = 1u << 10;
    static constexpr Types::U32 CMD_IOC = 1u << 8;
    static constexpr Types::U32 CMD_TYPE_MASK = 0xFu;
    static constexpr Types::U32 CMD_PARAM_SHIFT = 16;
    static constexpr Types::U32 CMD_SET_EP_CONFIG = 1;
    static constexpr Types::U32 CMD_SET_TRANSFER_RESOURCE = 2;
    static constexpr Types::U32 CMD_GET_EP_STATE = 3;
    static constexpr Types::U32 CMD_SET_STALL = 4;
    static constexpr Types::U32 CMD_CLEAR_STALL = 5;
    static constexpr Types::U32 CMD_START_TRANSFER = 6;
    static constexpr Types::U32 CMD_UPDATE_TRANSFER = 7;
    static constexpr Types::U32 CMD_END_TRANSFER = 8;
    static constexpr Types::U32 CMD_START_CONFIG = 9;

    static constexpr Types::U32 EP_EVENT_XFER_COMPLETE = 1;
    static constexpr Types::U32 EP_EVENT_XFER_IN_PROGRESS = 2;
    static constexpr Types::U32 EP_EVENT_XFER_NOT_READY = 3;
    static constexpr Types::U32 EP_EVENT_COMMAND_COMPLETE = 7;
    static constexpr Types::U32 EP_STATUS_SHORT = 2;
    static constexpr Types::U32 EP_STATUS_IOC = 4;
    static constexpr Types::U32 EP_STATUS_LST = 8;
    static constexpr Types::U32 EP_STATUS_CONTROL_DATA = 1;
    static constexpr Types::U32 EP_STATUS_CONTROL_STATUS = 2;
    static constexpr Types::U32 EP_STATUS_TRANSFER_ACTIVE = 8;

    static constexpr Types::U32 EPCFG_XFER_COMPLETE_EN = 1u << 8;
    static constexpr Types::U32 EPCFG_XFER_IN_PROGRESS_EN = 1u << 9;
    static constexpr Types::U32 EPCFG_XFER_NOT_READY_EN = 1u << 10;
    static constexpr Types::U32 EPCFG_ACTION_SHIFT = 30;
    static constexpr Types::U32 EPCFG_MAX_PACKET_SHIFT = 3;
    static constexpr Types::U32 EPCFG_MAX_PACKET_MASK = 0x7FFu;

    static constexpr Types::U32 TRB_BYTES = 16;
    static constexpr Types::U32 TRB_SIZE_MASK = 0x00FFFFFFu;
    static constexpr Types::U32 TRB_HWO = 1u << 0;
    static constexpr Types::U32 TRB_LST = 1u << 1;
    static constexpr Types::U32 TRB_CHN = 1u << 2;
    static constexpr Types::U32 TRB_CSP = 1u << 3;
    static constexpr Types::U32 TRB_TYPE_SHIFT = 4;
    static constexpr Types::U32 TRB_TYPE_MASK = 0x3Fu;
    static constexpr Types::U32 TRB_ISP_IMI = 1u << 10;
    static constexpr Types::U32 TRB_IOC = 1u << 11;
    static constexpr Types::U32 TRB_NORMAL = 1;
    static constexpr Types::U32 TRB_CONTROL_SETUP = 2;
    static constexpr Types::U32 TRB_CONTROL_STATUS2 = 3;
    static constexpr Types::U32 TRB_CONTROL_STATUS3 = 4;
    static constexpr Types::U32 TRB_CONTROL_DATA = 5;
    static constexpr Types::U32 TRB_LINK = 8;
    static constexpr Types::U32 TRB_WALK_LIMIT = 256;

    static constexpr Types::U32 PWR_EVNT_POWERDOWN_IN_P3 = 1u << 2;
    static constexpr Types::U32 PWR_EVNT_POWERDOWN_OUT_P3 = 1u << 3;
    static constexpr Types::U32 PWR_EVNT_LPM_IN_L2 = 1u << 4;
    static constexpr Types::U32 PWR_EVNT_LPM_OUT_L2 = 1u << 5;

    static constexpr Types::U32 ENDPOINT_COUNT = 32;
    static constexpr Types::U32 CONTROL_MAX_PACKET = 64;
    static constexpr Types::U32 SETUP_BYTES = 8;
    static constexpr Types::U32 EVENT_BYTES = 4;
    static constexpr Types::U32 NO_STREAM = 0xFFFFFFFFu;

    enum class Packet : Types::U32
    {
        Ok = 0,
        NotReady,
        Stalled,
        Detached
    };

    enum class ControlPhase : Types::U32
    {
        Idle = 0,
        Data,
        Status
    };

    struct Endpoint
    {
        Types::U32 configured;
        Types::U32 maxPacket;
        Types::U32 eventEnable;
        Types::U32 started;
        Types::U32 stalled;
        Types::U32 notReadySent;
        Types::U64 trbAddress;
        Types::U32 trbOffset;
        Types::U32 tdBytes;
    };

    struct Config
    {
        Types::GuestPhys base;
        Types::U32 interruptId;
        Types::U32 powerInterruptId;
        Types::U32 streamId;
        bool registerMmio;
    };

    struct SavedState
    {
        Types::U32 core[CORE_WORDS];
        Types::U32 glue[GLUE_WORDS];
        Endpoint endpoints[ENDPOINT_COUNT];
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

    Config DefaultConfig();

    Types::Status Initialise(const Config& config);
    void Shutdown();
    void Reset();
    bool IsInitialised();
    Types::U32 RegionCount();

    Types::U64 Read(Types::U64 offset, Types::AccessSize size, Types::Status& status);
    void Write(Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status);

    void SetAttached(bool attached);
    bool Attached();
    bool Running();
    bool Connected();
    Types::U32 Address();

    Packet Setup(const Types::U8* setup);
    Packet InPacket(Types::U32 physical, Types::U8* buffer, Types::U32 capacity, Types::U32& length);
    Packet OutPacket(Types::U32 physical, const Types::U8* data, Types::U32 length);
    Types::U32 MaxPacket(Types::U32 physical);
    ControlPhase Phase();

    bool InterruptLevel();
    bool PowerInterruptLevel();
    Types::U64 EventsWritten();
    Types::U64 EventsDropped();

    void SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
