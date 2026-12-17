#include "Video.hpp"

#include "Gic.hpp"
#include "Log.hpp"
#include "Memory.hpp"
#include "Mmio.hpp"
#include "Smmu.hpp"
#include "SocMap.hpp"

#include "IrisCodec.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <vector>

static constexpr Types::U64 REGISTER_WORDS = SocMap::IRIS3_SIZE / 4ull;

static_assert(SocMap::EVA_SIZE == SocMap::IRIS3_SIZE, "the eva and iris3 register windows share one register file size");

enum class Protocol
{
    Iris,
    Eva
};

struct Profile
{
    const char* name;
    Types::U64 base;
    Types::U64 size;
    std::int32_t irq;
    Types::U32 streamId;
    Protocol protocol;
    Types::U64 idleStatusOffset;
    Types::U32 idleStatusCount;
    Types::U32 nocResetAckMask;
    Types::U64 aonLpiControl;
    Types::U64 aonLpiStatus;
};

struct Engine
{
    const Profile* profile;

    Types::U32 registerFile[REGISTER_WORDS];

    Irq::Line interruptLine;

    bool interruptAsserted;
    bool firmwareBooted;
    bool doorbellEnabled;

    Types::U64 queueTableAddress;
    Types::U64 ucRegionAddress;
    Types::U32 ucRegionSize;
    Types::U64 sfrAddress;

    Types::U32 commandHeadersSeen;
    Types::U32 systemInitAcks;
    Types::U32 sessionAcks;
    Types::U32 messagesPosted;
    Types::U32 messagesDropped;
    Types::U32 unreachableAccesses;
    Types::U32 translatedAccesses;
    Types::U32 replyHeaderId;
};

enum class Step
{
    Advanced,
    Resync,
    Failed
};

static const Profile PROFILES[Video::REGION_COUNT] =
{
    { "iris3", SocMap::IRIS3_BASE, SocMap::IRIS3_SIZE, SocMap::IRIS3_IRQ, Video::NON_SECURE_STREAM_ID, Protocol::Iris,
      Video::VCODEC_SS_IDLE_STATUS0, Video::VCODEC_SS_IDLE_STATUS_COUNT, Video::NOC_RESET_ACK_MASK,
      Video::AON_WRAPPER_MVP_NOC_LPI_CONTROL, Video::AON_WRAPPER_MVP_NOC_LPI_STATUS },
    { "eva", SocMap::EVA_BASE, SocMap::EVA_SIZE, SocMap::EVA_IRQ, Video::EVA_NON_SECURE_STREAM_ID, Protocol::Eva,
      Video::EVA_CORE_IDLE_STATUS, Video::EVA_CORE_IDLE_STATUS_COUNT, Video::EVA_NOC_RESET_ACK_MASK,
      Video::EVA_AON_NOC_LPI_CONTROL, Video::EVA_AON_NOC_LPI_STATUS },
};

static Engine engines[Video::REGION_COUNT];
static std::deque<std::vector<Types::U32>> pendingMessages;

static bool registered;

static Engine& Iris()
{
    return engines[Video::IRIS_REGION];
}

static Engine& Eva()
{
    return engines[Video::EVA_REGION];
}

static Types::U64 AccessWidth(Types::AccessSize size)
{
    const Types::U64 width = static_cast<Types::U64>(size);

    return width > 8ull ? 8ull : width;
}

static Types::U64 MaskToWidth(Types::U64 value, Types::U64 width)
{
    if (width >= 8ull) return value;

    return value & ((1ull << (width * 8ull)) - 1ull);
}

static void SetInterrupt(Engine& engine, bool level)
{
    engine.interruptAsserted = level;

    if (engine.interruptLine == Irq::INVALID_LINE) return;

    Irq::SetLevel(engine.interruptLine, level);
}

static bool DeviceWordAddress(Engine& engine, Types::U64 address, Types::U64& physical)
{
    physical = 0;

    Types::GuestPhys first = 0;
    const Smmu::Mapping mapping = Smmu::TranslateStream(engine.profile->streamId, address, first);

    if (mapping == Smmu::Mapping::Faulted) return false;

    if (mapping == Smmu::Mapping::NotAttached)
    {
        physical = address;

        return true;
    }

    Types::GuestPhys last = 0;

    if (Smmu::TranslateStream(engine.profile->streamId, address + 3ull, last) != Smmu::Mapping::Translated) return false;
    if (last != first + 3ull) return false;

    ++engine.translatedAccesses;

    physical = first;

    return true;
}

