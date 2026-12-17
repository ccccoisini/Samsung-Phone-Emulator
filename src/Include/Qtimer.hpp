#pragma once

#include "Types.hpp"

namespace Qtimer
{
    static constexpr Types::U32 FRAME_COUNT = 7;
    static constexpr Types::U64 FRAME_STRIDE = 0x2000;
    static constexpr Types::U64 FRAME_VIEW_SIZE = 0x1000;
    static constexpr Types::U64 FRAME_OFFSET = 0x1000;
    static constexpr Types::U64 REGION_SIZE = 0x10000;

    static constexpr Types::U64 CTL_CNTFRQ = 0x00;
    static constexpr Types::U64 CTL_CNTNSAR = 0x04;
    static constexpr Types::U64 CTL_CNTTIDR = 0x08;
    static constexpr Types::U64 CTL_CNTACR = 0x40;
    static constexpr Types::U64 CTL_CNTVOFF = 0x80;

    static constexpr Types::U64 FRAME_CNTPCT = 0x00;
    static constexpr Types::U64 FRAME_CNTVCT = 0x08;
    static constexpr Types::U64 FRAME_CNTFRQ = 0x10;
    static constexpr Types::U64 FRAME_CNTEL0ACR = 0x14;
    static constexpr Types::U64 FRAME_CNTVOFF = 0x18;
    static constexpr Types::U64 FRAME_CNTP_CVAL = 0x20;
    static constexpr Types::U64 FRAME_CNTP_TVAL = 0x28;
    static constexpr Types::U64 FRAME_CNTP_CTL = 0x2C;
    static constexpr Types::U64 FRAME_CNTV_CVAL = 0x30;
    static constexpr Types::U64 FRAME_CNTV_TVAL = 0x38;
    static constexpr Types::U64 FRAME_CNTV_CTL = 0x3C;

    static constexpr Types::U32 TIMER_ENABLE = 1u << 0;
    static constexpr Types::U32 TIMER_IMASK = 1u << 1;
    static constexpr Types::U32 TIMER_ISTATUS = 1u << 2;
    static constexpr Types::U32 TIDR_FRAME_FIELD = 0xF;
    static constexpr Types::U32 TIDR_FRAME_PRESENT = 0x3;

    struct Frame
    {
        Types::U64 virtualOffset;
        Types::U64 physicalCompare;
        Types::U64 virtualCompare;
        Types::U32 physicalControl;
        Types::U32 virtualControl;
        Types::U32 el0Access;
        Types::U32 access;
    };

    struct SavedState
    {
        Frame frames[FRAME_COUNT];
        Types::U32 frequency;
        Types::U32 nonSecureAccess;
    };

    Types::Status Initialise();
    void Shutdown();

    Types::U32 RegionCount();

    void SaveState(SavedState& destination);
    bool RestoreState(const SavedState& source);
}
