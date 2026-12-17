#pragma once

#include "Types.hpp"

namespace Smmu
{
    static constexpr Types::U32 REGION_COUNT = 1u;

    static constexpr Types::U32 PAGE_SHIFT = 12u;
    static constexpr Types::U64 PAGE_BYTES = 1ull << PAGE_SHIFT;

    static constexpr Types::U32 NUMPAGENDXB = 6u;
    static constexpr Types::U32 NUMPAGE = 1u << (NUMPAGENDXB + 1u);
    static constexpr Types::U32 CONTEXT_BANK_COUNT = 96u;
    static constexpr Types::U32 STAGE2_CONTEXT_BANK_COUNT = 0u;
    static constexpr Types::U32 STREAM_MAP_GROUPS = 128u;
    static constexpr Types::U32 STREAM_ID_BITS = 15u;

    static constexpr Types::U64 GR0_PAGE = 0u;
    static constexpr Types::U64 GR1_PAGE = 1u;
    static constexpr Types::U64 CONTEXT_BANK_PAGE = NUMPAGE;

    static constexpr Types::U64 GR0_sCR0 = 0x000ull;
    static constexpr Types::U64 GR0_sACR = 0x010ull;
    static constexpr Types::U64 GR0_ID0 = 0x020ull;
    static constexpr Types::U64 GR0_ID1 = 0x024ull;
    static constexpr Types::U64 GR0_ID2 = 0x028ull;
    static constexpr Types::U64 GR0_sGFSR = 0x048ull;
    static constexpr Types::U64 GR0_sGFSYNR0 = 0x050ull;
    static constexpr Types::U64 GR0_sGFSYNR1 = 0x054ull;
    static constexpr Types::U64 GR0_sGFSYNR2 = 0x058ull;
    static constexpr Types::U64 GR0_sTLBGSYNC = 0x070ull;
    static constexpr Types::U64 GR0_sTLBGSTATUS = 0x074ull;
    static constexpr Types::U64 GR0_SMR_BASE = 0x800ull;
    static constexpr Types::U64 GR0_S2CR_BASE = 0xC00ull;

    static constexpr Types::U64 GR1_CBAR_BASE = 0x000ull;
    static constexpr Types::U64 GR1_CBA2R_BASE = 0x800ull;

    static constexpr Types::U64 CB_SCTLR = 0x000ull;
    static constexpr Types::U64 CB_TCR2 = 0x010ull;
    static constexpr Types::U64 CB_TTBR0 = 0x020ull;
    static constexpr Types::U64 CB_TTBR1 = 0x028ull;
    static constexpr Types::U64 CB_TCR = 0x030ull;
    static constexpr Types::U64 CB_FSR = 0x058ull;
    static constexpr Types::U64 CB_FSRRESTORE = 0x05Cull;
    static constexpr Types::U64 CB_TLBSYNC = 0x7F0ull;
    static constexpr Types::U64 CB_TLBSTATUS = 0x7F4ull;

    static constexpr Types::U32 ID0_S1TS = 1u << 30;
    static constexpr Types::U32 ID0_S2TS = 1u << 29;
    static constexpr Types::U32 ID0_NTS = 1u << 28;
    static constexpr Types::U32 ID0_SMS = 1u << 27;
    static constexpr Types::U32 ID0_ATOSNS = 1u << 26;
    static constexpr Types::U32 ID0_PTFS_NO_AARCH32 = 1u << 25;
    static constexpr Types::U32 ID0_CTTW = 1u << 14;
    static constexpr Types::U32 ID0_NUMSIDB_SHIFT = 9u;
    static constexpr Types::U32 ID0_NUMSIDB = 15u;

    static constexpr Types::U32 ID2_VMID16 = 1u << 15;
    static constexpr Types::U32 ID2_PTFS_64K = 1u << 14;
    static constexpr Types::U32 ID2_PTFS_16K = 1u << 13;
    static constexpr Types::U32 ID2_PTFS_4K = 1u << 12;
    static constexpr Types::U32 ID2_SIZE_48_BIT = 5u;

