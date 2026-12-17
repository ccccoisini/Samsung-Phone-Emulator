#pragma once

#include <cstddef>
#include <cstdint>

namespace SocMap
{
    enum class RegionKind : std::uint32_t
    {
        RAM_BANK,
        RAM_SHADOW,
        CATCH_ALL,
        EXCLUSIVE,
        OVERLAY,
        FLOATING,
        PARTIAL,
        NOT_MODELLED,
    };

    struct Region
    {
        const char* id;
        std::uint64_t base;
        std::uint64_t size;
        std::int32_t irq;
        RegionKind kind;
    };

    struct IrqAssignment
    {
        const char* id;
        std::int32_t spi;
    };

    inline constexpr std::int32_t NO_IRQ = -1;
    inline constexpr std::int32_t MAX_SPI = 960;
    inline constexpr std::uint64_t PAGE_SIZE = 0x1000ULL;

    inline constexpr std::uint64_t RAM_MAIN_MAX_SIZE = 0x300000000ULL;
    inline constexpr std::uint64_t PERIPHERAL_WINDOW_BASE = 0x0ULL;
    inline constexpr std::uint64_t PERIPHERAL_WINDOW_SIZE = 0x40000000ULL;
    inline constexpr std::uint32_t TIMER_FREQ_HZ = 19200000u;
    inline constexpr std::uint32_t NUM_CPUS = 8u;

    inline constexpr std::uint64_t QCE_EFFECTIVE_BASE = 0x01DEC000ULL;
    inline constexpr std::uint64_t QCE_EFFECTIVE_SIZE = 0x14000ULL;

    inline constexpr std::int32_t PCIE0_MSI_SPI_BASE = 768;
    inline constexpr std::int32_t PCIE0_MSI_SPI_COUNT = 32;

    inline constexpr std::int32_t TSENS0_CRIT_IRQ = 640;
    inline constexpr std::int32_t TSENS1_CRIT_IRQ = 641;
    inline constexpr std::int32_t TSENS2_CRIT_IRQ = 642;

    inline constexpr std::uint32_t TSENS0_SENSORS = 16u;
    inline constexpr std::uint32_t TSENS1_SENSORS = 16u;
    inline constexpr std::uint32_t TSENS2_SENSORS = 9u;

    inline constexpr std::uint64_t RAM_MAIN_BASE = 0x64000000ULL;
    inline constexpr std::uint64_t RAM_MAIN_SIZE = 0x200000000ULL;
    inline constexpr std::uint64_t RAM_SEC_DEBUG_BASE = 0x880000000ULL;
    inline constexpr std::uint64_t RAM_SEC_DEBUG_SIZE = 0xC000000ULL;
    inline constexpr std::uint64_t BOOT_CHAIN_DDR_LOW_BASE = 0x80000000ULL;
    inline constexpr std::uint64_t BOOT_CHAIN_DDR_LOW_SIZE = 0x80000000ULL;
    inline constexpr std::uint64_t BOOT_CHAIN_DDR_HIGH_BASE = 0x880000000ULL;
    inline constexpr std::uint64_t SYS_IMEM_BASE = 0x14680000ULL;
    inline constexpr std::uint64_t SYS_IMEM_SIZE = 0x40000ULL;
    inline constexpr std::uint64_t BOOT_IMEM_BASE = 0x14800000ULL;
    inline constexpr std::uint64_t BOOT_IMEM_SIZE = 0x200000ULL;
    inline constexpr std::uint64_t SHRM_RAM_BASE = 0x24040000ULL;
    inline constexpr std::uint64_t SHRM_RAM_SIZE = 0x20000ULL;
    inline constexpr std::uint64_t SHRM_SPROC_BASE = 0x24070000ULL;
    inline constexpr std::uint64_t SHRM_SPROC_SIZE = 0x10000ULL;
    inline constexpr std::uint64_t AOP_RAM_BASE = 0x0B000000ULL;
    inline constexpr std::uint64_t AOP_RAM_SIZE = 0x100000ULL;
    inline constexpr std::uint64_t AOP_MSG_RAM_BASE = 0x0C302000ULL;
    inline constexpr std::uint64_t AOP_MSG_RAM_SIZE = 0xEE000ULL;
    inline constexpr std::uint64_t CPUCP_RAM_BASE = 0x17D00000ULL;
    inline constexpr std::uint64_t CPUCP_RAM_SIZE = 0x10000ULL;
    inline constexpr std::uint64_t SMEM_BASE = 0x81D00000ULL;
    inline constexpr std::uint64_t SMEM_SIZE = 0x200000ULL;
    inline constexpr std::uint64_t CMD_DB_BASE = 0x81C60000ULL;
    inline constexpr std::uint64_t CMD_DB_SIZE = 0x20000ULL;

    inline constexpr std::uint64_t NODEV_CATCH_ALL_BASE = 0x00000000ULL;
    inline constexpr std::uint64_t NODEV_CATCH_ALL_SIZE = 0x40000000ULL;

    inline constexpr std::uint64_t SEC_NOC_BASE = 0x010C1000ULL;
    inline constexpr std::uint64_t SEC_NOC_SIZE = 0x1000ULL;
    inline constexpr std::uint64_t SEC_PRNG_BASE = 0x010CF000ULL;
    inline constexpr std::uint64_t SEC_PRNG_SIZE = 0x1000ULL;

    inline constexpr std::uint64_t GCC_BASE = 0x00100000ULL;
    inline constexpr std::uint64_t GCC_SIZE = 0x1F4200ULL;
    inline constexpr std::uint64_t TCSRCC_BASE = 0x01FC0000ULL;
    inline constexpr std::uint64_t TCSRCC_SIZE = 0x30000ULL;
    inline constexpr std::uint64_t GPUCC_BASE = 0x03D90000ULL;
    inline constexpr std::uint64_t GPUCC_SIZE = 0xE000ULL;
    inline constexpr std::uint64_t VIDEOCC_BASE = 0x0AAF0000ULL;
    inline constexpr std::uint64_t VIDEOCC_SIZE = 0x10000ULL;
    inline constexpr std::uint64_t CAMCC_BASE = 0x0ADE0000ULL;
    inline constexpr std::uint64_t CAMCC_SIZE = 0x20000ULL;
    inline constexpr std::uint64_t DISPCC_BASE = 0x0AF00000ULL;
    inline constexpr std::uint64_t DISPCC_SIZE = 0x20000ULL;

