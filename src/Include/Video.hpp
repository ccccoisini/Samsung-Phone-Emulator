#pragma once

#include "Irq.hpp"
#include "Types.hpp"

namespace Video
{
    static constexpr Types::U32 REGION_COUNT = 2u;
    static constexpr Types::U32 IRIS_REGION = 0u;
    static constexpr Types::U32 EVA_REGION = 1u;

    static constexpr Types::U64 VCODEC_BASE_OFFSET = 0x00000ull;
    static constexpr Types::U64 AON_MVP_NOC_RESET_OFFSET = 0x1F000ull;
    static constexpr Types::U64 CPU_BASE_OFFSET = 0xA0000ull;
    static constexpr Types::U64 WRAPPER_BASE_OFFSET = 0xB0000ull;
    static constexpr Types::U64 WRAPPER_TZ_BASE_OFFSET = 0xC0000ull;
    static constexpr Types::U64 AON_BASE_OFFSET = 0xE0000ull;

    static constexpr Types::U64 VCODEC_SS_IDLE_STATUS0 = VCODEC_BASE_OFFSET + 0x70ull;
    static constexpr Types::U32 VCODEC_SS_IDLE_STATUS_COUNT = 4u;
    static constexpr Types::U32 VCODEC_SS_IDLE_BIT = 0x400000u;

    static constexpr Types::U64 AON_WRAPPER_MVP_NOC_RESET_REQ = AON_MVP_NOC_RESET_OFFSET + 0x000ull;
    static constexpr Types::U64 AON_WRAPPER_MVP_NOC_RESET_ACK = AON_MVP_NOC_RESET_OFFSET + 0x004ull;
    static constexpr Types::U32 NOC_RESET_ACK_MASK = 0x3u;

    static constexpr Types::U64 EVA_CORE_IDLE_STATUS = VCODEC_BASE_OFFSET + 0x50ull;
    static constexpr Types::U32 EVA_CORE_IDLE_STATUS_COUNT = 1u;
    static constexpr Types::U32 EVA_NOC_RESET_ACK_MASK = 0x7u;
    static constexpr Types::U64 EVA_AON_NOC_LPI_CONTROL = AON_BASE_OFFSET + 0x008ull;
    static constexpr Types::U64 EVA_AON_NOC_LPI_STATUS = AON_BASE_OFFSET + 0x00Cull;

    static constexpr Types::U64 CPU_CS_A2HSOFTINTCLR = CPU_BASE_OFFSET + 0x01Cull;
    static constexpr Types::U64 CPU_CS_VCICMDARG0 = CPU_BASE_OFFSET + 0x024ull;
    static constexpr Types::U64 CPU_CS_VCICMDARG1 = CPU_BASE_OFFSET + 0x028ull;
    static constexpr Types::U64 CPU_CS_CTRL_INIT = CPU_BASE_OFFSET + 0x048ull;
    static constexpr Types::U64 CPU_CS_CTRL_STATUS = CPU_BASE_OFFSET + 0x04Cull;
    static constexpr Types::U64 CPU_CS_QTBL_INFO = CPU_BASE_OFFSET + 0x050ull;
    static constexpr Types::U64 CPU_CS_QTBL_ADDR = CPU_BASE_OFFSET + 0x054ull;
    static constexpr Types::U64 CPU_CS_VERSION_INFO = CPU_BASE_OFFSET + 0x058ull;
    static constexpr Types::U64 CPU_CS_SFR_ADDR = CPU_BASE_OFFSET + 0x05Cull;
    static constexpr Types::U64 CPU_CS_MMAP_ADDR = CPU_BASE_OFFSET + 0x060ull;
    static constexpr Types::U64 CPU_CS_UC_REGION_ADDR = CPU_BASE_OFFSET + 0x064ull;
    static constexpr Types::U64 CPU_CS_UC_REGION_SIZE = CPU_BASE_OFFSET + 0x068ull;
    static constexpr Types::U64 CPU_CS_H2XSOFTINTEN = CPU_BASE_OFFSET + 0x148ull;
    static constexpr Types::U64 CPU_IC_SOFTINT = CPU_BASE_OFFSET + 0x150ull;
    static constexpr Types::U64 CPU_CS_AHB_BRIDGE_SYNC_RESET = CPU_BASE_OFFSET + 0x160ull;
    static constexpr Types::U64 CPU_CS_AHB_BRIDGE_SYNC_RESET_STATUS = CPU_BASE_OFFSET + 0x164ull;
    static constexpr Types::U64 CPU_CS_X2RPMH = CPU_BASE_OFFSET + 0x168ull;

