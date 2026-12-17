#include "WlanWmi.hpp"

#include "Log.hpp"
#include "Memory.hpp"
#include "WlanAir.hpp"
#include "WlanFw.hpp"
#include "WlanHtt.hpp"

#include <cstring>

namespace
{
    constexpr Types::U32 TAG_ARRAY_UINT32 = 16;
    constexpr Types::U32 TAG_ARRAY_STRUCT = 18;
    constexpr Types::U32 TAG_ARRAY_FIXED_STRUCT = 19;
    constexpr Types::U32 TAG_SERVICE_READY = 32;
    constexpr Types::U32 TAG_HAL_REG_CAPABILITIES = 33;
    constexpr Types::U32 TAG_READY = 35;

    constexpr Types::U32 TAG_SERVICE_AVAILABLE = 559;
    constexpr Types::U32 TAG_REG_CHANNEL_LIST = 609;
    constexpr Types::U32 TAG_REGULATORY_RULE = 610;

    constexpr Types::U32 EVENT_SERVICE_READY = 0x0001;
    constexpr Types::U32 EVENT_READY = 0x0002;
    constexpr Types::U32 EVENT_SERVICE_AVAILABLE = 0x0003;
    constexpr Types::U32 EVENT_REG_CHANNEL_LIST = 0x3A001;
    constexpr Types::U32 COMMAND_INIT = 0x0001;

    constexpr Types::U32 SERVICE_AVAILABLE_WORDS = 6;
    constexpr Types::U32 EXTENDED_SERVICE_WORDS = 4;
    constexpr Types::U32 EXTENDED_SERVICE_OFFSET = 128;
    constexpr Types::U32 REG_CHANNEL_LIST_WORDS = 15;
    constexpr Types::U32 REG_RULE_WORDS = 4;
    constexpr Types::U32 REG_FLAG_DFS = 1u << 3;
    constexpr Types::U32 COUNTRY_ALPHA2 = 'D' | ('E' << 8);
    constexpr Types::U32 DFS_REGION_ETSI = 2;
    constexpr Types::U32 REG_DOMAIN_CODE = 0x37;
    constexpr Types::U32 COUNTRY_ID = 276;
    constexpr Types::U32 TOTAL_PEERS = 33;
    constexpr Types::U32 MAX_AST_INDEX = 144;

    constexpr Types::U32 TAG_ARRAY_BYTE = 17;
    constexpr Types::U32 TAG_SCAN_EVENT = 36;
    constexpr Types::U32 TAG_VDEV_START_RESPONSE = 40;
    constexpr Types::U32 TAG_VDEV_STOPPED = 41;
    constexpr Types::U32 TAG_MGMT_RX = 44;
    constexpr Types::U32 TAG_IFACE_STATS_EVENT = 287;
    constexpr Types::U32 TAG_RADIO_STATS_EVENT = 288;
    constexpr Types::U32 TAG_PEER_STATS_EVENT = 289;
    constexpr Types::U32 TAG_RADIO_STATS = 291;
    constexpr Types::U32 TAG_PEER_STATS = 293;
    constexpr Types::U32 TAG_IFACE_STATS = 295;
    constexpr Types::U32 PEER_STATS_WORDS = 6;
    constexpr Types::U32 TAG_MGMT_TX_COMPLETION = 423;

    constexpr Types::U32 EVENT_SCAN = 0x3001;
    constexpr Types::U32 EVENT_VDEV_START_RESPONSE = 0x5001;
    constexpr Types::U32 EVENT_VDEV_STOPPED = 0x5002;
    constexpr Types::U32 EVENT_MGMT_RX = 0x7001;
    constexpr Types::U32 EVENT_MGMT_TX_COMPLETION = 0x7006;
    constexpr Types::U32 EVENT_IFACE_STATS = 0x16002;
    constexpr Types::U32 EVENT_PEER_STATS = 0x16003;
    constexpr Types::U32 EVENT_RADIO_STATS = 0x16004;

