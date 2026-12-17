#include "Qmi.hpp"

#include <cstring>

namespace
{
    Types::U16 Load16(const Types::U8* bytes)
    {
        return static_cast<Types::U16>(bytes[0] | (bytes[1] << 8));
    }
}

bool Qmi::ParseHeader(const Types::U8* data, Types::U32 length, Header& header)
{
    if (length < HEADER_BYTES) return false;

    header.type = data[0];
    header.transaction = Load16(data + 1);
    header.message = Load16(data + 3);
    header.length = Load16(data + 5);
    return header.length <= length - HEADER_BYTES;
}

bool Qmi::FindTlv(const Types::U8* data, Types::U32 length, Types::U8 type, const Types::U8*& value, Types::U16& valueLength)
{
    if (length < HEADER_BYTES) return false;

    Types::U32 offset = HEADER_BYTES;
    const Types::U32 limit = HEADER_BYTES + Load16(data + 5) < length ? HEADER_BYTES + Load16(data + 5) : length;

    while (offset + 3 <= limit)
    {
        const Types::U8 tlvType = data[offset];
        const Types::U16 tlvLength = Load16(data + offset + 1);

        if (offset + 3 + tlvLength > limit) return false;

        if (tlvType == type)
        {
            value = data + offset + 3;
            valueLength = tlvLength;
            return true;
        }

        offset += 3 + tlvLength;
    }

    return false;
}

bool Qmi::TlvU8(const Types::U8* data, Types::U32 length, Types::U8 type, Types::U8& value)
{
    const Types::U8* bytes = nullptr;
    Types::U16 bytesLength = 0;

    if (!FindTlv(data, length, type, bytes, bytesLength) || bytesLength < 1) return false;

    value = bytes[0];
    return true;
}

bool Qmi::TlvU32(const Types::U8* data, Types::U32 length, Types::U8 type, Types::U32& value)
{
    const Types::U8* bytes = nullptr;
    Types::U16 bytesLength = 0;

    if (!FindTlv(data, length, type, bytes, bytesLength) || bytesLength < 4) return false;

    std::memcpy(&value, bytes, 4);
    return true;
}

bool Qmi::TlvU64(const Types::U8* data, Types::U32 length, Types::U8 type, Types::U64& value)
{
    const Types::U8* bytes = nullptr;
    Types::U16 bytesLength = 0;

    if (!FindTlv(data, length, type, bytes, bytesLength) || bytesLength < 8) return false;

    std::memcpy(&value, bytes, 8);
    return true;
}

void Qmi::Begin(Message& message, Types::U8 type, Types::U16 transaction, Types::U16 id)
{
    message.bytes.assign(HEADER_BYTES, 0);
    message.bytes[0] = type;
    message.bytes[1] = static_cast<Types::U8>(transaction);
    message.bytes[2] = static_cast<Types::U8>(transaction >> 8);
    message.bytes[3] = static_cast<Types::U8>(id);
    message.bytes[4] = static_cast<Types::U8>(id >> 8);
}

void Qmi::AddBytes(Message& message, Types::U8 type, const void* value, Types::U32 length)
{
    const size_t offset = message.bytes.size();

    message.bytes.resize(offset + 3 + length);
    message.bytes[offset] = type;
    message.bytes[offset + 1] = static_cast<Types::U8>(length);
    message.bytes[offset + 2] = static_cast<Types::U8>(length >> 8);

    if (length) std::memcpy(message.bytes.data() + offset + 3, value, length);
}

void Qmi::AddResult(Message& message, bool success, Types::U16 error)
{
    const Types::U16 words[2] = { success ? RESULT_SUCCESS : RESULT_FAILURE, success ? static_cast<Types::U16>(0) : error };

    AddBytes(message, RESULT_TLV, words, sizeof(words));
}

void Qmi::AddU8(Message& message, Types::U8 type, Types::U8 value)
{
    AddBytes(message, type, &value, 1);
}

void Qmi::AddU16(Message& message, Types::U8 type, Types::U16 value)
{
    AddBytes(message, type, &value, 2);
}

void Qmi::AddU32(Message& message, Types::U8 type, Types::U32 value)
{
    AddBytes(message, type, &value, 4);
}

void Qmi::AddU64(Message& message, Types::U8 type, Types::U64 value)
{
    AddBytes(message, type, &value, 8);
}

void Qmi::Finish(Message& message)
{
    const Types::U32 length = static_cast<Types::U32>(message.bytes.size()) - HEADER_BYTES;

    message.bytes[5] = static_cast<Types::U8>(length);
    message.bytes[6] = static_cast<Types::U8>(length >> 8);
}
