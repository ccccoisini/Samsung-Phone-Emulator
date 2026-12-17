#include "GpuMetalMsl.hpp"

#include "GpuDraw.hpp"
#include "Ir3Msl.hpp"

static const char* const SURFACE_COMMON = R"MSL(
#include <metal_stdlib>
using namespace metal;

struct Dm2qSurfaceLayout
{
    ulong address;
    ulong pageBase;
    uint pageCount;
    uint pageIndex;
    uint pitch;
    uint bytesPerPixel;
    uint tiled;
    uint blockWidth;
    uint blockHeight;
    uint macrotileStride;
    uint bankMask;
    uint bankShift;
    uint eightChannel;
    uint reserved;
};

struct Dm2qCopyParams
{
    Dm2qSurfaceLayout source;
    Dm2qSurfaceLayout destination;
    uint sourceX;
    uint sourceY;
    uint destinationX;
    uint destinationY;
    uint width;
    uint height;
    uint sourceSamples;
    uint destinationSamples;
    uint mode;
    uint reserved;
};

struct Dm2qFillParams
{
    Dm2qSurfaceLayout destination;
    uint x;
    uint y;
    uint width;
    uint height;
    uint byteMask;
    uint reserved;
    uchar packed[16];
};

inline uint Dm2qPixelInBlock(uint x, uint y)
{
    return (x & 1u) | ((y & 1u) << 1) | (((x & 2u) >> 1) << 2) | (((y & 2u) >> 1) << 3) | (((x & 0x1Cu) >> 2) << 4) |
           (((y & 4u) >> 2) << 7);
}

inline uint Dm2qBlockXorX(uint blockX, uint bytesPerPixel, bool eightChannel)
{
    uint channelBits = bytesPerPixel < 16u ? (blockX & (eightChannel ? 0x6u : 0x2u)) : 0u;

    return (((blockX & 1u) * 0x7u) ^ channelBits ^ ((blockX >> 1) << 3)) << 8;
}

inline uint Dm2qBlockXorY(uint blockY, uint bytesPerPixel, bool eightChannel, uint bankMask, uint bankShift)
{
    uint channelBits = (eightChannel && bytesPerPixel < 16u) ? (blockY & 0x4u) : 0u;

    return ((((blockY & 1u) * 0x6u) ^ (((blockY >> 1) & 1u) * 0x3u) ^ channelBits) << 8) | ((blockY & bankMask) << bankShift);
}

inline ulong Dm2qOffsetOf(constant Dm2qSurfaceLayout& layout, uint x, uint y)
{
    if (layout.tiled == 0u) return ulong(y) * layout.pitch + ulong(x) * layout.bytesPerPixel;

    uint blockX = x / layout.blockWidth;
    uint blockY = y / layout.blockHeight;
    bool eight = layout.eightChannel != 0u;
    uint xorMask = Dm2qBlockXorX(blockX, layout.bytesPerPixel, eight) ^
                   Dm2qBlockXorY(blockY, layout.bytesPerPixel, eight, layout.bankMask, layout.bankShift);
    ulong macrotileRow = ulong(blockY >> 2) * layout.macrotileStride * 4096ul;
    uint inBlock = Dm2qPixelInBlock(x % layout.blockWidth, y % layout.blockHeight);

    return macrotileRow + xorMask + ulong(inBlock) * layout.bytesPerPixel;
}

inline device uchar* Dm2qPixel(constant Dm2qSurfaceLayout& layout, device const ulong* pages, uint x, uint y)
{
    ulong iova = layout.address + Dm2qOffsetOf(layout, x, y);
    ulong page = (iova - layout.pageBase) >> 12;

    if (page >= layout.pageCount) return nullptr;

    ulong host = pages[layout.pageIndex + page];

    if (host == 0ul) return nullptr;

    return reinterpret_cast<device uchar*>(host + (iova & 4095ul));
}
)MSL";

static const char* const SURFACE_KERNELS = R"MSL(

kernel void Dm2qCopySurface(constant Dm2qCopyParams& params [[buffer(0)]], device const ulong* pages [[buffer(1)]],
                            uint2 position [[thread_position_in_grid]])
{
    if (position.x >= params.width || position.y >= params.height) return;

    uint bytes = params.destination.bytesPerPixel;
    uint sourceRow = params.sourceY + position.y;
    uint destinationRow = params.destinationY + position.y;
    uint sourceColumn = (params.sourceX + position.x) * params.sourceSamples;
    uint destinationColumn = (params.destinationX + position.x) * params.destinationSamples;
    uchar value[16];

    for (uint byte = 0u; byte < bytes; ++byte)
    {
        if (params.mode != 2u)
        {
            device uchar* source = Dm2qPixel(params.source, pages, sourceColumn, sourceRow);
            value[byte] = source != nullptr ? source[byte] : uchar(0);
            continue;
        }

        uint sum = 0u;

        for (uint sample = 0u; sample < params.sourceSamples; ++sample)
        {
            device uchar* source = Dm2qPixel(params.source, pages, sourceColumn + sample, sourceRow);
            sum += source != nullptr ? uint(source[byte]) : 0u;
        }

        value[byte] = uchar((sum + params.sourceSamples / 2u) / params.sourceSamples);
    }

    for (uint sample = 0u; sample < params.destinationSamples; ++sample)
    {
        device uchar* destination = Dm2qPixel(params.destination, pages, destinationColumn + sample, destinationRow);

        if (destination == nullptr) continue;

        for (uint byte = 0u; byte < bytes; ++byte) destination[byte] = value[byte];
    }
}

kernel void Dm2qFillSurface(constant Dm2qFillParams& params [[buffer(0)]], device const ulong* pages [[buffer(1)]],
                            uint2 position [[thread_position_in_grid]])
{
    if (position.x >= params.width || position.y >= params.height) return;

    device uchar* destination = Dm2qPixel(params.destination, pages, params.x + position.x, params.y + position.y);

    if (destination == nullptr) return;

    for (uint byte = 0u; byte < params.destination.bytesPerPixel; ++byte)
    {
        if (((params.byteMask >> byte) & 1u) != 0u) destination[byte] = params.packed[byte];
    }
}
)MSL";

static const char* const DRAW_TYPES = R"MSL(
struct Dm2qImage
{
    Dm2qSurfaceLayout layout;
    uint width;
    uint height;
    uint depth;
    uint elements;
    uint startOffset;
    uint arrayPitchLow;
    uint arrayPitchHigh;
    uint bytes;
    uint components;
    uint packedBits;
    uint numeric;
    uint swap;
    uint buffer;
    uint valid;
    uint alpha;
    uint reserved;
};

struct Dm2qTexture
{
    Dm2qSurfaceLayout layout;
    uint width;
    uint height;
    uint format;
    uint srgb;
    uint swizzle[4];
    uint valid;
    uint arrayPitchLow;
    uint arrayPitchHigh;
    uint layers;
    uint rawBits;
    uint rawComponents;
    uint rawSigned;
    uint volume;
    uint levelCount;
    uint firstLevel;
    uint packedBits;
    uint packedNumeric;
    uint packedBytes;
    uint native;
    uint reservedNative;
};

struct Dm2qLevel
{
    Dm2qSurfaceLayout layout;
    uint width;
    uint height;
    uint reserved[2];
};

struct Dm2qSampler
{
    uint wrapS;
    uint wrapT;
    uint magLinear;
    uint minLinear;
    uint unnormalized;
    float lodBias;
    uint wrapR;
    uint mipLinear;
    float minLod;
    float maxLod;
    uint native;
    uint reservedNative;
};

struct Dm2qUbo
{
    uint addressLow;
    uint addressHigh;
    uint pageBaseLow;
    uint pageBaseHigh;
    uint size;
    uint pageIndex;
    uint pageCount;
    uint valid;
};

struct Dm2qSamplingTables
{
    Dm2qTexture textures[32];
    Dm2qSampler samplers[32];
    Dm2qUbo ubos[16];
    Dm2qLevel levels[256];
};

struct Dm2qFragmentInterface
{
    uint ij[6];
    uint fragCoordRegid;
    uint fragDepthRegid;
    uint depthMode;
    uint depthBase;
    uint depthPitch;
    uint depthControl;
    uint depthOutputRegid;
    float depthClampMin;
    float depthClampMax;
    uint stencilBytes;
    uint stencilBase;
    uint stencilPitch;
    uint stencilControl;
    uint stencilReference;
    uint stencilMask;
    uint stencilWriteMask;
    uint faceRegid;
    int offsetX;
    int offsetY;
    uint planeStride;
    uint prefetchCount;
    uint regidNone;
    uint samples;
    uint prefetchSource[4];
    uint prefetchTexture[4];
    uint prefetchSampler[4];
    uint prefetchDestination[4];
    uint prefetchMask[4];
    uint prefetchHalf[4];
    uint outputRegid[8];
    uint outputHalf[8];
    Dm2qSamplingTables tables;
};

struct Dm2qVertexParams
{
    float width;
    float height;
    float offsetX;
    float offsetY;
    float scaleX;
    float shiftX;
    float shiftY;
    uint sample;
};

struct Dm2qVertexOut
{
    float4 position [[position]];
    uint sample [[flat]];
};

struct Dm2qFragmentIn
{
    float4 position [[position]];
    uint sample [[flat]];
};

struct Dm2qTriangle
{
    int vx[3];
    int vy[3];
    float inverseW[3];
    float windowZ[3];
    uint backFacing;
    float depthScale[3];
};

inline float dm2q_interpolate_depth(device const float* scaled, long edge1, long edge2)
{
    return fma(float(edge1), scaled[1], fma(float(edge2), scaled[2], scaled[0]));
}

inline long dm2q_edge(long ax, long ay, long bx, long by, long px, long py)
{
    return (bx - ax) * (py - ay) - (by - ay) * (px - ax);
}
)MSL";

static const char* const SAMPLING_RUNTIME = R"MSL(
struct Dm2qMemory
{
    device const ulong* pages;
    constant Dm2qSamplingTables* tables;
    thread const array<texture2d_array<float>, 32>* nativeTextures;
    thread const array<texture3d<float>, 32>* nativeVolumes;
    thread const array<sampler, 16>* nativeSamplers;
};

inline float4 dm2q_depth_texel(float4 bytes)
{
    uint3 value = uint3(rint(bytes.xyz * 255.0f));
    uint depth = value.x | (value.y << 8) | (value.z << 16);

    return float4(float(depth) / 16777215.0f, bytes.w, 0.0f, 1.0f);
}

inline Dm2qMemory dm2q_memory(thread Dm2qState& state)
{
    Dm2qMemory memory;

    memory.pages = state.pages;
    memory.tables = state.tables;
    memory.nativeTextures = state.nativeTextures;
    memory.nativeVolumes = state.nativeVolumes;
    memory.nativeSamplers = state.nativeSamplers;

    return memory;
}

inline uint dm2q_cube_face(thread float& u, thread float& v, float r)
{
    float ax = fabs(u);
    float ay = fabs(v);
    float aw = fabs(r);
    float major = 1.0f;
    float sc = 0.0f;
    float tc = 0.0f;
    uint face = 0u;

    if (ax >= ay && ax >= aw)
    {
        face = u >= 0.0f ? 0u : 1u;
        major = ax;
        sc = u >= 0.0f ? -r : r;
        tc = -v;
    }
    else if (ay >= aw)
    {
        face = v >= 0.0f ? 2u : 3u;
        major = ay;
        sc = u;
        tc = v >= 0.0f ? r : -r;
    }
    else
    {
        face = r >= 0.0f ? 4u : 5u;
        major = aw;
        sc = r >= 0.0f ? u : -u;
        tc = -v;
    }

    float scale = major > 0.0f ? 0.5f / major : 0.0f;

    u = sc * scale + 0.5f;
    v = tc * scale + 0.5f;

    return face;
}

inline int dm2q_wrap(int coordinate, int size, uint mode, thread bool& border)
{
    border = false;

    if (mode == 0u)
    {
        int wrapped = coordinate % size;

        return wrapped < 0 ? wrapped + size : wrapped;
    }

    if (mode == 2u)
    {
        int period = 2 * size;
        int wrapped = coordinate % period;

        if (wrapped < 0) wrapped += period;

        return wrapped < size ? wrapped : period - 1 - wrapped;
    }

    if (mode == 4u)
    {
        int mirrored = coordinate < 0 ? -1 - coordinate : coordinate;

        return mirrored >= size ? size - 1 : mirrored;
    }

    if (mode == 3u && (coordinate < 0 || coordinate >= size))
    {
        border = true;

        return 0;
    }

    return clamp(coordinate, 0, size - 1);
}

inline float dm2q_srgb(float value);

inline uint dm2q_extract(thread const uchar* data, uint shift, uint bits)
{
    uint first = shift >> 3;
    ulong window = 0ul;

    for (uint byte = 0u; byte < 5u && first + byte < 16u; ++byte) window |= ulong(data[first + byte]) << (byte * 8u);

    ulong value = window >> (shift & 7u);

    return bits >= 32u ? uint(value) : uint(value) & ((1u << bits) - 1u);
}

inline float dm2q_small_float(uint value, uint mantissaBits)
{
    uint mantissa = value & ((1u << mantissaBits) - 1u);
    uint exponent = (value >> mantissaBits) & 31u;
    float scale = float(1u << mantissaBits);

    if (exponent == 0u) return ldexp(float(mantissa) / scale, -14);
    if (exponent == 31u) return mantissa == 0u ? INFINITY : NAN;

    return ldexp(1.0f + float(mantissa) / scale, int(exponent) - 15);
}

