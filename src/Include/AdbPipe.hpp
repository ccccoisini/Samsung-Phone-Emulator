#pragma once

#include "Types.hpp"
#include "Irq.hpp"

namespace AdbPipe
{
    static constexpr Types::U32 PORT_COUNT = 2;
    static constexpr Types::U32 SHELL_PORT = 0;
    static constexpr Types::U32 STREAM_PORT = 1;

    static constexpr Types::GuestPhys PORT0_BASE = 0x0A900000ull;
    static constexpr Types::GuestPhys PORT1_BASE = 0x0A904000ull;
    static constexpr Types::U64 REGION_SIZE = 0x4000ull;
    static constexpr Types::U32 PORT0_INTERRUPT = 870;
    static constexpr Types::U32 PORT1_INTERRUPT = 871;

    static constexpr Types::U32 RING_BYTES = 16384;
    static constexpr Types::U32 BOOTSTRAP_BYTES = 256;
    static constexpr Types::U32 PROMPT_WINDOW_BYTES = 8;
    static constexpr Types::U32 BOOTSTRAP_MAX_INJECTIONS = 3;

    static constexpr Types::U32 TX_FIFO_DEPTH_WORDS = 16;
    static constexpr Types::U32 RX_FIFO_DEPTH_WORDS = 16;
    static constexpr Types::U32 FIFO_WIDTH_BITS = 32;
    static constexpr Types::U32 BYTES_PER_FIFO_WORD = 4;
    static constexpr Types::U32 RX_FIFO_VISIBLE_BYTES = RX_FIFO_DEPTH_WORDS * BYTES_PER_FIFO_WORD;

    static constexpr Types::U64 GENI_FORCE_DEFAULT_REG = 0x020;
    static constexpr Types::U64 GENI_OUTPUT_CTRL = 0x024;
    static constexpr Types::U64 SE_GENI_STATUS = 0x040;
    static constexpr Types::U64 GENI_SER_M_CLK_CFG = 0x048;
    static constexpr Types::U64 GENI_SER_S_CLK_CFG = 0x04C;
    static constexpr Types::U64 GENI_IF_DISABLE_RO = 0x064;
    static constexpr Types::U64 GENI_FW_REVISION_RO = 0x068;
    static constexpr Types::U64 SE_GENI_CLK_SEL = 0x07C;
    static constexpr Types::U64 SE_UART_LOOPBACK_CFG = 0x22C;
    static constexpr Types::U64 SE_UART_IO_MACRO_CTRL = 0x240;
    static constexpr Types::U64 SE_GENI_DMA_MODE_EN = 0x258;
    static constexpr Types::U64 SE_UART_TX_TRANS_CFG = 0x25C;
    static constexpr Types::U64 SE_UART_TX_WORD_LEN = 0x268;
    static constexpr Types::U64 SE_UART_TX_STOP_BIT_LEN = 0x26C;
    static constexpr Types::U64 SE_UART_TX_TRANS_LEN = 0x270;
    static constexpr Types::U64 SE_UART_RX_TRANS_CFG = 0x280;
    static constexpr Types::U64 SE_UART_RX_WORD_LEN = 0x28C;
    static constexpr Types::U64 SE_UART_RX_STALE_CNT = 0x294;
    static constexpr Types::U64 SE_UART_TX_PARITY_CFG = 0x2A4;
    static constexpr Types::U64 SE_UART_RX_PARITY_CFG = 0x2A8;
    static constexpr Types::U64 SE_UART_MANUAL_RFR = 0x2AC;
    static constexpr Types::U64 SE_GENI_M_CMD0 = 0x600;
    static constexpr Types::U64 SE_GENI_M_CMD_CTRL_REG = 0x604;
    static constexpr Types::U64 SE_GENI_M_IRQ_STATUS = 0x610;
    static constexpr Types::U64 SE_GENI_M_IRQ_EN = 0x614;
    static constexpr Types::U64 SE_GENI_M_IRQ_CLEAR = 0x618;
    static constexpr Types::U64 SE_GENI_S_CMD0 = 0x630;
    static constexpr Types::U64 SE_GENI_S_CMD_CTRL_REG = 0x634;
    static constexpr Types::U64 SE_GENI_S_IRQ_STATUS = 0x640;
    static constexpr Types::U64 SE_GENI_S_IRQ_EN = 0x644;
    static constexpr Types::U64 SE_GENI_S_IRQ_CLEAR = 0x648;
    static constexpr Types::U64 SE_GENI_TX_FIFO = 0x700;
    static constexpr Types::U64 SE_GENI_TX_FIFO_END = 0x780;
    static constexpr Types::U64 SE_GENI_RX_FIFO = 0x780;
    static constexpr Types::U64 SE_GENI_RX_FIFO_END = 0x800;
    static constexpr Types::U64 SE_GENI_TX_FIFO_STATUS = 0x800;
    static constexpr Types::U64 SE_GENI_RX_FIFO_STATUS = 0x804;
    static constexpr Types::U64 SE_GENI_TX_WATERMARK_REG = 0x80C;
    static constexpr Types::U64 SE_GENI_RX_WATERMARK_REG = 0x810;
    static constexpr Types::U64 SE_GENI_RX_RFR_WATERMARK_REG = 0x814;
    static constexpr Types::U64 SE_GENI_IOS = 0x908;
    static constexpr Types::U64 SE_GENI_M_GP_LENGTH = 0x910;
    static constexpr Types::U64 SE_DMA_TX_IRQ_STAT = 0xC40;
    static constexpr Types::U64 SE_DMA_TX_IRQ_CLR = 0xC44;
    static constexpr Types::U64 SE_DMA_TX_IRQ_EN = 0xC48;
    static constexpr Types::U64 SE_DMA_RX_IRQ_STAT = 0xD40;
    static constexpr Types::U64 SE_DMA_RX_IRQ_CLR = 0xD44;
    static constexpr Types::U64 SE_DMA_RX_IRQ_EN = 0xD48;
    static constexpr Types::U64 SE_HW_PARAM_0 = 0xE24;
    static constexpr Types::U64 SE_HW_PARAM_1 = 0xE28;

