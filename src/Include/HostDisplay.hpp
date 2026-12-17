#pragma once
#include "Machine.hpp"

namespace HostDisplay
{
    bool Available();
    bool Start();
    bool Active();
    bool Capture();
    void Stop();
    void SetSnapshotPath(const char* path);
    void RequestSnapshot();
    Machine::RunResult Run(Types::U64 budget);
}
