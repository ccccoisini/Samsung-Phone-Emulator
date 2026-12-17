#include "ExitStats.hpp"

#include "Log.hpp"
#include "Mmio.hpp"

#include <atomic>
#include <cstdio>

struct Histogram
{
    std::atomic<Types::U64> buckets[ExitStats::BUCKET_COUNT];
    std::atomic<Types::U64> count;
    std::atomic<Types::U64> totalNanos;
    std::atomic<Types::U64> maxNanos;
};

struct RegionCounters
{
    Histogram hold;
    std::atomic<Types::U64> unlocked;
};

static Histogram gWait[ExitStats::KIND_COUNT];
static Histogram gHold[ExitStats::KIND_COUNT];
static std::atomic<Types::U64> gUnlocked[ExitStats::KIND_COUNT];
static RegionCounters gRegions[Mmio::INDEX_CAPACITY];
static Histogram gServiceWait;
static Histogram gServiceHold;

static constexpr const char* KIND_NAMES[ExitStats::KIND_COUNT] =
{
    "mmio", "sysreg", "monitor", "wfx", "canceled", "breakpoint", "other"
};

static void Clear(Histogram& histogram)
{
    for (auto& bucket : histogram.buckets) bucket.store(0, std::memory_order_relaxed);
    histogram.count.store(0, std::memory_order_relaxed);
    histogram.totalNanos.store(0, std::memory_order_relaxed);
    histogram.maxNanos.store(0, std::memory_order_relaxed);
}

static void Add(Histogram& histogram, Types::U64 nanos)
{
    histogram.buckets[ExitStats::BucketOf(nanos)].fetch_add(1, std::memory_order_relaxed);
    histogram.count.fetch_add(1, std::memory_order_relaxed);
    histogram.totalNanos.fetch_add(nanos, std::memory_order_relaxed);
    Types::U64 seen = histogram.maxNanos.load(std::memory_order_relaxed);
    while (nanos > seen && !histogram.maxNanos.compare_exchange_weak(seen, nanos, std::memory_order_relaxed))
    {
    }
}

static Types::U64 Quantile(const Histogram& histogram, Types::U64 count, Types::U32 perMille)
{
    if (count == 0) return 0;
    const Types::U64 target = (count * perMille + 999) / 1000;
    Types::U64 seen = 0;
    for (Types::U32 bucket = 0; bucket < ExitStats::BUCKET_COUNT; ++bucket)
    {
        seen += histogram.buckets[bucket].load(std::memory_order_relaxed);
        if (seen >= target) return ExitStats::BucketCeiling(bucket);
    }
    return histogram.maxNanos.load(std::memory_order_relaxed);
}

static ExitStats::Summary Summarise(const Histogram& histogram)
{
    ExitStats::Summary summary = {};
    summary.count = histogram.count.load(std::memory_order_relaxed);
    summary.totalNanos = histogram.totalNanos.load(std::memory_order_relaxed);
    summary.maxNanos = histogram.maxNanos.load(std::memory_order_relaxed);
    summary.p50Nanos = Quantile(histogram, summary.count, 500);
    summary.p99Nanos = Quantile(histogram, summary.count, 990);
    if (summary.p50Nanos > summary.maxNanos) summary.p50Nanos = summary.maxNanos;
    if (summary.p99Nanos > summary.maxNanos) summary.p99Nanos = summary.maxNanos;
    return summary;
}

Types::U32 ExitStats::BucketOf(Types::U64 nanos)
{
    if (nanos < 4) return static_cast<Types::U32>(nanos);
    const Types::U32 top = 63u - static_cast<Types::U32>(__builtin_clzll(nanos));
    const Types::U32 bucket = (top - 1u) * 4u + static_cast<Types::U32>((nanos >> (top - 2u)) & 3u);
    return bucket < ExitStats::BUCKET_COUNT ? bucket : ExitStats::BUCKET_COUNT - 1u;
}

Types::U64 ExitStats::BucketCeiling(Types::U32 bucket)
{
    if (bucket < 4) return bucket;
    const Types::U32 top = bucket / 4u + 1u;
    return ((Types::U64(5u + bucket % 4u)) << (top - 2u)) - 1u;
}

void ExitStats::Reset()
{
    for (Types::U32 kind = 0; kind < ExitStats::KIND_COUNT; ++kind)
    {
        Clear(gWait[kind]);
        Clear(gHold[kind]);
        gUnlocked[kind].store(0, std::memory_order_relaxed);
    }
    for (auto& region : gRegions)
    {
        Clear(region.hold);
        region.unlocked.store(0, std::memory_order_relaxed);
    }
    Clear(gServiceWait);
    Clear(gServiceHold);
}

void ExitStats::RecordWait(ExitStats::Kind kind, Types::U64 nanos)
{
    Add(gWait[static_cast<Types::U32>(kind)], nanos);
}

