#pragma once

#include "Types.hpp"

namespace K250a
{
    static constexpr Types::U32 SLOT_COUNT = 16;
    static constexpr Types::U32 KEY_BYTES = 16;
    static constexpr Types::U32 VALUE_BYTES = 16;
    static constexpr Types::U32 PACKET_BYTES = 260;
    static constexpr Types::U32 COMMAND_BYTES = 4096;

    struct Slot
    {
        Types::U8 key[KEY_BYTES];
        Types::U8 value[VALUE_BYTES];
        Types::U32 written;
        Types::U32 failures;
        Types::U64 retryAfter;
    };

    struct State
    {
        Slot slots[SLOT_COUNT];
        Types::U8 command[COMMAND_BYTES];
        Types::U8 response[PACKET_BYTES];
        Types::U32 commandBytes;
        Types::U32 responseBytes;
        Types::U32 responseRead;
        Types::U32 sequence;
        Types::U32 expectedSequence;
        Types::U32 selected;
    };

    bool Attach(const char* diskPath, bool readOnly);
    void Reset();
    void Write(const Types::U8* bytes, Types::U32 length);
    void Read(Types::U8* bytes, Types::U32 length);
    void SaveState(State& state);
    bool RestoreState(const State& state);
}
