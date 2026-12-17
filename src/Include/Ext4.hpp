#pragma once

#include "Types.hpp"

namespace Ext4
{
    static constexpr Types::U32 BLOCK_BYTES = 4096;
    static constexpr Types::U32 SUPERBLOCK_OFFSET = 1024;
    static constexpr Types::U32 INODE_BYTES = 256;
    static constexpr Types::U32 EXTRA_ISIZE = 32;
    static constexpr Types::U32 GOOD_OLD_INODE_BYTES = 128;
    static constexpr Types::U32 DESCRIPTOR_BYTES = 32;
    static constexpr Types::U32 FIRST_INODE = 11;
    static constexpr Types::U32 ROOT_INODE = 2;
    static constexpr Types::U32 JOURNAL_INODE = 8;
    static constexpr Types::U32 LOST_FOUND_INODE = 11;
    static constexpr Types::U32 DEFAULT_INODES = 2048;
    static constexpr Types::U32 JOURNAL_BLOCKS = 1024;
    static constexpr Types::U32 MIN_FORMAT_BLOCKS = 2048;
    static constexpr Types::U32 MAX_NAME_BYTES = 255;
    static constexpr Types::U32 MAX_EXTENTS = 4;
    static constexpr Types::U32 MAX_LABEL_BYTES = 64;

    static constexpr Types::U16 MAGIC = 0xEF53;
    static constexpr Types::U16 EXTENT_MAGIC = 0xF30A;
    static constexpr Types::U32 XATTR_MAGIC = 0xEA020000u;
    static constexpr Types::U8 XATTR_INDEX_SECURITY = 6;
    static constexpr const char* XATTR_SELINUX = "selinux";
    static constexpr Types::U32 JOURNAL_MAGIC = 0xC03B3998u;
    static constexpr Types::U32 JOURNAL_SUPERBLOCK_V2 = 4;

    static constexpr Types::U32 COMPAT_HAS_JOURNAL = 0x4;
    static constexpr Types::U32 COMPAT_EXT_ATTR = 0x8;
    static constexpr Types::U32 INCOMPAT_FILETYPE = 0x2;
    static constexpr Types::U32 INCOMPAT_EXTENTS = 0x40;
    static constexpr Types::U32 RO_COMPAT_SPARSE_SUPER = 0x1;
    static constexpr Types::U32 RO_COMPAT_LARGE_FILE = 0x2;
    static constexpr Types::U32 RO_COMPAT_HUGE_FILE = 0x8;
    static constexpr Types::U32 RO_COMPAT_DIR_NLINK = 0x20;
    static constexpr Types::U32 RO_COMPAT_EXTRA_ISIZE = 0x40;
    static constexpr Types::U32 SUPPORTED_INCOMPAT = INCOMPAT_FILETYPE | INCOMPAT_EXTENTS;
    static constexpr Types::U32 SUPPORTED_RO_COMPAT = RO_COMPAT_SPARSE_SUPER | RO_COMPAT_LARGE_FILE | RO_COMPAT_HUGE_FILE |
                                                      RO_COMPAT_DIR_NLINK | RO_COMPAT_EXTRA_ISIZE;
    static constexpr Types::U32 FLAGS_UNSIGNED_HASH = 0x2;
    static constexpr Types::U32 EXTENTS_FLAG = 0x80000;
    static constexpr Types::U32 JOURNAL_BACKUP_BLOCKS = 1;

    static constexpr Types::U16 MODE_DIRECTORY = 0x4000;
    static constexpr Types::U16 MODE_FILE = 0x8000;
    static constexpr Types::U8 TYPE_FILE = 1;
    static constexpr Types::U8 TYPE_DIRECTORY = 2;

    using ReadBlock = bool (*)(void* context, Types::U64 block, Types::U8* data);
    using WriteBlock = bool (*)(void* context, Types::U64 block, const Types::U8* data);

    struct Device
    {
        ReadBlock read;
        WriteBlock write;
        void* context;
        Types::U64 blocks;
    };

    struct Owner
    {
        Types::U32 uid;
        Types::U32 gid;
        Types::U16 mode;
        const char* label;
    };

    struct Inode
    {
        Types::U16 mode;
        Types::U32 uid;
        Types::U32 gid;
        Types::U64 size;
        Types::U16 links;
        Types::U32 extentCount;
        Types::U32 extentFirst[MAX_EXTENTS];
        Types::U32 extentLength[MAX_EXTENTS];
        Types::U64 extentStart[MAX_EXTENTS];
        char label[MAX_LABEL_BYTES];
    };

    bool Probe(const Device& device);
    bool Writable(const Device& device);
    bool Format(const Device& device, const Owner& root, Types::U32 timestamp, const Types::U8* uuid);
    bool Lookup(const Device& device, const char* path, Types::U32& inode);
    bool ReadInode(const Device& device, Types::U32 number, Inode& inode);
    bool ReadFile(const Device& device, Types::U32 number, Types::U8* data, Types::U32 capacity, Types::U32& length);
    bool MakeDirectory(const Device& device, Types::U32 parent, const char* name, const Owner& owner, Types::U32 timestamp,
                       Types::U32& inode);
    bool WriteFile(const Device& device, Types::U32 parent, const char* name, const Types::U8* data, Types::U32 length,
                   const Owner& owner, Types::U32 timestamp);
}
