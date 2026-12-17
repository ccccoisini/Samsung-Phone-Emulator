#pragma once

#include "Types.hpp"
#include "K250a.hpp"
#include "Max77705.hpp"

namespace GeniI2c
{
    static constexpr Types::U32 BUS_COUNT = 9;
    static constexpr Types::U32 HAPTICS_BUS = 0;
    static constexpr Types::U32 CIRRUS_AMP_BUS = 1;
    static constexpr Types::U32 IFPMIC_BUS = 2;
    static constexpr Types::U32 NFC_BUS = 3;
    static constexpr Types::U32 SECURE_ELEMENT_BUS = 4;
    static constexpr Types::U32 CAMERA_SENSOR_BUS = 5;
    static constexpr Types::U32 CAMERA_OIS_BUS = 6;
    static constexpr Types::U32 CAMERA_ACTUATOR_BUS = 7;
    static constexpr Types::U32 USB_REPEATER_BUS = 8;
    static constexpr Types::U8 EUSB2_REPEATER_ADDRESS = 0x4F;

    static constexpr Types::U64 REGION_SIZE = 0x4000ull;

    static constexpr Types::U32 SLAVES_PER_BUS = 5;
    static constexpr Types::U32 SLAVE_SLOTS = 512;
    static constexpr Types::U32 MESSAGE_BYTES = 512;

    static constexpr Types::U8 CS40L26A_ADDRESS = 0x40;
    static constexpr Types::U8 CS35L43_RIGHT_ADDRESS = 0x40;
    static constexpr Types::U8 CS35L43_LEFT_ADDRESS = 0x41;

    static constexpr Types::U8 MAX77705_PMIC_ADDRESS = 0x66;
    static constexpr Types::U8 MAX77705_MUIC_ADDRESS = 0x25;
    static constexpr Types::U8 MAX77705_CHARGER_ADDRESS = 0x69;
    static constexpr Types::U8 MAX77705_FUELGAUGE_ADDRESS = 0x36;
    static constexpr Types::U8 MAX77705_DEBUG_ADDRESS = 0x62;

