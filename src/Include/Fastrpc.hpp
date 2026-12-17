#pragma once

#include "Types.hpp"

namespace Fastrpc
{
    static constexpr Types::U32 MESSAGE_BYTES = 24u;
    static constexpr Types::U32 MESSAGE_WITH_PAGE_BYTES = 40u;
    static constexpr Types::U32 CONTEXT_OFFSET = 8u;
    static constexpr Types::U32 HANDLE_OFFSET = 16u;
    static constexpr Types::U32 SCALARS_OFFSET = 20u;
    static constexpr Types::U32 PAGE_ADDRESS_OFFSET = 24u;
    static constexpr Types::U32 RESPONSE_BYTES = 16u;
    static constexpr Types::U32 RETVAL_OFFSET = 8u;

    static constexpr Types::U32 METHOD_SHIFT = 24u;
    static constexpr Types::U32 METHOD_MASK = 0x1Fu;
    static constexpr Types::U32 INBUFS_SHIFT = 16u;
    static constexpr Types::U32 OUTBUFS_SHIFT = 8u;
    static constexpr Types::U32 BUFS_MASK = 0xFFu;
    static constexpr Types::U32 INHANDLES_SHIFT = 4u;
    static constexpr Types::U32 HANDLES_MASK = 0xFu;

    static constexpr Types::U32 REMOTECTL_HANDLE = 0u;
    static constexpr Types::U32 PROCESS_GROUP_HANDLE = 1u;
    static constexpr Types::U32 DSP_UTILITIES_HANDLE = 2u;
    static constexpr Types::U32 LISTENER_HANDLE = 3u;
    static constexpr Types::U32 CURRENT_PROCESS_HANDLE = 4u;
    static constexpr Types::U32 FIRST_MODULE_HANDLE = 0x100u;

    static constexpr Types::U32 METHOD_ATTACH = 0u;
    static constexpr Types::U32 METHOD_RELEASE = 1u;
    static constexpr Types::U32 METHOD_CREATE = 6u;
    static constexpr Types::U32 METHOD_CREATE_ATTR = 7u;
    static constexpr Types::U32 METHOD_CREATE_STATIC = 8u;
    static constexpr Types::U32 METHOD_REMOTECTL_OPEN = 0u;
    static constexpr Types::U32 METHOD_REMOTECTL_CLOSE = 1u;
    static constexpr Types::U32 METHOD_LISTENER_NEXT_INVOKE = 0u;
    static constexpr Types::U32 METHOD_LISTENER_NEXT2 = 4u;
    static constexpr Types::U32 SCALARS_PROCESS_EXIT = 0x00000000u;
    static constexpr Types::U32 SCALARS_PROCESS1_EXIT = 0x02000000u;

    static constexpr Types::U32 REMOTE_SUCCESS = 0u;
    static constexpr Types::U32 REMOTE_FAILURE = 1u;

    static constexpr Types::U32 MAX_HELD = 32u;
    static constexpr Types::U32 MAX_PROCESSES = 32u;
    static constexpr Types::U32 MAX_MODULES = 32u;
    static constexpr Types::U32 MAX_REPLIES = MAX_HELD + 1u;
    static constexpr Types::U32 MAX_ARGUMENTS = 16u;
    static constexpr Types::U32 MAX_NAME_BYTES = 256u;
    static constexpr Types::U32 REMOTE_ARG_BYTES = 16u;
    static constexpr Types::U32 INVOKE_BUF_BYTES = 8u;
    static constexpr Types::U32 PHY_PAGE_BYTES = 16u;
    static constexpr Types::U32 PAGE_BYTES = 0x1000u;
    static constexpr Types::U32 PRIMARY_BYTES = 8u;
    static constexpr Types::U32 CLOSE_OUT_BYTES = 4u;
    static constexpr Types::U32 LOGGED_INVOKES = 128u;
    static constexpr Types::U32 ADSP_STREAM_BASE = 0x1000u;
    static constexpr Types::U32 CONTEXT_BANK_SHIFT = 32u;
    static constexpr Types::U32 CONTEXT_BANK_MASK = 0xFu;
    static constexpr Types::U64 IOVA_MASK = 0xFFFFFFFFull;
    static constexpr const char* DEFAULT_LISTENER_MODULE = "adsp_default_listener";

    struct Reply
    {
        Types::U8 bytes[RESPONSE_BYTES];
    };

    struct HeldInvoke
    {
        Types::U64 context;
        Types::U32 pid;
        Types::U32 used;
    };

    struct Process
    {
        Types::U32 pid;
        Types::U32 used;
        Types::U32 exiting;
        Types::U32 reserved;
    };

    struct Module
    {
        Types::U32 pid;
        Types::U32 handle;
        Types::U32 used;
        Types::U32 reserved;
    };

    struct SavedState
    {
        HeldInvoke held[MAX_HELD];
        Process processes[MAX_PROCESSES];
        Module modules[MAX_MODULES];
        Types::U32 nextHandle;
        Types::U32 logged;
    };

    void Reset();
    Types::U32 Invoke(const Types::U8* message, Types::U32 length, Reply* replies, Types::U32 capacity);
    Types::U32 HeldCount();
    bool ProcessExiting(Types::U32 pid);
    void SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
