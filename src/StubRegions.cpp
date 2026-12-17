#include "StubRegions.hpp"

#include "BootChain.hpp"
#include "Mmio.hpp"
#include "SocMap.hpp"

#include <array>
#include <cstdlib>
#include <cstring>

static constexpr Types::U32 GDSC_PWR_ON = 1u << 31;
static constexpr Types::U32 GDSC_POWER_UP_COMPLETE = 1u << 16;
static constexpr Types::U32 GDSC_POWER_DOWN_COMPLETE = 1u << 15;
static constexpr Types::U32 GDSC_SW_COLLAPSE = 1u << 0;

static constexpr Types::U64 TCSR_USB_DYN_VALUE = 0xFULL;
static constexpr Types::U64 TCSR_SOC_HW_VERSION_VALUE = 0xA0030200ULL;

static constexpr Types::U64 LLCC_COMMON_STATUS0_OFFSET = 0x3400CULL;
static constexpr Types::U32 LLCC_COMMON_STATUS0_VALUE = 0x40000000u;

static constexpr Types::U32 CAM_CPAS_CAMERA_VERSION_780 = 0x00070800u;
static constexpr Types::U32 CAM_CPAS_VERSION_100 = 0x10000000u;
static constexpr Types::U32 CAM_CPAS_CAPABILITY_ICP_BPS_IPE = 0x00000C01u;
static constexpr Types::U32 CAM_CPAS_QCHANNEL_ACCEPTED = 0x00000001u;

static constexpr Types::U64 QCE_OFFSET_BIAS = SocMap::QCE_EFFECTIVE_BASE - SocMap::QCE_BASE;

enum class OverrideKind : Types::U8
{
    Fixed,
    Or,
    AndNot,
    DefaultIfZero,
};

enum class OverlayKind : Types::U8
{
    Gdsc,
    FixedValue,
};

struct SeedEntry
{
    Types::U64 offset;
    Types::U32 value;
};

struct OverrideEntry
{
    Types::U64 offset;
    OverrideKind kind;
    Types::U64 operand;
};

struct FixedEntry
{
    Types::U64 offset;
    Types::U64 value;
};

struct StorageSpec
{
    const char* name;
    Types::GuestPhys base;
    Types::U64 size;
    const SeedEntry* seeds;
    Types::U32 seedCount;
    const OverrideEntry* overrides;
    Types::U32 overrideCount;
};

struct FixedSpec
{
    const char* name;
    Types::GuestPhys base;
    Types::U64 size;
    const FixedEntry* entries;
    Types::U32 entryCount;
    Types::U64 defaultValue;
};

struct OverlaySpec
{
    const char* name;
    Types::GuestPhys base;
    Types::U64 size;
    OverlayKind kind;
    Types::U64 fixedValue;
};

struct StorageBlock
{
    Types::U8* bytes;
    Types::U64 size;
    const OverrideEntry* overrides;
    Types::U32 overrideCount;
};

struct FixedBlock
{
    const FixedEntry* entries;
    Types::U32 entryCount;
    Types::U64 defaultValue;
};

struct GdscBlock
{
    Types::U32 reg;
    bool collapsed;
};

static constexpr Types::U32 LLCC_BANK_COUNT = 4;
static constexpr Types::U64 LLCC_BANK_STRIDE = 0x200000ULL;
static constexpr Types::U64 LLCC_LCP_STATUS_OFFSET = 0xB0050ULL;
static constexpr Types::U64 LLCC_LCP_REGION_STRIDE = 0x1000ULL;
static constexpr Types::U32 LLCC_LCP_REGION_COUNT = 16;
static constexpr Types::U32 LLCC_LCP_STATUS_IDLE = 0x3Fu;
static constexpr Types::U32 LLCC_BASE_SEED_COUNT = 1 + LLCC_BANK_COUNT * LLCC_LCP_REGION_COUNT;

static constexpr std::array<SeedEntry, LLCC_BASE_SEED_COUNT> BuildLlccBaseSeeds()
{
    std::array<SeedEntry, LLCC_BASE_SEED_COUNT> seeds{};
    seeds[0] = { LLCC_COMMON_STATUS0_OFFSET, LLCC_COMMON_STATUS0_VALUE };

    for (Types::U32 bank = 0; bank < LLCC_BANK_COUNT; ++bank)
    {
        for (Types::U32 region = 0; region < LLCC_LCP_REGION_COUNT; ++region)
        {
            const Types::U64 offset = bank * LLCC_BANK_STRIDE + LLCC_LCP_STATUS_OFFSET + region * LLCC_LCP_REGION_STRIDE;
            seeds[1 + bank * LLCC_LCP_REGION_COUNT + region] = { offset, LLCC_LCP_STATUS_IDLE };
        }
    }

    return seeds;
}

static constexpr std::array<SeedEntry, LLCC_BASE_SEED_COUNT> LLCC_BASE_SEEDS = BuildLlccBaseSeeds();

