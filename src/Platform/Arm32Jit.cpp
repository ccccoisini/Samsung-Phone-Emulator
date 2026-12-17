#include "Arm32Jit.hpp"

#include "Arm32JitInternal.hpp"
#include "Clock.hpp"
#include "JitMemory.hpp"
#include "Log.hpp"
#include "Mmu.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace Arm32JitInternal;

using BlockFunction = Types::U32 (*)(Arm32::State*, CpuState::Core*);

static constexpr Types::I32 FRAME_BYTES = 112;
static constexpr Types::U32 WIDE_THUMB_PREFIX = 0xE800;
static constexpr Types::U32 CONDITION_ALWAYS = 14;
static constexpr Types::U32 CONDITION_NONE = 15;
static constexpr Types::U64 LOAD_FAULT_BIT = 1ull << 32;
static constexpr Types::U32 DEADLINE_CHECK_MASK = 31u;

struct BlockEntry
{
    Types::U64 key;
    Types::GuestPhys physicalPage;
    BlockFunction code;
};

struct ThreadJit
{
    JitMemory::Region region;
    bool initialised;
    bool unavailable;
    Arm32::CounterSource counter;
    Arm32Jit::Stats stats;
    BlockEntry table[Arm32Jit::BLOCK_TABLE_SIZE];
    Types::U32 scratch[Arm32Jit::MAX_BLOCK_WORDS];

    ~ThreadJit()
    {
        if (initialised) JitMemory::Destroy(region);
    }
};

static thread_local ThreadJit threadJit;
static int gEnabled = -1;
static int gTrace = -1;

static bool Tracing()
{
    if (gTrace < 0) gTrace = std::getenv(Arm32Jit::TRACE_ENV) != nullptr ? 1 : 0;

    return gTrace == 1;
}

static Types::U32 FallbackStep(Arm32::State* state, CpuState::Core* core)
{
    return static_cast<Types::U32>(Arm32::Step(*state, *core, threadJit.counter));
}

static Types::U64 HelperLoad(Arm32::State* state, CpuState::Core* core, Types::U32 address, Types::U32 bytes)
{
    Types::Status status = Types::Status::Ok;
    const Types::U64 value = Mmu::Read(*core, address, static_cast<Types::AccessSize>(bytes), status);

    if (Types::IsOk(status)) return value & 0xFFFFFFFFull;

    state->fault = Mmu::LastFault(core->coreIndex);

    return LOAD_FAULT_BIT;
}

static Types::U32 HelperStore(Arm32::State* state, CpuState::Core* core, Types::U32 address, Types::U32 value, Types::U32 bytes)
{
    Types::Status status = Types::Status::Ok;

    Mmu::Write(*core, address, value, static_cast<Types::AccessSize>(bytes), status);
    state->exclusiveBytes = 0;

    if (Types::IsOk(status)) return 0;

    state->fault = Mmu::LastFault(core->coreIndex);

    return 1;
}

Types::U32 Arm32JitInternal::HostRegister(Types::U32 guest)
{
    if (guest < 8) return 19 + guest;
    if (guest < 15) return 9 + (guest - 8);

    return NO_REGISTER;
}

Types::U32 Arm32JitInternal::ModeBits(bool thumb, Types::U32 itState)
{
    return (thumb ? THUMB_BIT : 0u) | ((itState & 3u) << 25) | ((itState & 0xFCu) << 8);
}

Types::U32 Arm32JitInternal::ItAfter(const Translation& t)
{
    return t.thumb ? AdvanceIt(t.itState) : t.itState;
}

Types::U32 Arm32JitInternal::AdvanceIt(Types::U32 itState)
{
    if ((itState & 7u) == 0) return 0;

    return (itState & 0xE0u) | ((itState << 1) & 0x1Fu);
}

void Arm32JitInternal::EmitRecordInstruction(Translation& t)
{
    A64Emitter::MovImm32(t.buffer, TEMP0, t.instruction);
    A64Emitter::StoreImm(t.buffer, A64Emitter::Size::Word, TEMP0, STATE, INSTRUCTION_OFFSET);
    A64Emitter::Movz(t.buffer, false, TEMP0, t.bytes, 0);
    A64Emitter::StoreImm(t.buffer, A64Emitter::Size::Word, TEMP0, STATE, INSTRUCTION_BYTES_OFFSET);
}

