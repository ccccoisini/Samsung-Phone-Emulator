#include "VideoBitstream.hpp"

struct BitReader
{
    std::vector<Types::U8> bytes;
    Types::U64 position;
    bool failed;
};

static void LoadRbsp(BitReader& reader, const Types::U8* nal, Types::U64 bytes)
{
    reader.bytes.clear();
    reader.bytes.reserve(static_cast<size_t>(bytes));
    reader.position = 0;
    reader.failed = false;

    Types::U32 zeros = 0;

    for (Types::U64 index = 0; index < bytes; ++index)
    {
        if (zeros >= 2 && nal[index] == 3u)
        {
            zeros = 0;
            continue;
        }

        zeros = nal[index] == 0u ? zeros + 1 : 0;
        reader.bytes.push_back(nal[index]);
    }
}

static Types::U32 ReadBits(BitReader& reader, Types::U32 count)
{
    Types::U32 value = 0;

    for (Types::U32 bit = 0; bit < count; ++bit)
    {
        const Types::U64 byte = reader.position >> 3;

        if (byte >= reader.bytes.size())
        {
            reader.failed = true;
            return 0;
        }

        value = (value << 1) | ((reader.bytes[byte] >> (7u - (reader.position & 7u))) & 1u);
        ++reader.position;
    }

    return value;
}

static void SkipBits(BitReader& reader, Types::U32 count)
{
    for (Types::U32 bit = 0; bit < count; ++bit) ReadBits(reader, 1);
}

static Types::U32 ReadGolomb(BitReader& reader)
{
    Types::U32 zeros = 0;

    while (!reader.failed && ReadBits(reader, 1) == 0u)
    {
        if (++zeros > 31)
        {
            reader.failed = true;
            return 0;
        }
    }

    if (zeros == 0) return 0;

    return ((1u << zeros) - 1u) + ReadBits(reader, zeros);
}

static Types::I32 ReadSignedGolomb(BitReader& reader)
{
    const Types::U32 value = ReadGolomb(reader);

    return (value & 1u) != 0 ? static_cast<Types::I32>((value + 1) / 2) : -static_cast<Types::I32>(value / 2);
}

static void SkipScalingList(BitReader& reader, Types::U32 size)
{
    Types::I32 last = 8;
    Types::I32 next = 8;

    for (Types::U32 index = 0; index < size && !reader.failed; ++index)
    {
        if (next != 0) next = (last + ReadSignedGolomb(reader) + 256) % 256;

        last = next == 0 ? last : next;
    }
}

static void SkipHrd(BitReader& reader)
{
    const Types::U32 count = ReadGolomb(reader) + 1;

    SkipBits(reader, 8);

    for (Types::U32 index = 0; index < count && !reader.failed; ++index)
    {
        ReadGolomb(reader);
        ReadGolomb(reader);
        SkipBits(reader, 1);
    }

    SkipBits(reader, 20);
}

static void ParseAvcVui(BitReader& reader, VideoBitstream::StreamInfo& info)
{
    if (ReadBits(reader, 1) != 0 && ReadBits(reader, 8) == VideoBitstream::AVC_ASPECT_EXTENDED) SkipBits(reader, 32);
    if (ReadBits(reader, 1) != 0) SkipBits(reader, 1);

    if (ReadBits(reader, 1) != 0)
    {
        SkipBits(reader, 4);

        if (ReadBits(reader, 1) != 0) SkipBits(reader, 24);
    }

    if (ReadBits(reader, 1) != 0)
    {
        ReadGolomb(reader);
        ReadGolomb(reader);
    }

    if (ReadBits(reader, 1) != 0) SkipBits(reader, 65);

    const Types::U32 nalHrd = ReadBits(reader, 1);

    if (nalHrd != 0) SkipHrd(reader);

    const Types::U32 vclHrd = ReadBits(reader, 1);

    if (vclHrd != 0) SkipHrd(reader);
    if (nalHrd != 0 || vclHrd != 0) SkipBits(reader, 1);

    SkipBits(reader, 1);

    if (ReadBits(reader, 1) == 0) return;

    SkipBits(reader, 1);

    for (Types::U32 field = 0; field < 4; ++field) ReadGolomb(reader);

    const Types::U32 reorder = ReadGolomb(reader);
    const Types::U32 buffering = ReadGolomb(reader);

    if (reader.failed) return;

    info.reorderFrames = reorder;
    info.dpbFrames = buffering;
}

