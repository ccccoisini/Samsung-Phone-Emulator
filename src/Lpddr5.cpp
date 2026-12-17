#include "Lpddr5.hpp"

#include "Log.hpp"

#include <cstring>

static Types::U8 modeRegisters[Lpddr5::CHANNEL_COUNT][Lpddr5::RANK_COUNT][Lpddr5::MODE_REGISTER_COUNT];

static bool Valid(Types::U32 channel, Types::U32 rank)
{
    return channel < Lpddr5::CHANNEL_COUNT && rank < Lpddr5::RANK_COUNT;
}

static Types::U32 RunTimeClocks(Types::U8 code)
{
    if (code < Lpddr5::RUN_TIME_SHORT_LIMIT) return code * Lpddr5::RUN_TIME_SHORT_UNIT;

    return Lpddr5::RUN_TIME_LONG_BASE << ((code >> Lpddr5::RUN_TIME_LONG_SHIFT) - 1);
}

void Lpddr5::Reset()
{
    std::memset(modeRegisters, 0, sizeof(modeRegisters));

    for (Types::U32 channel = 0; channel < Lpddr5::CHANNEL_COUNT; ++channel)
    {
        for (Types::U32 rank = 0; rank < Lpddr5::RANK_COUNT; ++rank)
        {
            modeRegisters[channel][rank][Lpddr5::MR_MANUFACTURER] = Lpddr5::MANUFACTURER_SAMSUNG;
            modeRegisters[channel][rank][Lpddr5::MR_DENSITY] = Lpddr5::DENSITY_DEFAULT;
        }
    }
}

void Lpddr5::ModeRegisterWrite(Types::U32 channel, Types::U32 rank, Types::U8 address, Types::U8 value)
{
    if (!Valid(channel, rank)) return;
    if (address == Lpddr5::MR_MANUFACTURER || address == Lpddr5::MR_REVISION1 || address == Lpddr5::MR_REVISION2) return;
    if (address == Lpddr5::MR_DENSITY) return;
    if (address == Lpddr5::MR_OSCILLATOR_COUNT_LOW || address == Lpddr5::MR_OSCILLATOR_COUNT_HIGH) return;

    modeRegisters[channel][rank][address] = value;

    LOG_DEBUG(Log::Category::Device, "lpddr5: ch%u rank%u MR%u = 0x%02x", channel, rank, address, value);
}

Types::U8 Lpddr5::ModeRegisterRead(Types::U32 channel, Types::U32 rank, Types::U8 address)
{
    if (!Valid(channel, rank)) return 0;

    return modeRegisters[channel][rank][address];
}

void Lpddr5::StartOscillator(Types::U32 channel, Types::U32 rank)
{
    if (!Valid(channel, rank)) return;

    const Types::U32 clocks = RunTimeClocks(modeRegisters[channel][rank][Lpddr5::MR_OSCILLATOR_RUN_TIME]);
    Types::U32 count = clocks * Lpddr5::OSCILLATOR_RATIO_NUMERATOR / Lpddr5::OSCILLATOR_RATIO_DENOMINATOR;

    if (count > Lpddr5::OSCILLATOR_COUNT_LIMIT) count = Lpddr5::OSCILLATOR_COUNT_LIMIT;

    modeRegisters[channel][rank][Lpddr5::MR_OSCILLATOR_COUNT_LOW] = static_cast<Types::U8>(count);
    modeRegisters[channel][rank][Lpddr5::MR_OSCILLATOR_COUNT_HIGH] = static_cast<Types::U8>(count >> 8);

    LOG_DEBUG(Log::Category::Device, "lpddr5: ch%u rank%u DQS oscillator ran %u clocks, count %u", channel, rank, clocks, count);
}

void Lpddr5::SaveState(Lpddr5::SavedState& destination)
{
    std::memcpy(destination.modeRegisters, modeRegisters, sizeof(modeRegisters));
}

void Lpddr5::RestoreState(const Lpddr5::SavedState& source)
{
    std::memcpy(modeRegisters, source.modeRegisters, sizeof(modeRegisters));
}