static bool ReadDeviceWord(Engine& engine, Types::U64 address, Types::U32& value)
{
    value = 0;

    Types::U64 physical = 0;

    if (!DeviceWordAddress(engine, address, physical))
    {
        ++engine.unreachableAccesses;

        return false;
    }

    if (!Memory::IsRam(physical) || !Memory::IsRam(physical + 3ull))
    {
        ++engine.unreachableAccesses;

        return false;
    }

    Types::Status status = Types::Status::Ok;
    const Types::U64 word = Memory::ReadPhys(physical, Types::AccessSize::Word, status);

    if (!Types::IsOk(status))
    {
        ++engine.unreachableAccesses;

        return false;
    }

    value = static_cast<Types::U32>(word);

    return true;
}

static bool WriteDeviceWord(Engine& engine, Types::U64 address, Types::U32 value)
{
    Types::U64 physical = 0;

    if (!DeviceWordAddress(engine, address, physical))
    {
        ++engine.unreachableAccesses;

        return false;
    }

    if (!Memory::IsRam(physical) || !Memory::IsRam(physical + 3ull))
    {
        ++engine.unreachableAccesses;

        return false;
    }

    Types::Status status = Types::Status::Ok;
    Memory::WritePhys(physical, value, Types::AccessSize::Word, status);

    if (!Types::IsOk(status))
    {
        ++engine.unreachableAccesses;

        return false;
    }

    return true;
}

static bool QueueHeaderAddress(Engine& engine, Types::U32 queue, Types::U64& address)
{
    address = 0;

    if (engine.queueTableAddress == 0ull) return false;
    if (queue >= Video::QUEUE_COUNT) return false;

    Types::U32 headerOffset = 0;
    Types::U32 headerSize = 0;

    if (!ReadDeviceWord(engine, engine.queueTableAddress + Video::QTBL_WORD_QHDR0_OFFSET * 4ull, headerOffset)) return false;
    if (!ReadDeviceWord(engine, engine.queueTableAddress + Video::QTBL_WORD_QHDR_SIZE * 4ull, headerSize)) return false;

    if (headerSize != Video::QUEUE_HEADER_BYTES) return false;
    if (headerOffset != Video::QUEUE_TABLE_HEADER_BYTES) return false;

    address = engine.queueTableAddress + headerOffset + static_cast<Types::U64>(queue) * headerSize;

    return true;
}

static bool ReadQueueField(Engine& engine, Types::U64 headerAddress, Types::U32 word, Types::U32& value)
{
    return ReadDeviceWord(engine, headerAddress + static_cast<Types::U64>(word) * 4ull, value);
}

static bool WriteQueueField(Engine& engine, Types::U64 headerAddress, Types::U32 word, Types::U32 value)
{
    return WriteDeviceWord(engine, headerAddress + static_cast<Types::U64>(word) * 4ull, value);
}

static bool ReadCommandWord(Engine& engine, Types::U32 payloadBase, Types::U32 queueWords, Types::U32 index,
                            Types::U32& value)
{
    return ReadDeviceWord(engine, payloadBase + static_cast<Types::U64>(index % queueWords) * 4ull, value);
}

static bool PostMessage(Engine& engine, const Types::U32* message, Types::U32 words)
{
    Types::U64 headerAddress = 0;

    if (!QueueHeaderAddress(engine, Video::QUEUE_MSG, headerAddress)) return false;

    Types::U32 payloadBase = 0;
    Types::U32 queueWords = 0;
    Types::U32 readIndex = 0;
    Types::U32 writeIndex = 0;

    if (!ReadQueueField(engine, headerAddress, Video::QHDR_WORD_START_ADDR, payloadBase)) return false;
    if (!ReadQueueField(engine, headerAddress, Video::QHDR_WORD_Q_SIZE, queueWords)) return false;
    if (!ReadQueueField(engine, headerAddress, Video::QHDR_WORD_READ_IDX, readIndex)) return false;
    if (!ReadQueueField(engine, headerAddress, Video::QHDR_WORD_WRITE_IDX, writeIndex)) return false;

    if (queueWords == 0u || readIndex >= queueWords || writeIndex >= queueWords) return false;

    const Types::U32 emptyWords = writeIndex >= readIndex ? queueWords - (writeIndex - readIndex)
                                                          : readIndex - writeIndex;

    if (emptyWords <= words)
    {
        ++engine.messagesDropped;

        LOG_WARN(Log::Category::Device, "video: %s message queue full, dropping %u words", engine.profile->name, words);

        return false;
    }

    for (Types::U32 index = 0; index < words; ++index)
    {
        const Types::U64 slot = static_cast<Types::U64>((writeIndex + index) % queueWords);

        if (!WriteDeviceWord(engine, payloadBase + slot * 4ull, message[index])) return false;
    }

    if (!WriteQueueField(engine, headerAddress, Video::QHDR_WORD_WRITE_IDX, (writeIndex + words) % queueWords)) return false;

    WriteQueueField(engine, headerAddress, Video::QHDR_WORD_RX_REQ, 0u);

    ++engine.messagesPosted;

    SetInterrupt(engine, true);

    return true;
}

