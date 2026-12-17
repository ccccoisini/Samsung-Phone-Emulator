#include "Memory.hpp"

#include "Log.hpp"

#include <cstring>
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>

static constexpr Types::U64 DEFAULT_RAM_BASE = 0x80000000ULL;
static constexpr Types::U64 DEFAULT_RAM_SIZE = 8ULL * 1024ULL * 1024ULL * 1024ULL;
static Types::GuestPhys watchAddress = 0;
static constexpr Types::U64 LOAD_CHUNK_SIZE = 8ULL * 1024ULL * 1024ULL;

struct RamBank
{
    Types::U64 base;
    Types::U64 size;
    Types::U8* host;
};

static Memory::Config activeConfig = {};
static RamBank banks[Memory::MAX_BANKS] = {};
static Types::U32 bankCount = 0;

static bool IsValidAccessSize(Types::AccessSize size)
{
    return size == Types::AccessSize::Byte || size == Types::AccessSize::Half || size == Types::AccessSize::Word
        || size == Types::AccessSize::Doubleword;
}

static Types::U64 primaryBase = 0;
static Types::U64 primarySize = 0;
static RamBank* primaryBank = nullptr;

static RamBank* FindBankBeyondPrimary(Types::GuestPhys address, Types::U64 length)
{
    for (Types::U32 index = 1; index < bankCount; ++index)
    {
        RamBank& bank = banks[index];

        if (!bank.host) continue;

        const Types::U64 offset = address - bank.base;

        if (offset >= bank.size) continue;
        if (length > bank.size - offset) continue;

        return &bank;
    }

    return nullptr;
}

__attribute__((always_inline)) static inline RamBank* FindBank(Types::GuestPhys address, Types::U64 length)
{
    const Types::U64 offset = address - primaryBase;

    if (offset < primarySize && length <= primarySize - offset) return primaryBank;
    if (bankCount < 2) return nullptr;

    return FindBankBeyondPrimary(address, length);
}

static void RefreshPrimaryBank()
{
    if (bankCount == 0 || banks[0].host == nullptr)
    {
        primaryBase = 0;
        primarySize = 0;
        primaryBank = nullptr;
        return;
    }

    primaryBase = banks[0].base;
    primarySize = banks[0].size;
    primaryBank = &banks[0];
}

static bool RangeInRam(Types::GuestPhys address, Types::U64 length)
{
    if (length == 0) return bankCount != 0;

    return FindBank(address, length) != nullptr;
}

static Types::U8* HostFor(Types::GuestPhys address, Types::U64 length)
{
    RamBank* bank = FindBank(address, length);

    if (!bank) return nullptr;

    return bank->host + (address - bank->base);
}

static bool AllocateBank(Types::U64 base, Types::U64 size, RamBank& bank)
{
    bank.base = base;
    bank.size = size;
    bank.host = nullptr;

    void* mapped = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);

    if (mapped == MAP_FAILED) return false;

    bank.host = static_cast<Types::U8*>(mapped);

    return true;
}

static bool BankOverlaps(Types::U64 base, Types::U64 size)
{
    for (Types::U32 index = 0; index < bankCount; ++index)
    {
        const RamBank& bank = banks[index];

        if (base + size <= bank.base) continue;
        if (bank.base + bank.size <= base) continue;

        return true;
    }

    return false;
}

Memory::Config Memory::DefaultConfig()
{
    Memory::Config config = {};

    config.ramBase = DEFAULT_RAM_BASE;
    config.ramSize = DEFAULT_RAM_SIZE;

    return config;
}

Types::Status Memory::Initialise(const Memory::Config& config)
{
    if (config.ramSize == 0) return Types::Status::InvalidArgument;
    if ((config.ramSize & Types::PAGE_MASK) != 0) return Types::Status::InvalidArgument;
    if ((config.ramBase & Types::PAGE_MASK) != 0) return Types::Status::InvalidArgument;
    if (config.ramSize > ~config.ramBase) return Types::Status::InvalidArgument;

    Memory::Shutdown();

    if (!AllocateBank(config.ramBase, config.ramSize, banks[0]))
    {
        banks[0] = {};
        return Types::Status::OutOfMemory;
    }

    bankCount = 1;
    activeConfig = config;

    RefreshPrimaryBank();

    return Types::Status::Ok;
}

void Memory::Shutdown()
{
    for (Types::U32 index = 0; index < bankCount; ++index)
    {
        RamBank& bank = banks[index];

        if (bank.host) munmap(bank.host, bank.size);

        bank = {};
    }

    bankCount = 0;
    activeConfig = {};

    RefreshPrimaryBank();
}

Types::Status Memory::AddBank(Types::U64 base, Types::U64 size)
{
    if (bankCount == 0) return Types::Status::Unsupported;
    if (bankCount >= Memory::MAX_BANKS) return Types::Status::OutOfMemory;
    if (size == 0) return Types::Status::InvalidArgument;
    if ((size & Types::PAGE_MASK) != 0) return Types::Status::InvalidArgument;
    if ((base & Types::PAGE_MASK) != 0) return Types::Status::InvalidArgument;
    if (size > ~base) return Types::Status::InvalidArgument;
    if (BankOverlaps(base, size)) return Types::Status::InvalidArgument;

    if (!AllocateBank(base, size, banks[bankCount]))
    {
        banks[bankCount] = {};
        return Types::Status::OutOfMemory;
    }

    bankCount = bankCount + 1;

    RefreshPrimaryBank();

    return Types::Status::Ok;
}

