#include "Camera.hpp"

#include "Clock.hpp"
#include "Gic.hpp"
#include "Irq.hpp"
#include "Log.hpp"
#include "Memory.hpp"
#include "Mmio.hpp"
#include "Smmu.hpp"

#include <algorithm>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>

namespace
{
    constexpr Types::U32 STATE_VERSION = 1;
    constexpr Types::U32 NO_INTERRUPT = 0;

    constexpr Types::U32 CDM_HW_VERSION = 0x00;
    constexpr Types::U32 CDM_RST_CMD = 0x10;
    constexpr Types::U32 CDM_IRQ_CONTEXT_STATUS = 0x2C;
    constexpr Types::U32 CDM_IRQ_CLEAR_CMD = 0x38;
    constexpr Types::U32 CDM_FIFO_STRIDE = 0x100;
    constexpr Types::U32 CDM_FIFO_COUNT = 4;
    constexpr Types::U32 CDM_IRQ_CLEAR = 0x34;
    constexpr Types::U32 CDM_IRQ_STATUS = 0x44;
    constexpr Types::U32 CDM_IRQ_RESET_DONE = 1u << 0;
    constexpr Types::U32 CDM_IRQ_INLINE = 1u << 1;
    constexpr Types::U32 CDM_ALL_CONTEXTS = 0xFu;
    constexpr Types::U32 CDM_BL_FIFO_BASE = 0x50;
    constexpr Types::U32 CDM_BL_FIFO_LEN = 0x54;
    constexpr Types::U32 CDM_BL_FIFO_STORE = 0x58;
    constexpr Types::U32 CDM_USR_DATA = 0x80;
    constexpr Types::U32 CDM_BL_LENGTH_MASK = 0xFFFFF;
    constexpr Types::U32 CDM_STREAM_IDS[] = { 0x800, 0x1860, 0x1800, 0x18A0 };
    constexpr Types::U32 CDM_OFFSET_MASK = 0xFFFFFF;
    constexpr Types::GuestPhys CDM_REGISTER_WINDOW = 0x0AC62000ull;
    constexpr Types::U32 CDM_MAX_DEPTH = 4;
    constexpr Types::U32 CDM_MAX_BUFFER_BYTES = 0x100000;
    constexpr Types::U32 CDM_OP_REG_CONT = 0x3;
    constexpr Types::U32 CDM_OP_REG_RANDOM = 0x4;
    constexpr Types::U32 CDM_OP_BUFF_INDIRECT = 0x5;
    constexpr Types::U32 CDM_OP_GEN_IRQ = 0x6;
    constexpr Types::U32 CDM_OP_CHANGE_BASE = 0x8;
    constexpr Types::U32 CDM_HEADER_WORDS[] = { 0, 3, 0, 2, 1, 2, 2, 3, 1, 1, 3, 3, 3, 3, 3 };
    constexpr Types::U32 CDM_OPCODE_COUNT = sizeof(CDM_HEADER_WORDS) / sizeof(CDM_HEADER_WORDS[0]);
    constexpr Types::U32 CDM_LOGGED_FAULTS = 16;

    constexpr Types::U32 CSID_RESET_CMD = 0x10;
    constexpr Types::U32 CSID_RUP_AUP_CMD = 0x18;
    constexpr Types::U32 CSID_TOP_IRQ_STATUS = 0x7C;
    constexpr Types::U32 CSID_TOP_IRQ_MASK = 0x80;
    constexpr Types::U32 CSID_TOP_IRQ_SET = 0x88;
    constexpr Types::U32 CSID_TOP_RESET_DONE = 1u << 0;
    constexpr Types::U32 CSID_TOP_BUF_DONE = 1u << 13;
    constexpr Types::U32 CSID_BUF_DONE_STATUS = 0x8C;
    constexpr Types::U32 CSID_BUF_DONE_MASK = 0x90;
    constexpr Types::U32 CSID_IRQ_MASKS[] = { 0x80, 0x90, 0xA0, 0xB0, 0xD0, 0xF0, 0x100, 0x110, 0x120, 0x130 };
    constexpr Types::U32 CSID_PATH_ENABLE = 1u << 31;
    constexpr Types::U32 CSID_PATH_EOF = 1u << 3;
    constexpr Types::U32 CSID_PATH_SOF = 1u << 4;
    constexpr Types::U32 CSID_PATH_EPOCH0 = 1u << 21;
    constexpr Types::U32 CSID_PATH_RUP_DONE = 1u << 23;

    struct CsidPath
    {
        Types::U32 config;
        Types::U32 status;
        Types::U32 topBit;
        Types::U32 rupBit;
        Types::U32 timestamps;
    };

    constexpr CsidPath CSID_PATHS[] = {
        { 0x300, 0xAC, 0x10, 0x1, 0x38C },
        { 0xB00, 0xCC, 0x40, 0x4, 0xB8C },
        { 0x500, 0xEC, 0x100, 0x10, 0x588 },
        { 0x600, 0xFC, 0x200, 0x20, 0x688 },
        { 0x700, 0x10C, 0x400, 0x40, 0x788 },
    };

    constexpr Types::U32 CSID_TIMESTAMP_EOF = 0x10;

    constexpr Types::U64 FRAME_PERIOD_NANOS = 33333333ull;
    constexpr Types::U64 FRAME_EPOCH_NANOS = 10000000ull;
    constexpr Types::U64 FRAME_EOF_NANOS = 30000000ull;
    constexpr Types::U64 FRAME_UPDATE_LEAD_NANOS = 1000000ull;

    constexpr Types::U32 IFE_TOP_IRQ_CLEAR_0 = 0x3C;
    constexpr Types::U32 IFE_TOP_IRQ_CLEAR_1 = 0x40;
    constexpr Types::U32 IFE_TOP_IRQ_MASK_0 = 0x34;
    constexpr Types::U32 IFE_TOP_IRQ_STATUS_0 = 0x44;
    constexpr Types::U32 IFE_TOP_IRQ_STATUS_1 = 0x48;
    constexpr Types::U32 IFE_TOP_BUS_WRITE = 1u << 1;
    constexpr Types::U32 IFE_BUS_IRQ_MASK_0 = 0xC18;
    constexpr Types::U32 IFE_BUS_IRQ_CLEAR_0 = 0xC20;
    constexpr Types::U32 IFE_BUS_IRQ_CLEAR_1 = 0xC24;
    constexpr Types::U32 IFE_BUS_IRQ_STATUS_0 = 0xC28;
    constexpr Types::U32 IFE_BUS_IRQ_STATUS_1 = 0xC2C;
    constexpr Types::U32 IFE_BUS_COMP_DONE = 0x7FFFu;
    constexpr Types::U32 IFE_WM_BASE = 0xE00;
    constexpr Types::U32 IFE_WM_STRIDE = 0x100;
    constexpr Types::U32 IFE_WM_COUNT = 27;
    constexpr Types::U32 IFE_WM_ENABLE = 1u << 0;
    constexpr Types::U32 IFE_WM_IMAGE_ADDRESS = 0x04;
    constexpr Types::U32 IFE_WM_ADDRESS_STATUS = 0x74;

