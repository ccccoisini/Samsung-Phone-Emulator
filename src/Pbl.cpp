#include "Pbl.hpp"

#include "Firmware.hpp"
#include "Log.hpp"
#include "Memory.hpp"
#include "Mmio.hpp"
#include "SocMap.hpp"
#include "Ufs.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>

static constexpr Types::U8 EL3 = 3;
static constexpr Types::U8 DAIF_MASK_ALL = 0x0F;

static Types::U64 gXblEntry = 0;

static bool ReadDisk(void* context, Types::U64 offset, void* destination, Types::U64 length)
{
    const int descriptor = *static_cast<const int*>(context);
    Types::U8* bytes = static_cast<Types::U8*>(destination);

    while (length != 0)
    {
        const ssize_t got = pread(descriptor, bytes, length, static_cast<off_t>(offset));
        if (got <= 0) return false;

        bytes = bytes + got;
        offset = offset + static_cast<Types::U64>(got);
        length = length - static_cast<Types::U64>(got);
    }

    return true;
}

static void PutSharedEntry(Types::U8* shared, Types::U32 key, Types::U64 value)
{
    Types::U8* entry = shared + Pbl::SHARED_ENTRIES_OFFSET + static_cast<Types::U64>(key) * Pbl::SHARED_ENTRY_BYTES;

    std::memcpy(entry + Pbl::SHARED_ENTRY_VALUE_OFFSET, &value, sizeof(value));
    entry[Pbl::SHARED_ENTRY_VALID_OFFSET] = 1;
}

static Types::Status WriteSharedData()
{
    Types::U8 shared[Pbl::SHARED_DATA_BYTES] = {};
    const Types::U32 version = Pbl::SHARED_DATA_VERSION;
    const Types::U32 count = Pbl::SHARED_ENTRY_COUNT;

    std::memcpy(shared, &version, sizeof(version));
    std::memcpy(shared + sizeof(version), &count, sizeof(count));

    PutSharedEntry(shared, Pbl::SHARED_KEY_PATCH_VERSION, 0);
    PutSharedEntry(shared, Pbl::SHARED_KEY_CORE_FREQUENCY, Pbl::XO_FREQUENCY_HZ);
    PutSharedEntry(shared, Pbl::SHARED_KEY_BOOT_DEVICE, Pbl::BOOT_DEVICE_UFS);
    PutSharedEntry(shared, Pbl::SHARED_KEY_ALTERNATE_BOOT, 0);
    PutSharedEntry(shared, Pbl::SHARED_KEY_LOG_ADDRESS, 0);
    PutSharedEntry(shared, Pbl::SHARED_KEY_LOG_SIZE, 0);

    return Memory::WriteBlock(Pbl::SHARED_DATA_ADDRESS, shared, sizeof(shared));
}

static Types::Status WriteUfs(Types::U64 offset, Types::U32 value)
{
    Types::Status status = Types::Status::Ok;
    Mmio::Write(SocMap::UFS_BASE + offset, value, Types::AccessSize::Word, status);

    return status;
}

static Types::Status BringUpStorage()
{
    Types::Status status = Ufs::UsePartitionedLuns();

    if (!Types::IsOk(status))
    {
        LOG_ERROR(Log::Category::Machine, "pbl: the boot device's partition table could not be split into its logical units (%s)",
                  Types::StatusName(status));
        return status;
    }

    status = WriteUfs(Ufs::REG_HCE, Ufs::HCE_ENABLE);
    if (!Types::IsOk(status)) return status;

    Ufs::SettleEnable();

    status = WriteUfs(Ufs::REG_UICCMDARG1, 0);
    if (Types::IsOk(status)) status = WriteUfs(Ufs::REG_UICCMDARG2, 0);
    if (Types::IsOk(status)) status = WriteUfs(Ufs::REG_UICCMDARG3, 0);
    if (Types::IsOk(status)) status = WriteUfs(Ufs::REG_UICCMD, Ufs::UIC_DME_LINKSTARTUP);
    if (Types::IsOk(status)) status = WriteUfs(Ufs::REG_IS, 0xFFFFFFFFu);
    if (Types::IsOk(status)) status = WriteUfs(Ufs::REG_UTRLRSR, 1);
    if (Types::IsOk(status)) status = WriteUfs(Ufs::REG_UTMRLRSR, 1);
    if (!Types::IsOk(status)) return status;

    LOG_INFO(Log::Category::Machine, "pbl: ufs host controller enabled and the link started for the boot device");

    return Types::Status::Ok;
}

