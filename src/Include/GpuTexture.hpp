#pragma once

#include "GpuMemory.hpp"
#include "Surface.hpp"
#include "Types.hpp"

namespace GpuTexture
{
    static constexpr Types::U32 DESCRIPTOR_DWORDS = 16u;
    static constexpr Types::U32 SAMPLER_DWORDS = 4u;
    static constexpr Types::U32 CACHE_SLOTS = 16u;

    static constexpr Types::U32 SWIZZLE_ZERO = 4u;
    static constexpr Types::U32 SWIZZLE_ONE = 5u;

    static constexpr Types::U32 WRAP_REPEAT = 0u;
    static constexpr Types::U32 WRAP_CLAMP_TO_EDGE = 1u;
    static constexpr Types::U32 WRAP_MIRROR_REPEAT = 2u;
    static constexpr Types::U32 WRAP_CLAMP_TO_BORDER = 3u;
    static constexpr Types::U32 WRAP_MIRROR_CLAMP = 4u;

    static constexpr Types::U32 MAX_LEVELS = 16u;
    static constexpr float COORDINATE_LIMIT = 65536.0f;
    static constexpr Types::U32 TILE6_GMEM = 2u;
    static constexpr Types::U32 TYPE_2D = 1u;
    static constexpr Types::U32 TYPE_CUBE = 2u;
    static constexpr Types::U32 CUBE_FACES = 6u;
    static constexpr Types::U32 TYPE_3D = 3u;
    static constexpr Types::U32 TYPE_BUFFER = 4u;
    static constexpr Types::U32 ARRAY_PITCH_SHIFT = 12u;
    static constexpr Types::U32 FLAG_ARRAY_PITCH_SHIFT = 4u;
    static constexpr Types::U64 GMEM_GPU_BASE = 0ull;
    static constexpr Types::U32 BLOCK_CACHE_ENTRIES = 2u;
    static constexpr Types::U32 MAX_BLOCK_TEXELS = 144u;

    struct Descriptor
    {
        Surface::Desc desc;
        Types::U32 swizzle[4];
        Types::U32 type;
        Types::U32 levels;
        Types::U32 pitchAlign;
        Types::U32 elements;
        Types::U32 startOffset;
        Types::U32 depth;
        Types::U64 arrayPitch;
        Types::U64 flagArrayPitch;
        Types::U64 chromaAddress;
        bool tileAll;
        bool srgb;
    };

    struct Sampler
    {
        bool magLinear;
        bool minLinear;
        bool mipLinear;
        Types::U32 wrapS;
        Types::U32 wrapT;
        Types::U32 wrapR;
        bool unnormalized;
        float lodBias;
        float minLod;
        float maxLod;
    };

    struct Level
    {
        Surface::View view;
        Types::U32 width;
        Types::U32 height;
    };

    struct BlockCache
    {
        bool valid;
        Types::U32 level;
        Types::U32 layer;
        Types::U32 blockX;
        Types::U32 blockY;
        Types::U16 texels[MAX_BLOCK_TEXELS][4];
    };

    struct Bound
    {
        Descriptor descriptor;
        Sampler sampler;
        Surface::View view;
        Level levels[MAX_LEVELS];
        Types::U32 levelCount;
        Types::U32 blockWidth;
        Types::U32 blockHeight;
        Types::U32 layers;
        bool volume;
        bool cube;
        bool compressed;
        BlockCache blocks[BLOCK_CACHE_ENTRIES];
        Types::U32 nextBlock;
        bool gmem;
        bool buffer;
        const GpuMemory::Space* space;
        Types::I32 windowX;
        Types::I32 windowY;
        Types::U64 descriptorIova;
        Types::U64 samplerIova;
        Types::U64 memoPage;
        const Types::U8* memoHost;
        bool planar;
        Surface::View chroma;
        bool open;
    };

    struct Counters
    {
        Types::U64 binds;
        Types::U64 refused;
        Types::U64 samples;
        Types::U64 texelFailures;
        Types::U64 ubwcMipsBaseOnly;
    };

    bool DecodeDescriptor(const Types::U32* words, Descriptor& descriptor);
    Sampler DecodeSampler(const Types::U32* words);

    bool Bind(const GpuMemory::Space& space, Types::U64 descriptorIova, Types::U64 samplerIova, Types::U32 windowOffset, Bound& bound);
    bool Sample(Bound& bound, float s, float t, float lod, float rgba[4]);
    bool Sample(Bound& bound, float s, float t, float r, float a, float lod, float rgba[4]);
    bool Gather(Bound& bound, float s, float t, float r, float a, Types::U32 component, float rgba[4]);
    bool Fetch(Bound& bound, Types::I32 x, Types::I32 y, Types::U32 level, float rgba[4], Types::U32 integers[4]);
    bool Fetch(Bound& bound, Types::I32 x, Types::I32 y, Types::I32 z, Types::U32 level, float rgba[4], Types::U32 integers[4]);
    bool FetchElements(Bound& bound, Types::I64 index, Types::U32 elementBytes, Types::U32 values[4]);

    const Counters& Totals();
    void ResetTotals();
}
