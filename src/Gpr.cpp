#include "Gpr.hpp"

#include "Log.hpp"

#include <cstring>

struct ReplySlot
{
    Types::U64 dueNanos;
    Types::U32 length;
    Types::U8 packet[Gpr::MAX_PACKET_BYTES];
};

static bool initialised = false;
static ReplySlot replies[Gpr::REPLY_SLOTS];
static Types::U32 replyHead = 0;
static Types::U32 replyTail = 0;
static Types::U32 requestCount = 0;
static Types::U32 replyCount = 0;
static Types::U32 rejectedCount = 0;
static Types::U32 lengthMismatchCount = 0;
static Types::U32 unhandledCount = 0;
static Types::U32 genericAckCount = 0;
static Types::U32 shortPacketCount = 0;
static Types::U32 overflowCount = 0;
static Types::U32 memoryMapCount = 0;
static Types::U32 lastUnhandledOpcode = 0;
static Types::U32 lastHandle = 0;
static Types::U32 nextHandle = 1;
static Types::U32 announcedOpcodes[Gpr::SNAPSHOT_ANNOUNCED_SLOTS];
static Types::U32 announcedCount = 0;

static constexpr Types::U32 ANNOUNCED_SLOTS = sizeof(announcedOpcodes) / sizeof(announcedOpcodes[0]);

struct PlaybackEndpoint
{
    Types::U32 instance;
    Types::U32 bytesPerSecond;
    Types::U64 playedUntilNanos;
};

static PlaybackEndpoint endpoints[Gpr::PLAYBACK_ENDPOINTS];
static Types::U32 endpointCount = 0;
static Types::U32 writeDoneCount = 0;

static_assert(ANNOUNCED_SLOTS == Gpr::SNAPSHOT_ANNOUNCED_SLOTS,
              "Gpr::SavedState must describe exactly the announced opcode table it restores");

static_assert(Gpr::GET_CFG_FIXED_REPLY_BYTES
                      + ((Gpr::MAX_PAYLOAD_BYTES - Gpr::GET_CFG_REQUEST_BYTES + Gpr::MODULE_PARAM_ALIGNMENT - 1u)
                         & ~(Gpr::MODULE_PARAM_ALIGNMENT - 1u))
                  <= Gpr::MAX_PAYLOAD_BYTES,
              "the largest get configuration reply a request can ask for must still fit one payload buffer");

static Types::U32 Load32(const Types::U8* bytes)
{
    return static_cast<Types::U32>(bytes[0]) | (static_cast<Types::U32>(bytes[1]) << 8)
        | (static_cast<Types::U32>(bytes[2]) << 16) | (static_cast<Types::U32>(bytes[3]) << 24);
}

static void Store32(Types::U8* bytes, Types::U32 value)
{
    bytes[0] = static_cast<Types::U8>(value);
    bytes[1] = static_cast<Types::U8>(value >> 8);
    bytes[2] = static_cast<Types::U8>(value >> 16);
    bytes[3] = static_cast<Types::U8>(value >> 24);
}

static bool AnnounceOnce(Types::U32 opcode)
{
    for (Types::U32 index = 0; index < announcedCount; ++index)
    {
        if (announcedOpcodes[index] == opcode) return false;
    }

    if (announcedCount >= ANNOUNCED_SLOTS) return false;

    announcedOpcodes[announcedCount] = opcode;
    ++announcedCount;

    return true;
}

static bool QueueReplyAt(Types::U32 sourcePort, Types::U32 destinationPort, Types::U32 token, Types::U32 opcode,
                         const void* payload, Types::U32 payloadBytes, Types::U64 dueNanos);

static bool QueueReply(Types::U32 sourcePort, Types::U32 destinationPort, Types::U32 token, Types::U32 opcode,
                       const void* payload, Types::U32 payloadBytes, Types::U64 nowNanos)
{
    return QueueReplyAt(sourcePort, destinationPort, token, opcode, payload, payloadBytes, nowNanos + Gpr::REPLY_DELAY_NANOS);
}

static PlaybackEndpoint& EndpointFor(Types::U32 instance)
{
    for (Types::U32 index = 0; index < endpointCount; ++index)
    {
        if (endpoints[index].instance == instance) return endpoints[index];
    }

    PlaybackEndpoint& slot = endpoints[endpointCount < Gpr::PLAYBACK_ENDPOINTS ? endpointCount++ : Gpr::PLAYBACK_ENDPOINTS - 1u];

    slot = {};
    slot.instance = instance;
    slot.bytesPerSecond = Gpr::DEFAULT_PCM_BYTES_PER_SECOND;

    return slot;
}

