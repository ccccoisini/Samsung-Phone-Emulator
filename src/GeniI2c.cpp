#include "GeniI2c.hpp"

#include "Gic.hpp"
#include "Irq.hpp"
#include "Log.hpp"
#include "Max77705.hpp"
#include "Memory.hpp"
#include "Mmio.hpp"
#include "Smmu.hpp"
#include "SocMap.hpp"

#include <algorithm>
#include <cstring>
#include <vector>

namespace
{
    struct Runtime
    {
        GeniI2c::BusState buses[GeniI2c::BUS_COUNT];
        GeniI2c::SlaveState slaves[GeniI2c::BUS_COUNT][GeniI2c::SLAVES_PER_BUS];
        Irq::Line lines[GeniI2c::BUS_COUNT];
    };

    constexpr Types::U64 DMA_PAGE_BYTES = 0x1000;

    Runtime runtime;
    GeniI2c::Config activeConfig;
    bool initialised = false;

    bool ValidBus(Types::U32 bus)
    {
        return bus < GeniI2c::BUS_COUNT;
    }

    Types::U32 SlotFor(Types::U32 reg)
    {
        return (reg * 2654435761u) % GeniI2c::SLAVE_SLOTS;
    }

    Types::U32 DefaultRegister(Types::U32 part, Types::U32 reg)
    {
        if (part == static_cast<Types::U32>(GeniI2c::Part::Cs40l26a))
        {
            if (reg == GeniI2c::CS40L26_DEVID_REG) return GeniI2c::CS40L26_DEVID_VALUE;
            if (reg == GeniI2c::CS40L26_REVID_REG) return GeniI2c::CS40L26_REVID_VALUE;
            if (reg == GeniI2c::CS40L26_TST_DAC_MSM_CONFIG_REG) return GeniI2c::CS40L26_TST_DAC_MSM_CONFIG_VALUE;

            return 0;
        }

        if (part == static_cast<Types::U32>(GeniI2c::Part::Cs35l43))
        {
            if (reg == GeniI2c::CS35L43_DEVID_REG) return GeniI2c::CS35L43_DEVID_VALUE;
            if (reg == GeniI2c::CS35L43_REVID_REG) return GeniI2c::CS35L43_REVID_VALUE;

            return 0;
        }

        return 0;
    }

    bool IsPowerIc(Types::U32 part)
    {
        return part == static_cast<Types::U32>(GeniI2c::Part::Max77705Pmic) ||
               part == static_cast<Types::U32>(GeniI2c::Part::Max77705Muic) ||
               part == static_cast<Types::U32>(GeniI2c::Part::Max77705Charger) ||
               part == static_cast<Types::U32>(GeniI2c::Part::Max77705Fuelgauge) ||
               part == static_cast<Types::U32>(GeniI2c::Part::Max77705Debug);
    }

    bool FindSlot(const GeniI2c::SlaveState& slave, Types::U32 reg, Types::U32& slot)
    {
        Types::U32 index = SlotFor(reg);

        for (Types::U32 step = 0; step < GeniI2c::SLAVE_SLOTS; ++step)
        {
            if (slave.used[index] == 0) return false;
            if (slave.keys[index] == reg)
            {
                slot = index;
                return true;
            }

            index = (index + 1u) % GeniI2c::SLAVE_SLOTS;
        }

        return false;
    }

    Types::U32 ReadRegister(const GeniI2c::SlaveState& slave, Types::U32 reg)
    {
        Types::U32 slot = 0;

        if (FindSlot(slave, reg, slot)) return slave.values[slot];

        return DefaultRegister(slave.part, reg);
    }

    bool StoreRegister(GeniI2c::SlaveState& slave, Types::U32 reg, Types::U32 value)
    {
        Types::U32 index = SlotFor(reg);

        for (Types::U32 step = 0; step < GeniI2c::SLAVE_SLOTS; ++step)
        {
            if (slave.used[index] != 0 && slave.keys[index] == reg)
            {
                slave.values[index] = value;
                return true;
            }

            if (slave.used[index] == 0)
            {
                slave.used[index] = 1;
                slave.keys[index] = reg;
                slave.values[index] = value;
                ++slave.stored;
                return true;
            }

            index = (index + 1u) % GeniI2c::SLAVE_SLOTS;
        }

        return false;
    }

    bool IsCameraBus(Types::U32 bus)
    {
        return bus == GeniI2c::CAMERA_SENSOR_BUS || bus == GeniI2c::CAMERA_OIS_BUS || bus == GeniI2c::CAMERA_ACTUATOR_BUS;
    }

    GeniI2c::SlaveState* LocateSlave(Types::U32 bus, Types::U32 address)
    {
        for (Types::U32 index = 0; index < GeniI2c::SLAVES_PER_BUS; ++index)
        {
            GeniI2c::SlaveState& slave = runtime.slaves[bus][index];

            if (slave.present == 0) continue;
            if (slave.address != address) continue;

            return &slave;
        }

        if (!IsCameraBus(bus)) return nullptr;

        for (Types::U32 index = 0; index < GeniI2c::SLAVES_PER_BUS; ++index)
        {
            GeniI2c::SlaveState& slave = runtime.slaves[bus][index];

            if (slave.present != 0) continue;

            slave.present = 1;
            slave.address = address;
            slave.part = static_cast<Types::U32>(GeniI2c::Part::CameraModule);
            LOG_INFO(Log::Category::Device, "geni-i2c: camera bus %u attached module at 0x%02x", bus, address);

            return &slave;
        }

        return nullptr;
    }

    struct SlaveLayout
    {
        Types::U32 pointerBytes;
        Types::U32 valueBytes;
        Types::U32 registerStep;
        Types::U32 registerMask;
        bool bigEndian;
    };

    SlaveLayout LayoutFor(Types::U32 part)
    {
        if (part == static_cast<Types::U32>(GeniI2c::Part::CameraModule))
        {
            return SlaveLayout{ 2u, 1u, 1u, 0xFFFFu, true };
        }

        if (part == static_cast<Types::U32>(GeniI2c::Part::Eusb2Repeater))
        {
            return SlaveLayout{ 1u, 1u, 1u, 0xFFu, false };
        }

        return SlaveLayout{ 4u, 4u, 4u, 0xFFFFFFFFu, true };
    }

