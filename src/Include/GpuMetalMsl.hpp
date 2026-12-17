#pragma once

#include "Types.hpp"

#include <string>

namespace GpuMetalMsl
{
    static constexpr Types::U32 COPY_DUPLICATE = 0u;
    static constexpr Types::U32 COPY_FIRST_SAMPLE = 1u;
    static constexpr Types::U32 COPY_AVERAGE = 2u;

    struct SurfaceLayout
    {
        Types::U64 address;
        Types::U64 pageBase;
        Types::U32 pageCount;
        Types::U32 pageIndex;
        Types::U32 pitch;
        Types::U32 bytesPerPixel;
        Types::U32 tiled;
        Types::U32 blockWidth;
        Types::U32 blockHeight;
        Types::U32 macrotileStride;
        Types::U32 bankMask;
        Types::U32 bankShift;
        Types::U32 eightChannel;
        Types::U32 reserved;
    };

    struct CopyParams
    {
        SurfaceLayout source;
        SurfaceLayout destination;
        Types::U32 sourceX;
        Types::U32 sourceY;
        Types::U32 destinationX;
        Types::U32 destinationY;
        Types::U32 width;
        Types::U32 height;
        Types::U32 sourceSamples;
        Types::U32 destinationSamples;
        Types::U32 mode;
        Types::U32 reserved;
    };

    struct FillParams
    {
        SurfaceLayout destination;
        Types::U32 x;
        Types::U32 y;
        Types::U32 width;
        Types::U32 height;
        Types::U32 byteMask;
        Types::U32 reserved;
        Types::U8 packed[16];
    };

    static constexpr Types::U32 TEXTURE_SLOTS = 32u;
    static constexpr Types::U32 SAMPLER_SLOTS = 32u;
    static constexpr Types::U32 PREFETCH_SLOTS = 4u;
    static constexpr Types::U32 OUTPUT_SLOTS = 8u;

    static constexpr Types::U32 TEXEL_RGBA8 = 0u;
    static constexpr Types::U32 TEXEL_RGB10_A2 = 1u;
    static constexpr Types::U32 TEXEL_R8 = 2u;
    static constexpr Types::U32 TEXEL_DECODED16 = 3u;
    static constexpr Types::U32 TEXEL_PACKED = 4u;
    static constexpr Types::U32 PACKED_UNORM = 0u;
    static constexpr Types::U32 PACKED_SNORM = 1u;
    static constexpr Types::U32 PACKED_FLOAT = 2u;
    static constexpr Types::U32 PACKED_SMALL_FLOAT = 3u;
    static constexpr Types::U32 PACKED_ALPHA = 4u;
    static constexpr Types::U32 TEXTURE_VOLUME = 1u;
    static constexpr Types::U32 TEXTURE_CUBE = 2u;
    static constexpr Types::U32 TEXEL_BUFFER = 15u;
    static constexpr Types::U32 TEXEL_RAW = 16u;

    struct TextureEntry
    {
        SurfaceLayout layout;
        Types::U32 width;
        Types::U32 height;
        Types::U32 format;
        Types::U32 srgb;
        Types::U32 swizzle[4];
        Types::U32 valid;
        Types::U32 arrayPitchLow;
        Types::U32 arrayPitchHigh;
        Types::U32 layers;
        Types::U32 rawBits;
        Types::U32 rawComponents;
        Types::U32 rawSigned;
        Types::U32 volume;
        Types::U32 levelCount;
        Types::U32 firstLevel;
        Types::U32 packedBits;
        Types::U32 packedNumeric;
        Types::U32 packedBytes;
        Types::U32 native;
        Types::U32 reservedNative;
    };

    static constexpr Types::U32 LEVEL_SLOTS = 256u;

    struct LevelEntry
    {
        SurfaceLayout layout;
        Types::U32 width;
        Types::U32 height;
        Types::U32 reserved[2];
    };

    struct SamplerEntry
    {
        Types::U32 wrapS;
        Types::U32 wrapT;
        Types::U32 magLinear;
        Types::U32 minLinear;
        Types::U32 unnormalized;
        float lodBias;
        Types::U32 wrapR;
        Types::U32 mipLinear;
        float minLod;
        float maxLod;
        Types::U32 native;
        Types::U32 reservedNative;
    };

