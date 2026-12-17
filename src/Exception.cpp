#include "Exception.hpp"
#include "SysReg.hpp"

#include <atomic>

static constexpr Types::U8 EL_MASK = 3;
static constexpr Types::U8 EL0 = 0;
static constexpr Types::U8 EL1 = 1;
static constexpr Types::U8 EL2 = 2;
static constexpr Types::U8 EL3 = 3;

static constexpr Types::U64 VECTOR_CURRENT_EL_SP0 = 0x000;
static constexpr Types::U64 VECTOR_CURRENT_EL_SPX = 0x200;
static constexpr Types::U64 VECTOR_LOWER_EL_AARCH64 = 0x400;
static constexpr Types::U64 VECTOR_LOWER_EL_AARCH32 = 0x600;
static constexpr Types::U64 VECTOR_KIND_STRIDE = 0x080;

static constexpr Types::U32 ESR_EC_SHIFT = 26;
static constexpr Types::U32 ESR_IL_SHIFT = 25;
static constexpr Types::U64 ESR_ISS_MASK = 0x01FFFFFF;

static constexpr Types::U32 ABORT_FSC_MASK = 0x3F;
static constexpr Types::U32 ABORT_WNR_BIT = 6;

static constexpr Types::U64 SPSR_NZCV_MASK = 0xF0000000;
static constexpr Types::U32 SPSR_DIT_BIT = 24;
static constexpr Types::U32 SPSR_TCO_BIT = 25;
static constexpr Types::U32 SPSR_UAO_BIT = 23;
static constexpr Types::U32 SPSR_PAN_BIT = 22;
static constexpr Types::U32 SPSR_IL_BIT = 20;
static constexpr Types::U32 SPSR_SSBS_BIT = 12;
static constexpr Types::U32 SPSR_BTYPE_SHIFT = 10;
static constexpr Types::U64 SPSR_BTYPE_MASK = 3;
static constexpr Types::U32 SPSR_DAIF_SHIFT = 6;
static constexpr Types::U64 SPSR_DAIF_MASK = 0x0F;
static constexpr Types::U32 SPSR_AARCH32_BIT = 4;
static constexpr Types::U32 SPSR_MODE_RES0_BIT = 1;
static constexpr Types::U32 SPSR_EL_SHIFT = 2;
static constexpr Types::U64 SPSR_EL_MASK = 3;
static constexpr Types::U64 SPSR_SP_MASK = 1;

static constexpr Types::U8 DAIF_D_BIT = 0x08;
static constexpr Types::U8 DAIF_A_BIT = 0x04;
static constexpr Types::U8 DAIF_I_BIT = 0x02;
static constexpr Types::U8 DAIF_F_BIT = 0x01;
static constexpr Types::U8 DAIF_MASK_ALL = DAIF_D_BIT | DAIF_A_BIT | DAIF_I_BIT | DAIF_F_BIT;

static constexpr Types::U8 SCTLR_OP0 = 3;
static constexpr Types::U8 SCTLR_EL1_OP1 = 0;
static constexpr Types::U8 SCTLR_EL2_OP1 = 4;
static constexpr Types::U8 SCTLR_CRN = 1;
static constexpr Types::U8 SCTLR_CRM = 0;
static constexpr Types::U8 SCTLR_OP2 = 0;
static constexpr Types::U32 SCTLR_SPAN_BIT = 23;
static constexpr Types::U32 SCTLR_DSSBS_BIT = 44;

static constexpr Types::U8 SCTLR_EL3_OP1 = 6;

static constexpr Types::U64 SCR_NS = Types::U64(1) << 0;
static constexpr Types::U64 SCR_IRQ = Types::U64(1) << 1;
static constexpr Types::U64 SCR_FIQ = Types::U64(1) << 2;
static constexpr Types::U64 SCR_EA = Types::U64(1) << 3;
static constexpr Types::U64 SCR_SMD = Types::U64(1) << 7;
static constexpr Types::U64 SCR_HCE = Types::U64(1) << 8;

