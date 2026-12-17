#pragma once

#include "StateBlob.hpp"
#include "Types.hpp"

namespace Mhi
{
    static constexpr Types::U32 MAX_CHANNELS = 128;
    static constexpr Types::U32 MAX_EVENT_RINGS = 32;
    static constexpr Types::U32 CONTEXT_BYTES = 44;
    static constexpr Types::U32 ELEMENT_BYTES = 16;

    static constexpr Types::U64 MHIREGLEN = 0x00;
    static constexpr Types::U64 MHIVER = 0x08;
    static constexpr Types::U64 MHICFG = 0x10;
    static constexpr Types::U64 CHDBOFF = 0x18;
    static constexpr Types::U64 ERDBOFF = 0x20;
    static constexpr Types::U64 MISCOFF = 0x24;
    static constexpr Types::U64 BHIOFF = 0x28;
    static constexpr Types::U64 BHIEOFF = 0x2C;
    static constexpr Types::U64 DEBUGOFF = 0x30;
    static constexpr Types::U64 MHICTRL = 0x38;
    static constexpr Types::U64 MHISTATUS = 0x48;
    static constexpr Types::U64 CCABAP_LOWER = 0x58;
    static constexpr Types::U64 CCABAP_HIGHER = 0x5C;
    static constexpr Types::U64 ECABAP_LOWER = 0x60;
    static constexpr Types::U64 ECABAP_HIGHER = 0x64;
    static constexpr Types::U64 CRCBAP_LOWER = 0x68;
    static constexpr Types::U64 CRCBAP_HIGHER = 0x6C;
    static constexpr Types::U64 CRDB_LOWER = 0x70;
    static constexpr Types::U64 CRDB_HIGHER = 0x74;
    static constexpr Types::U64 MHICTRLBASE_LOWER = 0x80;
    static constexpr Types::U64 MHICTRLBASE_HIGHER = 0x84;
    static constexpr Types::U64 MHICTRLLIMIT_LOWER = 0x88;
    static constexpr Types::U64 MHICTRLLIMIT_HIGHER = 0x8C;
    static constexpr Types::U64 MHIDATABASE_LOWER = 0x98;
    static constexpr Types::U64 MHIDATABASE_HIGHER = 0x9C;
    static constexpr Types::U64 MHIDATALIMIT_LOWER = 0xA0;
    static constexpr Types::U64 MHIDATALIMIT_HIGHER = 0xA4;
    static constexpr Types::U64 REGISTER_SPAN = 0x100;

    static constexpr Types::U64 BHI_BHIVERSION_MINOR = 0x00;
    static constexpr Types::U64 BHI_BHIVERSION_MAJOR = 0x04;
    static constexpr Types::U64 BHI_IMGADDR_LOW = 0x08;
    static constexpr Types::U64 BHI_IMGADDR_HIGH = 0x0C;
    static constexpr Types::U64 BHI_IMGSIZE = 0x10;
    static constexpr Types::U64 BHI_IMGTXDB = 0x18;
    static constexpr Types::U64 BHI_INTVEC = 0x20;
    static constexpr Types::U64 BHI_EXECENV = 0x28;
    static constexpr Types::U64 BHI_STATUS = 0x2C;
    static constexpr Types::U64 BHI_ERRCODE = 0x30;
    static constexpr Types::U64 BHI_SERIALNU = 0x40;
    static constexpr Types::U64 BHI_SBLANTIROLLVER = 0x44;
    static constexpr Types::U64 BHI_NUMSEG = 0x48;
    static constexpr Types::U64 BHI_MSMHWID = 0x4C;
    static constexpr Types::U64 BHI_OEMPKHASH = 0x64;
    static constexpr Types::U64 BHI_SPAN = 0x100;

    static constexpr Types::U64 BHIE_MSMSOCID = 0x00;
    static constexpr Types::U64 BHIE_TXVECADDR_LOW = 0x2C;
    static constexpr Types::U64 BHIE_TXVECADDR_HIGH = 0x30;
    static constexpr Types::U64 BHIE_TXVECSIZE = 0x34;
    static constexpr Types::U64 BHIE_TXVECDB = 0x3C;
    static constexpr Types::U64 BHIE_TXVECSTATUS = 0x44;
    static constexpr Types::U64 BHIE_RXVECADDR_LOW = 0x60;
    static constexpr Types::U64 BHIE_RXVECADDR_HIGH = 0x64;
    static constexpr Types::U64 BHIE_RXVECSIZE = 0x68;
    static constexpr Types::U64 BHIE_RXVECDB = 0x70;
    static constexpr Types::U64 BHIE_RXVECSTATUS = 0x78;
    static constexpr Types::U64 BHIE_SPAN = 0x100;

    enum class ExecEnv : Types::U32
    {
        Pbl = 0,
        Sbl = 1,
        Amss = 2,
        Rddm = 3,
        Wfw = 4,
        Pthru = 5,
        Edl = 6,
        FastBoot = 7
    };

    enum class State : Types::U32
    {
        Reset = 0,
        Ready = 1,
        M0 = 2,
        M1 = 3,
        M2 = 4,
        M3 = 5,
        M3Fast = 6,
        Bhi = 7,
        SysErr = 0xFF
    };

    using ChannelData = void (*)(void* context, Types::U32 channel, const Types::U8* data, Types::U32 length);
    using ChannelEvent = void (*)(void* context, Types::U32 channel, bool running);
    using RaiseMsi = void (*)(void* context, Types::U32 vector);
    using Transition = void (*)(void* context, ExecEnv environment);

    struct Config
    {
        Types::U64 chdbOffset;
        Types::U64 erdbOffset;
        Types::U64 bhiOffset;
        Types::U64 bhieOffset;
        Types::U32 channelCount;
        Types::U32 eventRingCount;
        Types::U32 serialNumber;
        Types::U32 socId;
        Types::U32 hardwareId;
        ChannelData data;
        ChannelEvent channelEvent;
        RaiseMsi raise;
        Transition transition;
        void* context;
    };

    struct Stats
    {
        Types::U64 commands;
        Types::U64 events;
        Types::U64 outbound;
        Types::U64 inbound;
        Types::U64 inboundDropped;
        Types::U64 bhiLoads;
        Types::U64 bhieLoads;
    };

    void Reset(const Config& config);
    bool Owns(Types::U64 offset);
    Types::U64 Read(Types::U64 offset, Types::AccessSize size);
    void Write(Types::U64 offset, Types::U64 value, Types::AccessSize size);
    void Service();
    bool Send(Types::U32 channel, const Types::U8* data, Types::U32 length);
    bool ChannelRunning(Types::U32 channel);
    Types::U32 FreeBuffers(Types::U32 channel);
    ExecEnv Environment();
    State CurrentState();
    Stats Snapshot();
    void SaveState(std::vector<Types::U8>& blob);
    bool RestoreState(StateBlob::Cursor& cursor);
}
