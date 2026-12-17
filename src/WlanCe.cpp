#include "WlanCe.hpp"

#include "Log.hpp"
#include "Memory.hpp"

#include <cstdlib>
#include <cstring>
#include <deque>

namespace
{
    constexpr Types::U32 SRC_R0 = 0x0000;
    constexpr Types::U32 SRC_HP = 0x0400;
    constexpr Types::U32 SRC_TP = 0x0404;
    constexpr Types::U32 DST_R0 = 0x1000;
    constexpr Types::U32 DST_HP = 0x1400;
    constexpr Types::U32 DST_TP = 0x1404;
    constexpr Types::U32 DST_CTRL = 0x10B0;
    constexpr Types::U32 STATUS_R0 = 0x1058;
    constexpr Types::U32 STATUS_HP = 0x1408;
    constexpr Types::U32 STATUS_TP = 0x140C;

    constexpr Types::U32 BASE_LSB = 0x00;
    constexpr Types::U32 BASE_MSB = 0x04;
    constexpr Types::U32 RING_ID = 0x08;
    constexpr Types::U32 SRC_POINTER_ADDR = 0x1C;
    constexpr Types::U32 DST_POINTER_ADDR = 0x14;
    constexpr Types::U32 MSI_LSB = 0x48;
    constexpr Types::U32 MSI_MSB = 0x4C;
    constexpr Types::U32 MSI_DATA = 0x50;
    constexpr Types::U32 MSI_ENABLE = 1u << 8;

    constexpr Types::U32 SRC_ENTRY_DWORDS = 4;
    constexpr Types::U32 DST_ENTRY_DWORDS = 2;
    constexpr Types::U32 STATUS_ENTRY_DWORDS = 4;
    constexpr Types::U32 GATHER_BIT = 1u << 11;
    constexpr Types::U32 DEFAULT_MAX_BYTES = 2048;
    constexpr size_t MAX_PENDING = 1024;
    constexpr Types::U32 MAX_BURST = 1024;

    struct Message
    {
        std::vector<Types::U8> bytes;
        Types::U32 metadata;
    };

    struct Engine
    {
        Types::U32 registers[WlanCe::REGISTER_STRIDE / 4];
        std::deque<Message> pending;
        std::vector<Types::U8> gather;
        Types::U32 lastUnsignalled;
        Types::U32 scanTicks;
    };

    struct State
    {
        Engine engines[WlanCe::CE_COUNT];
        WlanCe::HostMessage handler;
        WlanCe::RaiseMsi raise;
        void* context;
        WlanCe::Stats stats;
        bool trace;
    };

    State* gState = nullptr;

    Types::U32& Register(Types::U32 ce, Types::U32 offset)
    {
        return gState->engines[ce].registers[offset / 4];
    }

    Types::U64 RingBase(Types::U32 ce, Types::U32 r0)
    {
        return Types::U64(Register(ce, r0 + BASE_LSB)) | (Types::U64(Register(ce, r0 + BASE_MSB) & 0xFF) << 32);
    }

    Types::U32 RingDwords(Types::U32 ce, Types::U32 r0)
    {
        return (Register(ce, r0 + BASE_MSB) >> 8) & 0xFFFFF;
    }

    Types::U64 PointerAddress(Types::U32 ce, Types::U32 offset)
    {
        return Types::U64(Register(ce, offset)) | (Types::U64(Register(ce, offset + 4) & 0xFF) << 32);
    }

    void Publish(Types::U32 ce, Types::U32 addressOffset, Types::U32 value)
    {
        const Types::U64 address = PointerAddress(ce, addressOffset);

        if (address == 0) return;

        Memory::WriteBlock(address, &value, sizeof(value));
    }

    void Raise(Types::U32 ce, Types::U32 r0)
    {
        const Types::U32 high = Register(ce, r0 + MSI_MSB);

        if (!(high & MSI_ENABLE) || !gState->raise) return;

        const Types::U64 address = Types::U64(Register(ce, r0 + MSI_LSB)) | (Types::U64(high & 0xFF) << 32);
        gState->raise(gState->context, address, Register(ce, r0 + MSI_DATA));
    }

