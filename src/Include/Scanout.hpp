#pragma once

#include "Mdss.hpp"
#include "Smmu.hpp"
#include "Types.hpp"

#include <string>

namespace Scanout
{
    static constexpr Types::U32 MAX_WIDTH = 4096u;
    static constexpr Types::U32 MAX_HEIGHT = 4096u;
    static constexpr Types::U32 MAX_ROW_BYTES = 0x10000u;
    static constexpr Types::U32 MAX_BANDS = 8u;
    static constexpr Types::U32 MIN_BAND_ROWS = 64u;
    static constexpr Types::U32 CHUNK_ROWS = 16u;
    static constexpr Types::U32 BLEND_LANES = 8u;
    static constexpr Types::U32 UBWC_CAPTURE_ROW_ALIGNMENT = 64u;
    static constexpr Types::U32 DUMP_HISTOGRAM_ENTRIES = 6u;
    static constexpr Types::U32 NO_BYTE = 0xFFu;
    static constexpr Types::U64 MAX_TRANSFORM_PIXELS = static_cast<Types::U64>(MAX_WIDTH) * MAX_HEIGHT;

    static constexpr Types::U32 FORMAT_ALPHA_ENABLE = 1u << 8;
    static constexpr Types::U32 FORMAT_BPP_SHIFT = 9u;
    static constexpr Types::U32 FORMAT_ROTATE_90 = 1u << 11;
    static constexpr Types::U32 FORMAT_UNPACK_COUNT_SHIFT = 12u;
    static constexpr Types::U32 FORMAT_DX = 1u << 14;
    static constexpr Types::U32 FORMAT_YUV = 1u << 15;
    static constexpr Types::U32 FORMAT_WIDE = 1u << 16;
    static constexpr Types::U32 FORMAT_UNPACK_TIGHT = 1u << 17;
    static constexpr Types::U32 FORMAT_UNPACK_ALIGN_MSB = 1u << 18;
    static constexpr Types::U32 FORMAT_PLANES_SHIFT = 19u;
    static constexpr Types::U32 FORMAT_SOLID_FILL = 1u << 22;
    static constexpr Types::U32 FORMAT_CHROMA_SHIFT = 23u;
    static constexpr Types::U32 FORMAT_FETCH_SHIFT = 30u;
    static constexpr Types::U32 FETCH_LINEAR = 0u;
    static constexpr Types::U32 FETCH_TILE = 1u;
    static constexpr Types::U32 FETCH_UBWC = 2u;
    static constexpr Types::U32 PLANES_PSEUDO_PLANAR = 2u;
    static constexpr Types::U32 CHROMA_420 = 3u;

    static constexpr Types::U32 CSC_OP_ENABLE = 1u << 0;
    static constexpr Types::U32 CSC_MATRIX_WORD = 1u;
    static constexpr Types::U32 CSC_PRE_CLAMP_WORD = 6u;
    static constexpr Types::U32 CSC_POST_CLAMP_WORD = 9u;
    static constexpr Types::U32 CSC_PRE_BIAS_WORD = 12u;
    static constexpr Types::U32 CSC_POST_BIAS_WORD = 15u;
    static constexpr Types::U32 CSC_COEFFICIENT_BITS = 13u;
    static constexpr Types::U32 CSC_FRACTION_BITS = 9u;
    static constexpr Types::U32 CSC_BIAS_BITS = 16u;
    static constexpr Types::U32 CSC_DATA_MASK = 0x3FFu;
    static constexpr Types::U32 CSC_INPUT_SHIFT = 2u;

    static constexpr Types::U32 OP_MODE_BWC_ENABLE = 1u << 0;
    static constexpr Types::U32 OP_MODE_FLIP_LR = 1u << 13;
    static constexpr Types::U32 OP_MODE_FLIP_UD = 1u << 14;

