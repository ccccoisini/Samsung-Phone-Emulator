#include "Ddrss.hpp"

#include "Log.hpp"
#include "Memory.hpp"
#include "Mmio.hpp"
#include "Shrm.hpp"

#include <cstring>
#include <mutex>

static Ddrss::Entry entries[Ddrss::STORE_SLOTS];
static bool warnedFull = false;
static Types::U32 activeFsp = 0;
static std::mutex storeLock;

static Types::U32 SlotOf(Types::GuestPhys address)
{
    const Types::U64 hashed = (address >> 2) * 0x9E3779B97F4A7C15ULL;

    return static_cast<Types::U32>(hashed >> 48) & (Ddrss::STORE_SLOTS - 1);
}

static Ddrss::Entry* Find(Types::GuestPhys address, bool create)
{
    Types::U32 slot = SlotOf(address);

    for (Types::U32 probe = 0; probe < Ddrss::STORE_SLOTS; ++probe)
    {
        Ddrss::Entry& entry = entries[slot];

        if (entry.used != 0 && entry.address == address) return &entry;

        if (entry.used == 0)
        {
            if (!create) return nullptr;

            entry.used = 1;
            entry.address = address;
            entry.value = 0;
            return &entry;
        }

        slot = (slot + 1) & (Ddrss::STORE_SLOTS - 1);
    }

    if (!warnedFull) LOG_WARN(Log::Category::Device, "ddrss: register store is full");
    warnedFull = true;

    return nullptr;
}

static Types::U32 StoredLocked(Types::GuestPhys address)
{
    const Ddrss::Entry* entry = Find(address, false);

    return entry != nullptr ? entry->value : 0;
}

static Types::U32 ActiveSetSelect()
{
    Types::U8 set = 0;
    if (!Types::IsOk(Memory::ReadBlock(Ddrss::PHY_SET_SELECT_ADDRESS, &set, sizeof(set)))) set = 0;

    return set;
}

static bool ReadsRankOneLocked(Types::GuestPhys phy)
{
    const Types::U32 readConfig = StoredLocked(phy + Ddrss::PHY_SEQUENCER_OFFSET + Ddrss::SEQUENCER_READ_CONFIG);

    return (readConfig & Ddrss::SEQUENCER_READ_RANK1) != 0;
}

static Types::U32 RankFieldLocked(Types::GuestPhys address, bool rank1)
{
    const Types::U32 fields = StoredLocked(address);

    return (rank1 ? fields >> Ddrss::PHY_GATE_RANK1_SHIFT : fields) & Ddrss::PHY_GATE_DELAY_MASK;
}

static bool GateOpen(Types::GuestPhys phy, Types::U32 slice)
{
    const Types::GuestPhys delayAddress = phy + slice * Ddrss::PHY_SLICE_STRIDE + Ddrss::PHY_GATE_DELAY +
                                          ActiveSetSelect() * Ddrss::PHY_GATE_DELAY_SET_STRIDE;

    return RankFieldLocked(delayAddress, ReadsRankOneLocked(phy)) >= Ddrss::PHY_GATE_ROUND_TRIP;
}

