#pragma once

#include "Mdss.hpp"
#include "Scanout.hpp"
#include "Types.hpp"

namespace DisplayOut
{
    static constexpr Types::U64 DEFAULT_INTERVAL_NANOS = 1000000000ull;
    static constexpr Types::U32 PATH_CAPACITY = 1024u;
    static constexpr const char* INDEX_NAME = "frames.tsv";

    Types::Status Start(const char* directory, Types::U64 intervalNanos);
    void Stop();
    bool Active();

    void Poll();
    Types::Status Capture();

    const char* PipeName(Types::U32 pipe);
    Types::U64 FrameHash(const Types::U8* rgba, Types::U64 length);

    Types::U32 CapturesTaken();
    Types::U32 FramesWritten();
    Types::U32 DuplicateCaptures();
    Types::U64 LastCapturedCommit();
    Types::Status LastStatus();
    const Scanout::Report& LastReport();
}
