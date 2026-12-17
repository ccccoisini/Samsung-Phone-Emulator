#include "ClockController.hpp"

#include "Clock.hpp"
#include "Gic.hpp"
#include "Log.hpp"
#include "Mmio.hpp"
#include "SocMap.hpp"
#include "StubRegions.hpp"

#include <atomic>
#include <cstddef>
#include <vector>

struct GccBranchRow
{
    Types::U32 haltReg;
    Types::U32 enableReg;
    Types::U8 enableBit;
};

struct GccPllRow
{
    Types::U32 modeReg;
    Types::U8 voteBit;
};

enum class Family : Types::U32
{
    Gcc,
    Clkcc,
    Gpucc,
    Rpmh,
    Epss
};

struct EpssDomain
{
    const Types::U32* khz;
    Types::U32 count;
    Types::U32 cores;
    Types::U32 minimumMillivolts;
    Types::U32 maximumMillivolts;
};

static const Types::U32 EPSS_SILVER_KHZ[] =
{
    307200, 441600, 556800, 672000, 787200, 902400, 1017600, 1113600, 1228800, 1344000, 1459200, 1555200, 1670400, 1785600,
    1900800, 2016000
};

static const Types::U32 EPSS_GOLD_KHZ[] =
{
    499200, 614400, 729600, 844800, 960000, 1075200, 1190400, 1286400, 1401600, 1497600, 1612800, 1708800, 1824000, 1920000,
    2035200, 2131200, 2188800, 2246400, 2323200, 2380800, 2438400, 2515200, 2572800, 2630400, 2707200, 2803200
};

static const Types::U32 EPSS_PRIME_KHZ[] =
{
    595200, 729600, 864000, 998400, 1132800, 1248000, 1363200, 1478400, 1593600, 1708800, 1843200, 1977600, 2092800, 2227200,
    2342400, 2476800, 2592000, 2726400, 2841600, 2956800, 3072000, 3187200, 3302400, 3360000
};

static const EpssDomain EPSS_DOMAINS[ClockController::EPSS_DOMAIN_COUNT] =
{
    { EPSS_SILVER_KHZ, sizeof(EPSS_SILVER_KHZ) / sizeof(EPSS_SILVER_KHZ[0]), 3, 568, 852 },
    { EPSS_GOLD_KHZ, sizeof(EPSS_GOLD_KHZ) / sizeof(EPSS_GOLD_KHZ[0]), 4, 568, 956 },
    { EPSS_PRIME_KHZ, sizeof(EPSS_PRIME_KHZ) / sizeof(EPSS_PRIME_KHZ[0]), 1, 600, 1068 }
};

static const GccBranchRow GCC_BRANCHES[] =
{
    { 0x1003c, 0x52000, 12 }, { 0x770e4, 0x770e4, 0 }, { 0x770e4, 0x770e4, 1 }, { 0x3908c, 0x3908c, 0 },
    { 0x38004, 0x52000, 10 }, { 0x26004, 0x26004, 0 }, { 0x26010, 0x26010, 0 }, { 0x2601c, 0x2601c, 0 },
    { 0x26028, 0x26028, 0 }, { 0x10028, 0x52000, 20 }, { 0x39088, 0x39088, 0 }, { 0x10030, 0x52008, 6 },
    { 0x71154, 0x71154, 0 }, { 0x1004c, 0x52000, 19 }, { 0x27004, 0x27004, 0 }, { 0x2700c, 0x2700c, 0 },
    { 0x27018, 0x27018, 0 }, { 0x64000, 0x64000, 0 }, { 0x65000, 0x65000, 0 }, { 0x66000, 0x66000, 0 },
    { 0x71004, 0x71004, 0 }, { 0x71010, 0x71010, 0 }, { 0x71018, 0x71018, 0 }, { 0x6b03c, 0x52008, 3 },
    { 0x6b038, 0x52008, 2 }, { 0x6b02c, 0x52008, 1 }, { 0x6b054, 0x52000, 22 }, { 0x6b048, 0x52008, 4 },
    { 0x6b020, 0x52008, 0 }, { 0x6b01c, 0x52008, 5 }, { 0x8d038, 0x52000, 29 }, { 0x8d034, 0x52000, 28 },
    { 0x8d028, 0x52000, 27 }, { 0x8d044, 0x52000, 24 }, { 0x8d05c, 0x52000, 23 }, { 0x8d050, 0x52000, 30 },
    { 0x8d01c, 0x52000, 26 }, { 0x8d018, 0x52000, 25 }, { 0x3300c, 0x3300c, 0 }, { 0x33004, 0x33004, 0 },
    { 0x33008, 0x33008, 0 }, { 0x26008, 0x26008, 0 }, { 0x2600c, 0x2600c, 0 }, { 0x27008, 0x27008, 0 },
    { 0x71008, 0x71008, 0 }, { 0x6b018, 0x52000, 11 }, { 0x32014, 0x32014, 0 }, { 0x32008, 0x32008, 0 },
    { 0x32010, 0x32010, 0 }, { 0x3200c, 0x3200c, 0 }, { 0x23144, 0x52008, 8 }, { 0x17004, 0x52008, 10 },
    { 0x17020, 0x52008, 11 }, { 0x1703c, 0x52008, 12 }, { 0x17058, 0x52008, 13 }, { 0x17074, 0x52008, 14 },
    { 0x17090, 0x52008, 15 }, { 0x170ac, 0x52008, 16 }, { 0x170c8, 0x52008, 17 }, { 0x170e4, 0x52010, 14 },
    { 0x17100, 0x52010, 15 }, { 0x23140, 0x52008, 7 },  { 0x23294, 0x52008, 18 }, { 0x23284, 0x52008, 19 },
    { 0x18004, 0x52008, 22 }, { 0x1813c, 0x52008, 23 }, { 0x18274, 0x52008, 24 }, { 0x183ac, 0x52008, 25 },
    { 0x184e4, 0x52008, 26 }, { 0x1861c, 0x52008, 27 }, { 0x18754, 0x52008, 28 }, { 0x1888c, 0x52010, 16 },
    { 0x23004, 0x52010, 3 },  { 0x233d4, 0x52010, 0 },  { 0x1e004, 0x52010, 4 },  { 0x1e13c, 0x52010, 5 },
    { 0x1e274, 0x52010, 6 },  { 0x1e3ac, 0x52010, 7 },  { 0x1e4e4, 0x52010, 8 },  { 0x1e61c, 0x52010, 9 },
    { 0x1e754, 0x52010, 10 }, { 0x1e88c, 0x52010, 17 }, { 0x2327c, 0x52008, 20 }, { 0x23280, 0x52008, 21 },
    { 0x233cc, 0x52010, 2 },  { 0x233d0, 0x52010, 1 },  { 0x14010, 0x14010, 0 },  { 0x14004, 0x14004, 0 },
    { 0x16010, 0x16010, 0 },  { 0x16004, 0x16004, 0 },  { 0x77024, 0x77024, 0 },  { 0x77018, 0x77018, 0 },
    { 0x77018, 0x77018, 1 },  { 0x77074, 0x77074, 0 },  { 0x77074, 0x77074, 1 },  { 0x770b0, 0x770b0, 0 },
    { 0x770b0, 0x770b0, 1 },  { 0x7702c, 0x7702c, 0 },  { 0x770cc, 0x770cc, 0 },  { 0x77028, 0x77028, 0 },
    { 0x77068, 0x77068, 0 },  { 0x77068, 0x77068, 1 },  { 0x39018, 0x39018, 0 },  { 0x39028, 0x39028, 0 },
    { 0x39024, 0x39024, 0 },  { 0x39060, 0x39060, 0 },  { 0x39064, 0x39064, 0 },  { 0x39068, 0x39068, 0 },
    { 0x32004, 0x32004, 0 },  { 0x32018, 0x32018, 0 },  { 0x32024, 0x32024, 0 },  { 0x32030, 0x32030, 0 },
};

