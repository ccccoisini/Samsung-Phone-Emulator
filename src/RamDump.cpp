#include "RamDump.hpp"

#include "Memory.hpp"

#include <cstdio>

static constexpr Types::U64 CHUNK_BYTES = 0x2000000u;

bool RamDump::Write(const char* path, Types::U64 base, Types::U64 size)
{
    std::FILE* file = std::fopen(path, "wbx");

    if (!file) return false;

    bool ok = true;

    for (Types::U64 offset = 0; offset < size;)
    {
        const Types::U64 remaining = size - offset;
        const Types::U64 length = remaining < CHUNK_BYTES ? remaining : CHUNK_BYTES;
        const void* bytes = Memory::ResolveHost(base + offset, length);

        if (!bytes || std::fwrite(bytes, 1, length, file) != length)
        {
            ok = false;
            break;
        }

        offset += length;
    }

    if (std::fclose(file) != 0) ok = false;

    return ok;
}