static void NoteMediaFormats(const Types::U8* packet, Types::U32 body)
{
    const Types::U32 words = body / 4u;

    for (Types::U32 word = Gpr::HEADER_WORDS; word + Gpr::MODULE_PARAM_HEADER_WORDS + Gpr::MEDIA_FORMAT_WORDS <= words; ++word)
    {
        if (Load32(packet + (word + 1u) * 4u) != Gpr::PARAM_ID_MEDIA_FORMAT) continue;

        const Types::U8* format = packet + (word + Gpr::MODULE_PARAM_HEADER_WORDS) * 4u;

        if (Load32(format + Gpr::MEDIA_FORMAT_ID_WORD * 4u) != Gpr::MEDIA_FMT_ID_PCM) continue;

        const Types::U32 rate = Load32(format + Gpr::MEDIA_FORMAT_RATE_WORD * 4u);
        const Types::U32 bits = Load32(format + Gpr::MEDIA_FORMAT_BITS_WORD * 4u) & 0xFFFFu;
        const Types::U32 channels = Load32(format + Gpr::MEDIA_FORMAT_CHANNELS_WORD * 4u) >> 16;
        const Types::U32 bytesPerSecond = rate * channels * ((bits + 7u) / 8u);

        if (bytesPerSecond == 0u) continue;

        EndpointFor(Load32(packet + word * 4u)).bytesPerSecond = bytesPerSecond;
        LOG_INFO(Log::Category::Device, "gpr: module 0x%x plays pcm at %u Hz, %u bits, %u channels", Load32(packet + word * 4u), rate, bits,
                 channels);
    }
}

static bool QueueReplyAt(Types::U32 sourcePort, Types::U32 destinationPort, Types::U32 token, Types::U32 opcode,
                         const void* payload, Types::U32 payloadBytes, Types::U64 dueNanos)
{
    if (replyTail - replyHead >= Gpr::REPLY_SLOTS)
    {
        ++overflowCount;
        LOG_WARN(Log::Category::Device, "gpr: reply queue full, dropped opcode 0x%08x for port %u", opcode,
                 destinationPort);

        return false;
    }

    ReplySlot& slot = replies[replyTail % Gpr::REPLY_SLOTS];
    Types::U32 produced = 0;

    if (!Gpr::Encode(sourcePort, destinationPort, token, opcode, payload, payloadBytes, slot.packet,
                     sizeof(slot.packet), produced))
    {
        ++overflowCount;
        LOG_WARN(Log::Category::Device, "gpr: could not encode reply opcode 0x%08x of %u payload bytes", opcode,
                 payloadBytes);

        return false;
    }

    slot.length = produced;
    slot.dueNanos = dueNanos;
    ++replyTail;
    ++replyCount;

    return true;
}

Types::U32 Gpr::HeaderWord(Types::U32 packetBytes)
{
    const Types::U32 size = (packetBytes << Gpr::PACKET_SIZE_SHIFT) & Gpr::PACKET_SIZE_MASK;
    const Types::U32 header = (Gpr::HEADER_WORDS << Gpr::HEADER_SIZE_SHIFT) & Gpr::HEADER_SIZE_MASK;
    const Types::U32 version = (Gpr::PACKET_VERSION << Gpr::VERSION_SHIFT) & Gpr::VERSION_MASK;

    return size | header | version;
}

bool Gpr::DecodeHeader(const Types::U8* packet, Types::U32 length, Gpr::Header& header)
{
    if (packet == nullptr) return false;
    if (length < Gpr::HEADER_BYTES) return false;

    const Types::U32 word = Load32(packet + Gpr::OFFSET_HEADER);

    header.version = (word & Gpr::VERSION_MASK) >> Gpr::VERSION_SHIFT;
    header.headerBytes = ((word & Gpr::HEADER_SIZE_MASK) >> Gpr::HEADER_SIZE_SHIFT) * 4u;
    header.packetBytes = (word & Gpr::PACKET_SIZE_MASK) >> Gpr::PACKET_SIZE_SHIFT;
    header.destinationDomain = packet[Gpr::OFFSET_DESTINATION_DOMAIN];
    header.sourceDomain = packet[Gpr::OFFSET_SOURCE_DOMAIN];
    header.sourcePort = Load32(packet + Gpr::OFFSET_SOURCE_PORT);
    header.destinationPort = Load32(packet + Gpr::OFFSET_DESTINATION_PORT);
    header.token = Load32(packet + Gpr::OFFSET_TOKEN);
    header.opcode = Load32(packet + Gpr::OFFSET_OPCODE);

    if (header.headerBytes < Gpr::HEADER_BYTES) return false;
    if (header.packetBytes < Gpr::HEADER_BYTES) return false;
    if (header.packetBytes > length) return false;

    return true;
}

