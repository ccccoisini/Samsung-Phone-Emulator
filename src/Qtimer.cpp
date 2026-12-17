#include "Qtimer.hpp"

#include "Clock.hpp"
#include "Log.hpp"
#include "Mmio.hpp"
#include "SocMap.hpp"

#include <cstring>

static Qtimer::SavedState state;

static Types::U64 Count()
{
    return Clock::CounterValue();
}

static Types::U32 Low(Types::U64 value)
{
    return static_cast<Types::U32>(value & 0xFFFFFFFFull);
}

static Types::U32 High(Types::U64 value)
{
    return static_cast<Types::U32>(value >> 32);
}

static Types::U64 SetLow(Types::U64 value, Types::U64 low)
{
    return (value & 0xFFFFFFFF00000000ull) | (low & 0xFFFFFFFFull);
}

static Types::U64 SetHigh(Types::U64 value, Types::U64 high)
{
    return (value & 0xFFFFFFFFull) | ((high & 0xFFFFFFFFull) << 32);
}

static Types::U32 TimerControl(Types::U32 control, Types::U64 count, Types::U64 compare)
{
    Types::U32 value = control & (Qtimer::TIMER_ENABLE | Qtimer::TIMER_IMASK);

    if ((control & Qtimer::TIMER_ENABLE) != 0 && count >= compare) value |= Qtimer::TIMER_ISTATUS;

    return value;
}

static Types::U32 TimerValue(Types::U64 count, Types::U64 compare)
{
    return static_cast<Types::U32>(compare - count);
}

static Types::U64 SignExtendValue(Types::U64 value)
{
    return static_cast<Types::U64>(static_cast<Types::I64>(static_cast<Types::I32>(static_cast<Types::U32>(value))));
}

static Types::U64 ReadControlFrame(Types::U64 offset)
{
    if (offset == Qtimer::CTL_CNTFRQ) return state.frequency;
    if (offset == Qtimer::CTL_CNTNSAR) return state.nonSecureAccess;

    if (offset == Qtimer::CTL_CNTTIDR)
    {
        Types::U32 value = 0;
        for (Types::U32 frame = 0; frame < Qtimer::FRAME_COUNT; ++frame) value |= Qtimer::TIDR_FRAME_PRESENT << (frame * 4);
        return value;
    }

    if (offset >= Qtimer::CTL_CNTACR && offset < Qtimer::CTL_CNTACR + Qtimer::FRAME_COUNT * 4)
    {
        return state.frames[(offset - Qtimer::CTL_CNTACR) / 4].access;
    }

    if (offset >= Qtimer::CTL_CNTVOFF && offset < Qtimer::CTL_CNTVOFF + Qtimer::FRAME_COUNT * 8)
    {
        const Qtimer::Frame& frame = state.frames[(offset - Qtimer::CTL_CNTVOFF) / 8];
        return (offset & 4) != 0 ? High(frame.virtualOffset) : Low(frame.virtualOffset);
    }

    return 0;
}

static void WriteControlFrame(Types::U64 offset, Types::U64 value)
{
    if (offset == Qtimer::CTL_CNTFRQ)
    {
        state.frequency = static_cast<Types::U32>(value);
        return;
    }

    if (offset == Qtimer::CTL_CNTNSAR)
    {
        state.nonSecureAccess = static_cast<Types::U32>(value);
        return;
    }

    if (offset >= Qtimer::CTL_CNTACR && offset < Qtimer::CTL_CNTACR + Qtimer::FRAME_COUNT * 4)
    {
        state.frames[(offset - Qtimer::CTL_CNTACR) / 4].access = static_cast<Types::U32>(value);
        return;
    }

    if (offset >= Qtimer::CTL_CNTVOFF && offset < Qtimer::CTL_CNTVOFF + Qtimer::FRAME_COUNT * 8)
    {
        Qtimer::Frame& frame = state.frames[(offset - Qtimer::CTL_CNTVOFF) / 8];
        frame.virtualOffset = (offset & 4) != 0 ? SetHigh(frame.virtualOffset, value) : SetLow(frame.virtualOffset, value);
    }
}