static void Reply(Engine& engine, Types::U32 sessionId, Types::U32 type, Types::U32 packetId)
{
    Types::U32 message[Video::REPLY_WORDS] = { 0 };

    message[Video::HFI_HEADER_WORD_SIZE] = Video::REPLY_WORDS * 4u;
    message[Video::HFI_HEADER_WORD_SESSION_ID] = sessionId;
    message[Video::HFI_HEADER_WORD_HEADER_ID] = ++engine.replyHeaderId;
    message[Video::HFI_HEADER_WORD_NUM_PACKETS] = 1u;

    message[Video::HFI_HEADER_WORDS + Video::HFI_PACKET_WORD_SIZE] = Video::HFI_PACKET_WORDS * 4u;
    message[Video::HFI_HEADER_WORDS + Video::HFI_PACKET_WORD_TYPE] = type;
    message[Video::HFI_HEADER_WORDS + Video::HFI_PACKET_WORD_FLAGS] = Video::HFI_FW_FLAGS_SUCCESS;
    message[Video::HFI_HEADER_WORDS + Video::HFI_PACKET_WORD_PACKET_ID] = packetId;

    PostMessage(engine, message, Video::REPLY_WORDS);
}

static void ReplyEva(Engine& engine, Types::U32 type, Types::U32 sessionId, Types::U32 words)
{
    Types::U32 message[Video::EVA_SESSION_INIT_DONE_WORDS] = { 0 };

    message[Video::EVA_PACKET_WORD_SIZE] = words * 4u;
    message[Video::EVA_PACKET_WORD_TYPE] = type;
    message[Video::EVA_PACKET_WORD_SESSION_ID] = sessionId;

    PostMessage(engine, message, words);
}

static bool TracePackets()
{
    static const bool trace = std::getenv(Video::TRACE_ENV) != nullptr;

    return trace;
}

static void TracePacket(Engine& engine, Types::U32 payloadBase, Types::U32 queueWords, Types::U32 packetBase, Types::U32 sessionId,
                        Types::U32 packetBytes)
{
    Types::U32 words[Video::TRACE_WORDS] = { 0 };
    const Types::U32 count = std::min(Video::TRACE_WORDS, (packetBytes + 3u) / 4u);
    char text[Video::TRACE_WORDS * 9 + 1] = { 0 };

    for (Types::U32 index = 0; index < count; ++index)
    {
        ReadCommandWord(engine, payloadBase, queueWords, packetBase + index, words[index]);
        std::snprintf(text + index * 9, 10, " %08x", words[index]);
    }

    LOG_INFO(Log::Category::Device, "video: trace session 0x%x bytes %u:%s", sessionId, packetBytes, text);
}


static void TraceReply(const std::vector<Types::U32>& message)
{
    char text[Video::TRACE_WORDS * 9 + 1] = { 0 };
    const Types::U32 count = std::min(Video::TRACE_WORDS, static_cast<Types::U32>(message.size()));

    for (Types::U32 index = 0; index < count; ++index) std::snprintf(text + index * 9, 10, " %08x", message[index]);

    LOG_INFO(Log::Category::Device, "video: trace reply %zu words:%s", message.size(), text);
}

static void FlushCodecMessages(Engine& engine)
{
    std::vector<Types::U32> message;

    while (IrisCodec::TakeMessage(message)) pendingMessages.push_back(std::move(message));

    while (!pendingMessages.empty())
    {
        const std::vector<Types::U32>& front = pendingMessages.front();

        if (!PostMessage(engine, front.data(), static_cast<Types::U32>(front.size())))
        {
            if (TracePackets()) LOG_INFO(Log::Category::Device, "video: trace reply of %zu words is waiting for queue room", front.size());

            return;
        }

        if (TracePackets()) TraceReply(front);

        pendingMessages.pop_front();
    }
}

static bool TranslateDeviceRange(Types::U32 stream, Types::U64 address, Types::U64 bytes, Types::GuestPhys& physical)
{
    Types::GuestPhys first = 0;
    const Smmu::Mapping mapping = Smmu::TranslateStream(stream, address, first);

    if (mapping == Smmu::Mapping::NotAttached)
    {
        physical = address;
        return Memory::IsRam(address) && Memory::IsRam(address + bytes - 1);
    }

    if (mapping != Smmu::Mapping::Translated) return false;

    physical = first;

    return Memory::IsRam(first) && Memory::IsRam(first + bytes - 1);
}

