#pragma once

#include "Types.hpp"

#include <vector>

namespace Protobuf
{
    static constexpr Types::U32 WIRE_VARINT = 0;
    static constexpr Types::U32 WIRE_FIXED64 = 1;
    static constexpr Types::U32 WIRE_BYTES = 2;
    static constexpr Types::U32 WIRE_FIXED32 = 5;

    using Buffer = std::vector<Types::U8>;

    struct Field
    {
        Types::U32 number;
        Types::U32 wire;
        Types::U64 value;
        const Types::U8* data;
        Types::U32 length;
    };

    struct Reader
    {
        const Types::U8* data;
        Types::U32 length;
        Types::U32 offset;
        bool failed;
    };

    void PutVarint(Buffer& buffer, Types::U64 value);
    void PutTag(Buffer& buffer, Types::U32 field, Types::U32 wire);
    void PutUInt(Buffer& buffer, Types::U32 field, Types::U64 value);
    void PutBool(Buffer& buffer, Types::U32 field, bool value);
    void PutFixed32(Buffer& buffer, Types::U32 field, Types::U32 value);
    void PutFixed64(Buffer& buffer, Types::U32 field, Types::U64 value);
    void PutFloat(Buffer& buffer, Types::U32 field, float value);
    void PutBytes(Buffer& buffer, Types::U32 field, const void* data, Types::U32 length);
    void PutString(Buffer& buffer, Types::U32 field, const char* text);
    void PutMessage(Buffer& buffer, Types::U32 field, const Buffer& message);

    Reader Open(const Types::U8* data, Types::U32 length);
    bool Next(Reader& reader, Field& field);
    bool Find(const Types::U8* data, Types::U32 length, Types::U32 number, Field& field);
    float AsFloat(const Field& field);
}
