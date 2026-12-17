#pragma once

#include "Types.hpp"

namespace BootChain
{
    static constexpr Types::U64 MIN_RAM_SIZE = 0x80000000ULL;
    static constexpr Types::U32 UNMODELLED_TRACE_CAPACITY = 16384;

    void SetEnabled(bool enabled);
    bool Enabled();

    Types::Status ConfigureMemory(Types::U64 ramSize);

    void NoteUnmodelled(Types::GuestPhys address, Types::U64 value, Types::AccessSize size, bool write);
    Types::U32 UnmodelledCount();
}