    constexpr Types::U32 COMMAND_START_SCAN = 0x3001;
    constexpr Types::U32 COMMAND_STOP_SCAN = 0x3002;
    constexpr Types::U32 COMMAND_VDEV_START = 0x5003;
    constexpr Types::U32 COMMAND_VDEV_RESTART = 0x5004;
    constexpr Types::U32 COMMAND_VDEV_STOP = 0x5006;
    constexpr Types::U32 COMMAND_MGMT_TX_SEND = 0x7008;
    constexpr Types::U32 COMMAND_PEER_CREATE = 0x6001;
    constexpr Types::U32 COMMAND_PEER_DELETE = 0x6002;
    constexpr Types::U32 FIRST_PEER_ID = 1;
    constexpr Types::U32 MAX_PEERS = 16;
    constexpr Types::U32 COMMAND_REQUEST_LINK_STATS = 0x16004;
    constexpr Types::U32 COMMAND_REQUEST_STATS = 0x16001;
    constexpr Types::U32 EVENT_UPDATE_STATS = 0x1D004;
    constexpr Types::U32 TAG_STATS_EVENT = 70;
    constexpr Types::U32 STATS_EVENT_FIXED_WORDS = 14;
    constexpr Types::U32 STATS_FIELD_ID = 1;
    constexpr Types::U32 STATS_FIELD_VDEVS = 3;
    constexpr Types::U32 STATS_FIELD_PEERS = 4;
    constexpr Types::U32 STATS_FIELD_PDEV = 8;
    constexpr Types::U32 STATS_FIELD_LAST_EVENT = 12;
    constexpr Types::U32 STATS_REQUEST_PEER = 0x1;
    constexpr Types::U32 STATS_REQUEST_VDEV = 0x8;
    constexpr Types::U32 STATS_LAST_EVENT = 0x80000001u;
    constexpr Types::U32 VDEV_STATS_RECORD_WORDS = 41;
    constexpr Types::U32 VDEV_STATS_BEACON_SNR = 1;
    constexpr Types::U32 VDEV_STATS_DATA_SNR = 2;
    constexpr Types::U32 VDEV_STATS_TX_RATE_HISTORY = 21;
    constexpr Types::U32 VDEV_STATS_BEACON_RSSI_HISTORY = 31;
    constexpr Types::U32 PEER_STATS_RECORD_WORDS = 5;
    constexpr Types::U32 STATION_RATE_KBPS = 54000;
    constexpr Types::U32 COMMAND_PDEV_SUSPEND = 0x11001;
    constexpr Types::U32 COMMAND_PDEV_RESUME = 0x11002;
    constexpr Types::U32 EVENT_PDEV_RESUME = 0x11001;
    constexpr Types::U32 TAG_PDEV_RESUME = 359;
    constexpr Types::U16 HTC_SUSPEND_COMPLETE = 6;

    constexpr Types::U32 SCAN_EVENT_STARTED = 0x1;
    constexpr Types::U32 SCAN_EVENT_COMPLETED = 0x2;
    constexpr Types::U32 SCAN_EVENT_FOREIGN_CHANNEL = 0x8;
    constexpr Types::U32 SCAN_REASON_COMPLETED = 0;
    constexpr Types::U32 SCAN_REASON_CANCELLED = 1;
    constexpr Types::U32 SCAN_EVENT_WORDS = 8;
    constexpr Types::U32 VDEV_START_RESPONSE_WORDS = 13;
    constexpr Types::U32 MGMT_RX_WORDS = 18;
    constexpr Types::U32 MGMT_TX_COMPLETION_WORDS = 11;
    constexpr Types::U32 LINK_STATS_FIXED_WORDS = 6;
    constexpr Types::U32 IFACE_STATS_FIXED_WORDS = 4;
    constexpr Types::U32 RADIO_STATS_WORDS = 78;
    constexpr Types::U32 IFACE_STATS_WORDS = 29;
    constexpr Types::U32 SERVICE_MGMT_TX_WMI = 76;
    constexpr Types::U32 SERVICE_BITS_PER_WORD = 4;
    constexpr Types::U32 MAX_PENDING = 16;
    constexpr Types::U32 MAX_PENDING_FRAME = 512;
    constexpr Types::U32 MAX_MGMT_FRAME = 2048;
    constexpr Types::U32 SCAN_STARTED_TICKS = 2;
    constexpr Types::U32 SCAN_CHANNEL_TICKS = 10;
    constexpr Types::U32 SCAN_COMPLETED_TICKS = 60;
    constexpr Types::U32 RESPONSE_TICKS = 2;
    constexpr Types::U32 BEACON_SNR = 50;
    constexpr Types::I32 BEACON_RSSI = -46;
    constexpr Types::U32 BEACON_RATE_KBPS = 1000;
    constexpr Types::U32 PHY_MODE_11G = 1;
    constexpr Types::U32 MICROSECONDS_PER_TICK = 2000;
    constexpr Types::U32 TARGET_PDEV_ID = 1;

    constexpr Types::U32 SERVICE_READY_WORDS = 33;
    constexpr Types::U32 HAL_REG_WORDS = 15;
    constexpr Types::U32 READY_WORDS = 19;
    constexpr Types::U32 SERVICE_BITMAP_WORDS = 32;
    constexpr Types::U32 ABI_WORDS = 6;
    constexpr Types::U32 MAX_LOGGED_COMMANDS = 128;
    constexpr Types::U32 LOGS_PER_COMMAND = 3;

