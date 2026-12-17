#pragma once

#include "Types.hpp"

namespace Firmware
{
    using ReadFunction = bool (*)(void* context, Types::U64 offset, void* destination, Types::U64 length);

    static constexpr Types::U32 MAX_SEGMENTS = 64;
    static constexpr Types::U32 PARTITION_NAME_CHARS = 36;

    static constexpr Types::U16 MACHINE_ARM = 40;
    static constexpr Types::U16 MACHINE_AARCH64 = 183;
    static constexpr Types::U16 MACHINE_RISCV = 243;

    static constexpr Types::U32 SEGMENT_LOAD = 1;
    static constexpr Types::U32 SEGMENT_KIND_MASK = 0x07000000u;
    static constexpr Types::U32 SEGMENT_KIND_HASH = 0x02000000u;

    static constexpr Types::U32 GPT_HEADER_BYTES = 92;
    static constexpr Types::U32 GPT_ENTRY_MIN_BYTES = 128;
    static constexpr Types::U32 GPT_MAX_ENTRIES = 1024;

    struct Partition
    {
        Types::U64 offset;
        Types::U64 size;
    };

    struct Segment
    {
        Types::U32 type;
        Types::U32 flags;
        Types::U64 offset;
        Types::U64 virtualAddress;
        Types::U64 physicalAddress;
        Types::U64 fileSize;
        Types::U64 memorySize;
    };

    struct Image
    {
        Types::U64 base;
        Types::U64 entry;
        Types::U64 extent;
        Types::U16 machine;
        bool is64;
        Types::U32 segmentCount;
        Segment segments[MAX_SEGMENTS];
    };

    Types::Status FindPartition(ReadFunction read, void* context, Types::U32 sectorSize, const char* name, Partition& partition);

    Types::Status ParseElf(const Types::U8* bytes, Types::U64 length, Image& image);
    Types::Status FindElf(const Types::U8* bytes, Types::U64 length, Types::U16 machine, Image& image);
    bool FindHashSegment(const Image& image, Segment& segment);

    Types::Status LoadSegments(const Types::U8* bytes, Types::U64 length, const Image& image);
}
