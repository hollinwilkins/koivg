// kvg_present (kvg_present.h): Metal through kvg_present_metal.m's layer,
// WebGPU through a surface on the window, its device the program's own
// (made here, with what koi asks for) and handed to koi; GL through the
// window's own context; the CPU's pixels through either of the first two.

#include "kvg_present.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#if defined(KOI_WEBGPU) && defined(__linux__)
#   define GLFW_EXPOSE_NATIVE_X11
#   define GLFW_EXPOSE_NATIVE_WAYLAND
#   include <GLFW/glfw3native.h>
#elif defined(KOI_WEBGPU) && defined(_WIN32)
#   define GLFW_EXPOSE_NATIVE_WIN32
#   include <GLFW/glfw3native.h>
#endif

#ifdef __EMSCRIPTEN__
#   include <GLES3/gl3.h>
#endif

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#ifdef __APPLE__
void * kvg_present__metal_layer(GLFWwindow * window, void * device);
int kvg_present__metal_frame(void * layer, void * queue, int width, int height, double scale,
    int (* encode)(void * command_buffer, void * texture, void * user), void * user, unsigned char * capture);
int kvg_present__metal_upload(void * layer, void * queue, int width, int height, double scale, const void * bgra, size_t stride,
    unsigned char * capture);
#endif

struct kvg_present
{
    kvg_present_kind kind;
    // what shows it (cpu's: metal or webgpu), and koi's context
    kvg_present_kind display;
    koi_context * context;
    GLFWwindow * window;
    // cpu's frame (BGRA or RGBA bytes, sRGB) and its room
    unsigned char * pixels;
    size_t pixels_cap;
    // the next frame read back into (its size), and done's
    unsigned char * capture;
    int capture_width, capture_height;
    int * capture_done;
    // gl's: koivg's frame as a texture (its GL name), the framebuffer it's
    // read through, and the GL calls
    koi_texture * gl_texture;
    unsigned gl_fbo;
    int gl_width, gl_height;
    void (* glGenFramebuffers)(int, unsigned *);
    void (* glDeleteFramebuffers)(int, const unsigned *);
    void (* glBindFramebuffer)(unsigned, unsigned);
    void (* glFramebufferTexture2D)(unsigned, unsigned, unsigned, unsigned, int);
    void (* glBlitFramebuffer)(int, int, int, int, int, int, int, int, unsigned, unsigned);
    void (* glReadPixels)(int, int, int, int, unsigned, unsigned, void *);
    // the framebuffer's size (from its callback), and as it was shown
    pthread_mutex_t lock;
    int width, height;
    double scale;
    int shown_width, shown_height;
    // the encoding the window's images take (sRGB for UNORM ones)
    kvg_encoding encoding;
#ifdef __APPLE__
    void * layer;
    void * queue;
#endif
#ifdef KOI_WEBGPU
    WGPUInstance instance;
    WGPUAdapter adapter;
    WGPUDevice device;
    WGPUQueue wqueue;
    WGPUSurface surface;
    WGPUTextureFormat format;
    WGPUTextureUsage usage;
    // (the web: koivg's frames, copied into the canvas's texture; see
    // kvg_present__webgpu_frame)
    WGPUTexture drawn;
    int drawn_width, drawn_height;
    kvg_bool configured;
#endif
};

// (the main thread's: GLFW's window functions are)
static void kvg_present__window_size(kvg_present * const p, const int width, const int height)
{
    int ww = 0, wh = 0;
    glfwGetWindowSize(p->window, &ww, &wh);
    p->width = width, p->height = height;
    p->scale = ww > 0 ? (double)width / (double)ww : 1.0;
}

/* ---- WebGPU ---- */

#ifdef KOI_WEBGPU

typedef struct kvg_present__request
{
    WGPUAdapter adapter;
    WGPUDevice device;
    int done;
    char message[256];
} kvg_present__request;

static void kvg_present__message(kvg_present__request * const q, const WGPUStringView m)
{
    const size_t n = m.data == NULL ? 0u : m.length == WGPU_STRLEN ? strlen(m.data) : m.length;
    const size_t k = n < sizeof(q->message) - 1u ? n : sizeof(q->message) - 1u;
    if (k > 0u) memcpy(q->message, m.data, k);
    q->message[k] = '\0';
}

static void kvg_present__on_adapter(WGPURequestAdapterStatus status, WGPUAdapter adapter, WGPUStringView message, void * user, void * unused)
{
    (void)unused;
    kvg_present__request * const q = (kvg_present__request *)user;
    if (status == WGPURequestAdapterStatus_Success) q->adapter = adapter;
    else kvg_present__message(q, message);
    q->done = 1;
}

static void kvg_present__on_device(WGPURequestDeviceStatus status, WGPUDevice device, WGPUStringView message, void * user, void * unused)
{
    (void)unused;
    kvg_present__request * const q = (kvg_present__request *)user;
    if (status == WGPURequestDeviceStatus_Success) q->device = device;
    else kvg_present__message(q, message);
    q->done = 1;
}