    static constexpr Types::U32 M_CMD_DONE_EN = 1u << 0;
    static constexpr Types::U32 M_CMD_OVERRUN_EN = 1u << 1;
    static constexpr Types::U32 M_ILLEGAL_CMD_EN = 1u << 2;
    static constexpr Types::U32 M_CMD_FAILURE_EN = 1u << 3;
    static constexpr Types::U32 M_CMD_CANCEL_EN = 1u << 4;
    static constexpr Types::U32 M_CMD_ABORT_EN = 1u << 5;
    static constexpr Types::U32 M_RX_IRQ_EN = 1u << 7;
    static constexpr Types::U32 M_RX_FIFO_WATERMARK_EN = 1u << 26;
    static constexpr Types::U32 M_RX_FIFO_LAST_EN = 1u << 27;
    static constexpr Types::U32 M_TX_FIFO_WATERMARK_EN = 1u << 30;
    static constexpr Types::U32 M_SEC_IRQ_EN = 1u << 31;

    static constexpr Types::U32 S_CMD_DONE_EN = 1u << 0;
    static constexpr Types::U32 S_CMD_OVERRUN_EN = 1u << 1;
    static constexpr Types::U32 S_ILLEGAL_CMD_EN = 1u << 2;
    static constexpr Types::U32 S_CMD_FAILURE_EN = 1u << 3;
    static constexpr Types::U32 S_CMD_CANCEL_EN = 1u << 4;
    static constexpr Types::U32 S_CMD_ABORT_EN = 1u << 5;
    static constexpr Types::U32 S_RX_FIFO_WATERMARK_EN = 1u << 26;
    static constexpr Types::U32 S_RX_FIFO_LAST_EN = 1u << 27;

    static constexpr Types::U32 M_GENI_CMD_ACTIVE = 1u << 0;
    static constexpr Types::U32 S_GENI_CMD_ACTIVE = 1u << 12;

    static constexpr Types::U32 GENI_CMD_DISABLE = 1u << 0;
    static constexpr Types::U32 GENI_CMD_ABORT = 1u << 1;
    static constexpr Types::U32 GENI_CMD_CANCEL = 1u << 2;

    static constexpr Types::U32 TX_TRANS_LEN_MASK = 0x00FFFFFFu;
    static constexpr Types::U32 RX_FIFO_WC_MASK = 0x01FFFFFFu;
    static constexpr Types::U32 RX_LAST = 1u << 31;
    static constexpr Types::U32 RX_LAST_BYTE_VALID_SHIFT = 28;
    static constexpr Types::U32 RX_LAST_BYTE_VALID_MASK = 0x70000000u;

    static constexpr Types::U32 PROTOCOL_UART = 2;
    static constexpr Types::U32 FW_REVISION_SHIFT = 8;
    static constexpr Types::U32 FW_REVISION_VALUE = (PROTOCOL_UART << FW_REVISION_SHIFT) | 1u;
    static constexpr Types::U32 HW_PARAM_0_VALUE = ((TX_FIFO_DEPTH_WORDS & 0x3Fu) << 16) | ((FIFO_WIDTH_BITS & 0x3Fu) << 24);
    static constexpr Types::U32 HW_PARAM_1_VALUE = (RX_FIFO_DEPTH_WORDS & 0x3Fu) << 16;

