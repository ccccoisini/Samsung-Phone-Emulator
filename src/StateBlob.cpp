#include "StateBlob.hpp"

#include <cstring>

namespace
{
    constexpr Types::U64 MAX_BYTES_FIELD = 1ull << 28;
}

void StateBlob::Put(std::vector<Types::U8>& blob, const void* source, Types::U64 length)
{
    const size_t offset = blob.size();

    blob.resize(offset + length);

    if (length) std::memcpy(blob.data() + offset, source, length);
}

void StateBlob::PutU32(std::vector<Types::U8>& blob, Types::U32 value)
{
    Put(blob, &value, sizeof(value));
}

void StateBlob::PutU64(std::vector<Types::U8>& blob, Types::U64 value)
{
    Put(blob, &value, sizeof(value));
}

void StateBlob::PutBytes(std::vector<Types::U8>& blob, const std::vector<Types::U8>& bytes)
{
    PutU64(blob, bytes.size());
    Put(blob, bytes.data(), bytes.size());
}

StateBlob::Cursor StateBlob::Open(const Types::U8* data, Types::U64 length)
{
    return { data, data + length, false };
}

bool StateBlob::Get(Cursor& cursor, void* destination, Types::U64 length)
{
    if (cursor.failed || static_cast<Types::U64>(cursor.end - cursor.position) < length)
    {
        cursor.failed = true;
        return false;
    }

    if (length) std::memcpy(destination, cursor.position, length);

    cursor.position += length;
    return true;
}

Types::U32 StateBlob::GetU32(Cursor& cursor)
{
    Types::U32 value = 0;
    Get(cursor, &value, sizeof(value));
    return value;
}

Types::U64 StateBlob::GetU64(Cursor& cursor)
{
    Types::U64 value = 0;
    Get(cursor, &value, sizeof(value));
    return value;
}

bool StateBlob::GetBytes(Cursor& cursor, std::vector<Types::U8>& bytes)
{
    const Types::U64 length = GetU64(cursor);

    if (cursor.failed || length > MAX_BYTES_FIELD)
    {
        cursor.failed = true;
        return false;
    }

    bytes.resize(length);
    return Get(cursor, bytes.data(), length);
}
