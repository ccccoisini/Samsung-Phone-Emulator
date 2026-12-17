#include "I2c.hpp"

#include "Log.hpp"
#include "Tlmm.hpp"

namespace
{
    struct Slave
    {
        Types::U8 regs[I2c::REGISTER_COUNT];
        Types::U8 address;
        Types::U8 index;
        bool present;
        bool haveIndex;
    };

    struct Bus
    {
        Slave slaves[I2c::MAX_SLAVES];
        Types::U64 startCount;
        Types::U64 writeCount;
        Types::U64 readCount;
        Types::U64 nackCount;
        Types::I32 currentAddress;
        Types::I32 selectedSlave;
        Types::U32 sdaPin;
        Types::U32 sclPin;
        Types::U32 slaveCount;
        Types::U8 phase;
        Types::U8 buffer;
        bool lastData;
        bool lastClock;
        bool deviceOut;
    };

    Bus buses[I2c::BUS_COUNT];
    bool initialised = false;

    bool ValidBus(Types::U32 bus)
    {
        return initialised && bus < I2c::BUS_COUNT;
    }

    void ResetBusLines(Bus& bus)
    {
        bus.phase = I2c::PHASE_STOPPED;
        bus.buffer = 0;
        bus.lastData = true;
        bus.lastClock = true;
        bus.deviceOut = true;
        bus.currentAddress = I2c::NO_ADDRESS;
        bus.selectedSlave = I2c::NO_SLAVE;
    }

    void ResetSlave(Slave& slave)
    {
        for (Types::U32 index = 0; index < I2c::REGISTER_COUNT; ++index) slave.regs[index] = 0;

        slave.index = 0;
        slave.haveIndex = false;
    }

    bool AddSlave(Bus& bus, Types::U8 address)
    {
        if (bus.slaveCount >= I2c::MAX_SLAVES) return false;

        Slave& slave = bus.slaves[bus.slaveCount];

        ResetSlave(slave);
        slave.address = address;
        slave.present = true;

        bus.slaveCount = bus.slaveCount + 1;

        return true;
    }

    bool StartTransfer(Bus& bus, Types::U8 address, bool receiving)
    {
        for (Types::U32 index = 0; index < bus.slaveCount; ++index)
        {
            Slave& slave = bus.slaves[index];

            if (!slave.present) continue;
            if (slave.address != address) continue;

            bus.selectedSlave = static_cast<Types::I32>(index);

            if (!receiving) slave.haveIndex = false;

            bus.startCount = bus.startCount + 1;

            return true;
        }

        bus.nackCount = bus.nackCount + 1;

        return false;
    }

    void EndTransfer(Bus& bus)
    {
        bus.selectedSlave = I2c::NO_SLAVE;
    }

    bool SendByte(Bus& bus, Types::U8 data)
    {
        if (bus.selectedSlave == I2c::NO_SLAVE) return false;

        Slave& slave = bus.slaves[static_cast<Types::U32>(bus.selectedSlave)];

        if (!slave.haveIndex)
        {
            slave.index = data;
            slave.haveIndex = true;

            return true;
        }

        slave.regs[slave.index] = data;
        slave.index = static_cast<Types::U8>(slave.index + 1);

        bus.writeCount = bus.writeCount + 1;

        return true;
    }

    Types::U8 ReceiveByte(Bus& bus)
    {
        if (bus.selectedSlave == I2c::NO_SLAVE) return 0xFF;

        Slave& slave = bus.slaves[static_cast<Types::U32>(bus.selectedSlave)];

        const Types::U8 value = slave.regs[slave.index];

        slave.index = static_cast<Types::U8>(slave.index + 1);

        bus.readCount = bus.readCount + 1;

        return value;
    }

    bool Ret(Bus& bus, bool level)
    {
        bus.deviceOut = level;

        return level && bus.lastData;
    }

    bool Nop(Bus& bus)
    {
        return Ret(bus, bus.deviceOut);
    }

    void EnterStop(Bus& bus)
    {
        if (bus.currentAddress >= 0) EndTransfer(bus);

        bus.currentAddress = I2c::NO_ADDRESS;
        bus.phase = I2c::PHASE_STOPPED;
    }

