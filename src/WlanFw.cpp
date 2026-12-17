#include "WlanFw.hpp"

#include "Log.hpp"
#include "Qmi.hpp"
#include "Qrtr.hpp"
#include "WlanCe.hpp"
#include "WlanHtt.hpp"
#include "WlanWmi.hpp"

#include <cstring>

namespace
{
    constexpr Types::U16 MSG_IND_REGISTER = 0x20;
    constexpr Types::U16 MSG_WLAN_MODE = 0x22;
    constexpr Types::U16 MSG_WLAN_CFG = 0x23;
    constexpr Types::U16 MSG_CAP = 0x24;
    constexpr Types::U16 MSG_BDF_DOWNLOAD = 0x25;
    constexpr Types::U16 MSG_HOST_CAP = 0x34;
    constexpr Types::U16 MSG_REQUEST_MEM_IND = 0x35;
    constexpr Types::U16 MSG_RESPOND_MEM = 0x36;
    constexpr Types::U16 MSG_FW_MEM_READY_IND = 0x37;
    constexpr Types::U16 MSG_FW_INIT_DONE_IND = 0x38;
    constexpr Types::U16 MSG_M3_INFO = 0x3C;
    constexpr Types::U16 MSG_CAL_DONE_IND = 0x3E;

    constexpr Types::U32 CHIP_ID = 0x2;
    constexpr Types::U32 CHIP_FAMILY = 0xB;
    constexpr Types::U32 BOARD_ID = 0xFF;
    constexpr Types::U32 SOC_ID = 0x40190210;
    constexpr Types::U32 FW_VERSION = 0x00100000;
    constexpr const char* FW_BUILD_TIME = "2025-06-01 00:00";
    constexpr const char* FW_BUILD_ID = "WLAN.HSP.1.1-EMULATOR";

    constexpr Types::U32 CAL_SEGMENT_BYTES = 0x40000;
    constexpr Types::U32 MEM_TYPE_CAL = 4;
    constexpr Types::U32 PIPE_BYTES = 20;
    constexpr Types::U32 SERVICE_BYTES = 12;

    constexpr Types::U32 HTC_HEADER_BYTES = 8;
    constexpr Types::U8 HTC_FLAG_TRAILER = 0x02;
    constexpr Types::U16 HTC_MSG_READY = 1;
    constexpr Types::U16 HTC_MSG_CONNECT = 2;
    constexpr Types::U16 HTC_MSG_CONNECT_RESPONSE = 3;
    constexpr Types::U16 HTC_MSG_SETUP_COMPLETE = 4;
    constexpr Types::U16 HTC_MSG_SETUP_COMPLETE_EX = 5;
    constexpr Types::U8 HTC_VERSION = 1;
    constexpr Types::U8 HTC_RECORD_CREDIT = 1;
    constexpr Types::U32 HTC_CONTROL_CE = 2;
    constexpr Types::U32 WMI_CE = 2;
    constexpr Types::U32 HTT_CE = 1;

    struct Endpoint
    {
        Types::U32 service;
        Types::U32 ce;
        Types::U32 credits;
        bool used;
    };

    struct Firmware
    {
        WlanFw::ModeChange modeChange;
        void* context;
        Types::U32 clientNode;
        Types::U32 clientPort;
        bool clientKnown;
        WlanFw::Mode mode;
        WlanFw::Config config;
        Types::U32 bdfSegments;
        Endpoint endpoints[WlanFw::MAX_ENDPOINTS];
        bool htcReadySent;
        bool htcStarted;
    };

    Firmware gFirmware = {};

    void Send(Types::U32 node, Types::U32 port, Qmi::Message& message)
    {
        Qmi::Finish(message);
        Qrtr::Send(WlanFw::WLFW_PORT, node, port, message.bytes.data(), static_cast<Types::U32>(message.bytes.size()));
    }

