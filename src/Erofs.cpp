#include "Erofs.hpp"

#include <algorithm>
#include <compression.h>
#include <cstring>

struct Superblock
{
    Types::U32 blockBits;
    Types::U32 blockBytes;
    Types::U64 rootNid;
    Types::U64 metaBlockAddress;
};

struct ClusterMap
{
    Types::U32 type;
    Types::U32 clusterOffset;
    Types::U32 physicalBlock;
};

struct Extent
{
    Types::U64 logical;
    Types::U32 physicalBlock;
    Types::U32 type;
};

static Types::U16 Le16(const Types::U8* bytes)
{
    return static_cast<Types::U16>(bytes[0] | (bytes[1] << 8));
}

static Types::U32 Le32(const Types::U8* bytes)
{
    return static_cast<Types::U32>(bytes[0]) | (static_cast<Types::U32>(bytes[1]) << 8) | (static_cast<Types::U32>(bytes[2]) << 16) |
           (static_cast<Types::U32>(bytes[3]) << 24);
}

static Types::U64 Le64(const Types::U8* bytes)
{
    return static_cast<Types::U64>(Le32(bytes)) | (static_cast<Types::U64>(Le32(bytes + 4)) << 32);
}

static bool ReadBytes(const Erofs::Image& image, Types::U64 offset, void* destination, Types::U64 length)
{
    if (length == 0) return true;

    return image.read != nullptr && image.read(image.context, offset, destination, length);
}

static bool LoadSuperblock(const Erofs::Image& image, Superblock& superblock)
{
    Types::U8 raw[128];

    if (!ReadBytes(image, Erofs::SUPERBLOCK_OFFSET, raw, sizeof(raw))) return false;
    if (Le32(raw) != Erofs::MAGIC) return false;

    superblock.blockBits = raw[12];

    if (superblock.blockBits < 9 || superblock.blockBits > 16) return false;

    superblock.blockBytes = 1u << superblock.blockBits;
    superblock.rootNid = Le16(raw + 14);
    superblock.metaBlockAddress = Le32(raw + 40);

    return true;
}

static bool LoadInode(const Erofs::Image& image, const Superblock& superblock, Types::U64 nid, Erofs::Inode& inode)
{
    Types::U8 raw[Erofs::EXTENDED_INODE_BYTES];
    const Types::U64 location = (superblock.metaBlockAddress << superblock.blockBits) + nid * Erofs::SLOT_BYTES;

    if (!ReadBytes(image, location, raw, Erofs::COMPACT_INODE_BYTES)) return false;

    const Types::U16 format = Le16(raw);
    const bool extended = (format & 1) != 0;

    if (extended && !ReadBytes(image, location, raw, Erofs::EXTENDED_INODE_BYTES)) return false;

    const Types::U16 xattrCount = Le16(raw + 2);

    inode.nid = nid;
    inode.location = location;
    inode.layout = (format >> 1) & 7;
    inode.inodeBytes = extended ? Erofs::EXTENDED_INODE_BYTES : Erofs::COMPACT_INODE_BYTES;
    inode.xattrBytes = xattrCount == 0 ? 0 : Erofs::XATTR_HEADER_BYTES + (xattrCount - 1u) * Erofs::XATTR_ENTRY_BYTES;
    inode.mode = Le16(raw + 4);
    inode.size = extended ? Le64(raw + 8) : Le32(raw + 8);
    inode.blockAddress = Le32(raw + 16);

    return true;
}

static bool ReadFlat(const Erofs::Image& image, const Superblock& superblock, const Erofs::Inode& inode, std::vector<Types::U8>& data)
{
    const Types::U64 tail = inode.layout == Erofs::LAYOUT_FLAT_INLINE ? inode.size % superblock.blockBytes : 0;
    const Types::U64 blocked = inode.size - tail;

    data.resize(static_cast<std::size_t>(inode.size));

    if (!ReadBytes(image, static_cast<Types::U64>(inode.blockAddress) << superblock.blockBits, data.data(), blocked)) return false;

    return ReadBytes(image, inode.location + inode.inodeBytes + inode.xattrBytes, data.data() + blocked, tail);
}

