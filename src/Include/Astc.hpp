#pragma once

#include "Types.hpp"

namespace Astc
{
    static constexpr Types::U32 BLOCK_BYTES = 16u;
    static constexpr Types::U32 MAX_BLOCK_DIMENSION = 12u;
    static constexpr Types::U32 MAX_TEXELS = MAX_BLOCK_DIMENSION * MAX_BLOCK_DIMENSION;

    bool BlockSize(Types::U32 format, Types::U32& width, Types::U32& height);
    void DecodeBlock(const Types::U8* block, Types::U32 blockWidth, Types::U32 blockHeight, bool srgb, Types::U16 texels[][4]);
}
