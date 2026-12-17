#pragma once

#include "Types.hpp"
#include "CpuState.hpp"
#include "Log.hpp"

namespace Machine
{
    enum class Stage : Types::U8
    {
        None = 0,
        Log,
        Clock,
        Memory,
        Mmio,
        Irq,
        SysReg,
        Exception,
        Mmu,
        Gic,
        Timer,
        Freeze,
        Cores,
        Image,
        Ready
    };

    struct Config
    {
        const char* kernelPath;
        const char* dtbPath;
        const char* initrdPath;
        const char* diskPath;
        const char* commandLine;
        Types::U64 ramBase;
        Types::U64 ramSize;
        Types::U64 dtbAddress;
        Types::U32 coreCount;
        Types::U32 instructionsPerSlice;
        Types::U32 exceptionLimit;
        Types::U32 stallLimit;
        Log::Level logLevel;
        bool traceInstructions;
        bool traceRing;
        bool dumpOnStop;
        bool useHvf;
        bool samsungRkp;
        bool interpretArm32;
        bool diskReadOnly;
        bool adbTransport;
        bool surveyCpuGaps;
        bool bootChain;
        bool bootTz;
        bool bootloaderUnlocked;
        Types::U64 breakPc;
        Types::U64 breakHit;
        Types::I32 breakRegister;
        Types::U64 breakRegisterValue;
        Types::U64 traceFromPc;
        Types::U64 watchAddress;
        Types::I32 breakDumpRegister;
        Types::U64 breakDumpAddress;
        Types::U64 breakDumpBytes;
    };

    struct CpuGap
    {
        Types::U64 count;
        Types::U64 firstPc;
        Types::U64 firstGuestNanos;
        Types::U64 firstTtbr0;
        Types::U64 firstRetired;
        Types::U32 encoding;
        Types::U8 exceptionLevel;
        bool refused;
    };

    struct ImageHeader
    {
        Types::U32 code0;
        Types::U32 code1;
        Types::U64 textOffset;
        Types::U64 imageSize;
        Types::U64 flags;
        Types::U32 magic;
    };

    struct DeviceTreeHeader
    {
        Types::U32 magic;
        Types::U32 totalSize;
        Types::U32 structOffset;
        Types::U32 stringsOffset;
        Types::U32 reserveMapOffset;
        Types::U32 version;
        Types::U32 lastCompatibleVersion;
        Types::U32 bootCpu;
        Types::U32 stringsSize;
        Types::U32 structSize;
    };

    struct BootInfo
    {
        ImageHeader header;
        Types::U64 loadAddress;
        Types::U64 entryPoint;
        Types::U64 imageBytes;
        Types::U64 dtbAddress;
        Types::U64 dtbBytes;
        Types::U64 initrdAddress;
        Types::U64 initrdBytes;
    };

    struct RunResult
    {
        Types::Status status;
        Types::U32 exitReason;
        Types::U64 instructionsRetired;
        Types::U64 stepsExecuted;
        Types::U64 guestNanos;
        Types::U64 lastPc;
        Types::U64 furthestPc;
        Types::U32 lastEncoding;
        Types::U64 exceptionsTaken;
        Types::U64 idleEvents;
        Types::U64 idleNanos;
        Types::U64 schedulerRounds;
        Types::U64 coreSlices;
        const char* stopReason;
        Types::U32 stoppedCore;
        Types::U32 poweredCores;
        bool hookStopped;
        bool halted;
    };

    using SliceHook = bool (*)(void* context, Types::U32 coreIndex);

