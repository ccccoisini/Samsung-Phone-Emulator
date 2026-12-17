#include "Png.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

static constexpr Types::U8 SIGNATURE[8] = { 0x89u, 0x50u, 0x4Eu, 0x47u, 0x0Du, 0x0Au, 0x1Au, 0x0Au };
static constexpr Types::U32 CRC_POLYNOMIAL = 0xEDB88320u;
static constexpr Types::U32 ADLER_MODULUS = 65521u;
static constexpr Types::U32 ADLER_BLOCK = 5552u;
static constexpr Types::U32 IHDR_BYTES = 13u;
static constexpr Types::U32 CHUNK_OVERHEAD = 12u;
static constexpr Types::U32 ZLIB_HEADER_BYTES = 2u;
static constexpr Types::U32 ZLIB_TRAILER_BYTES = 4u;
static constexpr Types::U32 STORED_HEADER_BYTES = 5u;
static constexpr Types::U8 ZLIB_CMF = 0x78u;
static constexpr Types::U8 ZLIB_FLG = 0x01u;
static constexpr Types::U8 BIT_DEPTH = 8u;
static constexpr Types::U8 COLOUR_TYPE_RGBA = 6u;
static constexpr Types::U8 FILTER_NONE = 0u;

struct Cursor
{
    Types::U8* base;
    Types::U64 capacity;
    Types::U64 used;
    bool overflow;
};

static Types::U32 crcTable[256];
static bool crcTableReady;

static void BuildCrcTable()
{
    for (Types::U32 index = 0; index < 256u; ++index)
    {
        Types::U32 value = index;

        for (Types::U32 bit = 0; bit < 8u; ++bit)
        {
            value = (value & 1u) != 0u ? CRC_POLYNOMIAL ^ (value >> 1) : value >> 1;
        }

        crcTable[index] = value;
    }

    crcTableReady = true;
}

Types::U32 Png::Crc32(const Types::U8* data, Types::U64 length, Types::U32 running)
{
    if (!crcTableReady) BuildCrcTable();

    Types::U32 value = ~running;

    for (Types::U64 index = 0; index < length; ++index)
    {
        value = crcTable[(value ^ data[index]) & 0xFFu] ^ (value >> 8);
    }

    return ~value;
}

Types::U32 Png::Adler32(const Types::U8* data, Types::U64 length, Types::U32 running)
{
    Types::U32 low = running & 0xFFFFu;
    Types::U32 high = running >> 16;
    Types::U64 done = 0;

    while (done < length)
    {
        Types::U64 block = length - done;

        if (block > ADLER_BLOCK) block = ADLER_BLOCK;

        for (Types::U64 index = 0; index < block; ++index)
        {
            low += data[done + index];
            high += low;
        }

        low %= ADLER_MODULUS;
        high %= ADLER_MODULUS;
        done += block;
    }

    return (high << 16) | low;
}

static Types::U64 RawBytes(Types::U32 width, Types::U32 height)
{
    return static_cast<Types::U64>(height) * (1ull + static_cast<Types::U64>(width) * Png::BYTES_PER_PIXEL);
}

static Types::U64 StoredBlockCount(Types::U64 raw)
{
    if (raw == 0u) return 1u;

    return (raw + Png::STORED_BLOCK_LIMIT - 1u) / Png::STORED_BLOCK_LIMIT;
}

Types::U64 Png::EncodedBytes(Types::U32 width, Types::U32 height)
{
    const Types::U64 raw = RawBytes(width, height);
    const Types::U64 zlib = ZLIB_HEADER_BYTES + raw + STORED_HEADER_BYTES * StoredBlockCount(raw) + ZLIB_TRAILER_BYTES;

    return sizeof(SIGNATURE) + (CHUNK_OVERHEAD + IHDR_BYTES) + (CHUNK_OVERHEAD + zlib) + CHUNK_OVERHEAD;
}

static void PutBytes(Cursor& cursor, const void* source, Types::U64 length)
{
    if (cursor.overflow) return;

    if (cursor.used + length > cursor.capacity)
    {
        cursor.overflow = true;

        return;
    }

    std::memcpy(cursor.base + cursor.used, source, length);
    cursor.used += length;
}

static void PutByte(Cursor& cursor, Types::U8 value)
{
    PutBytes(cursor, &value, 1u);
}

static void PutBig32(Cursor& cursor, Types::U32 value)
{
    const Types::U8 bytes[4] =
    {
        static_cast<Types::U8>(value >> 24), static_cast<Types::U8>(value >> 16),
        static_cast<Types::U8>(value >> 8), static_cast<Types::U8>(value)
    };

    PutBytes(cursor, bytes, sizeof(bytes));
}

static void PutLittle16(Cursor& cursor, Types::U32 value)
{
    PutByte(cursor, static_cast<Types::U8>(value));
    PutByte(cursor, static_cast<Types::U8>(value >> 8));
}

static void FinishChunk(Cursor& cursor, Types::U64 typeOffset)
{
    if (cursor.overflow) return;

    const Types::U32 crc = Png::Crc32(cursor.base + typeOffset, cursor.used - typeOffset, 0u);

    PutBig32(cursor, crc);
}

static void PutHeader(Cursor& cursor, Types::U32 width, Types::U32 height)
{
    PutBig32(cursor, IHDR_BYTES);

    const Types::U64 typeOffset = cursor.used;

    PutBytes(cursor, "IHDR", 4u);
    PutBig32(cursor, width);
    PutBig32(cursor, height);
    PutByte(cursor, BIT_DEPTH);
    PutByte(cursor, COLOUR_TYPE_RGBA);
    PutByte(cursor, 0u);
    PutByte(cursor, 0u);
    PutByte(cursor, 0u);

    FinishChunk(cursor, typeOffset);
}

