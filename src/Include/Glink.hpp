#pragma once

#include "Fastrpc.hpp"
#include "Ssc.hpp"
#include "Types.hpp"

namespace Glink
{
    static constexpr Types::U16 CMD_VERSION = 0u;
    static constexpr Types::U16 CMD_VERSION_ACK = 1u;
    static constexpr Types::U16 CMD_OPEN = 2u;
    static constexpr Types::U16 CMD_CLOSE = 3u;
    static constexpr Types::U16 CMD_OPEN_ACK = 4u;
    static constexpr Types::U16 CMD_INTENT = 5u;
    static constexpr Types::U16 CMD_RX_DONE = 6u;
    static constexpr Types::U16 CMD_RX_INTENT_REQ = 7u;
    static constexpr Types::U16 CMD_RX_INTENT_REQ_ACK = 8u;
    static constexpr Types::U16 CMD_TX_DATA = 9u;
    static constexpr Types::U16 CMD_TX_DATA_ZERO_COPY = 10u;
    static constexpr Types::U16 CMD_CLOSE_ACK = 11u;
    static constexpr Types::U16 CMD_TX_DATA_CONT = 12u;
    static constexpr Types::U16 CMD_READ_NOTIF = 13u;
    static constexpr Types::U16 CMD_RX_DONE_W_REUSE = 14u;
    static constexpr Types::U16 CMD_SIGNALS = 15u;
    static constexpr Types::U16 COMMAND_LIMIT = 32u;

    static constexpr Types::U32 HEADER_BYTES = 8u;
    static constexpr Types::U32 CHUNK_HEADER_BYTES = 8u;
    static constexpr Types::U32 INTENT_PAIR_BYTES = 8u;
    static constexpr Types::U32 FRAME_ALIGNMENT = 8u;
    static constexpr Types::U32 MAX_PAYLOAD_BYTES = 8192u;
    static constexpr Types::U32 MAX_FRAME_BYTES = HEADER_BYTES + MAX_PAYLOAD_BYTES;
    static constexpr Types::U32 MAX_FRAMES_PER_POLL = 4096u;

    static constexpr Types::U32 VERSION_1 = 1u;
    static constexpr Types::U32 FEATURE_INTENTLESS = 1u << 1;

    static constexpr Types::U16 DESC_ITEM = 478u;
    static constexpr Types::U16 FIFO_AP_TO_DSP_ITEM = 479u;
    static constexpr Types::U16 FIFO_DSP_TO_AP_ITEM = 480u;
    static constexpr Types::U32 FIFO_BYTES = 16384u;

    static constexpr Types::U32 ADSP_IPCC_CLIENT = 3u;
    static constexpr Types::U32 ADSP_IPCC_SIGNAL = 0u;
    static constexpr Types::U32 CDSP_IPCC_CLIENT = 6u;
    static constexpr Types::U32 CDSP_IPCC_SIGNAL = 0u;
    static constexpr Types::U32 SPSS_IPCC_CLIENT = 0x10u;
    static constexpr Types::U32 SPSS_IPCC_SIGNAL = 0u;
    static constexpr Types::U32 SPSS_CFG_BYTES = 24u;

    static constexpr Types::U32 LOCAL_INTENT_DEPTH = 96u;
    static constexpr Types::U32 LOCAL_INTENT_SIZE = 4096u;
    static constexpr Types::U32 CDSP_INTENT_DEPTH = 16u;
    static constexpr Types::U32 SPSS_INTENT_DEPTH = 8u;
    static constexpr Types::U32 SPSS_INTENT_SIZE = 1024u;
    static constexpr Types::U32 PEER_INTENT_SLOTS = 256u;
    static constexpr Types::U32 PEER_ADVERTISED_COUNT = 20u;
    static constexpr Types::U32 PEER_ADVERTISED_SIZE = 512u;
    static constexpr Types::U32 PENDING_SLOTS = 128u;
    static constexpr Types::U32 PENDING_PAYLOAD_BYTES = 2080u;
    static constexpr Types::U32 MAX_CHANNELS = 8u;

    static constexpr Types::U32 QRTR_TYPE_DATA = 1u;
    static constexpr Types::U32 QRTR_TYPE_HELLO = 2u;
    static constexpr Types::U32 QRTR_TYPE_BYE = 3u;
    static constexpr Types::U32 QRTR_TYPE_DEL_CLIENT = 6u;
    static constexpr Types::U32 QRTR_TYPE_NEW_SERVER = 4u;
    static constexpr Types::U32 QRTR_TYPE_RESUME_TX = 7u;
    static constexpr Types::U32 QRTR_TYPE_NEW_LOOKUP = 10u;
    static constexpr Types::U32 QRTR_PORT_CTRL = 0xFFFFFFFEu;
    static constexpr Types::U32 QRTR_NODE_ADSP = 2u;
    static constexpr Types::U32 QRTR_HEADER_BYTES = 32u;