static void kvg_present__on_error(const WGPUDevice * device, WGPUErrorType type, WGPUStringView message, void * user, void * unused)
{
    (void)device, (void)user, (void)unused;
    fprintf(stderr, "kvg_present: WebGPU error %d: %.*s\n", (int)type,
        (int)(message.length == WGPU_STRLEN ? strlen(message.data) : message.length), message.data);
}

// a future's callback run (natively: wgpu-native runs them as it's asked
// to process events; on the web: waited for, below main under JSPI)
static void kvg_present__wait(kvg_present * const p, const WGPUFuture future, const int * const done)
{
#ifdef __EMSCRIPTEN__
    (void)done;
    WGPUFutureWaitInfo info = { 0 };
    info.future = future;
    wgpuInstanceWaitAny(p->instance, 1, &info, UINT64_MAX);
#else
    (void)future;
    for (int i = 0; i < 1000000 && !*done; i++)
    {
#ifdef WGPU_H_
        if (p->device != NULL) wgpuDevicePoll(p->device, 1, NULL);
#endif
        wgpuInstanceProcessEvents(p->instance);
    }
#endif
}

#ifdef __EMSCRIPTEN__
#   define KVG_PRESENT__CALLBACK_MODE WGPUCallbackMode_WaitAnyOnly
#else
#   define KVG_PRESENT__CALLBACK_MODE WGPUCallbackMode_AllowSpontaneous
#endif

// the window's surface
static WGPUSurface kvg_present__surface(kvg_present * const p)
{
    WGPUSurfaceDescriptor d = { 0 };
#if defined(__EMSCRIPTEN__)
    WGPUEmscriptenSurfaceSourceCanvasHTMLSelector from = { .chain = { .sType = WGPUSType_EmscriptenSurfaceSourceCanvasHTMLSelector } };
    from.selector = (WGPUStringView){ "#canvas", WGPU_STRLEN };
    d.nextInChain = &from.chain;
    return wgpuInstanceCreateSurface(p->instance, &d);
#elif defined(__APPLE__)
    WGPUSurfaceSourceMetalLayer from = { .chain = { .sType = WGPUSType_SurfaceSourceMetalLayer } };
    from.layer = kvg_present__metal_layer(p->window, NULL);
    d.nextInChain = &from.chain;
    return wgpuInstanceCreateSurface(p->instance, &d);
#elif defined(__linux__)
    if (glfwGetPlatform() == GLFW_PLATFORM_WAYLAND)
    {
        WGPUSurfaceSourceWaylandSurface from = { .chain = { .sType = WGPUSType_SurfaceSourceWaylandSurface } };
        from.display = glfwGetWaylandDisplay();
        from.surface = glfwGetWaylandWindow(p->window);
        d.nextInChain = &from.chain;
        return wgpuInstanceCreateSurface(p->instance, &d);
    }
    WGPUSurfaceSourceXlibWindow from = { .chain = { .sType = WGPUSType_SurfaceSourceXlibWindow } };
    from.display = glfwGetX11Display();
    from.window = glfwGetX11Window(p->window);
    d.nextInChain = &from.chain;
    return wgpuInstanceCreateSurface(p->instance, &d);
#elif defined(_WIN32)
    WGPUSurfaceSourceWindowsHWND from = { .chain = { .sType = WGPUSType_SurfaceSourceWindowsHWND } };
    from.hinstance = GetModuleHandle(NULL);
    from.hwnd = glfwGetWin32Window(p->window);
    d.nextInChain = &from.chain;
    return wgpuInstanceCreateSurface(p->instance, &d);
#else
    (void)d;
    return NULL;
#endif
}