static Types::U32 ReadEyeErrorsLocked(Types::GuestPhys phy)
{
    const bool rank1 = ReadsRankOneLocked(phy);
    const Types::U32 set = ActiveSetSelect();
    Types::U32 errors = 0;

    for (Types::U32 slice = 0; slice < Ddrss::PHY_SLICE_COUNT; ++slice)
    {
        const Types::GuestPhys sliceBase = phy + slice * Ddrss::PHY_SLICE_STRIDE;
        const Types::U32 strobe = RankFieldLocked(sliceBase + Ddrss::PHY_READ_DELAY + set * Ddrss::PHY_READ_DELAY_SET_STRIDE, rank1);
        const Types::U32 vrefField = StoredLocked(sliceBase + Ddrss::PHY_READ_VREF + set * Ddrss::PHY_READ_VREF_SET_STRIDE);
        const Types::I32 vref = static_cast<Types::I32>((vrefField >> Ddrss::PHY_READ_VREF_SHIFT) & Ddrss::PHY_READ_VREF_MASK);
        const Types::I32 vrefOffset = vref > Ddrss::READ_VREF_OPTIMUM ? vref - Ddrss::READ_VREF_OPTIMUM : Ddrss::READ_VREF_OPTIMUM - vref;
        const bool vrefOpen = vrefOffset <= Ddrss::READ_VREF_HALF_WINDOW;

        for (Types::U32 bit = 0; bit < Ddrss::PHY_BITS_PER_SLICE; ++bit)
        {
            const Types::U32 lane = Ddrss::BOARD_LANE_OF_BIT[slice][bit];
            const Types::U32 deskew = RankFieldLocked(sliceBase + Ddrss::PHY_READ_DESKEW - lane * Ddrss::PHY_READ_DESKEW_BIT_STRIDE, rank1);
            const Types::I32 position = static_cast<Types::I32>(strobe) - static_cast<Types::I32>(deskew);
            const bool pass = vrefOpen && position >= Ddrss::READ_EYE_LEFT[set & 1] && position <= Ddrss::READ_EYE_RIGHT[set & 1];

            if (!pass) errors = errors | (1u << (slice * Ddrss::PHY_BITS_PER_SLICE + bit));
        }
    }

    LOG_TRACE(Log::Category::Device, "ddrss: read eye phy 0x%llx rank%u set%u strobe 0x%x/0x%x deskew0 0x%x errors 0x%04x",
              static_cast<unsigned long long>(phy), rank1 ? 1u : 0u, set,
              RankFieldLocked(phy + Ddrss::PHY_READ_DELAY + set * Ddrss::PHY_READ_DELAY_SET_STRIDE, rank1),
              RankFieldLocked(phy + Ddrss::PHY_SLICE_STRIDE + Ddrss::PHY_READ_DELAY + set * Ddrss::PHY_READ_DELAY_SET_STRIDE, rank1),
              RankFieldLocked(phy + Ddrss::PHY_READ_DESKEW, rank1), errors);

    return errors | (errors << Ddrss::COMPARE_HALF_SHIFT);
}

static Types::U32 ApplyRules(Types::GuestPhys address, Types::U32 value)
{
    for (Types::U32 index = 0; index < Ddrss::RULE_COUNT; ++index)
    {
        const Ddrss::StatusRule& rule = Ddrss::RULES[index];

        if (address < rule.first || address > rule.last) continue;
        if ((address & rule.offsetMask) != rule.offsetMatch) continue;

        value = (value | rule.set) & ~rule.clear;
    }

    for (Types::U32 index = 0; index < Ddrss::PHY_COUNT; ++index)
    {
        const Types::GuestPhys phy = Ddrss::PHY_BASES[index];

        if (address == phy + Ddrss::PHY_FSP_STATUS)
        {
            value = (value & ~Ddrss::PHY_FSP_ACTIVE) | (activeFsp != 0 ? Ddrss::PHY_FSP_ACTIVE : 0);
        }

        for (Types::U32 slice = 0; slice < Ddrss::PHY_SLICE_COUNT; ++slice)
        {
            if (address != phy + slice * Ddrss::PHY_SLICE_STRIDE + Ddrss::PHY_GATE_STATUS) continue;

            value = (value & ~Ddrss::PHY_GATE_PASS) | (GateOpen(phy, slice) ? Ddrss::PHY_GATE_PASS : 0);
        }



        for (Types::U32 row = 0; row < Ddrss::PHY_FREQ_ROW_COUNT; ++row)
        {
            if (address == phy + row * Ddrss::PHY_FREQ_ROW_STRIDE + Ddrss::PHY_FREQ_ROW_CONFIG) value = value | Ddrss::PHY_MATCHED_RECEIVER;
        }

        const Types::GuestPhys sequencer = phy + Ddrss::PHY_SEQUENCER_OFFSET;

        if (address >= sequencer + Ddrss::SEQUENCER_COMPARE_FIRST && address <= sequencer + Ddrss::SEQUENCER_COMPARE_LAST)
        {
            value = ReadEyeErrorsLocked(phy);
        }
    }

    return value;
}

static Types::U64 Read(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;

    const Ddrss::Window* window = static_cast<const Ddrss::Window*>(context);
    const Types::GuestPhys address = window->base + (offset & ~3ULL);

    std::lock_guard<std::mutex> guard(storeLock);
    const Ddrss::Entry* entry = Find(address, false);
    const Types::U32 value = ApplyRules(address, entry != nullptr ? entry->value : 0);

    LOG_TRACE(Log::Category::Device, "ddrss: read 0x%llx = 0x%08x", static_cast<unsigned long long>(address), value);

    return value;
}

static void StoreLocked(Types::GuestPhys address, Types::U32 value)
{
    Ddrss::Entry* entry = Find(address, true);

    if (entry != nullptr) entry->value = value;
}

