#pragma once

#include "Types.hpp"

#include <vector>

namespace HostVideo
{
    static constexpr Types::U32 VP9_CONFIG_RECORD_BYTES = 12u;

    enum class Codec
    {
        Avc,
        Hevc,
        Vp9
    };

    struct Frame
    {
        Types::U32 width;
        Types::U32 height;
        Types::U64 timestamp;
        std::vector<Types::U8> luma;
        std::vector<Types::U8> chroma;
        Types::U32 lumaStride;
        Types::U32 chromaStride;
    };

    struct Decoder;

    bool Available();
    Decoder* Create(Codec codec);
    void Destroy(Decoder* decoder);
    bool Decode(Decoder* decoder, const Types::U8* annexB, Types::U64 bytes, Types::U64 timestamp);
    void Flush(Decoder* decoder);
    bool TakeFrame(Decoder* decoder, Frame& frame);
    Types::U32 PendingFrames(Decoder* decoder);
}