static const SeedEntry CAM_CPAS_TOP_SEEDS[] =
{
    { 0x0ULL, CAM_CPAS_CAMERA_VERSION_780 },
    { 0x4ULL, CAM_CPAS_VERSION_100 },
    { 0x8ULL, CAM_CPAS_CAPABILITY_ICP_BPS_IPE },
    { 0x60ULL, CAM_CPAS_QCHANNEL_ACCEPTED },
};

static const OverrideEntry QTB_OVERRIDES[] =
{
    { 0x418ULL, OverrideKind::Fixed, 1ULL },
    { 0x450ULL, OverrideKind::Fixed, 1ULL },
    { 0x458ULL, OverrideKind::AndNot, 1ULL },
};

static const OverrideEntry QCE_BAM_OVERRIDES[] =
{
    { 0x0000ULL, OverrideKind::Or, 0x2ULL },
    { 0x0004ULL, OverrideKind::DefaultIfZero, 0x1FULL },
    { 0x003CULL, OverrideKind::DefaultIfZero, 16ULL },
    { 0x007CULL, OverrideKind::Or, 1ULL << 27 },
    { 0x080CULL, OverrideKind::Or, 0x8000FFFFULL },
    { 0x1000ULL, OverrideKind::DefaultIfZero, 0x1FULL },
    { 0x1004ULL, OverrideKind::DefaultIfZero, 4ULL << 28 },
    { 0x1008ULL, OverrideKind::DefaultIfZero, 16ULL },
    { 0x300CULL, OverrideKind::Or, 0x8000FFFFULL },
};

static const FixedEntry QCE_ENTRIES[] =
{
    { 0x1A000ULL - QCE_OFFSET_BIAS, (5ULL << 24) | (3ULL << 16) | 1ULL },
    { 0x1A108ULL - QCE_OFFSET_BIAS, 0xA73ULL },
};

static const FixedEntry GPU_RSCC_ENTRIES[] =
{
    { 0x010ULL, 1ULL << 16 },
    { 0x404ULL, 0ULL },
};

static const FixedEntry BOOT_DEBUG_INFO_MODE_ENTRIES[] =
{
    { 0x0ULL, 1ULL },
};

static constexpr Types::GuestPhys IMEM_BASE = 0x146AA000ULL;
static constexpr Types::U64 IMEM_SIZE = SocMap::TZ_LOG_BASE - IMEM_BASE;