static void SequencerControlLocked(Types::GuestPhys block, Types::U64 offset, Types::U32 value)
{
    const Types::GuestPhys statusAddress = block + Ddrss::SEQUENCER_STATUS;

    if (offset == Ddrss::SEQUENCER_START && (value & Ddrss::SEQUENCER_GO) != 0)
    {
        const bool stopsAtEntry = (value & Ddrss::SEQUENCER_ENTRY_MASK) != 0;
        const bool resumes = StoredLocked(statusAddress) == Ddrss::SEQUENCER_STOPPED;
        Types::U32 next = resumes ? Ddrss::SEQUENCER_COMPLETE : Ddrss::SEQUENCER_IDLE;

        if (stopsAtEntry) next = Ddrss::SEQUENCER_STOPPED;

        StoreLocked(statusAddress, next);
    }

    if (offset == Ddrss::SEQUENCER_CLEAR && (value & 1u) != 0) StoreLocked(statusAddress, Ddrss::SEQUENCER_IDLE);
}

static void SequencerWriteLocked(Types::GuestPhys address, Types::U32 value)
{
    const Types::U64 offset = address & Ddrss::BLOCK_OFFSET_MASK;
    const Types::GuestPhys block = address - offset;

    if (offset != Ddrss::SEQUENCER_START && offset != Ddrss::SEQUENCER_CLEAR) return;

    SequencerControlLocked(block, offset, value);
}

static bool ChannelOfSequencer(Types::GuestPhys block, Types::U32& channel)
{
    for (Types::U32 index = 0; index < Ddrss::PHY_COUNT; ++index)
    {
        if (Ddrss::PHY_BASES[index] + Ddrss::PHY_SEQUENCER_OFFSET != block) continue;

        channel = index;
        return true;
    }

    return false;
}

static void ExecuteCommandLocked(Types::GuestPhys block, Types::U32 channel, Types::U32 command)
{
    const Types::U32 opcode = command & Ddrss::QUEUE_OPCODE_MASK;
    const Types::U32 ranks = (command >> Ddrss::QUEUE_RANK_SHIFT) & Ddrss::QUEUE_RANK_MASK;
    const Types::U8 address = static_cast<Types::U8>(command >> Ddrss::QUEUE_ADDRESS_SHIFT);
    const Types::U8 data = static_cast<Types::U8>(command >> Ddrss::QUEUE_DATA_SHIFT);

    for (Types::U32 rank = 0; rank < Lpddr5::RANK_COUNT; ++rank)
    {
        if ((ranks & (1u << rank)) == 0) continue;

        if (opcode == Ddrss::OPCODE_MODE_REGISTER_WRITE) Lpddr5::ModeRegisterWrite(channel, rank, address, data);
        if (opcode == Ddrss::OPCODE_OSCILLATOR_START) Lpddr5::StartOscillator(channel, rank);

        if (opcode == Ddrss::OPCODE_MODE_REGISTER_READ)
        {
            const Types::U32 value = Lpddr5::ModeRegisterRead(channel, rank, address);
            StoreLocked(block + Ddrss::QUEUE_READ_DATA + rank * 4, value * Ddrss::BYTE_LANE_REPLICATE);
        }
    }
}

static void QueueWriteLocked(Types::GuestPhys address, Types::U32 value)
{
    const Types::U64 offset = address & Ddrss::BLOCK_OFFSET_MASK;
    const Types::GuestPhys block = address - offset;
    Types::U32 channel = 0;

    if (offset != Ddrss::QUEUE_GO || (value & 1u) == 0) return;
    if (!ChannelOfSequencer(block, channel)) return;

    Types::U32 count = StoredLocked(block + Ddrss::QUEUE_COUNT);
    if (count > Ddrss::QUEUE_SLOT_LIMIT) count = Ddrss::QUEUE_SLOT_LIMIT;

    for (Types::U32 slot = 0; slot < count; ++slot)
    {
        ExecuteCommandLocked(block, channel, StoredLocked(block + Ddrss::QUEUE_COMMAND + slot * Ddrss::QUEUE_SLOT_STRIDE));
    }
}

static void ApplyWriteLocked(Types::GuestPhys address, Types::U32 value)
{
    StoreLocked(address, value);
    SequencerWriteLocked(address, value);
    QueueWriteLocked(address, value);
}

static void LatchCommittedDelayLocked(Types::GuestPhys address, Types::U32 value)
{
    const Types::GuestPhys activeOffset = Ddrss::PHY_READ_DELAY + ActiveSetSelect() * Ddrss::PHY_READ_DELAY_SET_STRIDE;

    for (Types::U32 index = 0; index < Ddrss::PHY_COUNT; ++index)
    {
        for (Types::U32 slice = 0; slice < Ddrss::PHY_SLICE_COUNT; ++slice)
        {
            const Types::GuestPhys sliceBase = Ddrss::PHY_BASES[index] + slice * Ddrss::PHY_SLICE_STRIDE;

            if (address == sliceBase + activeOffset) StoreLocked(sliceBase + Ddrss::PHY_READ_DELAY_ACTIVE, value);
        }
    }
}