static const Types::U32 GCC_RCGS[] =
{
    0x14018, 0x16018, 0x17008, 0x17024, 0x17040, 0x1705c, 0x17078, 0x17094,
    0x170b0, 0x170cc, 0x170e8, 0x17104, 0x18010, 0x18148, 0x18280, 0x183b8,
    0x184f0, 0x18628, 0x18760, 0x18898, 0x1e010, 0x1e148, 0x1e280, 0x1e3b8,
    0x1e4f0, 0x1e628, 0x1e760, 0x1e898, 0x33010, 0x3902c, 0x39044, 0x39070,
    0x41018, 0x44028, 0x44154, 0x48158, 0x4b00c, 0x64004, 0x65004, 0x66004,
    0x6b058, 0x6b074, 0x7101c, 0x74058, 0x74184, 0x742b0, 0x743dc, 0x74508,
    0x7602c, 0x7615c, 0x7628c, 0x77030, 0x77080, 0x77098, 0x770b4, 0x82060,
    0x83028, 0x8d060, 0x8d07c, 0x94820,
};

static const GccPllRow GCC_PLLS[] =
{
    { 0x0000, 0 },
    { 0x4000, 4 },
    { 0x7000, 7 },
    { 0x9000, 9 },
};

static const Types::U32 VIDEOCC_PLLS[] = { 0x0, 0x1000 };
static const Types::U32 DISPCC_PLLS[] = { 0x0, 0x1000 };
static const Types::U32 CAMCC_PLLS[] =
{
    0x0, 0x1000, 0x2000, 0x3000, 0x4000, 0x5000, 0x6000,
    0x7000, 0x8000, 0x9000, 0xa000, 0xb000, 0xc000,
};

static const Types::U32 VIDEOCC_BRANCHES[] =
{
    0x8064, 0x8090, 0x80b8, 0x80e0,
};

static const Types::U32 VIDEOCC_RCGS[] =
{
    0x8000, 0x8018, 0x8030, 0x810c, 0x8128,
};

static const Types::U32 DISPCC_BRANCHES[] =
{
    0x8004, 0x8008, 0x800c, 0x8018, 0x8024, 0x8028, 0x802c, 0x8030,
    0x8034, 0x8038, 0x803c, 0x8040, 0x8044, 0x8048, 0x804c, 0x8050,
    0x8054, 0x8058, 0x805c, 0x8060, 0x8064, 0x8068, 0x806c, 0x8070,
    0x8074, 0x8078, 0x807c, 0x8080, 0x8084, 0x8088, 0x808c, 0x8090,
    0x8094, 0x8098, 0x809c, 0x80a0, 0x80a4, 0xa004, 0xa010, 0xa01c,
    0xa020, 0xc004, 0xc008, 0xc00c, 0xe058, 0xe074,
};

static const Types::U32 DISPCC_RCGS[] =
{
    0x80a8, 0x80c0, 0x80d8, 0x80f0, 0x8108, 0x8124, 0x8140, 0x8158,
    0x8170, 0x818c, 0x81a4, 0x81bc, 0x81d4, 0x81ec, 0x8204, 0x8220,
    0x8238, 0x8254, 0x826c, 0x8284, 0x829c, 0x82b4, 0x82d0, 0x82e8,
    0xe03c, 0xe05c,
};

static const Types::U32 CAMCC_BRANCHES[] =
{
    0x10144, 0x10274, 0x103a4, 0x103b0, 0x104f8, 0x10504, 0x10508, 0x1051c,
    0x10520, 0x10524, 0x10540, 0x1054c, 0x10550, 0x11144, 0x11150, 0x11280,
    0x1128c, 0x12144, 0x12150, 0x12280, 0x1228c, 0x123d4, 0x123e0, 0x12510,
    0x1251c, 0x1312c, 0x13138, 0x13268, 0x13274, 0x13278, 0x133c0, 0x133cc,
    0x133d8, 0x13520, 0x1352c, 0x13538, 0x13668, 0x1366c, 0x13670, 0x137a0,
    0x137ac, 0x138f0, 0x138fc, 0x13a2c, 0x13b5c, 0x13c8c, 0x13c90, 0x13c9c,
    0x13dd4, 0x13f0c, 0x13f18, 0x13f1c, 0x14050, 0x14054, 0x1406c, 0x142cc,
    0x142d4, 0x142d8, 0x1512c, 0x1525c, 0x1538c, 0x154bc, 0x155ec, 0x1571c,
    0x1584c, 0x1597c, 0x15aac, 0x15ab0, 0x15ab4, 0x15be4, 0x15be8, 0x15d18,
    0x15d1c, 0x15e4c, 0x15e50, 0x15f80, 0x15f84, 0x160b4, 0x160b8, 0x161e8,
    0x161ec, 0x1631c, 0x16320,
};

static const Types::U32 CAMCC_RCGS[] =
{
    0x10018, 0x10148, 0x10278, 0x103cc, 0x11018, 0x11154, 0x11290, 0x12018,
    0x12154, 0x122a8, 0x123e4, 0x13000, 0x1313c, 0x13294, 0x133f4, 0x1353c,
    0x13674, 0x137c4, 0x13900, 0x13a30, 0x13b60, 0x13ca8, 0x13de0, 0x13f24,
    0x14070, 0x141a0, 0x15000, 0x15130, 0x15260, 0x15390, 0x154c0, 0x155f0,
    0x15720, 0x15850, 0x15980, 0x15ab8, 0x15bec, 0x15d20, 0x15e54, 0x15f88,
    0x160bc, 0x161f0,
};

static const Types::U32 TCSRCC_BRANCHES[] =
{
    0x15100, 0x15104, 0x15108, 0x15110, 0x15114, 0x15118,
};

static const Types::U32 GPUCC_PLLS[] = { 0x0, 0x1000 };
static const Types::U32 AOSSCC_PLLS[] = { 0x0, 0x1000 };
static const Types::U32 AOSSCC_RCGS[] = { 0x8074, 0x8090, 0x8108, 0x8120 };
static const Types::U32 APSSCC_PLLS[] = { 0x0, 0x4000 };

static const Types::U32 GPUCC_BRANCHES[] =
{
    0x7000, 0x9004, 0x9008, 0x900c, 0x90a8, 0x90b0, 0x90bc,
    0x90c0, 0x90c8, 0x911c, 0x9120, 0x9134, 0x913c, 0x9144,
    0x9148, 0x914c, 0x9150, 0x9288, 0x928c, 0x93e8,
};