bool Gpr::Encode(Types::U32 sourcePort, Types::U32 destinationPort, Types::U32 token, Types::U32 opcode,
                 const void* payload, Types::U32 payloadBytes, Types::U8* output, Types::U32 capacity,
                 Types::U32& produced)
{
    produced = 0;

    if (output == nullptr) return false;
    if (payloadBytes > Gpr::MAX_PAYLOAD_BYTES) return false;
    if (payloadBytes != 0 && payload == nullptr) return false;

    const Types::U32 total = Gpr::HEADER_BYTES + payloadBytes;

    if (total > capacity) return false;

    std::memset(output, 0, total);
    Store32(output + Gpr::OFFSET_HEADER, Gpr::HeaderWord(total));
    output[Gpr::OFFSET_DESTINATION_DOMAIN] = Gpr::DOMAIN_APPS;
    output[Gpr::OFFSET_SOURCE_DOMAIN] = Gpr::DOMAIN_ADSP;
    Store32(output + Gpr::OFFSET_SOURCE_PORT, sourcePort);
    Store32(output + Gpr::OFFSET_DESTINATION_PORT, destinationPort);
    Store32(output + Gpr::OFFSET_TOKEN, token);
    Store32(output + Gpr::OFFSET_OPCODE, opcode);

    if (payloadBytes != 0) std::memcpy(output + Gpr::HEADER_BYTES, payload, payloadBytes);

    produced = total;

    return true;
}

Types::Status Gpr::Initialise()
{
    Gpr::Reset();
    initialised = true;

    return Types::Status::Ok;
}

void Gpr::Shutdown()
{
    Gpr::Reset();
    initialised = false;
}

void Gpr::Reset()
{
    for (Types::U32 index = 0; index < Gpr::REPLY_SLOTS; ++index)
    {
        replies[index].dueNanos = 0;
        replies[index].length = 0;
    }

    replyHead = 0;
    replyTail = 0;
    requestCount = 0;
    replyCount = 0;
    rejectedCount = 0;
    lengthMismatchCount = 0;
    unhandledCount = 0;
    genericAckCount = 0;
    shortPacketCount = 0;
    overflowCount = 0;
    memoryMapCount = 0;
    lastUnhandledOpcode = 0;
    lastHandle = 0;
    nextHandle = 1;
    announcedCount = 0;
    endpointCount = 0;
    writeDoneCount = 0;
}

Types::U32 Gpr::WriteDoneCount()
{
    return writeDoneCount;
}

void Gpr::DropPending()
{
    if (replyHead == replyTail) return;

    LOG_WARN(Log::Category::Device, "gpr: dropping %u pending replies after an adsp edge reset", replyTail - replyHead);
    replyHead = replyTail;
}

bool Gpr::IsInitialised()
{
    return initialised;
}

