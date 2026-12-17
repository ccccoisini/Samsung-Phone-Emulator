#pragma once

#include "Lpddr5.hpp"
#include "Types.hpp"

namespace Ddrss
{
    struct Window
    {
        Types::GuestPhys base;
        Types::U64 size;
        const char* name;
    };

    static constexpr Window WINDOWS[] =
    {
        { 0x24000000ULL, 0x40000ULL, "ddrss-top" },
        { 0x24080000ULL, 0x11000ULL, "ddrss-mccc" },
        { 0x24096000ULL, 0x20000ULL, "ddrss-mc" },
        { 0x240B7000ULL, 0x9000ULL, "ddrss-noc" },
        { 0x240C3000ULL, 0x1000ULL, "ddrss-mpu-gap0" },
        { 0x240C6000ULL, 0x2000ULL, "ddrss-mpu-gap1" },
        { 0x240CA000ULL, 0x36000ULL, "ddrss-dtc" },
        { 0x241BC000ULL, 0x684000ULL, "ddrss-phy" },
        { 0x24840000ULL, 0x7C0000ULL, "ddrss-shke" },
    };

    static constexpr Types::U32 WINDOW_COUNT = static_cast<Types::U32>(sizeof(WINDOWS) / sizeof(WINDOWS[0]));

    struct StatusRule
    {
        Types::GuestPhys first;
        Types::GuestPhys last;
        Types::U64 offsetMask;
        Types::U64 offsetMatch;
        Types::U32 set;
        Types::U32 clear;
    };

    static constexpr Types::U64 SINGLE = 0;
    static constexpr Types::U64 PER_4K_BLOCK = 0xFFF;
    static constexpr Types::U64 PER_64K_BLOCK = 0xFFFF;

    static constexpr StatusRule RULES[] =
    {
        { 0x24080150ULL, 0x24080150ULL, SINGLE, 0, 0x10, 0 },
        { 0x240A9134ULL, 0x240A9134ULL, SINGLE, 0, 0x10, 0 },
        { 0x240A9138ULL, 0x240A9138ULL, SINGLE, 0, 0x10, 0 },
        { 0x240BA250ULL, 0x240BA250ULL, SINGLE, 0, 0, 0x1 },
        { 0x24840000ULL, 0x2484FFFFULL, PER_4K_BLOCK, 0x020, 0, 0x1 },
        { 0x24000000ULL, 0x24FFFFFFULL, PER_64K_BLOCK, 0x4000, 0, 0x1 },
        { 0x24000000ULL, 0x24FFFFFFULL, PER_64K_BLOCK, 0x4004, 0, 0x1 },
        { 0x24000000ULL, 0x24FFFFFFULL, PER_64K_BLOCK, 0x5804, 0, 0x1 },
        { 0x24000000ULL, 0x24FFFFFFULL, PER_64K_BLOCK, 0x5A70, 0x40000, 0 },
        { 0x24000000ULL, 0x24FFFFFFULL, PER_64K_BLOCK, 0x57FC, 0x1, 0 },
        { 0x24000000ULL, 0x24FFFFFFULL, PER_64K_BLOCK, 0x5818, 0x1, 0 },
        { 0x24000000ULL, 0x24FFFFFFULL, PER_64K_BLOCK, 0x5834, 0x1, 0 },
        { 0x24000000ULL, 0x24FFFFFFULL, PER_64K_BLOCK, 0x802C, 0x1F, 0 },
        { 0x24400000ULL, 0x247FFFFFULL, PER_64K_BLOCK, 0x641C, 0xFFFF, 0 },    };

    static constexpr Types::U32 RULE_COUNT = static_cast<Types::U32>(sizeof(RULES) / sizeof(RULES[0]));
    static constexpr Types::U32 STORE_SLOTS = 65536;

    static constexpr Types::GuestPhys PHY_BASES[] = { 0x24400000ULL, 0x24600000ULL, 0x24480000ULL, 0x24680000ULL };
    static constexpr Types::U32 PHY_COUNT = static_cast<Types::U32>(sizeof(PHY_BASES) / sizeof(PHY_BASES[0]));
    static constexpr Types::U64 PHY_FSP_STATUS = 0x5908;
    static constexpr Types::U32 PHY_FSP_ACTIVE = 1u << 5;

    static constexpr Types::U32 PHY_SLICE_COUNT = 2;
    static constexpr Types::U64 PHY_SLICE_STRIDE = 0x2000;
    static constexpr Types::U64 PHY_GATE_STATUS = 0x1F2C;
    static constexpr Types::U32 PHY_GATE_PASS = 1u << 12;
    static constexpr Types::U64 PHY_GATE_DELAY = 0x1BBC;
    static constexpr Types::U64 PHY_GATE_DELAY_SET_STRIDE = 8;
    static constexpr Types::U32 PHY_GATE_DELAY_MASK = 0x1FF;
    static constexpr Types::U32 PHY_GATE_RANK1_SHIFT = 16;
    static constexpr Types::U32 PHY_GATE_ROUND_TRIP = 0x40;
    static constexpr Types::GuestPhys PHY_SET_SELECT_ADDRESS = 0x24051098ULL;
    static constexpr Types::U64 PHY_SEQUENCER_OFFSET = 0x40000;
    static constexpr Types::U64 SEQUENCER_READ_CONFIG = 0x8024;
    static constexpr Types::U32 SEQUENCER_READ_RANK1 = 1u << 28;