    constexpr Types::U32 FW_BUILD_VERSION = 0x00100000;
    constexpr Types::U32 PHY_CAPABILITY_11AG = 3;
    constexpr Types::U32 RF_CHAINS = 2;
    constexpr Types::U32 HT_CAPABILITIES = 0x0000019B;
    constexpr Types::U32 VHT_CAPABILITIES = 0x339B79F2;
    constexpr Types::U32 VHT_MCS = 0x0000FFFA;
    constexpr Types::U32 MAX_TX_POWER = 30;
    constexpr Types::U32 MAX_BEACON_IE = 512;
    constexpr Types::U32 MAX_SCAN_CHANNELS = 64;
    constexpr Types::U32 CHAIN_MASK = 0x00030003;
    constexpr Types::U32 MSDU_DESCRIPTORS = 1024;
    constexpr Types::U32 WIRELESS_MODES = 0x0007FFFF;
    constexpr Types::U32 LOW_2GHZ = 2412;
    constexpr Types::U32 HIGH_2GHZ = 2484;
    constexpr Types::U32 LOW_5GHZ = 4900;
    constexpr Types::U32 HIGH_5GHZ = 5920;

    enum class Action : Types::U32
    {
        None,
        ScanStarted,
        ScanChannel,
        ScanCompleted,
        ManagementRx
    };

    struct Pending
    {
        Action action;
        Types::U64 due;
        Types::U32 frameLength;
        Types::U8 frame[MAX_PENDING_FRAME];
    };

    struct Peer
    {
        bool valid;
        Types::U32 vdevId;
        Types::U32 peerId;
        Types::U8 mac[6];
    };

    struct LoggedCommand
    {
        Types::U32 id;
        Types::U32 count;
    };

    struct Scan
    {
        bool active;
        Types::U32 scanId;
        Types::U32 requestor;
        Types::U32 vdevId;
    };

    struct State
    {
        bool started;
        bool ready;
        Types::U32 hostAbi[ABI_WORDS];
        LoggedCommand logged[MAX_LOGGED_COMMANDS];
        Types::U64 tick;
        Scan scan;
        Pending pending[MAX_PENDING];
        Types::U8 station[6];
        Peer peers[MAX_PEERS];
    };

    State gState = {};

    struct Event
    {
        std::vector<Types::U8> bytes;
    };

    bool ShouldLogCommand(Types::U32 id)
    {
        for (LoggedCommand& entry : gState.logged)
        {
            if (entry.count == 0)
            {
                entry.id = id;
                entry.count = 1;
                return true;
            }

            if (entry.id != id) continue;
            if (entry.count >= LOGS_PER_COMMAND) return false;

            ++entry.count;
            return true;
        }

        return false;
    }

    void Begin(Event& event, Types::U32 id)
    {
        event.bytes.clear();
        const Types::U32 header = id & 0x00FFFFFF;
        event.bytes.resize(4);
        std::memcpy(event.bytes.data(), &header, 4);
    }

    void AddTlv(Event& event, Types::U32 tag, const void* body, Types::U32 length)
    {
        const size_t offset = event.bytes.size();
        const Types::U32 header = (tag << 16) | (length & 0xFFFF);

        event.bytes.resize(offset + 4 + ((length + 3) & ~3u), 0);
        std::memcpy(event.bytes.data() + offset, &header, 4);

        if (length) std::memcpy(event.bytes.data() + offset + 4, body, length);
    }

    void AddStruct(Event& event, Types::U32 tag, const Types::U32* words, Types::U32 count)
    {
        AddTlv(event, tag, words + 1, (count - 1) * 4);
    }

    void Send(const Event& event)
    {
        Types::U32 id = 0;
        std::memcpy(&id, event.bytes.data(), 4);
        LOG_INFO(Log::Category::Device, "wlanwmi: event 0x%x length %u", id & 0xFFFFFF, static_cast<unsigned>(event.bytes.size()));
        WlanFw::SendService(WlanFw::SERVICE_WMI_CONTROL, event.bytes.data(), static_cast<Types::U32>(event.bytes.size()));
    }