inline float4 dm2q_unpack_bits(uint packedBits, uint numeric, uint components, thread const uchar* data)
{
    float4 rgba = float4(0.0f, 0.0f, 0.0f, 1.0f);
    uint shift = 0u;

    for (uint component = 0u; component < components && component < 4u; ++component)
    {
        uint bits = (packedBits >> (component * 8u)) & 0xffu;
        uint value = dm2q_extract(data, shift, bits);
        uint range = bits >= 32u ? 0xffffffffu : (1u << bits) - 1u;

        if (numeric == 1u)
        {
            int extended = bits >= 32u ? int(value) : int(value << (32u - bits)) >> (32u - bits);

            rgba[component] = max(float(extended) / float(range >> 1), -1.0f);
        }
        else if (numeric == 2u)
        {
            rgba[component] = bits == 16u ? float(as_type<half>(ushort(value))) : as_type<float>(value);
        }
        else if (numeric == 3u)
        {
            rgba[component] = dm2q_small_float(value, bits - 5u);
        }
        else
        {
            rgba[component] = float(value) / float(range);
        }

        shift += bits;
    }

    if (numeric == 4u) rgba = float4(0.0f, 0.0f, 0.0f, rgba.x);

    return rgba;
}

inline float4 dm2q_unpack(constant Dm2qTexture& texture, thread const uchar* data)
{
    return dm2q_unpack_bits(texture.packedBits, texture.packedNumeric, texture.rawComponents, data);
}

inline float4 dm2q_texel(Dm2qMemory s,constant Dm2qTexture& texture, constant Dm2qSampler& sampler, constant Dm2qLevel& level, int x, int y,
                         uint layer)
{
    bool borderX = false;
    bool borderY = false;
    int wrappedX = dm2q_wrap(x, int(level.width), sampler.wrapS, borderX);
    int wrappedY = dm2q_wrap(y, int(level.height), sampler.wrapT, borderY);

    if (borderX || borderY) return float4(0.0f);

    ulong arrayPitch = (ulong(texture.arrayPitchHigh) << 32) | ulong(texture.arrayPitchLow);
    ulong iova = level.layout.address + arrayPitch * ulong(layer) + Dm2qOffsetOf(level.layout, uint(wrappedX), uint(wrappedY));
    ulong page = (iova - level.layout.pageBase) >> 12;

    if (page >= ulong(level.layout.pageCount)) return float4(0.0f);

    ulong host = s.pages[level.layout.pageIndex + page];

    if (host == 0ul) return float4(0.0f);

    device const uchar* pixel = reinterpret_cast<device const uchar*>(host + (iova & 4095ul));
    float4 rgba;

    if (texture.format == 1u)
    {
        uint packed = uint(pixel[0]) | (uint(pixel[1]) << 8) | (uint(pixel[2]) << 16) | (uint(pixel[3]) << 24);

        rgba = float4(float(packed & 0x3ffu) / 1023.0f, float((packed >> 10) & 0x3ffu) / 1023.0f, float((packed >> 20) & 0x3ffu) / 1023.0f,
                      float(packed >> 30) / 3.0f);
    }
    else if (texture.format == 2u)
    {
        rgba = float4(float(pixel[0]) / 255.0f, 0.0f, 0.0f, 1.0f);
    }
    else if (texture.format == 3u)
    {
        for (uint component = 0u; component < 4u; ++component)
        {
            uint value = uint(pixel[component * 2u]) | (uint(pixel[component * 2u + 1u]) << 8);

            rgba[component] = texture.srgb != 0u ? float(value >> 8) / 255.0f : float(value) / 65535.0f;
        }
    }
    else if (texture.format == 4u)
    {
        uchar data[16];

        for (uint byte = 0u; byte < 16u; ++byte) data[byte] = byte < texture.packedBytes ? pixel[byte] : uchar(0);

        rgba = dm2q_unpack(texture, data);
    }
    else
    {
        rgba = float4(float(pixel[0]) / 255.0f, float(pixel[1]) / 255.0f, float(pixel[2]) / 255.0f, float(pixel[3]) / 255.0f);
    }

    if (texture.srgb != 0u)
    {
        rgba.x = dm2q_srgb(rgba.x);
        rgba.y = dm2q_srgb(rgba.y);
        rgba.z = dm2q_srgb(rgba.z);
    }

    return rgba;
}

inline uint dm2q_fetch_bits(thread const uchar* data, uint shift, uint bits)
{
    uint value = 0u;

    for (uint bit = 0u; bit < bits; ++bit)
    {
        uint at = shift + bit;

        value |= uint((data[at >> 3] >> (at & 7u)) & 1u) << bit;
    }

    return value;
}

inline device const uchar* dm2q_linear_byte(constant Dm2qSurfaceLayout& layout, device const ulong* pages, ulong iova)
{
    ulong page = (iova - layout.pageBase) >> 12;

    if (iova < layout.pageBase || page >= layout.pageCount) return nullptr;

    ulong host = pages[layout.pageIndex + uint(page)];

    return host != 0ul ? reinterpret_cast<device const uchar*>(host + (iova & 4095ul)) : nullptr;
}

inline bool dm2q_linear_read(constant Dm2qSurfaceLayout& layout, device const ulong* pages, ulong offset, uint bytes, thread uchar* out)
{
    ulong iova = layout.address + offset;

    if ((iova & 4095ul) + ulong(bytes) <= 4096ul)
    {
        device const uchar* host = dm2q_linear_byte(layout, pages, iova);

        if (host == nullptr) return false;

        for (uint byte = 0u; byte < bytes; ++byte) out[byte] = host[byte];

        return true;
    }

    for (uint byte = 0u; byte < bytes; ++byte)
    {
        device const uchar* host = dm2q_linear_byte(layout, pages, iova + ulong(byte));

        if (host == nullptr) return false;

        out[byte] = *host;
    }

    return true;
}

inline void dm2q_fetch_buffer(Dm2qMemory s, constant Dm2qTexture& texture, int x, thread uint4& raw, thread float4& value)
{
    uint bytes = texture.packedBytes;

    if (x < 0 || bytes == 0u || bytes > 16u || ulong(uint(x) + 1u) * ulong(bytes) > ulong(texture.width)) return;

    uchar data[16];

    if (!dm2q_linear_read(texture.layout, s.pages, ulong(uint(x)) * ulong(bytes), bytes, data)) return;

    uint4 components = uint4(0u, 0u, 0u, 1u);
    float4 rgba = dm2q_unpack_bits(texture.packedBits, texture.packedNumeric, texture.rawComponents, data);
    uint shift = 0u;

    for (uint component = 0u; component < texture.rawComponents && component < 4u; ++component)
    {
        uint width = (texture.packedBits >> (component * 8u)) & 0xffu;
        uint bits = dm2q_extract(data, shift, width);

        if (texture.rawSigned != 0u && width < 32u && ((bits >> (width - 1u)) & 1u) != 0u) bits |= ~((1u << width) - 1u);

        components[component] = bits;

        if (texture.rawBits != 0u) rgba[component] = texture.rawSigned != 0u ? float(int(bits)) : float(bits);

        shift += width;
    }

    for (uint component = 0u; component < 4u; ++component)
    {
        uint swizzle = texture.swizzle[component];

        raw[component] = swizzle < 4u ? components[swizzle] : (swizzle == 5u ? 1u : 0u);
        value[component] = swizzle < 4u ? rgba[swizzle] : (swizzle == 5u ? 1.0f : 0.0f);
    }
}

inline void dm2q_fetch(Dm2qMemory s, uint slot, int x, int y, int z, thread uint4& raw, thread float4& value)
{
    raw = uint4(0u);
    value = float4(0.0f);

    if (slot >= 32u) return;

    constant Dm2qTexture& texture = s.tables->textures[slot];

    if (texture.valid == 0u) return;
    if (texture.format == 15u)
    {
        if (y == 0 && z == 0) dm2q_fetch_buffer(s, texture, x, raw, value);

        return;
    }
    if (x < 0 || y < 0 || z < 0 || x >= int(texture.width) || y >= int(texture.height) || z >= int(max(texture.layers, 1u))) return;

    if (DM2Q_NATIVE_ONLY || (s.nativeTextures != nullptr && texture.native != 0u))
    {
        float4 rgba = texture.volume == 1u ? (*s.nativeVolumes)[slot].read(uint3(uint(x), uint(y), uint(z)), 0u)
                                           : (*s.nativeTextures)[slot].read(uint2(uint(x), uint(y)), uint(z), 0u);

        if (texture.native == 2u) rgba = dm2q_depth_texel(rgba);
        uint4 unswizzled = uint4(clamp(rgba, 0.0f, 1.0f) * 255.0f + 0.5f);

        for (uint component = 0u; component < 4u; ++component)
        {
            uint swizzle = texture.swizzle[component];

            raw[component] = swizzle < 4u ? unswizzled[swizzle] : (swizzle == 5u ? 1u : 0u);
            value[component] = swizzle < 4u ? rgba[swizzle] : (swizzle == 5u ? 1.0f : 0.0f);
        }

        return;
    }

    ulong arrayPitch = (ulong(texture.arrayPitchHigh) << 32) | ulong(texture.arrayPitchLow);
    ulong iova = texture.layout.address + arrayPitch * ulong(z) + Dm2qOffsetOf(texture.layout, uint(x), uint(y));
    uint bytes = (texture.format == 16u || texture.format == 4u) ? texture.packedBytes : (texture.format == 2u ? 1u : (texture.format == 3u ? 8u : 4u));
    uchar data[16];

    for (uint byte = 0u; byte < bytes && byte < 16u; ++byte)
    {
        ulong address = iova + byte;
        ulong page = (address - texture.layout.pageBase) >> 12;

        if (page >= ulong(texture.layout.pageCount)) return;

        ulong host = s.pages[texture.layout.pageIndex + page];

        if (host == 0ul) return;

        data[byte] = *reinterpret_cast<device const uchar*>(host + (address & 4095ul));
    }

    uint4 unswizzled = uint4(0u, 0u, 0u, 1u);
    float4 rgba = float4(0.0f, 0.0f, 0.0f, 1.0f);

    if (texture.format == 16u)
    {
        uint shift = 0u;

        for (uint component = 0u; component < texture.rawComponents && component < 4u; ++component)
        {
            uint width = (texture.packedBits >> (component * 8u)) & 0xffu;
            uint bits = dm2q_extract(data, shift, width);

            if (texture.rawSigned != 0u && width < 32u && ((bits >> (width - 1u)) & 1u) != 0u) bits |= ~((1u << width) - 1u);

            unswizzled[component] = bits;
            rgba[component] = texture.rawSigned != 0u ? float(int(bits)) : float(bits);
            shift += width;
        }
    }
    else
    {
        if (texture.format == 1u)
        {
            uint packed = uint(data[0]) | (uint(data[1]) << 8) | (uint(data[2]) << 16) | (uint(data[3]) << 24);

            rgba = float4(float(packed & 0x3ffu) / 1023.0f, float((packed >> 10) & 0x3ffu) / 1023.0f, float((packed >> 20) & 0x3ffu) / 1023.0f,
                          float(packed >> 30) / 3.0f);
        }
        else if (texture.format == 2u)
        {
            rgba = float4(float(data[0]) / 255.0f, 0.0f, 0.0f, 1.0f);
        }
        else if (texture.format == 3u)
        {
            for (uint component = 0u; component < 4u; ++component)
            {
                uint decoded = uint(data[component * 2u]) | (uint(data[component * 2u + 1u]) << 8);

                rgba[component] = texture.srgb != 0u ? float(decoded >> 8) / 255.0f : float(decoded) / 65535.0f;
                unswizzled[component] = decoded >> 8;
            }
        }
        else if (texture.format == 4u)
        {
            rgba = dm2q_unpack(texture, data);
        }
        else
        {
            rgba = float4(float(data[0]) / 255.0f, float(data[1]) / 255.0f, float(data[2]) / 255.0f, float(data[3]) / 255.0f);
        }

        if (texture.srgb != 0u)
        {
            rgba.x = dm2q_srgb(rgba.x);
            rgba.y = dm2q_srgb(rgba.y);
            rgba.z = dm2q_srgb(rgba.z);
        }

        if (texture.format != 3u)
        {
            for (uint component = 0u; component < 4u; ++component) unswizzled[component] = uint(clamp(rgba[component], 0.0f, 1.0f) * 255.0f + 0.5f);
        }
    }

    for (uint component = 0u; component < 4u; ++component)
    {
        uint swizzle = texture.swizzle[component];

        raw[component] = swizzle < 4u ? unswizzled[swizzle] : (swizzle == 5u ? 1u : 0u);
        value[component] = swizzle < 4u ? rgba[swizzle] : (swizzle == 5u ? 1.0f : 0.0f);
    }
}

