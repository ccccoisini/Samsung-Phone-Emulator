#include "WlanHtt.hpp"

#include "Log.hpp"
#include "WlanDp.hpp"
#include "WlanFw.hpp"

#include <cstring>

namespace
{
    constexpr Types::U32 H2T_VERSION_REQUEST = 0x00;
    constexpr Types::U32 H2T_SRING_SETUP = 0x0B;
    constexpr Types::U32 T2H_VERSION_CONFIRM = 0x00;
    constexpr Types::U32 T2H_PEER_MAP = 0x03;
    constexpr Types::U32 T2H_PEER_UNMAP = 0x04;
    constexpr Types::U32 PEER_MAP_WORDS = 3;
    constexpr Types::U32 VERSION_MAJOR = 3;
    constexpr Types::U32 VERSION_MINOR = 0x68;
    constexpr Types::U32 MESSAGE_TYPES = 256;

    struct State
    {
        Types::U32 seen[MESSAGE_TYPES];
    };

    State gState = {};

    void SendWords(const Types::U32* words, Types::U32 count)
    {
        WlanFw::SendService(WlanFw::SERVICE_HTT, reinterpret_cast<const Types::U8*>(words), count * 4);
    }
}

void WlanHtt::Reset()
{
    gState = {};
}

void WlanHtt::HandleMessage(const Types::U8* data, Types::U32 length)
{
    if (length < 4) return;

    Types::U32 header = 0;
    std::memcpy(&header, data, 4);

    const Types::U32 type = header & 0xFF;

    if (gState.seen[type]++ < 4) LOG_INFO(Log::Category::Device, "wlanhtt: host message type 0x%x length %u", type, length);

    if (type == H2T_SRING_SETUP && length >= WlanDp::SRING_SETUP_WORDS * 4)
    {
        Types::U32 words[WlanDp::SRING_SETUP_WORDS] = {};
        std::memcpy(words, data, sizeof(words));
        WlanDp::HostRingSetup(words, WlanDp::SRING_SETUP_WORDS);
    }

    if (type == H2T_VERSION_REQUEST)
    {
        const Types::U32 confirm = T2H_VERSION_CONFIRM | (VERSION_MINOR << 8) | (VERSION_MAJOR << 16);
        SendWords(&confirm, 1);
    }
}

void WlanHtt::SendPeerMap(Types::U32 vdevId, Types::U32 peerId, const Types::U8* mac)
{
    const Types::U32 words[PEER_MAP_WORDS] = {
        T2H_PEER_MAP | ((vdevId & 0xFF) << 8) | ((peerId & 0xFFFF) << 16),
        Types::U32(mac[0]) | (Types::U32(mac[1]) << 8) | (Types::U32(mac[2]) << 16) | (Types::U32(mac[3]) << 24),
        Types::U32(mac[4]) | (Types::U32(mac[5]) << 8) | ((peerId & 0xFFFF) << 16),
    };

    LOG_INFO(Log::Category::Device, "wlanhtt: peer map vdev %u peer %u %02x:%02x:%02x:%02x:%02x:%02x", vdevId, peerId, mac[0], mac[1], mac[2], mac[3],
             mac[4], mac[5]);
    SendWords(words, PEER_MAP_WORDS);
    WlanDp::PeerMapped(vdevId, peerId, mac);
}

void WlanHtt::SendPeerUnmap(Types::U32 vdevId, Types::U32 peerId)
{
    const Types::U32 word = T2H_PEER_UNMAP | ((vdevId & 0xFF) << 8) | ((peerId & 0xFFFF) << 16);

    LOG_INFO(Log::Category::Device, "wlanhtt: peer unmap %u", peerId);
    SendWords(&word, 1);
    WlanDp::PeerUnmapped(peerId);
}

void WlanHtt::SaveState(std::vector<Types::U8>& blob)
{
    StateBlob::Put(blob, &gState, sizeof(gState));
}

bool WlanHtt::RestoreState(StateBlob::Cursor& cursor)
{
    return StateBlob::Get(cursor, &gState, sizeof(gState));
}