// an adapter that shows in the surface, a device with what koi asks for
// (its limits the adapter's, the features koi uses where it has them), and
// koi's context on it
static kvg_result kvg_present__webgpu(kvg_present * const p, koi_context ** const context, const kvg_bool make_context)
{
    WGPUInstanceDescriptor id = { 0 };
#ifdef __EMSCRIPTEN__
    // (its futures waited for)
    static const WGPUInstanceFeatureName timed[] = { WGPUInstanceFeatureName_TimedWaitAny };
    id.requiredFeatureCount = 1;
    id.requiredFeatures = timed;
#endif
#ifdef WGPU_H_
    // (wgpu-native: Vulkan and Metal, as koi's own)
    WGPUInstanceExtras ix = { .chain = { .sType = (WGPUSType)WGPUSType_InstanceExtras }, .backends = WGPUInstanceBackend_Vulkan | WGPUInstanceBackend_Metal };
    id.nextInChain = &ix.chain;
#endif
    p->instance = wgpuCreateInstance(&id);
    if (p->instance == NULL) return kvg_error;
    p->surface = kvg_present__surface(p);
    if (p->surface == NULL) return kvg_error;
    kvg_present__request q = { 0 };
    WGPURequestAdapterOptions ao = { 0 };
    ao.powerPreference = WGPUPowerPreference_HighPerformance;
    ao.compatibleSurface = p->surface;
    WGPURequestAdapterCallbackInfo ac = { 0 };
    ac.mode = KVG_PRESENT__CALLBACK_MODE;
    ac.callback = kvg_present__on_adapter;
    ac.userdata1 = &q;
    kvg_present__wait(p, wgpuInstanceRequestAdapter(p->instance, &ao, ac), &q.done);
    if (q.adapter == NULL)
    {
        fprintf(stderr, "kvg_present: no WebGPU adapter (%s)\n", q.message);
        return kvg_error;
    }
    p->adapter = q.adapter;
    WGPULimits limits = { 0 };
    wgpuAdapterGetLimits(p->adapter, &limits);
    limits.nextInChain = NULL;
    static const WGPUFeatureName want[] = {
        WGPUFeatureName_ShaderF16, WGPUFeatureName_Depth32FloatStencil8, WGPUFeatureName_TextureCompressionBC,
        WGPUFeatureName_TextureCompressionBCSliced3D, WGPUFeatureName_TextureCompressionETC2, WGPUFeatureName_TextureCompressionASTC,
        WGPUFeatureName_TextureCompressionASTCSliced3D, WGPUFeatureName_RG11B10UfloatRenderable, WGPUFeatureName_BGRA8UnormStorage,
        WGPUFeatureName_Float32Filterable, WGPUFeatureName_Float32Blendable, WGPUFeatureName_TextureFormatsTier1,
        WGPUFeatureName_TextureFormatsTier2, WGPUFeatureName_DepthClipControl, WGPUFeatureName_IndirectFirstInstance,
        WGPUFeatureName_DualSourceBlending, WGPUFeatureName_ClipDistances, WGPUFeatureName_Subgroups, WGPUFeatureName_TimestampQuery,
#ifdef WGPU_H_
        (WGPUFeatureName)WGPUNativeFeature_Immediates,
#endif
    };
    WGPUFeatureName features[sizeof(want) / sizeof(want[0])];
    size_t features_n = 0;
    for (size_t i = 0; i < sizeof(want) / sizeof(want[0]); i++)
    {
        if (wgpuAdapterHasFeature(p->adapter, want[i])) features[features_n++] = want[i];
    }
    WGPUDeviceDescriptor dd = { 0 };
    dd.requiredLimits = &limits;
    dd.requiredFeatures = features;
    dd.requiredFeatureCount = features_n;
    dd.uncapturedErrorCallbackInfo.callback = kvg_present__on_error;
    WGPURequestDeviceCallbackInfo dc = { 0 };
    dc.mode = KVG_PRESENT__CALLBACK_MODE;
    dc.callback = kvg_present__on_device;
    dc.userdata1 = &q;
    q.done = 0;
    kvg_present__wait(p, wgpuAdapterRequestDevice(p->adapter, &dd, dc), &q.done);
    if (q.device == NULL)
    {
        fprintf(stderr, "kvg_present: no WebGPU device (%s)\n", q.message);
        return kvg_error;
    }
    p->device = q.device;
    p->wqueue = wgpuDeviceGetQueue(p->device);
    // its format: an 8-bit UNORM one (koivg encodes sRGB into it), else the
    // surface's first (an sRGB one: written linear, it encodes itself)
    WGPUSurfaceCapabilities caps = { 0 };
    wgpuSurfaceGetCapabilities(p->surface, p->adapter, &caps);
    p->format = caps.formatCount > 0u ? caps.formats[0] : WGPUTextureFormat_BGRA8Unorm;
    for (size_t i = 0; i < caps.formatCount; i++)
    {
        if (caps.formats[i] == WGPUTextureFormat_BGRA8Unorm || caps.formats[i] == WGPUTextureFormat_RGBA8Unorm)
        {
            p->format = caps.formats[i];
            break;
        }
    }
    wgpuSurfaceCapabilitiesFreeMembers(caps);
    p->encoding = p->format == WGPUTextureFormat_BGRA8UnormSrgb || p->format == WGPUTextureFormat_RGBA8UnormSrgb ?
        kvg_encoding_linear : kvg_encoding_srgb;
    // (the CPU's frames written in)
    p->usage = WGPUTextureUsage_RenderAttachment | (make_context ? 0 : WGPUTextureUsage_CopyDst);
#ifdef __EMSCRIPTEN__
    // (the canvas's texture is copied into)
    p->usage |= WGPUTextureUsage_CopyDst;
#endif
    if (!make_context) return kvg_ok;
    return koiw_context_create(p->device, context) == KOI_SUCCESS ? kvg_ok : kvg_error;
}

