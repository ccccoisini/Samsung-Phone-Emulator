#include "Gpu.hpp"

#include "Clock.hpp"
#include "Gic.hpp"
#include "GpuBands.hpp"
#include "GpuDraw.hpp"
#include "GpuDump.hpp"
#include "GpuExec.hpp"
#include "GpuMemory.hpp"
#include "GpuMetal.hpp"
#include "GpuResolve.hpp"
#include "GpuSurface.hpp"
#include "KgslSmmu.hpp"
#include "Log.hpp"
#include "Memory.hpp"
#include "Mmio.hpp"
#include "Pm4Capture.hpp"
#include "Smmu.hpp"
#include "SocMap.hpp"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <pthread.h>
#include <string>
#include <thread>
#include <vector>

struct ContextRecord
{
    Types::U64 pageTable;
    Types::U64 startTimestampIova;
    Types::U64 endTimestampIova;
    Types::U32 lastTimestamp;
    Types::U32 lastQueuedTimestamp;
    Types::U32 queued;
    Types::U32 retired;
    Types::U32 reportedQueued;
    Types::U32 reportedRetired;
    Types::U32 level;
    bool valid;
};

static Types::U32 gpuRegisters[Gpu::GPU_REGISTER_WORDS];
static Types::U32 gmuRegisters[Gpu::GMU_REGISTER_WORDS];
static Types::U32 gmuAoRegisters[Gpu::GMU_AO_REGISTER_WORDS];
static Types::U32 gmuPdcRegisters[Gpu::GMU_PDC_REGISTER_WORDS];

static ContextRecord contexts[Gpu::CONTEXT_SLOTS];

static Irq::Line interruptLine = Irq::INVALID_LINE;

static bool registered;
static bool interruptAsserted;

static Types::U64 queueTableIova;
static Types::U32 gmu2hostInterrupt;
static Types::U32 interruptMask;
static Types::U32 powerState;

static Types::U32 commandsHandled;
static Types::U32 acksPosted;
static Types::U32 submissionsRetired;
static Types::U32 memstoreWrites;
static Types::U32 issuedBuffers;
static Types::U32 translationFailures;
static Types::U32 queueFaults;

static Types::U32 translationFailureLog;
static Types::U32 queueFaultLog;

static Types::U32 doorbells;
static Types::U32 messageCounts[256];
static Types::U32 messageLogs[256];
static Types::U64 stateReportStart;
static Types::U32 stateReportDoorbells;
static Types::U32 stateReportRetired;
static constexpr Types::U64 STATE_REPORT_NANOS = 2000000000ull;
static constexpr Types::U32 MESSAGE_LOG_LIMIT = 3u;
static constexpr Types::U32 MESSAGE_LOG_WORDS = 10u;

static bool executionEnabled = true;
static std::atomic<Types::U32> submissionsExecuted { 0 };

struct PendingSubmission
{
    Types::U64 pageTable;
    Types::U32 context;
    Types::U32 timestamp;
    Types::U32 flags;
    Types::U32 ibCount;
    bool execute;
    Types::U64 gpuTicket;
    Types::U64 queuedNanos;
    Types::U64 startedNanos;
    Types::U64 executedNanos;
    Pm4::IbEntry ibs[Gpu::MAX_OBSERVED_IBS];
};

struct LatencyStats
{
    Types::U64 retired;
    Types::U64 queuedNanos;
    Types::U64 executeNanos;
    Types::U64 completeNanos;
    Types::U64 maxNanos;
    Types::U64 windowStart;
    Types::U64 acknowledged;
    Types::U64 acknowledgeNanos;
    Types::U64 acknowledgeMaxNanos;
    Types::U64 timed;
    Types::U64 gpuWaitNanos;
    Types::U64 gpuRunNanos;
    Types::U64 handlerNanos;
    Types::U64 retireNanos;
};

static LatencyStats latency;
static constexpr Types::U64 LATENCY_REPORT_NANOS = 5000000000ull;
static constexpr Types::U64 SLOW_SUBMISSION_NANOS = 100000000ull;
static Types::U64 retireRaisedNanos;

static std::atomic<Types::U64> lastGpuTicket{0u};

static PendingSubmission pendingSubmissions[Gpu::PENDING_SUBMISSIONS];
static Types::U64 submitIndex;
static Types::U64 executeIndex;
static Types::U64 completeIndex;
static std::deque<Types::U32> waitingSlots[Gpu::RINGBUFFER_LEVELS];
static std::deque<Types::U32> executedSlots;
static std::vector<Types::U32> freeSlots;

static void ResetSlots()
{
    for (std::deque<Types::U32>& waiting : waitingSlots) waiting.clear();

    executedSlots.clear();
    freeSlots.clear();

    for (Types::U32 slot = Gpu::PENDING_SUBMISSIONS; slot > 0u; --slot) freeSlots.push_back(slot - 1u);
}
static std::mutex queueMutex;
static std::condition_variable queueChanged;
static std::thread worker;
static std::mutex* workerDeviceMutex = nullptr;
static Gpu::CompletionNotifier completionNotifier = nullptr;
static bool workerStop;
static std::atomic<bool> workerActive { false };

static std::mutex recordingMutex;
static std::string recordingPath;
static bool recordingChanged;
static bool recordingStart;

static_assert(Gpu::GMU_REGISTER_WORDS * 4ull == SocMap::GMU_SIZE, "the gmu shadow must match the mapped window");
static_assert(Gpu::GPU_REGISTER_WORDS * 4ull == SocMap::GPU_SIZE, "the gpu shadow must match the mapped window");
static_assert(Gpu::GMU_AO_REGISTER_WORDS * 4ull == SocMap::GMU_AO_SIZE, "the always on shadow must match the window");
static_assert(Gpu::GMU_PDC_REGISTER_WORDS * 4ull == SocMap::GMU_PDC_SIZE, "the pdc shadow must match the window");
static_assert(SocMap::GMU_BASE - SocMap::GPU_BASE == Gpu::GMU_REGMAP_BASE_DWORD * 4ull,
              "kgsl_regmap indexes every gen7 register as a dword from the kgsl_3d0_reg_memory base, so the gmu "
              "window origin must be exactly that many dwords above it");

static Types::U64 AccessWidth(Types::AccessSize size)
{
    const Types::U64 width = static_cast<Types::U64>(size);

    return width > 8ull ? 8ull : width;
}

static Types::U64 MaskToWidth(Types::U64 value, Types::U64 width)
{
    if (width >= 8ull) return value;

    return value & ((1ull << (width * 8ull)) - 1ull);
}

static constexpr Types::U64 GpuOffset(Types::U64 dword)
{
    return (dword - Gpu::GPU_REGMAP_BASE_DWORD) * 4ull;
}

static constexpr Types::U64 GmuOffset(Types::U64 dword)
{
    return (dword - Gpu::GMU_REGMAP_BASE_DWORD) * 4ull;
}

static void UpdateInterrupt()
{
    const bool level = (gmu2hostInterrupt & ~interruptMask) != 0u;

    interruptAsserted = level;

    if (interruptLine == Irq::INVALID_LINE) return;

    Irq::SetLevel(interruptLine, level);
}

static bool ResolveGmuAddress(Types::U64 iova, Types::GuestPhys& physical)
{
    physical = 0;

    if (iova == 0ull) return false;

    if (KgslSmmu::TranslateStream(KgslSmmu::STREAM_GMU, iova, physical) != Smmu::Mapping::Translated) return false;
    if (!Memory::IsRam(physical) || !Memory::IsRam(physical + 3ull)) return false;

    return true;
}

static void ReportTranslationFailure(const char* what, Types::U64 iova)
{
    ++translationFailures;

    if (translationFailureLog >= 16u) return;

    ++translationFailureLog;

    LOG_WARN(Log::Category::Device, "gpu: %s at iova 0x%llx did not translate through the kgsl smmu", what,
             static_cast<unsigned long long>(iova));
}

static bool ReadGmuWord(Types::U64 iova, Types::U32& value)
{
    value = 0;

    Types::GuestPhys physical = 0;

    if (!ResolveGmuAddress(iova, physical))
    {
        ReportTranslationFailure("hfi read", iova);

        return false;
    }

    Types::Status status = Types::Status::Ok;

    value = static_cast<Types::U32>(Memory::ReadPhys(physical, Types::AccessSize::Word, status));

    return Types::IsOk(status);
}