void Arm32JitInternal::EmitSupervisorCall(Translation& t, Types::U32 immediate)
{
    EmitRecordInstruction(t);
    A64Emitter::MovImm32(t.buffer, TEMP0, immediate);
    A64Emitter::StoreImm(t.buffer, A64Emitter::Size::Word, TEMP0, STATE, IMMEDIATE_OFFSET);
    EmitExit(t, Arm32::Result::SupervisorCall, t.nextPc, t.index - t.retiredBase + 1, ModeBits(t.thumb, ItAfter(t)));
    t.branched = true;
}

void Arm32JitInternal::EmitExit(Translation& t, Arm32::Result result, Types::U32 pc, Types::U32 retired, Types::U32 modeBits)
{
    A64Emitter::MovImm32(t.buffer, EXIT_PC, pc);
    A64Emitter::MovImm32(t.buffer, EXIT_MODE, modeBits);
    EmitExitDynamic(t, result, retired);
}

void Arm32JitInternal::EmitExitDynamic(Translation& t, Arm32::Result result, Types::U32 retired)
{
    A64Emitter::Movz(t.buffer, false, EXIT_RESULT, static_cast<Types::U32>(result), 0);
    A64Emitter::MovImm32(t.buffer, EXIT_RETIRED, retired);
    A64Emitter::B(t.buffer, t.exit);
}

void Arm32JitInternal::EmitBranchExit(Translation& t, Types::U32 targetPc)
{
    EmitExit(t, Arm32::Result::Continue, targetPc, t.index - t.retiredBase + 1, ModeBits(t.thumb, ItAfter(t)));
    t.branched = true;
}

void Arm32JitInternal::EmitRegisterBranchExit(Translation& t, Types::U32 targetRegister, bool interworking)
{
    const Types::U32 itAfter = ModeBits(false, ItAfter(t));

    if (!interworking)
    {
        A64Emitter::MovImm32(t.buffer, CALL_TEMP, t.thumb ? 0xFFFFFFFEu : 0xFFFFFFFCu);
        A64Emitter::AndReg(t.buffer, false, false, EXIT_PC, targetRegister, CALL_TEMP, A64Emitter::Shift::Lsl, 0);
        A64Emitter::MovImm32(t.buffer, EXIT_MODE, ModeBits(t.thumb, ItAfter(t)));
    }
    else
    {
        A64Emitter::Ubfx(t.buffer, false, EXIT_MODE, targetRegister, 0, 1);
        A64Emitter::MovImm32(t.buffer, CALL_TEMP, 0xFFFFFFFEu);
        A64Emitter::AndReg(t.buffer, false, false, EXIT_PC, targetRegister, CALL_TEMP, A64Emitter::Shift::Lsl, 0);
        A64Emitter::Movz(t.buffer, false, CALL_TEMP, 1, 0);
        A64Emitter::EorReg(t.buffer, false, CALL_TEMP, EXIT_MODE, CALL_TEMP, A64Emitter::Shift::Lsl, 0);
        A64Emitter::BicReg(t.buffer, false, false, EXIT_PC, EXIT_PC, CALL_TEMP, A64Emitter::Shift::Lsl, 1);
        A64Emitter::LslImm(t.buffer, false, EXIT_MODE, EXIT_MODE, 5);

        if (itAfter != 0)
        {
            A64Emitter::MovImm32(t.buffer, CALL_TEMP, itAfter);
            A64Emitter::OrrReg(t.buffer, false, EXIT_MODE, EXIT_MODE, CALL_TEMP, A64Emitter::Shift::Lsl, 0);
        }
    }

    EmitExitDynamic(t, Arm32::Result::Continue, t.index - t.retiredBase + 1);
    t.branched = true;
}