    static constexpr Types::U64 WRAPPER_INTR_STATUS = WRAPPER_BASE_OFFSET + 0x00Cull;
    static constexpr Types::U64 WRAPPER_INTR_MASK = WRAPPER_BASE_OFFSET + 0x010ull;
    static constexpr Types::U64 WRAPPER_DEBUG_BRIDGE_LPI_CONTROL = WRAPPER_BASE_OFFSET + 0x054ull;
    static constexpr Types::U64 WRAPPER_DEBUG_BRIDGE_LPI_STATUS = WRAPPER_BASE_OFFSET + 0x058ull;
    static constexpr Types::U64 WRAPPER_IRIS_CPU_NOC_LPI_CONTROL = WRAPPER_BASE_OFFSET + 0x05Cull;
    static constexpr Types::U64 WRAPPER_IRIS_CPU_NOC_LPI_STATUS = WRAPPER_BASE_OFFSET + 0x060ull;
    static constexpr Types::U64 WRAPPER_CORE_POWER_STATUS = WRAPPER_BASE_OFFSET + 0x080ull;
    static constexpr Types::U64 WRAPPER_CORE_CLOCK_CONFIG = WRAPPER_BASE_OFFSET + 0x088ull;
    static constexpr Types::U64 WRAPPER_CPU_CLOCK_CONFIG = WRAPPER_BASE_OFFSET + 0x2000ull;
    static constexpr Types::U64 WRAPPER_CPU_CGC_DIS = WRAPPER_BASE_OFFSET + 0x2010ull;
    static constexpr Types::U64 WRAPPER_CPU_STATUS = WRAPPER_BASE_OFFSET + 0x2014ull;

    static constexpr Types::U64 WRAPPER_TZ_CPU_CLOCK_CONFIG = WRAPPER_TZ_BASE_OFFSET + 0x000ull;
    static constexpr Types::U64 WRAPPER_TZ_CPU_STATUS = WRAPPER_TZ_BASE_OFFSET + 0x010ull;
    static constexpr Types::U64 WRAPPER_TZ_CTL_AXI_CLOCK_CONFIG = WRAPPER_TZ_BASE_OFFSET + 0x014ull;
    static constexpr Types::U64 WRAPPER_TZ_QNS4PDXFIFO_RESET = WRAPPER_TZ_BASE_OFFSET + 0x018ull;

    static constexpr Types::U64 AON_WRAPPER_MVP_NOC_LPI_CONTROL = AON_BASE_OFFSET + 0x000ull;
    static constexpr Types::U64 AON_WRAPPER_MVP_NOC_LPI_STATUS = AON_BASE_OFFSET + 0x004ull;

    static constexpr Types::U32 CTRL_STATUS_ERROR_MASK = 0xFEu;
    static constexpr Types::U32 CTRL_STATUS_BOOTED = 0x1u;
    static constexpr Types::U32 CTRL_STATUS_PC_READY = 0x100u;
    static constexpr Types::U32 CTRL_STATUS_IDLE = 0x40000000u;
    static constexpr Types::U32 CTRL_INIT_TRIGGER = 0x1u;

    static constexpr Types::U32 INTR_STATUS_A2H = 0x4u;
    static constexpr Types::U32 INTR_STATUS_A2HWD = 0x8u;
    static constexpr Types::U32 INTR_MASK_RESET_VALUE = 0x1F6u;
    static constexpr Types::U32 SOFTINT_H2A = 0x1u;
    static constexpr Types::U32 TZ_CPU_STATUS_WFI = 0x1u;
    static constexpr Types::U32 LPI_STATUS_MASK = 0x1u;

