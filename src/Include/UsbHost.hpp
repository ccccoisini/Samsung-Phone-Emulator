#pragma once

#include "Dwc3.hpp"
#include "Types.hpp"

namespace UsbHost
{
    static constexpr Types::U32 DEFAULT_ADB_PORT = 5555;
    static constexpr Types::U32 LAST_EMULATOR_ADB_PORT = 5585;
    static constexpr Types::U32 ADB_SERVER_PORT = 5037;
    static constexpr const char* ADB_PORT_ENV = "DM2Q_USB_ADB_PORT";
    static constexpr const char* CABLE_ATTACHED_ENV = "DM2Q_USB_CABLE_ATTACHED";
    static constexpr const char* ADB_SERVER_PORT_ENV = "ANDROID_ADB_SERVER_PORT";
    static constexpr const char* EMULATOR_REGISTRATION = "host:emulator:";

    static constexpr Types::U32 CONTROL_BUFFER_BYTES = 1024;
    static constexpr Types::U32 PACKET_BYTES = 1024;
    static constexpr Types::U32 PACKETS_PER_POLL = 512;
    static constexpr Types::U32 CONTROL_STEPS_PER_POLL = 64;
    static constexpr Types::U32 CONTROL_RETRY_LIMIT = 3;
    static constexpr Types::U64 CONTROL_TIMEOUT_NS = 2000000000ull;
    static constexpr Types::U32 DEVICE_ADDRESS = 1;

    static constexpr Types::U32 ADB_HEADER_BYTES = 24;
    static constexpr Types::U32 ADB_COMMAND_BYTES = 4;
    static constexpr Types::U8 ADB_CONNECT_COMMAND[ADB_COMMAND_BYTES] = { 'C', 'N', 'X', 'N' };
    static constexpr Types::U32 ADB_LENGTH_OFFSET = 12;
    static constexpr Types::U32 ADB_MAX_PAYLOAD = 1024 * 1024;
    static constexpr Types::U32 TCP_BUFFER_BYTES = 2 * 1024 * 1024;

    static constexpr Types::U8 ADB_CLASS = 0xFF;
    static constexpr Types::U8 ADB_SUBCLASS = 0x42;
    static constexpr Types::U8 ADB_PROTOCOL = 0x01;

    static constexpr Types::U8 REQUEST_GET_DESCRIPTOR = 6;
    static constexpr Types::U8 REQUEST_SET_ADDRESS = 5;
    static constexpr Types::U8 REQUEST_SET_CONFIGURATION = 9;
    static constexpr Types::U8 DESCRIPTOR_DEVICE = 1;
    static constexpr Types::U8 DESCRIPTOR_CONFIGURATION = 2;
    static constexpr Types::U8 DESCRIPTOR_INTERFACE = 4;
    static constexpr Types::U8 DESCRIPTOR_ENDPOINT = 5;
    static constexpr Types::U8 ENDPOINT_BULK = 2;

    enum class Stage : Types::U32
    {
        Detached = 0,
        DeviceDescriptorShort,
        SetAddress,
        DeviceDescriptor,
        ConfigurationHeader,
        Configuration,
        SetConfiguration,
        Configured,
        Failed
    };

    enum class ControlState : Types::U32
    {
        Idle = 0,
        Setup,
        Data,
        Status,
        Done,
        Stalled
    };

    struct Config
    {
        Dwc3::Config controller;
        bool cableAttached;
        bool listenOnHost;
        bool announceToServer;
        Types::U32 adbPort;
        Types::U32 serverPort;
    };

    struct SavedState
    {
        Dwc3::SavedState controller;
        Types::U32 cable;
        Types::U32 stage;
        Types::U32 controlState;
        Types::U32 retries;
        Types::U8 setup[8];
        Types::U8 controlBuffer[CONTROL_BUFFER_BYTES];
        Types::U32 controlLength;
        Types::U32 controlExpected;
        Types::U32 configurationValue;
        Types::U32 configurationLength;
        Types::U32 adbIn;
        Types::U32 adbOut;
        Types::U32 adbInterface;
    };

    Config DefaultConfig();

    Types::Status Initialise(const Config& config);
    void Shutdown();
    bool IsInitialised();
    Types::U32 RegionCount();

    void Poll();

    void SetCable(bool attached);
    void RequestCable(bool attached);
    bool CableAttached();
    Stage CurrentStage();
    bool AdbReady();
    Types::U32 AdbPort();
    Types::U64 BytesToDevice();
    Types::U64 BytesFromDevice();

    bool ParseConfiguration(const Types::U8* bytes, Types::U32 length, Types::U32& configurationValue, Types::U32& adbInterface,
                            Types::U32& adbIn, Types::U32& adbOut);

    void SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