    inline constexpr std::uint64_t GDSC_GCC_USB30_PRIM_BASE = 0x00139004ULL;
    inline constexpr std::uint64_t GDSC_GCC_USB30_PRIM_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_GCC_USB3_PHY_BASE = 0x00150018ULL;
    inline constexpr std::uint64_t GDSC_GCC_USB3_PHY_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_GCC_PCIE_0_BASE = 0x0016B004ULL;
    inline constexpr std::uint64_t GDSC_GCC_PCIE_0_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_GCC_PCIE_0_PHY_BASE = 0x0016C000ULL;
    inline constexpr std::uint64_t GDSC_GCC_PCIE_0_PHY_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_GCC_UFS_PHY_BASE = 0x00177004ULL;
    inline constexpr std::uint64_t GDSC_GCC_UFS_PHY_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_GCC_PCIE_1_BASE = 0x0018D004ULL;
    inline constexpr std::uint64_t GDSC_GCC_PCIE_1_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_GCC_PCIE_1_PHY_BASE = 0x0018E000ULL;
    inline constexpr std::uint64_t GDSC_GCC_PCIE_1_PHY_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_GCC_UFS_MEM_PHY_BASE = 0x0019E000ULL;
    inline constexpr std::uint64_t GDSC_GCC_UFS_MEM_PHY_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_CAM_CC_CAMSS_TOP_BASE = 0x0ADD5004ULL;
    inline constexpr std::uint64_t GDSC_CAM_CC_CAMSS_TOP_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_CAM_CC_BPS_BASE = 0x0ADF0004ULL;
    inline constexpr std::uint64_t GDSC_CAM_CC_BPS_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_CAM_CC_IPE_0_BASE = 0x0ADF03B8ULL;
    inline constexpr std::uint64_t GDSC_CAM_CC_IPE_0_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_CAM_CC_SBI_BASE = 0x0ADF052CULL;
    inline constexpr std::uint64_t GDSC_CAM_CC_SBI_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_CAM_CC_IFE_0_BASE = 0x0ADF1004ULL;
    inline constexpr std::uint64_t GDSC_CAM_CC_IFE_0_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_CAM_CC_IFE_1_BASE = 0x0ADF2004ULL;
    inline constexpr std::uint64_t GDSC_CAM_CC_IFE_1_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_CAM_CC_IFE_2_BASE = 0x0ADF2294ULL;
    inline constexpr std::uint64_t GDSC_CAM_CC_IFE_2_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_CAM_CC_SFE_0_BASE = 0x0ADF3280ULL;
    inline constexpr std::uint64_t GDSC_CAM_CC_SFE_0_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_CAM_CC_SFE_1_BASE = 0x0ADF33E0ULL;
    inline constexpr std::uint64_t GDSC_CAM_CC_SFE_1_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_CAM_CC_TITAN_TOP_BASE = 0x0ADF4058ULL;
    inline constexpr std::uint64_t GDSC_CAM_CC_TITAN_TOP_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_VIDEO_CC_MVS0C_BASE = 0x0ABF804CULL;
    inline constexpr std::uint64_t GDSC_VIDEO_CC_MVS0C_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_VIDEO_CC_MVS1C_BASE = 0x0ABF8078ULL;
    inline constexpr std::uint64_t GDSC_VIDEO_CC_MVS1C_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_VIDEO_CC_MVS0_BASE = 0x0ABF80A4ULL;
    inline constexpr std::uint64_t GDSC_VIDEO_CC_MVS0_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_VIDEO_CC_MVS1_BASE = 0x0ABF80CCULL;
    inline constexpr std::uint64_t GDSC_VIDEO_CC_MVS1_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_DISP_CC_MDSS_CORE_BASE = 0x0AF09000ULL;
    inline constexpr std::uint64_t GDSC_DISP_CC_MDSS_CORE_SIZE = 0x8ULL;
    inline constexpr std::uint64_t GDSC_DISP_CC_MDSS_CORE_INT2_BASE = 0x0AF0B000ULL;
    inline constexpr std::uint64_t GDSC_DISP_CC_MDSS_CORE_INT2_SIZE = 0x8ULL;

    inline constexpr std::uint64_t CNOC_MAIN_BASE = 0x01500000ULL;
    inline constexpr std::uint64_t CNOC_MAIN_SIZE = 0x13080ULL;
    inline constexpr std::uint64_t CONFIG_NOC_BASE = 0x01600000ULL;
    inline constexpr std::uint64_t CONFIG_NOC_SIZE = 0x6200ULL;
    inline constexpr std::uint64_t SYSTEM_NOC_BASE = 0x01680000ULL;
    inline constexpr std::uint64_t SYSTEM_NOC_SIZE = 0x1D080ULL;
    inline constexpr std::uint64_t PCIE_NOC_BASE = 0x016C0000ULL;
    inline constexpr std::uint64_t PCIE_NOC_SIZE = 0x12200ULL;
    inline constexpr std::uint64_t AGGRE1_NOC_BASE = 0x016E0000ULL;
    inline constexpr std::uint64_t AGGRE1_NOC_SIZE = 0x14400ULL;
    inline constexpr std::uint64_t AGGRE2_NOC_BASE = 0x01700000ULL;
    inline constexpr std::uint64_t AGGRE2_NOC_SIZE = 0x1E400ULL;
    inline constexpr std::uint64_t MMSS_NOC_BASE = 0x01780000ULL;
    inline constexpr std::uint64_t MMSS_NOC_SIZE = 0x5B800ULL;
    inline constexpr std::uint64_t LPASS_LPIAON_NOC_BASE = 0x07400000ULL;
    inline constexpr std::uint64_t LPASS_LPIAON_NOC_SIZE = 0x19080ULL;
    inline constexpr std::uint64_t LPASS_LPICX_NOC_BASE = 0x07430000ULL;
    inline constexpr std::uint64_t LPASS_LPICX_NOC_SIZE = 0x3A200ULL;
    inline constexpr std::uint64_t LPASS_AG_NOC_BASE = 0x07E40000ULL;
    inline constexpr std::uint64_t LPASS_AG_NOC_SIZE = 0xE080ULL;
    inline constexpr std::uint64_t GEM_NOC_BASE = 0x24100000ULL;
    inline constexpr std::uint64_t GEM_NOC_SIZE = 0xBB800ULL;
    inline constexpr std::uint64_t NSP_NOC_BASE = 0x320C0000ULL;
    inline constexpr std::uint64_t NSP_NOC_SIZE = 0xE080ULL;
    inline constexpr std::uint64_t BWMON_DDR_BASE = 0x24091000ULL;
    inline constexpr std::uint64_t BWMON_DDR_SIZE = 0x1000ULL;
    inline constexpr std::uint64_t LLCC_PMU_BASE = 0x24095000ULL;
    inline constexpr std::uint64_t LLCC_PMU_SIZE = 0x300ULL;
    inline constexpr std::uint64_t BWMON_LLCC_BASE = 0x240B6300ULL;
    inline constexpr std::uint64_t BWMON_LLCC_SIZE = 0x400ULL;
    inline constexpr std::uint64_t LLCC_BASE_BASE = 0x25000000ULL;
    inline constexpr std::uint64_t LLCC_BASE_SIZE = 0x800000ULL;
    inline constexpr std::uint64_t LLCC_BROADCAST_BASE = 0x25800000ULL;
    inline constexpr std::uint64_t LLCC_BROADCAST_SIZE = 0x200000ULL;
    inline constexpr std::uint64_t LLCC_BROADCAST_AND_BASE = 0x25A00000ULL;
    inline constexpr std::uint64_t LLCC_BROADCAST_AND_SIZE = 0x30000ULL;