static const StorageSpec STORAGE_SPECS[] =
{
    { "IMEM", IMEM_BASE, IMEM_SIZE, nullptr, 0, nullptr, 0 },
    { "CNOC_MAIN", SocMap::CNOC_MAIN_BASE, SocMap::CNOC_MAIN_SIZE, nullptr, 0, nullptr, 0 },
    { "CONFIG_NOC", SocMap::CONFIG_NOC_BASE, SocMap::CONFIG_NOC_SIZE, nullptr, 0, nullptr, 0 },
    { "SYSTEM_NOC", SocMap::SYSTEM_NOC_BASE, SocMap::SYSTEM_NOC_SIZE, nullptr, 0, nullptr, 0 },
    { "PCIE_NOC", SocMap::PCIE_NOC_BASE, SocMap::PCIE_NOC_SIZE, nullptr, 0, nullptr, 0 },
    { "AGGRE1_NOC", SocMap::AGGRE1_NOC_BASE, SocMap::AGGRE1_NOC_SIZE, nullptr, 0, nullptr, 0 },
    { "AGGRE2_NOC", SocMap::AGGRE2_NOC_BASE, SocMap::AGGRE2_NOC_SIZE, nullptr, 0, nullptr, 0 },
    { "MMSS_NOC", SocMap::MMSS_NOC_BASE, SocMap::MMSS_NOC_SIZE, nullptr, 0, nullptr, 0 },
    { "LPASS_LPIAON_NOC", SocMap::LPASS_LPIAON_NOC_BASE, SocMap::LPASS_LPIAON_NOC_SIZE, nullptr, 0, nullptr, 0 },
    { "LPASS_LPICX_NOC", SocMap::LPASS_LPICX_NOC_BASE, SocMap::LPASS_LPICX_NOC_SIZE, nullptr, 0, nullptr, 0 },
    { "LPASS_AG_NOC", SocMap::LPASS_AG_NOC_BASE, SocMap::LPASS_AG_NOC_SIZE, nullptr, 0, nullptr, 0 },
    { "GEM_NOC", SocMap::GEM_NOC_BASE, SocMap::GEM_NOC_SIZE, nullptr, 0, nullptr, 0 },
    { "NSP_NOC", SocMap::NSP_NOC_BASE, SocMap::NSP_NOC_SIZE, nullptr, 0, nullptr, 0 },
    { "BWMON_DDR", SocMap::BWMON_DDR_BASE, SocMap::BWMON_DDR_SIZE, nullptr, 0, nullptr, 0 },
    { "LLCC_PMU", SocMap::LLCC_PMU_BASE, SocMap::LLCC_PMU_SIZE, nullptr, 0, nullptr, 0 },
    { "BWMON_LLCC", SocMap::BWMON_LLCC_BASE, SocMap::BWMON_LLCC_SIZE, nullptr, 0, nullptr, 0 },
    { "LLCC_BASE", SocMap::LLCC_BASE_BASE, SocMap::LLCC_BASE_SIZE, LLCC_BASE_SEEDS.data(), LLCC_BASE_SEED_COUNT, nullptr, 0 },
    { "RIMPS", SocMap::RIMPS_BASE, SocMap::RIMPS_SIZE, nullptr, 0, nullptr, 0 },
    { "PDC_SPI_CONFIG", SocMap::PDC_SPI_CONFIG_BASE, SocMap::PDC_SPI_CONFIG_SIZE, nullptr, 0, nullptr, 0 },
    { "L3_DCVS_TBL", SocMap::L3_DCVS_TBL_BASE, SocMap::L3_DCVS_TBL_SIZE, nullptr, 0, nullptr, 0 },
    { "CAM_CPAS_TOP", SocMap::CAM_CPAS_TOP_BASE, SocMap::CAM_CPAS_TOP_SIZE, CAM_CPAS_TOP_SEEDS, 4, nullptr, 0 },
    { "CAM_CAMNOC", SocMap::CAM_CAMNOC_BASE, SocMap::CAM_CAMNOC_SIZE, nullptr, 0, nullptr, 0 },
    { "CAM_RPMH", SocMap::CAM_RPMH_BASE, SocMap::CAM_RPMH_SIZE, nullptr, 0, nullptr, 0 },
    { "EUSB2_PHY", SocMap::EUSB2_PHY_BASE, SocMap::EUSB2_PHY_SIZE, nullptr, 0, nullptr, 0 },
    { "EUSB2_EUD_ENABLE", SocMap::EUSB2_EUD_ENABLE_BASE, SocMap::EUSB2_EUD_ENABLE_SIZE, nullptr, 0, nullptr, 0 },
    { "EUSB2_EUD_DETECT", SocMap::EUSB2_EUD_DETECT_BASE, SocMap::EUSB2_EUD_DETECT_SIZE, nullptr, 0, nullptr, 0 },
    { "KGSL_QTB", SocMap::KGSL_QTB_BASE, SocMap::KGSL_QTB_SIZE, nullptr, 0, QTB_OVERRIDES, 3 },
    { "KGSL_QTB_DEBUG", SocMap::KGSL_QTB_DEBUG_BASE, SocMap::KGSL_QTB_DEBUG_SIZE, nullptr, 0, QTB_OVERRIDES, 3 },
    { "QCE_BAM", SocMap::QCE_BAM_BASE, SocMap::QCE_BAM_SIZE, nullptr, 0, QCE_BAM_OVERRIDES, 9 },
    { "APSS_SEC_CFG", SocMap::APSS_SEC_CFG_BASE, SocMap::APSS_SEC_CFG_SIZE, nullptr, 0, nullptr, 0 },
    { "VSENSE_SYSTEM", SocMap::VSENSE_SYSTEM_BASE, SocMap::VSENSE_SYSTEM_SIZE, nullptr, 0, nullptr, 0 },
    { "VSENSE_LPASS", SocMap::VSENSE_LPASS_BASE, SocMap::VSENSE_LPASS_SIZE, nullptr, 0, nullptr, 0 },
    { "CPUCP_CONTROL", SocMap::CPUCP_CONTROL_BASE, SocMap::CPUCP_CONTROL_SIZE, nullptr, 0, nullptr, 0 },
};

static const FixedSpec FIXED_SPECS[] =
{
    { "QCE", SocMap::QCE_EFFECTIVE_BASE, SocMap::QCE_EFFECTIVE_SIZE, QCE_ENTRIES, 2, 0ULL },
    { "GPU_RSCC", SocMap::GPU_RSCC_BASE, SocMap::GPU_RSCC_SIZE, GPU_RSCC_ENTRIES, 2, 1ULL },
    { "GPU_CX_DBGC", SocMap::GPU_CX_DBGC_BASE, SocMap::GPU_CX_DBGC_SIZE, nullptr, 0, 0ULL },
    { "GPU_CX_MISC", SocMap::GPU_CX_MISC_BASE, SocMap::GPU_CX_MISC_SIZE, nullptr, 0, 0ULL },
    { "BOOT_DEBUG_INFO_MODE", SocMap::BOOT_DEBUG_INFO_MODE_BASE, SocMap::BOOT_DEBUG_INFO_MODE_SIZE, BOOT_DEBUG_INFO_MODE_ENTRIES, 1,
      0ULL },
};