    bool SetLine(Bus& bus, I2c::Line line, bool level)
    {
        if (line == I2c::Line::Sda)
        {
            if (level == bus.lastData) return Nop(bus);

            bus.lastData = level;

            if (!bus.lastClock) return Nop(bus);

            if (!level)
            {
                bus.phase = I2c::PHASE_SENDING_BIT7;
                bus.currentAddress = I2c::NO_ADDRESS;
            }
            else
            {
                EnterStop(bus);
            }

            return Ret(bus, true);
        }

        bool data = bus.lastData;

        if (bus.lastClock == level) return Nop(bus);

        bus.lastClock = level;

        if (!level) return Ret(bus, true);

        if (bus.phase == I2c::PHASE_STOPPED || bus.phase == I2c::PHASE_SENT_NACK) return Ret(bus, true);

        if (bus.phase >= I2c::PHASE_SENDING_BIT7 && bus.phase <= I2c::PHASE_SENDING_BIT0)
        {
            bus.buffer = static_cast<Types::U8>((bus.buffer << 1) | (data ? 1u : 0u));
            bus.phase = static_cast<Types::U8>(bus.phase + 1);

            return Ret(bus, true);
        }

        if (bus.phase == I2c::PHASE_WAITING_FOR_ACK)
        {
            bool accepted = false;

            if (bus.currentAddress < 0)
            {
                bus.currentAddress = static_cast<Types::I32>(bus.buffer);
                accepted = StartTransfer(bus, static_cast<Types::U8>(bus.buffer >> 1), (bus.buffer & 1u) != 0);
            }
            else
            {
                accepted = SendByte(bus, bus.buffer);
            }

            if (!accepted)
            {
                bus.phase = I2c::PHASE_SENT_NACK;
                EnterStop(bus);

                return Ret(bus, true);
            }

            bus.phase = ((bus.currentAddress & 1) != 0) ? I2c::PHASE_RECEIVING_BIT7 : I2c::PHASE_SENDING_BIT7;

            return Ret(bus, false);
        }

        if (bus.phase >= I2c::PHASE_RECEIVING_BIT7 && bus.phase <= I2c::PHASE_RECEIVING_BIT0)
        {
            if (bus.phase == I2c::PHASE_RECEIVING_BIT7) bus.buffer = ReceiveByte(bus);

            data = (bus.buffer >> 7) != 0;

            bus.phase = static_cast<Types::U8>(bus.phase + 1);
            bus.buffer = static_cast<Types::U8>(bus.buffer << 1);

            return Ret(bus, data);
        }

        if (bus.phase == I2c::PHASE_SENDING_ACK)
        {
            if (data) bus.phase = I2c::PHASE_SENT_NACK;
            else bus.phase = I2c::PHASE_RECEIVING_BIT7;

            return Ret(bus, true);
        }

        return Ret(bus, true);
    }

    void TlmmOutput(void* context, Types::U32 pin, bool level)
    {
        (void)context;

        if (!initialised) return;

        for (Types::U32 index = 0; index < I2c::BUS_COUNT; ++index)
        {
            Bus& bus = buses[index];

            if (pin == bus.sclPin)
            {
                const bool sda = SetLine(bus, I2c::Line::Scl, level);

                Tlmm::SetInput(bus.sdaPin, sda);

                return;
            }

            if (pin == bus.sdaPin)
            {
                const bool sda = SetLine(bus, I2c::Line::Sda, level);

                Tlmm::SetInput(bus.sdaPin, sda);

                return;
            }
        }
    }
}

I2c::Config I2c::DefaultConfig()
{
    I2c::Config config = {};

    config.attachTlmmSink = true;

    return config;
}

