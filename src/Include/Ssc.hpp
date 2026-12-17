#pragma once

#include "Types.hpp"

namespace Ssc
{
    static constexpr Types::U32 SERVICE_ID = 0x190;
    static constexpr Types::U32 SERVICE_VERSION = 1;
    static constexpr Types::U32 SERVICE_INSTANCE = 0;
    static constexpr Types::U32 SERVICE_PORT = 4;
    static constexpr Types::U32 MAX_MESSAGE_BYTES = 2048;
    static constexpr Types::U32 MAX_CLIENTS = 64;
    static constexpr Types::U32 MAX_STREAMS = 8;

    struct Outbound
    {
        Types::U32 node;
        Types::U32 port;
        Types::U32 length;
        Types::U8 bytes[MAX_MESSAGE_BYTES];
    };

    struct Environment
    {
        float acceleration[3];
        float rotation[3];
        float magnetic[3];
        float pressure;
        float light;
        float temperature;
        bool near;
    };

    struct Stats
    {
        Types::U32 requests;
        Types::U32 lookups;
        Types::U32 attributeRequests;
        Types::U32 enables;
        Types::U32 disables;
        Types::U32 events;
        Types::U32 dropped;
        Types::U32 unknownMessages;
    };

    struct SavedStream
    {
        Types::U32 active;
        Types::U32 sensor;
        Types::U32 onChange;
        Types::U32 emittedSerial;
        Types::U64 periodTicks;
        Types::U64 nextTicks;
    };

    struct SavedClient
    {
        Types::U32 active;
        Types::U32 node;
        Types::U32 port;
        Types::U32 reserved;
        Types::U64 clientId;
        SavedStream streams[MAX_STREAMS];
    };

    struct SavedState
    {
        Types::U64 nextClientId;
        Types::U64 noise;
        Types::U32 serial;
        Types::U32 reserved;
        Environment environment;
        Stats stats;
        SavedClient clients[MAX_CLIENTS];
    };

    void Reset();
    bool HandleRequest(Types::U32 node, Types::U32 port, const Types::U8* message, Types::U32 length, Types::U64 nowTicks);
    void ClientGone(Types::U32 node, Types::U32 port);
    void NodeGone(Types::U32 node);
    bool NextDue(Types::U64 nowTicks, Outbound& outbound);

    Environment CurrentEnvironment();
    void SetEnvironment(const Environment& environment);
    Stats Snapshot();

    void SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
