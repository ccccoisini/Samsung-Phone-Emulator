#include "Pm4Capture.hpp"

#include "Log.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

struct CaptureContext
{
    Types::U64 pageTable;
    Types::U64 submissions;
    Types::U64 draws;
    Types::U32 flags;
    bool registered;
};

struct RankedCount
{
    Types::U64 count;
    Types::U32 key;
};

static std::FILE* stream;
static char summaryPath[4096];

static Pm4::Walk walk;
static CaptureContext contexts[Pm4Capture::CONTEXT_SLOTS];
static Types::U64 pages[Pm4Capture::MAX_PAGES];
static Types::U32 runBuffer[Pm4Capture::MAX_PAGES * Pm4Capture::PAGE_DWORDS];
static RankedCount ranked[Pm4::REGISTER_COUNT];

static Types::U32 submissionsObserved;
static Types::U64 pagesWritten;
static Types::U64 pagesUnreadable;
static Types::U64 pagesDropped;

static void WriteSection(Types::U32 type, const void* data, Types::U32 bytes)
{
    if (stream == nullptr) return;

    std::fwrite(&type, sizeof(type), 1, stream);
    std::fwrite(&bytes, sizeof(bytes), 1, stream);

    if (bytes != 0u) std::fwrite(data, 1, bytes, stream);
}

static void WriteText(Types::U32 type, const char* text)
{
    WriteSection(type, text, static_cast<Types::U32>(std::strlen(text)) + 1u);
}

static void WriteAddress(Types::U32 type, Types::U64 iova, Types::U32 length)
{
    const Types::U32 words[3] = { static_cast<Types::U32>(iova), length, static_cast<Types::U32>(iova >> 32) };

    WriteSection(type, words, sizeof(words));
}

static void ResetState()
{
    for (Types::U32 index = 0; index < Pm4Capture::CONTEXT_SLOTS; ++index) contexts[index] = {};

    submissionsObserved = 0;
    pagesWritten = 0;
    pagesUnreadable = 0;
    pagesDropped = 0;

    Pm4::ResetTotals();
}

bool Pm4Capture::Open(const char* path)
{
    Pm4Capture::Close();

    if (path == nullptr || path[0] == '\0') return false;

    const int written = std::snprintf(summaryPath, sizeof(summaryPath), "%s.summary", path);

    if (written <= 0 || static_cast<size_t>(written) >= sizeof(summaryPath)) return false;

    stream = std::fopen(path, "wb");

    if (stream == nullptr)
    {
        LOG_WARN(Log::Category::Device, "pm4: cannot open capture file %s", path);

        return false;
    }

    ResetState();

    const Types::U64 chipId = Pm4Capture::CHIP_ID;

    WriteSection(Pm4Capture::RD_CHIP_ID, &chipId, sizeof(chipId));
    std::fflush(stream);

    LOG_INFO(Log::Category::Device, "pm4: observing every retired submission into %s", path);

    return true;
}

bool Pm4Capture::OpenFromEnvironment()
{
    const char* path = std::getenv(Pm4Capture::PATH_ENV);

    if (path == nullptr) return false;

    return Pm4Capture::Open(path);
}

static void WriteSummary();

void Pm4Capture::Close()
{
    if (stream == nullptr) return;

    WriteSummary();

    std::fclose(stream);
    stream = nullptr;
}

bool Pm4Capture::IsEnabled()
{
    return stream != nullptr;
}

void Pm4Capture::ObserveContext(Types::U32 context, Types::U32 flags, Types::U64 pageTable, Types::U64 guestNanos)
{
    if (stream == nullptr) return;
    if (context >= Pm4Capture::CONTEXT_SLOTS) return;

    contexts[context].flags = flags;
    contexts[context].pageTable = pageTable;
    contexts[context].registered = true;

    char text[160];

    std::snprintf(text, sizeof(text), "context %u flags 0x%08x type %u priority %u pagetable 0x%016llx guest %llu.%09llu",
                  context, flags, (flags >> 20) & 0x1Fu, (flags >> 12) & 0xFu, static_cast<unsigned long long>(pageTable),
                  static_cast<unsigned long long>(guestNanos / 1000000000ull),
                  static_cast<unsigned long long>(guestNanos % 1000000000ull));

    WriteText(Pm4Capture::RD_TEST, text);
    std::fflush(stream);

    LOG_INFO(Log::Category::Device, "pm4: %s", text);
}