static constexpr Types::U64 HCR_FMO = Types::U64(1) << 3;
static constexpr Types::U64 HCR_IMO = Types::U64(1) << 4;
static constexpr Types::U64 HCR_AMO = Types::U64(1) << 5;
static constexpr Types::U64 HCR_TSC = Types::U64(1) << 19;
static constexpr Types::U64 HCR_TGE = Types::U64(1) << 27;

static constexpr Types::U8 NOT_TAKEN = 0xFF;

static constexpr Types::U32 INSTRUCTION_BYTES = 4;

static std::atomic<bool> gEl3Implemented{false};
static std::atomic<Types::U8> gPendingIrq[Types::NUM_CORES];
static std::atomic<Types::U8> gPendingFiq[Types::NUM_CORES];
static std::atomic<Types::U32> gPendingExit[Types::NUM_CORES];
static std::atomic<CpuState::Core*> gCores[Types::NUM_CORES];
static Types::U8 gDit[Types::NUM_CORES];
static Types::U8 gIl[Types::NUM_CORES];

static Types::U32 CoreSlot(const CpuState::Core& core)
{
    return (core.coreIndex < Types::NUM_CORES) ? core.coreIndex : 0;
}

static void RequestExit(CpuState::Core& core, Types::U32 reason)
{
    std::atomic_ref<Types::U32> request(core.exitRequest);

    request.fetch_or(reason, std::memory_order_release);
}

static void ClearRegistration(Types::U32 coreIndex)
{
    gPendingIrq[coreIndex].store(0, std::memory_order_relaxed);
    gPendingFiq[coreIndex].store(0, std::memory_order_relaxed);
    gPendingExit[coreIndex].store(Types::EXIT_NONE, std::memory_order_relaxed);
    gCores[coreIndex].store(nullptr, std::memory_order_relaxed);
    gDit[coreIndex] = 0;
    gIl[coreIndex] = 0;
}

static void RegisterCore(CpuState::Core& core)
{
    if (core.coreIndex >= Types::NUM_CORES) return;

    gCores[core.coreIndex].store(&core, std::memory_order_release);

    const Types::U32 posted = gPendingExit[core.coreIndex].exchange(Types::EXIT_NONE, std::memory_order_acq_rel);

    if (posted == Types::EXIT_NONE) return;

    RequestExit(core, posted);
}

static void PostExit(Types::U32 coreIndex, Types::U32 reason)
{
    gPendingExit[coreIndex].fetch_or(reason, std::memory_order_release);

    CpuState::Core* target = gCores[coreIndex].load(std::memory_order_acquire);

    if (target == nullptr) return;

    const Types::U32 posted = gPendingExit[coreIndex].exchange(Types::EXIT_NONE, std::memory_order_acq_rel);

    if (posted == Types::EXIT_NONE) return;

    RequestExit(*target, posted);
}

static bool IsSourceAarch32(const CpuState::Core& core)
{
    return false;
}

static Types::U8 TargetExceptionLevel(const CpuState::Core& core, Exception::SyndromeClass syndromeClass)
{
    const Types::U8 sourceEl = core.currentEl & EL_MASK;

    if (syndromeClass == Exception::SyndromeClass::Hvc64) return EL2;
    if (sourceEl >= EL2) return EL2;

    return EL1;
}

static Types::U64 ScrEl3(const CpuState::Core& core)
{
    return SysReg::ReadStored(CoreSlot(core), SysReg::PackEncoding(3, 6, 1, 1, 0));
}

static bool El2Enabled(const CpuState::Core& core)
{
    return (ScrEl3(core) & SCR_NS) != 0;
}

static Types::U64 HcrEl2(const CpuState::Core& core)
{
    if (!El2Enabled(core)) return 0;

    return SysReg::ReadStored(CoreSlot(core), SysReg::PackEncoding(3, 4, 1, 1, 0));
}