inline uint dm2q_buffer_element(Dm2qMemory s, uint slot, int index, uint elementBytes)
{
    constant Dm2qTexture& texture = s.tables->textures[slot];

    if (texture.valid == 0u || texture.format != 15u || index < 0) return 0u;

    ulong offset = ulong(index) * ulong(elementBytes);

    if (offset + ulong(elementBytes) > ulong(texture.width)) return 0u;

    ulong iova = texture.layout.address + offset;

    if (elementBytes == 4u && (iova & 3ul) == 0ul)
    {
        device const uchar* host = dm2q_linear_byte(texture.layout, s.pages, iova);

        return host != nullptr ? *reinterpret_cast<device const uint*>(host) : 0u;
    }

    uchar data[4] = { 0, 0, 0, 0 };

    if (elementBytes > 4u || !dm2q_linear_read(texture.layout, s.pages, offset, elementBytes, data)) return 0u;

    return uint(data[0]) | (uint(data[1]) << 8) | (uint(data[2]) << 16) | (uint(data[3]) << 24);
}

inline uint dm2q_ubo_read(Dm2qMemory s, uint slot, uint byteOffset)
{
    constant Dm2qUbo& ubo = s.tables->ubos[slot];

    if (ubo.valid == 0u || ulong(byteOffset) + 4ul > ulong(ubo.size)) return 0u;

    ulong iova = ((ulong(ubo.addressHigh) << 32) | ulong(ubo.addressLow)) + ulong(byteOffset);
    ulong page = (iova - ((ulong(ubo.pageBaseHigh) << 32) | ulong(ubo.pageBaseLow))) >> 12;

    if (page >= ulong(ubo.pageCount)) return 0u;

    ulong host = s.pages[ubo.pageIndex + page];

    if (host == 0ul) return 0u;

    return *reinterpret_cast<device const uint*>(host + (iova & 4095ul));
}

inline float dm2q_srgb(float value)
{
    if (value <= 0.04045f) return value / 12.92f;

    return pow((value + 0.055f) / 1.055f, 2.4f);
}

inline float4 dm2q_filter_slice(Dm2qMemory s,constant Dm2qTexture& texture, constant Dm2qSampler& sampler, constant Dm2qLevel& level,
                                 uint layer, float u, float v, bool linear)
{
    float x = sampler.unnormalized != 0u ? u : u * float(level.width);
    float y = sampler.unnormalized != 0u ? v : v * float(level.height);
    float fx = linear ? floor(x - 0.5f) : floor(x);
    float fy = linear ? floor(y - 0.5f) : floor(y);
    int ix = int(fx);
    int iy = int(fy);
    uint tapCount = linear ? 4u : 1u;
    float4 taps[4];

    for (uint tap = 0u; tap < tapCount; ++tap) taps[tap] = dm2q_texel(s, texture, sampler, level, ix + int(tap & 1u), iy + int(tap >> 1), layer);

    if (!linear) return taps[0];

    float ax = x - 0.5f - fx;
    float ay = y - 0.5f - fy;
    float4 top = taps[0] + (taps[1] - taps[0]) * ax;
    float4 bottom = taps[2] + (taps[3] - taps[2]) * ax;

    return top + (bottom - top) * ay;
}

inline uint dm2q_cube_base(constant Dm2qTexture& texture, float a)
{
    uint cubes = max(texture.layers / 6u, 1u);

    return isfinite(a) ? uint(clamp(floor(a + 0.5f), 0.0f, float(cubes - 1u))) * 6u : 0u;
}

inline float4 dm2q_filter_level(Dm2qMemory s,constant Dm2qTexture& texture, constant Dm2qSampler& sampler, uint levelIndex, float u, float v,
                                 float r, float a, bool linear)
{
    if (levelIndex >= 256u) return float4(0.0f);

    constant Dm2qLevel& level = s.tables->levels[levelIndex];
    uint layers = max(texture.layers, 1u);
    uint slices[2] = { 0u, 0u };
    bool borders[2] = { false, false };
    uint sliceCount = 1u;
    float az = 0.0f;

    if (texture.volume == 2u)
    {
        slices[0] = dm2q_cube_base(texture, a) + dm2q_cube_face(u, v, r);
    }
    else if (texture.volume == 0u || layers <= 1u)
    {
        if (texture.volume == 0u && isfinite(r)) slices[0] = uint(clamp(floor(r + 0.5f), 0.0f, float(layers - 1u)));
    }
    else
    {
        int depth = int(layers);
        float z = sampler.unnormalized != 0u ? r : r * float(depth);

        if (!linear)
        {
            slices[0] = uint(dm2q_wrap(int(floor(z)), depth, sampler.wrapR, borders[0]));
        }
        else
        {
            float fz = floor(z - 0.5f);

            az = z - 0.5f - fz;
            slices[0] = uint(dm2q_wrap(int(fz), depth, sampler.wrapR, borders[0]));
            slices[1] = uint(dm2q_wrap(int(fz) + 1, depth, sampler.wrapR, borders[1]));
            sliceCount = 2u;
        }
    }

    float4 values[2] = { float4(0.0f), float4(0.0f) };

    for (uint slice = 0u; slice < sliceCount; ++slice)
    {
        if (!borders[slice]) values[slice] = dm2q_filter_slice(s, texture, sampler, level, slices[slice], u, v, linear);
    }

    return sliceCount == 2u ? values[0] + (values[1] - values[0]) * az : values[0];
}

inline float dm2q_saturate_coordinate(float value)
{
    return isnan(value) ? 0.0f : clamp(value, -65536.0f, 65536.0f);
}

inline float4 dm2q_sample3(Dm2qMemory s, uint slot, uint samplerSlot, float u, float v, float r, float a, float lod)
{
    if (slot >= 32u || samplerSlot >= 32u) return float4(0.0f);

    constant Dm2qTexture& texture = s.tables->textures[slot];
    constant Dm2qSampler& sampler = s.tables->samplers[samplerSlot];

    if (texture.valid == 0u || texture.levelCount == 0u) return float4(0.0f);

    u = dm2q_saturate_coordinate(u);
    v = dm2q_saturate_coordinate(v);
    r = dm2q_saturate_coordinate(r);

    bool depthNative = texture.native == 2u && sampler.minLinear == 0u && sampler.magLinear == 0u && sampler.mipLinear == 0u;

    if (DM2Q_NATIVE_ONLY || (s.nativeTextures != nullptr && (texture.native == 1u || depthNative) && sampler.native < 16u))
    {
        uint layer = 0u;
        float4 native;

        if (texture.volume == 1u)
        {
            native = (*s.nativeVolumes)[slot].sample((*s.nativeSamplers)[sampler.native], float3(u, v, r), level(lod + sampler.lodBias));
        }
        else
        {
            if (texture.volume == 2u) layer = dm2q_cube_base(texture, a) + dm2q_cube_face(u, v, r);
            else if (isfinite(r)) layer = uint(clamp(floor(r + 0.5f), 0.0f, float(max(texture.layers, 1u) - 1u)));

            native = (*s.nativeTextures)[slot].sample((*s.nativeSamplers)[sampler.native], float2(u, v), layer, level(lod + sampler.lodBias));
        }

        if (texture.native == 2u) native = dm2q_depth_texel(native);

        float4 swizzled;

        for (uint component = 0u; component < 4u; ++component)
        {
            uint swizzle = texture.swizzle[component];

            swizzled[component] = swizzle < 4u ? native[swizzle] : (swizzle == 5u ? 1.0f : 0.0f);
        }

        return swizzled;
    }

    float biased = lod + sampler.lodBias;
    bool minifying = biased > 0.0f;
    bool linear = minifying ? sampler.minLinear != 0u : sampler.magLinear != 0u;
    float highest = min(sampler.maxLod, float(texture.levelCount - 1u));
    float clamped = max(min(minifying ? biased : 0.0f, highest), min(sampler.minLod, highest));
    uint levels[2] = { 0u, 0u };
    uint levelPasses = 1u;
    float fraction = 0.0f;

    if (sampler.unnormalized != 0u || !minifying || texture.levelCount == 1u)
    {
        levels[0] = 0u;
    }
    else if (sampler.mipLinear == 0u)
    {
        levels[0] = min(uint(floor(clamped + 0.5f)), texture.levelCount - 1u);
    }
    else
    {
        levels[0] = min(uint(floor(clamped)), texture.levelCount - 1u);
        levels[1] = min(levels[0] + 1u, texture.levelCount - 1u);
        fraction = clamped - floor(clamped);
        levelPasses = 2u;
    }

    float4 filtered[2] = { float4(0.0f), float4(0.0f) };

    for (uint pass = 0u; pass < levelPasses; ++pass) filtered[pass] = dm2q_filter_level(s, texture, sampler, texture.firstLevel + levels[pass], u, v, r, a, linear);

    float4 raw = levelPasses == 2u ? filtered[0] + (filtered[1] - filtered[0]) * fraction : filtered[0];

    float4 result;

    for (uint component = 0u; component < 4u; ++component)
    {
        uint swizzle = texture.swizzle[component];

        result[component] = swizzle < 4u ? raw[swizzle] : (swizzle == 5u ? 1.0f : 0.0f);
    }

    return result;
}

inline float4 dm2q_sample3(thread Dm2qState& s, uint slot, uint samplerSlot, float u, float v, float r, float a, float lod)
{
    return dm2q_sample3(dm2q_memory(s), slot, samplerSlot, u, v, r, a, lod);
}

inline float4 dm2q_native_gather(texture2d_array<float> texture, sampler state, float2 coordinate, uint layer, uint channel)
{
    switch (channel)
    {
        case 0u: return texture.gather(state, coordinate, layer, int2(0), component::x);
        case 1u: return texture.gather(state, coordinate, layer, int2(0), component::y);
        case 2u: return texture.gather(state, coordinate, layer, int2(0), component::z);
        default: return texture.gather(state, coordinate, layer, int2(0), component::w);
    }
}

inline float4 dm2q_gather(Dm2qMemory s, uint slot, uint samplerSlot, float u, float v, float r, float a, uint component)
{
    if (slot >= 32u || samplerSlot >= 32u || component >= 4u) return float4(0.0f);

    constant Dm2qTexture& texture = s.tables->textures[slot];
    constant Dm2qSampler& sampler = s.tables->samplers[samplerSlot];

    if (texture.valid == 0u || texture.levelCount == 0u) return float4(0.0f);

    u = dm2q_saturate_coordinate(u);
    v = dm2q_saturate_coordinate(v);
    r = dm2q_saturate_coordinate(r);

    uint swizzle = texture.swizzle[component];

    if (swizzle >= 4u) return float4(swizzle == 5u ? 1.0f : 0.0f);

    uint layer = 0u;

    if (texture.volume == 2u) layer = dm2q_cube_base(texture, a) + dm2q_cube_face(u, v, r);
    else if (texture.volume == 0u && isfinite(r)) layer = uint(clamp(floor(r + 0.5f), 0.0f, float(max(texture.layers, 1u) - 1u)));

    if (DM2Q_NATIVE_ONLY || (s.nativeTextures != nullptr && texture.native == 1u && sampler.native < 16u && texture.volume != 1u))
    {
        return dm2q_native_gather((*s.nativeTextures)[slot], (*s.nativeSamplers)[sampler.native], float2(u, v), layer, swizzle);
    }

    if (texture.firstLevel >= 256u) return float4(0.0f);

    constant Dm2qLevel& level = s.tables->levels[texture.firstLevel];
    float x = sampler.unnormalized != 0u ? u : u * float(level.width);
    float y = sampler.unnormalized != 0u ? v : v * float(level.height);
    int ix = int(floor(x - 0.5f));
    int iy = int(floor(y - 0.5f));
    const int offsets[8] = { 0, 1, 1, 1, 1, 0, 0, 0 };
    float4 result;

    for (uint tap = 0u; tap < 4u; ++tap)
    {
        float4 texel = dm2q_texel(s, texture, sampler, level, ix + offsets[tap * 2u], iy + offsets[tap * 2u + 1u], layer);

        result[tap] = texel[swizzle];
    }

    return result;
}

inline float4 dm2q_gather(thread Dm2qState& s, uint slot, uint samplerSlot, float u, float v, float r, float a, uint component)
{
    return dm2q_gather(dm2q_memory(s), slot, samplerSlot, u, v, r, a, component);
}

inline float4 dm2q_sample(thread Dm2qState& s, uint slot, uint samplerSlot, float u, float v, float lod)
{
    return dm2q_sample3(dm2q_memory(s), slot, samplerSlot, u, v, 0.0f, 0.0f, lod);
}

inline void dm2q_fetch(thread Dm2qState& s, uint slot, int x, int y, int z, thread uint4& raw, thread float4& value)
{
    dm2q_fetch(dm2q_memory(s), slot, x, y, z, raw, value);
}

inline uint dm2q_buffer_element(thread Dm2qState& s, uint slot, int index, uint elementBytes)
{
    return dm2q_buffer_element(dm2q_memory(s), slot, index, elementBytes);
}

inline uint dm2q_ubo_read(thread Dm2qState& s, uint slot, uint byteOffset)
{
    return dm2q_ubo_read(dm2q_memory(s), slot, byteOffset);
}

inline float dm2q_quad_lod(constant Dm2qSamplingTables* tables, uint slot, float u, float v)
{
    float width = slot < 32u ? float(tables->textures[slot].width) : 0.0f;
    float height = slot < 32u ? float(tables->textures[slot].height) : 0.0f;
    float u0 = quad_broadcast(u, 0u);
    float u1 = quad_broadcast(u, 1u);
    float u2 = quad_broadcast(u, 2u);
    float v0 = quad_broadcast(v, 0u);
    float v1 = quad_broadcast(v, 1u);
    float v2 = quad_broadcast(v, 2u);
    float dudx = (u1 - u0) * width;
    float dvdx = (v1 - v0) * height;
    float dudy = (u2 - u0) * width;
    float dvdy = (v2 - v0) * height;
    float rho = max(sqrt(dudx * dudx + dvdx * dvdx), sqrt(dudy * dudy + dvdy * dvdy));

    return rho > 0.0f ? log2(rho) : -128.0f;
}

