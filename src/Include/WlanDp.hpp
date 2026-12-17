#pragma once

#include "StateBlob.hpp"
#include "Types.hpp"

#include <vector>

namespace WlanDp
{
    static constexpr Types::U32 SRING_SETUP_WORDS = 14;

    using ReadRegister = Types::U32 (*)(void* context, Types::U32 address);
    using RaiseMsi = void (*)(void* context, Types::U64 address, Types::U32 data);

    struct Stats
    {
        Types::U64 txFrames;
        Types::U64 txDropped;
        Types::U64 rxFrames;
        Types::U64 rxDropped;
        Types::U64 refillEmpty;
        Types::U64 reoCommands;
    };

    void Reset(ReadRegister read, RaiseMsi raise, void* context);
    void Shutdown();
    void HostRingSetup(const Types::U32* words, Types::U32 count);
    void PeerMapped(Types::U32 vdevId, Types::U32 peerId, const Types::U8* mac);
    void PeerUnmapped(Types::U32 peerId);
    void Service();
    Stats Snapshot();
    void SaveState(std::vector<Types::U8>& blob);
    bool RestoreState(StateBlob::Cursor& cursor);
}