    constexpr Types::U32 ICP_CSR_FW_VERSION = 0x24;
    constexpr Types::U32 ICP_CSR_INIT_REQUEST = 0x28;
    constexpr Types::U32 ICP_CSR_INIT_RESPONSE = 0x2C;
    constexpr Types::U32 ICP_CSR_QTBL_PTR = 0x38;
    constexpr Types::U32 ICP_FIRMWARE_VERSION = 0x02000000u;
    constexpr Types::U32 ICP_INIT_SUCCESS = 1;
    constexpr Types::U32 ICP_CIRQ_CLEAR = 0x4;
    constexpr Types::U32 ICP_CIRQ_STATUS = 0xC;
    constexpr Types::U32 ICP_CIRQ_CMD = 0x10;
    constexpr Types::U32 ICP_CIRQ_HOST_DOORBELL = 0x124;
    constexpr Types::U32 ICP_CIRQ_CLEAR_CMD = 1u << 1;
    constexpr Types::U32 ICP_IRQ_TO_HOST = 1u << 2;
    constexpr Types::U32 ICP_STREAM_ID = 0x1800;
    constexpr Types::U64 IOVA_PAGE_BYTES = 0x1000;

    constexpr Types::U32 QTBL_HEADER_BYTES = 24;
    constexpr Types::U32 QUEUE_HEADER_BYTES = 956;
    constexpr Types::U32 QUEUE_FIELD_START = 1;
    constexpr Types::U32 QUEUE_FIELD_SIZE = 3;
    constexpr Types::U32 QUEUE_FIELD_READ = 12;
    constexpr Types::U32 QUEUE_FIELD_WRITE = 13;
    constexpr Types::U32 QUEUE_COMMAND = 0;
    constexpr Types::U32 QUEUE_MESSAGE = 1;
    constexpr Types::U32 MAX_PACKET_WORDS = 1024;

    constexpr Types::U32 HFI_CMD_SYS_INIT = 0x10001;
    constexpr Types::U32 HFI_CMD_SYS_PC_PREP = 0x10002;
    constexpr Types::U32 HFI_CMD_SYS_PING = 0x10005;
    constexpr Types::U32 HFI_MSG_SYS_INIT_DONE = 0x20001;
    constexpr Types::U32 HFI_MSG_SYS_PC_PREP_DONE = 0x20002;
    constexpr Types::U32 HFI_MSG_SYS_PING_ACK = 0x20006;
    constexpr Types::U32 HFI_CMD_IPEBPS_CREATE_HANDLE = 0x1010008;
    constexpr Types::U32 HFI_CMD_IPEBPS_ASYNC_DIRECT = 0x101000A;
    constexpr Types::U32 HFI_CMD_IPEBPS_ASYNC_INDIRECT = 0x101000E;
    constexpr Types::U32 HFI_COMMAND_TO_MESSAGE = 0x10000;
    constexpr Types::U32 HFI_CREATE_HANDLE_ACK_BYTES = 24;
    constexpr Types::U32 HFI_ASYNC_ACK_BYTES = 48;
    constexpr Types::U32 HFI_OPCODE_IPE_CONFIG_IO = 5;
    constexpr Types::U32 HFI_IPE_SCRATCH_BYTES = 0x400000;

    constexpr Types::U32 CCI_RESET_CMD = 0x004;
    constexpr Types::U32 CCI_QUEUE_START = 0x008;
    constexpr Types::U32 CCI_READ_DATA = 0x118;
    constexpr Types::U32 CCI_READ_BUF_LEVEL = 0x11C;
    constexpr Types::U32 CCI_MASTER_READ_STRIDE = 0x100;
    constexpr Types::U32 CCI_CUR_WORD_CNT = 0x304;
    constexpr Types::U32 CCI_LOAD_DATA = 0x310;
    constexpr Types::U32 CCI_MASTER_STRIDE = 0x200;
    constexpr Types::U32 CCI_QUEUE_STRIDE = 0x100;
    constexpr Types::U32 CCI_IRQ_CLEAR_0 = 0xC08;
    constexpr Types::U32 CCI_IRQ_STATUS_0 = 0xC0C;
    constexpr Types::U32 CCI_IRQ_CLEAR_1 = 0xC14;
    constexpr Types::U32 CCI_IRQ_STATUS_1 = 0xC18;
    constexpr Types::U32 CCI_RESET_DONE = 1u << 24;
    constexpr Types::U32 CCI_MASTERS = 2;
    constexpr Types::U32 CCI_QUEUES = 2;
    constexpr Types::U32 CCI_READ_DONE[CCI_MASTERS] = { 0x1u, 0x1000u };
    constexpr Types::U32 CCI_QUEUE_REPORT[CCI_MASTERS][CCI_QUEUES] = { { 0x10u, 0x100u }, { 0x10000u, 0x100000u } };
    constexpr Types::U32 CCI_OP_SET_PARAM = 1;
    constexpr Types::U32 CCI_OP_REPORT = 8;
    constexpr Types::U32 CCI_OP_WRITE = 9;
    constexpr Types::U32 CCI_OP_READ = 10;
    constexpr Types::U32 CCI_OP_WRITE_DISABLE_P = 11;
    constexpr Types::U32 CCI_OP_READ_DISABLE_P = 12;
    constexpr Types::U32 CCI_OP_WRITE_CMD2 = 13;
    constexpr Types::U32 CCI_OP_WRITE_CMD3 = 14;
    constexpr Types::U32 CCI_SEQUENTIAL_WRITE = 0xF;
    constexpr Types::U32 CCI_SEQUENTIAL_BYTES = 11;
    constexpr Types::U32 CCI_ADDRESS_BYTES = 2;
    constexpr Types::U32 CCI_SLAVE_BYTES = 0x10000;
    constexpr Types::U32 CCI_MAX_READ_BYTES = 0x10000;
    constexpr Types::U32 CCI_LOGGED_TRANSFERS = 64;

    enum class Kind : Types::U32
    {
        Generic,
        Cdm,
        IcpCsr,
        IcpCirq,
        Cci,
        Csid,
        Ife
    };

    struct BlockSpec
    {
        const char* name;
        Types::GuestPhys base;
        Types::U64 size;
        Kind kind;
        Types::U32 interrupt;
    };

