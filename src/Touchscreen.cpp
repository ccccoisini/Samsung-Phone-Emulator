#include "Touchscreen.hpp"

#include "FrameStats.hpp"
#include "Gic.hpp"
#include "Irq.hpp"
#include "Log.hpp"
#include "Memory.hpp"
#include "Pdc.hpp"
#include "Mmio.hpp"
#include "SocMap.hpp"
#include "Tlmm.hpp"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <deque>
#include <mutex>

static Touchscreen::SavedState state;
static Irq::Line interruptLine;
static bool initialised;
static std::mutex inputMutex;
static std::atomic<void (*)()> wakeHandler{nullptr};

struct Contact
{
    Types::U32 x;
    Types::U32 y;
    bool down;
};

static std::deque<Contact> contacts;
static constexpr Types::U32 COMMAND_DONE = 1u;
static constexpr Types::U32 RX_LAST = 1u << 27u;
static constexpr Types::U32 TX_WATERMARK = 1u << 30u;

static void UpdateInterrupt()
{
    const bool pending = (state.regs[0x610 / 4] & state.regs[0x614 / 4]) != 0u
        || (state.regs[0xC40 / 4] & state.regs[0xC48 / 4]) != 0u
        || (state.regs[0xD40 / 4] & state.regs[0xD48 / 4]) != 0u;
    Irq::SetLevel(interruptLine, pending);
    Tlmm::SetInput(Touchscreen::IRQ_GPIO, state.eventCount == 0u);
    Pdc::SetInput(57u, state.eventCount == 0u);
}

static void QueueEvent(const Types::U8* event)
{
    if (state.eventCount == Touchscreen::EVENT_CAPACITY) return;

    const auto index = (state.eventHead + state.eventCount) % Touchscreen::EVENT_CAPACITY;
    std::memcpy(state.events[index], event, Touchscreen::EVENT_BYTES);
    ++state.eventCount;
}

static void ReadEvents(Types::U8* destination, Types::U32 bytes)
{
    while (bytes >= Touchscreen::EVENT_BYTES && state.eventCount)
    {
        std::memcpy(destination, state.events[state.eventHead], Touchscreen::EVENT_BYTES);
        state.eventHead = (state.eventHead + 1u) % Touchscreen::EVENT_CAPACITY;
        --state.eventCount;
        destination[7] = (destination[7] & 0xE0u) | std::min(state.eventCount, 31u);
        bytes -= Touchscreen::EVENT_BYTES;
        destination += Touchscreen::EVENT_BYTES;
    }
}

static void ReadRegister(Types::U8* destination, Types::U32 bytes)
{
    static constexpr Types::U8 DEVICE_ID[] = { 'S', 'T', 0x36, 0x40, 0x01 };
    static constexpr Types::U8 VERSION[] = { 0x01, 0x34, 0x00, 0x19, 0x19, 0x22, 0x22, 0x07, 0x00 };
    static constexpr Types::U8 PANEL[] = { 0x0F, 0xFF, 0x0F, 0xFF, 0, 0, 0, 0, 32, 18, 0 };
    const Types::U8* value = state.registers[state.selected];
    Types::U32 length = sizeof(state.registers[0]);

    if (state.selected == 0x22) { value = DEVICE_ID; length = sizeof(DEVICE_ID); }
    if (state.selected == 0x23) { value = PANEL; length = sizeof(PANEL); }
    if (state.selected == 0x24) { value = VERSION; length = sizeof(VERSION); }
    if (value) std::memcpy(destination, value, std::min(bytes, length));
}