static Types::U32 DecodeCompactedBits(Types::U32 loBits, const Types::U8* pack, Types::U32 bitPosition, Types::U32& type)
{
    const Types::U32 value = Le32(pack + bitPosition / 8) >> (bitPosition & 7);

    type = (value >> loBits) & 3;

    return value & ((1u << loBits) - 1u);
}

static bool CompactCluster(const Erofs::Image& image, Types::U64 base, Types::U32 totalClusters, Types::U16 advise, Types::U32 clusterBits,
                           Types::U32 cluster, ClusterMap& map)
{
    const Types::U32 initial4b = static_cast<Types::U32>(((32 - base % 32) / 4) & 7);
    Types::U32 compacted2b = 0;
    Types::U64 position = base;
    Types::U32 shift = 2;
    Types::U32 index = cluster;

    if ((advise & Erofs::ADVISE_COMPACTED_2B) != 0 && initial4b < totalClusters) compacted2b = (totalClusters - initial4b) / 16 * 16;

    if (index >= initial4b)
    {
        position += initial4b * 4ull;
        index -= initial4b;

        if (index < compacted2b)
        {
            shift = 1;
        }
        else
        {
            position += compacted2b * 2ull;
            index -= compacted2b;
        }
    }

    position += static_cast<Types::U64>(index) << shift;

    Types::U32 count = 0;

    if (shift == 2 && clusterBits <= 14) count = 2;
    if (shift == 1 && clusterBits <= 12) count = 16;
    if (count == 0) return false;

    const Types::U32 packBytes = count << shift;
    const Types::U64 packStart = position / packBytes * packBytes;
    Types::U8 pack[32 + 4] = {};

    if (!ReadBytes(image, packStart, pack, packBytes)) return false;

    const Types::U32 loBits = std::max<Types::U32>(clusterBits, 12);
    const Types::U32 encodeBits = (packBytes - 4) * 8 / count;
    Types::I32 slot = static_cast<Types::I32>((position - packStart) >> shift);
    Types::U32 type = 0;
    Types::U32 low = DecodeCompactedBits(loBits, pack, encodeBits * static_cast<Types::U32>(slot), type);

    map.type = type;

    if (type == Erofs::CLUSTER_NONHEAD) return true;

    map.clusterOffset = low;

    Types::U32 blocks = 1;

    while (slot > 0)
    {
        --slot;
        low = DecodeCompactedBits(loBits, pack, encodeBits * static_cast<Types::U32>(slot), type);

        if (type == Erofs::CLUSTER_NONHEAD) slot -= static_cast<Types::I32>(low);
        if (slot >= 0) ++blocks;
    }

    map.physicalBlock = Le32(pack + packBytes - 4) + blocks;

    return true;
}

static bool FullCluster(const Erofs::Image& image, Types::U64 base, Types::U32 cluster, ClusterMap& map)
{
    Types::U8 raw[Erofs::FULL_INDEX_BYTES];

    if (!ReadBytes(image, base + static_cast<Types::U64>(cluster) * Erofs::FULL_INDEX_BYTES, raw, sizeof(raw))) return false;

    map.type = Le16(raw) & 3;
    map.clusterOffset = Le16(raw + 2);
    map.physicalBlock = Le32(raw + 4);

    return true;
}

