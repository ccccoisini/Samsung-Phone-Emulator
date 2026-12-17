#pragma once

#include "Types.hpp"

namespace HsUart
{
    static constexpr Types::U64 REGION_SIZE = 0x4000ull;
    static constexpr Types::U32 REGISTER_WORDS = static_cast<Types::U32>(REGION_SIZE / 4);

    static constexpr Types::U64 GENI_FORCE_DEFAULT_REG = 0x020;
    static constexpr Types::U64 GENI_OUTPUT_CTRL = 0x024;
    static constexpr Types::U64 SE_GENI_STATUS = 0x040;
    static constexpr Types::U64 GENI_SER_M_CLK_CFG = 0x048;
    static constexpr Types::U64 GENI_SER_S_CLK_CFG = 0x04C;
    static constexpr Types::U64 GENI_IF_DISABLE_RO = 0x064;
    static constexpr Types::U64 GENI_FW_REVISION_RO = 0x068;
    static constexpr Types::U64 GENI_FW_S_REVISION_RO = 0x06C;
    static constexpr Types::U64 SE_GENI_DMA_MODE_EN = 0x258;
    static constexpr Types::U64 SE_UART_TX_TRANS_CFG = 0x25C;
    static constexpr Types::U64 SE_UART_TX_TRANS_LEN = 0x270;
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
    static constexpr Types::U64 SE_GENI_RX_FIFO_END = 0x800;
    static constexpr Types::U64 SE_GENI_TX_FIFO_STATUS = 0x800;
    static constexpr Types::U64 SE_GENI_RX_FIFO_STATUS = 0x804;
    static constexpr Types::U64 SE_GENI_IOS = 0x908;
    static constexpr Types::U64 SE_DMA_TX_PTR_L = 0xC30;
    static constexpr Types::U64 SE_DMA_TX_PTR_H = 0xC34;
    static constexpr Types::U64 SE_DMA_TX_LEN = 0xC3C;
    static constexpr Types::U64 SE_DMA_TX_IRQ_STAT = 0xC40;
    static constexpr Types::U64 SE_DMA_TX_IRQ_CLR = 0xC44;
    static constexpr Types::U64 SE_DMA_TX_IRQ_EN = 0xC48;
    static constexpr Types::U64 SE_DMA_TX_IRQ_EN_SET = 0xC4C;
    static constexpr Types::U64 SE_DMA_TX_IRQ_EN_CLR = 0xC50;
    static constexpr Types::U64 SE_DMA_TX_LEN_IN = 0xC54;
    static constexpr Types::U64 SE_DMA_TX_FSM_RST = 0xC58;
    static constexpr Types::U64 SE_DMA_RX_PTR_L = 0xD30;
    static constexpr Types::U64 SE_DMA_RX_PTR_H = 0xD34;
    static constexpr Types::U64 SE_DMA_RX_LEN = 0xD3C;
    static constexpr Types::U64 SE_DMA_RX_IRQ_STAT = 0xD40;
    static constexpr Types::U64 SE_DMA_RX_IRQ_CLR = 0xD44;
    static constexpr Types::U64 SE_DMA_RX_IRQ_EN = 0xD48;
    static constexpr Types::U64 SE_DMA_RX_IRQ_EN_SET = 0xD4C;
    static constexpr Types::U64 SE_DMA_RX_IRQ_EN_CLR = 0xD50;
    static constexpr Types::U64 SE_DMA_RX_LEN_IN = 0xD54;
    static constexpr Types::U64 SE_DMA_RX_FSM_RST = 0xD58;
    static constexpr Types::U64 SE_IRQ_EN = 0xE1C;
    static constexpr Types::U64 SE_HW_PARAM_0 = 0xE24;
    static constexpr Types::U64 SE_HW_PARAM_1 = 0xE28;
    static constexpr Types::U64 SE_DMA_DEBUG_REG0 = 0xE40;