inline float dm2q_output_component(thread Dm2qState& s, uint alias, uint regid, bool half16)
{
    if (alias < 32u && ((s.rtAliasValid >> alias) & 1u) != 0u)
    {
        uint value = s.rtAliasValue[alias];

        return half16 ? dm2q_h2f(value & 0xffffu) : as_type<float>(value);
    }

    return half16 ? dm2q_h2f(uint(dm2q_read_half(s, regid))) : as_type<float>(dm2q_read_full(s, regid));
}

inline float4 dm2q_output(thread Dm2qState& s, uint target, uint outputRegid, bool half16)
{
    return float4(dm2q_output_component(s, target * 4u, outputRegid, half16), dm2q_output_component(s, target * 4u + 1u, outputRegid + 1u, half16),
                  dm2q_output_component(s, target * 4u + 2u, outputRegid + 2u, half16),
                  dm2q_output_component(s, target * 4u + 3u, outputRegid + 3u, half16));
}

inline bool dm2q_depth_compare(uint function, float incoming, float stored)
{
    switch (function)
    {
        case 0u: return false;
        case 1u: return incoming < stored;
        case 2u: return incoming == stored;
        case 3u: return incoming <= stored;
        case 4u: return incoming > stored;
        case 5u: return incoming != stored;
        case 6u: return incoming >= stored;
        default: return true;
    }
}

inline bool dm2q_depth_test(device uchar* texel, constant Dm2qFragmentInterface& face, float z, bool write)
{
    if ((face.depthControl & 32u) != 0u) z = clamp(z, face.depthClampMin, face.depthClampMax);

    float quantized = z;
    float stored = 0.0f;

    if (face.depthMode == 1u)
    {
        quantized = floor(fma(clamp(z, 0.0f, 1.0f), 65535.0f, 0.5f));
        stored = float(uint(texel[0]) | (uint(texel[1]) << 8));
    }
    else if (face.depthMode == 2u)
    {
        quantized = floor(fma(clamp(z, 0.0f, 1.0f), 16777215.0f, 0.5f));
        stored = float(uint(texel[0]) | (uint(texel[1]) << 8) | (uint(texel[2]) << 16));
    }
    else
    {
        stored = as_type<float>(uint(texel[0]) | (uint(texel[1]) << 8) | (uint(texel[2]) << 16) | (uint(texel[3]) << 24));
    }

    bool passed = (face.depthControl & 1u) == 0u || dm2q_depth_compare((face.depthControl >> 2) & 7u, quantized, stored);

    if (!passed || !write || (face.depthControl & 2u) == 0u) return passed;

    uint value = face.depthMode == 3u ? as_type<uint>(quantized) : uint(quantized);

    texel[0] = uchar(value & 0xffu);
    texel[1] = uchar((value >> 8) & 0xffu);

    if (face.depthMode != 1u) texel[2] = uchar((value >> 16) & 0xffu);
    if (face.depthMode == 3u) texel[3] = uchar(value >> 24);

    return true;
}

inline bool dm2q_stencil_compare(uint function, uint reference, uint value)
{
    switch (function)
    {
        case 0u: return false;
        case 1u: return reference < value;
        case 2u: return reference == value;
        case 3u: return reference <= value;
        case 4u: return reference > value;
        case 5u: return reference != value;
        case 6u: return reference >= value;
        default: return true;
    }
}

inline uint dm2q_stencil_operation(uint operation, uint value, uint reference)
{
    switch (operation)
    {
        case 1u: return 0u;
        case 2u: return reference;
        case 3u: return value < 0xffu ? value + 1u : 0xffu;
        case 4u: return value > 0u ? value - 1u : 0u;
        case 5u: return ~value & 0xffu;
        case 6u: return (value + 1u) & 0xffu;
        case 7u: return (value - 1u) & 0xffu;
        default: return value;
    }
}

inline bool dm2q_stencil_test(device uchar* stored, constant Dm2qFragmentInterface& face, bool back)
{
    uint function = back ? (face.stencilControl >> 20) & 7u : (face.stencilControl >> 8) & 7u;
    uint reference = back ? (face.stencilReference >> 8) & 0xffu : face.stencilReference & 0xffu;
    uint mask = back ? (face.stencilMask >> 8) & 0xffu : face.stencilMask & 0xffu;

    return dm2q_stencil_compare(function, reference & mask, uint(*stored) & mask);
}

inline void dm2q_stencil_update(device uchar* stored, constant Dm2qFragmentInterface& face, bool back, bool stencilPassed, bool depthPassed)
{
    uint control = back ? face.stencilControl >> 12 : face.stencilControl;
    uint shift = !stencilPassed ? 11u : (depthPassed ? 14u : 17u);
    uint reference = back ? (face.stencilReference >> 8) & 0xffu : face.stencilReference & 0xffu;
    uint writeMask = back ? (face.stencilWriteMask >> 8) & 0xffu : face.stencilWriteMask & 0xffu;
    uint value = uint(*stored);
    uint written = (value & ~writeMask) | (dm2q_stencil_operation((control >> shift) & 7u, value, reference) & writeMask);

    *stored = uchar(written & 0xffu);
}

vertex Dm2qVertexOut Dm2qVertex(uint vertexId [[vertex_id]], device const float4* vertices [[buffer(0)]],
                                constant Dm2qVertexParams& params [[buffer(1)]])
{
    float4 value = vertices[vertexId];
    float x = ((value.x - params.offsetX) * params.scaleX + params.shiftX) / params.width * 2.0f - 1.0f;
    float y = 1.0f - (value.y - params.offsetY + params.shiftY) / params.height * 2.0f;
    Dm2qVertexOut out;

    out.position = float4(x * value.w, y * value.w, 0.5f * value.w, value.w);
    out.sample = params.sample;

    return out;
}
)MSL";

static const char* const COMPUTE_RUNTIME = R"MSL(
inline uint dm2q_swap_source(uint swap, uint component)
{
    const uint sources[16] = { 0u, 1u, 2u, 3u, 2u, 1u, 0u, 3u, 1u, 2u, 3u, 0u, 3u, 2u, 1u, 0u };

    return sources[(swap & 3u) * 4u + (component & 3u)];
}

inline device uchar* dm2q_image_byte(thread Dm2qState& s, constant Dm2qSurfaceLayout& layout, ulong iova)
{
    if (iova < layout.pageBase) return nullptr;

    ulong page = (iova - layout.pageBase) >> 12;

    if (page >= ulong(layout.pageCount)) return nullptr;

    ulong host = s.pages[layout.pageIndex + page];

    if (host == 0ul) return nullptr;

    return reinterpret_cast<device uchar*>(host + (iova & 4095ul));
}

inline bool dm2q_image_read(thread Dm2qState& s, constant Dm2qSurfaceLayout& layout, ulong iova, uint bytes, thread uchar* data)
{
    for (uint byte = 0u; byte < bytes && byte < 16u; ++byte)
    {
        device uchar* pointer = dm2q_image_byte(s, layout, iova + byte);

        if (pointer == nullptr) return false;

        data[byte] = *pointer;
    }

    return true;
}

inline bool dm2q_image_write(thread Dm2qState& s, constant Dm2qSurfaceLayout& layout, ulong iova, uint bytes, thread const uchar* data)
{
    for (uint byte = 0u; byte < bytes && byte < 16u; ++byte)
    {
        device uchar* pointer = dm2q_image_byte(s, layout, iova + byte);

        if (pointer == nullptr) return false;

        *pointer = data[byte];
    }

    return true;
}

inline ulong dm2q_image_texel(constant Dm2qImage& image, uint4 coords, uint dims, thread bool& inside)
{
    if (image.buffer != 0u)
    {
        inside = coords.x < image.elements;

        return image.layout.address + (ulong(image.startOffset) + ulong(coords.x)) * ulong(image.bytes);
    }

    uint y = dims >= 2u ? coords.y : 0u;
    uint z = dims >= 3u ? coords.z : 0u;
    ulong arrayPitch = (ulong(image.arrayPitchHigh) << 32) | ulong(image.arrayPitchLow);

    inside = coords.x < image.width && y < image.height && z < max(image.depth, 1u);

    return image.layout.address + arrayPitch * ulong(z) + Dm2qOffsetOf(image.layout, coords.x, y);
}

inline uint3 dm2q_image_info(thread Dm2qState& s, uint slot)
{
    constant Dm2qImage& image = s.images[slot];

    if (image.valid == 0u) { s.status = 5u; return uint3(0u); }

    return image.buffer != 0u ? uint3(image.elements, 1u, 1u) : uint3(image.width, image.height, 1u);
}

inline bool dm2q_image_half(uint type)
{
    return type == 0u || type == 2u || type == 4u || type == 6u;
}

inline uint4 dm2q_image_load(thread Dm2qState& s, uint slot, bool typed, uint type, uint dims, uint4 coords, uint components)
{
    constant Dm2qImage& image = s.images[slot];
    uint4 values = uint4(0u);

    if (image.valid == 0u) { s.status = 5u; return values; }

    if (!typed)
    {
        uint bytes = dm2q_image_half(type) ? 2u : 4u;
        ulong limit = image.buffer != 0u ? ulong(image.elements) * image.bytes : 0xfffffffffffffffful;
        ulong first = ulong(image.startOffset) * image.bytes + ulong(coords.x) * bytes;

        for (uint component = 0u; component < components && component < 4u; ++component)
        {
            ulong offset = first + ulong(component) * bytes;
            uchar data[4] = { 0, 0, 0, 0 };

            if (offset + bytes > limit) continue;
            if (!dm2q_image_read(s, image.layout, image.layout.address + offset, bytes, data)) { s.status = 5u; return values; }

            values[component] = uint(data[0]) | (uint(data[1]) << 8) | (uint(data[2]) << 16) | (uint(data[3]) << 24);
        }

        return values;
    }

    bool inside = false;
    ulong iova = dm2q_image_texel(image, coords, dims, inside);

    if (!inside) return values;

    uchar data[16];

    for (uint byte = 0u; byte < 16u; ++byte) data[byte] = 0;

    if (!dm2q_image_read(s, image.layout, iova, image.bytes, data)) { s.status = 5u; return values; }

    float4 rgba = float4(0.0f, 0.0f, 0.0f, 1.0f);
    uint4 raw = uint4(0u, 0u, 0u, 1u);

    if (image.numeric >= 4u)
    {
        uint shift = 0u;

        for (uint component = 0u; component < image.components && component < 4u; ++component)
        {
            uint bits = (image.packedBits >> (component * 8u)) & 0xffu;
            uint value = dm2q_extract(data, shift, bits);

            if (image.numeric == 5u && bits < 32u) value = uint(int(value << (32u - bits)) >> (32u - bits));

            raw[component] = value;
            rgba[component] = image.numeric == 5u ? float(int(value)) : float(value);
            shift += bits;
        }
    }
    else
    {
        rgba = dm2q_unpack_bits(image.packedBits, image.numeric, image.components, data);

        if (image.alpha != 0u) rgba = float4(0.0f, 0.0f, 0.0f, rgba.x);
    }

    if (image.components >= 3u)
    {
        float4 swappedRgba = rgba;
        uint4 swappedRaw = raw;

        for (uint component = 0u; component < 4u; ++component)
        {
            swappedRgba[component] = rgba[dm2q_swap_source(image.swap, component)];
            swappedRaw[component] = raw[dm2q_swap_source(image.swap, component)];
        }

        rgba = swappedRgba;
        raw = swappedRaw;
    }

    for (uint component = 0u; component < 4u; ++component)
    {
        if (type == 1u) values[component] = as_type<uint>(rgba[component]);
        else if (type == 0u) values[component] = dm2q_f2h(rgba[component], 0u, false);
        else if (image.numeric >= 4u) values[component] = raw[component];
        else values[component] = uint(int(rgba[component]));
    }

    return values;
}

inline uint dm2q_encode_small_float(float value, uint mantissaBits)
{
    uint infinity = 31u << mantissaBits;

    if (isnan(value)) return infinity | (1u << (mantissaBits - 1u));
    if (!(value > 0.0f)) return 0u;

    uint word = as_type<uint>(value);
    int biased = int((word >> 23) & 0xffu) - 127 + 15;

    if (biased >= 31) return infinity;

    uint mantissa = (word & 0x7fffffu) | 0x800000u;
    uint shift = biased <= 0 ? 24u - mantissaBits - uint(biased) : 23u - mantissaBits;
    uint source = biased <= 0 ? mantissa : (mantissa & 0x7fffffu);
    uint rounded = 0u;

    if (shift >= 32u)
    {
        rounded = 0u;
    }
    else if (shift == 0u)
    {
        rounded = source;
    }
    else
    {
        uint kept = source >> shift;
        uint remainder = source & ((1u << shift) - 1u);
        uint halfway = 1u << (shift - 1u);

        rounded = remainder > halfway || (remainder == halfway && (kept & 1u) != 0u) ? kept + 1u : kept;
    }

    uint result = biased <= 0 ? rounded : (uint(biased) << mantissaBits) + rounded;

    return min(result, infinity);
}