static Types::U32 CollectPages()
{
    Types::U32 count = 0;

    for (Types::U32 index = 0; index < walk.regionCount; ++index)
    {
        const Pm4::Region& region = walk.regions[index];

        if (region.bytes == 0u) continue;

        const Types::U64 first = region.iova / Pm4Capture::PAGE_BYTES;
        const Types::U64 last = (region.iova + region.bytes - 1ull) / Pm4Capture::PAGE_BYTES;

        for (Types::U64 page = first; page <= last; ++page)
        {
            if (count >= Pm4Capture::MAX_PAGES)
            {
                ++pagesDropped;

                continue;
            }

            pages[count++] = page;
        }
    }

    std::sort(pages, pages + count);

    return static_cast<Types::U32>(std::unique(pages, pages + count) - pages);
}

static void FlushRun(Types::U64 firstPage, Types::U32 pageCount)
{
    if (pageCount == 0u) return;

    const Types::U32 bytes = pageCount * Pm4Capture::PAGE_BYTES;

    WriteAddress(Pm4Capture::RD_GPUADDR, firstPage * Pm4Capture::PAGE_BYTES, bytes);
    WriteSection(Pm4Capture::RD_BUFFER_CONTENTS, runBuffer, bytes);

    pagesWritten += pageCount;
}

static void WritePages(const Pm4::Reader& reader, Types::U32 count)
{
    Types::U64 runStart = 0;
    Types::U32 runLength = 0;

    for (Types::U32 index = 0; index < count; ++index)
    {
        const Types::U64 page = pages[index];

        if (runLength != 0u && page != runStart + runLength)
        {
            FlushRun(runStart, runLength);

            runLength = 0;
        }

        Types::U32* target = runBuffer + static_cast<Types::U64>(runLength) * Pm4Capture::PAGE_DWORDS;

        if (!reader.read(reader.opaque, page * Pm4Capture::PAGE_BYTES, target, Pm4Capture::PAGE_DWORDS))
        {
            ++pagesUnreadable;

            FlushRun(runStart, runLength);

            runLength = 0;

            continue;
        }

        if (runLength == 0u) runStart = page;

        ++runLength;
    }

    FlushRun(runStart, runLength);
}