static Types::U8 RouteSynchronous(const CpuState::Core& core, Exception::SyndromeClass syndromeClass)
{
    const Types::U8 sourceEl = core.currentEl & EL_MASK;

    if (syndromeClass == Exception::SyndromeClass::Smc64) return EL3;
    if (syndromeClass == Exception::SyndromeClass::Hvc64) return sourceEl == EL3 ? EL3 : EL2;
    if (sourceEl >= EL2) return sourceEl;
    if (sourceEl == EL0 && (HcrEl2(core) & HCR_TGE) != 0) return EL2;

    return EL1;
}

static Types::U8 RouteAsynchronous(const CpuState::Core& core, Exception::Kind kind)
{
    const Types::U8 sourceEl = core.currentEl & EL_MASK;
    const Types::U64 scr = ScrEl3(core);
    const Types::U64 hcr = HcrEl2(core);

    Types::U64 scrBit = SCR_EA;
    Types::U64 hcrBit = HCR_AMO;

    if (kind == Exception::Kind::Irq)
    {
        scrBit = SCR_IRQ;
        hcrBit = HCR_IMO;
    }
    else if (kind == Exception::Kind::Fiq)
    {
        scrBit = SCR_FIQ;
        hcrBit = HCR_FMO;
    }

    Types::U8 targetEl = EL1;

    if ((scr & scrBit) != 0) targetEl = EL3;
    else if ((hcr & (hcrBit | HCR_TGE)) != 0) targetEl = EL2;

    if (targetEl < sourceEl) return NOT_TAKEN;

    return targetEl;
}

static bool AsynchronousTakeable(const CpuState::Core& core, Exception::Kind kind, Types::U8 maskBit)
{
    if (!gEl3Implemented.load(std::memory_order_relaxed)) return (core.daif & maskBit) == 0;

    const Types::U8 targetEl = RouteAsynchronous(core, kind);
    if (targetEl == NOT_TAKEN) return false;
    if (targetEl > (core.currentEl & EL_MASK)) return true;

    return (core.daif & maskBit) == 0;
}

static Types::U64 ComputeVectorOffset(Types::U8 targetEl, Types::U8 sourceEl, Types::U8 spSel, bool sourceAarch32,
                                      Exception::Kind kind)
{
    Types::U64 group = VECTOR_LOWER_EL_AARCH64;

    if (sourceEl == targetEl) group = (spSel == 0) ? VECTOR_CURRENT_EL_SP0 : VECTOR_CURRENT_EL_SPX;
    else if (sourceAarch32) group = VECTOR_LOWER_EL_AARCH32;

    return group + (static_cast<Types::U64>(kind) * VECTOR_KIND_STRIDE);
}

static Types::U64 PackSpsr(const CpuState::Core& core)
{
    const Types::U32 slot = CoreSlot(core);

    Types::U64 spsr = static_cast<Types::U64>(CpuState::PackNzcv(core)) & SPSR_NZCV_MASK;

    if (gDit[slot] != 0) spsr |= Types::U64(1) << SPSR_DIT_BIT;
    if (gIl[slot] != 0) spsr |= Types::U64(1) << SPSR_IL_BIT;
    if (core.tco != 0) spsr |= Types::U64(1) << SPSR_TCO_BIT;
    if (core.uao != 0) spsr |= Types::U64(1) << SPSR_UAO_BIT;
    if (core.pan != 0) spsr |= Types::U64(1) << SPSR_PAN_BIT;
    if (core.ssbs != 0) spsr |= Types::U64(1) << SPSR_SSBS_BIT;

    spsr |= (static_cast<Types::U64>(core.btype) & SPSR_BTYPE_MASK) << SPSR_BTYPE_SHIFT;
    spsr |= (static_cast<Types::U64>(core.daif) & SPSR_DAIF_MASK) << SPSR_DAIF_SHIFT;
    spsr |= (static_cast<Types::U64>(core.currentEl) & SPSR_EL_MASK) << SPSR_EL_SHIFT;
    spsr |= static_cast<Types::U64>(core.spSel) & SPSR_SP_MASK;

    return spsr;
}

