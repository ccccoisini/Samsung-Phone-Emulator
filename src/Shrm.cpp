#include "Shrm.hpp"

#include "Ddrss.hpp"
#include "Log.hpp"
#include "Memory.hpp"
#include "Mmio.hpp"
#include "SocMap.hpp"

#include <cstring>

struct ShrmState
{
    Types::U32 sproc[Shrm::SPROC_WORDS];
    bool booted;
};

static ShrmState state;
static Types::U32 registeredCount = 0;

static Types::U32 DataWord(Types::U64 offset)
{
    Types::U32 value = 0;
    Types::Status status = Memory::ReadBlock(SocMap::SHRM_RAM_BASE + Shrm::DATA_RAM_OFFSET + offset, &value, sizeof(value));

    return Types::IsOk(status) ? value : 0;
}

static void StoreDataWord(Types::U64 offset, Types::U32 value)
{
    Memory::WriteBlock(SocMap::SHRM_RAM_BASE + Shrm::DATA_RAM_OFFSET + offset, &value, sizeof(value));
}

static void PublishClockState()
{
    StoreDataWord(Shrm::DATA_ACTIVE_SET, Ddrss::ActiveSet());
    StoreDataWord(Shrm::DATA_PERIOD_TAPS, Shrm::PERIOD_TAPS);
}

static void Boot()
{
    if (state.booted) return;

    const Types::U32 major = DataWord(Shrm::DATA_VERSION_MAJOR);
    const Types::U32 minor = DataWord(Shrm::DATA_VERSION_MINOR);

    StoreDataWord(Shrm::DATA_REPLY_MAJOR, major);
    StoreDataWord(Shrm::DATA_REPLY_STATUS, 0);
    StoreDataWord(Shrm::DATA_REPLY_MINOR, minor);

    state.sproc[Shrm::SPROC_BOOT_STATUS / 4] |= Shrm::BOOT_STATUS_READY;
    state.booted = true;
    PublishClockState();

    LOG_INFO(Log::Category::Device, "shrm: released from reset, firmware interface version 0x%x.0x%x acknowledged", major, minor);
}

static void Acknowledge()
{
    const Types::U32 command = state.sproc[Shrm::SPROC_COMMAND_WORD / 4];

    state.sproc[Shrm::SPROC_COMMAND_RESPONSE / 4] = (command & Shrm::COMMAND_ACK_MASK) | Shrm::COMMAND_ACK_BITS;

    const Types::U32 group = (command >> Shrm::COMMAND_GROUP_SHIFT) & Shrm::COMMAND_FIELD_MASK;
    const Types::U32 phase = (command >> Shrm::COMMAND_PHASE_SHIFT) & Shrm::COMMAND_FIELD_MASK;

    if (group != Shrm::GROUP_CLOCK_SWITCH || phase != Shrm::PHASE_SWITCH) return;

    const Types::U32 plan = command & Shrm::COMMAND_PLAN_MASK;

    Ddrss::NoteFrequencySwitch();
    PublishClockState();

    if (plan < Shrm::CLOCK_PLAN_COUNT)
    {
        Ddrss::NoteClockPeriod(DataWord(Shrm::DATA_CLOCK_PLANS + plan * Shrm::CLOCK_PLAN_STRIDE + Shrm::CLOCK_PLAN_PERIOD));
    }

    LOG_DEBUG(Log::Category::Device, "shrm: command 0x%08x acknowledged", command);
}

static Types::U64 SprocRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;
    if (offset >= Shrm::SPROC_SIZE || (offset & 3) != 0) return 0;

    return state.sproc[offset / 4];
}

static void SprocWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;
    if (offset >= Shrm::SPROC_SIZE || (offset & 3) != 0) return;

    LOG_DEBUG(Log::Category::Device, "shrm: sproc +0x%llx = 0x%llx", static_cast<unsigned long long>(offset), static_cast<unsigned long long>(value));

    if (offset == Shrm::SPROC_BOOT_STATUS) return;
    if (offset == Shrm::SPROC_COMMAND_RESPONSE) return;

    state.sproc[offset / 4] = static_cast<Types::U32>(value);

    if (offset == Shrm::SPROC_COMMAND_TRIGGER && (value & Shrm::COMMAND_TRIGGER_BIT) != 0) Acknowledge();
}

void Shrm::NoteRunControl(Types::U32 value)
{
    if ((value & Shrm::RUN_ENABLE) != 0) Boot();
}

Types::Status Shrm::Initialise()
{
    std::memset(&state, 0, sizeof(state));
    registeredCount = 0;

    const Mmio::Region sproc = { SocMap::SHRM_SPROC_BASE, Shrm::SPROC_SIZE, SprocRead, SprocWrite, nullptr, "shrm-sproc" };
    Types::Status status = Mmio::Register(sproc);
    if (!Types::IsOk(status)) return status;

    registeredCount = registeredCount + 1;

    LOG_INFO(Log::Category::Device, "shrm: sproc at 0x%llx", static_cast<unsigned long long>(SocMap::SHRM_SPROC_BASE));

    return Types::Status::Ok;
}

void Shrm::Shutdown()
{
    std::memset(&state, 0, sizeof(state));
    registeredCount = 0;
}

Types::U32 Shrm::RegionCount()
{
    return 1;
}

bool Shrm::Booted()
{
    return state.booted;
}

void Shrm::SaveState(Shrm::SavedState& destination)
{
    std::memcpy(destination.sproc, state.sproc, sizeof(state.sproc));
    destination.booted = state.booted ? 1u : 0u;
}

bool Shrm::RestoreState(const Shrm::SavedState& source)
{
    std::memcpy(state.sproc, source.sproc, sizeof(state.sproc));
    state.booted = source.booted != 0;

    return true;
}