    const BlockSpec BLOCKS[] = {
        { "cam_icp_csr", 0x0AC01000ull, 0x400, Kind::IcpCsr, NO_INTERRUPT },
        { "cam_icp_cirq", 0x0AC01800ull, 0x400, Kind::IcpCirq, 463 },
        { "cam_icp_wd0", 0x0AC04000ull, 0x1000, Kind::Generic, NO_INTERRUPT },
        { "cam_cci0", 0x0AC15000ull, 0x1000, Kind::Cci, 426 },
        { "cam_cci1", 0x0AC16000ull, 0x1000, Kind::Cci, 427 },
        { "cam_cci2", 0x0AC17000ull, 0x1000, Kind::Cci, 428 },
        { "cam_rt_cdm0", 0x0AC25000ull, 0x400, Kind::Cdm, 456 },
        { "cam_rt_cdm1", 0x0AC26000ull, 0x400, Kind::Cdm, 663 },
        { "cam_rt_cdm2", 0x0AC27000ull, 0x400, Kind::Cdm, 701 },
        { "cam_rt_cdm3", 0x0AC28000ull, 0x400, Kind::Cdm, 348 },
        { "cam_rt_cdm4", 0x0AC29000ull, 0x400, Kind::Cdm, 349 },
        { "cam_jpeg_enc0", 0x0AC2A000ull, 0x1000, Kind::Generic, NO_INTERRUPT },
        { "cam_jpeg_dma0", 0x0AC2B000ull, 0x1000, Kind::Generic, NO_INTERRUPT },
        { "cam_bps", 0x0AC2C000ull, 0xB000, Kind::Generic, NO_INTERRUPT },
        { "cam_ipe0", 0x0AC42000ull, 0x18000, Kind::Generic, NO_INTERRUPT },
        { "cam_ife0", 0x0AC62000ull, 0xF000, Kind::Ife, 602 },
        { "cam_ife1", 0x0AC71000ull, 0xF000, Kind::Ife, 604 },
        { "cam_ife2", 0x0AC80000ull, 0xF000, Kind::Ife, 688 },
        { "cam_sfe0", 0x0AC9E000ull, 0x8000, Kind::Generic, NO_INTERRUPT },
        { "cam_sfe1", 0x0ACA6000ull, 0x8000, Kind::Generic, NO_INTERRUPT },
        { "cam_csid_top", 0x0ACB6000ull, 0x1000, Kind::Generic, NO_INTERRUPT },
        { "cam_csid0", 0x0ACB7000ull, 0xD00, Kind::Csid, 601 },
        { "cam_csid1", 0x0ACB9000ull, 0xD00, Kind::Csid, 603 },
        { "cam_csid2", 0x0ACBB000ull, 0xD00, Kind::Csid, 431 },
        { "cam_ife_lite0", 0x0ACCA000ull, 0x2800, Kind::Generic, NO_INTERRUPT },
        { "cam_ife_lite1", 0x0ACCE000ull, 0x2800, Kind::Generic, NO_INTERRUPT },
        { "cam_csiphy0", 0x0ACE4000ull, 0x2000, Kind::Generic, NO_INTERRUPT },
        { "cam_csiphy1", 0x0ACE6000ull, 0x2000, Kind::Generic, NO_INTERRUPT },
        { "cam_csiphy2", 0x0ACE8000ull, 0x2000, Kind::Generic, NO_INTERRUPT },
        { "cam_csiphy3", 0x0ACEA000ull, 0x2000, Kind::Generic, NO_INTERRUPT },
        { "cam_csiphy4", 0x0ACEC000ull, 0x2000, Kind::Generic, NO_INTERRUPT },
        { "cam_csiphy5", 0x0ACEE000ull, 0x2000, Kind::Generic, NO_INTERRUPT },
        { "cam_csiphy6", 0x0ACF0000ull, 0x2000, Kind::Generic, NO_INTERRUPT },
        { "cam_csiphy7", 0x0ACF2000ull, 0x2000, Kind::Generic, NO_INTERRUPT },
        { "cam_tpg13", 0x0ACF6000ull, 0x400, Kind::Generic, NO_INTERRUPT },
        { "cam_tpg14", 0x0ACF7000ull, 0x400, Kind::Generic, NO_INTERRUPT },
        { "cam_tpg15", 0x0ACF8000ull, 0x400, Kind::Generic, NO_INTERRUPT },
    };

    constexpr Types::U32 BLOCK_COUNT = sizeof(BLOCKS) / sizeof(BLOCKS[0]);

    struct CciSlave
    {
        Types::U32 address;
        std::vector<Types::U8> memory;
    };

    struct CciState
    {
        Types::U32 index;
        std::deque<Types::U32> queues[CCI_MASTERS][CCI_QUEUES];
        std::deque<Types::U32> readFifo[CCI_MASTERS];
        std::map<Types::U32, CciSlave> slaves;
        Types::U32 logged;
    };

    struct CdmEvent
    {
        Types::U32 fifo;
        Types::U32 userData;
    };

    struct Block
    {
        const BlockSpec* spec;
        std::vector<Types::U32> registers;
        Irq::Line line;
        CciState cci;
        std::deque<CdmEvent> cdmEvents;
        Types::U32 cdmBase;
        Types::U32 rupPending;
        Types::U32 framePhase;
        Types::U64 frameDue;
        Types::U64 frames;
    };

    std::recursive_mutex gLock;
    std::vector<Block>* gBlocks = nullptr;
    Types::U32 gFirmwareHandles = 0;

    Types::U32& Word(Block& block, Types::U64 offset)
    {
        return block.registers[static_cast<size_t>(offset / 4)];
    }

    void Raise(Block& block)
    {
        if (block.line != Irq::INVALID_LINE) Irq::Pulse(block.line);
    }

    void Seed(Block& block)
    {
        std::fill(block.registers.begin(), block.registers.end(), 0u);

        if (block.spec->kind == Kind::Cdm) Word(block, CDM_HW_VERSION) = Camera::CDM_HW_VERSION_2_1;
        if (block.spec->kind == Kind::IcpCsr) Word(block, ICP_CSR_FW_VERSION) = ICP_FIRMWARE_VERSION;
    }

    Block* FindBlock(Kind kind)
    {
        for (Block& block : *gBlocks)
        {
            if (block.spec->kind == kind) return &block;
        }

        return nullptr;
    }

    bool AccessStream(Types::U32 streamId, Types::U64 iova, void* buffer, Types::U64 bytes, bool write)
    {
        Types::U8* cursor = static_cast<Types::U8*>(buffer);

        while (bytes)
        {
            const Types::U64 chunk = std::min(bytes, IOVA_PAGE_BYTES - (iova & (IOVA_PAGE_BYTES - 1)));
            Types::GuestPhys physical = 0;

            if (Smmu::TranslateStream(streamId, iova, physical) != Smmu::Mapping::Translated) return false;

            const Types::Status status = write ? Memory::WriteBlock(physical, cursor, chunk) : Memory::ReadBlock(physical, cursor, chunk);

            if (!Types::IsOk(status)) return false;

            iova += chunk;
            cursor += chunk;
            bytes -= chunk;
        }

        return true;
    }

