#include "Pdc.hpp"

#include "Gic.hpp"
#include "Irq.hpp"
#include "Mmio.hpp"
#include "SocMap.hpp"

static Pdc::SavedState state;
static Irq::Line lines[Pdc::PIN_COUNT];
static bool initialised;

static void Update(Types::U32 pin, bool previous)
{
    const bool enabled = state.connected[pin] && (state.enable[pin / 32u] & (1u << (pin % 32u))) != 0u;
    const auto config = state.config[pin] & 7u;
    const bool level = state.levels[pin];
    if (config == 0u || config == 4u)
    {
        Irq::SetLevel(lines[pin], enabled && level == (config == 4u));
        return;
    }
    Irq::SetLevel(lines[pin], false);
    if (!enabled || previous == level) return;
    if (config == 7u || (config == 2u && !level) || (config == 6u && level)) Irq::Pulse(lines[pin]);
}

static Types::U64 Read(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;
    if (offset & 3u) return 0;
    if (offset >= 0x10 && offset < 0x24) return state.enable[(offset - 0x10) / 4u];
    if (offset >= 0x110 && offset < 0x110 + Pdc::PIN_COUNT * 4u) return state.config[(offset - 0x110) / 4u];
    return 0;
}

static void Write(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;
    if (offset & 3u) return;
    if (offset >= 0x10 && offset < 0x24) state.enable[(offset - 0x10) / 4u] = value;
    if (offset >= 0x110 && offset < 0x110 + Pdc::PIN_COUNT * 4u) state.config[(offset - 0x110) / 4u] = value;
    for (Types::U32 pin = 0; pin < Pdc::PIN_COUNT; ++pin) Update(pin, state.levels[pin]);
}

Types::Status Pdc::Initialise()
{
    state = {};
    for (Types::U32 pin = 0; pin < PIN_COUNT; ++pin)
    {
        const auto spi = pin < 94u ? 480u + pin : pin < 125u ? 609u + pin - 94u
            : pin == 125u ? 63u : pin < 138u ? 716u + pin - 126u : 251u + pin - 138u;
        lines[pin] = Irq::Allocate(Gic::SPI_BASE + spi, "pdc");
        if (lines[pin] == Irq::INVALID_LINE) return Types::Status::OutOfMemory;
        state.levels[pin] = true;
    }
    const Mmio::Region region = { SocMap::PDC_BASE, SocMap::PDC_SIZE, Read, Write, nullptr, "pdc" };
    const auto status = Mmio::Register(region);
    initialised = Types::IsOk(status);
    return status;
}

void Pdc::Shutdown()
{
    initialised = false;
}

void Pdc::SetInput(Types::U32 pin, bool level)
{
    if (!initialised || pin >= PIN_COUNT) return;
    const bool previous = state.levels[pin];
    state.connected[pin] = true;
    state.levels[pin] = level;
    Update(pin, previous);
}

void Pdc::SaveState(SavedState& destination)
{
    destination = state;
}

bool Pdc::RestoreState(const SavedState& source)
{
    state = source;
    for (Types::U32 pin = 0; pin < PIN_COUNT; ++pin) Update(pin, state.levels[pin]);
    return true;
}
