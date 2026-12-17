#pragma once

#include "Types.hpp"

namespace I2c
{
    static constexpr Types::U32 REGISTER_COUNT = 256;
    static constexpr Types::U32 MAX_SLAVES = 4;
    static constexpr Types::U32 BUS_COUNT = 2;

    static constexpr Types::U32 I2C50_BUS = 0;
    static constexpr Types::U32 I2C50_SDA_PIN = 20;
    static constexpr Types::U32 I2C50_SCL_PIN = 21;

    static constexpr Types::U32 I2C51_BUS = 1;
    static constexpr Types::U32 I2C51_SDA_PIN = 4;
    static constexpr Types::U32 I2C51_SCL_PIN = 5;

    static constexpr Types::U8 S2DOS05_ADDRESS = 0x60;
    static constexpr Types::U8 S2MPB02_ADDRESS = 0x59;

    static constexpr Types::U8 PHASE_STOPPED = 0;
    static constexpr Types::U8 PHASE_SENDING_BIT7 = 1;
    static constexpr Types::U8 PHASE_SENDING_BIT0 = 8;
    static constexpr Types::U8 PHASE_WAITING_FOR_ACK = 9;
    static constexpr Types::U8 PHASE_RECEIVING_BIT7 = 10;
    static constexpr Types::U8 PHASE_RECEIVING_BIT0 = 17;
    static constexpr Types::U8 PHASE_SENDING_ACK = 18;
    static constexpr Types::U8 PHASE_SENT_NACK = 19;

    static constexpr Types::I32 NO_ADDRESS = -1;
    static constexpr Types::I32 NO_SLAVE = -1;

    enum class Line : Types::U32
    {
        Sda = 0,
        Scl = 1
    };

    struct Config
    {
        bool attachTlmmSink;
    };

    Config DefaultConfig();

    Types::Status Initialise(const Config& config);
    Types::Status RegisterAll();
    void Shutdown();
    void Reset();

    bool IsInitialised();

    Types::U32 BusCount();
    Types::U32 SlaveCount(Types::U32 bus);
    bool FindSlave(Types::U32 bus, Types::U8 address, Types::U32& slaveIndex);

    Types::U8 SlaveRegister(Types::U32 bus, Types::U32 slaveIndex, Types::U8 reg);
    bool SetSlaveRegister(Types::U32 bus, Types::U32 slaveIndex, Types::U8 reg, Types::U8 value);
    Types::U8 SlaveIndexRegister(Types::U32 bus, Types::U32 slaveIndex);

    bool DriveLine(Types::U32 bus, Line line, bool level, bool& sdaLevel);

    Types::U8 Phase(Types::U32 bus);
    Types::I32 SelectedSlave(Types::U32 bus);
    Types::U64 StartCount(Types::U32 bus);
    Types::U64 WriteCount(Types::U32 bus);
    Types::U64 ReadCount(Types::U32 bus);
    Types::U64 NackCount(Types::U32 bus);

    struct SavedState
    {
        Types::U8 regs[BUS_COUNT][MAX_SLAVES][REGISTER_COUNT];
        Types::U8 address[BUS_COUNT][MAX_SLAVES];
        Types::U8 present[BUS_COUNT][MAX_SLAVES];
        Types::U8 index[BUS_COUNT][MAX_SLAVES];
        Types::U8 haveIndex[BUS_COUNT][MAX_SLAVES];
        Types::U8 slaveCount[BUS_COUNT];
        Types::U8 phase[BUS_COUNT];
        Types::U8 lastData[BUS_COUNT];
        Types::U8 lastClock[BUS_COUNT];
        Types::U8 deviceOut[BUS_COUNT];
        Types::U8 buffer[BUS_COUNT];
        Types::I32 currentAddress[BUS_COUNT];
        Types::I32 selectedSlave[BUS_COUNT];
        Types::U64 startCount[BUS_COUNT];
        Types::U64 writeCount[BUS_COUNT];
        Types::U64 readCount[BUS_COUNT];
        Types::U64 nackCount[BUS_COUNT];
    };

    void SaveState(SavedState& state);
    bool RestoreState(const SavedState& state);
}
