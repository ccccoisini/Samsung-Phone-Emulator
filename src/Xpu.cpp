#include "Xpu.hpp"

#include "Log.hpp"
#include "Mmio.hpp"

#include <cstring>

struct XpuBlock
{
    Types::U32 regs[Xpu::MAX_REGISTER_WORDS];
};

static constexpr Types::U8 MPU = Xpu::TYPE_MPU;
static constexpr Types::U8 RPU = Xpu::TYPE_RPU;

static const Xpu::Instance INSTANCES[Xpu::INSTANCE_COUNT] =
{
    { 0x010D0000ULL, 0x7D, RPU, 16, 12, 31, false },  { 0x01D98000ULL, 0x67, RPU, 16, 12, 31, false },
    { 0x01DC1000ULL, 0x01, RPU, 48, 12, 31, false },  { 0x01DEC000ULL, 0x84, RPU, 48, 12, 31, true },
    { 0x01DF8000ULL, 0x63, RPU, 16, 12, 31, true },   { 0x03E00000ULL, 0x03, RPU, 32, 12, 31, false },
    { 0x088DE000ULL, 0x56, RPU, 16, 12, 31, false },  { 0x0F000000ULL, 0x30, RPU, 256, 12, 31, true },
    { 0x002F0000ULL, 0x12, RPU, 160, 12, 31, true },  { 0x01F00000ULL, 0x13, RPU, 48, 12, 31, false },
    { 0x01F80000ULL, 0x14, RPU, 48, 12, 31, false },  { 0x003FE000ULL, 0x1E, MPU, 16, 12, 31, false },
    { 0x0061C000ULL, 0x27, MPU, 16, 12, 31, false },  { 0x010BC000ULL, 0x29, MPU, 16, 12, 31, false },
    { 0x01520000ULL, 0x23, MPU, 48, 12, 31, false },  { 0x004FE000ULL, 0x5A, MPU, 16, 12, 31, false },
    { 0x01524000ULL, 0x39, MPU, 32, 12, 35, false },  { 0x01530000ULL, 0x78, MPU, 16, 12, 31, false },
    { 0x01534000ULL, 0x79, MPU, 16, 12, 31, false },  { 0x01538000ULL, 0x22, MPU, 96, 12, 31, false },
    { 0x07E20000ULL, 0x32, MPU, 32, 6, 31, false },   { 0x0C290000ULL, 0x73, MPU, 16, 12, 31, false },
    { 0x0C292000ULL, 0x77, MPU, 48, 12, 31, false },  { 0x0C294000ULL, 0x76, MPU, 48, 12, 31, false },
    { 0x0C404000ULL, 0x28, MPU, 32, 12, 31, true },   { 0x17614000ULL, 0x86, MPU, 48, 12, 31, false },
    { 0x17618000ULL, 0x62, MPU, 16, 12, 31, false },  { 0x240C0000ULL, 0x3C, MPU, 80, 12, 31, false },
    { 0x240C4000ULL, 0x3D, MPU, 32, 12, 31, false },  { 0x240C8000ULL, 0x4D, MPU, 16, 12, 31, false },
    { 0x25A30000ULL, 0x82, MPU, 80, 12, 31, false },  { 0x25A80000ULL, 0x91, MPU, 16, 0, 31, false },
};

static XpuBlock blocks[Xpu::INSTANCE_COUNT];
static Types::U32 registeredRegions = 0;
static Types::U32 registeredOverlays = 0;

static Types::U32 IndexOf(const XpuBlock* block)
{
    return static_cast<Types::U32>(block - blocks);
}

Types::U64 Xpu::RegisterSpan(const Xpu::Instance& instance)
{
    const Types::U64 span = Xpu::GROUP_BASE + static_cast<Types::U64>(instance.groups) * Xpu::GROUP_STRIDE;

    return (span + Types::PAGE_MASK) & ~static_cast<Types::U64>(Types::PAGE_MASK);
}

