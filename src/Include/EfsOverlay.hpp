#pragma once

#include "DeviceIds.hpp"
#include "Keybox.hpp"
#include "Types.hpp"

namespace EfsOverlay
{
    static constexpr Types::U32 BLOCK_BYTES = 4096;
    static constexpr Types::U32 VERSION = 1;
    static constexpr Types::U32 MAX_PATH_BYTES = 1024;
    static constexpr Types::U32 MAX_FILE_BYTES = 64 * 1024;
    static constexpr const char* SUFFIX = ".efs-overlay";
    static constexpr const char* PARTITION = "efs";
    static constexpr const char* DAK_DIRECTORY = "DAK";
    static constexpr const char* EC_KEY_FILE = "GAK_EC.private";
    static constexpr const char* RSA_KEY_FILE = "GAK_RSA.private";
    static constexpr const char* EC_CERTIFICATE_PREFIX = "gakeccert";
    static constexpr const char* RSA_CERTIFICATE_PREFIX = "gakrsacert";
    static constexpr const char* DEVICE_IDS_FILE = "gakdeviceids";
    static constexpr Types::U32 PROVISION_REVISION = 2;
    static constexpr const char* ROOT_LABEL = "u:object_r:efs_file:s0";
    static constexpr const char* DAK_LABEL = "u:object_r:dak_efs_file:s0";
    static constexpr Types::U32 ROOT_UID = 1001;
    static constexpr Types::U32 ROOT_GID = 1000;
    static constexpr Types::U16 ROOT_MODE = 0771;
    static constexpr Types::U32 DAK_UID = 1000;
    static constexpr Types::U32 DAK_GID = 1000;
    static constexpr Types::U16 DAK_MODE = 0775;
    static constexpr Types::U16 FILE_MODE = 0644;

    using BaseRead = bool (*)(Types::U64 offset, void* destination, Types::U64 length);

    struct Header
    {
        char magic[8];
        Types::U32 version;
        Types::U32 blockBytes;
        Types::U64 partitionOffset;
        Types::U64 partitionLength;
        Types::U8 keyboxDigest[Keybox::DIGEST_BYTES];
        Types::U32 provisioned;
        Types::U8 deviceIdsDigest[DeviceIds::DIGEST_BYTES];
    };

    static constexpr char MAGIC[8] = { 'D', 'M', '2', 'Q', 'E', 'F', 'S', 'O' };

    bool SetKeybox(const char* path);
    void SetProvisioning(bool enabled);
    const Keybox::Data& CurrentKeybox();

    bool Attach(const char* diskPath, bool readOnly, Types::U64 partitionOffset, Types::U64 partitionLength, BaseRead read);
    void Detach();
    bool Active();
    const char* Path();
    Types::U64 Offset();
    Types::U64 Length();
    Types::U64 OverlayBlocks();

    void Patch(Types::U64 offset, void* destination, Types::U64 length);
    bool Write(Types::U64 offset, const void* source, Types::U64 length);
    bool Discard(Types::U64 offset, Types::U64 length);
    bool Provision();
    bool CollectDeviceIds(DeviceIds::Values& values);
}
