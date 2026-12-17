#pragma once

#include "Types.hpp"

namespace Irq
{
    using Line = Types::U32;

    static constexpr Line INVALID_LINE = 0;
    static constexpr Types::U32 SHARED_CORE = ~Types::U32(0);

    using Sink = void (*)(void* context, Types::U32 coreIndex, Types::U32 interruptId, bool level);

    Types::Status Initialise();
    void Shutdown();

    Types::Status SetSink(Sink sink, void* context);

    Line Allocate(Types::U32 interruptId, const char* name);
    Line AllocatePrivate(Types::U32 coreIndex, Types::U32 interruptId, const char* name);

    void SetLevel(Line line, bool level);
    void Pulse(Line line);

    bool CurrentLevel(Line line);
    Types::U32 InterruptIdOf(Line line);
    Types::U32 CoreIndexOf(Line line);

    Types::U32 LineCount();

    struct SavedLine
    {
        Types::U32 interruptId;
        Types::U32 coreIndex;
        Types::U32 level;
        Types::U32 reserved;
    };

    bool SaveState(SavedLine* destination, Types::U32 capacity);
    bool RestoreState(const SavedLine* source, Types::U32 count);
}
