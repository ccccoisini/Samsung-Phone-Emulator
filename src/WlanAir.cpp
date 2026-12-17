#include "WlanAir.hpp"

#include <cstring>

namespace
{
    constexpr Types::U32 HEADER_BYTES = 24;
    constexpr Types::U16 CAPABILITIES = 0x0421;
    constexpr Types::U8 ELEMENT_SSID = 0;
    constexpr Types::U8 ELEMENT_RATES = 1;
    constexpr Types::U8 ELEMENT_DS = 3;
    constexpr Types::U8 ELEMENT_TIM = 5;
    constexpr Types::U8 ELEMENT_ERP = 42;
    constexpr Types::U8 ELEMENT_EXTENDED_RATES = 50;
    constexpr Types::U8 RATES[] = { 0x82, 0x84, 0x8B, 0x96, 0x0C, 0x12, 0x18, 0x24 };
    constexpr Types::U8 EXTENDED_RATES[] = { 0x30, 0x48, 0x60, 0x6C };
    constexpr Types::U8 BROADCAST[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };

    Types::U16 gSequence = 0;

    void Put16(std::vector<Types::U8>& bytes, Types::U16 value)
    {
        bytes.push_back(static_cast<Types::U8>(value));
        bytes.push_back(static_cast<Types::U8>(value >> 8));
    }

    void PutElement(std::vector<Types::U8>& bytes, Types::U8 id, const void* data, Types::U32 length)
    {
        bytes.push_back(id);
        bytes.push_back(static_cast<Types::U8>(length));

        const Types::U8* source = static_cast<const Types::U8*>(data);
        bytes.insert(bytes.end(), source, source + length);
    }

    void Header(std::vector<Types::U8>& bytes, Types::U8 subtype, const Types::U8* destination)
    {
        bytes.clear();
        bytes.push_back(static_cast<Types::U8>((subtype << 4) | (WlanAir::TYPE_MANAGEMENT << 2)));
        bytes.push_back(0);
        Put16(bytes, 0);
        bytes.insert(bytes.end(), destination, destination + 6);
        bytes.insert(bytes.end(), WlanAir::BSSID, WlanAir::BSSID + 6);
        bytes.insert(bytes.end(), WlanAir::BSSID, WlanAir::BSSID + 6);
        Put16(bytes, static_cast<Types::U16>((gSequence++ & 0x0FFF) << 4));
    }

    void AddRates(std::vector<Types::U8>& bytes)
    {
        PutElement(bytes, ELEMENT_RATES, RATES, sizeof(RATES));
    }

    WlanAir::Frame Announcement(Types::U8 subtype, const Types::U8* destination, Types::U64 timestamp)
    {
        WlanAir::Frame frame;
        std::vector<Types::U8>& bytes = frame.bytes;
        const Types::U8 channel = WlanAir::CHANNEL;
        const Types::U8 erp = 0;
        const Types::U8 tim[4] = { 0, 1, 0, 0 };

        Header(bytes, subtype, destination);

        for (Types::U32 index = 0; index < 8; ++index) bytes.push_back(static_cast<Types::U8>(timestamp >> (index * 8)));

        Put16(bytes, WlanAir::BEACON_INTERVAL);
        Put16(bytes, CAPABILITIES);
        PutElement(bytes, ELEMENT_SSID, WlanAir::SSID, static_cast<Types::U32>(std::strlen(WlanAir::SSID)));
        AddRates(bytes);
        PutElement(bytes, ELEMENT_DS, &channel, 1);

        if (subtype == WlanAir::SUBTYPE_BEACON) PutElement(bytes, ELEMENT_TIM, tim, sizeof(tim));

        PutElement(bytes, ELEMENT_ERP, &erp, 1);
        PutElement(bytes, ELEMENT_EXTENDED_RATES, EXTENDED_RATES, sizeof(EXTENDED_RATES));
        return frame;
    }
}

WlanAir::Frame WlanAir::Beacon(Types::U64 timestamp)
{
    return Announcement(SUBTYPE_BEACON, BROADCAST, timestamp);
}

WlanAir::Frame WlanAir::ProbeResponse(const Types::U8* station, Types::U64 timestamp)
{
    return Announcement(SUBTYPE_PROBE_RESPONSE, station, timestamp);
}

WlanAir::Frame WlanAir::AuthResponse(const Types::U8* station, Types::U16 algorithm, Types::U16 sequence)
{
    Frame frame;

    Header(frame.bytes, SUBTYPE_AUTH, station);
    Put16(frame.bytes, algorithm);
    Put16(frame.bytes, static_cast<Types::U16>(sequence + 1));
    Put16(frame.bytes, 0);
    return frame;
}

WlanAir::Frame WlanAir::AssocResponse(const Types::U8* station, bool reassociation)
{
    Frame frame;

    Header(frame.bytes, reassociation ? SUBTYPE_REASSOC_RESPONSE : SUBTYPE_ASSOC_RESPONSE, station);
    Put16(frame.bytes, CAPABILITIES);
    Put16(frame.bytes, 0);
    Put16(frame.bytes, static_cast<Types::U16>(0xC000 | ASSOCIATION_ID));
    AddRates(frame.bytes);
    PutElement(frame.bytes, ELEMENT_EXTENDED_RATES, EXTENDED_RATES, sizeof(EXTENDED_RATES));
    return frame;
}

bool WlanAir::Classify(const Types::U8* frame, Types::U32 length, Types::U8& type, Types::U8& subtype)
{
    if (length < HEADER_BYTES) return false;

    type = (frame[0] >> 2) & 0x3;
    subtype = (frame[0] >> 4) & 0xF;
    return true;
}

bool WlanAir::AddressedToAp(const Types::U8* frame, Types::U32 length)
{
    if (length < HEADER_BYTES) return false;

    return std::memcmp(frame + 4, BSSID, 6) == 0 || std::memcmp(frame + 4, BROADCAST, 6) == 0;
}