void Arm32JitInternal::EmitFallback(Translation& t)
{
    A64Emitter::MovImm32(t.buffer, EXIT_PC, t.pc);
    A64Emitter::MovImm32(t.buffer, EXIT_RETIRED, t.index - t.retiredBase);
    A64Emitter::MovImm32(t.buffer, EXIT_MODE, ModeBits(t.thumb, t.itState));
    A64Emitter::Bl(t.buffer, t.spill);
    A64Emitter::MovReg(t.buffer, true, 0, STATE);
    A64Emitter::MovReg(t.buffer, true, 1, CORE);
    A64Emitter::MovImm64(t.buffer, CALL_TEMP, reinterpret_cast<Types::U64>(&FallbackStep));
    A64Emitter::Blr(t.buffer, CALL_TEMP);
    A64Emitter::Cbnz(t.buffer, false, 0, t.rawEpilogue);
    A64Emitter::LoadImm(t.buffer, A64Emitter::Size::Word, FLAGS_TEMP, STATE, PC_OFFSET);
    A64Emitter::MovImm32(t.buffer, CALL_TEMP, t.nextPc);
    A64Emitter::SubReg(t.buffer, false, true, A64Emitter::ZR, FLAGS_TEMP, CALL_TEMP, A64Emitter::Shift::Lsl, 0);
    A64Emitter::BCond(t.buffer, A64Emitter::Cond::Ne, t.rawEpilogue);
    A64Emitter::LoadImm(t.buffer, A64Emitter::Size::Word, FLAGS_TEMP, STATE, CPSR_OFFSET);

    if (t.thumb) A64Emitter::Tbz(t.buffer, FLAGS_TEMP, 5, t.rawEpilogue);
    else A64Emitter::Tbnz(t.buffer, FLAGS_TEMP, 5, t.rawEpilogue);

    A64Emitter::Bl(t.buffer, t.fill);

    t.retiredBase = t.index + 1;
    ++t.fallbacks;
}

void Arm32JitInternal::EmitCallPrepare(Translation& t)
{
    A64Emitter::StorePair(t.buffer, false, A64Emitter::PairMode::Offset, 9, 10, STATE, REGISTERS_OFFSET + 32);
    A64Emitter::StorePair(t.buffer, false, A64Emitter::PairMode::Offset, 11, 12, STATE, REGISTERS_OFFSET + 40);
    A64Emitter::StorePair(t.buffer, false, A64Emitter::PairMode::Offset, 13, 14, STATE, REGISTERS_OFFSET + 48);
    A64Emitter::StoreImm(t.buffer, A64Emitter::Size::Word, 15, STATE, REGISTERS_OFFSET + 56);
    A64Emitter::MrsNzcv(t.buffer, FLAGS_TEMP);
    A64Emitter::LoadImm(t.buffer, A64Emitter::Size::Word, CALL_TEMP, STATE, CPSR_OFFSET);
    A64Emitter::LsrImm(t.buffer, false, FLAGS_TEMP, FLAGS_TEMP, 28);
    A64Emitter::Bfi(t.buffer, false, CALL_TEMP, FLAGS_TEMP, 28, 4);
    A64Emitter::StoreImm(t.buffer, A64Emitter::Size::Word, CALL_TEMP, STATE, CPSR_OFFSET);
}

void Arm32JitInternal::EmitCallRestore(Translation& t)
{
    A64Emitter::LoadPair(t.buffer, false, A64Emitter::PairMode::Offset, 9, 10, STATE, REGISTERS_OFFSET + 32);
    A64Emitter::LoadPair(t.buffer, false, A64Emitter::PairMode::Offset, 11, 12, STATE, REGISTERS_OFFSET + 40);
    A64Emitter::LoadPair(t.buffer, false, A64Emitter::PairMode::Offset, 13, 14, STATE, REGISTERS_OFFSET + 48);
    A64Emitter::LoadImm(t.buffer, A64Emitter::Size::Word, 15, STATE, REGISTERS_OFFSET + 56);
    A64Emitter::LoadImm(t.buffer, A64Emitter::Size::Word, FLAGS_TEMP, STATE, CPSR_OFFSET);
    A64Emitter::MsrNzcv(t.buffer, FLAGS_TEMP);
}

Types::U32 Arm32JitInternal::ReadGuest(Translation& t, Types::U32 guest, Types::U32 scratch)
{
    if (guest < 15) return HostRegister(guest);

    A64Emitter::MovImm32(t.buffer, scratch, t.pc + (t.thumb ? 4u : 8u));

    return scratch;
}

void Arm32JitInternal::WriteGuest(Translation& t, Types::U32 guest, Types::U32 source)
{
    const Types::U32 host = HostRegister(guest);

    if (host == NO_REGISTER || host == source) return;

    A64Emitter::MovReg(t.buffer, false, host, source);
}