    void SendServiceReady()
    {
        Types::U32 fixed[SERVICE_READY_WORDS] = {};

        fixed[1] = FW_BUILD_VERSION;
        fixed[8] = PHY_CAPABILITY_11AG;
        fixed[9] = 2;
        fixed[10] = RF_CHAINS;
        fixed[11] = HT_CAPABILITIES;
        fixed[12] = VHT_CAPABILITIES;
        fixed[13] = VHT_MCS;
        fixed[15] = MAX_TX_POWER;
        fixed[18] = MAX_BEACON_IE;
        fixed[20] = MAX_SCAN_CHANNELS;
        fixed[27] = 1;
        fixed[30] = CHAIN_MASK;
        fixed[32] = MSDU_DESCRIPTORS;

        Types::U32 regulatory[HAL_REG_WORDS] = {};

        regulatory[5] = WIRELESS_MODES;
        regulatory[6] = LOW_2GHZ;
        regulatory[7] = HIGH_2GHZ;
        regulatory[8] = LOW_5GHZ;
        regulatory[9] = HIGH_5GHZ;

        Types::U32 services[SERVICE_BITMAP_WORDS] = {};

        for (const Types::U32 service : { SERVICE_MGMT_TX_WMI })
        {
            services[service / SERVICE_BITS_PER_WORD] |= 1u << (service % SERVICE_BITS_PER_WORD);
        }

        Event event;
        Begin(event, EVENT_SERVICE_READY);
        AddStruct(event, TAG_SERVICE_READY, fixed, SERVICE_READY_WORDS);
        AddStruct(event, TAG_HAL_REG_CAPABILITIES, regulatory, HAL_REG_WORDS);
        AddTlv(event, TAG_ARRAY_UINT32, services, sizeof(services));
        AddTlv(event, TAG_ARRAY_STRUCT, nullptr, 0);
        AddTlv(event, TAG_ARRAY_UINT32, nullptr, 0);
        Send(event);

        Types::U32 available[SERVICE_AVAILABLE_WORDS] = {};
        Types::U32 extended[EXTENDED_SERVICE_WORDS] = {};

        available[1] = EXTENDED_SERVICE_OFFSET;

        Event segment;
        Begin(segment, EVENT_SERVICE_AVAILABLE);
        AddStruct(segment, TAG_SERVICE_AVAILABLE, available, SERVICE_AVAILABLE_WORDS);
        AddTlv(segment, TAG_ARRAY_UINT32, extended, sizeof(extended));
        Send(segment);
    }

    struct RegRule
    {
        Types::U32 startMhz;
        Types::U32 endMhz;
        Types::U32 bandwidth;
        Types::U32 power;
        Types::U32 flags;
    };

    constexpr RegRule TWO_GHZ_RULES[] = { { 2402, 2482, 40, 20, 0 } };
    constexpr RegRule FIVE_GHZ_RULES[] = { { 5170, 5250, 80, 23, 0 }, { 5250, 5330, 80, 20, REG_FLAG_DFS }, { 5490, 5710, 160, 27, REG_FLAG_DFS } };

    void AddRule(std::vector<Types::U32>& packed, const RegRule& rule)
    {
        packed.push_back((TAG_REGULATORY_RULE << 16) | ((REG_RULE_WORDS - 1) * 4));
        packed.push_back(rule.startMhz | (rule.endMhz << 16));
        packed.push_back(rule.bandwidth | (rule.power << 16));
        packed.push_back(rule.flags);
    }

    void SendRegulatory()
    {
        Types::U32 fixed[REG_CHANNEL_LIST_WORDS] = {};
        std::vector<Types::U32> packed;

        for (const RegRule& rule : TWO_GHZ_RULES) AddRule(packed, rule);
        for (const RegRule& rule : FIVE_GHZ_RULES) AddRule(packed, rule);

        fixed[3] = COUNTRY_ALPHA2;
        fixed[4] = DFS_REGION_ETSI;
        fixed[5] = REG_DOMAIN_CODE;
        fixed[6] = COUNTRY_ID;
        fixed[7] = 1;
        fixed[9] = 20;
        fixed[10] = 40;
        fixed[11] = 20;
        fixed[12] = 160;
        fixed[13] = sizeof(TWO_GHZ_RULES) / sizeof(TWO_GHZ_RULES[0]);
        fixed[14] = sizeof(FIVE_GHZ_RULES) / sizeof(FIVE_GHZ_RULES[0]);

        Event event;
        Begin(event, EVENT_REG_CHANNEL_LIST);
        AddStruct(event, TAG_REG_CHANNEL_LIST, fixed, REG_CHANNEL_LIST_WORDS);
        AddTlv(event, TAG_ARRAY_STRUCT, packed.data(), static_cast<Types::U32>(packed.size() * 4));
        AddTlv(event, TAG_ARRAY_STRUCT, nullptr, 0);
        Send(event);
    }

    void SendReady()
    {
        Types::U32 fixed[READY_WORDS] = {};

        std::memcpy(fixed + 1, gState.hostAbi, sizeof(gState.hostAbi));
        std::memcpy(fixed + 7, WlanWmi::MAC_ADDRESS, 4);
        std::memcpy(fixed + 8, WlanWmi::MAC_ADDRESS + 4, 2);
        fixed[12] = TOTAL_PEERS;
        fixed[14] = MAX_AST_INDEX;

        Event event;
        Begin(event, EVENT_READY);
        AddStruct(event, TAG_READY, fixed, READY_WORDS);
        AddTlv(event, TAG_ARRAY_FIXED_STRUCT, nullptr, 0);
        Send(event);
        gState.ready = true;
        SendRegulatory();
    }

