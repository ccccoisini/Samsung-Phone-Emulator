#include "Tlmm.hpp"

#include "Gic.hpp"

#include "Log.hpp"
#include "Mmio.hpp"
#include "SocMap.hpp"

#include <atomic>

struct TlmmState
{
    Types::U32 cfg[Tlmm::NUM_GPIOS];
    Types::U32 io[Tlmm::NUM_GPIOS];
    Types::U32 intrCfg[Tlmm::NUM_GPIOS];
    Types::U32 intrStatus[Tlmm::NUM_GPIOS];
    bool inLevel[Tlmm::NUM_GPIOS];
    bool inLevelIdle[Tlmm::NUM_GPIOS];
    Types::U32 misc[Tlmm::MISC_WORDS];
    Types::U32 wakeIntEn[Tlmm::NUM_WAKE_INT_EN];
    bool irqAsserted;
};

static constexpr Types::U32 BITBANG_I2C_IDLE_HIGH_PINS[] = { 4, 5, 20, 21, 169, 170 };
static constexpr Types::U32 BITBANG_I2C_IDLE_HIGH_COUNT =
    static_cast<Types::U32>(sizeof(BITBANG_I2C_IDLE_HIGH_PINS) / sizeof(BITBANG_I2C_IDLE_HIGH_PINS[0]));

static constexpr Types::U32 GRIP_SENSOR_IRQ_IDLE_HIGH_PIN = 153;
static constexpr Types::U32 IFPMIC_JIG_DETECT_IDLE_HIGH_PIN = 176;

static TlmmState state;
static Tlmm::Config activeConfig;
static Irq::Line interruptLine = Irq::INVALID_LINE;
static Tlmm::OutputSink outputSinks[Tlmm::MAX_OUTPUT_SINKS] = {};
static void* outputSinkContexts[Tlmm::MAX_OUTPUT_SINKS] = {};
static Types::U32 outputSinkCount = 0;
static std::atomic<bool> stateGuard{false};

static bool pendingOutputValid = false;
static Types::U32 pendingOutputPin = 0;
static bool pendingOutputLevel = false;

static void AcquireGuard()
{
    while (stateGuard.exchange(true, std::memory_order_acquire))
    {
        while (stateGuard.load(std::memory_order_relaxed))
        {
        }
    }
}

static void ReleaseGuard()
{
    stateGuard.store(false, std::memory_order_release);
}

static void ClearStateLocked(bool keepIdleLevels)
{
    for (Types::U32 pin = 0; pin < Tlmm::NUM_GPIOS; ++pin)
    {
        state.cfg[pin] = 0;
        state.io[pin] = 0;
        state.intrCfg[pin] = 0;
        state.intrStatus[pin] = 0;

        if (!keepIdleLevels) state.inLevelIdle[pin] = false;

        state.inLevel[pin] = state.inLevelIdle[pin];
    }

    for (Types::U32 index = 0; index < Tlmm::MISC_WORDS; ++index)
    {
        state.misc[index] = 0;
    }

    for (Types::U32 index = 0; index < Tlmm::NUM_WAKE_INT_EN; ++index)
    {
        state.wakeIntEn[index] = 0;
    }

    state.irqAsserted = false;
}

static bool PadLevelLocked(Types::U32 pin)
{
    if (pin >= Tlmm::NUM_GPIOS) return false;
    if ((state.cfg[pin] & Tlmm::CTL_OE) != 0) return (state.io[pin] & Tlmm::IO_OUT) != 0;

    return state.inLevel[pin];
}

static bool DriveLevelLocked(Types::U32 pin)
{
    if (pin >= Tlmm::NUM_GPIOS) return true;
    if ((state.cfg[pin] & Tlmm::CTL_OE) != 0) return (state.io[pin] & Tlmm::IO_OUT) != 0;

    return true;
}

