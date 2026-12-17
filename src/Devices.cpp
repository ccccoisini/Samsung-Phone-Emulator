#include "Devices.hpp"
#include "Touchscreen.hpp"
#include "Pdc.hpp"
#include "Pcie.hpp"
#include "Camera.hpp"
#include "Refgen.hpp"
#include "Qtimer.hpp"
#include "Ddrss.hpp"
#include "Qca6490.hpp"
#include "UsbHost.hpp"
#include "Shrm.hpp"
#include "Tme.hpp"
#include "Xpu.hpp"
#include "Wlan.hpp"

#include "BootChain.hpp"
#include "ClockController.hpp"
#include "Log.hpp"
#include "Memory.hpp"
#include "Spmi.hpp"
#include "StubRegions.hpp"
#include "Tlmm.hpp"

#ifndef DEVICES_HAS_PERIPHERALS
#if __has_include("Peripherals.hpp")
#define DEVICES_HAS_PERIPHERALS 1
#else
#define DEVICES_HAS_PERIPHERALS 0
#endif
#endif

#ifndef DEVICES_HAS_UFS
#if __has_include("Ufs.hpp")
#define DEVICES_HAS_UFS 1
#else
#define DEVICES_HAS_UFS 0
#endif
#endif

#ifndef DEVICES_HAS_MDSS
#if __has_include("Mdss.hpp")
#define DEVICES_HAS_MDSS 1
#else
#define DEVICES_HAS_MDSS 0
#endif
#endif

#if DEVICES_HAS_MDSS
#include "Mdss.hpp"
#endif

#ifndef DEVICES_HAS_SMEM
#if __has_include("Smem.hpp")
#define DEVICES_HAS_SMEM 1
#else
#define DEVICES_HAS_SMEM 0
#endif
#endif

#if DEVICES_HAS_SMEM
#include "Smem.hpp"
#endif

#ifndef DEVICES_HAS_GLINK
#if __has_include("Glink.hpp")
#define DEVICES_HAS_GLINK 1
#else
#define DEVICES_HAS_GLINK 0
#endif
#endif

#if DEVICES_HAS_GLINK
#include "Glink.hpp"
#endif

#ifndef DEVICES_HAS_SPSS
#if __has_include("Spss.hpp")
#define DEVICES_HAS_SPSS 1
#else
#define DEVICES_HAS_SPSS 0
#endif
#endif

#if DEVICES_HAS_SPSS
#include "Spss.hpp"
#endif

#ifndef DEVICES_HAS_VIDEO
#if __has_include("Video.hpp")
#define DEVICES_HAS_VIDEO 1
#else
#define DEVICES_HAS_VIDEO 0
#endif
#endif

#if DEVICES_HAS_VIDEO
#include "Video.hpp"
#endif

#ifndef DEVICES_HAS_SMMU
#if __has_include("Smmu.hpp")
#define DEVICES_HAS_SMMU 1
#else
#define DEVICES_HAS_SMMU 0
#endif
#endif

#if DEVICES_HAS_SMMU
#include "Smmu.hpp"
#endif

#ifndef DEVICES_HAS_I2C
#if __has_include("I2c.hpp")
#define DEVICES_HAS_I2C 1
#else
#define DEVICES_HAS_I2C 0
#endif
#endif

#if DEVICES_HAS_I2C
#include "I2c.hpp"
#endif

#ifndef DEVICES_HAS_ADB_PIPE
#if __has_include("AdbPipe.hpp")
#define DEVICES_HAS_ADB_PIPE 1
#else
#define DEVICES_HAS_ADB_PIPE 0
#endif
#endif

#if DEVICES_HAS_ADB_PIPE
#include "AdbPipe.hpp"
#endif

#ifndef DEVICES_HAS_KGSL_SMMU
#if __has_include("KgslSmmu.hpp")
#define DEVICES_HAS_KGSL_SMMU 1
#else
#define DEVICES_HAS_KGSL_SMMU 0
#endif
#endif

#if DEVICES_HAS_KGSL_SMMU
#include "KgslSmmu.hpp"
#endif

