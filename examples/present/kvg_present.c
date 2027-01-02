// kvg_present (kvg_present.h): Metal through kvg_present_metal.m's layer,
// WebGPU through a surface on the window, its device the program's own
// (made here, with what koi asks for) and handed to koi; Vulkan the same
// way, through a swapchain (on macOS, MoltenVK's, on the same layer); GL
// through the window's own context; the CPU's pixels through either of the
// first two.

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
#ifdef KOI_VULKAN
#   include <dlfcn.h>
#   ifdef __APPLE__
#       include <vulkan/vulkan_metal.h>
#   endif
#endif

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#ifdef __APPLE__
void * kvg_present__metal_layer(GLFWwindow * window, void * device);
void kvg_present__metal_scale(void * layer, double scale);
void * kvg_present__metal_hdr(GLFWwindow * window, void * layer, int hdr);
void kvg_present__metal_display(GLFWwindow * window, int * wide_gamut, double * headroom, double * potential);
int kvg_present__metal_frame(void * layer, void * queue, int width, int height, double scale,
    int (* encode)(void * command_buffer, void * texture, void * user), void * user, unsigned char * capture);
int kvg_present__metal_upload(void * layer, void * queue, int width, int height, double scale, const void * bgra, size_t stride,
    unsigned char * capture);
#endif

#ifdef KOI_VULKAN
// what's loaded of Vulkan (instance functions, through the loader's
// vkGetInstanceProcAddr)
#define KVG_PRESENT__VK_FNS(X) \
    X(vkDestroyInstance) X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties) \
    X(vkGetPhysicalDeviceQueueFamilyProperties) \
    X(vkCreateDevice) X(vkDestroyDevice) X(vkGetDeviceQueue) X(vkDeviceWaitIdle) X(vkDestroySurfaceKHR) \
    X(vkGetPhysicalDeviceSurfaceSupportKHR) X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) \
    X(vkGetPhysicalDeviceSurfaceFormatsKHR) X(vkCreateSwapchainKHR) X(vkDestroySwapchainKHR) X(vkGetSwapchainImagesKHR) \
    X(vkAcquireNextImageKHR) X(vkQueuePresentKHR) X(vkCreateImageView) X(vkDestroyImageView) X(vkCreateCommandPool) \
    X(vkDestroyCommandPool) X(vkAllocateCommandBuffers) X(vkResetCommandBuffer) X(vkBeginCommandBuffer) \
    X(vkEndCommandBuffer) X(vkCmdPipelineBarrier) X(vkCmdCopyImageToBuffer) X(vkCreateSemaphore) X(vkDestroySemaphore) \
    X(vkCreateFence) X(vkDestroyFence) X(vkWaitForFences) X(vkResetFences)
#define KVG_PRESENT__VK_FRAMES 2u
#define KVG_PRESENT__VK_IMAGES 8u
typedef struct kvg_present__vk
{
    void * library;
    PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr;
#define KVG_PRESENT__VK_DECLARE(name) PFN_##name name;
    KVG_PRESENT__VK_FNS(KVG_PRESENT__VK_DECLARE)
#undef KVG_PRESENT__VK_DECLARE
    VkInstance instance;
    VkPhysicalDevice physical;
    VkDevice device;
    uint32_t family;
    VkQueue queue;
    VkSurfaceKHR surface;
    VkSwapchainKHR swapchain;
    VkSurfaceFormatKHR format;
    VkImageUsageFlags usage;
    uint32_t images_n;
    VkImage images[KVG_PRESENT__VK_IMAGES];
    VkImageView views[KVG_PRESENT__VK_IMAGES];
    // signalled as an image is drawn (one an image: it's waited for as it's
    // presented), and as a frame's image is acquired (one a frame in flight)
    VkSemaphore drawn[KVG_PRESENT__VK_IMAGES];
    VkCommandPool pool;
    VkCommandBuffer commands[KVG_PRESENT__VK_FRAMES];
    VkFence fences[KVG_PRESENT__VK_FRAMES];
    VkSemaphore acquired[KVG_PRESENT__VK_FRAMES];
    uint32_t frame;
    // what koi asks of the device (its feature chain points into it, so it
    // stays here, unmoved)
    koiv_device_config config;
    // the capture's buffer (koi's) and its size
    koi_dptr(void) capture;
    size_t capture_size;
} kvg_present__vk;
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
    // the cursor's shape asked for (a GLFW standard cursor's: 0 the
    // arrow) and shown, the standard cursors made, and the main thread's
    int cursor, cursor_shown;
    GLFWcursor * cursors[16];
    pthread_t main;
    double scale;
    int shown_width, shown_height;
    // the encoding the window's images take (sRGB for UNORM ones; linear
    // for an HDR layer's halves), and whether it's HDR
    kvg_encoding encoding;
    kvg_bool hdr;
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
#ifdef KOI_VULKAN
    kvg_present__vk vk;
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