static void UpdateInterruptLocked()
{
    bool pending = false;

    for (Types::U32 pin = 0; pin < Tlmm::NUM_GPIOS; ++pin)
    {
        if ((state.intrCfg[pin] & Tlmm::INTR_ENABLE) == 0) continue;
        if ((state.intrStatus[pin] & Tlmm::INTR_STATUS_BIT) == 0) continue;

        pending = true;
        break;
    }

    if (pending == state.irqAsserted) return;

    state.irqAsserted = pending;

    if (interruptLine != Irq::INVALID_LINE) Irq::SetLevel(interruptLine, pending);
}

static void EvaluateInterruptLocked(Types::U32 pin, bool oldLevel, bool newLevel)
{
    if (pin >= Tlmm::NUM_GPIOS) return;

    const Types::U32 cfg = state.intrCfg[pin];
    if ((cfg & Tlmm::INTR_RAW_STATUS) == 0) return;

    const bool polarity = (cfg & Tlmm::INTR_POLARITY) != 0;
    const Types::U32 detection = (cfg >> Tlmm::INTR_DETECTION_SHIFT) & Tlmm::INTR_DETECTION_MASK;
    bool trigger = false;

    if (detection == Tlmm::DETECT_LEVEL) trigger = (newLevel == polarity);
    else if (detection == Tlmm::DETECT_EDGE_POS) trigger = !oldLevel && newLevel;
    else if (detection == Tlmm::DETECT_EDGE_NEG) trigger = oldLevel && !newLevel;
    else trigger = oldLevel != newLevel;

    if (!trigger) return;

    state.intrStatus[pin] |= Tlmm::INTR_STATUS_BIT;
    UpdateInterruptLocked();
}

static void SetPadLocked(Types::U32 pin, bool level)
{
    if (pin >= Tlmm::NUM_GPIOS) return;

    const bool previous = PadLevelLocked(pin);

    state.inLevel[pin] = level;

    if ((state.cfg[pin] & Tlmm::CTL_OE) != 0) return;
    if (previous == level) return;

    EvaluateInterruptLocked(pin, previous, level);
}

static void QueueOutputLocked(Types::U32 pin)
{
    pendingOutputValid = true;
    pendingOutputPin = pin;
    pendingOutputLevel = DriveLevelLocked(pin);
}

static void FlushOutput()
{
    if (!pendingOutputValid) return;

    const Types::U32 pin = pendingOutputPin;
    const bool level = pendingOutputLevel;

    pendingOutputValid = false;

    for (Types::U32 index = 0; index < outputSinkCount; ++index) outputSinks[index](outputSinkContexts[index], pin, level);
}

static void ClearOutputSinks()
{
    for (Types::U32 index = 0; index < Tlmm::MAX_OUTPUT_SINKS; ++index)
    {
        outputSinks[index] = nullptr;
        outputSinkContexts[index] = nullptr;
    }

    outputSinkCount = 0;
}

static Types::U64 ReadLocked(Types::U64 offset)
{
    Types::U32 pin = 0;
    Types::U64 reg = 0;

    if (Tlmm::DecodePin(offset, pin, reg))
    {
        if (reg == Tlmm::REG_CTL) return state.cfg[pin];
        if (reg == Tlmm::REG_IO) return (state.io[pin] & Tlmm::IO_OUT) | (PadLevelLocked(pin) ? Tlmm::IO_IN : 0u);
        if (reg == Tlmm::REG_INTR_CFG) return state.intrCfg[pin];
        if (reg == Tlmm::REG_INTR_STATUS) return state.intrStatus[pin];

        return 0;
    }

    if (offset >= Tlmm::WAKE_INT_EN_BASE && offset < Tlmm::WAKE_INT_EN_END)
    {
        const Types::U64 index = (offset - Tlmm::WAKE_INT_EN_BASE) / 4ull;
        if (index >= Tlmm::NUM_WAKE_INT_EN) return 0;

        return state.wakeIntEn[index];
    }

    if (offset == Tlmm::CHIP_IDENTITY_OFFSET) return Tlmm::CHIP_IDENTITY_KAILUA;

    if (offset < Tlmm::MISC_BYTES)
    {
        const Types::U64 index = offset / 4ull;
        if (index >= Tlmm::MISC_WORDS) return 0;

        return state.misc[index];
    }

    return 0;
}