static void Exchange()
{
    const auto* transmit = state.transmit;
    auto* receive = state.receive;
    const auto length = state.transmitted;
    const auto receiveLength = std::min(state.regs[0x270 / 4], Touchscreen::TRANSFER_BYTES);
    std::memset(receive, 0, receiveLength);
    state.received = 0;
    state.receiveLength = receiveLength;

    if (length && transmit[0] == 0x87 && receiveLength > 2u) ReadEvents(receive + 2u, receiveLength - 2u);
    if (length && transmit[0] == 0xD1 && receiveLength > 4u) ReadRegister(receive + 4u, receiveLength - 4u);
    if (length >= 3u && (transmit[0] == 0xD0 || (transmit[0] == 0xD1 && state.selected == 0xAA)))
    {
        const auto address = (static_cast<Types::U32>(transmit[1]) << 8u) | transmit[2];
        if (address < sizeof(state.sponge))
        {
            if (transmit[0] == 0xD0)
                std::memcpy(state.sponge + address, transmit + 3, std::min<std::size_t>(length - 3u, sizeof(state.sponge) - address));
            else if (receiveLength > 4u)
                std::memcpy(receive + 4, state.sponge + address, std::min<std::size_t>(receiveLength - 4u, sizeof(state.sponge) - address));
        }
    }

    if (length >= 3u && transmit[0] == 0xA7 && receiveLength >= 6u)
    {
        const auto address = (static_cast<Types::U32>(transmit[1]) << 8u) | transmit[2];
        if (address == 0u)
        {
            receive[4] = 0xA5;
            receive[5] = state.frameType;
        }

        if (address == 0x88u || address == 0x8Cu) receive[5] = 1u;
    }

    if (length >= 6u && transmit[0] == 0xFA && transmit[1] == 0x20 && transmit[4] == 0x24 && (transmit[5] & 0x80u))
    {
        state.eventHead = state.eventCount = 0;
        state.pressed = false;
        const Types::U8 ready[Touchscreen::EVENT_BYTES] = { 0x0B, 0x00 };
        QueueEvent(ready);
    }

    if (length >= 2u && transmit[0] == 0xC0)
    {
        state.selected = transmit[1];
        if (length > 2u) std::memcpy(state.registers[state.selected], transmit + 2u, std::min(length - 2u, 32u));
        if (transmit[1] == 0x62) state.eventHead = state.eventCount = 0;
        if (length > 2u || transmit[1] == 0x13 || transmit[1] == 0x62)
        {
            Types::U8 echo[Touchscreen::EVENT_BYTES] = { 0x43, 0x01 };
            std::memcpy(echo + 2, transmit + 1, std::min(length - 1u, 4u));
            QueueEvent(echo);
        }
    }

    if (length >= 2u && (transmit[0] == 0xA0 || transmit[0] == 0xA2 || transmit[0] == 0xA4))
    {
        if (length >= 3u && transmit[0] == 0xA4 && transmit[1] == 0x06) state.frameType = transmit[2];
        Types::U8 echo[Touchscreen::EVENT_BYTES] = { 0x43, 0x01 };
        std::memcpy(echo + 2, transmit, std::min(length, 4u));
        QueueEvent(echo);
    }

    state.active = false;
    state.regs[0x40 / 4] = 0;
    state.regs[0x610 / 4] &= ~TX_WATERMARK;
    state.regs[0x610 / 4] |= COMMAND_DONE | (receiveLength ? RX_LAST : 0u);
    LOG_DEBUG(Log::Category::Device, "touch: SPI %02x %02x bytes %u rx %u events %u", transmit[0], transmit[1],
        length, receiveLength, state.eventCount);

    UpdateInterrupt();
}

static void TransferDma()
{
    if (!state.active || !(state.regs[0x258 / 4] & 1u)) return;
    const auto length = state.regs[0xC3C / 4];
    const auto receiveLength = state.regs[0x270 / 4];
    if (!length || (receiveLength && !state.regs[0xD3C / 4])) return;

    const auto source = state.regs[0xC30 / 4] | (static_cast<Types::U64>(state.regs[0xC34 / 4]) << 32u);
    const auto destination = state.regs[0xD30 / 4] | (static_cast<Types::U64>(state.regs[0xD34 / 4]) << 32u);
    if (length > Touchscreen::TRANSFER_BYTES || !Types::IsOk(Memory::ReadBlock(source, state.transmit, length)))
    {
        state.regs[0xC40 / 4] |= 4u;
        state.active = false;
        UpdateInterrupt();
        return;
    }

    state.transmitted = length;
    Exchange();
    state.regs[0xC40 / 4] |= 3u;
    state.regs[0xC54 / 4] = length;
    if (receiveLength)
    {
        const bool valid = receiveLength <= state.regs[0xD3C / 4] && receiveLength <= Touchscreen::TRANSFER_BYTES;
        const bool written = valid && Types::IsOk(Memory::WriteBlock(destination, state.receive, receiveLength));
        state.regs[0xD40 / 4] |= written ? 3u : 4u;
        state.regs[0xD54 / 4] = written ? receiveLength : 0u;
    }

    state.receiveLength = state.received = 0;
    state.regs[0x610 / 4] &= ~RX_LAST;
    UpdateInterrupt();
}

static Types::U64 ReadMmio(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    return Touchscreen::Read(offset, size, status);
}

static void WriteMmio(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    Touchscreen::Write(offset, value, size, status);
}

Types::Status Touchscreen::Initialise()
{
    state = {};
    interruptLine = Irq::Allocate(Gic::SPI_BASE + SocMap::SPI_SE4_TOUCH_IRQ, "touch-spi");
    if (interruptLine == Irq::INVALID_LINE) return Types::Status::OutOfMemory;

    state.regs[0x68 / 4] = 0x101u;
    state.regs[0x6C / 4] = 0x101u;
    state.regs[0xE24 / 4] = (32u << 24u) | (16u << 16u);
    state.regs[0xE28 / 4] = 16u << 16u;
    Tlmm::SetInputIdle(IRQ_GPIO, true);
    Tlmm::SetInput(IRQ_GPIO, true);
    const Mmio::Region region = { SocMap::SPI_SE4_TOUCH_BASE, SocMap::SPI_SE4_TOUCH_SIZE, ReadMmio, WriteMmio, nullptr, "touch-spi" };
    const auto status = Mmio::Register(region);
    initialised = Types::IsOk(status);
    return status;
}

void Touchscreen::Shutdown()
{
    initialised = false;
    std::lock_guard<std::mutex> lock(inputMutex);
    contacts.clear();
}

