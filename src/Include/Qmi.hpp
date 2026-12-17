#pragma once

#include "Types.hpp"

#include <vector>

namespace Qmi
{
    static constexpr Types::U32 HEADER_BYTES = 7;
    static constexpr Types::U8 TYPE_REQUEST = 0;
    static constexpr Types::U8 TYPE_RESPONSE = 2;
    static constexpr Types::U8 TYPE_INDICATION = 4;
    static constexpr Types::U8 RESULT_TLV = 0x02;
    static constexpr Types::U16 RESULT_SUCCESS = 0;
    static constexpr Types::U16 RESULT_FAILURE = 1;

    struct Header
    {
        Types::U8 type;
        Types::U16 transaction;
        Types::U16 message;
        Types::U16 length;
    };

    struct Message
    {
        std::vector<Types::U8> bytes;
    };

    bool ParseHeader(const Types::U8* data, Types::U32 length, Header& header);
    bool FindTlv(const Types::U8* data, Types::U32 length, Types::U8 type, const Types::U8*& value, Types::U16& valueLength);
    bool TlvU8(const Types::U8* data, Types::U32 length, Types::U8 type, Types::U8& value);
    bool TlvU32(const Types::U8* data, Types::U32 length, Types::U8 type, Types::U32& value);
    bool TlvU64(const Types::U8* data, Types::U32 length, Types::U8 type, Types::U64& value);

    void Begin(Message& message, Types::U8 type, Types::U16 transaction, Types::U16 id);
    void AddResult(Message& message, bool success, Types::U16 error);
    void AddBytes(Message& message, Types::U8 type, const void* value, Types::U32 length);
    void AddU8(Message& message, Types::U8 type, Types::U8 value);
    void AddU16(Message& message, Types::U8 type, Types::U16 value);
    void AddU32(Message& message, Types::U8 type, Types::U32 value);
    void AddU64(Message& message, Types::U8 type, Types::U64 value);
    void Finish(Message& message);
}
