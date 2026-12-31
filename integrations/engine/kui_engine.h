// Copyright (C) 2026 Hollin Wilkins
// SPDX-License-Identifier: Zlib

#ifndef KUI_ENGINE_H
#define KUI_ENGINE_H

/*

kui_engine.h v0.1.0 - kui JSX apps drawn into a game engine's textures
by Hollin Wilkins

WHAT DOES THIS LIBRARY DO?
    Hosts kui JSX apps (kuijs.h) in a game engine with a thread of its own
    for drawing (Unity's render thread, Godot's rendering server): koivg on
    the engine's own GPU device and queue, each app drawn into a texture the
    engine owns, which the engine shows (premultiplied alpha) where it
    likes. The engine's main thread makes apps and gives them their input,
    data, scale and time; the drawing thread opens them, runs them (kuijs,
    then kui_update) and draws them, so an app's JS runs there too. Plain C
    with handles, for an engine's bindings (C#'s P/Invoke).

USING IT
    // any thread, once: koivg's largest frame and its default font
    kue_configure(4096, 4096, ttf, ttf_len, "Open Sans");
    // the drawing thread, with the engine's device (before the first draw)
    kue_set_metal_device(device, queue);      // or _d3d11_, _vulkan_, _gl_device

    kue_app * app = kue_create("ui/hud.jsx");     // any thread
    kue_pointer(app, x, y, buttons);              // any thread
    kue_set_time(app, seconds);                   // any thread
    kue_draw_metal(app, texture);                 // the drawing thread (or
                                                  // kue_draw_d3d11, _vulkan,
                                                  // _gl)
    kue_destroy(app);                             // any thread

    A draw runs the app's frame and draws it into texture, its size the
    app's in pixels (kue_set_scale's pixels a px), cleared transparent:
    submitted to koi's queue (the engine's), ahead of anything the engine
    commits after it. An app opens at its first draw; a destroyed one closes
    at the next draw of any app (or kue_collect). Its errors go to
    kue_set_log's function (on the thread that met them) and kue_error.

    Coordinates are the texture's pixels from its top left; keys are kui's
    codes (KUI_KEY_*: GLFW's), modifiers GLFW's bits (1 Shift, 2 Control,
    4 Alt, 8 Super).

COMPILING & LINKING
    In one C file, after koivg's, layz's, kui's and kuijs's implementations
    (built with KOI_METAL, KOI_VULKAN, KOI_GLES30 (OpenGL ES 3, WebGL 2,
    desktop OpenGL 3.3), or KOI_D3D11: koicc's --koi-backends naming d3d11;
    on Linux, through DXVK; koivg on D3D11 and GL hybrid, its draws alone):
        #define KUI_ENGINE_IMPLEMENTATION
        #include "kui_engine.h"
    pthreads (Windows' threads later, with D3D12).

*/

#include <stddef.h>

// koivg's backend: hybrid on Direct3D 11 (the CPU's front end, the device's
// draws: no kernels, SM 5.0's limits and its compiles none of its), koi's
// elsewhere; KUE_HYBRID 1: hybrid on any device
#ifndef KUE_HYBRID
#   define KUE_HYBRID 0
#endif

#ifndef KUE_EXPORT
#   define KUE_EXPORT
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef struct kue_app kue_app;

// a message for the engine's log: level 0 info, 1 warning, 2 error
typedef void (* kue_log_fn)(void * user, int level, const char * message);

// koivg's settings, before its start (the first draw): its largest frame
// (textures past it cut off) and its default font (ttf copied; family: its
// name for CSS's font-family)
KUE_EXPORT int kue_configure(unsigned max_width, unsigned max_height, const void * ttf, size_t ttf_len, const char * family);
KUE_EXPORT void kue_set_log(kue_log_fn log, void * user);
// koivg's device: the engine's (id<MTLDevice>, id<MTLCommandQueue>); on
// the drawing thread, before the first draw
KUE_EXPORT int kue_set_metal_device(void * device, void * queue);
// or the engine's Direct3D 11 device (ID3D11Device, its immediate
// ID3D11DeviceContext: Unity's IUnityGraphicsD3D11's): koi records on that
// context in order, never flushing or presenting
KUE_EXPORT int kue_set_d3d11_device(void * device, void * context);
// or the engine's Vulkan device (Unity's IUnityGraphicsVulkan's): its
// VkInstance, VkPhysicalDevice and VkDevice, the VkQueue koi submits on and
// its family (in order after what the engine submitted before: an
// engine's own submitted first, as Unity's event flushing its command
// buffers; the engine not using it from another thread as koi does; NULL:
// the family's first), and what the device enabled, for koi's optional extensions
// (extensions copied; features, the pNext chain given to vkCreateDevice,
// kept till the first draw; NULL: what the physical device has). The
// device has what koi needs (koiv_device_config_get's: an engine adds it as
// it makes its device: Unity's vkCreateDevice intercepted)
KUE_EXPORT int kue_set_vulkan_device(void * instance, void * physical_device, void * device, void * queue, unsigned queue_family,
    const char * const * extensions, unsigned extensions_n, const void * features);
// what koi needs on a Vulkan device (koiv_device_config_get's), for an
// engine making it: the extensions to enable and the features (a pNext
// chain from a VkPhysicalDeviceFeatures2), both kept by kue (till the next
// call); 0: the device can't, or no Vulkan in this build
KUE_EXPORT int kue_vulkan_needs(void * instance, void * physical_device, const char * const ** extensions, unsigned * extensions_n,
    const void ** features);
// or the engine's GL context (OpenGL ES 3, WebGL 2: Unity's on the web; or
// desktop OpenGL 3.3 core), current on the drawing thread whenever kue
// draws; get_proc its GL loader (NULL: EGL's, or the web's). koi draws on it
// in order with the engine's GL calls, the context's state put back after
// each draw (koigles30_state_save's; not the filters and wraps of the
// textures it samples)
KUE_EXPORT int kue_set_gl_device(void * get_proc);
// a GL texture of the engine's: its name, its internal format (GL_RGBA8,
// GL_SRGB8_ALPHA8: sRGB, encoded as it's stored) and size
typedef struct kue_gl_texture
{
    unsigned name, internal_format, width, height;
} kue_gl_texture;
// a Vulkan image of the engine's: its VkImage, a 2D view of it (one mip and
// layer, in the format it's drawn or sampled as), that view's VkFormat and
// the image's size; in VK_IMAGE_LAYOUT_GENERAL while koivg uses it (Unity:
// AccessTexture's layout)
typedef struct kue_vulkan_image
{
    void * image, * view;
    unsigned format, width, height;
} kue_vulkan_image;
// koivg stopped (apps closed first), on the drawing thread: the engine's
// device going away
KUE_EXPORT void kue_shutdown(void);

// an app by its .jsx file (its @font-face and imports relative to it);
// watch: its files' changes load it again
KUE_EXPORT kue_app * kue_create(const char * path, int watch);
KUE_EXPORT void kue_destroy(kue_app * app);
// a layout file's component (.kui.jsx: kuilayout.h's) as the app: its
// props a host's fields (props_host; NULL: its samples), its events
// emitted (kue_take) when the layout doesn't handle them
KUE_EXPORT kue_app * kue_create_layout(const char * path, const char * component, const char * props_host, int watch);
// a file of the app's (its script, layout files, imports, fonts: an
// engine's assets), read before the disk's; one it's read already, given
// again: the app loaded again at its next frame
KUE_EXPORT void kue_set_file(kue_app * app, const char * path, const void * bytes, size_t len);
// the same, a layout file whatever its name (an engine's conversion: Unity's
// prefab as a layout, imported as "./Hud.prefab")
KUE_EXPORT void kue_set_layout_file(kue_app * app, const char * path, const void * bytes, size_t len);
// a sprite set of the engine's textures (CSS's sprite(name, sprite), as
// kui_add_texture_sprites: body @sprites' declarations, rects from its
// images' top left, "image n"), textures its native ones (id<MTLTexture>,
// ID3D11Texture2D, kue_vulkan_image *, kue_gl_texture *; kept by the engine
// while it's used:
// set again or dropped (body NULL)
// first), flags KUE_SPRITES_*; taken at its next frame
#define KUE_SPRITES_FLIP_Y 1u
#define KUE_SPRITES_NEAREST 2u
KUE_EXPORT void kue_set_sprites(kue_app * app, const char * name, const char * body, void * const * textures, unsigned textures_n, unsigned flags);
// its data: JSON (useData() in the app), taken at its next frame
KUE_EXPORT void kue_set_data(kue_app * app, const char * json, size_t len);
// a host's value (JSON: useHost(name), a layout's host bindings), taken at
// its next frame; applied: the last set (kue_take's seq) the engine has
// written into the value, the later ones kept over it
KUE_EXPORT void kue_set_host(kue_app * app, const char * name, const char * json, size_t len, unsigned applied);
// what the app did for the engine since the last take, as JSON:
// {"sets":[{"seq":n,"host":"player","fields":{...}}...],"events":[["pick",[2]]...]}
// into buffer (its length returned; past capacity: nothing taken, the
// length it needs returned)
KUE_EXPORT size_t kue_take(kue_app * app, char * buffer, size_t capacity);
// pixels a px (1: the texture's pixels; 2: laid out at half its size)
KUE_EXPORT void kue_set_scale(kue_app * app, float scale);
// the part of the texture it draws (pixels from its top left; 0: all of
// it): a window's size in a texture kept larger as it's resized
KUE_EXPORT void kue_set_size(kue_app * app, unsigned width, unsigned height);
// a plane seen through a camera: the app laid out at width by height px and
// drawn through h (a homography by rows, as kvg_projection's: its px onto
// the texture's pixels; only where w > 0), the pointer (the texture's
// pixels) mapped back through it; at the texture's pixels' resolution (a
// panel on a quad in a game's world, its pixels the screen's). NULL: none
KUE_EXPORT void kue_set_projection(kue_app * app, const float * h, unsigned width, unsigned height);
// the engine's clock (seconds): frames' times from it
KUE_EXPORT void kue_set_time(kue_app * app, double seconds);

