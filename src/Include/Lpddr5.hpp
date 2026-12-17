#pragma once

#include "Types.hpp"

namespace Lpddr5
{
    static constexpr Types::U32 CHANNEL_COUNT = 4;
    static constexpr Types::U32 RANK_COUNT = 2;
    static constexpr Types::U32 MODE_REGISTER_COUNT = 256;

    static constexpr Types::U8 MR_MANUFACTURER = 5;
    static constexpr Types::U8 MR_REVISION1 = 6;
    static constexpr Types::U8 MR_REVISION2 = 7;
    static constexpr Types::U8 MR_DENSITY = 8;
    static constexpr Types::U8 MR_OSCILLATOR_COUNT_LOW = 35;
    static constexpr Types::U8 MR_OSCILLATOR_COUNT_HIGH = 36;
    static constexpr Types::U8 MR_OSCILLATOR_RUN_TIME = 37;

    static constexpr Types::U8 MANUFACTURER_SAMSUNG = 0x01;
    static constexpr Types::U8 DENSITY_DEFAULT = 0x00;

    static constexpr Types::U32 RUN_TIME_SHORT_LIMIT = 0x40;
    static constexpr Types::U32 RUN_TIME_SHORT_UNIT = 16;
    static constexpr Types::U32 RUN_TIME_LONG_BASE = 2048;
    static constexpr Types::U32 RUN_TIME_LONG_SHIFT = 6;
    static constexpr Types::U32 OSCILLATOR_RATIO_NUMERATOR = 3;
    static constexpr Types::U32 OSCILLATOR_RATIO_DENOMINATOR = 2;
    static constexpr Types::U32 OSCILLATOR_COUNT_LIMIT = 0xFFFE;

    struct SavedState
    {
        Types::U8 modeRegisters[CHANNEL_COUNT][RANK_COUNT][MODE_REGISTER_COUNT];
    };

    void Reset();

    void ModeRegisterWrite(Types::U32 channel, Types::U32 rank, Types::U8 address, Types::U8 value);
    Types::U8 ModeRegisterRead(Types::U32 channel, Types::U32 rank, Types::U8 address);
    void StartOscillator(Types::U32 channel, Types::U32 rank);

    void SaveState(SavedState& destination);
    void RestoreState(const SavedState& source);
}