    void Indicate(Types::U16 id)
    {
        if (!gFirmware.clientKnown) return;

        Qmi::Message message;
        Qmi::Begin(message, Qmi::TYPE_INDICATION, 0, id);

        if (id == MSG_REQUEST_MEM_IND)
        {
            Types::U8 segments[1 + 9] = { 1 };
            const Types::U32 size = CAL_SEGMENT_BYTES;
            const Types::U32 type = MEM_TYPE_CAL;

            std::memcpy(segments + 1, &size, 4);
            std::memcpy(segments + 5, &type, 4);
            Qmi::AddBytes(message, 0x01, segments, sizeof(segments));
        }

        LOG_INFO(Log::Category::Device, "wlanfw: indication 0x%x", id);
        Send(gFirmware.clientNode, gFirmware.clientPort, message);
    }

    void AddCapabilities(Qmi::Message& message)
    {
        const Types::U32 chip[2] = { CHIP_ID, CHIP_FAMILY };
        Qmi::AddBytes(message, 0x10, chip, sizeof(chip));
        Qmi::AddU32(message, 0x11, BOARD_ID);
        Qmi::AddU32(message, 0x12, SOC_ID);

        Types::U8 version[4 + 1 + 32] = {};
        const Types::U32 timeLength = static_cast<Types::U32>(std::strlen(FW_BUILD_TIME));

        std::memcpy(version, &FW_VERSION, 4);
        version[4] = static_cast<Types::U8>(timeLength);
        std::memcpy(version + 5, FW_BUILD_TIME, timeLength);
        Qmi::AddBytes(message, 0x13, version, 5 + timeLength);
        Qmi::AddBytes(message, 0x14, FW_BUILD_ID, static_cast<Types::U32>(std::strlen(FW_BUILD_ID)));
        Qmi::AddU8(message, 0x15, 1);
    }

    void ParseConfig(const Types::U8* payload, Types::U32 length)
    {
        WlanFw::Config& config = gFirmware.config;
        const Types::U8* value = nullptr;
        Types::U16 valueLength = 0;

        config = {};

        if (Qmi::FindTlv(payload, length, 0x11, value, valueLength) && valueLength >= 1)
        {
            const Types::U32 count = value[0];

            for (Types::U32 index = 0; index < count && index < WlanFw::MAX_PIPES && 1 + (index + 1) * PIPE_BYTES <= valueLength; ++index)
            {
                std::memcpy(&config.pipes[index], value + 1 + index * PIPE_BYTES, PIPE_BYTES);
                config.pipeCount = index + 1;
            }
        }

        if (Qmi::FindTlv(payload, length, 0x12, value, valueLength) && valueLength >= 1)
        {
            const Types::U32 count = value[0];

            for (Types::U32 index = 0; index < count && index < WlanFw::MAX_SERVICES && 1 + (index + 1) * SERVICE_BYTES <= valueLength;
                 ++index)
            {
                std::memcpy(&config.services[index], value + 1 + index * SERVICE_BYTES, SERVICE_BYTES);
                config.serviceCount = index + 1;
            }
        }

        if (Qmi::FindTlv(payload, length, 0x14, value, valueLength) && valueLength >= 1)
        {
            const Types::U32 count = value[0];

            for (Types::U32 index = 0; index < count && index < WlanFw::MAX_SHADOW && 1 + (index + 1) * 4 <= valueLength; ++index)
            {
                std::memcpy(&config.shadowV2[index], value + 1 + index * 4, 4);
                config.shadowV2Count = index + 1;
            }
        }

        if (Qmi::FindTlv(payload, length, 0x17, value, valueLength) && valueLength >= 1)
        {
            const Types::U32 count = value[0];

            for (Types::U32 index = 0; index < count && index < WlanFw::MAX_SHADOW && 1 + (index + 1) * 4 <= valueLength; ++index)
            {
                std::memcpy(&config.shadowV3[index], value + 1 + index * 4, 4);
                config.shadowV3Count = index + 1;
            }
        }

        LOG_INFO(Log::Category::Device, "wlanfw: wlan cfg pipes %u services %u shadow v2 %u v3 %u", config.pipeCount, config.serviceCount,
                 config.shadowV2Count, config.shadowV3Count);

        for (Types::U32 index = 0; index < config.pipeCount; ++index)
        {
            const WlanFw::PipeConfig& pipe = config.pipes[index];
            LOG_INFO(Log::Category::Device, "wlanfw: pipe %u dir %u entries %u bytes %u flags 0x%x", pipe.pipe, pipe.direction, pipe.entries,
                     pipe.maxBytes, pipe.flags);
        }

        for (Types::U32 index = 0; index < config.shadowV2Count; ++index)
        {
            LOG_INFO(Log::Category::Device, "wlanfw: shadow v2 %u = 0x%x", index, config.shadowV2[index]);
        }

        for (Types::U32 index = 0; index < config.shadowV3Count; ++index)
        {
            LOG_INFO(Log::Category::Device, "wlanfw: shadow v3 %u = 0x%x", index, config.shadowV3[index]);
        }
    }