    void HandleInit(const Types::U8* tlvs, Types::U32 length)
    {
        if (length >= 4 + 4 * ABI_WORDS) std::memcpy(gState.hostAbi, tlvs + 4, sizeof(gState.hostAbi));

        LOG_INFO(Log::Category::Device, "wlanwmi: init, host abi 0x%x 0x%x", gState.hostAbi[0], gState.hostAbi[1]);
        SendReady();
    }

    Types::U32 Word(const Types::U8* tlvs, Types::U32 length, Types::U32 index)
    {
        Types::U32 value = 0;

        if ((index + 1) * 4 <= length) std::memcpy(&value, tlvs + index * 4, 4);

        return value;
    }

    void Schedule(Action action, Types::U32 delay, const Types::U8* frame, Types::U32 frameLength)
    {
        for (Pending& pending : gState.pending)
        {
            if (pending.action != Action::None) continue;

            pending.action = action;
            pending.due = gState.tick + delay;
            pending.frameLength = frameLength < MAX_PENDING_FRAME ? frameLength : MAX_PENDING_FRAME;

            if (frame && pending.frameLength) std::memcpy(pending.frame, frame, pending.frameLength);

            return;
        }

        LOG_WARN(Log::Category::Device, "wlanwmi: pending action queue is full");
    }

    void CancelScanActions()
    {
        for (Pending& pending : gState.pending)
        {
            if (pending.action == Action::ScanStarted || pending.action == Action::ScanChannel || pending.action == Action::ScanCompleted)
            {
                pending.action = Action::None;
            }
        }
    }

    void SendScanEvent(Types::U32 kind, Types::U32 reason, Types::U32 frequency)
    {
        Types::U32 fixed[SCAN_EVENT_WORDS] = {};

        fixed[1] = kind;
        fixed[2] = reason;
        fixed[3] = frequency;
        fixed[4] = gState.scan.requestor;
        fixed[5] = gState.scan.scanId;
        fixed[6] = gState.scan.vdevId;

        Event event;
        Begin(event, EVENT_SCAN);
        AddStruct(event, TAG_SCAN_EVENT, fixed, SCAN_EVENT_WORDS);
        Send(event);
    }

    void SendManagementRx(const Types::U8* frame, Types::U32 length)
    {
        Types::U32 fixed[MGMT_RX_WORDS] = {};
        const Types::U64 timestamp = gState.tick * MICROSECONDS_PER_TICK;

        fixed[1] = WlanAir::CHANNEL;
        fixed[2] = BEACON_SNR;
        fixed[3] = BEACON_RATE_KBPS;
        fixed[4] = PHY_MODE_11G;
        fixed[5] = length;
        fixed[7] = BEACON_SNR;
        fixed[12] = static_cast<Types::U32>(BEACON_RSSI);
        fixed[13] = static_cast<Types::U32>(timestamp);
        fixed[14] = static_cast<Types::U32>(timestamp >> 32);
        fixed[16] = TARGET_PDEV_ID;
        fixed[17] = WlanAir::FREQUENCY_MHZ;

        Event event;
        Begin(event, EVENT_MGMT_RX);
        AddStruct(event, TAG_MGMT_RX, fixed, MGMT_RX_WORDS);
        AddTlv(event, TAG_ARRAY_BYTE, frame, length);
        Send(event);
    }

    void HandleStartScan(const Types::U8* tlvs, Types::U32 length)
    {
        if (gState.scan.active) CancelScanActions();

        gState.scan.active = true;
        gState.scan.scanId = Word(tlvs, length, 1);
        gState.scan.requestor = Word(tlvs, length, 2);
        gState.scan.vdevId = Word(tlvs, length, 3);
        LOG_INFO(Log::Category::Device, "wlanwmi: scan %u requestor 0x%x vdev %u", gState.scan.scanId, gState.scan.requestor,
                 gState.scan.vdevId);
        Schedule(Action::ScanStarted, SCAN_STARTED_TICKS, nullptr, 0);
        Schedule(Action::ScanChannel, SCAN_CHANNEL_TICKS, nullptr, 0);
        Schedule(Action::ScanCompleted, SCAN_COMPLETED_TICKS, nullptr, 0);
    }

    void HandleStopScan(const Types::U8* tlvs, Types::U32 length)
    {
        if (!gState.scan.active) return;

        CancelScanActions();
        SendScanEvent(SCAN_EVENT_COMPLETED, SCAN_REASON_CANCELLED, 0);
        gState.scan.active = false;
    }

