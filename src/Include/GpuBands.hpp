#pragma once

#include "Types.hpp"

namespace GpuBands
{
    static constexpr Types::U32 MAX_THREADS = 16u;
    static constexpr Types::U32 RESERVED_HOST_THREADS = 4u;
    static constexpr Types::U32 DEFAULT_THREADS = 8u;
    static constexpr const char* THREADS_ENV = "DM2Q_GPU_THREADS";

    using Job = void (*)(void* context, Types::U32 band);

    void Start();
    void Stop();
    Types::U32 Count();
    void Run(Types::U32 bands, Job job, void* context);
}
