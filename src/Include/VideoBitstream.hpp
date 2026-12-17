#pragma once

#include "Types.hpp"

#include <vector>

namespace VideoBitstream
{
    static constexpr Types::U32 AVC_NAL_IDR = 5u;
    static constexpr Types::U32 AVC_NAL_SPS = 7u;
    static constexpr Types::U32 AVC_NAL_PPS = 8u;
    static constexpr Types::U32 AVC_PROFILE_BASELINE = 66u;
    static constexpr Types::U32 AVC_ASPECT_EXTENDED = 255u;
    static constexpr Types::U32 AVC_POC_DECODE_ORDER = 2u;
    static constexpr Types::U32 HEVC_NAL_VPS = 32u;
    static constexpr Types::U32 HEVC_NAL_SPS = 33u;
    static constexpr Types::U32 HEVC_NAL_PPS = 34u;
    static constexpr Types::U32 HEVC_NAL_IDR_FIRST = 16u;
    static constexpr Types::U32 HEVC_NAL_IRAP_LAST = 23u;
    static constexpr Types::U32 HEVC_DEFAULT_REORDER_FRAMES = 4u;

    struct Nal
    {
        const Types::U8* data;
        Types::U64 bytes;
        Types::U32 type;
    };

    struct StreamInfo
    {
        Types::U32 codedWidth;
        Types::U32 codedHeight;
        Types::U32 cropLeft;
        Types::U32 cropTop;
        Types::U32 cropRight;
        Types::U32 cropBottom;
        Types::U32 profile;
        Types::U32 level;
        Types::U32 pocType;
        Types::U32 bitDepth;
        Types::U32 reorderFrames;
        Types::U32 dpbFrames;
        bool progressive;
    };

    static constexpr Types::U32 VP9_FRAME_MARKER = 2u;
    static constexpr Types::U32 VP9_SYNC_CODE = 0x498342u;
    static constexpr Types::U32 VP9_COLOR_SPACE_RGB = 7u;
    static constexpr Types::U8 VP9_SUPERFRAME_MARKER_MASK = 0xE0u;
    static constexpr Types::U8 VP9_SUPERFRAME_MARKER = 0xC0u;

    struct Vp9Frame
    {
        const Types::U8* data;
        Types::U64 bytes;
    };

    struct Vp9Header
    {
        Types::U32 profile;
        bool showExistingFrame;
        bool keyFrame;
        bool intraOnly;
        bool showFrame;
        bool sizePresent;
        Types::U32 width;
        Types::U32 height;
        Types::U32 bitDepth;
        Types::U32 colorSpace;
        bool fullRange;
        Types::U32 subsamplingX;
        Types::U32 subsamplingY;
    };

    void SplitAnnexB(const Types::U8* data, Types::U64 bytes, bool hevc, std::vector<Nal>& nals);
    void SplitVp9Superframe(const Types::U8* data, Types::U64 bytes, std::vector<Vp9Frame>& frames);
    bool ParseVp9Header(const Types::U8* data, Types::U64 bytes, Vp9Header& header);
    Types::U32 Vp9Level(Types::U32 width, Types::U32 height);
    bool ParseAvcSps(const Types::U8* nal, Types::U64 bytes, StreamInfo& info);
    bool ParseHevcSps(const Types::U8* nal, Types::U64 bytes, StreamInfo& info);
    bool IsParameterSet(const Nal& nal, bool hevc);
    bool IsSlice(const Nal& nal, bool hevc);
}
