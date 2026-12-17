#pragma once

#include "Types.hpp"

namespace Xpu
{
    static constexpr Types::U32 INSTANCE_COUNT = 32;
    static constexpr Types::U64 GROUP_BASE = 0x1000;
    static constexpr Types::U64 GROUP_STRIDE = 0x40;
    static constexpr Types::U32 MAX_GROUPS = 256;
    static constexpr Types::U64 MAX_REGISTER_SPAN = GROUP_BASE + MAX_GROUPS * GROUP_STRIDE;
    static constexpr Types::U32 MAX_REGISTER_WORDS = static_cast<Types::U32>(MAX_REGISTER_SPAN / 4);

    static constexpr Types::U64 IDR0_OFFSET = 0x0;
    static constexpr Types::U64 IDR1_OFFSET = 0x4;
    static constexpr Types::U64 IDR2_OFFSET = 0x8;
    static constexpr Types::U64 REV_OFFSET = 0xC;
    static constexpr Types::U64 IDENTITY_END = 0x10;
    static constexpr Types::U64 CONTROL_OFFSET = 0x100;
    static constexpr Types::U64 GROUP_ENABLE_OFFSET = 0x4;
    static constexpr Types::U64 GROUP_START_OFFSET = 0xC;
    static constexpr Types::U64 GROUP_END_OFFSET = 0x14;
    static constexpr Types::U32 GROUP_ENABLE = 1u << 0;

    static constexpr Types::U32 IDR0_GROUPS_SHIFT = 16;
    static constexpr Types::U32 IDR1_CLIENT_WIDTH_SHIFT = 24;
    static constexpr Types::U32 IDR1_ADDRESS_MSB_SHIFT = 8;
    static constexpr Types::U32 REVISION_4_0_0 = 0x40000000u;

    static constexpr Types::U8 TYPE_MPU = 0;
    static constexpr Types::U8 TYPE_APU = 1;
    static constexpr Types::U8 TYPE_RPU = 2;

    struct Instance
    {
        Types::GuestPhys base;
        Types::U32 id;
        Types::U8 type;
        Types::U16 groups;
        Types::U8 addressLsb;
        Types::U8 addressMsb;
        bool overlay;
    };

    struct SavedState
    {
        Types::U32 regs[INSTANCE_COUNT][MAX_REGISTER_WORDS];
    };

    Types::Status Initialise();
    void Shutdown();

    Types::U32 RegionCount();
    Types::U32 OverlayCount();
    const Instance& InstanceAt(Types::U32 index);
    Types::U64 RegisterSpan(const Instance& instance);
    Types::U32 IdentityRegister(const Instance& instance, Types::U64 offset);
    Types::U32 ReleaseRange(Types::GuestPhys start, Types::GuestPhys end);

    void SaveState(SavedState& destination);
    bool RestoreState(const SavedState& source);
}
