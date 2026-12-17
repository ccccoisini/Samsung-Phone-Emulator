#pragma once

#include "Types.hpp"

namespace Gpr
{
    static constexpr Types::U32 HEADER_BYTES = 24u;
    static constexpr Types::U32 HEADER_WORDS = 6u;
    static constexpr Types::U32 PACKET_VERSION = 0u;

    static constexpr Types::U32 VERSION_MASK = 0x0000000Fu;
    static constexpr Types::U32 VERSION_SHIFT = 0u;
    static constexpr Types::U32 HEADER_SIZE_MASK = 0x000000F0u;
    static constexpr Types::U32 HEADER_SIZE_SHIFT = 4u;
    static constexpr Types::U32 PACKET_SIZE_MASK = 0xFFFFFF00u;
    static constexpr Types::U32 PACKET_SIZE_SHIFT = 8u;

    static constexpr Types::U8 DOMAIN_MODEM = 1u;
    static constexpr Types::U8 DOMAIN_ADSP = 2u;
    static constexpr Types::U8 DOMAIN_APPS = 3u;

    static constexpr Types::U32 OFFSET_HEADER = 0u;
    static constexpr Types::U32 OFFSET_DESTINATION_DOMAIN = 4u;
    static constexpr Types::U32 OFFSET_SOURCE_DOMAIN = 5u;
    static constexpr Types::U32 OFFSET_CLIENT_DATA = 6u;
    static constexpr Types::U32 OFFSET_RESERVED = 7u;
    static constexpr Types::U32 OFFSET_SOURCE_PORT = 8u;
    static constexpr Types::U32 OFFSET_DESTINATION_PORT = 12u;
    static constexpr Types::U32 OFFSET_TOKEN = 16u;
    static constexpr Types::U32 OFFSET_OPCODE = 20u;

    static constexpr Types::U32 APM_MODULE_INSTANCE_ID = 1u;
    static constexpr Types::U32 PRM_MODULE_INSTANCE_ID = 2u;

    static constexpr Types::U32 IBASIC_RSP_RESULT = 0x02001005u;

    static constexpr Types::U32 APM_CMD_GET_CFG = 0x01001007u;
    static constexpr Types::U32 APM_CMD_RSP_GET_CFG = 0x02001000u;
    static constexpr Types::U32 APM_CMD_SHARED_MEM_MAP = 0x0100100Cu;
    static constexpr Types::U32 APM_CMD_RSP_SHARED_MEM_MAP = 0x02001001u;
    static constexpr Types::U32 APM_CMD_SHARED_MEM_UNMAP = 0x0100100Du;
    static constexpr Types::U32 APM_CMD_CLOSE_ALL = 0x01001013u;
    static constexpr Types::U32 APM_CMD_GET_SPF_STATE = 0x01001021u;
    static constexpr Types::U32 APM_CMD_RSP_GET_SPF_STATE = 0x02001007u;
    static constexpr Types::U32 APM_SPF_STATE_READY = 1u;

    static constexpr Types::U32 PRM_CMD_REQUEST_HW_RSC = 0x0100100Fu;
    static constexpr Types::U32 PRM_CMD_RELEASE_HW_RSC = 0x01001010u;
    static constexpr Types::U32 PRM_CMD_RSP_REQUEST_HW_RSC = 0x02001002u;
    static constexpr Types::U32 PRM_CMD_RSP_RELEASE_HW_RSC = 0x02001003u;
    static constexpr Types::U32 PARAM_ID_OFFSET = 44u;

    static constexpr Types::U32 PARAM_ID_RSC_AUDIO_HW_CLK = 0x0800102Cu;
    static constexpr Types::U32 PARAM_ID_RSC_LPASS_CORE = 0x0800102Bu;
    static constexpr Types::U32 PARAM_ID_RSC_HW_CORE = 0x08001032u;
    static constexpr Types::U32 PARAM_ID_RSC_VOTE_AGAINST_ISLAND = 0x0800131Du;

    static constexpr Types::U32 AMDB_CMD_REGISTER_MODULES = 0x0100101Eu;
    static constexpr Types::U32 AMDB_CMD_DEREGISTER_MODULES = 0x0100101Fu;
    static constexpr Types::U32 AMDB_CMD_LOAD_MODULES = 0x01001020u;
    static constexpr Types::U32 AMDB_CMD_UNLOAD_MODULES = 0x01001022u;
    static constexpr Types::U32 AMDB_CMD_RSP_LOAD_MODULES = 0x02001008u;
    static constexpr Types::U32 AMDB_PROC_DOMAIN_OFFSET = 40u;
    static constexpr Types::U32 AMDB_RSP_BYTES = 12u;

    static constexpr Types::U32 APM_CMD_HEADER_BYTES = 16u;
    static constexpr Types::U32 MODULE_PARAM_HEADER_BYTES = 16u;
    static constexpr Types::U32 MODULE_PARAM_INSTANCE_OFFSET = 16u;
    static constexpr Types::U32 MODULE_PARAM_ID_OFFSET = 20u;
    static constexpr Types::U32 MODULE_PARAM_SIZE_OFFSET = 24u;
    static constexpr Types::U32 MODULE_PARAM_ERROR_OFFSET = 28u;
    static constexpr Types::U32 GET_CFG_STATUS_BYTES = 4u;
    static constexpr Types::U32 MODULE_PARAM_ALIGNMENT = 8u;
    static constexpr Types::U32 GET_CFG_REQUEST_BYTES = APM_CMD_HEADER_BYTES + MODULE_PARAM_HEADER_BYTES;
    static constexpr Types::U32 GET_CFG_FIXED_REPLY_BYTES = GET_CFG_STATUS_BYTES + MODULE_PARAM_HEADER_BYTES;