void Touchscreen::Contact(Types::U32 x, Types::U32 y, bool down)
{
    if (down) FrameStats::NoteTouch();
    {
        std::lock_guard<std::mutex> lock(inputMutex);
        if (contacts.size() >= 128u) contacts.clear();
        contacts.push_back({ std::min(x, 4095u), std::min(y, 4095u), down });
    }
    void (*wake)() = wakeHandler.load();
    if (wake) wake();
}

void Touchscreen::SetWakeHandler(void (*handler)())
{
    wakeHandler = handler;
}

void Touchscreen::Poll()
{
    if (!initialised) return;
    std::lock_guard<std::mutex> lock(inputMutex);
    if (!contacts.empty()) FrameStats::NoteTouchIrq();
    while (!contacts.empty() && state.eventCount < EVENT_CAPACITY)
    {
        const auto contact = contacts.front();
        contacts.pop_front();
        if (!contact.down && !state.pressed) continue;
        const Types::U8 action = contact.down ? (state.pressed ? 2u : 1u) : 3u;
        Types::U8 event[EVENT_BYTES] = {};
        event[0] = (action << 6u) | (1u << 2u);
        event[1] = contact.x >> 4u;
        event[2] = contact.y >> 4u;
        event[3] = ((contact.x & 15u) << 4u) | (contact.y & 15u);
        event[4] = event[5] = 8u;
        event[6] = contact.down ? 32u : 0u;
        state.pressed = contact.down;
        QueueEvent(event);
    }
    UpdateInterrupt();
}

Types::U64 Touchscreen::Read(Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;
    if (offset >= sizeof(state.regs) || (offset & 3u)) return 0;
    if (offset >= 0x780 && offset < 0x800)
    {
        Types::U32 value = 0;
        for (Types::U32 byte = 0; byte < 4u && state.received < state.receiveLength; ++byte)
            value |= static_cast<Types::U32>(state.receive[state.received++]) << (byte * 8u);
        if (state.received == state.receiveLength) state.regs[0x610 / 4] &= ~RX_LAST;
        UpdateInterrupt();
        return value;
    }

    if (offset == 0x800) return 0;
    if (offset == 0x804)
    {
        const auto remaining = state.receiveLength - state.received;
        return remaining ? ((remaining + 3u) / 4u) | (1u << 31u) | ((remaining & 3u) << 28u) : 0u;
    }
    return state.regs[offset / 4u];
}

void Touchscreen::Write(Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;
    if (offset >= sizeof(state.regs) || (offset & 3u)) return;
    if (offset >= 0x700 && offset < 0x780)
    {
        const auto length = std::min(state.regs[0x26C / 4], TRANSFER_BYTES);
        for (Types::U32 byte = 0; byte < 4u && state.transmitted < length; ++byte)
            state.transmit[state.transmitted++] = value >> (byte * 8u);
        if (state.active && state.transmitted == length) Exchange();
        return;
    }

    if (offset == 0x618) state.regs[0x610 / 4] &= ~static_cast<Types::U32>(value);
    else if (offset == 0xC44 || offset == 0xD44) state.regs[(offset - 4u) / 4u] &= ~static_cast<Types::U32>(value);
    else if (offset == 0xC4C || offset == 0xD4C) state.regs[(offset - 4u) / 4u] |= value;
    else if (offset == 0xC50 || offset == 0xD50) state.regs[(offset - 8u) / 4u] &= ~static_cast<Types::U32>(value);
    else state.regs[offset / 4u] = value;
    if (offset == 0xC58 || offset == 0xD58)
    {
        state.regs[(offset - 0x18u) / 4u] |= 8u;
        state.active = false;
        state.regs[0x40 / 4] = 0;
    }

    if (offset == 0x600)
    {
        const auto command = (value >> 27u) & 31u;
        state.transmitted = state.received = state.receiveLength = 0;
        state.regs[0xC3C / 4] = state.regs[0xD3C / 4] = 0;
        state.active = command == 1u || command == 3u;
        state.regs[0x40 / 4] = state.active ? 1u : 0u;
        if (command == 1u) state.regs[0x270 / 4] = 0;
        state.regs[0x610 / 4] |= state.active ? TX_WATERMARK : COMMAND_DONE;
    }

    if (offset == 0x604)
    {
        state.active = false;
        state.regs[0x40 / 4] = 0;
        state.regs[0x610 / 4] |= (value & 2u) ? (1u << 5u) : (1u << 4u);
    }
    
    if (state.active && state.regs[0x80C / 4]) state.regs[0x610 / 4] |= TX_WATERMARK;
    if (offset == 0xC3C || offset == 0xD3C) TransferDma();
    UpdateInterrupt();
}

void Touchscreen::SaveState(SavedState& destination)
{
    destination = state;
}

bool Touchscreen::RestoreState(const SavedState& source)
{
    if (source.eventHead >= EVENT_CAPACITY || source.eventCount > EVENT_CAPACITY) return false;
    if (source.transmitted > TRANSFER_BYTES || source.received > source.receiveLength || source.receiveLength > TRANSFER_BYTES) return false;
    state = source;
    UpdateInterrupt();
    return true;
}