// input (any thread): the pointer (buttons: bit 0 left, 1 right, 2 middle;
// a press and release between frames still a click), the wheel's delta (px),
// a key's press (action 0), repeat (1) or release (2), text typed, the
// modifiers held
KUE_EXPORT void kue_pointer(kue_app * app, float x, float y, unsigned buttons);
KUE_EXPORT void kue_wheel(kue_app * app, float dx, float dy);
KUE_EXPORT void kue_key(kue_app * app, unsigned key, unsigned mods, int action);
KUE_EXPORT void kue_text(kue_app * app, unsigned codepoint);
KUE_EXPORT void kue_mods(kue_app * app, unsigned mods);

// what the last frame says (any thread): kui's cursor's name ("default",
// "pointer", "text", ...), whether the pointer's over the app's elements
// (or dragging in it: the engine's to leave it), its last error ("" none)
KUE_EXPORT const char * kue_cursor(kue_app * app);
KUE_EXPORT int kue_wants_pointer(kue_app * app);
// whether the app takes a key (kue_key's key and mods) as its last frame
// left it: a text field focused, something focused, a shortcut it asked
// for (kui_keys_take's); 0: the engine's own (its menus: Cmd+Q)
KUE_EXPORT int kue_takes_key(kue_app * app, unsigned key, unsigned mods);
KUE_EXPORT size_t kue_error(kue_app * app, char * buffer, size_t capacity);
// frames drawn
KUE_EXPORT unsigned kue_frames(kue_app * app);

// the drawing thread: the app's frame into texture (koi's, or Metal's
// id<MTLTexture>); 0 failed
#ifdef KOI_H
KUE_EXPORT int kue_draw(kue_app * app, koi_texture * texture);
#endif
KUE_EXPORT int kue_draw_metal(kue_app * app, void * texture);
// into a Direct3D 11 texture (ID3D11Texture2D: Unity's GetNativeTexturePtr),
// a render target; a typeless one viewed as sRGB (srgb) or UNORM
KUE_EXPORT int kue_draw_d3d11(kue_app * app, void * texture, int srgb);
// into a Vulkan image (a color attachment: its view's format sRGB, encoded
// as it's stored)
KUE_EXPORT int kue_draw_vulkan(kue_app * app, const kue_vulkan_image * target);
// into a GL texture (a color attachment)
KUE_EXPORT int kue_draw_gl(kue_app * app, const kue_gl_texture * target);
// destroyed apps closed
KUE_EXPORT void kue_collect(void);

#ifdef __cplusplus
}
#endif

#endif // KUI_ENGINE_H

#ifdef KUI_ENGINE_IMPLEMENTATION
#ifndef KUI_ENGINE_IMPLEMENTED
#define KUI_ENGINE_IMPLEMENTED

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define KUE__KEYS 64
// a Vulkan device's extensions kept, at most
#define KUE__VK_EXTENSIONS 32
#define KUE__WATCH 64

struct kue_app
{
    kue_app * next;
    pthread_mutex_t lock;
    // the engine's (locked)
    float mouse_x, mouse_y;
    unsigned buttons, pressed, mods;
    float wheel_x, wheel_y;
    layz_key keys[KUE__KEYS];
    unsigned keys_n;
    char * data;
    size_t data_n;
    float scale;
    unsigned width, height;
    // its projection (kue_set_projection's), its size
    int projected;
    float projection[9];
    unsigned projected_w, projected_h;
    // its last frame's keys (kue_takes_key's)
    kui_keys taken;
    double time;
    int destroyed;
    // hosts' values to push (locked), and what's for the engine (locked):
    // sets' and events' JSON items, comma-separated
    struct kue__host { char * name, * json; size_t len; unsigned applied; int pushed; } * hosts;
    unsigned hosts_n, hosts_cap;
    struct kue__text { char * s; size_t n, cap; } out_sets, out_events;
    // the engine's files (locked): read since given (read), one read given
    // again (files_changed)
    struct kue__file { char * path, * bytes; size_t len; int read, layout; } * files;
    unsigned files_n, files_cap;
    int files_changed;
    // sprite sets (locked): given (body, native textures), and wrapped
    // (the drawing thread's: koi's textures of them, while they're kui's)
    // (flip: its KUE_SPRITES_* flags)
    struct kue__sprites { char * name, * body; void ** natives; unsigned n; int flip, given; koi_texture ** wrapped; unsigned wrapped_n; } * sprites;
    unsigned sprites_n, sprites_cap;
    // the last frame's (locked)
    char cursor[32];
    int wants;
    char error[512];
    unsigned frames;
    // the drawing thread's: sets not yet in the engine's values (by seq)
    struct kue__set { unsigned seq; char * host, * json; } * sets;
    unsigned sets_n, sets_cap, seq;
    char * source;
    char * path;
    char dir[1024];
    int watch, opened, failed, captured;
    unsigned held;
    kui * ui;
    kuijs * js;
    double last;
    long long seen[KUE__WATCH];
};

static struct
{
    pthread_mutex_t lock;
    kue_app * apps;
    unsigned max_w, max_h;
    void * ttf;
    size_t ttf_n;
    char family[128];
    kue_log_fn log;
    void * log_user;
    // the engine's device: Metal's (device, queue), Direct3D 11's (device,
    // its context), Vulkan's (device, queue; its instance, physical device,
    // queue family and what it enabled) or GL's (its loader as device;
    // gl_set: given): kind 1, 2, 3 or 4
    void * device, * queue;
    int kind;
    void * vk_instance, * vk_physical;
    unsigned vk_family, vk_extensions_n;
    char vk_extensions[KUE__VK_EXTENSIONS][128];
    const void * vk_features;
    int gl_set;
    koi_context * context;
    kvg_api * api;
    int started, failed;
} kue__g = { .lock = PTHREAD_MUTEX_INITIALIZER, .max_w = 4096u, .max_h = 4096u };

static void kue__say(kue_app * const app, const int level, const char * const format, ...)
{
    char message[512];
    va_list args;
    va_start(args, format);
    vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    if (app != NULL && level >= 2)
    {
        pthread_mutex_lock(&app->lock);
        snprintf(app->error, sizeof(app->error), "%s", message);
        pthread_mutex_unlock(&app->lock);
    }
    if (kue__g.log != NULL) kue__g.log(kue__g.log_user, level, message);
    else fprintf(stderr, "kui_engine: %s\n", message);
}

KUE_EXPORT int kue_configure(const unsigned max_width, const unsigned max_height, const void * const ttf, const size_t ttf_len, const char * const family)
{
    pthread_mutex_lock(&kue__g.lock);
    const int ok = !kue__g.started;
    if (ok)
    {
        if (max_width > 0u) kue__g.max_w = max_width;
        if (max_height > 0u) kue__g.max_h = max_height;
        free(kue__g.ttf);
        kue__g.ttf = NULL, kue__g.ttf_n = 0u;
        if (ttf != NULL && ttf_len > 0u && (kue__g.ttf = malloc(ttf_len)) != NULL)
        {
            memcpy(kue__g.ttf, ttf, ttf_len);
            kue__g.ttf_n = ttf_len;
        }
        snprintf(kue__g.family, sizeof(kue__g.family), "%s", family != NULL ? family : "");
    }
    pthread_mutex_unlock(&kue__g.lock);
    return ok;
}

KUE_EXPORT void kue_set_log(const kue_log_fn log, void * const user)
{
    kue__g.log = log, kue__g.log_user = user;
}

KUE_EXPORT int kue_set_metal_device(void * const device, void * const queue)
{
    if (kue__g.started) return kue__g.device == device;
    kue__g.device = device, kue__g.queue = queue, kue__g.kind = 1;
    return device != NULL;
}

KUE_EXPORT int kue_set_d3d11_device(void * const device, void * const context)
{
    if (kue__g.started) return kue__g.device == device;
    kue__g.device = device, kue__g.queue = context, kue__g.kind = 2;
    return device != NULL;
}