    static constexpr Types::U32 COMMAND_RANGE_MASK = 0xFFFFFF00u;
    static constexpr Types::U32 COMMAND_RANGE_APM = 0x01001000u;

    static constexpr Types::U32 DATA_CMD_WR_SH_MEM_EP_DATA_BUFFER_V2 = 0x0400100Au;
    static constexpr Types::U32 DATA_CMD_RSP_WR_SH_MEM_EP_DATA_BUFFER_DONE_V2 = 0x05001004u;
    static constexpr Types::U32 WRITE_BUFFER_V2_BYTES = 44u;
    static constexpr Types::U32 WRITE_DONE_V2_BYTES = 32u;
    static constexpr Types::U32 WRITE_BUFFER_SIZE_OFFSET = 12u;
    static constexpr Types::U32 WRITE_METADATA_OFFSET = 28u;
    static constexpr Types::U32 PARAM_ID_MEDIA_FORMAT = 0x0800100Cu;
    static constexpr Types::U32 MEDIA_FMT_ID_PCM = 0x09001000u;
    static constexpr Types::U32 MEDIA_FORMAT_ID_WORD = 1u;
    static constexpr Types::U32 MEDIA_FORMAT_RATE_WORD = 3u;
    static constexpr Types::U32 MEDIA_FORMAT_BITS_WORD = 5u;
    static constexpr Types::U32 MEDIA_FORMAT_CHANNELS_WORD = 6u;
    static constexpr Types::U32 MEDIA_FORMAT_WORDS = 7u;
    static constexpr Types::U32 MODULE_PARAM_HEADER_WORDS = 4u;
    static constexpr Types::U32 DEFAULT_PCM_BYTES_PER_SECOND = 48000u * 2u * 2u;
    static constexpr Types::U32 PLAYBACK_ENDPOINTS = 16u;

    static constexpr Types::U32 MAX_PAYLOAD_BYTES = 512u;
    static constexpr Types::U32 MAX_PACKET_BYTES = HEADER_BYTES + MAX_PAYLOAD_BYTES;
    static constexpr Types::U32 REPLY_SLOTS = 64u;
    static constexpr Types::U64 REPLY_DELAY_NANOS = 0ull;

    struct Header
    {
        Types::U32 packetBytes;
        Types::U32 headerBytes;
        Types::U32 version;
        Types::U8 destinationDomain;
        Types::U8 sourceDomain;
        Types::U32 sourcePort;
        Types::U32 destinationPort;
        Types::U32 token;
        Types::U32 opcode;
    };

    Types::U32 HeaderWord(Types::U32 packetBytes);
    bool DecodeHeader(const Types::U8* packet, Types::U32 length, Header& header);
    bool Encode(Types::U32 sourcePort, Types::U32 destinationPort, Types::U32 token, Types::U32 opcode,
                const void* payload, Types::U32 payloadBytes, Types::U8* output, Types::U32 capacity,
                Types::U32& produced);

    Types::Status Initialise();
    void Shutdown();
    void Reset();
    void DropPending();
    bool IsInitialised();

    bool Handle(const Types::U8* packet, Types::U32 length, Types::U64 nowNanos);
    bool NextDue(Types::U64 nowNanos, Types::U8* output, Types::U32 capacity, Types::U32& length);

    Types::U32 RequestCount();
    Types::U32 ReplyCount();
    Types::U32 RejectedCount();
    Types::U32 LengthMismatchCount();
    Types::U32 UnhandledCount();
    Types::U32 GenericAckCount();
    Types::U32 WriteDoneCount();
    Types::U32 ShortPacketCount();
    Types::U32 PendingCount();
    Types::U32 OverflowCount();
    Types::U32 MemoryMapCount();
    Types::U32 LastUnhandledOpcode();
    Types::U32 LastHandle();

    static constexpr Types::U32 SNAPSHOT_ANNOUNCED_SLOTS = 16u;

    struct SavedReply
    {
        Types::U64 dueNanos;
        Types::U32 length;
        Types::U32 reserved;
        Types::U8 packet[MAX_PACKET_BYTES];
    };

    struct SavedState
    {
        Types::U32 replyHead;
        Types::U32 replyTail;
        Types::U32 requestCount;
        Types::U32 replyCount;
        Types::U32 rejectedCount;
        Types::U32 lengthMismatchCount;
        Types::U32 unhandledCount;
        Types::U32 genericAckCount;
        Types::U32 shortPacketCount;
        Types::U32 overflowCount;
        Types::U32 memoryMapCount;
        Types::U32 lastUnhandledOpcode;
        Types::U32 lastHandle;
        Types::U32 nextHandle;
        Types::U32 announcedCount;
        Types::U32 initialised;
        Types::U32 announcedOpcodes[SNAPSHOT_ANNOUNCED_SLOTS];
        SavedReply replies[REPLY_SLOTS];
    };

    void SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