    static constexpr Types::U32 DEFAULT_HOST_PORT_BASE = 5662;

    static constexpr const char* HOST_PORT_ENV = "DM2Q_ADB_PORT";
    static constexpr const char* ENABLE_ENV = "DM2Q_ADB_PIPE";
    static constexpr const char* BOOTSTRAP_ENV = "DM2Q_ADB_BOOTSTRAP";

    static constexpr const char* DEFAULT_BOOTSTRAP =
        "stty -F /dev/ttyHS2 raw -echo; nc 127.0.0.1 5555 < /dev/ttyHS2 > /dev/ttyHS2 &\n";

    static constexpr Types::U32 RAMDISK_OVERLAY_MAX_BYTES = 16384;
    static constexpr Types::U32 RAMDISK_OVERLAY_FILE_COUNT = 3;
    static constexpr Types::U32 RAMDISK_OVERLAY_ENTRY_COUNT = RAMDISK_OVERLAY_FILE_COUNT * 2;
    static constexpr Types::U32 CPIO_HEADER_BYTES = 110;
    static constexpr Types::U32 CPIO_FIELD_DIGITS = 8;
    static constexpr Types::U32 ADB_KEY_MAX_BYTES = 4096;
    static constexpr Types::U32 GUEST_TCP_PORT = 5555;
    static constexpr const char* HOST_KEY_RELATIVE_PATH = "/.android/adbkey.pub";
    static constexpr const char* FIRST_STAGE_PREFIX = "first_stage_ramdisk/";
    static constexpr const char* CPIO_MAGIC = "070701";
    static constexpr const char* CPIO_TRAILER_NAME = "TRAILER!!!";
    static constexpr Types::U32 CPIO_MODE_FILE = 0100644;

    struct Config
    {
        Types::GuestPhys base[PORT_COUNT];
        Types::U32 interruptId[PORT_COUNT];
        Types::U32 hostPortBase;
        bool registerMmio;
        bool listenOnHost;
        bool injectBootstrap;
    };

    Config DefaultConfig();

    Types::Status Initialise(const Config& config);
    void Shutdown();
    void Reset();

    bool IsInitialised();
    Types::U32 RegionCount();

    Irq::Line InterruptLine(Types::U32 port);
    bool InterruptPending(Types::U32 port);

    Types::U64 Read(Types::U32 port, Types::U64 offset, Types::AccessSize size, Types::Status& status);
    void Write(Types::U32 port, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status);

    Types::U32 PushReceive(Types::U32 port, const Types::U8* bytes, Types::U32 count);
    Types::U32 PopTransmit(Types::U32 port, Types::U8* bytes, Types::U32 capacity);

    Types::U32 ReceiveCount(Types::U32 port);
    Types::U32 ReceiveSpace(Types::U32 port);
    Types::U32 TransmitCount(Types::U32 port);

    Types::U64 BytesToGuest(Types::U32 port);
    Types::U64 BytesFromGuest(Types::U32 port);
    Types::U32 BootstrapInjections();

    const char* BootstrapCommand();
    Types::U32 HostPort(Types::U32 port);
    bool HostConnected(Types::U32 port);

    void SetHostTransport(bool enabled);
    bool HostTransportEnabled();

    Types::U32 BuildRamdiskOverlay(Types::U8* destination, Types::U32 capacity);
    bool HostKeyPath(char* destination, Types::U32 capacity);

    struct PortState
    {
        Types::U64 bytesToGuest;
        Types::U64 bytesFromGuest;
        Types::U32 geniStatus;
        Types::U32 mIrqStatus;
        Types::U32 mIrqEnable;
        Types::U32 sIrqStatus;
        Types::U32 sIrqEnable;
        Types::U32 txRemaining;
        Types::U32 txWatermark;
        Types::U32 rxWatermark;
        Types::U32 rxRfrWatermark;
        Types::U32 clkCfg;
        Types::U32 outputCtrl;
        Types::U32 clkSel;
        Types::U32 dmaModeEnable;
        Types::U32 mCmd0;
        Types::U32 sCmd0;
        Types::U32 rxHead;
        Types::U32 rxTail;
        Types::U32 rxCount;
        Types::U32 txHead;
        Types::U32 txTail;
        Types::U32 txCount;
        Types::U32 interruptLevel;
        Types::U8 rxRing[RING_BYTES];
        Types::U8 txRing[RING_BYTES];
    };

    struct SavedState
    {
        Types::U32 portCount;
        Types::U32 bootstrapInjections;
        Types::U32 promptLength;
        Types::U32 reserved;
        Types::U8 promptWindow[PROMPT_WINDOW_BYTES];
        PortState ports[PORT_COUNT];
    };

    void SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