static void UnpackSpsr(CpuState::Core& core, Types::U64 spsr)
{
    const Types::U32 slot = CoreSlot(core);

    CpuState::UnpackNzcv(core, static_cast<Types::U32>(spsr & SPSR_NZCV_MASK));

    gDit[slot] = static_cast<Types::U8>((spsr >> SPSR_DIT_BIT) & 1);
    gIl[slot] = static_cast<Types::U8>((spsr >> SPSR_IL_BIT) & 1);

    core.tco = static_cast<Types::U8>((spsr >> SPSR_TCO_BIT) & 1);
    core.uao = static_cast<Types::U8>((spsr >> SPSR_UAO_BIT) & 1);
    core.pan = static_cast<Types::U8>((spsr >> SPSR_PAN_BIT) & 1);
    core.ssbs = static_cast<Types::U8>((spsr >> SPSR_SSBS_BIT) & 1);
    core.btype = static_cast<Types::U8>((spsr >> SPSR_BTYPE_SHIFT) & SPSR_BTYPE_MASK);
    core.daif = static_cast<Types::U8>((spsr >> SPSR_DAIF_SHIFT) & SPSR_DAIF_MASK);
}

Types::U64 Exception::PackPstate(const CpuState::Core& core)
{
    return PackSpsr(core);
}

void Exception::ApplyPstate(CpuState::Core& core, Types::U64 pstate)
{
    RegisterCore(core);
    UnpackSpsr(core, pstate);
}

static Types::U32 SctlrEncoding(Types::U8 targetEl)
{
    if (targetEl == EL3) return SysReg::PackEncoding(SCTLR_OP0, SCTLR_EL3_OP1, SCTLR_CRN, SCTLR_CRM, SCTLR_OP2);
    if (targetEl >= EL2) return SysReg::PackEncoding(SCTLR_OP0, SCTLR_EL2_OP1, SCTLR_CRN, SCTLR_CRM, SCTLR_OP2);

    return SysReg::PackEncoding(SCTLR_OP0, SCTLR_EL1_OP1, SCTLR_CRN, SCTLR_CRM, SCTLR_OP2);
}

static void ApplyControlledEntryState(CpuState::Core& core, Types::U8 targetEl)
{
    Types::Status status = Types::Status::Ok;
    const Types::U64 sctlr = SysReg::Read(core, SctlrEncoding(targetEl), status);

    if (!Types::IsOk(status)) return;

    core.ssbs = static_cast<Types::U8>((sctlr >> SCTLR_DSSBS_BIT) & 1);

    if (targetEl != EL1) return;
    if (((sctlr >> SCTLR_SPAN_BIT) & 1) != 0) return;

    core.pan = 1;
}

static bool SyndromeUsesFaultAddress(Exception::SyndromeClass syndromeClass)
{
    if (syndromeClass == Exception::SyndromeClass::DataAbortLowerEl) return true;
    if (syndromeClass == Exception::SyndromeClass::DataAbortSameEl) return true;
    if (syndromeClass == Exception::SyndromeClass::InstructionAbortLowerEl) return true;
    if (syndromeClass == Exception::SyndromeClass::InstructionAbortSameEl) return true;
    if (syndromeClass == Exception::SyndromeClass::PcAlignment) return true;

    return false;
}

static Types::U64 PreferredReturnAddress(const CpuState::Core& core, Exception::Kind kind,
                                         Exception::SyndromeClass syndromeClass)
{
    if (kind != Exception::Kind::Synchronous) return core.pc;
    if (syndromeClass == Exception::SyndromeClass::Svc64) return core.pc + INSTRUCTION_BYTES;
    if (syndromeClass == Exception::SyndromeClass::Hvc64) return core.pc + INSTRUCTION_BYTES;

    return core.pc;
}

static Types::U32 ExitReasonFor(Exception::Kind kind)
{
    if (kind == Exception::Kind::Synchronous) return Types::EXIT_FAULT;

    return Types::EXIT_INTERRUPT;
}

Types::Status Exception::Initialise()
{
    for (Types::U32 index = 0; index < Types::NUM_CORES; index += 1)
    {
        ClearRegistration(index);
    }

    return Types::Status::Ok;
}

