#include "HostDisplay.hpp"
#include "Clock.hpp"
#include "FrameStats.hpp"
#include "Mdss.hpp"
#include "Scanout.hpp"
#include "MacInput.hpp"
#include "ResetGate.hpp"

#import <AppKit/AppKit.h>
#import <QuartzCore/QuartzCore.h>
#include <Accelerate/Accelerate.h>
#include <IOSurface/IOSurface.h>
#include <atomic>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <pthread.h>

static NSWindow* gWindow;
static EmulatorView* gView;
static std::atomic<bool> gClosed{false};
static std::mutex gFrameMutex;
static unsigned char* gPending;
static size_t gPendingBytes;
static unsigned gWidth, gHeight;
static Types::U64 gCommit;
static Types::U64 gLastCapture;
static std::mutex gSnapshotMutex;
static std::string gSnapshotPath;
static std::atomic<bool> gSnapshotRequested{false};
static id<NSObject> gActivity;
static Types::U64 gCaptureCount;
static Types::U64 gCaptureNanos;
static Types::U64 gCaptureMaxNanos;
static std::thread gCompositor;
static std::mutex gJobMutex;
static std::condition_variable gJobReady;
static Mdss::Composition gJob;
static bool gJobPending;
static std::atomic<bool> gCompositorStop{false};
static CALayer* gLayer;
static CALayer* gContent;
static float gLuminance = -1.0f;

static constexpr Types::U64 CAPTURE_INTERVAL_NANOS = 16666666ULL;
static constexpr Types::U64 COMPOSITOR_WAIT_NANOS = 4000000ULL;
static constexpr Types::U32 SURFACE_COUNT = 3u;
static constexpr double EVENT_WAIT_SECONDS = 0.05;
static constexpr float DISPLAY_GAMMA = 2.2f;

static IOSurfaceRef gSurfaces[SURFACE_COUNT];
static unsigned gSurfaceWidth, gSurfaceHeight;
static Types::U32 gNextSurface;

static void CompositorLoop();

@interface EmulatorWindowDelegate : NSObject<NSWindowDelegate>
@end
@implementation EmulatorWindowDelegate
- (BOOL)windowShouldClose:(NSWindow*)sender
{
    [gView ReleaseContact];
    gClosed.store(true);
    return YES;
}
- (void)windowDidResignKey:(NSNotification*)notification
{
    [gView ReleaseContact];
}
@end
static EmulatorWindowDelegate* gDelegate;

bool HostDisplay::Available() { return true; }
bool HostDisplay::Active() { return gWindow != nil; }

bool HostDisplay::Start()
{
    @autoreleasepool
    {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        [NSApp finishLaunching];
        gClosed.store(false);
        gWindow = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 360, 780)
            styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable
            backing:NSBackingStoreBuffered defer:NO];
        if (!gWindow) return false;
        [gWindow setReleasedWhenClosed:NO];
        [gWindow setTitle:@"Android"];
        [gWindow setBackgroundColor:[NSColor blackColor]];
        [gWindow setContentAspectRatio:NSMakeSize(1080, 2340)];
        gView = [[EmulatorView alloc] initWithFrame:[[gWindow contentView] bounds]];
        [gView setAutoresizingMask:NSViewWidthSizable | NSViewHeightSizable];
        gLayer = [[CALayer alloc] init];
        [gLayer setBackgroundColor:[[NSColor blackColor] CGColor]];
        [gLayer setOpaque:YES];
        gContent = [[CALayer alloc] init];
        [gContent setContentsGravity:kCAGravityResizeAspect];
        [gContent setOpaque:YES];
        [gContent setFrame:[gLayer bounds]];
        [gContent setAutoresizingMask:kCALayerWidthSizable | kCALayerHeightSizable];
        [gContent setActions:@{ @"contents": [NSNull null], @"bounds": [NSNull null], @"position": [NSNull null], @"opacity": [NSNull null] }];
        [gLayer addSublayer:gContent];
        [gView setLayer:gLayer];
        [gView setWantsLayer:YES];
        [gWindow setContentView:gView];
        gDelegate = [[EmulatorWindowDelegate alloc] init];
        [gWindow setDelegate:gDelegate];
        [gWindow center];
        [gWindow makeKeyAndOrderFront:nil];
        [gWindow makeFirstResponder:gView];
        [NSApp activateIgnoringOtherApps:YES];
        gActivity = [[[NSProcessInfo processInfo] beginActivityWithOptions:NSActivityUserInitiated | NSActivityLatencyCritical
            reason:@"Emulating a device in real time"] retain];
    }
    gCompositorStop.store(false);
    gJobPending = false;
    gCompositor = std::thread(CompositorLoop);
    return true;
}

static void ReleaseSurfaces()
{
    for (IOSurfaceRef& surface : gSurfaces)
    {
        if (surface) CFRelease(surface);
        surface = nullptr;
    }
    gSurfaceWidth = gSurfaceHeight = 0;
}