    void HandleVdevStart(const Types::U8* tlvs, Types::U32 length, bool restart)
    {
        Types::U32 fixed[VDEV_START_RESPONSE_WORDS] = {};

        fixed[1] = Word(tlvs, length, 1);
        fixed[2] = Word(tlvs, length, 2);
        fixed[3] = restart ? 1 : 0;
        fixed[5] = 0x3;
        fixed[8] = 2;
        fixed[9] = 2;
        fixed[10] = MAX_TX_POWER;

        Event event;
        Begin(event, EVENT_VDEV_START_RESPONSE);
        AddStruct(event, TAG_VDEV_START_RESPONSE, fixed, VDEV_START_RESPONSE_WORDS);
        Send(event);
    }

    void HandleVdevStop(const Types::U8* tlvs, Types::U32 length)
    {
        const Types::U32 fixed[2] = { 0, Word(tlvs, length, 1) };

        Event event;
        Begin(event, EVENT_VDEV_STOPPED);
        AddStruct(event, TAG_VDEV_STOPPED, fixed, 2);
        Send(event);
    }

    void CompleteManagementTx(Types::U32 descriptor)
    {
        Types::U32 fixed[MGMT_TX_COMPLETION_WORDS] = {};

        fixed[1] = descriptor;
        fixed[3] = TARGET_PDEV_ID;

        Event event;
        Begin(event, EVENT_MGMT_TX_COMPLETION);
        AddStruct(event, TAG_MGMT_TX_COMPLETION, fixed, MGMT_TX_COMPLETION_WORDS);
        Send(event);
    }

    void HandleManagementTx(const Types::U8* tlvs, Types::U32 length)
    {
        const Types::U32 descriptor = Word(tlvs, length, 2);
        const Types::U64 address = Types::U64(Word(tlvs, length, 4)) | (Types::U64(Word(tlvs, length, 5)) << 32);
        Types::U32 frameLength = Word(tlvs, length, 6);

        if (frameLength > MAX_MGMT_FRAME) frameLength = MAX_MGMT_FRAME;

        std::vector<Types::U8> frame(frameLength, 0);

        if (frameLength) Memory::ReadBlock(address, frame.data(), frameLength);

        CompleteManagementTx(descriptor);

        Types::U8 type = 0;
        Types::U8 subtype = 0;

        if (!WlanAir::Classify(frame.data(), frameLength, type, subtype) || type != WlanAir::TYPE_MANAGEMENT) return;

        LOG_INFO(Log::Category::Device, "wlanwmi: management tx subtype %u length %u to %02x:%02x:%02x:%02x:%02x:%02x", subtype, frameLength,
                 frame[4], frame[5], frame[6], frame[7], frame[8], frame[9]);

        if (!WlanAir::AddressedToAp(frame.data(), frameLength)) return;

        std::memcpy(gState.station, frame.data() + 10, 6);

        WlanAir::Frame reply;

        if (subtype == WlanAir::SUBTYPE_AUTH && frameLength >= 30)
        {
            const Types::U16 algorithm = static_cast<Types::U16>(frame[24] | (frame[25] << 8));
            const Types::U16 sequence = static_cast<Types::U16>(frame[26] | (frame[27] << 8));
            reply = WlanAir::AuthResponse(gState.station, algorithm, sequence);
        }

        if (subtype == WlanAir::SUBTYPE_ASSOC_REQUEST) reply = WlanAir::AssocResponse(gState.station, false);
        if (subtype == WlanAir::SUBTYPE_REASSOC_REQUEST) reply = WlanAir::AssocResponse(gState.station, true);
        if (subtype == WlanAir::SUBTYPE_PROBE_REQUEST) reply = WlanAir::ProbeResponse(gState.station, gState.tick * MICROSECONDS_PER_TICK);

        if (reply.bytes.empty()) return;

        Schedule(Action::ManagementRx, RESPONSE_TICKS, reply.bytes.data(), static_cast<Types::U32>(reply.bytes.size()));
    }

    void PeerAddress(const Types::U8* tlvs, Types::U32 length, Types::U8* mac)
    {
        const Types::U32 low = Word(tlvs, length, 2);
        const Types::U32 high = Word(tlvs, length, 3);

        std::memcpy(mac, &low, 4);
        std::memcpy(mac + 4, &high, 2);
    }

    void HandlePeerCreate(const Types::U8* tlvs, Types::U32 length)
    {
        const Types::U32 vdevId = Word(tlvs, length, 1);
        Types::U8 mac[6] = {};

        PeerAddress(tlvs, length, mac);

        for (Types::U32 index = 0; index < MAX_PEERS; ++index)
        {
            Peer& peer = gState.peers[index];

            if (peer.valid) continue;

            peer.valid = true;
            peer.vdevId = vdevId;
            peer.peerId = FIRST_PEER_ID + index;
            std::memcpy(peer.mac, mac, 6);
            WlanHtt::SendPeerMap(vdevId, peer.peerId, mac);
            return;
        }

        LOG_WARN(Log::Category::Device, "wlanwmi: peer table full");
    }

