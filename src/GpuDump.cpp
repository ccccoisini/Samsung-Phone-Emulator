#include "GpuDump.hpp"

#include "GpuRegs.hpp"
#include "GpuResolve.hpp"
#include "Log.hpp"
#include "Png.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

static char directory[1024];
static GpuSurface::Target targets[GpuDump::MAX_TARGETS];
static Types::U32 targetCount;

void GpuDump::Configure(const char* path)
{
    directory[0] = '\0';
    targetCount = 0u;

    if (path == nullptr) return;

    std::snprintf(directory, sizeof(directory), "%s", path);
}

bool GpuDump::ConfigureFromEnvironment()
{
    const char* path = std::getenv(GpuDump::DIRECTORY_ENV);

    if (path == nullptr || path[0] == '\0') return false;

    GpuDump::Configure(path);

    LOG_INFO(Log::Category::Device, "gpu: writing every render target a submission touches to %s", directory);

    return true;
}

bool GpuDump::Enabled()
{
    return directory[0] != '\0';
}

void GpuDump::NoteTarget(const GpuSurface::Target& target)
{
    if (!GpuDump::Enabled() || target.gmem) return;

    for (Types::U32 index = 0; index < targetCount; ++index)
    {
        if (targets[index].desc.address != target.desc.address) continue;

        if (target.desc.height > targets[index].desc.height) targets[index].desc.height = target.desc.height;

        return;
    }

    if (targetCount >= GpuDump::MAX_TARGETS) return;

    targets[targetCount++] = target;
}

GpuSurface::Target GpuDump::DrawTarget(const GpuExec::Context& context, Types::U32 index)
{
    const Types::U32* regs = context.regs;
    const Types::U32 mrt = GpuRegs::RB_MRT_STRIDE * index;
    const Types::U32 info = regs[GpuRegs::RB_MRT_BUF_INFO + mrt];
    const Types::U32 format = info & 0xFFu;
    const Types::U32 bytes = GpuSurface::BytesPerPixel(format);
    const Types::U32 pitch = (regs[GpuRegs::RB_MRT_PITCH + mrt] & 0xFFFFu) << 6;
    const Types::U32 flag = GpuRegs::RB_COLOR_FLAG_BUFFER_ADDR + GpuRegs::RB_COLOR_FLAG_BUFFER_STRIDE * index;
    const Types::U32 windowBottom = (regs[GpuRegs::GRAS_SC_WINDOW_SCISSOR_BR] >> 16) & 0x3FFFu;
    const Types::U32 screenBottom = (regs[GpuRegs::GRAS_SC_SCREEN_SCISSOR_BR] >> 16) & 0x3FFFu;
    const Types::U32 window = (windowBottom > screenBottom ? windowBottom : screenBottom) << 16;
    const Types::U64 base = static_cast<Types::U64>(regs[GpuRegs::RB_MRT_BASE + mrt]) |
                            (static_cast<Types::U64>(regs[GpuRegs::RB_MRT_BASE + mrt + 1u]) << 32);
    const Types::U64 flagBase = static_cast<Types::U64>(regs[flag]) | (static_cast<Types::U64>(regs[flag + 1u]) << 32);

    return GpuSurface::SystemTarget(format, (info >> 8) & 3u, (info >> 13) & 3u, ((info >> 11) & 1u) != 0u,
                                    (regs[GpuRegs::RB_RAS_MSAA_CNTL] & 3u), base, pitch, flagBase, (regs[flag + 2u] & 0x7FFu) << 6,
                                    bytes != 0u ? pitch / bytes : 0u, ((window >> 16) & 0x3FFFu) + 1u);
}

void GpuDump::NoteDraw(const GpuExec::Context& context, Types::U32 mask)
{
    if (!GpuDump::Enabled() || mask == GpuExec::MODE_BINNING) return;

    const Types::U32 count = context.regs[GpuRegs::RB_PS_MRT_CNTL] & 0xFu;
    const Types::U32 width = (context.regs[GpuRegs::GRAS_SC_SCREEN_SCISSOR_BR] & 0x3FFFu) + 1u;

    for (Types::U32 index = 0; index < count && index < 8u; ++index)
    {
        if (((context.regs[GpuRegs::RB_BUFFER_CNTL] >> (2u + index)) & 1u) == 0u) continue;

        GpuSurface::Target target = GpuDump::DrawTarget(context, index);

        if (width < target.desc.width) target.desc.width = width;

        GpuDump::NoteTarget(target);
    }
}

void GpuDump::NoteResolve(const GpuExec::Context& context)
{
    if (!GpuDump::Enabled()) return;

    const GpuResolve::Operation operation = GpuResolve::Decode(context);
    const Types::U32 bytes = GpuSurface::BytesPerPixel(operation.format);

    if (operation.depth || bytes == 0u) return;
    if (operation.type == GpuResolve::TYPE_CLEAR && operation.clearToGmem) return;
    if (operation.type == GpuResolve::TYPE_LOAD) return;

    GpuDump::NoteTarget(GpuSurface::SystemTarget(operation.format, operation.tileMode, operation.swap, operation.ubwc, operation.samples,
                                                 operation.base, operation.pitch, operation.flagBase, operation.flagPitch,
                                                 std::min(operation.pitch / bytes, operation.x2 + 1u), operation.surfaceHeight));
}