static void WriteLocked(Types::U64 offset, Types::U32 value)
{
    Types::U32 pin = 0;
    Types::U64 reg = 0;

    if (Tlmm::DecodePin(offset, pin, reg))
    {
        if (reg == Tlmm::REG_CTL)
        {
            const bool previous = PadLevelLocked(pin);

            state.cfg[pin] = value;

            const bool level = PadLevelLocked(pin);

            QueueOutputLocked(pin);

            if (level != previous) EvaluateInterruptLocked(pin, previous, level);

            return;
        }

        if (reg == Tlmm::REG_IO)
        {
            const bool previous = PadLevelLocked(pin);

            state.io[pin] = value & Tlmm::IO_OUT;

            const bool level = PadLevelLocked(pin);

            QueueOutputLocked(pin);

            if (level != previous) EvaluateInterruptLocked(pin, previous, level);

            return;
        }

        if (reg == Tlmm::REG_INTR_CFG)
        {
            const Types::U32 previousCfg = state.intrCfg[pin];
            const bool rawRising = (previousCfg & Tlmm::INTR_RAW_STATUS) == 0 && (value & Tlmm::INTR_RAW_STATUS) != 0;

            state.intrCfg[pin] = value;

            const Types::U32 detection = (value >> Tlmm::INTR_DETECTION_SHIFT) & Tlmm::INTR_DETECTION_MASK;

            if (rawRising && detection == Tlmm::DETECT_LEVEL)
            {
                const bool level = PadLevelLocked(pin);
                EvaluateInterruptLocked(pin, level, level);
            }

            UpdateInterruptLocked();

            return;
        }

        if (reg == Tlmm::REG_INTR_STATUS)
        {
            state.intrStatus[pin] = value & Tlmm::INTR_STATUS_BIT;
            UpdateInterruptLocked();
        }

        return;
    }

    if (offset >= Tlmm::WAKE_INT_EN_BASE && offset < Tlmm::WAKE_INT_EN_END)
    {
        const Types::U64 index = (offset - Tlmm::WAKE_INT_EN_BASE) / 4ull;
        if (index >= Tlmm::NUM_WAKE_INT_EN) return;

        state.wakeIntEn[index] = value;

        return;
    }

    if (offset < Tlmm::MISC_BYTES)
    {
        const Types::U64 index = offset / 4ull;
        if (index >= Tlmm::MISC_WORDS) return;

        state.misc[index] = value;
    }
}

static Types::U64 MmioRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    return Tlmm::Read(offset, size, status);
}

static void MmioWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    Tlmm::Write(offset, value, size, status);
}

Tlmm::Config Tlmm::DefaultConfig()
{
    Tlmm::Config config;

    config.base = SocMap::TLMM_BASE;
    config.size = SocMap::TLMM_SIZE;
    config.interruptId = static_cast<Types::U32>(SocMap::TLMM_IRQ);
    config.registerMmio = true;

    return config;
}

Types::Status Tlmm::Initialise(const Tlmm::Config& config)
{
    activeConfig = config;
    ClearOutputSinks();
    pendingOutputValid = false;

    AcquireGuard();
    ClearStateLocked(false);
    ReleaseGuard();

    for (Types::U32 index = 0; index < BITBANG_I2C_IDLE_HIGH_COUNT; ++index)
    {
        Tlmm::SetInputIdle(BITBANG_I2C_IDLE_HIGH_PINS[index], true);
    }

    Tlmm::SetInputIdle(GRIP_SENSOR_IRQ_IDLE_HIGH_PIN, true);
    Tlmm::SetInputIdle(IFPMIC_JIG_DETECT_IDLE_HIGH_PIN, true);

    interruptLine = Irq::Allocate(Gic::SPI_BASE + config.interruptId, "tlmm");
    if (interruptLine == Irq::INVALID_LINE) LOG_WARN(Log::Category::Device, "tlmm: no interrupt line available");

    if (config.registerMmio)
    {
        Mmio::Region region;
        region.base = config.base;
        region.size = config.size;
        region.read = MmioRead;
        region.write = MmioWrite;
        region.context = nullptr;
        region.name = "tlmm";

        const Types::Status status = Mmio::Register(region);
        if (!Types::IsOk(status))
        {
            LOG_ERROR(Log::Category::Device, "tlmm: mmio registration failed (%s)", Types::StatusName(status));
            return status;
        }
    }

    LOG_INFO(Log::Category::Device, "tlmm: %u pins at 0x%llx irq %u", Tlmm::NUM_GPIOS,
             static_cast<unsigned long long>(config.base), config.interruptId);

    return Types::Status::Ok;
}