#ifndef DEVICES_HAS_GPU
#if __has_include("Gpu.hpp")
#define DEVICES_HAS_GPU 1
#else
#define DEVICES_HAS_GPU 0
#endif
#endif

#if DEVICES_HAS_GPU
#include "Gpu.hpp"
#endif

#ifndef DEVICES_HAS_GENI_I2C
#if __has_include("GeniI2c.hpp")
#define DEVICES_HAS_GENI_I2C 1
#else
#define DEVICES_HAS_GENI_I2C 0
#endif
#endif

#if DEVICES_HAS_GENI_I2C
#include "GeniI2c.hpp"
#endif

#if DEVICES_HAS_PERIPHERALS
#include "Peripherals.hpp"
#endif

#if DEVICES_HAS_UFS
#include "Ufs.hpp"
#endif

static const char* const MODULE_NAMES[Devices::MODULE_COUNT] =
{
    "StubRegions",
    "ClockController",
    "Tlmm",
    "Spmi",
    "Peripherals",
    "Ufs",
    "Mdss",
    "Smem",
    "Glink",
    "Spss",
    "Video",
    "Smmu",
    "I2c",
    "AdbPipe",
    "KgslSmmu",
    "Gpu",
    "GeniI2c",
    "Touchscreen",
    "Pdc",
    "Wlan",
    "Camera",
    "Refgen",
    "Xpu",
    "Tme",
    "Qtimer",
    "Shrm",
    "Ddrss",
    "Bluetooth",
    "Usb"
};

static_assert(sizeof(MODULE_NAMES) / sizeof(MODULE_NAMES[0]) == Devices::MODULE_COUNT,
    "MODULE_NAMES must name every Devices::Module");

static bool devicesInitialised = false;
static Devices::Module lastFailedModule = Devices::Module::Count;
static Types::Status lastFailedStatus = Types::Status::Ok;

static bool IsValidModule(Devices::Module module)
{
    return static_cast<Types::U32>(module) < Devices::MODULE_COUNT;
}

static Types::Status InitialiseStubRegions()
{
    const Types::Status status = StubRegions::Initialise();
    if (!Types::IsOk(status)) return status;

    return StubRegions::RegisterAll();
}

static Types::Status InitialiseClockController()
{
    return ClockController::Initialise(ClockController::DefaultConfig());
}

static Types::Status InitialiseTlmm()
{
    return Tlmm::Initialise(Tlmm::DefaultConfig());
}

static Types::Status InitialiseSpmi()
{
    return Spmi::Initialise(Spmi::DefaultConfig());
}

static Types::Status InitialisePeripherals()
{
#if DEVICES_HAS_PERIPHERALS
    return Peripherals::RegisterAll();
#else
    return Types::Status::Ok;
#endif
}

static Types::Status InitialiseUfs()
{
#if DEVICES_HAS_UFS
    return Ufs::Initialise(Ufs::DefaultConfig());
#else
    return Types::Status::Ok;
#endif
}

static Types::Status InitialiseMdss()
{
#if DEVICES_HAS_MDSS
    return Mdss::RegisterAll();
#else
    return Types::Status::Ok;
#endif
}

static void ShutdownPeripherals()
{
#if DEVICES_HAS_PERIPHERALS
    Peripherals::Shutdown();
#endif
}

static void ShutdownUfs()
{
#if DEVICES_HAS_UFS
    Ufs::Shutdown();
#endif
}

static void ShutdownMdss()
{
#if DEVICES_HAS_MDSS
    Mdss::Shutdown();
#endif
}

static Types::U32 PeripheralsRegionCount()
{
#if DEVICES_HAS_PERIPHERALS
    return Peripherals::RegionCount();
#else
    return 0;
#endif
}

static Types::U32 UfsRegionCount()
{
#if DEVICES_HAS_UFS
    return Devices::UFS_REGION_COUNT;
#else
    return 0;
#endif
}

static Types::U32 MdssRegionCount()
{
#if DEVICES_HAS_MDSS
    return Mdss::REGION_COUNT;
#else
    return 0;
#endif
}