    inline constexpr std::uint64_t QUPV3_2_WRAPPER_BASE = 0x008C0000ULL;
    inline constexpr std::uint64_t QUPV3_2_WRAPPER_SIZE = 0x2000ULL;
    inline constexpr std::uint64_t QUPV3_0_I2C_HUB_WRAPPER_BASE = 0x009C0000ULL;
    inline constexpr std::uint64_t QUPV3_0_I2C_HUB_WRAPPER_SIZE = 0x2000ULL;
    inline constexpr std::uint64_t QUPV3_1_WRAPPER_BASE = 0x00AC0000ULL;
    inline constexpr std::uint64_t QUPV3_1_WRAPPER_SIZE = 0x2000ULL;
    inline constexpr std::uint64_t I2C_SE9_BASE = 0x00884000ULL;
    inline constexpr std::uint64_t I2C_SE9_SIZE = 0x4000ULL;
    inline constexpr std::int32_t I2C_SE9_IRQ = 583;
    inline constexpr std::uint64_t I2C_SE10_BASE = 0x00888000ULL;
    inline constexpr std::uint64_t I2C_SE10_SIZE = 0x4000ULL;
    inline constexpr std::int32_t I2C_SE10_IRQ = 584;
    inline constexpr std::uint64_t I2C_SE15_BASE = 0x0089C000ULL;
    inline constexpr std::uint64_t I2C_SE15_SIZE = 0x4000ULL;
    inline constexpr std::int32_t I2C_SE15_IRQ = 462;
    inline constexpr std::uint64_t HSUART_SE14_BASE = 0x00898000ULL;
    inline constexpr std::uint64_t HSUART_SE14_SIZE = 0x4000ULL;
    inline constexpr std::int32_t HSUART_SE14_IRQ = 461;
    inline constexpr std::uint32_t HSUART_SE14_WAKE_GPIO = 79;
    inline constexpr std::uint32_t QUPV3_2_STREAM_ID = 0x423;
    inline constexpr std::uint32_t BT_EN_GPIO = 81;
    inline constexpr std::uint32_t BT_SW_CTRL_GPIO = 82;
    inline constexpr std::uint64_t I2C_HUB0_ALS_BASE = 0x00980000ULL;
    inline constexpr std::uint64_t I2C_HUB0_ALS_SIZE = 0x4000ULL;
    inline constexpr std::int32_t I2C_HUB0_ALS_IRQ = 464;
    inline constexpr std::uint64_t I2C_HUB2_BASE = 0x00988000ULL;
    inline constexpr std::uint64_t I2C_HUB2_SIZE = 0x4000ULL;
    inline constexpr std::int32_t I2C_HUB2_IRQ = 466;
    inline constexpr std::uint64_t I2C_HUB3_HAPTICS_BASE = 0x0098C000ULL;
    inline constexpr std::uint64_t I2C_HUB3_HAPTICS_SIZE = 0x4000ULL;
    inline constexpr std::int32_t I2C_HUB3_HAPTICS_IRQ = 467;
    inline constexpr std::uint64_t I2C_HUB5_BASE = 0x00994000ULL;
    inline constexpr std::uint64_t I2C_HUB5_SIZE = 0x4000ULL;
    inline constexpr std::int32_t I2C_HUB5_IRQ = 469;
    inline constexpr std::uint64_t I2C_HUB6_CIRRUS_BASE = 0x00998000ULL;
    inline constexpr std::uint64_t I2C_HUB6_CIRRUS_SIZE = 0x4000ULL;
    inline constexpr std::int32_t I2C_HUB6_CIRRUS_IRQ = 470;
    inline constexpr std::uint64_t I2C_HUB8_CHARGER_BASE = 0x009A0000ULL;
    inline constexpr std::uint64_t I2C_HUB8_CHARGER_SIZE = 0x4000ULL;
    inline constexpr std::int32_t I2C_HUB8_CHARGER_IRQ = 472;
    inline constexpr std::uint64_t I2C_HUB9_BASE = 0x009A4000ULL;
    inline constexpr std::uint64_t I2C_HUB9_SIZE = 0x4000ULL;
    inline constexpr std::int32_t I2C_HUB9_IRQ = 473;
    inline constexpr std::uint64_t SPI_SE4_TOUCH_BASE = 0x00A90000ULL;
    inline constexpr std::uint64_t SPI_SE4_TOUCH_SIZE = 0x4000ULL;
    inline constexpr std::int32_t SPI_SE4_TOUCH_IRQ = 357;
    inline constexpr std::uint64_t I2C_SE6_BASE = 0x00A98000ULL;
    inline constexpr std::uint64_t I2C_SE6_SIZE = 0x4000ULL;
    inline constexpr std::int32_t I2C_SE6_IRQ = 363;
    inline constexpr std::uint64_t UART0_GENI_SE7_BASE = 0x00A9C000ULL;
    inline constexpr std::uint64_t UART0_GENI_SE7_SIZE = 0x4000ULL;
    inline constexpr std::int32_t UART0_GENI_SE7_IRQ = 579;
    inline constexpr std::uint64_t PL011_BASE = 0x09000000ULL;
    inline constexpr std::uint64_t PL011_SIZE = 0x1000ULL;
    inline constexpr std::int32_t PL011_IRQ = 0;

    inline constexpr std::uint64_t UFS_PHY_BASE = 0x01D80000ULL;
    inline constexpr std::uint64_t UFS_PHY_SIZE = 0x2000ULL;
    inline constexpr std::uint64_t UFS_BASE = 0x01D84000ULL;
    inline constexpr std::uint64_t UFS_SIZE = 0x3000ULL;
    inline constexpr std::int32_t UFS_IRQ = 265;
    inline constexpr std::uint64_t UFS_ICE_BASE = 0x01D88000ULL;
    inline constexpr std::uint64_t UFS_ICE_SIZE = 0x8000ULL;
    inline constexpr std::uint64_t UFS_ICE_HWKM_BASE = 0x01D90000ULL;
    inline constexpr std::uint64_t UFS_ICE_HWKM_SIZE = 0x9000ULL;

    inline constexpr std::uint64_t PRNG_BASE = 0x010C3000ULL;
    inline constexpr std::uint64_t PRNG_SIZE = 0x1000ULL;
    inline constexpr std::uint64_t QCE_BAM_BASE = 0x01DC4000ULL;
    inline constexpr std::uint64_t QCE_BAM_SIZE = 0x28000ULL;
    inline constexpr std::uint64_t QCE_BASE = 0x01DE0000ULL;
    inline constexpr std::uint64_t QCE_SIZE = 0x20000ULL;
    inline constexpr std::uint64_t SPSS_BASE = 0x01880000ULL;
    inline constexpr std::uint64_t SPSS_SIZE = 0x10000ULL;
    inline constexpr std::int32_t SPSS_IRQ = 352;
    inline constexpr std::uint64_t SPSS_FUSE_BASE = 0x221C8214ULL;
    inline constexpr std::uint64_t SPSS_FUSE_SIZE = 0x4ULL;
    inline constexpr std::uint64_t TZ_LOG_BASE = 0x146AA720ULL;
    inline constexpr std::uint64_t TZ_LOG_SIZE = 0x3000ULL;
    inline constexpr std::uint64_t TZ_HYP_LOG_BASE = 0x146B0000ULL;
    inline constexpr std::uint64_t TZ_HYP_LOG_SIZE = 0x1000ULL;
    inline constexpr std::uint64_t TZ_DIAG_LOG_BASE = 0x146B1000ULL;
    inline constexpr std::uint64_t TZ_DIAG_LOG_SIZE = 0x3000ULL;

    inline constexpr std::uint64_t GICD_BASE = 0x17100000ULL;
    inline constexpr std::uint64_t GICD_SIZE = 0x10000ULL;
    inline constexpr std::uint64_t GIC_ITS_BASE = 0x17140000ULL;
    inline constexpr std::uint64_t GIC_ITS_SIZE = 0x20000ULL;
    inline constexpr std::uint64_t GICR_BASE = 0x17180000ULL;
    inline constexpr std::uint64_t GICR_SIZE = 0x100000ULL;

    inline constexpr std::uint64_t PDC_BASE = 0x0B220000ULL;
    inline constexpr std::uint64_t PDC_SIZE = 0x30000ULL;
    inline constexpr std::uint64_t RIMPS_BASE = 0x17400000ULL;
    inline constexpr std::uint64_t RIMPS_SIZE = 0x10ULL;
    inline constexpr std::uint64_t PDC_SPI_CONFIG_BASE = 0x174000F0ULL;
    inline constexpr std::uint64_t PDC_SPI_CONFIG_SIZE = 0x64ULL;
    inline constexpr std::uint64_t APPS_RSC_BASE = 0x17A00000ULL;
    inline constexpr std::uint64_t APPS_RSC_SIZE = 0x30000ULL;
    inline constexpr std::int32_t APPS_RSC_IRQ = 5;
    inline constexpr std::uint64_t L3_DCVS_TBL_BASE = 0x17D90100ULL;
    inline constexpr std::uint64_t L3_DCVS_TBL_SIZE = 0xA0ULL;
    inline constexpr std::uint64_t AOSSCC_BASE = 0x0C2A0000ULL;
    inline constexpr std::uint64_t AOSSCC_SIZE = 0x10000ULL;
    inline constexpr std::uint64_t APSSCC_BASE = 0x17A80000ULL;
    inline constexpr std::uint64_t APSSCC_SIZE = 0x10000ULL;
    inline constexpr std::uint64_t LPASSAONCC_BASE = 0x07E00000ULL;
    inline constexpr std::uint64_t LPASSAONCC_SIZE = 0x10000ULL;
    inline constexpr std::uint64_t REFGEN0_BASE = 0x00FF0000ULL;
    inline constexpr std::uint64_t REFGEN1_BASE = 0x00FF1000ULL;
    inline constexpr std::uint64_t REFGEN2_BASE = 0x088E7000ULL;
    inline constexpr std::uint64_t REFGEN_SIZE = 0x1000ULL;
    inline constexpr std::uint64_t APSS_SEC_CFG_BASE = 0x17600000ULL;
    inline constexpr std::uint64_t APSS_SEC_CFG_SIZE = 0x14000ULL;
    inline constexpr std::uint64_t VSENSE_SYSTEM_BASE = 0x00628000ULL;
    inline constexpr std::uint64_t VSENSE_SYSTEM_SIZE = 0x18000ULL;
    inline constexpr std::uint64_t VSENSE_LPASS_BASE = 0x06E70000ULL;
    inline constexpr std::uint64_t VSENSE_LPASS_SIZE = 0x4000ULL;
    inline constexpr std::uint64_t CPUCP_CONTROL_BASE = 0x17D98000ULL;
    inline constexpr std::uint64_t CPUCP_CONTROL_SIZE = 0x1000ULL;
    inline constexpr std::uint64_t QTIMER_BASE = 0x17420000ULL;
    inline constexpr std::uint64_t QTIMER_SIZE = 0x10000ULL;
    inline constexpr std::uint64_t TME_SHARED_BASE = 0x22000000ULL;
    inline constexpr std::uint64_t TME_SHARED_SIZE = 0x4000ULL;
    inline constexpr std::uint64_t TME_BUFFER_BASE = 0x2040C000ULL;
    inline constexpr std::uint64_t TME_BUFFER_SIZE = 0x1000ULL;
    inline constexpr std::uint64_t SLEEP_COUNTER_BASE = 0x0C221000ULL;
    inline constexpr std::uint64_t SLEEP_COUNTER_SIZE = 0x1000ULL;
    inline constexpr std::uint64_t SLEEP_COUNTER_HZ = 32768ULL;
    inline constexpr std::uint64_t EPSS_BASE = 0x17D91000ULL;
    inline constexpr std::uint64_t EPSS_SIZE = 0x3000ULL;
    inline constexpr std::uint64_t AOSS_QMP_BASE = 0x0C300000ULL;
    inline constexpr std::uint64_t AOSS_QMP_SIZE = 0x2000ULL;
    inline constexpr std::int32_t AOSS_QMP_IRQ = 389;
    inline constexpr std::uint64_t SLEEP_STATS_BASE = 0x0C3F0000ULL;
    inline constexpr std::uint64_t SLEEP_STATS_SIZE = 0x400ULL;
    inline constexpr std::uint64_t IPCC_BASE = 0x00408000ULL;
    inline constexpr std::uint64_t IPCC_SIZE = 0x1000ULL;
    inline constexpr std::int32_t IPCC_IRQ = 229;
    inline constexpr std::uint64_t HWSPINLOCK_BASE = 0x01F40000ULL;
    inline constexpr std::uint64_t HWSPINLOCK_SIZE = 0x20000ULL;
    inline constexpr std::uint64_t TCSR_USB_DYN_BASE = 0x01FC6000ULL;
    inline constexpr std::uint64_t TCSR_USB_DYN_SIZE = 0x4ULL;
    inline constexpr std::uint64_t TCSR_SOC_HW_VERSION_BASE = 0x01FC8000ULL;
    inline constexpr std::uint64_t TCSR_SOC_HW_VERSION_SIZE = 0x4ULL;

