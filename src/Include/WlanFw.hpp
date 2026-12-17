#pragma once

#include "StateBlob.hpp"
#include "Types.hpp"

#include <vector>

namespace WlanFw
{
    static constexpr Types::U32 WLFW_PORT = 1;
    static constexpr Types::U32 MAX_PIPES = 12;
    static constexpr Types::U32 MAX_SERVICES = 24;
    static constexpr Types::U32 MAX_SHADOW = 60;

    enum class Mode : Types::U32
    {
        Mission = 0,
        Ftm = 1,
        Epping = 2,
        Waltest = 3,
        Off = 4,
        Ccpm = 5,
        Qvit = 6,
        Calibration = 7,
        None = 0xFF
    };

    struct PipeConfig
    {
        Types::U32 pipe;
        Types::U32 direction;
        Types::U32 entries;
        Types::U32 maxBytes;
        Types::U32 flags;
    };

    struct ServiceMap
    {
        Types::U32 service;
        Types::U32 direction;
        Types::U32 pipe;
    };

    struct Config
    {
        PipeConfig pipes[MAX_PIPES];
        Types::U32 pipeCount;
        ServiceMap services[MAX_SERVICES];
        Types::U32 serviceCount;
        Types::U32 shadowV2[MAX_SHADOW];
        Types::U32 shadowV2Count;
        Types::U32 shadowV3[MAX_SHADOW];
        Types::U32 shadowV3Count;
    };

    static constexpr Types::U32 MAX_ENDPOINTS = 8;
    static constexpr Types::U32 SERVICE_HTC_CONTROL = 0x001;
    static constexpr Types::U32 SERVICE_WMI_CONTROL = 0x100;
    static constexpr Types::U32 SERVICE_HTT = 0x300;
    static constexpr Types::U32 CREDIT_COUNT = 64;
    static constexpr Types::U32 CREDIT_BYTES = 3520;

    using ModeChange = void (*)(void* context, Mode mode);

    void Reset(ModeChange modeChange, void* context);
    void HandleQmi(Types::U32 port, Types::U32 sourceNode, Types::U32 sourcePort, const Types::U8* payload, Types::U32 length);
    void ClientGone(Types::U32 node, Types::U32 port);
    void HandleCopyEngine(Types::U32 ce, const Types::U8* data, Types::U32 length);
    bool SendService(Types::U32 service, const Types::U8* payload, Types::U32 length);
    void SendHtcMessage(Types::U16 id);
    void Service();
    Mode CurrentMode();
    const Config& TargetConfig();
    void SaveState(std::vector<Types::U8>& blob);
    bool RestoreState(StateBlob::Cursor& cursor);
}