static void kvg_present__configure(kvg_present * const p, const int width, const int height)
{
    WGPUSurfaceConfiguration c = { 0 };
    c.device = p->device;
    c.format = p->format;
    c.usage = p->usage | WGPUTextureUsage_CopySrc;
    c.width = (uint32_t)width;
    c.height = (uint32_t)height;
    c.presentMode = WGPUPresentMode_Fifo;
    c.alphaMode = WGPUCompositeAlphaMode_Auto;
#ifdef __EMSCRIPTEN__
    // (the canvas's pixels are sRGB, as scriblz's page has them)
    WGPUSurfaceColorManagement cm = WGPU_SURFACE_COLOR_MANAGEMENT_INIT;
    cm.colorSpace = WGPUPredefinedColorSpace_SRGB;
    c.nextInChain = &cm.chain;
#endif
    wgpuSurfaceConfigure(p->surface, &c);
    p->configured = kvg_true;
    p->shown_width = width, p->shown_height = height;
}

// the CPU's frame (BGRA or RGBA bytes, the surface's) into the surface's texture
static void kvg_present__webgpu_write(kvg_present * const p, const WGPUTexture texture, const int width, const int height)
{
    WGPUTexelCopyTextureInfo to = { 0 };
    to.texture = texture;
    WGPUTexelCopyBufferLayout layout = { 0 };
    layout.bytesPerRow = (uint32_t)width * 4u;
    layout.rowsPerImage = (uint32_t)height;
    const WGPUExtent3D size = { (uint32_t)width, (uint32_t)height, 1u };
    wgpuQueueWriteTexture(p->wqueue, &to, p->pixels, (size_t)width * (size_t)height * 4u, &layout, &size);
}

static void kvg_present__on_mapped(WGPUMapAsyncStatus status, WGPUStringView message, void * user, void * unused)
{
    (void)status, (void)message, (void)unused;
    *(int *)user = 1;
}

// the surface's texture (before it's presented) read into the capture
static void kvg_present__webgpu_read(kvg_present * const p, const WGPUTexture texture, const int width, const int height)
{
    const uint32_t stride = ((uint32_t)width * 4u + 255u) & ~255u;
    WGPUBufferDescriptor bd = { 0 };
    bd.size = (uint64_t)stride * (uint64_t)height;
    bd.usage = WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead;
    WGPUBuffer buffer = wgpuDeviceCreateBuffer(p->device, &bd);
    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(p->device, NULL);
    WGPUTexelCopyTextureInfo from = { 0 };
    from.texture = texture;
    WGPUTexelCopyBufferInfo to = { 0 };
    to.buffer = buffer;
    to.layout.bytesPerRow = stride;
    to.layout.rowsPerImage = (uint32_t)height;
    const WGPUExtent3D size = { (uint32_t)width, (uint32_t)height, 1u };
    wgpuCommandEncoderCopyTextureToBuffer(encoder, &from, &to, &size);
    WGPUCommandBuffer commands = wgpuCommandEncoderFinish(encoder, NULL);
    wgpuQueueSubmit(p->wqueue, 1, &commands);
    int mapped = 0;
    WGPUBufferMapCallbackInfo mc = { 0 };
    mc.mode = KVG_PRESENT__CALLBACK_MODE;
    mc.callback = kvg_present__on_mapped;
    mc.userdata1 = &mapped;
    kvg_present__wait(p, wgpuBufferMapAsync(buffer, WGPUMapMode_Read, 0, bd.size, mc), &mapped);
    const unsigned char * const data = (const unsigned char *)wgpuBufferGetConstMappedRange(buffer, 0, bd.size);
    const kvg_bool bgra = p->format == WGPUTextureFormat_BGRA8Unorm || p->format == WGPUTextureFormat_BGRA8UnormSrgb;
    for (int y = 0; data != NULL && y < height; y++)
    {
        for (int x = 0; x < width; x++)
        {
            const unsigned char * const s = data + (size_t)y * stride + (size_t)x * 4u;
            unsigned char * const d = p->capture + ((size_t)y * (size_t)width + (size_t)x) * 4u;
            d[0] = s[bgra ? 2 : 0], d[1] = s[1], d[2] = s[bgra ? 0 : 2], d[3] = s[3];
        }
    }
    if (data != NULL) p->capture_done[0] = 1;
    wgpuBufferUnmap(buffer);
    wgpuBufferRelease(buffer);
    wgpuCommandBufferRelease(commands);
    wgpuCommandEncoderRelease(encoder);
}