    static constexpr Types::U64 SM8550_RAM_BASE = 0x64000000ULL;
    static constexpr Types::U64 DEFAULT_RAM_SIZE = 8ULL * 1024ULL * 1024ULL * 1024ULL;
    static constexpr Types::U64 SEC_DEBUG_RAM_BASE = 0x880000000ULL;
    static constexpr Types::U64 SEC_DEBUG_RAM_SIZE = 0x0C000000ULL;
    static constexpr Types::U64 DEFAULT_DTB_OFFSET = 0x08000000ULL;
    static constexpr Types::U64 IMAGE_HEADER_BYTES = 64;
    static constexpr Types::U32 IMAGE_MAGIC = 0x644D5241;
    static constexpr Types::U64 IMAGE_ALIGNMENT = Types::BLOCK_SIZE_2M;
    static constexpr Types::U64 INITRD_ALIGNMENT = Types::BLOCK_SIZE_2M;
    static constexpr Types::U64 DTB_MAGIC = 0xD00DFEEDULL;
    static constexpr Types::U32 FDT_BEGIN_NODE = 0x00000001;
    static constexpr Types::U32 FDT_END_NODE = 0x00000002;
    static constexpr Types::U32 FDT_PROP = 0x00000003;
    static constexpr Types::U32 FDT_NOP = 0x00000004;
    static constexpr Types::U32 FDT_END = 0x00000009;
    static constexpr Types::U32 FDT_HEADER_BYTES = 40;
    static constexpr Types::U32 FDT_SUPPORTED_VERSION = 17;
    static constexpr Types::U64 FDT_GROWTH_SLACK = 1024;
    static constexpr Types::U64 COMMAND_LINE_MAX = 4096;
    static constexpr const char* CHOSEN_NODE_NAME = "chosen";
    static constexpr const char* BOOTARGS_PROPERTY = "bootargs";
    static constexpr const char* INITRD_START_PROPERTY = "linux,initrd-start";
    static constexpr const char* INITRD_END_PROPERTY = "linux,initrd-end";
    static constexpr const char* BOOTCONFIG_MAGIC = "#BOOTCONFIG\n";
    static constexpr Types::U32 BOOTCONFIG_MAGIC_BYTES = 12;
    static constexpr Types::U32 BOOTCONFIG_TRAILER_BYTES = 20;
    static constexpr Types::U64 BOOTCONFIG_MAX_BYTES = 32768;
    static constexpr const char* MEMORY_NODE_NAME = "memory";
    static constexpr const char* REG_PROPERTY = "reg";
    static constexpr const char* COMPATIBLE_PROPERTY = "compatible";
    static constexpr const char* REDISTRIBUTOR_STRIDE_PROPERTY = "redistributor-stride";
    static constexpr const char* GIC_V3_COMPATIBLE = "arm,gic-v3";
    static constexpr const char* TIMER_NODE_PATH = "/soc/timer@17420000";
    static constexpr const char* APPS_RSC_NODE_PATH = "/soc/apps_rsc@17a00000";
    static constexpr const char* POWER_DOMAINS_PROPERTY = "power-domains";
    static constexpr const char* UFS_NODE_PATH = "/soc/ufshc@1d84000";
    static constexpr const char* IOMMUS_PROPERTY = "iommus";
    static constexpr const char* IOMMU_MAP_PROPERTY = "iommu-map";
    static constexpr const char* INTERCONNECTS_PROPERTY = "interconnects";
    static constexpr const char* INTERCONNECT_NAMES_PROPERTY = "interconnect-names";
    static constexpr const char* RESETS_PROPERTY = "resets";
    static constexpr const char* RESET_NAMES_PROPERTY = "reset-names";
    static constexpr const char* ROOT_NODE_PATH = "/";
    static constexpr const char* PHANDLE_PROPERTY = "phandle";
    static constexpr const char* LEGACY_PHANDLE_PROPERTY = "linux,phandle";
    static constexpr const char* REGULATOR_NAME_PROPERTY = "regulator-name";
    static constexpr const char* REGULATOR_FIXED_COMPATIBLE = "regulator-fixed";
    static constexpr const char* VDD_HBA_REGULATOR_NODE = "dummy-vdd-hba-regulator";
    static constexpr const char* VDD_HBA_REGULATOR_LABEL = "dummy-vdd-hba";
    static constexpr const char* VDD_HBA_SUPPLY_PROPERTY = "vdd-hba-supply";
    static constexpr const char* UFS_PHY_NODE_PATH = "/soc/ufsphy_mem@1d80000";
    static constexpr const char* HS_UART_NODE_PATH = "/soc/qcom,qupv3_1_geni_se@ac0000/qcom,qup_hsuart@a9c000";
    static constexpr const char* SCMI_NODE_PATH = "/soc/qcom,scmi";
    static constexpr const char* VIDC_NODE_PATH = "/soc/qcom,vidc@aa00000";
    static constexpr const char* VDDA_PHY_REGULATOR_NODE = "dummy-vdda-phy-regulator";
    static constexpr const char* VDDA_PHY_REGULATOR_LABEL = "vdda-phy";
    static constexpr const char* VDDA_PHY_SUPPLY_PROPERTY = "vdda-phy-supply";
    static constexpr const char* VDDA_PLL_REGULATOR_NODE = "dummy-vdda-pll-regulator";
    static constexpr const char* VDDA_PLL_REGULATOR_LABEL = "vdda-pll";
    static constexpr const char* VDDA_PLL_SUPPLY_PROPERTY = "vdda-pll-supply";
    static constexpr const char* REGULATOR_MIN_MICROVOLT_PROPERTY = "regulator-min-microvolt";
    static constexpr const char* REGULATOR_MAX_MICROVOLT_PROPERTY = "regulator-max-microvolt";
    static constexpr Types::U32 VDDA_PHY_MICROVOLT = 880000;
    static constexpr Types::U32 VDDA_PLL_MICROVOLT = 1200000;
    static constexpr const char* DDR_DEVICE_TYPE_PROPERTY = "ddr_device_type";
    static constexpr Types::U32 DDR_TYPE_LPDDR5X = 0x9;
    static constexpr const char* ADDRESS_CELLS_PROPERTY = "#address-cells";
    static constexpr const char* SIZE_CELLS_PROPERTY = "#size-cells";
    static constexpr Types::U32 DEFAULT_ADDRESS_CELLS = 2;
    static constexpr Types::U32 DEFAULT_SIZE_CELLS = 2;
    static constexpr Types::U32 MAX_CELLS = 2;
    static constexpr Types::U32 MAX_MEMORY_BANKS = 2;
    static constexpr Types::U32 MAX_TREE_DEPTH = 32;
    static constexpr const char* ALIASES_NODE_PATH = "/aliases";
    static constexpr const char* ADB_SERIAL_PARENT_PATH = "/soc/qcom,qupv3_1_geni_se@ac0000";
    static constexpr const char* ADB_SERIAL_CLOCK_PATH = "/soc/qcom,qupv3_1_geni_se@ac0000/qcom,qup_uart@a9c000";
    static constexpr const char* CLOCKS_PROPERTY = "clocks";
    static constexpr const char* CLOCK_NAMES_PROPERTY = "clock-names";
    static constexpr const char* INTERRUPTS_PROPERTY = "interrupts";
    static constexpr const char* STATUS_PROPERTY = "status";
    static constexpr const char* GENI_UART_COMPATIBLE = "qcom,geni-uart";
    static constexpr const char* GENI_SERIAL_CLOCK_NAME = "se";
    static constexpr const char* NODE_STATUS_OK = "ok";
    static constexpr Types::U32 ADB_SERIAL_COUNT = 2;
    static constexpr Types::U32 ADB_SERIAL_NAME_COUNT = 8;
    static constexpr Types::U32 ADB_CLOCK_MAX_BYTES = 32;
    static constexpr Types::U32 ADB_SERIAL_PAYLOAD_BYTES = 512;
    static constexpr Types::U32 ADB_ALIAS_PAYLOAD_BYTES = 256;
    static constexpr Types::U32 ADB_SERIAL_SPLICES = 2;
    static constexpr Types::U64 ADB_DEVICETREE_SLACK = 2048;
    static constexpr Types::U32 GIC_SPI_INTERRUPT_TYPE = 0;
    static constexpr Types::U32 GIC_LEVEL_HIGH_TRIGGER = 4;
    static constexpr Types::U32 PATH_DELETION_COUNT = 37;
    static constexpr Types::U32 NODE_ADDITION_COUNT = 3;
    static constexpr Types::U32 PROPERTY_LINK_COUNT = 1;
    static constexpr Types::U32 MAX_ADDED_PROPERTIES = 4;
    static constexpr Types::U32 MAX_ADDITION_NAMES = NODE_ADDITION_COUNT * (MAX_ADDED_PROPERTIES + 2) + PROPERTY_LINK_COUNT;
    static constexpr Types::U32 ADDED_NODE_PAYLOAD_BYTES = 256;
    static constexpr Types::U32 PHANDLE_CEILING = 0xFFFFFFF0;
    static constexpr Types::U32 MAX_SPLICES = 96;
    static constexpr const char* DEFAULT_COMMAND_LINE =
        "console=ttyMSM0,115200 earlycon=qcom_geni,mmio32,0xa9c000 loglevel=7 printk.devkmsg=on nokaslr kvm-arm.mode=none "
        "mitigations=off nospectre_bhb nospectre_v2 init_on_alloc=0 "
        "msm_drm.dsi_display0=ss_dsi_panel_S6E3FAC_AMB655AY01_FHD:config0 "
        "androidboot.hardware=qcom androidboot.fstab_suffix=qcom androidboot.boot_devices=soc/1d84000.ufshc "
        "androidboot.bootdevice=1d84000.ufshc androidboot.selinux=permissive androidboot.force_normal_boot=1 "
        "androidboot.memcg=1 androidboot.usbcontroller=a600000.dwc3 "
        "firmware_class.path=/vendor/firmware_mnt/image firmware_class.timeout=1";
    static constexpr const char* ADB_COMMAND_LINE_EXTRA =
        "qcom_geni_serial.con_enabled=1 androidboot.console=ttyMSM0 androidboot.serialno=DM2QEMU0001";
    static constexpr const char* SAMSUNG_BOOTLOADER_COMMAND_LINE_EXTRA =
        "msm_drm.dsi_display0=DM2_S6E3FAC_AMB655AY01:config0 msm_drm.lcd_id=800005";
    static constexpr const char* WARM_RESET_COMMAND_LINE_EXTRA = "androidboot.bootreason=reboot";
    static constexpr Types::U32 PMIC_RETAINED_SID = 0;
    static constexpr Types::U32 PMIC_PON_PBS_PERIPH = 0x08;
    static constexpr Types::U32 PMIC_PON_HLOS_PERIPH = 0x13;
    static constexpr Types::U32 PMIC_SDAM_FIRST_PERIPH = 0x70;
    static constexpr Types::U32 PMIC_SDAM_LAST_PERIPH = 0xB7;
    static constexpr Types::U32 PMIC_RESTART_SDAM_PERIPH = 0x71;
    static constexpr Types::U32 PMIC_RESTART_SDAM_OFFSET = 0x48;
    static constexpr Types::U32 PMIC_RESTART_SHIFT = 1;
    static constexpr Types::U32 PMIC_RESTART_MASK = 0x7F;
    enum class BootMode : Types::U32
    {
        Normal,
        Recovery,
        Bootloader
    };