void Arm32JitInternal::EmitLoad(Translation& t, Types::U32 destination, Types::U32 address, Types::U32 bytes, bool signExtend)
{
    EmitCallPrepare(t);
    A64Emitter::MovReg(t.buffer, false, 2, address);
    A64Emitter::MovReg(t.buffer, true, 0, STATE);
    A64Emitter::MovReg(t.buffer, true, 1, CORE);
    A64Emitter::Movz(t.buffer, false, 3, bytes, 0);
    A64Emitter::MovImm64(t.buffer, CALL_TEMP, reinterpret_cast<Types::U64>(&HelperLoad));
    A64Emitter::Blr(t.buffer, CALL_TEMP);
    EmitCallRestore(t);

    A64Emitter::Label loaded;

    A64Emitter::InitLabel(loaded);
    A64Emitter::Tbz(t.buffer, 0, 32, loaded);
    EmitRecordInstruction(t);
    EmitExit(t, Arm32::Result::MemoryFault, t.pc, t.index - t.retiredBase, ModeBits(t.thumb, t.itState));
    A64Emitter::Bind(t.buffer, loaded);

    if (signExtend && bytes == 1) A64Emitter::Sbfm(t.buffer, false, destination, 0, 0, 7);
    else if (signExtend && bytes == 2) A64Emitter::Sbfm(t.buffer, false, destination, 0, 0, 15);
    else A64Emitter::MovReg(t.buffer, false, destination, 0);
}

void Arm32JitInternal::EmitStore(Translation& t, Types::U32 value, Types::U32 address, Types::U32 bytes)
{
    EmitCallPrepare(t);
    A64Emitter::MovReg(t.buffer, false, 2, address);
    A64Emitter::MovReg(t.buffer, false, 3, value);
    A64Emitter::MovReg(t.buffer, true, 0, STATE);
    A64Emitter::MovReg(t.buffer, true, 1, CORE);
    A64Emitter::Movz(t.buffer, false, 4, bytes, 0);
    A64Emitter::MovImm64(t.buffer, CALL_TEMP, reinterpret_cast<Types::U64>(&HelperStore));
    A64Emitter::Blr(t.buffer, CALL_TEMP);
    EmitCallRestore(t);

    A64Emitter::Label stored;

    A64Emitter::InitLabel(stored);
    A64Emitter::Cbz(t.buffer, false, 0, stored);
    EmitRecordInstruction(t);
    EmitExit(t, Arm32::Result::MemoryFault, t.pc, t.index - t.retiredBase, ModeBits(t.thumb, t.itState));
    A64Emitter::Bind(t.buffer, stored);
}

void Arm32JitInternal::EmitLogicalFlags(Translation& t, Types::U32 result, Types::U32 carrySource, bool carryKnown)
{
    A64Emitter::MrsNzcv(t.buffer, FLAGS_TEMP);
    A64Emitter::AndReg(t.buffer, false, true, A64Emitter::ZR, result, result, A64Emitter::Shift::Lsl, 0);
    A64Emitter::MrsNzcv(t.buffer, CALL_TEMP);

    if (carryKnown) A64Emitter::Bfi(t.buffer, false, FLAGS_TEMP, carrySource, 29, 1);

    A64Emitter::LsrImm(t.buffer, false, FLAGS_TEMP, FLAGS_TEMP, 28);
    A64Emitter::Bfi(t.buffer, false, CALL_TEMP, FLAGS_TEMP, 28, 2);
    A64Emitter::MsrNzcv(t.buffer, CALL_TEMP);
}

static bool PrepareThread()
{
    if (threadJit.initialised) return true;
    if (threadJit.unavailable) return false;

    if (!JitMemory::Create(threadJit.region, Arm32Jit::CODE_BYTES))
    {
        threadJit.unavailable = true;

        LOG_WARN(Log::Category::Machine, "arm32 jit: could not map %llu bytes of executable memory; interpreting",
                 static_cast<unsigned long long>(Arm32Jit::CODE_BYTES));

        return false;
    }

    std::memset(threadJit.table, 0, sizeof(threadJit.table));
    std::memset(&threadJit.stats, 0, sizeof(threadJit.stats));
    threadJit.initialised = true;

    return true;
}

static Types::U32 ItState(Types::U32 cpsr)
{
    return ((cpsr >> 25) & 3u) | ((cpsr >> 8) & 0xFCu);
}

static Types::U64 BlockKey(Types::U32 pc, Types::U32 cpsr)
{
    const Types::U64 thumb = (cpsr & THUMB_BIT) != 0 ? 1u : 0u;

    return (static_cast<Types::U64>(pc) << 32) | (static_cast<Types::U64>(ItState(cpsr)) << 8) | (thumb << 1) | 1u;
}