KUE_EXPORT int kue_set_vulkan_device(void * const instance, void * const physical_device, void * const device, void * const queue,
    const unsigned queue_family, const char * const * const extensions, const unsigned extensions_n, const void * const features)
{
    if (kue__g.started) return kue__g.device == device;
    kue__g.device = device, kue__g.queue = queue, kue__g.kind = 3;
    kue__g.vk_instance = instance, kue__g.vk_physical = physical_device, kue__g.vk_family = queue_family;
    kue__g.vk_extensions_n = 0;
    for (unsigned i = 0; i < extensions_n && kue__g.vk_extensions_n < KUE__VK_EXTENSIONS; i++)
    {
        if (extensions[i] != NULL) snprintf(kue__g.vk_extensions[kue__g.vk_extensions_n++], sizeof(kue__g.vk_extensions[0]), "%s", extensions[i]);
    }
    kue__g.vk_features = features;
    return device != NULL && instance != NULL && physical_device != NULL;
}

KUE_EXPORT int kue_set_gl_device(void * const get_proc)
{
    if (kue__g.started) return kue__g.device == get_proc;
    kue__g.device = get_proc, kue__g.queue = NULL, kue__g.kind = 4, kue__g.gl_set = 1;
    return 1;
}

// koivg on the engine's device, current on this thread (its start the
// first time)
static int kue__begin(void)
{
    if (kue__g.failed) return 0;
    if (kue__g.started)
    {
        koi_set_context(kue__g.context);
        kvg_set_api(kue__g.api);
        return 1;
    }
    pthread_mutex_lock(&kue__g.lock);
    kue__g.started = 1;
    pthread_mutex_unlock(&kue__g.lock);
    kue__g.failed = 1;
    koi_result made = KOI_ERROR_UNSUPPORTED;
#ifdef KOI_METAL
    if (kue__g.kind == 1 && kue__g.device != NULL) made = koim_context_create(kue__g.device, kue__g.queue, &kue__g.context);
#endif
#ifdef KOI_D3D11
    if (kue__g.kind == 2 && kue__g.device != NULL) made = koid11_context_create(kue__g.device, kue__g.queue, &kue__g.context);
#endif
#ifdef KOI_VULKAN
    if (kue__g.kind == 3 && kue__g.device != NULL)
    {
        const char * names[KUE__VK_EXTENSIONS];
        for (unsigned i = 0; i < kue__g.vk_extensions_n; i++) names[i] = kue__g.vk_extensions[i];
        const koiv_context_options vk = {
            .enabled_extension_count = kue__g.vk_extensions_n, .enabled_extensions = names, .enabled_features = kue__g.vk_features,
            .queue = (VkQueue)kue__g.queue,
        };
        made = koiv_context_create2((VkInstance)kue__g.vk_instance, (VkPhysicalDevice)kue__g.vk_physical, (VkDevice)kue__g.device,
            kue__g.vk_family, &vk, &kue__g.context);
    }
#endif
#ifdef KOI_GLES30
    if (kue__g.kind == 4 && kue__g.gl_set) made = koigles30_init((koigles30_get_proc)kue__g.device, &kue__g.context);
#endif
    if (made != KOI_SUCCESS)
    {
        kue__say(NULL, 2, kue__g.device == NULL && !kue__g.gl_set ? "no engine device set (kue_set_metal_device, _d3d11_, _vulkan_, _gl_device)" :
            "koi's context on the engine's device failed (%s)", koi_get_error_string());
        return 0;
    }
    koi_set_context(kue__g.context);
    const kvg_options options = {
        .max_dimensions = { .x = (kvg_u32)kue__g.max_w, .y = (kvg_u32)kue__g.max_h },
        .backend = KUE_HYBRID || kue__g.kind == 2 || kue__g.kind == 4 ? kvg_backend_hybrid : kvg_backend_koi,
        .max_filter_layers = 8,
        .fonts_options = { .capacity = (scripz_size)32 << 20 },
    };
    if (kvg_api_init_alloc(&kue__g.api, &options, &mems_system_allocator) != kvg_ok)
    {
        kue__say(NULL, 2, "koivg's start failed (%s)", koi_get_error_string());
        return 0;
    }
    kvg_set_api(kue__g.api);
    if (kue__g.ttf != NULL && kvg_add_font(kue__g.ttf, (kvg_size)kue__g.ttf_n) != kvg_ok) kue__say(NULL, 2, "the default font failed to load");
    if (kue__g.family[0] != '\0') kvg_set_default_font_family(kue__g.family);
    kue__g.failed = 0;
    return 1;
}

static long long kue__modified(const char * const path)
{
    struct stat st;
    if (path == NULL || stat(path, &st) != 0) return 0;
#if defined(__APPLE__)
    const long long ns = (long long)st.st_mtimespec.tv_sec * 1000000000ll + st.st_mtimespec.tv_nsec;
#elif defined(__linux__)
    const long long ns = (long long)st.st_mtim.tv_sec * 1000000000ll + st.st_mtim.tv_nsec;
#else
    const long long ns = (long long)st.st_mtime * 1000000000ll;
#endif
    return ns ^ (long long)st.st_size << 1;
}

static char * kue__read(const char * const path, size_t * const len)
{
    FILE * const f = fopen(path, "rb");
    if (f == NULL) return NULL;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char * const bytes = n >= 0 ? (char *)malloc((size_t)n + 1u) : NULL;
    if (bytes != NULL && fread(bytes, 1, (size_t)n, f) != (size_t)n)
    {
        free(bytes);
        fclose(f);
        return NULL;
    }
    fclose(f);
    if (bytes != NULL) bytes[n] = '\0';
    if (len != NULL) *len = (size_t)n;
    return bytes;
}

// kui's files (@font-face, @sprites): relative to the app's folder, else as given
// path without its . and .. parts (a/b/../c: a/c; ../a kept), into out
static void kue__normal(char * const out, const size_t cap, const char * const path)
{
    const char * starts[128];
    size_t lens[128], depth = 0;
    for (const char * p = path; *p != '\0';)
    {
        const char * const slash = strchr(p, '/');
        const size_t len = slash != NULL ? (size_t)(slash - p) : strlen(p);
        const int up = len == 2u && p[0] == '.' && p[1] == '.';
        if (len == 0u || (len == 1u && p[0] == '.')) {}
        else if (up && depth > 0u && !(lens[depth - 1u] == 2u && strncmp(starts[depth - 1u], "..", 2u) == 0)) depth--;
        else if (depth < 128u) starts[depth] = p, lens[depth++] = len;
        p += len + (slash != NULL ? 1u : 0u);
    }
    size_t n = 0;
    if (path[0] == '/' && n + 1u < cap) out[n++] = '/';
    for (size_t i = 0; i < depth && n + (i > 0u ? 1u : 0u) + lens[i] < cap; i++)
    {
        if (i > 0u) out[n++] = '/';
        memcpy(out + n, starts[i], lens[i]);
        n += lens[i];
    }
    if (cap > 0u) out[n < cap ? n : cap - 1u] = '\0';
}

// a copy of the engine's file at path (NULL: none), marked read
static char * kue__file(kue_app * const app, const char * const given, size_t * const len)
{
    char * copy = NULL;
    char path[2048];
    kue__normal(path, sizeof(path), given);
    pthread_mutex_lock(&app->lock);
    for (unsigned i = 0; i < app->files_n; i++)
    {
        struct kue__file * const f = &app->files[i];
        if (strcmp(f->path, path) != 0) continue;
        if ((copy = (char *)malloc(f->len + 1u)) != NULL)
        {
            memcpy(copy, f->bytes, f->len);
            copy[f->len] = '\0';
            *len = f->len;
            f->read = 1;
        }
        break;
    }
    pthread_mutex_unlock(&app->lock);
    return copy;
}

// whether the engine gave path as a layout file
static int kue__is_layout(void * const user, const char * const given)
{
    kue_app * const app = (kue_app *)user;
    char path[2048];
    kue__normal(path, sizeof(path), given);
    int layout = 0;
    pthread_mutex_lock(&app->lock);
    for (unsigned i = 0; i < app->files_n; i++) if (strcmp(app->files[i].path, path) == 0) layout = app->files[i].layout;
    pthread_mutex_unlock(&app->lock);
    return layout;
}

// kuijs's files: the engine's, else the disk's
static void * kue__read_script(void * const user, const char * const path, size_t * const len)
{
    return kue__file((kue_app *)user, path, len);
}

static void * kue__load_file(void * const user, const char * const path, kvg_size * const len)
{
    kue_app * const app = (kue_app *)user;
    size_t n = 0;
    char * bytes = NULL;
    // (the engine's: as given, else beside the app)
    if ((bytes = kue__file(app, path, &n)) == NULL && path[0] != '/' && app->dir[0] != '\0')
    {
        char full[2048];
        snprintf(full, sizeof(full), "%s/%s", app->dir, path);
        bytes = kue__file(app, full, &n);
    }
    if (bytes != NULL)
    {
        *len = (kvg_size)n;
        return bytes;
    }
    if (path[0] != '/' && app->dir[0] != '\0')
    {
        char full[2048];
        snprintf(full, sizeof(full), "%s/%s", app->dir, path);
        bytes = kue__read(full, &n);
    }
    if (bytes == NULL) bytes = kue__read(path, &n);
    if (bytes != NULL) *len = (kvg_size)n;
    return bytes;
}