    Types::U32 GatherValue(const Types::U8* bytes, Types::U32 count, bool bigEndian)
    {
        Types::U32 value = 0;

        for (Types::U32 index = 0; index < count; ++index)
        {
            const Types::U32 shift = bigEndian ? ((count - 1u - index) * 8u) : (index * 8u);

            value |= static_cast<Types::U32>(bytes[index]) << shift;
        }

        return value;
    }

    void ScatterValue(Types::U8* bytes, Types::U32 count, bool bigEndian, Types::U32 value)
    {
        for (Types::U32 index = 0; index < count; ++index)
        {
            const Types::U32 shift = bigEndian ? ((count - 1u - index) * 8u) : (index * 8u);

            bytes[index] = static_cast<Types::U8>((value >> shift) & 0xFFu);
        }
    }

    Types::U32 DeliverWrite(GeniI2c::SlaveState& slave, const Types::U8* bytes, Types::U32 length, bool continuation)
    {
        if (slave.part == static_cast<Types::U32>(GeniI2c::Part::K250a))
        {
            K250a::Write(bytes, length);
            return length;
        }
        if (IsPowerIc(slave.part)) return Max77705::Write(static_cast<Types::U8>(slave.address), bytes, length);
        const SlaveLayout layout = LayoutFor(slave.part);

        Types::U32 offset = 0;

        if (!continuation)
        {
            if (length < layout.pointerBytes) return length;

            slave.pointer = GatherValue(bytes, layout.pointerBytes, layout.bigEndian) & layout.registerMask;
            offset = layout.pointerBytes;
        }

        const bool pointerOnly = offset == length;
        Types::U32 reg = slave.pointer;

        while (offset + layout.valueBytes <= length)
        {
            StoreRegister(slave, reg, GatherValue(bytes + offset, layout.valueBytes, layout.bigEndian));
            offset += layout.valueBytes;
            reg = (reg + layout.registerStep) & layout.registerMask;
        }

        if (!pointerOnly && slave.part == static_cast<Types::U32>(GeniI2c::Part::CameraModule)) slave.pointer = reg;

        return offset;
    }

    bool CanStream(const GeniI2c::SlaveState& slave)
    {
        return slave.part == static_cast<Types::U32>(GeniI2c::Part::CameraModule);
    }

    void StreamChunk(Types::U32 bus)
    {
        GeniI2c::BusState& state = runtime.buses[bus];
        GeniI2c::SlaveState* slave = LocateSlave(bus, state.activeAddress);

        if (slave == nullptr || !CanStream(*slave)) return;

        const Types::U32 consumed = DeliverWrite(*slave, state.txBytes, state.txCount, state.txStreamed != 0);

        std::memmove(state.txBytes, state.txBytes + consumed, state.txCount - consumed);
        state.txCount -= consumed;
        state.txStreamed += consumed;
    }

    void DeliverRead(GeniI2c::SlaveState& slave, Types::U8* bytes, Types::U32 length)
    {
        if (slave.part == static_cast<Types::U32>(GeniI2c::Part::K250a))
        {
            K250a::Read(bytes, length);
            return;
        }
        if (IsPowerIc(slave.part))
        {
            Max77705::Read(static_cast<Types::U8>(slave.address), bytes, length);
            return;
        }
        const SlaveLayout layout = LayoutFor(slave.part);

        Types::U32 offset = 0;
        Types::U32 reg = slave.pointer;

        while (offset + layout.valueBytes <= length)
        {
            ScatterValue(bytes + offset, layout.valueBytes, layout.bigEndian, ReadRegister(slave, reg));
            offset += layout.valueBytes;
            reg = (reg + layout.registerStep) & layout.registerMask;
        }

        while (offset < length)
        {
            bytes[offset] = 0;
            ++offset;
        }
    }

    Types::U32 LevelBits(const GeniI2c::BusState& state)
    {
        Types::U32 level = 0;

        if (state.rxRead < state.rxCount) level |= GeniI2c::M_RX_FIFO_WATERMARK_EN | GeniI2c::M_RX_FIFO_LAST_EN;

        if (state.commandActive != 0 && state.activeOpcode == GeniI2c::OPCODE_WRITE && state.txWatermark != 0 &&
            state.txStreamed + state.txCount < state.txTransLen)
        {
            level |= GeniI2c::M_TX_FIFO_WATERMARK_EN;
        }

        return level;
    }

    Types::U32 IrqStatusOf(const GeniI2c::BusState& state)
    {
        return state.mIrqLatched | LevelBits(state);
    }

    void UpdateInterrupt(Types::U32 bus)
    {
        GeniI2c::BusState& state = runtime.buses[bus];

        const bool pending = ((IrqStatusOf(state) & state.mIrqEnable) != 0) ||
                             ((state.sIrqLatched & state.sIrqEnable) != 0) || ((state.dmaTxStatus & state.dmaTxEnable) != 0) ||
                             ((state.dmaRxStatus & state.dmaRxEnable) != 0);

        state.interruptLevel = pending ? 1u : 0u;

        if (runtime.lines[bus] != Irq::INVALID_LINE) Irq::SetLevel(runtime.lines[bus], pending);
    }

    void FinishCommand(Types::U32 bus)
    {
        GeniI2c::BusState& state = runtime.buses[bus];

        state.commandActive = 0;
        state.geniStatus &= ~GeniI2c::M_GENI_CMD_ACTIVE;
    }

    void FailCommand(Types::U32 bus, bool addressNack)
    {
        GeniI2c::BusState& state = runtime.buses[bus];

        if (addressNack)
        {
            state.gpLength = 0;
            state.mIrqLatched |= GeniI2c::M_GP_IRQ_1_EN;
            ++state.nackCount;
        }

        state.mIrqLatched |= GeniI2c::M_CMD_FAILURE_EN;

        FinishCommand(bus);
        UpdateInterrupt(bus);
    }