bool Gpr::Handle(const Types::U8* packet, Types::U32 length, Types::U64 nowNanos)
{
    Gpr::Header header;

    if (!initialised) return false;

    if (!Gpr::DecodeHeader(packet, length, header))
    {
        ++rejectedCount;

        if (rejectedCount <= 4u || rejectedCount % 64u == 0u)
        {
            LOG_WARN(Log::Category::Device, "gpr: rejected a %u byte packet on adsp_apps (total %u)", length,
                     rejectedCount);
        }

        return false;
    }

    ++requestCount;

    if (header.packetBytes != length)
    {
        ++lengthMismatchCount;

        if (lengthMismatchCount == 1)
        {
            LOG_WARN(Log::Category::Device, "gpr: declared packet size %u but %u bytes arrived (opcode 0x%08x)",
                     header.packetBytes, length, header.opcode);
        }
    }

    const Types::U32 body = header.packetBytes;

    if (header.opcode == Gpr::APM_CMD_GET_SPF_STATE)
    {
        const Types::U32 state = Gpr::APM_SPF_STATE_READY;

        LOG_INFO(Log::Category::Device, "gpr: answered GET_SPF_STATE as ready for port %u", header.sourcePort);

        return QueueReply(Gpr::APM_MODULE_INSTANCE_ID, header.sourcePort, header.token,
                          Gpr::APM_CMD_RSP_GET_SPF_STATE, &state, sizeof(state), nowNanos);
    }

    if (header.opcode == Gpr::PRM_CMD_REQUEST_HW_RSC || header.opcode == Gpr::PRM_CMD_RELEASE_HW_RSC)
    {
        Types::U8 response[8] = {};
        Types::U32 paramId = 0;

        if (body >= Gpr::PARAM_ID_OFFSET + 4u)
        {
            paramId = Load32(packet + Gpr::PARAM_ID_OFFSET);
        }
        else
        {
            ++shortPacketCount;
            LOG_WARN(Log::Category::Device, "gpr: PRM command 0x%08x is %u bytes, too short for a param id (need %u)",
                     header.opcode, body, Gpr::PARAM_ID_OFFSET + 4u);
        }

        Store32(response, paramId);
        Store32(response + 4, 0u);

        const Types::U32 opcode = header.opcode == Gpr::PRM_CMD_REQUEST_HW_RSC ? Gpr::PRM_CMD_RSP_REQUEST_HW_RSC
                                                                              : Gpr::PRM_CMD_RSP_RELEASE_HW_RSC;

        return QueueReply(Gpr::PRM_MODULE_INSTANCE_ID, header.sourcePort, header.token, opcode, response,
                          sizeof(response), nowNanos);
    }

    if (header.opcode == Gpr::APM_CMD_GET_CFG)
    {
        Types::U8 response[Gpr::MAX_PAYLOAD_BYTES];
        Types::U32 payloadBytes = body > Gpr::HEADER_BYTES ? body - Gpr::HEADER_BYTES : 0u;

        if (AnnounceOnce(header.opcode))
        {
            LOG_INFO(Log::Category::Device, "gpr: get configuration from port %u (dst=%u len=%u), answering a sized parameter",
                     header.sourcePort, header.destinationPort, body);
        }

        if (payloadBytes > Gpr::MAX_PAYLOAD_BYTES) payloadBytes = Gpr::MAX_PAYLOAD_BYTES;

        if (payloadBytes < Gpr::GET_CFG_REQUEST_BYTES)
        {
            ++shortPacketCount;
            LOG_WARN(Log::Category::Device,
                     "gpr: get configuration carried %u payload bytes, too short for a module parameter header (need %u)",
                     payloadBytes, Gpr::GET_CFG_REQUEST_BYTES);

            std::memset(response, 0, Gpr::GET_CFG_FIXED_REPLY_BYTES);

            return QueueReply(header.destinationPort, header.sourcePort, header.token, Gpr::APM_CMD_RSP_GET_CFG, response,
                              Gpr::GET_CFG_FIXED_REPLY_BYTES, nowNanos);
        }

        const Types::U32 inlineBytes = payloadBytes - Gpr::GET_CFG_REQUEST_BYTES;

        Types::U32 paramBytes = Load32(packet + Gpr::HEADER_BYTES + Gpr::MODULE_PARAM_SIZE_OFFSET);

        if (paramBytes > inlineBytes)
        {
            ++shortPacketCount;
            LOG_WARN(Log::Category::Device, "gpr: get configuration declares a %u byte parameter but carries %u, using %u",
                     paramBytes, inlineBytes, inlineBytes);
            paramBytes = inlineBytes;
        }

        const Types::U32 alignedBytes = (paramBytes + Gpr::MODULE_PARAM_ALIGNMENT - 1u) & ~(Gpr::MODULE_PARAM_ALIGNMENT - 1u);
        const Types::U32 replyBytes = Gpr::GET_CFG_FIXED_REPLY_BYTES + alignedBytes;

        std::memset(response, 0, replyBytes);
        Store32(response, 0u);
        Store32(response + Gpr::GET_CFG_STATUS_BYTES,
                Load32(packet + Gpr::HEADER_BYTES + Gpr::MODULE_PARAM_INSTANCE_OFFSET));
        Store32(response + Gpr::GET_CFG_STATUS_BYTES + 4u,
                Load32(packet + Gpr::HEADER_BYTES + Gpr::MODULE_PARAM_ID_OFFSET));
        Store32(response + Gpr::GET_CFG_STATUS_BYTES + 8u, paramBytes);
        Store32(response + Gpr::GET_CFG_STATUS_BYTES + 12u, 0u);

        return QueueReply(header.destinationPort, header.sourcePort, header.token, Gpr::APM_CMD_RSP_GET_CFG, response,
                          replyBytes, nowNanos);
    }

    if (header.opcode == Gpr::APM_CMD_SHARED_MEM_MAP)
    {
        Types::U8 response[4] = {};

        lastHandle = nextHandle;
        ++nextHandle;
        ++memoryMapCount;
        Store32(response, lastHandle);

        return QueueReply(Gpr::APM_MODULE_INSTANCE_ID, header.sourcePort, header.token,
                          Gpr::APM_CMD_RSP_SHARED_MEM_MAP, response, sizeof(response), nowNanos);
    }

    if (header.opcode == Gpr::AMDB_CMD_LOAD_MODULES)
    {
        Types::U8 response[Gpr::AMDB_RSP_BYTES] = {};

        if (body >= Gpr::AMDB_PROC_DOMAIN_OFFSET + 4u)
        {
            Store32(response, Load32(packet + Gpr::AMDB_PROC_DOMAIN_OFFSET));
        }
        else
        {
            ++shortPacketCount;
            LOG_WARN(Log::Category::Device, "gpr: AMDB load is %u bytes, too short for a proc domain (need %u)", body,
                     Gpr::AMDB_PROC_DOMAIN_OFFSET + 4u);
        }

        Store32(response + 4, 0u);
        Store32(response + 8, 0u);

        LOG_INFO(Log::Category::Device, "gpr: answered AMDB load modules for port %u with zero modules",
                 header.sourcePort);

        return QueueReply(header.destinationPort, header.sourcePort, header.token, Gpr::AMDB_CMD_RSP_LOAD_MODULES,
                          response, sizeof(response), nowNanos);
    }

    if (header.opcode == Gpr::APM_CMD_SHARED_MEM_UNMAP || header.opcode == Gpr::APM_CMD_CLOSE_ALL)
    {
        Types::U8 response[8] = {};

        Store32(response, header.opcode);
        Store32(response + 4, 0u);

        return QueueReply(Gpr::APM_MODULE_INSTANCE_ID, header.sourcePort, header.token, Gpr::IBASIC_RSP_RESULT,
                          response, sizeof(response), nowNanos);
    }

    if (header.opcode == Gpr::DATA_CMD_WR_SH_MEM_EP_DATA_BUFFER_V2 && body >= Gpr::HEADER_BYTES + Gpr::WRITE_BUFFER_V2_BYTES)
    {
        const Types::U8* write = packet + Gpr::HEADER_BYTES;
        PlaybackEndpoint& endpoint = EndpointFor(header.destinationPort);
        const Types::U64 bytes = Load32(write + Gpr::WRITE_BUFFER_SIZE_OFFSET);
        const Types::U64 start = endpoint.playedUntilNanos > nowNanos ? endpoint.playedUntilNanos : nowNanos;
        Types::U8 response[Gpr::WRITE_DONE_V2_BYTES] = {};

        endpoint.playedUntilNanos = start + bytes * 1000000000ull / endpoint.bytesPerSecond;
        std::memcpy(response, write, 12u);
        std::memcpy(response + 16u, write + Gpr::WRITE_METADATA_OFFSET, 12u);
        ++writeDoneCount;

        return QueueReplyAt(header.destinationPort, header.sourcePort, header.token, Gpr::DATA_CMD_RSP_WR_SH_MEM_EP_DATA_BUFFER_DONE_V2,
                            response, sizeof(response), endpoint.playedUntilNanos);
    }

    if ((header.opcode & Gpr::COMMAND_RANGE_MASK) == Gpr::COMMAND_RANGE_APM)
    {
        Types::U8 response[8] = {};

        NoteMediaFormats(packet, body);

        Store32(response, header.opcode);
        Store32(response + 4, 0u);
        ++genericAckCount;

        if (AnnounceOnce(header.opcode))
        {
            LOG_INFO(Log::Category::Device, "gpr: generic ack for unmodelled APM command 0x%08x (src=%u dst=%u len=%u)",
                     header.opcode, header.sourcePort, header.destinationPort, body);
        }

        return QueueReply(header.destinationPort, header.sourcePort, header.token, Gpr::IBASIC_RSP_RESULT, response,
                          sizeof(response), nowNanos);
    }

    ++unhandledCount;
    lastUnhandledOpcode = header.opcode;

    if (AnnounceOnce(header.opcode))
    {
        LOG_WARN(Log::Category::Device, "gpr: unhandled opcode 0x%08x (src=%u dst=%u len=%u)", header.opcode,
                 header.sourcePort, header.destinationPort, body);
    }

    return false;
}

