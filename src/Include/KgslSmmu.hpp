#pragma once

#include "Smmu.hpp"
#include "Types.hpp"

namespace KgslSmmu
{
    static constexpr Types::U32 REGION_COUNT = 1u;

    static constexpr Types::U32 NUMPAGENDXB = 4u;
    static constexpr Types::U32 NUMPAGE = 1u << (NUMPAGENDXB + 1u);
    static constexpr Types::U32 CONTEXT_BANK_COUNT = 25u;
    static constexpr Types::U32 STAGE2_CONTEXT_BANK_COUNT = 0u;

    static constexpr Types::U64 CONTEXT_BANK_PAGE = NUMPAGE;

    static constexpr Types::U32 STREAM_GFX3D_USER = 0x0u;
    static constexpr Types::U32 STREAM_GFX3D_LPAC = 0x1u;
    static constexpr Types::U32 STREAM_GFX3D_SECURE = 0x2u;
    static constexpr Types::U32 STREAM_GMU = 0x5u;

    static constexpr Types::U64 SPLIT_TABLE_BASE = 0x0001FF8000000000ull;
    static constexpr Types::U64 PER_PROCESS_VA_BASE = 0x0000004000000000ull;

    static constexpr Types::U32 TCR_T1SZ_SHIFT = 16u;
    static constexpr Types::U32 DEFAULT_T0SZ = 25u;

    static constexpr Types::U64 TTBR_ADDRESS_MASK = 0x0000FFFFFFFFF000ull;

    Types::Status RegisterAll();
    void Shutdown();

    bool IsRegistered();

    Types::U32 RegionCount();
    const char* RegionName(Types::U32 index);
    bool RegionExtent(Types::U32 index, Types::GuestPhys& base, Types::U64& size);

    bool ClientPortEnabled();

    Types::U32 FindContextBank(Types::U32 streamId);

    Types::U64 ContextBankTtbr0(Types::U32 bank);
    Types::U64 ContextBankTtbr1(Types::U32 bank);
    Types::U32 ContextBankTcr(Types::U32 bank);
    Types::U32 ContextBankSctlr(Types::U32 bank);

    Smmu::Mapping TranslateStream(Types::U32 streamId, Types::U64 iova, Types::GuestPhys& physical);
    Smmu::Mapping TranslatePageTable(Types::U64 ttbr0, Types::U64 iova, Types::GuestPhys& physical);

    Types::U64 TranslationsResolved();
    Types::U64 TranslationsFaulted();
    Types::U64 TranslationsUnattached();

    static constexpr Types::U64 REGISTER_WORDS = 0x40000ull / 4ull;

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
