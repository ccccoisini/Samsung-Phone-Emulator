#pragma once

#include "StateBlob.hpp"
#include "Types.hpp"

#include <vector>

namespace WlanHtt
{
    void Reset();
    void HandleMessage(const Types::U8* data, Types::U32 length);
    void SendPeerMap(Types::U32 vdevId, Types::U32 peerId, const Types::U8* mac);
    void SendPeerUnmap(Types::U32 vdevId, Types::U32 peerId);
    void SaveState(std::vector<Types::U8>& blob);
    bool RestoreState(StateBlob::Cursor& cursor);
}
