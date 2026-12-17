#pragma once

#include "Machine.hpp"

#include <string>

namespace Hvf
{
    bool Available();
    Types::U64 VirtualCounter();
    Types::U64 RedistributorBase();
    bool PatchDeviceTree(void* bytes, Types::U64 length);
    Types::Status Initialise(Types::U32 coreCount);
    void Shutdown();
    void RequestStop();
    Machine::RunResult Run(Types::U64 instructionBudget, Machine::SliceHook hook, void* context);
    void RegisterSnapshot();
    bool RequestSnapshot(const char* path);
    const char* LastError();
    void StatsLine(std::string& out);
}