    static constexpr Types::U32 SMR_VALID = 1u << 31;
    static constexpr Types::U32 SMR_MASK_SHIFT = 16u;
    static constexpr Types::U32 SMR_MASK_FIELD = 0x7FFFu;
    static constexpr Types::U32 SMR_ID_FIELD = 0xFFFFu;

    static constexpr Types::U32 S2CR_TYPE_SHIFT = 16u;
    static constexpr Types::U32 S2CR_TYPE_FIELD = 0x3u;
    static constexpr Types::U32 S2CR_TYPE_TRANS = 0u;
    static constexpr Types::U32 S2CR_CBNDX_FIELD = 0xFFu;

    static constexpr Types::U32 CBAR_TYPE_SHIFT = 16u;
    static constexpr Types::U32 CBAR_TYPE_FIELD = 0x3u;
    static constexpr Types::U32 CBAR_TYPE_S2_TRANS = 0u;

    static constexpr Types::U32 SCTLR_M = 1u << 0;

    static constexpr Types::U32 TCR_T0SZ_FIELD = 0x3Fu;
    static constexpr Types::U32 TCR_TG0_SHIFT = 14u;
    static constexpr Types::U32 TCR_TG0_FIELD = 0x3u;
    static constexpr Types::U32 TCR_TG0_4K = 0u;
    static constexpr Types::U32 TCR_EPD0 = 1u << 7;

    static constexpr Types::U64 DESCRIPTOR_ADDRESS_MASK = 0x0000FFFFFFFFF000ull;
    static constexpr Types::U32 DESCRIPTOR_VALID = 0x1u;
    static constexpr Types::U32 DESCRIPTOR_TABLE = 0x3u;
    static constexpr Types::U32 DESCRIPTOR_KIND_MASK = 0x3u;
    static constexpr Types::U32 LEVEL_INDEX_BITS = 9u;
    static constexpr Types::U32 LEVEL_INDEX_MASK = (1u << LEVEL_INDEX_BITS) - 1u;
    static constexpr Types::U32 LAST_LEVEL = 3u;
    static constexpr Types::U32 MAX_WALK_LEVELS = 4u;

    static constexpr Types::U32 INVALID_BANK = 0xFFFFFFFFu;

    enum class Mapping : Types::U8
    {
        NotAttached = 0,
        Translated,
        Faulted
    };

    Types::Status RegisterAll();
    void Shutdown();

    bool IsRegistered();

    Types::U32 RegionCount();
    const char* RegionName(Types::U32 index);
    bool RegionExtent(Types::U32 index, Types::GuestPhys& base, Types::U64& size);

    bool ClientPortEnabled();

    Types::U32 FindContextBank(Types::U32 streamId);
    Mapping TranslateBank(Types::U32 bank, Types::U64 iova, Types::GuestPhys& physical);
    Mapping TranslateStream(Types::U32 streamId, Types::U64 iova, Types::GuestPhys& physical);

    Mapping WalkTable(Types::U64 ttbr, Types::U32 sizeField, Types::U64 iova, Types::GuestPhys& physical);

    Types::U64 ContextBankTtbr0(Types::U32 bank);
    Types::U32 ContextBankTcr(Types::U32 bank);
    Types::U32 ContextBankSctlr(Types::U32 bank);

    Types::U64 TranslationsResolved();
    Types::U64 TranslationsFaulted();
    Types::U64 TranslationsUnattached();

    static constexpr Types::U64 REGISTER_WORDS = 0x100000ull / 4ull;

    struct SavedState
    {
        Types::U64 translationsResolved;
        Types::U64 translationsFaulted;
        Types::U64 translationsUnattached;
        Types::U32 registerFile[REGISTER_WORDS];
    };

    void SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