    void HandlePeerDelete(const Types::U8* tlvs, Types::U32 length)
    {
        const Types::U32 vdevId = Word(tlvs, length, 1);
        Types::U8 mac[6] = {};

        PeerAddress(tlvs, length, mac);

        for (Peer& peer : gState.peers)
        {
            if (!peer.valid || peer.vdevId != vdevId || std::memcmp(peer.mac, mac, 6) != 0) continue;

            WlanHtt::SendPeerUnmap(peer.vdevId, peer.peerId);
            peer = {};
        }
    }

    void HandleLinkStats(const Types::U8* tlvs, Types::U32 length)
    {
        const Types::U32 request = Word(tlvs, length, 2);
        const Types::U32 vdev = Word(tlvs, length, 3);
        Types::U32 radioFixed[LINK_STATS_FIXED_WORDS] = {};
        Types::U32 radio[RADIO_STATS_WORDS] = {};

        radioFixed[1] = request;
        radioFixed[2] = 1;
        radio[0] = (TAG_RADIO_STATS << 16) | ((RADIO_STATS_WORDS - 1) * 4);

        Event radioEvent;
        Begin(radioEvent, EVENT_RADIO_STATS);
        AddStruct(radioEvent, TAG_RADIO_STATS_EVENT, radioFixed, LINK_STATS_FIXED_WORDS);
        AddTlv(radioEvent, TAG_ARRAY_STRUCT, radio, sizeof(radio));
        AddTlv(radioEvent, TAG_ARRAY_STRUCT, nullptr, 0);
        Send(radioEvent);

        Types::U32 ifaceFixed[IFACE_STATS_FIXED_WORDS] = {};
        Types::U32 iface[IFACE_STATS_WORDS] = {};

        ifaceFixed[1] = request;
        ifaceFixed[2] = vdev;
        iface[0] = (TAG_IFACE_STATS << 16) | ((IFACE_STATS_WORDS - 1) * 4);

        Event ifaceEvent;
        Begin(ifaceEvent, EVENT_IFACE_STATS);
        AddStruct(ifaceEvent, TAG_IFACE_STATS_EVENT, ifaceFixed, IFACE_STATS_FIXED_WORDS);
        AddTlv(ifaceEvent, TAG_ARRAY_STRUCT, iface, sizeof(iface));
        AddTlv(ifaceEvent, TAG_ARRAY_STRUCT, nullptr, 0);
        Send(ifaceEvent);

        Types::U32 peerFixed[LINK_STATS_FIXED_WORDS] = {};
        Types::U32 peer[PEER_STATS_WORDS] = {};

        peerFixed[1] = request;
        peerFixed[2] = 1;
        peer[0] = (TAG_PEER_STATS << 16) | ((PEER_STATS_WORDS - 1) * 4);
        std::memcpy(peer + 2, WlanAir::BSSID, 4);
        std::memcpy(peer + 3, WlanAir::BSSID + 4, 2);

        Event peerEvent;
        Begin(peerEvent, EVENT_PEER_STATS);
        AddStruct(peerEvent, TAG_PEER_STATS_EVENT, peerFixed, LINK_STATS_FIXED_WORDS);
        AddTlv(peerEvent, TAG_ARRAY_STRUCT, peer, sizeof(peer));
        AddTlv(peerEvent, TAG_ARRAY_STRUCT, nullptr, 0);
        Send(peerEvent);
    }

    void HandleRequestStats(const Types::U8* tlvs, Types::U32 length)
    {
        const Types::U32 statsId = Word(tlvs, length, 1);
        const bool vdev = (statsId & STATS_REQUEST_VDEV) != 0u;
        const bool peer = (statsId & STATS_REQUEST_PEER) != 0u;
        Types::U32 fixed[STATS_EVENT_FIXED_WORDS] = {};
        std::vector<Types::U32> data;

        fixed[STATS_FIELD_ID] = statsId;
        fixed[STATS_FIELD_VDEVS] = vdev ? 1u : 0u;
        fixed[STATS_FIELD_PEERS] = peer ? 1u : 0u;
        fixed[STATS_FIELD_PDEV] = Word(tlvs, length, 5);
        fixed[STATS_FIELD_LAST_EVENT] = STATS_LAST_EVENT;

        if (vdev)
        {
            Types::U32 record[VDEV_STATS_RECORD_WORDS] = {};

            record[0] = Word(tlvs, length, 2);
            record[VDEV_STATS_BEACON_SNR] = BEACON_SNR;
            record[VDEV_STATS_DATA_SNR] = BEACON_SNR;
            record[VDEV_STATS_TX_RATE_HISTORY] = STATION_RATE_KBPS;
            record[VDEV_STATS_BEACON_RSSI_HISTORY] = static_cast<Types::U32>(BEACON_RSSI);
            data.insert(data.end(), record, record + VDEV_STATS_RECORD_WORDS);
        }

        if (peer)
        {
            const Types::U32 record[PEER_STATS_RECORD_WORDS] = { Word(tlvs, length, 3), Word(tlvs, length, 4), BEACON_SNR, STATION_RATE_KBPS,
                                                                 STATION_RATE_KBPS };

            data.insert(data.end(), record, record + PEER_STATS_RECORD_WORDS);
        }

        Event event;
        Begin(event, EVENT_UPDATE_STATS);
        AddStruct(event, TAG_STATS_EVENT, fixed, STATS_EVENT_FIXED_WORDS);
        AddTlv(event, TAG_ARRAY_BYTE, data.data(), static_cast<Types::U32>(data.size() * 4));
        Send(event);
    }

