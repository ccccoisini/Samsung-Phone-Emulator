#pragma once

#include "StateBlob.hpp"
#include "Types.hpp"

#include <vector>

namespace WlanCe
{
    static constexpr Types::U32 CE_COUNT = 12;
    static constexpr Types::U32 REGISTER_BASE = 0x1B80000;
    static constexpr Types::U32 REGISTER_STRIDE = 0x2000;
    static constexpr Types::U32 REGISTER_END = REGISTER_BASE + CE_COUNT * REGISTER_STRIDE;
    static constexpr Types::U32 MAX_MESSAGE_BYTES = 65536;

    using HostMessage = void (*)(void* context, Types::U32 ce, const Types::U8* data, Types::U32 length, Types::U32 metadata);
    using RaiseMsi = void (*)(void* context, Types::U64 address, Types::U32 data);

    struct Stats
    {
        Types::U64 toTarget;
        Types::U64 toHost;
        Types::U64 queued;
        Types::U64 dropped;
    };

    void Reset(HostMessage handler, RaiseMsi raise, void* context);
    bool Owns(Types::U32 address);
    Types::U32 Read(Types::U32 address);
    void Write(Types::U32 address, Types::U32 value);
    bool Send(Types::U32 ce, const Types::U8* data, Types::U32 length, Types::U32 metadata);
    void Service();
    Types::U32 Pending(Types::U32 ce);
    Stats Snapshot();
    void SaveState(std::vector<Types::U8>& blob);
    bool RestoreState(StateBlob::Cursor& cursor);
}