static bool EnsureSurfaces(unsigned width, unsigned height)
{
    if (gSurfaceWidth == width && gSurfaceHeight == height && gSurfaces[0]) return true;
    ReleaseSurfaces();
    NSDictionary* properties = @{
        (id)kIOSurfaceWidth: @(width),
        (id)kIOSurfaceHeight: @(height),
        (id)kIOSurfaceBytesPerElement: @4,
        (id)kIOSurfaceBytesPerRow: @(IOSurfaceAlignProperty(kIOSurfaceBytesPerRow, width * 4u)),
        (id)kIOSurfacePixelFormat: @((unsigned)'BGRA')
    };
    for (IOSurfaceRef& surface : gSurfaces)
    {
        surface = IOSurfaceCreate((CFDictionaryRef)properties);
        if (!surface)
        {
            ReleaseSurfaces();
            return false;
        }
    }
    gSurfaceWidth = width;
    gSurfaceHeight = height;
    return true;
}

static IOSurfaceRef FillSurface()
{
    if (!EnsureSurfaces(gWidth, gHeight)) return nullptr;
    IOSurfaceRef surface = gSurfaces[gNextSurface];
    gNextSurface = (gNextSurface + 1u) % SURFACE_COUNT;
    if (IOSurfaceLock(surface, 0, nullptr) != kIOReturnSuccess) return nullptr;
    vImage_Buffer source = { gPending, gHeight, gWidth, gWidth * 4u };
    vImage_Buffer target = { IOSurfaceGetBaseAddress(surface), gHeight, gWidth, IOSurfaceGetBytesPerRow(surface) };
    const uint8_t rgbaToBgra[4] = { 2, 1, 0, 3 };
    vImagePermuteChannels_ARGB8888(&source, &target, rgbaToBgra, kvImageNoFlags);
    vImageOverwriteChannelsWithScalar_ARGB8888(0xFF, &target, &target, 0x1, kvImageNoFlags);
    IOSurfaceUnlock(surface, 0, nullptr);
    CFRetain(surface);
    return surface;
}

static void FollowPanelLuminance()
{
    if (!ResetGate::TryEnter()) return;
    const float luminance = Mdss::PanelLuminance();
    ResetGate::Leave();
    if (!gContent || luminance == gLuminance) return;
    gLuminance = luminance;
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    [gContent setOpacity:std::pow(luminance, 1.0f / DISPLAY_GAMMA)];
    [CATransaction commit];
}

static void ShowSurface(IOSurfaceRef surface, unsigned width, unsigned height, Types::U64 commit)
{
    if (!gContent || !gWindow)
    {
        CFRelease(surface);
        return;
    }
    [CATransaction begin];
    [CATransaction setDisableActions:YES];
    [gContent setContents:(id)surface];
    [CATransaction commit];
    FollowPanelLuminance();
    CFRelease(surface);
    [gView SetDisplaySize:NSMakeSize(width, height)];
    const NSSize aspect = [gWindow contentAspectRatio];
    if (aspect.width * height != aspect.height * width)
    {
        const double contentHeight = [[gWindow contentView] bounds].size.height;
        [gWindow setContentSize:NSMakeSize(contentHeight * width / height, contentHeight)];
    }
    [gWindow setContentAspectRatio:NSMakeSize(width, height)];
    FrameStats::NotePresent(commit);
}

static void ComposeFrame(const Mdss::Composition& composition)
{
    const auto bytes = Scanout::FrameBytes(composition);
    if (bytes == 0) return;
    const Types::U64 captureStart = Clock::HostNanos();
    Scanout::Report report = {};
    Mdss::Composition shown = composition;
    IOSurfaceRef surface = nullptr;
    {
        std::lock_guard<std::mutex> lock(gFrameMutex);
        if (gPendingBytes != bytes)
        {
            std::free(gPending);
            gPending = static_cast<unsigned char*>(std::malloc(bytes));
            gPendingBytes = gPending ? bytes : 0;
        }
        if (!gPending) return;
        Types::U64 sequence = 0;
        auto status = Mdss::ReadComposed(shown, gPending, bytes, report, sequence);
        if (status == Types::Status::NotFound || status == Types::Status::InvalidArgument)
        {
            shown = composition;
            status = Mdss::ReadDisplay(composition, gPending, bytes, report);
        }
        if (status != Types::Status::Ok && status != Types::Status::Unsupported && status != Types::Status::Unmapped) return;
        gWidth = composition.width;
        gHeight = composition.height;
        surface = FillSurface();
    }
    FrameStats::NoteCapture(shown.commitCount < composition.commitCount);
    const Types::U64 captureNanos = Clock::HostNanos() - captureStart;
    ++gCaptureCount;
    gCaptureNanos += captureNanos;
    if (captureNanos > gCaptureMaxNanos) gCaptureMaxNanos = captureNanos;
    if (!surface) return;
    const unsigned width = composition.width;
    const unsigned height = composition.height;
    const Types::U64 commit = shown.commitCount;
    dispatch_async(dispatch_get_main_queue(), ^{ ShowSurface(surface, width, height, commit); });
}

