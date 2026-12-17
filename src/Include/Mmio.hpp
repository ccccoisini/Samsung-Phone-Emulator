#pragma once

#include "Types.hpp"

namespace Mmio
{
    using ReadHandler = Types::U64 (*)(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status);
    using WriteHandler = void (*)(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status);

    struct Region
    {
        Types::GuestPhys base;
        Types::U64 size;
        ReadHandler read;
        WriteHandler write;
        void* context;
        const char* name;
        bool concurrent = false;
    };

    Types::Status Initialise();
    void Shutdown();

    Types::Status Register(const Region& region);
    Types::Status RegisterOverlay(const Region& region);
    Types::Status Freeze();

    Types::U32 OverlayCount();

    Types::U64 Read(Types::GuestPhys address, Types::AccessSize size, Types::Status& status);
    void Write(Types::GuestPhys address, Types::U64 value, Types::AccessSize size, Types::Status& status);

    using FallbackRead = Types::U64 (*)(Types::GuestPhys address, Types::AccessSize size);
    using FallbackWrite = void (*)(Types::GuestPhys address, Types::U64 value, Types::AccessSize size);

    Types::Status SetFallback(FallbackRead read, FallbackWrite write);
    void ClearFallback();
    Types::U64 FallbackAccessCount();

    const Region* Find(Types::GuestPhys address);
    Types::U32 RegionCount();

    static constexpr Types::U32 INDEX_CAPACITY = 288;
    static constexpr Types::U32 NO_INDEX = INDEX_CAPACITY;

    Types::U32 IndexOf(const Region* region);
    const Region* RegionAtIndex(Types::U32 index);
}