static void kue__free_file(void * const user, void * const data)
{
    (void)user;
    free(data);
}

KUE_EXPORT kue_app * kue_create(const char * const path, const int watch)
{
    if (path == NULL) return NULL;
    kue_app * const app = (kue_app *)calloc(1, sizeof(kue_app));
    if (app == NULL) return NULL;
    const size_t n = strlen(path);
    if ((app->path = (char *)malloc(n + 1u)) == NULL)
    {
        free(app);
        return NULL;
    }
    memcpy(app->path, path, n + 1u);
    const char * const slash = strrchr(path, '/');
    snprintf(app->dir, sizeof(app->dir), "%.*s", slash != NULL ? (int)(slash - path) : 0, path);
    pthread_mutex_init(&app->lock, NULL);
    app->watch = watch;
    app->scale = 1.0f;
    app->time = -1.0;
    app->last = -1.0;
    snprintf(app->cursor, sizeof(app->cursor), "default");
    pthread_mutex_lock(&kue__g.lock);
    app->next = kue__g.apps;
    kue__g.apps = app;
    pthread_mutex_unlock(&kue__g.lock);
    return app;
}

// s quoted for JS (JSON's string rules)
static void kue__quote(char * const out, const size_t cap, const char * const s)
{
    size_t n = 0;
    if (n < cap) out[n++] = '"';
    for (const char * c = s; *c != '\0' && n + 7 < cap; c++)
    {
        if (*c == '"' || *c == '\\') out[n++] = '\\', out[n++] = *c;
        else if ((unsigned char)*c < 0x20u) n += (size_t)snprintf(out + n, cap - n, "\\u%04x", (unsigned)*c);
        else out[n++] = *c;
    }
    if (n < cap) out[n++] = '"';
    out[n < cap ? n : cap - 1] = '\0';
}