/* ---- Vulkan ---- */

#ifdef KOI_VULKAN

// the loader, found where koi finds it (on macOS: with MoltenVK, also where
// Homebrew and the Vulkan SDK put it, which dlopen doesn't search)
static kvg_bool kvg_present__vk_load(kvg_present__vk * const v)
{
#ifdef __APPLE__
    static const char * const names[] = {
        "libvulkan.1.dylib", "libvulkan.dylib", "/opt/homebrew/lib/libvulkan.1.dylib", "/usr/local/lib/libvulkan.1.dylib",
    };
#else
    static const char * const names[] = { "libvulkan.so.1", "libvulkan.so" };
#endif
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]) && v->library == NULL; i++) v->library = dlopen(names[i], RTLD_NOW | RTLD_LOCAL);
    if (v->library != NULL) *(void **)&v->vkGetInstanceProcAddr = dlsym(v->library, "vkGetInstanceProcAddr");
    return v->vkGetInstanceProcAddr != NULL;
}

static kvg_bool kvg_present__vk_has(const VkExtensionProperties * const e, const uint32_t n, const char * const name)
{
    for (uint32_t i = 0; i < n; i++)
    {
        if (strcmp(e[i].extensionName, name) == 0) return kvg_true;
    }
    return kvg_false;
}

// the window's surface (macOS: on its CAMetalLayer, as Metal's is)
static VkResult kvg_present__vk_surface(kvg_present * const p)
{
    kvg_present__vk * const v = &p->vk;
#ifdef __APPLE__
    PFN_vkCreateMetalSurfaceEXT create = (PFN_vkCreateMetalSurfaceEXT)v->vkGetInstanceProcAddr(v->instance, "vkCreateMetalSurfaceEXT");
    p->layer = kvg_present__metal_layer(p->window, NULL);
    if (create == NULL || p->layer == NULL) return VK_ERROR_EXTENSION_NOT_PRESENT;
    VkMetalSurfaceCreateInfoEXT info = { .sType = VK_STRUCTURE_TYPE_METAL_SURFACE_CREATE_INFO_EXT, .pLayer = p->layer };
    return create(v->instance, &info, NULL, &v->surface);
#else
    return glfwCreateWindowSurface(v->instance, p->window, NULL, &v->surface);
#endif
}

