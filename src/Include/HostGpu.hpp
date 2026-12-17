#pragma once

#include "Surface.hpp"

namespace HostGpu
{
    struct Scale
    {
        Types::U32 sourceWidth;
        Types::U32 sourceHeight;
        Types::U32 width;
        Types::U32 height;
        float sourceX;
        float sourceY;
        float stepX;
        float stepY;
        Types::U32 filter;
    };

    bool Available();
    bool ScaleRgba(const Types::U8* source, Types::U8* destination, const Scale& scale);
    bool ScaleSurface(Surface::View& source, Surface::View& destination, const Scale& scale,
                      Types::U32 x, Types::U32 y, Types::Status& status);
}
