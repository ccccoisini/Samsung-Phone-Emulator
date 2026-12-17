#pragma once

#include "Types.hpp"

namespace Memory
{
    struct Config
    {
        Types::U64 ramBase;
        Types::U64 ramSize;
    };

    Config DefaultConfig();

    Types::Status Initialise(const Config& config);
    void Shutdown();

    bool IsRam(Types::GuestPhys address);

    Types::HostPtr HostPointer(Types::GuestPhys address);

    Types::U64 ReadPhys(Types::GuestPhys address, Types::AccessSize size, Types::Status& status);
    void WritePhys(Types::GuestPhys address, Types::U64 value, Types::AccessSize size, Types::Status& status);

    Types::Status ReadBlock(Types::GuestPhys address, void* destination, Types::U64 length);
    Types::Status WriteBlock(Types::GuestPhys address, const void* source, Types::U64 length);
    void SetWriteWatch(Types::GuestPhys address);

    Types::Status LoadImage(const char* path, Types::GuestPhys address);

    static constexpr Types::U32 MAX_BANKS = 9;

    Types::Status AddBank(Types::U64 base, Types::U64 size);
    Types::Status DiscardBank(Types::U64 base);
    Types::U32 BankCount();
    bool BankAt(Types::U32 index, Types::U64& base, Types::U64& size);

    Types::HostPtr ResolveHost(Types::GuestPhys address, Types::U64 length);
}
