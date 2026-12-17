#pragma once

#include "GpuMemory.hpp"
#include "Surface.hpp"
#include "Types.hpp"

namespace GpuSurface
{
    static constexpr Types::U32 MAX_PIXEL_BYTES = 16u;

    struct Target
    {
        Surface::Desc desc;
        bool gmem;
    };

    Surface::Access AccessFor(const GpuMemory::Space* space);

    Target SystemTarget(Types::U32 format, Types::U32 tileMode, Types::U32 swap, bool ubwc, Types::U32 samplesField, Types::U64 base,
                        Types::U32 pitch, Types::U64 flagBase, Types::U32 flagPitch, Types::U32 width, Types::U32 height);
    Target GmemTarget(Types::U32 format, Types::U32 offset, Types::U32 binWidth, Types::U32 binHeight);

    bool Open(const Target& target, const GpuMemory::Space& space, Surface::View& view, const char* purpose);

    Types::U32 BytesPerPixel(Types::U32 format);

    Types::U64 Refusals();
    const char* LastRefusal();
    void ResetCounters();
}