    void SendResume(const Types::U8* tlvs, Types::U32 length)
    {
        const Types::U32 fixed[2] = { 0, Word(tlvs, length, 1) };

        Event event;
        Begin(event, EVENT_PDEV_RESUME);
        AddStruct(event, TAG_PDEV_RESUME, fixed, 2);
        Send(event);
    }

    void RunPending(Pending& pending)
    {
        const Action action = pending.action;

        pending.action = Action::None;

        if (action == Action::ScanStarted) SendScanEvent(SCAN_EVENT_STARTED, SCAN_REASON_COMPLETED, 0);

        if (action == Action::ScanChannel)
        {
            SendScanEvent(SCAN_EVENT_FOREIGN_CHANNEL, SCAN_REASON_COMPLETED, WlanAir::FREQUENCY_MHZ);

            const WlanAir::Frame beacon = WlanAir::Beacon(gState.tick * MICROSECONDS_PER_TICK);
            SendManagementRx(beacon.bytes.data(), static_cast<Types::U32>(beacon.bytes.size()));
        }

        if (action == Action::ScanCompleted)
        {
            SendScanEvent(SCAN_EVENT_COMPLETED, SCAN_REASON_COMPLETED, 0);
            gState.scan.active = false;
        }

        if (action == Action::ManagementRx) SendManagementRx(pending.frame, pending.frameLength);
    }
}

void WlanWmi::Reset()
{
    gState = {};
}

void WlanWmi::Start()
{
    if (gState.started) return;

    gState.started = true;
    SendServiceReady();
}

void WlanWmi::HandleCommand(const Types::U8* data, Types::U32 length)
{
    if (length < 4) return;

    Types::U32 header = 0;
    std::memcpy(&header, data, 4);

    const Types::U32 id = header & 0x00FFFFFF;
    const Types::U8* tlvs = data + 4;
    const Types::U32 tlvBytes = length - 4;

    if (ShouldLogCommand(id)) LOG_INFO(Log::Category::Device, "wlanwmi: command 0x%x length %u", id, length);

    switch (id)
    {
        case COMMAND_INIT: HandleInit(tlvs, tlvBytes); return;
        case COMMAND_START_SCAN: HandleStartScan(tlvs, tlvBytes); return;
        case COMMAND_STOP_SCAN: HandleStopScan(tlvs, tlvBytes); return;
        case COMMAND_VDEV_START: HandleVdevStart(tlvs, tlvBytes, false); return;
        case COMMAND_VDEV_RESTART: HandleVdevStart(tlvs, tlvBytes, true); return;
        case COMMAND_VDEV_STOP: HandleVdevStop(tlvs, tlvBytes); return;
        case COMMAND_MGMT_TX_SEND: HandleManagementTx(tlvs, tlvBytes); return;
        case COMMAND_PEER_CREATE: HandlePeerCreate(tlvs, tlvBytes); return;
        case COMMAND_PEER_DELETE: HandlePeerDelete(tlvs, tlvBytes); return;
        case COMMAND_REQUEST_LINK_STATS: HandleLinkStats(tlvs, tlvBytes); return;
        case COMMAND_REQUEST_STATS: HandleRequestStats(tlvs, tlvBytes); return;
        case COMMAND_PDEV_SUSPEND: WlanFw::SendHtcMessage(HTC_SUSPEND_COMPLETE); return;
        case COMMAND_PDEV_RESUME: SendResume(tlvs, tlvBytes); return;
    }
}

void WlanWmi::Service()
{
    ++gState.tick;

    for (Pending& pending : gState.pending)
    {
        if (pending.action != Action::None && pending.due <= gState.tick) RunPending(pending);
    }
}

void WlanWmi::SaveState(std::vector<Types::U8>& blob)
{
    StateBlob::Put(blob, &gState, sizeof(gState));
}

bool WlanWmi::RestoreState(StateBlob::Cursor& cursor)
{
    return StateBlob::Get(cursor, &gState, sizeof(gState));
}