    void SendFrame(Types::U32 endpoint, Types::U8 flags, const Types::U8* payload, Types::U32 length, Types::U32 trailerBytes)
    {
        const Endpoint& target = gFirmware.endpoints[endpoint];
        std::vector<Types::U8> frame(HTC_HEADER_BYTES + length, 0);

        frame[0] = static_cast<Types::U8>(endpoint);
        frame[1] = flags;
        frame[2] = static_cast<Types::U8>(length);
        frame[3] = static_cast<Types::U8>(length >> 8);
        frame[4] = static_cast<Types::U8>(trailerBytes);

        if (length) std::memcpy(frame.data() + HTC_HEADER_BYTES, payload, length);

        WlanCe::Send(target.ce, frame.data(), static_cast<Types::U32>(frame.size()), endpoint);
    }

    void SendControl(const Types::U8* payload, Types::U32 length)
    {
        SendFrame(0, 0, payload, length, 0);
    }

    void SendReady()
    {
        Types::U8 ready[12] = {};
        const Types::U16 id = HTC_MSG_READY;
        const Types::U16 credits = WlanFw::CREDIT_COUNT;
        const Types::U16 creditBytes = WlanFw::CREDIT_BYTES;

        std::memcpy(ready, &id, 2);
        std::memcpy(ready + 2, &credits, 2);
        std::memcpy(ready + 4, &creditBytes, 2);
        ready[6] = WlanFw::MAX_ENDPOINTS;
        ready[8] = HTC_VERSION;
        ready[9] = 1;
        SendControl(ready, sizeof(ready));
        gFirmware.htcReadySent = true;
        LOG_INFO(Log::Category::Device, "wlanfw: htc ready queued");
    }

    void ReturnCredits()
    {
        for (Types::U32 endpoint = 1; endpoint < WlanFw::MAX_ENDPOINTS; ++endpoint)
        {
            Endpoint& target = gFirmware.endpoints[endpoint];

            if (!target.used || target.credits == 0) continue;

            while (target.credits)
            {
                const Types::U32 batch = target.credits > 255 ? 255 : target.credits;
                const Types::U8 trailer[8] = { HTC_RECORD_CREDIT, 4, 0, 0, static_cast<Types::U8>(endpoint), static_cast<Types::U8>(batch), 0, 0 };

                SendFrame(endpoint, HTC_FLAG_TRAILER, trailer, sizeof(trailer), sizeof(trailer));
                target.credits -= batch;
            }
        }
    }

    Types::U32 Connect(Types::U32 service)
    {
        for (Types::U32 endpoint = 1; endpoint < WlanFw::MAX_ENDPOINTS; ++endpoint)
        {
            if (gFirmware.endpoints[endpoint].used && gFirmware.endpoints[endpoint].service == service) return endpoint;
        }

        for (Types::U32 endpoint = 1; endpoint < WlanFw::MAX_ENDPOINTS; ++endpoint)
        {
            Endpoint& target = gFirmware.endpoints[endpoint];

            if (target.used) continue;

            target.used = true;
            target.service = service;
            target.ce = service == WlanFw::SERVICE_HTT ? HTT_CE : WMI_CE;
            target.credits = 0;
            return endpoint;
        }

        return 0;
    }

