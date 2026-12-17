#pragma once

#include "Types.hpp"

namespace PmicPbs
{
    static constexpr Types::U8 REG_REVISION1 = 0x00;
    static constexpr Types::U8 REG_REVISION2 = 0x01;
    static constexpr Types::U8 REG_PERIPH_TYPE = 0x04;
    static constexpr Types::U8 REG_PERIPH_SUBTYPE = 0x05;
    static constexpr Types::U8 REG_INSTANCE_COUNT = 0x07;
    static constexpr Types::U8 REG_MEM_INTF_CFG = 0x40;
    static constexpr Types::U8 REG_MEM_INTF_CTL = 0x41;
    static constexpr Types::U8 REG_MEM_INTF_ADDR_LSB = 0x42;
    static constexpr Types::U8 REG_MEM_INTF_ADDR_MSB = 0x43;
    static constexpr Types::U8 REG_MEM_INTF_WR_DATA0 = 0x48;
    static constexpr Types::U8 REG_MEM_INTF_WR_DATA3 = 0x4B;
    static constexpr Types::U8 REG_MEM_INTF_RD_DATA0 = 0x4C;
    static constexpr Types::U8 REG_MEM_INTF_RD_DATA3 = 0x4F;
    static constexpr Types::U8 REG_MEM_INTF_GRANT = 0x9D;
    static constexpr Types::U8 REG_RAM_BASE = 0xA0;
    static constexpr Types::U8 REG_RAM_SIZE_UNITS = 0xA2;
    static constexpr Types::U8 REG_RAM_SIZE_SHIFT = 0xA3;
    static constexpr Types::U8 REG_MEM_INTF_REQUEST = 0xE9;

    static constexpr Types::U8 TYPE_VALUE = 0x16;
    static constexpr Types::U8 SUBTYPE_VALUE = 0x01;
    static constexpr Types::U8 REVISION_MAJOR = 0x04;
    static constexpr Types::U8 REVISION_MINOR = 0x00;
    static constexpr Types::U8 INSTANCE_COUNT = 1;
    static constexpr Types::U8 REQUEST_BIT = 0x01;
    static constexpr Types::U8 GRANT_BIT = 0x01;

    static constexpr Types::U32 WORD_BYTES = 4;
    static constexpr Types::U32 SIZE_UNIT_BYTES = 32;
    static constexpr Types::U32 MAX_RAM_BYTES = 0x8000;
    static constexpr Types::U32 MAX_CORES = 16;

    static constexpr Types::U8 ROM_SIZE_UNITS = 0x40;
    static constexpr Types::U8 ROM_SIZE_SHIFT = 3;

    struct CoreSpec
    {
        Types::U8 sid;
        Types::U8 periph;
        Types::U32 ramBytes;
    };

    static constexpr CoreSpec CORES[] =
    {
        { 0x0, 0x16, 0x8000 },
        { 0x0, 0x1A, 0x4000 },
        { 0x0, 0x1E, 0x4000 },
        { 0x1, 0x16, 0x4000 },
        { 0x2, 0x16, 0x4000 },
        { 0x3, 0x16, 0x4000 },
        { 0x4, 0x16, 0x4000 },
        { 0x5, 0x16, 0x4000 },
        { 0x6, 0x16, 0x4000 },
        { 0x7, 0x16, 0x4000 },
        { 0xA, 0x16, 0x4000 },
        { 0xB, 0x16, 0x4000 },
        { 0xC, 0x16, 0x4000 },
        { 0xD, 0x16, 0x4000 },
    };

    struct Core
    {
        Types::U8 ram[MAX_RAM_BYTES];
        Types::U8 writeLatch[WORD_BYTES];
        Types::U8 readLatch[WORD_BYTES];
        Types::U16 address;
        Types::U8 request;
    };

    struct SavedState
    {
        Core cores[MAX_CORES];
    };

    void Reset();
    void SeedRegisters(Types::U32 sid, Types::U32 periph, Types::U8* regs);

    bool Owns(Types::U32 sid, Types::U32 periph);
    bool Read(Types::U32 sid, Types::U32 periph, Types::U8 reg, Types::U8& value);
    bool Write(Types::U32 sid, Types::U32 periph, Types::U8 reg, Types::U8 value);

    Types::U32 RamBytes(Types::U32 sid, Types::U32 periph);
    Types::U32 RamStart(Types::U32 sid, Types::U32 periph);
    bool PeekWord(Types::U32 sid, Types::U32 periph, Types::U32 address, Types::U32& word);

    void SaveState(SavedState& destination);
    void RestoreState(const SavedState& source);
}