Types::Status I2c::Initialise(const I2c::Config& config)
{
    for (Types::U32 index = 0; index < I2c::BUS_COUNT; ++index)
    {
        Bus& bus = buses[index];

        bus.slaveCount = 0;
        bus.startCount = 0;
        bus.writeCount = 0;
        bus.readCount = 0;
        bus.nackCount = 0;

        for (Types::U32 slot = 0; slot < I2c::MAX_SLAVES; ++slot)
        {
            ResetSlave(bus.slaves[slot]);
            bus.slaves[slot].address = 0;
            bus.slaves[slot].present = false;
        }

        ResetBusLines(bus);
    }

    buses[I2c::I2C50_BUS].sdaPin = I2c::I2C50_SDA_PIN;
    buses[I2c::I2C50_BUS].sclPin = I2c::I2C50_SCL_PIN;

    buses[I2c::I2C51_BUS].sdaPin = I2c::I2C51_SDA_PIN;
    buses[I2c::I2C51_BUS].sclPin = I2c::I2C51_SCL_PIN;

    if (!AddSlave(buses[I2c::I2C50_BUS], I2c::S2DOS05_ADDRESS)) return Types::Status::OutOfMemory;
    if (!AddSlave(buses[I2c::I2C51_BUS], I2c::S2MPB02_ADDRESS)) return Types::Status::OutOfMemory;

    initialised = true;

    if (config.attachTlmmSink)
    {
        const Types::Status status = Tlmm::AddOutputSink(TlmmOutput, nullptr);

        if (!Types::IsOk(status))
        {
            initialised = false;

            return status;
        }

        for (Types::U32 index = 0; index < I2c::BUS_COUNT; ++index)
        {
            Tlmm::SetInputIdle(buses[index].sdaPin, true);
            Tlmm::SetInputIdle(buses[index].sclPin, true);
        }
    }

    LOG_INFO(Log::Category::Device, "i2c: bit-bang bus on gpio %u/%u slave 0x%02x, gpio %u/%u slave 0x%02x",
             I2c::I2C50_SDA_PIN, I2c::I2C50_SCL_PIN, I2c::S2DOS05_ADDRESS, I2c::I2C51_SDA_PIN, I2c::I2C51_SCL_PIN,
             I2c::S2MPB02_ADDRESS);

    return Types::Status::Ok;
}

Types::Status I2c::RegisterAll()
{
    return I2c::Initialise(I2c::DefaultConfig());
}

void I2c::Shutdown()
{
    initialised = false;

    for (Types::U32 index = 0; index < I2c::BUS_COUNT; ++index)
    {
        Bus& bus = buses[index];

        bus.slaveCount = 0;

        for (Types::U32 slot = 0; slot < I2c::MAX_SLAVES; ++slot) bus.slaves[slot].present = false;

        ResetBusLines(bus);
    }
}

void I2c::Reset()
{
    for (Types::U32 index = 0; index < I2c::BUS_COUNT; ++index)
    {
        Bus& bus = buses[index];

        for (Types::U32 slot = 0; slot < bus.slaveCount; ++slot) ResetSlave(bus.slaves[slot]);

        bus.startCount = 0;
        bus.writeCount = 0;
        bus.readCount = 0;
        bus.nackCount = 0;

        ResetBusLines(bus);
    }
}

bool I2c::IsInitialised()
{
    return initialised;
}

Types::U32 I2c::BusCount()
{
    return I2c::BUS_COUNT;
}

Types::U32 I2c::SlaveCount(Types::U32 bus)
{
    if (!ValidBus(bus)) return 0;

    return buses[bus].slaveCount;
}

bool I2c::FindSlave(Types::U32 bus, Types::U8 address, Types::U32& slaveIndex)
{
    if (!ValidBus(bus)) return false;

    for (Types::U32 index = 0; index < buses[bus].slaveCount; ++index)
    {
        if (!buses[bus].slaves[index].present) continue;
        if (buses[bus].slaves[index].address != address) continue;

        slaveIndex = index;

        return true;
    }

    return false;
}

Types::U8 I2c::SlaveRegister(Types::U32 bus, Types::U32 slaveIndex, Types::U8 reg)
{
    if (!ValidBus(bus)) return 0;
    if (slaveIndex >= buses[bus].slaveCount) return 0;

    return buses[bus].slaves[slaveIndex].regs[reg];
}

bool I2c::SetSlaveRegister(Types::U32 bus, Types::U32 slaveIndex, Types::U8 reg, Types::U8 value)
{
    if (!ValidBus(bus)) return false;
    if (slaveIndex >= buses[bus].slaveCount) return false;

    buses[bus].slaves[slaveIndex].regs[reg] = value;

    return true;
}

Types::U8 I2c::SlaveIndexRegister(Types::U32 bus, Types::U32 slaveIndex)
{
    if (!ValidBus(bus)) return 0;
    if (slaveIndex >= buses[bus].slaveCount) return 0;

    return buses[bus].slaves[slaveIndex].index;
}

bool I2c::DriveLine(Types::U32 bus, I2c::Line line, bool level, bool& sdaLevel)
{
    if (!ValidBus(bus)) return false;

    sdaLevel = SetLine(buses[bus], line, level);

    return true;
}

Types::U8 I2c::Phase(Types::U32 bus)
{
    if (!ValidBus(bus)) return I2c::PHASE_STOPPED;

    return buses[bus].phase;
}

