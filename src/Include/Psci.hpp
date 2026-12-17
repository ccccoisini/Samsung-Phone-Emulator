#pragma once

#include "Types.hpp"
#include "CpuState.hpp"

namespace Psci
{
    static constexpr Types::U32 VERSION_1_1 = 0x00010001;
    static constexpr Types::U32 SMCCC_VERSION_1_1 = 0x00010001;
    static constexpr Types::U32 TRNG_VERSION_1_0 = 0x00010000;

    static constexpr Types::I32 RET_SUCCESS = 0;
    static constexpr Types::I32 RET_NOT_SUPPORTED = -1;
    static constexpr Types::I32 RET_INVALID_PARAMETERS = -2;
    static constexpr Types::I32 RET_DENIED = -3;
    static constexpr Types::I32 RET_ALREADY_ON = -4;
    static constexpr Types::I32 RET_ON_PENDING = -5;
    static constexpr Types::I32 RET_INTERNAL_FAILURE = -6;
    static constexpr Types::I32 RET_NOT_PRESENT = -7;
    static constexpr Types::I32 RET_DISABLED = -8;

    static constexpr Types::I32 AFFINITY_ON = 0;
    static constexpr Types::I32 AFFINITY_OFF = 1;
    static constexpr Types::I32 AFFINITY_ON_PENDING = 2;

    static constexpr Types::I32 MIGRATE_TYPE_UP_MIGRATE = 0;
    static constexpr Types::I32 MIGRATE_TYPE_MP = 2;

    static constexpr Types::U32 FN_SMCCC_VERSION = 0x80000000;
    static constexpr Types::U32 FN_SMCCC_ARCH_FEATURES = 0x80000001;

    static constexpr Types::U32 FN_PSCI_VERSION = 0x84000000;
    static constexpr Types::U32 FN_CPU_SUSPEND_32 = 0x84000001;
    static constexpr Types::U32 FN_CPU_OFF = 0x84000002;
    static constexpr Types::U32 FN_CPU_ON_32 = 0x84000003;
    static constexpr Types::U32 FN_AFFINITY_INFO_32 = 0x84000004;
    static constexpr Types::U32 FN_MIGRATE_32 = 0x84000005;
    static constexpr Types::U32 FN_MIGRATE_INFO_TYPE = 0x84000006;
    static constexpr Types::U32 FN_MIGRATE_INFO_UP_CPU_32 = 0x84000007;
    static constexpr Types::U32 FN_SYSTEM_OFF = 0x84000008;
    static constexpr Types::U32 FN_SYSTEM_RESET = 0x84000009;
    static constexpr Types::U32 FN_PSCI_FEATURES = 0x8400000A;
    static constexpr Types::U32 FN_SYSTEM_SUSPEND_32 = 0x8400000E;

    static constexpr Types::U32 FN_CPU_SUSPEND_64 = 0xC4000001;
    static constexpr Types::U32 FN_CPU_ON_64 = 0xC4000003;
    static constexpr Types::U32 FN_AFFINITY_INFO_64 = 0xC4000004;
    static constexpr Types::U32 FN_MIGRATE_64 = 0xC4000005;
    static constexpr Types::U32 FN_MIGRATE_INFO_UP_CPU_64 = 0xC4000007;
    static constexpr Types::U32 FN_SYSTEM_SUSPEND_64 = 0xC400000E;

    static constexpr Types::U32 FN_TRNG_VERSION = 0x84000050;
    static constexpr Types::U32 FN_TRNG_FEATURES = 0x84000051;
    static constexpr Types::U32 FN_TRNG_GET_UUID = 0x84000052;
    static constexpr Types::U32 FN_TRNG_RND_32 = 0x84000053;
    static constexpr Types::U32 FN_TRNG_RND_64 = 0xC4000053;

    static constexpr Types::U32 TRNG_MAX_BITS = 192;
    static constexpr Types::U32 EXT_POWER_STATE_VALID = 0x4FFFFFFF;

    static constexpr Types::U64 CALL_TYPE_BIT = 0x80000000ULL;
    static constexpr Types::U64 CALL_CONVENTION_BIT = 0x40000000ULL;
    static constexpr Types::U64 OWNER_SHIFT = 24;
    static constexpr Types::U64 OWNER_MASK = 0x3F;
    static constexpr Types::U64 OWNER_ARCHITECTURE = 0;
    static constexpr Types::U64 OWNER_STANDARD_SECURE = 4;
    static constexpr Types::U64 FUNCTION_ID_MASK = 0xFFFFFFFFULL;

    static constexpr Types::U64 MPIDR_AFFINITY_MASK = 0x000000FF00FFFFFFULL;

    static constexpr Types::U32 NO_CORE = 0xFFFFFFFF;

    Types::Status Initialise();
    void Shutdown();

    bool Owns(Types::U64 functionId);
    bool Implements(Types::U64 functionId);
    bool Service(CpuState::Core& core);

    Types::U32 CoreIndexOfMpidr(Types::U64 mpidr);

    Types::U64 CallCount();
    Types::U64 LastFunctionId();
    bool ResetRequested();
    void ClearResetRequest();

    struct SavedState
    {
        Types::U64 randomState;
        Types::U64 callCount;
        Types::U64 lastFunctionId;
    };

    void SaveState(SavedState& state);
    void RestoreState(const SavedState& state);
}