static kvg_result kvg_present__webgpu_frame(kvg_present * const p, const int width, const int height)
{
    if (!p->configured || width != p->shown_width || height != p->shown_height) kvg_present__configure(p, width, height);
#ifdef __EMSCRIPTEN__
    // On the web, koivg's frame is drawn into a texture of ours, and the
    // canvas's texture is taken only to copy it in: a kernel's or shader's
    // first use waits (JSPI) for its pipeline, which ends the browser's
    // task, and the canvas's texture goes with it (it's shown, and gone, at
    // a task's end), so a frame drawn into it straight would be submitted
    // with it destroyed (as scriblz's page draws into a target and blits).
    if (p->kind != kvg_present_cpu)
    {
        if (p->drawn == NULL || p->drawn_width != width || p->drawn_height != height)
        {
            if (p->drawn != NULL) wgpuTextureRelease(p->drawn);
            WGPUTextureDescriptor td = { 0 };
            td.dimension = WGPUTextureDimension_2D;
            td.format = p->format;
            td.size = (WGPUExtent3D){ (uint32_t)width, (uint32_t)height, 1u };
            td.mipLevelCount = 1;
            td.sampleCount = 1;
            td.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc | WGPUTextureUsage_TextureBinding;
            p->drawn = wgpuDeviceCreateTexture(p->device, &td);
            p->drawn_width = width, p->drawn_height = height;
            if (p->drawn == NULL) return kvg_error;
        }
        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(p->device, NULL);
        const kvg_result drawn = kvg_encode_webgpu(encoder, p->drawn, 0u, p->encoding);
        WGPUCommandBuffer buffer = wgpuCommandEncoderFinish(encoder, NULL);
        wgpuQueueSubmit(p->wqueue, 1, &buffer);
        wgpuCommandBufferRelease(buffer);
        wgpuCommandEncoderRelease(encoder);
        if (drawn != kvg_ok) return drawn;
    }
#endif
    WGPUSurfaceTexture st = { 0 };
    wgpuSurfaceGetCurrentTexture(p->surface, &st);
    if (st.status == WGPUSurfaceGetCurrentTextureStatus_Lost || st.status == WGPUSurfaceGetCurrentTextureStatus_Outdated)
    {
        // (configured again, and tried once more)
        if (st.texture != NULL) wgpuTextureRelease(st.texture);
        kvg_present__configure(p, width, height);
        wgpuSurfaceGetCurrentTexture(p->surface, &st);
    }
    if (st.status != WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal && st.status != WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal)
    {
        if (st.texture != NULL) wgpuTextureRelease(st.texture);
        return kvg_ok;
    }
    kvg_result r = kvg_ok;
    if (p->kind == kvg_present_cpu) kvg_present__webgpu_write(p, st.texture, width, height);
#ifdef __EMSCRIPTEN__
    else
    {
        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(p->device, NULL);
        WGPUTexelCopyTextureInfo from = { 0 }, to = { 0 };
        from.texture = p->drawn;
        to.texture = st.texture;
        const WGPUExtent3D size = { (uint32_t)width, (uint32_t)height, 1u };
        wgpuCommandEncoderCopyTextureToTexture(encoder, &from, &to, &size);
        WGPUCommandBuffer buffer = wgpuCommandEncoderFinish(encoder, NULL);
        wgpuQueueSubmit(p->wqueue, 1, &buffer);
        wgpuCommandBufferRelease(buffer);
        wgpuCommandEncoderRelease(encoder);
    }
#else
    else
    {
        WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(p->device, NULL);
        r = kvg_encode_webgpu(encoder, st.texture, 0u, p->encoding);
        WGPUCommandBuffer buffer = wgpuCommandEncoderFinish(encoder, NULL);
        wgpuQueueSubmit(p->wqueue, 1, &buffer);
        wgpuCommandBufferRelease(buffer);
        wgpuCommandEncoderRelease(encoder);
    }
#endif
    if (p->capture != NULL) kvg_present__webgpu_read(p, st.texture, width, height);
#ifndef __EMSCRIPTEN__
    // (on the web, the browser shows it at the frame's end)
    if (wgpuSurfacePresent(p->surface) != WGPUStatus_Success) r = kvg_error;
#endif
    wgpuTextureRelease(st.texture);
    return r;
}

#endif

/* ---- Metal ---- */

#if defined(__APPLE__) && defined(KOI_METAL)
static int kvg_present__metal_encode(void * const command_buffer, void * const texture, void * const user)
{
    const kvg_present * const p = (const kvg_present *)user;
    return kvg_encode_metal(command_buffer, texture, 0u, p->encoding) == kvg_ok;
}
#endif

/* ---- the CPU's frames ---- */

// koivg's frame (the CPU's) as sRGB bytes, BGRA (bgra) or RGBA, in pixels
static kvg_result kvg_present__cpu_pixels(kvg_present * const p, const int width, const int height, const kvg_bool bgra)
{
    const size_t n = (size_t)width * (size_t)height * 4u;
    if (n > p->pixels_cap)
    {
        unsigned char * const grown = (unsigned char *)realloc(p->pixels, n);
        if (grown == NULL) return kvg_alloc;
        p->pixels = grown;
        p->pixels_cap = n;
    }
    const kvg_cpu_texture out = {
        .pixels = p->pixels, .format = kvg_pixel_format_rgba8, .width = (kvg_u32)width, .height = (kvg_u32)height, .layers = 1,
        .stride = (kvg_size)width * 4u,
    };
    const kvg_result r = kvg_encode(&(kvg_texture){ .cpu = &out }, kvg_encoding_srgb);
    if (r != kvg_ok || !bgra) return r;
    for (size_t i = 0; i < n; i += 4u)
    {
        const unsigned char t = p->pixels[i];
        p->pixels[i] = p->pixels[i + 2u];
        p->pixels[i + 2u] = t;
    }
    return kvg_ok;
}

/* ---- GL ---- */