static void Write(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;

    const Ddrss::Window* window = static_cast<const Ddrss::Window*>(context);
    const Types::GuestPhys address = window->base + (offset & ~3ULL);

    {
        std::lock_guard<std::mutex> guard(storeLock);
        ApplyWriteLocked(address, static_cast<Types::U32>(value));
        LatchCommittedDelayLocked(address, static_cast<Types::U32>(value));

        if (address >= Ddrss::BROADCAST_BASE && address < Ddrss::BROADCAST_BASE + Ddrss::BROADCAST_SIZE)
        {
            for (Types::U32 index = 0; index < Ddrss::PHY_COUNT; ++index)
            {
                ApplyWriteLocked(Ddrss::PHY_BASES[index] + (address - Ddrss::BROADCAST_BASE), static_cast<Types::U32>(value));
            }
        }
    }

    LOG_DEBUG(Log::Category::Device, "ddrss: write 0x%llx = 0x%08x", static_cast<unsigned long long>(address), static_cast<Types::U32>(value));

    if (address == Shrm::RUN_CTRL_ADDRESS) Shrm::NoteRunControl(static_cast<Types::U32>(value));
}

void Ddrss::NoteFrequencySwitch()
{
    std::lock_guard<std::mutex> guard(storeLock);
    activeFsp = activeFsp ^ 1u;

    LOG_DEBUG(Log::Category::Device, "ddrss: frequency switch, set point %u now active", activeFsp);
}

void Ddrss::NoteClockPeriod(Types::U32 picoseconds)
{
    std::lock_guard<std::mutex> guard(storeLock);
    const Types::U32 period = picoseconds & Ddrss::CLOCK_PERIOD_MASK;

    StoreLocked(Ddrss::BROADCAST_SEQUENCER + Ddrss::SEQUENCER_CLOCK_PERIOD, period);

    for (Types::U32 index = 0; index < Ddrss::PHY_COUNT; ++index)
    {
        StoreLocked(Ddrss::PHY_BASES[index] + Ddrss::PHY_SEQUENCER_OFFSET + Ddrss::SEQUENCER_CLOCK_PERIOD, period);
    }

    LOG_DEBUG(Log::Category::Device, "ddrss: clock period now %u ps", period);
}

Types::U32 Ddrss::ActiveSet()
{
    std::lock_guard<std::mutex> guard(storeLock);

    return activeFsp;
}

Types::Status Ddrss::Initialise()
{
    std::memset(entries, 0, sizeof(entries));
    warnedFull = false;
    activeFsp = 0;
    Lpddr5::Reset();

    for (Types::U32 index = 0; index < Ddrss::WINDOW_COUNT; ++index)
    {
        const Ddrss::Window& window = Ddrss::WINDOWS[index];
        const Mmio::Region region = { window.base, window.size, Read, Write, const_cast<Ddrss::Window*>(&window), window.name };
        const Types::Status status = Mmio::Register(region);

        if (!Types::IsOk(status))
        {
            LOG_ERROR(Log::Category::Device, "ddrss: %s registration failed (%s)", window.name, Types::StatusName(status));
            return status;
        }
    }

    LOG_INFO(Log::Category::Device, "ddrss: %u register windows with %u status rules registered", Ddrss::WINDOW_COUNT, Ddrss::RULE_COUNT);

    return Types::Status::Ok;
}

void Ddrss::Shutdown()
{
    std::memset(entries, 0, sizeof(entries));
    activeFsp = 0;
    Lpddr5::Reset();
}

Types::U32 Ddrss::RegionCount()
{
    return Ddrss::WINDOW_COUNT;
}

Types::U32 Ddrss::Peek(Types::GuestPhys address)
{
    std::lock_guard<std::mutex> guard(storeLock);
    const Ddrss::Entry* entry = Find(address & ~3ULL, false);

    return ApplyRules(address & ~3ULL, entry != nullptr ? entry->value : 0);
}

void Ddrss::SaveState(Ddrss::SavedState& destination)
{
    std::memcpy(destination.entries, entries, sizeof(entries));
    destination.activeFsp = activeFsp;
    Lpddr5::SaveState(destination.dram);
}

bool Ddrss::RestoreState(const Ddrss::SavedState& source)
{
    std::memcpy(entries, source.entries, sizeof(entries));
    activeFsp = source.activeFsp & 1u;
    Lpddr5::RestoreState(source.dram);

    return true;
}
