#pragma once

#include "Irq.hpp"
#include "Types.hpp"

#include <mutex>

namespace Gpu
{
    static constexpr Types::U32 REGION_COUNT = 4u;

    static constexpr Types::U64 GPU_REGMAP_BASE_DWORD = 0x00000ull;
    static constexpr Types::U64 GMU_REGMAP_BASE_DWORD = 0x1A000ull;

    static constexpr Types::U64 GPU_RBBM_GBIF_HALT_ACK = 0x00017ull;
    static constexpr Types::U64 GPU_RBBM_STATUS = 0x00210ull;
    static constexpr Types::U64 GPU_GBIF_HALT_ACK = 0x03C46ull;

    static constexpr Types::U32 GBIF_HALT_ACK_VALUE = 0xFFFFFFFFu;
    static constexpr Types::U32 RBBM_STATUS_IDLE = 0x80000000u;

    static constexpr Types::U64 GMU_CM3_ITCM_START = 0x1B400ull;
    static constexpr Types::U64 GMU_CM3_DTCM_START = 0x1C400ull;
    static constexpr Types::U64 GMU_CM3_SYSRESET = 0x1F800ull;
    static constexpr Types::U64 GMU_CM3_FW_INIT_RESULT = 0x1F81Cull;
    static constexpr Types::U64 GMU_ALWAYS_ON_COUNTER_L = 0x1F888ull;
    static constexpr Types::U64 GMU_ALWAYS_ON_COUNTER_H = 0x1F889ull;
    static constexpr Types::U64 GMU_GFX_PWR_CLK_STATUS = 0x1F8D0ull;
    static constexpr Types::U64 GMU_RPMH_POWER_STATE = 0x1F8ECull;
    static constexpr Types::U64 GMU_HFI_CTRL_STATUS = 0x1F980ull;
    static constexpr Types::U64 GMU_HFI_QTBL_ADDR = 0x1F985ull;
    static constexpr Types::U64 GMU_HFI_CTRL_INIT = 0x1F986ull;
    static constexpr Types::U64 GMU2HOST_INTR_CLR = 0x1F991ull;
    static constexpr Types::U64 GMU2HOST_INTR_INFO = 0x1F992ull;
    static constexpr Types::U64 GMU2HOST_INTR_MASK = 0x1F993ull;
    static constexpr Types::U64 HOST2GMU_INTR_SET = 0x1F994ull;
    static constexpr Types::U64 GMU_AO_INTERRUPT_EN = 0x23B03ull;
    static constexpr Types::U64 GMU_AO_HOST_INTERRUPT_STATUS = 0x23B05ull;
    static constexpr Types::U64 GMU_RSCC_CONTROL_ACK = 0x23B08ull;
    static constexpr Types::U64 GMU_AO_GPU_CX_BUSY_STATUS = 0x23B0Cull;
    static constexpr Types::U64 GMU_AO_GPU_CX_BUSY_STATUS2 = 0x23B0Dull;
    static constexpr Types::U64 GMU_AO_AHB_FENCE_CTRL = 0x23B10ull;

    static constexpr Types::U32 CM3_FW_INIT_RESULT_READY = 0x100u;
    static constexpr Types::U32 HFI_CTRL_STATUS_READY = 0x1u;
    static constexpr Types::U32 RSCC_CONTROL_ACK_VALUE = 0x2u;

    static constexpr Types::U32 RPMH_STATE_ACTIVE = 0x00u;
    static constexpr Types::U32 RPMH_STATE_IFPC = 0x03u;
    static constexpr Types::U32 GFX_PWR_CLK_OFF = 0x3u;

    static constexpr Types::U32 HOST2GMU_RING_HFI = 1u << 0;
    static constexpr Types::U32 HOST2GMU_OOB_PERFCNTR_SET = 1u << 28;
    static constexpr Types::U32 HOST2GMU_OOB_PERFCNTR_CLEAR = 1u << 29;
    static constexpr Types::U32 HOST2GMU_OOB_GPU_SET = 1u << 30;
    static constexpr Types::U32 HOST2GMU_OOB_GPU_CLEAR = 1u << 31;

    static constexpr Types::U32 GMU2HOST_MSGQ = 1u << 0;
    static constexpr Types::U32 GMU2HOST_OOB_PERFCNTR_ACK = 1u << 30;
    static constexpr Types::U32 GMU2HOST_OOB_GPU_ACK = 1u << 31;

    static constexpr Types::U32 DISPATCH_IRQ_BASE = 2u;
    static constexpr Types::U32 DISPATCH_QUEUE_BASE = 3u;
    static constexpr Types::U32 DISPATCH_QUEUE_COUNT = 14u;

    static constexpr Types::U32 QUEUE_COUNT = 17u;
    static constexpr Types::U32 QUEUE_COMMAND = 0u;
    static constexpr Types::U32 QUEUE_MESSAGE = 1u;
    static constexpr Types::U32 QUEUE_DEBUG = 2u;

    static constexpr Types::U32 QUEUE_TABLE_HEADER_DWORDS = 6u;
    static constexpr Types::U32 QUEUE_HEADER_DWORDS = 12u;

    static constexpr Types::U32 QHDR_STATUS = 0u;
    static constexpr Types::U32 QHDR_START_ADDR = 1u;
    static constexpr Types::U32 QHDR_TYPE = 2u;
    static constexpr Types::U32 QHDR_QUEUE_SIZE = 3u;
    static constexpr Types::U32 QHDR_MSG_SIZE = 4u;
    static constexpr Types::U32 QHDR_READ_INDEX = 10u;
    static constexpr Types::U32 QHDR_WRITE_INDEX = 11u;

