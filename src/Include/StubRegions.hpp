#pragma once

#include "Types.hpp"

namespace StubRegions
{
    struct Summary
    {
        Types::U32 regions;
        Types::U32 overlays;
        Types::U32 skipped;
    };

    Types::Status Initialise();
    void Shutdown();

    Types::Status RegisterAll();

    Summary Describe();

    Types::U32 RegionCount();
    Types::U32 OverlayCount();
    Types::U32 SkippedCount();

    const char* RegionName(Types::U32 index);
    const char* OverlayName(Types::U32 index);
    const char* SkippedName(Types::U32 index);

    bool RegionExtent(Types::U32 index, Types::GuestPhys& base, Types::U64& size);
    bool OverlayExtent(Types::U32 index, Types::GuestPhys& base, Types::U64& size);
    bool SkippedExtent(Types::U32 index, Types::GuestPhys& base, Types::U64& size);

    bool IsOverlayAddress(Types::GuestPhys address);
    bool OverlayRead(Types::GuestPhys address, Types::AccessSize size, Types::U64& value);
    bool OverlayWrite(Types::GuestPhys address, Types::U64 value, Types::AccessSize size);

    bool IsCatchAllAddress(Types::GuestPhys address);
    Types::U64 CatchAllRead(Types::GuestPhys address, Types::AccessSize size);
    void CatchAllWrite(Types::GuestPhys address, Types::U64 value, Types::AccessSize size);

    Types::U64 StateBytes();
    bool SaveState(Types::U8* buffer, Types::U64 bytes);
    bool RestoreState(const Types::U8* buffer, Types::U64 bytes);
}
