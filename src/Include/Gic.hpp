#pragma once

#include "Types.hpp"
#include "CpuState.hpp"
#include "SysReg.hpp"

namespace Gic
{
    static constexpr Types::U32 MAX_CORES = Types::NUM_CORES;

    static constexpr Types::U32 SGI_BASE = 0;
    static constexpr Types::U32 SGI_LIMIT = 16;
    static constexpr Types::U32 PPI_BASE = 16;
    static constexpr Types::U32 PPI_LIMIT = 32;
    static constexpr Types::U32 PRIVATE_LIMIT = 32;
    static constexpr Types::U32 SPI_BASE = 32;
    static constexpr Types::U32 SPI_LIMIT = 1020;
    static constexpr Types::U32 SHARED_ID_COUNT = 1020;
    static constexpr Types::U32 SPURIOUS_ID = 1023;

    static constexpr Types::U32 LPI_BASE = 8192;
    static constexpr Types::U32 LPI_COUNT = 8192;
    static constexpr Types::U32 LPI_LIMIT = LPI_BASE + LPI_COUNT;

    static constexpr Types::U32 PRIORITY_MASK = 0xF8;
    static constexpr Types::U32 IDLE_PRIORITY = 0x100;
    static constexpr Types::U32 DEFAULT_PRIORITY = 0xA0;
    static constexpr Types::U32 MAX_ACTIVE_DEPTH = 32;

    static constexpr Types::U64 GICD_FRAME_SIZE = 0x10000;
    static constexpr Types::U64 GICR_FRAME_SIZE = 0x10000;
    static constexpr Types::U64 GICR_STRIDE = 0x20000;
    static constexpr Types::U64 GICR_SGI_OFFSET = 0x10000;
    static constexpr Types::U64 GITS_FRAME_SIZE = 0x20000;
    static constexpr Types::U64 GITS_TRANSLATE_OFFSET = 0x10000;
    static constexpr Types::U64 GITS_TRANSLATER_OFFSET = 0x10040;

    static constexpr Types::GuestPhys SM8550_GICD_BASE = 0x17100000;
    static constexpr Types::GuestPhys SM8550_GICR_BASE = 0x17180000;
    static constexpr Types::GuestPhys SM8550_GITS_BASE = 0x17140000;

    static constexpr Types::U32 ITS_DEVICE_SLOTS = 256;
    static constexpr Types::U32 ITS_COLLECTION_SLOTS = 64;
    static constexpr Types::U32 ITS_MAPPING_SLOTS = 4096;
    static constexpr Types::U32 ITS_BASER_COUNT = 8;
    static constexpr Types::U32 ITS_COMMAND_BYTES = 32;

    enum class Group : Types::U8
    {
        Group0 = 0,
        Group1 = 1
    };

    struct Config
    {
        Types::GuestPhys distributorBase;
        Types::GuestPhys redistributorBase;
        Types::GuestPhys itsBase;
        Types::U32 coreCount;
        bool itsEnabled;
        bool registerMmio;
        bool installIrqSink;
    };

    Config DefaultConfig();

    Types::Status Initialise(const Config& config);
    void Shutdown();

    Types::U32 CoreCount();

    Types::Status SetCoreMpidr(Types::U32 coreIndex, Types::U64 mpidr);
    Types::U64 CoreMpidr(Types::U32 coreIndex);

    void SetLevel(Types::U32 interruptId, bool level);
    void SetPrivateLevel(Types::U32 coreIndex, Types::U32 interruptId, bool level);
    void Pulse(Types::U32 interruptId);

    void SendSgi(Types::U32 sourceCore, Types::U64 sgi1rValue, Group group);
    void TranslateLpi(Types::U32 deviceId, Types::U32 eventId);

    Types::U32 Acknowledge(Types::U32 coreIndex, Group group);
    Types::U32 HighestPendingId(Types::U32 coreIndex, Group group);
    void EndOfInterrupt(Types::U32 coreIndex, Types::U32 interruptId, Group group);
    void Deactivate(Types::U32 coreIndex, Types::U32 interruptId);

    bool IrqAsserted(Types::U32 coreIndex);
    bool FiqAsserted(Types::U32 coreIndex);

    bool HandlesSystemRegister(Types::U32 packedEncoding);
    Types::U64 ReadSystemRegister(CpuState::Core& core, Types::U32 packedEncoding, Types::Status& status);
    void WriteSystemRegister(CpuState::Core& core, Types::U32 packedEncoding, Types::U64 value, Types::Status& status);

    Types::U32 SystemRegisterCount();
    SysReg::Encoding SystemRegisterEncodingAt(Types::U32 index);
    const char* SystemRegisterNameAt(Types::U32 index);

    Types::U64 ReadDistributor(Types::U64 offset, Types::AccessSize size, Types::Status& status);
    void WriteDistributor(Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status);