    struct ImageEntry
    {
        SurfaceLayout layout;
        Types::U32 width;
        Types::U32 height;
        Types::U32 depth;
        Types::U32 elements;
        Types::U32 startOffset;
        Types::U32 arrayPitchLow;
        Types::U32 arrayPitchHigh;
        Types::U32 bytes;
        Types::U32 components;
        Types::U32 packedBits;
        Types::U32 numeric;
        Types::U32 swap;
        Types::U32 buffer;
        Types::U32 valid;
        Types::U32 alpha;
        Types::U32 reserved;
    };

    static constexpr Types::U32 IMAGE_SLOTS = 16u;
    static constexpr Types::U32 NATIVE_SAMPLER_SLOTS = 16u;
    static constexpr Types::U32 NATIVE_NONE = 0xFFFFFFFFu;

    static constexpr Types::U32 UBO_SLOTS = 16u;

    struct UboEntry
    {
        Types::U32 addressLow;
        Types::U32 addressHigh;
        Types::U32 pageBaseLow;
        Types::U32 pageBaseHigh;
        Types::U32 size;
        Types::U32 pageIndex;
        Types::U32 pageCount;
        Types::U32 valid;
    };

    struct FragmentInterface
    {
        Types::U32 ij[6];
        Types::U32 fragCoordRegid;
        Types::U32 fragDepthRegid;
        Types::U32 depthMode;
        Types::U32 depthBase;
        Types::U32 depthPitch;
        Types::U32 depthControl;
        Types::U32 depthOutputRegid;
        float depthClampMin;
        float depthClampMax;
        Types::U32 stencilBytes;
        Types::U32 stencilBase;
        Types::U32 stencilPitch;
        Types::U32 stencilControl;
        Types::U32 stencilReference;
        Types::U32 stencilMask;
        Types::U32 stencilWriteMask;
        Types::U32 faceRegid;
        Types::I32 offsetX;
        Types::I32 offsetY;
        Types::U32 planeStride;
        Types::U32 prefetchCount;
        Types::U32 regidNone;
        Types::U32 samples;
        Types::U32 prefetchSource[PREFETCH_SLOTS];
        Types::U32 prefetchTexture[PREFETCH_SLOTS];
        Types::U32 prefetchSampler[PREFETCH_SLOTS];
        Types::U32 prefetchDestination[PREFETCH_SLOTS];
        Types::U32 prefetchMask[PREFETCH_SLOTS];
        Types::U32 prefetchHalf[PREFETCH_SLOTS];
        Types::U32 outputRegid[OUTPUT_SLOTS];
        Types::U32 outputHalf[OUTPUT_SLOTS];
        TextureEntry textures[TEXTURE_SLOTS];
        SamplerEntry samplers[SAMPLER_SLOTS];
        UboEntry ubos[UBO_SLOTS];
        LevelEntry levels[LEVEL_SLOTS];
    };

    struct TriangleEntry
    {
        Types::I32 vx[3];
        Types::I32 vy[3];
        float inverseW[3];
        float windowZ[3];
        Types::U32 backFacing;
        float depthScale[3];
    };

    struct VertexParams
    {
        float width;
        float height;
        float offsetX;
        float offsetY;
        float scaleX;
        float shiftX;
        float shiftY;
        Types::U32 sample;
    };

    struct FragmentLayout
    {
        Types::U32 regidNone;
        Types::U32 ij[6];
        Types::U32 fragCoordRegid;
        Types::U32 fragDepthRegid;
        Types::U32 faceRegid;
        Types::U32 depthOutputRegid;
        Types::U32 prefetchCount;
        Types::U32 prefetchSource[PREFETCH_SLOTS];
        Types::U32 prefetchDestination[PREFETCH_SLOTS];
        Types::U32 prefetchMask[PREFETCH_SLOTS];
        Types::U32 prefetchHalf[PREFETCH_SLOTS];
        Types::U32 outputRegid[OUTPUT_SLOTS];
        Types::U32 outputHalf[OUTPUT_SLOTS];
        Types::U32 outputUnorm[OUTPUT_SLOTS];
        Types::U32 constsReadOnly;
    };

    struct ComputeLayout
    {
        Types::U32 regidNone;
        Types::U32 workgroupRegid;
        Types::U32 sizeRegid;
        Types::U32 offsetRegid;
        Types::U32 localRegid;
        Types::U32 linearRegid;
        Types::U32 local[3];
        Types::U32 localBytes;
        Types::U32 vertex;
    };

