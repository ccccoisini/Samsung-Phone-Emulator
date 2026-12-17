#pragma once

#include "GpuExec.hpp"
#include "GpuMemory.hpp"
#include "GpuSurface.hpp"
#include "Types.hpp"

namespace GpuDump
{
    static constexpr const char* DIRECTORY_ENV = "DM2Q_GPU_DUMP_DIR";
    static constexpr Types::U32 MAX_TARGETS = 96u;

    void Configure(const char* directory);
    bool ConfigureFromEnvironment();
    bool Enabled();

    void NoteTarget(const GpuSurface::Target& target);
    void NoteDraw(const GpuExec::Context& context, Types::U32 mask);
    GpuSurface::Target DrawTarget(const GpuExec::Context& context, Types::U32 index);
    void NoteResolve(const GpuExec::Context& context);
    void NoteBlit(const GpuExec::Context& context);

    Types::U32 Flush(const GpuMemory::Space& space, Types::U32 submission, Types::U32 context);
    bool WritePng(const GpuSurface::Target& target, const GpuMemory::Space& space, const char* path);
}