static const Types::U32 GPUCC_RCGS[] =
{
    0x9318, 0x93ec, 0x9474,
};

struct RpmhCmdState
{
    Types::U32 msgid;
    Types::U32 addr;
    Types::U32 data;
};

struct RpmhTcsState
{
    Types::U32 control;
    Types::U32 cmdEnable;
    Types::U32 cmdWait;
    RpmhCmdState cmds[ClockController::RSC_MAX_CMDS_PER_TCS];
};

struct BlockDescriptor
{
    const char* name;
    Types::GuestPhys base;
    Types::U64 size;
    Family family;
    const Types::U32* branches;
    Types::U32 branchCount;
    const Types::U32* rcgs;
    Types::U32 rcgCount;
    const Types::U32* plls;
    Types::U32 pllCount;
    Types::I32 interruptId;
    Types::U32 drvStride;
    Types::U32 tcsOffset;
};

struct BlockState
{
    const BlockDescriptor* descriptor;
    Irq::Line interruptLine;
    std::vector<Types::U32> regs;
    Types::U32 cxCollapsed;
    Types::U32 gxCollapsed;
    Types::U32 tcsIrqEnable;
    Types::U32 tcsIrqStatus;
    RpmhTcsState tcs[ClockController::RSC_MAX_TCS];
};

template <typename T, std::size_t N>
static constexpr Types::U32 CountOf(const T (&)[N])
{
    return static_cast<Types::U32>(N);
}

static const BlockDescriptor BLOCK_DESCRIPTORS[ClockController::BLOCK_COUNT] =
{
    { "gcc", SocMap::GCC_BASE, SocMap::GCC_SIZE, Family::Gcc,
      nullptr, 0, nullptr, 0, nullptr, 0, SocMap::NO_IRQ, 0, 0 },
    { "tcsrcc", SocMap::TCSRCC_BASE, SocMap::TCSRCC_SIZE, Family::Clkcc,
      TCSRCC_BRANCHES, CountOf(TCSRCC_BRANCHES), nullptr, 0, nullptr, 0, SocMap::NO_IRQ, 0, 0 },
    { "gpucc", SocMap::GPUCC_BASE, SocMap::GPUCC_SIZE, Family::Gpucc,
      GPUCC_BRANCHES, CountOf(GPUCC_BRANCHES), GPUCC_RCGS, CountOf(GPUCC_RCGS),
      GPUCC_PLLS, CountOf(GPUCC_PLLS), SocMap::NO_IRQ, 0, 0 },
    { "videocc", SocMap::VIDEOCC_BASE, SocMap::VIDEOCC_SIZE, Family::Clkcc,
      VIDEOCC_BRANCHES, CountOf(VIDEOCC_BRANCHES), VIDEOCC_RCGS, CountOf(VIDEOCC_RCGS),
      VIDEOCC_PLLS, CountOf(VIDEOCC_PLLS), SocMap::NO_IRQ, 0, 0 },
    { "dispcc", SocMap::DISPCC_BASE, SocMap::DISPCC_SIZE, Family::Clkcc,
      DISPCC_BRANCHES, CountOf(DISPCC_BRANCHES), DISPCC_RCGS, CountOf(DISPCC_RCGS),
      DISPCC_PLLS, CountOf(DISPCC_PLLS), SocMap::NO_IRQ, 0, 0 },
    { "camcc", SocMap::CAMCC_BASE, SocMap::CAMCC_SIZE, Family::Clkcc,
      CAMCC_BRANCHES, CountOf(CAMCC_BRANCHES), CAMCC_RCGS, CountOf(CAMCC_RCGS),
      CAMCC_PLLS, CountOf(CAMCC_PLLS), SocMap::NO_IRQ, 0, 0 },
    { "apps_rsc", SocMap::APPS_RSC_BASE, SocMap::APPS_RSC_SIZE, Family::Rpmh,
      nullptr, 0, nullptr, 0, nullptr, 0, SocMap::APPS_RSC_IRQ,
      ClockController::APPS_RSC_DRV_STRIDE, ClockController::APPS_RSC_TCS_OFFSET },
    { "cam_rsc", SocMap::CAM_RSC_BASE, SocMap::CAM_RSC_SIZE, Family::Rpmh,
      nullptr, 0, nullptr, 0, nullptr, 0, SocMap::CAM_RSC_IRQ,
      ClockController::CAM_RSC_DRV_STRIDE, ClockController::CAM_RSC_TCS_OFFSET },
    { "disp_rsc", SocMap::DISP_RSC_BASE, SocMap::DISP_RSC_SIZE, Family::Rpmh,
      nullptr, 0, nullptr, 0, nullptr, 0, SocMap::DISP_RSC_IRQ,
      ClockController::DISP_RSC_DRV_STRIDE, ClockController::DISP_RSC_TCS_OFFSET },
    { "epss", SocMap::EPSS_BASE, SocMap::EPSS_SIZE, Family::Epss,
      nullptr, 0, nullptr, 0, nullptr, 0, SocMap::NO_IRQ, 0, 0 },
    { "aosscc", SocMap::AOSSCC_BASE, SocMap::AOSSCC_SIZE, Family::Clkcc,
      nullptr, 0, AOSSCC_RCGS, CountOf(AOSSCC_RCGS), AOSSCC_PLLS, CountOf(AOSSCC_PLLS), SocMap::NO_IRQ, 0, 0 },
    { "apsscc", SocMap::APSSCC_BASE, SocMap::APSSCC_SIZE, Family::Clkcc,
      nullptr, 0, nullptr, 0, APSSCC_PLLS, CountOf(APSSCC_PLLS), SocMap::NO_IRQ, 0, 0 },
    { "lpassaoncc", SocMap::LPASSAONCC_BASE, SocMap::LPASSAONCC_SIZE, Family::Clkcc,
      nullptr, 0, nullptr, 0, nullptr, 0, SocMap::NO_IRQ, 0, 0 },
};

struct GdscRow
{
    ClockController::Block block;
    Types::U32 gdscr;
    Types::U32 handshakeReg;
    Types::U32 handshakeMask;
};

static const GdscRow GDSC_ROWS[] =
{
    { ClockController::Block::Lpassaoncc, 0x0, 0xB8, 0x1 },
};

static BlockState blocks[ClockController::BLOCK_COUNT];
static ClockController::Config activeConfig{ true };
static bool initialised = false;
static bool mmioRegistered = false;
static std::atomic<bool> stateGuard{ false };

static void AcquireGuard()
{
    while (stateGuard.exchange(true, std::memory_order_acquire))
    {
        while (stateGuard.load(std::memory_order_relaxed))
        {
        }
    }
}

static void ReleaseGuard()
{
    stateGuard.store(false, std::memory_order_release);
}

static bool IsValidBlock(ClockController::Block block)
{
    return static_cast<Types::U32>(block) < ClockController::BLOCK_COUNT;
}

static bool InTable(const Types::U32* table, Types::U32 count, Types::U64 offset)
{
    if (!table) return false;

    for (Types::U32 index = 0; index < count; ++index)
    {
        if (table[index] == offset) return true;
    }

    return false;
}

static Types::U32 StoredWord(const BlockState& block, Types::U64 offset)
{
    const Types::U64 index = offset / 4;
    if (index >= block.regs.size()) return 0;

    return block.regs[static_cast<std::size_t>(index)];
}