#ifdef KOI_GLES30
#define KVG_PRESENT__GL_READ_FRAMEBUFFER 0x8CA8u
#define KVG_PRESENT__GL_DRAW_FRAMEBUFFER 0x8CA9u
#define KVG_PRESENT__GL_COLOR_ATTACHMENT0 0x8CE0u
#define KVG_PRESENT__GL_TEXTURE_2D 0x0DE1u
#define KVG_PRESENT__GL_COLOR_BUFFER_BIT 0x4000u
#define KVG_PRESENT__GL_NEAREST 0x2600u

static kvg_result kvg_present__gl_attach(kvg_present * const p)
{
    glfwMakeContextCurrent(p->window);
#ifndef __EMSCRIPTEN__
    // (the browser's frames are vsynced already)
    glfwSwapInterval(1);
#endif
#ifdef __EMSCRIPTEN__
    #define KVG_PRESENT__LOAD(name) *(void **)&p->name = (void *)&name
#else
    #define KVG_PRESENT__LOAD(name) *(void **)&p->name = (void *)glfwGetProcAddress(#name)
#endif
    KVG_PRESENT__LOAD(glGenFramebuffers);
    KVG_PRESENT__LOAD(glDeleteFramebuffers);
    KVG_PRESENT__LOAD(glBindFramebuffer);
    KVG_PRESENT__LOAD(glFramebufferTexture2D);
    KVG_PRESENT__LOAD(glBlitFramebuffer);
    KVG_PRESENT__LOAD(glReadPixels);
    #undef KVG_PRESENT__LOAD
    if (p->glGenFramebuffers == NULL || p->glBlitFramebuffer == NULL) return kvg_error;
#ifdef __EMSCRIPTEN__
    if (koigles30_init(NULL, &p->context) != KOI_SUCCESS) return kvg_error;
#else
    if (koigles30_init((koigles30_get_proc)glfwGetProcAddress, &p->context) != KOI_SUCCESS) return kvg_error;
#endif
    koi_set_context(p->context);
    p->glGenFramebuffers(1, &p->gl_fbo);
    return kvg_ok;
}

// koivg's frame into its texture (made again at its size), blitted into
// the window's framebuffer (flipped: GL's rows go up), swapped
static kvg_result kvg_present__gl_frame(kvg_present * const p, const int width, const int height)
{
    if (p->gl_texture == NULL || p->gl_width != width || p->gl_height != height)
    {
        // (freed by koi, which made it: its framebuffers forgotten with it)
        if (p->gl_texture != NULL) koi_texture_destroy(p->gl_texture);
        p->gl_texture = NULL;
        if (koi_texture_create(koi_texture_desc(.dimension = KOI_TEXTURE_2D, .format = KOI_FORMAT_RGBA8_UNORM, .width = (uint32_t)width,
            .height = (uint32_t)height, .depth_or_layers = 1, .mip_levels = 1, .sample_count = 1,
            .usage = KOI_TEXTURE_USAGE_RENDER_TARGET | KOI_TEXTURE_USAGE_SAMPLED), &p->gl_texture) != KOI_SUCCESS) return kvg_error;
        p->gl_width = width, p->gl_height = height;
    }
    const kvg_result r = kvg_encode(&(kvg_texture){ .texture = p->gl_texture }, kvg_encoding_srgb);
    if (r != kvg_ok) return r;
    const koigles20_texture t = koi_texture_get_koigles20(p->gl_texture);
    p->glBindFramebuffer(KVG_PRESENT__GL_READ_FRAMEBUFFER, p->gl_fbo);
    p->glFramebufferTexture2D(KVG_PRESENT__GL_READ_FRAMEBUFFER, KVG_PRESENT__GL_COLOR_ATTACHMENT0, KVG_PRESENT__GL_TEXTURE_2D, t.texture, 0);
    p->glBindFramebuffer(KVG_PRESENT__GL_DRAW_FRAMEBUFFER, 0u);
    p->glBlitFramebuffer(0, 0, width, height, 0, height, width, 0, KVG_PRESENT__GL_COLOR_BUFFER_BIT, KVG_PRESENT__GL_NEAREST);
    p->glBindFramebuffer(KVG_PRESENT__GL_READ_FRAMEBUFFER, 0u);
    if (p->capture != NULL)
    {
        // (the back buffer's rows go up: read, then turned over)
        p->glReadPixels(0, 0, width, height, 0x1908u /* GL_RGBA */, 0x1401u /* GL_UNSIGNED_BYTE */, p->capture);
        const size_t stride = (size_t)width * 4u;
        unsigned char * const row = (unsigned char *)malloc(stride);
        for (int y = 0; row != NULL && y < height / 2; y++)
        {
            unsigned char * const a = p->capture + (size_t)y * stride, * const b = p->capture + (size_t)(height - 1 - y) * stride;
            memcpy(row, a, stride), memcpy(a, b, stride), memcpy(b, row, stride);
        }
        free(row);
        p->capture_done[0] = 1;
    }
    glfwSwapBuffers(p->window);
    return kvg_ok;
}
#endif

