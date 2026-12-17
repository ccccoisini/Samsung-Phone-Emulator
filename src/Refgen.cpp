#include "Refgen.hpp"

#include "Log.hpp"
#include "Mmio.hpp"
#include "SocMap.hpp"

#include <cstring>

struct RefgenBlock
{
    Types::U32 regs[Refgen::REGISTER_WORDS];
};

static const Types::GuestPhys INSTANCE_BASES[Refgen::INSTANCE_COUNT] =
{
    SocMap::REFGEN0_BASE, SocMap::REFGEN1_BASE, SocMap::REFGEN2_BASE
};

static const char* const INSTANCE_NAMES[Refgen::INSTANCE_COUNT] = { "refgen0", "refgen1", "refgen2" };

static RefgenBlock blocks[Refgen::INSTANCE_COUNT];
static Types::U32 registeredCount = 0;

static Types::U64 Read(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;

    const RefgenBlock* block = static_cast<const RefgenBlock*>(context);
    if (offset >= Refgen::BLOCK_SIZE || (offset & 3) != 0) return 0;

    const Types::U32 value = block->regs[offset / 4];
    if (offset == Refgen::STATUS_OFFSET) return value | Refgen::STATUS_READY;

    return value;
}

static void Write(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;

    RefgenBlock* block = static_cast<RefgenBlock*>(context);
    if (offset >= Refgen::BLOCK_SIZE || (offset & 3) != 0) return;

    block->regs[offset / 4] = static_cast<Types::U32>(value);
}

Types::Status Refgen::Initialise()
{
    std::memset(blocks, 0, sizeof(blocks));
    registeredCount = 0;

    for (Types::U32 instance = 0; instance < Refgen::INSTANCE_COUNT; ++instance)
    {
        const Mmio::Region region = { INSTANCE_BASES[instance], Refgen::BLOCK_SIZE, Read, Write, &blocks[instance], INSTANCE_NAMES[instance] };
        const Types::Status status = Mmio::Register(region);

        if (!Types::IsOk(status))
        {
            LOG_ERROR(Log::Category::Device, "refgen: %s registration failed (%s)", INSTANCE_NAMES[instance], Types::StatusName(status));
            return status;
        }

        registeredCount = registeredCount + 1;
    }

    LOG_INFO(Log::Category::Device, "refgen: %u reference generators registered", registeredCount);

    return Types::Status::Ok;
}

void Refgen::Shutdown()
{
    std::memset(blocks, 0, sizeof(blocks));
    registeredCount = 0;
}

Types::U32 Refgen::RegionCount()
{
    return Refgen::INSTANCE_COUNT;
}

Types::GuestPhys Refgen::InstanceBase(Types::U32 instance)
{
    if (instance >= Refgen::INSTANCE_COUNT) return 0;

    return INSTANCE_BASES[instance];
}

void Refgen::SaveState(Refgen::SavedState& destination)
{
    for (Types::U32 instance = 0; instance < Refgen::INSTANCE_COUNT; ++instance)
    {
        std::memcpy(destination.regs[instance], blocks[instance].regs, sizeof(blocks[instance].regs));
    }
}

bool Refgen::RestoreState(const Refgen::SavedState& source)
{
    for (Types::U32 instance = 0; instance < Refgen::INSTANCE_COUNT; ++instance)
    {
        std::memcpy(blocks[instance].regs, source.regs[instance], sizeof(blocks[instance].regs));
    }

    return true;
}
