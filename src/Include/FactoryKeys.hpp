#pragma once

#include "Types.hpp"

namespace FactoryKeys
{
    static constexpr Types::U32 MAX_PATH_BYTES = 1024;

    bool WriteAttestationFiles(const char* directory);
}