static void StoreWord(BlockState& block, Types::U64 offset, Types::U32 value)
{
    const Types::U64 index = offset / 4;
    if (index >= block.regs.size()) return;

    block.regs[static_cast<std::size_t>(index)] = value;
}

static void SeedEpss(BlockState& block)
{
    for (Types::U32 domain = 0; domain < ClockController::EPSS_DOMAIN_COUNT; ++domain)
    {
        const EpssDomain& table = EPSS_DOMAINS[domain];
        const Types::U64 base = domain * ClockController::EPSS_DOMAIN_STRIDE;

        StoreWord(block, base + ClockController::EPSS_REG_ENABLE, 1u);

        for (Types::U32 row = 0; row < ClockController::EPSS_LUT_ROWS; ++row)
        {
            const Types::U32 entry = row < table.count ? row : table.count - 1;
            const Types::U32 lValue = table.khz[entry] / ClockController::EPSS_XO_KHZ;
            const Types::U32 span = table.maximumMillivolts - table.minimumMillivolts;
            const Types::U32 millivolts = table.minimumMillivolts + span * entry / (table.count - 1);

            StoreWord(block, base + ClockController::EPSS_REG_FREQ_LUT + row * 4ull,
                      ClockController::EPSS_LUT_SOURCE_PLL | (table.cores << ClockController::EPSS_LUT_CORE_SHIFT) | lValue);
            StoreWord(block, base + ClockController::EPSS_REG_VOLT_LUT + row * 4ull, millivolts);
        }
    }
}

static Types::U32 EpssCurrentLValue(const BlockState& block, Types::U64 base)
{
    const Types::U32 index = StoredWord(block, base + ClockController::EPSS_REG_PERF_STATE);

    return StoredWord(block, base + ClockController::EPSS_REG_FREQ_LUT + index * 4ull) & ClockController::EPSS_LUT_L_VALUE_MASK;
}

static Types::U32 EpssReadWord(const BlockState& block, Types::U64 offset)
{
    const Types::U64 domain = offset / ClockController::EPSS_DOMAIN_STRIDE;
    const Types::U64 reg = offset % ClockController::EPSS_DOMAIN_STRIDE;
    const Types::U64 base = domain * ClockController::EPSS_DOMAIN_STRIDE;

    if (domain >= ClockController::EPSS_DOMAIN_COUNT) return StoredWord(block, offset);
    if (reg == ClockController::EPSS_REG_DOMAIN_STATE) return EpssCurrentLValue(block, base);

    const Types::U64 cycleEnd = ClockController::EPSS_REG_CYCLE_COUNTER + ClockController::EPSS_CYCLE_COUNTER_SLOTS * 4ull;
    if (reg >= ClockController::EPSS_REG_CYCLE_COUNTER && reg < cycleEnd)
        return static_cast<Types::U32>(Clock::CounterValue() * EpssCurrentLValue(block, base));

    return StoredWord(block, offset);
}

static void EpssWriteWord(BlockState& block, Types::U64 offset, Types::U32 value)
{
    const Types::U64 domain = offset / ClockController::EPSS_DOMAIN_STRIDE;
    const Types::U64 reg = offset % ClockController::EPSS_DOMAIN_STRIDE;

    if (domain >= ClockController::EPSS_DOMAIN_COUNT) return;
    if (reg == ClockController::EPSS_REG_ENABLE) return;
    if (reg >= ClockController::EPSS_REG_FREQ_LUT && reg < ClockController::EPSS_REG_VOLT_LUT + ClockController::EPSS_LUT_ROWS * 4ull) return;

    if (reg == ClockController::EPSS_REG_PERF_STATE)
    {
        const Types::U32 last = EPSS_DOMAINS[domain].count - 1;
        StoreWord(block, offset, value < last ? value : last);
        return;
    }

    StoreWord(block, offset, value);
}

static bool GccBranchStatus(const BlockState& block, Types::U64 offset, bool& enabled)
{
    bool found = false;

    enabled = false;

    for (Types::U32 index = 0; index < CountOf(GCC_BRANCHES); ++index)
    {
        const GccBranchRow& row = GCC_BRANCHES[index];
        if (row.haltReg != offset) continue;

        found = true;

        if (StoredWord(block, row.enableReg) & (1u << row.enableBit)) enabled = true;
    }

    return found;
}

static const GccPllRow* GccFindPll(Types::U64 offset)
{
    for (Types::U32 index = 0; index < CountOf(GCC_PLLS); ++index)
    {
        if (GCC_PLLS[index].modeReg == offset) return &GCC_PLLS[index];
    }

    return nullptr;
}

static Types::U32 GccReadWord(const BlockState& block, Types::U64 offset)
{
    Types::U32 value = StoredWord(block, offset);
    bool enabled = false;

    if (GccBranchStatus(block, offset, enabled))
    {
        if (enabled) value &= ~ClockController::CBCR_CLK_OFF;
        else value |= ClockController::CBCR_CLK_OFF;

        value &= ~ClockController::CBCR_NOC_HANDSHAKE_FSM;

        return value;
    }

    if (InTable(GCC_RCGS, CountOf(GCC_RCGS), offset))
    {
        value &= ~ClockController::RCG_UPDATE;
        value &= ~ClockController::RCG_ROOT_OFF;

        return value;
    }

    const GccPllRow* pll = GccFindPll(offset);
    if (!pll) return value;

    if (value & ClockController::PLL_RESET_N) value |= ClockController::PLL_LOCK_DET;
    else value &= ~ClockController::PLL_LOCK_DET;

    const Types::U32 manualMask = ClockController::PLL_OUTCTRL | ClockController::PLL_BYPASSNL | ClockController::PLL_RESET_N;
    const Types::U32 vote = StoredWord(block, ClockController::GCC_PLL_VOTE_REG);

    if ((value & manualMask) == manualMask || (vote & (1u << pll->voteBit))) value |= ClockController::PLL_ACTIVE_FLAG;
    else value &= ~ClockController::PLL_ACTIVE_FLAG;

    return value;
}

static ClockController::Block BlockOf(const BlockState& block)
{
    return static_cast<ClockController::Block>(block.descriptor - BLOCK_DESCRIPTORS);
}

static bool GdscPowered(const BlockState& block, const GdscRow& row)
{
    return (StoredWord(block, row.gdscr) & ClockController::GDSC_SW_COLLAPSE) == 0;
}

static bool GdscReadWord(const BlockState& block, Types::U64 offset, Types::U32& value)
{
    const ClockController::Block id = BlockOf(block);

    for (Types::U32 index = 0; index < CountOf(GDSC_ROWS); ++index)
    {
        const GdscRow& row = GDSC_ROWS[index];
        if (row.block != id) continue;

        if (offset == row.gdscr)
        {
            value = StoredWord(block, offset) & ~ClockController::GDSC_PWR_ON;
            if (GdscPowered(block, row)) value |= ClockController::GDSC_PWR_ON;
            return true;
        }

        if (row.handshakeMask != 0 && offset == row.handshakeReg)
        {
            value = StoredWord(block, offset) & ~row.handshakeMask;
            if (GdscPowered(block, row)) value |= row.handshakeMask;
            return true;
        }
    }

    return false;
}

