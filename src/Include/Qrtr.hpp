#pragma once

#include "StateBlob.hpp"
#include "Types.hpp"

namespace Qrtr
{
    static constexpr Types::U32 VERSION = 1;
    static constexpr Types::U32 HEADER_BYTES = 32;
    static constexpr Types::U32 BROADCAST_NODE = 0xFFFFFFFF;
    static constexpr Types::U32 CONTROL_PORT = 0xFFFFFFFE;
    static constexpr Types::U32 MAX_SERVICES = 8;

    enum class Type : Types::U32
    {
        Data = 1,
        Hello = 2,
        Bye = 3,
        NewServer = 4,
        DelServer = 5,
        DelClient = 6,
        ResumeTx = 7,
        Exit = 8,
        Ping = 9,
        NewLookup = 10,
        DelLookup = 11
    };

    using Transmit = void (*)(void* context, const Types::U8* packet, Types::U32 length);
    using Receive = void (*)(void* context, Types::U32 port, Types::U32 sourceNode, Types::U32 sourcePort, const Types::U8* payload,
                             Types::U32 length);
    using ClientGone = void (*)(void* context, Types::U32 node, Types::U32 port);

    struct Service
    {
        Types::U32 service;
        Types::U32 version;
        Types::U32 instance;
        Types::U32 port;
    };

    struct Config
    {
        Types::U32 node;
        Transmit transmit;
        Receive receive;
        ClientGone clientGone;
        void* context;
        Service services[MAX_SERVICES];
        Types::U32 serviceCount;
    };

    void Reset(const Config& config);
    void Start();
    void Deliver(const Types::U8* packet, Types::U32 length);
    void Send(Types::U32 sourcePort, Types::U32 destinationNode, Types::U32 destinationPort, const Types::U8* payload, Types::U32 length);
    bool HostKnown();
    Types::U32 HostNode();
    void SaveState(std::vector<Types::U8>& blob);
    bool RestoreState(StateBlob::Cursor& cursor);
}