    void CompleteWrite(Types::U32 bus)
    {
        GeniI2c::BusState& state = runtime.buses[bus];

        GeniI2c::SlaveState* slave = LocateSlave(bus, state.activeAddress);

        if (slave != nullptr)
        {
            DeliverWrite(*slave, state.txBytes, state.txCount, state.txStreamed != 0);
            ++state.transferCount;
        }

        state.gpLength = state.txStreamed + state.txCount;
        state.mIrqLatched |= GeniI2c::M_CMD_DONE_EN;

        FinishCommand(bus);
        UpdateInterrupt(bus);
    }

    bool DmaAccess(Types::U32 bus, Types::U64 address, Types::U8* buffer, Types::U32 length, bool write)
    {
        const Types::U32 streamId = activeConfig.streamId[bus];

        while (length != 0)
        {
            const Types::U32 chunk = std::min<Types::U32>(length, static_cast<Types::U32>(DMA_PAGE_BYTES - (address & (DMA_PAGE_BYTES - 1))));
            Types::GuestPhys physical = address;

            if (streamId != GeniI2c::NO_STREAM && Smmu::TranslateStream(streamId, address, physical) != Smmu::Mapping::Translated) return false;

            const Types::Status status = write ? Memory::WriteBlock(physical, buffer, chunk) : Memory::ReadBlock(physical, buffer, chunk);

            if (!Types::IsOk(status)) return false;

            address += chunk;
            buffer += chunk;
            length -= chunk;
        }

        return true;
    }

    void DmaTransfer(Types::U32 bus, bool receive, Types::U32 length)
    {
        GeniI2c::BusState& state = runtime.buses[bus];

        if (state.commandActive == 0 || state.dmaModeEnable == 0) return;
        if (state.activeOpcode != (receive ? GeniI2c::OPCODE_READ : GeniI2c::OPCODE_WRITE)) return;

        GeniI2c::SlaveState* slave = LocateSlave(bus, state.activeAddress);

        if (slave == nullptr || length == 0 || length > GeniI2c::SE_DMA_MAX_BYTES)
        {
            FailCommand(bus, slave == nullptr);
            return;
        }

        std::vector<Types::U8> bytes(length, 0);

        if (receive)
        {
            DeliverRead(*slave, bytes.data(), length);

            if (!DmaAccess(bus, state.dmaRxAddress, bytes.data(), length, true))
            {
                FailCommand(bus, false);
                return;
            }

            state.dmaRxStatus |= GeniI2c::SE_DMA_DONE | GeniI2c::SE_DMA_EOT;
        }
        else
        {
            if (!DmaAccess(bus, state.dmaTxAddress, bytes.data(), length, false))
            {
                FailCommand(bus, false);
                return;
            }

            DeliverWrite(*slave, bytes.data(), length, false);
            state.dmaTxStatus |= GeniI2c::SE_DMA_DONE | GeniI2c::SE_DMA_EOT;
        }

        ++state.transferCount;
        state.gpLength = length;
        state.mIrqLatched |= GeniI2c::M_CMD_DONE_EN;

        FinishCommand(bus);
        UpdateInterrupt(bus);
    }

    void StartCommand(Types::U32 bus, Types::U32 value)
    {
        GeniI2c::BusState& state = runtime.buses[bus];

        state.mCmd0 = value;
        state.activeOpcode = (value >> GeniI2c::OPCODE_SHIFT) & 0x1Fu;
        state.activeAddress = (value >> GeniI2c::SLAVE_ADDRESS_SHIFT) & GeniI2c::SLAVE_ADDRESS_MASK;
        state.txCount = 0;
        state.txStreamed = 0;
        state.rxCount = 0;
        state.rxRead = 0;
        state.gpLength = 0;
        state.commandActive = 1;
        state.geniStatus |= GeniI2c::M_GENI_CMD_ACTIVE;
        state.mIrqLatched &= ~(GeniI2c::M_CMD_DONE_EN | GeniI2c::M_CMD_FAILURE_EN | GeniI2c::M_GP_IRQ_1_EN |
                               GeniI2c::M_CMD_CANCEL_EN | GeniI2c::M_CMD_ABORT_EN);

        if (state.activeOpcode == GeniI2c::OPCODE_ADDR_ONLY || state.activeOpcode == GeniI2c::OPCODE_BUS_CLEAR ||
            state.activeOpcode == GeniI2c::OPCODE_STOP_ON_BUS)
        {
            state.mIrqLatched |= GeniI2c::M_CMD_DONE_EN;
            FinishCommand(bus);
            UpdateInterrupt(bus);
            return;
        }

        GeniI2c::SlaveState* slave = LocateSlave(bus, state.activeAddress);

        if (slave == nullptr)
        {
            FailCommand(bus, true);
            return;
        }

        if (state.dmaModeEnable != 0 && (state.activeOpcode == GeniI2c::OPCODE_READ || state.activeOpcode == GeniI2c::OPCODE_WRITE))
        {
            UpdateInterrupt(bus);
            return;
        }

        if (state.activeOpcode == GeniI2c::OPCODE_READ)
        {
            if (state.rxTransLen > GeniI2c::MESSAGE_BYTES)
            {
                LOG_WARN(Log::Category::Device, "geni-i2c: bus %u read of %u bytes exceeds the modelled fifo", bus,
                         state.rxTransLen);
                FailCommand(bus, false);
                return;
            }

            state.rxCount = state.rxTransLen;
            state.rxRead = 0;

            DeliverRead(*slave, state.rxBytes, state.rxCount);

            ++state.transferCount;

            state.mIrqLatched |= GeniI2c::M_CMD_DONE_EN;

            FinishCommand(bus);
            UpdateInterrupt(bus);
            return;
        }

        if (state.activeOpcode == GeniI2c::OPCODE_WRITE)
        {
            if (state.txTransLen > GeniI2c::MESSAGE_BYTES && !CanStream(*slave))
            {
                LOG_WARN(Log::Category::Device, "geni-i2c: bus %u write of %u bytes exceeds the modelled fifo", bus,
                         state.txTransLen);
                FailCommand(bus, false);
                return;
            }

            if (state.txTransLen == 0)
            {
                CompleteWrite(bus);
                return;
            }

            UpdateInterrupt(bus);
            return;
        }

        LOG_WARN(Log::Category::Device, "geni-i2c: bus %u unsupported opcode %u", bus, state.activeOpcode);
        FailCommand(bus, false);
    }

