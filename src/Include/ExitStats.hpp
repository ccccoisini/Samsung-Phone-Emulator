#pragma once

#include "Types.hpp"

#include <string>

namespace ExitStats
{
    enum class Kind : Types::U32
    {
        Mmio,
        SysReg,
        Monitor,
        Wait,
        Canceled,
        Breakpoint,
        Other,
        Count
    };

    static constexpr Types::U32 KIND_COUNT = static_cast<Types::U32>(Kind::Count);
    static constexpr Types::U32 BUCKET_COUNT = 168;
    static constexpr Types::U32 REPORTED_REGIONS = 10;

    struct Summary
    {
        Types::U64 count;
        Types::U64 totalNanos;
        Types::U64 maxNanos;
        Types::U64 p50Nanos;
        Types::U64 p99Nanos;
    };

    void Reset();
    void RecordWait(Kind kind, Types::U64 nanos);
    void RecordHold(Kind kind, Types::U64 nanos);
    void RecordUnlocked(Kind kind);
    void RecordRegion(Types::U32 index, Types::U64 nanos, bool locked);
    void RecordService(Types::U64 waitNanos, Types::U64 holdNanos);

    Types::U32 BucketOf(Types::U64 nanos);
    Types::U64 BucketCeiling(Types::U32 bucket);

    Summary WaitSummary(Kind kind);
    Summary HoldSummary(Kind kind);
    Summary RegionSummary(Types::U32 index);
    Types::U64 UnlockedCount(Kind kind);
    Types::U64 RegionUnlockedCount(Types::U32 index);
    Summary ServiceWaitSummary();
    Summary ServiceHoldSummary();
    const char* KindName(Kind kind);

    void Line(std::string& out);
    void Report();
}