void GpuDump::NoteBlit(const GpuExec::Context& context)
{
    if (!GpuDump::Enabled()) return;

    const Types::U32* regs = context.regs;
    const Types::U32 info = regs[GpuRegs::RB_A2D_DEST_BUFFER_INFO];
    const Types::U32 format = info & 0xFFu;
    const Types::U32 bytes = GpuSurface::BytesPerPixel(format);
    const Types::U32 pitch = (regs[GpuRegs::RB_A2D_DEST_BUFFER_PITCH] & 0xFFFFu) << 6;
    const Types::U32 bottomRight = regs[GpuRegs::GRAS_A2D_DEST_BR];
    const Types::U64 base = static_cast<Types::U64>(regs[GpuRegs::RB_A2D_DEST_BUFFER_BASE]) |
                            (static_cast<Types::U64>(regs[GpuRegs::RB_A2D_DEST_BUFFER_BASE + 1u]) << 32);
    const Types::U64 flagBase = static_cast<Types::U64>(regs[GpuRegs::RB_A2D_DEST_FLAG_BUFFER_BASE]) |
                                (static_cast<Types::U64>(regs[GpuRegs::RB_A2D_DEST_FLAG_BUFFER_BASE + 1u]) << 32);

    if (bytes == 0u || pitch == 0u) return;

    GpuDump::NoteTarget(GpuSurface::SystemTarget(format, (info >> 8) & 3u, (info >> 10) & 3u, ((info >> 12) & 1u) != 0u, (info >> 14) & 3u,
                                                 base, pitch, flagBase, (regs[GpuRegs::RB_A2D_DEST_FLAG_BUFFER_PITCH] & 0x7FFu) << 6,
                                                 std::min(pitch / bytes, (bottomRight & 0x3FFFu) + 1u), ((bottomRight >> 16) & 0x3FFFu) + 1u));
}

bool GpuDump::WritePng(const GpuSurface::Target& target, const GpuMemory::Space& space, const char* path)
{
    Surface::View view;

    if (!GpuSurface::Open(target, space, view, "render target dump")) return false;

    const Types::U32 width = target.desc.width;
    const Types::U32 height = target.desc.height;
    const Types::U32 bytes = view.bytesPerPixel;
    std::vector<Types::U8> raw(static_cast<std::size_t>(width) * height * bytes);

    if (!Types::IsOk(Surface::ReadPixels(view, 0u, 0u, width, height, raw.data(), static_cast<Types::U64>(width) * bytes))) return false;

    std::vector<Types::U8> rgba(static_cast<std::size_t>(width) * height * 4u);
    const Types::U32 format = target.desc.format;
    const bool direct = bytes == 4u && Surface::ComponentCount(format) == 4u && !Surface::IsFloatFormat(format) &&
                        !Surface::IsIntegerFormat(format) && target.desc.swap == Surface::SWAP_WZYX;
    const bool opaque = Surface::IsFloatFormat(format) || Surface::ComponentCount(format) < 4u;

    for (Types::U64 pixel = 0; pixel < static_cast<Types::U64>(width) * height; ++pixel)
    {
        if (direct || Surface::ComponentCount(format) == 0u)
        {
            std::memcpy(rgba.data() + pixel * 4u, raw.data() + pixel * bytes, std::min(bytes, 4u));
            continue;
        }

        Surface::Texel texel = {};

        Surface::UnpackColor(format, target.desc.swap, raw.data() + pixel * bytes, texel);

        for (Types::U32 component = 0; component < 4u; ++component)
        {
            const float linear = std::max(texel.rgba[component], 0.0f);
            const float mapped = Surface::IsFloatFormat(format) ? linear / (1.0f + linear) : std::min(linear, 1.0f);
            const float value = component == 3u && opaque ? 1.0f : mapped;

            rgba[pixel * 4u + component] = static_cast<Types::U8>(value * 255.0f + 0.5f);
        }
    }

    return Types::IsOk(Png::WriteRgba(path, rgba.data(), width, height));
}

Types::U32 GpuDump::Flush(const GpuMemory::Space& space, Types::U32 submission, Types::U32 context)
{
    Types::U32 written = 0;

    for (Types::U32 index = 0; index < targetCount && GpuDump::Enabled(); ++index)
    {
        char path[1400];

        std::snprintf(path, sizeof(path), "%s/sub%04u-ctx%u-%010llx-%ux%u.png", directory, submission, context,
                      static_cast<unsigned long long>(targets[index].desc.address), targets[index].desc.width, targets[index].desc.height);

        if (GpuDump::WritePng(targets[index], space, path)) ++written;
    }

    targetCount = 0u;

    return written;
}