static Types::U32 BlockSlot(Types::U64 key)
{
    return static_cast<Types::U32>((key * 0x9E3779B97F4A7C15ull) >> 48) & (Arm32Jit::BLOCK_TABLE_SIZE - 1);
}

static BlockFunction FindBlock(Types::U64 key, Types::GuestPhys physicalPage)
{
    const Types::U32 first = BlockSlot(key);

    for (Types::U32 probe = 0; probe < Arm32Jit::BLOCK_PROBE_LIMIT; ++probe)
    {
        const BlockEntry& entry = threadJit.table[(first + probe) & (Arm32Jit::BLOCK_TABLE_SIZE - 1)];

        if (entry.key == 0) return nullptr;
        if (entry.key == key && entry.physicalPage == physicalPage) return entry.code;
    }

    return nullptr;
}

static void InsertBlock(Types::U64 key, Types::GuestPhys physicalPage, BlockFunction code)
{
    const Types::U32 first = BlockSlot(key);
    Types::U32 target = first;

    for (Types::U32 probe = 0; probe < Arm32Jit::BLOCK_PROBE_LIMIT; ++probe)
    {
        const Types::U32 slot = (first + probe) & (Arm32Jit::BLOCK_TABLE_SIZE - 1);

        if (threadJit.table[slot].key != 0 && threadJit.table[slot].key != key) continue;

        target = slot;

        break;
    }

    threadJit.table[target] = { key, physicalPage, code };
}

void Arm32Jit::FlushThread()
{
    if (!threadJit.initialised) return;

    std::memset(threadJit.table, 0, sizeof(threadJit.table));
    threadJit.region.used = 0;
    ++threadJit.stats.flushes;
}

static void EmitPrologue(Translation& t)
{
    A64Emitter::StorePair(t.buffer, true, A64Emitter::PairMode::Pre, 29, A64Emitter::LR, A64Emitter::SP, -FRAME_BYTES);
    A64Emitter::StorePair(t.buffer, true, A64Emitter::PairMode::Offset, 19, 20, A64Emitter::SP, 16);
    A64Emitter::StorePair(t.buffer, true, A64Emitter::PairMode::Offset, 21, 22, A64Emitter::SP, 32);
    A64Emitter::StorePair(t.buffer, true, A64Emitter::PairMode::Offset, 23, 24, A64Emitter::SP, 48);
    A64Emitter::StorePair(t.buffer, true, A64Emitter::PairMode::Offset, 25, 26, A64Emitter::SP, 64);
    A64Emitter::StorePair(t.buffer, true, A64Emitter::PairMode::Offset, CORE, STATE, A64Emitter::SP, 80);
    A64Emitter::MovReg(t.buffer, true, STATE, 0);
    A64Emitter::MovReg(t.buffer, true, CORE, 1);
}

