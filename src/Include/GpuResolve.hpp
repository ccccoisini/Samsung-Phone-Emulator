#pragma once

#include "GpuExec.hpp"
#include "GpuMemory.hpp"
#include "Types.hpp"

namespace GpuResolve
{
    static constexpr Types::U32 TYPE_STORE = 0u;
    static constexpr Types::U32 TYPE_STORE_AND_CLEAR = 1u;
    static constexpr Types::U32 TYPE_CLEAR = 2u;
    static constexpr Types::U32 TYPE_LOAD = 3u;

    struct Counters
    {
        Types::U64 sysmemClears;
        Types::U64 gmemClears;
        Types::U64 stores;
        Types::U64 loads;
        Types::U64 depthGmemOperations;
        Types::U64 refused;
        Types::U64 unsupported;
        Types::U64 pixels;
    };

    struct Operation
    {
        Types::U32 type;
        bool sampleZero;
        bool depth;
        Types::U32 clearMask;
        Types::U32 bufferId;
        bool clearToGmem;
        Types::U32 x1;
        Types::U32 y1;
        Types::U32 x2;
        Types::U32 y2;
        Types::U32 surfaceHeight;
        Types::U32 offsetX;
        Types::U32 offsetY;
        Types::U32 binWidth;
        Types::U32 binHeight;
        Types::U32 gmemOffset;
        Types::U32 gmemSamples;
        Types::U32 samples;
        Types::U32 format;
        Types::U32 tileMode;
        Types::U32 swap;
        bool ubwc;
        Types::U64 base;
        Types::U32 pitch;
        Types::U64 flagBase;
        Types::U32 flagPitch;
        Types::U32 clear[4];
    };

    Operation Decode(const GpuExec::Context& context);
    bool Execute(GpuExec::Context& context, const GpuMemory::Space& space, Types::U32 marker, Types::U32 mask);

    const Counters& Totals();
    void ResetTotals();
}
