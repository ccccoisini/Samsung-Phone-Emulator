#include "Ir3MslHost.hpp"

#import <Metal/Metal.h>

#include <mutex>

static id<MTLDevice> gDevice;
static id<MTLCommandQueue> gQueue;
static std::once_flag gOnce;

static void Initialise()
{
    std::call_once(gOnce, [] {
        gDevice = MTLCreateSystemDefaultDevice();

        if (gDevice != nil) gQueue = [gDevice newCommandQueue];
    });
}

bool Ir3MslHost::Available()
{
    Initialise();

    return gDevice != nil && gQueue != nil;
}

static id<MTLBuffer> MakeBuffer(const std::vector<Types::U32>& data)
{
    const NSUInteger bytes = data.empty() ? 4u : data.size() * sizeof(Types::U32);
    id<MTLBuffer> buffer = [gDevice newBufferWithLength:bytes options:MTLResourceStorageModeShared];

    if (!data.empty()) std::memcpy([buffer contents], data.data(), data.size() * sizeof(Types::U32));

    return buffer;
}

bool Ir3MslHost::Run(const RunRequest& request, std::vector<Types::U32>& fullOut, std::string& error)
{
    error.clear();

    if (!Available())
    {
        error = "no metal device";

        return false;
    }

    @autoreleasepool
    {
        NSError* compileError = nil;
        MTLCompileOptions* options = [[MTLCompileOptions alloc] init];
        [options setMathMode:MTLMathModeSafe];
        [options setMathFloatingPointFunctions:MTLMathFloatingPointFunctionsPrecise];

        id<MTLLibrary> library = [gDevice newLibraryWithSource:[NSString stringWithUTF8String:request.source.c_str()] options:options
                                                          error:&compileError];

        if (library == nil)
        {
            error = compileError != nil ? [[compileError localizedDescription] UTF8String] : "shader compilation failed";

            return false;
        }

        id<MTLFunction> function = [library newFunctionWithName:[NSString stringWithUTF8String:request.kernelName.c_str()]];

        if (function == nil)
        {
            error = "kernel function not found";

            return false;
        }

        id<MTLComputePipelineState> pipeline = [gDevice newComputePipelineStateWithFunction:function error:&compileError];

        if (pipeline == nil)
        {
            error = compileError != nil ? [[compileError localizedDescription] UTF8String] : "pipeline creation failed";

            return false;
        }

        id<MTLBuffer> fullBufferIn = MakeBuffer(request.fullIn);
        id<MTLBuffer> fullBufferOut = MakeBuffer(request.fullIn);
        id<MTLBuffer> constBuffer = MakeBuffer(request.consts);
        id<MTLBuffer> varyingBuffer = MakeBuffer(request.varyings);
        id<MTLBuffer> paramBuffer = MakeBuffer(request.params);

        id<MTLCommandBuffer> command = [gQueue commandBuffer];
        id<MTLComputeCommandEncoder> encoder = [command computeCommandEncoder];

        [encoder setComputePipelineState:pipeline];
        [encoder setBuffer:fullBufferIn offset:0 atIndex:0];
        [encoder setBuffer:fullBufferOut offset:0 atIndex:1];
        [encoder setBuffer:constBuffer offset:0 atIndex:2];
        [encoder setBuffer:varyingBuffer offset:0 atIndex:3];
        [encoder setBuffer:paramBuffer offset:0 atIndex:4];
        const NSUInteger waves = request.waves == 0u ? 1u : request.waves;
        [encoder dispatchThreadgroups:MTLSizeMake(waves, 1, 1) threadsPerThreadgroup:MTLSizeMake(request.lanes, 1, 1)];
        [encoder endEncoding];
        [command commit];
        [command waitUntilCompleted];

        if ([command status] != MTLCommandBufferStatusCompleted)
        {
            error = "command buffer did not complete";

            return false;
        }

        fullOut.resize(request.fullIn.size());
        std::memcpy(fullOut.data(), [fullBufferOut contents], fullOut.size() * sizeof(Types::U32));
    }

    return true;
}

bool Ir3MslHost::CompileLibrary(const std::string& source, std::string& error)
{
    error.clear();

    if (!Available())
    {
        error = "no metal device";

        return false;
    }

    @autoreleasepool
    {
        NSError* compileError = nil;
        MTLCompileOptions* options = [[MTLCompileOptions alloc] init];
        [options setMathMode:MTLMathModeSafe];
        [options setMathFloatingPointFunctions:MTLMathFloatingPointFunctionsPrecise];

        id<MTLLibrary> library = [gDevice newLibraryWithSource:[NSString stringWithUTF8String:source.c_str()] options:options
                                                          error:&compileError];

        if (library == nil)
        {
            error = compileError != nil ? [[compileError localizedDescription] UTF8String] : "shader compilation failed";

            return false;
        }
    }

    return true;
}
