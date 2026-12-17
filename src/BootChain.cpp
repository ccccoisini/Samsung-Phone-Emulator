#include "BootChain.hpp"

#include "Log.hpp"
#include "Memory.hpp"
#include "SocMap.hpp"

#include <mutex>

struct UnmodelledAccess
{
    Types::GuestPhys address;
    bool write;
};

static bool gEnabled = false;
static std::mutex gTraceLock;
static UnmodelledAccess gUnmodelled[BootChain::UNMODELLED_TRACE_CAPACITY];
static Types::U32 gUnmodelledCount = 0;
static bool gTraceFull = false;

void BootChain::SetEnabled(bool enabled)
{
    std::lock_guard<std::mutex> guard(gTraceLock);

    gEnabled = enabled;
    gUnmodelledCount = 0;
    gTraceFull = false;
}

static Types::U32 AccessBytes(Types::AccessSize size)
{
    return static_cast<Types::U32>(size);
}

void BootChain::NoteUnmodelled(Types::GuestPhys address, Types::U64 value, Types::AccessSize size, bool write)
{
    if (!gEnabled) return;

    std::lock_guard<std::mutex> guard(gTraceLock);

    for (Types::U32 index = 0; index < gUnmodelledCount; ++index)
    {
        if (gUnmodelled[index].address == address && gUnmodelled[index].write == write) return;
    }

    if (gUnmodelledCount >= BootChain::UNMODELLED_TRACE_CAPACITY)
    {
        if (!gTraceFull) LOG_WARN(Log::Category::Mmio, "bootchain: unmodelled access trace is full, further accesses are not reported");
        gTraceFull = true;
        return;
    }

    gUnmodelled[gUnmodelledCount].address = address;
    gUnmodelled[gUnmodelledCount].write = write;
    gUnmodelledCount = gUnmodelledCount + 1;

    if (write)
    {
        LOG_INFO(Log::Category::Mmio, "bootchain: unmodelled write%u 0x%09llx = 0x%llx", AccessBytes(size) * 8,
                 static_cast<unsigned long long>(address), static_cast<unsigned long long>(value));
        return;
    }

    LOG_INFO(Log::Category::Mmio, "bootchain: unmodelled read%u 0x%09llx", AccessBytes(size) * 8, static_cast<unsigned long long>(address));
}

Types::U32 BootChain::UnmodelledCount()
{
    std::lock_guard<std::mutex> guard(gTraceLock);

    return gUnmodelledCount;
}

bool BootChain::Enabled()
{
    return gEnabled;
}

Types::Status BootChain::ConfigureMemory(Types::U64 ramSize)
{
    if (ramSize < BootChain::MIN_RAM_SIZE) return Types::Status::InvalidArgument;
    if ((ramSize & Types::PAGE_MASK) != 0) return Types::Status::InvalidArgument;

    Memory::Config config = Memory::DefaultConfig();
    config.ramBase = SocMap::BOOT_CHAIN_DDR_LOW_BASE;
    config.ramSize = SocMap::BOOT_CHAIN_DDR_LOW_SIZE;

    Types::Status status = Memory::Initialise(config);
    if (!Types::IsOk(status)) return status;

    const Types::U64 highSize = ramSize - SocMap::BOOT_CHAIN_DDR_LOW_SIZE;

    if (highSize != 0)
    {
        status = Memory::AddBank(SocMap::BOOT_CHAIN_DDR_HIGH_BASE, highSize);
        if (!Types::IsOk(status)) return status;
    }

    status = Memory::AddBank(SocMap::SYS_IMEM_BASE, SocMap::SYS_IMEM_SIZE);
    if (!Types::IsOk(status)) return status;

    status = Memory::AddBank(SocMap::BOOT_IMEM_BASE, SocMap::BOOT_IMEM_SIZE);
    if (!Types::IsOk(status)) return status;

    status = Memory::AddBank(SocMap::SHRM_RAM_BASE, SocMap::SHRM_RAM_SIZE);
    if (!Types::IsOk(status)) return status;

    status = Memory::AddBank(SocMap::AOP_RAM_BASE, SocMap::AOP_RAM_SIZE);
    if (!Types::IsOk(status)) return status;

    status = Memory::AddBank(SocMap::CPUCP_RAM_BASE, SocMap::CPUCP_RAM_SIZE);
    if (!Types::IsOk(status)) return status;

    status = Memory::AddBank(SocMap::AOP_MSG_RAM_BASE, SocMap::AOP_MSG_RAM_SIZE);
    if (!Types::IsOk(status)) return status;

    status = Memory::AddBank(SocMap::SLEEP_STATS_BASE, Types::PAGE_SIZE);
    if (!Types::IsOk(status)) return status;

    LOG_INFO(Log::Category::Machine, "bootchain: ddr 0x%llx+0x%llx and 0x%llx+0x%llx, sys imem 0x%llx+0x%llx, boot imem 0x%llx+0x%llx",
             static_cast<unsigned long long>(SocMap::BOOT_CHAIN_DDR_LOW_BASE),
             static_cast<unsigned long long>(SocMap::BOOT_CHAIN_DDR_LOW_SIZE),
             static_cast<unsigned long long>(SocMap::BOOT_CHAIN_DDR_HIGH_BASE), static_cast<unsigned long long>(highSize),
             static_cast<unsigned long long>(SocMap::SYS_IMEM_BASE), static_cast<unsigned long long>(SocMap::SYS_IMEM_SIZE),
             static_cast<unsigned long long>(SocMap::BOOT_IMEM_BASE), static_cast<unsigned long long>(SocMap::BOOT_IMEM_SIZE));

    return Types::Status::Ok;
}