static void SeedGdscs(BlockState& block)
{
    if (!block.descriptor) return;

    const ClockController::Block id = BlockOf(block);

    for (Types::U32 index = 0; index < CountOf(GDSC_ROWS); ++index)
    {
        const GdscRow& row = GDSC_ROWS[index];
        if (row.block != id) continue;

        const Types::U64 word = row.gdscr / 4;
        if (word < block.regs.size()) block.regs[static_cast<std::size_t>(word)] = ClockController::GDSC_SW_COLLAPSE;
    }
}

static Types::U32 ClkccReadWord(const BlockState& block, Types::U64 offset)
{
    const BlockDescriptor& descriptor = *block.descriptor;
    Types::U32 value = StoredWord(block, offset);

    Types::U32 gdscValue = 0;
    if (GdscReadWord(block, offset, gdscValue)) return gdscValue;

    if (InTable(descriptor.plls, descriptor.pllCount, offset) && (value & ClockController::PLL_RESET_N))
    {
        value |= ClockController::PLL_LOCK_DET;

        if (value & ClockController::PLL_OUTCTRL) value |= ClockController::PLL_ACTIVE_FLAG;
        if (value & ClockController::PLL_LATCH_INPUT) value |= ClockController::PLL_ACK_LATCH;
    }

    if (InTable(descriptor.rcgs, descriptor.rcgCount, offset))
    {
        value &= ~ClockController::RCG_UPDATE;
        value &= ~ClockController::CBCR_CLK_OFF;

        return value;
    }

    if (!InTable(descriptor.branches, descriptor.branchCount, offset)) return value;

    if (value & ClockController::CBCR_CLK_ENABLE)
    {
        value &= ~ClockController::CBCR_CLK_OFF;
        value &= ~ClockController::CBCR_NOC_FSM_STATUS;

        return value;
    }

    value |= ClockController::CBCR_CLK_OFF;

    return value;
}

static Types::U32 GpuccReadWord(const BlockState& block, Types::U64 offset)
{
    const BlockDescriptor& descriptor = *block.descriptor;
    Types::U32 value = StoredWord(block, offset);

    if (InTable(descriptor.plls, descriptor.pllCount, offset))
    {
        if (value & ClockController::PLL_RESET_N)
        {
            value |= ClockController::PLL_LOCK_DET;

            if (value & ClockController::PLL_OUTCTRL) value |= ClockController::PLL_ACTIVE_FLAG;
            if (value & ClockController::PLL_LATCH_INPUT) value |= ClockController::PLL_ACK_LATCH;
        }

        return value;
    }

    if (offset == ClockController::GPUCC_CX_GDSCR)
    {
        if (block.cxCollapsed) return 0;

        return ClockController::GDSC_PWR_ON | ClockController::GDSC_POWER_UP_COMPLETE;
    }

    if (offset == ClockController::GPUCC_GX_GDSCR)
    {
        if (block.gxCollapsed) return 0;

        return ClockController::GDSC_PWR_ON | ClockController::GDSC_POWER_UP_COMPLETE;
    }

    if (offset == ClockController::GPUCC_CX_CFG_GDSCR)
    {
        if (block.cxCollapsed) return ClockController::GDSC_POWER_DOWN_COMPLETE;

        return ClockController::GDSC_POWER_UP_COMPLETE;
    }

    if (offset == ClockController::GPUCC_GX_CFG_GDSCR)
    {
        if (block.gxCollapsed) return ClockController::GDSC_POWER_DOWN_COMPLETE;

        return ClockController::GDSC_POWER_UP_COMPLETE;
    }

    if (offset == ClockController::GPUCC_CX_GDSC_HW_CTRL)
    {
        if (block.cxCollapsed) return 0;

        return ClockController::GDSC_PWR_ON;
    }

    if (InTable(descriptor.branches, descriptor.branchCount, offset))
    {
        if (value & ClockController::CBCR_CLK_ENABLE) return value & ~ClockController::CBCR_CLK_OFF;

        return value | ClockController::CBCR_CLK_OFF;
    }

    if (InTable(descriptor.rcgs, descriptor.rcgCount, offset)) return value & ~ClockController::RCG_UPDATE;

    return value;
}

static void UpdateRpmhIrq(BlockState& block)
{
    if (block.interruptLine == Irq::INVALID_LINE) return;

    Irq::SetLevel(block.interruptLine, (block.tcsIrqStatus & block.tcsIrqEnable) != 0);
}

static Types::U32 RpmhReadWord(const BlockState& block, Types::U64 offset)
{
    const BlockDescriptor& descriptor = *block.descriptor;
    const Types::U64 localOffset = offset % descriptor.drvStride;

    if (localOffset < descriptor.tcsOffset)
    {
        if (localOffset == ClockController::RSC_DRV_ID) return ClockController::RSC_DRV_ID_VALUE;
        if (localOffset == ClockController::RSC_DRV_SOLVER_CONFIG) return 0;
        if (localOffset == ClockController::RSC_DRV_PRNT_CHLD_CONFIG) return ClockController::RSC_PRNT_CHLD_CONFIG_VALUE;

        return 0;
    }

    const Types::U64 tcsOffset = localOffset - descriptor.tcsOffset;

    if (tcsOffset < ClockController::TCS_REGION_BASE)
    {
        if (tcsOffset == ClockController::TCS_IRQ_ENABLE) return block.tcsIrqEnable;
        if (tcsOffset == ClockController::TCS_IRQ_STATUS) return block.tcsIrqStatus;

        return 0;
    }

    const Types::U64 tcsIndex = tcsOffset / ClockController::TCS_STRIDE;
    const Types::U64 regOffset = tcsOffset % ClockController::TCS_STRIDE;

    if (tcsIndex >= ClockController::RSC_MAX_TCS) return 0;

    const RpmhTcsState& tcs = block.tcs[static_cast<std::size_t>(tcsIndex)];

    if (regOffset == ClockController::TCS_CONTROL) return tcs.control;
    if (regOffset == ClockController::TCS_STATUS) return ClockController::TCS_STATUS_IDLE;
    if (regOffset == ClockController::TCS_CMD_ENABLE) return tcs.cmdEnable;
    if (regOffset == ClockController::TCS_CMD_WAIT_FOR_CMPL) return tcs.cmdWait;
    if (regOffset < ClockController::TCS_CMD_MSGID) return 0;

    const Types::U64 commandBase = regOffset - ClockController::TCS_CMD_MSGID;
    const Types::U64 commandIndex = commandBase / ClockController::TCS_CMD_OFFSET;
    const Types::U64 commandReg = commandBase % ClockController::TCS_CMD_OFFSET;

    if (commandIndex >= ClockController::RSC_MAX_CMDS_PER_TCS) return 0;

    const RpmhCmdState& command = tcs.cmds[static_cast<std::size_t>(commandIndex)];

    if (commandReg == 0) return command.msgid;
    if (commandReg == 4) return command.addr;
    if (commandReg == 8) return command.data;
    if (commandReg == 12) return ClockController::CMD_STATUS_ISSUED | ClockController::CMD_STATUS_COMPL;
    if (commandReg == 16) return command.data;

    return 0;
}