    static constexpr Types::U64 QUEUE_COMMAND = 0x5700;
    static constexpr Types::U64 QUEUE_SLOT_STRIDE = 8;
    static constexpr Types::U64 QUEUE_COUNT = 0x5800;
    static constexpr Types::U64 QUEUE_GO = 0x5804;
    static constexpr Types::U64 QUEUE_READ_DATA = 0x5A38;
    static constexpr Types::U32 QUEUE_SLOT_LIMIT = 32;
    static constexpr Types::U32 QUEUE_OPCODE_MASK = 0x3FF;
    static constexpr Types::U32 QUEUE_RANK_SHIFT = 12;
    static constexpr Types::U32 QUEUE_RANK_MASK = 0x3;
    static constexpr Types::U32 QUEUE_ADDRESS_SHIFT = 16;
    static constexpr Types::U32 QUEUE_DATA_SHIFT = 24;
    static constexpr Types::U32 OPCODE_MODE_REGISTER_READ = 0x70;
    static constexpr Types::U32 OPCODE_MODE_REGISTER_WRITE = 0x74;
    static constexpr Types::U32 OPCODE_OSCILLATOR_START = 0x94;
    static constexpr Types::U32 BYTE_LANE_REPLICATE = 0x01010101u;

    static constexpr Types::U64 SEQUENCER_CLOCK_PERIOD = 0x80;
    static constexpr Types::U32 CLOCK_PERIOD_MASK = 0x1FFFF;

    static constexpr Types::U64 BLOCK_OFFSET_MASK = 0xFFFF;
    static constexpr Types::U64 SEQUENCER_START = 0x8020;
    static constexpr Types::U64 SEQUENCER_STATUS = 0x8070;
    static constexpr Types::U64 SEQUENCER_CLEAR = 0x8074;
    static constexpr Types::U32 SEQUENCER_GO = 1u << 25;
    static constexpr Types::U32 SEQUENCER_ENTRY_MASK = 0x1F;
    static constexpr Types::U32 SEQUENCER_IDLE = 0;
    static constexpr Types::U32 SEQUENCER_STOPPED = 2;
    static constexpr Types::U32 SEQUENCER_COMPLETE = 0x200;
    static constexpr Types::GuestPhys BROADCAST_SEQUENCER = 0x24840000ULL;
    static constexpr Types::GuestPhys BROADCAST_BASE = 0x24800000ULL;
    static constexpr Types::U64 BROADCAST_SIZE = 0x80000;

    static constexpr Types::U64 PHY_READ_DELAY = 0x1D30;
    static constexpr Types::U64 PHY_READ_DELAY_SET_STRIDE = 0xC;
    static constexpr Types::U64 PHY_READ_DELAY_ACTIVE = 0x1D48;
    static constexpr Types::U64 PHY_READ_DESKEW = 0x1D0C;
    static constexpr Types::U64 PHY_READ_DESKEW_BIT_STRIDE = 0x20;
    static constexpr Types::U32 PHY_BITS_PER_SLICE = 8;
    static constexpr Types::U8 BOARD_LANE_OF_BIT[2][8] = { { 0, 1, 2, 3, 5, 6, 7, 8 }, { 1, 0, 2, 3, 5, 7, 6, 8 } };
    static constexpr Types::I32 READ_EYE_LEFT[2] = { -0x30, -0x30 };
    static constexpr Types::I32 READ_EYE_RIGHT[2] = { 0x40, 0x40 };
    static constexpr Types::U64 PHY_FREQ_ROW_CONFIG = 0xC;
    static constexpr Types::U64 PHY_FREQ_ROW_STRIDE = 0x1AC;
    static constexpr Types::U32 PHY_FREQ_ROW_COUNT = 10;
    static constexpr Types::U32 PHY_MATCHED_RECEIVER = 1u << 8;
    static constexpr Types::U64 PHY_READ_VREF = 0x19C0;
    static constexpr Types::U64 PHY_READ_VREF_SET_STRIDE = 4;
    static constexpr Types::U32 PHY_READ_VREF_SHIFT = 8;
    static constexpr Types::U32 PHY_READ_VREF_MASK = 0x3F;
    static constexpr Types::I32 READ_VREF_OPTIMUM = 4;
    static constexpr Types::I32 READ_VREF_HALF_WINDOW = 5;
    static constexpr Types::U64 SEQUENCER_COMPARE_FIRST = 0xECC8;
    static constexpr Types::U64 SEQUENCER_COMPARE_LAST = 0xECE4;
    static constexpr Types::U32 COMPARE_HALF_SHIFT = 16;

    struct Entry
    {
        Types::U64 address;
        Types::U32 value;
        Types::U32 used;
    };

    struct SavedState
    {
        Entry entries[STORE_SLOTS];
        Types::U32 activeFsp;
        Lpddr5::SavedState dram;
    };

    Types::Status Initialise();
    void Shutdown();

    Types::U32 RegionCount();
    Types::U32 Peek(Types::GuestPhys address);
    void NoteFrequencySwitch();
    Types::U32 ActiveSet();
    void NoteClockPeriod(Types::U32 picoseconds);

    void SaveState(SavedState& destination);
    bool RestoreState(const SavedState& source);
}