static const OverlaySpec GDSC_TOP_LEVEL_SPECS[] =
{
    { "GDSC_CAM_CC_CAMSS_TOP", SocMap::GDSC_CAM_CC_CAMSS_TOP_BASE, SocMap::GDSC_CAM_CC_CAMSS_TOP_SIZE, OverlayKind::Gdsc, 0ULL },
    { "GDSC_VIDEO_CC_MVS0C", SocMap::GDSC_VIDEO_CC_MVS0C_BASE, SocMap::GDSC_VIDEO_CC_MVS0C_SIZE, OverlayKind::Gdsc, 0ULL },
    { "GDSC_VIDEO_CC_MVS1C", SocMap::GDSC_VIDEO_CC_MVS1C_BASE, SocMap::GDSC_VIDEO_CC_MVS1C_SIZE, OverlayKind::Gdsc, 0ULL },
    { "GDSC_VIDEO_CC_MVS0", SocMap::GDSC_VIDEO_CC_MVS0_BASE, SocMap::GDSC_VIDEO_CC_MVS0_SIZE, OverlayKind::Gdsc, 0ULL },
    { "GDSC_VIDEO_CC_MVS1", SocMap::GDSC_VIDEO_CC_MVS1_BASE, SocMap::GDSC_VIDEO_CC_MVS1_SIZE, OverlayKind::Gdsc, 0ULL },
};

static const OverlaySpec OVERLAY_SPECS[] =
{
    { "GDSC_GCC_USB30_PRIM", SocMap::GDSC_GCC_USB30_PRIM_BASE, SocMap::GDSC_GCC_USB30_PRIM_SIZE, OverlayKind::Gdsc, 0ULL },
    { "GDSC_GCC_USB3_PHY", SocMap::GDSC_GCC_USB3_PHY_BASE, SocMap::GDSC_GCC_USB3_PHY_SIZE, OverlayKind::Gdsc, 0ULL },
    { "GDSC_GCC_PCIE_0", SocMap::GDSC_GCC_PCIE_0_BASE, SocMap::GDSC_GCC_PCIE_0_SIZE, OverlayKind::Gdsc, 0ULL },
    { "GDSC_GCC_PCIE_0_PHY", SocMap::GDSC_GCC_PCIE_0_PHY_BASE, SocMap::GDSC_GCC_PCIE_0_PHY_SIZE, OverlayKind::Gdsc, 0ULL },
    { "GDSC_GCC_UFS_PHY", SocMap::GDSC_GCC_UFS_PHY_BASE, SocMap::GDSC_GCC_UFS_PHY_SIZE, OverlayKind::Gdsc, 0ULL },
    { "GDSC_GCC_PCIE_1", SocMap::GDSC_GCC_PCIE_1_BASE, SocMap::GDSC_GCC_PCIE_1_SIZE, OverlayKind::Gdsc, 0ULL },
    { "GDSC_GCC_PCIE_1_PHY", SocMap::GDSC_GCC_PCIE_1_PHY_BASE, SocMap::GDSC_GCC_PCIE_1_PHY_SIZE, OverlayKind::Gdsc, 0ULL },
    { "GDSC_GCC_UFS_MEM_PHY", SocMap::GDSC_GCC_UFS_MEM_PHY_BASE, SocMap::GDSC_GCC_UFS_MEM_PHY_SIZE, OverlayKind::Gdsc, 0ULL },
    { "GDSC_CAM_CC_BPS", SocMap::GDSC_CAM_CC_BPS_BASE, SocMap::GDSC_CAM_CC_BPS_SIZE, OverlayKind::Gdsc, 0ULL },
    { "GDSC_CAM_CC_IPE_0", SocMap::GDSC_CAM_CC_IPE_0_BASE, SocMap::GDSC_CAM_CC_IPE_0_SIZE, OverlayKind::Gdsc, 0ULL },
    { "GDSC_CAM_CC_SBI", SocMap::GDSC_CAM_CC_SBI_BASE, SocMap::GDSC_CAM_CC_SBI_SIZE, OverlayKind::Gdsc, 0ULL },
    { "GDSC_CAM_CC_IFE_0", SocMap::GDSC_CAM_CC_IFE_0_BASE, SocMap::GDSC_CAM_CC_IFE_0_SIZE, OverlayKind::Gdsc, 0ULL },
    { "GDSC_CAM_CC_IFE_1", SocMap::GDSC_CAM_CC_IFE_1_BASE, SocMap::GDSC_CAM_CC_IFE_1_SIZE, OverlayKind::Gdsc, 0ULL },
    { "GDSC_CAM_CC_IFE_2", SocMap::GDSC_CAM_CC_IFE_2_BASE, SocMap::GDSC_CAM_CC_IFE_2_SIZE, OverlayKind::Gdsc, 0ULL },
    { "GDSC_CAM_CC_SFE_0", SocMap::GDSC_CAM_CC_SFE_0_BASE, SocMap::GDSC_CAM_CC_SFE_0_SIZE, OverlayKind::Gdsc, 0ULL },
    { "GDSC_CAM_CC_SFE_1", SocMap::GDSC_CAM_CC_SFE_1_BASE, SocMap::GDSC_CAM_CC_SFE_1_SIZE, OverlayKind::Gdsc, 0ULL },
    { "GDSC_CAM_CC_TITAN_TOP", SocMap::GDSC_CAM_CC_TITAN_TOP_BASE, SocMap::GDSC_CAM_CC_TITAN_TOP_SIZE, OverlayKind::Gdsc, 0ULL },
    { "GDSC_DISP_CC_MDSS_CORE", SocMap::GDSC_DISP_CC_MDSS_CORE_BASE, SocMap::GDSC_DISP_CC_MDSS_CORE_SIZE, OverlayKind::Gdsc, 0ULL },
    { "GDSC_DISP_CC_MDSS_CORE_INT2", SocMap::GDSC_DISP_CC_MDSS_CORE_INT2_BASE, SocMap::GDSC_DISP_CC_MDSS_CORE_INT2_SIZE,
      OverlayKind::Gdsc, 0ULL },
    { "TCSR_USB_DYN", SocMap::TCSR_USB_DYN_BASE, SocMap::TCSR_USB_DYN_SIZE, OverlayKind::FixedValue, TCSR_USB_DYN_VALUE },
    { "TCSR_SOC_HW_VERSION", SocMap::TCSR_SOC_HW_VERSION_BASE, SocMap::TCSR_SOC_HW_VERSION_SIZE, OverlayKind::FixedValue,
      TCSR_SOC_HW_VERSION_VALUE },
};

