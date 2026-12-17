#pragma once

#include "Types.hpp"

#include <vector>

namespace WlanAir
{
    static constexpr Types::U32 CHANNEL = 6;
    static constexpr Types::U32 FREQUENCY_MHZ = 2437;
    static constexpr Types::U8 BSSID[6] = { 0x02, 0x1A, 0x11, 0xE0, 0x00, 0x01 };
    static constexpr const char* SSID = "EmulatorWiFi";
    static constexpr Types::U16 BEACON_INTERVAL = 100;
    static constexpr Types::U16 ASSOCIATION_ID = 1;

    static constexpr Types::U8 TYPE_MANAGEMENT = 0;
    static constexpr Types::U8 TYPE_DATA = 2;
    static constexpr Types::U8 SUBTYPE_ASSOC_REQUEST = 0;
    static constexpr Types::U8 SUBTYPE_ASSOC_RESPONSE = 1;
    static constexpr Types::U8 SUBTYPE_REASSOC_REQUEST = 2;
    static constexpr Types::U8 SUBTYPE_REASSOC_RESPONSE = 3;
    static constexpr Types::U8 SUBTYPE_PROBE_REQUEST = 4;
    static constexpr Types::U8 SUBTYPE_PROBE_RESPONSE = 5;
    static constexpr Types::U8 SUBTYPE_BEACON = 8;
    static constexpr Types::U8 SUBTYPE_DISASSOC = 10;
    static constexpr Types::U8 SUBTYPE_AUTH = 11;
    static constexpr Types::U8 SUBTYPE_DEAUTH = 12;
    static constexpr Types::U8 SUBTYPE_ACTION = 13;

    struct Frame
    {
        std::vector<Types::U8> bytes;
    };

    Frame Beacon(Types::U64 timestamp);
    Frame ProbeResponse(const Types::U8* station, Types::U64 timestamp);
    Frame AuthResponse(const Types::U8* station, Types::U16 algorithm, Types::U16 sequence);
    Frame AssocResponse(const Types::U8* station, bool reassociation);
    bool Classify(const Types::U8* frame, Types::U32 length, Types::U8& type, Types::U8& subtype);
    bool AddressedToAp(const Types::U8* frame, Types::U32 length);
}