void Pm4Capture::ObserveSubmission(const Pm4Capture::Submission& submission, const Pm4::Reader& reader)
{
    if (stream == nullptr) return;
    if (reader.read == nullptr) return;

    Pm4::WalkSubmission(reader, submission.ibs, submission.ibCount, walk);

    ++submissionsObserved;

    CaptureContext* record = submission.context < Pm4Capture::CONTEXT_SLOTS ? &contexts[submission.context] : nullptr;

    if (record != nullptr)
    {
        ++record->submissions;
        record->draws += walk.draws;

        if (!record->registered) record->pageTable = submission.pageTable;
    }

    char text[256];

    std::snprintf(text, sizeof(text),
                  "submit %u ctx %u ts %u pagetable 0x%016llx ctxflags 0x%08x hfiflags 0x%x ibs %u guest %llu.%09llu",
                  submissionsObserved, submission.context, submission.timestamp,
                  static_cast<unsigned long long>(submission.pageTable), record != nullptr ? record->flags : 0u,
                  submission.hfiFlags, submission.ibCount,
                  static_cast<unsigned long long>(submission.guestNanos / 1000000000ull),
                  static_cast<unsigned long long>(submission.guestNanos % 1000000000ull));

    WriteText(Pm4Capture::RD_CMD, text);

    const Types::U32 pageCount = CollectPages();

    WritePages(reader, pageCount);

    for (Types::U32 index = 0; index < submission.ibCount; ++index)
    {
        const Pm4::IbEntry& entry = submission.ibs[index];

        if (entry.iova == 0ull || entry.bytes == 0u) continue;

        WriteAddress(Pm4Capture::RD_CMDSTREAM_ADDR, entry.iova, entry.bytes / 4u);
    }

    std::fflush(stream);

    LOG_INFO(Log::Category::Device,
             "pm4: submit %u guest %llu.%06llu ctx %u ts %u ibs %u draws %u indices %u dispatches %u blits %u depth %u "
             "groups %u (binning %u gmem %u sysmem %u) loadstates %u markers 0x%x bin %u setmode %u packets %u/%u "
             "regions %u pages %u malformed %u unreadable %u overflow %u dropped %u",
             submissionsObserved, static_cast<unsigned long long>(submission.guestNanos / 1000000000ull),
             static_cast<unsigned long long>((submission.guestNanos % 1000000000ull) / 1000ull), submission.context,
             submission.timestamp, walk.ibs, walk.draws, walk.indices, walk.dispatches, walk.blits, walk.maxDepth, walk.drawStateGroups, walk.drawStateBinning, walk.drawStateGmem,
             walk.drawStateSysmem, walk.loadStates, walk.markerModes, walk.binPackets, walk.setModePackets,
             walk.packets4, walk.packets7, walk.regionCount, pageCount, walk.malformed, walk.unreadable,
             walk.depthOverflows, walk.droppedRegions);

    if (submissionsObserved % Pm4Capture::SUMMARY_INTERVAL == 0u) WriteSummary();
}

static void WriteRanked(std::FILE* output, const char* title, Types::U32 count, bool opcodes)
{
    std::sort(ranked, ranked + count, [](const RankedCount& left, const RankedCount& right)
    {
        if (left.count != right.count) return left.count > right.count;

        return left.key < right.key;
    });

    std::fprintf(output, "%s\n", title);

    for (Types::U32 index = 0; index < count; ++index)
    {
        if (opcodes)
        {
            std::fprintf(output, "  0x%02x %-28s %llu\n", ranked[index].key, Pm4::OpcodeName(ranked[index].key),
                         static_cast<unsigned long long>(ranked[index].count));
        }
        else
        {
            std::fprintf(output, "  0x%04x %llu\n", ranked[index].key, static_cast<unsigned long long>(ranked[index].count));
        }
    }
}

