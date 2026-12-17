#pragma once

#include "Types.hpp"

namespace Tme
{
    static constexpr Types::U64 SHARED_SIZE = 0x4000;
    static constexpr Types::U64 BUFFER_SIZE = 0x1000;

    static constexpr Types::U64 TME_QUEUE_OFFSET = 0x0;
    static constexpr Types::U64 APPS_QUEUE_OFFSET = 0x2800;

    static constexpr Types::U32 MAGIC_TME_FIRMWARE = 0x57464D54u;
    static constexpr Types::U32 MAGIC_APPS_XBL = 0x43535841u;
    static constexpr Types::U32 QUEUE_ENTRIES = 20;
    static constexpr Types::U64 ENTRY_BYTES = 0x14;

    static constexpr Types::U64 QUEUE_MAGIC = 0x0;
    static constexpr Types::U64 QUEUE_COUNT = 0x4;
    static constexpr Types::U64 QUEUE_PRODUCED = 0x8;
    static constexpr Types::U64 QUEUE_CONSUMED = 0xC;
    static constexpr Types::U64 TME_ENTRIES = 0x10;
    static constexpr Types::U64 APPS_ENTRIES = 0x10;

    static constexpr Types::U64 ENTRY_SEQUENCE = 0x0;
    static constexpr Types::U64 ENTRY_COMMAND = 0x4;
    static constexpr Types::U64 ENTRY_ARGUMENT = 0x8;
    static constexpr Types::U64 ENTRY_LENGTH = 0xC;
    static constexpr Types::U64 TME_ENTRY_STATE = 0x8;
    static constexpr Types::U64 TME_ENTRY_RESPONSE = 0xC;

    static constexpr Types::U32 STATE_DONE = 2;
    static constexpr Types::U32 RESPONSE_OK = 0;
    static constexpr Types::U32 RESPONSE_UNSUPPORTED = 1;

    static constexpr Types::U32 COMMAND_AUTHENTICATE = 6;
    static constexpr Types::U32 AUTH_REQUEST_BYTES = 0xA4;
    static constexpr Types::U64 AUTH_REGION_COUNT_OFFSET = 0xA0;
    static constexpr Types::U32 AUTH_MAX_REGIONS = 16;
    static constexpr Types::U32 AUTH_MAX_HEADER_BYTES = 0x40;
    static constexpr Types::U32 AUTH_MAX_PROGRAM_HEADER_BYTES = 0x4000;
    static constexpr Types::U32 AUTH_MAX_HASH_SEGMENT_BYTES = 0x10000;
    static constexpr Types::U32 HASH_SEGMENT_HEADER_BYTES = 0x28;
    static constexpr Types::U32 HASH_SEGMENT_MIN_VERSION = 6;
    static constexpr Types::U32 HASH_SEGMENT_MAX_VERSION = 8;
    static constexpr Types::U32 RESPONSE_AUTH_FAILED = 2;
    static constexpr Types::U32 COMMAND_SEGMENT_HASH = 7;
    static constexpr Types::U32 SEGMENT_REQUEST_BYTES = 0x1C;
    static constexpr Types::U32 SEGMENT_OP_BEGIN = 1;
    static constexpr Types::U32 SEGMENT_OP_UPDATE = 2;
    static constexpr Types::U32 SEGMENT_OP_VERIFY = 3;
    static constexpr Types::U32 SEGMENT_OP_RELEASE = 4;
    static constexpr Types::U32 SEGMENT_PROTECTED_START_OFFSET = 0x14;
    static constexpr Types::U32 SEGMENT_PROTECTED_END_OFFSET = 0x18;
    static constexpr Types::U32 MAX_HASH_ENTRIES = 256;
    static constexpr Types::U64 MAX_SEGMENT_CHUNK_BYTES = 0x1000000;
    static constexpr Types::U32 COMMAND_BUFFER_VERIFY = 8;
    static constexpr Types::U32 BUFFER_VERIFY_REQUEST_BYTES = 0x18;
    static constexpr Types::U32 BUFFER_OP_VERIFY = 1;
    static constexpr Types::U32 BUFFER_OP_LOCK = 2;
    static constexpr Types::U32 BUFFER_OP_UNLOCK = 3;
    static constexpr Types::U32 BUFFER_OP_RELEASE = 4;
    static constexpr Types::U32 BUFFER_WORK_START_OFFSET = 0x0C;
    static constexpr Types::U32 BUFFER_WORK_BYTES_OFFSET = 0x10;
    static constexpr Types::U32 COMMAND_END_AUTHENTICATION = 0x12;
    static constexpr Types::U32 END_AUTHENTICATION_REQUEST_BYTES = 1;
    static constexpr Types::U32 COMMAND_XPU_LIST = 9;
    static constexpr Types::U32 COMMAND_SEGMENT_ZERO = 0x11;
    static constexpr Types::U32 SEGMENT_ZERO_REQUEST_BYTES = 0x10;
    static constexpr Types::U32 SEGMENT_ZERO_CHUNK = 0x1000;
    static constexpr Types::U32 COMMAND_QUERY = 0xA;
    static constexpr Types::U32 COMMAND_MINIDUMP_CONTEXT = 0x18;
    static constexpr Types::U32 MINIDUMP_CONTEXT_REQUEST_BYTES = 0x54;
    static constexpr Types::U32 QUERY_BOOT_COMPLETE = 0;
    static constexpr Types::U32 QUERY_BOOT_PROCESSING = 2;
    static constexpr Types::U32 QUERY_PIMEM_INIT = 7;
    static constexpr Types::U32 BOOT_PROCESSING_REPORT_BYTES = 0xC4;
    static constexpr Types::U64 RESPONSE_LENGTH_OFFSET = 0x800;
    static constexpr Types::U64 RESPONSE_DATA_OFFSET = 0x804;

    struct AuthenticatedImage
    {
        Types::U32 image;
        Types::U32 entryCount;
        Types::U8 hashes[MAX_HASH_ENTRIES][48];
        Types::U32 hashingSegment;
        Types::U32 protectedStart;
        Types::U32 protectedEnd;
        bool hashing;
        bool valid;
    };

    struct SavedState
    {
        Types::U8 shared[SHARED_SIZE];
        Types::U8 buffer[BUFFER_SIZE];
        Types::U32 serviced;
    };

    Types::Status Initialise();
    void Shutdown();

    Types::U32 RegionCount();
    Types::U32 RequestsServiced();

    void SaveState(SavedState& destination);
    bool RestoreState(const SavedState& source);
}