// an instance with the window's surfaces (and MoltenVK's portability
// enumeration), a device that shows in it with a queue that draws, computes
// and presents, what koi asks for of it (koiv_device_config_get) and a
// swapchain, and koi's context on it (told what's enabled)
static kvg_result kvg_present__vulkan(kvg_present * const p)
{
    kvg_present__vk * const v = &p->vk;
    if (!kvg_present__vk_load(v))
    {
        fprintf(stderr, "kvg_present: no Vulkan loader%s\n",
#ifdef __APPLE__
            " (libvulkan.1.dylib, with MoltenVK: brew install molten-vk vulkan-loader)"
#else
            " (libvulkan.so.1)"
#endif
        );
        return kvg_error;
    }
    PFN_vkCreateInstance create_instance = (PFN_vkCreateInstance)v->vkGetInstanceProcAddr(NULL, "vkCreateInstance");
    PFN_vkEnumerateInstanceExtensionProperties instance_extensions =
        (PFN_vkEnumerateInstanceExtensionProperties)v->vkGetInstanceProcAddr(NULL, "vkEnumerateInstanceExtensionProperties");
    if (create_instance == NULL || instance_extensions == NULL) return kvg_error;

    const char * extensions[16];
    uint32_t extensions_n = 0;
#ifdef __APPLE__
    extensions[extensions_n++] = VK_KHR_SURFACE_EXTENSION_NAME;
    extensions[extensions_n++] = VK_EXT_METAL_SURFACE_EXTENSION_NAME;
#else
    uint32_t glfw_n = 0;
    const char ** const glfw = glfwGetRequiredInstanceExtensions(&glfw_n);
    if (glfw == NULL) return kvg_error;
    for (uint32_t i = 0; i < glfw_n && extensions_n < 14u; i++) extensions[extensions_n++] = glfw[i];
#endif
    VkInstanceCreateInfo ii = { .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
    uint32_t n = 0;
    instance_extensions(NULL, &n, NULL);
    VkExtensionProperties * const ie = (VkExtensionProperties *)calloc(n > 0u ? n : 1u, sizeof(VkExtensionProperties));
    if (ie == NULL) return kvg_alloc;
    instance_extensions(NULL, &n, ie);
    if (kvg_present__vk_has(ie, n, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME))
    {
        extensions[extensions_n++] = VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME;
        ii.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
    }
    free(ie);
    const VkApplicationInfo app = { .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "kvg_present", .apiVersion = VK_API_VERSION_1_3 };
    ii.pApplicationInfo = &app;
    ii.enabledExtensionCount = extensions_n;
    ii.ppEnabledExtensionNames = extensions;
    VkResult vr = create_instance(&ii, NULL, &v->instance);
    if (vr != VK_SUCCESS)
    {
        fprintf(stderr, "kvg_present: vkCreateInstance failed (%d)\n", (int)vr);
        return kvg_error;
    }
#define KVG_PRESENT__VK_LOAD(name) v->name = (PFN_##name)v->vkGetInstanceProcAddr(v->instance, #name); if (v->name == NULL) return kvg_error;
    KVG_PRESENT__VK_FNS(KVG_PRESENT__VK_LOAD)
#undef KVG_PRESENT__VK_LOAD
    vr = kvg_present__vk_surface(p);
    if (vr != VK_SUCCESS)
    {
        fprintf(stderr, "kvg_present: no Vulkan surface on the window (%d)\n", (int)vr);
        return kvg_error;
    }

    // the device: one koi runs on (discrete first), with a queue that
    // draws, computes and shows in the window
    VkPhysicalDevice devices[16];
    n = 16u;
    v->vkEnumeratePhysicalDevices(v->instance, &n, devices);
    int best = -1, best_score = -1;
    uint32_t best_family = 0;
    for (uint32_t i = 0; i < n; i++)
    {
        if (koiv_device_config_get(v->instance, devices[i], &v->config) != KOI_SUCCESS) continue;
        VkPhysicalDeviceProperties props;
        v->vkGetPhysicalDeviceProperties(devices[i], &props);
        VkQueueFamilyProperties families[32];
        uint32_t families_n = 32u;
        v->vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &families_n, families);
        for (uint32_t f = 0; f < families_n; f++)
        {
            VkBool32 shows = VK_FALSE;
            v->vkGetPhysicalDeviceSurfaceSupportKHR(devices[i], f, v->surface, &shows);
            const VkQueueFlags want = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
            if (!shows || (families[f].queueFlags & want) != want) continue;
            const int score = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3 :
                props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2 : 1;
            if (score > best_score) best = (int)i, best_score = score, best_family = f;
            break;
        }
    }
    if (best < 0)
    {
        fprintf(stderr, "kvg_present: no Vulkan device koi runs on that shows in the window\n");
        return kvg_error;
    }
    v->physical = devices[best];
    v->family = best_family;

    // what koi enables (its extensions and features, as koiv_init's
    // device has them), and the swapchain's extension
    if (koiv_device_config_get(v->instance, v->physical, &v->config) != KOI_SUCCESS) return kvg_error;
    const char * device_extensions[16];
    uint32_t device_extensions_n = 0;
    kvg_bool swapchain = kvg_false;
    for (uint32_t i = 0; i < v->config.extension_count && device_extensions_n < 15u; i++)
    {
        device_extensions[device_extensions_n++] = v->config.extensions[i];
        if (strcmp(v->config.extensions[i], VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0) swapchain = kvg_true;
    }
    if (!swapchain) device_extensions[device_extensions_n++] = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    const float priority = 1.0f;
    const VkDeviceQueueCreateInfo qi = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = v->family, .queueCount = 1, .pQueuePriorities = &priority,
    };
    const VkDeviceCreateInfo di = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &v->config.features, .queueCreateInfoCount = 1, .pQueueCreateInfos = &qi,
        .enabledExtensionCount = device_extensions_n, .ppEnabledExtensionNames = device_extensions,
    };
    vr = v->vkCreateDevice(v->physical, &di, NULL, &v->device);
    if (vr != VK_SUCCESS)
    {
        fprintf(stderr, "kvg_present: vkCreateDevice failed (%d)\n", (int)vr);
        return kvg_error;
    }
    v->vkGetDeviceQueue(v->device, v->family, 0, &v->queue);

    // its format: an 8-bit UNORM one (koivg encodes sRGB into it), else the
    // surface's first (an sRGB one: written linear, it encodes itself)
    VkSurfaceFormatKHR formats[64];
    n = 64u;
    v->vkGetPhysicalDeviceSurfaceFormatsKHR(v->physical, v->surface, &n, formats);
    if (n == 0u) return kvg_error;
    v->format = formats[0];
    for (uint32_t i = 0; i < n; i++)
    {
        if ((formats[i].format == VK_FORMAT_B8G8R8A8_UNORM || formats[i].format == VK_FORMAT_R8G8B8A8_UNORM) &&
            formats[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
        {
            v->format = formats[i];
            break;
        }
    }
    p->encoding = v->format.format == VK_FORMAT_B8G8R8A8_SRGB || v->format.format == VK_FORMAT_R8G8B8A8_SRGB ?
        kvg_encoding_linear : kvg_encoding_srgb;
    v->usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

    const VkCommandPoolCreateInfo pi = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
        .queueFamilyIndex = v->family,
    };
    if (v->vkCreateCommandPool(v->device, &pi, NULL, &v->pool) != VK_SUCCESS) return kvg_error;
    const VkCommandBufferAllocateInfo ai = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = v->pool, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
        .commandBufferCount = KVG_PRESENT__VK_FRAMES,
    };
    if (v->vkAllocateCommandBuffers(v->device, &ai, v->commands) != VK_SUCCESS) return kvg_error;
    const VkSemaphoreCreateInfo si = { .sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
    const VkFenceCreateInfo fi = { .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT };
    for (uint32_t i = 0; i < KVG_PRESENT__VK_FRAMES; i++)
    {
        if (v->vkCreateSemaphore(v->device, &si, NULL, &v->acquired[i]) != VK_SUCCESS) return kvg_error;
        if (v->vkCreateFence(v->device, &fi, NULL, &v->fences[i]) != VK_SUCCESS) return kvg_error;
    }
    for (uint32_t i = 0; i < KVG_PRESENT__VK_IMAGES; i++)
    {
        if (v->vkCreateSemaphore(v->device, &si, NULL, &v->drawn[i]) != VK_SUCCESS) return kvg_error;
    }
    const koiv_context_options co = {
        .enabled_extension_count = device_extensions_n, .enabled_extensions = device_extensions, .enabled_features = &v->config.features,
    };
    return koiv_context_create2(v->instance, v->physical, v->device, v->family, &co, &p->context) == KOI_SUCCESS ? kvg_ok : kvg_error;
}

