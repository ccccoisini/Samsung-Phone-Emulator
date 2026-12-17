#pragma once

#include "Types.hpp"

#include <vector>

namespace Wlan
{
    static constexpr Types::U16 VENDOR_ID = 0x17CB;
    static constexpr Types::U16 DEVICE_ID = 0x1103;
    static constexpr Types::U8 REVISION = 0x01;
    static constexpr Types::U32 CLASS_CODE = 0x028000;
    static constexpr Types::U64 BAR_BYTES = 0x200000;

    static constexpr Types::U64 MHI_CHDB_OFFSET = 0x400;
    static constexpr Types::U64 MHI_ERDB_OFFSET = 0x800;
    static constexpr Types::U64 MHI_BHI_OFFSET = 0x100;
    static constexpr Types::U64 MHI_BHIE_OFFSET = 0x300;
    static constexpr Types::U32 MHI_CHANNELS = 128;
    static constexpr Types::U32 MHI_EVENT_RINGS = 3;
    static constexpr Types::U32 IPCR_OUTBOUND_CHANNEL = 20;
    static constexpr Types::U32 IPCR_INBOUND_CHANNEL = 21;
    static constexpr Types::U32 QRTR_NODE = 7;
    static constexpr Types::U64 SOC_HW_VERSION_OFFSET = 0x224;
    static constexpr Types::U32 SOC_HW_VERSION = 0x40190210;
    static constexpr Types::U64 WINDOW_OFFSET = 0x310C;
    static constexpr Types::U32 WINDOW_MASK = 0x3F;
    static constexpr Types::U32 WINDOW_SHIFT = 19;
    static constexpr Types::U64 WINDOW_START = 0x80000;
    static constexpr Types::U64 WINDOW_BYTES = 0x80000;
    static constexpr Types::U64 SHADOW_OFFSET = 0x8FC;
    static constexpr Types::U32 SHADOW_COUNT = 40;
    static constexpr Types::U32 UMAC_WAKE_ADDRESS = 0x1E04040;
    static constexpr Types::U32 UMAC_AWAKE = 2;

    Types::Status Initialise();
    void Shutdown();
    void Poll();
    void SaveState(std::vector<Types::U8>& state);
    bool RestoreState(const Types::U8* state, Types::U64 length);
}