    void ConsumeSource(Types::U32 ce)
    {
        Engine& engine = gState->engines[ce];
        const Types::U64 base = RingBase(ce, SRC_R0);
        const Types::U32 size = RingDwords(ce, SRC_R0);
        const Types::U32 head = Register(ce, SRC_HP);
        Types::U32 tail = Register(ce, SRC_TP);
        Types::U32 burst = 0;
        bool consumed = false;

        if (base == 0 || size < SRC_ENTRY_DWORDS) return;

        while (tail != head && burst++ < MAX_BURST)
        {
            Types::U32 descriptor[SRC_ENTRY_DWORDS] = {};

            Memory::ReadBlock(base + Types::U64(tail) * 4, descriptor, sizeof(descriptor));
            tail = (tail + SRC_ENTRY_DWORDS) % size;
            consumed = true;

            const Types::U64 buffer = Types::U64(descriptor[0]) | (Types::U64(descriptor[1] & 0xFF) << 32);
            const Types::U32 bytes = descriptor[1] >> 16;
            const Types::U32 metadata = descriptor[2] & 0xFFFF;
            const size_t start = engine.gather.size();

            if (start + bytes > WlanCe::MAX_MESSAGE_BYTES)
            {
                engine.gather.clear();
                ++gState->stats.dropped;
                continue;
            }

            engine.gather.resize(start + bytes);

            if (bytes) Memory::ReadBlock(buffer, engine.gather.data() + start, bytes);

            if (descriptor[1] & GATHER_BIT) continue;

            ++gState->stats.toTarget;

            std::vector<Types::U8> message;
            message.swap(engine.gather);

            Register(ce, SRC_TP) = tail;
            Publish(ce, SRC_R0 + SRC_POINTER_ADDR, tail);

            if (gState->trace)
            {
                Types::U32 words[4] = {};
                std::memcpy(words, message.data(), message.size() < sizeof(words) ? message.size() : sizeof(words));
                LOG_INFO(Log::Category::Device, "wlance: ce %u to target %u bytes %08x %08x %08x %08x", ce,
                         static_cast<unsigned>(message.size()), words[0], words[1], words[2], words[3]);
            }

            if (gState->handler) gState->handler(gState->context, ce, message.data(), static_cast<Types::U32>(message.size()), metadata);
        }

        Register(ce, SRC_TP) = tail;

        if (!consumed) return;

        Publish(ce, SRC_R0 + SRC_POINTER_ADDR, tail);
        Raise(ce, SRC_R0);
    }