    static constexpr Types::U64 GENI_FORCE_DEFAULT_REG = 0x020;
    static constexpr Types::U64 GENI_OUTPUT_CTRL = 0x024;
    static constexpr Types::U64 GENI_CGC_CTRL = 0x028;
    static constexpr Types::U64 SE_GENI_STATUS = 0x040;
    static constexpr Types::U64 SE_GENI_TEST_BUS_CTRL = 0x044;
    static constexpr Types::U64 GENI_SER_M_CLK_CFG = 0x048;
    static constexpr Types::U64 GENI_SER_S_CLK_CFG = 0x04C;
    static constexpr Types::U64 GENI_IF_DISABLE_RO = 0x064;
    static constexpr Types::U64 GENI_FW_REVISION_RO = 0x068;
    static constexpr Types::U64 SE_GENI_CLK_SEL = 0x07C;
    static constexpr Types::U64 SE_GENI_CFG_REG68 = 0x210;
    static constexpr Types::U64 SE_GENI_DMA_MODE_EN = 0x258;
    static constexpr Types::U64 SE_I2C_TX_TRANS_LEN = 0x26C;
    static constexpr Types::U64 SE_I2C_RX_TRANS_LEN = 0x270;
    static constexpr Types::U64 SE_I2C_SCL_COUNTERS = 0x278;
    static constexpr Types::U64 SE_GENI_M_CMD0 = 0x600;
    static constexpr Types::U64 SE_GENI_M_CMD_CTRL_REG = 0x604;
    static constexpr Types::U64 SE_GENI_M_IRQ_STATUS = 0x610;
    static constexpr Types::U64 SE_GENI_M_IRQ_EN = 0x614;
    static constexpr Types::U64 SE_GENI_M_IRQ_CLEAR = 0x618;
    static constexpr Types::U64 SE_GENI_S_CMD0 = 0x630;
    static constexpr Types::U64 SE_GENI_S_CMD_CTRL_REG = 0x634;
    static constexpr Types::U64 SE_GENI_S_IRQ_STATUS = 0x640;
    static constexpr Types::U64 SE_GENI_S_IRQ_EN = 0x644;
    static constexpr Types::U64 SE_GENI_S_IRQ_CLEAR = 0x648;
    static constexpr Types::U64 SE_GENI_TX_FIFO = 0x700;
    static constexpr Types::U64 SE_GENI_TX_FIFO_END = 0x780;
    static constexpr Types::U64 SE_GENI_RX_FIFO = 0x780;
    static constexpr Types::U64 SE_GENI_RX_FIFO_END = 0x800;
    static constexpr Types::U64 SE_GENI_TX_FIFO_STATUS = 0x800;
    static constexpr Types::U64 SE_GENI_RX_FIFO_STATUS = 0x804;
    static constexpr Types::U64 SE_GENI_TX_WATERMARK_REG = 0x80C;
    static constexpr Types::U64 SE_GENI_RX_WATERMARK_REG = 0x810;
    static constexpr Types::U64 SE_GENI_RX_RFR_WATERMARK_REG = 0x814;
    static constexpr Types::U64 SE_GENI_IOS = 0x908;
    static constexpr Types::U64 SE_GENI_M_GP_LENGTH = 0x910;
    static constexpr Types::U64 SE_DMA_TX_PTR_L = 0xC30;
    static constexpr Types::U64 SE_DMA_TX_PTR_H = 0xC34;
    static constexpr Types::U64 SE_DMA_TX_LEN = 0xC3C;
    static constexpr Types::U64 SE_DMA_TX_IRQ_STAT = 0xC40;
    static constexpr Types::U64 SE_DMA_TX_IRQ_CLR = 0xC44;
    static constexpr Types::U64 SE_DMA_TX_IRQ_EN = 0xC48;
    static constexpr Types::U64 SE_DMA_TX_IRQ_EN_SET = 0xC4C;
    static constexpr Types::U64 SE_DMA_TX_IRQ_EN_CLR = 0xC50;
    static constexpr Types::U64 SE_DMA_TX_FSM_RST = 0xC58;
    static constexpr Types::U64 SE_DMA_RX_PTR_L = 0xD30;
    static constexpr Types::U64 SE_DMA_RX_PTR_H = 0xD34;
    static constexpr Types::U64 SE_DMA_RX_LEN = 0xD3C;
    static constexpr Types::U64 SE_DMA_RX_IRQ_STAT = 0xD40;
    static constexpr Types::U64 SE_DMA_RX_IRQ_CLR = 0xD44;
    static constexpr Types::U64 SE_DMA_RX_IRQ_EN = 0xD48;
    static constexpr Types::U64 SE_DMA_RX_IRQ_EN_SET = 0xD4C;
    static constexpr Types::U64 SE_DMA_RX_IRQ_EN_CLR = 0xD50;
    static constexpr Types::U64 SE_DMA_RX_FSM_RST = 0xD58;
    static constexpr Types::U32 SE_DMA_DONE = 1u << 0;
    static constexpr Types::U32 SE_DMA_EOT = 1u << 1;
    static constexpr Types::U32 SE_DMA_RESET_DONE = 1u << 3;
    static constexpr Types::U32 SE_DMA_MAX_BYTES = 0x10000;
    static constexpr Types::U32 QUPV3_2_STREAM_ID = 0x423;
    static constexpr Types::U32 NO_STREAM = 0xFFFFFFFFu;
    static constexpr Types::U64 SE_HW_PARAM_0 = 0xE24;
    static constexpr Types::U64 SE_HW_PARAM_1 = 0xE28;

