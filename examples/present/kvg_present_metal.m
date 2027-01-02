// kvg_present's Cocoa side (macOS): the window's CAMetalLayer, and a frame
// shown into it. Objective-C (the system's compiler); kvg_present.c calls
// it with plain pointers.

#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

#include <math.h>
#include <string.h>

#import <Cocoa/Cocoa.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

// the window's layer, as scriblz's harness makes it for smooth resizing:
// its contents kept at the top left (not stretched while the window's live
// resized), at the window's backing scale; BGRA8 (sRGB-encoded by koivg),
// sRGB. device NULL: set later (by WebGPU's surface).
void * kvg_present__metal_layer(GLFWwindow * const window, void * const device)
{
    NSWindow * const ns_window = glfwGetCocoaWindow(window);
    CAMetalLayer * const layer = [CAMetalLayer layer];
    if (device != NULL) layer.device = (id<MTLDevice>)device;
    layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
    layer.framebufferOnly = NO;
    [layer setContentsGravity:kCAGravityTopLeft];
    [layer setContentsScale:[ns_window backingScaleFactor]];
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    layer.colorspace = space;
    CGColorSpaceRelease(space);
    // (layer-hosting: the layer set before wantsLayer, so AppKit composites it
    // as it is (EDR's halves kept), not through a backing store of its own)
    [ns_window.contentView setLayer:layer];
    [ns_window.contentView setWantsLayer:YES];
    return layer;
}

