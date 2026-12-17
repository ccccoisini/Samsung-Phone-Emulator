#pragma once

#include "Types.hpp"

namespace VerifiedBoot
{
    using ReadFunction = bool (*)(Types::U64 offset, void* destination, Types::U64 length);

    enum class LockState : Types::U32
    {
        Locked = 0,
        Unlocked = 1
    };

    static constexpr Types::U32 DIGEST_BYTES = 32;
    static constexpr Types::U32 MAX_IMAGES = 16;
    static constexpr Types::U32 MAX_DEPTH = 2;
    static constexpr Types::U32 VBMETA_MAX_BYTES = 65536;
    static constexpr Types::U32 VBMETA_HEADER_BYTES = 256;
    static constexpr Types::U32 FOOTER_BYTES = 64;
    static constexpr Types::U32 GPT_BLOCK_BYTES = 4096;
    static constexpr Types::U32 GPT_ENTRY_BYTES = 128;
    static constexpr Types::U32 GPT_MAX_ENTRIES = 128;
    static constexpr Types::U32 GPT_NAME_CHARACTERS = 36;
    static constexpr Types::U32 PARTITION_NAME_BYTES = 64;
    static constexpr Types::U32 DESCRIPTOR_HEADER_BYTES = 16;
    static constexpr Types::U32 CHAIN_DESCRIPTOR_BYTES = 92;
    static constexpr Types::U64 DESCRIPTOR_TAG_CHAIN_PARTITION = 4;
    static constexpr Types::U64 DESCRIPTOR_TAG_PROPERTY = 0;
    static constexpr Types::U32 PROPERTY_DESCRIPTOR_BYTES = 32;
    static constexpr const char* BOOT_SECURITY_PATCH_PROPERTY = "com.android.build.boot.security_patch";
    static constexpr Types::U32 BOOT_STATE_GREEN = 0;
    static constexpr Types::U32 BOOT_STATE_ORANGE = 2;
    static constexpr Types::U32 ABL_AVB_MAJOR = 1;
    static constexpr Types::U32 ABL_AVB_MINOR = 0;
    static constexpr Types::U32 BOOTCONFIG_TRAILER_BYTES = 20;
    static constexpr Types::U32 BOOTCONFIG_MAGIC_BYTES = 12;
    static constexpr const char* BOOTCONFIG_MAGIC = "#BOOTCONFIG\n";
    static constexpr const char* MAIN_PARTITION = "vbmeta";

    static constexpr const char* OWNED_PREFIXES[] = {
        "androidboot.verifiedbootstate=",
        "androidboot.vbmeta.",
        "androidboot.veritymode",
        "androidboot.flash.locked=",
        "androidboot.warranty_bit=",
    };
    static constexpr Types::U32 OWNED_PREFIX_COUNT = sizeof(OWNED_PREFIXES) / sizeof(OWNED_PREFIXES[0]);

    struct Image
    {
        char partition[PARTITION_NAME_BYTES];
        Types::U64 offset;
        Types::U32 bytes;
    };

    struct Measurement
    {
        bool valid;
        Types::U32 imageCount;
        Types::U64 totalBytes;
        Types::U32 requiredMajor;
        Types::U32 requiredMinor;
        Types::U32 flags;
        Types::U8 digest[DIGEST_BYTES];
        Types::U8 keyDigest[DIGEST_BYTES];
        Image images[MAX_IMAGES];
        Types::U32 bootPatchLevel;
    };

    bool Measure(ReadFunction read, Measurement& measurement);
    bool MeasureDisk(const char* path, Measurement& measurement);

    void Configure(LockState state, const Measurement& measurement);
    void Reset();

    bool IsOwnedArgument(const char* argument, Types::U64 length);
    bool StripOwnedArguments(const char* source, char* destination, Types::U64 capacity);
    bool AppendArguments(char* buffer, Types::U64 capacity);
    bool ComposeCommandLine(const char* source, char* destination, Types::U64 capacity);
    Types::U32 FilterBootconfig(Types::U8* block, Types::U32 bytes);

    bool Locked();
    Types::U32 BootState();
    const Types::U8* BootKey();
    const Types::U8* BootHash();
    const Measurement& Current();
}