    void PushTxWord(Types::U32 bus, Types::U32 value)
    {
        GeniI2c::BusState& state = runtime.buses[bus];

        if (state.commandActive == 0 || state.activeOpcode != GeniI2c::OPCODE_WRITE) return;

        for (Types::U32 index = 0; index < GeniI2c::BYTES_PER_FIFO_WORD; ++index)
        {
            if (state.txStreamed + state.txCount >= state.txTransLen) break;
            if (state.txCount >= GeniI2c::MESSAGE_BYTES) StreamChunk(bus);
            if (state.txCount >= GeniI2c::MESSAGE_BYTES) break;

            state.txBytes[state.txCount] = static_cast<Types::U8>((value >> (index * 8u)) & 0xFFu);
            ++state.txCount;
        }

        if (state.txStreamed + state.txCount >= state.txTransLen)
        {
            CompleteWrite(bus);
            return;
        }

        UpdateInterrupt(bus);
    }

    Types::U32 PopRxWord(Types::U32 bus)
    {
        GeniI2c::BusState& state = runtime.buses[bus];

        Types::U32 value = 0;

        for (Types::U32 index = 0; index < GeniI2c::BYTES_PER_FIFO_WORD; ++index)
        {
            if (state.rxRead >= state.rxCount) break;

            value |= static_cast<Types::U32>(state.rxBytes[state.rxRead]) << (index * 8u);
            ++state.rxRead;
        }

        UpdateInterrupt(bus);

        return value;
    }

    Types::U32 RxFifoStatus(Types::U32 bus)
    {
        const GeniI2c::BusState& state = runtime.buses[bus];

        if (state.rxRead >= state.rxCount) return 0;

        const Types::U32 remaining = state.rxCount - state.rxRead;
        const Types::U32 fullWords = remaining / GeniI2c::BYTES_PER_FIFO_WORD;
        const Types::U32 partial = remaining % GeniI2c::BYTES_PER_FIFO_WORD;

        if (partial == 0) return fullWords & GeniI2c::RX_FIFO_WC_MASK;

        Types::U32 result = (fullWords + 1u) & GeniI2c::RX_FIFO_WC_MASK;

        result |= GeniI2c::RX_LAST;
        result |= (partial << GeniI2c::RX_LAST_BYTE_VALID_SHIFT) & GeniI2c::RX_LAST_BYTE_VALID_MASK;

        return result;
    }

    Types::U64 ReadRegisterAt(Types::U32 bus, Types::U64 offset)
    {
        GeniI2c::BusState& state = runtime.buses[bus];

        if (offset >= GeniI2c::SE_GENI_TX_FIFO && offset < GeniI2c::SE_GENI_TX_FIFO_END) return 0;
        if (offset >= GeniI2c::SE_GENI_RX_FIFO && offset < GeniI2c::SE_GENI_RX_FIFO_END) return PopRxWord(bus);

        switch (offset)
        {
            case GeniI2c::SE_GENI_STATUS: return state.geniStatus;
            case GeniI2c::SE_GENI_M_IRQ_STATUS: return IrqStatusOf(state);
            case GeniI2c::SE_GENI_M_IRQ_EN: return state.mIrqEnable;
            case GeniI2c::SE_GENI_M_CMD0: return state.mCmd0;
            case GeniI2c::SE_GENI_S_IRQ_STATUS: return state.sIrqLatched;
            case GeniI2c::SE_GENI_S_IRQ_EN: return state.sIrqEnable;
            case GeniI2c::SE_GENI_S_CMD0: return state.sCmd0;
            case GeniI2c::GENI_FW_REVISION_RO: return GeniI2c::FW_REVISION_VALUE;
            case GeniI2c::GENI_IF_DISABLE_RO: return 0;
            case GeniI2c::SE_GENI_IOS: return GeniI2c::IOS_IDLE_VALUE;
            case GeniI2c::SE_GENI_M_GP_LENGTH: return state.gpLength;
            case GeniI2c::SE_GENI_TX_FIFO_STATUS: return 0;
            case GeniI2c::SE_GENI_RX_FIFO_STATUS: return RxFifoStatus(bus);
            case GeniI2c::SE_GENI_TX_WATERMARK_REG: return state.txWatermark;
            case GeniI2c::SE_GENI_RX_WATERMARK_REG: return state.rxWatermark;
            case GeniI2c::SE_GENI_RX_RFR_WATERMARK_REG: return state.rxRfrWatermark;
            case GeniI2c::SE_GENI_DMA_MODE_EN: return state.dmaModeEnable;
            case GeniI2c::SE_DMA_TX_PTR_L: return static_cast<Types::U32>(state.dmaTxAddress);
            case GeniI2c::SE_DMA_TX_PTR_H: return static_cast<Types::U32>(state.dmaTxAddress >> 32);
            case GeniI2c::SE_DMA_TX_IRQ_STAT: return state.dmaTxStatus;
            case GeniI2c::SE_DMA_TX_IRQ_EN: return state.dmaTxEnable;
            case GeniI2c::SE_DMA_RX_PTR_L: return static_cast<Types::U32>(state.dmaRxAddress);
            case GeniI2c::SE_DMA_RX_PTR_H: return static_cast<Types::U32>(state.dmaRxAddress >> 32);
            case GeniI2c::SE_DMA_RX_IRQ_STAT: return state.dmaRxStatus;
            case GeniI2c::SE_DMA_RX_IRQ_EN: return state.dmaRxEnable;
            case GeniI2c::GENI_SER_M_CLK_CFG:
            case GeniI2c::GENI_SER_S_CLK_CFG: return state.clkCfg;
            case GeniI2c::GENI_OUTPUT_CTRL: return state.outputCtrl;
            case GeniI2c::SE_GENI_CLK_SEL: return state.clkSel;
            case GeniI2c::SE_I2C_TX_TRANS_LEN: return state.txTransLen;
            case GeniI2c::SE_I2C_RX_TRANS_LEN: return state.rxTransLen;
            case GeniI2c::SE_HW_PARAM_0: return GeniI2c::HW_PARAM_0_VALUE;
            case GeniI2c::SE_HW_PARAM_1: return GeniI2c::HW_PARAM_1_VALUE;
            default: break;
        }

        return 0;
    }