    static constexpr Types::U32 BLEND_FG_SELECT_MASK = 0x3u;
    static constexpr Types::U32 BLEND_FG_INV_ALPHA = 1u << 2;
    static constexpr Types::U32 BLEND_FG_MOD_ALPHA = 1u << 3;
    static constexpr Types::U32 BLEND_FG_INV_MOD_ALPHA = 1u << 4;
    static constexpr Types::U32 BLEND_FG_TRANSP_EN = 1u << 5;
    static constexpr Types::U32 BLEND_BG_SELECT_SHIFT = 8u;
    static constexpr Types::U32 BLEND_BG_INV_ALPHA = 1u << 10;
    static constexpr Types::U32 BLEND_BG_MOD_ALPHA = 1u << 11;
    static constexpr Types::U32 BLEND_BG_INV_MOD_ALPHA = 1u << 12;
    static constexpr Types::U32 BLEND_BG_TRANSP_EN = 1u << 13;
    static constexpr Types::U32 SELECT_FG_CONST = 0u;
    static constexpr Types::U32 SELECT_BG_CONST = 1u;
    static constexpr Types::U32 SELECT_FG_PIXEL = 2u;
    static constexpr Types::U32 SELECT_BG_PIXEL = 3u;

    static constexpr Types::U8 REFUSAL_STRIPE_PERIOD = 16u;

    enum class Refusal : Types::U8
    {
        None = 0,
        NoCommit,
        Geometry,
        Ubwc,
        TileFetch,
        Yuv,
        TenBit,
        WideFormat,
        Unpack,
        Rotation,
        Scaling,
        Decimation,
        SolidFill,
        Secure,
        ColorKey,
        Pitch
    };

    struct Pixel
    {
        Types::U8 red;
        Types::U8 green;
        Types::U8 blue;
        Types::U8 alpha;
    };

    struct AlphaSource
    {
        Types::U32 selector;
        Types::U8 value;
        Types::U8 table[256];
    };

    struct BlendPlan
    {
        bool store;
        bool opaque;
        AlphaSource foreground;
        AlphaSource background;
    };

    struct PixelFormat
    {
        Types::U32 bytesPerPixel;
        Types::U32 componentCount;
        Types::U32 componentOf[4];
        Types::U32 widthOf[4];
        bool alphaEnabled;
        bool yuv;
        bool chromaSwapped;
    };

    struct Csc
    {
        Types::I32 matrix[9];
        Types::I32 preBias[3];
        Types::I32 postBias[3];
        Types::I32 preLow[3];
        Types::I32 preHigh[3];
        Types::I32 postLow[3];
        Types::I32 postHigh[3];
    };

    struct LayerReport
    {
        Refusal refusal;
        Smmu::Mapping mapping;
        Types::GuestPhys physical;
        Types::U32 unreachableChunks;
        Types::U32 pixelsWritten;
    };

    struct Report
    {
        Types::U32 width;
        Types::U32 height;
        Types::U32 layerCount;
        Types::U32 refusedLayers;
        Types::U32 unreachableChunks;
        Refusal firstRefusal;
        LayerReport layers[Mdss::MAX_LAYERS];
    };

    const char* RefusalName(Refusal refusal);

    Refusal DescribeFormat(Types::U32 format, Types::U32 unpack, PixelFormat& described);
    Pixel DecodePixel(const PixelFormat& described, const Types::U8* bytes);
    bool DecodeCsc(const Types::U32* words, Csc& csc);
    Pixel ConvertYuv(const Csc& csc, Types::U8 luma, Types::U8 blueDifference, Types::U8 redDifference);
    Pixel Blend(Pixel foreground, Pixel background, Types::U32 blendOp, Types::U32 foregroundConstant,
                Types::U32 backgroundConstant);
    void PlanBlend(Types::U32 blendOp, Types::U32 foregroundConstant, Types::U32 backgroundConstant, bool baseStage, BlendPlan& plan);
    void BlendRow(Types::U8* target, const Types::U8* source, Types::U32 count, const BlendPlan& plan);

    Refusal CheckLayer(const Mdss::Layer& layer);
    Types::U64 FrameBytes(const Mdss::Composition& composition);
    Types::Status Compose(const Mdss::Composition& composition, Types::U8* rgba, Types::U64 capacity, Report& report);
    Types::Status Compose(const Mdss::Composition& composition, Types::U8* rgba, Types::U64 capacity, Report& report,
                          const Mdss::SourceSnapshot* sources);
    void CaptureSources(const Mdss::Composition& composition, Mdss::SourceSnapshot& snapshot);
    std::string DumpLayer(const Mdss::Layer& layer, const std::string& prefix);
}