static void kvg_present__vk_release_swapchain(kvg_present__vk * const v, const kvg_bool swapchain)
{
    for (uint32_t i = 0; i < v->images_n; i++)
    {
        if (v->views[i] != VK_NULL_HANDLE) v->vkDestroyImageView(v->device, v->views[i], NULL);
        v->views[i] = VK_NULL_HANDLE;
    }
    v->images_n = 0;
    if (swapchain && v->swapchain != VK_NULL_HANDLE) v->vkDestroySwapchainKHR(v->device, v->swapchain, NULL);
    if (swapchain) v->swapchain = VK_NULL_HANDLE;
}

// the swapchain (made again at width by height, from the old one), FIFO
static kvg_result kvg_present__vk_configure(kvg_present * const p, const int width, const int height)
{
    kvg_present__vk * const v = &p->vk;
    // (the old one's images, nothing drawing into them)
    v->vkDeviceWaitIdle(v->device);
    kvg_present__vk_release_swapchain(v, kvg_false);
    VkSurfaceCapabilitiesKHR caps;
    if (v->vkGetPhysicalDeviceSurfaceCapabilitiesKHR(v->physical, v->surface, &caps) != VK_SUCCESS) return kvg_error;
    uint32_t images = caps.minImageCount + 1u;
    if (caps.maxImageCount > 0u && images > caps.maxImageCount) images = caps.maxImageCount;
    if (images > KVG_PRESENT__VK_IMAGES) images = KVG_PRESENT__VK_IMAGES;
    const VkCompositeAlphaFlagBitsKHR alpha = (caps.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR) != 0u ?
        VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR : VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR;
    const VkSwapchainKHR old = v->swapchain;
    const VkSwapchainCreateInfoKHR ci = {
        .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR, .surface = v->surface, .minImageCount = images,
        .imageFormat = v->format.format, .imageColorSpace = v->format.colorSpace,
        .imageExtent = { (uint32_t)width, (uint32_t)height }, .imageArrayLayers = 1,
        .imageUsage = v->usage & caps.supportedUsageFlags, .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE,
        .preTransform = caps.currentTransform, .compositeAlpha = alpha, .presentMode = VK_PRESENT_MODE_FIFO_KHR,
        .clipped = VK_TRUE, .oldSwapchain = old,
    };
    const VkResult vr = v->vkCreateSwapchainKHR(v->device, &ci, NULL, &v->swapchain);
    if (old != VK_NULL_HANDLE) v->vkDestroySwapchainKHR(v->device, old, NULL);
    if (vr != VK_SUCCESS)
    {
        v->swapchain = VK_NULL_HANDLE;
        return kvg_error;
    }
    v->images_n = KVG_PRESENT__VK_IMAGES;
    v->vkGetSwapchainImagesKHR(v->device, v->swapchain, &v->images_n, v->images);
    for (uint32_t i = 0; i < v->images_n; i++)
    {
        const VkImageViewCreateInfo vi = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = v->images[i], .viewType = VK_IMAGE_VIEW_TYPE_2D,
            .format = v->format.format, .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
        };
        if (v->vkCreateImageView(v->device, &vi, NULL, &v->views[i]) != VK_SUCCESS) return kvg_error;
    }
    p->shown_width = width, p->shown_height = height;
    return kvg_ok;
}