Types::I32 I2c::SelectedSlave(Types::U32 bus)
{
    if (!ValidBus(bus)) return I2c::NO_SLAVE;

    return buses[bus].selectedSlave;
}

Types::U64 I2c::StartCount(Types::U32 bus)
{
    if (!ValidBus(bus)) return 0;

    return buses[bus].startCount;
}

Types::U64 I2c::WriteCount(Types::U32 bus)
{
    if (!ValidBus(bus)) return 0;

    return buses[bus].writeCount;
}

Types::U64 I2c::ReadCount(Types::U32 bus)
{
    if (!ValidBus(bus)) return 0;

    return buses[bus].readCount;
}

Types::U64 I2c::NackCount(Types::U32 bus)
{
    if (!ValidBus(bus)) return 0;

    return buses[bus].nackCount;
}

void I2c::SaveState(I2c::SavedState& state)
{
    for (Types::U32 index = 0; index < I2c::BUS_COUNT; ++index)
    {
        const Bus& bus = buses[index];

        for (Types::U32 slot = 0; slot < I2c::MAX_SLAVES; ++slot)
        {
            for (Types::U32 reg = 0; reg < I2c::REGISTER_COUNT; ++reg)
            {
                state.regs[index][slot][reg] = bus.slaves[slot].regs[reg];
            }

            state.address[index][slot] = bus.slaves[slot].address;
            state.present[index][slot] = bus.slaves[slot].present ? 1u : 0u;
            state.index[index][slot] = bus.slaves[slot].index;
            state.haveIndex[index][slot] = bus.slaves[slot].haveIndex ? 1u : 0u;
        }

        state.slaveCount[index] = static_cast<Types::U8>(bus.slaveCount);
        state.phase[index] = bus.phase;
        state.lastData[index] = bus.lastData ? 1u : 0u;
        state.lastClock[index] = bus.lastClock ? 1u : 0u;
        state.deviceOut[index] = bus.deviceOut ? 1u : 0u;
        state.buffer[index] = bus.buffer;
        state.currentAddress[index] = bus.currentAddress;
        state.selectedSlave[index] = bus.selectedSlave;
        state.startCount[index] = bus.startCount;
        state.writeCount[index] = bus.writeCount;
        state.readCount[index] = bus.readCount;
        state.nackCount[index] = bus.nackCount;
    }
}

bool I2c::RestoreState(const I2c::SavedState& state)
{
    for (Types::U32 index = 0; index < I2c::BUS_COUNT; ++index)
    {
        if (state.slaveCount[index] > I2c::MAX_SLAVES) return false;
        if (state.phase[index] > I2c::PHASE_SENT_NACK) return false;
        if (state.selectedSlave[index] >= static_cast<Types::I32>(I2c::MAX_SLAVES)) return false;
        if (state.selectedSlave[index] < I2c::NO_SLAVE) return false;
        if (state.currentAddress[index] > 0xFF) return false;
        if (state.currentAddress[index] < I2c::NO_ADDRESS) return false;
    }

    for (Types::U32 index = 0; index < I2c::BUS_COUNT; ++index)
    {
        Bus& bus = buses[index];

        for (Types::U32 slot = 0; slot < I2c::MAX_SLAVES; ++slot)
        {
            for (Types::U32 reg = 0; reg < I2c::REGISTER_COUNT; ++reg)
            {
                bus.slaves[slot].regs[reg] = state.regs[index][slot][reg];
            }

            bus.slaves[slot].address = state.address[index][slot];
            bus.slaves[slot].present = state.present[index][slot] != 0;
            bus.slaves[slot].index = state.index[index][slot];
            bus.slaves[slot].haveIndex = state.haveIndex[index][slot] != 0;
        }

        bus.slaveCount = state.slaveCount[index];
        bus.phase = state.phase[index];
        bus.lastData = state.lastData[index] != 0;
        bus.lastClock = state.lastClock[index] != 0;
        bus.deviceOut = state.deviceOut[index] != 0;
        bus.buffer = state.buffer[index];
        bus.currentAddress = state.currentAddress[index];
        bus.selectedSlave = state.selectedSlave[index];
        bus.startCount = state.startCount[index];
        bus.writeCount = state.writeCount[index];
        bus.readCount = state.readCount[index];
        bus.nackCount = state.nackCount[index];
    }

    return true;
}