static Types::U64 ReadTimerFrame(const Qtimer::Frame& frame, Types::U64 offset, Types::AccessSize size)
{
    const Types::U64 physical = Count();
    const Types::U64 virtualCount = physical - frame.virtualOffset;
    const bool wide = size == Types::AccessSize::Doubleword;

    switch (offset)
    {
        case Qtimer::FRAME_CNTPCT: return wide ? physical : Low(physical);
        case Qtimer::FRAME_CNTPCT + 4: return High(physical);
        case Qtimer::FRAME_CNTVCT: return wide ? virtualCount : Low(virtualCount);
        case Qtimer::FRAME_CNTVCT + 4: return High(virtualCount);
        case Qtimer::FRAME_CNTFRQ: return state.frequency;
        case Qtimer::FRAME_CNTEL0ACR: return frame.el0Access;
        case Qtimer::FRAME_CNTVOFF: return wide ? frame.virtualOffset : Low(frame.virtualOffset);
        case Qtimer::FRAME_CNTVOFF + 4: return High(frame.virtualOffset);
        case Qtimer::FRAME_CNTP_CVAL: return wide ? frame.physicalCompare : Low(frame.physicalCompare);
        case Qtimer::FRAME_CNTP_CVAL + 4: return High(frame.physicalCompare);
        case Qtimer::FRAME_CNTP_TVAL: return TimerValue(physical, frame.physicalCompare);
        case Qtimer::FRAME_CNTP_CTL: return TimerControl(frame.physicalControl, physical, frame.physicalCompare);
        case Qtimer::FRAME_CNTV_CVAL: return wide ? frame.virtualCompare : Low(frame.virtualCompare);
        case Qtimer::FRAME_CNTV_CVAL + 4: return High(frame.virtualCompare);
        case Qtimer::FRAME_CNTV_TVAL: return TimerValue(virtualCount, frame.virtualCompare);
        case Qtimer::FRAME_CNTV_CTL: return TimerControl(frame.virtualControl, virtualCount, frame.virtualCompare);
        default: return 0;
    }
}

static void WriteTimerFrame(Qtimer::Frame& frame, Types::U64 offset, Types::U64 value, Types::AccessSize size)
{
    const bool wide = size == Types::AccessSize::Doubleword;

    switch (offset)
    {
        case Qtimer::FRAME_CNTEL0ACR:
            frame.el0Access = static_cast<Types::U32>(value);
            return;
        case Qtimer::FRAME_CNTP_CVAL:
            frame.physicalCompare = wide ? value : SetLow(frame.physicalCompare, value);
            return;
        case Qtimer::FRAME_CNTP_CVAL + 4:
            frame.physicalCompare = SetHigh(frame.physicalCompare, value);
            return;
        case Qtimer::FRAME_CNTP_TVAL:
            frame.physicalCompare = Count() + SignExtendValue(value);
            return;
        case Qtimer::FRAME_CNTP_CTL:
            frame.physicalControl = static_cast<Types::U32>(value) & (Qtimer::TIMER_ENABLE | Qtimer::TIMER_IMASK);
            return;
        case Qtimer::FRAME_CNTV_CVAL:
            frame.virtualCompare = wide ? value : SetLow(frame.virtualCompare, value);
            return;
        case Qtimer::FRAME_CNTV_CVAL + 4:
            frame.virtualCompare = SetHigh(frame.virtualCompare, value);
            return;
        case Qtimer::FRAME_CNTV_TVAL:
            frame.virtualCompare = Count() - frame.virtualOffset + SignExtendValue(value);
            return;
        case Qtimer::FRAME_CNTV_CTL:
            frame.virtualControl = static_cast<Types::U32>(value) & (Qtimer::TIMER_ENABLE | Qtimer::TIMER_IMASK);
            return;
        default:
            return;
    }
}

static bool LocateFrame(Types::U64 offset, Types::U32& index, Types::U64& frameOffset)
{
    if (offset < Qtimer::FRAME_OFFSET) return false;

    const Types::U64 relative = offset - Qtimer::FRAME_OFFSET;
    index = static_cast<Types::U32>(relative / Qtimer::FRAME_STRIDE);
    frameOffset = (relative % Qtimer::FRAME_STRIDE) % Qtimer::FRAME_VIEW_SIZE;

    return index < Qtimer::FRAME_COUNT;
}

static Types::U64 Read(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;

    if (offset < Qtimer::FRAME_OFFSET) return ReadControlFrame(offset);

    Types::U32 index = 0;
    Types::U64 frameOffset = 0;
    if (!LocateFrame(offset, index, frameOffset)) return 0;

    return ReadTimerFrame(state.frames[index], frameOffset, size);
}

static void Write(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;

    if (offset < Qtimer::FRAME_OFFSET)
    {
        WriteControlFrame(offset, value);
        return;
    }

    Types::U32 index = 0;
    Types::U64 frameOffset = 0;
    if (!LocateFrame(offset, index, frameOffset)) return;

    WriteTimerFrame(state.frames[index], frameOffset, value, size);
}

Types::Status Qtimer::Initialise()
{
    std::memset(&state, 0, sizeof(state));

    const Mmio::Region region = { SocMap::QTIMER_BASE, Qtimer::REGION_SIZE, Read, Write, nullptr, "qtimer" };
    const Types::Status status = Mmio::Register(region);
    if (!Types::IsOk(status)) return status;

    LOG_INFO(Log::Category::Device, "qtimer: memory mapped timer at 0x%llx with %u frames", static_cast<unsigned long long>(SocMap::QTIMER_BASE),
             Qtimer::FRAME_COUNT);

    return Types::Status::Ok;
}

void Qtimer::Shutdown()
{
    std::memset(&state, 0, sizeof(state));
}

Types::U32 Qtimer::RegionCount()
{
    return 1;
}

void Qtimer::SaveState(Qtimer::SavedState& destination)
{
    destination = state;
}

bool Qtimer::RestoreState(const Qtimer::SavedState& source)
{
    state = source;

    return true;
}