    inline constexpr std::uint64_t BOOT_DEBUG_INFO_MODE_BASE = 0x20C21000ULL;
    inline constexpr std::uint64_t BOOT_DEBUG_INFO_MODE_SIZE = 0x1000ULL;

    inline constexpr std::uint64_t TSENS0_SROT_BASE = 0x0C222000ULL;
    inline constexpr std::uint64_t TSENS0_SROT_SIZE = 0x1000ULL;
    inline constexpr std::uint64_t TSENS1_SROT_BASE = 0x0C223000ULL;
    inline constexpr std::uint64_t TSENS1_SROT_SIZE = 0x1000ULL;
    inline constexpr std::uint64_t TSENS2_SROT_BASE = 0x0C224000ULL;
    inline constexpr std::uint64_t TSENS2_SROT_SIZE = 0x1000ULL;
    inline constexpr std::uint64_t TSENS0_TM_BASE = 0x0C271000ULL;
    inline constexpr std::uint64_t TSENS0_TM_SIZE = 0x1000ULL;
    inline constexpr std::int32_t TSENS0_TM_IRQ = 506;
    inline constexpr std::uint64_t TSENS1_TM_BASE = 0x0C272000ULL;
    inline constexpr std::uint64_t TSENS1_TM_SIZE = 0x1000ULL;
    inline constexpr std::int32_t TSENS1_TM_IRQ = 507;
    inline constexpr std::uint64_t TSENS2_TM_BASE = 0x0C273000ULL;
    inline constexpr std::uint64_t TSENS2_TM_SIZE = 0x1000ULL;
    inline constexpr std::int32_t TSENS2_TM_IRQ = 508;

    inline constexpr std::uint64_t LPI_PINCTRL_BASE = 0x06E80000ULL;
    inline constexpr std::uint64_t LPI_PINCTRL_SIZE = 0x20000ULL;
    inline constexpr std::uint64_t LPI_SLEW_BASE = 0x0725A000ULL;
    inline constexpr std::uint64_t LPI_SLEW_SIZE = 0x1000ULL;
    inline constexpr std::uint64_t TLMM_BASE = 0x0F000000ULL;
    inline constexpr std::uint64_t TLMM_SIZE = 0x1000000ULL;
    inline constexpr std::int32_t TLMM_IRQ = 208;
    inline constexpr std::uint64_t SPMI_BASE = 0x0C400000ULL;
    inline constexpr std::uint64_t SPMI_SIZE = 0x500000ULL;
    inline constexpr std::int32_t SPMI_IRQ = 481;

    inline constexpr std::uint64_t MDSS_TOP_BASE = 0x0AE00000ULL;
    inline constexpr std::uint64_t MDSS_TOP_SIZE = 0x1000ULL;
    inline constexpr std::int32_t MDSS_TOP_IRQ = 83;
    inline constexpr std::uint64_t MDP_BASE = 0x0AE01000ULL;
    inline constexpr std::uint64_t MDP_SIZE = 0x8F000ULL;
    inline constexpr std::uint64_t DSI0_BASE = 0x0AE94000ULL;
    inline constexpr std::uint64_t DSI0_SIZE = 0x1000ULL;
    inline constexpr std::uint64_t DSI_PHY0_BASE = 0x0AE95000ULL;
    inline constexpr std::uint64_t DSI_PHY0_SIZE = 0xA00ULL;
    inline constexpr std::uint64_t DSI1_BASE = 0x0AE96000ULL;
    inline constexpr std::uint64_t DSI1_SIZE = 0x1000ULL;
    inline constexpr std::uint64_t DSI_PHY1_BASE = 0x0AE97000ULL;
    inline constexpr std::uint64_t DSI_PHY1_SIZE = 0xA00ULL;
    inline constexpr std::uint64_t VBIF_BASE = 0x0AEB0000ULL;
    inline constexpr std::uint64_t VBIF_SIZE = 0x2008ULL;
    inline constexpr std::uint64_t DISP_RSC_BASE = 0x0AF20000ULL;
    inline constexpr std::uint64_t DISP_RSC_SIZE = 0x10000ULL;
    inline constexpr std::int32_t DISP_RSC_IRQ = 129;
    inline constexpr std::uint64_t SDE_RSC_WRAPPER_BASE = 0x0AF30000ULL;
    inline constexpr std::uint64_t SDE_RSC_WRAPPER_SIZE = 0x4000ULL;

    inline constexpr std::uint64_t IRIS3_BASE = 0x0AA00000ULL;
    inline constexpr std::uint64_t IRIS3_SIZE = 0xF0000ULL;
    inline constexpr std::int32_t IRIS3_IRQ = 174;
    inline constexpr std::uint64_t EVA_BASE = 0x0AB00000ULL;
    inline constexpr std::uint64_t EVA_SIZE = 0xF0000ULL;
    inline constexpr std::int32_t EVA_IRQ = 234;

    inline constexpr std::uint64_t GPU_BASE = 0x03D00000ULL;
    inline constexpr std::uint64_t GPU_SIZE = 0x40000ULL;
    inline constexpr std::uint64_t GMU_AO_BASE = 0x03D40000ULL;
    inline constexpr std::uint64_t GMU_AO_SIZE = 0x10000ULL;
    inline constexpr std::uint64_t GPU_RSCC_BASE = 0x03D50000ULL;
    inline constexpr std::uint64_t GPU_RSCC_SIZE = 0x10000ULL;
    inline constexpr std::uint64_t GPU_CX_DBGC_BASE = 0x03D61000ULL;
    inline constexpr std::uint64_t GPU_CX_DBGC_SIZE = 0x1000ULL;
    inline constexpr std::uint64_t GMU_BASE = 0x03D68000ULL;
    inline constexpr std::uint64_t GMU_SIZE = 0x28000ULL;
    inline constexpr std::int32_t GMU_IRQ = 304;
    inline constexpr std::uint64_t GPU_CX_MISC_BASE = 0x03D9E000ULL;
    inline constexpr std::uint64_t GPU_CX_MISC_SIZE = 0x2000ULL;
    inline constexpr std::uint64_t GMU_PDC_BASE = 0x0B280000ULL;
    inline constexpr std::uint64_t GMU_PDC_SIZE = 0x10000ULL;