static bool WriteGmuWord(Types::U64 iova, Types::U32 value)
{
    Types::GuestPhys physical = 0;

    if (!ResolveGmuAddress(iova, physical))
    {
        ReportTranslationFailure("hfi write", iova);

        return false;
    }

    Types::Status status = Types::Status::Ok;

    Memory::WritePhys(physical, value, Types::AccessSize::Word, status);

    return Types::IsOk(status);
}

static Types::U64 QueueHeaderIova(Types::U32 queue, Types::U32 field)
{
    const Types::U64 dword = Gpu::QUEUE_TABLE_HEADER_DWORDS +
                             static_cast<Types::U64>(queue) * Gpu::QUEUE_HEADER_DWORDS + field;

    return queueTableIova + dword * 4ull;
}

struct QueueView
{
    Types::U32 startAddress;
    Types::U32 size;
    Types::U32 read;
    Types::U32 write;
};

static bool LoadQueue(Types::U32 queue, QueueView& view)
{
    view.startAddress = 0;
    view.size = 0;
    view.read = 0;
    view.write = 0;

    if (queueTableIova == 0ull) return false;
    if (queue >= Gpu::QUEUE_COUNT) return false;

    Types::U32 status = 0;

    if (!ReadGmuWord(QueueHeaderIova(queue, Gpu::QHDR_STATUS), status)) return false;
    if (status == 0u) return false;

    if (!ReadGmuWord(QueueHeaderIova(queue, Gpu::QHDR_START_ADDR), view.startAddress)) return false;
    if (!ReadGmuWord(QueueHeaderIova(queue, Gpu::QHDR_QUEUE_SIZE), view.size)) return false;
    if (!ReadGmuWord(QueueHeaderIova(queue, Gpu::QHDR_READ_INDEX), view.read)) return false;
    if (!ReadGmuWord(QueueHeaderIova(queue, Gpu::QHDR_WRITE_INDEX), view.write)) return false;

    if (view.size == 0u || view.read >= view.size || view.write >= view.size)
    {
        ++queueFaults;

        if (queueFaultLog < 8u)
        {
            ++queueFaultLog;

            LOG_WARN(Log::Category::Device, "gpu: hfi queue %u has size %u read %u write %u", queue, view.size,
                     view.read, view.write);
        }

        return false;
    }

    return true;
}

static bool ReadQueueDword(const QueueView& view, Types::U32 start, Types::U32 index, Types::U32& value)
{
    const Types::U32 slot = (start + index) % view.size;

    return ReadGmuWord(static_cast<Types::U64>(view.startAddress) + static_cast<Types::U64>(slot) * 4ull, value);
}

static void NoteMessage(Types::U32 queue, const QueueView& view, Types::U32 start, Types::U32 size, Types::U32 header)
{
    const Types::U32 identifier = header & 0xFFu;

    ++messageCounts[identifier];

    if (messageLogs[identifier] >= MESSAGE_LOG_LIMIT) return;

    ++messageLogs[identifier];

    char text[160];
    int used = 0;

    text[0] = '\0';

    for (Types::U32 index = 1; index < size && index < MESSAGE_LOG_WORDS && used >= 0 && used < static_cast<int>(sizeof(text)); ++index)
    {
        Types::U32 word = 0;

        if (!ReadQueueDword(view, start, index, word)) break;

        used += std::snprintf(text + used, sizeof(text) - static_cast<std::size_t>(used), " %08x", word);
    }

    LOG_INFO(Log::Category::Device, "gpu: hfi queue %u message %u (%u dwords, header 0x%08x):%s", queue, identifier, size, header, text);
}

static bool PostMessage(const Types::U32* words, Types::U32 count)
{
    QueueView message;

    if (!LoadQueue(Gpu::QUEUE_MESSAGE, message)) return false;

    const Types::U32 aligned = (count + 3u) & ~3u;
    const Types::U32 empty = message.write >= message.read ? message.size - (message.write - message.read)
                                                           : message.read - message.write;

    if (empty <= aligned)
    {
        ++queueFaults;

        LOG_WARN(Log::Category::Device, "gpu: the hfi message queue has no room for %u dwords", aligned);

        return false;
    }

    Types::U32 cursor = message.write;

    for (Types::U32 index = 0; index < aligned; ++index)
    {
        const Types::U32 payload = index < count ? words[index] : 0xFAFAFAFAu;

        if (!WriteGmuWord(static_cast<Types::U64>(message.startAddress) + static_cast<Types::U64>(cursor) * 4ull,
                          payload))
        {
            return false;
        }

        cursor = (cursor + 1u) % message.size;
    }

    if (!WriteGmuWord(QueueHeaderIova(Gpu::QUEUE_MESSAGE, Gpu::QHDR_WRITE_INDEX), cursor)) return false;

    ++acksPosted;

    return true;
}

static bool PostAcknowledgement(Types::U32 requestHeader)
{
    Types::U32 words[Gpu::ACK_DWORDS];

    const Types::U32 identifier = requestHeader & 0xFFu;
    const Types::U32 sequence = (requestHeader >> 20) & 0xFFFu;

    words[0] = (sequence << 20) | (Gpu::MESSAGE_TYPE_ACK << 16) | (Gpu::ACK_DWORDS << 8) | identifier;
    words[1] = requestHeader;
    words[2] = 0;
    words[3] = 0;

    return PostMessage(words, Gpu::ACK_DWORDS);
}

static void RememberPageTable(const QueueView& view, Types::U32 start, Types::U32 size)
{
    if (size < 5u) return;

    Types::U32 context = 0;
    Types::U32 low = 0;
    Types::U32 high = 0;

    if (!ReadQueueDword(view, start, 1u, context)) return;
    if (!ReadQueueDword(view, start, 3u, low)) return;
    if (!ReadQueueDword(view, start, 4u, high)) return;

    if (context >= Gpu::CONTEXT_SLOTS) return;

    contexts[context].pageTable = static_cast<Types::U64>(low) | (static_cast<Types::U64>(high) << 32ull);
    contexts[context].valid = true;

    Types::U32 flags = 0;

    if (ReadQueueDword(view, start, Gpu::REGISTER_FLAGS_DWORD, flags))
    {
        const Types::U32 priority = (flags >> Gpu::CONTEXT_PRIORITY_SHIFT) & Gpu::CONTEXT_PRIORITY_MASK;

        contexts[context].level = std::min(priority / Gpu::RINGBUFFER_LEVELS, Gpu::RINGBUFFER_LEVELS - 1u);
    }

    if (Pm4Capture::IsEnabled() && ReadQueueDword(view, start, Gpu::REGISTER_FLAGS_DWORD, flags))
    {
        Pm4Capture::ObserveContext(context, flags, contexts[context].pageTable, Clock::GuestNanos());
    }

    LOG_INFO(Log::Category::Device, "gpu: context %u uses page table 0x%llx, flags 0x%x, ringbuffer %u", context,
             static_cast<unsigned long long>(contexts[context].pageTable), flags, contexts[context].level);
}

static void ForgetContext(const QueueView& view, Types::U32 start, Types::U32 size)
{
    if (size < 2u) return;

    Types::U32 context = 0;

    if (!ReadQueueDword(view, start, 1u, context)) return;
    if (context >= Gpu::CONTEXT_SLOTS) return;

    contexts[context].pageTable = 0;
    contexts[context].startTimestampIova = 0;
    contexts[context].endTimestampIova = 0;
    contexts[context].lastTimestamp = 0;
    contexts[context].valid = false;

    GpuExec::ResetContext(context);
}

static void RememberTimestampPointers(const QueueView& view, Types::U32 start, Types::U32 size)
{
    if (size < 6u) return;

    Types::U32 context = 0;
    Types::U32 words[4] = { 0, 0, 0, 0 };

    if (!ReadQueueDword(view, start, 1u, context)) return;

    for (Types::U32 index = 0; index < 4u; ++index)
    {
        if (!ReadQueueDword(view, start, 2u + index, words[index])) return;
    }

    if (context >= Gpu::CONTEXT_SLOTS) return;

    contexts[context].startTimestampIova = static_cast<Types::U64>(words[0]) |
                                           (static_cast<Types::U64>(words[1]) << 32ull);
    contexts[context].endTimestampIova = static_cast<Types::U64>(words[2]) |
                                         (static_cast<Types::U64>(words[3]) << 32ull);
    contexts[context].valid = true;
}