static void WriteSummary()
{
    if (summaryPath[0] == '\0') return;

    std::FILE* output = std::fopen(summaryPath, "w");

    if (output == nullptr) return;

    const Pm4::Totals& totals = Pm4::CurrentTotals();

    std::fprintf(output, "submissions %llu\npackets4 %llu\npackets7 %llu\ndraws %llu\ndispatches %llu\nblits %llu\n",
                 static_cast<unsigned long long>(totals.submissions), static_cast<unsigned long long>(totals.packets4),
                 static_cast<unsigned long long>(totals.packets7), static_cast<unsigned long long>(totals.draws),
                 static_cast<unsigned long long>(totals.dispatches), static_cast<unsigned long long>(totals.blits));
    std::fprintf(output, "ibs %llu\ndrawstategroups %llu\nloadstates %llu\nmaxdepth %u\nmaxdrawspersubmission %u\n",
                 static_cast<unsigned long long>(totals.ibs), static_cast<unsigned long long>(totals.drawStateGroups),
                 static_cast<unsigned long long>(totals.loadStates), totals.maxDepth, totals.maxDrawsPerSubmission);
    std::fprintf(output, "malformed %llu\nunreadable %llu\ndepthoverflows %llu\nregisteroutofrange %llu\n",
                 static_cast<unsigned long long>(totals.malformed), static_cast<unsigned long long>(totals.unreadable),
                 static_cast<unsigned long long>(totals.depthOverflows),
                 static_cast<unsigned long long>(totals.registerWritesOutOfRange));
    std::fprintf(output, "pageswritten %llu\npagesunreadable %llu\npagesdropped %llu\n",
                 static_cast<unsigned long long>(pagesWritten), static_cast<unsigned long long>(pagesUnreadable),
                 static_cast<unsigned long long>(pagesDropped));

    std::fprintf(output, "contexts\n");

    for (Types::U32 index = 0; index < Pm4Capture::CONTEXT_SLOTS; ++index)
    {
        const CaptureContext& record = contexts[index];

        if (!record.registered && record.submissions == 0u) continue;

        std::fprintf(output, "  ctx %u flags 0x%08x type %u priority %u pagetable 0x%016llx submissions %llu draws %llu\n",
                     index, record.flags, (record.flags >> 20) & 0x1Fu, (record.flags >> 12) & 0xFu,
                     static_cast<unsigned long long>(record.pageTable), static_cast<unsigned long long>(record.submissions),
                     static_cast<unsigned long long>(record.draws));
    }

    Types::U32 count = 0;

    for (Types::U32 index = 0; index < Pm4::OPCODE_COUNT; ++index)
    {
        if (totals.opcodes[index] == 0u) continue;

        ranked[count].key = index;
        ranked[count].count = totals.opcodes[index];
        ++count;
    }

    WriteRanked(output, "opcodes", count, true);

    count = 0;

    for (Types::U32 index = 0; index < Pm4::EVENT_COUNT; ++index)
    {
        if (totals.events[index] == 0u) continue;

        ranked[count].key = index;
        ranked[count].count = totals.events[index];
        ++count;
    }

    WriteRanked(output, "events", count, false);

    count = 0;

    for (Types::U32 index = 0; index < Pm4::MARKER_COUNT; ++index)
    {
        if (totals.markers[index] == 0u) continue;

        ranked[count].key = index;
        ranked[count].count = totals.markers[index];
        ++count;
    }

    WriteRanked(output, "markers", count, false);

    count = 0;

    for (Types::U32 index = 0; index < Pm4::PRIMITIVE_COUNT; ++index)
    {
        if (totals.primitives[index] == 0u) continue;

        ranked[count].key = index;
        ranked[count].count = totals.primitives[index];
        ++count;
    }

    WriteRanked(output, "primitives", count, false);

    count = 0;

    for (Types::U32 block = 0; block < Pm4::STATE_BLOCK_COUNT; ++block)
    {
        for (Types::U32 type = 0; type < Pm4::STATE_TYPE_COUNT; ++type)
        {
            if (totals.loadStateBlocks[block][type] == 0u) continue;

            ranked[count].key = (block << 4) | type;
            ranked[count].count = totals.loadStateBlocks[block][type];
            ++count;
        }
    }

    WriteRanked(output, "loadstate (block<<4|type)", count, false);

    count = 0;

    for (Types::U32 index = 0; index < Pm4::STATE_SOURCE_COUNT; ++index)
    {
        if (totals.loadStateSources[index] == 0u) continue;

        ranked[count].key = index;
        ranked[count].count = totals.loadStateSources[index];
        ++count;
    }

    WriteRanked(output, "loadstate sources", count, false);

    count = 0;

    for (Types::U32 index = 0; index < Pm4::REGISTER_COUNT; ++index)
    {
        if (totals.registerWrites[index] == 0u) continue;

        ranked[count].key = index;
        ranked[count].count = totals.registerWrites[index];
        ++count;
    }

    WriteRanked(output, "registers", count, false);

    std::fclose(output);
}

Types::U32 Pm4Capture::SubmissionsObserved()
{
    return submissionsObserved;
}

Types::U64 Pm4Capture::PagesWritten()
{
    return pagesWritten;
}

Types::U64 Pm4Capture::PagesUnreadable()
{
    return pagesUnreadable;
}

Types::U64 Pm4Capture::PagesDropped()
{
    return pagesDropped;
}

const Pm4::Walk& Pm4Capture::LastWalk()
{
    return walk;
}