static void kvg_present__vk_barrier(const kvg_present__vk * const v, const VkCommandBuffer commands, const VkImage image,
    const VkImageLayout from, const VkImageLayout to, const VkPipelineStageFlags src_stage, const VkAccessFlags src_access,
    const VkPipelineStageFlags dst_stage, const VkAccessFlags dst_access)
{
    const VkImageMemoryBarrier b = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = src_access, .dstAccessMask = dst_access,
        .oldLayout = from, .newLayout = to, .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = image, .subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 },
    };
    v->vkCmdPipelineBarrier(commands, src_stage, dst_stage, 0, 0, NULL, 0, NULL, 1, &b);
}

// koivg's frame into the swapchain's next image (in the layout koi draws
// in, then the one it's shown in), submitted on koi's queue, presented
static kvg_result kvg_present__vulkan_frame(kvg_present * const p, const int width, const int height)
{
    kvg_present__vk * const v = &p->vk;
    if (v->swapchain == VK_NULL_HANDLE || width != p->shown_width || height != p->shown_height)
    {
        if (kvg_present__vk_configure(p, width, height) != kvg_ok) return kvg_ok;
    }
#ifdef __APPLE__
    pthread_mutex_lock(&p->lock);
    const double scale = p->scale;
    pthread_mutex_unlock(&p->lock);
    kvg_present__metal_scale(p->layer, scale);
#endif
    const uint32_t frame = v->frame;
    v->vkWaitForFences(v->device, 1, &v->fences[frame], VK_TRUE, UINT64_MAX);
    uint32_t image = 0;
    VkResult vr = v->vkAcquireNextImageKHR(v->device, v->swapchain, UINT64_MAX, v->acquired[frame], VK_NULL_HANDLE, &image);
    if (vr == VK_ERROR_OUT_OF_DATE_KHR)
    {
        // (made again, and shown next frame)
        kvg_present__vk_configure(p, width, height);
        return kvg_ok;
    }
    if (vr != VK_SUCCESS && vr != VK_SUBOPTIMAL_KHR) return kvg_ok;
    v->vkResetFences(v->device, 1, &v->fences[frame]);

    // (a capture: a buffer of koi's, the image copied into it)
    const size_t capture_size = (size_t)width * (size_t)height * 4u;
    VkBuffer capture = VK_NULL_HANDLE;
    VkDeviceSize capture_offset = 0;
    if (p->capture != NULL)
    {
        if (v->capture_size < capture_size)
        {
            if (v->capture != NULL) koi_free(v->capture);
            v->capture = NULL, v->capture_size = 0;
            if (koi_malloc(&v->capture, capture_size) == KOI_SUCCESS) v->capture_size = capture_size;
        }
        if (v->capture != NULL) koiv_get_buffer(v->capture, &capture, &capture_offset);
    }

    const VkCommandBuffer commands = v->commands[frame];
    v->vkResetCommandBuffer(commands, 0);
    const VkCommandBufferBeginInfo bi = { .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT };
    v->vkBeginCommandBuffer(commands, &bi);
    kvg_present__vk_barrier(v, commands, v->images[image], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT);
    const kvg_result r = kvg_encode_vulkan(commands, v->images[image], v->views[image], v->format.format, (kvg_u32)width,
        (kvg_u32)height, 0u, p->encoding);
    if (capture != VK_NULL_HANDLE)
    {
        kvg_present__vk_barrier(v, commands, v->images[image], VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
            VK_ACCESS_TRANSFER_READ_BIT);
        const VkBufferImageCopy copy = {
            .bufferOffset = capture_offset, .imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
            .imageExtent = { (uint32_t)width, (uint32_t)height, 1u },
        };
        v->vkCmdCopyImageToBuffer(commands, v->images[image], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, capture, 1, &copy);
        const VkMemoryBarrier host = {
            .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
            .dstAccessMask = VK_ACCESS_HOST_READ_BIT | VK_ACCESS_MEMORY_READ_BIT,
        };
        v->vkCmdPipelineBarrier(commands, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT | VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0,
            1, &host, 0, NULL, 0, NULL);
        kvg_present__vk_barrier(v, commands, v->images[image], VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
            VK_PIPELINE_STAGE_TRANSFER_BIT, 0, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0);
    }
    else
    {
        kvg_present__vk_barrier(v, commands, v->images[image], VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
            VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0);
    }
    v->vkEndCommandBuffer(commands);
    const VkPipelineStageFlags wait = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    const VkSubmitInfo submit = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .waitSemaphoreCount = 1, .pWaitSemaphores = &v->acquired[frame],
        .pWaitDstStageMask = &wait, .commandBufferCount = 1, .pCommandBuffers = &commands, .signalSemaphoreCount = 1,
        .pSignalSemaphores = &v->drawn[image],
    };
    if (koiv_queue_submit(1, &submit, v->fences[frame]) != KOI_SUCCESS) return kvg_error;
    const VkPresentInfoKHR present = {
        .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, .waitSemaphoreCount = 1, .pWaitSemaphores = &v->drawn[image],
        .swapchainCount = 1, .pSwapchains = &v->swapchain, .pImageIndices = &image,
    };
    vr = v->vkQueuePresentKHR(v->queue, &present);
    v->frame = (frame + 1u) % KVG_PRESENT__VK_FRAMES;
    // (made again next frame)
    if (vr == VK_ERROR_OUT_OF_DATE_KHR) p->shown_width = 0;
    if (capture != VK_NULL_HANDLE)
    {
        v->vkWaitForFences(v->device, 1, &v->fences[frame], VK_TRUE, UINT64_MAX);
        if (koi_memcpy(p->capture, v->capture, capture_size) == KOI_SUCCESS)
        {
            // (BGRA to RGBA)
            if (v->format.format == VK_FORMAT_B8G8R8A8_UNORM || v->format.format == VK_FORMAT_B8G8R8A8_SRGB)
            {
                for (size_t i = 0; i < capture_size; i += 4u)
                {
                    const unsigned char t = p->capture[i];
                    p->capture[i] = p->capture[i + 2u], p->capture[i + 2u] = t;
                }
            }
            p->capture_done[0] = 1;
        }
    }
    return r;
}