    void WriteRegisterAt(Types::U32 bus, Types::U64 offset, Types::U32 value)
    {
        GeniI2c::BusState& state = runtime.buses[bus];

        if (offset >= GeniI2c::SE_GENI_TX_FIFO && offset < GeniI2c::SE_GENI_TX_FIFO_END)
        {
            PushTxWord(bus, value);
            return;
        }

        if (offset >= GeniI2c::SE_GENI_RX_FIFO && offset < GeniI2c::SE_GENI_RX_FIFO_END) return;

        switch (offset)
        {
            case GeniI2c::SE_GENI_M_CMD0:
                StartCommand(bus, value);
                return;
            case GeniI2c::SE_GENI_M_CMD_CTRL_REG:
                if ((value & GeniI2c::GENI_CMD_CANCEL) != 0)
                {
                    state.mIrqLatched |= GeniI2c::M_CMD_CANCEL_EN;
                    FinishCommand(bus);
                }
                if ((value & GeniI2c::GENI_CMD_ABORT) != 0)
                {
                    state.mIrqLatched |= GeniI2c::M_CMD_ABORT_EN;
                    FinishCommand(bus);
                }
                if ((value & GeniI2c::GENI_CMD_DISABLE) != 0) FinishCommand(bus);
                UpdateInterrupt(bus);
                return;
            case GeniI2c::SE_GENI_M_IRQ_EN:
                state.mIrqEnable = value;
                UpdateInterrupt(bus);
                return;
            case GeniI2c::SE_GENI_M_IRQ_CLEAR:
                state.mIrqLatched &= ~value;
                UpdateInterrupt(bus);
                return;
            case GeniI2c::SE_GENI_S_CMD0:
                state.sCmd0 = value;
                state.geniStatus |= GeniI2c::S_GENI_CMD_ACTIVE;
                UpdateInterrupt(bus);
                return;
            case GeniI2c::SE_GENI_S_CMD_CTRL_REG:
                if ((value & (GeniI2c::GENI_CMD_CANCEL | GeniI2c::GENI_CMD_ABORT | GeniI2c::GENI_CMD_DISABLE)) != 0)
                {
                    state.geniStatus &= ~GeniI2c::S_GENI_CMD_ACTIVE;
                }
                UpdateInterrupt(bus);
                return;
            case GeniI2c::SE_GENI_S_IRQ_EN:
                state.sIrqEnable = value;
                UpdateInterrupt(bus);
                return;
            case GeniI2c::SE_GENI_S_IRQ_CLEAR:
                state.sIrqLatched &= ~value;
                UpdateInterrupt(bus);
                return;
            case GeniI2c::SE_I2C_TX_TRANS_LEN:
                state.txTransLen = value;
                return;
            case GeniI2c::SE_I2C_RX_TRANS_LEN:
                state.rxTransLen = value;
                return;
            case GeniI2c::SE_GENI_TX_WATERMARK_REG:
                state.txWatermark = value;
                UpdateInterrupt(bus);
                return;
            case GeniI2c::SE_GENI_RX_WATERMARK_REG:
                state.rxWatermark = value;
                return;
            case GeniI2c::SE_GENI_RX_RFR_WATERMARK_REG:
                state.rxRfrWatermark = value;
                return;
            case GeniI2c::SE_GENI_DMA_MODE_EN:
                state.dmaModeEnable = value & GeniI2c::GENI_DMA_MODE_EN;
                return;
            case GeniI2c::SE_DMA_TX_PTR_L:
                state.dmaTxAddress = (state.dmaTxAddress & ~0xFFFFFFFFull) | value;
                return;
            case GeniI2c::SE_DMA_TX_PTR_H:
                state.dmaTxAddress = (state.dmaTxAddress & 0xFFFFFFFFull) | (static_cast<Types::U64>(value) << 32);
                return;
            case GeniI2c::SE_DMA_TX_LEN:
                DmaTransfer(bus, false, value);
                return;
            case GeniI2c::SE_DMA_TX_IRQ_CLR:
                state.dmaTxStatus &= ~value;
                UpdateInterrupt(bus);
                return;
            case GeniI2c::SE_DMA_TX_IRQ_EN:
                state.dmaTxEnable = value;
                UpdateInterrupt(bus);
                return;
            case GeniI2c::SE_DMA_TX_IRQ_EN_SET:
                state.dmaTxEnable |= value;
                UpdateInterrupt(bus);
                return;
            case GeniI2c::SE_DMA_TX_IRQ_EN_CLR:
                state.dmaTxEnable &= ~value;
                UpdateInterrupt(bus);
                return;
            case GeniI2c::SE_DMA_TX_FSM_RST:
                state.dmaTxStatus |= GeniI2c::SE_DMA_RESET_DONE;
                UpdateInterrupt(bus);
                return;
            case GeniI2c::SE_DMA_RX_PTR_L:
                state.dmaRxAddress = (state.dmaRxAddress & ~0xFFFFFFFFull) | value;
                return;
            case GeniI2c::SE_DMA_RX_PTR_H:
                state.dmaRxAddress = (state.dmaRxAddress & 0xFFFFFFFFull) | (static_cast<Types::U64>(value) << 32);
                return;
            case GeniI2c::SE_DMA_RX_LEN:
                DmaTransfer(bus, true, value);
                return;
            case GeniI2c::SE_DMA_RX_IRQ_CLR:
                state.dmaRxStatus &= ~value;
                UpdateInterrupt(bus);
                return;
            case GeniI2c::SE_DMA_RX_IRQ_EN:
                state.dmaRxEnable = value;
                UpdateInterrupt(bus);
                return;
            case GeniI2c::SE_DMA_RX_IRQ_EN_SET:
                state.dmaRxEnable |= value;
                UpdateInterrupt(bus);
                return;
            case GeniI2c::SE_DMA_RX_IRQ_EN_CLR:
                state.dmaRxEnable &= ~value;
                UpdateInterrupt(bus);
                return;
            case GeniI2c::SE_DMA_RX_FSM_RST:
                state.dmaRxStatus |= GeniI2c::SE_DMA_RESET_DONE;
                UpdateInterrupt(bus);
                return;
            case GeniI2c::GENI_SER_M_CLK_CFG:
            case GeniI2c::GENI_SER_S_CLK_CFG:
                state.clkCfg = value;
                return;
            case GeniI2c::GENI_OUTPUT_CTRL:
                state.outputCtrl = value;
                return;
            case GeniI2c::SE_GENI_CLK_SEL:
                state.clkSel = value;
                return;
            default:
                return;
        }
    }