Types::Status Memory::DiscardBank(Types::U64 base)
{
    for (Types::U32 index = 0; index < bankCount; ++index)
    {
        RamBank& bank = banks[index];
        if (bank.base != base) continue;

        void* mapped = mmap(bank.host, bank.size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0);

        return mapped == bank.host ? Types::Status::Ok : Types::Status::OutOfMemory;
    }

    return Types::Status::NotFound;
}

Types::U32 Memory::BankCount()
{
    return bankCount;
}

bool Memory::BankAt(Types::U32 index, Types::U64& base, Types::U64& size)
{
    if (index >= bankCount) return false;

    base = banks[index].base;
    size = banks[index].size;

    return true;
}

bool Memory::IsRam(Types::GuestPhys address)
{
    return RangeInRam(address, 1);
}

Types::HostPtr Memory::HostPointer(Types::GuestPhys address)
{
    return HostFor(address, 1);
}

Types::HostPtr Memory::ResolveHost(Types::GuestPhys address, Types::U64 length)
{
    return HostFor(address, length);
}

Types::U64 Memory::ReadPhys(Types::GuestPhys address, Types::AccessSize size, Types::Status& status)
{
    if (!IsValidAccessSize(size))
    {
        status = Types::Status::Unsupported;
        return 0;
    }

    const Types::U64 length = static_cast<Types::U64>(size);
    const Types::U8* host = HostFor(address, length);

    if (!host)
    {
        status = Types::Status::Unmapped;
        return 0;
    }

    status = Types::Status::Ok;

    if (length == 8)
    {
        Types::U64 value = 0;
        std::memcpy(&value, host, 8);
        return value;
    }

    if (length == 4)
    {
        Types::U32 value = 0;
        std::memcpy(&value, host, 4);
        return value;
    }

    if (length == 2)
    {
        Types::U16 value = 0;
        std::memcpy(&value, host, 2);
        return value;
    }

    return *host;
}

void Memory::WritePhys(Types::GuestPhys address, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    if (!IsValidAccessSize(size))
    {
        status = Types::Status::Unsupported;
        return;
    }

    const Types::U64 length = static_cast<Types::U64>(size);
    Types::U8* host = HostFor(address, length);

    if (!host)
    {
        status = Types::Status::Unmapped;
        return;
    }

    status = Types::Status::Ok;

    if (length == 8)
    {
        std::memcpy(host, &value, 8);
        return;
    }

    if (length == 4)
    {
        const Types::U32 narrow = static_cast<Types::U32>(value);
        std::memcpy(host, &narrow, 4);
        return;
    }

    if (length == 2)
    {
        const Types::U16 narrow = static_cast<Types::U16>(value);
        std::memcpy(host, &narrow, 2);
        return;
    }

    *host = static_cast<Types::U8>(value);
}

Types::Status Memory::ReadBlock(Types::GuestPhys address, void* destination, Types::U64 length)
{
    if (length == 0) return Types::Status::Ok;
    if (!destination) return Types::Status::InvalidArgument;
    if (!RangeInRam(address, length)) return Types::Status::Unmapped;

    std::memcpy(destination, HostFor(address, length), length);

    return Types::Status::Ok;
}

Types::Status Memory::WriteBlock(Types::GuestPhys address, const void* source, Types::U64 length)
{
    if (length == 0) return Types::Status::Ok;
    if (!source) return Types::Status::InvalidArgument;
    if (!RangeInRam(address, length)) return Types::Status::Unmapped;

    if (watchAddress != 0 && address < watchAddress + 4 && address + length > watchAddress)
    {
        LOG_INFO(Log::Category::General, "watch: block write of 0x%llx bytes at 0x%llx covers 0x%llx",
                 static_cast<unsigned long long>(length), static_cast<unsigned long long>(address),
                 static_cast<unsigned long long>(watchAddress));
    }

    std::memcpy(HostFor(address, length), source, length);

    return Types::Status::Ok;
}

void Memory::SetWriteWatch(Types::GuestPhys address)
{
    watchAddress = address;
}

Types::Status Memory::LoadImage(const char* path, Types::GuestPhys address)
{
    if (!path) return Types::Status::InvalidArgument;
    if (bankCount == 0) return Types::Status::Unmapped;

    const int fileDescriptor = open(path, O_RDONLY | O_CLOEXEC);

    if (fileDescriptor < 0) return Types::Status::NotFound;

    struct stat information = {};

    if (fstat(fileDescriptor, &information) != 0)
    {
        close(fileDescriptor);
        return Types::Status::NotFound;
    }

    if (!S_ISREG(information.st_mode))
    {
        close(fileDescriptor);
        return Types::Status::InvalidArgument;
    }

    const Types::U64 length = static_cast<Types::U64>(information.st_size);

    if (length == 0)
    {
        close(fileDescriptor);
        return Types::Status::InvalidArgument;
    }

    Types::U8* cursor = HostFor(address, length);

    if (!cursor)
    {
        close(fileDescriptor);
        return Types::Status::Unmapped;
    }

    Types::U64 remaining = length;

    while (remaining > 0)
    {
        const Types::U64 request = remaining < LOAD_CHUNK_SIZE ? remaining : LOAD_CHUNK_SIZE;
        const ssize_t received = read(fileDescriptor, cursor, static_cast<size_t>(request));

        if (received < 0)
        {
            if (errno == EINTR) continue;

            close(fileDescriptor);
            return Types::Status::Fault;
        }

        if (received == 0) break;

        cursor += received;
        remaining -= static_cast<Types::U64>(received);
    }

    close(fileDescriptor);

    if (remaining != 0) return Types::Status::Fault;

    return Types::Status::Ok;
}