static constexpr Types::U32 STORAGE_COUNT = static_cast<Types::U32>(sizeof(STORAGE_SPECS) / sizeof(STORAGE_SPECS[0]));
static constexpr Types::U32 FIXED_COUNT = static_cast<Types::U32>(sizeof(FIXED_SPECS) / sizeof(FIXED_SPECS[0]));
static constexpr Types::U32 OVERLAY_COUNT = static_cast<Types::U32>(sizeof(OVERLAY_SPECS) / sizeof(OVERLAY_SPECS[0]));
static constexpr Types::U32 GDSC_TOP_LEVEL_COUNT = static_cast<Types::U32>(sizeof(GDSC_TOP_LEVEL_SPECS) / sizeof(GDSC_TOP_LEVEL_SPECS[0]));
static constexpr Types::U32 SKIPPED_COUNT = 0u;
static constexpr Types::U32 TOTAL_REGION_COUNT = STORAGE_COUNT + FIXED_COUNT + GDSC_TOP_LEVEL_COUNT;

static StorageBlock storageBlocks[STORAGE_COUNT];
static FixedBlock fixedBlocks[FIXED_COUNT];
static GdscBlock overlayGdscBlocks[OVERLAY_COUNT];
static GdscBlock topLevelGdscBlocks[GDSC_TOP_LEVEL_COUNT];
static bool registered;

static Types::U64 AccessWidth(Types::AccessSize size)
{
    const Types::U64 width = static_cast<Types::U64>(size);

    return width > 8ULL ? 8ULL : width;
}

static Types::U64 MaskToWidth(Types::U64 value, Types::U64 width)
{
    if (width >= 8ULL) return value;

    return value & ((1ULL << (width * 8ULL)) - 1ULL);
}

static Types::U64 ApplyOverrides(const StorageBlock* block, Types::U64 offset, Types::U64 value)
{
    for (Types::U32 index = 0; index < block->overrideCount; ++index)
    {
        const OverrideEntry& entry = block->overrides[index];
        if (entry.offset != offset) continue;

        if (entry.kind == OverrideKind::Fixed) return entry.operand;
        if (entry.kind == OverrideKind::Or) return value | entry.operand;
        if (entry.kind == OverrideKind::AndNot) return value & ~entry.operand;

        return value != 0ULL ? value : entry.operand;
    }

    return value;
}

static Types::U64 StorageRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    StorageBlock* block = static_cast<StorageBlock*>(context);
    const Types::U64 width = AccessWidth(size);

    if (offset >= block->size || width > block->size - offset)
    {
        status = Types::Status::Unmapped;
        return 0;
    }

    Types::U64 value = 0;
    for (Types::U64 index = 0; index < width; ++index)
    {
        value |= static_cast<Types::U64>(block->bytes[offset + index]) << (index * 8ULL);
    }

    status = Types::Status::Ok;

    return MaskToWidth(ApplyOverrides(block, offset, value), width);
}

static void StorageWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    StorageBlock* block = static_cast<StorageBlock*>(context);
    const Types::U64 width = AccessWidth(size);

    if (offset >= block->size || width > block->size - offset)
    {
        status = Types::Status::Unmapped;
        return;
    }

    for (Types::U64 index = 0; index < width; ++index)
    {
        block->bytes[offset + index] = static_cast<Types::U8>((value >> (index * 8ULL)) & 0xFFULL);
    }

    status = Types::Status::Ok;
}

static Types::U64 FixedRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    const FixedBlock* block = static_cast<const FixedBlock*>(context);
    Types::U64 value = block->defaultValue;

    for (Types::U32 index = 0; index < block->entryCount; ++index)
    {
        if (block->entries[index].offset != offset) continue;

        value = block->entries[index].value;
        break;
    }

    status = Types::Status::Ok;

    return MaskToWidth(value, AccessWidth(size));
}