static bool StreamRead(Types::U32 stream, Types::U64 address, Types::U8* destination, Types::U64 bytes)
{
    Types::U64 done = 0;

    while (done < bytes)
    {
        const Types::U64 chunk = std::min(bytes - done, Video::DEVICE_PAGE_BYTES - ((address + done) & (Video::DEVICE_PAGE_BYTES - 1)));
        Types::GuestPhys physical = 0;

        if (!TranslateDeviceRange(stream, address + done, chunk, physical)) return false;
        if (!Types::IsOk(Memory::ReadBlock(physical, destination + done, chunk))) return false;

        done += chunk;
    }

    return true;
}

static bool StreamWrite(Types::U32 stream, Types::U64 address, const Types::U8* source, Types::U64 bytes)
{
    Types::U64 done = 0;

    while (done < bytes)
    {
        const Types::U64 chunk = std::min(bytes - done, Video::DEVICE_PAGE_BYTES - ((address + done) & (Video::DEVICE_PAGE_BYTES - 1)));
        Types::GuestPhys physical = 0;

        if (!TranslateDeviceRange(stream, address + done, chunk, physical)) return false;
        if (!Types::IsOk(Memory::WriteBlock(physical, source + done, chunk))) return false;

        done += chunk;
    }

    return true;
}

static bool CodecRead(Types::U64 address, Types::U8* destination, Types::U64 bytes)
{
    return StreamRead(Video::NON_SECURE_STREAM_ID, address, destination, bytes);
}

static bool CodecWrite(Types::U64 address, const Types::U8* source, Types::U64 bytes)
{
    return StreamWrite(Video::NON_SECURE_STREAM_ID, address, source, bytes);
}

static bool CodecPixelRead(Types::U64 address, Types::U8* destination, Types::U64 bytes)
{
    return StreamRead(Video::NON_SECURE_PIXEL_STREAM_ID, address, destination, bytes);
}

static bool CodecPixelWrite(Types::U64 address, const Types::U8* source, Types::U64 bytes)
{
    return StreamWrite(Video::NON_SECURE_PIXEL_STREAM_ID, address, source, bytes);
}

static Step ServiceIrisCommand(Engine& engine, Types::U32 payloadBase, Types::U32 queueWords, Types::U32& readIndex)
{
    Types::U32 headerBytes = 0;

    if (!ReadCommandWord(engine, payloadBase, queueWords, readIndex, headerBytes)) return Step::Failed;

    const Types::U32 headerWords = (headerBytes + 3u) / 4u;

    if (headerWords < Video::HFI_HEADER_WORDS || headerWords > queueWords)
    {
        LOG_WARN(Log::Category::Device, "video: command header size %u is out of range, resyncing", headerBytes);

        return Step::Resync;
    }

    Types::U32 sessionId = 0;
    Types::U32 packetCount = 0;

    if (!ReadCommandWord(engine, payloadBase, queueWords, readIndex + Video::HFI_HEADER_WORD_SESSION_ID, sessionId))
    {
        return Step::Failed;
    }

    if (!ReadCommandWord(engine, payloadBase, queueWords, readIndex + Video::HFI_HEADER_WORD_NUM_PACKETS, packetCount))
    {
        return Step::Failed;
    }

    ++engine.commandHeadersSeen;

    if (packetCount > Video::MAX_PACKETS_PER_HEADER) packetCount = Video::MAX_PACKETS_PER_HEADER;

    Types::U32 offsetWords = Video::HFI_HEADER_WORDS;

    for (Types::U32 packet = 0; packet < packetCount && offsetWords < headerWords; ++packet)
    {
        const Types::U32 packetBase = readIndex + offsetWords;

        Types::U32 packetBytes = 0;
        Types::U32 type = 0;
        Types::U32 packetId = 0;

        if (!ReadCommandWord(engine, payloadBase, queueWords, packetBase + Video::HFI_PACKET_WORD_SIZE, packetBytes))
        {
            return Step::Failed;
        }

        if (!ReadCommandWord(engine, payloadBase, queueWords, packetBase + Video::HFI_PACKET_WORD_TYPE, type))
        {
            return Step::Failed;
        }

        if (!ReadCommandWord(engine, payloadBase, queueWords, packetBase + Video::HFI_PACKET_WORD_PACKET_ID, packetId))
        {
            return Step::Failed;
        }

        if (packetBytes < Video::HFI_PACKET_WORDS * 4u) break;

        if (TracePackets()) TracePacket(engine, payloadBase, queueWords, packetBase, sessionId, packetBytes);

        if (sessionId == 0u && type == Video::HFI_CMD_INIT)
        {
            ++engine.systemInitAcks;

            LOG_INFO(Log::Category::Device, "video: system init id=%u acknowledged", packetId);

            if (engine.profile->protocol == Protocol::Iris) IrisCodec::Reset();

            Reply(engine, 0u, type, packetId);
        }
        else if (sessionId != 0u || type == Video::HFI_CMD_OPEN)
        {
            ++engine.sessionAcks;

            const Types::U32 packetWords = std::min((packetBytes + 3u) / 4u, Video::MAX_PACKET_WORDS);
            Types::U32 words[Video::MAX_PACKET_WORDS] = { 0 };

            for (Types::U32 index = 0; index < packetWords; ++index)
            {
                if (!ReadCommandWord(engine, payloadBase, queueWords, packetBase + index, words[index])) return Step::Failed;
            }

            IrisCodec::HandlePacket(sessionId, words, packetWords);
        }

        offsetWords += (packetBytes + 3u) / 4u;
    }

    readIndex = (readIndex + headerWords) % queueWords;

    FlushCodecMessages(engine);

    return Step::Advanced;
}