    inline constexpr std::uint64_t APPS_SMMU_BASE = 0x15000000ULL;
    inline constexpr std::uint64_t APPS_SMMU_SIZE = 0x100000ULL;
    inline constexpr std::uint64_t APPS_SMMU_TCU_BASE = 0x151FE000ULL;
    inline constexpr std::uint64_t APPS_SMMU_TCU_SIZE = 0x40ULL;
    inline constexpr std::uint64_t KGSL_SMMU_BASE = 0x03DA0000ULL;
    inline constexpr std::uint64_t KGSL_SMMU_SIZE = 0x40000ULL;
    inline constexpr std::uint64_t KGSL_SMMU_IMPL_BASE = 0x03DE6000ULL;
    inline constexpr std::uint64_t KGSL_SMMU_IMPL_SIZE = 0x1000ULL;
    inline constexpr std::uint64_t KGSL_QTB_BASE = 0x03DE8000ULL;
    inline constexpr std::uint64_t KGSL_QTB_SIZE = 0x1000ULL;
    inline constexpr std::uint64_t KGSL_QTB_DEBUG_BASE = 0x03DEC000ULL;
    inline constexpr std::uint64_t KGSL_QTB_DEBUG_SIZE = 0x1000ULL;

    inline constexpr std::uint64_t IPA_BASE = 0x03E00000ULL;
    inline constexpr std::uint64_t IPA_SIZE = 0x200000ULL;
    inline constexpr std::int32_t IPA_IRQ = 432;
    inline constexpr std::uint64_t PCIE0_PARF_BASE = 0x01C00000ULL;
    inline constexpr std::uint64_t PCIE0_PARF_SIZE = 0x4000ULL;
    inline constexpr std::int32_t PCIE0_PARF_IRQ = 590;
    inline constexpr std::uint64_t PCIE0_PHY_BASE = 0x01C06000ULL;
    inline constexpr std::uint64_t PCIE0_PHY_SIZE = 0x2000ULL;
    inline constexpr std::uint64_t PCIE0_ELBI_BASE = 0x01C10000ULL;
    inline constexpr std::uint64_t PCIE0_ELBI_SIZE = 0x1000ULL;
    inline constexpr std::uint64_t PCIE0_DBI_BASE = 0x20000000ULL;
    inline constexpr std::uint64_t PCIE0_DBI_SIZE = 0x2000ULL;
    inline constexpr std::uint64_t PCIE0_IATU_BASE = 0x20002000ULL;
    inline constexpr std::uint64_t PCIE0_IATU_SIZE = 0x1000ULL;
    inline constexpr std::uint64_t PCIE0_CONF_BASE = 0x20100000ULL;
    inline constexpr std::uint64_t PCIE0_CONF_SIZE = 0x100000ULL;

    inline constexpr std::uint64_t USB_DWC3_BASE = 0x0A600000ULL;
    inline constexpr std::uint64_t USB_DWC3_SIZE = 0x100000ULL;
    inline constexpr std::int32_t USB_DWC3_IRQ = 133;
    inline constexpr std::int32_t USB_PWR_EVENT_IRQ = 130;
    inline constexpr std::uint32_t USB_DWC3_STREAM_ID = 0x40;
    inline constexpr std::uint64_t USB_EHCI_BASE = 0x0A800000ULL;
    inline constexpr std::uint64_t USB_EHCI_SIZE = 0x1000ULL;
    inline constexpr std::int32_t USB_EHCI_IRQ = 868;
    inline constexpr std::uint64_t ADB_PIPE0_BASE = 0x0A900000ULL;
    inline constexpr std::uint64_t ADB_PIPE0_SIZE = 0x4000ULL;
    inline constexpr std::int32_t ADB_PIPE0_IRQ = 870;
    inline constexpr std::uint64_t ADB_PIPE1_BASE = 0x0A904000ULL;
    inline constexpr std::uint64_t ADB_PIPE1_SIZE = 0x4000ULL;
    inline constexpr std::int32_t ADB_PIPE1_IRQ = 871;
    inline constexpr std::uint64_t EUSB2_EUD_ENABLE_BASE = 0x088E2000ULL;
    inline constexpr std::uint64_t EUSB2_EUD_ENABLE_SIZE = 0x4ULL;
    inline constexpr std::uint64_t EUSB2_PHY_BASE = 0x088E3000ULL;
    inline constexpr std::uint64_t EUSB2_PHY_SIZE = 0x200ULL;
    inline constexpr std::uint64_t EUSB2_EUD_DETECT_BASE = 0x0C276000ULL;
    inline constexpr std::uint64_t EUSB2_EUD_DETECT_SIZE = 0x4ULL;

    inline constexpr std::uint64_t CAM_RSC_BASE = 0x0ADD9000ULL;
    inline constexpr std::uint64_t CAM_RSC_SIZE = 0x3000ULL;
    inline constexpr std::int32_t CAM_RSC_IRQ = 370;
    inline constexpr std::uint64_t CAM_CPAS_TOP_BASE = 0x0AC13000ULL;
    inline constexpr std::uint64_t CAM_CPAS_TOP_SIZE = 0x1000ULL;
    inline constexpr std::uint64_t CAM_CAMNOC_BASE = 0x0AC19000ULL;
    inline constexpr std::uint64_t CAM_CAMNOC_SIZE = 0xA080ULL;
    inline constexpr std::uint64_t CAM_RPMH_BASE = 0x0BBF0000ULL;
    inline constexpr std::uint64_t CAM_RPMH_SIZE = 0x1F00ULL;

    inline constexpr std::size_t REGION_COUNT = 167;