static Types::Status InitialiseSmem()
{
#if DEVICES_HAS_SMEM
    const Smem::Config config = Smem::DefaultConfig();

    if (BootChain::Enabled()) return Types::Status::Ok;

    if (!Memory::IsRam(config.base) || !Memory::IsRam(config.base + config.size - 1))
    {
        LOG_WARN(Log::Category::Device, "devices: smem region 0x%llx+0x%llx is not ram backed, seeding skipped",
                 static_cast<unsigned long long>(config.base), static_cast<unsigned long long>(config.size));

        return Types::Status::Ok;
    }

    return Smem::Initialise(config);
#else
    return Types::Status::Ok;
#endif
}

static void ShutdownSmem()
{
#if DEVICES_HAS_SMEM
    Smem::Shutdown();
#endif
}

static Types::Status InitialiseGlink()
{
#if DEVICES_HAS_GLINK
    return Glink::Initialise();
#else
    return Types::Status::Ok;
#endif
}

static void ShutdownGlink()
{
#if DEVICES_HAS_GLINK
    Glink::Shutdown();
#endif
}

static Types::Status InitialiseSpss()
{
#if DEVICES_HAS_SPSS
    return Spss::RegisterAll();
#else
    return Types::Status::Ok;
#endif
}

static void ShutdownSpss()
{
#if DEVICES_HAS_SPSS
    Spss::Shutdown();
#endif
}

static Types::U32 SpssRegionCount()
{
#if DEVICES_HAS_SPSS
    return Spss::RegionCount();
#else
    return 0;
#endif
}

static Types::Status InitialiseVideo()
{
#if DEVICES_HAS_VIDEO
    return Video::RegisterAll();
#else
    return Types::Status::Ok;
#endif
}

static void ShutdownVideo()
{
#if DEVICES_HAS_VIDEO
    Video::Shutdown();
#endif
}

static Types::U32 VideoRegionCount()
{
#if DEVICES_HAS_VIDEO
    return Video::REGION_COUNT;
#else
    return 0;
#endif
}

static Types::Status InitialiseSmmu()
{
#if DEVICES_HAS_SMMU
    return Smmu::RegisterAll();
#else
    return Types::Status::Ok;
#endif
}

static void ShutdownSmmu()
{
#if DEVICES_HAS_SMMU
    Smmu::Shutdown();
#endif
}

static Types::U32 SmmuRegionCount()
{
#if DEVICES_HAS_SMMU
    return Smmu::RegionCount();
#else
    return 0;
#endif
}

static Types::Status InitialiseI2c()
{
#if DEVICES_HAS_I2C
    return I2c::RegisterAll();
#else
    return Types::Status::Ok;
#endif
}

static void ShutdownI2c()
{
#if DEVICES_HAS_I2C
    I2c::Shutdown();
#endif
}

static Types::Status InitialiseAdbPipe()
{
#if DEVICES_HAS_ADB_PIPE
    return AdbPipe::Initialise(AdbPipe::DefaultConfig());
#else
    return Types::Status::Ok;
#endif
}

static void ShutdownAdbPipe()
{
#if DEVICES_HAS_ADB_PIPE
    AdbPipe::Shutdown();
#endif
}

static Types::U32 AdbPipeRegionCount()
{
#if DEVICES_HAS_ADB_PIPE
    return AdbPipe::RegionCount();
#else
    return 0;
#endif
}

static Types::Status InitialiseKgslSmmu()
{
#if DEVICES_HAS_KGSL_SMMU
    return KgslSmmu::RegisterAll();
#else
    return Types::Status::Ok;
#endif
}

static void ShutdownKgslSmmu()
{
#if DEVICES_HAS_KGSL_SMMU
    KgslSmmu::Shutdown();
#endif
}

static Types::U32 KgslSmmuRegionCount()
{
#if DEVICES_HAS_KGSL_SMMU
    return KgslSmmu::RegionCount();
#else
    return 0;
#endif
}

static Types::Status InitialiseGpu()
{
#if DEVICES_HAS_GPU
    return Gpu::RegisterAll();
#else
    return Types::Status::Ok;
#endif
}