static bool WriteTimestamp(Types::U32 context, Types::U64 iova, Types::U32 timestamp)
{
    if (iova == 0ull) return false;

    Types::GuestPhys physical = 0;

    if (KgslSmmu::TranslatePageTable(contexts[context].pageTable, iova, physical) != Smmu::Mapping::Translated)
    {
        ReportTranslationFailure("memstore timestamp", iova);

        return false;
    }

    if (!Memory::IsRam(physical) || !Memory::IsRam(physical + 3ull))
    {
        ReportTranslationFailure("memstore timestamp", iova);

        return false;
    }

    Types::Status status = Types::Status::Ok;

    Memory::WritePhys(physical, timestamp, Types::AccessSize::Word, status);

    if (!Types::IsOk(status)) return false;

    ++memstoreWrites;

    return true;
}

static void InspectIndirectBuffers(const QueueView& view, Types::U32 start, Types::U32 size, Types::U32 context)
{
    if (size < 8u) return;

    Types::U32 count = 0;

    if (!ReadQueueDword(view, start, 6u, count)) return;
    if (count > Gpu::MAX_ISSUE_IBS) count = Gpu::MAX_ISSUE_IBS;

    for (Types::U32 index = 0; index < count; ++index)
    {
        const Types::U32 base = 8u + index * 3u;

        if (base + 2u >= size) break;

        Types::U32 low = 0;
        Types::U32 high = 0;
        Types::U32 bytes = 0;

        if (!ReadQueueDword(view, start, base, low)) return;
        if (!ReadQueueDword(view, start, base + 1u, high)) return;
        if (!ReadQueueDword(view, start, base + 2u, bytes)) return;

        const Types::U64 address = static_cast<Types::U64>(low) | (static_cast<Types::U64>(high) << 32ull);

        if (address == 0ull || bytes == 0u) continue;

        Types::GuestPhys physical = 0;

        if (KgslSmmu::TranslatePageTable(contexts[context].pageTable, address, physical) != Smmu::Mapping::Translated)
        {
            ReportTranslationFailure("indirect buffer", address);

            continue;
        }

        ++issuedBuffers;
    }
}

static bool ReadProcessWords(void* opaque, Types::U64 iova, Types::U32* words, Types::U32 count)
{
    const Types::U64 pageTable = *static_cast<const Types::U64*>(opaque);
    Types::U32 done = 0;

    while (done < count)
    {
        const Types::U64 address = iova + static_cast<Types::U64>(done) * 4ull;
        const Types::U64 pageRemaining = (Types::PAGE_SIZE - (address & (Types::PAGE_SIZE - 1ull))) / 4ull;
        const Types::U32 chunk = static_cast<Types::U32>(pageRemaining < count - done ? pageRemaining : count - done);

        if ((address & 3ull) != 0ull || chunk == 0u) return false;

        Types::GuestPhys physical = 0;

        if (KgslSmmu::TranslatePageTable(pageTable, address, physical) != Smmu::Mapping::Translated) return false;
        if (!Memory::IsRam(physical) || !Memory::IsRam(physical + static_cast<Types::U64>(chunk) * 4ull - 1ull)) return false;

        if (!Types::IsOk(Memory::ReadBlock(physical, words + done, static_cast<Types::U64>(chunk) * 4ull))) return false;

        done += chunk;
    }

    return true;
}

static Pm4::IbEntry observedIbs[Gpu::MAX_OBSERVED_IBS];

static Types::U32 ReadIbList(const QueueView& view, Types::U32 start, Types::U32 size, Types::U32& flags, Pm4::IbEntry* output)
{
    Types::U32 count = 0;
    Types::U32 bigIb = 0;

    flags = 0;

    if (size < Gpu::SUBMIT_IB_BASE_DWORD) return 0u;
    if (!ReadQueueDword(view, start, Gpu::SUBMIT_FLAGS_DWORD, flags)) return 0u;
    if (!ReadQueueDword(view, start, Gpu::SUBMIT_NUMIBS_DWORD, count)) return 0u;
    if (!ReadQueueDword(view, start, Gpu::SUBMIT_BIG_IB_DWORD, bigIb)) return 0u;

    const bool indirect = (flags & Gpu::CMDBATCH_INDIRECT) != 0u;
    const Types::U32 inlineCapacity = size > Gpu::SUBMIT_IB_BASE_DWORD ?
                                      (size - Gpu::SUBMIT_IB_BASE_DWORD) / Gpu::ISSUE_IB_DWORDS : 0u;

    if (count > Gpu::MAX_OBSERVED_IBS) count = Gpu::MAX_OBSERVED_IBS;
    if (!indirect && count > inlineCapacity) count = inlineCapacity;

    Types::U32 filled = 0;

    for (Types::U32 index = 0; index < count; ++index)
    {
        Types::U32 words[Gpu::ISSUE_IB_DWORDS] = { 0, 0, 0 };
        bool readable = true;

        for (Types::U32 word = 0; word < Gpu::ISSUE_IB_DWORDS && readable; ++word)
        {
            if (indirect)
            {
                const Types::U64 address = static_cast<Types::U64>(bigIb) +
                                           (static_cast<Types::U64>(index) * Gpu::ISSUE_IB_DWORDS + word) * 4ull;

                readable = ReadGmuWord(address, words[word]);
            }
            else
            {
                readable = ReadQueueDword(view, start, Gpu::SUBMIT_IB_BASE_DWORD + index * Gpu::ISSUE_IB_DWORDS + word,
                                          words[word]);
            }
        }

        if (!readable) break;

        output[filled].iova = static_cast<Types::U64>(words[0]) | (static_cast<Types::U64>(words[1]) << 32ull);
        output[filled].bytes = words[2];
        ++filled;
    }

    return filled;
}

static void ObserveSubmission(const QueueView& view, Types::U32 start, Types::U32 size, Types::U32 context,
                              Types::U32 timestamp)
{
    Types::U32 flags = 0;
    const Types::U32 filled = ReadIbList(view, start, size, flags, observedIbs);

    Types::U64 pageTable = contexts[context].pageTable;

    Pm4::Reader reader;
    reader.read = ReadProcessWords;
    reader.packet = nullptr;
    reader.opaque = &pageTable;

    Pm4Capture::Submission submission;
    submission.context = context;
    submission.timestamp = timestamp;
    submission.hfiFlags = flags;
    submission.ibCount = filled;
    submission.pageTable = pageTable;
    submission.guestNanos = Clock::GuestNanos();
    submission.ibs = observedIbs;

    Pm4Capture::ObserveSubmission(submission, reader);
}

static void ApplyRecordingRequest()
{
    std::string path;
    bool start = false;

    {
        std::lock_guard<std::mutex> lock(recordingMutex);

        if (!recordingChanged) return;

        recordingChanged = false;
        start = recordingStart;
        path = recordingPath;
    }

    if (GpuMemory::IsRecording())
    {
        LOG_INFO(Log::Category::Device, "gpu: recording closed after %llu pages",
                 static_cast<unsigned long long>(GpuMemory::RecordedPages()));
        GpuMemory::CloseRecording();
    }

    if (start) GpuMemory::OpenRecording(path.c_str());
}

void Gpu::RequestRecording(const char* path)
{
    std::lock_guard<std::mutex> lock(recordingMutex);

    recordingPath = path;
    recordingStart = true;
    recordingChanged = true;
}

void Gpu::RequestRecordingStop()
{
    std::lock_guard<std::mutex> lock(recordingMutex);

    recordingStart = false;
    recordingChanged = true;
}