    Types::U64 MmioRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
    {
        const Types::U32 bus = static_cast<Types::U32>(reinterpret_cast<Types::U64>(context));

        return GeniI2c::Read(bus, offset, size, status);
    }

    void MmioWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
    {
        const Types::U32 bus = static_cast<Types::U32>(reinterpret_cast<Types::U64>(context));

        GeniI2c::Write(bus, offset, value, size, status);
    }

    void ClearBus(GeniI2c::BusState& state)
    {
        std::memset(&state, 0, sizeof(state));
    }

    void SeedSlaves()
    {
        std::memset(runtime.slaves, 0, sizeof(runtime.slaves));
        runtime.slaves[GeniI2c::SECURE_ELEMENT_BUS][0].present = 1;
        runtime.slaves[GeniI2c::SECURE_ELEMENT_BUS][0].address = 0x23;
        runtime.slaves[GeniI2c::SECURE_ELEMENT_BUS][0].part = static_cast<Types::U32>(GeniI2c::Part::K250a);

        runtime.slaves[GeniI2c::HAPTICS_BUS][0].present = 1;
        runtime.slaves[GeniI2c::HAPTICS_BUS][0].address = GeniI2c::CS40L26A_ADDRESS;
        runtime.slaves[GeniI2c::HAPTICS_BUS][0].part = static_cast<Types::U32>(GeniI2c::Part::Cs40l26a);

        runtime.slaves[GeniI2c::CIRRUS_AMP_BUS][0].present = 1;
        runtime.slaves[GeniI2c::CIRRUS_AMP_BUS][0].address = GeniI2c::CS35L43_RIGHT_ADDRESS;
        runtime.slaves[GeniI2c::CIRRUS_AMP_BUS][0].part = static_cast<Types::U32>(GeniI2c::Part::Cs35l43);

        runtime.slaves[GeniI2c::CIRRUS_AMP_BUS][1].present = 1;
        runtime.slaves[GeniI2c::CIRRUS_AMP_BUS][1].address = GeniI2c::CS35L43_LEFT_ADDRESS;
        runtime.slaves[GeniI2c::CIRRUS_AMP_BUS][1].part = static_cast<Types::U32>(GeniI2c::Part::Cs35l43);

        runtime.slaves[GeniI2c::IFPMIC_BUS][0].present = 1;
        runtime.slaves[GeniI2c::IFPMIC_BUS][0].address = GeniI2c::MAX77705_PMIC_ADDRESS;
        runtime.slaves[GeniI2c::IFPMIC_BUS][0].part = static_cast<Types::U32>(GeniI2c::Part::Max77705Pmic);

        runtime.slaves[GeniI2c::IFPMIC_BUS][1].present = 1;
        runtime.slaves[GeniI2c::IFPMIC_BUS][1].address = GeniI2c::MAX77705_MUIC_ADDRESS;
        runtime.slaves[GeniI2c::IFPMIC_BUS][1].part = static_cast<Types::U32>(GeniI2c::Part::Max77705Muic);

        runtime.slaves[GeniI2c::IFPMIC_BUS][2].present = 1;
        runtime.slaves[GeniI2c::IFPMIC_BUS][2].address = GeniI2c::MAX77705_CHARGER_ADDRESS;
        runtime.slaves[GeniI2c::IFPMIC_BUS][2].part = static_cast<Types::U32>(GeniI2c::Part::Max77705Charger);

        runtime.slaves[GeniI2c::IFPMIC_BUS][3].present = 1;
        runtime.slaves[GeniI2c::IFPMIC_BUS][3].address = GeniI2c::MAX77705_FUELGAUGE_ADDRESS;
        runtime.slaves[GeniI2c::IFPMIC_BUS][3].part = static_cast<Types::U32>(GeniI2c::Part::Max77705Fuelgauge);

        runtime.slaves[GeniI2c::IFPMIC_BUS][4].present = 1;
        runtime.slaves[GeniI2c::IFPMIC_BUS][4].address = GeniI2c::MAX77705_DEBUG_ADDRESS;
        runtime.slaves[GeniI2c::IFPMIC_BUS][4].part = static_cast<Types::U32>(GeniI2c::Part::Max77705Debug);

        runtime.slaves[GeniI2c::USB_REPEATER_BUS][0].present = 1;
        runtime.slaves[GeniI2c::USB_REPEATER_BUS][0].address = GeniI2c::EUSB2_REPEATER_ADDRESS;
        runtime.slaves[GeniI2c::USB_REPEATER_BUS][0].part = static_cast<Types::U32>(GeniI2c::Part::Eusb2Repeater);
    }

    const char* BusName(Types::U32 bus)
    {
        if (bus == GeniI2c::HAPTICS_BUS) return "geni-i2c-haptics";
        if (bus == GeniI2c::CIRRUS_AMP_BUS) return "geni-i2c-amp";

        if (bus == GeniI2c::NFC_BUS) return "geni-i2c-nfc";
        if (bus == GeniI2c::SECURE_ELEMENT_BUS) return "geni-i2c-secure-element";
        if (bus == GeniI2c::CAMERA_SENSOR_BUS) return "geni-i2c-camera-sensor";
        if (bus == GeniI2c::CAMERA_OIS_BUS) return "geni-i2c-camera-ois";
        if (bus == GeniI2c::CAMERA_ACTUATOR_BUS) return "geni-i2c-camera-actuator";
        if (bus == GeniI2c::USB_REPEATER_BUS) return "geni-i2c-usb-repeater";

        return "geni-i2c-ifpmic";
    }
}