bool Gpr::NextDue(Types::U64 nowNanos, Types::U8* output, Types::U32 capacity, Types::U32& length)
{
    length = 0;

    if (output == nullptr) return false;
    if (replyHead == replyTail) return false;

    ReplySlot& slot = replies[replyHead % Gpr::REPLY_SLOTS];

    if (slot.dueNanos > nowNanos) return false;
    if (slot.length > capacity) return false;

    std::memcpy(output, slot.packet, slot.length);
    length = slot.length;
    ++replyHead;

    return true;
}

Types::U32 Gpr::RequestCount()
{
    return requestCount;
}

Types::U32 Gpr::ReplyCount()
{
    return replyCount;
}

Types::U32 Gpr::RejectedCount()
{
    return rejectedCount;
}

Types::U32 Gpr::LengthMismatchCount()
{
    return lengthMismatchCount;
}

Types::U32 Gpr::UnhandledCount()
{
    return unhandledCount;
}

Types::U32 Gpr::GenericAckCount()
{
    return genericAckCount;
}

Types::U32 Gpr::ShortPacketCount()
{
    return shortPacketCount;
}

Types::U32 Gpr::PendingCount()
{
    return replyTail - replyHead;
}

Types::U32 Gpr::OverflowCount()
{
    return overflowCount;
}