static void ShutdownGpu()
{
#if DEVICES_HAS_GPU
    Gpu::Shutdown();
#endif
}

static Types::U32 GpuRegionCount()
{
#if DEVICES_HAS_GPU
    return Gpu::RegionCount();
#else
    return 0;
#endif
}

static Types::Status InitialiseGeniI2c()
{
#if DEVICES_HAS_GENI_I2C
    return GeniI2c::Initialise(GeniI2c::DefaultConfig());
#else
    return Types::Status::Ok;
#endif
}

static void ShutdownGeniI2c()
{
#if DEVICES_HAS_GENI_I2C
    GeniI2c::Shutdown();
#endif
}

static Types::U32 GeniI2cRegionCount()
{
#if DEVICES_HAS_GENI_I2C
    return GeniI2c::RegionCount();
#else
    return 0;
#endif
}

static Types::Status InitialiseModule(Devices::Module module)
{
    switch (module)
    {
        case Devices::Module::StubRegions: return InitialiseStubRegions();
        case Devices::Module::ClockController: return InitialiseClockController();
        case Devices::Module::Tlmm: return InitialiseTlmm();
        case Devices::Module::Spmi: return InitialiseSpmi();
        case Devices::Module::Peripherals: return InitialisePeripherals();
        case Devices::Module::Ufs: return InitialiseUfs();
        case Devices::Module::Mdss: return InitialiseMdss();
        case Devices::Module::Smem: return InitialiseSmem();
        case Devices::Module::Glink: return InitialiseGlink();
        case Devices::Module::Spss: return InitialiseSpss();
        case Devices::Module::Video: return InitialiseVideo();
        case Devices::Module::Smmu: return InitialiseSmmu();
        case Devices::Module::I2c: return InitialiseI2c();
        case Devices::Module::AdbPipe: return InitialiseAdbPipe();
        case Devices::Module::KgslSmmu: return InitialiseKgslSmmu();
        case Devices::Module::Gpu: return InitialiseGpu();
        case Devices::Module::GeniI2c: return InitialiseGeniI2c();
        case Devices::Module::Touchscreen: return Touchscreen::Initialise();
        case Devices::Module::Pdc: return Pdc::Initialise();
        case Devices::Module::Wlan: return Wlan::Initialise();
        case Devices::Module::Camera: return Camera::Initialise();
        case Devices::Module::Refgen: return Refgen::Initialise();
        case Devices::Module::Xpu: return Xpu::Initialise();
        case Devices::Module::Tme: return Tme::Initialise();
        case Devices::Module::Qtimer: return Qtimer::Initialise();
        case Devices::Module::Shrm: return Shrm::Initialise();
        case Devices::Module::Ddrss: return Ddrss::Initialise();
        case Devices::Module::Bluetooth: return Qca6490::Initialise(Qca6490::DefaultConfig());
        case Devices::Module::Usb: return UsbHost::Initialise(UsbHost::DefaultConfig());
        case Devices::Module::Count: return Types::Status::InvalidArgument;
    }

    return Types::Status::InvalidArgument;
}