// (on the thread that drew: koi's capture buffer freed, and nothing left
// drawing)
static void kvg_present__vulkan_detach(kvg_present * const p)
{
    kvg_present__vk * const v = &p->vk;
    if (v->device != VK_NULL_HANDLE) v->vkDeviceWaitIdle(v->device);
    if (v->capture != NULL) koi_free(v->capture);
    v->capture = NULL, v->capture_size = 0;
}

static void kvg_present__vulkan_destroy(kvg_present * const p)
{
    kvg_present__vk * const v = &p->vk;
    if (v->device != VK_NULL_HANDLE)
    {
        v->vkDeviceWaitIdle(v->device);
        kvg_present__vk_release_swapchain(v, kvg_true);
        for (uint32_t i = 0; i < KVG_PRESENT__VK_FRAMES; i++)
        {
            if (v->acquired[i] != VK_NULL_HANDLE) v->vkDestroySemaphore(v->device, v->acquired[i], NULL);
            if (v->fences[i] != VK_NULL_HANDLE) v->vkDestroyFence(v->device, v->fences[i], NULL);
        }
        for (uint32_t i = 0; i < KVG_PRESENT__VK_IMAGES; i++)
        {
            if (v->drawn[i] != VK_NULL_HANDLE) v->vkDestroySemaphore(v->device, v->drawn[i], NULL);
        }
        if (v->pool != VK_NULL_HANDLE) v->vkDestroyCommandPool(v->device, v->pool, NULL);
        v->vkDestroyDevice(v->device, NULL);
    }
    if (v->surface != VK_NULL_HANDLE) v->vkDestroySurfaceKHR(v->instance, v->surface, NULL);
    // (its functions loaded, unless that's what failed)
    if (v->instance != VK_NULL_HANDLE && v->vkDestroyInstance != NULL) v->vkDestroyInstance(v->instance, NULL);
    // (the loader stays: koi's is the same library, and may yet be used)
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
    p->main = pthread_self();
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
#ifdef KOI_VULKAN
        case kvg_present_vulkan:
            r = kvg_present__vulkan(p);
            break;
#endif
#ifdef KOI_GLES30
        case kvg_present_gl:
            // (its context made where it draws: kvg_present_attach)
            r = kvg_ok;
            break;
#endif
        default:
            fprintf(stderr, "kvg_present: this build can't show koivg on %s\n", kvg_present_name(p->kind));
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
#ifdef KOI_VULKAN
    if (p->kind == kvg_present_vulkan) kvg_present__vulkan_detach(p);
#endif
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
#ifdef KOI_VULKAN
    if (p->kind == kvg_present_vulkan) kvg_present__vulkan_destroy(p);
#endif
#ifdef KOI_WEBGPU
    if (p->wqueue != NULL) wgpuQueueRelease(p->wqueue);
    if (p->device != NULL) wgpuDeviceRelease(p->device);
    if (p->adapter != NULL) wgpuAdapterRelease(p->adapter);
    if (p->instance != NULL) wgpuInstanceRelease(p->instance);
#endif
    for (int i = 0; i < 16; i++) if (p->cursors[i] != NULL) glfwDestroyCursor(p->cursors[i]);
    free(p->pixels);
    pthread_mutex_destroy(&p->lock);
    free(p);
}

