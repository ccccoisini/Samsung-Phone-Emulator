#pragma once

#include "Types.hpp"

#include <vector>

namespace Erofs
{
    static constexpr Types::U32 SUPERBLOCK_OFFSET = 1024;
    static constexpr Types::U32 MAGIC = 0xE0F5E1E2;
    static constexpr Types::U32 SLOT_BYTES = 32;
    static constexpr Types::U32 COMPACT_INODE_BYTES = 32;
    static constexpr Types::U32 EXTENDED_INODE_BYTES = 64;
    static constexpr Types::U32 XATTR_HEADER_BYTES = 12;
    static constexpr Types::U32 XATTR_ENTRY_BYTES = 4;
    static constexpr Types::U32 DIRENT_BYTES = 12;
    static constexpr Types::U32 MAP_HEADER_BYTES = 8;
    static constexpr Types::U32 FULL_INDEX_BYTES = 8;
    static constexpr Types::U32 MAX_PATH_DEPTH = 16;
    static constexpr Types::U32 MAX_NAME_BYTES = 255;
    static constexpr Types::U32 MAX_FILE_BYTES = 16 * 1024 * 1024;
    static constexpr Types::U32 MAX_LOGICAL_CLUSTER_BITS = 14;

    static constexpr Types::U32 LAYOUT_FLAT_PLAIN = 0;
    static constexpr Types::U32 LAYOUT_COMPRESSED_FULL = 1;
    static constexpr Types::U32 LAYOUT_FLAT_INLINE = 2;
    static constexpr Types::U32 LAYOUT_COMPRESSED_COMPACT = 3;

    static constexpr Types::U32 CLUSTER_PLAIN = 0;
    static constexpr Types::U32 CLUSTER_HEAD = 1;
    static constexpr Types::U32 CLUSTER_NONHEAD = 2;
    static constexpr Types::U32 CLUSTER_HEAD2 = 3;

    static constexpr Types::U16 ADVISE_COMPACTED_2B = 0x0001;
    static constexpr Types::U16 ADVISE_BIG_PCLUSTER_1 = 0x0002;
    static constexpr Types::U16 ADVISE_BIG_PCLUSTER_2 = 0x0004;
    static constexpr Types::U16 ADVISE_INLINE_PCLUSTER = 0x0008;
    static constexpr Types::U16 ADVISE_FRAGMENT_PCLUSTER = 0x0020;
    static constexpr Types::U8 ALGORITHM_LZ4 = 0;
    static constexpr Types::U16 MODE_TYPE_MASK = 0xF000;
    static constexpr Types::U16 MODE_DIRECTORY = 0x4000;
    static constexpr Types::U16 MODE_FILE = 0x8000;

    using Reader = bool (*)(void* context, Types::U64 offset, void* destination, Types::U64 length);

    struct Image
    {
        Reader read;
        void* context;
    };

    struct Inode
    {
        Types::U64 nid;
        Types::U64 location;
        Types::U32 layout;
        Types::U32 inodeBytes;
        Types::U32 xattrBytes;
        Types::U16 mode;
        Types::U64 size;
        Types::U32 blockAddress;
    };

    bool Probe(const Image& image);
    bool Lookup(const Image& image, const char* path, Inode& inode);
    bool ReadFile(const Image& image, const char* path, std::vector<Types::U8>& data);
}