static void ShutdownModule(Devices::Module module)
{
    switch (module)
    {
        case Devices::Module::StubRegions: StubRegions::Shutdown(); return;
        case Devices::Module::ClockController: ClockController::Shutdown(); return;
        case Devices::Module::Tlmm: Tlmm::Shutdown(); return;
        case Devices::Module::Spmi: Spmi::Shutdown(); return;
        case Devices::Module::Peripherals: ShutdownPeripherals(); return;
        case Devices::Module::Ufs: ShutdownUfs(); return;
        case Devices::Module::Mdss: ShutdownMdss(); return;
        case Devices::Module::Smem: ShutdownSmem(); return;
        case Devices::Module::Glink: ShutdownGlink(); return;
        case Devices::Module::Spss: ShutdownSpss(); return;
        case Devices::Module::Video: ShutdownVideo(); return;
        case Devices::Module::Smmu: ShutdownSmmu(); return;
        case Devices::Module::I2c: ShutdownI2c(); return;
        case Devices::Module::AdbPipe: ShutdownAdbPipe(); return;
        case Devices::Module::KgslSmmu: ShutdownKgslSmmu(); return;
        case Devices::Module::Gpu: ShutdownGpu(); return;
        case Devices::Module::GeniI2c: ShutdownGeniI2c(); return;
        case Devices::Module::Touchscreen: Touchscreen::Shutdown(); return;
        case Devices::Module::Pdc: Pdc::Shutdown(); return;
        case Devices::Module::Wlan: Wlan::Shutdown(); return;
        case Devices::Module::Camera: Camera::Shutdown(); return;
        case Devices::Module::Refgen: Refgen::Shutdown(); return;
        case Devices::Module::Xpu: Xpu::Shutdown(); return;
        case Devices::Module::Tme: Tme::Shutdown(); return;
        case Devices::Module::Qtimer: Qtimer::Shutdown(); return;
        case Devices::Module::Shrm: Shrm::Shutdown(); return;
        case Devices::Module::Ddrss: Ddrss::Shutdown(); return;
        case Devices::Module::Bluetooth: Qca6490::Shutdown(); return;
        case Devices::Module::Usb: UsbHost::Shutdown(); return;
        case Devices::Module::Count: return;
    }
}

Types::Status Devices::Initialise()
{
    lastFailedModule = Devices::Module::Count;
    lastFailedStatus = Types::Status::Ok;
    devicesInitialised = false;

    for (Types::U32 index = 0; index < Devices::MODULE_COUNT; ++index)
    {
        const Devices::Module module = static_cast<Devices::Module>(index);
        if (!Devices::ModuleIsPresent(module)) continue;

        const Types::Status status = InitialiseModule(module);
        if (Types::IsOk(status)) continue;

        lastFailedModule = module;
        lastFailedStatus = status;

        LOG_ERROR(Log::Category::Device, "devices: %s initialisation failed (%s)", Devices::ModuleName(module),
                  Types::StatusName(status));

        if (status == Types::Status::Unsupported)
        {
            LOG_ERROR(Log::Category::Device, "devices: %s", Devices::ORDERING_REQUIREMENT);
        }

        Devices::Shutdown();

        return status;
    }

    devicesInitialised = true;

    LOG_INFO(Log::Category::Device, "devices: %u mmio regions registered", Devices::ExpectedRegionCount());

    return Types::Status::Ok;
}

void Devices::Shutdown()
{
    for (Types::U32 index = Devices::MODULE_COUNT; index > 0; --index)
    {
        const Devices::Module module = static_cast<Devices::Module>(index - 1);
        if (!Devices::ModuleIsPresent(module)) continue;

        ShutdownModule(module);
    }

    devicesInitialised = false;
}

bool Devices::IsInitialised()
{
    return devicesInitialised;
}

Types::Status Devices::AttachDisk(const char* path, bool readOnly)
{
    if (path == nullptr || path[0] == 0) return Types::Status::Ok;
    if (!devicesInitialised) return Types::Status::InvalidArgument;

#if DEVICES_HAS_UFS
    const Types::Status status = Ufs::AttachBacking(path, readOnly);

    if (!Types::IsOk(status))
    {
        LOG_ERROR(Log::Category::Device, "devices: ufs backing \"%s\" could not be opened (%s)", path,
                  Types::StatusName(status));
        return status;
    }

    LOG_INFO(Log::Category::Device, "devices: ufs backing \"%s\" attached%s", path, readOnly ? " read only" : "");

    return Types::Status::Ok;
#else
    (void)readOnly;
    LOG_WARN(Log::Category::Device, "devices: ufs is absent, backing \"%s\" ignored", path);
    return Types::Status::Ok;
#endif
}

bool Devices::DiskAttached()
{
#if DEVICES_HAS_UFS
    return Ufs::BackingAttached();
#else
    return false;
#endif
}

const char* Devices::DiskPath()
{
#if DEVICES_HAS_UFS
    return Ufs::BackingPath();
#else
    return nullptr;
#endif
}

