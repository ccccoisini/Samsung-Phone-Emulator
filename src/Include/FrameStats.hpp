#pragma once

#include "Types.hpp"

#include <string>

namespace FrameStats
{
    static constexpr Types::U32 SAMPLE_CAPACITY = 8192u;
    static constexpr Types::U64 CHAIN_TIMEOUT_NANOS = 1000000000ull;

    void Reset();

    void NoteTouch();
    void NoteTouchIrq();
    void NoteKickoff(Types::U64 commit);
    void NoteDone(Types::U64 commit, Types::U64 kickoffToDoneNanos);
    void NoteSnapshot(Types::U64 nanos, Types::U64 bytes);
    void NoteCompose(Types::U64 nanos);
    void NoteSkippedCompose();
    void NoteCapture(bool stale);
    void NotePresent(Types::U64 commit);

    std::string Report();
}