static void RpmhWriteWord(BlockState& block, Types::U64 offset, Types::U32 value)
{
    const BlockDescriptor& descriptor = *block.descriptor;
    const Types::U64 localOffset = offset % descriptor.drvStride;

    if (localOffset < descriptor.tcsOffset) return;

    const Types::U64 tcsOffset = localOffset - descriptor.tcsOffset;

    if (tcsOffset < ClockController::TCS_REGION_BASE)
    {
        if (tcsOffset == ClockController::TCS_IRQ_ENABLE)
        {
            block.tcsIrqEnable = value;
            block.tcsIrqStatus &= block.tcsIrqEnable;
            UpdateRpmhIrq(block);

            return;
        }

        if (tcsOffset == ClockController::TCS_IRQ_CLEAR)
        {
            block.tcsIrqStatus &= ~value;
            UpdateRpmhIrq(block);
        }

        return;
    }

    const Types::U64 tcsIndex = tcsOffset / ClockController::TCS_STRIDE;
    const Types::U64 regOffset = tcsOffset % ClockController::TCS_STRIDE;

    if (tcsIndex >= ClockController::RSC_MAX_TCS) return;

    RpmhTcsState& tcs = block.tcs[static_cast<std::size_t>(tcsIndex)];

    if (regOffset == ClockController::TCS_CONTROL)
    {
        tcs.control = value;

        if (!(value & ClockController::TCS_AMC_MODE_TRIGGER)) return;

        tcs.control = 0;

        if (tcs.cmdEnable == 0)
        {
            LOG_WARN(Log::Category::Device, "%s tcs %llu triggered with no enabled command, no completion raised",
                     descriptor.name, static_cast<unsigned long long>(tcsIndex));

            return;
        }

        if (block.tcsIrqEnable & (1u << tcsIndex)) block.tcsIrqStatus |= (1u << tcsIndex);

        LOG_TRACE(Log::Category::Device, "%s tcs %llu completed cmd_enable 0x%x irq status 0x%x enable 0x%x",
                  descriptor.name, static_cast<unsigned long long>(tcsIndex), tcs.cmdEnable, block.tcsIrqStatus,
                  block.tcsIrqEnable);
        UpdateRpmhIrq(block);

        return;
    }

    if (regOffset == ClockController::TCS_CMD_ENABLE)
    {
        tcs.cmdEnable = value;

        return;
    }

    if (regOffset == ClockController::TCS_CMD_WAIT_FOR_CMPL)
    {
        tcs.cmdWait = value;

        return;
    }

    if (regOffset < ClockController::TCS_CMD_MSGID) return;

    const Types::U64 commandBase = regOffset - ClockController::TCS_CMD_MSGID;
    const Types::U64 commandIndex = commandBase / ClockController::TCS_CMD_OFFSET;
    const Types::U64 commandReg = commandBase % ClockController::TCS_CMD_OFFSET;

    if (commandIndex >= ClockController::RSC_MAX_CMDS_PER_TCS) return;

    RpmhCmdState& command = tcs.cmds[static_cast<std::size_t>(commandIndex)];

    if (commandReg == 0) command.msgid = value;
    else if (commandReg == 4) command.addr = value;
    else if (commandReg == 8) command.data = value;
}

static Types::U32 ReadWord(BlockState& block, Types::U64 offset)
{
    switch (block.descriptor->family)
    {
        case Family::Gcc: return GccReadWord(block, offset);
        case Family::Clkcc: return ClkccReadWord(block, offset);
        case Family::Gpucc: return GpuccReadWord(block, offset);
        case Family::Rpmh: return RpmhReadWord(block, offset);
        case Family::Epss: return EpssReadWord(block, offset);
    }

    return 0;
}

static void WriteWord(BlockState& block, Types::U64 offset, Types::U32 value)
{
    if (block.descriptor->family == Family::Rpmh)
    {
        RpmhWriteWord(block, offset, value);

        return;
    }

    if (block.descriptor->family == Family::Epss)
    {
        EpssWriteWord(block, offset, value);

        return;
    }

    StoreWord(block, offset, value);

    if (block.descriptor->family != Family::Gpucc) return;

    if (offset == ClockController::GPUCC_CX_GDSCR) block.cxCollapsed = (value & ClockController::GDSC_SW_COLLAPSE) ? 1u : 0u;
    else if (offset == ClockController::GPUCC_GX_GDSCR) block.gxCollapsed = (value & ClockController::GDSC_SW_COLLAPSE) ? 1u : 0u;
}

static Types::U32 RawWord(BlockState& block, Types::U64 offset)
{
    if (block.descriptor->family == Family::Rpmh) return RpmhReadWord(block, offset);

    return StoredWord(block, offset);
}

static bool CheckAccess(const BlockState& block, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    const Types::U64 width = static_cast<Types::U64>(size);

    if (width == 0 || width > 8)
    {
        status = Types::Status::Unsupported;

        return false;
    }

    if ((offset & (width - 1)) != 0)
    {
        status = Types::Status::Unaligned;

        return false;
    }

    if (offset > block.descriptor->size || block.descriptor->size - offset < width)
    {
        status = Types::Status::Unmapped;

        return false;
    }

    return true;
}

static Types::U64 ReadAccess(BlockState& block, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    if (!CheckAccess(block, offset, size, status)) return 0;

    const Types::U64 width = static_cast<Types::U64>(size);

    if (width == 8)
    {
        const Types::U64 low = ReadWord(block, offset);
        const Types::U64 high = ReadWord(block, offset + 4);

        return low | (high << 32);
    }

    const Types::U64 wordOffset = offset & ~static_cast<Types::U64>(3);
    const Types::U64 shift = (offset & 3) * 8;
    const Types::U64 word = ReadWord(block, wordOffset);

    if (width == 4) return word;

    const Types::U64 mask = (static_cast<Types::U64>(1) << (width * 8)) - 1;

    return (word >> shift) & mask;
}

static void WriteAccess(BlockState& block, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    if (!CheckAccess(block, offset, size, status)) return;

    const Types::U64 width = static_cast<Types::U64>(size);

    if (width == 8)
    {
        WriteWord(block, offset, static_cast<Types::U32>(value));
        WriteWord(block, offset + 4, static_cast<Types::U32>(value >> 32));

        return;
    }

    const Types::U64 wordOffset = offset & ~static_cast<Types::U64>(3);

    if (width == 4)
    {
        WriteWord(block, wordOffset, static_cast<Types::U32>(value));

        return;
    }

    const Types::U64 shift = (offset & 3) * 8;
    const Types::U64 mask = ((static_cast<Types::U64>(1) << (width * 8)) - 1) << shift;
    const Types::U64 merged = (static_cast<Types::U64>(RawWord(block, wordOffset)) & ~mask) | ((value << shift) & mask);

    WriteWord(block, wordOffset, static_cast<Types::U32>(merged));
}

static Types::U64 MmioRead(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    BlockState* block = static_cast<BlockState*>(context);
    if (!block) return 0;

    Types::U64 overlayValue = 0;
    if (StubRegions::OverlayRead(block->descriptor->base + offset, size, overlayValue))
    {
        status = Types::Status::Ok;

        return overlayValue;
    }

    AcquireGuard();
    const Types::U64 value = ReadAccess(*block, offset, size, status);
    ReleaseGuard();

    return value;
}