static void EmitRoutines(Translation& t)
{
    A64Emitter::Bind(t.buffer, t.exit);
    A64Emitter::Bl(t.buffer, t.spill);

    A64Emitter::Bind(t.buffer, t.rawEpilogue);
    A64Emitter::LoadPair(t.buffer, true, A64Emitter::PairMode::Offset, CORE, STATE, A64Emitter::SP, 80);
    A64Emitter::LoadPair(t.buffer, true, A64Emitter::PairMode::Offset, 25, 26, A64Emitter::SP, 64);
    A64Emitter::LoadPair(t.buffer, true, A64Emitter::PairMode::Offset, 23, 24, A64Emitter::SP, 48);
    A64Emitter::LoadPair(t.buffer, true, A64Emitter::PairMode::Offset, 21, 22, A64Emitter::SP, 32);
    A64Emitter::LoadPair(t.buffer, true, A64Emitter::PairMode::Offset, 19, 20, A64Emitter::SP, 16);
    A64Emitter::LoadPair(t.buffer, true, A64Emitter::PairMode::Post, 29, A64Emitter::LR, A64Emitter::SP, FRAME_BYTES);
    A64Emitter::Ret(t.buffer, A64Emitter::LR);

    A64Emitter::Bind(t.buffer, t.spill);

    for (Types::U32 guest = 0; guest < 14; guest += 2)
    {
        A64Emitter::StorePair(t.buffer, false, A64Emitter::PairMode::Offset, HostRegister(guest), HostRegister(guest + 1), STATE,
                              static_cast<Types::I32>(REGISTERS_OFFSET + guest * 4));
    }

    A64Emitter::StoreImm(t.buffer, A64Emitter::Size::Word, HostRegister(14), STATE, REGISTERS_OFFSET + 56);
    A64Emitter::StoreImm(t.buffer, A64Emitter::Size::Word, EXIT_PC, STATE, PC_OFFSET);
    A64Emitter::MrsNzcv(t.buffer, FLAGS_TEMP);
    A64Emitter::LoadImm(t.buffer, A64Emitter::Size::Word, CALL_TEMP, STATE, CPSR_OFFSET);
    A64Emitter::MovImm32(t.buffer, TEMP0, ~MODE_MASK);
    A64Emitter::AndReg(t.buffer, false, false, CALL_TEMP, CALL_TEMP, TEMP0, A64Emitter::Shift::Lsl, 0);
    A64Emitter::OrrReg(t.buffer, false, CALL_TEMP, CALL_TEMP, FLAGS_TEMP, A64Emitter::Shift::Lsl, 0);
    A64Emitter::OrrReg(t.buffer, false, CALL_TEMP, CALL_TEMP, EXIT_MODE, A64Emitter::Shift::Lsl, 0);
    A64Emitter::StoreImm(t.buffer, A64Emitter::Size::Word, CALL_TEMP, STATE, CPSR_OFFSET);
    A64Emitter::LoadImm(t.buffer, A64Emitter::Size::Double, FLAGS_TEMP, STATE, RETIRED_OFFSET);
    A64Emitter::AddReg(t.buffer, true, false, FLAGS_TEMP, FLAGS_TEMP, EXIT_RETIRED, A64Emitter::Shift::Lsl, 0);
    A64Emitter::StoreImm(t.buffer, A64Emitter::Size::Double, FLAGS_TEMP, STATE, RETIRED_OFFSET);
    A64Emitter::Ret(t.buffer, A64Emitter::LR);

    A64Emitter::Bind(t.buffer, t.fill);

    for (Types::U32 guest = 0; guest < 14; guest += 2)
    {
        A64Emitter::LoadPair(t.buffer, false, A64Emitter::PairMode::Offset, HostRegister(guest), HostRegister(guest + 1), STATE,
                             static_cast<Types::I32>(REGISTERS_OFFSET + guest * 4));
    }

    A64Emitter::LoadImm(t.buffer, A64Emitter::Size::Word, HostRegister(14), STATE, REGISTERS_OFFSET + 56);
    A64Emitter::LoadImm(t.buffer, A64Emitter::Size::Word, FLAGS_TEMP, STATE, CPSR_OFFSET);
    A64Emitter::MsrNzcv(t.buffer, FLAGS_TEMP);
    A64Emitter::Ret(t.buffer, A64Emitter::LR);
}

static Types::U32 InstructionBytes(const Types::U8* page, Types::U32 offset, bool thumb)
{
    if (!thumb) return 4;

    Types::U16 first = 0;

    std::memcpy(&first, page + offset, sizeof(first));

    return first >= WIDE_THUMB_PREFIX ? 4u : 2u;
}

static Types::U32 ReadInstruction(const Types::U8* page, Types::U32 offset, Types::U32 bytes, bool thumb)
{
    if (!thumb)
    {
        Types::U32 word = 0;

        std::memcpy(&word, page + offset, 4);

        return word;
    }

    Types::U16 first = 0;
    Types::U16 second = 0;

    std::memcpy(&first, page + offset, 2);

    if (bytes == 2) return first;

    std::memcpy(&second, page + offset + 2, 2);

    return (static_cast<Types::U32>(first) << 16) | second;
}

struct TranslationMark
{
    Types::U32 length;
    Types::U32 exitFixups;
    Types::U32 spillFixups;
    Types::U32 fillFixups;
    Types::U32 epilogueFixups;
    Types::U32 itState;
    bool branched;
};

static TranslationMark Mark(const Translation& t)
{
    return { t.buffer.length, t.exit.fixupCount, t.spill.fixupCount, t.fill.fixupCount, t.rawEpilogue.fixupCount, t.itState,
             t.branched };
}