static Step ServiceEvaCommand(Engine& engine, Types::U32 payloadBase, Types::U32 queueWords, Types::U32& readIndex)
{
    Types::U32 packetBytes = 0;
    Types::U32 type = 0;
    Types::U32 sessionId = 0;

    if (!ReadCommandWord(engine, payloadBase, queueWords, readIndex + Video::EVA_PACKET_WORD_SIZE, packetBytes))
    {
        return Step::Failed;
    }

    const Types::U32 packetWords = (packetBytes + 3u) / 4u;

    if (packetWords < Video::EVA_PACKET_MIN_WORDS || packetWords > queueWords)
    {
        LOG_WARN(Log::Category::Device, "video: eva packet size %u is out of range, resyncing", packetBytes);

        return Step::Resync;
    }

    if (!ReadCommandWord(engine, payloadBase, queueWords, readIndex + Video::EVA_PACKET_WORD_TYPE, type))
    {
        return Step::Failed;
    }

    if (packetWords > Video::EVA_PACKET_WORD_SESSION_ID &&
        !ReadCommandWord(engine, payloadBase, queueWords, readIndex + Video::EVA_PACKET_WORD_SESSION_ID, sessionId))
    {
        return Step::Failed;
    }

    ++engine.commandHeadersSeen;

    switch (type)
    {
        case Video::EVA_CMD_SYS_INIT:
            ++engine.systemInitAcks;

            LOG_INFO(Log::Category::Device, "video: eva system init acknowledged");

            ReplyEva(engine, Video::EVA_MSG_SYS_INIT_DONE, 0u, Video::EVA_SYS_INIT_DONE_WORDS);

            break;

        case Video::EVA_CMD_SESSION_INIT:
            ++engine.sessionAcks;

            LOG_INFO(Log::Category::Device, "video: eva session 0x%x opened", sessionId);

            ReplyEva(engine, Video::EVA_MSG_SESSION_INIT_DONE, sessionId, Video::EVA_SESSION_INIT_DONE_WORDS);

            break;

        case Video::EVA_CMD_SESSION_END:
            ++engine.sessionAcks;

            LOG_INFO(Log::Category::Device, "video: eva session 0x%x closed", sessionId);

            ReplyEva(engine, Video::EVA_MSG_SESSION_END_DONE, sessionId, Video::EVA_SESSION_DONE_WORDS);

            break;

        case Video::EVA_CMD_SESSION_ABORT:
            ++engine.sessionAcks;

            LOG_INFO(Log::Category::Device, "video: eva session 0x%x aborted", sessionId);

            ReplyEva(engine, Video::EVA_MSG_SESSION_ABORT_DONE, sessionId, Video::EVA_SESSION_DONE_WORDS);

            break;

        default:
            break;
    }

    readIndex = (readIndex + packetWords) % queueWords;

    return Step::Advanced;
}

static void ServiceCommandQueue(Engine& engine)
{
    Types::U64 headerAddress = 0;

    if (!QueueHeaderAddress(engine, Video::QUEUE_CMD, headerAddress)) return;

    Types::U32 payloadBase = 0;
    Types::U32 queueWords = 0;
    Types::U32 readIndex = 0;
    Types::U32 writeIndex = 0;

    if (!ReadQueueField(engine, headerAddress, Video::QHDR_WORD_START_ADDR, payloadBase)) return;
    if (!ReadQueueField(engine, headerAddress, Video::QHDR_WORD_Q_SIZE, queueWords)) return;
    if (!ReadQueueField(engine, headerAddress, Video::QHDR_WORD_READ_IDX, readIndex)) return;
    if (!ReadQueueField(engine, headerAddress, Video::QHDR_WORD_WRITE_IDX, writeIndex)) return;

    if (queueWords == 0u || readIndex >= queueWords || writeIndex >= queueWords) return;

    while (readIndex != writeIndex)
    {
        const Step step = engine.profile->protocol == Protocol::Eva
                              ? ServiceEvaCommand(engine, payloadBase, queueWords, readIndex)
                              : ServiceIrisCommand(engine, payloadBase, queueWords, readIndex);

        if (step == Step::Failed) return;

        if (step == Step::Resync)
        {
            readIndex = writeIndex;

            break;
        }
    }

    WriteQueueField(engine, headerAddress, Video::QHDR_WORD_READ_IDX, readIndex);
}