/* ---- the api ---- */

static kvg_result kvg_present__frame(kvg_present * p, int w, int h);

static const char * const kvg_present__names[] = { "auto", "metal", "webgpu", "vulkan", "gl", "cpu" };

kvg_present_kind kvg_present_parse(const char * const name)
{
    if (name == NULL) return kvg_present_auto;
    for (kvg_u32 i = 0; i < sizeof(kvg_present__names) / sizeof(kvg_present__names[0]); i++)
    {
        if (strcasecmp(name, kvg_present__names[i]) == 0) return i;
    }
    return ~0u;
}

const char * kvg_present_name(const kvg_present_kind kind)
{
    return kind < sizeof(kvg_present__names) / sizeof(kvg_present__names[0]) ? kvg_present__names[kind] : "?";
}

// auto's: KOI_BACKEND's, else Metal on macOS, else WebGPU
static kvg_present_kind kvg_present__choose(const kvg_present_kind kind)
{
    if (kind != kvg_present_auto) return kind;
    const kvg_present_kind env = kvg_present_parse(getenv("KOI_BACKEND"));
    if (env != kvg_present_auto && env != ~0u) return env;
#if defined(__APPLE__) && defined(KOI_METAL)
    return kvg_present_metal;
#else
    return kvg_present_webgpu;
#endif
}

void kvg_present_hints(const kvg_present_kind kind)
{
    glfwWindowHint(GLFW_RESIZABLE, GLFW_TRUE);
#ifdef __EMSCRIPTEN__
    // (the page's pixels: a HiDPI canvas; WebGL 2's context for gl)
    glfwWindowHint(GLFW_SCALE_FRAMEBUFFER, GLFW_TRUE);
    if (kvg_present__choose(kind) == kvg_present_gl)
    {
        // (Emscripten's GLFW: the version is WebGL's, 2 for OpenGL ES 3.0)
        glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_ES_API);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
    }
    else glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
#else
    if (kvg_present__choose(kind) == kvg_present_gl)
    {
        glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_API);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    }
    else glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
#endif
}

kvg_result kvg_present_create(kvg_present ** const out, GLFWwindow * const window, const kvg_present_kind kind)
{
    if (out == NULL || window == NULL) return kvg_error;
    *out = NULL;
    kvg_present * const p = (kvg_present *)calloc(1, sizeof(kvg_present));
    if (p == NULL) return kvg_alloc;
    p->window = window;
    p->kind = kvg_present__choose(kind);
    p->encoding = kvg_encoding_srgb;
    pthread_mutex_init(&p->lock, NULL);
    int fw = 0, fh = 0;
    glfwGetFramebufferSize(window, &fw, &fh);
    kvg_present__window_size(p, fw, fh);
    // (the CPU's shown by the platform's GPU: Metal on macOS, else WebGPU)
#if defined(__APPLE__) && defined(KOI_METAL)
    p->display = p->kind == kvg_present_cpu ? kvg_present_metal : p->kind;
#else
    p->display = p->kind == kvg_present_cpu ? kvg_present_webgpu : p->kind;
#endif
    const kvg_bool cpu = p->kind == kvg_present_cpu;
    kvg_result r = kvg_error;
    switch (p->display)
    {
#if defined(__APPLE__) && defined(KOI_METAL)
        case kvg_present_metal:
            if (koim_init(&p->context) != KOI_SUCCESS) break;
            p->queue = koim_context_get_queue(p->context);
            p->layer = kvg_present__metal_layer(window, koim_context_get_device(p->context));
            r = p->layer != NULL && p->queue != NULL ? kvg_ok : kvg_error;
            break;
#endif
#ifdef KOI_WEBGPU
        case kvg_present_webgpu:
            r = kvg_present__webgpu(p, &p->context, !cpu);
            break;
#endif
#ifdef KOI_GLES30
        case kvg_present_gl:
            // (its context made where it draws: kvg_present_attach)
            r = kvg_ok;
            break;
#endif
        default:
            fprintf(stderr, "kvg_present: this build can't show koivg on %s%s\n", kvg_present_name(p->kind),
                p->kind == kvg_present_vulkan ? " (koi's Vulkan backend isn't in it)" : "");
            break;
    }
    if (r != kvg_ok)
    {
        kvg_present_destroy(p);
        return r;
    }
    *out = p;
    return kvg_ok;
}

kvg_result kvg_present_attach(kvg_present * const p)
{
    if (p == NULL) return kvg_error;
#ifdef KOI_GLES30
    if (p->kind == kvg_present_gl) return kvg_present__gl_attach(p);
#endif
    if (p->context != NULL) koi_set_context(p->context);
    return kvg_ok;
}