static void Rewind(Translation& t, const TranslationMark& mark)
{
    t.buffer.length = mark.length;
    t.exit.fixupCount = mark.exitFixups;
    t.spill.fixupCount = mark.spillFixups;
    t.fill.fixupCount = mark.fillFixups;
    t.rawEpilogue.fixupCount = mark.epilogueFixups;
    t.itState = mark.itState;
    t.branched = mark.branched;
}

static Types::U32 ConditionOf(const Translation& t)
{
    if (!t.thumb) return t.instruction >> 28;
    if (t.itState != 0) return t.itState >> 4;

    return CONDITION_ALWAYS;
}

static BlockFunction Translate(const Arm32::State& state, const Mmu::FetchWindow& window)
{
    Translation t = {};

    A64Emitter::Init(t.buffer, threadJit.scratch, Arm32Jit::MAX_BLOCK_WORDS);
    A64Emitter::InitLabel(t.rawEpilogue);
    A64Emitter::InitLabel(t.spill);
    A64Emitter::InitLabel(t.fill);
    A64Emitter::InitLabel(t.exit);

    t.pc = state.r[15];
    t.thumb = (state.cpsr & THUMB_BIT) != 0;
    t.itState = ItState(state.cpsr);

    A64Emitter::Label body;

    A64Emitter::InitLabel(body);
    EmitPrologue(t);
    A64Emitter::B(t.buffer, body);
    EmitRoutines(t);
    A64Emitter::Bind(t.buffer, body);
    A64Emitter::Bl(t.buffer, t.fill);

    Types::U32 offset = t.pc & static_cast<Types::U32>(Types::PAGE_MASK);

    while (t.index < Arm32Jit::MAX_BLOCK_INSTRUCTIONS && offset < Types::PAGE_SIZE && !t.branched)
    {
        if (t.buffer.length + BLOCK_RESERVE_WORDS > Arm32Jit::MAX_BLOCK_WORDS) break;

        t.bytes = InstructionBytes(window.host, offset, t.thumb);

        if (offset + t.bytes > Types::PAGE_SIZE && t.index != 0) break;

        const bool crossesPage = offset + t.bytes > Types::PAGE_SIZE;

        t.instruction = crossesPage ? 0 : ReadInstruction(window.host, offset, t.bytes, t.thumb);
        t.nextPc = t.pc + t.bytes;

        const Types::U32 itBefore = t.itState;
        const Types::U32 condition = crossesPage ? CONDITION_NONE : ConditionOf(t);
        const bool conditional = condition != CONDITION_ALWAYS && condition != CONDITION_NONE;

        A64Emitter::Label skip;
        const TranslationMark mark = Mark(t);

        A64Emitter::InitLabel(skip);

        if (conditional) A64Emitter::BCond(t.buffer, A64Emitter::Invert(static_cast<A64Emitter::Cond>(condition)), skip);

        bool handled = false;

        if (!crossesPage && condition != CONDITION_NONE)
        {
            if (!t.thumb) handled = TranslateArm(t);
            else if (t.bytes == 2) handled = TranslateThumb(t);
            else handled = TranslateThumbWide(t);
        }

        if (handled)
        {
            ++t.translated;

            if (conditional) A64Emitter::Bind(t.buffer, skip);
        }
        else
        {
            Rewind(t, mark);
            EmitFallback(t);
        }
        if (itBefore != 0 && t.thumb) t.itState = AdvanceIt(itBefore);

        ++t.index;
        offset += t.bytes;
        t.pc += t.bytes;
    }

    EmitExit(t, Arm32::Result::Continue, t.pc, t.index - t.retiredBase, ModeBits(t.thumb, t.itState));

    if (!A64Emitter::Ok(t.buffer)) return nullptr;

    const Types::U64 bytes = static_cast<Types::U64>(t.buffer.length) * 4u;

    if (threadJit.region.used + bytes > threadJit.region.bytes) Arm32Jit::FlushThread();
    if (threadJit.region.used + bytes > threadJit.region.bytes) return nullptr;

    Types::U8* target = threadJit.region.base + threadJit.region.used;

    if (Tracing())
    {
        std::fprintf(stderr, "arm32 jit block pc=0x%08x thumb=%u instructions=%u words=%u\n", state.r[15], t.thumb ? 1u : 0u, t.index,
                     t.buffer.length);

        for (Types::U32 index = 0; index < t.buffer.length; ++index) std::fprintf(stderr, "%08x\n", t.buffer.words[index]);
    }

    JitMemory::BeginWrite();
    std::memcpy(target, threadJit.scratch, bytes);
    JitMemory::EndWrite(target, bytes);

    threadJit.region.used += (bytes + 15u) & ~15ull;
    threadJit.stats.blocksTranslated += 1;
    threadJit.stats.instructionsTranslated += t.translated;
    threadJit.stats.instructionsFallback += t.fallbacks;
    threadJit.stats.codeBytes += bytes;

    return reinterpret_cast<BlockFunction>(target);
}

