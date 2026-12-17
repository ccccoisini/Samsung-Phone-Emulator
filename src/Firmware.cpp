#include "Firmware.hpp"

#include "Memory.hpp"

#include <cstring>

static constexpr Types::U8 ELF_MAGIC[4] = { 0x7F, 'E', 'L', 'F' };
static constexpr Types::U8 ELF_CLASS_32 = 1;
static constexpr Types::U8 ELF_CLASS_64 = 2;
static constexpr Types::U8 ELF_LITTLE_ENDIAN = 1;
static constexpr Types::U64 ELF32_HEADER_BYTES = 52;
static constexpr Types::U64 ELF64_HEADER_BYTES = 64;
static constexpr Types::U64 ELF32_PROGRAM_HEADER_BYTES = 32;
static constexpr Types::U64 ELF64_PROGRAM_HEADER_BYTES = 56;
static constexpr Types::U64 ZERO_CHUNK_BYTES = 64 * 1024;

static constexpr char GPT_SIGNATURE[8] = { 'E', 'F', 'I', ' ', 'P', 'A', 'R', 'T' };

static Types::U16 Read16(const Types::U8* bytes)
{
    return static_cast<Types::U16>(bytes[0] | (bytes[1] << 8));
}

static Types::U32 Read32(const Types::U8* bytes)
{
    return static_cast<Types::U32>(bytes[0]) | (static_cast<Types::U32>(bytes[1]) << 8) | (static_cast<Types::U32>(bytes[2]) << 16) |
           (static_cast<Types::U32>(bytes[3]) << 24);
}

static Types::U64 Read64(const Types::U8* bytes)
{
    return static_cast<Types::U64>(Read32(bytes)) | (static_cast<Types::U64>(Read32(bytes + 4)) << 32);
}

static bool Fits(Types::U64 offset, Types::U64 size, Types::U64 length)
{
    if (offset > length) return false;

    return size <= length - offset;
}

static bool NameMatches(const Types::U8* utf16, const char* name)
{
    for (Types::U32 index = 0; index < Firmware::PARTITION_NAME_CHARS; ++index)
    {
        const Types::U16 unit = Read16(utf16 + index * 2);
        const char expected = name[index];

        if (unit != static_cast<Types::U8>(expected)) return false;
        if (expected == 0) return true;
    }

    return name[Firmware::PARTITION_NAME_CHARS] == 0;
}

Types::Status Firmware::FindPartition(Firmware::ReadFunction read, void* context, Types::U32 sectorSize, const char* name,
                                      Firmware::Partition& partition)
{
    partition = {};

    if (!read || !name || name[0] == 0) return Types::Status::InvalidArgument;
    if (sectorSize < Firmware::GPT_HEADER_BYTES) return Types::Status::InvalidArgument;

    Types::U8 header[Firmware::GPT_HEADER_BYTES];
    if (!read(context, sectorSize, header, sizeof(header))) return Types::Status::Fault;
    if (std::memcmp(header, GPT_SIGNATURE, sizeof(GPT_SIGNATURE)) != 0) return Types::Status::NotFound;

    const Types::U64 entriesLba = Read64(header + 72);
    const Types::U32 entryCount = Read32(header + 80);
    const Types::U32 entryBytes = Read32(header + 84);

    if (entryBytes < Firmware::GPT_ENTRY_MIN_BYTES || entryCount > Firmware::GPT_MAX_ENTRIES) return Types::Status::InvalidArgument;

    Types::U8 entry[Firmware::GPT_ENTRY_MIN_BYTES];

    for (Types::U32 index = 0; index < entryCount; ++index)
    {
        const Types::U64 offset = entriesLba * sectorSize + static_cast<Types::U64>(index) * entryBytes;
        if (!read(context, offset, entry, sizeof(entry))) return Types::Status::Fault;

        const Types::U64 firstLba = Read64(entry + 32);
        const Types::U64 lastLba = Read64(entry + 40);

        if (firstLba == 0 && lastLba == 0) continue;
        if (lastLba < firstLba) continue;
        if (!NameMatches(entry + 56, name)) continue;

        partition.offset = firstLba * sectorSize;
        partition.size = (lastLba - firstLba + 1) * sectorSize;

        return Types::Status::Ok;
    }

    return Types::Status::NotFound;
}

static bool ReadProgramHeader(const Types::U8* bytes, bool is64, Firmware::Segment& segment)
{
    if (is64)
    {
        segment.type = Read32(bytes);
        segment.flags = Read32(bytes + 4);
        segment.offset = Read64(bytes + 8);
        segment.virtualAddress = Read64(bytes + 16);
        segment.physicalAddress = Read64(bytes + 24);
        segment.fileSize = Read64(bytes + 32);
        segment.memorySize = Read64(bytes + 40);

        return true;
    }

    segment.type = Read32(bytes);
    segment.offset = Read32(bytes + 4);
    segment.virtualAddress = Read32(bytes + 8);
    segment.physicalAddress = Read32(bytes + 12);
    segment.fileSize = Read32(bytes + 16);
    segment.memorySize = Read32(bytes + 20);
    segment.flags = Read32(bytes + 24);

    return true;
}