void Exception::Shutdown()
{
    for (Types::U32 index = 0; index < Types::NUM_CORES; index += 1)
    {
        ClearRegistration(index);
    }

    gEl3Implemented.store(false, std::memory_order_relaxed);
}

void Exception::SetEl3Implemented(bool implemented)
{
    gEl3Implemented.store(implemented, std::memory_order_relaxed);
}

bool Exception::El3Implemented()
{
    return gEl3Implemented.load(std::memory_order_relaxed);
}

bool Exception::IsSecure(const CpuState::Core& core)
{
    if (!gEl3Implemented.load(std::memory_order_relaxed)) return false;
    if ((core.currentEl & EL_MASK) == EL3) return true;

    return (ScrEl3(core) & SCR_NS) == 0;
}

static bool HypervisorCallUndefined(const CpuState::Core& core)
{
    const Types::U8 sourceEl = core.currentEl & EL_MASK;

    if (sourceEl == EL0) return true;
    if ((ScrEl3(core) & SCR_HCE) == 0) return true;

    return sourceEl != EL3 && !El2Enabled(core);
}

static Types::U8 ResolveRoutedTarget(CpuState::Core& core, Exception::Kind kind, Exception::SyndromeClass& syndromeClass,
                                     Types::U32& iss, Types::U64& returnAddress)
{
    const Types::U8 sourceEl = core.currentEl & EL_MASK;

    returnAddress = PreferredReturnAddress(core, kind, syndromeClass);

    if (kind != Exception::Kind::Synchronous) return RouteAsynchronous(core, kind);

    if (syndromeClass == Exception::SyndromeClass::Smc64)
    {
        if (sourceEl == EL0 || (ScrEl3(core) & SCR_SMD) != 0)
        {
            syndromeClass = Exception::SyndromeClass::Unknown;
            iss = 0;
            return RouteSynchronous(core, syndromeClass);
        }

        if (sourceEl == EL1 && (HcrEl2(core) & HCR_TSC) != 0) return EL2;

        returnAddress = core.pc + INSTRUCTION_BYTES;
        return EL3;
    }

    if (syndromeClass == Exception::SyndromeClass::Hvc64 && HypervisorCallUndefined(core))
    {
        syndromeClass = Exception::SyndromeClass::Unknown;
        iss = 0;
        returnAddress = core.pc;
    }

    return RouteSynchronous(core, syndromeClass);
}

void Exception::Raise(CpuState::Core& core, Kind kind, SyndromeClass syndromeClass, Types::U32 iss,
                      Types::U64 faultAddress)
{
    RegisterCore(core);

    const Types::U8 sourceEl = core.currentEl & EL_MASK;
    const bool el3Implemented = gEl3Implemented.load(std::memory_order_relaxed);

    if (sourceEl >= EL3 && !el3Implemented)
    {
        RequestExit(core, Types::EXIT_FAULT);
        return;
    }

    if (kind == Kind::Synchronous && syndromeClass == SyndromeClass::Smc64 && !el3Implemented)
    {
        core.pc += INSTRUCTION_BYTES;
        RequestExit(core, Types::EXIT_SMC);
        return;
    }

    Types::U8 targetEl = 0;
    Types::U64 returnAddress = 0;

    if (el3Implemented)
    {
        targetEl = ResolveRoutedTarget(core, kind, syndromeClass, iss, returnAddress);
        if (targetEl == NOT_TAKEN) return;
    }
    else
    {
        targetEl = TargetExceptionLevel(core, syndromeClass);
        returnAddress = PreferredReturnAddress(core, kind, syndromeClass);
    }

    core.elr[targetEl] = returnAddress;
    core.spsr[targetEl] = PackSpsr(core);
    core.esr[targetEl] = 0;

    if (kind == Kind::Synchronous)
    {
        const Types::U64 ec = static_cast<Types::U64>(syndromeClass);

        core.esr[targetEl] = (ec << ESR_EC_SHIFT) | (Types::U64(1) << ESR_IL_SHIFT) |
                             (static_cast<Types::U64>(iss) & ESR_ISS_MASK);

        if (SyndromeUsesFaultAddress(syndromeClass)) core.far[targetEl] = faultAddress;
    }

    const Types::U64 offset = ComputeVectorOffset(targetEl, sourceEl, core.spSel, IsSourceAarch32(core), kind);

    core.currentEl = targetEl;
    core.spSel = 1;
    core.daif = DAIF_MASK_ALL;
    core.btype = 0;
    core.uao = 0;
    core.tco = 1;
    gIl[CoreSlot(core)] = 0;

    ApplyControlledEntryState(core, targetEl);

    core.pc = core.vbar[targetEl] + offset;

    RequestExit(core, ExitReasonFor(kind));
}