static bool DecompressExtent(const Erofs::Image& image, const Superblock& superblock, const Extent& extent, Types::U64 length,
                             Types::U8* output)
{
    std::vector<Types::U8> block(superblock.blockBytes);

    if (!ReadBytes(image, static_cast<Types::U64>(extent.physicalBlock) << superblock.blockBits, block.data(), block.size())) return false;

    if (extent.type == Erofs::CLUSTER_PLAIN)
    {
        if (length > block.size()) return false;

        std::memcpy(output, block.data(), static_cast<std::size_t>(length));

        return true;
    }

    std::size_t start = 0;

    while (start < block.size() && block[start] == 0) ++start;

    if (start == block.size()) return false;

    std::vector<Types::U8> decoded(static_cast<std::size_t>(length) + superblock.blockBytes);
    const std::size_t produced =
        compression_decode_buffer(decoded.data(), decoded.size(), block.data() + start, block.size() - start, nullptr, COMPRESSION_LZ4_RAW);

    if (produced < length) return false;

    std::memcpy(output, decoded.data(), static_cast<std::size_t>(length));

    return true;
}

static bool ReadCompressed(const Erofs::Image& image, const Superblock& superblock, const Erofs::Inode& inode,
                           std::vector<Types::U8>& data)
{
    const Types::U64 base = ((inode.location + inode.inodeBytes + inode.xattrBytes + 7) & ~7ull);
    Types::U8 header[Erofs::MAP_HEADER_BYTES];

    if (!ReadBytes(image, base, header, sizeof(header))) return false;

    const Types::U16 advise = Le16(header + 4);
    const Types::U8 algorithms = header[6];
    const Types::U32 clusterBits = superblock.blockBits + (header[7] & 7);
    const Types::U16 unsupported = Erofs::ADVISE_BIG_PCLUSTER_1 | Erofs::ADVISE_BIG_PCLUSTER_2 | Erofs::ADVISE_INLINE_PCLUSTER |
                                   Erofs::ADVISE_FRAGMENT_PCLUSTER;

    if ((advise & unsupported) != 0 || (algorithms & 0x0F) != Erofs::ALGORITHM_LZ4) return false;
    if (clusterBits > Erofs::MAX_LOGICAL_CLUSTER_BITS) return false;

    const Types::U64 clusterBytes = 1ull << clusterBits;
    const Types::U32 totalClusters = static_cast<Types::U32>((inode.size + clusterBytes - 1) >> clusterBits);
    const Types::U64 indexBase = base + Erofs::MAP_HEADER_BYTES;
    std::vector<Extent> extents;

    for (Types::U32 cluster = 0; cluster < totalClusters; ++cluster)
    {
        ClusterMap map = {};
        const bool decoded = inode.layout == Erofs::LAYOUT_COMPRESSED_FULL
                                 ? FullCluster(image, indexBase, cluster, map)
                                 : CompactCluster(image, indexBase, totalClusters, advise, clusterBits, cluster, map);

        if (!decoded) return false;
        if (map.type == Erofs::CLUSTER_NONHEAD) continue;
        if (map.type == Erofs::CLUSTER_HEAD2 && (algorithms >> 4) != Erofs::ALGORITHM_LZ4) return false;

        const Types::U64 logical = (static_cast<Types::U64>(cluster) << clusterBits) + map.clusterOffset;

        if (logical >= inode.size) continue;

        extents.push_back({ logical, map.physicalBlock, map.type == Erofs::CLUSTER_PLAIN ? Erofs::CLUSTER_PLAIN : Erofs::CLUSTER_HEAD });
    }

    if (extents.empty() || extents.front().logical != 0) return false;

    data.assign(static_cast<std::size_t>(inode.size), 0);

    for (std::size_t index = 0; index < extents.size(); ++index)
    {
        const Types::U64 end = index + 1 < extents.size() ? extents[index + 1].logical : inode.size;

        if (end <= extents[index].logical) return false;
        if (!DecompressExtent(image, superblock, extents[index], end - extents[index].logical, data.data() + extents[index].logical))
            return false;
    }

    return true;
}

