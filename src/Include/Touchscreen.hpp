#pragma once

#include "Types.hpp"

namespace Touchscreen
{
    static constexpr Types::U32 EVENT_BYTES = 16u;
    static constexpr Types::U32 EVENT_CAPACITY = 32u;
    static constexpr Types::U32 TRANSFER_BYTES = 65536u;
    static constexpr Types::U32 IRQ_GPIO = 25u;

    struct SavedState
    {
        Types::U32 regs[4096];
        Types::U8 transmit[TRANSFER_BYTES];
        Types::U8 receive[TRANSFER_BYTES];
        Types::U8 events[EVENT_CAPACITY][EVENT_BYTES];
        Types::U8 registers[256][32];
        Types::U8 sponge[4096];
        Types::U32 transmitted;
        Types::U32 received;
        Types::U32 receiveLength;
        Types::U32 eventHead;
        Types::U32 eventCount;
        Types::U8 selected;
        Types::U8 frameType;
        bool active;
        bool pressed;
    };

    Types::Status Initialise();
    void Shutdown();
    void Poll();
    void Contact(Types::U32 x, Types::U32 y, bool down);
    void SetWakeHandler(void (*handler)());
    Types::U64 Read(Types::U64 offset, Types::AccessSize size, Types::Status& status);
    void Write(Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status);
    void SaveState(SavedState& destination);
    bool RestoreState(const SavedState& source);
}
