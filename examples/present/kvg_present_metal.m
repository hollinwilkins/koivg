// kvg_present's Cocoa side (macOS): the window's CAMetalLayer, and a frame
// shown into it. Objective-C (the system's compiler); kvg_present.c calls
// it with plain pointers.

#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_COCOA
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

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
    [ns_window.contentView setWantsLayer:YES];
    [ns_window.contentView setLayer:layer];
    return layer;
}

// the layer's contents' scale (MoltenVK's swapchain sizes its drawables)
void kvg_present__metal_scale(void * const layer_, const double scale)
{
    CAMetalLayer * const layer = (CAMetalLayer *)layer_;
    if (layer.contentsScale != scale) layer.contentsScale = scale;
}

// a frame: the layer's drawable (at width by height, scale its contents'),
// encode(command buffer, its texture) recorded into a command buffer of
// queue, which presents it and is committed. 0: no drawable (nothing shown).
// (a frame's drawable read back into bgra, if not NULL, once it's drawn)
static void kvg_present__metal_read(id<MTLCommandBuffer> commands, id<MTLTexture> texture, const int width, const int height,
    unsigned char * const bgra)
{
    if (bgra == NULL) return;
    const size_t stride = (size_t)width * 4u;
    id<MTLBuffer> const buffer = [texture.device newBufferWithLength:stride * (size_t)height options:MTLResourceStorageModeShared];
    id<MTLBlitCommandEncoder> const blit = [commands blitCommandEncoder];
    [blit copyFromTexture:texture sourceSlice:0 sourceLevel:0 sourceOrigin:MTLOriginMake(0, 0, 0)
        sourceSize:MTLSizeMake((NSUInteger)width, (NSUInteger)height, 1) toBuffer:buffer destinationOffset:0
        destinationBytesPerRow:stride destinationBytesPerImage:stride * (size_t)height];
    [blit endEncoding];
    [commands addCompletedHandler:^(id<MTLCommandBuffer> done) {
        (void)done;
        memcpy(bgra, buffer.contents, stride * (size_t)height);
        [buffer release];
    }];
}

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
