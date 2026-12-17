#pragma once

#include "Types.hpp"
#include "CpuState.hpp"

namespace Pbl
{
    static constexpr Types::U64 SHARED_DATA_ADDRESS = 0x149FF000ULL;
    static constexpr Types::U64 SHARED_DATA_BYTES = 0x1A0ULL;
    static constexpr Types::U32 SHARED_DATA_VERSION = 0x00010000u;
    static constexpr Types::U64 SHARED_ENTRIES_OFFSET = 8;
    static constexpr Types::U64 SHARED_ENTRY_BYTES = 24;
    static constexpr Types::U64 SHARED_ENTRY_VALUE_OFFSET = 8;
    static constexpr Types::U64 SHARED_ENTRY_VALID_OFFSET = 16;
    static constexpr Types::U32 SHARED_ENTRY_COUNT = static_cast<Types::U32>((SHARED_DATA_BYTES - SHARED_ENTRIES_OFFSET) / SHARED_ENTRY_BYTES);
    static constexpr Types::U32 SHARED_KEY_PATCH_VERSION = 1;
    static constexpr Types::U32 SHARED_KEY_CORE_FREQUENCY = 3;
    static constexpr Types::U32 SHARED_KEY_BOOT_DEVICE = 4;
    static constexpr Types::U32 SHARED_KEY_ALTERNATE_BOOT = 5;
    static constexpr Types::U32 SHARED_KEY_LOG_ADDRESS = 9;
    static constexpr Types::U32 SHARED_KEY_LOG_SIZE = 10;
    static constexpr Types::U64 XO_FREQUENCY_HZ = 19200000;
    static constexpr Types::U64 BOOT_DEVICE_UFS = 8;
    static constexpr Types::U32 SECTOR_BYTES = 4096;
    static constexpr Types::U64 TZ_HANDOFF_ADDRESS = 0x80000000ULL;
    static constexpr const char* XBL_PARTITION = "xbl";
    static constexpr const char* TZ_PARTITION = "tz";
    static constexpr const char* HYP_PARTITION = "hyp";

    Types::Status Boot(const char* diskPath, CpuState::Core& core);
    Types::Status BootTz(const char* diskPath, CpuState::Core& core);
    Types::Status LoadHyp(const char* diskPath);

    Types::U64 XblEntry();
    Types::U64 TzEntry();
    Types::U64 HypEntry();
}