static void IgnoreWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;
}

static Types::U64 GdscBlockRead(GdscBlock* block, Types::U64 offset)
{
    if (offset == 0x0ULL)
    {
        return block->collapsed ? (block->reg & ~GDSC_PWR_ON) : (block->reg | GDSC_PWR_ON);
    }

    if (offset == 0x4ULL)
    {
        return block->collapsed ? GDSC_POWER_DOWN_COMPLETE : GDSC_POWER_UP_COMPLETE;
    }

    return 0ULL;
}

static void GdscBlockWrite(GdscBlock* block, Types::U64 offset, Types::U64 value)
{
    if (offset == 0x0ULL)
    {
        block->collapsed = (value & GDSC_SW_COLLAPSE) != 0ULL;
        block->reg = block->collapsed ? (static_cast<Types::U32>(value) & ~GDSC_PWR_ON)
                                      : (static_cast<Types::U32>(value) | GDSC_PWR_ON);
        return;
    }

    if (offset == 0x4ULL)
    {
        block->reg = static_cast<Types::U32>(value);
    }
}

static Types::U64 GdscRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;

    return MaskToWidth(GdscBlockRead(static_cast<GdscBlock*>(context), offset), AccessWidth(size));
}

static void GdscWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;
    GdscBlockWrite(static_cast<GdscBlock*>(context), offset, value);
}

static bool Contains(Types::GuestPhys base, Types::U64 size, Types::GuestPhys address)
{
    return address >= base && address - base < size;
}

static Types::U32 FindOverlay(Types::GuestPhys address)
{
    for (Types::U32 index = 0; index < OVERLAY_COUNT; ++index)
    {
        if (Contains(OVERLAY_SPECS[index].base, OVERLAY_SPECS[index].size, address)) return index;
    }

    return OVERLAY_COUNT;
}

static void ReleaseStorage()
{
    for (Types::U32 index = 0; index < STORAGE_COUNT; ++index)
    {
        if (!storageBlocks[index].bytes) continue;

        std::free(storageBlocks[index].bytes);
        storageBlocks[index].bytes = nullptr;
        storageBlocks[index].size = 0;
    }
}

Types::Status StubRegions::Initialise()
{
    ReleaseStorage();
    std::memset(storageBlocks, 0, sizeof(storageBlocks));
    std::memset(fixedBlocks, 0, sizeof(fixedBlocks));

    for (Types::U32 index = 0; index < OVERLAY_COUNT; ++index)
    {
        overlayGdscBlocks[index].reg = GDSC_PWR_ON;
        overlayGdscBlocks[index].collapsed = false;
    }

    for (Types::U32 index = 0; index < GDSC_TOP_LEVEL_COUNT; ++index)
    {
        topLevelGdscBlocks[index].reg = GDSC_PWR_ON;
        topLevelGdscBlocks[index].collapsed = false;
    }

    registered = false;

    return Types::Status::Ok;
}

void StubRegions::Shutdown()
{
    ReleaseStorage();
    registered = false;
}

Types::Status StubRegions::RegisterAll()
{
    if (registered) return Types::Status::Ok;

    const Types::Status fallbackStatus = Mmio::SetFallback(StubRegions::CatchAllRead, StubRegions::CatchAllWrite);
    if (!Types::IsOk(fallbackStatus)) return fallbackStatus;

    for (Types::U32 index = 0; index < STORAGE_COUNT; ++index)
    {
        const StorageSpec& spec = STORAGE_SPECS[index];
        StorageBlock& block = storageBlocks[index];

        if (!block.bytes)
        {
            block.bytes = static_cast<Types::U8*>(std::calloc(static_cast<std::size_t>(spec.size), 1));
            if (!block.bytes) return Types::Status::OutOfMemory;
        }

        block.size = spec.size;
        block.overrides = spec.overrides;
        block.overrideCount = spec.overrideCount;

        for (Types::U32 seed = 0; seed < spec.seedCount; ++seed)
        {
            const SeedEntry& entry = spec.seeds[seed];
            if (entry.offset + 4ULL > block.size) continue;

            for (Types::U64 byte = 0; byte < 4ULL; ++byte)
            {
                block.bytes[entry.offset + byte] = static_cast<Types::U8>((entry.value >> (byte * 8ULL)) & 0xFFu);
            }
        }

        Mmio::Region region;
        region.base = spec.base;
        region.size = spec.size;
        region.read = StorageRead;
        region.write = StorageWrite;
        region.context = &block;
        region.name = spec.name;

        const Types::Status status = Mmio::Register(region);
        if (!Types::IsOk(status)) return status;
    }

    for (Types::U32 index = 0; index < FIXED_COUNT; ++index)
    {
        const FixedSpec& spec = FIXED_SPECS[index];
        FixedBlock& block = fixedBlocks[index];

        block.entries = spec.entries;
        block.entryCount = spec.entryCount;
        block.defaultValue = spec.defaultValue;

        Mmio::Region region;
        region.base = spec.base;
        region.size = spec.size;
        region.read = FixedRead;
        region.write = IgnoreWrite;
        region.context = &block;
        region.name = spec.name;

        const Types::Status status = Mmio::Register(region);
        if (!Types::IsOk(status)) return status;
    }

    for (Types::U32 index = 0; index < GDSC_TOP_LEVEL_COUNT; ++index)
    {
        const OverlaySpec& spec = GDSC_TOP_LEVEL_SPECS[index];

        Mmio::Region region;
        region.base = spec.base;
        region.size = spec.size;
        region.read = GdscRead;
        region.write = GdscWrite;
        region.context = &topLevelGdscBlocks[index];
        region.name = spec.name;

        const Types::Status status = Mmio::Register(region);
        if (!Types::IsOk(status)) return status;
    }

    registered = true;

    return Types::Status::Ok;
}

