#pragma once

#include "StateBlob.hpp"
#include "Types.hpp"

namespace Pcie
{
    static constexpr Types::GuestPhys PARF_BASE = 0x01C00000;
    static constexpr Types::U64 PARF_SIZE = 0x3000;
    static constexpr Types::GuestPhys RC_MHI_BASE = 0x01C03000;
    static constexpr Types::U64 RC_MHI_SIZE = 0x1000;
    static constexpr Types::GuestPhys PHY_BASE = 0x01C06000;
    static constexpr Types::U64 PHY_SIZE = 0x2000;
    static constexpr Types::GuestPhys DBI_BASE = 0x60000000;
    static constexpr Types::U64 DBI_SIZE = 0x2000;
    static constexpr Types::U64 ELBI_OFFSET = 0xF20;
    static constexpr Types::U64 IATU_OFFSET = 0x1000;
    static constexpr Types::GuestPhys CONF_BASE = 0x60100000;
    static constexpr Types::U64 CONF_SIZE = 0x100000;
    static constexpr Types::GuestPhys MEM_BASE = 0x60200000;
    static constexpr Types::U64 MEM_SIZE = 0x3E00000;
    static constexpr Types::U32 REGION_COUNT = 6;

    static constexpr Types::GuestPhys MSI_ADDRESS = 0x17110040;
    static constexpr Types::U32 MSI_INTID_BASE = 0x320;
    static constexpr Types::U32 MSI_VECTORS = 32;

    static constexpr Types::U32 CONFIG_BYTES = 4096;

    using BarRead = Types::U64 (*)(void* context, Types::U64 offset, Types::AccessSize size);
    using BarWrite = void (*)(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size);
    using LinkChange = void (*)(void* context, bool up);

    struct Endpoint
    {
        Types::U16 vendorId;
        Types::U16 deviceId;
        Types::U16 subsystemVendorId;
        Types::U16 subsystemId;
        Types::U8 revision;
        Types::U32 classCode;
        Types::U64 barBytes;
        BarRead read;
        BarWrite write;
        LinkChange linkChange;
        void* context;
    };

    struct Stats
    {
        Types::U64 configReads;
        Types::U64 configWrites;
        Types::U64 barReads;
        Types::U64 barWrites;
        Types::U64 msiSent;
        Types::U64 msiMasked;
    };

    Types::Status Initialise();
    void Shutdown();
    void Attach(const Endpoint& endpoint);
    bool LinkUp();
    bool MsiEnabled();
    Types::U32 MsiVectorCount();
    void RaiseMsi(Types::U32 vector);
    void SignalMsi(Types::U64 address, Types::U32 data);
    Types::U64 BarAddress();
    Stats Snapshot();
    void SaveState(std::vector<Types::U8>& blob);
    bool RestoreState(StateBlob::Cursor& cursor);
}