    static constexpr Types::U32 IMEM_RESTART_BOOTLOADER = 0x77665500;
    static constexpr Types::U32 IMEM_RESTART_RECOVERY = 0x77665502;
    static constexpr Types::U64 DISK_BLOCK_BYTES = 4096;
    static constexpr Types::U64 GPT_HEADER_BYTES = 92;
    static constexpr Types::U32 GPT_NAME_OFFSET = 56;
    static constexpr Types::U32 GPT_NAME_BYTES = 72;
    static constexpr Types::U32 GPT_MAX_ENTRIES = 128;
    static constexpr Types::U32 BOOT_IMAGE_HEADER_BYTES = 64;
    static constexpr const char* RECOVERY_PARTITION = "recovery";
    static constexpr const char* NORMAL_BOOT_TOKEN = "androidboot.force_normal_boot=1";
    static constexpr Types::GuestPhys IMEM_RETAINED_BASE = 0x146AA000ULL;
    static constexpr Types::U64 IMEM_RETAINED_BYTES = 0x720ULL;
    static constexpr Types::U64 IMEM_RESTART_REASON_OFFSET = 0x65C;
    static constexpr Types::U64 IMEM_UPLOAD_CAUSE_OFFSET = 0x66C;
    static constexpr Types::U64 IMAGE_FLAG_PHYSICAL_PLACEMENT = 1ULL << 3;
    static constexpr Types::U32 TRACE_RING_DEPTH = 64;
    static constexpr Types::U32 CPU_GAP_CAPACITY = 256;
    static constexpr Types::U32 DEFAULT_SLICE = 4096;
    static constexpr Types::U32 DEFAULT_CORE_COUNT = 1;
    static constexpr Types::U32 DEFAULT_EXCEPTION_LIMIT = 4096;
    static constexpr Types::U32 DEFAULT_STALL_LIMIT = 64;
    static constexpr Log::Category TRACE_CATEGORY = Log::Category::Cpu;