KUE_EXPORT kue_app * kue_create_layout(const char * const path, const char * const component, const char * const props_host, const int watch)
{
    if (path == NULL || component == NULL) return NULL;
    // (a name for JS: letters, digits, _ and $)
    for (const char * c = component; *c != '\0'; c++)
        if (!(*c == '_' || *c == '$' || (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (c != component && *c >= '0' && *c <= '9'))) return NULL;
    char file[2200], host[600], props[700], source[4096];
    kue__quote(file, sizeof(file), path);
    kue__quote(host, sizeof(host), props_host != NULL ? props_host : "");
    if (props_host != NULL) snprintf(props, sizeof(props), "useHost(%s)", host);
    else snprintf(props, sizeof(props), "{}");
    snprintf(source, sizeof(source),
        "import { mount, useHost, emit } from \"kui\";\n"
        "import { %s } from %s;\n"
        "function Root() {\n"
        "  const props = %s;\n"
        "  return <%s {...props} onEvent={(name, args) => emit(name, ...args)} />;\n"
        "}\n"
        "mount(<Root />);\n",
        component, file, props, component);
    kue_app * const app = kue_create(path, watch);
    if (app == NULL) return NULL;
    const size_t n = strlen(source);
    if ((app->source = (char *)malloc(n + 1u)) == NULL)
    {
        kue_destroy(app);
        return NULL;
    }
    memcpy(app->source, source, n + 1u);
    return app;
}

KUE_EXPORT void kue_set_host(kue_app * const app, const char * const name, const char * const json, const size_t len, const unsigned applied)
{
    if (app == NULL || name == NULL || json == NULL) return;
    char * const copy = (char *)malloc(len + 1u);
    if (copy == NULL) return;
    memcpy(copy, json, len);
    copy[len] = '\0';
    pthread_mutex_lock(&app->lock);
    struct kue__host * h = NULL;
    for (unsigned i = 0; i < app->hosts_n && h == NULL; i++) if (strcmp(app->hosts[i].name, name) == 0) h = &app->hosts[i];
    if (h == NULL && app->hosts_n == app->hosts_cap)
    {
        const unsigned cap = app->hosts_cap > 0u ? app->hosts_cap * 2u : 4u;
        struct kue__host * const grown = (struct kue__host *)realloc(app->hosts, cap * sizeof(*grown));
        if (grown != NULL) app->hosts = grown, app->hosts_cap = cap;
    }
    char * const n = h == NULL && app->hosts_n < app->hosts_cap ? (char *)malloc(strlen(name) + 1u) : NULL;
    if (h == NULL && n != NULL)
    {
        memcpy(n, name, strlen(name) + 1u);
        h = &app->hosts[app->hosts_n++];
        *h = (struct kue__host){ .name = n };
    }
    if (h != NULL)
    {
        free(h->json);
        h->json = copy, h->len = len, h->applied = applied, h->pushed = 0;
    }
    else free(copy);
    pthread_mutex_unlock(&app->lock);
}

static void kue__append(struct kue__text * const t, const char * const s, const size_t n)
{
    if (n == 0u) return;
    const size_t need = t->n + n + 2u;
    if (need > t->cap)
    {
        const size_t cap = need * 2u;
        char * const grown = (char *)realloc(t->s, cap);
        if (grown == NULL) return;
        t->s = grown, t->cap = cap;
    }
    if (t->n > 0u) t->s[t->n++] = ',';
    memcpy(t->s + t->n, s, n);
    t->n += n;
    t->s[t->n] = '\0';
}

KUE_EXPORT size_t kue_take(kue_app * const app, char * const buffer, const size_t capacity)
{
    if (app == NULL) return 0u;
    pthread_mutex_lock(&app->lock);
    const size_t need = strlen("{\"sets\":[],\"events\":[]}") + app->out_sets.n + app->out_events.n;
    if (buffer != NULL && need < capacity)
    {
        snprintf(buffer, capacity, "{\"sets\":[%s],\"events\":[%s]}",
            app->out_sets.s != NULL ? app->out_sets.s : "", app->out_events.s != NULL ? app->out_events.s : "");
        app->out_sets.n = app->out_events.n = 0u;
        if (app->out_sets.s != NULL) app->out_sets.s[0] = '\0';
        if (app->out_events.s != NULL) app->out_events.s[0] = '\0';
    }
    pthread_mutex_unlock(&app->lock);
    return need;
}

KUE_EXPORT void kue_destroy(kue_app * const app)
{
    if (app == NULL) return;
    pthread_mutex_lock(&app->lock);
    app->destroyed = 1;
    pthread_mutex_unlock(&app->lock);
}

static void kue__set_file(kue_app * app, const char * path, const void * bytes, size_t len, int layout);

KUE_EXPORT void kue_set_file(kue_app * const app, const char * const path, const void * const bytes, const size_t len)
{
    kue__set_file(app, path, bytes, len, 0);
}

KUE_EXPORT void kue_set_layout_file(kue_app * const app, const char * const path, const void * const bytes, const size_t len)
{
    kue__set_file(app, path, bytes, len, 1);
}

static void kue__set_file(kue_app * const app, const char * const path, const void * const bytes, const size_t len, const int layout)
{
    if (app == NULL || path == NULL || (bytes == NULL && len > 0u)) return;
    char * const copy = (char *)malloc(len + 1u);
    char * const name = (char *)malloc(strlen(path) + 1u);
    if (copy == NULL || name == NULL)
    {
        free(copy), free(name);
        return;
    }
    if (len > 0u) memcpy(copy, bytes, len);
    copy[len] = '\0';
    // (kept normal: looked up so)
    kue__normal(name, strlen(path) + 1u, path);
    pthread_mutex_lock(&app->lock);
    struct kue__file * f = NULL;
    for (unsigned i = 0; i < app->files_n && f == NULL; i++) if (strcmp(app->files[i].path, path) == 0) f = &app->files[i];
    if (f != NULL)
    {
        // (the same again: nothing)
        const int same = f->len == len && memcmp(f->bytes, copy, len) == 0;
        if (!same && f->read) app->files_changed = 1;
        free(f->bytes), free(name);
        f->bytes = copy, f->len = len, f->layout = layout;
    }
    else
    {
        if (app->files_n == app->files_cap)
        {
            const unsigned cap = app->files_cap > 0u ? app->files_cap * 2u : 8u;
            struct kue__file * const grown = (struct kue__file *)realloc(app->files, cap * sizeof(*grown));
            if (grown != NULL) app->files = grown, app->files_cap = cap;
        }
        if (app->files_n < app->files_cap) app->files[app->files_n++] = (struct kue__file){ .path = name, .bytes = copy, .len = len, .layout = layout };
        else free(copy), free(name);
    }
    pthread_mutex_unlock(&app->lock);
}

KUE_EXPORT void kue_set_sprites(kue_app * const app, const char * const name, const char * const body, void * const * const textures,
    const unsigned textures_n, const unsigned flags)
{
    if (app == NULL || name == NULL || (body != NULL && (textures == NULL || textures_n == 0u))) return;
    char * const b = body != NULL ? (char *)malloc(strlen(body) + 1u) : NULL;
    void ** const natives = body != NULL ? (void **)malloc(textures_n * sizeof(void *)) : NULL;
    if (body != NULL && (b == NULL || natives == NULL))
    {
        free(b), free(natives);
        return;
    }
    if (b != NULL) memcpy(b, body, strlen(body) + 1u), memcpy(natives, textures, textures_n * sizeof(void *));
    pthread_mutex_lock(&app->lock);
    struct kue__sprites * s = NULL;
    for (unsigned i = 0; i < app->sprites_n && s == NULL; i++) if (strcmp(app->sprites[i].name, name) == 0) s = &app->sprites[i];
    if (s == NULL && app->sprites_n == app->sprites_cap)
    {
        const unsigned cap = app->sprites_cap > 0u ? app->sprites_cap * 2u : 4u;
        struct kue__sprites * const grown = (struct kue__sprites *)realloc(app->sprites, cap * sizeof(*grown));
        if (grown != NULL) app->sprites = grown, app->sprites_cap = cap;
    }
    char * const n = s == NULL && app->sprites_n < app->sprites_cap ? (char *)malloc(strlen(name) + 1u) : NULL;
    if (s == NULL && n != NULL)
    {
        memcpy(n, name, strlen(name) + 1u);
        s = &app->sprites[app->sprites_n++];
        *s = (struct kue__sprites){ .name = n };
    }
    if (s != NULL)
    {
        free(s->body), free(s->natives);
        s->body = b, s->natives = natives, s->n = body != NULL ? textures_n : 0u, s->flip = (int)flags, s->given = 1;
    }
    else free(b), free(natives);
    pthread_mutex_unlock(&app->lock);
}

KUE_EXPORT void kue_set_data(kue_app * const app, const char * const json, const size_t len)
{
    if (app == NULL) return;
    char * const copy = (char *)malloc(len + 1u);
    if (copy == NULL) return;
    memcpy(copy, json, len);
    copy[len] = '\0';
    pthread_mutex_lock(&app->lock);
    free(app->data);
    app->data = copy, app->data_n = len;
    pthread_mutex_unlock(&app->lock);
}

KUE_EXPORT void kue_set_scale(kue_app * const app, const float scale)
{
    if (app == NULL || !(scale > 0.0f)) return;
    pthread_mutex_lock(&app->lock);
    app->scale = scale;
    pthread_mutex_unlock(&app->lock);
}

KUE_EXPORT void kue_set_size(kue_app * const app, const unsigned width, const unsigned height)
{
    if (app == NULL) return;
    pthread_mutex_lock(&app->lock);
    app->width = width, app->height = height;
    pthread_mutex_unlock(&app->lock);
}

KUE_EXPORT void kue_set_projection(kue_app * const app, const float * const h, const unsigned width, const unsigned height)
{
    if (app == NULL) return;
    pthread_mutex_lock(&app->lock);
    app->projected = h != NULL && width > 0u && height > 0u;
    if (app->projected) memcpy(app->projection, h, sizeof(app->projection));
    app->projected_w = width, app->projected_h = height;
    pthread_mutex_unlock(&app->lock);
}

// (a point through a homography's inverse: 0 where it's behind it)
static int kue__unproject(const float * const h, const float x, const float y, float * const ox, float * const oy)
{
    // (the inverse's rows: the adjugate's, its determinant's scale cancels)
    const float a = h[4] * h[8] - h[5] * h[7], b = h[2] * h[7] - h[1] * h[8], c = h[1] * h[5] - h[2] * h[4];
    const float d = h[5] * h[6] - h[3] * h[8], e = h[0] * h[8] - h[2] * h[6], f = h[2] * h[3] - h[0] * h[5];
    const float g = h[3] * h[7] - h[4] * h[6], k = h[1] * h[6] - h[0] * h[7], l = h[0] * h[4] - h[1] * h[3];
    const float det = h[0] * a + h[1] * d + h[2] * g;
    if (det == 0.0f) return 0;
    const float u = a * x + b * y + c, v = d * x + e * y + f, w = g * x + k * y + l;
    // (w's sign as the plane's, in front of the camera)
    if (w == 0.0f || (w / det) <= 0.0f) return 0;
    *ox = u / w, *oy = v / w;
    return 1;
}

KUE_EXPORT void kue_set_time(kue_app * const app, const double seconds)
{
    if (app == NULL) return;
    pthread_mutex_lock(&app->lock);
    app->time = seconds;
    pthread_mutex_unlock(&app->lock);
}

KUE_EXPORT void kue_pointer(kue_app * const app, const float x, const float y, const unsigned buttons)
{
    if (app == NULL) return;
    pthread_mutex_lock(&app->lock);
    app->mouse_x = x, app->mouse_y = y;
    app->pressed |= buttons & ~app->buttons;
    app->buttons = buttons & 7u;
    pthread_mutex_unlock(&app->lock);
}

KUE_EXPORT void kue_wheel(kue_app * const app, const float dx, const float dy)
{
    if (app == NULL) return;
    pthread_mutex_lock(&app->lock);
    app->wheel_x += dx, app->wheel_y += dy;
    pthread_mutex_unlock(&app->lock);
}

static void kue__push(kue_app * const app, const layz_key key)
{
    pthread_mutex_lock(&app->lock);
    if (app->keys_n < KUE__KEYS) app->keys[app->keys_n++] = key;
    pthread_mutex_unlock(&app->lock);
}

KUE_EXPORT void kue_key(kue_app * const app, const unsigned key, const unsigned mods, const int action)
{
    if (app == NULL) return;
    kue__push(app, (layz_key){
        // (Tab moves the focus as layz's)
        .key = key == KUI_KEY_TAB ? LAYZ_KEY_TAB : (layz_u32)key,
        .mods = (layz_u32)mods & 15u,
        .action = action == 1 ? layz_key_repeat : action == 2 ? layz_key_release : layz_key_press,
    });
}

KUE_EXPORT void kue_text(kue_app * const app, const unsigned codepoint)
{
    if (app == NULL || codepoint == 0u) return;
    kue__push(app, (layz_key){ .codepoint = codepoint });
}

KUE_EXPORT void kue_mods(kue_app * const app, const unsigned mods)
{
    if (app == NULL) return;
    pthread_mutex_lock(&app->lock);
    app->mods = mods & 15u;
    pthread_mutex_unlock(&app->lock);
}

KUE_EXPORT const char * kue_cursor(kue_app * const app)
{
    // (names are kui's constants: the copy's only for the lock)
    static __thread char name[32];
    if (app == NULL) return "default";
    pthread_mutex_lock(&app->lock);
    memcpy(name, app->cursor, sizeof(name));
    pthread_mutex_unlock(&app->lock);
    return name;
}

KUE_EXPORT int kue_takes_key(kue_app * const app, const unsigned key, const unsigned mods)
{
    if (app == NULL) return 0;
    pthread_mutex_lock(&app->lock);
    const int takes = kui_keys_take(&app->taken, key, mods);
    pthread_mutex_unlock(&app->lock);
    return takes;
}

KUE_EXPORT int kue_wants_pointer(kue_app * const app)
{
    if (app == NULL) return 0;
    pthread_mutex_lock(&app->lock);
    const int wants = app->wants;
    pthread_mutex_unlock(&app->lock);
    return wants;
}

KUE_EXPORT size_t kue_error(kue_app * const app, char * const buffer, const size_t capacity)
{
    if (app == NULL) return 0u;
    pthread_mutex_lock(&app->lock);
    const size_t n = strlen(app->error);
    if (buffer != NULL && capacity > 0u) snprintf(buffer, capacity, "%s", app->error);
    pthread_mutex_unlock(&app->lock);
    return n;
}

KUE_EXPORT unsigned kue_frames(kue_app * const app)
{
    if (app == NULL) return 0u;
    pthread_mutex_lock(&app->lock);
    const unsigned frames = app->frames;
    pthread_mutex_unlock(&app->lock);
    return frames;
}

static void kue__close(kue_app * const app)
{
    for (unsigned i = 0; i < app->sets_n; i++) free(app->sets[i].host), free(app->sets[i].json);
    app->sets_n = 0u;
    if (app->js != NULL) kuijs_deinit(app->js);
    if (app->ui != NULL) kui_deinit(app->ui);
    app->js = NULL, app->ui = NULL;
}

static koi_texture * kue__wrap(void * native);

// sprite sets given since the last frame: their textures wrapped (the last
// ones let go, the GPU done with them), registered with kui
static void kue__apply_sprites(kue_app * const app)
{
    char failed[512] = "";
    pthread_mutex_lock(&app->lock);
    for (unsigned i = 0; i < app->sprites_n; i++)
    {
        struct kue__sprites * const s = &app->sprites[i];
        if (!s->given) continue;
        s->given = 0;
        if (s->wrapped_n > 0u)
        {
            koi_device_synchronize();
            for (unsigned k = 0; k < s->wrapped_n; k++) if (s->wrapped[k] != NULL) koi_texture_destroy(s->wrapped[k]);
            free(s->wrapped);
            s->wrapped = NULL, s->wrapped_n = 0u;
        }
        if (s->body == NULL) continue;
        s->wrapped = (koi_texture **)calloc(s->n, sizeof(koi_texture *));
        kvg_texture * const textures = (kvg_texture *)calloc(s->n, sizeof(kvg_texture));
        int ok = s->wrapped != NULL && textures != NULL;
        for (unsigned k = 0; ok && k < s->n; k++)
        {
            s->wrapped[k] = kue__wrap(s->natives[k]);
            s->wrapped_n = k + 1u;
            ok = s->wrapped[k] != NULL;
            textures[k] = (kvg_texture){ .texture = s->wrapped[k],
                .quality = ((unsigned)s->flip & KUE_SPRITES_NEAREST) != 0u ? kvg_quality_nearest : kvg_quality_medium };
        }
        if (ok && kui_add_texture_sprites(app->ui, s->name, s->body, textures, s->n, ((unsigned)s->flip & KUE_SPRITES_FLIP_Y) != 0u) != kui_ok) ok = 0;
        if (!ok) snprintf(failed, sizeof(failed), "%s: the sprites %s failed (%s)", app->path, s->name, koi_get_error_string());
        free(textures);
    }
    pthread_mutex_unlock(&app->lock);
    if (failed[0] != '\0') kue__say(app, 2, "%s", failed);
}

// hosts pushed since the last frame into the app, the sets the engine
// hasn't written into them yet over them
static void kue__push_hosts(kue_app * const app)
{
    // (said after the lock: kue__say takes it)
    char failed[512] = "";
    pthread_mutex_lock(&app->lock);
    for (unsigned i = 0; i < app->hosts_n; i++)
    {
        struct kue__host * const h = &app->hosts[i];
        if (h->pushed || h->json == NULL) continue;
        h->pushed = 1;
        if (kuijs_host_json(app->js, h->name, h->json, h->len) != kuijs_ok)
        {
            snprintf(failed, sizeof(failed), "%s: the host %s: %s", app->path, h->name, kuijs_last_error(app->js));
            continue;
        }
        // (its sets the engine has: dropped; the others again)
        unsigned kept = 0u;
        for (unsigned k = 0; k < app->sets_n; k++)
        {
            struct kue__set * const set = &app->sets[k];
            if (strcmp(set->host, h->name) == 0 && set->seq <= h->applied)
            {
                free(set->host), free(set->json);
                continue;
            }
            if (strcmp(set->host, h->name) == 0) kuijs_host_merge(app->js, set->host, set->json, strlen(set->json));
            app->sets[kept++] = *set;
        }
        app->sets_n = kept;
    }
    pthread_mutex_unlock(&app->lock);
    if (failed[0] != '\0') kue__say(app, 2, "%s", failed);
}

// the frame's sets and events, for the engine
static void kue__take_out(kue_app * const app)
{
    pthread_mutex_lock(&app->lock);
    for (unsigned i = 0; i < app->hosts_n; i++)
    {
        char * const fields = kuijs_host_sets(app->js, app->hosts[i].name);
        if (fields == NULL) continue;
        const unsigned seq = ++app->seq;
        char head[700], name[600];
        kue__quote(name, sizeof(name), app->hosts[i].name);
        const int n = snprintf(head, sizeof(head), "{\"seq\":%u,\"host\":%s,\"fields\":", seq, name);
        const size_t fn = strlen(fields);
        char * const item = (char *)malloc((size_t)n + fn + 2u);
        if (item != NULL)
        {
            memcpy(item, head, (size_t)n);
            memcpy(item + n, fields, fn);
            item[(size_t)n + fn] = '}';
            kue__append(&app->out_sets, item, (size_t)n + fn + 1u);
            free(item);
        }
        // (kept over its pushes till the engine says it has it)
        if (app->sets_n == app->sets_cap)
        {
            const unsigned cap = app->sets_cap > 0u ? app->sets_cap * 2u : 8u;
            struct kue__set * const grown = (struct kue__set *)realloc(app->sets, cap * sizeof(*grown));
            if (grown != NULL) app->sets = grown, app->sets_cap = cap;
        }
        char * const host = (char *)malloc(strlen(app->hosts[i].name) + 1u);
        if (app->sets_n < app->sets_cap && host != NULL)
        {
            memcpy(host, app->hosts[i].name, strlen(app->hosts[i].name) + 1u);
            app->sets[app->sets_n++] = (struct kue__set){ .seq = seq, .host = host, .json = fields };
        }
        else free(host), free(fields);
    }
    char * const events = kuijs_take_events(app->js);
    // ([a,b]: its items)
    if (events != NULL && strlen(events) > 2u) kue__append(&app->out_events, events + 1, strlen(events) - 2u);
    free(events);
    pthread_mutex_unlock(&app->lock);
}

static int kue__open(kue_app * const app)
{
    app->opened = 1;
    const kui_options options = { .load_file = kue__load_file, .free_file = kue__free_file, .file_userdata = app };
    const kuijs_options js_options = { .userdata = app, .read_file = kue__read_script, .free_file = kue__free_file, .is_layout = kue__is_layout };
    if (kui_init(&app->ui, &options) != kui_ok || kuijs_init(&app->js, app->ui, &js_options) != kuijs_ok)
    {
        kue__say(app, 2, "%s: kui failed to start", app->path);
        kue__close(app);
        return 0;
    }
    // (a layout's component: its root's source, named beside it)
    app->seq = 0u;
    pthread_mutex_lock(&app->lock);
    for (unsigned i = 0; i < app->hosts_n; i++) app->hosts[i].pushed = 0;
    // (its sprites registered with its new kui)
    for (unsigned i = 0; i < app->sprites_n; i++) app->sprites[i].given = 1;
    pthread_mutex_unlock(&app->lock);
    kue__push_hosts(app);
    char root[1100];
    snprintf(root, sizeof(root), "%s%s.root.jsx", app->dir, app->dir[0] != '\0' ? "/" : "");
    const kuijs_result loaded = app->source != NULL ? kuijs_load_source(app->js, root, app->source) : kuijs_load(app->js, app->path);
    if (loaded != kuijs_ok) kue__say(app, 2, "%s: %s", app->path, kuijs_last_error(app->js));
    for (unsigned i = 0; i < KUE__WATCH && kuijs_file(app->js, i) != NULL; i++) app->seen[i] = kue__modified(kuijs_file(app->js, i));
    if (kui_load_fonts(app->ui) != kui_ok) kue__say(app, 1, "%s: an @font-face's font failed to load", app->path);
    if (kui_load_sprites(app->ui) != kui_ok) kue__say(app, 1, "%s: an @sprites rule's sprites failed to load", app->path);
    return 1;
}

static void kue__free(kue_app * const app)
{
    kue__close(app);
    pthread_mutex_destroy(&app->lock);
    for (unsigned i = 0; i < app->hosts_n; i++) free(app->hosts[i].name), free(app->hosts[i].json);
    free(app->hosts);
    for (unsigned i = 0; i < app->sets_n; i++) free(app->sets[i].host), free(app->sets[i].json);
    free(app->sets);
    free(app->out_sets.s), free(app->out_events.s);
    for (unsigned i = 0; i < app->files_n; i++) free(app->files[i].path), free(app->files[i].bytes);
    free(app->files);
    for (unsigned i = 0; i < app->sprites_n; i++)
    {
        struct kue__sprites * const s = &app->sprites[i];
        for (unsigned k = 0; k < s->wrapped_n; k++) if (s->wrapped[k] != NULL) koi_texture_destroy(s->wrapped[k]);
        free(s->wrapped), free(s->name), free(s->body), free(s->natives);
    }
    free(app->sprites);
    free(app->source);
    free(app->data);
    free(app->path);
    free(app);
}

KUE_EXPORT void kue_collect(void)
{
    if (!kue__begin()) return;
    pthread_mutex_lock(&kue__g.lock);
    kue_app * dead = NULL;
    for (kue_app ** at = &kue__g.apps; *at != NULL;)
    {
        kue_app * const app = *at;
        pthread_mutex_lock(&app->lock);
        const int destroyed = app->destroyed;
        pthread_mutex_unlock(&app->lock);
        if (!destroyed)
        {
            at = &app->next;
            continue;
        }
        *at = app->next;
        app->next = dead;
        dead = app;
    }
    pthread_mutex_unlock(&kue__g.lock);
    // (koivg's work with their sprites done before they go)
    if (dead != NULL) koi_device_synchronize();
    while (dead != NULL)
    {
        kue_app * const next = dead->next;
        kue__free(dead);
        dead = next;
    }
}

KUE_EXPORT void kue_shutdown(void)
{
    if (kue__g.started && !kue__g.failed)
    {
        koi_set_context(kue__g.context);
        kvg_set_api(kue__g.api);
        koi_device_synchronize();
    }
    pthread_mutex_lock(&kue__g.lock);
    kue_app * apps = kue__g.apps;
    kue__g.apps = NULL;
    pthread_mutex_unlock(&kue__g.lock);
    // (apps not destroyed stay the engine's, closed: they open again on a
    // new device)
    kue_app * keep = NULL;
    while (apps != NULL)
    {
        kue_app * const next = apps->next;
        if (apps->destroyed) kue__free(apps);
        else
        {
            kue__close(apps);
            apps->opened = 0;
            apps->next = keep, keep = apps;
        }
        apps = next;
    }
    if (kue__g.api != NULL) kvg_api_deinit_alloc(kue__g.api, &mems_system_allocator);
    kvg_set_api(NULL);
    if (kue__g.context != NULL) koi_context_destroy(kue__g.context);
    koi_set_context(NULL);
    pthread_mutex_lock(&kue__g.lock);
    kue__g.apps = keep;
    kue__g.api = NULL, kue__g.context = NULL;
    kue__g.device = NULL, kue__g.queue = NULL, kue__g.kind = 0, kue__g.vk_features = NULL, kue__g.gl_set = 0;
    kue__g.started = 0, kue__g.failed = 0;
    pthread_mutex_unlock(&kue__g.lock);
}

#ifdef KOI_H
KUE_EXPORT int kue_draw(kue_app * const app, koi_texture * const texture)
{
    if (app == NULL || texture == NULL) return 0;
    kue_collect();
    if (!kue__begin()) return 0;
    if (!app->opened && !kue__open(app)) app->failed = 1;
    if (app->failed) return 0;

    // the input since the last frame
    layz_key keys[KUE__KEYS];
    layz_input in = { 0 };
    char * data = NULL;
    size_t data_n = 0u;
    pthread_mutex_lock(&app->lock);
    in.mouse = (layz_point){ app->mouse_x, app->mouse_y };
    in.buttons = app->buttons | app->pressed;
    app->pressed = 0u;
    in.wheel = (layz_point){ app->wheel_x, app->wheel_y };
    app->wheel_x = app->wheel_y = 0.0f;
    memcpy(keys, app->keys, sizeof(layz_key) * app->keys_n);
    in.keys = keys, in.keys_n = (layz_u32)app->keys_n;
    app->keys_n = 0u;
    in.mods = app->mods;
    data = app->data, data_n = app->data_n;
    app->data = NULL;
    const float scale = app->scale;
    const unsigned want_w = app->width, want_h = app->height;
    const int projected = app->projected;
    float projection[9];
    memcpy(projection, app->projection, sizeof(projection));
    const unsigned projected_w = app->projected_w, projected_h = app->projected_h;
    const double now = app->time;
    pthread_mutex_unlock(&app->lock);
    // (in px: the texture's pixels over the scale)
    // (projected: the texture's pixels back onto its plane; behind it, away)
    if (projected && !kue__unproject(projection, in.mouse.x, in.mouse.y, &in.mouse.x, &in.mouse.y)) in.mouse = (layz_point){ -1.0e6f, -1.0e6f };
    else if (!projected) in.mouse.x /= scale, in.mouse.y /= scale;
    in.wheel.x /= scale, in.wheel.y /= scale;
    const float dt = now < 0.0 || app->last < 0.0 || now < app->last ? 0.0f : (float)(now - app->last);
    app->last = now;

    if (data != NULL)
    {
        if (kuijs_set_data(app->js, data, data_n) != kuijs_ok) kue__say(app, 2, "%s's data: %s", app->path, kuijs_last_error(app->js));
        free(data);
    }
    if (app->watch)
    {
        int changed = 0;
        for (unsigned i = 0; i < KUE__WATCH && kuijs_file(app->js, i) != NULL; i++)
        {
            const long long m = kue__modified(kuijs_file(app->js, i));
            if (m != app->seen[i] && app->seen[i] != 0) changed = 1;
            app->seen[i] = m;
        }
        if (changed && kuijs_reload(app->js) != kuijs_ok) kue__say(app, 2, "%s", kuijs_last_error(app->js));
        else if (changed) kue__say(app, 0, "%s: reloaded", app->path);
    }
    // (the engine's files given again)
    pthread_mutex_lock(&app->lock);
    const int given = app->files_changed;
    app->files_changed = 0;
    pthread_mutex_unlock(&app->lock);
    if (given && kuijs_reload(app->js) != kuijs_ok) kue__say(app, 2, "%s", kuijs_last_error(app->js));
    else if (given) kue__say(app, 0, "%s: reloaded", app->path);

    const koi_texture_desc d = koi_texture_get_desc(texture);
    unsigned w = d.width < kue__g.max_w ? d.width : kue__g.max_w;
    unsigned h = d.height < kue__g.max_h ? d.height : kue__g.max_h;
    if (want_w > 0u && want_w < w) w = want_w;
    if (want_h > 0u && want_h < h) h = want_h;
    if (w == 0u || h == 0u) return 0;
    const unsigned frames = app->frames;
    kue__push_hosts(app);
    kue__apply_sprites(app);
    if (kuijs_frame(app->js) != kuijs_ok && frames < 3u) kue__say(app, 2, "%s", kuijs_last_error(app->js));
    kue__take_out(app);
    kui_update(app->ui, &in, dt, projected ? (float)projected_w : (float)w / scale, projected ? (float)projected_h : (float)h / scale);
    const char * const cursor = kui_cursor_name(kui_get_cursor(app->ui));
    // (over an element, or a press begun over one still held)
    const kui_el over = kui_hit(app->ui, in.mouse.x, in.mouse.y);
    if (in.buttons == 0u) app->captured = 0;
    else if (app->captured == 0 && (in.buttons & ~app->held) != 0u) app->captured = over != 0u && over != kui_root(app->ui);
    app->held = in.buttons;
    const int wants = (over != 0u && over != kui_root(app->ui)) || app->captured;
    kui_keys taken;
    kui_get_keys(app->ui, &taken);

    kvg_set_viewport(0u, 0u, (kvg_u32)w, (kvg_u32)h);
    kvg_clear((kvg_color){ .c = { 0.0f, 0.0f, 0.0f, 0.0f } });
    int ok = kvg_begin_frame() == kvg_ok;
    if (ok)
    {
        kvg_push_scope();
        if (projected)
        {
            kvg_projection p = { .h = { 0 } };
            memcpy(p.h, projection, sizeof(p.h));
            kvg_set_projection(&p);
        }
        else kvg_scale(scale, scale);
        kui_draw(app->ui);
        kvg_pop_scope();
        ok = kvg_end_frame() == kvg_ok;
    }
    // (an _SRGB texture encodes itself; else the sRGB curve, as an 8-bit
    // UNORM's shown: a gamma pipeline's)
    const int srgb = d.format == KOI_FORMAT_RGBA8_UNORM_SRGB || d.format == KOI_FORMAT_BGRA8_UNORM_SRGB;
    const int wide = d.format == KOI_FORMAT_RGBA16_FLOAT || d.format == KOI_FORMAT_RGBA32_FLOAT;
    const kvg_texture target = { .texture = texture };
    if (ok) ok = kvg_encode(&target, srgb || wide ? kvg_encoding_linear : kvg_encoding_srgb) == kvg_ok;
    if (!ok) kue__say(app, 2, "%s: frame %u failed (%s)", app->path, frames, koi_get_error_string());

    pthread_mutex_lock(&app->lock);
    snprintf(app->cursor, sizeof(app->cursor), "%s", cursor != NULL ? cursor : "default");
    app->wants = wants;
    app->taken = taken;
    if (ok) app->frames++;
    pthread_mutex_unlock(&app->lock);
    return ok;
}
#endif

#ifdef KOI_METAL
#include <objc/message.h>
#include <objc/runtime.h>

static unsigned long kue__objc_ulong(void * const object, const char * const selector)
{
    return ((unsigned long (*)(void *, SEL))objc_msgSend)(object, sel_registerName(selector));
}

// a native texture (id<MTLTexture>) as koi's (NULL: it can't be)
static koi_texture * kue__wrap_metal(void * const texture)
{
    if (texture == NULL) return NULL;
    const koim_texture native = {
        .texture = texture,
        .format = kue__objc_ulong(texture, "pixelFormat"),
        .width = (uint32_t)kue__objc_ulong(texture, "width"),
        .height = (uint32_t)kue__objc_ulong(texture, "height"),
        .layers = (uint32_t)kue__objc_ulong(texture, "arrayLength"),
        .mip_levels = (uint32_t)kue__objc_ulong(texture, "mipmapLevelCount"),
        .samples = (uint32_t)kue__objc_ulong(texture, "sampleCount"),
    };
    koi_texture * wrapped = NULL;
    return koi_texture_from_koim(&native, &wrapped) == KOI_SUCCESS ? wrapped : NULL;
}

KUE_EXPORT int kue_draw_metal(kue_app * const app, void * const texture)
{
    if (app == NULL || texture == NULL || !kue__begin()) return 0;
    koi_texture * const wrapped = kue__wrap_metal(texture);
    if (wrapped == NULL)
    {
        kue__say(app, 2, "%s: the texture can't be drawn into (%s)", app->path, koi_get_error_string());
        return 0;
    }
    const int ok = kue_draw(app, wrapped);
    koi_texture_destroy(wrapped);
    return ok;
}
#else
KUE_EXPORT int kue_draw_metal(kue_app * const app, void * const texture)
{
    (void)texture;
    kue__say(app, 2, "no Metal in this build");
    return 0;
}
#endif

#ifdef KOI_D3D11
// a Direct3D 11 texture's format as koi's: its own (typed), else its
// family's (typeless) as sRGB or UNORM; -1 none koivg draws or samples
static int kue__d3d11_format(void * const resource, const int srgb)
{
    // (ID3D11Texture2D::GetDesc, its vtable's 11th: IUnknown's 3,
    // ID3D11DeviceChild's 4, ID3D11Resource's 3; its desc's 5th word the
    // DXGI_FORMAT)
    unsigned desc[16] = { 0 };
    void (* const get_desc)(void *, unsigned *) = (void (*)(void *, unsigned *))(*(void ***)resource)[10];
    get_desc(resource, desc);
    switch (desc[4])
    {
        case 27u: return srgb ? KOI_FORMAT_RGBA8_UNORM_SRGB : KOI_FORMAT_RGBA8_UNORM;
        case 28u: return KOI_FORMAT_RGBA8_UNORM;
        case 29u: return KOI_FORMAT_RGBA8_UNORM_SRGB;
        case 90u: return srgb ? KOI_FORMAT_BGRA8_UNORM_SRGB : KOI_FORMAT_BGRA8_UNORM;
        case 87u: return KOI_FORMAT_BGRA8_UNORM;
        case 91u: return KOI_FORMAT_BGRA8_UNORM_SRGB;
        case 70u: return srgb ? KOI_FORMAT_BC1_RGBA_UNORM_SRGB : KOI_FORMAT_BC1_RGBA_UNORM;
        case 71u: return KOI_FORMAT_BC1_RGBA_UNORM;
        case 72u: return KOI_FORMAT_BC1_RGBA_UNORM_SRGB;
        case 76u: return srgb ? KOI_FORMAT_BC3_RGBA_UNORM_SRGB : KOI_FORMAT_BC3_RGBA_UNORM;
        case 77u: return KOI_FORMAT_BC3_RGBA_UNORM;
        case 78u: return KOI_FORMAT_BC3_RGBA_UNORM_SRGB;
        case 97u: return srgb ? KOI_FORMAT_BC7_RGBA_UNORM_SRGB : KOI_FORMAT_BC7_RGBA_UNORM;
        case 98u: return KOI_FORMAT_BC7_RGBA_UNORM;
        case 99u: return KOI_FORMAT_BC7_RGBA_UNORM_SRGB;
        default: return -1;
    }
}

static koi_texture * kue__wrap_d3d11(void * const resource, const int srgb)
{
    if (resource == NULL) return NULL;
    const int format = kue__d3d11_format(resource, srgb);
    koi_texture * wrapped = NULL;
    return format >= 0 && koi_texture_from_koid11(resource, (koi_format)format, &wrapped) == KOI_SUCCESS ? wrapped : NULL;
}

KUE_EXPORT int kue_draw_d3d11(kue_app * const app, void * const texture, const int srgb)
{
    if (app == NULL || texture == NULL || !kue__begin()) return 0;
    koi_texture * const wrapped = kue__wrap_d3d11(texture, srgb);
    if (wrapped == NULL)
    {
        kue__say(app, 2, "%s: the texture can't be drawn into (%s)", app->path, koi_get_error_string());
        return 0;
    }
    const int ok = kue_draw(app, wrapped);
    koi_texture_destroy(wrapped);
    return ok;
}
#else
KUE_EXPORT int kue_draw_d3d11(kue_app * const app, void * const texture, const int srgb)
{
    (void)texture, (void)srgb;
    kue__say(app, 2, "no Direct3D 11 in this build");
    return 0;
}
#endif

#ifdef KOI_VULKAN
KUE_EXPORT int kue_vulkan_needs(void * const instance, void * const physical_device, const char * const ** const extensions,
    unsigned * const extensions_n, const void ** const features)
{
    // (its chain points into it: kept, not moved)
    static koiv_device_config config;
    if (koiv_device_config_get((VkInstance)instance, (VkPhysicalDevice)physical_device, &config) != KOI_SUCCESS) return 0;
    *extensions = config.extensions, *extensions_n = config.extension_count, *features = &config.features;
    return 1;
}

// a Vulkan image of the engine's as koi's (its view's; NULL: it can't be)
static koi_texture * kue__wrap_vulkan(const kue_vulkan_image * const image)
{
    if (image == NULL || image->image == NULL || image->view == NULL) return NULL;
    const koiv_texture native = {
        .image = (VkImage)image->image, .view = (VkImageView)image->view, .format = (VkFormat)image->format,
        .width = image->width, .height = image->height, .layers = 1u, .mip_levels = 1u, .samples = VK_SAMPLE_COUNT_1_BIT,
    };
    koi_texture * wrapped = NULL;
    return koi_texture_from_koiv(&native, &wrapped) == KOI_SUCCESS ? wrapped : NULL;
}

KUE_EXPORT int kue_draw_vulkan(kue_app * const app, const kue_vulkan_image * const target)
{
    if (app == NULL || target == NULL || !kue__begin()) return 0;
    koi_texture * const wrapped = kue__wrap_vulkan(target);
    if (wrapped == NULL)
    {
        kue__say(app, 2, "%s: the image can't be drawn into (%s)", app->path, koi_get_error_string());
        return 0;
    }
    const int ok = kue_draw(app, wrapped);
    koi_texture_destroy(wrapped);
    return ok;
}
#else
KUE_EXPORT int kue_vulkan_needs(void * const instance, void * const physical_device, const char * const ** const extensions,
    unsigned * const extensions_n, const void ** const features)
{
    (void)instance, (void)physical_device, (void)extensions, (void)extensions_n, (void)features;
    return 0;
}

KUE_EXPORT int kue_draw_vulkan(kue_app * const app, const kue_vulkan_image * const target)
{
    (void)target;
    kue__say(app, 2, "no Vulkan in this build");
    return 0;
}
#endif

#ifdef KOI_GLES30
// a GL texture of the engine's as koi's (NULL: it can't be)
static koi_texture * kue__wrap_gl(const kue_gl_texture * const texture)
{
    if (texture == NULL || texture->name == 0u) return NULL;
    // (GL_UNSIGNED_BYTE: the 8-bit formats it's given)
    const koigles20_texture native = {
        .texture = texture->name, .format = texture->internal_format, .type = 0x1401u,
        .width = texture->width, .height = texture->height, .mip_levels = 1u,
    };
    koi_texture * wrapped = NULL;
    return koi_texture_from_koigles20(&native, &wrapped) == KOI_SUCCESS ? wrapped : NULL;
}

KUE_EXPORT int kue_draw_gl(kue_app * const app, const kue_gl_texture * const target)
{
    if (app == NULL || target == NULL || !kue__begin()) return 0;
    // (the engine's GL state put back after koivg's draws, for engines that
    // keep a copy of it: Unity's web player doesn't take its own again
    // after a plugin event; the textures koivg samples keep the filters and
    // wraps koi's draws gave them)
    koigles30_state saved;
    const int restore = koigles30_state_save(&saved) == KOI_SUCCESS;
    koi_texture * const wrapped = kue__wrap_gl(target);
    int ok = 0;
    if (wrapped == NULL) kue__say(app, 2, "%s: the texture can't be drawn into (%s)", app->path, koi_get_error_string());
    else
    {
        ok = kue_draw(app, wrapped);
        koi_texture_destroy(wrapped);
    }
    if (restore) koigles30_state_restore(&saved);
    return ok;
}
#else
KUE_EXPORT int kue_draw_gl(kue_app * const app, const kue_gl_texture * const target)
{
    (void)target;
    kue__say(app, 2, "no OpenGL ES in this build");
    return 0;
}
#endif

// an engine's texture (its device's kind's) as koi's, a sprite set's:
// typeless ones sampled as sRGB (sprites' colors as their images')
static koi_texture * kue__wrap(void * const texture)
{
#ifdef KOI_METAL
    if (kue__g.kind == 1) return kue__wrap_metal(texture);
#endif
#ifdef KOI_D3D11
    if (kue__g.kind == 2) return kue__wrap_d3d11(texture, 1);
#endif
#ifdef KOI_VULKAN
    if (kue__g.kind == 3) return kue__wrap_vulkan((const kue_vulkan_image *)texture);
#endif
#ifdef KOI_GLES30
    if (kue__g.kind == 4) return kue__wrap_gl((const kue_gl_texture *)texture);
#endif
    (void)texture;
    return NULL;
}

#endif // KUI_ENGINE_IMPLEMENTED
#endif // KUI_ENGINE_IMPLEMENTATION
