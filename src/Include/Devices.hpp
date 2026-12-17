#pragma once

#include "Types.hpp"

namespace Devices
{
    enum class Module : Types::U32
    {
        StubRegions = 0,
        ClockController,
        Tlmm,
        Spmi,
        Peripherals,
        Ufs,
        Mdss,
        Smem,
        Glink,
        Spss,
        Video,
        Smmu,
        I2c,
        AdbPipe,
        KgslSmmu,
        Gpu,
        GeniI2c,
        Touchscreen,
        Pdc,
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

    static constexpr Types::U32 TLMM_REGION_COUNT = 1;
    static constexpr Types::U32 SPMI_REGION_COUNT = 1;
    static constexpr Types::U32 UFS_REGION_COUNT = 2;

    static constexpr const char* ORDERING_REQUIREMENT = "Devices::Initialise must run before Mmio::Freeze";

    Types::Status Initialise();
    Types::Status AttachDisk(const char* path, bool readOnly);
    void Shutdown();

    bool IsInitialised();
    bool DiskAttached();
    const char* DiskPath();

    const char* ModuleName(Module module);
    bool ModuleIsPresent(Module module);
    Types::U32 ModuleRegionCount(Module module);
    Types::U32 ExpectedRegionCount();

    Module FailedModule();
    const char* FailedModuleName();
    Types::Status FailedStatus();
}
