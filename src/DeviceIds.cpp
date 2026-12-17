#include "DeviceIds.hpp"

#include "Crypto.hpp"
#include "DynamicPartitions.hpp"
#include "Erofs.hpp"

#include <cstdio>
#include <cstring>

struct PropertySlot
{
    DeviceIds::Slot slot;
    const char* name;
};

static constexpr PropertySlot PROPERTY_SLOTS[] = {
    { DeviceIds::Slot::Brand, "brand" },
    { DeviceIds::Slot::Device, "device" },
    { DeviceIds::Slot::Product, "name" },
    { DeviceIds::Slot::Manufacturer, "manufacturer" },
    { DeviceIds::Slot::Model, "model" },
};

static DeviceIds::Values gCommandLineValues = {};

static DeviceIds::DiskRead gPartitionRead = nullptr;
static const DynamicPartitions::Partition* gPartition = nullptr;

static bool PartitionRead(void*, Types::U64 offset, void* destination, Types::U64 length)
{
    return DynamicPartitions::Read(gPartitionRead, *gPartition, offset, destination, length);
}

static bool FindProperty(const char* text, Types::U64 length, const char* key, const char*& value, Types::U64& valueLength)
{
    const Types::U64 keyLength = std::strlen(key);
    Types::U64 line = 0;
    bool found = false;

    while (line < length)
    {
        Types::U64 end = line;

        while (end < length && text[end] != '\n') ++end;

        Types::U64 start = line;

        while (start < end && (text[start] == ' ' || text[start] == '\t')) ++start;

        if (end - start > keyLength && std::memcmp(text + start, key, keyLength) == 0 && text[start + keyLength] == '=')
        {
            Types::U64 stop = end;

            while (stop > start + keyLength + 1 && (text[stop - 1] == '\r' || text[stop - 1] == ' ' || text[stop - 1] == '\t')) --stop;

            value = text + start + keyLength + 1;
            valueLength = stop - (start + keyLength + 1);
            found = true;
        }

        line = end + 1;
    }

    return found;
}

void DeviceIds::Clear(DeviceIds::Values& values)
{
    std::memset(&values, 0, sizeof(values));
}

bool DeviceIds::Set(DeviceIds::Values& values, DeviceIds::Slot slot, const char* value, Types::U64 length)
{
    const Types::U32 index = static_cast<Types::U32>(slot);

    if (index >= DeviceIds::SLOT_COUNT || value == nullptr) return false;
    if (length == 0 || length >= DeviceIds::MAX_VALUE_BYTES) return false;

    std::memset(values.ids[index], 0, DeviceIds::MAX_VALUE_BYTES);
    std::memcpy(values.ids[index], value, static_cast<std::size_t>(length));

    return true;
}

const char* DeviceIds::Get(const DeviceIds::Values& values, DeviceIds::Slot slot)
{
    const Types::U32 index = static_cast<Types::U32>(slot);

    if (index >= DeviceIds::SLOT_COUNT) return "";

    return values.ids[index];
}

bool DeviceIds::Empty(const DeviceIds::Values& values)
{
    for (Types::U32 index = 0; index < DeviceIds::SLOT_COUNT; ++index)
    {
        if (values.ids[index][0] != 0) return false;
    }

    return true;
}

void DeviceIds::Digest(const DeviceIds::Values& values, Types::U8* digest)
{
    Crypto::Hash(Crypto::Digest::Sha256, reinterpret_cast<const Types::U8*>(&values), sizeof(values), digest);
}

bool DeviceIds::SerialFromCommandLine(const char* commandLine, DeviceIds::Values& values)
{
    if (commandLine == nullptr) return false;

    const Types::U64 argumentLength = std::strlen(DeviceIds::SERIAL_ARGUMENT);
    const char* cursor = commandLine;

    while ((cursor = std::strstr(cursor, DeviceIds::SERIAL_ARGUMENT)) != nullptr)
    {
        if (cursor != commandLine && cursor[-1] != ' ')
        {
            cursor += argumentLength;
            continue;
        }

        const char* value = cursor + argumentLength;
        Types::U64 length = 0;

        while (value[length] != 0 && value[length] != ' ') ++length;

        return DeviceIds::Set(values, DeviceIds::Slot::Serial, value, length);
    }

    return false;
}

bool DeviceIds::ParseVendorProperties(const char* text, Types::U64 length, DeviceIds::Values& values)
{
    bool any = false;

    for (const PropertySlot& entry : PROPERTY_SLOTS)
    {
        char key[96];
        const char* value = nullptr;
        Types::U64 valueLength = 0;

        std::snprintf(key, sizeof(key), DeviceIds::ATTESTATION_PROPERTY_FORMAT, entry.name);

        if (!FindProperty(text, length, key, value, valueLength) || valueLength == 0)
        {
            std::snprintf(key, sizeof(key), DeviceIds::VENDOR_PROPERTY_FORMAT, entry.name);

            if (!FindProperty(text, length, key, value, valueLength)) continue;
        }

        if (DeviceIds::Set(values, entry.slot, value, valueLength)) any = true;
    }

    return any;
}

bool DeviceIds::ReadVendorProperties(DeviceIds::DiskRead read, Types::U64 superOffset, Types::U64 superLength, DeviceIds::Values& values)
{
    DynamicPartitions::Partition partition = {};
    std::vector<Types::U8> text;

    if (!DynamicPartitions::Find(read, superOffset, superLength, DeviceIds::VENDOR_PARTITION, partition)) return false;

    gPartitionRead = read;
    gPartition = &partition;

    const Erofs::Image image = { PartitionRead, nullptr };
    const bool loaded = Erofs::ReadFile(image, DeviceIds::VENDOR_PROPERTIES, text);

    gPartitionRead = nullptr;
    gPartition = nullptr;

    if (!loaded) return false;

    return DeviceIds::ParseVendorProperties(reinterpret_cast<const char*>(text.data()), text.size(), values);
}

void DeviceIds::SetCommandLine(const char* commandLine)
{
    DeviceIds::Clear(gCommandLineValues);
    DeviceIds::SerialFromCommandLine(commandLine, gCommandLineValues);
}

const DeviceIds::Values& DeviceIds::CommandLineValues()
{
    return gCommandLineValues;
}