Types::U32 Xpu::IdentityRegister(const Xpu::Instance& instance, Types::U64 offset)
{
    if (offset == Xpu::IDR0_OFFSET) return (static_cast<Types::U32>(instance.groups - 1) << Xpu::IDR0_GROUPS_SHIFT) | instance.type;

    if (offset == Xpu::IDR1_OFFSET)
    {
        return (static_cast<Types::U32>(instance.addressMsb) << Xpu::IDR1_CLIENT_WIDTH_SHIFT) |
               (static_cast<Types::U32>(instance.addressMsb) << Xpu::IDR1_ADDRESS_MSB_SHIFT) | instance.addressLsb;
    }

    if (offset == Xpu::REV_OFFSET) return Xpu::REVISION_4_0_0;

    return 0;
}

Types::U32 Xpu::ReleaseRange(Types::GuestPhys start, Types::GuestPhys end)
{
    Types::U32 released = 0;

    for (Types::U32 index = 0; index < Xpu::INSTANCE_COUNT; ++index)
    {
        XpuBlock& block = blocks[index];
        const Types::U32 groups = static_cast<Types::U32>((Xpu::RegisterSpan(INSTANCES[index]) - Xpu::GROUP_BASE) / Xpu::GROUP_STRIDE);

        for (Types::U32 group = 0; group < groups && group < Xpu::MAX_GROUPS; ++group)
        {
            const Types::U64 base = Xpu::GROUP_BASE + group * Xpu::GROUP_STRIDE;
            Types::U32& enable = block.regs[(base + Xpu::GROUP_ENABLE_OFFSET) / 4];

            if ((enable & Xpu::GROUP_ENABLE) == 0) continue;
            if (block.regs[(base + Xpu::GROUP_START_OFFSET) / 4] > start) continue;
            if (block.regs[(base + Xpu::GROUP_END_OFFSET) / 4] < end) continue;

            enable = enable & ~Xpu::GROUP_ENABLE;
            released = released + 1;

            LOG_DEBUG(Log::Category::Device, "xpu: 0x%x group %u released (0x%llx-0x%llx)", INSTANCES[index].id, group,
                      static_cast<unsigned long long>(start), static_cast<unsigned long long>(end));
        }
    }

    return released;
}

static Types::U64 Read(void* context, Types::U64 offset, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;

    const XpuBlock* block = static_cast<const XpuBlock*>(context);
    const Xpu::Instance& instance = INSTANCES[IndexOf(block)];

    if (offset >= Xpu::RegisterSpan(instance) || (offset & 3) != 0) return 0;
    if (offset < Xpu::IDENTITY_END) return Xpu::IdentityRegister(instance, offset);

    LOG_DEBUG(Log::Category::Device, "xpu: 0x%x +0x%llx -> 0x%x", instance.id, static_cast<unsigned long long>(offset),
              block->regs[offset / 4]);

    return block->regs[offset / 4];
}