const char* Devices::ModuleName(Devices::Module module)
{
    if (!IsValidModule(module)) return "";

    return MODULE_NAMES[static_cast<Types::U32>(module)];
}

bool Devices::ModuleIsPresent(Devices::Module module)
{
    if (!IsValidModule(module)) return false;
    if (module == Devices::Module::Peripherals) return DEVICES_HAS_PERIPHERALS != 0;
    if (module == Devices::Module::Ufs) return DEVICES_HAS_UFS != 0;
    if (module == Devices::Module::Spss) return DEVICES_HAS_SPSS != 0;
    if (module == Devices::Module::Video) return DEVICES_HAS_VIDEO != 0;
    if (module == Devices::Module::Smmu) return DEVICES_HAS_SMMU != 0;
    if (module == Devices::Module::I2c) return DEVICES_HAS_I2C != 0;
    if (module == Devices::Module::AdbPipe) return DEVICES_HAS_ADB_PIPE != 0;
    if (module == Devices::Module::KgslSmmu) return DEVICES_HAS_KGSL_SMMU != 0;
    if (module == Devices::Module::Gpu) return DEVICES_HAS_GPU != 0;
    if (module == Devices::Module::GeniI2c) return DEVICES_HAS_GENI_I2C != 0;

    return true;
}

Types::U32 Devices::ModuleRegionCount(Devices::Module module)
{
    if (!Devices::ModuleIsPresent(module)) return 0;

    switch (module)
    {
        case Devices::Module::StubRegions: return StubRegions::RegionCount();
        case Devices::Module::ClockController: return ClockController::BLOCK_COUNT;
        case Devices::Module::Tlmm: return Devices::TLMM_REGION_COUNT;
        case Devices::Module::Spmi: return Devices::SPMI_REGION_COUNT;
        case Devices::Module::Peripherals: return PeripheralsRegionCount();
        case Devices::Module::Ufs: return UfsRegionCount();
        case Devices::Module::Mdss: return MdssRegionCount();
        case Devices::Module::Smem: return 0;
        case Devices::Module::Glink: return 0;
        case Devices::Module::Spss: return SpssRegionCount();
        case Devices::Module::Video: return VideoRegionCount();
        case Devices::Module::Smmu: return SmmuRegionCount();
        case Devices::Module::I2c: return 0;
        case Devices::Module::AdbPipe: return AdbPipeRegionCount();
        case Devices::Module::KgslSmmu: return KgslSmmuRegionCount();
        case Devices::Module::Gpu: return GpuRegionCount();
        case Devices::Module::GeniI2c: return GeniI2cRegionCount();
        case Devices::Module::Touchscreen: return 1;
        case Devices::Module::Pdc: return 1;
        case Devices::Module::Wlan: return Pcie::REGION_COUNT;
        case Devices::Module::Camera: return Camera::RegionCount();
        case Devices::Module::Refgen: return Refgen::RegionCount();
        case Devices::Module::Xpu: return Xpu::RegionCount();
        case Devices::Module::Tme: return Tme::RegionCount();
        case Devices::Module::Qtimer: return Qtimer::RegionCount();
        case Devices::Module::Shrm: return Shrm::RegionCount();
        case Devices::Module::Ddrss: return Ddrss::RegionCount();
        case Devices::Module::Bluetooth: return Qca6490::RegionCount();
        case Devices::Module::Usb: return UsbHost::RegionCount();
        case Devices::Module::Count: return 0;
    }

    return 0;
}

Types::U32 Devices::ExpectedRegionCount()
{
    Types::U32 total = 0;

    for (Types::U32 index = 0; index < Devices::MODULE_COUNT; ++index)
    {
        total += Devices::ModuleRegionCount(static_cast<Devices::Module>(index));
    }

    return total;
}

Devices::Module Devices::FailedModule()
{
    return lastFailedModule;
}

const char* Devices::FailedModuleName()
{
    if (lastFailedModule == Devices::Module::Count) return "";

    return Devices::ModuleName(lastFailedModule);
}

Types::Status Devices::FailedStatus()
{
    return lastFailedStatus;
}
