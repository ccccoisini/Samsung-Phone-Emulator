#pragma once

#include "Types.hpp"

namespace Pdc
{
    static constexpr Types::U32 PIN_COUNT = 143u;

    struct SavedState
    {
        Types::U32 enable[5];
        Types::U32 config[PIN_COUNT];
        bool levels[PIN_COUNT];
        bool connected[PIN_COUNT];
    };

    Types::Status Initialise();
    void Shutdown();
    void SetInput(Types::U32 pin, bool level);
    void SaveState(SavedState& destination);
    bool RestoreState(const SavedState& source);
}