static bool HighProfile(Types::U32 profile)
{
    switch (profile)
    {
        case 100: case 110: case 122: case 244: case 44: case 83: case 86: case 118: case 128: case 138: case 139: case 134: case 135:
            return true;
        default:
            return false;
    }
}

void VideoBitstream::SplitAnnexB(const Types::U8* data, Types::U64 bytes, bool hevc, std::vector<Nal>& nals)
{
    nals.clear();

    Types::U64 index = 0;
    Types::U64 start = 0;
    bool open = false;

    while (index + 3 <= bytes)
    {
        const bool shortCode = data[index] == 0 && data[index + 1] == 0 && data[index + 2] == 1;

        if (!shortCode)
        {
            ++index;
            continue;
        }

        if (open)
        {
            Types::U64 end = index;

            while (end > start && data[end - 1] == 0) --end;

            if (end > start) nals.push_back({ data + start, end - start, 0 });
        }

        index += 3;
        start = index;
        open = true;
    }

    if (open && start < bytes) nals.push_back({ data + start, bytes - start, 0 });

    for (Nal& nal : nals) nal.type = hevc ? (nal.data[0] >> 1) & 0x3Fu : nal.data[0] & 0x1Fu;
}

bool VideoBitstream::IsParameterSet(const Nal& nal, bool hevc)
{
    if (hevc) return nal.type >= HEVC_NAL_VPS && nal.type <= HEVC_NAL_PPS;

    return nal.type == AVC_NAL_SPS || nal.type == AVC_NAL_PPS;
}

bool VideoBitstream::IsSlice(const Nal& nal, bool hevc)
{
    if (hevc) return nal.type <= HEVC_NAL_IRAP_LAST;

    return nal.type >= 1 && nal.type <= AVC_NAL_IDR;
}

bool VideoBitstream::ParseAvcSps(const Types::U8* nal, Types::U64 bytes, StreamInfo& info)
{
    BitReader reader;

    info = {};

    if (bytes < 4) return false;

    LoadRbsp(reader, nal + 1, bytes - 1);

    info.profile = ReadBits(reader, 8);
    SkipBits(reader, 8);
    info.level = ReadBits(reader, 8);
    ReadGolomb(reader);
    info.bitDepth = 8;

    Types::U32 chroma = 1;

    if (HighProfile(info.profile))
    {
        chroma = ReadGolomb(reader);

        if (chroma == 3) SkipBits(reader, 1);

        info.bitDepth = ReadGolomb(reader) + 8;
        ReadGolomb(reader);
        SkipBits(reader, 1);

        if (ReadBits(reader, 1) != 0)
        {
            for (Types::U32 list = 0; list < (chroma != 3 ? 8u : 12u); ++list)
            {
                if (ReadBits(reader, 1) != 0) SkipScalingList(reader, list < 6 ? 16u : 64u);
            }
        }
    }

    ReadGolomb(reader);
    info.pocType = ReadGolomb(reader);

    if (info.pocType == 0)
    {
        ReadGolomb(reader);
    }
    else if (info.pocType == 1)
    {
        SkipBits(reader, 1);
        ReadSignedGolomb(reader);
        ReadSignedGolomb(reader);

        const Types::U32 cycle = ReadGolomb(reader);

        for (Types::U32 index = 0; index < cycle && !reader.failed; ++index) ReadSignedGolomb(reader);
    }

    info.reorderFrames = ReadGolomb(reader);
    info.dpbFrames = info.reorderFrames;
    SkipBits(reader, 1);

    const Types::U32 widthMbs = ReadGolomb(reader) + 1;
    const Types::U32 heightUnits = ReadGolomb(reader) + 1;
    const Types::U32 frameOnly = ReadBits(reader, 1);

    if (frameOnly == 0) SkipBits(reader, 1);

    SkipBits(reader, 1);

    info.progressive = frameOnly != 0;
    info.codedWidth = widthMbs * 16;
    info.codedHeight = heightUnits * 16 * (2 - frameOnly);

    if (ReadBits(reader, 1) != 0)
    {
        const Types::U32 unitX = chroma == 0 || chroma == 3 ? 1u : 2u;
        const Types::U32 unitY = (chroma == 1 ? 2u : 1u) * (2 - frameOnly);

        info.cropLeft = ReadGolomb(reader) * unitX;
        info.cropRight = ReadGolomb(reader) * unitX;
        info.cropTop = ReadGolomb(reader) * unitY;
        info.cropBottom = ReadGolomb(reader) * unitY;
    }

    const bool parsed = !reader.failed && info.codedWidth != 0 && info.codedHeight != 0;

    if (info.profile == AVC_PROFILE_BASELINE) info.reorderFrames = 0;
    if (parsed && ReadBits(reader, 1) != 0) ParseAvcVui(reader, info);
    if (info.pocType == AVC_POC_DECODE_ORDER) info.reorderFrames = 0;

    return parsed;
}