    bool AccessIova(Types::U64 iova, void* buffer, Types::U64 bytes, bool write)
    {
        return AccessStream(ICP_STREAM_ID, iova, buffer, bytes, write);
    }

    Types::U64 QueueField(Types::U64 qtbl, Types::U32 queue, Types::U32 field)
    {
        return qtbl + QTBL_HEADER_BYTES + Types::U64(queue) * QUEUE_HEADER_BYTES + 60 + Types::U64(field) * 64;
    }

    bool ReadQueueField(Types::U64 qtbl, Types::U32 queue, Types::U32 field, Types::U32& value)
    {
        return AccessIova(QueueField(qtbl, queue, field), &value, sizeof(value), false);
    }

    bool WriteQueueField(Types::U64 qtbl, Types::U32 queue, Types::U32 field, Types::U32 value)
    {
        return AccessIova(QueueField(qtbl, queue, field), &value, sizeof(value), true);
    }

    bool RingAccess(Types::U32 start, Types::U32 sizeWords, Types::U32 index, Types::U32* words, Types::U32 count, bool write)
    {
        for (Types::U32 word = 0; word < count; ++word)
        {
            const Types::U64 address = Types::U64(start) + Types::U64((index + word) % sizeWords) * 4;

            if (!AccessIova(address, &words[word], 4, write)) return false;
        }

        return true;
    }

    bool PostMessage(Types::U64 qtbl, const Types::U32* words, Types::U32 count)
    {
        Types::U32 start = 0;
        Types::U32 sizeWords = 0;
        Types::U32 writeIndex = 0;
        std::vector<Types::U32> copy(words, words + count);

        if (!ReadQueueField(qtbl, QUEUE_MESSAGE, QUEUE_FIELD_START, start) || !ReadQueueField(qtbl, QUEUE_MESSAGE, QUEUE_FIELD_SIZE, sizeWords)) return false;
        if (!ReadQueueField(qtbl, QUEUE_MESSAGE, QUEUE_FIELD_WRITE, writeIndex) || sizeWords == 0) return false;
        if (!RingAccess(start, sizeWords, writeIndex, copy.data(), count, true)) return false;

        return WriteQueueField(qtbl, QUEUE_MESSAGE, QUEUE_FIELD_WRITE, (writeIndex + count) % sizeWords);
    }

    Types::U32 Reply(const Types::U32* command, Types::U32* reply)
    {
        switch (command[1])
        {
            case HFI_CMD_SYS_INIT:
                reply[0] = 20;
                reply[1] = HFI_MSG_SYS_INIT_DONE;
                reply[2] = 0;
                reply[3] = 0;
                reply[4] = 0;
                return 5;
            case HFI_CMD_SYS_PC_PREP:
                reply[0] = 12;
                reply[1] = HFI_MSG_SYS_PC_PREP_DONE;
                reply[2] = 0;
                return 3;
            case HFI_CMD_SYS_PING:
                reply[0] = 16;
                reply[1] = HFI_MSG_SYS_PING_ACK;
                reply[2] = command[2];
                reply[3] = command[3];
                return 4;
            case HFI_CMD_IPEBPS_CREATE_HANDLE:
                reply[0] = HFI_CREATE_HANDLE_ACK_BYTES;
                reply[1] = command[1] + HFI_COMMAND_TO_MESSAGE;
                reply[2] = 0;
                reply[3] = ++gFirmwareHandles;
                reply[4] = command[3];
                reply[5] = command[4];
                return HFI_CREATE_HANDLE_ACK_BYTES / 4;
            case HFI_CMD_IPEBPS_ASYNC_DIRECT:
            case HFI_CMD_IPEBPS_ASYNC_INDIRECT:
                reply[0] = HFI_ASYNC_ACK_BYTES;
                reply[1] = command[1] + HFI_COMMAND_TO_MESSAGE;
                reply[2] = command[2];
                reply[3] = command[3];
                reply[4] = command[4];
                reply[5] = command[5];
                reply[6] = command[6];
                reply[7] = 0;
                reply[8] = 0;
                reply[9] = command[2] == HFI_OPCODE_IPE_CONFIG_IO ? HFI_IPE_SCRATCH_BYTES : 0;
                reply[10] = 0;
                reply[11] = 0;
                return HFI_ASYNC_ACK_BYTES / 4;
        }

        return 0;
    }

    void IcpDoorbell()
    {
        Block* csr = FindBlock(Kind::IcpCsr);
        Block* cirq = FindBlock(Kind::IcpCirq);

        if (!csr || !cirq || Word(*csr, ICP_CSR_INIT_RESPONSE) != ICP_INIT_SUCCESS) return;

        const Types::U64 qtbl = Word(*csr, ICP_CSR_QTBL_PTR);
        Types::U32 start = 0;
        Types::U32 sizeWords = 0;
        Types::U32 readIndex = 0;
        Types::U32 writeIndex = 0;

        if (!ReadQueueField(qtbl, QUEUE_COMMAND, QUEUE_FIELD_START, start) || !ReadQueueField(qtbl, QUEUE_COMMAND, QUEUE_FIELD_SIZE, sizeWords)) return;
        if (!ReadQueueField(qtbl, QUEUE_COMMAND, QUEUE_FIELD_READ, readIndex) || !ReadQueueField(qtbl, QUEUE_COMMAND, QUEUE_FIELD_WRITE, writeIndex)) return;
        if (sizeWords == 0) return;

        bool replied = false;

        while (readIndex != writeIndex)
        {
            Types::U32 command[MAX_PACKET_WORDS] = {};

            if (!RingAccess(start, sizeWords, readIndex, command, 2, false)) break;

            const Types::U32 words = (command[0] + 3) / 4;

            if (words < 2 || words > MAX_PACKET_WORDS || !RingAccess(start, sizeWords, readIndex, command, words, false)) break;

            readIndex = (readIndex + words) % sizeWords;

            Types::U32 reply[MAX_PACKET_WORDS] = {};
            const Types::U32 replyWords = Reply(command, reply);

            if (replyWords == 0)
            {
                LOG_INFO(Log::Category::Device, "camera: icp command 0x%x (%u bytes) is not answered: %08x %08x %08x %08x %08x %08x",
                         command[1], command[0], command[2], command[3], command[4], command[5], command[6], command[7]);
                continue;
            }

            if (PostMessage(qtbl, reply, replyWords)) replied = true;
        }

        WriteQueueField(qtbl, QUEUE_COMMAND, QUEUE_FIELD_READ, readIndex);

        if (!replied) return;

        Word(*cirq, ICP_CIRQ_STATUS) |= ICP_IRQ_TO_HOST;
        Raise(*cirq);
    }

