#pragma once

#include "Types.hpp"
#include "CpuState.hpp"

namespace Pac
{
    enum class Key : Types::U8
    {
        Ia = 0,
        Ib,
        Da,
        Db,
        Ga
    };

    Types::Status Initialise();

    Types::U64 Sign(const CpuState::Core& core, Types::U64 pointer, Types::U64 modifier, Key key);

    Types::U64 Authenticate(const CpuState::Core& core, Types::U64 pointer, Types::U64 modifier, Key key, bool& valid);

    Types::U64 Strip(Types::U64 pointer, bool isData);

    Types::U64 ComputeGeneric(const CpuState::Core& core, Types::U64 value, Types::U64 modifier);
}