StubRegions::Summary StubRegions::Describe()
{
    StubRegions::Summary summary;
    summary.regions = registered ? TOTAL_REGION_COUNT : 0u;
    summary.overlays = OVERLAY_COUNT;
    summary.skipped = SKIPPED_COUNT;

    return summary;
}

Types::U32 StubRegions::RegionCount()
{
    return TOTAL_REGION_COUNT;
}

Types::U32 StubRegions::OverlayCount()
{
    return OVERLAY_COUNT;
}

Types::U32 StubRegions::SkippedCount()
{
    return SKIPPED_COUNT;
}

const char* StubRegions::RegionName(Types::U32 index)
{
    if (index < STORAGE_COUNT) return STORAGE_SPECS[index].name;
    if (index < STORAGE_COUNT + FIXED_COUNT) return FIXED_SPECS[index - STORAGE_COUNT].name;
    if (index < TOTAL_REGION_COUNT) return GDSC_TOP_LEVEL_SPECS[index - STORAGE_COUNT - FIXED_COUNT].name;

    return nullptr;
}

const char* StubRegions::OverlayName(Types::U32 index)
{
    if (index >= OVERLAY_COUNT) return nullptr;

    return OVERLAY_SPECS[index].name;
}

const char* StubRegions::SkippedName(Types::U32 index)
{
    return nullptr;
}

bool StubRegions::RegionExtent(Types::U32 index, Types::GuestPhys& base, Types::U64& size)
{
    if (index < STORAGE_COUNT)
    {
        base = STORAGE_SPECS[index].base;
        size = STORAGE_SPECS[index].size;
        return true;
    }

    if (index < STORAGE_COUNT + FIXED_COUNT)
    {
        base = FIXED_SPECS[index - STORAGE_COUNT].base;
        size = FIXED_SPECS[index - STORAGE_COUNT].size;
        return true;
    }

    if (index < TOTAL_REGION_COUNT)
    {
        base = GDSC_TOP_LEVEL_SPECS[index - STORAGE_COUNT - FIXED_COUNT].base;
        size = GDSC_TOP_LEVEL_SPECS[index - STORAGE_COUNT - FIXED_COUNT].size;
        return true;
    }

    return false;
}

bool StubRegions::OverlayExtent(Types::U32 index, Types::GuestPhys& base, Types::U64& size)
{
    if (index >= OVERLAY_COUNT) return false;

    base = OVERLAY_SPECS[index].base;
    size = OVERLAY_SPECS[index].size;

    return true;
}

bool StubRegions::SkippedExtent(Types::U32 index, Types::GuestPhys& base, Types::U64& size)
{
    return false;
}

bool StubRegions::IsOverlayAddress(Types::GuestPhys address)
{
    return FindOverlay(address) != OVERLAY_COUNT;
}

bool StubRegions::OverlayRead(Types::GuestPhys address, Types::AccessSize size, Types::U64& value)
{
    const Types::U32 index = FindOverlay(address);
    if (index == OVERLAY_COUNT) return false;

    const OverlaySpec& spec = OVERLAY_SPECS[index];
    const Types::U64 offset = address - spec.base;

    if (spec.kind == OverlayKind::FixedValue)
    {
        value = MaskToWidth(spec.fixedValue, AccessWidth(size));
        return true;
    }

    value = MaskToWidth(GdscBlockRead(&overlayGdscBlocks[index], offset), AccessWidth(size));

    return true;
}

bool StubRegions::OverlayWrite(Types::GuestPhys address, Types::U64 value, Types::AccessSize size)
{
    const Types::U32 index = FindOverlay(address);
    if (index == OVERLAY_COUNT) return false;

    const OverlaySpec& spec = OVERLAY_SPECS[index];
    if (spec.kind == OverlayKind::FixedValue) return true;

    GdscBlockWrite(&overlayGdscBlocks[index], address - spec.base, value);

    return true;
}