static void ExecutePending(PendingSubmission& pending)
{
    const Types::U32 context = pending.context;
    const Types::U32 timestamp = pending.timestamp;
    const Types::U32 filled = pending.ibCount;
    const Types::U32 sequence = ++submissionsExecuted;
    const Types::U64 executeStart = Clock::HostNanos();

    pending.startedNanos = executeStart;

    ApplyRecordingRequest();
    GpuMemory::BeginLive(pending.pageTable);

    const GpuMemory::Space space = GpuMemory::LiveSpace();
    const GpuExec::Result result = GpuExec::Execute(context, space, pending.ibs, filled, sequence);

    pending.gpuTicket = GpuMetal::Submit();
    pending.executedNanos = Clock::HostNanos();

    if (pending.gpuTicket != 0u) lastGpuTicket.store(pending.gpuTicket);
    if (GpuDump::Enabled() || GpuMemory::IsRecording()) GpuMetal::Flush();

    if (GpuMemory::IsRecording())
    {
        char text[256];
        const Types::U64 nanos = Clock::GuestNanos();

        std::snprintf(text, sizeof(text), "submit %u ctx %u ts %u pagetable 0x%016llx ctxflags 0x0 hfiflags 0x%x ibs %u guest %llu.%09llu",
                      sequence, context, timestamp, static_cast<unsigned long long>(pending.pageTable), pending.flags,
                      filled, static_cast<unsigned long long>(nanos / 1000000000ull),
                      static_cast<unsigned long long>(nanos % 1000000000ull));

        GpuMemory::RecordSubmission(text);

        for (Types::U32 index = 0; index < filled; ++index) GpuMemory::RecordStream(pending.ibs[index].iova, pending.ibs[index].bytes / 4u);
    }

    const Types::U32 dumped = GpuDump::Flush(space, sequence, context);

    GpuMemory::EndLive();

    Types::U32 issues = 0;

    for (Types::U32 kind = 0; kind < GpuExec::ISSUE_COUNT; ++kind) issues += result.issues[kind];

    const Types::U64 elapsed = Clock::HostNanos() - executeStart;
    const Log::Level level = elapsed >= SLOW_SUBMISSION_NANOS ? Log::Level::Info : Log::Level::Debug;

    LOG_AT(Log::Category::Device, level,
           "gpu: executed submission %u ctx %u ts %u in %.2f ms: ibs %u draws %u resolves %u blits %u memory writes %u predicated %u "
           "issues %u dumped %u (draws completed %llu failed %llu, gpu-vertices %llu, resolve refusals %llu, surface refusals %llu, "
           "page faults %llu)",
           sequence, context, timestamp, static_cast<double>(elapsed) / 1e6, filled, result.draws, result.resolves, result.blits,
           result.memoryWrites, result.skippedByPredicate, issues, dumped, static_cast<unsigned long long>(GpuDraw::Totals().completed),
           static_cast<unsigned long long>(GpuDraw::Totals().failed), static_cast<unsigned long long>(GpuDraw::Totals().verticesGpu),
           static_cast<unsigned long long>(GpuResolve::Totals().refused), static_cast<unsigned long long>(GpuSurface::Refusals()),
           static_cast<unsigned long long>(GpuMemory::LiveFaults()));
}

static void ObserveTarget(void* opaque, GpuExec::Context& context, const GpuMemory::Space& space, const GpuExec::Draw& draw)
{
    GpuDump::NoteDraw(context, draw.mask);
}

static void ObserveEvent(void* opaque, GpuExec::Context& context, const GpuMemory::Space& space, const GpuExec::Event& event)
{
    if (event.kind == GpuExec::EVENT_KIND_RESOLVE) GpuDump::NoteResolve(context);
    if (event.kind == GpuExec::EVENT_KIND_BLIT) GpuDump::NoteBlit(context);
}

static bool CompleteSubmission(const PendingSubmission& pending)
{
    const Types::U32 context = pending.context;
    const Types::U32 timestamp = pending.timestamp;

    if (context < Gpu::CONTEXT_SLOTS)
    {
        contexts[context].lastTimestamp = timestamp;
        ++contexts[context].retired;

        WriteTimestamp(context, contexts[context].startTimestampIova, timestamp);
        WriteTimestamp(context, contexts[context].endTimestampIova, timestamp);
    }

    Types::U32 words[Gpu::TS_RETIRE_DWORDS];

    for (Types::U32 index = 0; index < Gpu::TS_RETIRE_DWORDS; ++index) words[index] = 0;

    words[0] = Gpu::MSG_TS_RETIRE | (Gpu::TS_RETIRE_DWORDS << 8);
    words[1] = context;
    words[2] = timestamp;

    if (!PostMessage(words, Gpu::TS_RETIRE_DWORDS)) return false;

    const Types::U64 now = Clock::HostNanos();

    ++latency.retired;
    latency.queuedNanos += pending.startedNanos - pending.queuedNanos;
    latency.executeNanos += pending.executedNanos - pending.startedNanos;
    latency.completeNanos += now - pending.executedNanos;

    GpuMetal::TicketTiming timing = {};

    if (GpuMetal::Timing(pending.gpuTicket, timing) && timing.gpuEndNanos >= timing.gpuStartNanos && now >= timing.handledNanos)
    {
        ++latency.timed;
        latency.gpuWaitNanos += timing.gpuStartNanos > timing.committedNanos ? timing.gpuStartNanos - timing.committedNanos : 0u;
        latency.gpuRunNanos += timing.gpuEndNanos - timing.gpuStartNanos;
        latency.handlerNanos += timing.handledNanos > timing.gpuEndNanos ? timing.handledNanos - timing.gpuEndNanos : 0u;
        latency.retireNanos += now - timing.handledNanos;
    }
    latency.maxNanos = std::max(latency.maxNanos, now - pending.queuedNanos);
    ++submissionsRetired;

    if (submissionsRetired == 1u)
    {
        LOG_INFO(Log::Category::Device, "gpu: first submission retired for context %u at timestamp %u", context,
                 timestamp);
    }

    return true;
}

static bool ApplyCompletions()
{
    bool posted = false;
    bool completed = false;

    while (true)
    {
        Types::U32 slot = 0;

        {
            std::lock_guard<std::mutex> lock(queueMutex);

            if (executedSlots.empty()) break;

            slot = executedSlots.front();
        }

        if (!GpuMetal::Completed(pendingSubmissions[slot].gpuTicket)) break;

        if (CompleteSubmission(pendingSubmissions[slot])) posted = true;

        {
            std::lock_guard<std::mutex> lock(queueMutex);

            executedSlots.pop_front();
            freeSlots.push_back(slot);
            ++completeIndex;
        }

        completed = true;
        queueChanged.notify_all();
    }

    if (posted)
    {
        gmu2hostInterrupt |= Gpu::GMU2HOST_MSGQ;

        if (retireRaisedNanos == 0u) retireRaisedNanos = Clock::HostNanos();
    }

    return completed;
}

static void WaitForSlot()
{
    std::unique_lock<std::mutex> lock(queueMutex);

    while (submitIndex - completeIndex >= Gpu::PENDING_SUBMISSIONS)
    {
        queueChanged.wait(lock, []() { return executeIndex > completeIndex; });
        lock.unlock();
        ApplyCompletions();
        lock.lock();
    }
}

static bool QueueSubmission(const QueueView& view, Types::U32 start, Types::U32 size)
{
    if (size < 4u) return false;

    Types::U32 context = 0;
    Types::U32 timestamp = 0;

    if (!ReadQueueDword(view, start, 1u, context)) return false;
    if (!ReadQueueDword(view, start, 3u, timestamp)) return false;

    const bool asynchronous = workerActive.load();

    Types::U32 slot = 0;

    if (asynchronous)
    {
        WaitForSlot();

        std::lock_guard<std::mutex> lock(queueMutex);

        slot = freeSlots.back();
        freeSlots.pop_back();
    }

    PendingSubmission& pending = pendingSubmissions[slot];

    pending.context = context;
    pending.timestamp = timestamp;
    pending.pageTable = 0;
    pending.flags = 0;
    pending.ibCount = 0;
    pending.execute = false;
    pending.gpuTicket = 0u;
    pending.queuedNanos = Clock::HostNanos();
    pending.startedNanos = pending.queuedNanos;
    pending.executedNanos = pending.queuedNanos;

    if (context < Gpu::CONTEXT_SLOTS)
    {
        ++contexts[context].queued;
        contexts[context].lastQueuedTimestamp = timestamp;

        InspectIndirectBuffers(view, start, size, context);

        if (Pm4Capture::IsEnabled()) ObserveSubmission(view, start, size, context, timestamp);

        pending.pageTable = contexts[context].pageTable;

        if (executionEnabled)
        {
            pending.ibCount = ReadIbList(view, start, size, pending.flags, pending.ibs);
            pending.execute = pending.ibCount != 0u;
        }
    }

    if (!asynchronous)
    {
        if (pending.execute) ExecutePending(pending);

        return CompleteSubmission(pending);
    }

    {
        std::lock_guard<std::mutex> lock(queueMutex);

        waitingSlots[context < Gpu::CONTEXT_SLOTS ? contexts[context].level : Gpu::RINGBUFFER_LEVELS - 1u].push_back(slot);
        ++submitIndex;
    }

    queueChanged.notify_all();

    return false;
}

