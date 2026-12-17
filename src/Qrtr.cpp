#include "Qrtr.hpp"

#include "Log.hpp"

#include <cstring>
#include <vector>

namespace
{
    constexpr Types::U32 CONTROL_BYTES = 20;

    struct Node
    {
        Qrtr::Config config;
        Types::U32 hostNode;
        bool hostKnown;
        bool helloSent;
    };

    Node gNode = {};

    Types::U32 Load32(const Types::U8* bytes)
    {
        Types::U32 value = 0;
        std::memcpy(&value, bytes, sizeof(value));
        return value;
    }

    void Store32(Types::U8* bytes, Types::U32 value)
    {
        std::memcpy(bytes, &value, sizeof(value));
    }

    void SendPacket(Qrtr::Type type, Types::U32 sourcePort, Types::U32 destinationNode, Types::U32 destinationPort, const Types::U8* payload,
                  Types::U32 length)
    {
        const Types::U32 padded = (length + 3) & ~3u;
        std::vector<Types::U8> packet(Qrtr::HEADER_BYTES + padded, 0);

        Store32(packet.data(), Qrtr::VERSION);
        Store32(packet.data() + 4, static_cast<Types::U32>(type));
        Store32(packet.data() + 8, gNode.config.node);
        Store32(packet.data() + 12, sourcePort);
        Store32(packet.data() + 16, 0);
        Store32(packet.data() + 20, length);
        Store32(packet.data() + 24, destinationNode);
        Store32(packet.data() + 28, destinationPort);

        if (length) std::memcpy(packet.data() + Qrtr::HEADER_BYTES, payload, length);
        if (gNode.config.transmit) gNode.config.transmit(gNode.config.context, packet.data(), static_cast<Types::U32>(packet.size()));
    }

    void SendControl(Qrtr::Type type, Types::U32 destinationNode, const Types::U32* words, Types::U32 count)
    {
        Types::U8 payload[CONTROL_BYTES] = {};

        Store32(payload, static_cast<Types::U32>(type));

        for (Types::U32 index = 0; index < count && index < 4; ++index) Store32(payload + 4 + index * 4, words[index]);

        SendPacket(type, Qrtr::CONTROL_PORT, destinationNode, Qrtr::CONTROL_PORT, payload, CONTROL_BYTES);
    }

    void AnnounceServices()
    {
        for (Types::U32 index = 0; index < gNode.config.serviceCount; ++index)
        {
            const Qrtr::Service& service = gNode.config.services[index];
            const Types::U32 words[4] = { service.service, service.version | (service.instance << 8), gNode.config.node, service.port };

            SendControl(Qrtr::Type::NewServer, Qrtr::BROADCAST_NODE, words, 4);
            LOG_INFO(Log::Category::Device, "qrtr: announced service 0x%x instance %u on port %u", service.service, service.instance,
                     service.port);
        }
    }

    void HandleControl(Types::U32 sourceNode, const Types::U8* payload, Types::U32 length)
    {
        if (length < 4) return;

        const Qrtr::Type command = static_cast<Qrtr::Type>(Load32(payload));

        if (command == Qrtr::Type::Hello)
        {
            gNode.hostNode = sourceNode;
            gNode.hostKnown = true;
            LOG_INFO(Log::Category::Device, "qrtr: hello from node %u", sourceNode);

            if (!gNode.helloSent) SendControl(Qrtr::Type::Hello, sourceNode, nullptr, 0);

            gNode.helloSent = true;
            AnnounceServices();
            return;
        }

        if (command == Qrtr::Type::DelClient && length >= 12)
        {
            if (gNode.config.clientGone) gNode.config.clientGone(gNode.config.context, Load32(payload + 4), Load32(payload + 8));
            return;
        }

        if (command == Qrtr::Type::Bye) gNode.hostKnown = false;
    }
}

void Qrtr::Reset(const Config& config)
{
    gNode = {};
    gNode.config = config;
}

void Qrtr::Start()
{
    if (gNode.helloSent) return;

    SendControl(Type::Hello, BROADCAST_NODE, nullptr, 0);
    gNode.helloSent = true;
}

void Qrtr::Deliver(const Types::U8* packet, Types::U32 length)
{
    if (length < HEADER_BYTES) return;
    if (Load32(packet) != VERSION) return;

    const Type type = static_cast<Type>(Load32(packet + 4));
    const Types::U32 sourceNode = Load32(packet + 8);
    const Types::U32 sourcePort = Load32(packet + 12);
    const Types::U32 confirm = Load32(packet + 16);
    const Types::U32 size = Load32(packet + 20);
    const Types::U32 destinationPort = Load32(packet + 28);

    if (size > length - HEADER_BYTES) return;

    const Types::U8* payload = packet + HEADER_BYTES;

    if (type != Type::Data)
    {
        HandleControl(sourceNode, payload, size);
        return;
    }

    if (gNode.config.receive) gNode.config.receive(gNode.config.context, destinationPort, sourceNode, sourcePort, payload, size);

    if (!confirm) return;

    const Types::U32 words[2] = { gNode.config.node, destinationPort };
    Types::U8 resume[CONTROL_BYTES] = {};

    Store32(resume, static_cast<Types::U32>(Type::ResumeTx));
    Store32(resume + 4, words[0]);
    Store32(resume + 8, words[1]);
    SendPacket(Type::ResumeTx, destinationPort, sourceNode, sourcePort, resume, CONTROL_BYTES);
}

void Qrtr::Send(Types::U32 sourcePort, Types::U32 destinationNode, Types::U32 destinationPort, const Types::U8* payload, Types::U32 length)
{
    SendPacket(Type::Data, sourcePort, destinationNode, destinationPort, payload, length);
}

bool Qrtr::HostKnown()
{
    return gNode.hostKnown;
}

Types::U32 Qrtr::HostNode()
{
    return gNode.hostNode;
}

void Qrtr::SaveState(std::vector<Types::U8>& blob)
{
    StateBlob::PutU32(blob, gNode.hostNode);
    StateBlob::PutU32(blob, (gNode.hostKnown ? 1u : 0u) | (gNode.helloSent ? 2u : 0u));
}

bool Qrtr::RestoreState(StateBlob::Cursor& cursor)
{
    gNode.hostNode = StateBlob::GetU32(cursor);

    const Types::U32 flags = StateBlob::GetU32(cursor);

    gNode.hostKnown = (flags & 1u) != 0;
    gNode.helloSent = (flags & 2u) != 0;
    return !cursor.failed;
}
