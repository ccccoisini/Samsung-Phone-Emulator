#include "WorldSwitch.hpp"

#include "Exception.hpp"
#include "Interpreter.hpp"

#include <array>

namespace
{
    constexpr Types::U64 VECTOR_LOWER_SYNC = 0x400;
    constexpr Types::U64 VECTOR_LOWER_FIQ = 0x500;
    constexpr Types::U8 EL3 = 3;
    constexpr Types::U8 SPSEL_ELX = 1;
    constexpr Types::U8 DAIF_ALL = 0xF;
    constexpr Types::U64 SMC_RETURN_STEP = 4;

    struct CoreState
    {
        CpuState::Core secure;
        WorldSwitch::World world;
    };

    std::array<CoreState, Types::NUM_CORES> gCores;
    std::array<CpuState::Core*, Types::NUM_CORES> gBound;
    Types::U32 gCoreCount;
    WorldSwitch::MmuSync gMmuSync;

    CpuState::Core& SecureCore(Types::U32 coreIndex)
    {
        const Types::U32 index = coreIndex < Types::NUM_CORES ? coreIndex : 0;
        return gBound[index] != nullptr ? *gBound[index] : gCores[index].secure;
    }

    void EnterMonitor(Types::U32 coreIndex, const WorldSwitch::NonSecureRegs& regs, Types::U64 returnAddress,
        Types::U64 syndrome, Types::U64 vectorOffset)
    {
        CpuState::Core& core = SecureCore(coreIndex);

        for (Types::U32 index = 0; index < 31; ++index) core.x[index] = regs.x[index];

        core.elr[EL3] = returnAddress;
        core.spsr[EL3] = regs.cpsr;
        core.esr[EL3] = syndrome;

        core.currentEl = EL3;
        core.spSel = SPSEL_ELX;
        core.daif = DAIF_ALL;
        core.btype = 0;
        core.pc = core.vbar[EL3] + vectorOffset;
        core.exitRequest = Types::EXIT_NONE;

        gCores[coreIndex].world = WorldSwitch::World::Secure;
    }
}

Types::Status WorldSwitch::Initialise(Types::U32 coreCount)
{
    gCoreCount = coreCount < Types::NUM_CORES ? coreCount : Types::NUM_CORES;
    gMmuSync = nullptr;
    for (Types::U32 index = 0; index < Types::NUM_CORES; ++index)
    {
        CpuState::Reset(gCores[index].secure, index);
        gBound[index] = &gCores[index].secure;
        gCores[index].world = World::Off;
    }
    return Types::Status::Ok;
}

void WorldSwitch::Shutdown()
{
    gCoreCount = 0;
    gMmuSync = nullptr;
}

void WorldSwitch::SetMmuSync(MmuSync sync)
{
    gMmuSync = sync;
}

Types::U32 WorldSwitch::CoreCount()
{
    return gCoreCount;
}

WorldSwitch::World WorldSwitch::WorldOf(Types::U32 coreIndex)
{
    if (coreIndex >= Types::NUM_CORES) return World::Off;
    return gCores[coreIndex].world;
}

void WorldSwitch::SetWorld(Types::U32 coreIndex, World world)
{
    if (coreIndex >= Types::NUM_CORES) return;
    gCores[coreIndex].world = world;
}

CpuState::Core& WorldSwitch::SecureState(Types::U32 coreIndex)
{
    return SecureCore(coreIndex);
}

void WorldSwitch::BindSecureCore(Types::U32 coreIndex, CpuState::Core* core)
{
    if (coreIndex >= Types::NUM_CORES) return;
    gBound[coreIndex] = core != nullptr ? core : &gCores[coreIndex].secure;
}

void WorldSwitch::CaptureNonSecure(Types::U32 coreIndex, NonSecureRegs& regs)
{
    if (coreIndex >= Types::NUM_CORES) return;

    CpuState::Core& core = SecureCore(coreIndex);

    for (Types::U32 index = 0; index < 31; ++index) regs.x[index] = core.x[index];
    regs.pc = core.pc;
    regs.cpsr = Exception::PackPstate(core);

    gCores[coreIndex].world = World::NonSecure;
}

void WorldSwitch::EnterMonitorFromSmc(Types::U32 coreIndex, const NonSecureRegs& regs, Types::U64 syndrome)
{
    if (coreIndex >= Types::NUM_CORES) return;
    EnterMonitor(coreIndex, regs, regs.pc + SMC_RETURN_STEP, syndrome, VECTOR_LOWER_SYNC);
}

void WorldSwitch::EnterMonitorFromFiq(Types::U32 coreIndex, const NonSecureRegs& regs)
{
    if (coreIndex >= Types::NUM_CORES) return;
    EnterMonitor(coreIndex, regs, regs.pc, 0, VECTOR_LOWER_FIQ);
}

Types::Status WorldSwitch::RunSecure(Types::U32 coreIndex, Types::U32 maxSteps)
{
    if (coreIndex >= Types::NUM_CORES) return Types::Status::InvalidArgument;

    CpuState::Core& core = SecureCore(coreIndex);

    Types::U64 syncedSequence = ~Types::U64(0);

    for (Types::U32 step = 0; step < maxSteps; ++step)
    {
        if (gMmuSync != nullptr)
        {
            const Types::U64 sequence = Interpreter::SystemSequence();
            if (syncedSequence != sequence)
            {
                gMmuSync(core);
                syncedSequence = sequence;
            }
        }

        core.exitRequest = Types::EXIT_NONE;

        const Types::Status status = Interpreter::Step(core);
        if (!Types::IsOk(status)) return status;

        if ((core.exitRequest & Types::EXIT_WORLD) != 0) return Types::Status::Ok;
    }

    return Types::Status::Fault;
}

Types::Status WorldSwitch::ServiceSmc(Types::U32 coreIndex, NonSecureRegs& regs, Types::U64 syndrome, Types::U32 maxSteps)
{
    if (coreIndex >= Types::NUM_CORES) return Types::Status::InvalidArgument;

    EnterMonitorFromSmc(coreIndex, regs, syndrome);

    const Types::Status status = RunSecure(coreIndex, maxSteps);
    if (!Types::IsOk(status)) return status;

    CaptureNonSecure(coreIndex, regs);
    return Types::Status::Ok;
}
