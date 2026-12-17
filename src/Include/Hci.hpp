#pragma once

#include "Types.hpp"

namespace Hci
{
    static constexpr Types::U8 PACKET_COMMAND = 0x01;
    static constexpr Types::U8 PACKET_ACL = 0x02;
    static constexpr Types::U8 PACKET_SCO = 0x03;
    static constexpr Types::U8 PACKET_EVENT = 0x04;
    static constexpr Types::U8 PACKET_ISO = 0x05;

    static constexpr Types::U8 EVENT_INQUIRY_COMPLETE = 0x01;
    static constexpr Types::U8 EVENT_CONNECTION_COMPLETE = 0x03;
    static constexpr Types::U8 EVENT_REMOTE_NAME_REQUEST_COMPLETE = 0x07;
    static constexpr Types::U8 EVENT_COMMAND_COMPLETE = 0x0E;
    static constexpr Types::U8 EVENT_COMMAND_STATUS = 0x0F;
    static constexpr Types::U8 EVENT_HARDWARE_ERROR = 0x10;
    static constexpr Types::U8 EVENT_LE_META = 0x3E;
    static constexpr Types::U8 EVENT_VENDOR = 0xFF;

    static constexpr Types::U8 LE_CONNECTION_COMPLETE = 0x01;
    static constexpr Types::U8 LE_READ_LOCAL_P256_PUBLIC_KEY_COMPLETE = 0x08;
    static constexpr Types::U8 LE_GENERATE_DHKEY_COMPLETE = 0x09;
    static constexpr Types::U8 LE_ENHANCED_CONNECTION_COMPLETE = 0x0A;
    static constexpr Types::U8 LE_PERIODIC_ADVERTISING_SYNC_ESTABLISHED = 0x0E;
    static constexpr Types::U8 LE_SCAN_TIMEOUT = 0x11;
    static constexpr Types::U8 LE_ADVERTISING_SET_TERMINATED = 0x12;

    static constexpr Types::U8 STATUS_SUCCESS = 0x00;
    static constexpr Types::U8 STATUS_UNKNOWN_COMMAND = 0x01;
    static constexpr Types::U8 STATUS_UNKNOWN_CONNECTION = 0x02;
    static constexpr Types::U8 STATUS_PAGE_TIMEOUT = 0x04;
    static constexpr Types::U8 STATUS_MEMORY_EXCEEDED = 0x07;
    static constexpr Types::U8 STATUS_COMMAND_DISALLOWED = 0x0C;
    static constexpr Types::U8 STATUS_INVALID_PARAMETERS = 0x12;
    static constexpr Types::U8 STATUS_ADVERTISING_TIMEOUT = 0x3C;
    static constexpr Types::U8 STATUS_UNKNOWN_ADVERTISING_IDENTIFIER = 0x42;
    static constexpr Types::U8 STATUS_OPERATION_CANCELLED_BY_HOST = 0x44;

    static constexpr Types::U8 HCI_VERSION = 0x0B;
    static constexpr Types::U16 HCI_REVISION = 0x0000;
    static constexpr Types::U8 LMP_VERSION = 0x0B;
    static constexpr Types::U16 MANUFACTURER_QUALCOMM = 0x001D;
    static constexpr Types::U16 LMP_SUBVERSION = 0x2121;

    static constexpr Types::U16 ACL_DATA_PACKET_LENGTH = 1024;
    static constexpr Types::U8 SCO_DATA_PACKET_LENGTH = 60;
    static constexpr Types::U16 ACL_DATA_PACKETS = 8;
    static constexpr Types::U16 SCO_DATA_PACKETS = 8;
    static constexpr Types::U16 LE_ACL_DATA_PACKET_LENGTH = 251;
    static constexpr Types::U8 LE_ACL_DATA_PACKETS = 15;

    static constexpr Types::U32 MAX_PARAMETER_BYTES = 255;
    static constexpr Types::U32 MAX_EVENT_BYTES = 2 + 255;
    static constexpr Types::U32 LOCAL_NAME_BYTES = 248;
    static constexpr Types::U32 EIR_BYTES = 240;
    static constexpr Types::U32 LEGACY_ADV_DATA_BYTES = 31;
    static constexpr Types::U32 FILTER_ACCEPT_LIST_SIZE = 32;
    static constexpr Types::U32 RESOLVING_LIST_SIZE = 32;
    static constexpr Types::U32 PERIODIC_ADVERTISER_LIST_SIZE = 8;
    static constexpr Types::U32 ADVERTISING_SETS = 16;
    static constexpr Types::U32 MAX_ADVERTISING_DATA_BYTES = 1650;
    static constexpr Types::U32 SUPPORTED_COMMAND_BYTES = 64;
    static constexpr Types::U8 MAX_FEATURE_PAGE = 2;
    static constexpr Types::U8 SUPPORTED_IAC = 2;
    static constexpr Types::U16 MAX_LE_DATA_OCTETS = 251;
    static constexpr Types::U16 MAX_LE_DATA_TIME = 17040;
    static constexpr Types::I8 ADVERTISING_TX_POWER = 9;
    static constexpr Types::I8 MIN_LE_TX_POWER = -20;
    static constexpr Types::I8 MAX_LE_TX_POWER = 9;

    static constexpr Types::U64 INQUIRY_UNIT_NANOS = 1280000000ull;
    static constexpr Types::U64 BASEBAND_SLOT_NANOS = 625000ull;
    static constexpr Types::U64 SCAN_DURATION_UNIT_NANOS = 10000000ull;