static bool ReadInodeData(const Erofs::Image& image, const Superblock& superblock, const Erofs::Inode& inode, std::vector<Types::U8>& data)
{
    if (inode.size > Erofs::MAX_FILE_BYTES) return false;
    if (inode.layout == Erofs::LAYOUT_FLAT_PLAIN || inode.layout == Erofs::LAYOUT_FLAT_INLINE) return ReadFlat(image, superblock, inode, data);
    if (inode.layout == Erofs::LAYOUT_COMPRESSED_FULL || inode.layout == Erofs::LAYOUT_COMPRESSED_COMPACT)
        return ReadCompressed(image, superblock, inode, data);

    return false;
}

static bool FindEntry(const std::vector<Types::U8>& directory, Types::U32 blockBytes, const char* name, Types::U32 nameLength,
                      Types::U64& nid)
{
    for (std::size_t blockStart = 0; blockStart < directory.size(); blockStart += blockBytes)
    {
        const std::size_t blockLength = std::min<std::size_t>(blockBytes, directory.size() - blockStart);
        const Types::U8* block = directory.data() + blockStart;

        if (blockLength < Erofs::DIRENT_BYTES) return false;

        const Types::U32 count = Le16(block + 8) / Erofs::DIRENT_BYTES;

        if (count == 0 || count * Erofs::DIRENT_BYTES > blockLength) return false;

        for (Types::U32 index = 0; index < count; ++index)
        {
            const Types::U8* entry = block + index * Erofs::DIRENT_BYTES;
            const Types::U32 nameStart = Le16(entry + 8);
            Types::U32 nameEnd = index + 1 < count ? Le16(entry + Erofs::DIRENT_BYTES + 8) : static_cast<Types::U32>(blockLength);

            if (nameStart > nameEnd || nameEnd > blockLength) return false;

            const Types::U8* found = static_cast<const Types::U8*>(std::memchr(block + nameStart, 0, nameEnd - nameStart));

            if (found != nullptr) nameEnd = static_cast<Types::U32>(found - block);

            if (nameEnd - nameStart == nameLength && std::memcmp(block + nameStart, name, nameLength) == 0)
            {
                nid = Le64(entry);
                return true;
            }
        }
    }

    return false;
}

bool Erofs::Probe(const Erofs::Image& image)
{
    Superblock superblock = {};

    return LoadSuperblock(image, superblock);
}

bool Erofs::Lookup(const Erofs::Image& image, const char* path, Erofs::Inode& inode)
{
    Superblock superblock = {};

    if (path == nullptr || !LoadSuperblock(image, superblock)) return false;
    if (!LoadInode(image, superblock, superblock.rootNid, inode)) return false;

    const char* cursor = path;
    Types::U32 depth = 0;

    while (*cursor != 0)
    {
        while (*cursor == '/') ++cursor;

        if (*cursor == 0) break;

        const char* end = cursor;

        while (*end != 0 && *end != '/') ++end;

        const Types::U32 length = static_cast<Types::U32>(end - cursor);
        std::vector<Types::U8> directory;
        Types::U64 nid = 0;

        if (length > Erofs::MAX_NAME_BYTES || ++depth > Erofs::MAX_PATH_DEPTH) return false;
        if ((inode.mode & Erofs::MODE_TYPE_MASK) != Erofs::MODE_DIRECTORY) return false;
        if (!ReadInodeData(image, superblock, inode, directory)) return false;
        if (!FindEntry(directory, superblock.blockBytes, cursor, length, nid)) return false;
        if (!LoadInode(image, superblock, nid, inode)) return false;

        cursor = end;
    }

    return true;
}

bool Erofs::ReadFile(const Erofs::Image& image, const char* path, std::vector<Types::U8>& data)
{
    Superblock superblock = {};
    Erofs::Inode inode = {};

    if (!LoadSuperblock(image, superblock)) return false;
    if (!Erofs::Lookup(image, path, inode)) return false;
    if ((inode.mode & Erofs::MODE_TYPE_MASK) != Erofs::MODE_FILE) return false;

    return ReadInodeData(image, superblock, inode, data);
}