static Types::U64 RegisterRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    const Engine& engine = *static_cast<const Engine*>(context);
    const Profile& profile = *engine.profile;
    const Types::U64 index = offset / 4ull;

    status = Types::Status::Ok;

    if (index >= REGISTER_WORDS) return 0;

    const Types::U64 width = AccessWidth(size);

    if (offset == Video::CPU_CS_CTRL_STATUS)
    {
        return MaskToWidth(Video::CTRL_STATUS_BOOTED | Video::CTRL_STATUS_PC_READY, width);
    }

    if (offset == Video::WRAPPER_INTR_STATUS)
    {
        return MaskToWidth(engine.interruptAsserted ? Video::INTR_STATUS_A2H : 0u, width);
    }

    if (offset == Video::WRAPPER_TZ_CPU_STATUS)
    {
        return MaskToWidth(Video::TZ_CPU_STATUS_WFI, width);
    }

    if (offset >= profile.idleStatusOffset &&
        offset < profile.idleStatusOffset + profile.idleStatusCount * 4ull &&
        (offset & 3ull) == 0ull)
    {
        return MaskToWidth(Video::VCODEC_SS_IDLE_BIT, width);
    }

    if (offset == Video::AON_WRAPPER_MVP_NOC_RESET_ACK)
    {
        return MaskToWidth(engine.registerFile[Video::AON_WRAPPER_MVP_NOC_RESET_REQ / 4ull] & profile.nocResetAckMask,
                           width);
    }

    if (offset == profile.aonLpiStatus)
    {
        return MaskToWidth(engine.registerFile[profile.aonLpiControl / 4ull] & Video::LPI_STATUS_MASK, width);
    }

    if (offset == Video::WRAPPER_IRIS_CPU_NOC_LPI_STATUS)
    {
        return MaskToWidth(engine.registerFile[Video::WRAPPER_IRIS_CPU_NOC_LPI_CONTROL / 4ull] & Video::LPI_STATUS_MASK,
                           width);
    }

    if (offset == Video::WRAPPER_DEBUG_BRIDGE_LPI_STATUS)
    {
        return MaskToWidth(engine.registerFile[Video::WRAPPER_DEBUG_BRIDGE_LPI_CONTROL / 4ull], width);
    }

    if (offset == Video::CPU_CS_AHB_BRIDGE_SYNC_RESET_STATUS)
    {
        return MaskToWidth(engine.registerFile[Video::CPU_CS_AHB_BRIDGE_SYNC_RESET / 4ull], width);
    }

    return MaskToWidth(engine.registerFile[index], width);
}

static void RegisterWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size,
                          Types::Status& status)
{
    Engine& engine = *static_cast<Engine*>(context);
    const Types::U64 index = offset / 4ull;
    const Types::U32 word = static_cast<Types::U32>(value);

    status = Types::Status::Ok;

    if (index >= REGISTER_WORDS) return;

    engine.registerFile[index] = word;

    if (offset == Video::CPU_CS_CTRL_INIT)
    {
        if ((word & Video::CTRL_INIT_TRIGGER) != 0u) engine.firmwareBooted = true;

        return;
    }

    if (offset == Video::CPU_CS_QTBL_ADDR)
    {
        engine.queueTableAddress = word;

        LOG_INFO(Log::Category::Device, "video: %s queue table at device address 0x%llx", engine.profile->name,
                 static_cast<unsigned long long>(engine.queueTableAddress));

        return;
    }

    if (offset == Video::CPU_CS_UC_REGION_ADDR)
    {
        engine.ucRegionAddress = word;

        return;
    }

    if (offset == Video::CPU_CS_UC_REGION_SIZE)
    {
        engine.ucRegionSize = word;

        return;
    }

    if (offset == Video::CPU_CS_SFR_ADDR)
    {
        engine.sfrAddress = word;

        return;
    }

    if (offset == Video::CPU_CS_H2XSOFTINTEN)
    {
        engine.doorbellEnabled = (word & 1u) != 0u;

        return;
    }

    if (offset == Video::CPU_IC_SOFTINT)
    {
        if ((word & Video::SOFTINT_H2A) == 0u) return;

        if (!engine.doorbellEnabled)
        {
            LOG_WARN(Log::Category::Device, "video: %s host doorbell rang before the interrupt enable was set",
                     engine.profile->name);
        }

        ServiceCommandQueue(engine);

        return;
    }

    if (offset == Video::CPU_CS_A2HSOFTINTCLR)
    {
        SetInterrupt(engine, false);

        return;
    }
}