    void IcpCsrWrite(Block& block, Types::U64 offset, Types::U32 value)
    {
        if (offset == ICP_CSR_FW_VERSION || offset == ICP_CSR_INIT_RESPONSE) return;

        Word(block, offset) = value;

        if (offset == ICP_CSR_INIT_REQUEST && value != 0)
        {
            Word(block, ICP_CSR_INIT_RESPONSE) = ICP_INIT_SUCCESS;
            LOG_INFO(Log::Category::Device, "camera: icp firmware initialised, queue table at 0x%x", Word(block, ICP_CSR_QTBL_PTR));
        }
    }

    CciSlave& SlaveFor(Block& block, Types::U32 master, Types::U32 sid)
    {
        CciSlave& slave = block.cci.slaves[(master << 8) | sid];

        if (slave.memory.empty()) slave.memory.assign(CCI_SLAVE_BYTES, 0);

        return slave;
    }

    void LogTransfer(Block& block, const char* kind, Types::U32 master, Types::U32 sid, Types::U32 address, Types::U32 length)
    {
        if (block.cci.logged >= CCI_LOGGED_TRANSFERS) return;

        ++block.cci.logged;
        LOG_INFO(Log::Category::Device, "camera: cci%u m%u sid 0x%02x %s 0x%04x x%u", block.cci.index, master, sid, kind, address, length);
    }

    void CciWriteBytes(Block& block, Types::U32 master, Types::U32 sid, const Types::U8* bytes, Types::U32 count, bool setPointerOnly)
    {
        CciSlave& slave = SlaveFor(block, master, sid);

        if (count < CCI_ADDRESS_BYTES)
        {
            if (count == 1) slave.address = bytes[0];
            return;
        }

        slave.address = (Types::U32(bytes[0]) << 8) | bytes[1];

        if (setPointerOnly)
        {
            LogTransfer(block, "select", master, sid, slave.address, 0);
            return;
        }

        LogTransfer(block, "write", master, sid, slave.address, count - CCI_ADDRESS_BYTES);

        for (Types::U32 index = CCI_ADDRESS_BYTES; index < count; ++index)
        {
            slave.memory[slave.address % CCI_SLAVE_BYTES] = bytes[index];
            slave.address = (slave.address + 1) % CCI_SLAVE_BYTES;
        }
    }

    void CciRead(Block& block, Types::U32 master, Types::U32 sid, Types::U32 count)
    {
        CciSlave& slave = SlaveFor(block, master, sid);
        std::vector<Types::U8> bytes;

        if (count > CCI_MAX_READ_BYTES) count = CCI_MAX_READ_BYTES;

        LogTransfer(block, "read", master, sid, slave.address, count);
        bytes.push_back(static_cast<Types::U8>(sid << 1));

        for (Types::U32 index = 0; index < count; ++index)
        {
            bytes.push_back(slave.memory[slave.address % CCI_SLAVE_BYTES]);
            slave.address = (slave.address + 1) % CCI_SLAVE_BYTES;
        }

        const Types::U32 words = count / 4 + 1;

        bytes.resize(words * 4, 0);

        for (Types::U32 word = 0; word < words; ++word)
        {
            Types::U32 value = 0;

            std::memcpy(&value, bytes.data() + word * 4, 4);
            block.cci.readFifo[master].push_back(value);
        }

        Word(block, CCI_IRQ_STATUS_0) |= CCI_READ_DONE[master];
    }

    void CciExecute(Block& block, Types::U32 master, Types::U32 queue)
    {
        std::deque<Types::U32>& words = block.cci.queues[master][queue];
        Types::U32 sid = 0;

        while (!words.empty())
        {
            const Types::U32 command = words.front();
            const Types::U32 opcode = command & 0xF;

            words.pop_front();

            if (opcode == CCI_OP_SET_PARAM)
            {
                sid = (command >> 4) & 0x7F;
                continue;
            }

            if (opcode == CCI_OP_REPORT)
            {
                Word(block, CCI_IRQ_STATUS_0) |= CCI_QUEUE_REPORT[master][queue];
                continue;
            }

            if (opcode == CCI_OP_READ || opcode == CCI_OP_READ_DISABLE_P)
            {
                CciRead(block, master, sid, command >> 4);
                continue;
            }

            if (opcode != CCI_OP_WRITE && opcode != CCI_OP_WRITE_DISABLE_P && opcode != CCI_OP_WRITE_CMD2 && opcode != CCI_OP_WRITE_CMD3) continue;

            Types::U32 count = (command >> 4) & 0xF;

            if (count == CCI_SEQUENTIAL_WRITE) count = CCI_SEQUENTIAL_BYTES;

            std::vector<Types::U8> bytes;

            for (Types::U32 index = 1; index < 4 && bytes.size() < count; ++index) bytes.push_back(static_cast<Types::U8>(command >> (index * 8)));

            while (bytes.size() < count && !words.empty())
            {
                const Types::U32 data = words.front();

                words.pop_front();

                for (Types::U32 index = 0; index < 4 && bytes.size() < count; ++index) bytes.push_back(static_cast<Types::U8>(data >> (index * 8)));
            }

            CciWriteBytes(block, master, sid, bytes.data(), static_cast<Types::U32>(bytes.size()), opcode == CCI_OP_WRITE_DISABLE_P);
        }
    }

    bool CciQueueOffset(Types::U64 offset, Types::U32 base, Types::U32& master, Types::U32& queue)
    {
        for (master = 0; master < CCI_MASTERS; ++master)
        {
            for (queue = 0; queue < CCI_QUEUES; ++queue)
            {
                if (offset == base + master * CCI_MASTER_STRIDE + queue * CCI_QUEUE_STRIDE) return true;
            }
        }

        return false;
    }

    bool CciRegisterRead(Block& block, Types::U64 offset, Types::U32& value)
    {
        Types::U32 master = 0;
        Types::U32 queue = 0;

        for (master = 0; master < CCI_MASTERS; ++master)
        {
            std::deque<Types::U32>& fifo = block.cci.readFifo[master];

            if (offset == CCI_READ_BUF_LEVEL + master * CCI_MASTER_READ_STRIDE)
            {
                value = static_cast<Types::U32>(fifo.size());
                return true;
            }

            if (offset == CCI_READ_DATA + master * CCI_MASTER_READ_STRIDE)
            {
                value = fifo.empty() ? 0 : fifo.front();

                if (!fifo.empty()) fifo.pop_front();

                return true;
            }
        }

        if (CciQueueOffset(offset, CCI_CUR_WORD_CNT, master, queue))
        {
            value = static_cast<Types::U32>(block.cci.queues[master][queue].size());
            return true;
        }

        return false;
    }