static Types::U8 SynchronousTarget(const CpuState::Core& core, Exception::SyndromeClass syndromeClass)
{
    if (gEl3Implemented.load(std::memory_order_relaxed)) return RouteSynchronous(core, syndromeClass);

    return TargetExceptionLevel(core, syndromeClass);
}

void Exception::RaiseDataAbort(CpuState::Core& core, Types::GuestVirt address, Types::AccessType accessType,
                               Types::U32 faultStatusCode)
{
    const Types::U8 sourceEl = core.currentEl & EL_MASK;
    const Types::U8 targetEl = SynchronousTarget(core, SyndromeClass::DataAbortLowerEl);
    const SyndromeClass syndromeClass = (sourceEl == targetEl) ? SyndromeClass::DataAbortSameEl
                                                              : SyndromeClass::DataAbortLowerEl;

    Types::U32 iss = faultStatusCode & ABORT_FSC_MASK;

    if (accessType == Types::AccessType::Write) iss |= Types::U32(1) << ABORT_WNR_BIT;

    Raise(core, Kind::Synchronous, syndromeClass, iss, address);
}

void Exception::RaiseInstructionAbort(CpuState::Core& core, Types::GuestVirt address, Types::U32 faultStatusCode)
{
    const Types::U8 sourceEl = core.currentEl & EL_MASK;
    const Types::U8 targetEl = SynchronousTarget(core, SyndromeClass::InstructionAbortLowerEl);
    const SyndromeClass syndromeClass = (sourceEl == targetEl) ? SyndromeClass::InstructionAbortSameEl
                                                              : SyndromeClass::InstructionAbortLowerEl;

    Raise(core, Kind::Synchronous, syndromeClass, faultStatusCode & ABORT_FSC_MASK, address);
}

void Exception::RaiseUndefined(CpuState::Core& core)
{
    Raise(core, Kind::Synchronous, SyndromeClass::Unknown, 0, 0);
}

void Exception::SetPendingIrq(Types::U32 coreIndex, bool pending)
{
    if (coreIndex >= Types::NUM_CORES) return;

    gPendingIrq[coreIndex].store(pending ? 1 : 0, std::memory_order_release);

    if (!pending) return;

    PostExit(coreIndex, Types::EXIT_INTERRUPT);
}

void Exception::SetPendingFiq(Types::U32 coreIndex, bool pending)
{
    if (coreIndex >= Types::NUM_CORES) return;

    gPendingFiq[coreIndex].store(pending ? 1 : 0, std::memory_order_release);

    if (!pending) return;

    PostExit(coreIndex, Types::EXIT_INTERRUPT);
}

bool Exception::HasPendingInterrupt(const CpuState::Core& core)
{
    if (core.coreIndex >= Types::NUM_CORES) return false;

    if (gPendingFiq[core.coreIndex].load(std::memory_order_acquire) != 0 && AsynchronousTakeable(core, Kind::Fiq, DAIF_F_BIT)) return true;
    if (gPendingIrq[core.coreIndex].load(std::memory_order_acquire) != 0 && AsynchronousTakeable(core, Kind::Irq, DAIF_I_BIT)) return true;

    return false;
}

