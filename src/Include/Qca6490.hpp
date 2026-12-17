#pragma once

#include "Types.hpp"
#include "Hci.hpp"
#include "HsUart.hpp"

namespace Qca6490
{
    static constexpr Types::U8 IBS_WAKE_IND = 0xFD;
    static constexpr Types::U8 IBS_WAKE_ACK = 0xFC;
    static constexpr Types::U8 IBS_SLEEP_IND = 0xFE;

    static constexpr Types::U32 OUTPUT_BYTES = 16384;
    static constexpr Types::U32 PACKET_BYTES = 4 + 1024 + 4;
    static constexpr Types::U64 IBS_IDLE_NANOS = 10000000ull;
    static constexpr Types::U64 IBS_WAKE_RETRANSMIT_NANOS = 10000000ull;

    static constexpr Types::U8 DEFAULT_BD_ADDR[6] = { 0xAD, 0x5A, 0x00, 0x00, 0x00, 0x00 };

    static constexpr Types::U16 OPCODE_EDL_PATCH = 0xFC00;
    static constexpr Types::U16 OPCODE_PRE_SHUTDOWN = 0xFC08;
    static constexpr Types::U16 OPCODE_OTP_ACCESS = 0xFC09;
    static constexpr Types::U16 OPCODE_ENHANCED_LOG = 0xFC17;
    static constexpr Types::U16 OPCODE_ADDON_FEATURES = 0xFC1D;
    static constexpr Types::U16 OPCODE_SET_BAUDRATE = 0xFC48;

    static constexpr Types::U8 EDL_PATCH_VERSION = 0x19;
    static constexpr Types::U8 EDL_TLV_DOWNLOAD = 0x1E;
    static constexpr Types::U8 EDL_BUILD_INFO = 0x20;
    static constexpr Types::U8 EDL_BOARD_ID = 0x23;

    static constexpr Types::U8 TLV_TYPE_PATCH = 1;
    static constexpr Types::U8 TLV_TYPE_NVM = 2;
    static constexpr Types::U32 TLV_PATCH_DOWNLOAD_MODE_OFFSET = 14;
    static constexpr Types::U8 DOWNLOAD_MODE_SKIP_EVENTS = 3;
    static constexpr Types::U32 NVM_ENTRY_HEADER_BYTES = 12;
    static constexpr Types::U16 NVM_TAG_BD_ADDR = 2;
    static constexpr Types::U16 NVM_TAG_UART_BAUD = 0x11;
    static constexpr Types::U16 NVM_TAG_SIBS = 0x1B;

    static constexpr Types::U32 PRODUCT_ID = 0x00000013;
    static constexpr Types::U16 ROM_VERSION = 0x0201;
    static constexpr Types::U32 SOC_ID = 0x400C0210;
    static constexpr Types::U16 PATCHED_VERSION = 0x0589;
    static constexpr Types::U8 BOARD_ID_MSB = 0x00;
    static constexpr Types::U8 BOARD_ID_LSB = 0x9A;
    static constexpr const char* BUILD_LABEL = "BTFW.HSP.2.1.0-00589-PATCHZ-1";
    static constexpr Types::U8 BAUD_3M2_INDEX = 0x11;
    static constexpr Types::U8 BAUD_EVENT_SUBCODE = 0x92;

    static constexpr Types::U32 NVM_IMAGE_BYTES = 8192;

    enum class ParseState : Types::U32
    {
        Idle = 0,
        Header,
        Payload,
        Discard
    };

    enum class TxState : Types::U32
    {
        Awake = 0,
        WaitingForAck,
        Asleep
    };

    struct Ring
    {
        Types::U8 bytes[OUTPUT_BYTES];
        Types::U32 head;
        Types::U32 count;
    };

    struct State
    {
        Types::U32 powered;
        Types::U32 ibsActive;
        Types::U32 txState;
        Types::U32 parseState;
        Types::U32 packetType;
        Types::U32 headerBytes;
        Types::U32 expected;
        Types::U32 received;
        Types::U32 discardRemaining;
        Types::U8 packet[PACKET_BYTES];
        Ring ready;
        Ring held;
        Types::U64 idleSinceNanos;
        Types::U64 wakeSentNanos;
        Types::U32 rampatchLoaded;
        Types::U32 nvmLoaded;
        Types::U32 tlvType;
        Types::U32 tlvTotal;
        Types::U32 tlvReceived;
        Types::U32 tlvSkipEvents;
        Types::U32 tlvSegments;
        Types::U32 baudIndex;
        Types::U32 nvmBaudIndex;
        Types::U32 nvmSibs;
        Types::U8 nvmImage[NVM_IMAGE_BYTES];
        Types::U64 powerCycles;
        Types::U64 commandsReceived;
        Types::U64 vendorCommandsReceived;
        Types::U64 ibsWakes;
        Types::U64 droppedBytes;
        Hci::State hci;
    };

    struct Config
    {
        HsUart::Config uart;
        Types::U32 enableGpio;
        Types::U32 switchControlGpio;
        bool attachTlmm;
    };

    Config DefaultConfig();

    Types::Status Initialise(const Config& config);
    void Shutdown();
    bool IsInitialised();
    Types::U32 RegionCount();

    void SetPower(bool on);
    bool Powered();

    void ReceiveFromHost(const Types::U8* bytes, Types::U32 length);
    Types::U32 PendingToHost();
    Types::U32 TakeToHost(Types::U8* bytes, Types::U32 capacity);

    void Poll();
    void PollAt(Types::U64 nowNanos);

    const State& Current();
    void SetBdAddr(const Types::U8* address);

    struct SavedState
    {
        State controller;
        HsUart::SavedState uart;
    };

    void SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