    static constexpr Types::U32 M_CMD_DONE_EN = 1u << 0;
    static constexpr Types::U32 M_CMD_OVERRUN_EN = 1u << 1;
    static constexpr Types::U32 M_ILLEGAL_CMD_EN = 1u << 2;
    static constexpr Types::U32 M_CMD_FAILURE_EN = 1u << 3;
    static constexpr Types::U32 M_CMD_CANCEL_EN = 1u << 4;
    static constexpr Types::U32 M_CMD_ABORT_EN = 1u << 5;
    static constexpr Types::U32 M_GP_IRQ_1_EN = 1u << 10;
    static constexpr Types::U32 M_RX_FIFO_WATERMARK_EN = 1u << 26;
    static constexpr Types::U32 M_RX_FIFO_LAST_EN = 1u << 27;
    static constexpr Types::U32 M_TX_FIFO_WATERMARK_EN = 1u << 30;

    static constexpr Types::U32 M_GENI_CMD_ACTIVE = 1u << 0;
    static constexpr Types::U32 S_GENI_CMD_ACTIVE = 1u << 12;

    static constexpr Types::U32 GENI_CMD_DISABLE = 1u << 0;
    static constexpr Types::U32 GENI_CMD_ABORT = 1u << 1;
    static constexpr Types::U32 GENI_CMD_CANCEL = 1u << 2;

    static constexpr Types::U32 GENI_DMA_MODE_EN = 1u << 0;

    static constexpr Types::U32 OPCODE_SHIFT = 27;
    static constexpr Types::U32 PARAMS_MASK = 0x07FFFFFFu;
    static constexpr Types::U32 SLAVE_ADDRESS_SHIFT = 9;
    static constexpr Types::U32 SLAVE_ADDRESS_MASK = 0x7Fu;

    static constexpr Types::U32 OPCODE_NONE = 0;
    static constexpr Types::U32 OPCODE_WRITE = 1;
    static constexpr Types::U32 OPCODE_READ = 2;
    static constexpr Types::U32 OPCODE_WRITE_READ = 3;
    static constexpr Types::U32 OPCODE_ADDR_ONLY = 4;
    static constexpr Types::U32 OPCODE_BUS_CLEAR = 6;
    static constexpr Types::U32 OPCODE_STOP_ON_BUS = 7;

    static constexpr Types::U32 PROTOCOL_I2C = 3;
    static constexpr Types::U32 FW_REVISION_SHIFT = 8;
    static constexpr Types::U32 FW_REVISION_VALUE = (PROTOCOL_I2C << FW_REVISION_SHIFT) | 1u;

    static constexpr Types::U32 TX_FIFO_DEPTH_WORDS = 63;
    static constexpr Types::U32 RX_FIFO_DEPTH_WORDS = 16;
    static constexpr Types::U32 FIFO_WIDTH_BITS = 32;
    static constexpr Types::U32 BYTES_PER_FIFO_WORD = 4;

    static constexpr Types::U32 HW_PARAM_0_VALUE = ((TX_FIFO_DEPTH_WORDS & 0x3Fu) << 16) |
                                                   ((FIFO_WIDTH_BITS & 0x3Fu) << 24);
    static constexpr Types::U32 HW_PARAM_1_VALUE = (RX_FIFO_DEPTH_WORDS & 0x3Fu) << 16;

    static constexpr Types::U32 IOS_IDLE_VALUE = 0x3u;

    static constexpr Types::U32 RX_FIFO_WC_MASK = 0x01FFFFFFu;
    static constexpr Types::U32 RX_LAST = 1u << 31;
    static constexpr Types::U32 RX_LAST_BYTE_VALID_SHIFT = 28;
    static constexpr Types::U32 RX_LAST_BYTE_VALID_MASK = 0x70000000u;

    enum class Part : Types::U32
    {
        None = 0,
        Cs40l26a,
        Cs35l43,
        Max77705Pmic,
        Max77705Muic,
        Max77705Charger,
        Max77705Fuelgauge,
        Max77705Debug,
        K250a,
        CameraModule,
        Eusb2Repeater
    };

