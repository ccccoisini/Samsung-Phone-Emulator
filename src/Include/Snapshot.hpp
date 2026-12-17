#pragma once

#include "Types.hpp"

namespace Snapshot
{
    static constexpr Types::U64 FILE_MAGIC = 0x50414E5351324D44ULL;
    static constexpr Types::U32 FORMAT_VERSION = 1;
    static constexpr Types::U32 RAM_CHUNK_PAGES = 512;
    static constexpr Types::U64 STREAM_BUFFER_BYTES = 1ULL << 20;
    static constexpr Types::U32 DISK_SAMPLE_COUNT = 4096;
    static constexpr Types::U32 VARIABLE_SIZE = 0;

    static constexpr Types::U32 FLAG_INCOMPLETE = 1u << 0;
    static constexpr Types::U32 FLAG_DISK_BOUND = 1u << 1;

    enum class Module : Types::U32
    {
        Memory = 0,
        Cpu,
        Clock,
        SysReg,
        Mmu,
        Exception,
        Interpreter,
        Psci,
        Timer,
        Irq,
        Gic,
        Uart,
        ClockController,
        StubRegions,
        Tlmm,
        Spmi,
        Peripherals,
        Ufs,
        Mdss,
        Smem,
        Glink,
        Spss,
        Scm,
        Video,
        Gpr,
        Smmu,
        I2c,
        AdbPipe,
        KgslSmmu,
        Gpu,
        GeniI2c,
        Touchscreen,
        Pdc,
        Rkp,
        Kdp,
        Hvf,
        Wlan,
        Camera,
        Refgen,
        Xpu,
        Tme,
        Qtimer,
        Shrm,
        Ddrss,
        Bluetooth,
        Usb,
        Count
    };

    static constexpr Types::U32 MODULE_COUNT = static_cast<Types::U32>(Module::Count);

    struct Writer;
    struct Reader;

    using SaveFunction = bool (*)(Writer& writer);
    using LoadFunction = bool (*)(Reader& reader);

    struct Writer
    {
        int descriptor;
        Types::U8* buffer;
        Types::U64 used;
        Types::U64 position;
        Types::U64 digest;
        bool failed;

        bool WriteBytes(const void* source, Types::U64 length);
        bool WriteU64(Types::U64 value);
        bool WriteU32(Types::U32 value);
        bool Failed() const;
    };

    struct Reader
    {
        const Types::U8* base;
        Types::U64 position;
        Types::U64 limit;
        bool failed;

        bool ReadBytes(void* destination, Types::U64 length);
        bool ReadU64(Types::U64& value);
        bool ReadU32(Types::U32& value);
        const Types::U8* Take(Types::U64 length);
        Types::U64 Remaining() const;
        bool Failed() const;
    };

    struct SaveOptions
    {
        const char* path;
        const char* diskPath;
        bool allowIncomplete;
        bool bindDisk;
    };

    struct LoadOptions
    {
        const char* path;
        const char* diskPath;
        bool allowIncomplete;
        bool ignoreDisk;
    };

    struct Info
    {
        Types::U32 formatVersion;
        Types::U32 flags;
        Types::U64 fileBytes;
        Types::U64 guestNanos;
        Types::U64 instructionsRetired;
        Types::U64 ramPagesStored;
        Types::U32 moduleCount;
        Types::U32 missingCount;
    };

    Types::Status Initialise();
    void Shutdown();
    bool IsInitialised();

    Types::Status RegisterModule(Module module, Types::U32 version, Types::U64 declaredBytes, SaveFunction save, LoadFunction load);
    void UnregisterModule(Module module);
    bool ModuleRegistered(Module module);
    bool ModuleIsLive(Module module);
    const char* ModuleName(Module module);

    Types::U32 MissingModuleCount();
    Module MissingModuleAt(Types::U32 index);

    Types::Status Save(const SaveOptions& options);
    Types::Status Load(const LoadOptions& options);
    Types::Status Describe(const char* path, Info& info);

    const Info& LastInfo();
    Types::U64 LastSaveNanos();
    Types::U64 LastLoadNanos();
    Types::U64 LastFileBytes();
    const char* LastError();

    Types::U64 HashBytes(Types::U64 seed, const void* bytes, Types::U64 length);
    Types::Status CloneFile(const char* sourcePath, const char* destinationPath);
}