    static constexpr Types::U32 QUEUE_COUNT = 3u;
    static constexpr Types::U32 QUEUE_CMD = 0u;
    static constexpr Types::U32 QUEUE_MSG = 1u;
    static constexpr Types::U32 QUEUE_DBG = 2u;

    static constexpr Types::U32 QUEUE_TABLE_HEADER_BYTES = 288u;
    static constexpr Types::U32 QUEUE_HEADER_BYTES = 56u;
    static constexpr Types::U32 QUEUE_TABLE_BYTES = QUEUE_TABLE_HEADER_BYTES + QUEUE_HEADER_BYTES * QUEUE_COUNT;
    static constexpr Types::U32 QUEUE_PAYLOAD_BYTES = 819200u;

    static constexpr Types::U32 QTBL_WORD_QHDR0_OFFSET = 2u;
    static constexpr Types::U32 QTBL_WORD_QHDR_SIZE = 3u;
    static constexpr Types::U32 QTBL_WORD_NUM_Q = 4u;

    static constexpr Types::U32 QHDR_WORD_STATUS = 0u;
    static constexpr Types::U32 QHDR_WORD_START_ADDR = 1u;
    static constexpr Types::U32 QHDR_WORD_TYPE = 2u;
    static constexpr Types::U32 QHDR_WORD_Q_SIZE = 3u;
    static constexpr Types::U32 QHDR_WORD_RX_REQ = 8u;
    static constexpr Types::U32 QHDR_WORD_TX_REQ = 9u;
    static constexpr Types::U32 QHDR_WORD_READ_IDX = 12u;
    static constexpr Types::U32 QHDR_WORD_WRITE_IDX = 13u;

    static constexpr Types::U32 HFI_HEADER_WORDS = 8u;
    static constexpr Types::U32 HFI_PACKET_WORDS = 8u;
    static constexpr Types::U32 HFI_HEADER_WORD_SIZE = 0u;
    static constexpr Types::U32 HFI_HEADER_WORD_SESSION_ID = 1u;
    static constexpr Types::U32 HFI_HEADER_WORD_HEADER_ID = 2u;
    static constexpr Types::U32 HFI_HEADER_WORD_NUM_PACKETS = 7u;
    static constexpr Types::U32 HFI_PACKET_WORD_SIZE = 0u;
    static constexpr Types::U32 HFI_PACKET_WORD_TYPE = 1u;
    static constexpr Types::U32 HFI_PACKET_WORD_FLAGS = 2u;
    static constexpr Types::U32 HFI_PACKET_WORD_PACKET_ID = 5u;

    static constexpr Types::U32 HFI_CMD_INIT = 0x01000001u;
    static constexpr Types::U32 HFI_CMD_OPEN = 0x01000003u;
    static constexpr Types::U32 HFI_CMD_CLOSE = 0x01000004u;
    static constexpr Types::U32 HFI_CMD_START = 0x01000005u;
    static constexpr Types::U32 HFI_CMD_STOP = 0x01000006u;
    static constexpr Types::U32 HFI_CMD_RESUME = 0x01000008u;
    static constexpr Types::U32 HFI_CMD_PAUSE = 0x01000011u;
    static constexpr Types::U32 HFI_FW_FLAGS_SUCCESS = 0x1u;
    static constexpr const char* TRACE_ENV = "DM2Q_VIDEO_TRACE";
    static constexpr Types::U32 TRACE_WORDS = 80u;
    static constexpr Types::U32 MAX_PACKET_WORDS = 64u;
    static constexpr Types::U64 DEVICE_PAGE_BYTES = 4096u;

    static constexpr Types::U32 REPLY_WORDS = HFI_HEADER_WORDS + HFI_PACKET_WORDS;
    static constexpr Types::U32 MAX_PACKETS_PER_HEADER = 64u;