static void PutImageData(Cursor& cursor, const Types::U8* rgba, Types::U32 width, Types::U32 height)
{
    const Types::U64 raw = RawBytes(width, height);
    const Types::U64 rowBytes = static_cast<Types::U64>(width) * Png::BYTES_PER_PIXEL;
    const Types::U64 zlib = ZLIB_HEADER_BYTES + raw + STORED_HEADER_BYTES * StoredBlockCount(raw) + ZLIB_TRAILER_BYTES;

    PutBig32(cursor, static_cast<Types::U32>(zlib));

    const Types::U64 typeOffset = cursor.used;

    PutBytes(cursor, "IDAT", 4u);
    PutByte(cursor, ZLIB_CMF);
    PutByte(cursor, ZLIB_FLG);

    Types::U32 adler = 1u;
    Types::U64 emitted = 0;
    Types::U64 blockLeft = 0;

    if (raw == 0u)
    {
        PutByte(cursor, 1u);
        PutLittle16(cursor, 0u);
        PutLittle16(cursor, 0xFFFFu);
    }

    for (Types::U32 row = 0; row < height; ++row)
    {
        const Types::U8* rowStart = rgba + static_cast<Types::U64>(row) * rowBytes;
        const Types::U64 rowTotal = 1u + rowBytes;
        Types::U64 rowDone = 0;

        while (rowDone < rowTotal)
        {
            if (blockLeft == 0u)
            {
                Types::U64 block = raw - emitted;

                if (block > Png::STORED_BLOCK_LIMIT) block = Png::STORED_BLOCK_LIMIT;

                PutByte(cursor, emitted + block == raw ? 1u : 0u);
                PutLittle16(cursor, static_cast<Types::U32>(block));
                PutLittle16(cursor, static_cast<Types::U32>(~block & 0xFFFFu));
                blockLeft = block;
            }

            if (rowDone == 0u)
            {
                const Types::U8 filter = FILTER_NONE;

                PutByte(cursor, filter);
                adler = Png::Adler32(&filter, 1u, adler);
                rowDone = 1u;
                emitted += 1u;
                blockLeft -= 1u;

                continue;
            }

            Types::U64 take = rowTotal - rowDone;

            if (take > blockLeft) take = blockLeft;

            const Types::U8* source = rowStart + (rowDone - 1u);

            PutBytes(cursor, source, take);
            adler = Png::Adler32(source, take, adler);
            rowDone += take;
            emitted += take;
            blockLeft -= take;
        }
    }

    PutBig32(cursor, adler);

    FinishChunk(cursor, typeOffset);
}

static void PutTrailer(Cursor& cursor)
{
    PutBig32(cursor, 0u);

    const Types::U64 typeOffset = cursor.used;

    PutBytes(cursor, "IEND", 4u);

    FinishChunk(cursor, typeOffset);
}

Types::Status Png::EncodeRgba(const Types::U8* rgba, Types::U32 width, Types::U32 height, Types::U8* destination,
                              Types::U64 capacity, Types::U64& written)
{
    written = 0;

    if (!rgba || !destination) return Types::Status::InvalidArgument;
    if (width == 0u || height == 0u) return Types::Status::InvalidArgument;
    if (width > Png::MAX_DIMENSION || height > Png::MAX_DIMENSION) return Types::Status::InvalidArgument;
    if (capacity < Png::EncodedBytes(width, height)) return Types::Status::OutOfMemory;

    Cursor cursor = { destination, capacity, 0u, false };

    PutBytes(cursor, SIGNATURE, sizeof(SIGNATURE));
    PutHeader(cursor, width, height);
    PutImageData(cursor, rgba, width, height);
    PutTrailer(cursor);

    if (cursor.overflow) return Types::Status::OutOfMemory;
    if (cursor.used != Png::EncodedBytes(width, height)) return Types::Status::Fault;

    written = cursor.used;

    return Types::Status::Ok;
}

Types::Status Png::WriteRgba(const char* path, const Types::U8* rgba, Types::U32 width, Types::U32 height)
{
    if (!path || path[0] == 0) return Types::Status::InvalidArgument;
    if (width == 0u || height == 0u) return Types::Status::InvalidArgument;
    if (width > Png::MAX_DIMENSION || height > Png::MAX_DIMENSION) return Types::Status::InvalidArgument;

    const Types::U64 capacity = Png::EncodedBytes(width, height);
    Types::U8* buffer = static_cast<Types::U8*>(std::malloc(capacity));

    if (!buffer) return Types::Status::OutOfMemory;

    Types::U64 written = 0;
    Types::Status status = Png::EncodeRgba(rgba, width, height, buffer, capacity, written);

    if (!Types::IsOk(status))
    {
        std::free(buffer);

        return status;
    }

    char partial[4096];
    const int length = std::snprintf(partial, sizeof(partial), "%s.partial", path);

    if (length <= 0 || static_cast<Types::U64>(length) >= sizeof(partial))
    {
        std::free(buffer);

        return Types::Status::InvalidArgument;
    }

    std::FILE* file = std::fopen(partial, "wb");

    if (!file)
    {
        std::free(buffer);

        return Types::Status::NotFound;
    }

    const bool complete = std::fwrite(buffer, 1u, written, file) == written;
    const bool closed = std::fclose(file) == 0;

    std::free(buffer);

    if (!complete || !closed)
    {
        std::remove(partial);

        return Types::Status::Fault;
    }

    if (std::rename(partial, path) != 0)
    {
        std::remove(partial);

        return Types::Status::Fault;
    }

    return Types::Status::Ok;
}