    static constexpr Types::U32 MESSAGE_TYPE_COMMAND = 0u;
    static constexpr Types::U32 MESSAGE_TYPE_ACK = 1u;

    static constexpr Types::U32 MSG_REGISTER_CONTEXT = 128u;
    static constexpr Types::U32 MSG_UNREGISTER_CONTEXT = 129u;
    static constexpr Types::U32 MSG_ISSUE_CMD = 130u;
    static constexpr Types::U32 MSG_ISSUE_CMD_RAW = 131u;
    static constexpr Types::U32 MSG_TS_RETIRE = 133u;
    static constexpr Types::U32 MSG_CONTEXT_POINTERS = 134u;
    static constexpr Types::U32 MSG_ISSUE_LPAC_CMD_RAW = 135u;
    static constexpr Types::U32 MSG_TS_NOTIFY = 132u;
    static constexpr Types::U32 MSG_HW_FENCE_INFO = 151u;
    static constexpr Types::U32 MSG_ISSUE_SYNCOBJ = 152u;

    static constexpr Types::U32 ACK_DWORDS = 4u;
    static constexpr Types::U32 TS_RETIRE_DWORDS = 15u;
    static constexpr Types::U32 MAX_MESSAGE_DWORDS = 512u;

    static constexpr Types::U32 CONTEXT_SLOTS = 256u;
    static constexpr Types::U32 MAX_ISSUE_IBS = 32u;

    static constexpr Types::U32 REGISTER_FLAGS_DWORD = 2u;
    static constexpr Types::U32 SUBMIT_FLAGS_DWORD = 2u;
    static constexpr Types::U32 SUBMIT_NUMIBS_DWORD = 6u;
    static constexpr Types::U32 SUBMIT_BIG_IB_DWORD = 7u;
    static constexpr Types::U32 SUBMIT_IB_BASE_DWORD = 8u;
    static constexpr Types::U32 ISSUE_IB_DWORDS = 3u;
    static constexpr Types::U32 CMDBATCH_INDIRECT = 0x200u;
    static constexpr Types::U32 MAX_OBSERVED_IBS = 2000u;
    static constexpr Types::U32 PENDING_SUBMISSIONS = 1024u;
    static constexpr Types::U32 CONTEXT_PRIORITY_SHIFT = 12u;
    static constexpr Types::U32 CONTEXT_PRIORITY_MASK = 0xFu;
    static constexpr Types::U32 RINGBUFFER_LEVELS = 4u;
    static constexpr Types::U32 MSG_FEATURE_CTRL = 11u;

    Types::Status RegisterAll();
    void Shutdown();

    using CompletionNotifier = void (*)();

    void StartWorker(std::mutex& deviceMutex, CompletionNotifier notifier);
    void StopWorker();
    bool WorkerActive();
    void ServiceCompletions();
    void Drain();

    bool IsRegistered();

    Types::U32 RegionCount();
    const char* RegionName(Types::U32 index);
    bool RegionExtent(Types::U32 index, Types::GuestPhys& base, Types::U64& size);

    Irq::Line InterruptLine();
    bool InterruptAsserted();

    Types::U64 QueueTableAddress();
    bool QueueTableResolved();
    Types::U32 PowerState();

    Types::U32 CommandsHandled();
    Types::U32 AcksPosted();
    Types::U32 SubmissionsRetired();
    Types::U32 MemstoreWrites();
    Types::U32 IssuedBuffers();
    Types::U32 TranslationFailures();
    Types::U32 QueueFaults();
    Types::U32 SubmissionsExecuted();
    bool ExecutionEnabled();

    void RequestRecording(const char* path);
    void RequestRecordingStop();

    static constexpr const char* EXECUTE_ENV = "DM2Q_GPU_EXECUTE";

    struct SavedContext
    {
        Types::U64 pageTable;
        Types::U64 startTimestampIova;
        Types::U64 endTimestampIova;
        Types::U32 lastTimestamp;
        Types::U32 valid;
    };

    static constexpr Types::U64 GPU_REGISTER_WORDS = 0x40000ull / 4ull;
    static constexpr Types::U64 GMU_REGISTER_WORDS = 0x28000ull / 4ull;
    static constexpr Types::U64 GMU_AO_REGISTER_WORDS = 0x10000ull / 4ull;
    static constexpr Types::U64 GMU_PDC_REGISTER_WORDS = 0x10000ull / 4ull;

    struct SavedState
    {
        Types::U64 queueTableIova;
        Types::U32 gmu2hostInterrupt;
        Types::U32 interruptMask;
        Types::U32 powerState;
        Types::U32 interruptAsserted;
        Types::U32 commandsHandled;
        Types::U32 acksPosted;
        Types::U32 submissionsRetired;
        Types::U32 memstoreWrites;
        Types::U32 issuedBuffers;
        Types::U32 translationFailures;
        Types::U32 queueFaults;
        Types::U32 reserved;
        SavedContext contexts[CONTEXT_SLOTS];
        Types::U32 gpuRegisters[GPU_REGISTER_WORDS];
        Types::U32 gmuRegisters[GMU_REGISTER_WORDS];
        Types::U32 gmuAoRegisters[GMU_AO_REGISTER_WORDS];
        Types::U32 gmuPdcRegisters[GMU_PDC_REGISTER_WORDS];
    };

    void SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