    Config DefaultConfig();

    Types::Status Initialise(const Config& config);
    void Shutdown();
    Types::Status WarmReset();
    Types::U32 WarmResetCount();
    bool WarmResetInProgress();

    bool IsReady();
    Stage CurrentStage();
    Stage FailedStage();
    const char* FailureReason();
    const char* StageName(Stage stage);

    const Config& ActiveConfig();
    const BootInfo& Boot();

    Types::U32 CoreCount();
    bool CorePowered(Types::U32 coreIndex);
    CpuState::Core& CoreAt(Types::U32 coreIndex);

    Types::Status PowerOnCore(Types::U32 coreIndex, Types::U64 entryPoint, Types::U64 contextId);
    Types::Status PowerOffCore(Types::U32 coreIndex);

    Types::Status ParseImageHeader(const void* bytes, Types::U64 length, ImageHeader& header);
    Types::Status ParseDeviceTreeHeader(const void* bytes, Types::U64 length, DeviceTreeHeader& header);
    Types::Status ValidateDeviceTree(const void* bytes, Types::U64 length);
    Types::Status BuildDeviceTree(const void* source, Types::U64 sourceLength, const char* commandLine, Types::U64 ramBase,
                                  Types::U64 ramSize, Types::U32 coreCount, void* destination, Types::U64 destinationCapacity,
                                  Types::U64& destinationLength, Types::U64 initrdStart = 0, Types::U64 initrdEnd = 0,
                                  bool adbSerialPorts = false, Types::U64 protectedStart = 0, Types::U64 protectedSize = 0);
    const char* FindBootArguments(const void* bytes, Types::U64 length);
    Types::U64 PlacementAddress(Types::U64 ramBase, const ImageHeader& header);
    Types::U64 InitrdPlacementAddress(Types::U64 ramBase, Types::U64 kernelEnd, Types::U64 dtbEnd);
    bool InitrdPlacementFits(Types::U64 ramBase, Types::U64 ramSize, Types::U64 initrdStart, Types::U64 initrdBytes,
                             Types::U64 kernelStart, Types::U64 kernelBytes, Types::U64 dtbStart, Types::U64 dtbBytes);
    void SetupBootRegisters(CpuState::Core& core, Types::U64 entryPoint, Types::U64 dtbAddress);

    RunResult RunCore(Types::U32 coreIndex, Types::U64 maxInstructions);
    RunResult RunSystem(Types::U64 maxInstructions);

    bool CoreHalted(Types::U32 coreIndex);
    Types::U32 PoweredCoreCount();

    Types::U64 FurthestPc(Types::U32 coreIndex);
    const char* ExitReasonName(Types::U32 exitReason);

    Types::Status SetSliceHook(SliceHook hook, void* context);
    void ClearSliceHook();
    bool SliceHookInstalled();

    void SetCorePowered(Types::U32 coreIndex, bool powered);
    void InvalidateMmuMirror();

    void SetTracing(bool traceInstructions, bool traceRing);
    void DumpCore(Types::U32 coreIndex);
    void DumpTrace();

    bool SurveyingCpuGaps();
    Types::U32 CpuGapCount();
    const CpuGap& CpuGapAt(Types::U32 index);
    Types::U64 CpuGapEvents();
    Types::U64 CpuGapsDropped();
    const char* CpuGapMnemonic(Types::U32 encoding);
    void ResetCpuGaps();
}
