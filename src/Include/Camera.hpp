#pragma once

#include "StateBlob.hpp"
#include "Types.hpp"

#include <vector>

namespace Camera
{
    static constexpr Types::U32 CDM_HW_VERSION_2_1 = 0x20010000u;

    Types::Status Initialise();
    void Shutdown();
    bool IsRegistered();
    Types::U32 RegionCount();
    Types::U32 ReadRegister(Types::GuestPhys address);
    void Poll();

    void SaveState(std::vector<Types::U8>& state);
    bool RestoreState(const Types::U8* state, Types::U64 length);
}