// a CSS cursor's GLFW standard shape (0: the arrow); GLFW 3.3's where 3.4's
// aren't
static int kvg_present__cursor_shape(const char * const css)
{
    static const struct { const char * name; int shape; } shapes[] = {
        { "text", GLFW_IBEAM_CURSOR }, { "crosshair", GLFW_CROSSHAIR_CURSOR },
#ifdef GLFW_POINTING_HAND_CURSOR
        { "pointer", GLFW_POINTING_HAND_CURSOR }, { "grab", GLFW_POINTING_HAND_CURSOR }, { "grabbing", GLFW_POINTING_HAND_CURSOR },
        { "move", GLFW_RESIZE_ALL_CURSOR }, { "not-allowed", GLFW_NOT_ALLOWED_CURSOR },
        { "ew-resize", GLFW_RESIZE_EW_CURSOR }, { "ns-resize", GLFW_RESIZE_NS_CURSOR },
        { "nwse-resize", GLFW_RESIZE_NWSE_CURSOR }, { "nesw-resize", GLFW_RESIZE_NESW_CURSOR },
#else
        { "pointer", GLFW_HAND_CURSOR }, { "grab", GLFW_HAND_CURSOR }, { "grabbing", GLFW_HAND_CURSOR },
        { "ew-resize", GLFW_HRESIZE_CURSOR }, { "ns-resize", GLFW_VRESIZE_CURSOR },
#endif
    };
    for (size_t i = 0; css != NULL && i < sizeof(shapes) / sizeof(shapes[0]); i++) if (strcmp(css, shapes[i].name) == 0) return shapes[i].shape;
    return 0;
}

