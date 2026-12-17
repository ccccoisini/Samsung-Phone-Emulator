#pragma once

#include "Types.hpp"

namespace Smem
{
    static constexpr Types::U16 GLOBAL_HOST = 0xFFFEu;
    static constexpr Types::U16 HOST_APPS = 0u;
    static constexpr Types::U16 HOST_MODEM = 1u;
    static constexpr Types::U16 HOST_ADSP = 2u;
    static constexpr Types::U16 HOST_CDSP = 5u;
    static constexpr Types::U16 HOST_SPSS = 8u;
    static constexpr Types::U32 EDGE_COUNT = 4u;

    static constexpr Types::U16 PRIVATE_CANARY = 0xA5A5u;
    static constexpr Types::U32 PARTITION_HEADER_BYTES = 32u;
    static constexpr Types::U32 PRIVATE_ENTRY_BYTES = 16u;
    static constexpr Types::U32 PTABLE_HEADER_BYTES = 32u;
    static constexpr Types::U32 PTABLE_ENTRY_BYTES = 48u;
    static constexpr Types::U32 SMEM_INFO_BYTES = 32u;
    static constexpr Types::U32 MAX_WALK_ENTRIES = 64u;

    static constexpr Types::U64 GLOBAL_PARTITION_OFFSET = 0x1000ull;
    static constexpr Types::U32 GLOBAL_PARTITION_SIZE = 0x000BF000u;
    static constexpr Types::U64 PARTITION0_OFFSET = 0x000C0000ull;
    static constexpr Types::U32 PARTITION_SIZE = 0x0003F000u;
    static constexpr Types::U64 PTABLE_TAIL_OFFSET = 0x1000ull;

    static constexpr Types::U64 HEADER_INITIALISED_OFFSET = 0x00C0ull;
    static constexpr Types::U64 HEADER_FREE_OFFSET = 0x00C4ull;
    static constexpr Types::U64 HEADER_AVAILABLE_OFFSET = 0x00C8ull;
    static constexpr Types::U64 HEADER_VERSION_OFFSET = 0x0040ull;
    static constexpr Types::U64 HEADER_TOC_OFFSET = 0x00D0ull;
    static constexpr Types::U32 HEADER_TOC_ENTRY_BYTES = 16u;
    static constexpr Types::U64 LEGACY_HEAP_OFFSET = 0x2000ull;
    static constexpr Types::U32 GLOBAL_PART_VERSION = 12u;
    static constexpr Types::U32 GLOBAL_HEAP_VERSION = 11u;
    static constexpr Types::U32 MASTER_SBL_VERSION_INDEX = 7u;
    static constexpr Types::U32 NUM_ITEMS = 1024u;

    static constexpr Types::U16 ITEM_SOCINFO = 137u;
    static constexpr Types::U16 ITEM_MINIDUMP = 602u;
    static constexpr Types::U16 ITEM_QMP_TME = 629u;

    static constexpr Types::U32 SOCINFO_BYTES = 384u;
    static constexpr Types::U32 SOCINFO_FORMAT = 16u;
    static constexpr Types::U32 SOCINFO_ID_KALAMA = 519u;
    static constexpr Types::U32 SOCINFO_VERSION = 0x20000u;
    static constexpr Types::U32 SOCINFO_SUBSET_PART_COUNT = 17u;
    static constexpr Types::U32 SOCINFO_SUBSET_PART_OFFSET = 192u;

    static constexpr Types::U32 SOCINFO_OFFSET_NMODEM_SUPPORTED = 172u;
    static constexpr Types::U32 SOCINFO_OFFSET_FEATURE_CODE = 176u;
    static constexpr Types::U32 SOCINFO_OFFSET_PCODE = 180u;
    static constexpr Types::U32 SOCINFO_OFFSET_PARTNAME_MAP = 184u;
    static constexpr Types::U32 SOCINFO_OFFSET_PARTNAME_COUNT = 188u;
    static constexpr Types::U32 SOCINFO_VERSION_16_BYTES = 192u;

    static constexpr Types::U32 SOCINFO_FEATURE_CODE_UNKNOWN = 0u;
    static constexpr Types::U32 SOCINFO_PCODE_UNKNOWN = 0u;
    static constexpr Types::U32 SOCINFO_NMODEM_SUPPORTED = 0u;

    static constexpr Types::U32 SOCINFO_PART_NAME_BYTES = 32u;
    static constexpr Types::U32 SOCINFO_PARTNAME_ENTRY_BYTES = 12u + SOCINFO_PART_NAME_BYTES;
    static constexpr Types::U32 SOCINFO_PARTNAME_MAP_OFFSET = 260u;
    static constexpr Types::U32 SOCINFO_PARTNAME_MAP_COUNT = 1u;
    static constexpr Types::U32 SOCINFO_PART_MAX_TYPE = 17u;
    static constexpr Types::U32 SOCINFO_PART_GPU = 1u;
    static constexpr Types::U32 SOCINFO_GPU_CHIP_ID = 0x43050A01u;
    static constexpr Types::U32 SOCINFO_GPU_VULKAN_ID = 0u;
    static constexpr const char* SOCINFO_GPU_PART_NAME = "Adreno740v2";
    static constexpr Types::U32 MINIDUMP_BYTES = 0x200u;
    static constexpr Types::U32 MINIDUMP_REVISION = 1u;
    static constexpr Types::U32 MINIDUMP_ENABLE_STATUS = 0x454E424Cu;
    static constexpr Types::U32 QMP_TME_BYTES = 0x2000u;
    static constexpr Types::U32 QMP_TME_DATA_OFFSET =
        PARTITION_HEADER_BYTES + PRIVATE_ENTRY_BYTES + SOCINFO_BYTES + PRIVATE_ENTRY_BYTES + MINIDUMP_BYTES + PRIVATE_ENTRY_BYTES;