Types::U32 Gpr::MemoryMapCount()
{
    return memoryMapCount;
}

Types::U32 Gpr::LastUnhandledOpcode()
{
    return lastUnhandledOpcode;
}

Types::U32 Gpr::LastHandle()
{
    return lastHandle;
}

void Gpr::SaveState(Gpr::SavedState& state)
{
    std::memset(&state, 0, sizeof(state));

    state.replyHead = replyHead;
    state.replyTail = replyTail;
    state.requestCount = requestCount;
    state.replyCount = replyCount;
    state.rejectedCount = rejectedCount;
    state.lengthMismatchCount = lengthMismatchCount;
    state.unhandledCount = unhandledCount;
    state.genericAckCount = genericAckCount;
    state.shortPacketCount = shortPacketCount;
    state.overflowCount = overflowCount;
    state.memoryMapCount = memoryMapCount;
    state.lastUnhandledOpcode = lastUnhandledOpcode;
    state.lastHandle = lastHandle;
    state.nextHandle = nextHandle;
    state.announcedCount = announcedCount;
    state.initialised = initialised ? 1u : 0u;

    for (Types::U32 index = 0; index < ANNOUNCED_SLOTS; ++index) state.announcedOpcodes[index] = announcedOpcodes[index];

    for (Types::U32 index = 0; index < Gpr::REPLY_SLOTS; ++index)
    {
        state.replies[index].dueNanos = replies[index].dueNanos;
        state.replies[index].length = replies[index].length;
        std::memcpy(state.replies[index].packet, replies[index].packet, Gpr::MAX_PACKET_BYTES);
    }
}

bool Gpr::RestoreState(const Gpr::SavedState& state)
{
    if (state.replyTail - state.replyHead > Gpr::REPLY_SLOTS) return false;
    if (state.announcedCount > ANNOUNCED_SLOTS) return false;

    for (Types::U32 index = 0; index < Gpr::REPLY_SLOTS; ++index)
    {
        if (state.replies[index].length > Gpr::MAX_PACKET_BYTES) return false;
    }

    replyHead = state.replyHead;
    replyTail = state.replyTail;
    requestCount = state.requestCount;
    replyCount = state.replyCount;
    rejectedCount = state.rejectedCount;
    lengthMismatchCount = state.lengthMismatchCount;
    unhandledCount = state.unhandledCount;
    genericAckCount = state.genericAckCount;
    shortPacketCount = state.shortPacketCount;
    overflowCount = state.overflowCount;
    memoryMapCount = state.memoryMapCount;
    lastUnhandledOpcode = state.lastUnhandledOpcode;
    lastHandle = state.lastHandle;
    nextHandle = state.nextHandle;
    announcedCount = state.announcedCount;
    initialised = state.initialised != 0u;

    for (Types::U32 index = 0; index < ANNOUNCED_SLOTS; ++index) announcedOpcodes[index] = state.announcedOpcodes[index];

    for (Types::U32 index = 0; index < Gpr::REPLY_SLOTS; ++index)
    {
        replies[index].dueNanos = state.replies[index].dueNanos;
        replies[index].length = state.replies[index].length;
        std::memcpy(replies[index].packet, state.replies[index].packet, Gpr::MAX_PACKET_BYTES);
    }

    return true;
}