    bool Deliver(Types::U32 ce, const Message& message)
    {
        const Types::U64 dstBase = RingBase(ce, DST_R0);
        const Types::U32 dstSize = RingDwords(ce, DST_R0);
        const Types::U64 statusBase = RingBase(ce, STATUS_R0);
        const Types::U32 statusSize = RingDwords(ce, STATUS_R0);

        if (dstBase == 0 || statusBase == 0 || dstSize < DST_ENTRY_DWORDS || statusSize < STATUS_ENTRY_DWORDS) return false;

        Types::U32 dstTail = Register(ce, DST_TP);
        const Types::U32 dstHead = Register(ce, DST_HP);
        Types::U32 statusHead = Register(ce, STATUS_HP);
        const Types::U32 statusTail = Register(ce, STATUS_TP);

        if (dstTail == dstHead) return false;
        if ((statusHead + STATUS_ENTRY_DWORDS) % statusSize == statusTail) return false;

        Types::U32 descriptor[DST_ENTRY_DWORDS] = {};
        Memory::ReadBlock(dstBase + Types::U64(dstTail) * 4, descriptor, sizeof(descriptor));

        const Types::U64 buffer = Types::U64(descriptor[0]) | (Types::U64(descriptor[1] & 0xFF) << 32);
        Types::U32 limit = Register(ce, DST_CTRL) & 0xFFFF;

        if (limit == 0) limit = DEFAULT_MAX_BYTES;

        Types::U32 bytes = static_cast<Types::U32>(message.bytes.size());

        if (bytes > limit)
        {
            LOG_WARN(Log::Category::Device, "wlance: ce %u message of %u bytes truncated to %u", ce, bytes, limit);
            bytes = limit;
        }

        Memory::WriteBlock(buffer, message.bytes.data(), bytes);

        if (gState->trace)
        {
            LOG_INFO(Log::Category::Device, "wlance: ce %u to host %u bytes buffer 0x%llx dst %u/%u status %u/%u", ce, bytes,
                     static_cast<unsigned long long>(buffer), dstTail, dstHead, statusHead, statusTail);
        }

        dstTail = (dstTail + DST_ENTRY_DWORDS) % dstSize;
        Register(ce, DST_TP) = dstTail;
        Publish(ce, DST_R0 + SRC_POINTER_ADDR, dstTail);

        const Types::U32 status[STATUS_ENTRY_DWORDS] = { bytes << 16, message.metadata & 0xFFFF, 0, 0 };
        Memory::WriteBlock(statusBase + Types::U64(statusHead) * 4, status, sizeof(status));
        statusHead = (statusHead + STATUS_ENTRY_DWORDS) % statusSize;
        Register(ce, STATUS_HP) = statusHead;
        Publish(ce, STATUS_R0 + DST_POINTER_ADDR, statusHead);
        ++gState->stats.toHost;
        return true;
    }

    void Flush(Types::U32 ce)
    {
        Engine& engine = gState->engines[ce];
        bool delivered = false;

        while (!engine.pending.empty())
        {
            if (!Deliver(ce, engine.pending.front())) break;

            engine.pending.pop_front();
            delivered = true;
        }

        if (delivered) Raise(ce, STATUS_R0);
    }
}

void WlanCe::Reset(HostMessage handler, RaiseMsi raise, void* context)
{
    delete gState;
    gState = new State();
    gState->handler = handler;
    gState->raise = raise;
    gState->context = context;
    gState->trace = std::getenv("DM2Q_WLAN_TRACE") != nullptr;
}

bool WlanCe::Owns(Types::U32 address)
{
    return address >= REGISTER_BASE && address < REGISTER_END;
}

Types::U32 WlanCe::Read(Types::U32 address)
{
    if (!gState || !Owns(address)) return 0;

    const Types::U32 ce = (address - REGISTER_BASE) / REGISTER_STRIDE;
    const Types::U32 offset = (address - REGISTER_BASE) % REGISTER_STRIDE;

    return Register(ce, offset & ~3u);
}

void WlanCe::Write(Types::U32 address, Types::U32 value)
{
    if (!gState || !Owns(address)) return;

    const Types::U32 ce = (address - REGISTER_BASE) / REGISTER_STRIDE;
    const Types::U32 offset = (address - REGISTER_BASE) % REGISTER_STRIDE & ~3u;

    Register(ce, offset) = value;

    if (gState->trace)
    {
        LOG_INFO(Log::Category::Device, "wlance: ce %u register 0x%x = 0x%x", ce, offset, value);
    }

    if (offset == SRC_HP)
    {
        ConsumeSource(ce);
        return;
    }

    if (offset == DST_HP || offset == STATUS_TP)
    {
        Flush(ce);
        return;
    }

    if (offset == DST_R0 + BASE_LSB || offset == SRC_R0 + BASE_LSB) gState->engines[ce].gather.clear();

    if (offset == STATUS_R0 + RING_ID)
    {
        LOG_INFO(Log::Category::Device, "wlance: ce %u rings src 0x%llx/%u dst 0x%llx/%u status 0x%llx/%u", ce,
                 static_cast<unsigned long long>(RingBase(ce, SRC_R0)), RingDwords(ce, SRC_R0),
                 static_cast<unsigned long long>(RingBase(ce, DST_R0)), RingDwords(ce, DST_R0),
                 static_cast<unsigned long long>(RingBase(ce, STATUS_R0)), RingDwords(ce, STATUS_R0));
    }
}