    Types::U64 ReadRedistributor(Types::U64 offset, Types::AccessSize size, Types::Status& status);
    void WriteRedistributor(Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status);

    Types::U64 ReadIts(Types::U64 offset, Types::AccessSize size, Types::Status& status);
    void WriteIts(Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status);

    bool IsPending(Types::U32 coreIndex, Types::U32 interruptId);
    bool IsActive(Types::U32 coreIndex, Types::U32 interruptId);
    bool IsEnabled(Types::U32 coreIndex, Types::U32 interruptId);
    Types::U32 PriorityOf(Types::U32 coreIndex, Types::U32 interruptId);
    Types::U32 PriorityMaskOf(Types::U32 coreIndex);
    Types::U32 RunningPriorityOf(Types::U32 coreIndex);
    Types::U32 RoutedCoreOf(Types::U32 interruptId);

    static constexpr Types::U32 SNAPSHOT_ICH_AP_COUNT = 1;
    static constexpr Types::U32 SNAPSHOT_ICH_LR_COUNT = 4;

    struct SavedCore
    {
        Types::U64 mpidr;
        Types::U64 propBaser;
        Types::U64 pendBaser;
        Types::U64 ichLr[SNAPSHOT_ICH_LR_COUNT];
        Types::U32 pmr;
        Types::U32 bpr0;
        Types::U32 bpr1;
        Types::U32 iccCtlr;
        Types::U32 iccCtlrEl3;
        Types::U32 sre;
        Types::U32 sreEl2;
        Types::U32 sreEl3;
        Types::U32 ichHcr;
        Types::U32 ichVmcr;
        Types::U32 ichAp0r[SNAPSHOT_ICH_AP_COUNT];
        Types::U32 ichAp1r[SNAPSHOT_ICH_AP_COUNT];
        Types::U32 activePriority[MAX_ACTIVE_DEPTH];
        Types::U32 activeGroup[MAX_ACTIVE_DEPTH];
        Types::U32 activeDepth;
        Types::U32 rdCtlr;
        Types::U32 waker;
        Types::U32 grpEnable0;
        Types::U32 grpEnable1;
        Types::U32 hintGroup0;
        Types::U32 hintGroup1;
        Types::U32 irqAsserted;
        Types::U32 fiqAsserted;
        Types::U8 enabled[PRIVATE_LIMIT];
        Types::U8 pending[PRIVATE_LIMIT];
        Types::U8 active[PRIVATE_LIMIT];
        Types::U8 level[PRIVATE_LIMIT];
        Types::U8 group1[PRIVATE_LIMIT];
        Types::U8 edge[PRIVATE_LIMIT];
        Types::U8 priority[PRIVATE_LIMIT];
    };

    struct SavedItsDevice
    {
        Types::U64 ittAddress;
        Types::U32 deviceId;
        Types::U32 eventBits;
        Types::U32 valid;
        Types::U32 reserved;
    };

    struct SavedItsCollection
    {
        Types::U32 targetCore;
        Types::U32 valid;
    };

    struct SavedItsMapping
    {
        Types::U32 deviceId;
        Types::U32 eventId;
        Types::U32 interruptId;
        Types::U32 collectionId;
        Types::U32 valid;
        Types::U32 occupied;
    };

    struct SavedState
    {
        Types::U64 sharedRouter[SHARED_ID_COUNT];
        Types::U64 itsBaser[ITS_BASER_COUNT];
        Types::U64 itsCbaser;
        Types::U64 itsCwriter;
        Types::U64 itsCreadr;
        Types::U32 gicdCtlr;
        Types::U32 coreCount;
        Types::U32 itsCtlr;
        Types::U32 lpiPendingCount;
        SavedCore cores[MAX_CORES];
        SavedItsDevice itsDevices[ITS_DEVICE_SLOTS];
        SavedItsCollection itsCollections[ITS_COLLECTION_SLOTS];
        SavedItsMapping itsMappings[ITS_MAPPING_SLOTS];
        Types::U8 sharedEnabled[SHARED_ID_COUNT];
        Types::U8 sharedPending[SHARED_ID_COUNT];
        Types::U8 sharedActive[SHARED_ID_COUNT];
        Types::U8 sharedLevel[SHARED_ID_COUNT];
        Types::U8 sharedGroup1[SHARED_ID_COUNT];
        Types::U8 sharedEdge[SHARED_ID_COUNT];
        Types::U8 sharedPriority[SHARED_ID_COUNT];
        Types::U8 lpiEnabled[LPI_COUNT];
        Types::U8 lpiPending[LPI_COUNT];
        Types::U8 lpiPriority[LPI_COUNT];
        Types::U8 lpiTarget[LPI_COUNT];
    };

    bool SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