bool Arm32Jit::Enabled()
{
    if (gEnabled < 0)
    {
        const char* setting = std::getenv(Arm32Jit::ENABLE_ENV);

        gEnabled = setting != nullptr && setting[0] == '0' ? 0 : 1;
    }

    return gEnabled == 1;
}

static Arm32::Result StepOnce(Arm32::State& state, CpuState::Core& core)
{
    return Arm32::Step(state, core, threadJit.counter);
}

Arm32::Result Arm32Jit::Run(Arm32::State& state, CpuState::Core& core, Types::U64 instructionBudget, Types::U64 deadlineNanos,
                            Arm32::CounterSource counter)
{
    threadJit.counter = counter;
    core.currentEl = 0;

    const Types::U64 start = state.retired;
    Types::U32 blocks = 0;

    if (!PrepareThread())
    {
        while (state.retired - start < instructionBudget)
        {
            const Arm32::Result result = StepOnce(state, core);

            if (result != Arm32::Result::Continue) return result;
        }

        return Arm32::Result::Continue;
    }

    while (true)
    {
        const Types::U32 pc = state.r[15];
        const bool thumb = (state.cpsr & THUMB_BIT) != 0;

        if ((pc & (thumb ? 1u : 3u)) != 0) return StepOnce(state, core);

        Mmu::FetchWindow& window = state.fetchWindow;

        if (!window.valid || window.page != (pc >> Types::PAGE_SHIFT))
        {
            if (!Mmu::OpenFetchWindow(core, pc, window, state.fault)) return Arm32::Result::MemoryFault;
        }

        Arm32::Result result = Arm32::Result::Continue;

        if (!window.valid)
        {
            result = StepOnce(state, core);
        }
        else
        {
            const Types::U64 key = BlockKey(pc, state.cpsr);
            BlockFunction block = FindBlock(key, window.physicalPage);

            if (block == nullptr)
            {
                ++threadJit.stats.lookupMisses;

                block = Translate(state, window);

                if (block != nullptr) InsertBlock(key, window.physicalPage, block);
            }

            if (block == nullptr)
            {
                result = StepOnce(state, core);
            }
            else
            {
                ++threadJit.stats.blockRuns;
                result = static_cast<Arm32::Result>(block(&state, &core));

                if (Tracing())
                {
                    std::fprintf(stderr, "arm32 jit ran 0x%08x -> 0x%08x retired %llu flags %x result %u\n", pc, state.r[15],
                                 static_cast<unsigned long long>(state.retired), state.cpsr >> 28, static_cast<unsigned>(result));
                }
            }
        }

        if (result != Arm32::Result::Continue) return result;
        if (state.retired - start >= instructionBudget) return Arm32::Result::Continue;
        if ((++blocks & DEADLINE_CHECK_MASK) == 0u && Clock::HostNanos() >= deadlineNanos) return Arm32::Result::Continue;
    }
}

const Arm32Jit::Stats& Arm32Jit::ThreadStats()
{
    return threadJit.stats;
}

void Arm32Jit::Report(Types::U32 coreIndex)
{
    if (!threadJit.initialised) return;

    const Arm32Jit::Stats& stats = threadJit.stats;

    LOG_INFO(Log::Category::Machine,
             "arm32 jit: core=%u blocks=%llu translated=%llu fallback=%llu runs=%llu misses=%llu flushes=%llu code=%llu",
             coreIndex, static_cast<unsigned long long>(stats.blocksTranslated),
             static_cast<unsigned long long>(stats.instructionsTranslated), static_cast<unsigned long long>(stats.instructionsFallback),
             static_cast<unsigned long long>(stats.blockRuns), static_cast<unsigned long long>(stats.lookupMisses),
             static_cast<unsigned long long>(stats.flushes), static_cast<unsigned long long>(stats.codeBytes));
}