    void CciWrite(Block& block, Types::U64 offset, Types::U32 value)
    {
        Types::U32 master = 0;
        Types::U32 queue = 0;

        if (CciQueueOffset(offset, CCI_LOAD_DATA, master, queue))
        {
            block.cci.queues[master][queue].push_back(value);
            return;
        }

        Word(block, offset) = value;

        if (offset == CCI_RESET_CMD && value != 0)
        {
            for (master = 0; master < CCI_MASTERS; ++master)
            {
                block.cci.readFifo[master].clear();

                for (queue = 0; queue < CCI_QUEUES; ++queue) block.cci.queues[master][queue].clear();
            }

            Word(block, CCI_IRQ_STATUS_0) |= CCI_RESET_DONE;
            Raise(block);
            return;
        }

        if (offset == CCI_IRQ_CLEAR_0)
        {
            Word(block, CCI_IRQ_STATUS_0) &= ~value;
            return;
        }

        if (offset == CCI_IRQ_CLEAR_1)
        {
            Word(block, CCI_IRQ_STATUS_1) &= ~value;
            return;
        }

        if (offset != CCI_QUEUE_START) return;

        for (master = 0; master < CCI_MASTERS; ++master)
        {
            for (queue = 0; queue < CCI_QUEUES; ++queue)
            {
                if (value & (1u << (master * 2 + queue))) CciExecute(block, master, queue);
            }
        }

        if (Word(block, CCI_IRQ_STATUS_0) != 0) Raise(block);
    }

    void IcpCirqWrite(Block& block, Types::U64 offset, Types::U32 value)
    {
        if (offset == ICP_CIRQ_STATUS) return;

        Word(block, offset) = value;

        if (offset == ICP_CIRQ_CMD && (value & ICP_CIRQ_CLEAR_CMD)) Word(block, ICP_CIRQ_STATUS) &= ~Word(block, ICP_CIRQ_CLEAR);
        if (offset == ICP_CIRQ_HOST_DOORBELL && value != 0) IcpDoorbell();
    }

    void CdmFault(Block& block, const char* reason, Types::U64 iova, Types::U32 value)
    {
        static Types::U32 logged = 0;

        if (logged >= CDM_LOGGED_FAULTS) return;

        ++logged;
        LOG_WARN(Log::Category::Device, "camera: %s %s at iova 0x%llx (0x%x)", block.spec->name, reason,
                 static_cast<unsigned long long>(iova), value);
    }

    void CdmWriteRegister(Types::U32 base, Types::U32 offset, Types::U32 value)
    {
        Types::Status status = Types::Status::Ok;

        Mmio::Write(CDM_REGISTER_WINDOW + base + offset, value, Types::AccessSize::Word, status);
    }

    void CdmExecute(Block& block, Types::U32 fifo, Types::U64 iova, Types::U32 bytes, Types::U32& base, Types::U32 depth)
    {
        if (bytes < 4 || bytes > CDM_MAX_BUFFER_BYTES)
        {
            CdmFault(block, "rejected a command buffer length", iova, bytes);
            return;
        }

        std::vector<Types::U32> words(bytes / 4);
        bool fetched = false;

        for (const Types::U32 streamId : CDM_STREAM_IDS)
        {
            if (!AccessStream(streamId, iova, words.data(), words.size() * 4, false)) continue;

            fetched = true;
            break;
        }

        if (!fetched)
        {
            CdmFault(block, "could not translate a command buffer", iova, bytes);
            return;
        }

        const size_t count = words.size();
        size_t index = 0;

        while (index < count)
        {
            const Types::U32 header = words[index];
            const Types::U32 opcode = header >> 24;

            if (opcode == CDM_OP_CHANGE_BASE)
            {
                base = header & CDM_OFFSET_MASK;
                index += 1;
                continue;
            }

            if (opcode == CDM_OP_REG_CONT)
            {
                const Types::U32 total = header & 0xFFFF;

                if (index + 2 + total > count) return CdmFault(block, "truncated a continuous write", iova, header);

                const Types::U32 offset = words[index + 1] & CDM_OFFSET_MASK;

                for (Types::U32 item = 0; item < total; ++item) CdmWriteRegister(base, offset + item * 4, words[index + 2 + item]);

                index += 2 + total;
                continue;
            }

            if (opcode == CDM_OP_REG_RANDOM)
            {
                const Types::U32 total = header & 0xFFFF;

                if (index + 1 + total * 2 > count) return CdmFault(block, "truncated a random write", iova, header);

                for (Types::U32 item = 0; item < total; ++item)
                {
                    CdmWriteRegister(base, words[index + 1 + item * 2] & CDM_OFFSET_MASK, words[index + 2 + item * 2]);
                }

                index += 1 + total * 2;
                continue;
            }

            if (opcode == CDM_OP_BUFF_INDIRECT)
            {
                if (index + 2 > count) return CdmFault(block, "truncated an indirect buffer", iova, header);

                if (depth < CDM_MAX_DEPTH) CdmExecute(block, fifo, words[index + 1], (header & CDM_BL_LENGTH_MASK) + 1, base, depth + 1);

                index += 2;
                continue;
            }

            if (opcode == CDM_OP_GEN_IRQ)
            {
                if (index + 2 > count) return CdmFault(block, "truncated an interrupt request", iova, header);

                block.cdmEvents.push_back(CdmEvent{ fifo, words[index + 1] });
                index += 2;
                continue;
            }

            if (opcode >= CDM_OPCODE_COUNT || CDM_HEADER_WORDS[opcode] == 0)
            {
                CdmFault(block, "stopped at an unknown command", iova, header);
                return;
            }

            index += CDM_HEADER_WORDS[opcode];
        }
    }

    void CdmDeliver(Block& block)
    {
        if (block.cdmEvents.empty()) return;

        for (Types::U32 fifo = 0; fifo < CDM_FIFO_COUNT; ++fifo)
        {
            if ((Word(block, CDM_IRQ_STATUS + fifo * CDM_FIFO_STRIDE) & CDM_IRQ_INLINE) != 0) return;
        }

        const CdmEvent event = block.cdmEvents.front();

        block.cdmEvents.pop_front();
        Word(block, CDM_USR_DATA) = event.userData;
        Word(block, CDM_IRQ_STATUS + event.fifo * CDM_FIFO_STRIDE) |= CDM_IRQ_INLINE;
        Word(block, CDM_IRQ_CONTEXT_STATUS) |= 1u << event.fifo;
        Raise(block);
    }