    static constexpr Types::U16 SMP2P_MODEM_IN_ITEM = 435u;
    static constexpr Types::U16 SMP2P_MODEM_OUT_ITEM = 428u;
    static constexpr Types::U16 SMP2P_ADSP_IN_ITEM = 443u;
    static constexpr Types::U16 SMP2P_ADSP_OUT_ITEM = 429u;
    static constexpr Types::U16 SMP2P_CDSP_IN_ITEM = 94u;
    static constexpr Types::U16 SMP2P_CDSP_OUT_ITEM = 432u;
    static constexpr Types::U32 SMP2P_MAGIC = 0x504D5324u;
    static constexpr Types::U32 SMP2P_ITEM_BYTES = 344u;
    static constexpr Types::U32 SMP2P_MAX_ENTRY = 16u;
    static constexpr Types::U32 SMP2P_ENTRY_NAME_BYTES = 16u;
    static constexpr Types::U32 SMP2P_HEADER_BYTES = 20u;
    static constexpr Types::U32 SMP2P_INBOUND_ENTRIES = 3u;
    static constexpr Types::U32 SMP2P_READY_BIT = 1u;
    static constexpr Types::U32 SMP2P_FATAL_BIT = 0u;
    static constexpr Types::U32 SMP2P_HANDOVER_BIT = 2u;
    static constexpr Types::U32 SMP2P_STOP_ACK_BIT = 3u;

    static constexpr Types::U32 MODEM_IPCC_CLIENT = 2u;
    static constexpr Types::U32 MODEM_SMP2P_SIGNAL = 2u;
    static constexpr Types::U32 ADSP_IPCC_CLIENT = 3u;
    static constexpr Types::U32 ADSP_SMP2P_SIGNAL = 2u;
    static constexpr Types::U32 CDSP_IPCC_CLIENT = 6u;
    static constexpr Types::U32 CDSP_SMP2P_SIGNAL = 2u;

    static constexpr Types::U32 MODEM_PAS_ID = 4u;
    static constexpr Types::U32 ADSP_PAS_ID = 1u;
    static constexpr Types::U32 CDSP_PAS_ID = 18u;

    struct Config
    {
        Types::GuestPhys base;
        Types::U64 size;
    };

    struct Entry
    {
        Types::U16 item;
        Types::U32 size;
        Types::U32 reportedSize;
        Types::U32 entryOffset;
        Types::GuestPhys dataAddress;
    };

    using ResetSink = void (*)(void* context, Types::U16 host);

    Config DefaultConfig();

    Types::Status Initialise(const Config& config);
    void Shutdown();
    bool IsInitialised();

    Types::GuestPhys Base();
    Types::U64 Size();

    Types::GuestPhys GlobalPartition();
    Types::GuestPhys HostPartition(Types::U16 host);
    Types::U16 EdgeHost(Types::U32 index);

    bool PartitionValid(Types::GuestPhys partition);
    Types::U32 PartitionSize(Types::GuestPhys partition);
    Types::U32 PartitionFreeUncached(Types::GuestPhys partition);
    Types::U32 PartitionFreeCached(Types::GuestPhys partition);

    Types::U32 WalkPartition(Types::GuestPhys partition, Entry* entries, Types::U32 maxEntries);
    bool FindItem(Types::GuestPhys partition, Types::U16 item, Entry& entry);
    bool AllocateItem(Types::GuestPhys partition, Types::U16 item, Types::U32 size, Entry& entry);
    Types::GuestPhys ItemAddress(Types::GuestPhys partition, Types::U16 item, Types::U32 allocateSize);
    Types::U32 ItemSize(Types::GuestPhys partition, Types::U16 item);

    bool ReadBytes(Types::GuestPhys address, void* destination, Types::U32 length);
    bool WriteBytes(Types::GuestPhys address, const void* source, Types::U32 length);
    bool FillBytes(Types::GuestPhys address, Types::U8 value, Types::U32 length);
    Types::U32 ReadWord(Types::GuestPhys address);
    bool WriteWord(Types::GuestPhys address, Types::U32 value);
    Types::U16 ReadHalf(Types::GuestPhys address);
    bool WriteHalf(Types::GuestPhys address, Types::U16 value);

    Types::Status SetResetSink(ResetSink sink, void* context);

    bool Smp2pPublish(Types::U16 host, Types::U16 item);
    bool Smp2pSetBit(Types::U16 host, Types::U16 item, Types::U32 ipccClient, Types::U32 ipccSignal, Types::U32 bit);
    bool Smp2pAdspSetBit(Types::U32 bit);
    bool Smp2pCdspSetBit(Types::U32 bit);
    void PasEvent(Types::U32 pasId, bool start);
    Types::U32 Smp2pValue(Types::U16 host, Types::U16 item);

    Types::U32 PartitionFullEvents();
    Types::U32 RedundantDoorbellEvents();

    struct SavedState
    {
        Types::U64 base;
        Types::U64 size;
        Types::U32 partitionFullEvents;
        Types::U32 redundantDoorbellEvents;
        Types::U32 initialised;
        Types::U32 reserved;
    };

    void SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
