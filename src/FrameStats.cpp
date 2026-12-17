#include "FrameStats.hpp"

#include "Clock.hpp"

#include <algorithm>
#include <cstdio>
#include <mutex>
#include <vector>

struct Samples
{
    std::vector<Types::U64> values;
};

struct TouchChain
{
    bool active;
    Types::U64 touchNanos;
    Types::U64 irqNanos;
    Types::U64 commit;
    Types::U64 commitNanos;
    Types::U64 doneNanos;
};

static std::mutex statsMutex;
static Types::U64 windowStart;
static Types::U64 commits;
static Types::U64 dones;
static Types::U64 presents;
static Types::U64 composes;
static Types::U64 skippedComposes;
static Types::U64 captures;
static Types::U64 staleCaptures;
static Types::U64 snapshotBytes;
static bool lastCaptureStale;
static Types::U64 lastPresentedCommit;
static TouchChain chain;
static Samples kickoffToDone;
static Samples snapshotTime;
static Samples composeTime;
static Samples touchToIrq;
static Samples touchToCommit;
static Samples touchToDone;
static Samples touchToPresent;
static Samples presentInterval;
static Types::U64 lastPresentNanos;

static void Add(Samples& samples, Types::U64 value)
{
    if (samples.values.size() >= FrameStats::SAMPLE_CAPACITY) return;

    samples.values.push_back(value);
}

static double Percentile(std::vector<Types::U64>& sorted, double fraction)
{
    if (sorted.empty()) return 0.0;

    const size_t index = static_cast<size_t>(fraction * static_cast<double>(sorted.size() - 1u) + 0.5);

    return static_cast<double>(sorted[index]) / 1e6;
}

static void Append(std::string& text, const char* name, Samples& samples)
{
    std::vector<Types::U64> sorted = samples.values;
    char buffer[192];

    std::sort(sorted.begin(), sorted.end());
    std::snprintf(buffer, sizeof(buffer), " %s_n=%zu %s_p50_ms=%.2f %s_p95_ms=%.2f %s_max_ms=%.2f", name, sorted.size(), name,
                  Percentile(sorted, 0.5), name, Percentile(sorted, 0.95), name, Percentile(sorted, 1.0));
    text += buffer;
}

static void ClearWindow(Types::U64 now)
{
    windowStart = now;
    commits = dones = presents = composes = skippedComposes = captures = staleCaptures = snapshotBytes = 0u;
    for (Samples* samples : { &kickoffToDone, &snapshotTime, &composeTime, &touchToIrq, &touchToCommit, &touchToDone, &touchToPresent,
                              &presentInterval })
        samples->values.clear();
}

void FrameStats::Reset()
{
    std::lock_guard<std::mutex> lock(statsMutex);

    ClearWindow(Clock::HostNanos());
    chain = {};
    lastCaptureStale = false;
    lastPresentedCommit = 0u;
    lastPresentNanos = 0u;
}

void FrameStats::NoteTouch()
{
    const Types::U64 now = Clock::HostNanos();
    std::lock_guard<std::mutex> lock(statsMutex);

    if (chain.active && now - chain.touchNanos < FrameStats::CHAIN_TIMEOUT_NANOS) return;

    chain = {};
    chain.active = true;
    chain.touchNanos = now;
}

void FrameStats::NoteTouchIrq()
{
    const Types::U64 now = Clock::HostNanos();
    std::lock_guard<std::mutex> lock(statsMutex);

    if (!chain.active || chain.irqNanos != 0u) return;

    chain.irqNanos = now;
}

void FrameStats::NoteKickoff(Types::U64 commit)
{
    const Types::U64 now = Clock::HostNanos();
    std::lock_guard<std::mutex> lock(statsMutex);

    ++commits;

    if (!chain.active || chain.irqNanos == 0u || chain.commit != 0u) return;

    chain.commit = commit;
    chain.commitNanos = now;
}

void FrameStats::NoteDone(Types::U64 commit, Types::U64 kickoffToDoneNanos)
{
    const Types::U64 now = Clock::HostNanos();
    std::lock_guard<std::mutex> lock(statsMutex);

    ++dones;
    Add(kickoffToDone, kickoffToDoneNanos);

    if (!chain.active || chain.commit == 0u || commit < chain.commit || chain.doneNanos != 0u) return;

    chain.doneNanos = now;
}

void FrameStats::NoteSnapshot(Types::U64 nanos, Types::U64 bytes)
{
    std::lock_guard<std::mutex> lock(statsMutex);

    snapshotBytes += bytes;
    Add(snapshotTime, nanos);
}

void FrameStats::NoteCompose(Types::U64 nanos)
{
    std::lock_guard<std::mutex> lock(statsMutex);

    ++composes;
    Add(composeTime, nanos);
}

void FrameStats::NoteSkippedCompose()
{
    std::lock_guard<std::mutex> lock(statsMutex);

    ++skippedComposes;
}

void FrameStats::NoteCapture(bool stale)
{
    std::lock_guard<std::mutex> lock(statsMutex);

    ++captures;
    if (stale) ++staleCaptures;
    lastCaptureStale = stale;
}

void FrameStats::NotePresent(Types::U64 commit)
{
    const Types::U64 now = Clock::HostNanos();
    std::lock_guard<std::mutex> lock(statsMutex);

    ++presents;
    lastPresentedCommit = commit;
    if (lastPresentNanos != 0u) Add(presentInterval, now - lastPresentNanos);
    lastPresentNanos = now;

    if (!chain.active || chain.commit == 0u || commit < chain.commit) return;

    Add(touchToIrq, chain.irqNanos - chain.touchNanos);
    Add(touchToCommit, chain.commitNanos - chain.touchNanos);
    if (chain.doneNanos != 0u) Add(touchToDone, chain.doneNanos - chain.touchNanos);
    Add(touchToPresent, now - chain.touchNanos);
    chain = {};
}

std::string FrameStats::Report()
{
    const Types::U64 now = Clock::HostNanos();
    std::lock_guard<std::mutex> lock(statsMutex);
    const double seconds = windowStart != 0u && now > windowStart ? static_cast<double>(now - windowStart) / 1e9 : 0.0;
    const double divisor = seconds > 0.0 ? seconds : 1.0;
    char buffer[512];

    std::snprintf(buffer, sizeof(buffer),
                  "window_s=%.2f commits=%llu commits_per_s=%.1f dones_per_s=%.1f composes_per_s=%.1f skipped_composes=%llu "
                  "presents_per_s=%.1f captures=%llu stale_captures=%llu last_capture_stale=%u last_presented_commit=%llu "
                  "snapshot_mb_per_s=%.1f",
                  seconds, static_cast<unsigned long long>(commits), static_cast<double>(commits) / divisor,
                  static_cast<double>(dones) / divisor, static_cast<double>(composes) / divisor,
                  static_cast<unsigned long long>(skippedComposes), static_cast<double>(presents) / divisor,
                  static_cast<unsigned long long>(captures), static_cast<unsigned long long>(staleCaptures), lastCaptureStale ? 1u : 0u,
                  static_cast<unsigned long long>(lastPresentedCommit), static_cast<double>(snapshotBytes) / divisor / 1e6);

    std::string text = buffer;

    Append(text, "kickoff_done", kickoffToDone);
    Append(text, "snapshot", snapshotTime);
    Append(text, "compose", composeTime);
    Append(text, "present_interval", presentInterval);
    Append(text, "touch_irq", touchToIrq);
    Append(text, "touch_commit", touchToCommit);
    Append(text, "touch_done", touchToDone);
    Append(text, "touch_present", touchToPresent);
    ClearWindow(now);

    return text;
}