    inline constexpr Region REGIONS[REGION_COUNT] =
    {
        { "RAM_MAIN", RAM_MAIN_BASE, RAM_MAIN_SIZE, NO_IRQ, RegionKind::RAM_BANK },
        { "RAM_SEC_DEBUG", RAM_SEC_DEBUG_BASE, RAM_SEC_DEBUG_SIZE, NO_IRQ, RegionKind::RAM_BANK },
        { "SMEM", SMEM_BASE, SMEM_SIZE, NO_IRQ, RegionKind::RAM_SHADOW },
        { "CMD_DB", CMD_DB_BASE, CMD_DB_SIZE, NO_IRQ, RegionKind::RAM_SHADOW },

        { "NODEV_CATCH_ALL", NODEV_CATCH_ALL_BASE, NODEV_CATCH_ALL_SIZE, NO_IRQ, RegionKind::CATCH_ALL },

        { "SEC_NOC", SEC_NOC_BASE, SEC_NOC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "SEC_PRNG", SEC_PRNG_BASE, SEC_PRNG_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },

        { "GCC", GCC_BASE, GCC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "TCSRCC", TCSRCC_BASE, TCSRCC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "GPUCC", GPUCC_BASE, GPUCC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "VIDEOCC", VIDEOCC_BASE, VIDEOCC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "CAMCC", CAMCC_BASE, CAMCC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "DISPCC", DISPCC_BASE, DISPCC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "AOSSCC", AOSSCC_BASE, AOSSCC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "APSSCC", APSSCC_BASE, APSSCC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "LPASSAONCC", LPASSAONCC_BASE, LPASSAONCC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "REFGEN0", REFGEN0_BASE, REFGEN_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "REFGEN1", REFGEN1_BASE, REFGEN_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "REFGEN2", REFGEN2_BASE, REFGEN_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "APSS_SEC_CFG", APSS_SEC_CFG_BASE, APSS_SEC_CFG_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "VSENSE_SYSTEM", VSENSE_SYSTEM_BASE, VSENSE_SYSTEM_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "VSENSE_LPASS", VSENSE_LPASS_BASE, VSENSE_LPASS_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "CPUCP_CONTROL", CPUCP_CONTROL_BASE, CPUCP_CONTROL_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "SHRM_SPROC", SHRM_SPROC_BASE, SHRM_SPROC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "SLEEP_COUNTER", SLEEP_COUNTER_BASE, SLEEP_COUNTER_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "QTIMER", QTIMER_BASE, QTIMER_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "TME_SHARED", TME_SHARED_BASE, TME_SHARED_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "TME_BUFFER", TME_BUFFER_BASE, TME_BUFFER_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },

        { "GDSC_GCC_USB30_PRIM", GDSC_GCC_USB30_PRIM_BASE, GDSC_GCC_USB30_PRIM_SIZE, NO_IRQ, RegionKind::OVERLAY },
        { "GDSC_GCC_USB3_PHY", GDSC_GCC_USB3_PHY_BASE, GDSC_GCC_USB3_PHY_SIZE, NO_IRQ, RegionKind::OVERLAY },
        { "GDSC_GCC_PCIE_0", GDSC_GCC_PCIE_0_BASE, GDSC_GCC_PCIE_0_SIZE, NO_IRQ, RegionKind::OVERLAY },
        { "GDSC_GCC_PCIE_0_PHY", GDSC_GCC_PCIE_0_PHY_BASE, GDSC_GCC_PCIE_0_PHY_SIZE, NO_IRQ, RegionKind::OVERLAY },
        { "GDSC_GCC_UFS_PHY", GDSC_GCC_UFS_PHY_BASE, GDSC_GCC_UFS_PHY_SIZE, NO_IRQ, RegionKind::OVERLAY },
        { "GDSC_GCC_PCIE_1", GDSC_GCC_PCIE_1_BASE, GDSC_GCC_PCIE_1_SIZE, NO_IRQ, RegionKind::OVERLAY },
        { "GDSC_GCC_PCIE_1_PHY", GDSC_GCC_PCIE_1_PHY_BASE, GDSC_GCC_PCIE_1_PHY_SIZE, NO_IRQ, RegionKind::OVERLAY },
        { "GDSC_GCC_UFS_MEM_PHY", GDSC_GCC_UFS_MEM_PHY_BASE, GDSC_GCC_UFS_MEM_PHY_SIZE, NO_IRQ, RegionKind::OVERLAY },
        { "GDSC_CAM_CC_CAMSS_TOP", GDSC_CAM_CC_CAMSS_TOP_BASE, GDSC_CAM_CC_CAMSS_TOP_SIZE, NO_IRQ, RegionKind::FLOATING },
        { "GDSC_CAM_CC_BPS", GDSC_CAM_CC_BPS_BASE, GDSC_CAM_CC_BPS_SIZE, NO_IRQ, RegionKind::OVERLAY },
        { "GDSC_CAM_CC_IPE_0", GDSC_CAM_CC_IPE_0_BASE, GDSC_CAM_CC_IPE_0_SIZE, NO_IRQ, RegionKind::OVERLAY },
        { "GDSC_CAM_CC_SBI", GDSC_CAM_CC_SBI_BASE, GDSC_CAM_CC_SBI_SIZE, NO_IRQ, RegionKind::OVERLAY },
        { "GDSC_CAM_CC_IFE_0", GDSC_CAM_CC_IFE_0_BASE, GDSC_CAM_CC_IFE_0_SIZE, NO_IRQ, RegionKind::OVERLAY },
        { "GDSC_CAM_CC_IFE_1", GDSC_CAM_CC_IFE_1_BASE, GDSC_CAM_CC_IFE_1_SIZE, NO_IRQ, RegionKind::OVERLAY },
        { "GDSC_CAM_CC_IFE_2", GDSC_CAM_CC_IFE_2_BASE, GDSC_CAM_CC_IFE_2_SIZE, NO_IRQ, RegionKind::OVERLAY },
        { "GDSC_CAM_CC_SFE_0", GDSC_CAM_CC_SFE_0_BASE, GDSC_CAM_CC_SFE_0_SIZE, NO_IRQ, RegionKind::OVERLAY },
        { "GDSC_CAM_CC_SFE_1", GDSC_CAM_CC_SFE_1_BASE, GDSC_CAM_CC_SFE_1_SIZE, NO_IRQ, RegionKind::OVERLAY },
        { "GDSC_CAM_CC_TITAN_TOP", GDSC_CAM_CC_TITAN_TOP_BASE, GDSC_CAM_CC_TITAN_TOP_SIZE, NO_IRQ, RegionKind::OVERLAY },
        { "GDSC_VIDEO_CC_MVS0C", GDSC_VIDEO_CC_MVS0C_BASE, GDSC_VIDEO_CC_MVS0C_SIZE, NO_IRQ, RegionKind::FLOATING },
        { "GDSC_VIDEO_CC_MVS1C", GDSC_VIDEO_CC_MVS1C_BASE, GDSC_VIDEO_CC_MVS1C_SIZE, NO_IRQ, RegionKind::FLOATING },
        { "GDSC_VIDEO_CC_MVS0", GDSC_VIDEO_CC_MVS0_BASE, GDSC_VIDEO_CC_MVS0_SIZE, NO_IRQ, RegionKind::FLOATING },
        { "GDSC_VIDEO_CC_MVS1", GDSC_VIDEO_CC_MVS1_BASE, GDSC_VIDEO_CC_MVS1_SIZE, NO_IRQ, RegionKind::FLOATING },
        { "GDSC_DISP_CC_MDSS_CORE", GDSC_DISP_CC_MDSS_CORE_BASE, GDSC_DISP_CC_MDSS_CORE_SIZE, NO_IRQ, RegionKind::OVERLAY },
        { "GDSC_DISP_CC_MDSS_CORE_INT2", GDSC_DISP_CC_MDSS_CORE_INT2_BASE, GDSC_DISP_CC_MDSS_CORE_INT2_SIZE, NO_IRQ, RegionKind::OVERLAY },

        { "CNOC_MAIN", CNOC_MAIN_BASE, CNOC_MAIN_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "CONFIG_NOC", CONFIG_NOC_BASE, CONFIG_NOC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "SYSTEM_NOC", SYSTEM_NOC_BASE, SYSTEM_NOC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "PCIE_NOC", PCIE_NOC_BASE, PCIE_NOC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "AGGRE1_NOC", AGGRE1_NOC_BASE, AGGRE1_NOC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "AGGRE2_NOC", AGGRE2_NOC_BASE, AGGRE2_NOC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "MMSS_NOC", MMSS_NOC_BASE, MMSS_NOC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "LPASS_LPIAON_NOC", LPASS_LPIAON_NOC_BASE, LPASS_LPIAON_NOC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "LPASS_LPICX_NOC", LPASS_LPICX_NOC_BASE, LPASS_LPICX_NOC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "LPASS_AG_NOC", LPASS_AG_NOC_BASE, LPASS_AG_NOC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "GEM_NOC", GEM_NOC_BASE, GEM_NOC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "NSP_NOC", NSP_NOC_BASE, NSP_NOC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "BWMON_DDR", BWMON_DDR_BASE, BWMON_DDR_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "LLCC_PMU", LLCC_PMU_BASE, LLCC_PMU_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "BWMON_LLCC", BWMON_LLCC_BASE, BWMON_LLCC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "LLCC_BASE", LLCC_BASE_BASE, LLCC_BASE_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "LLCC_BROADCAST", LLCC_BROADCAST_BASE, LLCC_BROADCAST_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "LLCC_BROADCAST_AND", LLCC_BROADCAST_AND_BASE, LLCC_BROADCAST_AND_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },

        { "QUPV3_2_WRAPPER", QUPV3_2_WRAPPER_BASE, QUPV3_2_WRAPPER_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "QUPV3_0_I2C_HUB_WRAPPER", QUPV3_0_I2C_HUB_WRAPPER_BASE, QUPV3_0_I2C_HUB_WRAPPER_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "QUPV3_1_WRAPPER", QUPV3_1_WRAPPER_BASE, QUPV3_1_WRAPPER_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "I2C_SE9", I2C_SE9_BASE, I2C_SE9_SIZE, I2C_SE9_IRQ, RegionKind::EXCLUSIVE },
        { "I2C_SE10", I2C_SE10_BASE, I2C_SE10_SIZE, I2C_SE10_IRQ, RegionKind::EXCLUSIVE },
        { "I2C_SE15", I2C_SE15_BASE, I2C_SE15_SIZE, I2C_SE15_IRQ, RegionKind::EXCLUSIVE },
        { "HSUART_SE14", HSUART_SE14_BASE, HSUART_SE14_SIZE, HSUART_SE14_IRQ, RegionKind::EXCLUSIVE },
        { "I2C_HUB0_ALS", I2C_HUB0_ALS_BASE, I2C_HUB0_ALS_SIZE, I2C_HUB0_ALS_IRQ, RegionKind::EXCLUSIVE },
        { "I2C_HUB2", I2C_HUB2_BASE, I2C_HUB2_SIZE, I2C_HUB2_IRQ, RegionKind::EXCLUSIVE },
        { "I2C_HUB3_HAPTICS", I2C_HUB3_HAPTICS_BASE, I2C_HUB3_HAPTICS_SIZE, I2C_HUB3_HAPTICS_IRQ, RegionKind::EXCLUSIVE },
        { "I2C_HUB5", I2C_HUB5_BASE, I2C_HUB5_SIZE, I2C_HUB5_IRQ, RegionKind::EXCLUSIVE },
        { "I2C_HUB6_CIRRUS", I2C_HUB6_CIRRUS_BASE, I2C_HUB6_CIRRUS_SIZE, I2C_HUB6_CIRRUS_IRQ, RegionKind::EXCLUSIVE },
        { "I2C_HUB8_CHARGER", I2C_HUB8_CHARGER_BASE, I2C_HUB8_CHARGER_SIZE, I2C_HUB8_CHARGER_IRQ, RegionKind::EXCLUSIVE },
        { "I2C_HUB9", I2C_HUB9_BASE, I2C_HUB9_SIZE, I2C_HUB9_IRQ, RegionKind::EXCLUSIVE },        { "SPI_SE4_TOUCH", SPI_SE4_TOUCH_BASE, SPI_SE4_TOUCH_SIZE, SPI_SE4_TOUCH_IRQ, RegionKind::EXCLUSIVE },
        { "I2C_SE6", I2C_SE6_BASE, I2C_SE6_SIZE, I2C_SE6_IRQ, RegionKind::EXCLUSIVE },
        { "UART0_GENI_SE7", UART0_GENI_SE7_BASE, UART0_GENI_SE7_SIZE, UART0_GENI_SE7_IRQ, RegionKind::EXCLUSIVE },
        { "PL011", PL011_BASE, PL011_SIZE, PL011_IRQ, RegionKind::EXCLUSIVE },

        { "UFS_PHY", UFS_PHY_BASE, UFS_PHY_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "UFS", UFS_BASE, UFS_SIZE, UFS_IRQ, RegionKind::EXCLUSIVE },
        { "UFS_ICE", UFS_ICE_BASE, UFS_ICE_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "UFS_ICE_HWKM", UFS_ICE_HWKM_BASE, UFS_ICE_HWKM_SIZE, NO_IRQ, RegionKind::NOT_MODELLED },

        { "PRNG", PRNG_BASE, PRNG_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "QCE_BAM", QCE_BAM_BASE, QCE_BAM_SIZE, NO_IRQ, RegionKind::PARTIAL },
        { "QCE", QCE_BASE, QCE_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "SPSS", SPSS_BASE, SPSS_SIZE, SPSS_IRQ, RegionKind::EXCLUSIVE },
        { "SPSS_FUSE", SPSS_FUSE_BASE, SPSS_FUSE_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "TZ_LOG", TZ_LOG_BASE, TZ_LOG_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "TZ_HYP_LOG", TZ_HYP_LOG_BASE, TZ_HYP_LOG_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "TZ_DIAG_LOG", TZ_DIAG_LOG_BASE, TZ_DIAG_LOG_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },

        { "GICD", GICD_BASE, GICD_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "GIC_ITS", GIC_ITS_BASE, GIC_ITS_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "GICR", GICR_BASE, GICR_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },

        { "PDC", PDC_BASE, PDC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "RIMPS", RIMPS_BASE, RIMPS_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "PDC_SPI_CONFIG", PDC_SPI_CONFIG_BASE, PDC_SPI_CONFIG_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "APPS_RSC", APPS_RSC_BASE, APPS_RSC_SIZE, APPS_RSC_IRQ, RegionKind::EXCLUSIVE },
        { "L3_DCVS_TBL", L3_DCVS_TBL_BASE, L3_DCVS_TBL_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "EPSS", EPSS_BASE, EPSS_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "AOSS_QMP", AOSS_QMP_BASE, AOSS_QMP_SIZE, AOSS_QMP_IRQ, RegionKind::EXCLUSIVE },
        { "SLEEP_STATS", SLEEP_STATS_BASE, SLEEP_STATS_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "IPCC", IPCC_BASE, IPCC_SIZE, IPCC_IRQ, RegionKind::EXCLUSIVE },
        { "HWSPINLOCK", HWSPINLOCK_BASE, HWSPINLOCK_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "TCSR_USB_DYN", TCSR_USB_DYN_BASE, TCSR_USB_DYN_SIZE, NO_IRQ, RegionKind::OVERLAY },
        { "TCSR_SOC_HW_VERSION", TCSR_SOC_HW_VERSION_BASE, TCSR_SOC_HW_VERSION_SIZE, NO_IRQ, RegionKind::OVERLAY },

        { "TSENS0_SROT", TSENS0_SROT_BASE, TSENS0_SROT_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "TSENS1_SROT", TSENS1_SROT_BASE, TSENS1_SROT_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "TSENS2_SROT", TSENS2_SROT_BASE, TSENS2_SROT_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "TSENS0_TM", TSENS0_TM_BASE, TSENS0_TM_SIZE, TSENS0_TM_IRQ, RegionKind::EXCLUSIVE },
        { "TSENS1_TM", TSENS1_TM_BASE, TSENS1_TM_SIZE, TSENS1_TM_IRQ, RegionKind::EXCLUSIVE },
        { "TSENS2_TM", TSENS2_TM_BASE, TSENS2_TM_SIZE, TSENS2_TM_IRQ, RegionKind::EXCLUSIVE },

        { "LPI_PINCTRL", LPI_PINCTRL_BASE, LPI_PINCTRL_SIZE, NO_IRQ, RegionKind::NOT_MODELLED },
        { "LPI_SLEW", LPI_SLEW_BASE, LPI_SLEW_SIZE, NO_IRQ, RegionKind::NOT_MODELLED },
        { "TLMM", TLMM_BASE, TLMM_SIZE, TLMM_IRQ, RegionKind::EXCLUSIVE },
        { "SPMI", SPMI_BASE, SPMI_SIZE, SPMI_IRQ, RegionKind::EXCLUSIVE },

        { "MDSS_TOP", MDSS_TOP_BASE, MDSS_TOP_SIZE, MDSS_TOP_IRQ, RegionKind::EXCLUSIVE },
        { "MDP", MDP_BASE, MDP_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "DSI0", DSI0_BASE, DSI0_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "DSI_PHY0", DSI_PHY0_BASE, DSI_PHY0_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "DSI1", DSI1_BASE, DSI1_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "DSI_PHY1", DSI_PHY1_BASE, DSI_PHY1_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "VBIF", VBIF_BASE, VBIF_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "DISP_RSC", DISP_RSC_BASE, DISP_RSC_SIZE, DISP_RSC_IRQ, RegionKind::EXCLUSIVE },
        { "SDE_RSC_WRAPPER", SDE_RSC_WRAPPER_BASE, SDE_RSC_WRAPPER_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },

        { "IRIS3", IRIS3_BASE, IRIS3_SIZE, IRIS3_IRQ, RegionKind::EXCLUSIVE },
        { "EVA", EVA_BASE, EVA_SIZE, EVA_IRQ, RegionKind::EXCLUSIVE },

        { "GPU", GPU_BASE, GPU_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "GMU_AO", GMU_AO_BASE, GMU_AO_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "GPU_RSCC", GPU_RSCC_BASE, GPU_RSCC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "GPU_CX_DBGC", GPU_CX_DBGC_BASE, GPU_CX_DBGC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "GMU", GMU_BASE, GMU_SIZE, GMU_IRQ, RegionKind::EXCLUSIVE },
        { "GPU_CX_MISC", GPU_CX_MISC_BASE, GPU_CX_MISC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "GMU_PDC", GMU_PDC_BASE, GMU_PDC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },

        { "APPS_SMMU", APPS_SMMU_BASE, APPS_SMMU_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "APPS_SMMU_TCU", APPS_SMMU_TCU_BASE, APPS_SMMU_TCU_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "KGSL_SMMU", KGSL_SMMU_BASE, KGSL_SMMU_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "KGSL_SMMU_IMPL", KGSL_SMMU_IMPL_BASE, KGSL_SMMU_IMPL_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "KGSL_QTB", KGSL_QTB_BASE, KGSL_QTB_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "KGSL_QTB_DEBUG", KGSL_QTB_DEBUG_BASE, KGSL_QTB_DEBUG_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },

        { "IPA", IPA_BASE, IPA_SIZE, IPA_IRQ, RegionKind::EXCLUSIVE },
        { "PCIE0_PARF", PCIE0_PARF_BASE, PCIE0_PARF_SIZE, PCIE0_PARF_IRQ, RegionKind::EXCLUSIVE },
        { "PCIE0_PHY", PCIE0_PHY_BASE, PCIE0_PHY_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "PCIE0_ELBI", PCIE0_ELBI_BASE, PCIE0_ELBI_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "PCIE0_DBI", PCIE0_DBI_BASE, PCIE0_DBI_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "PCIE0_IATU", PCIE0_IATU_BASE, PCIE0_IATU_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "PCIE0_CONF", PCIE0_CONF_BASE, PCIE0_CONF_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },

        { "USB_DWC3", USB_DWC3_BASE, USB_DWC3_SIZE, USB_DWC3_IRQ, RegionKind::EXCLUSIVE },
        { "USB_EHCI", USB_EHCI_BASE, USB_EHCI_SIZE, USB_EHCI_IRQ, RegionKind::EXCLUSIVE },
        { "ADB_PIPE0", ADB_PIPE0_BASE, ADB_PIPE0_SIZE, ADB_PIPE0_IRQ, RegionKind::EXCLUSIVE },
        { "ADB_PIPE1", ADB_PIPE1_BASE, ADB_PIPE1_SIZE, ADB_PIPE1_IRQ, RegionKind::EXCLUSIVE },
        { "EUSB2_EUD_ENABLE", EUSB2_EUD_ENABLE_BASE, EUSB2_EUD_ENABLE_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "EUSB2_PHY", EUSB2_PHY_BASE, EUSB2_PHY_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "EUSB2_EUD_DETECT", EUSB2_EUD_DETECT_BASE, EUSB2_EUD_DETECT_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },

        { "CAM_RSC", CAM_RSC_BASE, CAM_RSC_SIZE, CAM_RSC_IRQ, RegionKind::EXCLUSIVE },
        { "CAM_CPAS_TOP", CAM_CPAS_TOP_BASE, CAM_CPAS_TOP_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "CAM_CAMNOC", CAM_CAMNOC_BASE, CAM_CAMNOC_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },
        { "CAM_RPMH", CAM_RPMH_BASE, CAM_RPMH_SIZE, NO_IRQ, RegionKind::EXCLUSIVE },

    };

