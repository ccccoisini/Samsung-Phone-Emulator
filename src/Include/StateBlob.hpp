#pragma once

#include "Types.hpp"

#include <vector>

namespace StateBlob
{
    struct Cursor
    {
        const Types::U8* position;
        const Types::U8* end;
        bool failed;
    };

    void Put(std::vector<Types::U8>& blob, const void* source, Types::U64 length);
    void PutU32(std::vector<Types::U8>& blob, Types::U32 value);
    void PutU64(std::vector<Types::U8>& blob, Types::U64 value);
    void PutBytes(std::vector<Types::U8>& blob, const std::vector<Types::U8>& bytes);

    Cursor Open(const Types::U8* data, Types::U64 length);
    bool Get(Cursor& cursor, void* destination, Types::U64 length);
    Types::U32 GetU32(Cursor& cursor);
    Types::U64 GetU64(Cursor& cursor);
    bool GetBytes(Cursor& cursor, std::vector<Types::U8>& bytes);
}