    static constexpr Types::U32 SERVREG_LOCATOR_SERVICE = 0x40u;
    static constexpr Types::U32 SERVREG_NOTIFIER_SERVICE = 0x42u;
    static constexpr Types::U32 SERVREG_INSTANCE = 0x101u;
    static constexpr Types::U16 SERVREG_REGISTER_LISTENER_REQ = 0x0020u;
    static constexpr Types::U16 SERVREG_GET_DOMAIN_LIST_REQ = 0x0021u;
    static constexpr Types::U16 SERVREG_STATE_UPDATED_IND_ID = 0x0022u;
    static constexpr Types::U16 SERVREG_SET_ACK_REQ = 0x0023u;
    static constexpr Types::U32 SERVREG_SERVICE_STATE_UP = 0x1FFFFFFFu;
    static constexpr Types::U32 QMI_HEADER_BYTES = 7u;
    static constexpr Types::U32 QMI_TYPE_REQUEST = 0u;
    static constexpr Types::U32 QMI_TYPE_RESPONSE = 2u;
    static constexpr Types::U32 QMI_TYPE_INDICATION = 4u;

    static constexpr Types::U32 PDR_QUEUE_SLOTS = 8u;
    static constexpr Types::U32 PDR_PATH_BYTES = 80u;
    static constexpr Types::U32 PDR_INDICATION_REPEATS = 12u;
    static constexpr Types::U64 PDR_INDICATION_PERIOD_NANOS = 250000000ull;
    static constexpr Types::U64 PDR_INDICATION_DELAY_NANOS = 100000000ull;

    enum class Edge : Types::U32
    {
        Adsp = 0,
        Cdsp = 1,
        Spss = 2,
        Count = 3
    };

    enum class Decode : Types::U32
    {
        Ok = 0,
        Incomplete,
        Invalid
    };

    struct Frame
    {
        Types::U16 command;
        Types::U16 param1;
        Types::U32 param2;
        Types::U32 payloadBytes;
        Types::U32 totalBytes;
    };

    Types::U32 AlignFrame(Types::U32 value);
    Types::U32 FrameBytes(Types::U32 payloadBytes);
    Decode PayloadBytesFor(Types::U16 command, Types::U32 param2, const Types::U8* prologue, Types::U32 available,
                           Types::U32& payloadBytes);
    bool EncodeFrame(Types::U16 command, Types::U16 param1, Types::U32 param2, const void* payload, Types::U32 payloadBytes,
                     Types::U8* output, Types::U32 capacity, Types::U32& produced);
    Decode DecodeFrame(const Types::U8* bytes, Types::U32 available, Frame& frame);

    using SpssReceiver = void (*)(void* context, const char* channel, const Types::U8* data, Types::U32 length);
    using SpssService = void (*)(void* context);

    Types::Status Initialise();
    void Shutdown();

    void SetSpssFirmware(SpssReceiver receiver, SpssService service, void* context);
    bool SendNamed(Edge edge, const char* channel, const void* data, Types::U32 length);
    bool ChannelOpenByName(Edge edge, const char* channel);

    bool Attach(Edge edge);
    bool AttachSpss(Types::GuestPhys configAddress, Types::U32 totalBytes);
    bool IsAttached(Edge edge);
    void Reset(Edge edge);
    void Poll();
    void Service();
    void Doorbell(Types::U32 clientId, Types::U32 signalId);

    Types::U32 ChannelCount(Edge edge);
    const char* ChannelName(Edge edge, Types::U32 index);
    bool ChannelIsOpen(Edge edge, Types::U32 index);
    Types::U16 ChannelRemoteId(Edge edge, Types::U32 index);
    Types::U16 ChannelLocalId(Edge edge, Types::U32 index);
    Types::U32 ChannelOutstandingIntents(Edge edge, Types::U32 index);
    bool ChannelIndexByName(Edge edge, const char* name, Types::U32& index);

