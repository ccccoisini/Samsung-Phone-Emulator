#pragma once

#include "Types.hpp"

namespace RamDump
{
    bool Write(const char* path, Types::U64 base, Types::U64 size);
}