void kvg_present_update_cursor(kvg_present * const p)
{
    if (p == NULL) return;
    pthread_mutex_lock(&p->lock);
    const int shape = p->cursor;
    pthread_mutex_unlock(&p->lock);
    if (shape == p->cursor_shown) return;
    p->cursor_shown = shape;
    GLFWcursor * cursor = NULL;
    if (shape != 0)
    {
        // (made once: GLFW's shapes are 0x36001 on)
        const int at = (shape - GLFW_ARROW_CURSOR) & 15;
        if (p->cursors[at] == NULL) p->cursors[at] = glfwCreateStandardCursor(shape);
        cursor = p->cursors[at];
    }
    glfwSetCursor(p->window, cursor);
}

void kvg_present_cursor(kvg_present * const p, const char * const css)
{
    if (p == NULL) return;
    const int shape = kvg_present__cursor_shape(css);
    pthread_mutex_lock(&p->lock);
    const int was = p->cursor;
    p->cursor = shape;
    pthread_mutex_unlock(&p->lock);
    if (shape == was) return;
    // (GLFW's cursors are the main thread's: woken to show it)
    if (pthread_equal(pthread_self(), p->main)) kvg_present_update_cursor(p);
    else glfwPostEmptyEvent();
}

kvg_result kvg_present_set_hdr(kvg_present * const p, const kvg_bool hdr)
{
#if defined(__APPLE__) && defined(KOI_METAL)
    void * const layer = p->kind == kvg_present_metal && p->layer != NULL ? kvg_present__metal_hdr(p->window, p->layer, hdr ? 1 : 0) : NULL;
    if (layer != NULL)
    {
        p->layer = layer;
        p->encoding = hdr ? kvg_encoding_linear : kvg_encoding_srgb;
        p->hdr = hdr;
        return kvg_ok;
    }
#endif
    return hdr ? kvg_error : kvg_ok;
}

kvg_bool kvg_present_hdr(const kvg_present * const p) { return p->hdr; }

void kvg_present_display(const kvg_present * const p, kvg_bool * const wide_gamut, float * const headroom, float * const potential)
{
    int wide = 0;
    double now = 1, most = 1;
#if defined(__APPLE__) && defined(KOI_METAL)
    kvg_present__metal_display(p->window, &wide, &now, &most);
#else
    (void)p;
#endif
    if (wide_gamut != NULL) *wide_gamut = wide ? kvg_true : kvg_false;
    if (headroom != NULL) *headroom = (float)now;
    if (potential != NULL) *potential = (float)most;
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
#ifdef KOI_VULKAN
        case kvg_present_vulkan:
            return kvg_present__vulkan_frame(p, w, h);
#endif
#ifdef KOI_GLES30
        case kvg_present_gl:
            return kvg_present__gl_frame(p, w, h);
#endif
        default:
            return kvg_error;
    }
}