// the layer in extended dynamic range (hdr): half floats, linear, extended
// sRGB's space (past [0, 1]: past white's light, past sRGB's gamut, as the
// display shows them); else BGRA8, sRGB. 0: it can't (no EDR on this macOS)
void * kvg_present__metal_hdr(GLFWwindow * const window, void * const layer_, const int hdr)
{
    CAMetalLayer * const old = (CAMetalLayer *)layer_;
    if (@available(macOS 10.15, *))
    {
        // (a new layer, set up before the view hosts it: one changed in place
        // keeps the window's compositing SDR (no headroom given))
        NSWindow * const ns_window = glfwGetCocoaWindow(window);
        // (a regular app's: macOS gives EDR headroom to no other (GLFW makes
        // it one only with its menu bar); made one, activated, so it counts)
        if (hdr && NSApp.activationPolicy != NSApplicationActivationPolicyRegular)
        {
            [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
            [NSApp activateIgnoringOtherApps:YES];
        }
        CAMetalLayer * const layer = [CAMetalLayer layer];
        layer.device = old.device;
        layer.wantsExtendedDynamicRangeContent = hdr ? YES : NO;
        layer.pixelFormat = hdr ? MTLPixelFormatRGBA16Float : MTLPixelFormatBGRA8Unorm;
        layer.framebufferOnly = NO;
        [layer setContentsGravity:kCAGravityTopLeft];
        [layer setContentsScale:[ns_window backingScaleFactor]];
        CGColorSpaceRef space = CGColorSpaceCreateWithName(hdr ? kCGColorSpaceExtendedLinearSRGB : kCGColorSpaceSRGB);
        layer.colorspace = space;
        CGColorSpaceRelease(space);
        [ns_window.contentView setLayer:layer];
        [ns_window.contentView setWantsLayer:YES];
        return layer;
    }
    return NULL;
}

// the window's screen: whether it shows Display P3's gamut, and its EDR
// headroom now and at most (1: none, SDR)
void kvg_present__metal_display(GLFWwindow * const window, int * const wide_gamut, double * const headroom, double * const potential)
{
    NSScreen * screen = [glfwGetCocoaWindow(window) screen];
    if (screen == nil) screen = [NSScreen mainScreen];
    *wide_gamut = screen != nil && [screen canRepresentDisplayGamut:NSDisplayGamutP3] ? 1 : 0;
    *headroom = 1, *potential = 1;
    if (@available(macOS 10.15, *))
    {
        if (screen != nil) *headroom = screen.maximumExtendedDynamicRangeColorComponentValue, *potential = screen.maximumPotentialExtendedDynamicRangeColorComponentValue;
    }
}

// the layer's contents' scale (MoltenVK's swapchain sizes its drawables)
void kvg_present__metal_scale(void * const layer_, const double scale)
{
    CAMetalLayer * const layer = (CAMetalLayer *)layer_;
    if (layer.contentsScale != scale) layer.contentsScale = scale;
}

// (a half's float)
static float kvg_present__half(const uint16_t h)
{
    const int e = (h >> 10) & 0x1f, m = h & 0x3ff;
    const float f = e == 0 ? (float)m * 5.9604645e-8f : e == 31 ? (m != 0 ? NAN : INFINITY) : ldexpf(1.0f + (float)m / 1024.0f, e - 15);
    return (h & 0x8000) ? -f : f;
}

// (a linear value as an sRGB byte, clamped)
static unsigned char kvg_present__srgb8(const float v)
{
    const float c = v < 0 ? 0 : v > 1 ? 1 : v;
    const float e = c <= 0.0031308f ? c * 12.92f : 1.055f * powf(c, 1.0f / 2.4f) - 0.055f;
    return (unsigned char)(e * 255.0f + 0.5f);
}

// (a frame's drawable read back into bgra, if not NULL, once it's drawn)
static void kvg_present__metal_read(id<MTLCommandBuffer> commands, id<MTLTexture> texture, const int width, const int height,
    unsigned char * const bgra)
{
    if (bgra == NULL) return;
    // (an HDR layer's halves read back as sRGB BGRA bytes, clipped)
    const int half = texture.pixelFormat == MTLPixelFormatRGBA16Float;
    const size_t stride = (size_t)width * (half ? 8u : 4u);
    id<MTLBuffer> const buffer = [texture.device newBufferWithLength:stride * (size_t)height options:MTLResourceStorageModeShared];
    id<MTLBlitCommandEncoder> const blit = [commands blitCommandEncoder];
    [blit copyFromTexture:texture sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
        sourceSize:MTLSizeMake((NSUInteger)width, (NSUInteger)height, 1) toBuffer:buffer destinationOffset:0
        destinationBytesPerRow:stride destinationBytesPerImage:stride * (size_t)height];
    [blit endEncoding];
    [commands addCompletedHandler:^(id<MTLCommandBuffer> done) {
        (void)done;
        if (!half) memcpy(bgra, buffer.contents, stride * (size_t)height);
        else
        {
            const uint16_t * const h = (const uint16_t *)buffer.contents;
            for (size_t i = 0; i < (size_t)width * (size_t)height; i++)
            {
                bgra[i * 4] = kvg_present__srgb8(kvg_present__half(h[i * 4 + 2]));
                bgra[i * 4 + 1] = kvg_present__srgb8(kvg_present__half(h[i * 4 + 1]));
                bgra[i * 4 + 2] = kvg_present__srgb8(kvg_present__half(h[i * 4]));
                const float a = kvg_present__half(h[i * 4 + 3]);
                bgra[i * 4 + 3] = (unsigned char)((a < 0 ? 0 : a > 1 ? 1 : a) * 255.0f + 0.5f);
            }
        }
        [buffer release];
    }];
}

// a frame: the layer's drawable (at width by height, scale its contents'),
// encode(command buffer, its texture) recorded into a command buffer of
// queue, which presents it and is committed. 0: no drawable (nothing shown).
int kvg_present__metal_frame(void * const layer_, void * const queue_, const int width, const int height, const double scale,
    int (* const encode)(void * command_buffer, void * texture, void * user), void * const user, unsigned char * const capture)
{
    @autoreleasepool
    {
        CAMetalLayer * const layer = (CAMetalLayer *)layer_;
        const CGSize size = layer.drawableSize;
        if ((int)size.width != width || (int)size.height != height) layer.drawableSize = CGSizeMake(width, height);
        if (layer.contentsScale != scale) layer.contentsScale = scale;
        id<CAMetalDrawable> const drawable = [layer nextDrawable];
        if (drawable == nil) return 0;
        id<MTLCommandBuffer> const buffer = [(id<MTLCommandQueue>)queue_ commandBuffer];
        const int ok = encode(buffer, drawable.texture, user);
        kvg_present__metal_read(buffer, drawable.texture, width, height, capture);
        [buffer presentDrawable:drawable];
        [buffer commit];
        if (capture != NULL) [buffer waitUntilCompleted];
        return ok ? 1 : -1;
    }
}

// the CPU's frame (BGRA bytes, rows stride apart) copied into the layer's
// drawable (a blit from a buffer), presented. 0: no drawable.
int kvg_present__metal_upload(void * const layer_, void * const queue_, const int width, const int height, const double scale,
    const void * const bgra, const size_t stride, unsigned char * const capture)
{
    @autoreleasepool
    {
        CAMetalLayer * const layer = (CAMetalLayer *)layer_;
        const CGSize size = layer.drawableSize;
        if ((int)size.width != width || (int)size.height != height) layer.drawableSize = CGSizeMake(width, height);
        if (layer.contentsScale != scale) layer.contentsScale = scale;
        id<CAMetalDrawable> const drawable = [layer nextDrawable];
        if (drawable == nil) return 0;
        id<MTLCommandQueue> const queue = (id<MTLCommandQueue>)queue_;
        id<MTLBuffer> const buffer = [queue.device newBufferWithBytes:bgra length:stride * (size_t)height options:MTLResourceStorageModeShared];
        if (buffer == nil) return -1;
        id<MTLCommandBuffer> const commands = [queue commandBuffer];
        id<MTLBlitCommandEncoder> const blit = [commands blitCommandEncoder];
        [blit copyFromBuffer:buffer sourceOffset:0 sourceBytesPerRow:stride sourceBytesPerImage:stride * (size_t)height
            sourceSize:MTLSizeMake((NSUInteger)width, (NSUInteger)height, 1) toTexture:drawable.texture destinationSlice:0
            destinationLevel:0 destinationOrigin:MTLOriginMake(0, 0, 0)];
        [blit endEncoding];
        kvg_present__metal_read(commands, drawable.texture, width, height, capture);
        [commands presentDrawable:drawable];
        [commands commit];
        if (capture != NULL) [commands waitUntilCompleted];
        [buffer release];
        return 1;
    }
}