bool WlanCe::Send(Types::U32 ce, const Types::U8* data, Types::U32 length, Types::U32 metadata)
{
    if (!gState || ce >= CE_COUNT) return false;

    Engine& engine = gState->engines[ce];

    if (engine.pending.size() >= MAX_PENDING)
    {
        ++gState->stats.dropped;
        return false;
    }

    Message message;
    message.bytes.assign(data, data + length);
    message.metadata = metadata;
    engine.pending.push_back(std::move(message));
    ++gState->stats.queued;
    Flush(ce);
    return true;
}

void WlanCe::Service()
{
    if (!gState) return;

    for (Types::U32 ce = 0; ce < CE_COUNT; ++ce)
    {
        if (!gState->engines[ce].pending.empty()) Flush(ce);
        if (!gState->trace) continue;

        const Types::U64 base = RingBase(ce, SRC_R0);
        const Types::U32 size = RingDwords(ce, SRC_R0);

        if (base == 0 || size < SRC_ENTRY_DWORDS) continue;

        Types::U32 descriptor[SRC_ENTRY_DWORDS] = {};
        const Types::U32 tail = Register(ce, SRC_TP);
        Memory::ReadBlock(base + Types::U64(tail) * 4, descriptor, sizeof(descriptor));

        if (++gState->engines[ce].scanTicks % 1000 == 0)
        {
            std::vector<Types::U32> ring(size, 0);
            Memory::ReadBlock(base, ring.data(), Types::U64(size) * 4);

            Types::U32 used = 0;
            Types::U32 first = size;

            for (Types::U32 index = 0; index < size; index += SRC_ENTRY_DWORDS)
            {
                if (ring[index] == 0) continue;

                ++used;
                if (first == size) first = index;
            }

            if (used)
            {
                LOG_INFO(Log::Category::Device, "wlance: ce %u source ring has %u written entries, first at %u, hp %u tp %u", ce, used, first,
                         Register(ce, SRC_HP), Register(ce, SRC_TP));
            }
        }

        if (descriptor[0] == 0 || descriptor[0] == gState->engines[ce].lastUnsignalled) continue;

        gState->engines[ce].lastUnsignalled = descriptor[0];
        LOG_INFO(Log::Category::Device, "wlance: ce %u has an unsignalled descriptor at %u (hp %u): %08x %08x %08x %08x", ce, tail,
                 Register(ce, SRC_HP), descriptor[0], descriptor[1], descriptor[2], descriptor[3]);
    }
}

Types::U32 WlanCe::Pending(Types::U32 ce)
{
    if (!gState || ce >= CE_COUNT) return 0;

    return static_cast<Types::U32>(gState->engines[ce].pending.size());
}

WlanCe::Stats WlanCe::Snapshot()
{
    if (!gState) return {};

    return gState->stats;
}

void WlanCe::SaveState(std::vector<Types::U8>& blob)
{
    for (const Engine& engine : gState->engines)
    {
        StateBlob::Put(blob, engine.registers, sizeof(engine.registers));
        StateBlob::PutBytes(blob, engine.gather);
        StateBlob::PutU64(blob, engine.pending.size());

        for (const Message& message : engine.pending)
        {
            StateBlob::PutU32(blob, message.metadata);
            StateBlob::PutBytes(blob, message.bytes);
        }
    }
}

bool WlanCe::RestoreState(StateBlob::Cursor& cursor)
{
    for (Engine& engine : gState->engines)
    {
        StateBlob::Get(cursor, engine.registers, sizeof(engine.registers));
        StateBlob::GetBytes(cursor, engine.gather);
        engine.pending.clear();

        const Types::U64 count = StateBlob::GetU64(cursor);

        for (Types::U64 index = 0; index < count && index < MAX_PENDING && !cursor.failed; ++index)
        {
            Message message;
            message.metadata = StateBlob::GetU32(cursor);
            StateBlob::GetBytes(cursor, message.bytes);
            engine.pending.push_back(std::move(message));
        }
    }

    return !cursor.failed;
}
