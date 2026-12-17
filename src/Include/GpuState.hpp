#pragma once

#include "GpuDraw.hpp"
#include "GpuSurface.hpp"
#include "Types.hpp"

namespace GpuState
{
    struct Decode
    {
        Types::U32 buffer;
        Types::U32 offset;
        Types::U32 format;
        Types::U32 swap;
        bool instanced;
        bool normalize;
        Types::U32 stepRate;
        Types::U32 regid;
        Types::U32 mask;
    };

    struct Output
    {
        Types::U32 regid;
        Types::U32 mask;
        Types::U32 location;
    };

    struct Rect
    {
        Types::I32 x1;
        Types::I32 y1;
        Types::I32 x2;
        Types::I32 y2;
    };

    struct Vertex
    {
        float clip[4];
        float window[3];
        float locations[GpuDraw::MAX_LOCATIONS];
    };

    struct Triangle
    {
        Vertex vertex[3];
        Types::U32 provoking;
    };

    struct Prefetch
    {
        Types::U32 source;
        Types::U32 sampler;
        Types::U32 texture;
        Types::U32 destination;
        Types::U32 mask;
        bool half;
        bool bindless;
        Types::U32 textureIndex;
        Types::U32 samplerIndex;
        Types::U32 command;
    };

    struct Setup
    {
        Types::U32 primitive;
        bool indexed;
        Types::U32 indexBytes;
        Decode decodes[GpuDraw::MAX_DECODES];
        Types::U32 decodeCount;
        Types::U32 vertexIdRegid;
        Types::U32 instanceIdRegid;
        Types::U32 indexOffset;
        Types::U32 instanceStart;
        Output outputs[GpuDraw::MAX_OUTPUTS];
        Types::U32 outputCount;
        Types::U32 positionLocation;
        Types::U32 locationCount;
        float viewport[6];
        Rect scissor;
        bool provokingLast;
        Types::U32 ij[6];
        Types::U32 fragCoordRegid;
        Types::U32 fragDepthRegid;
        Types::U32 faceRegid;
        Types::U32 interpMode[GpuDraw::MAX_LOCATIONS];
        Prefetch prefetches[GpuDraw::MAX_PREFETCHES];
        Types::U32 prefetchCount;
        Types::U32 targetCount;
        bool fragmentDisabled;
        float blendConstant[4];
        Types::U32 samples;
        Types::I32 sampleX[4];
        Types::I32 sampleY[4];
        bool frontClockwise;
        bool cullFront;
        bool cullBack;
        bool alwaysFront;
        bool rectangularLines;
        float lineHalfWidth;
        float pointSize;
        float pointMin;
        float pointMax;
        Types::U32 pointSizeLocation;
        Types::U32 depthControl;
        Types::U32 depthFormat;
        Types::U32 depthOutputRegid;
        bool polygonOffset;
        float polygonOffsetScale;
        float polygonOffsetUnits;
        float polygonOffsetClamp;
        float depthClampMin;
        float depthClampMax;
        Types::U32 stencilControl;
        Types::U32 stencilReference;
        Types::U32 stencilMask;
        Types::U32 stencilWriteMask;
        Types::U64 vsTextures;
        Types::U64 vsSamplers;
        Types::U64 psTextures;
        Types::U64 psSamplers;
        Types::U64 vsUbos[GpuExec::UBO_SLOTS];
        Types::U64 psUbos[GpuExec::UBO_SLOTS];
        Types::U64 bindlessBases[GpuExec::BINDLESS_SETS];
        Types::U32 textureWindowOffset;
    };

    struct TargetPlan
    {
        bool enabled;
        bool sysmem;
        GpuSurface::Target target;
        Types::U32 bytes;
        Types::U32 format;
        Types::U32 swap;
        Types::U32 control;
        Types::U32 blend;
        Types::U32 outputRegid;
        bool outputHalf;
        Types::I32 offsetX;
        Types::I32 offsetY;
        Types::U32 samples;
    };
}