void kvg_present_detach(kvg_present * const p)
{
    if (p == NULL) return;
    if (p->context != NULL) koi_device_synchronize();
#ifdef KOI_GLES30
    if (p->kind == kvg_present_gl)
    {
        if (p->gl_texture != NULL) koi_texture_destroy(p->gl_texture);
        p->gl_texture = NULL;
        if (p->gl_fbo != 0u) p->glDeleteFramebuffers(1, &p->gl_fbo);
        p->gl_fbo = 0u;
        if (p->context != NULL) koi_context_destroy(p->context);
        p->context = NULL;
        glfwMakeContextCurrent(NULL);
    }
#endif
    koi_set_context(NULL);
}

void kvg_present_destroy(kvg_present * const p)
{
    if (p == NULL) return;
#ifdef KOI_WEBGPU
    if (p->drawn != NULL) wgpuTextureRelease(p->drawn);
    if (p->surface != NULL)
    {
        if (p->configured) wgpuSurfaceUnconfigure(p->surface);
        wgpuSurfaceRelease(p->surface);
    }
#endif
    // (koi's context before the device it's on)
    if (p->context != NULL) koi_context_destroy(p->context);
#ifdef KOI_WEBGPU
    if (p->wqueue != NULL) wgpuQueueRelease(p->wqueue);
    if (p->device != NULL) wgpuDeviceRelease(p->device);
    if (p->adapter != NULL) wgpuAdapterRelease(p->adapter);
    if (p->instance != NULL) wgpuInstanceRelease(p->instance);
#endif
    free(p->pixels);
    pthread_mutex_destroy(&p->lock);
    free(p);
}

kvg_present_kind kvg_present_kind_of(const kvg_present * const p)
{
    return p != NULL ? p->kind : kvg_present_auto;
}

kvg_backend kvg_present_kvg_backend(const kvg_present * const p)
{
    return p->kind == kvg_present_cpu ? kvg_backend_cpu : p->kind == kvg_present_gl ? kvg_backend_hybrid : kvg_backend_koi;
}

void kvg_present_resize(kvg_present * const p, const int width, const int height)
{
    pthread_mutex_lock(&p->lock);
    kvg_present__window_size(p, width, height);
    pthread_mutex_unlock(&p->lock);
}

void kvg_present_size(kvg_present * const p, int * const width, int * const height)
{
    pthread_mutex_lock(&p->lock);
    *width = p->width, *height = p->height;
    pthread_mutex_unlock(&p->lock);
}

void kvg_present_capture(kvg_present * const p, unsigned char * const rgba, const int width, const int height, int * const done)
{
    p->capture = rgba, p->capture_width = width, p->capture_height = height, p->capture_done = done;
}

kvg_result kvg_present_frame(kvg_present * const p)
{
    int w, h;
    kvg_present_size(p, &w, &h);
    if (w <= 0 || h <= 0) return kvg_ok;
    // (a capture of another size: not this frame)
    unsigned char * const capture = p->capture;
    if (capture != NULL && (w != p->capture_width || h != p->capture_height)) p->capture = NULL;
    const kvg_result r = kvg_present__frame(p, w, h);
    if (p->capture != NULL && p->capture_done[0]) p->capture = NULL;
    else p->capture = capture;
    return r;
}

static kvg_result kvg_present__frame(kvg_present * const p, const int w, const int h)
{
    switch (p->display)
    {
#if defined(__APPLE__) && defined(KOI_METAL)
        case kvg_present_metal:
        {
            pthread_mutex_lock(&p->lock);
            const double scale = p->scale;
            pthread_mutex_unlock(&p->lock);
            int shown;
            unsigned char * const capture = p->capture;
            if (p->kind == kvg_present_cpu)
            {
                const kvg_result r = kvg_present__cpu_pixels(p, w, h, kvg_true);
                if (r != kvg_ok) return r;
                shown = kvg_present__metal_upload(p->layer, p->queue, w, h, scale, p->pixels, (size_t)w * 4u, capture);
            }
            else shown = kvg_present__metal_frame(p->layer, p->queue, w, h, scale, kvg_present__metal_encode, p, capture);
            p->shown_width = w, p->shown_height = h;
            if (capture != NULL && shown > 0)
            {
                // (BGRA to RGBA)
                for (size_t i = 0; i < (size_t)w * (size_t)h * 4u; i += 4u)
                {
                    const unsigned char t = capture[i];
                    capture[i] = capture[i + 2u], capture[i + 2u] = t;
                }
                p->capture_done[0] = 1;
            }
            return shown < 0 ? kvg_error : kvg_ok;
        }
#endif
#ifdef KOI_WEBGPU
        case kvg_present_webgpu:
            if (p->kind == kvg_present_cpu)
            {
                const kvg_bool bgra = p->format == WGPUTextureFormat_BGRA8Unorm || p->format == WGPUTextureFormat_BGRA8UnormSrgb;
                const kvg_result r = kvg_present__cpu_pixels(p, w, h, bgra);
                if (r != kvg_ok) return r;
            }
            return kvg_present__webgpu_frame(p, w, h);
#endif
#ifdef KOI_GLES30
        case kvg_present_gl:
            return kvg_present__gl_frame(p, w, h);
#endif
        default:
            return kvg_error;
    }
}