static void CompositorLoop()
{
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
    pthread_setname_np("display-compositor");
    Types::U64 seen = 0;
    while (!gCompositorStop.load())
    {
        const Types::U64 sequence = Mdss::WaitComposed(seen, COMPOSITOR_WAIT_NANOS);
        if (!ResetGate::TryEnter()) continue;
        Mdss::Composition composition = {};
        bool compose = false;
        {
            std::lock_guard<std::mutex> lock(gJobMutex);
            if (gJobPending)
            {
                composition = gJob;
                gJobPending = false;
                compose = true;
            }
        }
        if (sequence != seen)
        {
            seen = sequence;
            Mdss::DisplayComposition(composition);
            compose = true;
        }
        if (compose && !gCompositorStop.load()) ComposeFrame(composition);
        ResetGate::Leave();
    }
}

bool HostDisplay::Capture()
{
    if (gClosed.load()) return false;
    if (!Active() || Mdss::ComposedSequence() != 0u) return true;
    const Types::U64 now = Clock::GuestNanos();
    if (now - gLastCapture < CAPTURE_INTERVAL_NANOS || Mdss::CommitCount() == gCommit) return true;
    gLastCapture = now;
    Mdss::Composition composition = {};
    Mdss::DisplayComposition(composition);
    if (Scanout::FrameBytes(composition) == 0) return true;
    gCommit = composition.commitCount;
    {
        std::lock_guard<std::mutex> lock(gJobMutex);
        gJob = composition;
        gJobPending = true;
    }
    gJobReady.notify_one();
    return true;
}

void HostDisplay::SetSnapshotPath(const char* path)
{
    std::lock_guard<std::mutex> lock(gSnapshotMutex);
    gSnapshotPath = path ? path : "";
}

void HostDisplay::RequestSnapshot()
{
    gSnapshotRequested.store(true);
}

static void SaveSnapshot()
{
    if (!gSnapshotRequested.exchange(false)) return;
    std::string path;
    {
        std::lock_guard<std::mutex> lock(gSnapshotMutex);
        path = gSnapshotPath;
    }
    if (path.empty() || !gView) return;
    NSBitmapImageRep* bitmap = nil;
    {
        std::lock_guard<std::mutex> lock(gFrameMutex);
        if (!gPending || gPendingBytes < static_cast<size_t>(gWidth) * gHeight * 4u) return;
        bitmap = [[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nullptr pixelsWide:gWidth pixelsHigh:gHeight bitsPerSample:8
            samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace bitmapFormat:NSBitmapFormatAlphaNonpremultiplied
            bytesPerRow:gWidth * 4 bitsPerPixel:32];
        if (!bitmap) return;
        std::memcpy([bitmap bitmapData], gPending, static_cast<size_t>(gWidth) * gHeight * 4u);
    }
    NSData* data = [bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    [bitmap release];
    if (![data writeToFile:[NSString stringWithUTF8String:path.c_str()] atomically:YES])
        std::fprintf(stderr, "dm2q-emu: window snapshot %s could not be written\n", path.c_str());
}

Machine::RunResult HostDisplay::Run(Types::U64 budget)
{
    if (!Active()) return Machine::RunSystem(budget);
    Machine::RunResult result = {};
    std::atomic<bool> done{false};
    std::thread worker([&] { result = Machine::RunSystem(budget); done.store(true); });
    while (!done.load())
    {
        @autoreleasepool
        {
            NSEvent* event = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:[NSDate dateWithTimeIntervalSinceNow:EVENT_WAIT_SECONDS]
                inMode:NSDefaultRunLoopMode dequeue:YES];
            if (event) [NSApp sendEvent:event];
            SaveSnapshot();
            FollowPanelLuminance();
        }
    }
    worker.join();
    return result;
}

void HostDisplay::Stop()
{
    if (gCompositor.joinable())
    {
        gCompositorStop.store(true);
        gCompositor.join();
    }
    if (gCaptureCount)
        std::fprintf(stderr, "window: %llu captures, %llu ms total, %llu ms average, %llu ms max\n",
                     static_cast<unsigned long long>(gCaptureCount), static_cast<unsigned long long>(gCaptureNanos / 1000000),
                     static_cast<unsigned long long>(gCaptureNanos / gCaptureCount / 1000000),
                     static_cast<unsigned long long>(gCaptureMaxNanos / 1000000));
    if (gActivity)
    {
        [[NSProcessInfo processInfo] endActivity:gActivity];
        [gActivity release];
        gActivity = nil;
    }
    if (gWindow)
    {
        [gWindow setDelegate:nil];
        [gWindow close];
        [gWindow release];
        [gView release];
        [gDelegate release];
        [gContent release];
        [gLayer release];
        gWindow = nil;
        gView = nil;
        gDelegate = nil;
        gLayer = nil;
        gContent = nil;
        gLuminance = -1.0f;
    }
    {
        std::lock_guard<std::mutex> lock(gFrameMutex);
        std::free(gPending);
        gPending = nullptr;
        gPendingBytes = 0;
        ReleaseSurfaces();
    }
    gCommit = gLastCapture = 0;
}
