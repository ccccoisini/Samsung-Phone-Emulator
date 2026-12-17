#pragma once

#include "Types.hpp"

namespace DynamicPartitions
{
    static constexpr Types::U32 SECTOR_BYTES = 512;
    static constexpr Types::U32 RESERVED_BYTES = 4096;
    static constexpr Types::U32 GEOMETRY_BYTES = 4096;
    static constexpr Types::U32 GEOMETRY_MAGIC = 0x616C4467;
    static constexpr Types::U32 HEADER_MAGIC = 0x414C5030;
    static constexpr Types::U32 HEADER_DESCRIPTOR_OFFSET = 80;
    static constexpr Types::U32 MIN_HEADER_BYTES = 128;
    static constexpr Types::U32 MAX_METADATA_BYTES = 1024 * 1024;
    static constexpr Types::U32 NAME_BYTES = 36;
    static constexpr Types::U32 PARTITION_ENTRY_BYTES = 52;
    static constexpr Types::U32 EXTENT_ENTRY_BYTES = 24;
    static constexpr Types::U32 TARGET_LINEAR = 0;
    static constexpr Types::U32 MAX_EXTENTS = 16;

    using Reader = bool (*)(Types::U64 offset, void* destination, Types::U64 length);

    struct Partition
    {
        Types::U64 offsets[MAX_EXTENTS];
        Types::U64 lengths[MAX_EXTENTS];
        Types::U32 count;
        Types::U64 length;
    };

    bool Find(Reader read, Types::U64 superOffset, Types::U64 superLength, const char* name, Partition& partition);
    bool Read(Reader read, const Partition& partition, Types::U64 offset, void* destination, Types::U64 length);
}
