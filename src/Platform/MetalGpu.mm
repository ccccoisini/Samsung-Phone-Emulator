#include "HostGpu.hpp"
#include "Log.hpp"

#import <Metal/Metal.h>

#include <cmath>
#include <cstring>
#include <mutex>

static id<MTLDevice> device;
static id<MTLCommandQueue> queue;
static id<MTLComputePipelineState> pipeline;
static std::once_flag initialise;
static std::mutex dispatchMutex;
static id<MTLBuffer> inputBuffer;
static id<MTLBuffer> outputBuffer;

static constexpr const char* SCALE_SHADER = R"(
#include <metal_stdlib>
using namespace metal;
struct Scale
{
    uint sourceWidth;
    uint sourceHeight;
    uint width;
    uint height;
    float sourceX;
    float sourceY;
    float stepX;
    float stepY;
    uint filter;
};
kernel void ScaleRgba(device const uchar4* source [[buffer(0)]], device uchar4* destination [[buffer(1)]],
                      constant Scale& scale [[buffer(2)]], uint2 position [[thread_position_in_grid]])
{
    if (position.x >= scale.width || position.y >= scale.height) return;
    float u = scale.sourceX + (float(position.x) + 0.5f) * scale.stepX - 0.5f;
    float v = scale.sourceY + (float(position.y) + 0.5f) * scale.stepY - 0.5f;
    int2 limit = int2(scale.sourceWidth - 1u, scale.sourceHeight - 1u);
    float4 rgba = float4(0.0f);
    if (scale.filter == 0u)
    {
        int2 point = clamp(int2(floor(u + 0.5f), floor(v + 0.5f)), int2(0), limit);
        destination[position.y * scale.width + position.x] = source[uint(point.y) * scale.sourceWidth + uint(point.x)];
        return;
    }
    float fx = floor(u);
    float fy = floor(v);
    float ax = u - fx;
    float ay = v - fy;
    for (uint tap = 0u; tap < 4u; ++tap)
    {
        int2 point = clamp(int2(fx, fy) + int2(tap & 1u, tap >> 1u), int2(0), limit);
        float weight = ((tap & 1u) != 0u ? ax : 1.0f - ax) * ((tap >> 1u) != 0u ? ay : 1.0f - ay);
        rgba += weight * (float4(source[uint(point.y) * scale.sourceWidth + uint(point.x)]) / 255.0f);
    }
    destination[position.y * scale.width + position.x] = uchar4(floor(clamp(rgba, 0.0f, 1.0f) * 255.0f + 0.5f));
}
)";

static void Initialise()
{
    @autoreleasepool
    {
        device = MTLCreateSystemDefaultDevice();
        if (!device) return;

        NSError* error = nil;
        MTLCompileOptions* options = [[MTLCompileOptions alloc] init];
        [options setMathMode:MTLMathModeSafe];
        [options setMathFloatingPointFunctions:MTLMathFloatingPointFunctionsPrecise];
        id<MTLLibrary> library = [device newLibraryWithSource:[NSString stringWithUTF8String:SCALE_SHADER] options:options error:&error];
        [options release];
        if (!library)
        {
            LOG_WARN(Log::Category::Device, "metal: shader compilation failed: %s", [[error localizedDescription] UTF8String]);
            return;
        }

        id<MTLFunction> function = [library newFunctionWithName:@"ScaleRgba"];
        pipeline = [device newComputePipelineStateWithFunction:function error:&error];
        [function release];
        [library release];
        if (!pipeline) return;

        queue = [device newCommandQueue];
        if (queue) LOG_INFO(Log::Category::Device, "metal: RGBA blit acceleration on %s", [[device name] UTF8String]);
    }
}

bool HostGpu::Available()
{
    std::call_once(initialise, Initialise);
    return pipeline != nil && queue != nil;
}

static bool ResizeBuffer(id<MTLBuffer>& buffer, std::size_t bytes)
{
    if (buffer && [buffer length] >= bytes) return true;

    [buffer release];
    buffer = [device newBufferWithLength:bytes options:MTLResourceStorageModeShared];
    return buffer != nil;
}

bool HostGpu::ScaleRgba(const Types::U8* source, Types::U8* destination, const Scale& scale)
{
    if (!source || !destination || !scale.width || !scale.height || !scale.sourceWidth || !scale.sourceHeight) return false;
    if (scale.width > Surface::MAX_DIMENSION || scale.height > Surface::MAX_DIMENSION) return false;
    if (scale.sourceWidth > Surface::MAX_DIMENSION || scale.sourceHeight > Surface::MAX_DIMENSION) return false;
    if (!std::isfinite(scale.sourceX) || !std::isfinite(scale.sourceY) || !std::isfinite(scale.stepX) || !std::isfinite(scale.stepY))
        return false;
    if (!Available()) return false;

    std::lock_guard<std::mutex> lock(dispatchMutex);
    @autoreleasepool
    {
        const std::size_t inputBytes = static_cast<std::size_t>(scale.sourceWidth) * scale.sourceHeight * 4u;
        const std::size_t outputBytes = static_cast<std::size_t>(scale.width) * scale.height * 4u;
        if (!ResizeBuffer(inputBuffer, inputBytes) || !ResizeBuffer(outputBuffer, outputBytes)) return false;

        std::memcpy([inputBuffer contents], source, inputBytes);
        id<MTLCommandBuffer> command = [queue commandBuffer];
        id<MTLComputeCommandEncoder> encoder = [command computeCommandEncoder];
        if (!command || !encoder) return false;

        [encoder setComputePipelineState:pipeline];
        [encoder setBuffer:inputBuffer offset:0 atIndex:0];
        [encoder setBuffer:outputBuffer offset:0 atIndex:1];
        [encoder setBytes:&scale length:sizeof(scale) atIndex:2];
        [encoder dispatchThreads:MTLSizeMake(scale.width, scale.height, 1) threadsPerThreadgroup:MTLSizeMake(16, 16, 1)];
        [encoder endEncoding];
        [command commit];
        [command waitUntilCompleted];
        if ([command status] != MTLCommandBufferStatusCompleted) return false;

        std::memcpy(destination, [outputBuffer contents], outputBytes);
        return true;
    }
}
