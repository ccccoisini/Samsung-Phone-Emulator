#include "HostGpu.hpp"

#include <vector>

bool HostGpu::ScaleSurface(Surface::View& source, Surface::View& destination, const Scale& scale,
                           Types::U32 x, Types::U32 y, Types::Status& status)
{
    if (static_cast<Types::U64>(scale.width) * scale.height < 65536u) return false;
    if (source.desc.format != Surface::FMT6_8_8_8_8_UNORM || destination.desc.format != source.desc.format) return false;
    if (source.desc.samples != 1u || destination.desc.samples != 1u) return false;
    if (source.desc.address == destination.desc.address) return false;
    if (!Available()) return false;

    std::vector<Types::U8> input(static_cast<std::size_t>(scale.sourceWidth) * scale.sourceHeight * 4u);
    std::vector<Types::U8> output(static_cast<std::size_t>(scale.width) * scale.height * 4u);

    status = Surface::ReadPixels(source, 0u, 0u, scale.sourceWidth, scale.sourceHeight, input.data(), scale.sourceWidth * 4ull);

    if (!Types::IsOk(status)) return false;
    if (!ScaleRgba(input.data(), output.data(), scale)) return false;

    status = Surface::WritePixels(destination, x, y, scale.width, scale.height, output.data(), scale.width * 4ull);

    return true;
}