void Tlmm::Shutdown()
{
    AcquireGuard();
    ClearStateLocked(false);
    ReleaseGuard();

    ClearOutputSinks();
    pendingOutputValid = false;
    interruptLine = Irq::INVALID_LINE;
}

void Tlmm::Reset()
{
    AcquireGuard();
    ClearStateLocked(true);
    ReleaseGuard();

    if (interruptLine != Irq::INVALID_LINE) Irq::SetLevel(interruptLine, false);
}

Irq::Line Tlmm::InterruptLine()
{
    return interruptLine;
}

bool Tlmm::InterruptPending()
{
    return state.irqAsserted;
}

bool Tlmm::DecodePin(Types::U64 offset, Types::U32& pin, Types::U64& reg)
{
    if (offset >= Tlmm::PIN_BASE && offset < Tlmm::PIN_AREA_END)
    {
        const Types::U64 index = (offset - Tlmm::PIN_BASE) / Tlmm::PIN_STRIDE;
        if (index >= Tlmm::NUM_GPIOS) return false;

        pin = static_cast<Types::U32>(index);
        reg = offset & (Tlmm::PIN_STRIDE - 1ull);

        return true;
    }

    if (offset >= Tlmm::UFS_RESET_BASE && offset < Tlmm::UFS_RESET_BASE + Tlmm::PIN_STRIDE)
    {
        pin = Tlmm::UFS_RESET_PIN;
        reg = offset & (Tlmm::PIN_STRIDE - 1ull);

        return true;
    }

    return false;
}

Types::U64 Tlmm::Read(Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;

    if (offset >= activeConfig.size)
    {
        status = Types::Status::Unmapped;
        return 0;
    }

    const Types::U64 alignedOffset = offset & ~static_cast<Types::U64>(3);

    AcquireGuard();
    const Types::U64 value = ReadLocked(alignedOffset);
    ReleaseGuard();

    return value;
}

void Tlmm::Write(Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;

    if (offset >= activeConfig.size)
    {
        status = Types::Status::Unmapped;
        return;
    }

    const Types::U64 alignedOffset = offset & ~static_cast<Types::U64>(3);

    AcquireGuard();
    WriteLocked(alignedOffset, static_cast<Types::U32>(value & 0xFFFFFFFFull));
    ReleaseGuard();

    FlushOutput();
}

Types::Status Tlmm::AddOutputSink(Tlmm::OutputSink sink, void* context)
{
    if (!sink) return Types::Status::InvalidArgument;

    for (Types::U32 index = 0; index < outputSinkCount; ++index)
    {
        if (outputSinks[index] == sink && outputSinkContexts[index] == context) return Types::Status::Ok;
    }

    if (outputSinkCount == Tlmm::MAX_OUTPUT_SINKS) return Types::Status::OutOfMemory;

    outputSinks[outputSinkCount] = sink;
    outputSinkContexts[outputSinkCount] = context;
    ++outputSinkCount;

    return Types::Status::Ok;
}

bool Tlmm::SetInput(Types::U32 pin, bool level)
{
    if (pin >= Tlmm::NUM_GPIOS) return false;

    AcquireGuard();
    SetPadLocked(pin, level);
    ReleaseGuard();

    return true;
}

bool Tlmm::SetInputIdle(Types::U32 pin, bool level)
{
    if (pin >= Tlmm::NUM_GPIOS) return false;

    AcquireGuard();
    state.inLevelIdle[pin] = level;
    SetPadLocked(pin, level);
    ReleaseGuard();

    return true;
}

bool Tlmm::GetOutput(Types::U32 pin)
{
    if (pin >= Tlmm::NUM_GPIOS) return false;

    return (state.io[pin] & Tlmm::IO_OUT) != 0;
}