bool VideoBitstream::ParseHevcSps(const Types::U8* nal, Types::U64 bytes, StreamInfo& info)
{
    BitReader reader;

    info = {};

    if (bytes < 4) return false;

    LoadRbsp(reader, nal + 2, bytes - 2);

    SkipBits(reader, 4);

    const Types::U32 subLayers = ReadBits(reader, 3);

    SkipBits(reader, 1);
    SkipBits(reader, 3);
    info.profile = ReadBits(reader, 5);
    SkipBits(reader, 32);

    const Types::U32 progressive = ReadBits(reader, 1);

    SkipBits(reader, 47);
    info.level = ReadBits(reader, 8);

    Types::U32 profilePresent[8] = {};
    Types::U32 levelPresent[8] = {};

    for (Types::U32 layer = 0; layer < subLayers; ++layer)
    {
        profilePresent[layer] = ReadBits(reader, 1);
        levelPresent[layer] = ReadBits(reader, 1);
    }

    if (subLayers > 0)
    {
        for (Types::U32 layer = subLayers; layer < 8; ++layer) SkipBits(reader, 2);
    }

    for (Types::U32 layer = 0; layer < subLayers; ++layer)
    {
        if (profilePresent[layer] != 0) SkipBits(reader, 88);
        if (levelPresent[layer] != 0) SkipBits(reader, 8);
    }

    ReadGolomb(reader);

    const Types::U32 chroma = ReadGolomb(reader);

    if (chroma == 3) SkipBits(reader, 1);

    info.codedWidth = ReadGolomb(reader);
    info.codedHeight = ReadGolomb(reader);

    if (ReadBits(reader, 1) != 0)
    {
        const Types::U32 unitX = chroma == 1 || chroma == 2 ? 2u : 1u;
        const Types::U32 unitY = chroma == 1 ? 2u : 1u;

        info.cropLeft = ReadGolomb(reader) * unitX;
        info.cropRight = ReadGolomb(reader) * unitX;
        info.cropTop = ReadGolomb(reader) * unitY;
        info.cropBottom = ReadGolomb(reader) * unitY;
    }

    info.bitDepth = ReadGolomb(reader) + 8;
    info.progressive = progressive != 0;
    info.reorderFrames = HEVC_DEFAULT_REORDER_FRAMES;

    const bool sized = !reader.failed && info.codedWidth != 0 && info.codedHeight != 0;

    ReadGolomb(reader);
    ReadGolomb(reader);

    const Types::U32 firstOrdering = ReadBits(reader, 1) != 0 ? 0u : subLayers;
    Types::U32 reorder = 0;
    Types::U32 buffering = 0;

    for (Types::U32 layer = firstOrdering; layer <= subLayers; ++layer)
    {
        buffering = ReadGolomb(reader) + 1u;
        reorder = ReadGolomb(reader);
        ReadGolomb(reader);
    }

    if (sized && !reader.failed)
    {
        info.reorderFrames = reorder;
        info.dpbFrames = buffering;
    }

    return sized;
}

