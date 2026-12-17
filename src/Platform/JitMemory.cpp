#include "JitMemory.hpp"

#include <libkern/OSCacheControl.h>
#include <pthread.h>
#include <sys/mman.h>

bool JitMemory::Create(JitMemory::Region& region, Types::U64 bytes)
{
    region.base = nullptr;
    region.bytes = 0;
    region.used = 0;

    void* mapping = mmap(nullptr, bytes, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON | MAP_JIT, -1, 0);

    if (mapping == MAP_FAILED) return false;

    region.base = static_cast<Types::U8*>(mapping);
    region.bytes = bytes;

    return true;
}

void JitMemory::Destroy(JitMemory::Region& region)
{
    if (region.base != nullptr) munmap(region.base, region.bytes);

    region.base = nullptr;
    region.bytes = 0;
    region.used = 0;
}

void JitMemory::BeginWrite()
{
    pthread_jit_write_protect_np(0);
}

void JitMemory::EndWrite(void* start, Types::U64 bytes)
{
    pthread_jit_write_protect_np(1);

    if (bytes != 0) sys_icache_invalidate(start, bytes);
}