inline uint dm2q_encode_component(uint numeric, float value, uint bits)
{
    uint range = bits >= 32u ? 0xffffffffu : (1u << bits) - 1u;

    if (numeric == 0u)
    {
        float clamped = !(value > 0.0f) ? 0.0f : (value >= 1.0f ? 1.0f : value);

        return uint(floor(fma(clamped, float(range), 0.5f)));
    }

    if (numeric == 1u)
    {
        float clamped = isnan(value) ? 0.0f : clamp(value, -1.0f, 1.0f);

        return uint(int(floor(fma(clamped, float(range >> 1), 0.5f)))) & range;
    }

    if (numeric == 2u)
    {
        if (bits == 16u) return ((signbit(value) && !isnan(value)) ? 0x8000u : 0u) | dm2q_encode_small_float(fabs(value), 10u);

        return as_type<uint>(value);
    }

    if (numeric == 3u) return dm2q_encode_small_float(value, bits - 5u);

    return 0u;
}

inline void dm2q_deposit(thread uchar* data, uint shift, uint bits, uint value)
{
    for (uint bit = 0u; bit < bits; ++bit)
    {
        uint at = shift + bit;
        uchar mask = uchar(1u << (at & 7u));

        if (((value >> bit) & 1u) != 0u) data[at >> 3] |= mask;
        else data[at >> 3] &= uchar(~mask);
    }
}

inline void dm2q_image_store(thread Dm2qState& s, uint slot, bool typed, uint type, uint dims, uint4 coords, uint components, uint4 values)
{
    constant Dm2qImage& image = s.images[slot];

    if (image.valid == 0u) { s.status = 5u; return; }

    if (!typed)
    {
        uint bytes = dm2q_image_half(type) ? 2u : 4u;
        ulong limit = image.buffer != 0u ? ulong(image.elements) * image.bytes : 0xfffffffffffffffful;
        ulong first = ulong(image.startOffset) * image.bytes + ulong(coords.x) * bytes;

        for (uint component = 0u; component < components && component < 4u; ++component)
        {
            ulong offset = first + ulong(component) * bytes;
            uchar data[4] = { uchar(values[component]), uchar(values[component] >> 8), uchar(values[component] >> 16), uchar(values[component] >> 24) };

            if (offset + bytes > limit) continue;
            if (!dm2q_image_write(s, image.layout, image.layout.address + offset, bytes, data)) { s.status = 5u; return; }
        }

        return;
    }

    bool inside = false;
    ulong iova = dm2q_image_texel(image, coords, dims, inside);

    if (!inside) return;

    uchar data[16];

    for (uint byte = 0u; byte < 16u; ++byte) data[byte] = 0;

    bool floatType = type == 0u || type == 1u;
    uint shift = 0u;

    if (image.numeric >= 4u && !floatType)
    {
        for (uint component = 0u; component < image.components && component < 4u; ++component)
        {
            uint bits = (image.packedBits >> (component * 8u)) & 0xffu;
            uint value = values[component];

            if (bits < 32u)
            {
                uint range = (1u << bits) - 1u;

                if (image.numeric == 4u)
                {
                    value = min(value, range);
                }
                else
                {
                    int limit = int(range >> 1);

                    value = uint(clamp(int(value), -limit - 1, limit)) & range;
                }
            }

            dm2q_deposit(data, shift, bits, value);
            shift += bits;
        }
    }
    else
    {
        float4 rgba;

        for (uint component = 0u; component < 4u; ++component)
        {
            if (type == 1u) rgba[component] = as_type<float>(values[component]);
            else if (type == 0u) rgba[component] = dm2q_h2f(values[component] & 0xffffu);
            else rgba[component] = float(int(values[component]));
        }

        for (uint component = 0u; component < image.components && component < 4u; ++component)
        {
            uint bits = (image.packedBits >> (component * 8u)) & 0xffu;
            float value = image.alpha != 0u ? rgba[3] : rgba[component];

            dm2q_deposit(data, shift, bits, dm2q_encode_component(image.numeric, value, bits));
            shift += bits;
        }
    }

    if (!dm2q_image_write(s, image.layout, iova, image.bytes, data)) s.status = 5u;
}

inline uint dm2q_image_atomic(thread Dm2qState& s, uint slot, bool typed, uint type, uint dims, uint4 coords, uint op, uint value, uint second)
{
    constant Dm2qImage& image = s.images[slot];

    if (image.valid == 0u) { s.status = 5u; return 0u; }

    ulong iova = 0ul;
    bool inside = false;

    if (!typed)
    {
        ulong limit = image.buffer != 0u ? ulong(image.elements) * image.bytes : 0xfffffffffffffffful;
        ulong offset = ulong(image.startOffset) * image.bytes + ulong(coords.x) * 4ul;

        inside = offset + 4ul <= limit;
        iova = image.layout.address + offset;
    }
    else
    {
        iova = dm2q_image_texel(image, coords, dims, inside);
    }

    if (!inside) return 0u;

    device uchar* pointer = dm2q_image_byte(s, image.layout, iova);

    if (pointer == nullptr || (iova & 3ul) != 0ul) { s.status = 5u; return 0u; }

    device atomic_uint* word = reinterpret_cast<device atomic_uint*>(pointer);
    device atomic_int* signedWord = reinterpret_cast<device atomic_int*>(pointer);
    bool signedType = type == 5u;

    switch (op)
    {
        case 0u: return atomic_fetch_add_explicit(word, value, memory_order_relaxed);
        case 1u: return atomic_fetch_sub_explicit(word, value, memory_order_relaxed);
        case 2u: return atomic_exchange_explicit(word, value, memory_order_relaxed);
        case 5u:
        {
            uint expected = value;

            while (!atomic_compare_exchange_weak_explicit(word, &expected, second, memory_order_relaxed, memory_order_relaxed))
            {
                if (expected != value) break;
            }

            return expected;
        }
        case 6u: return signedType ? uint(atomic_fetch_min_explicit(signedWord, int(value), memory_order_relaxed))
                                   : atomic_fetch_min_explicit(word, value, memory_order_relaxed);
        case 7u: return signedType ? uint(atomic_fetch_max_explicit(signedWord, int(value), memory_order_relaxed))
                                   : atomic_fetch_max_explicit(word, value, memory_order_relaxed);
        case 8u: return atomic_fetch_and_explicit(word, value, memory_order_relaxed);
        case 9u: return atomic_fetch_or_explicit(word, value, memory_order_relaxed);
        default: return atomic_fetch_xor_explicit(word, value, memory_order_relaxed);
    }
}
)MSL";

static std::string Count(Types::U32 value)
{
    return std::to_string(value) + "u";
}

static Types::U32 RegisterSpan(Types::U32 regid, Types::U32 width, Types::U32 none)
{
    if (regid == none || regid >= Ir3::SHARED_FIRST_COMPONENT) return 0u;

    return regid + width;
}

const char* GpuMetalMsl::SurfaceKernels()
{
    static const std::string source = std::string(SURFACE_COMMON) + SURFACE_KERNELS;

    return source.c_str();
}

static const char* const SETUP_KERNEL = R"MSL(
#include <metal_stdlib>
using namespace metal;

struct Dm2qSetupParams
{
    uint primitive;
    uint primitives;
    uint instances;
    uint unique;
    uint outputWords;
    uint locationCount;
    uint planeStride;
    uint provokingLast;
    uint cull;
    uint polygonOffset;
    uint positionWord[4];
    float viewport[6];
    float offsetScale;
    float offsetUnits;
    float offsetClamp;
    float depthMaximum;
    float wEpsilon;
    float windowLimit;
    float subpixelScale;
    uint identitySlots;
};

struct Dm2qSetupTable
{
    uint locationWord[128];
    uint interpMode[128];
};

struct Dm2qCorner
{
    uint a;
    uint b;
    float t;
    bool clipped;
};

inline float dm2q_setup_word(device const float* outputs, constant Dm2qSetupParams& params, uint point, uint word)
{
    return word == 0xffffffffu ? 0.0f : outputs[point * params.outputWords + word];
}

inline float dm2q_setup_value(device const float* outputs, constant Dm2qSetupParams& params, thread const uint* vertices, Dm2qCorner corner,
                              uint word)
{
    float a = dm2q_setup_word(outputs, params, vertices[corner.a], word);
    float b = dm2q_setup_word(outputs, params, vertices[corner.b], word);

    return a + (b - a) * corner.t;
}

inline long dm2q_setup_round(float value)
{
    return long(value >= 0.0f ? floor(value + 0.5f) : -floor(-value + 0.5f));
}

inline void dm2q_setup_degenerate(device float4* corners, device uint* entries, uint slot)
{
    for (uint corner = 0u; corner < 3u; ++corner) corners[slot * 3u + corner] = float4(0.0f, 0.0f, 0.0f, 1.0f);
    for (uint word = 0u; word < 16u; ++word) entries[slot * 16u + word] = 0u;
}

inline void dm2q_setup_emit(device const float* outputs, constant Dm2qSetupParams& params, constant Dm2qSetupTable& table,
                            thread const uint* vertices, thread const float4* clip, thread const Dm2qCorner* corners, uint slot,
                            device uint* planes, device float4* cornersOut, device uint* entries)
{
    float4 clipped[3];
    float3 window[3];
    long vx[3];
    long vy[3];

    for (uint index = 0u; index < 3u; ++index)
    {
        Dm2qCorner corner = corners[index];
        float4 value = clip[corner.a] + (clip[corner.b] - clip[corner.a]) * corner.t;

        if (corner.clipped) value.w = params.wEpsilon * 2.0f;

        float x = value.x / value.w;
        float y = value.y / value.w;
        float z = value.z / value.w;

        window[index].x = max(-params.windowLimit, min(params.windowLimit, x * params.viewport[1] + params.viewport[0]));
        window[index].y = max(-params.windowLimit, min(params.windowLimit, y * params.viewport[3] + params.viewport[2]));
        window[index].z = z * params.viewport[5] + params.viewport[4];
        clipped[index] = value;
        vx[index] = dm2q_setup_round(window[index].x * params.subpixelScale);
        vy[index] = dm2q_setup_round(window[index].y * params.subpixelScale);
    }

    long area2 = (vx[1] - vx[0]) * (vy[2] - vy[0]) - (vy[1] - vy[0]) * (vx[2] - vx[0]);
    bool frontClockwise = (params.cull & 4u) != 0u;
    bool alwaysFront = (params.cull & 8u) != 0u;
    bool backFacing = (area2 > 0) != frontClockwise;

    if (!alwaysFront && (params.cull & 3u) != 0u && area2 != 0)
    {
        bool culled = backFacing ? (params.cull & 2u) != 0u : (params.cull & 1u) != 0u;

        if (culled)
        {
            dm2q_setup_degenerate(cornersOut, entries, slot);
            return;
        }
    }

    float bias = 0.0f;

    if (params.polygonOffset != 0u)
    {
        float ex1 = window[1].x - window[0].x;
        float ey1 = window[1].y - window[0].y;
        float ex2 = window[2].x - window[0].x;
        float ey2 = window[2].y - window[0].y;
        float ez1 = window[1].z - window[0].z;
        float ez2 = window[2].z - window[0].z;
        float determinant = ex1 * ey2 - ex2 * ey1;
        float slope = 0.0f;

        if (determinant != 0.0f)
        {
            float dzdx = (ez1 * ey2 - ez2 * ey1) / determinant;
            float dzdy = (ex1 * ez2 - ex2 * ez1) / determinant;

            slope = max(fabs(dzdx), fabs(dzdy));
        }

        float unit = params.depthMaximum != 0.0f ? 1.0f / (params.depthMaximum + 1.0f) : 0.0f;

        if (params.depthMaximum == 0.0f)
        {
            float largest = max(fabs(window[0].z), max(fabs(window[1].z), fabs(window[2].z)));
            int exponent = 0;

            frexp(largest, exponent);
            unit = ldexp(1.0f, exponent - 24);
        }

        bias = params.offsetScale * slope + params.offsetUnits * unit;

        if (params.offsetClamp > 0.0f) bias = min(bias, params.offsetClamp);
        if (params.offsetClamp < 0.0f) bias = max(bias, params.offsetClamp);
    }

    uint count = max(params.locationCount, 1u);
    uint flat = params.provokingLast != 0u ? 2u : 0u;

    for (uint location = 0u; location < count && location < 128u; ++location)
    {
        uint mode = table.interpMode[location];
        uint word = table.locationWord[location];
        device uint* plane = planes + slot * params.planeStride + location * 3u;

        if (mode == 0u)
        {
            float a = dm2q_setup_value(outputs, params, vertices, corners[0], word);
            float b = dm2q_setup_value(outputs, params, vertices, corners[1], word);
            float c = dm2q_setup_value(outputs, params, vertices, corners[2], word);

            plane[0] = as_type<uint>(a);
            plane[1] = as_type<uint>(b - a);
            plane[2] = as_type<uint>(c - a);
        }
        else if (mode == 1u)
        {
            plane[0] = as_type<uint>(dm2q_setup_value(outputs, params, vertices, corners[flat], word));
            plane[1] = 0u;
            plane[2] = 0u;
        }
        else
        {
            plane[0] = mode == 3u ? as_type<uint>(1.0f) : 0u;
            plane[1] = 0u;
            plane[2] = 0u;
        }
    }

    float z[3];

    for (uint index = 0u; index < 3u; ++index)
    {
        cornersOut[slot * 3u + index] = float4(window[index], clipped[index].w);
        z[index] = window[index].z + bias;
        entries[slot * 16u + index] = uint(int(vx[index]));
        entries[slot * 16u + 3u + index] = uint(int(vy[index]));
        entries[slot * 16u + 6u + index] = as_type<uint>(1.0f / clipped[index].w);
        entries[slot * 16u + 9u + index] = as_type<uint>(z[index]);
    }

    float divisor = area2 != 0 ? float(area2) : 1.0f;

    entries[slot * 16u + 12u] = !alwaysFront && backFacing ? 1u : 0u;
    entries[slot * 16u + 13u] = as_type<uint>(z[0]);
    entries[slot * 16u + 14u] = as_type<uint>((z[1] - z[0]) / divisor);
    entries[slot * 16u + 15u] = as_type<uint>((z[2] - z[0]) / divisor);
}