    bool Send(Edge edge, Types::U16 channelId, const void* data, Types::U32 length);
    bool Emit(Edge edge, Types::U16 command, Types::U16 param1, Types::U32 param2, const void* payload,
              Types::U32 payloadBytes);
    bool NoteIntent(Edge edge, Types::U16 channelId, Types::U32 size, Types::U32 intentId);
    bool HaveIntent(Edge edge, Types::U16 channelId, Types::U32 length);
    Types::U32 FreeIntentCount(Edge edge, Types::U16 channelId);
    void FlushPending(Edge edge);

    bool PeerWrite(Edge edge, const void* bytes, Types::U32 length);
    Types::U32 PeerAvailable(Edge edge);
    bool PeerRead(Edge edge, void* destination, Types::U32 length);
    Types::U32 PeerSpace(Edge edge);

    Types::U32 RxFrameCount(Edge edge);
    Types::U32 TxFrameCount(Edge edge);
    Types::U32 RxByteCount(Edge edge);
    Types::U32 TxByteCount(Edge edge);
    Types::U32 DesyncCount(Edge edge);
    Types::U32 UnknownCommandCount(Edge edge);
    Types::U32 IntentExhaustionCount(Edge edge);
    Types::U32 IntentOverflowCount(Edge edge);
    Types::U32 PendingCount(Edge edge);
    Types::U32 DroppedPacketCount(Edge edge);
    Types::U32 ResetCount(Edge edge);

    Types::U32 QmiRequestCount();
    Types::U32 QmiReplyCount();
    Types::U32 PdrIndicationCount();
    Types::U32 QrtrPacketCount();
    Types::U32 UnroutedDataCount();
    Types::U32 GprLostReplyCount();

    static constexpr Types::U32 SNAPSHOT_EDGE_COUNT = static_cast<Types::U32>(Edge::Count);

    struct SavedChannel
    {
        Types::U32 outstanding;
        Types::U16 remoteId;
        Types::U16 localId;
    };

    struct SavedIntent
    {
        Types::U32 channelIndex;
        Types::U32 intentId;
        Types::U32 size;
        Types::U32 used;
    };

    struct SavedPending
    {
        Types::U32 channelIndex;
        Types::U32 length;
        Types::U8 buffer[PENDING_PAYLOAD_BYTES];
    };

    struct SavedEdge
    {
        Types::U64 descriptor;
        Types::U64 inboundFifo;
        Types::U64 outboundFifo;
        Types::U32 inboundBytes;
        Types::U32 outboundBytes;
        Types::U32 consumeTailIndex;
        Types::U32 peerHeadIndex;
        Types::U32 peerTailIndex;
        Types::U32 produceHeadIndex;
        Types::U32 ipccClient;
        Types::U32 ipccSignal;
        Types::U32 intentDepth;
        Types::U32 intentSize;
        Types::U32 nextIntentId;
        Types::U32 channelCount;
        Types::U32 attached;
        Types::U32 versioned;
        Types::U32 announced;
        Types::U32 rxFrames;
        Types::U32 txFrames;
        Types::U32 rxBytes;
        Types::U32 txBytes;
        Types::U32 desyncs;
        Types::U32 unknownCommands;
        Types::U32 unknownCommandMask;
        Types::U32 intentExhaustion;
        Types::U32 intentOverflow;
        Types::U32 droppedPackets;
        Types::U32 resets;
        Types::U32 reserved;
        Types::U16 smemHost;
        Types::U16 nextRemoteId;
        SavedChannel channels[MAX_CHANNELS];
        SavedIntent intents[PEER_INTENT_SLOTS];
        SavedPending pending[PENDING_SLOTS];
    };

    struct SavedPdrSlot
    {
        Types::U32 active;
        Types::U32 edgeIndex;
        Types::U32 channelIndex;
        Types::U32 destinationNode;
        Types::U32 destinationPort;
        Types::U32 localPort;
        char path[PDR_PATH_BYTES];
    };

    struct SavedState
    {
        Types::U64 pdrNextDeadline;
        Types::U32 pdrRounds;
        Types::U32 pdrIndicationTxn;
        Types::U32 qmiRequests;
        Types::U32 qmiReplies;
        Types::U32 pdrIndications;
        Types::U32 qrtrPackets;
        Types::U32 unroutedData;
        Types::U32 gprLostReplies;
        Types::U32 initialised;
        Types::U32 edgeCount;
        SavedEdge edges[SNAPSHOT_EDGE_COUNT];
        Ssc::SavedState ssc;
        Fastrpc::SavedState fastrpc;
        SavedPdrSlot pdrQueue[PDR_QUEUE_SLOTS];
    };

    void SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