    static constexpr Types::U32 CS40L26_DEVID_REG = 0x0000;
    static constexpr Types::U32 CS40L26_REVID_REG = 0x0004;
    static constexpr Types::U32 CS40L26_TST_DAC_MSM_CONFIG_REG = 0x7404;
    static constexpr Types::U32 CS40L26_DEVID_VALUE = 0x0040A260u;
    static constexpr Types::U32 CS40L26_REVID_VALUE = 0x000000A1u;
    static constexpr Types::U32 CS40L26_TST_DAC_MSM_CONFIG_VALUE = 0x11330000u;

    static constexpr Types::U32 CS35L43_DEVID_REG = 0x0000;
    static constexpr Types::U32 CS35L43_REVID_REG = 0x0004;
    static constexpr Types::U32 CS35L43_DEVID_VALUE = 0x0035A430u;
    static constexpr Types::U32 CS35L43_REVID_VALUE = 0x000000B0u;

    struct SlaveState
    {
        Types::U32 address;
        Types::U32 part;
        Types::U32 present;
        Types::U32 pointer;
        Types::U32 keys[SLAVE_SLOTS];
        Types::U32 values[SLAVE_SLOTS];
        Types::U8 used[SLAVE_SLOTS];
        Types::U32 stored;
    };

    struct BusState
    {
        Types::U32 geniStatus;
        Types::U32 mIrqLatched;
        Types::U32 mIrqEnable;
        Types::U32 sIrqLatched;
        Types::U32 sIrqEnable;
        Types::U32 mCmd0;
        Types::U32 sCmd0;
        Types::U32 txTransLen;
        Types::U32 rxTransLen;
        Types::U32 txWatermark;
        Types::U32 rxWatermark;
        Types::U32 rxRfrWatermark;
        Types::U32 clkCfg;
        Types::U32 outputCtrl;
        Types::U32 clkSel;
        Types::U32 dmaModeEnable;
        Types::U32 gpLength;
        Types::U32 activeOpcode;
        Types::U32 activeAddress;
        Types::U32 commandActive;
        Types::U32 txCount;
        Types::U32 txStreamed;
        Types::U32 rxCount;
        Types::U32 rxRead;
        Types::U32 interruptLevel;
        Types::U64 dmaTxAddress;
        Types::U64 dmaRxAddress;
        Types::U32 dmaTxStatus;
        Types::U32 dmaTxEnable;
        Types::U32 dmaRxStatus;
        Types::U32 dmaRxEnable;
        Types::U8 txBytes[MESSAGE_BYTES];
        Types::U8 rxBytes[MESSAGE_BYTES];
        Types::U64 transferCount;
        Types::U64 nackCount;
    };

    struct Config
    {
        Types::GuestPhys base[BUS_COUNT];
        Types::U32 interruptId[BUS_COUNT];
        Types::U32 streamId[BUS_COUNT];
        bool registerMmio;
    };

    Config DefaultConfig();

    Types::Status Initialise(const Config& config);
    void Shutdown();
    void Reset();

    bool IsInitialised();
    Types::U32 RegionCount();

    Types::U64 Read(Types::U32 bus, Types::U64 offset, Types::AccessSize size, Types::Status& status);
    void Write(Types::U32 bus, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status);

    Types::U32 SlaveCount(Types::U32 bus);
    bool FindSlave(Types::U32 bus, Types::U8 address, Types::U32& slaveIndex);
    bool ReadSlaveRegister(Types::U32 bus, Types::U8 address, Types::U32 reg, Types::U32& value);
    bool WriteSlaveRegister(Types::U32 bus, Types::U8 address, Types::U32 reg, Types::U32 value);

    Types::U64 TransferCount(Types::U32 bus);
    Types::U64 NackCount(Types::U32 bus);
    bool InterruptLevel(Types::U32 bus);
    Types::U32 IrqStatus(Types::U32 bus);

    struct SavedState
    {
        K250a::State secureElement;
        Max77705::State powerIc;
        BusState buses[BUS_COUNT];
        SlaveState slaves[BUS_COUNT][SLAVES_PER_BUS];
    };

    void SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