kernel void Dm2qSetup(constant Dm2qSetupParams& params [[buffer(0)]], device const float* outputs [[buffer(1)]],
                      device const uint* slots [[buffer(2)]], constant Dm2qSetupTable& table [[buffer(3)]], device uint* planes [[buffer(4)]],
                      device float4* cornersOut [[buffer(5)]], device uint* entries [[buffer(6)]], uint primitive [[thread_position_in_grid]])
{
    if (primitive >= params.primitives * params.instances) return;

    uint instance = primitive / params.primitives;
    uint local = primitive % params.primitives;
    uint indices[3];

    if (params.primitive == 0u)
    {
        indices[0] = local * 3u;
        indices[1] = local * 3u + 1u;
        indices[2] = local * 3u + 2u;
    }
    else if (params.primitive == 1u)
    {
        indices[0] = (local & 1u) != 0u ? local + 1u : local;
        indices[1] = (local & 1u) != 0u ? local : local + 1u;
        indices[2] = local + 2u;
    }
    else
    {
        indices[0] = 0u;
        indices[1] = local + 1u;
        indices[2] = local + 2u;
    }

    uint vertices[3];
    float4 clip[3];

    for (uint index = 0u; index < 3u; ++index)
    {
        vertices[index] = instance * params.unique + (params.identitySlots != 0u ? indices[index] : slots[indices[index]]);

        for (uint component = 0u; component < 4u; ++component)
        {
            clip[index][component] = dm2q_setup_word(outputs, params, vertices[index], params.positionWord[component]);
        }
    }

    uint first = primitive * 2u;
    bool inside[3] = { clip[0].w > params.wEpsilon, clip[1].w > params.wEpsilon, clip[2].w > params.wEpsilon };

    if (inside[0] && inside[1] && inside[2])
    {
        Dm2qCorner corners[3] = { { 0u, 0u, 0.0f, false }, { 1u, 1u, 0.0f, false }, { 2u, 2u, 0.0f, false } };

        dm2q_setup_emit(outputs, params, table, vertices, clip, corners, first, planes, cornersOut, entries);
        dm2q_setup_degenerate(cornersOut, entries, first + 1u);
        return;
    }

    Dm2qCorner polygon[4];
    uint count = 0u;

    for (uint index = 0u; index < 3u; ++index)
    {
        uint next = (index + 1u) % 3u;

        if (inside[index]) polygon[count++] = { index, index, 0.0f, false };

        if (inside[index] != inside[next])
        {
            float t = (params.wEpsilon - clip[index].w) / (clip[next].w - clip[index].w);

            polygon[count++] = { index, next, t, true };
        }
    }

    if (count >= 3u)
    {
        Dm2qCorner corners[3] = { polygon[0], polygon[1], polygon[2] };

        dm2q_setup_emit(outputs, params, table, vertices, clip, corners, first, planes, cornersOut, entries);
    }
    else
    {
        dm2q_setup_degenerate(cornersOut, entries, first);
    }

    if (count == 4u)
    {
        Dm2qCorner corners[3] = { polygon[0], polygon[2], polygon[3] };

        dm2q_setup_emit(outputs, params, table, vertices, clip, corners, first + 1u, planes, cornersOut, entries);
    }
    else
    {
        dm2q_setup_degenerate(cornersOut, entries, first + 1u);
    }
}
)MSL";

const char* GpuMetalMsl::SetupKernel()
{
    return SETUP_KERNEL;
}

static const char* const VERTEX_FETCH_RUNTIME = R"MSL(
struct Dm2qVertexAttribute
{
    ulong base;
    ulong pageBase;
    uint pageIndex;
    uint pageCount;
    uint size;
    uint stride;
    uint offset;
    uint regid;
    uint mask;
    uint components;
    uint bits;
    uint numeric;
    uint packed;
    uint toFloat;
    uint swap;
    uint instanced;
    uint stepRate;
    uint reserved;
};

struct Dm2qVertexFetch
{
    ulong indexBase;
    ulong indexPageBase;
    uint indexPageIndex;
    uint indexPageCount;
    uint count;
    uint instances;
    uint indexed;
    uint indexBytes;
    uint indexOffset;
    uint instanceStart;
    uint vertexIdRegid;
    uint instanceIdRegid;
    uint attributeCount;
    uint reserved;
    Dm2qVertexAttribute attributes[32];
};

inline bool dm2q_guest_read(device const ulong* pages, ulong pageBase, uint pageIndex, uint pageCount, ulong address, uint bytes, thread uchar* out)
{
    for (uint byte = 0u; byte < bytes; ++byte)
    {
        ulong at = address + ulong(byte);

        if (at < pageBase) return false;

        ulong page = (at - pageBase) >> 12;

        if (page >= ulong(pageCount)) return false;

        ulong host = pages[pageIndex + uint(page)];

        if (host == 0ul) return false;

        out[byte] = *reinterpret_cast<device const uchar*>(host + (at & 4095ul));
    }

    return true;
}

inline uint dm2q_attribute_component(constant Dm2qVertexAttribute& attribute, thread const uchar* data, uint component)
{
    uint bits = attribute.packed != 0u ? (component == 3u ? 2u : 10u) : attribute.bits;
    uint raw = 0u;

    if (attribute.packed != 0u)
    {
        uint word = uint(data[0]) | (uint(data[1]) << 8) | (uint(data[2]) << 16) | (uint(data[3]) << 24);

        raw = (word >> (component * 10u)) & ((1u << bits) - 1u);
    }
    else
    {
        uint bytes = attribute.bits / 8u;

        for (uint byte = 0u; byte < bytes; ++byte) raw |= uint(data[component * bytes + byte]) << (8u * byte);
    }

    int signedRaw = bits >= 32u ? int(raw) : (int(raw << (32u - bits)) >> (32u - bits));
    float range = bits >= 32u ? 4294967295.0f : float((1u << bits) - 1u);
    float signedRange = bits >= 32u ? 2147483647.0f : float((1u << (bits - 1u)) - 1u);
    bool toFloat = attribute.toFloat != 0u;

    switch (attribute.numeric)
    {
        case 4u: return bits == 16u ? as_type<uint>(float(as_type<half>(ushort(raw)))) : raw;
        case 5u: return as_type<uint>(float(int(raw)) / 65536.0f);
        case 0u: return toFloat ? as_type<uint>(float(raw) / range) : raw;
        case 1u: return toFloat ? as_type<uint>(max(float(signedRaw) / signedRange, -1.0f)) : uint(signedRaw);
        case 2u: return toFloat ? as_type<uint>(float(raw)) : raw;
        case 3u: return toFloat ? as_type<uint>(float(signedRaw)) : uint(signedRaw);
        default: return raw;
    }
}

inline void dm2q_fetch_vertex(thread Dm2qState& s, constant Dm2qVertexFetch& fetch, device const ulong* pages, uint position, uint instance,
                              uint regidNone)
{
    const uint swaps[16] = { 0u, 1u, 2u, 3u, 2u, 1u, 0u, 3u, 1u, 2u, 3u, 0u, 3u, 2u, 1u, 0u };
    uint index = position;

    if (fetch.indexed != 0u)
    {
        uchar raw[4] = { 0, 0, 0, 0 };

        index = 0u;

        if (dm2q_guest_read(pages, fetch.indexPageBase, fetch.indexPageIndex, fetch.indexPageCount,
                            fetch.indexBase + ulong(position) * ulong(fetch.indexBytes), fetch.indexBytes, raw))
        {
            index = uint(raw[0]) | (uint(raw[1]) << 8) | (uint(raw[2]) << 16) | (uint(raw[3]) << 24);
        }
    }

    index += fetch.indexOffset;

    for (uint slot = 0u; slot < fetch.attributeCount && slot < 32u; ++slot)
    {
        constant Dm2qVertexAttribute& attribute = fetch.attributes[slot];
        uint bytes = attribute.packed != 0u ? 4u : attribute.components * attribute.bits / 8u;
        uint element = attribute.instanced != 0u ? instance / max(attribute.stepRate, 1u) + fetch.instanceStart : index;
        ulong offset = ulong(element) * ulong(attribute.stride) + ulong(attribute.offset);
        uchar data[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
        uint values[4] = { 0u, 0u, 0u, attribute.toFloat != 0u ? as_type<uint>(1.0f) : 1u };

        if (bytes <= 16u && offset + ulong(bytes) <= ulong(attribute.size))
        {
            dm2q_guest_read(pages, attribute.pageBase, attribute.pageIndex, attribute.pageCount, attribute.base + offset, bytes, data);
        }

        for (uint component = 0u; component < attribute.components && component < 4u; ++component)
        {
            values[component] = dm2q_attribute_component(attribute, data, component);
        }

        for (uint component = 0u; component < 4u; ++component)
        {
            if (((attribute.mask >> component) & 1u) != 0u) dm2q_write_full(s, attribute.regid + component, values[swaps[(attribute.swap & 3u) * 4u + component]]);
        }
    }

    if (fetch.vertexIdRegid != regidNone) dm2q_write_full(s, fetch.vertexIdRegid, index);
    if (fetch.instanceIdRegid != regidNone) dm2q_write_full(s, fetch.instanceIdRegid, instance);
}
)MSL";

static std::string OutputRead(const GpuMetalMsl::FragmentLayout& layout, Types::U32 target)
{
    const std::string read = "dm2q_output(s, " + Count(target) + ", " + Count(layout.outputRegid[target]) + ", " +
                             (layout.outputHalf[target] != 0u ? "true" : "false") + ")";

    return layout.outputUnorm[target] != 0u ? "clamp(" + read + ", 0.0f, 1.0f)" : read;
}

Types::U64 GpuMetalMsl::LayoutKey(const FragmentLayout& layout)
{
    const Types::U32* words = reinterpret_cast<const Types::U32*>(&layout);
    Types::U64 hash = 0xCBF29CE484222325ull;

    for (std::size_t index = 0; index < sizeof(layout) / sizeof(Types::U32); ++index)
    {
        hash ^= words[index];
        hash *= 0x100000001B3ull;
    }

    return hash;
}

Types::U64 GpuMetalMsl::ComputeKey(const ComputeLayout& layout)
{
    const Types::U32* words = reinterpret_cast<const Types::U32*>(&layout);
    Types::U64 hash = 0x84222325CBF29CE4ull;

    for (std::size_t index = 0; index < sizeof(layout) / sizeof(Types::U32); ++index)
    {
        hash ^= words[index];
        hash *= 0x100000001B3ull;
    }

    return hash;
}