Types::Status Firmware::ParseElf(const Types::U8* bytes, Types::U64 length, Firmware::Image& image)
{
    image = {};

    if (!bytes || length < ELF32_HEADER_BYTES) return Types::Status::InvalidArgument;
    if (std::memcmp(bytes, ELF_MAGIC, sizeof(ELF_MAGIC)) != 0) return Types::Status::NotFound;
    if (bytes[5] != ELF_LITTLE_ENDIAN) return Types::Status::Unsupported;
    if (bytes[4] != ELF_CLASS_32 && bytes[4] != ELF_CLASS_64) return Types::Status::Unsupported;

    image.is64 = bytes[4] == ELF_CLASS_64;

    if (image.is64 && length < ELF64_HEADER_BYTES) return Types::Status::InvalidArgument;

    image.machine = Read16(bytes + 18);

    Types::U64 programOffset = 0;
    Types::U32 programEntryBytes = 0;
    Types::U32 programCount = 0;

    if (image.is64)
    {
        image.entry = Read64(bytes + 24);
        programOffset = Read64(bytes + 32);
        programEntryBytes = Read16(bytes + 54);
        programCount = Read16(bytes + 56);
    }
    else
    {
        image.entry = Read32(bytes + 24);
        programOffset = Read32(bytes + 28);
        programEntryBytes = Read16(bytes + 42);
        programCount = Read16(bytes + 44);
    }

    const Types::U64 minimumEntryBytes = image.is64 ? ELF64_PROGRAM_HEADER_BYTES : ELF32_PROGRAM_HEADER_BYTES;

    if (programCount == 0 || programCount > Firmware::MAX_SEGMENTS) return Types::Status::Unsupported;
    if (programEntryBytes < minimumEntryBytes) return Types::Status::InvalidArgument;
    if (!Fits(programOffset, static_cast<Types::U64>(programCount) * programEntryBytes, length)) return Types::Status::InvalidArgument;

    image.extent = programOffset + static_cast<Types::U64>(programCount) * programEntryBytes;
    image.segmentCount = programCount;

    for (Types::U32 index = 0; index < programCount; ++index)
    {
        Firmware::Segment& segment = image.segments[index];
        ReadProgramHeader(bytes + programOffset + static_cast<Types::U64>(index) * programEntryBytes, image.is64, segment);

        if (segment.fileSize == 0) continue;
        if (segment.offset + segment.fileSize < segment.offset) return Types::Status::InvalidArgument;
        if (segment.offset + segment.fileSize > image.extent) image.extent = segment.offset + segment.fileSize;
    }

    return Types::Status::Ok;
}

Types::Status Firmware::FindElf(const Types::U8* bytes, Types::U64 length, Types::U16 machine, Firmware::Image& image)
{
    image = {};

    if (!bytes || length < ELF32_HEADER_BYTES) return Types::Status::InvalidArgument;

    for (Types::U64 offset = 0; offset + ELF32_HEADER_BYTES <= length; ++offset)
    {
        if (bytes[offset] != ELF_MAGIC[0]) continue;
        if (std::memcmp(bytes + offset, ELF_MAGIC, sizeof(ELF_MAGIC)) != 0) continue;

        Firmware::Image candidate = {};
        if (!Types::IsOk(Firmware::ParseElf(bytes + offset, length - offset, candidate))) continue;
        if (candidate.machine != machine) continue;
        if (candidate.extent > length - offset) continue;

        candidate.base = offset;
        image = candidate;

        return Types::Status::Ok;
    }

    return Types::Status::NotFound;
}

bool Firmware::FindHashSegment(const Firmware::Image& image, Firmware::Segment& segment)
{
    for (Types::U32 index = 0; index < image.segmentCount; ++index)
    {
        if ((image.segments[index].flags & Firmware::SEGMENT_KIND_MASK) != Firmware::SEGMENT_KIND_HASH) continue;

        segment = image.segments[index];

        return true;
    }

    return false;
}

static Types::Status ZeroFill(Types::GuestPhys address, Types::U64 length)
{
    static const Types::U8 zeroes[ZERO_CHUNK_BYTES] = {};

    while (length != 0)
    {
        const Types::U64 step = length < ZERO_CHUNK_BYTES ? length : ZERO_CHUNK_BYTES;
        const Types::Status status = Memory::WriteBlock(address, zeroes, step);
        if (!Types::IsOk(status)) return status;

        address = address + step;
        length = length - step;
    }

    return Types::Status::Ok;
}

Types::Status Firmware::LoadSegments(const Types::U8* bytes, Types::U64 length, const Firmware::Image& image)
{
    if (!bytes || image.base > length) return Types::Status::InvalidArgument;

    const Types::U8* elf = bytes + image.base;
    const Types::U64 available = length - image.base;

    for (Types::U32 index = 0; index < image.segmentCount; ++index)
    {
        const Firmware::Segment& segment = image.segments[index];

        if (segment.type != Firmware::SEGMENT_LOAD) continue;
        if (segment.memorySize < segment.fileSize) return Types::Status::InvalidArgument;
        if (!Fits(segment.offset, segment.fileSize, available)) return Types::Status::InvalidArgument;

        if (segment.fileSize != 0)
        {
            const Types::Status status = Memory::WriteBlock(segment.physicalAddress, elf + segment.offset, segment.fileSize);
            if (!Types::IsOk(status)) return status;
        }

        const Types::Status status = ZeroFill(segment.physicalAddress + segment.fileSize, segment.memorySize - segment.fileSize);
        if (!Types::IsOk(status)) return status;
    }

    return Types::Status::Ok;
}