void ExitStats::RecordHold(ExitStats::Kind kind, Types::U64 nanos)
{
    Add(gHold[static_cast<Types::U32>(kind)], nanos);
}

void ExitStats::RecordUnlocked(ExitStats::Kind kind)
{
    gUnlocked[static_cast<Types::U32>(kind)].fetch_add(1, std::memory_order_relaxed);
}

void ExitStats::RecordRegion(Types::U32 index, Types::U64 nanos, bool locked)
{
    if (index >= Mmio::INDEX_CAPACITY) return;
    Add(gRegions[index].hold, nanos);
    if (!locked) gRegions[index].unlocked.fetch_add(1, std::memory_order_relaxed);
}

void ExitStats::RecordService(Types::U64 waitNanos, Types::U64 holdNanos)
{
    Add(gServiceWait, waitNanos);
    Add(gServiceHold, holdNanos);
}

ExitStats::Summary ExitStats::WaitSummary(ExitStats::Kind kind)
{
    return Summarise(gWait[static_cast<Types::U32>(kind)]);
}

ExitStats::Summary ExitStats::HoldSummary(ExitStats::Kind kind)
{
    return Summarise(gHold[static_cast<Types::U32>(kind)]);
}

ExitStats::Summary ExitStats::RegionSummary(Types::U32 index)
{
    if (index >= Mmio::INDEX_CAPACITY) return {};
    return Summarise(gRegions[index].hold);
}

Types::U64 ExitStats::UnlockedCount(ExitStats::Kind kind)
{
    return gUnlocked[static_cast<Types::U32>(kind)].load(std::memory_order_relaxed);
}

Types::U64 ExitStats::RegionUnlockedCount(Types::U32 index)
{
    if (index >= Mmio::INDEX_CAPACITY) return 0;
    return gRegions[index].unlocked.load(std::memory_order_relaxed);
}

ExitStats::Summary ExitStats::ServiceWaitSummary()
{
    return Summarise(gServiceWait);
}

ExitStats::Summary ExitStats::ServiceHoldSummary()
{
    return Summarise(gServiceHold);
}

const char* ExitStats::KindName(ExitStats::Kind kind)
{
    const Types::U32 index = static_cast<Types::U32>(kind);
    return index < ExitStats::KIND_COUNT ? KIND_NAMES[index] : "?";
}

static Types::U32 TopRegions(Types::U32* order, Types::U32 capacity, bool byMax)
{
    Types::U32 found = 0;
    Types::U64 totals[ExitStats::REPORTED_REGIONS] = {};
    for (Types::U32 index = 0; index < Mmio::INDEX_CAPACITY; ++index)
    {
        const Types::U64 total = byMax ? gRegions[index].hold.maxNanos.load(std::memory_order_relaxed)
                                       : gRegions[index].hold.totalNanos.load(std::memory_order_relaxed);
        if (total == 0) continue;
        Types::U32 slot = found < capacity ? found++ : capacity;
        if (slot == capacity)
        {
            if (total <= totals[capacity - 1]) continue;
            slot = capacity - 1;
        }
        while (slot > 0 && totals[slot - 1] < total)
        {
            totals[slot] = totals[slot - 1];
            order[slot] = order[slot - 1];
            --slot;
        }
        totals[slot] = total;
        order[slot] = index;
    }
    return found;
}

static const char* RegionName(Types::U32 index)
{
    const Mmio::Region* region = Mmio::RegionAtIndex(index);
    return region && region->name ? region->name : "?";
}

static void Append(std::string& out, const char* format, unsigned long long a, unsigned long long b, unsigned long long c,
                   unsigned long long d, unsigned long long e)
{
    char text[192];
    std::snprintf(text, sizeof(text), format, a, b, c, d, e);
    out += text;
}