static void ResetEngine(Engine& engine)
{
    for (Types::U64 index = 0; index < REGISTER_WORDS; ++index)
    {
        engine.registerFile[index] = 0;
    }

    engine.registerFile[Video::WRAPPER_INTR_MASK / 4ull] = Video::INTR_MASK_RESET_VALUE;

    engine.interruptAsserted = false;
    engine.firmwareBooted = false;
    engine.doorbellEnabled = false;

    engine.queueTableAddress = 0;
    engine.ucRegionAddress = 0;
    engine.ucRegionSize = 0;
    engine.sfrAddress = 0;

    engine.commandHeadersSeen = 0;
    engine.systemInitAcks = 0;
    engine.sessionAcks = 0;
    engine.messagesPosted = 0;
    engine.messagesDropped = 0;
    engine.unreachableAccesses = 0;
    engine.translatedAccesses = 0;
    engine.replyHeaderId = 0;
}

static Types::Status RegisterEngine(Engine& engine)
{
    const Profile& profile = *engine.profile;

    engine.interruptLine = Irq::Allocate(Gic::SPI_BASE + static_cast<Types::U32>(profile.irq), profile.name);

    if (engine.interruptLine == Irq::INVALID_LINE)
    {
        LOG_WARN(Log::Category::Device, "video: no interrupt line available for %s", profile.name);
    }

    Mmio::Region region;
    region.base = profile.base;
    region.size = profile.size;
    region.read = RegisterRead;
    region.write = RegisterWrite;
    region.context = &engine;
    region.name = profile.name;

    const Types::Status status = Mmio::Register(region);
    if (!Types::IsOk(status)) return status;

    LOG_INFO(Log::Category::Device, "video: %s registered at 0x%llx+0x%llx on spi %d", profile.name,
             static_cast<unsigned long long>(profile.base), static_cast<unsigned long long>(profile.size),
             static_cast<int>(profile.irq));

    return Types::Status::Ok;
}

void Video::Poll()
{
    if (!registered) return;

    IrisCodec::Poll();
    FlushCodecMessages(Iris());
}

void Video::StartWorker(void (*notifier)())
{
    IrisCodec::StartWorker(notifier);
}

void Video::StopWorker()
{
    IrisCodec::StopWorker();
}

Types::Status Video::RegisterAll()
{
    if (registered) return Types::Status::Ok;

    IrisCodec::Configure(CodecRead, CodecWrite, CodecPixelRead, CodecPixelWrite);
    IrisCodec::SetTrace(TracePackets());
    IrisCodec::Reset();
    pendingMessages.clear();

    for (Types::U32 index = 0; index < Video::REGION_COUNT; ++index)
    {
        Engine& engine = engines[index];

        engine.profile = &PROFILES[index];
        engine.interruptLine = Irq::INVALID_LINE;

        ResetEngine(engine);
    }

    for (Types::U32 index = 0; index < Video::REGION_COUNT; ++index)
    {
        const Types::Status status = RegisterEngine(engines[index]);
        if (!Types::IsOk(status)) return status;
    }

    registered = true;

    return Types::Status::Ok;
}

void Video::Shutdown()
{
    IrisCodec::Reset();
    pendingMessages.clear();

    for (Types::U32 index = 0; index < Video::REGION_COUNT; ++index)
    {
        Engine& engine = engines[index];

        if (engine.interruptLine != Irq::INVALID_LINE) Irq::SetLevel(engine.interruptLine, false);

        ResetEngine(engine);

        engine.interruptLine = Irq::INVALID_LINE;
    }

    registered = false;
}

bool Video::IsRegistered()
{
    return registered;
}

Types::U32 Video::RegionCount()
{
    return registered ? Video::REGION_COUNT : 0u;
}

const char* Video::RegionName(Types::U32 index)
{
    if (index >= Video::RegionCount()) return "";

    return PROFILES[index].name;
}

bool Video::RegionExtent(Types::U32 index, Types::GuestPhys& base, Types::U64& size)
{
    if (index >= Video::RegionCount()) return false;

    base = PROFILES[index].base;
    size = PROFILES[index].size;

    return true;
}

Irq::Line Video::InterruptLine()
{
    return Iris().interruptLine;
}

bool Video::InterruptAsserted()
{
    return Iris().interruptAsserted;
}

bool Video::FirmwareBooted()
{
    return Iris().firmwareBooted;
}

bool Video::DoorbellEnabled()
{
    return Iris().doorbellEnabled;
}

Types::U64 Video::QueueTableAddress()
{
    return Iris().queueTableAddress;
}

Types::U64 Video::UcRegionAddress()
{
    return Iris().ucRegionAddress;
}