static void MmioWrite(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    BlockState* block = static_cast<BlockState*>(context);
    if (!block) return;

    if (StubRegions::OverlayWrite(block->descriptor->base + offset, value, size))
    {
        status = Types::Status::Ok;

        return;
    }

    AcquireGuard();
    WriteAccess(*block, offset, value, size, status);
    ReleaseGuard();
}

static void SeedGccPlls(BlockState& block)
{
    StoreWord(block, ClockController::GCC_GPLL0_BASE + ClockController::LUCID_OLE_L_VAL, ClockController::GCC_GPLL0_L_VALUE);
    StoreWord(block, ClockController::GCC_GPLL0_BASE + ClockController::LUCID_OLE_ALPHA_VAL, ClockController::GCC_GPLL0_ALPHA_VALUE);
    StoreWord(block, ClockController::GCC_GPLL0_BASE + ClockController::LUCID_OLE_USER_CTL, ClockController::GCC_GPLL0_USER_CTL_VALUE);
    StoreWord(block, ClockController::GCC_GPLL4_BASE + ClockController::LUCID_OLE_L_VAL, ClockController::GCC_GPLL4_L_VALUE);
    StoreWord(block, ClockController::GCC_GPLL4_BASE + ClockController::LUCID_OLE_ALPHA_VAL, ClockController::GCC_GPLL4_ALPHA_VALUE);
    StoreWord(block, ClockController::GCC_GPLL9_BASE + ClockController::LUCID_OLE_L_VAL, ClockController::GCC_GPLL9_L_VALUE);
    StoreWord(block, ClockController::GCC_GPLL9_BASE + ClockController::LUCID_OLE_ALPHA_VAL, ClockController::GCC_GPLL9_ALPHA_VALUE);
}

static void ClearBlock(BlockState& block)
{
    for (std::size_t index = 0; index < block.regs.size(); ++index)
    {
        block.regs[index] = 0;
    }

    if (block.descriptor && block.descriptor->family == Family::Epss) SeedEpss(block);
    if (block.descriptor && block.descriptor->family == Family::Gcc) SeedGccPlls(block);

    SeedGdscs(block);

    block.cxCollapsed = 0;
    block.gxCollapsed = 0;
    block.tcsIrqEnable = 0;
    block.tcsIrqStatus = 0;

    for (Types::U32 tcsIndex = 0; tcsIndex < ClockController::RSC_MAX_TCS; ++tcsIndex)
    {
        RpmhTcsState& tcs = block.tcs[tcsIndex];

        tcs.control = 0;
        tcs.cmdEnable = 0;
        tcs.cmdWait = 0;

        for (Types::U32 commandIndex = 0; commandIndex < ClockController::RSC_MAX_CMDS_PER_TCS; ++commandIndex)
        {
            tcs.cmds[commandIndex].msgid = 0;
            tcs.cmds[commandIndex].addr = 0;
            tcs.cmds[commandIndex].data = 0;
        }
    }
}

ClockController::Config ClockController::DefaultConfig()
{
    Config config;
    config.registerMmio = true;

    return config;
}

Types::Status ClockController::Initialise(const ClockController::Config& config)
{
    activeConfig = config;

    AcquireGuard();

    for (Types::U32 index = 0; index < BLOCK_COUNT; ++index)
    {
        BlockState& block = blocks[index];
        const BlockDescriptor& descriptor = BLOCK_DESCRIPTORS[index];

        block.descriptor = &descriptor;

        if (descriptor.family != Family::Rpmh) block.regs.assign(static_cast<std::size_t>(descriptor.size / 4), 0u);
        else block.regs.clear();

        ClearBlock(block);
    }

    ReleaseGuard();

    for (Types::U32 index = 0; index < BLOCK_COUNT; ++index)
    {
        BlockState& block = blocks[index];
        const BlockDescriptor& descriptor = BLOCK_DESCRIPTORS[index];

        if (descriptor.interruptId == SocMap::NO_IRQ) continue;

        const Types::U32 gicId = Gic::SPI_BASE + static_cast<Types::U32>(descriptor.interruptId);

        block.interruptLine = Irq::Allocate(gicId, descriptor.name);
        if (block.interruptLine != Irq::INVALID_LINE) continue;

        LOG_WARN(Log::Category::Device, "clock: %s has no interrupt line available", descriptor.name);
    }

    if (config.registerMmio && !mmioRegistered)
    {
        for (Types::U32 index = 0; index < BLOCK_COUNT; ++index)
        {
            const BlockDescriptor& descriptor = BLOCK_DESCRIPTORS[index];
            Mmio::Region region;

            region.base = descriptor.base;
            region.size = descriptor.size;
            region.read = MmioRead;
            region.write = MmioWrite;
            region.context = &blocks[index];
            region.name = descriptor.name;
            region.concurrent = descriptor.family == Family::Epss;

            const Types::Status status = Mmio::Register(region);
            if (Types::IsOk(status)) continue;

            LOG_ERROR(Log::Category::Device, "clock: %s mmio registration failed (%s)", descriptor.name,
                      Types::StatusName(status));

            return status;
        }

        mmioRegistered = true;
    }

    initialised = true;

    LOG_INFO(Log::Category::Device, "clock: %u controller regions registered", BLOCK_COUNT);

    return Types::Status::Ok;
}

void ClockController::Shutdown()
{
    AcquireGuard();

    for (Types::U32 index = 0; index < BLOCK_COUNT; ++index)
    {
        BlockState& block = blocks[index];

        block.regs.clear();
        block.regs.shrink_to_fit();
        ClearBlock(block);
        block.interruptLine = Irq::INVALID_LINE;
    }

    ReleaseGuard();

    initialised = false;
    mmioRegistered = false;
}

void ClockController::Reset()
{
    AcquireGuard();

    for (Types::U32 index = 0; index < BLOCK_COUNT; ++index)
    {
        ClearBlock(blocks[index]);
    }

    ReleaseGuard();

    for (Types::U32 index = 0; index < BLOCK_COUNT; ++index)
    {
        if (blocks[index].interruptLine == Irq::INVALID_LINE) continue;

        Irq::SetLevel(blocks[index].interruptLine, false);
    }
}

bool ClockController::IsInitialised()
{
    return initialised;
}

const char* ClockController::BlockName(ClockController::Block block)
{
    if (!IsValidBlock(block)) return "";

    return BLOCK_DESCRIPTORS[static_cast<Types::U32>(block)].name;
}

Types::GuestPhys ClockController::BlockBase(ClockController::Block block)
{
    if (!IsValidBlock(block)) return 0;

    return BLOCK_DESCRIPTORS[static_cast<Types::U32>(block)].base;
}

Types::U64 ClockController::BlockSize(ClockController::Block block)
{
    if (!IsValidBlock(block)) return 0;

    return BLOCK_DESCRIPTORS[static_cast<Types::U32>(block)].size;
}

Types::I32 ClockController::BlockInterruptId(ClockController::Block block)
{
    if (!IsValidBlock(block)) return SocMap::NO_IRQ;

    return BLOCK_DESCRIPTORS[static_cast<Types::U32>(block)].interruptId;
}