bool Tlmm::OutputEnabled(Types::U32 pin)
{
    if (pin >= Tlmm::NUM_GPIOS) return false;

    return (state.cfg[pin] & Tlmm::CTL_OE) != 0;
}

bool Tlmm::PadLevel(Types::U32 pin)
{
    if (pin >= Tlmm::NUM_GPIOS) return false;

    return PadLevelLocked(pin);
}

bool Tlmm::DriveLevel(Types::U32 pin)
{
    if (pin >= Tlmm::NUM_GPIOS) return true;

    return DriveLevelLocked(pin);
}

Types::U32 Tlmm::PinControl(Types::U32 pin)
{
    if (pin >= Tlmm::NUM_GPIOS) return 0;

    return state.cfg[pin];
}

Types::U32 Tlmm::PinInterruptStatus(Types::U32 pin)
{
    if (pin >= Tlmm::NUM_GPIOS) return 0;

    return state.intrStatus[pin];
}

Types::U32 Tlmm::MiscWord(Types::U32 index)
{
    if (index >= Tlmm::MISC_WORDS) return 0;

    return state.misc[index];
}

Types::U32 Tlmm::WakeInterruptEnable(Types::U32 index)
{
    if (index >= Tlmm::NUM_WAKE_INT_EN) return 0;

    return state.wakeIntEn[index];
}

void Tlmm::SaveState(Tlmm::SavedState& saved)
{
    AcquireGuard();

    for (Types::U32 pin = 0; pin < Tlmm::NUM_GPIOS; ++pin)
    {
        saved.cfg[pin] = state.cfg[pin];
        saved.io[pin] = state.io[pin];
        saved.intrCfg[pin] = state.intrCfg[pin];
        saved.intrStatus[pin] = state.intrStatus[pin];
        saved.inLevel[pin] = state.inLevel[pin] ? 1u : 0u;
        saved.inLevelIdle[pin] = state.inLevelIdle[pin] ? 1u : 0u;
    }

    for (Types::U32 index = 0; index < Tlmm::MISC_WORDS; ++index) saved.misc[index] = state.misc[index];

    for (Types::U32 index = 0; index < Tlmm::NUM_WAKE_INT_EN; ++index) saved.wakeIntEn[index] = state.wakeIntEn[index];

    saved.irqAsserted = state.irqAsserted ? 1u : 0u;
    saved.pendingOutputPin = pendingOutputPin;
    saved.pendingOutputValid = pendingOutputValid ? 1u : 0u;
    saved.pendingOutputLevel = pendingOutputLevel ? 1u : 0u;
    saved.padding[0] = 0;
    saved.padding[1] = 0;

    ReleaseGuard();
}

bool Tlmm::RestoreState(const Tlmm::SavedState& saved)
{
    if (saved.pendingOutputValid != 0 && saved.pendingOutputPin >= Tlmm::NUM_GPIOS) return false;

    AcquireGuard();

    for (Types::U32 pin = 0; pin < Tlmm::NUM_GPIOS; ++pin)
    {
        state.cfg[pin] = saved.cfg[pin];
        state.io[pin] = saved.io[pin];
        state.intrCfg[pin] = saved.intrCfg[pin];
        state.intrStatus[pin] = saved.intrStatus[pin];
        state.inLevel[pin] = saved.inLevel[pin] != 0;
        state.inLevelIdle[pin] = saved.inLevelIdle[pin] != 0;
    }

    for (Types::U32 index = 0; index < Tlmm::MISC_WORDS; ++index) state.misc[index] = saved.misc[index];

    for (Types::U32 index = 0; index < Tlmm::NUM_WAKE_INT_EN; ++index) state.wakeIntEn[index] = saved.wakeIntEn[index];

    state.irqAsserted = saved.irqAsserted != 0;
    pendingOutputPin = saved.pendingOutputPin;
    pendingOutputValid = saved.pendingOutputValid != 0;
    pendingOutputLevel = saved.pendingOutputLevel != 0;

    ReleaseGuard();

    return true;
}
