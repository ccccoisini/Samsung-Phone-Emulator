#pragma once

#include "GpuExec.hpp"
#include "GpuMemory.hpp"
#include "Types.hpp"

namespace GpuBlit
{
    struct Counters
    {
        Types::U64 copies;
        Types::U64 scaled;
        Types::U64 fills;
        Types::U64 refused;
        Types::U64 unsupported;
        Types::U64 pixels;
    };

    bool Execute(GpuExec::Context& context, const GpuMemory::Space& space, const Types::U32* payload, Types::U32 count);

    const Counters& Totals();
    void ResetTotals();
}
