#pragma once

#include "Types.hpp"

namespace ControlInput
{
    bool Start(const char* fifoPath, const char* socketPath, Types::U64 ramBase, Types::U64 ramSize);
    void Stop();
}