static void WorkerLoop()
{
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INITIATED, 0);
    pthread_setname_np("gpu-worker");

    while (true)
    {
        Types::U32 slot = 0;

        {
            std::unique_lock<std::mutex> lock(queueMutex);

            queueChanged.wait(lock, []() { return workerStop || executeIndex < submitIndex; });

            if (executeIndex == submitIndex) return;

            for (std::deque<Types::U32>& waiting : waitingSlots)
            {
                if (waiting.empty()) continue;

                slot = waiting.front();
                waiting.pop_front();
                break;
            }
        }

        PendingSubmission& pending = pendingSubmissions[slot];

        if (pending.execute) ExecutePending(pending);

        {
            std::lock_guard<std::mutex> lock(queueMutex);

            executedSlots.push_back(slot);
            ++executeIndex;
        }

        queueChanged.notify_all();

        std::unique_lock<std::mutex> device(*workerDeviceMutex, std::try_to_lock);

        if (!device.owns_lock())
        {
            if (completionNotifier != nullptr) completionNotifier();

            continue;
        }

        if (ApplyCompletions()) UpdateInterrupt();
    }
}

static void NoteFeature(const QueueView& view, Types::U32 start, Types::U32 size)
{
    if (size < 4u) return;

    Types::U32 feature = 0;
    Types::U32 enable = 0;
    Types::U32 data = 0;

    if (!ReadQueueDword(view, start, 1u, feature)) return;
    if (!ReadQueueDword(view, start, 2u, enable)) return;
    if (!ReadQueueDword(view, start, 3u, data)) return;

    LOG_INFO(Log::Category::Device, "gpu: guest sets feature %u enable %u data 0x%x", feature, enable, data);
}

static bool HandleCommand(const QueueView& view, Types::U32 start, Types::U32 size, Types::U32 header)
{
    const Types::U32 identifier = header & 0xFFu;

    if (identifier == Gpu::MSG_REGISTER_CONTEXT) RememberPageTable(view, start, size);
    else if (identifier == Gpu::MSG_UNREGISTER_CONTEXT) ForgetContext(view, start, size);
    else if (identifier == Gpu::MSG_CONTEXT_POINTERS) RememberTimestampPointers(view, start, size);
    else if (identifier == Gpu::MSG_FEATURE_CTRL) NoteFeature(view, start, size);

    return PostAcknowledgement(header);
}

static void ServiceCommandQueue()
{
    QueueView command;

    if (!LoadQueue(Gpu::QUEUE_COMMAND, command)) return;

    Types::U32 read = command.read;
    Types::U32 guard = 0;
    bool posted = false;

    while (read != command.write && guard < Gpu::QUEUE_COUNT * 16u)
    {
        ++guard;

        Types::U32 header = 0;

        if (!ReadGmuWord(static_cast<Types::U64>(command.startAddress) + static_cast<Types::U64>(read) * 4ull, header))
        {
            break;
        }

        const Types::U32 size = (header >> 8) & 0xFFu;

        if (size == 0u || size > Gpu::MAX_MESSAGE_DWORDS)
        {
            ++queueFaults;

            LOG_WARN(Log::Category::Device, "gpu: hfi command header 0x%x claims %u dwords", header, size);

            break;
        }

        const Types::U32 start = read;

        read = (read + ((size + 3u) & ~3u)) % command.size;

        NoteMessage(Gpu::QUEUE_COMMAND, command, start, size, header);

        if (HandleCommand(command, start, size, header)) posted = true;

        ++commandsHandled;
    }

    WriteGmuWord(QueueHeaderIova(Gpu::QUEUE_COMMAND, Gpu::QHDR_READ_INDEX), read);

    if (posted) gmu2hostInterrupt |= Gpu::GMU2HOST_MSGQ;
}

static void ServiceDispatchQueue(Types::U32 queue)
{
    QueueView dispatch;

    if (!LoadQueue(queue, dispatch)) return;

    Types::U32 read = dispatch.read;
    Types::U32 guard = 0;
    bool posted = false;

    while (read != dispatch.write && guard < Gpu::QUEUE_COUNT * 16u)
    {
        ++guard;

        Types::U32 header = 0;

        if (!ReadGmuWord(static_cast<Types::U64>(dispatch.startAddress) + static_cast<Types::U64>(read) * 4ull,
                         header))
        {
            break;
        }

        const Types::U32 size = (header >> 8) & 0xFFu;
        const Types::U32 identifier = header & 0xFFu;

        if (size == 0u || size > Gpu::MAX_MESSAGE_DWORDS)
        {
            ++queueFaults;

            LOG_WARN(Log::Category::Device, "gpu: hfi dispatch header 0x%x claims %u dwords", header, size);

            break;
        }

        const Types::U32 start = read;

        read = (read + ((size + 3u) & ~3u)) % dispatch.size;

        if (identifier != Gpu::MSG_ISSUE_CMD) NoteMessage(queue, dispatch, start, size, header);
        else ++messageCounts[identifier];

        if (identifier == Gpu::MSG_ISSUE_CMD)
        {
            if (QueueSubmission(dispatch, start, size)) posted = true;
        }
    }

    WriteGmuWord(QueueHeaderIova(queue, Gpu::QHDR_READ_INDEX), read);

    if (posted) gmu2hostInterrupt |= Gpu::GMU2HOST_MSGQ;
}

static void RingDoorbell(Types::U32 value)
{
    ++doorbells;

    if ((value & Gpu::HOST2GMU_RING_HFI) != 0u) ServiceCommandQueue();

    if ((value & Gpu::HOST2GMU_OOB_GPU_SET) != 0u)
    {
        gmu2hostInterrupt |= Gpu::GMU2HOST_OOB_GPU_ACK;
        powerState = Gpu::RPMH_STATE_ACTIVE;
    }

    if ((value & Gpu::HOST2GMU_OOB_GPU_CLEAR) != 0u) powerState = Gpu::RPMH_STATE_IFPC;

    if ((value & Gpu::HOST2GMU_OOB_PERFCNTR_SET) != 0u) gmu2hostInterrupt |= Gpu::GMU2HOST_OOB_PERFCNTR_ACK;

    for (Types::U32 index = 0; index < Gpu::DISPATCH_QUEUE_COUNT; ++index)
    {
        if ((value & (1u << (Gpu::DISPATCH_IRQ_BASE + index))) == 0u) continue;

        ServiceDispatchQueue(Gpu::DISPATCH_QUEUE_BASE + index);
    }

    UpdateInterrupt();
}

static Types::U64 GpuRegisterRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    const Types::U64 width = AccessWidth(size);
    const Types::U64 index = offset / 4ull;

    status = Types::Status::Ok;

    if (index >= Gpu::GPU_REGISTER_WORDS) return 0ull;

    if (offset == GpuOffset(Gpu::GPU_RBBM_GBIF_HALT_ACK)) return MaskToWidth(Gpu::GBIF_HALT_ACK_VALUE, width);
    if (offset == GpuOffset(Gpu::GPU_GBIF_HALT_ACK)) return MaskToWidth(Gpu::GBIF_HALT_ACK_VALUE, width);
    if (offset == GpuOffset(Gpu::GPU_RBBM_STATUS)) return MaskToWidth(Gpu::RBBM_STATUS_IDLE, width);

    return MaskToWidth(gpuRegisters[index], width);
}

static void GpuRegisterWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size,
                             Types::Status& status)
{
    const Types::U64 index = offset / 4ull;

    status = Types::Status::Ok;

    if (index >= Gpu::GPU_REGISTER_WORDS) return;

    gpuRegisters[index] = static_cast<Types::U32>(value);
}