    struct AdvertisingSet
    {
        Types::U8 used;
        Types::U8 enabled;
        Types::U8 handle;
        Types::U8 hasRandomAddress;
        Types::U8 periodicConfigured;
        Types::U8 periodicEnabled;
        Types::U8 maxEvents;
        Types::U64 endNanos;
        Types::U8 randomAddress[6];
        Types::U16 properties;
        Types::U16 dataLength;
        Types::U16 scanResponseLength;
        Types::U8 data[MAX_ADVERTISING_DATA_BYTES];
        Types::U8 scanResponse[MAX_ADVERTISING_DATA_BYTES];
    };

    struct Timers
    {
        Types::U64 inquiryEndNanos;
        Types::U64 pageEndNanos;
        Types::U64 remoteNameEndNanos;
        Types::U64 leScanEndNanos;
        Types::U8 inquiryActive;
        Types::U8 pageActive;
        Types::U8 remoteNameActive;
        Types::U8 leConnecting;
        Types::U8 leConnectingExtended;
        Types::U8 periodicSyncPending;
        Types::U8 pageAddress[6];
        Types::U8 remoteNameAddress[6];
    };

    struct State
    {
        Types::U8 bdAddr[6];
        Types::U8 eventMask[8];
        Types::U8 eventMaskPage2[8];
        Types::U8 leEventMask[8];
        Types::U8 localName[LOCAL_NAME_BYTES];
        Types::U8 classOfDevice[3];
        Types::U8 eir[EIR_BYTES];
        Types::U8 eirFec;
        Types::U8 scanEnable;
        Types::U16 connectionAcceptTimeout;
        Types::U16 pageTimeout;
        Types::U16 pageScanInterval;
        Types::U16 pageScanWindow;
        Types::U16 inquiryScanInterval;
        Types::U16 inquiryScanWindow;
        Types::U8 authenticationEnable;
        Types::U16 voiceSetting;
        Types::U8 inquiryScanType;
        Types::U8 inquiryMode;
        Types::U8 pageScanType;
        Types::U8 simplePairingMode;
        Types::U8 simplePairingDebugMode;
        Types::U8 leHostSupported;
        Types::U8 secureConnectionsHost;
        Types::U8 erroneousDataReporting;
        Types::U8 synchronousFlowControl;
        Types::U8 controllerToHostFlowControl;
        Types::U16 defaultLinkPolicy;
        Types::I8 inquiryTxPower;
        Types::U8 pinType;
        Types::U8 iacCount;
        Types::U8 iacLaps[SUPPORTED_IAC][3];
        Types::U16 extendedPageTimeout;
        Types::U16 extendedInquiryLength;
        Types::U8 leRandomAddress[6];
        Types::U8 legacyAdvertisingParameters[15];
        Types::U8 legacyAdvertisingData[LEGACY_ADV_DATA_BYTES + 1];
        Types::U8 legacyScanResponseData[LEGACY_ADV_DATA_BYTES + 1];
        Types::U8 legacyAdvertisingEnable;
        Types::U8 legacyScanParameters[7];
        Types::U8 leScanEnable;
        Types::U8 extendedScanParameters[13];
        Types::U8 extendedScanEnable;
        Types::U8 filterAcceptList[FILTER_ACCEPT_LIST_SIZE][7];
        Types::U8 filterAcceptUsed[FILTER_ACCEPT_LIST_SIZE];
        Types::U8 resolvingList[RESOLVING_LIST_SIZE][39];
        Types::U8 resolvingUsed[RESOLVING_LIST_SIZE];
        Types::U8 periodicAdvertiserList[PERIODIC_ADVERTISER_LIST_SIZE][8];
        Types::U8 periodicAdvertiserUsed[PERIODIC_ADVERTISER_LIST_SIZE];
        Types::U8 addressResolutionEnable;
        Types::U16 rpaTimeout;
        Types::U16 suggestedMaxTxOctets;
        Types::U16 suggestedMaxTxTime;
        Types::U8 defaultPhyAll;
        Types::U8 defaultPhyTx;
        Types::U8 defaultPhyRx;
        Types::U8 hostFeatureBits[8];
        Types::U8 legacyAdvertisingUsed;
        Types::U8 extendedAdvertisingUsed;
        AdvertisingSet advertisingSets[ADVERTISING_SETS];
        Timers timers;
        Types::U64 randomState;
        Types::U64 commandCount;
        Types::U64 unknownCommandCount;
        Types::U16 lastUnknownOpcode;
    };

    using EventSink = void (*)(void* context, const Types::U8* packet, Types::U32 length);

    void ResetState(State& state, const Types::U8* bdAddr);

    void HandleCommand(State& state, Types::U64 nowNanos, Types::U16 opcode, const Types::U8* parameters, Types::U8 length, EventSink sink,
                       void* context);
    void Poll(State& state, Types::U64 nowNanos, EventSink sink, void* context);

    void SendCommandComplete(Types::U16 opcode, const Types::U8* returnParameters, Types::U32 length, EventSink sink, void* context);
    void SendCommandStatus(Types::U16 opcode, Types::U8 status, EventSink sink, void* context);
    void SendEvent(Types::U8 code, const Types::U8* parameters, Types::U32 length, EventSink sink, void* context);

    bool IsSupportedCommand(Types::U16 opcode);
    void SupportedCommands(Types::U8* bitmap);
    void LocalFeatures(const State& state, Types::U8 page, Types::U8* features);
    void LeFeatures(Types::U8* features);

    bool EventEnabled(const State& state, Types::U8 code);
    bool LeEventEnabled(const State& state, Types::U8 subevent);
}