    static constexpr Types::U32 M_CMD_DONE = 1u << 0;
    static constexpr Types::U32 M_CMD_CANCEL = 1u << 4;
    static constexpr Types::U32 M_CMD_ABORT = 1u << 5;
    static constexpr Types::U32 S_CMD_DONE = 1u << 0;
    static constexpr Types::U32 S_CMD_CANCEL = 1u << 4;
    static constexpr Types::U32 S_CMD_ABORT = 1u << 5;

    static constexpr Types::U32 M_GENI_CMD_ACTIVE = 1u << 0;
    static constexpr Types::U32 S_GENI_CMD_ACTIVE = 1u << 12;

    static constexpr Types::U32 GENI_CMD_ABORT = 1u << 1;
    static constexpr Types::U32 GENI_CMD_CANCEL = 1u << 2;

    static constexpr Types::U32 DMA_DONE = 1u << 0;
    static constexpr Types::U32 DMA_EOT = 1u << 1;
    static constexpr Types::U32 DMA_BUS_ERROR = 1u << 2;
    static constexpr Types::U32 DMA_RESET_DONE = 1u << 3;
    static constexpr Types::U32 RX_GENI_CANCEL = 1u << 14;

    static constexpr Types::U32 SE_IRQ_RX_DMA = 1u << 0;
    static constexpr Types::U32 SE_IRQ_TX_DMA = 1u << 1;
    static constexpr Types::U32 SE_IRQ_M = 1u << 2;
    static constexpr Types::U32 SE_IRQ_S = 1u << 3;

    static constexpr Types::U32 OPCODE_SHIFT = 27;
    static constexpr Types::U32 OPCODE_MASK = 0x1Fu;
    static constexpr Types::U32 UART_START_TX = 1;
    static constexpr Types::U32 UART_START_BREAK = 4;
    static constexpr Types::U32 UART_STOP_BREAK = 5;
    static constexpr Types::U32 UART_START_READ = 1;

    static constexpr Types::U32 MANUAL_RFR_ENABLE = 1u << 31;
    static constexpr Types::U32 MANUAL_RFR_NOT_READY = 1u << 1;

    static constexpr Types::U32 PROTOCOL_UART = 2;
    static constexpr Types::U32 FW_REVISION_VALUE = (PROTOCOL_UART << 8) | 0x10u;
    static constexpr Types::U32 FW_S_REVISION_VALUE = (PROTOCOL_UART << 8) | 0x10u;
    static constexpr Types::U32 HW_PARAM_0_VALUE = 0x20100000u;
    static constexpr Types::U32 HW_PARAM_1_VALUE = 0x20100000u;
    static constexpr Types::U32 IOS_CTS_ASSERTED_RX_IDLE = 0x1u;
    static constexpr Types::U32 SER_CLK_DIVIDER_MASK = 0xFFF0u;
    static constexpr Types::U32 TX_TRANS_LEN_MASK = 0x00FFFFFFu;
    static constexpr Types::U32 MAX_DMA_BYTES = 0x100000u;
    static constexpr Types::U32 NO_STREAM = 0xFFFFFFFFu;

    using HostTransmit = void (*)(const Types::U8* bytes, Types::U32 length);
    using PeerPending = Types::U32 (*)();
    using PeerTake = Types::U32 (*)(Types::U8* bytes, Types::U32 capacity);

    struct Config
    {
        Types::GuestPhys base;
        Types::U32 interruptId;
        Types::U32 streamId;
        Types::U32 wakeGpio;
        bool registerMmio;
        HostTransmit transmit;
        PeerPending pending;
        PeerTake take;
    };

    Config DefaultConfig();

    Types::Status Initialise(const Config& config);
    void Shutdown();
    void Reset();
    bool IsInitialised();

    Types::U64 Read(Types::U64 offset, Types::AccessSize size, Types::Status& status);
    void Write(Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status);

    void Service();

    bool InterruptLevel();
    bool ReceiveArmed();
    bool Suspended();
    Types::U64 BytesTransmitted();
    Types::U64 BytesReceived();
    Types::U64 WakePulses();

    struct SavedState
    {
        Types::U32 registers[REGISTER_WORDS];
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

    void SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
