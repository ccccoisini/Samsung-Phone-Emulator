#pragma once

#include "Types.hpp"
#include "Clock.hpp"
#include "CpuState.hpp"
#include "Irq.hpp"
#include "SysReg.hpp"

namespace Timer
{
    enum class Id : Types::U8
    {
        Physical = 0,
        Virtual,
        HypPhysical,
        SecurePhysical,
        HypVirtual,
        Count
    };

    static constexpr Types::U64 CNTFRQ_HZ = Clock::CNTFRQ_HZ;
    static constexpr Types::U64 NO_DEADLINE = ~Types::U64(0);

    static constexpr Types::U32 PHYSICAL_PPI = 30;
    static constexpr Types::U32 VIRTUAL_PPI = 27;
    static constexpr Types::U32 HYP_PHYSICAL_PPI = 26;
    static constexpr Types::U32 SECURE_PHYSICAL_PPI = 29;
    static constexpr Types::U32 HYP_VIRTUAL_PPI = 28;

    static constexpr Types::U64 CTL_ENABLE = 1;
    static constexpr Types::U64 CTL_IMASK = 2;
    static constexpr Types::U64 CTL_ISTATUS = 4;
    static constexpr Types::U64 CTL_WRITE_MASK = CTL_ENABLE | CTL_IMASK;

    Types::Status Initialise();
    void Shutdown();

    Types::U64 Frequency();
    Types::U64 PhysicalCount();
    Types::U64 VirtualCount(Types::U32 coreIndex);
    Types::U64 VirtualOffset(Types::U32 coreIndex);
    bool SetVirtualOffset(Types::U32 coreIndex, Types::U64 value);

    void Update();
    void UpdateCore(Types::U32 coreIndex);

    Types::U64 NextDeadlineNanos();
    Types::U64 NextFutureDeadlineNanos();
    Types::U64 TicksToNanos(Types::U64 ticks);
    Types::U64 NanosToTicks(Types::U64 nanos);

    bool OutputLevel(Types::U32 coreIndex, Id id);
    bool Pending(Types::U32 coreIndex, Id id);
    Irq::Line LineFor(Types::U32 coreIndex, Id id);

    Types::U64 ReadControl(Types::U32 coreIndex, Id id);
    Types::U64 ReadCompare(Types::U32 coreIndex, Id id);
    void WriteControl(Types::U32 coreIndex, Id id, Types::U64 value);
    void WriteCompare(Types::U32 coreIndex, Id id, Types::U64 value);
    Types::I32 ReadTimerValue(Types::U32 coreIndex, Id id);
    void WriteTimerValue(Types::U32 coreIndex, Id id, Types::I32 value);

    bool Handles(Types::U32 packedEncoding);
    Types::U64 ReadRegister(CpuState::Core& core, Types::U32 packedEncoding, Types::Status& status);
    void WriteRegister(CpuState::Core& core, Types::U32 packedEncoding, Types::U64 value, Types::Status& status);
}
