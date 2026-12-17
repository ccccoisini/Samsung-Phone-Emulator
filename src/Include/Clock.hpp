#pragma once

#include "Types.hpp"

namespace Clock
{
    enum class Mode
    {
        InstructionDriven,
        WallClock
    };

    struct Config
    {
        Mode mode;
        Types::U64 virtualCpuHz;
        Types::U32 ipcNumerator;
        Types::U32 ipcDenominator;
    };

    static constexpr Types::U64 CNTFRQ_HZ = 19200000;
    static constexpr Types::U64 MAX_SKIP_NANOS = 60ULL * 1000000000ULL;

    struct SavedState
    {
        Types::U64 instructionsRetired;
        Types::U64 skippedNanos;
        Types::U64 nanosNumerator;
        Types::U64 nanosDenominator;
        Types::U64 counterNumerator;
        Types::U64 counterDenominator;
        Types::U32 mode;
        Types::U32 reserved;
    };

    Config DefaultConfig();

    Types::Status Initialise(const Config& config);
    void Shutdown();

    using CounterSource = Types::U64 (*)();

    Types::U64 GuestNanos();
    Types::U64 CounterValue();
    void SetCounterSource(CounterSource source);

    void AdvanceInstructions(Types::U64 retired);
    Types::U64 SkipTo(Types::U64 targetNanos);
    Types::U64 SkippedNanos();
    Types::U64* RetiredCounterStorage();

    void SelectCore(Types::U32 coreIndex);
    void ParkCore(Types::U32 coreIndex);
    Types::U32 ActiveCore();
    Types::U64 CorePosition(Types::U32 coreIndex);
    Types::U64 ElapsedInstructions();

    Types::U64 HostNanos();
    Types::U32 AchievedRatioPerMille();

    Mode CurrentMode();

    bool SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