    inline constexpr std::size_t IRQ_COUNT = 41;

    inline constexpr IrqAssignment IRQS[IRQ_COUNT] =
    {
        { "I2C_SE9", I2C_SE9_IRQ },
        { "I2C_SE10", I2C_SE10_IRQ },
        { "I2C_SE15", I2C_SE15_IRQ },
        { "HSUART_SE14", HSUART_SE14_IRQ },
        { "I2C_HUB0_ALS", I2C_HUB0_ALS_IRQ },
        { "I2C_HUB2", I2C_HUB2_IRQ },
        { "I2C_HUB3_HAPTICS", I2C_HUB3_HAPTICS_IRQ },
        { "I2C_HUB5", I2C_HUB5_IRQ },
        { "I2C_HUB6_CIRRUS", I2C_HUB6_CIRRUS_IRQ },
        { "I2C_HUB8_CHARGER", I2C_HUB8_CHARGER_IRQ },
        { "I2C_HUB9", I2C_HUB9_IRQ },        { "SPI_SE4_TOUCH", SPI_SE4_TOUCH_IRQ },
        { "I2C_SE6", I2C_SE6_IRQ },
        { "UART0_GENI_SE7", UART0_GENI_SE7_IRQ },
        { "PL011", PL011_IRQ },
        { "UFS", UFS_IRQ },
        { "SPSS", SPSS_IRQ },
        { "APPS_RSC", APPS_RSC_IRQ },
        { "AOSS_QMP", AOSS_QMP_IRQ },
        { "IPCC", IPCC_IRQ },
        { "TSENS0_TM", TSENS0_TM_IRQ },
        { "TSENS1_TM", TSENS1_TM_IRQ },
        { "TSENS2_TM", TSENS2_TM_IRQ },
        { "TLMM", TLMM_IRQ },
        { "SPMI", SPMI_IRQ },
        { "MDSS_TOP", MDSS_TOP_IRQ },
        { "DISP_RSC", DISP_RSC_IRQ },
        { "IRIS3", IRIS3_IRQ },
        { "EVA", EVA_IRQ },
        { "GMU", GMU_IRQ },
        { "IPA", IPA_IRQ },
        { "PCIE0_PARF", PCIE0_PARF_IRQ },
        { "USB_DWC3", USB_DWC3_IRQ },
        { "USB_PWR_EVENT", USB_PWR_EVENT_IRQ },
        { "USB_EHCI", USB_EHCI_IRQ },
        { "ADB_PIPE0", ADB_PIPE0_IRQ },
        { "ADB_PIPE1", ADB_PIPE1_IRQ },
        { "CAM_RSC", CAM_RSC_IRQ },
        { "TSENS0_CRIT", TSENS0_CRIT_IRQ },
        { "TSENS1_CRIT", TSENS1_CRIT_IRQ },
        { "TSENS2_CRIT", TSENS2_CRIT_IRQ },
    };