std::string GpuMetalMsl::ComputeSource(const std::string& programBody, Types::U32 fullComponents, bool merged, bool simdWaves,
                                       const ComputeLayout& layout)
{
    Types::U32 full = fullComponents == 0u ? 1u : fullComponents;

    full = std::max(full, RegisterSpan(layout.localRegid, 3u, layout.regidNone));
    full = std::max(full, RegisterSpan(layout.workgroupRegid, 3u, layout.regidNone));
    full = std::max(full, RegisterSpan(layout.sizeRegid, 3u, layout.regidNone));
    full = std::max(full, RegisterSpan(layout.offsetRegid, 3u, layout.regidNone));
    full = std::max(full, RegisterSpan(layout.linearRegid, 1u, layout.regidNone));
    full = std::min(full, Ir3::SHARED_FIRST_COMPONENT);

    const Types::U32 threads = std::max(layout.local[0] * layout.local[1] * layout.local[2], 1u);
    const Types::U32 waves = (threads + GpuMetalMsl::WAVE_LANES - 1u) / GpuMetalMsl::WAVE_LANES;
    const Types::U32 simdgroups = (threads + GpuMetalMsl::SIMD_LANES - 1u) / GpuMetalMsl::SIMD_LANES;
    const Types::U32 localWords = std::max((layout.localBytes + 3u) / 4u, 1u);
    std::string source;

    source += "#define DM2Q_SAMPLING 1\n#define DM2Q_COMPUTE 1\n#define DM2Q_SHARED threadgroup\n#define DM2Q_VARYING device const\n#define DM2Q_HIGH_REGS 1\n";

    if (simdWaves) source += "#define DM2Q_SHARED_REGS thread\n#define DM2Q_PRIVATE_SHARED 1\n";

    source += "#define DM2Q_BLOCK_LIMIT " + Count(Ir3Msl::DEFAULT_BLOCK_LIMIT) + "\n";
    source += "#define DM2Q_FULL_COUNT " + Count(full) + "\n#define DM2Q_MERGED_REGS " + std::string(merged ? "1" : "0") + "\n";
    source += SURFACE_COMMON;
    source += DRAW_TYPES;
    source += Ir3Msl::Runtime();
    source += SAMPLING_RUNTIME;
    source += COMPUTE_RUNTIME;

    if (layout.vertex == VERTEX_GPU_FETCH) source += VERTEX_FETCH_RUNTIME;

    source += "kernel void Dm2qCompute(device uint* consts [[buffer(0)]], constant uint* params [[buffer(1)]],\n";
    source += "    device const ulong* pages [[buffer(2)]], constant Dm2qFragmentInterface& face [[buffer(3)]],\n";
    source += "    constant Dm2qImage* images [[buffer(4)]],\n";

    if (layout.vertex == VERTEX_CPU_INPUTS)
    {
        source += "    device const uint* vertexIn [[buffer(5)]], device uint* vertexOut [[buffer(6)]], constant uint* vertexIo [[buffer(7)]],\n";
    }
    else if (layout.vertex == VERTEX_GPU_FETCH)
    {
        source += "    constant Dm2qVertexFetch& fetch [[buffer(5)]], device uint* vertexOut [[buffer(6)]], constant uint* vertexIo [[buffer(7)]],\n";
    }

    source += "    array<texture2d_array<float>, 32> nativeTextures [[texture(0)]],\n";
    source += "    array<texture3d<float>, 32> nativeVolumes [[texture(32)]],\n";
    source += "    array<sampler, 16> nativeSamplers [[sampler(0)]],\n";
    source += "    uint localIndex [[thread_index_in_threadgroup]], uint3 group [[threadgroup_position_in_grid]],\n";
    source += "    uint simdLane [[thread_index_in_simdgroup]], uint simdIndex [[simdgroup_index_in_threadgroup]])\n";
    source += "{\n";
    source += "    threadgroup uint localMem[" + Count(localWords) + "];\n";
    source += "    threadgroup uint dm2qExchange[" + Count(threads) + "];\n";
    source += "    threadgroup uint dm2qBallots[" + Count(simdgroups * 2u) + "];\n";
    source += "    threadgroup uint dm2qSchedule[" + Count(simdgroups) + "];\n";
    source += "    threadgroup uint dm2qFailure[" + Count(simdgroups) + "];\n";
    source += "    uint waveBase = localIndex & ~63u;\n";
    source += "    uint lane = localIndex - waveBase;\n";
    source += "    uint wave = localIndex >> 6;\n";

    if (simdWaves)
    {
        source += "    thread uint sharedFullRegs[32] = {};\n";
        source += "    thread ushort sharedHalfRegs[64] = {};\n";
    }
    else
    {
        source += "    threadgroup uint sharedFullAll[" + Count(waves * 32u) + "];\n";
        source += "    threadgroup ushort sharedHalfAll[" + Count(waves * 64u) + "];\n";
        source += "    threadgroup uint* sharedFullRegs = &sharedFullAll[wave * 32u];\n";
        source += "    threadgroup ushort* sharedHalfRegs = &sharedHalfAll[wave * 64u];\n";
        source += "    if (lane == 0u) { for (uint k = 0u; k < 32u; ++k) sharedFullRegs[k] = 0u; for (uint k = 0u; k < 64u; ++k) sharedHalfRegs[k] = 0u; }\n";
    }

    source += "    for (uint i = localIndex; i < " + Count(localWords) + "; i += " + Count(threads) + ") localMem[i] = 0u;\n";
    source += "    threadgroup_barrier(mem_flags::mem_threadgroup);\n";
    source += "    thread uint full[" + Count(full) + "] = {};\n";
    source += "    thread ushort hreg[" + Count(merged ? 1u : Ir3::HALF_LIMIT) + "] = {};\n";
    source += "    thread uint high[32] = {};\n";
    source += "    Dm2qState s;\n";
    source += "    s.full = full; s.high = high; s.hreg = hreg; s.sharedFull = sharedFullRegs; s.sharedHalf = sharedHalfRegs;\n";
    source += "    s.consts = consts; s.varyings = nullptr; s.globalMem = consts; s.localMem = localMem;\n";
    source += "    s.privateMem = full; s.params = params; s.log = nullptr; s.pages = pages; s.tables = &face.tables;\n";
    source += "    s.nativeTextures = &nativeTextures; s.nativeVolumes = &nativeVolumes; s.nativeSamplers = &nativeSamplers;\n";
    source += "    s.images = images; s.exchange = dm2qExchange; s.ballots = dm2qBallots;\n";
    source += "    s.localSize = " + Count(layout.localBytes) + "; s.localIndex = localIndex; s.waveBase = waveBase;\n";
    source += "    s.simdIndex = simdIndex; s.simdLane = simdLane; s.simdCount = " + Count(simdgroups) + ";\n";
    source += "    s.activeLo = 0u; s.activeHi = 0u; s.execLo = 0u; s.execHi = 0u;\n";
    source += "    s.a0 = 0u; s.a1 = 0u; s.p0[0] = 0u; s.p0[1] = 0u; s.p0[2] = 0u; s.p0[3] = 0u;\n";
    source += "    s.predMask = 0u; s.predMode = 0u; s.lane = lane; s.laneCount = min(64u, " + Count(threads) + " - waveBase);\n";
    source += "    s.firstLane = 0u; s.status = 0u; s.failedPc = 0xffffffffu; s.aliasValid = 0u; s.rtAliasValid = 0u;\n";

    source += "    uint3 localId = uint3(localIndex % " + Count(layout.local[0]) + ", (localIndex / " + Count(layout.local[0]) + ") % " +
              Count(layout.local[1]) + ", localIndex / " + Count(layout.local[0] * layout.local[1]) + ");\n";

    for (Types::U32 axis = 0; axis < 3u; ++axis)
    {
        const std::string component = "[" + Count(axis) + "]";

        if (layout.localRegid != layout.regidNone) source += "    dm2q_write_full(s, " + Count(layout.localRegid + axis) + ", localId" + component + ");\n";
        if (layout.workgroupRegid != layout.regidNone) source += "    dm2q_write_full(s, " + Count(layout.workgroupRegid + axis) + ", group" + component + ");\n";
        if (layout.sizeRegid != layout.regidNone) source += "    dm2q_write_full(s, " + Count(layout.sizeRegid + axis) + ", " + Count(layout.local[axis]) + ");\n";
        if (layout.offsetRegid != layout.regidNone)
        {
            source += "    dm2q_write_full(s, " + Count(layout.offsetRegid + axis) + ", group" + component + " * " + Count(layout.local[axis]) + ");\n";
        }
    }

    if (layout.linearRegid != layout.regidNone) source += "    dm2q_write_full(s, " + Count(layout.linearRegid) + ", localIndex);\n";

    const std::string header = Count(VERTEX_IO_HEADER);

    if (layout.vertex == VERTEX_CPU_INPUTS)
    {
        source += "    uint vertexIndex = group.x * " + Count(threads) + " + localIndex;\n";
        source += "    if (vertexIndex >= vertexIo[2]) return;\n";
        source += "    for (uint k = 0u; k < vertexIo[0]; ++k) dm2q_write_full(s, vertexIo[" + header + " + k], vertexIn[vertexIndex * vertexIo[0] + k]);\n";
    }
    else if (layout.vertex == VERTEX_GPU_FETCH)
    {
        source += "    uint vertexIndex = group.x * " + Count(threads) + " + localIndex;\n";
        source += "    if (fetch.count == 0u || vertexIndex >= fetch.count * fetch.instances) return;\n";
        source += "    dm2q_fetch_vertex(s, fetch, pages, vertexIndex % fetch.count, vertexIndex / fetch.count, " + Count(layout.regidNone) + ");\n";
    }

    source += "    uint tpc = 0u;\n    uint tstate = 0u;\n";
    source += programBody;

    if (layout.vertex != 0u)
    {
        source += "    for (uint k = 0u; k < vertexIo[1]; ++k) vertexOut[vertexIndex * vertexIo[1] + k] = dm2q_read_full(s, vertexIo[" + header +
                  " + vertexIo[0] + k]);\n";
    }

    source += "}\n";

    return source;
}

