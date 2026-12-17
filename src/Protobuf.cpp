#include "Protobuf.hpp"

#include <cstring>

namespace
{
    constexpr Types::U32 MAX_VARINT_BYTES = 10;
    constexpr Types::U32 FIXED32_BYTES = 4;
    constexpr Types::U32 FIXED64_BYTES = 8;

    void PutLittle(Protobuf::Buffer& buffer, Types::U64 value, Types::U32 bytes)
    {
        for (Types::U32 index = 0; index < bytes; ++index) buffer.push_back(static_cast<Types::U8>(value >> (index * 8)));
    }

    bool ReadVarint(Protobuf::Reader& reader, Types::U64& value)
    {
        value = 0;

        for (Types::U32 index = 0; index < MAX_VARINT_BYTES; ++index)
        {
            if (reader.offset >= reader.length) return false;

            const Types::U8 byte = reader.data[reader.offset++];
            value |= Types::U64(byte & 0x7F) << (7 * index);

            if ((byte & 0x80) == 0) return true;
        }

        return false;
    }

    Types::U64 ReadLittle(const Types::U8* data, Types::U32 bytes)
    {
        Types::U64 value = 0;

        for (Types::U32 index = 0; index < bytes; ++index) value |= Types::U64(data[index]) << (index * 8);

        return value;
    }
}

void Protobuf::PutVarint(Buffer& buffer, Types::U64 value)
{
    while (value >= 0x80)
    {
        buffer.push_back(static_cast<Types::U8>(value | 0x80));
        value >>= 7;
    }

    buffer.push_back(static_cast<Types::U8>(value));
}

void Protobuf::PutTag(Buffer& buffer, Types::U32 field, Types::U32 wire)
{
    PutVarint(buffer, (Types::U64(field) << 3) | wire);
}

void Protobuf::PutUInt(Buffer& buffer, Types::U32 field, Types::U64 value)
{
    PutTag(buffer, field, WIRE_VARINT);
    PutVarint(buffer, value);
}

void Protobuf::PutBool(Buffer& buffer, Types::U32 field, bool value)
{
    PutUInt(buffer, field, value ? 1 : 0);
}

void Protobuf::PutFixed32(Buffer& buffer, Types::U32 field, Types::U32 value)
{
    PutTag(buffer, field, WIRE_FIXED32);
    PutLittle(buffer, value, FIXED32_BYTES);
}

void Protobuf::PutFixed64(Buffer& buffer, Types::U32 field, Types::U64 value)
{
    PutTag(buffer, field, WIRE_FIXED64);
    PutLittle(buffer, value, FIXED64_BYTES);
}

void Protobuf::PutFloat(Buffer& buffer, Types::U32 field, float value)
{
    Types::U32 bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    PutFixed32(buffer, field, bits);
}

void Protobuf::PutBytes(Buffer& buffer, Types::U32 field, const void* data, Types::U32 length)
{
    PutTag(buffer, field, WIRE_BYTES);
    PutVarint(buffer, length);

    const Types::U8* bytes = static_cast<const Types::U8*>(data);
    buffer.insert(buffer.end(), bytes, bytes + length);
}

void Protobuf::PutString(Buffer& buffer, Types::U32 field, const char* text)
{
    PutBytes(buffer, field, text, static_cast<Types::U32>(std::strlen(text)));
}

void Protobuf::PutMessage(Buffer& buffer, Types::U32 field, const Buffer& message)
{
    PutBytes(buffer, field, message.data(), static_cast<Types::U32>(message.size()));
}

Protobuf::Reader Protobuf::Open(const Types::U8* data, Types::U32 length)
{
    return Reader { data, length, 0, false };
}

bool Protobuf::Next(Reader& reader, Field& field)
{
    if (reader.failed || reader.offset >= reader.length) return false;

    Types::U64 tag = 0;

    if (!ReadVarint(reader, tag))
    {
        reader.failed = true;
        return false;
    }

    field = {};
    field.number = static_cast<Types::U32>(tag >> 3);
    field.wire = static_cast<Types::U32>(tag & 0x7);

    if (field.wire == WIRE_VARINT)
    {
        reader.failed = !ReadVarint(reader, field.value);
        return !reader.failed;
    }

    Types::U32 size = 0;

    if (field.wire == WIRE_FIXED64) size = FIXED64_BYTES;
    if (field.wire == WIRE_FIXED32) size = FIXED32_BYTES;

    if (field.wire == WIRE_BYTES)
    {
        Types::U64 length = 0;

        if (!ReadVarint(reader, length) || length > reader.length - reader.offset)
        {
            reader.failed = true;
            return false;
        }

        field.data = reader.data + reader.offset;
        field.length = static_cast<Types::U32>(length);
        reader.offset += field.length;
        return true;
    }

    if (size == 0 || size > reader.length - reader.offset)
    {
        reader.failed = true;
        return false;
    }

    field.data = reader.data + reader.offset;
    field.length = size;
    field.value = ReadLittle(field.data, size);
    reader.offset += size;
    return true;
}

bool Protobuf::Find(const Types::U8* data, Types::U32 length, Types::U32 number, Field& field)
{
    Reader reader = Open(data, length);

    while (Next(reader, field))
    {
        if (field.number == number) return true;
    }

    return false;
}

float Protobuf::AsFloat(const Field& field)
{
    const Types::U32 bits = static_cast<Types::U32>(field.value);
    float value = 0.0f;

    std::memcpy(&value, &bits, sizeof(value));
    return value;
}