static Types::U64 GmuRegisterRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    const Types::U64 width = AccessWidth(size);
    const Types::U64 index = offset / 4ull;

    status = Types::Status::Ok;

    if (index >= Gpu::GMU_REGISTER_WORDS) return 0ull;

    if (offset == GmuOffset(Gpu::GMU_CM3_FW_INIT_RESULT)) return MaskToWidth(Gpu::CM3_FW_INIT_RESULT_READY, width);
    if (offset == GmuOffset(Gpu::GMU_HFI_CTRL_STATUS)) return MaskToWidth(Gpu::HFI_CTRL_STATUS_READY, width);
    if (offset == GmuOffset(Gpu::GMU_RSCC_CONTROL_ACK)) return MaskToWidth(Gpu::RSCC_CONTROL_ACK_VALUE, width);

    if (offset == GmuOffset(Gpu::GMU_AO_GPU_CX_BUSY_STATUS)) return 0ull;
    if (offset == GmuOffset(Gpu::GMU_AO_GPU_CX_BUSY_STATUS2)) return 0ull;
    if (offset == GmuOffset(Gpu::GMU_AO_INTERRUPT_EN)) return 0ull;
    if (offset == GmuOffset(Gpu::GMU_AO_HOST_INTERRUPT_STATUS)) return 0ull;
    if (offset == GmuOffset(Gpu::GMU_AO_AHB_FENCE_CTRL)) return 0ull;

    if (offset == GmuOffset(Gpu::GMU_GFX_PWR_CLK_STATUS))
    {
        return MaskToWidth(powerState == Gpu::RPMH_STATE_IFPC ? Gpu::GFX_PWR_CLK_OFF : 0u, width);
    }

    if (offset == GmuOffset(Gpu::GMU_RPMH_POWER_STATE)) return MaskToWidth(powerState, width);

    if (offset == GmuOffset(Gpu::GMU_ALWAYS_ON_COUNTER_L))
    {
        return MaskToWidth(static_cast<Types::U32>(Clock::CounterValue()), width);
    }

    if (offset == GmuOffset(Gpu::GMU_ALWAYS_ON_COUNTER_H))
    {
        return MaskToWidth(static_cast<Types::U32>(Clock::CounterValue() >> 32ull), width);
    }

    if (offset == GmuOffset(Gpu::GMU2HOST_INTR_INFO)) return MaskToWidth(gmu2hostInterrupt, width);

    return MaskToWidth(gmuRegisters[index], width);
}

static void GmuRegisterWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size,
                             Types::Status& status)
{
    const Types::U64 index = offset / 4ull;
    const Types::U32 word = static_cast<Types::U32>(value);

    status = Types::Status::Ok;

    if (index >= Gpu::GMU_REGISTER_WORDS) return;

    gmuRegisters[index] = word;

    if (offset == GmuOffset(Gpu::GMU_HFI_QTBL_ADDR))
    {
        queueTableIova = word;

        LOG_INFO(Log::Category::Device,
                 "gpu: hfi queue table at gmu address 0x%llx (commands %u acks %u retired %u memstore %u buffers %u "
                 "unreachable %u malformed %u)",
                 static_cast<unsigned long long>(queueTableIova), commandsHandled, acksPosted, submissionsRetired,
                 memstoreWrites, issuedBuffers, translationFailures, queueFaults);

        return;
    }

    if (offset == GmuOffset(Gpu::GMU2HOST_INTR_CLR))
    {
        gmu2hostInterrupt &= ~word;

        if ((word & Gpu::GMU2HOST_MSGQ) != 0u && retireRaisedNanos != 0u)
        {
            const Types::U64 waited = Clock::HostNanos() - retireRaisedNanos;

            ++latency.acknowledged;
            latency.acknowledgeNanos += waited;
            latency.acknowledgeMaxNanos = std::max(latency.acknowledgeMaxNanos, waited);
            retireRaisedNanos = 0u;
        }

        UpdateInterrupt();

        return;
    }

    if (offset == GmuOffset(Gpu::GMU2HOST_INTR_MASK))
    {
        interruptMask = word;

        UpdateInterrupt();

        return;
    }

    if (offset == GmuOffset(Gpu::HOST2GMU_INTR_SET))
    {
        RingDoorbell(word);

        return;
    }
}

static Types::U64 GmuAoRegisterRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    const Types::U64 index = offset / 4ull;

    status = Types::Status::Ok;

    if (index >= Gpu::GMU_AO_REGISTER_WORDS) return 0ull;

    return MaskToWidth(gmuAoRegisters[index], AccessWidth(size));
}

static void GmuAoRegisterWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size,
                               Types::Status& status)
{
    const Types::U64 index = offset / 4ull;

    status = Types::Status::Ok;

    if (index >= Gpu::GMU_AO_REGISTER_WORDS) return;

    gmuAoRegisters[index] = static_cast<Types::U32>(value);
}

static Types::U64 GmuPdcRegisterRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    const Types::U64 index = offset / 4ull;

    status = Types::Status::Ok;

    if (index >= Gpu::GMU_PDC_REGISTER_WORDS) return 0ull;

    return MaskToWidth(gmuPdcRegisters[index], AccessWidth(size));
}

static void GmuPdcRegisterWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size,
                                Types::Status& status)
{
    const Types::U64 index = offset / 4ull;

    status = Types::Status::Ok;

    if (index >= Gpu::GMU_PDC_REGISTER_WORDS) return;

    gmuPdcRegisters[index] = static_cast<Types::U32>(value);
}

static void ResetState()
{
    for (Types::U64 index = 0; index < Gpu::GPU_REGISTER_WORDS; ++index) gpuRegisters[index] = 0;
    for (Types::U64 index = 0; index < Gpu::GMU_REGISTER_WORDS; ++index) gmuRegisters[index] = 0;
    for (Types::U64 index = 0; index < Gpu::GMU_AO_REGISTER_WORDS; ++index) gmuAoRegisters[index] = 0;
    for (Types::U64 index = 0; index < Gpu::GMU_PDC_REGISTER_WORDS; ++index) gmuPdcRegisters[index] = 0;

    for (Types::U32 index = 0; index < Gpu::CONTEXT_SLOTS; ++index) contexts[index] = {};

    for (Types::U32 index = 0; index < 256u; ++index)
    {
        messageCounts[index] = 0;
        messageLogs[index] = 0;
    }

    doorbells = 0;
    stateReportStart = 0;
    stateReportDoorbells = 0;
    stateReportRetired = 0;

    interruptAsserted = false;

    queueTableIova = 0;
    gmu2hostInterrupt = 0;
    interruptMask = 0xFFFFFFFFu;
    powerState = Gpu::RPMH_STATE_IFPC;

    commandsHandled = 0;
    acksPosted = 0;
    submissionsRetired = 0;
    memstoreWrites = 0;
    issuedBuffers = 0;
    translationFailures = 0;
    queueFaults = 0;

    translationFailureLog = 0;
    queueFaultLog = 0;

    submissionsExecuted = 0;
    submitIndex = 0;
    executeIndex = 0;
    completeIndex = 0;
    ResetSlots();
    GpuExec::ResetAll();
}

static Types::Status RegisterRegion(Types::GuestPhys base, Types::U64 size, Mmio::ReadHandler read,
                                    Mmio::WriteHandler write, const char* name)
{
    Mmio::Region region;
    region.base = base;
    region.size = size;
    region.read = read;
    region.write = write;
    region.context = nullptr;
    region.name = name;

    return Mmio::Register(region);
}