Irq::Line ClockController::InterruptLine(ClockController::Block block)
{
    if (!IsValidBlock(block)) return Irq::INVALID_LINE;

    return blocks[static_cast<Types::U32>(block)].interruptLine;
}

Types::U64 ClockController::Read(ClockController::Block block, Types::U64 offset, Types::AccessSize size,
                                 Types::Status& status)
{
    if (!IsValidBlock(block))
    {
        status = Types::Status::InvalidArgument;

        return 0;
    }

    return MmioRead(&blocks[static_cast<Types::U32>(block)], offset, size, status);
}

void ClockController::Write(ClockController::Block block, Types::U64 offset, Types::U64 value, Types::AccessSize size,
                            Types::Status& status)
{
    if (!IsValidBlock(block))
    {
        status = Types::Status::InvalidArgument;

        return;
    }

    MmioWrite(&blocks[static_cast<Types::U32>(block)], offset, value, size, status);
}

Types::U32 ClockController::EpssFrequencyKhz(Types::U32 domain)
{
    if (domain >= ClockController::EPSS_DOMAIN_COUNT) return 0;

    AcquireGuard();
    const BlockState& block = blocks[static_cast<Types::U32>(ClockController::Block::Epss)];
    const Types::U32 index = StoredWord(block, domain * ClockController::EPSS_DOMAIN_STRIDE + ClockController::EPSS_REG_PERF_STATE);
    ReleaseGuard();

    const EpssDomain& table = EPSS_DOMAINS[domain];

    return table.khz[index < table.count ? index : table.count - 1];
}

static Types::U64 SnapshotTcsWords()
{
    return static_cast<Types::U64>(ClockController::RSC_MAX_TCS) *
           (3ULL + static_cast<Types::U64>(ClockController::RSC_MAX_CMDS_PER_TCS) * 3ULL);
}

static void PutSnapshotWord(Types::U8* buffer, Types::U64& cursor, Types::U32 value)
{
    buffer[cursor + 0] = static_cast<Types::U8>(value & 0xFFu);
    buffer[cursor + 1] = static_cast<Types::U8>((value >> 8) & 0xFFu);
    buffer[cursor + 2] = static_cast<Types::U8>((value >> 16) & 0xFFu);
    buffer[cursor + 3] = static_cast<Types::U8>((value >> 24) & 0xFFu);
    cursor = cursor + 4ULL;
}

static Types::U32 GetSnapshotWord(const Types::U8* buffer, Types::U64& cursor)
{
    const Types::U32 value = static_cast<Types::U32>(buffer[cursor + 0]) |
                             (static_cast<Types::U32>(buffer[cursor + 1]) << 8) |
                             (static_cast<Types::U32>(buffer[cursor + 2]) << 16) |
                             (static_cast<Types::U32>(buffer[cursor + 3]) << 24);

    cursor = cursor + 4ULL;

    return value;
}

Types::U64 ClockController::StateBytes()
{
    Types::U64 total = 4ULL;

    for (Types::U32 index = 0; index < ClockController::BLOCK_COUNT; ++index)
    {
        total = total + 4ULL;
        total = total + static_cast<Types::U64>(blocks[index].regs.size()) * 4ULL;
        total = total + 4ULL * 4ULL;
        total = total + SnapshotTcsWords() * 4ULL;
    }

    return total;
}

bool ClockController::SaveState(Types::U8* buffer, Types::U64 bytes)
{
    if (!buffer) return false;
    if (bytes != ClockController::StateBytes()) return false;

    Types::U64 cursor = 0;

    AcquireGuard();

    PutSnapshotWord(buffer, cursor, ClockController::BLOCK_COUNT);

    for (Types::U32 index = 0; index < ClockController::BLOCK_COUNT; ++index)
    {
        const BlockState& block = blocks[index];

        PutSnapshotWord(buffer, cursor, static_cast<Types::U32>(block.regs.size()));

        for (std::size_t word = 0; word < block.regs.size(); ++word) PutSnapshotWord(buffer, cursor, block.regs[word]);

        PutSnapshotWord(buffer, cursor, block.cxCollapsed);
        PutSnapshotWord(buffer, cursor, block.gxCollapsed);
        PutSnapshotWord(buffer, cursor, block.tcsIrqEnable);
        PutSnapshotWord(buffer, cursor, block.tcsIrqStatus);

        for (Types::U32 tcs = 0; tcs < ClockController::RSC_MAX_TCS; ++tcs)
        {
            PutSnapshotWord(buffer, cursor, block.tcs[tcs].control);
            PutSnapshotWord(buffer, cursor, block.tcs[tcs].cmdEnable);
            PutSnapshotWord(buffer, cursor, block.tcs[tcs].cmdWait);

            for (Types::U32 cmd = 0; cmd < ClockController::RSC_MAX_CMDS_PER_TCS; ++cmd)
            {
                PutSnapshotWord(buffer, cursor, block.tcs[tcs].cmds[cmd].msgid);
                PutSnapshotWord(buffer, cursor, block.tcs[tcs].cmds[cmd].addr);
                PutSnapshotWord(buffer, cursor, block.tcs[tcs].cmds[cmd].data);
            }
        }
    }

    ReleaseGuard();

    return cursor == bytes;
}

bool ClockController::RestoreState(const Types::U8* buffer, Types::U64 bytes)
{
    if (!buffer) return false;
    if (bytes != ClockController::StateBytes()) return false;

    Types::U64 cursor = 0;
    bool ok = true;

    AcquireGuard();

    if (GetSnapshotWord(buffer, cursor) != ClockController::BLOCK_COUNT) ok = false;

    for (Types::U32 index = 0; index < ClockController::BLOCK_COUNT && ok; ++index)
    {
        BlockState& block = blocks[index];

        if (GetSnapshotWord(buffer, cursor) != static_cast<Types::U32>(block.regs.size()))
        {
            ok = false;
            break;
        }

        for (std::size_t word = 0; word < block.regs.size(); ++word) block.regs[word] = GetSnapshotWord(buffer, cursor);

        block.cxCollapsed = GetSnapshotWord(buffer, cursor);
        block.gxCollapsed = GetSnapshotWord(buffer, cursor);
        block.tcsIrqEnable = GetSnapshotWord(buffer, cursor);
        block.tcsIrqStatus = GetSnapshotWord(buffer, cursor);

        for (Types::U32 tcs = 0; tcs < ClockController::RSC_MAX_TCS; ++tcs)
        {
            block.tcs[tcs].control = GetSnapshotWord(buffer, cursor);
            block.tcs[tcs].cmdEnable = GetSnapshotWord(buffer, cursor);
            block.tcs[tcs].cmdWait = GetSnapshotWord(buffer, cursor);

            for (Types::U32 cmd = 0; cmd < ClockController::RSC_MAX_CMDS_PER_TCS; ++cmd)
            {
                block.tcs[tcs].cmds[cmd].msgid = GetSnapshotWord(buffer, cursor);
                block.tcs[tcs].cmds[cmd].addr = GetSnapshotWord(buffer, cursor);
                block.tcs[tcs].cmds[cmd].data = GetSnapshotWord(buffer, cursor);
            }
        }
    }

    ReleaseGuard();

    return ok && cursor == bytes;
}
