#pragma once

#include "Pm4.hpp"
#include "Types.hpp"

namespace Pm4Capture
{
    static constexpr const char* PATH_ENV = "DM2Q_PM4_CAPTURE";

    static constexpr Types::U64 CHIP_ID = 0x43050A01ull;
    static constexpr Types::U32 PAGE_BYTES = 4096u;
    static constexpr Types::U32 PAGE_DWORDS = PAGE_BYTES / 4u;
    static constexpr Types::U32 MAX_PAGES = 16384u;
    static constexpr Types::U32 CONTEXT_SLOTS = 256u;
    static constexpr Types::U32 SUMMARY_INTERVAL = 1u;

    static constexpr Types::U32 RD_TEST = 1u;
    static constexpr Types::U32 RD_CMD = 2u;
    static constexpr Types::U32 RD_GPUADDR = 3u;
    static constexpr Types::U32 RD_CMDSTREAM_ADDR = 6u;
    static constexpr Types::U32 RD_BUFFER_CONTENTS = 12u;
    static constexpr Types::U32 RD_CHIP_ID = 14u;

    struct Submission
    {
        Types::U32 context;
        Types::U32 timestamp;
        Types::U32 hfiFlags;
        Types::U32 ibCount;
        Types::U64 pageTable;
        Types::U64 guestNanos;
        const Pm4::IbEntry* ibs;
    };

    bool Open(const char* path);
    bool OpenFromEnvironment();
    void Close();
    bool IsEnabled();

    void ObserveContext(Types::U32 context, Types::U32 flags, Types::U64 pageTable, Types::U64 guestNanos);
    void ObserveSubmission(const Submission& submission, const Pm4::Reader& reader);

    Types::U32 SubmissionsObserved();
    Types::U64 PagesWritten();
    Types::U64 PagesUnreadable();
    Types::U64 PagesDropped();
    const Pm4::Walk& LastWalk();
}