void Exception::DeliverPending(CpuState::Core& core)
{
    if (core.coreIndex >= Types::NUM_CORES) return;

    RegisterCore(core);

    if (gPendingFiq[core.coreIndex].load(std::memory_order_acquire) != 0 && AsynchronousTakeable(core, Kind::Fiq, DAIF_F_BIT))
    {
        Raise(core, Kind::Fiq, SyndromeClass::Unknown, 0, 0);
        return;
    }

    if (gPendingIrq[core.coreIndex].load(std::memory_order_acquire) != 0 && AsynchronousTakeable(core, Kind::Irq, DAIF_I_BIT))
    {
        Raise(core, Kind::Irq, SyndromeClass::Unknown, 0, 0);
    }
}

Types::Status Exception::Eret(CpuState::Core& core)
{
    RegisterCore(core);

    const Types::U8 sourceEl = core.currentEl & EL_MASK;

    if (sourceEl == EL0)
    {
        RequestExit(core, Types::EXIT_FAULT);
        return Types::Status::Fault;
    }

    const bool el3Implemented = gEl3Implemented.load(std::memory_order_relaxed);

    if (sourceEl >= EL3 && !el3Implemented)
    {
        RequestExit(core, Types::EXIT_FAULT);
        return Types::Status::Unsupported;
    }

    const Types::U64 spsr = core.spsr[sourceEl];
    const Types::U64 elr = core.elr[sourceEl];

    if (((spsr >> SPSR_AARCH32_BIT) & 1) != 0)
    {
        core.spsr[sourceEl] = spsr | (Types::U64(1) << SPSR_IL_BIT);
        RequestExit(core, Types::EXIT_FAULT);
        return Types::Status::Unsupported;
    }

    const Types::U8 targetEl = static_cast<Types::U8>((spsr >> SPSR_EL_SHIFT) & SPSR_EL_MASK);
    const Types::U8 targetSp = static_cast<Types::U8>(spsr & SPSR_SP_MASK);
    const bool modeReserved = ((spsr >> SPSR_MODE_RES0_BIT) & 1) != 0;
    const bool el0WithSpx = (targetEl == EL0) && (targetSp != 0);
    const bool secureEl2 = el3Implemented && targetEl == EL2 && !El2Enabled(core);

    if (targetEl > sourceEl || modeReserved || el0WithSpx || secureEl2)
    {
        core.spsr[sourceEl] = spsr | (Types::U64(1) << SPSR_IL_BIT);
        RequestExit(core, Types::EXIT_FAULT);
        return Types::Status::Fault;
    }

    const bool wasSecure = Exception::IsSecure(core);

    UnpackSpsr(core, spsr);

    core.currentEl = targetEl;
    core.spSel = (targetEl == EL0) ? 0 : targetSp;
    core.pc = elr;

    const bool leavesSecure = wasSecure && !Exception::IsSecure(core);

    RequestExit(core, leavesSecure ? (Types::EXIT_ERET | Types::EXIT_WORLD) : Types::EXIT_ERET);

    return Types::Status::Ok;
}

void Exception::SaveState(Exception::SavedState& state)
{
    for (Types::U32 index = 0; index < Types::NUM_CORES; ++index)
    {
        state.pendingIrq[index] = gPendingIrq[index].load(std::memory_order_relaxed);
        state.pendingFiq[index] = gPendingFiq[index].load(std::memory_order_relaxed);
        state.pendingExit[index] = gPendingExit[index].load(std::memory_order_relaxed);
        state.dit[index] = gDit[index];
        state.il[index] = gIl[index];
    }
}

void Exception::RestoreState(const Exception::SavedState& state)
{
    for (Types::U32 index = 0; index < Types::NUM_CORES; ++index)
    {
        gPendingIrq[index].store(state.pendingIrq[index], std::memory_order_relaxed);
        gPendingFiq[index].store(state.pendingFiq[index], std::memory_order_relaxed);
        gPendingExit[index].store(state.pendingExit[index], std::memory_order_relaxed);
        gDit[index] = state.dit[index];
        gIl[index] = state.il[index];
    }
}