void ExitStats::Line(std::string& out)
{
    Types::U64 waitNanos = 0, holdNanos = 0, exits = 0;
    for (Types::U32 kind = 0; kind < ExitStats::KIND_COUNT; ++kind)
    {
        const auto wait = ExitStats::WaitSummary(static_cast<Kind>(kind));
        waitNanos += wait.totalNanos;
        holdNanos += ExitStats::HoldSummary(static_cast<Kind>(kind)).totalNanos;
        exits += wait.count + ExitStats::UnlockedCount(static_cast<Kind>(kind));
    }
    Append(out, "exits=%llu lock_wait_ms=%llu lock_hold_ms=%llu service_hold_ms=%llu service_p99_us=%llu", exits, waitNanos / 1000000,
           holdNanos / 1000000, ExitStats::ServiceHoldSummary().totalNanos / 1000000, ExitStats::ServiceHoldSummary().p99Nanos / 1000);
    for (Types::U32 kind = 0; kind < ExitStats::KIND_COUNT; ++kind)
    {
        const auto wait = ExitStats::WaitSummary(static_cast<Kind>(kind));
        const auto hold = ExitStats::HoldSummary(static_cast<Kind>(kind));
        const Types::U64 unlocked = ExitStats::UnlockedCount(static_cast<Kind>(kind));
        if (wait.count == 0 && unlocked == 0) continue;
        out += " ";
        out += ExitStats::KindName(static_cast<Kind>(kind));
        Append(out, "=%llu/%llu wait_us=%llu/%llu/%llu", wait.count, unlocked, wait.p50Nanos / 1000, wait.p99Nanos / 1000,
               wait.maxNanos / 1000);
        Append(out, " hold_us=%llu/%llu/%llu", hold.p50Nanos / 1000, hold.p99Nanos / 1000, hold.maxNanos / 1000, 0, 0);
    }
    Types::U32 order[ExitStats::REPORTED_REGIONS] = {};
    const Types::U32 found = TopRegions(order, ExitStats::REPORTED_REGIONS, false);
    out += " top:";
    for (Types::U32 rank = 0; rank < found; ++rank)
    {
        const auto region = ExitStats::RegionSummary(order[rank]);
        out += " ";
        out += RegionName(order[rank]);
        Append(out, "=%llu/%llums/p99_us=%llu/max_us=%llu/unlocked=%llu", region.count, region.totalNanos / 1000000,
               region.p99Nanos / 1000, region.maxNanos / 1000, ExitStats::RegionUnlockedCount(order[rank]));
    }
}

void ExitStats::Report()
{
    for (Types::U32 kind = 0; kind < ExitStats::KIND_COUNT; ++kind)
    {
        const auto wait = ExitStats::WaitSummary(static_cast<Kind>(kind));
        const auto hold = ExitStats::HoldSummary(static_cast<Kind>(kind));
        const Types::U64 unlocked = ExitStats::UnlockedCount(static_cast<Kind>(kind));
        if (wait.count == 0 && unlocked == 0) continue;
        LOG_INFO(Log::Category::Machine,
                 "hvf: exit %s locked=%llu unlocked=%llu wait_ms=%llu wait_ns p50=%llu p99=%llu max=%llu hold_ms=%llu hold_ns p50=%llu p99=%llu max=%llu",
                 ExitStats::KindName(static_cast<Kind>(kind)), static_cast<unsigned long long>(wait.count),
                 static_cast<unsigned long long>(unlocked), static_cast<unsigned long long>(wait.totalNanos / 1000000),
                 static_cast<unsigned long long>(wait.p50Nanos), static_cast<unsigned long long>(wait.p99Nanos),
                 static_cast<unsigned long long>(wait.maxNanos), static_cast<unsigned long long>(hold.totalNanos / 1000000),
                 static_cast<unsigned long long>(hold.p50Nanos), static_cast<unsigned long long>(hold.p99Nanos),
                 static_cast<unsigned long long>(hold.maxNanos));
    }
    const auto serviceWait = ExitStats::ServiceWaitSummary();
    const auto serviceHold = ExitStats::ServiceHoldSummary();
    LOG_INFO(Log::Category::Machine, "hvf: service rounds=%llu wait_ms=%llu wait_p99_ns=%llu hold_ms=%llu hold_ns p50=%llu p99=%llu max=%llu",
             static_cast<unsigned long long>(serviceHold.count), static_cast<unsigned long long>(serviceWait.totalNanos / 1000000),
             static_cast<unsigned long long>(serviceWait.p99Nanos), static_cast<unsigned long long>(serviceHold.totalNanos / 1000000),
             static_cast<unsigned long long>(serviceHold.p50Nanos), static_cast<unsigned long long>(serviceHold.p99Nanos),
             static_cast<unsigned long long>(serviceHold.maxNanos));
    for (const bool byMax : { false, true })
    {
        Types::U32 order[ExitStats::REPORTED_REGIONS] = {};
        const Types::U32 found = TopRegions(order, ExitStats::REPORTED_REGIONS, byMax);
        for (Types::U32 rank = 0; rank < found; ++rank)
        {
            const auto region = ExitStats::RegionSummary(order[rank]);
            const Mmio::Region* mapped = Mmio::RegionAtIndex(order[rank]);
            LOG_INFO(Log::Category::Machine, "hvf: %s %s base=0x%llx accesses=%llu unlocked=%llu total_ms=%llu ns p50=%llu p99=%llu max=%llu",
                     byMax ? "region-max" : "region", RegionName(order[rank]), static_cast<unsigned long long>(mapped ? mapped->base : 0),
                     static_cast<unsigned long long>(region.count), static_cast<unsigned long long>(ExitStats::RegionUnlockedCount(order[rank])),
                     static_cast<unsigned long long>(region.totalNanos / 1000000), static_cast<unsigned long long>(region.p50Nanos),
                     static_cast<unsigned long long>(region.p99Nanos), static_cast<unsigned long long>(region.maxNanos));
        }
    }
}