Types::U32 Video::UcRegionSize()
{
    return Iris().ucRegionSize;
}

Types::U64 Video::SfrAddress()
{
    return Iris().sfrAddress;
}

Types::U32 Video::CommandHeadersSeen()
{
    return Iris().commandHeadersSeen;
}

Types::U32 Video::SystemInitAcks()
{
    return Iris().systemInitAcks;
}

Types::U32 Video::SessionAcks()
{
    return Iris().sessionAcks;
}

Types::U32 Video::MessagesPosted()
{
    return Iris().messagesPosted;
}

Types::U32 Video::MessagesDropped()
{
    return Iris().messagesDropped;
}

Types::U32 Video::UnreachableAccesses()
{
    return Iris().unreachableAccesses;
}

Types::U32 Video::TranslatedAccesses()
{
    return Iris().translatedAccesses;
}

Irq::Line Video::EvaInterruptLine()
{
    return Eva().interruptLine;
}

bool Video::EvaInterruptAsserted()
{
    return Eva().interruptAsserted;
}

bool Video::EvaFirmwareBooted()
{
    return Eva().firmwareBooted;
}

Types::U64 Video::EvaQueueTableAddress()
{
    return Eva().queueTableAddress;
}

Types::U32 Video::EvaSystemInitAcks()
{
    return Eva().systemInitAcks;
}

Types::U32 Video::EvaSessionAcks()
{
    return Eva().sessionAcks;
}

Types::U32 Video::EvaMessagesPosted()
{
    return Eva().messagesPosted;
}

static_assert(Video::SNAPSHOT_REGISTER_WORDS == REGISTER_WORDS,
    "Video::EngineState mirrors a whole register window, so a change to SocMap::IRIS3_SIZE must bump the Video "
    "snapshot module version and this constant together");

static void SaveEngine(const Engine& engine, Video::EngineState& saved)
{
    saved.queueTableAddress = engine.queueTableAddress;
    saved.ucRegionAddress = engine.ucRegionAddress;
    saved.sfrAddress = engine.sfrAddress;
    saved.ucRegionSize = engine.ucRegionSize;
    saved.interruptAsserted = engine.interruptAsserted ? 1u : 0u;
    saved.firmwareBooted = engine.firmwareBooted ? 1u : 0u;
    saved.doorbellEnabled = engine.doorbellEnabled ? 1u : 0u;
    saved.commandHeadersSeen = engine.commandHeadersSeen;
    saved.systemInitAcks = engine.systemInitAcks;
    saved.sessionAcks = engine.sessionAcks;
    saved.messagesPosted = engine.messagesPosted;
    saved.messagesDropped = engine.messagesDropped;
    saved.unreachableAccesses = engine.unreachableAccesses;
    saved.replyHeaderId = engine.replyHeaderId;
    saved.translatedAccesses = engine.translatedAccesses;

    for (Types::U64 index = 0; index < REGISTER_WORDS; ++index) saved.registerFile[index] = engine.registerFile[index];
}

static bool RestoreEngine(Engine& engine, const Video::EngineState& saved)
{
    engine.queueTableAddress = saved.queueTableAddress;
    engine.ucRegionAddress = saved.ucRegionAddress;
    engine.sfrAddress = saved.sfrAddress;
    engine.ucRegionSize = saved.ucRegionSize;
    engine.interruptAsserted = saved.interruptAsserted != 0;
    engine.firmwareBooted = saved.firmwareBooted != 0;
    engine.doorbellEnabled = saved.doorbellEnabled != 0;
    engine.commandHeadersSeen = saved.commandHeadersSeen;
    engine.systemInitAcks = saved.systemInitAcks;
    engine.sessionAcks = saved.sessionAcks;
    engine.messagesPosted = saved.messagesPosted;
    engine.messagesDropped = saved.messagesDropped;
    engine.unreachableAccesses = saved.unreachableAccesses;
    engine.translatedAccesses = saved.translatedAccesses;
    engine.replyHeaderId = saved.replyHeaderId;

    for (Types::U64 index = 0; index < REGISTER_WORDS; ++index) engine.registerFile[index] = saved.registerFile[index];

    return engine.interruptLine == Irq::INVALID_LINE ||
           Irq::CurrentLevel(engine.interruptLine) == engine.interruptAsserted;
}

void Video::SaveState(Video::SavedState& saved)
{
    IrisCodec::Drain();
    FlushCodecMessages(Iris());
    SaveEngine(Iris(), saved.iris);
    SaveEngine(Eva(), saved.eva);
}

bool Video::RestoreState(const Video::SavedState& saved)
{
    const bool irisRestored = RestoreEngine(Iris(), saved.iris);
    const bool evaRestored = RestoreEngine(Eva(), saved.eva);

    return irisRestored && evaRestored;
}