    void HandleControl(const Types::U8* payload, Types::U32 length)
    {
        if (length < 2) return;

        Types::U16 id = 0;
        std::memcpy(&id, payload, 2);

        if (id == HTC_MSG_CONNECT && length >= 4)
        {
            Types::U16 service = 0;
            std::memcpy(&service, payload + 2, 2);

            const Types::U32 endpoint = Connect(service);
            Types::U8 response[12] = {};
            const Types::U16 responseId = HTC_MSG_CONNECT_RESPONSE;
            const Types::U16 maxBytes = WlanFw::CREDIT_BYTES;

            std::memcpy(response, &responseId, 2);
            std::memcpy(response + 2, &service, 2);
            response[4] = endpoint ? 0 : 1;
            response[5] = static_cast<Types::U8>(endpoint);
            std::memcpy(response + 6, &maxBytes, 2);
            SendControl(response, sizeof(response));
            LOG_INFO(Log::Category::Device, "wlanfw: htc service 0x%x connected on endpoint %u", service, endpoint);
            return;
        }

        if (id == HTC_MSG_SETUP_COMPLETE || id == HTC_MSG_SETUP_COMPLETE_EX)
        {
            gFirmware.htcStarted = true;
            LOG_INFO(Log::Category::Device, "wlanfw: htc setup complete");
            WlanWmi::Start();
            return;
        }

        LOG_INFO(Log::Category::Device, "wlanfw: htc control message %u", id);
    }

    void SetMode(WlanFw::Mode mode)
    {
        gFirmware.mode = mode;
        LOG_INFO(Log::Category::Device, "wlanfw: mode %u", static_cast<unsigned>(mode));

        if (mode == WlanFw::Mode::Mission && !gFirmware.htcReadySent) SendReady();
        if (gFirmware.modeChange) gFirmware.modeChange(gFirmware.context, mode);
    }
}

void WlanFw::Reset(ModeChange modeChange, void* context)
{
    gFirmware = {};
    gFirmware.modeChange = modeChange;
    gFirmware.context = context;
    gFirmware.mode = Mode::None;
    gFirmware.endpoints[0] = { SERVICE_HTC_CONTROL, HTC_CONTROL_CE, 0, true };
    WlanWmi::Reset();
    WlanHtt::Reset();
}

void WlanFw::HandleQmi(Types::U32 port, Types::U32 sourceNode, Types::U32 sourcePort, const Types::U8* payload, Types::U32 length)
{
    Qmi::Header header = {};

    if (port != WLFW_PORT) return;
    if (!Qmi::ParseHeader(payload, length, header)) return;
    if (header.type != Qmi::TYPE_REQUEST) return;

    if (header.message != MSG_BDF_DOWNLOAD || gFirmware.bdfSegments == 0)
    {
        LOG_INFO(Log::Category::Device, "wlanfw: request 0x%x txn %u len %u", header.message, header.transaction, header.length);
    }

    Qmi::Message response;
    Qmi::Begin(response, Qmi::TYPE_RESPONSE, header.transaction, header.message);
    Qmi::AddResult(response, true, 0);

    if (header.message == MSG_CAP) AddCapabilities(response);

    Send(sourceNode, sourcePort, response);

    if (header.message == MSG_IND_REGISTER)
    {
        gFirmware.clientNode = sourceNode;
        gFirmware.clientPort = sourcePort;
        gFirmware.clientKnown = true;
        return;
    }

    if (header.message == MSG_HOST_CAP)
    {
        Indicate(MSG_REQUEST_MEM_IND);
        return;
    }

    if (header.message == MSG_RESPOND_MEM)
    {
        Indicate(MSG_FW_MEM_READY_IND);
        return;
    }

    if (header.message == MSG_BDF_DOWNLOAD)
    {
        ++gFirmware.bdfSegments;
        return;
    }

    if (header.message == MSG_M3_INFO)
    {
        LOG_INFO(Log::Category::Device, "wlanfw: %u bdf segments received", gFirmware.bdfSegments);
        Indicate(MSG_FW_INIT_DONE_IND);
        return;
    }

    if (header.message == MSG_WLAN_CFG)
    {
        ParseConfig(payload, length);
        return;
    }

    if (header.message == MSG_WLAN_MODE)
    {
        Types::U32 mode = 0;

        if (!Qmi::TlvU32(payload, length, 0x01, mode)) return;

        SetMode(static_cast<Mode>(mode));

        if (static_cast<Mode>(mode) == Mode::Calibration) Indicate(MSG_CAL_DONE_IND);
    }
}

