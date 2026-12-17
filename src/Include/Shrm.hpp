#pragma once

#include "Types.hpp"

namespace Shrm
{
    static constexpr Types::U64 SPROC_SIZE = 0x10000;
    static constexpr Types::U32 SPROC_WORDS = static_cast<Types::U32>(SPROC_SIZE / 4);

    static constexpr Types::GuestPhys RUN_CTRL_ADDRESS = 0x24848020ULL;
    static constexpr Types::U32 RUN_ENABLE = 1u << 25;

    static constexpr Types::U64 SPROC_BOOT_CLEAR = 0x7004;
    static constexpr Types::U64 SPROC_BOOT_STATUS = 0x7008;
    static constexpr Types::U32 BOOT_STATUS_READY = 1u << 4;

    static constexpr Types::U64 SPROC_COMMAND_TRIGGER = 0x7064;
    static constexpr Types::U64 SPROC_COMMAND_WORD = 0x7068;
    static constexpr Types::U64 SPROC_COMMAND_RESPONSE = 0x706C;
    static constexpr Types::U32 COMMAND_TRIGGER_BIT = 1u << 0;
    static constexpr Types::U32 COMMAND_ACK_MASK = 0xFCFF0000u;
    static constexpr Types::U32 COMMAND_ACK_BITS = 0xF0u;
    static constexpr Types::U32 COMMAND_GROUP_SHIFT = 24;
    static constexpr Types::U32 COMMAND_PHASE_SHIFT = 16;
    static constexpr Types::U32 COMMAND_FIELD_MASK = 0xFFu;
    static constexpr Types::U32 GROUP_CLOCK_SWITCH = 0x09u;
    static constexpr Types::U32 PHASE_SWITCH = 0x09u;

    static constexpr Types::U64 DATA_RAM_OFFSET = 0x10000;
    static constexpr Types::U64 DATA_VERSION_MAJOR = 0x00;
    static constexpr Types::U64 DATA_VERSION_MINOR = 0x08;
    static constexpr Types::U64 DATA_REPLY_MAJOR = 0x0C;
    static constexpr Types::U64 DATA_REPLY_STATUS = 0x10;
    static constexpr Types::U64 DATA_REPLY_MINOR = 0x14;
    static constexpr Types::U64 DATA_ACTIVE_SET = 0x1098;
    static constexpr Types::U64 DATA_PERIOD_TAPS = 0x109C;
    static constexpr Types::U32 PERIOD_TAPS = 0x200;
    static constexpr Types::U64 DATA_CLOCK_PLANS = 0x0360;
    static constexpr Types::U64 CLOCK_PLAN_STRIDE = 0x10;
    static constexpr Types::U64 CLOCK_PLAN_PERIOD = 0xC;
    static constexpr Types::U32 CLOCK_PLAN_COUNT = 11;
    static constexpr Types::U32 COMMAND_PLAN_MASK = 0xFFu;

    struct SavedState
    {
        Types::U32 sproc[SPROC_WORDS];
        Types::U32 booted;
    };

    Types::Status Initialise();
    void Shutdown();

    Types::U32 RegionCount();
    bool Booted();
    void NoteRunControl(Types::U32 value);

    void SaveState(SavedState& destination);
    bool RestoreState(const SavedState& source);
}