static void Write(void* context, Types::U64 offset, Types::U64 value, Types::AccessSize size, Types::Status& status)
{
    status = Types::Status::Ok;

    XpuBlock* block = static_cast<XpuBlock*>(context);
    const Xpu::Instance& instance = INSTANCES[IndexOf(block)];

    if (offset >= Xpu::RegisterSpan(instance) || (offset & 3) != 0) return;
    if (offset < Xpu::IDENTITY_END) return;

    LOG_DEBUG(Log::Category::Device, "xpu: 0x%x +0x%llx = 0x%llx", instance.id, static_cast<unsigned long long>(offset),
              static_cast<unsigned long long>(value));

    if (offset >= Xpu::GROUP_BASE && (offset - Xpu::GROUP_BASE) % Xpu::GROUP_STRIDE == Xpu::GROUP_ENABLE_OFFSET)
    {
        const Types::U32 group = static_cast<Types::U32>((offset - Xpu::GROUP_BASE) / Xpu::GROUP_STRIDE);
        const Types::U64 groupBase = Xpu::GROUP_BASE + static_cast<Types::U64>(group) * Xpu::GROUP_STRIDE;

        if (((block->regs[offset / 4] ^ static_cast<Types::U32>(value)) & Xpu::GROUP_ENABLE) != 0)
        {
            LOG_DEBUG(Log::Category::Device, "xpu-grp: 0x%x g%u en %u->%u [0x%x,0x%x] rdr 0x%x wrr 0x%x q 0x%x", instance.id, group,
                     block->regs[offset / 4] & Xpu::GROUP_ENABLE, static_cast<Types::U32>(value) & Xpu::GROUP_ENABLE,
                     block->regs[(groupBase + Xpu::GROUP_START_OFFSET) / 4], block->regs[(groupBase + Xpu::GROUP_END_OFFSET) / 4],
                     block->regs[(groupBase + 0x18) / 4], block->regs[(groupBase + 0x1c) / 4], block->regs[(groupBase + 0x30) / 4]);
        }
    }

    if (offset >= Xpu::GROUP_BASE && (offset - Xpu::GROUP_BASE) % Xpu::GROUP_STRIDE == 0x30)
    {
        const Types::U32 removed = block->regs[offset / 4] & ~static_cast<Types::U32>(value);
        const Types::U64 groupBase = offset - 0x30;
        Types::U32& readPermission = block->regs[(groupBase + 0x18) / 4];
        Types::U32& writePermission = block->regs[(groupBase + 0x1c) / 4];
        const Types::U32 retainedRead = readPermission & static_cast<Types::U32>(value) & 0xC0000000u;
        const Types::U32 retainedWrite = writePermission & static_cast<Types::U32>(value) & 0xC0000000u;

        readPermission &= ~(removed & ~(retainedRead != 0 ? 1u : 0u));
        writePermission &= ~(removed & ~(retainedWrite != 0 ? 1u : 0u));
    }

    block->regs[offset / 4] = static_cast<Types::U32>(value);
}

Types::Status Xpu::Initialise()
{
    std::memset(blocks, 0, sizeof(blocks));
    registeredRegions = 0;
    registeredOverlays = 0;

    for (Types::U32 index = 0; index < Xpu::INSTANCE_COUNT; ++index)
    {
        const Xpu::Instance& instance = INSTANCES[index];
        const Mmio::Region region = { instance.base, Xpu::RegisterSpan(instance), Read, Write, &blocks[index], "xpu" };
        const Types::Status status = instance.overlay ? Mmio::RegisterOverlay(region) : Mmio::Register(region);

        if (!Types::IsOk(status))
        {
            LOG_ERROR(Log::Category::Device, "xpu: instance 0x%x at 0x%llx could not be registered (%s)", instance.id,
                      static_cast<unsigned long long>(instance.base), Types::StatusName(status));
            return status;
        }

        if (instance.overlay) registeredOverlays = registeredOverlays + 1;
        else registeredRegions = registeredRegions + 1;
    }

    LOG_INFO(Log::Category::Device, "xpu: %u access protection units registered, %u of them inside other devices' windows",
             registeredRegions + registeredOverlays, registeredOverlays);

    return Types::Status::Ok;
}

void Xpu::Shutdown()
{
    std::memset(blocks, 0, sizeof(blocks));
    registeredRegions = 0;
    registeredOverlays = 0;
}

Types::U32 Xpu::RegionCount()
{
    Types::U32 count = 0;

    for (Types::U32 index = 0; index < Xpu::INSTANCE_COUNT; ++index)
    {
        if (!INSTANCES[index].overlay) count = count + 1;
    }

    return count;
}

Types::U32 Xpu::OverlayCount()
{
    return Xpu::INSTANCE_COUNT - Xpu::RegionCount();
}

const Xpu::Instance& Xpu::InstanceAt(Types::U32 index)
{
    return INSTANCES[index < Xpu::INSTANCE_COUNT ? index : 0];
}

void Xpu::SaveState(Xpu::SavedState& destination)
{
    for (Types::U32 index = 0; index < Xpu::INSTANCE_COUNT; ++index)
    {
        std::memcpy(destination.regs[index], blocks[index].regs, sizeof(blocks[index].regs));
    }
}

bool Xpu::RestoreState(const Xpu::SavedState& source)
{
    for (Types::U32 index = 0; index < Xpu::INSTANCE_COUNT; ++index)
    {
        std::memcpy(blocks[index].regs, source.regs[index], sizeof(blocks[index].regs));
    }

    return true;
}