GeniI2c::Config GeniI2c::DefaultConfig()
{
    GeniI2c::Config config;

    for (Types::U32 bus = 0; bus < GeniI2c::BUS_COUNT; ++bus) config.streamId[bus] = GeniI2c::NO_STREAM;

    config.streamId[GeniI2c::SECURE_ELEMENT_BUS] = GeniI2c::QUPV3_2_STREAM_ID;
    config.streamId[GeniI2c::CAMERA_SENSOR_BUS] = GeniI2c::QUPV3_2_STREAM_ID;
    config.streamId[GeniI2c::CAMERA_OIS_BUS] = GeniI2c::QUPV3_2_STREAM_ID;
    config.base[GeniI2c::SECURE_ELEMENT_BUS] = SocMap::I2C_SE10_BASE;
    config.interruptId[GeniI2c::SECURE_ELEMENT_BUS] = SocMap::I2C_SE10_IRQ;
    config.base[GeniI2c::NFC_BUS] = SocMap::I2C_HUB0_ALS_BASE;
    config.interruptId[GeniI2c::NFC_BUS] = SocMap::I2C_HUB0_ALS_IRQ;
    config.base[GeniI2c::HAPTICS_BUS] = SocMap::I2C_HUB3_HAPTICS_BASE;
    config.base[GeniI2c::CIRRUS_AMP_BUS] = SocMap::I2C_HUB6_CIRRUS_BASE;
    config.base[GeniI2c::IFPMIC_BUS] = SocMap::I2C_HUB8_CHARGER_BASE;
    config.interruptId[GeniI2c::HAPTICS_BUS] = static_cast<Types::U32>(SocMap::I2C_HUB3_HAPTICS_IRQ);
    config.interruptId[GeniI2c::CIRRUS_AMP_BUS] = static_cast<Types::U32>(SocMap::I2C_HUB6_CIRRUS_IRQ);
    config.interruptId[GeniI2c::IFPMIC_BUS] = static_cast<Types::U32>(SocMap::I2C_HUB8_CHARGER_IRQ);
    config.base[GeniI2c::CAMERA_SENSOR_BUS] = SocMap::I2C_SE9_BASE;
    config.interruptId[GeniI2c::CAMERA_SENSOR_BUS] = static_cast<Types::U32>(SocMap::I2C_SE9_IRQ);
    config.base[GeniI2c::CAMERA_OIS_BUS] = SocMap::I2C_SE15_BASE;
    config.interruptId[GeniI2c::CAMERA_OIS_BUS] = static_cast<Types::U32>(SocMap::I2C_SE15_IRQ);
    config.base[GeniI2c::CAMERA_ACTUATOR_BUS] = SocMap::I2C_HUB9_BASE;
    config.interruptId[GeniI2c::CAMERA_ACTUATOR_BUS] = static_cast<Types::U32>(SocMap::I2C_HUB9_IRQ);
    config.base[GeniI2c::USB_REPEATER_BUS] = SocMap::I2C_SE6_BASE;
    config.interruptId[GeniI2c::USB_REPEATER_BUS] = static_cast<Types::U32>(SocMap::I2C_SE6_IRQ);
    config.registerMmio = true;

    return config;
}

Types::Status GeniI2c::Initialise(const GeniI2c::Config& config)
{
    if (initialised) GeniI2c::Shutdown();

    activeConfig = config;

    for (Types::U32 bus = 0; bus < GeniI2c::BUS_COUNT; ++bus)
    {
        runtime.lines[bus] = Irq::INVALID_LINE;
        ClearBus(runtime.buses[bus]);
    }

    SeedSlaves();
    Max77705::Reset();

    for (Types::U32 bus = 0; bus < GeniI2c::BUS_COUNT; ++bus)
    {
        runtime.lines[bus] = Irq::Allocate(Gic::SPI_BASE + config.interruptId[bus], BusName(bus));

        if (runtime.lines[bus] == Irq::INVALID_LINE)
        {
            LOG_WARN(Log::Category::Device, "geni-i2c: no interrupt line available for bus %u", bus);
        }
    }

    if (config.registerMmio)
    {
        for (Types::U32 bus = 0; bus < GeniI2c::BUS_COUNT; ++bus)
        {
            Mmio::Region region;
            region.base = config.base[bus];
            region.size = GeniI2c::REGION_SIZE;
            region.read = MmioRead;
            region.write = MmioWrite;
            region.context = reinterpret_cast<void*>(static_cast<Types::U64>(bus));
            region.name = BusName(bus);

            const Types::Status status = Mmio::Register(region);

            if (!Types::IsOk(status))
            {
                LOG_ERROR(Log::Category::Device, "geni-i2c: mmio registration failed for bus %u (%s)", bus,
                          Types::StatusName(status));
                return status;
            }
        }
    }

    initialised = true;

    LOG_INFO(Log::Category::Device,
             "geni-i2c: haptics se at 0x%llx irq %u with cs40l26a, amp se at 0x%llx irq %u with two cs35l43, "
             "ifpmic se at 0x%llx irq %u with max77705",
             static_cast<unsigned long long>(config.base[GeniI2c::HAPTICS_BUS]),
             config.interruptId[GeniI2c::HAPTICS_BUS],
             static_cast<unsigned long long>(config.base[GeniI2c::CIRRUS_AMP_BUS]),
             config.interruptId[GeniI2c::CIRRUS_AMP_BUS],
             static_cast<unsigned long long>(config.base[GeniI2c::IFPMIC_BUS]),
             config.interruptId[GeniI2c::IFPMIC_BUS]);

    return Types::Status::Ok;
}