    inline constexpr std::size_t SUB_PAGE_REGION_COUNT = 56;

    inline constexpr const char* SUB_PAGE_REGIONS[SUB_PAGE_REGION_COUNT] =
    {
        "GCC",
        "GDSC_GCC_USB30_PRIM",
        "GDSC_GCC_USB3_PHY",
        "GDSC_GCC_PCIE_0",
        "GDSC_GCC_PCIE_0_PHY",
        "GDSC_GCC_UFS_PHY",
        "GDSC_GCC_PCIE_1",
        "GDSC_GCC_PCIE_1_PHY",
        "GDSC_GCC_UFS_MEM_PHY",
        "GDSC_CAM_CC_CAMSS_TOP",
        "GDSC_CAM_CC_BPS",
        "GDSC_CAM_CC_IPE_0",
        "GDSC_CAM_CC_SBI",
        "GDSC_CAM_CC_IFE_0",
        "GDSC_CAM_CC_IFE_1",
        "GDSC_CAM_CC_IFE_2",
        "GDSC_CAM_CC_SFE_0",
        "GDSC_CAM_CC_SFE_1",
        "GDSC_CAM_CC_TITAN_TOP",
        "GDSC_VIDEO_CC_MVS0C",
        "GDSC_VIDEO_CC_MVS1C",
        "GDSC_VIDEO_CC_MVS0",
        "GDSC_VIDEO_CC_MVS1",
        "GDSC_DISP_CC_MDSS_CORE",
        "GDSC_DISP_CC_MDSS_CORE_INT2",
        "CNOC_MAIN",
        "CONFIG_NOC",
        "SYSTEM_NOC",
        "PCIE_NOC",
        "AGGRE1_NOC",
        "AGGRE2_NOC",
        "MMSS_NOC",
        "LPASS_LPIAON_NOC",
        "LPASS_LPICX_NOC",
        "LPASS_AG_NOC",
        "GEM_NOC",
        "NSP_NOC",
        "LLCC_PMU",
        "BWMON_LLCC",
        "SPSS_FUSE",
        "TZ_LOG",
        "RIMPS",
        "PDC_SPI_CONFIG",
        "L3_DCVS_TBL",
        "SLEEP_STATS",
        "TCSR_USB_DYN",
        "TCSR_SOC_HW_VERSION",
        "DSI_PHY0",
        "DSI_PHY1",
        "VBIF",
        "APPS_SMMU_TCU",
        "EUSB2_EUD_ENABLE",
        "EUSB2_PHY",
        "EUSB2_EUD_DETECT",
        "CAM_CAMNOC",
        "CAM_RPMH",
    };
}