static Types::Status LoadImage(int descriptor, const char* name, Firmware::Image& image)
{
    Firmware::Partition partition = {};
    Types::Status status = Firmware::FindPartition(ReadDisk, &descriptor, Pbl::SECTOR_BYTES, name, partition);

    if (!Types::IsOk(status))
    {
        LOG_ERROR(Log::Category::Machine, "pbl: no %s partition in the disk's GPT (%s)", name, Types::StatusName(status));
        return status;
    }

    Types::U8* bytes = static_cast<Types::U8*>(std::malloc(partition.size));
    if (!bytes) return Types::Status::OutOfMemory;

    if (!ReadDisk(&descriptor, partition.offset, bytes, partition.size))
    {
        std::free(bytes);
        LOG_ERROR(Log::Category::Machine, "pbl: the %s partition could not be read", name);
        return Types::Status::Fault;
    }

    status = Firmware::FindElf(bytes, partition.size, Firmware::MACHINE_AARCH64, image);

    if (Types::IsOk(status)) status = Firmware::LoadSegments(bytes, partition.size, image);

    std::free(bytes);

    if (!Types::IsOk(status))
    {
        LOG_ERROR(Log::Category::Machine, "pbl: the AArch64 %s image could not be loaded (%s)", name, Types::StatusName(status));
        return status;
    }

    LOG_INFO(Log::Category::Machine, "pbl: %s loaded from partition offset 0x%llx, base 0x%llx, %u segments, entry 0x%llx",
             name, static_cast<unsigned long long>(partition.offset), static_cast<unsigned long long>(image.base),
             image.segmentCount, static_cast<unsigned long long>(image.entry));

    return Types::Status::Ok;
}

Types::Status Pbl::Boot(const char* diskPath, CpuState::Core& core)
{
    gXblEntry = 0;

    if (!diskPath) return Types::Status::InvalidArgument;

    const int descriptor = open(diskPath, O_RDONLY);

    if (descriptor < 0)
    {
        LOG_ERROR(Log::Category::Machine, "pbl: boot device %s could not be opened", diskPath);
        return Types::Status::NotFound;
    }

    Types::Status status = BringUpStorage();

    if (!Types::IsOk(status))
    {
        close(descriptor);
        return status;
    }

    Firmware::Image image = {};
    status = LoadImage(descriptor, Pbl::XBL_PARTITION, image);
    close(descriptor);

    if (!Types::IsOk(status)) return status;

    status = WriteSharedData();
    if (!Types::IsOk(status)) return status;

    Mmio::Write(SocMap::QTIMER_BASE, Pbl::XO_FREQUENCY_HZ, Types::AccessSize::Word, status);
    if (!Types::IsOk(status)) return status;

    const Types::U32 index = core.coreIndex;
    CpuState::Reset(core, index);

    core.currentEl = EL3;
    core.spSel = 1;
    core.daif = DAIF_MASK_ALL;
    core.pc = image.entry;
    core.x[0] = Pbl::SHARED_DATA_ADDRESS;

    gXblEntry = image.entry;

    LOG_INFO(Log::Category::Machine, "pbl: entering XBL_SC at 0x%llx in EL3 with shared data at 0x%llx",
             static_cast<unsigned long long>(image.entry), static_cast<unsigned long long>(Pbl::SHARED_DATA_ADDRESS));

    return Types::Status::Ok;
}

Types::U64 Pbl::XblEntry()
{
    return gXblEntry;
}

static Types::U64 gTzEntry = 0;

Types::Status Pbl::BootTz(const char* diskPath, CpuState::Core& core)
{
    gTzEntry = 0;

    if (!diskPath) return Types::Status::InvalidArgument;

    const int descriptor = open(diskPath, O_RDONLY);

    if (descriptor < 0)
    {
        LOG_ERROR(Log::Category::Machine, "pbl: boot device %s could not be opened", diskPath);
        return Types::Status::NotFound;
    }

    Firmware::Image image = {};
    Types::Status status = LoadImage(descriptor, Pbl::TZ_PARTITION, image);
    close(descriptor);

    if (!Types::IsOk(status)) return status;

    Mmio::Write(SocMap::QTIMER_BASE, Pbl::XO_FREQUENCY_HZ, Types::AccessSize::Word, status);
    if (!Types::IsOk(status)) return status;

    const Types::U32 index = core.coreIndex;
    CpuState::Reset(core, index);

    core.currentEl = EL3;
    core.spSel = 1;
    core.daif = DAIF_MASK_ALL;
    core.pc = image.entry;
    core.x[0] = Pbl::TZ_HANDOFF_ADDRESS;

    gTzEntry = image.entry;

    LOG_INFO(Log::Category::Machine, "pbl: cold-booting TrustZone at 0x%llx in EL3 (direct image load, XBL bypassed)",
             static_cast<unsigned long long>(image.entry));

    return Types::Status::Ok;
}

static Types::U64 gHypEntry = 0;

Types::Status Pbl::LoadHyp(const char* diskPath)
{
    gHypEntry = 0;

    if (!diskPath) return Types::Status::InvalidArgument;

    const int descriptor = open(diskPath, O_RDONLY);

    if (descriptor < 0)
    {
        LOG_ERROR(Log::Category::Machine, "pbl: boot device %s could not be opened", diskPath);
        return Types::Status::NotFound;
    }

    Firmware::Image image = {};
    const Types::Status status = LoadImage(descriptor, Pbl::HYP_PARTITION, image);
    close(descriptor);

    if (!Types::IsOk(status)) return status;

    gHypEntry = image.entry;

    LOG_INFO(Log::Category::Machine, "pbl: loaded Gunyah hypervisor at entry 0x%llx (direct image load, XBL bypassed)",
             static_cast<unsigned long long>(image.entry));

    return Types::Status::Ok;
}

Types::U64 Pbl::HypEntry()
{
    return gHypEntry;
}

Types::U64 Pbl::TzEntry()
{
    return gTzEntry;
}