void GeniI2c::Shutdown()
{
    for (Types::U32 bus = 0; bus < GeniI2c::BUS_COUNT; ++bus)
    {
        if (runtime.lines[bus] != Irq::INVALID_LINE) Irq::SetLevel(runtime.lines[bus], false);

        runtime.lines[bus] = Irq::INVALID_LINE;
        ClearBus(runtime.buses[bus]);
    }

    std::memset(runtime.slaves, 0, sizeof(runtime.slaves));

    initialised = false;
}

void GeniI2c::Reset()
{
    K250a::Reset();
    Max77705::Reset();
    for (Types::U32 bus = 0; bus < GeniI2c::BUS_COUNT; ++bus)
    {
        ClearBus(runtime.buses[bus]);
        UpdateInterrupt(bus);
    }

    SeedSlaves();
}

bool GeniI2c::IsInitialised()
{
    return initialised;
}

Types::U32 GeniI2c::RegionCount()
{
    return activeConfig.registerMmio ? GeniI2c::BUS_COUNT : 0u;
}

Types::U64 GeniI2c::Read(Types::U32 bus, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;

    if (!ValidBus(bus) || offset >= GeniI2c::REGION_SIZE)
    {
        status = Types::Status::Unmapped;
        return 0;
    }

    const Types::U64 aligned = offset & ~static_cast<Types::U64>(3);

    return ReadRegisterAt(bus, aligned);
}

void GeniI2c::Write(Types::U32 bus, Types::U64 offset, Types::U64 value, Types::AccessSize size,
                    Types::Status& status)
{
    status = Types::Status::Ok;

    if (!ValidBus(bus) || offset >= GeniI2c::REGION_SIZE)
    {
        status = Types::Status::Unmapped;
        return;
    }

    const Types::U64 aligned = offset & ~static_cast<Types::U64>(3);

    WriteRegisterAt(bus, aligned, static_cast<Types::U32>(value & 0xFFFFFFFFull));
}

Types::U32 GeniI2c::SlaveCount(Types::U32 bus)
{
    if (!ValidBus(bus)) return 0;

    Types::U32 count = 0;

    for (Types::U32 index = 0; index < GeniI2c::SLAVES_PER_BUS; ++index)
    {
        if (runtime.slaves[bus][index].present != 0) ++count;
    }

    return count;
}

bool GeniI2c::FindSlave(Types::U32 bus, Types::U8 address, Types::U32& slaveIndex)
{
    if (!ValidBus(bus)) return false;

    for (Types::U32 index = 0; index < GeniI2c::SLAVES_PER_BUS; ++index)
    {
        const GeniI2c::SlaveState& slave = runtime.slaves[bus][index];

        if (slave.present == 0) continue;
        if (slave.address != address) continue;

        slaveIndex = index;

        return true;
    }

    return false;
}

bool GeniI2c::ReadSlaveRegister(Types::U32 bus, Types::U8 address, Types::U32 reg, Types::U32& value)
{
    if (!ValidBus(bus)) return false;

    GeniI2c::SlaveState* slave = LocateSlave(bus, address);

    if (slave == nullptr) return false;

    value = ReadRegister(*slave, reg);

    return true;
}

bool GeniI2c::WriteSlaveRegister(Types::U32 bus, Types::U8 address, Types::U32 reg, Types::U32 value)
{
    if (!ValidBus(bus)) return false;

    GeniI2c::SlaveState* slave = LocateSlave(bus, address);

    if (slave == nullptr) return false;

    return StoreRegister(*slave, reg, value);
}

Types::U64 GeniI2c::TransferCount(Types::U32 bus)
{
    if (!ValidBus(bus)) return 0;

    return runtime.buses[bus].transferCount;
}

Types::U64 GeniI2c::NackCount(Types::U32 bus)
{
    if (!ValidBus(bus)) return 0;

    return runtime.buses[bus].nackCount;
}

bool GeniI2c::InterruptLevel(Types::U32 bus)
{
    if (!ValidBus(bus)) return false;

    return runtime.buses[bus].interruptLevel != 0;
}

Types::U32 GeniI2c::IrqStatus(Types::U32 bus)
{
    if (!ValidBus(bus)) return 0;

    return IrqStatusOf(runtime.buses[bus]);
}

void GeniI2c::SaveState(GeniI2c::SavedState& state)
{
    K250a::SaveState(state.secureElement);
    Max77705::SaveState(state.powerIc);
    for (Types::U32 bus = 0; bus < GeniI2c::BUS_COUNT; ++bus)
    {
        state.buses[bus] = runtime.buses[bus];

        for (Types::U32 index = 0; index < GeniI2c::SLAVES_PER_BUS; ++index)
        {
            state.slaves[bus][index] = runtime.slaves[bus][index];
        }
    }
}

bool GeniI2c::RestoreState(const GeniI2c::SavedState& state)
{
    if (state.secureElement.commandBytes > K250a::COMMAND_BYTES || state.secureElement.responseBytes > K250a::PACKET_BYTES ||
        state.secureElement.responseRead > state.secureElement.responseBytes || state.secureElement.sequence > 1 ||
        state.secureElement.expectedSequence > 1 || state.secureElement.selected > 1) return false;
    for (Types::U32 bus = 0; bus < GeniI2c::BUS_COUNT; ++bus)
    {
        const GeniI2c::BusState& saved = state.buses[bus];

        if (saved.txCount > GeniI2c::MESSAGE_BYTES) return false;
        if (saved.rxCount > GeniI2c::MESSAGE_BYTES) return false;
        if (saved.rxRead > saved.rxCount) return false;

        for (Types::U32 index = 0; index < GeniI2c::SLAVES_PER_BUS; ++index)
        {
            if (state.slaves[bus][index].stored > GeniI2c::SLAVE_SLOTS) return false;
        }
    }

    if (!K250a::RestoreState(state.secureElement)) return false;
    if (!Max77705::RestoreState(state.powerIc)) return false;

    for (Types::U32 bus = 0; bus < GeniI2c::BUS_COUNT; ++bus)
    {
        runtime.buses[bus] = state.buses[bus];

        for (Types::U32 index = 0; index < GeniI2c::SLAVES_PER_BUS; ++index)
        {
            runtime.slaves[bus][index] = state.slaves[bus][index];
        }

        UpdateInterrupt(bus);
    }

    return true;
}