void WlanFw::HandleCopyEngine(Types::U32 ce, const Types::U8* data, Types::U32 length)
{
    if (length < HTC_HEADER_BYTES) return;

    const Types::U32 endpoint = data[0];
    const Types::U32 payloadBytes = Types::U32(data[2]) | (Types::U32(data[3]) << 8);
    const Types::U8* payload = data + HTC_HEADER_BYTES;
    const Types::U32 available = length - HTC_HEADER_BYTES;
    const Types::U32 bytes = payloadBytes < available ? payloadBytes : available;

    if (endpoint == 0)
    {
        HandleControl(payload, bytes);
        return;
    }

    if (endpoint >= MAX_ENDPOINTS || !gFirmware.endpoints[endpoint].used) return;

    Endpoint& source = gFirmware.endpoints[endpoint];

    if (source.service == SERVICE_HTT)
    {
        WlanHtt::HandleMessage(payload, bytes);
        return;
    }

    source.credits += (length + CREDIT_BYTES - 1) / CREDIT_BYTES;
    WlanWmi::HandleCommand(payload, bytes);
}

bool WlanFw::SendService(Types::U32 service, const Types::U8* payload, Types::U32 length)
{
    for (Types::U32 endpoint = 1; endpoint < MAX_ENDPOINTS; ++endpoint)
    {
        if (!gFirmware.endpoints[endpoint].used || gFirmware.endpoints[endpoint].service != service) continue;

        SendFrame(endpoint, 0, payload, length, 0);
        return true;
    }

    return false;
}

void WlanFw::SendHtcMessage(Types::U16 id)
{
    Types::U8 message[4] = {};

    std::memcpy(message, &id, 2);
    SendControl(message, sizeof(message));
}

void WlanFw::Service()
{
    if (gFirmware.htcStarted) WlanWmi::Service();

    ReturnCredits();
}

void WlanFw::ClientGone(Types::U32 node, Types::U32 port)
{
    if (!gFirmware.clientKnown || node != gFirmware.clientNode || port != gFirmware.clientPort) return;

    gFirmware.clientKnown = false;
}

WlanFw::Mode WlanFw::CurrentMode()
{
    return gFirmware.mode;
}

const WlanFw::Config& WlanFw::TargetConfig()
{
    return gFirmware.config;
}

void WlanFw::SaveState(std::vector<Types::U8>& blob)
{
    StateBlob::PutU32(blob, gFirmware.clientNode);
    StateBlob::PutU32(blob, gFirmware.clientPort);
    StateBlob::PutU32(blob, gFirmware.clientKnown ? 1 : 0);
    StateBlob::PutU32(blob, static_cast<Types::U32>(gFirmware.mode));
    StateBlob::PutU32(blob, gFirmware.bdfSegments);
    StateBlob::Put(blob, &gFirmware.config, sizeof(gFirmware.config));
    StateBlob::Put(blob, gFirmware.endpoints, sizeof(gFirmware.endpoints));
    StateBlob::PutU32(blob, (gFirmware.htcReadySent ? 1u : 0u) | (gFirmware.htcStarted ? 2u : 0u));
    WlanWmi::SaveState(blob);
    WlanHtt::SaveState(blob);
}

bool WlanFw::RestoreState(StateBlob::Cursor& cursor)
{
    gFirmware.clientNode = StateBlob::GetU32(cursor);
    gFirmware.clientPort = StateBlob::GetU32(cursor);
    gFirmware.clientKnown = StateBlob::GetU32(cursor) != 0;
    gFirmware.mode = static_cast<Mode>(StateBlob::GetU32(cursor));
    gFirmware.bdfSegments = StateBlob::GetU32(cursor);
    StateBlob::Get(cursor, &gFirmware.config, sizeof(gFirmware.config));
    StateBlob::Get(cursor, gFirmware.endpoints, sizeof(gFirmware.endpoints));

    const Types::U32 flags = StateBlob::GetU32(cursor);

    gFirmware.htcReadySent = (flags & 1u) != 0;
    gFirmware.htcStarted = (flags & 2u) != 0;
    return !cursor.failed && WlanWmi::RestoreState(cursor) && WlanHtt::RestoreState(cursor);
}
