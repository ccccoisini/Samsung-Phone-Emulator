#pragma once

#include "Types.hpp"

#include <vector>

namespace DeviceIds
{
    static constexpr Types::U32 MAX_VALUE_BYTES = 64;
    static constexpr Types::U32 DIGEST_BYTES = 32;
    static constexpr const char* SERIAL_ARGUMENT = "androidboot.serialno=";
    static constexpr const char* SUPER_PARTITION = "super";
    static constexpr const char* VENDOR_PARTITION = "vendor";
    static constexpr const char* VENDOR_PROPERTIES = "/build.prop";
    static constexpr const char* ATTESTATION_PROPERTY_FORMAT = "ro.product.%s_for_attestation";
    static constexpr const char* VENDOR_PROPERTY_FORMAT = "ro.product.vendor.%s";

    enum class Slot : Types::U32
    {
        Brand = 0,
        Device,
        Product,
        Serial,
        Imei,
        SecondImei,
        Meid,
        Manufacturer,
        Model,
        Count,
    };

    static constexpr Types::U32 SLOT_COUNT = static_cast<Types::U32>(Slot::Count);

    struct Values
    {
        char ids[SLOT_COUNT][MAX_VALUE_BYTES];
    };

    using DiskRead = bool (*)(Types::U64 offset, void* destination, Types::U64 length);

    void Clear(Values& values);
    bool Set(Values& values, Slot slot, const char* value, Types::U64 length);
    const char* Get(const Values& values, Slot slot);
    bool Empty(const Values& values);
    void Digest(const Values& values, Types::U8* digest);

    bool SerialFromCommandLine(const char* commandLine, Values& values);
    bool ParseVendorProperties(const char* text, Types::U64 length, Values& values);
    bool ReadVendorProperties(DiskRead read, Types::U64 superOffset, Types::U64 superLength, Values& values);

    void SetCommandLine(const char* commandLine);
    const Values& CommandLineValues();
}