    void CdmWrite(Block& block, Types::U64 offset, Types::U32 value)
    {
        if (offset == CDM_HW_VERSION) return;

        Word(block, offset) = value;

        if (offset == CDM_RST_CMD && value != 0)
        {
            block.cdmEvents.clear();
            block.cdmBase = 0;
            Word(block, CDM_IRQ_CONTEXT_STATUS) = CDM_ALL_CONTEXTS;

            for (Types::U32 fifo = 0; fifo < CDM_FIFO_COUNT; ++fifo) Word(block, CDM_IRQ_STATUS + fifo * CDM_FIFO_STRIDE) |= CDM_IRQ_RESET_DONE;

            Raise(block);
            return;
        }

        const Types::U32 fifo = static_cast<Types::U32>(offset / CDM_FIFO_STRIDE);

        if (fifo < CDM_FIFO_COUNT && offset % CDM_FIFO_STRIDE == CDM_BL_FIFO_STORE)
        {
            const Types::U32 base = fifo * CDM_FIFO_STRIDE;

            CdmExecute(block, fifo, Word(block, base + CDM_BL_FIFO_BASE), (Word(block, base + CDM_BL_FIFO_LEN) & CDM_BL_LENGTH_MASK) + 1,
                       block.cdmBase, 0);
            CdmDeliver(block);
            return;
        }

        if (offset != CDM_IRQ_CLEAR_CMD || value == 0) return;

        Types::U32 pending = 0;

        for (Types::U32 index = 0; index < CDM_FIFO_COUNT; ++index)
        {
            Types::U32& status = Word(block, CDM_IRQ_STATUS + index * CDM_FIFO_STRIDE);

            status &= ~Word(block, CDM_IRQ_CLEAR + index * CDM_FIFO_STRIDE);

            if (status != 0) pending |= 1u << index;
        }

        Word(block, CDM_IRQ_CONTEXT_STATUS) = pending;
        CdmDeliver(block);
    }

    void CsidWrite(Block& block, Types::U64 offset, Types::U32 value)
    {
        for (const Types::U32 mask : CSID_IRQ_MASKS)
        {
            if (offset == mask - 4) return;

            if (offset == mask + 4)
            {
                Word(block, mask - 4) &= ~value;
                Word(block, offset) = value;
                return;
            }
        }

        Word(block, offset) = value;

        Types::U32& status = Word(block, CSID_TOP_IRQ_STATUS);

        if (offset == CSID_RUP_AUP_CMD)
        {
            block.rupPending |= value & 0xFFFFu;
            return;
        }

        if (offset == CSID_RESET_CMD && value != 0)
        {
            block.rupPending = 0;
            status |= CSID_TOP_RESET_DONE;
        }
        else if (offset == CSID_TOP_IRQ_SET) status |= value;
        else return;

        if ((status & Word(block, CSID_TOP_IRQ_MASK)) != 0) Raise(block);
    }

    void IfeWrite(Block& block, Types::U64 offset, Types::U32 value)
    {
        Word(block, offset) = value;

        if (offset == IFE_TOP_IRQ_CLEAR_0) Word(block, IFE_TOP_IRQ_STATUS_0) &= ~value;
        if (offset == IFE_TOP_IRQ_CLEAR_1) Word(block, IFE_TOP_IRQ_STATUS_1) &= ~value;
        if (offset == IFE_BUS_IRQ_CLEAR_0) Word(block, IFE_BUS_IRQ_STATUS_0) &= ~value;
        if (offset == IFE_BUS_IRQ_CLEAR_1) Word(block, IFE_BUS_IRQ_STATUS_1) &= ~value;
    }

    Block* PartnerIfe(const Block& csid)
    {
        const char unit = csid.spec->name[std::strlen(csid.spec->name) - 1];

        for (Block& block : *gBlocks)
        {
            if (block.spec->kind != Kind::Ife) continue;
            if (block.spec->name[std::strlen(block.spec->name) - 1] == unit) return &block;
        }

        return nullptr;
    }

    void IfeFrameDone(Block& ife)
    {
        for (Types::U32 wm = 0; wm < IFE_WM_COUNT; ++wm)
        {
            const Types::U32 base = IFE_WM_BASE + wm * IFE_WM_STRIDE;

            if ((Word(ife, base) & IFE_WM_ENABLE) == 0) continue;

            Word(ife, base + IFE_WM_ADDRESS_STATUS) = Word(ife, base + IFE_WM_IMAGE_ADDRESS);
        }

        const Types::U32 done = Word(ife, IFE_BUS_IRQ_MASK_0) & IFE_BUS_COMP_DONE;

        if (done == 0) return;

        Word(ife, IFE_BUS_IRQ_STATUS_0) |= done;
        Word(ife, IFE_TOP_IRQ_STATUS_0) |= IFE_TOP_BUS_WRITE;

        if ((Word(ife, IFE_TOP_IRQ_MASK_0) & IFE_TOP_BUS_WRITE) != 0) Raise(ife);
    }

    Types::U32 ActivePaths(Block& csid)
    {
        Types::U32 active = 0;

        for (Types::U32 index = 0; index < sizeof(CSID_PATHS) / sizeof(CSID_PATHS[0]); ++index)
        {
            if ((Word(csid, CSID_PATHS[index].config) & CSID_PATH_ENABLE) == 0) continue;
            if (Word(csid, CSID_PATHS[index].status + 4) == 0) continue;

            active |= 1u << index;
        }

        return active;
    }

    void RaisePaths(Block& csid, Types::U32 active, Types::U32 bits, bool withUpdate)
    {
        bool pending = false;

        for (Types::U32 index = 0; index < sizeof(CSID_PATHS) / sizeof(CSID_PATHS[0]); ++index)
        {
            if ((active & (1u << index)) == 0) continue;

            const CsidPath& path = CSID_PATHS[index];
            Types::U32 raised = bits;

            if ((bits & (CSID_PATH_SOF | CSID_PATH_EOF)) != 0)
            {
                const Types::U32 stamp = path.timestamps + ((bits & CSID_PATH_EOF) != 0 ? CSID_TIMESTAMP_EOF : 0);
                const Types::U64 counter = Clock::CounterValue();

                Word(csid, stamp + 8) = Word(csid, stamp);
                Word(csid, stamp + 12) = Word(csid, stamp + 4);
                Word(csid, stamp) = static_cast<Types::U32>(counter >> 32);
                Word(csid, stamp + 4) = static_cast<Types::U32>(counter);
            }

            if (withUpdate && (csid.rupPending & path.rupBit) != 0)
            {
                raised |= CSID_PATH_RUP_DONE;
                csid.rupPending &= ~path.rupBit;
            }

            raised &= Word(csid, path.status + 4);

            if (raised == 0) continue;

            Word(csid, path.status) |= raised;
            Word(csid, CSID_TOP_IRQ_STATUS) |= path.topBit;
            pending = true;
        }

        if (pending) Raise(csid);
    }