Types::Status Gpu::RegisterAll()
{
    if (registered) return Types::Status::Ok;

    ResetState();

    interruptLine = Irq::Allocate(Gic::SPI_BASE + static_cast<Types::U32>(SocMap::GMU_IRQ), "gmu-hfi");

    if (interruptLine == Irq::INVALID_LINE)
    {
        LOG_WARN(Log::Category::Device, "gpu: no interrupt line available for the gmu host interface");
    }

    Types::Status status = RegisterRegion(SocMap::GPU_BASE, SocMap::GPU_SIZE, GpuRegisterRead, GpuRegisterWrite,
                                          "adreno-gpu");
    if (!Types::IsOk(status)) return status;

    status = RegisterRegion(SocMap::GMU_BASE, SocMap::GMU_SIZE, GmuRegisterRead, GmuRegisterWrite, "gmu-regs");
    if (!Types::IsOk(status)) return status;

    status = RegisterRegion(SocMap::GMU_AO_BASE, SocMap::GMU_AO_SIZE, GmuAoRegisterRead, GmuAoRegisterWrite,
                            "gmu-ao-blk");
    if (!Types::IsOk(status)) return status;

    status = RegisterRegion(SocMap::GMU_PDC_BASE, SocMap::GMU_PDC_SIZE, GmuPdcRegisterRead, GmuPdcRegisterWrite,
                            "gmu-pdc");
    if (!Types::IsOk(status)) return status;

    registered = true;

    Pm4Capture::OpenFromEnvironment();

    const char* execute = std::getenv(Gpu::EXECUTE_ENV);

    executionEnabled = execute == nullptr || std::strcmp(execute, "0") != 0;

    if (executionEnabled)
    {
        GpuMemory::OpenRecordingFromEnvironment();

        if (GpuDump::ConfigureFromEnvironment())
        {
            GpuExec::Handlers handlers = {};
            handlers.draw = ObserveTarget;
            handlers.event = ObserveEvent;
            GpuExec::SetObserver(handlers);
        }
    }

    LOG_INFO(Log::Category::Device, "gpu: command stream execution %s", executionEnabled ? "enabled" : "disabled by " "DM2Q_GPU_EXECUTE=0");

    LOG_INFO(Log::Category::Device, "gpu: adreno window 0x%llx+0x%llx and gmu window 0x%llx+0x%llx on spi %d",
             static_cast<unsigned long long>(SocMap::GPU_BASE), static_cast<unsigned long long>(SocMap::GPU_SIZE),
             static_cast<unsigned long long>(SocMap::GMU_BASE), static_cast<unsigned long long>(SocMap::GMU_SIZE),
             static_cast<int>(SocMap::GMU_IRQ));

    return Types::Status::Ok;
}

void Gpu::StartWorker(std::mutex& deviceMutex, Gpu::CompletionNotifier notifier)
{
    if (workerActive.load()) return;

    {
        std::lock_guard<std::mutex> lock(queueMutex);

        workerStop = false;
        submitIndex = 0;
        executeIndex = 0;
        completeIndex = 0;
        ResetSlots();
    }

    workerDeviceMutex = &deviceMutex;
    completionNotifier = notifier;
    GpuMetal::SetCompletionNotifier(notifier);
    workerActive.store(true);
    GpuBands::Start();
    GpuExec::SetAsyncCompletion(GpuMetal::Enabled() && std::getenv(GpuMetal::SYNC_ENV) == nullptr);
    worker = std::thread(WorkerLoop);

    LOG_INFO(Log::Category::Device, "gpu: submissions execute on a dedicated worker thread");
}

void Gpu::StopWorker()
{
    if (!workerActive.load()) return;

    {
        std::lock_guard<std::mutex> lock(queueMutex);

        workerStop = true;
    }

    queueChanged.notify_all();

    if (worker.joinable()) worker.join();

    GpuBands::Stop();
    GpuMetal::Flush();
    GpuMetal::SetCompletionNotifier(nullptr);
    completionNotifier = nullptr;
    GpuExec::SetAsyncCompletion(false);
    GpuMetal::ReportRefusals();

    if (ApplyCompletions()) UpdateInterrupt();

    workerActive.store(false);
    workerDeviceMutex = nullptr;
}

bool Gpu::WorkerActive()
{
    return workerActive.load();
}

static void ReportLatency()
{
    const Types::U64 now = Clock::HostNanos();

    if (latency.windowStart == 0u) latency.windowStart = now;
    if (now - latency.windowStart < LATENCY_REPORT_NANOS) return;

    if (latency.retired != 0u)
    {
        const double count = static_cast<double>(latency.retired);

        const double acknowledged = latency.acknowledged != 0u ? static_cast<double>(latency.acknowledged) : 1.0;

        LOG_INFO(Log::Category::Device,
                 "gpu: %.1f retired/s queued avg %.2f ms execute avg %.2f ms completion avg %.2f ms total max %.2f ms, retire irq "
                 "acknowledged after avg %.2f ms max %.2f ms (%llu)",
                 count * 1e9 / static_cast<double>(now - latency.windowStart), static_cast<double>(latency.queuedNanos) / count / 1e6,
                 static_cast<double>(latency.executeNanos) / count / 1e6, static_cast<double>(latency.completeNanos) / count / 1e6,
                 static_cast<double>(latency.maxNanos) / 1e6, static_cast<double>(latency.acknowledgeNanos) / acknowledged / 1e6,
                 static_cast<double>(latency.acknowledgeMaxNanos) / 1e6, static_cast<unsigned long long>(latency.acknowledged));

        if (latency.timed != 0u)
        {
            const double timed = static_cast<double>(latency.timed);

            LOG_INFO(Log::Category::Device,
                     "gpu: completion of %llu submissions: commit to gpu start avg %.2f ms, gpu run avg %.2f ms, gpu end to handler avg %.2f ms, "
                     "handler to retire posted avg %.2f ms",
                     static_cast<unsigned long long>(latency.timed), static_cast<double>(latency.gpuWaitNanos) / timed / 1e6,
                     static_cast<double>(latency.gpuRunNanos) / timed / 1e6, static_cast<double>(latency.handlerNanos) / timed / 1e6,
                     static_cast<double>(latency.retireNanos) / timed / 1e6);
        }
    }

    latency = {};
    latency.windowStart = now;
}

static Types::U32 ReadTimestamp(Types::U32 context, Types::U64 iova)
{
    Types::GuestPhys physical = 0;

    if (iova == 0ull) return 0u;
    if (KgslSmmu::TranslatePageTable(contexts[context].pageTable, iova, physical) != Smmu::Mapping::Translated) return 0u;
    if (!Memory::IsRam(physical) || !Memory::IsRam(physical + 3ull)) return 0u;

    Types::Status status = Types::Status::Ok;

    return static_cast<Types::U32>(Memory::ReadPhys(physical, Types::AccessSize::Word, status));
}

static void ReportState()
{
    const Types::U64 now = Clock::HostNanos();

    if (stateReportStart == 0u) stateReportStart = now;
    if (now - stateReportStart < STATE_REPORT_NANOS) return;

    stateReportStart = now;

    Types::U64 submitted = 0;
    Types::U64 executed = 0;
    Types::U64 completed = 0;
    Types::U64 headTicket = 0;

    {
        std::lock_guard<std::mutex> lock(queueMutex);

        submitted = submitIndex;
        executed = executeIndex;
        completed = completeIndex;

        if (!executedSlots.empty()) headTicket = pendingSubmissions[executedSlots.front()].gpuTicket;
    }

    char pendingQueues[256];
    int used = 0;

    pendingQueues[0] = '\0';

    for (Types::U32 queue = Gpu::QUEUE_MESSAGE; queue < Gpu::QUEUE_COUNT && used >= 0 && used < static_cast<int>(sizeof(pendingQueues)); ++queue)
    {
        if (queue == Gpu::QUEUE_DEBUG) continue;

        QueueView view;

        if (!LoadQueue(queue, view) || view.read == view.write) continue;

        used += std::snprintf(pendingQueues + used, sizeof(pendingQueues) - static_cast<std::size_t>(used), " q%u:%u/%u", queue, view.read,
                              view.write);
    }

    const bool active = doorbells != stateReportDoorbells || submissionsRetired != stateReportRetired;
    const bool stuck = (submitted != completed && submissionsRetired == stateReportRetired) || pendingQueues[0] != '\0';
    const Log::Level level = stuck ? Log::Level::Info : Log::Level::Debug;

    if (!active && !stuck) return;

    LOG_AT(Log::Category::Device, level,
           "gpu state: doorbells +%u retired +%u (total %u) submit %llu execute %llu complete %llu head ticket %llu done %u irq %u "
           "status 0x%x mask 0x%x power %u issue %u syncobj %u other-dispatch %u unread queues:%s",
           doorbells - stateReportDoorbells, submissionsRetired - stateReportRetired, submissionsRetired,
           static_cast<unsigned long long>(submitted), static_cast<unsigned long long>(executed), static_cast<unsigned long long>(completed),
           static_cast<unsigned long long>(headTicket), GpuMetal::Completed(headTicket) ? 1u : 0u, interruptAsserted ? 1u : 0u,
           gmu2hostInterrupt, interruptMask, powerState, messageCounts[Gpu::MSG_ISSUE_CMD], messageCounts[Gpu::MSG_ISSUE_SYNCOBJ],
           messageCounts[Gpu::MSG_TS_NOTIFY] + messageCounts[Gpu::MSG_HW_FENCE_INFO], pendingQueues);

    stateReportDoorbells = doorbells;
    stateReportRetired = submissionsRetired;

    for (Types::U32 context = 0; context < Gpu::CONTEXT_SLOTS; ++context)
    {
        ContextRecord& record = contexts[context];

        if (record.queued == record.reportedQueued && record.retired == record.reportedRetired && record.queued == record.retired) continue;

        LOG_AT(Log::Category::Device, level, "gpu state: ctx %u queued %u (+%u) last ts %u retired %u (+%u) last ts %u memstore sop %u eop %u",
               context, record.queued, record.queued - record.reportedQueued, record.lastQueuedTimestamp, record.retired,
               record.retired - record.reportedRetired, record.lastTimestamp, ReadTimestamp(context, record.startTimestampIova),
               ReadTimestamp(context, record.endTimestampIova));

        record.reportedQueued = record.queued;
        record.reportedRetired = record.retired;
    }
}