std::string GpuMetalMsl::FragmentSource(const std::string& programBody, Types::U32 fullComponents, bool merged, Types::U32 outputMask,
                                        bool dualSource, const FragmentLayout& layout)
{
    Types::U32 full = fullComponents == 0u ? 1u : fullComponents;

    for (Types::U32 kind = 0; kind < 6u; ++kind) full = std::max(full, RegisterSpan(layout.ij[kind], 2u, layout.regidNone));

    full = std::max(full, RegisterSpan(layout.fragCoordRegid, 2u, layout.regidNone));
    full = std::max(full, RegisterSpan(layout.fragDepthRegid, 2u, layout.regidNone));
    full = std::max(full, RegisterSpan(layout.depthOutputRegid, 1u, layout.regidNone));

    if (layout.faceRegid != layout.regidNone && merged) full = std::max(full, RegisterSpan(layout.faceRegid / 2u, 1u, layout.regidNone));

    for (Types::U32 prefetch = 0; prefetch < layout.prefetchCount && prefetch < GpuMetalMsl::PREFETCH_SLOTS; ++prefetch)
    {
        const Types::U32 destination = layout.prefetchDestination[prefetch];

        full = std::max(full, RegisterSpan(layout.prefetchHalf[prefetch] != 0u ? destination / 2u : destination, 4u, layout.regidNone));
    }

    for (Types::U32 target = 0; target < GpuMetalMsl::OUTPUT_SLOTS; ++target)
    {
        if (((outputMask >> target) & 1u) == 0u && !(dualSource && target == 1u)) continue;

        const Types::U32 regid = layout.outputRegid[target];

        full = std::max(full, RegisterSpan(layout.outputHalf[target] != 0u ? regid / 2u : regid, 4u, layout.regidNone));
    }

    full = std::min(full, Ir3::SHARED_FIRST_COMPONENT);

    std::string source;

    source += "#define DM2Q_FRAGMENT 1\n#define DM2Q_SAMPLING 1\n#define DM2Q_SHARED thread\n#define DM2Q_VARYING device const\n#define DM2Q_HIGH_REGS 1\n";
    source += "#define DM2Q_NATIVE_ONLY dm2q_all_native\n";

    if (layout.constsReadOnly != 0u) source += "#define DM2Q_CONST_SPACE constant\n#define DM2Q_CONSTS_READONLY 1\n";
    source += "#define DM2Q_FULL_COUNT " + Count(full) + "\n#define DM2Q_MERGED_REGS " + std::string(merged ? "1" : "0") + "\n";
    source += "#define DM2Q_BLOCK_LIMIT " + Count(Ir3Msl::DEFAULT_BLOCK_LIMIT) + "\n";
    source += SURFACE_COMMON;
    source += DRAW_TYPES;
    source += Ir3Msl::Runtime();
    source += SAMPLING_RUNTIME;
    source += "struct Dm2qFragmentOut\n{\n";

    for (Types::U32 target = 0; target < GpuMetalMsl::OUTPUT_SLOTS; ++target)
    {
        if (((outputMask >> target) & 1u) == 0u) continue;

        source += "    float4 color" + std::to_string(target) + " [[color(" + std::to_string(target) + ")]];\n";
    }

    if (dualSource) source += "    float4 secondary [[color(0), index(1)]];\n";

    const bool colorless = (outputMask & 0xFFu) == 0u && !dualSource;

    if (colorless) source += "    float4 unused;\n";

    source += "};\n";
    source += colorless ? "fragment void Dm2qFragment(Dm2qFragmentIn in [[stage_in]],\n" : "fragment Dm2qFragmentOut Dm2qFragment(Dm2qFragmentIn in [[stage_in]],\n";
    source += "    uint primitive [[primitive_id]],\n";
    source += "    uint lane [[thread_index_in_simdgroup]],\n";
    source += layout.constsReadOnly != 0u ? "    constant uint* consts [[buffer(0)]],\n" : "    device uint* consts [[buffer(0)]],\n";
    source += "    device const uint* planes [[buffer(1)]],\n";
    source += "    constant uint* params [[buffer(2)]],\n";
    source += "    constant Dm2qFragmentInterface& face [[buffer(3)]],\n";
    source += "    device const ulong* pages [[buffer(4)]],\n";
    source += "    device const Dm2qTriangle* triangles [[buffer(5)]],\n";
    source += "    device uchar* gmem [[buffer(6), raster_order_group(0)]],\n";
    source += "    array<texture2d_array<float>, 32> nativeTextures [[texture(0)]],\n";
    source += "    array<texture3d<float>, 32> nativeVolumes [[texture(32)]],\n";
    source += "    array<sampler, 16> nativeSamplers [[sampler(0)]])\n";
    source += "{\n";
    source += "    thread uint full[" + Count(full) + "] = {};\n";
    source += "    thread ushort hreg[" + Count(merged ? 1u : Ir3::HALF_LIMIT) + "] = {};\n";
    source += "    thread uint sharedFull[32] = {};\n";
    source += "    thread ushort sharedHalf[64] = {};\n";
    source += "    thread uint high[32] = {};\n";
    source += "    Dm2qState s;\n";
    source += "    s.full = full; s.high = high; s.hreg = hreg; s.sharedFull = sharedFull; s.sharedHalf = sharedHalf;\n";
    source += layout.constsReadOnly != 0u ? "    s.consts = consts; s.varyings = planes + primitive * face.planeStride; s.globalMem = nullptr; s.localMem = sharedFull;\n"
                                          : "    s.consts = consts; s.varyings = planes + primitive * face.planeStride; s.globalMem = consts; s.localMem = sharedFull;\n";
    source += "    s.privateMem = full; s.params = params; s.log = nullptr; s.pages = pages; s.tables = &face.tables;\n";
    source += "    s.nativeTextures = &nativeTextures; s.nativeVolumes = &nativeVolumes; s.nativeSamplers = &nativeSamplers;\n";
    source += "    s.a0 = 0u; s.a1 = 0u; s.p0[0] = 0u; s.p0[1] = 0u; s.p0[2] = 0u; s.p0[3] = 0u;\n";
    source += "    s.predMask = 0u; s.predMode = 0u; s.lane = lane; s.laneCount = 32u;\n";
    source += "    s.firstLane = 0u; s.status = 0u; s.failedPc = 0xffffffffu; s.aliasValid = 0u; s.rtAliasValid = 0u;\n";
    source += "    uint gmemX = uint(floor(in.position.x));\n";
    source += "    bool otherSample = face.samples > 1u && gmemX % face.samples != in.sample;\n";
    source += "    if (otherSample) discard_fragment();\n";
    source += "    int pixelX = int(gmemX / face.samples);\n";
    source += "    device const Dm2qTriangle& triangle = triangles[primitive];\n";
    source += "    long cx = long(pixelX + face.offsetX) * 256 + 128;\n";
    source += "    long cy = long(int(floor(in.position.y)) + face.offsetY) * 256 + 128;\n";
    source += "    long area = dm2q_edge(triangle.vx[0], triangle.vy[0], triangle.vx[1], triangle.vy[1], triangle.vx[2], triangle.vy[2]);\n";
    source += "    float areaValue = area != 0 ? float(area) : 1.0f;\n";
    source += "    long e0 = dm2q_edge(triangle.vx[1], triangle.vy[1], triangle.vx[2], triangle.vy[2], cx, cy);\n";
    source += "    long e1 = dm2q_edge(triangle.vx[2], triangle.vy[2], triangle.vx[0], triangle.vy[0], cx, cy);\n";
    source += "    long e2 = dm2q_edge(triangle.vx[0], triangle.vy[0], triangle.vx[1], triangle.vy[1], cx, cy);\n";
    source += "    float l0 = float(e0) / areaValue;\n";
    source += "    float li = float(e1) / areaValue;\n";
    source += "    float lj = float(e2) / areaValue;\n";
    source += "    float fragmentZ = dm2q_interpolate_depth(triangle.depthScale, e1, e2);\n";
    source += "    float weight = l0 * triangle.inverseW[0] + li * triangle.inverseW[1] + lj * triangle.inverseW[2];\n";
    source += "    float pi = weight != 0.0f ? li * triangle.inverseW[1] / weight : li;\n";
    source += "    float pj = weight != 0.0f ? lj * triangle.inverseW[2] / weight : lj;\n";
    for (Types::U32 kind = 0; kind < 6u; ++kind)
    {
        if (layout.ij[kind] == layout.regidNone) continue;

        const bool perspective = kind == 0u || kind == 2u || kind == 4u;

        source += "    dm2q_write_full(s, " + Count(layout.ij[kind]) + ", as_type<uint>(" + (perspective ? "pi" : "li") + "));\n";
        source += "    dm2q_write_full(s, " + Count(layout.ij[kind] + 1u) + ", as_type<uint>(" + (perspective ? "pj" : "lj") + "));\n";
    }

    if (layout.fragCoordRegid != layout.regidNone)
    {
        source += "    dm2q_write_full(s, " + Count(layout.fragCoordRegid) + ", (uint(pixelX + face.offsetX) << " +
                  Count(GpuDraw::FRAG_COORD_SUBPIXEL_SHIFT) + ") + " + Count(GpuDraw::FRAG_COORD_CENTER) + ");\n";
        source += "    dm2q_write_full(s, " + Count(layout.fragCoordRegid + 1u) + ", (uint(int(floor(in.position.y)) + face.offsetY) << " +
                  Count(GpuDraw::FRAG_COORD_SUBPIXEL_SHIFT) + ") + " + Count(GpuDraw::FRAG_COORD_CENTER) + ");\n";
    }

    if (layout.faceRegid != layout.regidNone)
    {
        source += "    dm2q_write_half(s, " + Count(layout.faceRegid) + ", triangle.backFacing != 0u ? 0xffffu : 0u);\n";
    }

    if (layout.fragDepthRegid != layout.regidNone)
    {
        source += "    {\n";
        source += "        float depth = l0 * triangle.windowZ[0] + li * triangle.windowZ[1] + lj * triangle.windowZ[2];\n";
        source += "        dm2q_write_full(s, " + Count(layout.fragDepthRegid) + ", as_type<uint>(depth));\n";
        source += "        dm2q_write_full(s, " + Count(layout.fragDepthRegid + 1u) + ", as_type<uint>(weight));\n";
        source += "    }\n";
    }

    for (Types::U32 prefetch = 0; prefetch < layout.prefetchCount && prefetch < GpuMetalMsl::PREFETCH_SLOTS; ++prefetch)
    {
        const std::string index = Count(prefetch);

        source += "    {\n";
        source += "        device const uint* sPlane = s.varyings + " + Count(layout.prefetchSource[prefetch] * 3u) + ";\n";
        source += "        device const uint* tPlane = sPlane + 3u;\n";
        source += "        float su = as_type<float>(sPlane[0]) + pi * as_type<float>(sPlane[1]) + pj * as_type<float>(sPlane[2]);\n";
        source += "        float sv = as_type<float>(tPlane[0]) + pi * as_type<float>(tPlane[1]) + pj * as_type<float>(tPlane[2]);\n";
        source += "        float4 rgba = dm2q_sample(s, face.prefetchTexture[" + index + "], face.prefetchSampler[" + index + "], su, sv, 0.0f);\n";

        for (Types::U32 component = 0; component < 4u; ++component)
        {
            if (((layout.prefetchMask[prefetch] >> component) & 1u) == 0u) continue;

            const std::string destination = Count(layout.prefetchDestination[prefetch] + component);
            const std::string value = "rgba[" + Count(component) + "]";

            if (layout.prefetchHalf[prefetch] != 0u) source += "        dm2q_write_half(s, " + destination + ", dm2q_f2h(" + value + ", 0u, false));\n";
            else source += "        dm2q_write_full(s, " + destination + ", as_type<uint>(" + value + "));\n";
        }

        source += "    }\n";
    }

    const bool shaderDepth = layout.depthOutputRegid != layout.regidNone;

    if (!shaderDepth)
    {
        source += "    {\n";
        source += "        bool earlyBack = triangle.backFacing != 0u && (face.stencilControl & 2u) != 0u;\n";
        source += "        uint earlyControl = earlyBack ? face.stencilControl >> 12 : face.stencilControl;\n";
        source += "        bool earlyStencil = face.stencilBytes != 0u;\n";
        source += "        bool earlyDepth = face.depthMode != 0u && (face.depthControl & 1u) != 0u;\n";
        source += "        bool keepFails = !earlyStencil || (((earlyControl >> 11) & 7u) == 0u && ((earlyControl >> 17) & 7u) == 0u);\n";
        source += "        uint earlyX = uint(floor(in.position.x));\n";
        source += "        uint earlyY = uint(floor(in.position.y));\n";
        source += "        if (keepFails && earlyStencil)\n        {\n";
        source += "            device uchar* stencilTexel = gmem + face.stencilBase + earlyY * face.stencilPitch + earlyX * face.stencilBytes;\n";
        source += "            if (!dm2q_stencil_test(stencilTexel, face, earlyBack)) discard_fragment();\n";
        source += "        }\n";
        source += "        if (keepFails && earlyDepth)\n        {\n";
        source += "            uint bytes = face.depthMode == 1u ? 2u : 4u;\n";
        source += "            device uchar* texel = gmem + face.depthBase + earlyY * face.depthPitch + earlyX * bytes;\n";
        source += "            if (!dm2q_depth_test(texel, face, fragmentZ, false)) discard_fragment();\n";
        source += "        }\n";
        source += "    }\n";
    }

    source += "    uint tpc = 0u;\n    uint tstate = 0u;\n";
    source += programBody;
    source += "    bool killed = otherSample || tstate == 2u || s.status != 0u;\n";
    source += "    if (killed) discard_fragment();\n";
    source += "    if (!killed && (face.depthMode != 0u || face.stencilBytes != 0u))\n    {\n";
    source += "        float z = fragmentZ;\n";
    if (shaderDepth) source += "        z = as_type<float>(dm2q_read_full(s, " + Count(layout.depthOutputRegid) + "));\n";
    source += "        uint px = uint(floor(in.position.x));\n";
    source += "        uint py = uint(floor(in.position.y));\n";
    source += "        bool back = triangle.backFacing != 0u && (face.stencilControl & 2u) != 0u;\n";
    source += "        device uchar* stencilTexel = face.stencilBytes != 0u ? gmem + face.stencilBase + py * face.stencilPitch + px * face.stencilBytes : nullptr;\n";
    source += "        bool stencilPassed = stencilTexel == nullptr || dm2q_stencil_test(stencilTexel, face, back);\n";
    source += "        bool depthPassed = stencilPassed;\n";
    source += "        if (stencilPassed && face.depthMode != 0u)\n        {\n";
    source += "            uint bytes = face.depthMode == 1u ? 2u : 4u;\n";
    source += "            device uchar* texel = gmem + face.depthBase + py * face.depthPitch + px * bytes;\n";
    source += "            depthPassed = dm2q_depth_test(texel, face, z, true);\n";
    source += "        }\n";
    source += "        if (stencilTexel != nullptr) dm2q_stencil_update(stencilTexel, face, back, stencilPassed, depthPassed);\n";
    source += "        if (!depthPassed) discard_fragment();\n";
    source += "    }\n";
    if (colorless)
    {
        source += "}\n";

        return source;
    }

    source += "    Dm2qFragmentOut out;\n";

    for (Types::U32 target = 0; target < GpuMetalMsl::OUTPUT_SLOTS; ++target)
    {
        if (((outputMask >> target) & 1u) == 0u) continue;

        source += "    out.color" + std::to_string(target) + " = " + OutputRead(layout, target) + ";\n";
    }

    if (dualSource) source += "    out.secondary = " + OutputRead(layout, 1u) + ";\n";

    source += "    return out;\n}\n";

    return source;
}

std::string GpuMetalMsl::PrepassSource(const std::string& programBody, Types::U32 fullComponents, bool merged)
{
    const Types::U32 full = fullComponents == 0u ? 1u : fullComponents;
    std::string source;

    source += "#define DM2Q_SAMPLING 1\n#define DM2Q_HIGH_REGS 1\n";
    source += "#define DM2Q_FULL_COUNT " + Count(full) + "\n#define DM2Q_MERGED_REGS " + std::string(merged ? "1" : "0") + "\n";
    source += "#define DM2Q_BLOCK_LIMIT " + Count(Ir3Msl::DEFAULT_BLOCK_LIMIT) + "\n";
    source += SURFACE_COMMON;
    source += DRAW_TYPES;
    source += Ir3Msl::Runtime();
    source += SAMPLING_RUNTIME;
    source += "kernel void Dm2qPrepass(device uint* consts [[buffer(0)]], constant uint* params [[buffer(1)]],\n";
    source += "    device const ulong* pages [[buffer(2)]], constant Dm2qFragmentInterface& face [[buffer(3)]],\n";
    source += "    uint lane [[thread_position_in_threadgroup]])\n";
    source += "{\n";
    source += "    threadgroup uint sharedFull[32];\n";
    source += "    threadgroup ushort sharedHalf[64];\n";
    source += "    thread uint full[" + Count(full) + "] = {};\n";
    source += "    thread uint high[32] = {};\n";
    source += "    thread ushort hreg[" + Count(merged ? 1u : Ir3::HALF_LIMIT) + "] = {};\n";
    source += "    for (uint k = 0u; k < 32u; ++k) sharedFull[k] = 0u;\n";
    source += "    for (uint k = 0u; k < 64u; ++k) sharedHalf[k] = 0u;\n";
    source += "    Dm2qState s;\n";
    source += "    s.full = full; s.hreg = hreg; s.sharedFull = sharedFull; s.sharedHalf = sharedHalf;\n";
    source += "    s.consts = consts; s.varyings = nullptr; s.globalMem = consts; s.localMem = sharedFull;\n";
    source += "    s.privateMem = full; s.params = params; s.log = nullptr; s.pages = pages; s.tables = &face.tables;\n";
    source += "    s.nativeTextures = nullptr; s.nativeVolumes = nullptr; s.nativeSamplers = nullptr; s.high = high;\n";
    source += "    s.a0 = 0u; s.a1 = 0u; s.p0[0] = 0u; s.p0[1] = 0u; s.p0[2] = 0u; s.p0[3] = 0u;\n";
    source += "    s.predMask = 0u; s.predMode = 0u; s.lane = lane; s.laneCount = 1u;\n";
    source += "    s.firstLane = 0u; s.status = 0u; s.failedPc = 0xffffffffu; s.aliasValid = 0u; s.rtAliasValid = 0u;\n";
    source += "    uint tpc = 0u;\n    uint tstate = 0u;\n";
    source += "    threadgroup_barrier(mem_flags::mem_threadgroup);\n";
    source += programBody;
    source += "}\n";

    return source;
}