void VideoBitstream::SplitVp9Superframe(const Types::U8* data, Types::U64 bytes, std::vector<Vp9Frame>& frames)
{
    frames.clear();

    if (bytes == 0) return;

    const Types::U8 marker = data[bytes - 1];

    if ((marker & VP9_SUPERFRAME_MARKER_MASK) == VP9_SUPERFRAME_MARKER)
    {
        const Types::U32 count = (marker & 7u) + 1u;
        const Types::U32 magnitude = ((marker >> 3) & 3u) + 1u;
        const Types::U64 indexBytes = 2u + static_cast<Types::U64>(magnitude) * count;

        if (bytes >= indexBytes && data[bytes - indexBytes] == marker)
        {
            const Types::U8* sizes = data + bytes - indexBytes + 1u;
            Types::U64 offset = 0;

            for (Types::U32 frame = 0; frame < count; ++frame)
            {
                Types::U64 size = 0;

                for (Types::U32 byte = 0; byte < magnitude; ++byte) size |= static_cast<Types::U64>(sizes[frame * magnitude + byte]) << (byte * 8u);

                if (size == 0 || offset + size > bytes - indexBytes) break;

                frames.push_back({ data + offset, size });
                offset += size;
            }

            if (!frames.empty()) return;
        }
    }

    frames.push_back({ data, bytes });
}

Types::U32 VideoBitstream::Vp9Level(Types::U32 width, Types::U32 height)
{
    static constexpr Types::U64 LEVELS[][2] = {
        { 36864u, 10u }, { 73728u, 11u }, { 122880u, 20u }, { 245760u, 21u }, { 552960u, 30u }, { 983040u, 31u },
        { 2228224u, 40u }, { 8912896u, 50u }, { 35651584u, 60u }
    };
    const Types::U64 samples = static_cast<Types::U64>(width) * height;

    for (const auto& level : LEVELS)
    {
        if (samples <= level[0]) return static_cast<Types::U32>(level[1]);
    }

    return 62u;
}

static void ParseVp9ColorConfig(BitReader& reader, VideoBitstream::Vp9Header& header)
{
    header.bitDepth = header.profile >= 2 ? (ReadBits(reader, 1) != 0 ? 12u : 10u) : 8u;
    header.colorSpace = ReadBits(reader, 3);

    if (header.colorSpace != VideoBitstream::VP9_COLOR_SPACE_RGB)
    {
        header.fullRange = ReadBits(reader, 1) != 0;

        if (header.profile == 1 || header.profile == 3)
        {
            header.subsamplingX = ReadBits(reader, 1);
            header.subsamplingY = ReadBits(reader, 1);
            SkipBits(reader, 1);
        }
        else
        {
            header.subsamplingX = 1;
            header.subsamplingY = 1;
        }

        return;
    }

    header.fullRange = true;
    header.subsamplingX = 0;
    header.subsamplingY = 0;

    if (header.profile == 1 || header.profile == 3) SkipBits(reader, 1);
}

bool VideoBitstream::ParseVp9Header(const Types::U8* data, Types::U64 bytes, Vp9Header& header)
{
    BitReader reader = { std::vector<Types::U8>(data, data + bytes), 0, false };

    header = {};

    if (ReadBits(reader, 2) != VP9_FRAME_MARKER) return false;

    const Types::U32 low = ReadBits(reader, 1);
    const Types::U32 high = ReadBits(reader, 1);

    header.profile = (high << 1) | low;

    if (header.profile == 3) SkipBits(reader, 1);

    header.showExistingFrame = ReadBits(reader, 1) != 0;

    if (header.showExistingFrame) return !reader.failed;

    header.keyFrame = ReadBits(reader, 1) == 0;
    header.showFrame = ReadBits(reader, 1) != 0;

    const bool errorResilient = ReadBits(reader, 1) != 0;

    if (!header.keyFrame)
    {
        header.intraOnly = header.showFrame ? false : ReadBits(reader, 1) != 0;

        if (!errorResilient) SkipBits(reader, 2);
        if (!header.intraOnly) return !reader.failed;
    }

    if (ReadBits(reader, 24) != VP9_SYNC_CODE) return false;

    if (header.keyFrame || header.profile > 0)
    {
        ParseVp9ColorConfig(reader, header);
    }
    else
    {
        header.bitDepth = 8;
        header.subsamplingX = 1;
        header.subsamplingY = 1;
    }

    if (header.intraOnly) SkipBits(reader, 8);

    header.width = ReadBits(reader, 16) + 1u;
    header.height = ReadBits(reader, 16) + 1u;
    header.sizePresent = !reader.failed;

    return !reader.failed;
}