    void CsidStep(Block& csid, Types::U64 now)
    {
        const Types::U32 active = ActivePaths(csid);

        if (active == 0)
        {
            csid.framePhase = 0;
            csid.frameDue = 0;
            return;
        }

        if (csid.frameDue == 0) LOG_INFO(Log::Category::Device, "camera: %s streaming paths 0x%x", csid.spec->name, active);

        if (csid.frameDue == 0 || now > csid.frameDue + FRAME_PERIOD_NANOS)
        {
            csid.framePhase = 0;
            csid.frameDue = now + FRAME_PERIOD_NANOS;
            return;
        }

        if (now < csid.frameDue) return;

        if (csid.framePhase == 0)
        {
            RaisePaths(csid, active, CSID_PATH_SOF, false);
            csid.framePhase = 1;
            csid.frameDue += FRAME_UPDATE_LEAD_NANOS;
            return;
        }

        if (csid.framePhase == 1)
        {
            RaisePaths(csid, active, 0, true);
            csid.rupPending = 0;
            csid.framePhase = 2;
            csid.frameDue += FRAME_EPOCH_NANOS - FRAME_UPDATE_LEAD_NANOS;
            return;
        }

        if (csid.framePhase == 2)
        {
            RaisePaths(csid, active, CSID_PATH_EPOCH0, false);
            csid.framePhase = 3;
            csid.frameDue += FRAME_EOF_NANOS - FRAME_EPOCH_NANOS;
            return;
        }

        RaisePaths(csid, active, CSID_PATH_EOF, false);

        if (Block* ife = PartnerIfe(csid))
        {
            IfeFrameDone(*ife);

            const Types::U32 done = Word(csid, CSID_BUF_DONE_MASK);

            if (done != 0)
            {
                Word(csid, CSID_BUF_DONE_STATUS) |= done;
                Word(csid, CSID_TOP_IRQ_STATUS) |= CSID_TOP_BUF_DONE;
                Raise(csid);
            }
        }

        ++csid.frames;
        csid.framePhase = 0;
        csid.frameDue += FRAME_PERIOD_NANOS - FRAME_EOF_NANOS;
    }

    Types::U64 BlockRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
    {
        std::lock_guard<std::recursive_mutex> guard(gLock);

        Block& block = *static_cast<Block*>(context);
        Types::U32 value = 0;

        if (offset + 4 > block.spec->size) return 0;
        if (block.spec->kind == Kind::Cci && CciRegisterRead(block, offset & ~3ull, value)) return value;

        return Word(block, offset & ~3ull);
    }

    void BlockWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
    {
        std::lock_guard<std::recursive_mutex> guard(gLock);

        Block& block = *static_cast<Block*>(context);

        if (offset + 4 > block.spec->size) return;

        const Types::U64 aligned = offset & ~3ull;
        const Types::U32 word = static_cast<Types::U32>(value);

        switch (block.spec->kind)
        {
            case Kind::Cdm: CdmWrite(block, aligned, word); return;
            case Kind::IcpCsr: IcpCsrWrite(block, aligned, word); return;
            case Kind::IcpCirq: IcpCirqWrite(block, aligned, word); return;
            case Kind::Cci: CciWrite(block, aligned, word); return;
            case Kind::Csid: CsidWrite(block, aligned, word); return;
            case Kind::Ife: IfeWrite(block, aligned, word); return;
            case Kind::Generic: break;
        }

        Word(block, aligned) = word;
    }
}

Types::Status Camera::Initialise()
{
    std::lock_guard<std::recursive_mutex> guard(gLock);

    if (gBlocks) return Types::Status::Ok;

    gBlocks = new std::vector<Block>(BLOCK_COUNT);

    Types::U32 cciCount = 0;

    for (Types::U32 index = 0; index < BLOCK_COUNT; ++index)
    {
        Block& block = (*gBlocks)[index];

        block.spec = &BLOCKS[index];

        if (block.spec->kind == Kind::Cci) block.cci.index = cciCount++;

        block.registers.assign(static_cast<size_t>(block.spec->size / 4), 0u);
        block.line = Irq::INVALID_LINE;
        Seed(block);

        if (block.spec->interrupt != NO_INTERRUPT) block.line = Irq::Allocate(Gic::SPI_BASE + block.spec->interrupt, block.spec->name);

        Mmio::Region region;
        region.base = block.spec->base;
        region.size = block.spec->size;
        region.read = BlockRead;
        region.write = BlockWrite;
        region.context = &block;
        region.name = block.spec->name;

        const Types::Status status = Mmio::Register(region);

        if (!Types::IsOk(status))
        {
            LOG_WARN(Log::Category::Device, "camera: %s could not be registered", block.spec->name);
            return status;
        }
    }

    LOG_INFO(Log::Category::Device, "camera: %u Titan 780 blocks registered", BLOCK_COUNT);
    return Types::Status::Ok;
}

void Camera::Shutdown()
{
    std::lock_guard<std::recursive_mutex> guard(gLock);

    delete gBlocks;
    gBlocks = nullptr;
}

bool Camera::IsRegistered()
{
    return gBlocks != nullptr;
}

Types::U32 Camera::RegionCount()
{
    return BLOCK_COUNT;
}

Types::U32 Camera::ReadRegister(Types::GuestPhys address)
{
    std::lock_guard<std::recursive_mutex> guard(gLock);

    if (!gBlocks) return 0;

    for (Block& block : *gBlocks)
    {
        if (address >= block.spec->base && address + 4 <= block.spec->base + block.spec->size) return Word(block, (address - block.spec->base) & ~3ull);
    }

    return 0;
}

void Camera::Poll()
{
    std::lock_guard<std::recursive_mutex> guard(gLock);

    if (!gBlocks) return;

    const Types::U64 now = Clock::GuestNanos();

    for (Block& block : *gBlocks)
    {
        if (block.spec->kind == Kind::Csid) CsidStep(block, now);
    }
}

void Camera::SaveState(std::vector<Types::U8>& state)
{
    std::lock_guard<std::recursive_mutex> guard(gLock);

    StateBlob::PutU32(state, STATE_VERSION);
    StateBlob::PutU32(state, BLOCK_COUNT);

    for (const Block& block : *gBlocks) StateBlob::Put(state, block.registers.data(), block.registers.size() * sizeof(Types::U32));
}

bool Camera::RestoreState(const Types::U8* state, Types::U64 length)
{
    std::lock_guard<std::recursive_mutex> guard(gLock);

    StateBlob::Cursor cursor = StateBlob::Open(state, length);

    if (StateBlob::GetU32(cursor) != STATE_VERSION || StateBlob::GetU32(cursor) != BLOCK_COUNT) return false;

    for (Block& block : *gBlocks)
    {
        if (!StateBlob::Get(cursor, block.registers.data(), block.registers.size() * sizeof(Types::U32))) return false;
    }

    return !cursor.failed;
}
