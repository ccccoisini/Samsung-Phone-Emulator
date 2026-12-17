#pragma once

#include "Types.hpp"
#include "Irq.hpp"

namespace Tlmm
{
    static constexpr Types::U32 NUM_GPIOS = 211;
    static constexpr Types::U32 NUM_WAKE_INT_EN = 8;
    static constexpr Types::U32 MISC_WORDS = 0x400;
    static constexpr Types::U64 MISC_BYTES = static_cast<Types::U64>(MISC_WORDS) * 4ull;

    static constexpr Types::U64 PIN_BASE = 0x100000ull;
    static constexpr Types::U64 PIN_STRIDE = 0x1000ull;
    static constexpr Types::U32 PIN_CONTIG_COUNT = NUM_GPIOS - 1;
    static constexpr Types::U64 PIN_AREA_END = PIN_BASE + static_cast<Types::U64>(PIN_CONTIG_COUNT) * PIN_STRIDE;

    static constexpr Types::U64 UFS_RESET_BASE = 0x1DE000ull;
    static constexpr Types::U32 UFS_RESET_PIN = NUM_GPIOS - 1;

    static constexpr Types::U64 CHIP_IDENTITY_OFFSET = 0x1D4014ull;
    static constexpr Types::U32 CHIP_IDENTITY_KAILUA = 0x1CAu;

    static constexpr Types::U64 WAKE_INT_EN_BASE = 0x1D2000ull;
    static constexpr Types::U64 WAKE_INT_EN_END = WAKE_INT_EN_BASE + static_cast<Types::U64>(NUM_WAKE_INT_EN) * 4ull;

    static constexpr Types::U64 REG_CTL = 0x0ull;
    static constexpr Types::U64 REG_IO = 0x4ull;
    static constexpr Types::U64 REG_INTR_CFG = 0x8ull;
    static constexpr Types::U64 REG_INTR_STATUS = 0xCull;

    static constexpr Types::U32 CTL_PULL_MASK = 0x3u;
    static constexpr Types::U32 CTL_MUX_SHIFT = 2;
    static constexpr Types::U32 CTL_MUX_MASK = 0xFu;
    static constexpr Types::U32 CTL_DRV_SHIFT = 6;
    static constexpr Types::U32 CTL_DRV_MASK = 0x7u;
    static constexpr Types::U32 CTL_OE = 1u << 9;
    static constexpr Types::U32 CTL_EGPIO_PRESENT = 1u << 11;
    static constexpr Types::U32 CTL_EGPIO_ENABLE = 1u << 12;

    static constexpr Types::U32 IO_IN = 1u << 0;
    static constexpr Types::U32 IO_OUT = 1u << 1;

    static constexpr Types::U32 INTR_ENABLE = 1u << 0;
    static constexpr Types::U32 INTR_POLARITY = 1u << 1;
    static constexpr Types::U32 INTR_DETECTION_SHIFT = 2;
    static constexpr Types::U32 INTR_DETECTION_MASK = 0x3u;
    static constexpr Types::U32 INTR_RAW_STATUS = 1u << 4;
    static constexpr Types::U32 INTR_TARGET_SHIFT = 5;
    static constexpr Types::U32 INTR_TARGET_MASK = 0x7u;
    static constexpr Types::U32 INTR_STATUS_BIT = 1u << 0;

    static constexpr Types::U32 DETECT_LEVEL = 0;
    static constexpr Types::U32 DETECT_EDGE_POS = 1;
    static constexpr Types::U32 DETECT_EDGE_NEG = 2;
    static constexpr Types::U32 DETECT_EDGE_DUAL = 3;

    using OutputSink = void (*)(void* context, Types::U32 pin, bool level);

    static constexpr Types::U32 MAX_OUTPUT_SINKS = 4;

    struct Config
    {
        Types::GuestPhys base;
        Types::U64 size;
        Types::U32 interruptId;
        bool registerMmio;
    };

    Config DefaultConfig();

    Types::Status Initialise(const Config& config);
    void Shutdown();
    void Reset();

    Irq::Line InterruptLine();
    bool InterruptPending();

    Types::U64 Read(Types::U64 offset, Types::AccessSize size, Types::Status& status);
    void Write(Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status);

    bool DecodePin(Types::U64 offset, Types::U32& pin, Types::U64& reg);

    Types::Status AddOutputSink(OutputSink sink, void* context);

    bool SetInput(Types::U32 pin, bool level);
    bool SetInputIdle(Types::U32 pin, bool level);

    bool GetOutput(Types::U32 pin);
    bool OutputEnabled(Types::U32 pin);
    bool PadLevel(Types::U32 pin);
    bool DriveLevel(Types::U32 pin);

    Types::U32 PinControl(Types::U32 pin);
    Types::U32 PinInterruptStatus(Types::U32 pin);
    Types::U32 MiscWord(Types::U32 index);
    Types::U32 WakeInterruptEnable(Types::U32 index);

    struct SavedState
    {
        Types::U32 cfg[NUM_GPIOS];
        Types::U32 io[NUM_GPIOS];
        Types::U32 intrCfg[NUM_GPIOS];
        Types::U32 intrStatus[NUM_GPIOS];
        Types::U32 misc[MISC_WORDS];
        Types::U32 wakeIntEn[NUM_WAKE_INT_EN];
        Types::U32 pendingOutputPin;
        Types::U32 pendingOutputValid;
        Types::U32 pendingOutputLevel;
        Types::U32 irqAsserted;
        Types::U8 inLevel[NUM_GPIOS];
        Types::U8 inLevelIdle[NUM_GPIOS];
        Types::U8 padding[2];
    };

    void SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
