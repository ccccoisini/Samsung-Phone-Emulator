#pragma once

#include "Types.hpp"

namespace JitMemory
{
    struct Region
    {
        Types::U8* base;
        Types::U64 bytes;
        Types::U64 used;
    };

    bool Create(Region& region, Types::U64 bytes);
    void Destroy(Region& region);

    void BeginWrite();
    void EndWrite(void* start, Types::U64 bytes);
}