void Gpu::ServiceCompletions()
{
    if (!workerActive.load()) return;

    if (ApplyCompletions()) UpdateInterrupt();

    ReportLatency();
    ReportState();
}

void Gpu::Drain()
{
    if (!workerActive.load()) return;

    {
        std::unique_lock<std::mutex> lock(queueMutex);

        queueChanged.wait(lock, []() { return executeIndex == submitIndex; });
    }

    GpuMetal::WaitForTicket(lastGpuTicket.load());
    ApplyCompletions();
    UpdateInterrupt();
}

void Gpu::Shutdown()
{
    StopWorker();
    GpuMetal::ReleaseGuestResources();

    if (interruptLine != Irq::INVALID_LINE) Irq::SetLevel(interruptLine, false);

    Pm4Capture::Close();
    GpuMemory::CloseRecording();
    GpuExec::ClearObserver();
    GpuDump::Configure(nullptr);

    ResetState();

    interruptLine = Irq::INVALID_LINE;
    registered = false;
}

bool Gpu::IsRegistered()
{
    return registered;
}

Types::U32 Gpu::RegionCount()
{
    return registered ? Gpu::REGION_COUNT : 0u;
}

const char* Gpu::RegionName(Types::U32 index)
{
    if (index >= Gpu::RegionCount()) return "";

    if (index == 0u) return "adreno-gpu";
    if (index == 1u) return "gmu-regs";
    if (index == 2u) return "gmu-ao-blk";

    return "gmu-pdc";
}

bool Gpu::RegionExtent(Types::U32 index, Types::GuestPhys& base, Types::U64& size)
{
    if (index >= Gpu::RegionCount()) return false;

    if (index == 0u)
    {
        base = SocMap::GPU_BASE;
        size = SocMap::GPU_SIZE;
    }
    else if (index == 1u)
    {
        base = SocMap::GMU_BASE;
        size = SocMap::GMU_SIZE;
    }
    else if (index == 2u)
    {
        base = SocMap::GMU_AO_BASE;
        size = SocMap::GMU_AO_SIZE;
    }
    else
    {
        base = SocMap::GMU_PDC_BASE;
        size = SocMap::GMU_PDC_SIZE;
    }

    return true;
}

Irq::Line Gpu::InterruptLine()
{
    return interruptLine;
}

bool Gpu::InterruptAsserted()
{
    return interruptAsserted;
}

Types::U64 Gpu::QueueTableAddress()
{
    return queueTableIova;
}

bool Gpu::QueueTableResolved()
{
    if (queueTableIova == 0ull) return false;

    Types::GuestPhys physical = 0;

    return ResolveGmuAddress(queueTableIova, physical);
}

Types::U32 Gpu::PowerState()
{
    return powerState;
}

Types::U32 Gpu::CommandsHandled()
{
    return commandsHandled;
}

Types::U32 Gpu::AcksPosted()
{
    return acksPosted;
}

Types::U32 Gpu::SubmissionsRetired()
{
    return submissionsRetired;
}

Types::U32 Gpu::MemstoreWrites()
{
    return memstoreWrites;
}

Types::U32 Gpu::IssuedBuffers()
{
    return issuedBuffers;
}

Types::U32 Gpu::TranslationFailures()
{
    return translationFailures;
}

Types::U32 Gpu::QueueFaults()
{
    return queueFaults;
}

Types::U32 Gpu::SubmissionsExecuted()
{
    return submissionsExecuted;
}

bool Gpu::ExecutionEnabled()
{
    return executionEnabled;
}

void Gpu::SaveState(Gpu::SavedState& saved)
{
    Gpu::Drain();

    saved.queueTableIova = queueTableIova;
    saved.gmu2hostInterrupt = gmu2hostInterrupt;
    saved.interruptMask = interruptMask;
    saved.powerState = powerState;
    saved.interruptAsserted = interruptAsserted ? 1u : 0u;
    saved.commandsHandled = commandsHandled;
    saved.acksPosted = acksPosted;
    saved.submissionsRetired = submissionsRetired;
    saved.memstoreWrites = memstoreWrites;
    saved.issuedBuffers = issuedBuffers;
    saved.translationFailures = translationFailures;
    saved.queueFaults = queueFaults;
    saved.reserved = 0;

    for (Types::U32 index = 0; index < Gpu::CONTEXT_SLOTS; ++index)
    {
        saved.contexts[index].pageTable = contexts[index].pageTable;
        saved.contexts[index].startTimestampIova = contexts[index].startTimestampIova;
        saved.contexts[index].endTimestampIova = contexts[index].endTimestampIova;
        saved.contexts[index].lastTimestamp = contexts[index].lastTimestamp;
        saved.contexts[index].valid = contexts[index].valid ? 1u : 0u;
    }

    for (Types::U64 index = 0; index < Gpu::GPU_REGISTER_WORDS; ++index) saved.gpuRegisters[index] = gpuRegisters[index];
    for (Types::U64 index = 0; index < Gpu::GMU_REGISTER_WORDS; ++index) saved.gmuRegisters[index] = gmuRegisters[index];
    for (Types::U64 index = 0; index < Gpu::GMU_AO_REGISTER_WORDS; ++index)
    {
        saved.gmuAoRegisters[index] = gmuAoRegisters[index];
    }
    for (Types::U64 index = 0; index < Gpu::GMU_PDC_REGISTER_WORDS; ++index)
    {
        saved.gmuPdcRegisters[index] = gmuPdcRegisters[index];
    }
}

bool Gpu::RestoreState(const Gpu::SavedState& saved)
{
    Gpu::Drain();

    queueTableIova = saved.queueTableIova;
    gmu2hostInterrupt = saved.gmu2hostInterrupt;
    interruptMask = saved.interruptMask;
    powerState = saved.powerState;
    commandsHandled = saved.commandsHandled;
    acksPosted = saved.acksPosted;
    submissionsRetired = saved.submissionsRetired;
    memstoreWrites = saved.memstoreWrites;
    issuedBuffers = saved.issuedBuffers;
    translationFailures = saved.translationFailures;
    queueFaults = saved.queueFaults;

    for (Types::U32 index = 0; index < Gpu::CONTEXT_SLOTS; ++index)
    {
        contexts[index].pageTable = saved.contexts[index].pageTable;
        contexts[index].startTimestampIova = saved.contexts[index].startTimestampIova;
        contexts[index].endTimestampIova = saved.contexts[index].endTimestampIova;
        contexts[index].lastTimestamp = saved.contexts[index].lastTimestamp;
        contexts[index].valid = saved.contexts[index].valid != 0u;
    }

    for (Types::U64 index = 0; index < Gpu::GPU_REGISTER_WORDS; ++index) gpuRegisters[index] = saved.gpuRegisters[index];
    for (Types::U64 index = 0; index < Gpu::GMU_REGISTER_WORDS; ++index) gmuRegisters[index] = saved.gmuRegisters[index];
    for (Types::U64 index = 0; index < Gpu::GMU_AO_REGISTER_WORDS; ++index)
    {
        gmuAoRegisters[index] = saved.gmuAoRegisters[index];
    }
    for (Types::U64 index = 0; index < Gpu::GMU_PDC_REGISTER_WORDS; ++index)
    {
        gmuPdcRegisters[index] = saved.gmuPdcRegisters[index];
    }

    UpdateInterrupt();

    return true;
}
