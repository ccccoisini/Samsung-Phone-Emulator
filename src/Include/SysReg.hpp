#pragma once

#include "Types.hpp"
#include "CpuState.hpp"

namespace SysReg
{
    struct Encoding
    {
        Types::U8 op0;
        Types::U8 op1;
        Types::U8 crn;
        Types::U8 crm;
        Types::U8 op2;
    };

    Types::U32 PackEncoding(const Encoding& encoding);
    Types::U32 PackEncoding(Types::U8 op0, Types::U8 op1, Types::U8 crn, Types::U8 crm, Types::U8 op2);

    using ReadHandler = Types::U64 (*)(CpuState::Core& core, Types::U32 packedEncoding, Types::Status& status);
    using WriteHandler = void (*)(CpuState::Core& core, Types::U32 packedEncoding, Types::U64 value, Types::Status& status);

    Types::Status Initialise();
    void Shutdown();

    Types::Status RegisterHandler(Types::U32 packedEncoding, ReadHandler read, WriteHandler write, const char* name);

    Types::U64 Read(CpuState::Core& core, Types::U32 packedEncoding, Types::Status& status);
    void Write(CpuState::Core& core, Types::U32 packedEncoding, Types::U64 value, Types::Status& status);

    bool IsImplemented(Types::U32 packedEncoding);

    Types::U64 ReadStored(Types::U32 coreIndex, Types::U32 packedEncoding);

    const char* Name(Types::U32 packedEncoding);

    Types::U64 StateBytes();
    bool SaveState(void* destination, Types::U64 capacity);
    bool RestoreState(const void* source, Types::U64 bytes);
}
