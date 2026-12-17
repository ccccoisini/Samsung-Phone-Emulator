#pragma once

#include "Types.hpp"

#include <vector>

namespace IrisCodec
{
    static constexpr Types::U32 HEADER_WORDS = 8u;
    static constexpr Types::U32 PACKET_WORDS = 8u;
    static constexpr Types::U32 BUFFER_WORDS = 16u;
    static constexpr Types::U32 MAX_SESSIONS = 16u;
    static constexpr Types::U32 MIN_OUTPUT_BUFFERS = 4u;
    static constexpr Types::U32 MAX_BITSTREAM_BYTES = 8u * 1024u * 1024u;
    static constexpr Types::U32 TRACE_METADATA_WORDS = 48u;
    static constexpr Types::U32 MAX_METADATA_BYTES = 4096u;
    static constexpr std::size_t MAX_PENDING_TAGS = 64u;
    static constexpr Types::U32 WORKER_POLL_MICROS = 2000u;

    static constexpr Types::U32 CMD_OPEN = 0x01000003u;
    static constexpr Types::U32 CMD_CLOSE = 0x01000004u;
    static constexpr Types::U32 CMD_START = 0x01000005u;
    static constexpr Types::U32 CMD_STOP = 0x01000006u;
    static constexpr Types::U32 CMD_DRAIN = 0x01000007u;
    static constexpr Types::U32 CMD_RESUME = 0x01000008u;
    static constexpr Types::U32 CMD_BUFFER = 0x01000009u;
    static constexpr Types::U32 CMD_DELIVERY_MODE = 0x0100000Au;
    static constexpr Types::U32 CMD_SUBSCRIBE_MODE = 0x0100000Bu;
    static constexpr Types::U32 CMD_SETTINGS_CHANGE = 0x0100000Cu;
    static constexpr Types::U32 CMD_PAUSE = 0x01000011u;
    static constexpr Types::U32 CMD_BEGIN = 0x01000000u;
    static constexpr Types::U32 CMD_END = 0x01FFFFFFu;

    static constexpr Types::U32 PROP_CODEC = 0x03000100u;
    static constexpr Types::U32 PROP_COLOR_FORMAT = 0x03000101u;
    static constexpr Types::U32 PROP_BITSTREAM_RESOLUTION = 0x03000103u;
    static constexpr Types::U32 PROP_CROP_OFFSETS = 0x03000105u;
    static constexpr Types::U32 PROP_PROFILE = 0x03000107u;
    static constexpr Types::U32 PROP_LEVEL = 0x03000108u;
    static constexpr Types::U32 PROP_CODED_FRAMES = 0x03000120u;
    static constexpr Types::U32 PROP_FW_MIN_OUTPUT_COUNT = 0x03000124u;
    static constexpr Types::U32 PROP_PIC_ORDER_CNT_TYPE = 0x03000128u;
    static constexpr Types::U32 PROP_SIGNAL_COLOR_INFO = 0x03000155u;
    static constexpr Types::U32 PROP_PICTURE_TYPE = 0x03000162u;
    static constexpr Types::U32 PROP_BEGIN = 0x03000000u;
    static constexpr Types::U32 PROP_END = 0x03FFFFFFu;

    static constexpr Types::U32 PORT_NONE = 0u;
    static constexpr Types::U32 PORT_BITSTREAM = 1u;
    static constexpr Types::U32 PORT_RAW = 2u;

    static constexpr Types::U32 PAYLOAD_NONE = 0u;
    static constexpr Types::U32 PAYLOAD_U32 = 1u;
    static constexpr Types::U32 PAYLOAD_STRUCTURE = 5u;
    static constexpr Types::U32 PAYLOAD_U32_ENUM = 9u;
    static constexpr Types::U32 PAYLOAD_32_PACKED = 10u;
    static constexpr Types::U32 PAYLOAD_64_PACKED = 11u;

    static constexpr Types::U32 BUFFER_BITSTREAM = 1u;
    static constexpr Types::U32 BUFFER_RAW = 2u;
    static constexpr Types::U32 BUFFER_METADATA = 3u;

    static constexpr Types::U32 HOST_FLAG_RESPONSE_REQUIRED = 0x1u;
    static constexpr Types::U32 HOST_FLAG_GET_PROPERTY = 0x8u;
    static constexpr Types::U32 FW_FLAG_SUCCESS = 0x1u;
    static constexpr Types::U32 FW_FLAG_INFORMATION = 0x2u;

    static constexpr Types::U32 BUF_HOST_FLAG_RELEASE = 0x1u;
    static constexpr Types::U32 BUF_HOST_FLAG_CODEC_CONFIG = 0x100u;
    static constexpr Types::U32 BUF_FW_FLAG_RELEASE_DONE = 0x1u;
    static constexpr Types::U32 BUF_FW_FLAG_CODEC_CONFIG = 0x100u;
    static constexpr Types::U32 BUF_FW_FLAG_LAST = 0x10000000u;

    static constexpr Types::U32 CODEC_AVC = 1u;
    static constexpr Types::U32 CODEC_HEVC = 3u;
    static constexpr Types::U32 CODEC_VP9 = 5u;
    static constexpr Types::U32 CODEC_AV1 = 7u;

    static constexpr Types::U32 COLOR_FORMAT_NV12 = 1u;
    static constexpr Types::U32 COLOR_FORMAT_NV12_UBWC = 2u;
    static constexpr Types::U32 UBWC_STRIDE_ALIGNMENT = 128u;
    static constexpr Types::U32 UBWC_SCANLINE_ALIGNMENT = 32u;
    static constexpr Types::U32 UBWC_PLANE_ALIGNMENT = 4096u;

    static constexpr Types::U32 PICTURE_IDR = 0x1u;
    static constexpr Types::U32 PICTURE_P = 0x2u;

    using ReadFunction = bool (*)(Types::U64 deviceAddress, Types::U8* destination, Types::U64 bytes);
    using WriteFunction = bool (*)(Types::U64 deviceAddress, const Types::U8* source, Types::U64 bytes);

    struct Buffer
    {
        Types::U32 type;
        Types::U32 index;
        Types::U64 address;
        Types::U32 addressOffset;
        Types::U32 size;
        Types::U32 dataOffset;
        Types::U32 dataSize;
        Types::U64 timestamp;
        Types::U32 flags;
    };

    void Configure(ReadFunction read, WriteFunction write, ReadFunction pixelRead, WriteFunction pixelWrite);
    void SetTrace(bool enabled);
    void Reset();
    void HandlePacket(Types::U32 sessionId, const Types::U32* packet, Types::U32 words);
    void Poll();
    bool TakeMessage(std::vector<Types::U32>& message);
    bool Busy();
    void StartWorker(void (*notifier)());
    void StopWorker();
    void Drain();
    bool WorkerActive();
}