bool StubRegions::IsCatchAllAddress(Types::GuestPhys address)
{
    return Contains(SocMap::NODEV_CATCH_ALL_BASE, SocMap::NODEV_CATCH_ALL_SIZE, address);
}

Types::U64 StubRegions::CatchAllRead(Types::GuestPhys address, Types::AccessSize size)
{
    BootChain::NoteUnmodelled(address, 0, size, false);

    return 0ULL;
}

void StubRegions::CatchAllWrite(Types::GuestPhys address, Types::U64 value, Types::AccessSize size)
{
    BootChain::NoteUnmodelled(address, value, size, true);
}

static void PutSnapshotU64(Types::U8* buffer, Types::U64 offset, Types::U64 value)
{
    for (Types::U64 index = 0; index < 8ULL; ++index)
    {
        buffer[offset + index] = static_cast<Types::U8>((value >> (index * 8ULL)) & 0xFFull);
    }
}

static Types::U64 GetSnapshotU64(const Types::U8* buffer, Types::U64 offset)
{
    Types::U64 value = 0;

    for (Types::U64 index = 0; index < 8ULL; ++index)
    {
        value |= static_cast<Types::U64>(buffer[offset + index]) << (index * 8ULL);
    }

    return value;
}

Types::U64 StubRegions::StateBytes()
{
    Types::U64 total = 8ULL;

    for (Types::U32 index = 0; index < STORAGE_COUNT; ++index)
    {
        total = total + 8ULL + storageBlocks[index].size;
    }

    total = total + static_cast<Types::U64>(OVERLAY_COUNT) * 8ULL;
    total = total + static_cast<Types::U64>(GDSC_TOP_LEVEL_COUNT) * 8ULL;

    return total;
}

bool StubRegions::SaveState(Types::U8* buffer, Types::U64 bytes)
{
    if (!buffer) return false;
    if (bytes != StubRegions::StateBytes()) return false;

    Types::U64 cursor = 0;

    PutSnapshotU64(buffer, cursor, registered ? 1ULL : 0ULL);
    cursor = cursor + 8ULL;

    for (Types::U32 index = 0; index < STORAGE_COUNT; ++index)
    {
        const StorageBlock& block = storageBlocks[index];

        PutSnapshotU64(buffer, cursor, block.size);
        cursor = cursor + 8ULL;

        for (Types::U64 byte = 0; byte < block.size; ++byte) buffer[cursor + byte] = block.bytes[byte];

        cursor = cursor + block.size;
    }

    for (Types::U32 index = 0; index < OVERLAY_COUNT; ++index)
    {
        const Types::U64 packed = static_cast<Types::U64>(overlayGdscBlocks[index].reg) |
                                  (overlayGdscBlocks[index].collapsed ? (Types::U64(1) << 32) : 0ULL);

        PutSnapshotU64(buffer, cursor, packed);
        cursor = cursor + 8ULL;
    }

    for (Types::U32 index = 0; index < GDSC_TOP_LEVEL_COUNT; ++index)
    {
        const Types::U64 packed = static_cast<Types::U64>(topLevelGdscBlocks[index].reg) |
                                  (topLevelGdscBlocks[index].collapsed ? (Types::U64(1) << 32) : 0ULL);

        PutSnapshotU64(buffer, cursor, packed);
        cursor = cursor + 8ULL;
    }

    return cursor == bytes;
}

bool StubRegions::RestoreState(const Types::U8* buffer, Types::U64 bytes)
{
    if (!buffer) return false;
    if (bytes != StubRegions::StateBytes()) return false;

    Types::U64 cursor = 0;

    if ((GetSnapshotU64(buffer, cursor) != 0ULL) != registered) return false;

    cursor = cursor + 8ULL;

    for (Types::U32 index = 0; index < STORAGE_COUNT; ++index)
    {
        StorageBlock& block = storageBlocks[index];

        if (GetSnapshotU64(buffer, cursor) != block.size) return false;

        cursor = cursor + 8ULL;

        for (Types::U64 byte = 0; byte < block.size; ++byte) block.bytes[byte] = buffer[cursor + byte];

        cursor = cursor + block.size;
    }

    for (Types::U32 index = 0; index < OVERLAY_COUNT; ++index)
    {
        const Types::U64 packed = GetSnapshotU64(buffer, cursor);

        overlayGdscBlocks[index].reg = static_cast<Types::U32>(packed & 0xFFFFFFFFull);
        overlayGdscBlocks[index].collapsed = (packed & (Types::U64(1) << 32)) != 0ULL;
        cursor = cursor + 8ULL;
    }

    for (Types::U32 index = 0; index < GDSC_TOP_LEVEL_COUNT; ++index)
    {
        const Types::U64 packed = GetSnapshotU64(buffer, cursor);

        topLevelGdscBlocks[index].reg = static_cast<Types::U32>(packed & 0xFFFFFFFFull);
        topLevelGdscBlocks[index].collapsed = (packed & (Types::U64(1) << 32)) != 0ULL;
        cursor = cursor + 8ULL;
    }

    return cursor == bytes;
}