    static constexpr Types::U32 VERTEX_IO_HEADER = 3u;
    static constexpr Types::U32 VERTEX_IO_REGISTERS = 256u;

    static constexpr Types::U32 SETUP_LIST = 0u;
    static constexpr Types::U32 SETUP_STRIP = 1u;
    static constexpr Types::U32 SETUP_FAN = 2u;
    static constexpr Types::U32 SETUP_CULL_FRONT = 1u;
    static constexpr Types::U32 SETUP_CULL_BACK = 2u;
    static constexpr Types::U32 SETUP_FRONT_CLOCKWISE = 4u;
    static constexpr Types::U32 SETUP_ALWAYS_FRONT = 8u;
    static constexpr Types::U32 SETUP_LOCATIONS = 128u;
    static constexpr Types::U32 SETUP_NO_WORD = 0xFFFFFFFFu;
    static constexpr Types::U32 SETUP_SLOTS_PER_PRIMITIVE = 2u;
    static constexpr Types::U32 SETUP_GROUP = 64u;
    static constexpr Types::U32 TRIANGLE_ENTRY_WORDS = 16u;

    struct SetupParams
    {
        Types::U32 primitive;
        Types::U32 primitives;
        Types::U32 instances;
        Types::U32 unique;
        Types::U32 outputWords;
        Types::U32 locationCount;
        Types::U32 planeStride;
        Types::U32 provokingLast;
        Types::U32 cull;
        Types::U32 polygonOffset;
        Types::U32 positionWord[4];
        float viewport[6];
        float offsetScale;
        float offsetUnits;
        float offsetClamp;
        float depthMaximum;
        float wEpsilon;
        float windowLimit;
        float subpixelScale;
        Types::U32 identitySlots;
    };

    struct SetupTable
    {
        Types::U32 locationWord[SETUP_LOCATIONS];
        Types::U32 interpMode[SETUP_LOCATIONS];
    };

    static constexpr Types::U32 VERTEX_CPU_INPUTS = 1u;
    static constexpr Types::U32 VERTEX_GPU_FETCH = 2u;
    static constexpr Types::U32 FETCH_ATTRIBUTES = 32u;
    static constexpr Types::U32 FETCH_UNORM = 0u;
    static constexpr Types::U32 FETCH_SNORM = 1u;
    static constexpr Types::U32 FETCH_UINT = 2u;
    static constexpr Types::U32 FETCH_SINT = 3u;
    static constexpr Types::U32 FETCH_FLOAT = 4u;
    static constexpr Types::U32 FETCH_FIXED = 5u;

    struct VertexAttribute
    {
        Types::U64 base;
        Types::U64 pageBase;
        Types::U32 pageIndex;
        Types::U32 pageCount;
        Types::U32 size;
        Types::U32 stride;
        Types::U32 offset;
        Types::U32 regid;
        Types::U32 mask;
        Types::U32 components;
        Types::U32 bits;
        Types::U32 numeric;
        Types::U32 packed;
        Types::U32 toFloat;
        Types::U32 swap;
        Types::U32 instanced;
        Types::U32 stepRate;
        Types::U32 reserved;
    };

    struct VertexFetch
    {
        Types::U64 indexBase;
        Types::U64 indexPageBase;
        Types::U32 indexPageIndex;
        Types::U32 indexPageCount;
        Types::U32 count;
        Types::U32 instances;
        Types::U32 indexed;
        Types::U32 indexBytes;
        Types::U32 indexOffset;
        Types::U32 instanceStart;
        Types::U32 vertexIdRegid;
        Types::U32 instanceIdRegid;
        Types::U32 attributeCount;
        Types::U32 reserved;
        VertexAttribute attributes[FETCH_ATTRIBUTES];
    };

    static constexpr Types::U32 WAVE_LANES = 64u;
    static constexpr Types::U32 SIMD_LANES = 32u;

    const char* SurfaceKernels();
    const char* SetupKernel();
    Types::U64 LayoutKey(const FragmentLayout& layout);
    Types::U64 ComputeKey(const ComputeLayout& layout);
    std::string ComputeSource(const std::string& programBody, Types::U32 fullComponents, bool merged, bool simdWaves, const ComputeLayout& layout);
    std::string FragmentSource(const std::string& programBody, Types::U32 fullComponents, bool merged, Types::U32 outputMask,
                               bool dualSource, const FragmentLayout& layout);
    std::string PrepassSource(const std::string& programBody, Types::U32 fullComponents, bool merged);
}
