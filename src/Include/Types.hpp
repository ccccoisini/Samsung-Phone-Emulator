#pragma once

#include <cstdint>
#include <cstddef>

namespace Types
{
    using U8 = std::uint8_t;
    using U16 = std::uint16_t;
    using U32 = std::uint32_t;
    using U64 = std::uint64_t;
    using I8 = std::int8_t;
    using I16 = std::int16_t;
    using I32 = std::int32_t;
    using I64 = std::int64_t;

    using GuestVirt = U64;
    using GuestPhys = U64;
    using HostPtr = void*;

    enum class Status : int
    {
        Ok = 0,
        Fault,
        Unmapped,
        Unaligned,
        Permission,
        Unsupported,
        DecodeFailed,
        OutOfMemory,
        InvalidArgument,
        NotFound
    };

    inline bool IsOk(Status status)
    {
        return status == Status::Ok;
    }

    const char* StatusName(Status status);

    enum class ExceptionLevel : U8
    {
        El0 = 0,
        El1 = 1,
        El2 = 2,
        El3 = 3
    };

    enum class AccessSize : U8
    {
        Byte = 1,
        Half = 2,
        Word = 4,
        Doubleword = 8,
        Quadword = 16
    };

    enum class AccessType : U8
    {
        Read,
        Write,
        Execute
    };

    static constexpr U64 PAGE_SIZE = 4096;
    static constexpr U64 PAGE_MASK = PAGE_SIZE - 1;
    static constexpr U64 PAGE_SHIFT = 12;
    static constexpr U64 BLOCK_SIZE_2M = 2u * 1024u * 1024u;

    static constexpr U32 VA_BITS = 39;
    static constexpr U64 VA_SIZE = U64(1) << VA_BITS;
    static constexpr U32 PA_BITS = 48;

    static constexpr U32 NUM_CORES = 8;

    static constexpr U32 EXIT_NONE = 0;
    static constexpr U32 EXIT_INTERRUPT = 1u << 0;
    static constexpr U32 EXIT_SMC = 1u << 1;
    static constexpr U32 EXIT_ERET = 1u << 2;
    static constexpr U32 EXIT_WFI = 1u << 3;
    static constexpr U32 EXIT_HALT = 1u << 4;
    static constexpr U32 EXIT_FAULT = 1u << 5;
    static constexpr U32 EXIT_WORLD = 1u << 6;
}