    static constexpr Types::U32 NON_SECURE_STREAM_ID = 0x1940u;
    static constexpr Types::U32 NON_SECURE_PIXEL_STREAM_ID = 0x1947u;
    static constexpr Types::U32 EVA_NON_SECURE_STREAM_ID = 0x1920u;

    static constexpr Types::U32 EVA_PACKET_WORD_SIZE = 0u;
    static constexpr Types::U32 EVA_PACKET_WORD_TYPE = 1u;
    static constexpr Types::U32 EVA_PACKET_WORD_SESSION_ID = 2u;
    static constexpr Types::U32 EVA_PACKET_MIN_WORDS = 2u;

    static constexpr Types::U32 EVA_CMD_SYS_INIT = 0x10001u;
    static constexpr Types::U32 EVA_CMD_SESSION_INIT = 0x10007u;
    static constexpr Types::U32 EVA_CMD_SESSION_END = 0x10008u;
    static constexpr Types::U32 EVA_CMD_SESSION_ABORT = 0x1000Au;

    static constexpr Types::U32 EVA_MSG_SYS_INIT_DONE = 0x20001u;
    static constexpr Types::U32 EVA_MSG_SESSION_INIT_DONE = 0x20006u;
    static constexpr Types::U32 EVA_MSG_SESSION_END_DONE = 0x20007u;
    static constexpr Types::U32 EVA_MSG_SESSION_ABORT_DONE = 0x2000Cu;

    static constexpr Types::U32 EVA_SYS_INIT_DONE_WORDS = 5u;
    static constexpr Types::U32 EVA_SESSION_INIT_DONE_WORDS = 6u;
    static constexpr Types::U32 EVA_SESSION_DONE_WORDS = 4u;

    Types::Status RegisterAll();
    void Shutdown();

    bool IsRegistered();
    void Poll();
    void StartWorker(void (*notifier)());
    void StopWorker();

    Types::U32 RegionCount();
    const char* RegionName(Types::U32 index);
    bool RegionExtent(Types::U32 index, Types::GuestPhys& base, Types::U64& size);

    Irq::Line InterruptLine();

    bool InterruptAsserted();
    bool FirmwareBooted();
    bool DoorbellEnabled();

    Types::U64 QueueTableAddress();
    Types::U64 UcRegionAddress();
    Types::U32 UcRegionSize();
    Types::U64 SfrAddress();

    Types::U32 CommandHeadersSeen();
    Types::U32 SystemInitAcks();
    Types::U32 SessionAcks();
    Types::U32 MessagesPosted();
    Types::U32 MessagesDropped();
    Types::U32 UnreachableAccesses();
    Types::U32 TranslatedAccesses();

    Irq::Line EvaInterruptLine();
    bool EvaInterruptAsserted();
    bool EvaFirmwareBooted();
    Types::U64 EvaQueueTableAddress();
    Types::U32 EvaSystemInitAcks();
    Types::U32 EvaSessionAcks();
    Types::U32 EvaMessagesPosted();

    static constexpr Types::U32 SNAPSHOT_REGISTER_WORDS = 0xF0000u / 4u;

    struct EngineState
    {
        Types::U64 queueTableAddress;
        Types::U64 ucRegionAddress;
        Types::U64 sfrAddress;
        Types::U32 ucRegionSize;
        Types::U32 interruptAsserted;
        Types::U32 firmwareBooted;
        Types::U32 doorbellEnabled;
        Types::U32 commandHeadersSeen;
        Types::U32 systemInitAcks;
        Types::U32 sessionAcks;
        Types::U32 messagesPosted;
        Types::U32 messagesDropped;
        Types::U32 unreachableAccesses;
        Types::U32 replyHeaderId;
        Types::U32 translatedAccesses;
        Types::U32 registerFile[SNAPSHOT_REGISTER_WORDS];
    };

    struct SavedState
    {
        EngineState iris;
        EngineState eva;
    };

    void SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
