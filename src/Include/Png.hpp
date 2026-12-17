#pragma once

#include "Types.hpp"

namespace Png
{
    static constexpr Types::U32 MAX_DIMENSION = 16384u;
    static constexpr Types::U32 BYTES_PER_PIXEL = 4u;
    static constexpr Types::U32 STORED_BLOCK_LIMIT = 65535u;

    Types::U32 Crc32(const Types::U8* data, Types::U64 length, Types::U32 running);
    Types::U32 Adler32(const Types::U8* data, Types::U64 length, Types::U32 running);

    Types::U64 EncodedBytes(Types::U32 width, Types::U32 height);
    Types::Status EncodeRgba(const Types::U8* rgba, Types::U32 width, Types::U32 height, Types::U8* destination,
                             Types::U64 capacity, Types::U64& written);
    Types::Status WriteRgba(const char* path, const Types::U8* rgba, Types::U32 width, Types::U32 height);
}
