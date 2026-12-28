// glfw3-harness: draws test scenes with koivg into its 1024x1024 (or
// --size) backing texture, shows them in a 512x512 window, and writes them as PNGs.
//
//   glfw3-harness <scene>              show a scene in a window
//   glfw3-harness --headless <scene>... | all
//                                      draw scenes without a window
//   glfw3-harness --list               the scenes
//
// Options:
//   --frames N        stop after N frames (windowed default 0: when the
//                     window closes; headless default 1)
//   --out DIR         after the last frame, write each scene's backing
//                     texture as DIR/<scene>.png
//   --policy next-frame|rerun|none
//                     kvg's overflow policy (windowed default next-frame,
//                     headless default rerun, so every saved frame is whole)
//   --format rgba16f|rgba8|rgba8_srgb
//                     the backing texture (default rgba16f; rgba8_srgb stores
//                     sRGB-encoded bytes, rgba8 linear ones)
//   --size N          the backing texture's size, N x N (default 1024)
//   --svg FILE        the SVG the tiger scenes draw (default
//                     tests/assets/svg/Ghostscript_Tiger.svg)
//   --svg-size S      draw the SVG's (0, 0) to (S, S) (an SVG without a
//                     viewBox, like Paris 30k: 1096.25)
//   --bench N         headless: after 30 frames to warm up, time N frames,
//                     2 in flight (nothing waits for a frame's GPU work but
//                     the frame two later), and print the median encode
//                     (kvg_begin_frame to the scene drawn) and submit
//                     (kvg_end_frame) times and the frame time (the N
//                     frames' wall time / N); overflow policy next-frame
//                     while warming up, then none (nothing read back)
//   --capture PATH    with --bench: capture the first timed frame's GPU work
//                     to PATH (Metal: a .gputrace for Xcode, with
//                     MTL_CAPTURE_ENABLED=1; Vulkan: RenderDoc)
//   --sync            with --bench: wait for each frame's GPU work before
//                     the next, and print the median submit + GPU time
//                     (kvg_end_frame, then koi_device_synchronize)
//                     A second line: the frames' periods (start to start;
//                     the median, p90, p99 and max), and a third (macOS):
//                     the instructions and cycles retired by this thread
//                     encoding and in kvg_end_frame (medians), and by the
//                     whole process a frame
//   --hot             with --bench: the thread at the highest priority
//                     (QOS_CLASS_USER_INTERACTIVE), polling for frames
//                     instead of sleeping, as a game loop runs: less noise
//                     from the CPU's clock and wake-ups
//   --profile N       with --bench: then GPU-time N frames (koi_profile_begin)
//                     and print each kernel's and render pass's time a
//                     frame, slowest first
//   --radix           tiles sorted by one radix sort instead of per draw
//   --hybrid BIN      the per-draw sort's buckets BIN and up packed and merge
//                     sorted (default 9: segments past 256 tiles; 0: none)
//   --no-subgroups    the per-draw sort's workgroup kernels, not its 32-wide
//                     subgroup ones
//   --cpu             render on the CPU (kvg_backend_cpu); koi only shows
//                     it. With --profile: each CPU stage's time a frame
//   --threads N       with --cpu: on N threads (kvg_cpu_pool; default 1)
//   --coarse          every draw by coarse rendering
//   --kernel-fine     coarse's fine as a kernel and a copy, even where it
//                     could run in the render pass
//
// Scenes animate with t, the time in seconds: the clock when windowed,
// frame / 60 when headless, so headless images are the same every run.
//
// Headless, the koi backend is koi's choice (KOI_BACKEND=metal, vulkan or
// webgpu picks one). Windowed, frames are drawn straight into the window
// (examples/present: --backend metal|webgpu|vulkan|gl|cpu, else
// KOI_BACKEND's, else Metal on macOS, WebGPU elsewhere; --cpu: cpu), on a
// render thread while the main thread waits for the window's events, so it
// keeps drawing while it's live resized (scriblz's way). The window's
// resizable: the scene's square (HARNESS_SIZE) is the largest that fits its
// framebuffer, centered. --out then writes the window's last frame, as
// it's shown (8-bit sRGB).

#define KOIVG_IMPLEMENTATION
#define KVG_CPU_POOL
#define MEMS_IMPLEMENTATION
#define HWDS_IMPLEMENTATION
#define HWRP_IMPLEMENTATION
#define WINDZ_IMPLEMENTATION
#define SCRIPZ_IMPLEMENTATION
#define KB_TEXT_SHAPE_IMPLEMENTATION
#define HWOTF_IMPLEMENTATION
#include "koivg.h"

#include "scenes.h"
#include "kvg_present.h"

#include <pthread.h>

#include <time.h>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <png.h>

#include <math.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __APPLE__
#include <dlfcn.h>
#include <libproc.h>
#include <pthread.h>
#include <unistd.h>
#endif

#define WINDOW_SIZE 512
#define MAX_SCENES 64

// the frame rendered on the CPU (--cpu)
static kvg_bool harness_cpu;

static uint16_t float_to_half(const float f)
{
    union { float f; uint32_t u; } v = { f };
    const uint32_t sign = (v.u >> 16) & 0x8000u;
    const int e = (int)((v.u >> 23) & 0xffu) - 127 + 15;
    uint32_t m = v.u & 0x7fffffu;
    if (e >= 31) return (uint16_t)(sign | 0x7c00u);
    if (e <= 0)
    {
        if (e < -10) return (uint16_t)sign;
        m |= 0x800000u;
        return (uint16_t)(sign | ((m >> (14 - e)) + ((m >> (13 - e)) & 1u)));
    }
    return (uint16_t)(sign | (((uint32_t)e << 10) + (m >> 13) + ((m >> 12) & 1u)));
}

// the target's pixels: RGBA16F (half) or RGBA8
static float srgb_decode(const float v)
{
    return v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f);
}

static float srgb_encode(const float v)
{
    return v <= 0.0031308f ? v * 12.92f : 1.055f * powf(v, 1.0f / 2.4f) - 0.055f;
}

static int read_target(void * const pixels, const kvg_bool half, const kvg_bool srgb)
{
    if (!harness_cpu) return koi_texture_read(kvg_get_target(), 0, 0, pixels, 0) == KOI_SUCCESS;
    kvg_pixels p;
    if (kvg_get_target_pixels(&p) != kvg_ok) return 0;
    for (uint32_t y = 0; y < HARNESS_SIZE; y++)
    {
        for (uint32_t x = 0; x < HARNESS_SIZE * 4u; x++)
        {
            float v = p.data[(size_t)y * p.stride + x];
            if (srgb && x % 4u != 3u) v = srgb_encode(v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v);
            const size_t i = (size_t)y * HARNESS_SIZE * 4u + x;
            if (half) ((uint16_t *)pixels)[i] = float_to_half(v);
            else ((uint8_t *)pixels)[i] = (uint8_t)(v <= 0.0f ? 0.0f : v >= 1.0f ? 255.0f : v * 255.0f + 0.5f);
        }
    }
    return 1;
}

/************** PNG ****************/

// As scriblz writes screenshots (examples/scenes/screenshot.h): an RGBA8
// target as an 8-bit PNG; an RGBA16F one as a 16-bit HDR PNG tagged by a
// cICP chunk (BT.2020 primaries, PQ transfer, full range), with 1.0 at SDR
// white (203 nits of PQ's 10000), so values above 1 survive. Colors are
// divided by alpha (the target is premultiplied).

#define HARNESS_SDR_NITS 203.0f
#define HARNESS_PQ_PEAK_NITS 10000.0f

static float half_to_float(const uint16_t h)
{
    const int e = (h >> 10) & 0x1f;
    const int m = h & 0x3ff;
    float v = e == 0 ? (float)m / 1024.0f / 16384.0f : (1.0f + (float)m / 1024.0f) * (float)(1 << e) / 32768.0f;
    if (e == 31) v = 65504.0f;
    return (h & 0x8000) ? -v : v;
}

static float linear_to_pq(const float y)
{
    if (!(y > 0.0f)) return 0.0f;
    if (y >= 1.0f) return 1.0f;
    const float m1 = 0.1593017578125f;
    const float m2 = 78.84375f;
    const float c1 = 0.8359375f;
    const float c2 = 18.8515625f;
    const float c3 = 18.6875f;
    const float ym1 = powf(y, m1);
    return powf((c1 + c2 * ym1) / (1.0f + c3 * ym1), m2);
}

static float clamp01(const float v)
{
    return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

// half: rgba16f, written as PQ; else 8-bit, srgb: its bytes encoded
static int write_png_rows(FILE * const file, const void * const pixels, const kvg_bool half, const kvg_bool srgb)
{
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png != NULL ? png_create_info_struct(png) : NULL;
    // volatile: kept across the longjmp of a libpng error
    unsigned char * volatile row = malloc((size_t)HARNESS_SIZE * 4u * (half ? 2u : 1u));
    if (png == NULL || info == NULL || row == NULL || setjmp(png_jmpbuf(png)))
    {
        png_destroy_write_struct(&png, &info);
        free(row);
        return 0;
    }
    png_init_io(png, file);
    png_set_IHDR(
        png, info, HARNESS_SIZE, HARNESS_SIZE, half ? 16 : 8,
        PNG_COLOR_TYPE_RGBA, PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_BASE, PNG_FILTER_TYPE_BASE
    );
    if (half) png_set_cICP(png, info, 9, 16, 0, 1);
    png_write_info(png, info);

    const float scale = HARNESS_SDR_NITS / HARNESS_PQ_PEAK_NITS;
    for (size_t y = 0; y < HARNESS_SIZE; y++)
    {
        for (size_t x = 0; x < HARNESS_SIZE; x++)
        {
            const size_t i = (y * HARNESS_SIZE + x) * 4u;
            float c[4];
            for (int k = 0; k < 4; k++)
            {
                c[k] = half ? half_to_float(((const uint16_t *)pixels)[i + k]) : ((const unsigned char *)pixels)[i + k] / 255.0f;
                if (srgb && k < 3) c[k] = srgb_decode(c[k]);
            }
            const float a = clamp01(c[3]);
            for (int k = 0; k < 4; k++)
            {
                const float straight = k < 3 ? (a > 0.0f ? c[k] / a : 0.0f) : a;
                if (half)
                {
                    // PNG samples are big-endian
                    const float v = k < 3 ? linear_to_pq(straight * scale) : straight;
                    const unsigned q = (unsigned)(clamp01(v) * 65535.0f + 0.5f);
                    row[x * 8u + (size_t)k * 2u] = (unsigned char)(q >> 8);
                    row[x * 8u + (size_t)k * 2u + 1u] = (unsigned char)(q & 0xffu);
                }
                else
                {
                    const float v = srgb && k < 3 ? srgb_encode(clamp01(straight)) : straight;
                    row[x * 4u + (size_t)k] = (unsigned char)(clamp01(v) * 255.0f + 0.5f);
                }
            }
        }
        png_write_row(png, row);
    }
    png_write_end(png, NULL);
    png_destroy_write_struct(&png, &info);
    free(row);
    return 1;
}

static int write_png(const char * const path, const kvg_bool half, const kvg_bool srgb)
{
    void * const pixels = malloc((size_t)HARNESS_SIZE * HARNESS_SIZE * (half ? 8u : 4u));
    FILE * const file = fopen(path, "wb");
    int ok = pixels != NULL && file != NULL && read_target(pixels, half, srgb);
    if (ok) ok = write_png_rows(file, pixels, half, srgb);
    if (file != NULL && fclose(file) != 0) ok = 0;
    free(pixels);
    if (!ok) fprintf(stderr, "glfw3-harness: writing %s failed (%s)\n", path, koi_get_error_string());
    return ok;
}

/************** main ****************/

static void usage(void)
{
    fprintf(stderr,
        "usage: glfw3-harness [options] <scene>\n"
        "       glfw3-harness --headless [options] <scene>... | all\n"
        "       glfw3-harness --list\n"
        "options: --frames N  --out DIR  --policy next-frame|rerun|none  --format rgba16f|rgba8|rgba8_srgb\n"
        "         --backend metal|webgpu|vulkan|gl|cpu (windowed)\n");
}

static void list_scenes(void)
{
    for (int i = 0; i < harness_scenes_n; i++)
    {
        printf("%-12s %s\n", harness_scenes[i].name, harness_scenes[i].description);
    }
    for (int i = 0; i < harness_tiger_scenes_n; i++)
    {
        printf("%-12s %s\n", harness_tiger_scenes[i].name, harness_tiger_scenes[i].description);
    }
}

static void glfw_error(const int code, const char * const description)
{
    fprintf(stderr, "glfw3-harness: GLFW error %d: %s\n", code, description);
}

/************** the window ****************/

// The window's input, gathered by GLFW's callbacks on the main thread and
// taken by the render thread each frame (harness_now). The clipboard is the
// system's, read on the main thread when a key's pressed with Control or
// Super (a paste's), and set there (GLFW's clipboard is the main thread's).
static struct
{
    pthread_mutex_t lock;
    double mouse_x, mouse_y;
    unsigned buttons;
    float wheel_x, wheel_y;
    harness_key keys[32];
    int keys_n;
    unsigned mods;
    // the window's size in points
    int width, height;
    char * clipboard;
    char * clipboard_set;
} window_input = { .lock = PTHREAD_MUTEX_INITIALIZER };

static kvg_present * window_present;

static char * copy_text(const char * const text)
{
    if (text == NULL) return NULL;
    const size_t n = strlen(text) + 1u;
    char * const out = malloc(n);
    if (out != NULL) memcpy(out, text, n);
    return out;
}

static void glfw_framebuffer(GLFWwindow * const window, const int width, const int height)
{
    (void)window;
    kvg_present_resize(window_present, width, height);
}

static void glfw_size(GLFWwindow * const window, const int width, const int height)
{
    (void)window;
    pthread_mutex_lock(&window_input.lock);
    window_input.width = width, window_input.height = height;
    pthread_mutex_unlock(&window_input.lock);
}

static void glfw_cursor(GLFWwindow * const window, const double x, const double y)
{
    (void)window;
    pthread_mutex_lock(&window_input.lock);
    window_input.mouse_x = x, window_input.mouse_y = y;
    pthread_mutex_unlock(&window_input.lock);
}

static void glfw_button(GLFWwindow * const window, const int button, const int action, const int mods)
{
    (void)window;
    if (button < 0 || button > 2) return;
    pthread_mutex_lock(&window_input.lock);
    window_input.mods = (unsigned)mods & 15u;
    if (action == GLFW_PRESS) window_input.buttons |= 1u << button;
    else window_input.buttons &= ~(1u << button);
    pthread_mutex_unlock(&window_input.lock);
}

static void glfw_scroll(GLFWwindow * const window, const double x, const double y)
{
    (void)window;
    pthread_mutex_lock(&window_input.lock);
    window_input.wheel_x += (float)x * 60.0f;
    window_input.wheel_y += (float)y * 60.0f;
    pthread_mutex_unlock(&window_input.lock);
}

static void push_key(const harness_key key)
{
    pthread_mutex_lock(&window_input.lock);
    if (window_input.keys_n < (int)(sizeof(window_input.keys) / sizeof(window_input.keys[0])))
    {
        window_input.keys[window_input.keys_n++] = key;
    }
    pthread_mutex_unlock(&window_input.lock);
}

static void glfw_key(GLFWwindow * const window, const int key, const int scancode, const int action, const int mods)
{
    (void)scancode;
    // (the modifiers held: a modifier's own press or release as it says)
    const unsigned mod = key == GLFW_KEY_LEFT_SHIFT || key == GLFW_KEY_RIGHT_SHIFT ? GLFW_MOD_SHIFT :
        key == GLFW_KEY_LEFT_CONTROL || key == GLFW_KEY_RIGHT_CONTROL ? GLFW_MOD_CONTROL :
        key == GLFW_KEY_LEFT_ALT || key == GLFW_KEY_RIGHT_ALT ? GLFW_MOD_ALT :
        key == GLFW_KEY_LEFT_SUPER || key == GLFW_KEY_RIGHT_SUPER ? GLFW_MOD_SUPER : 0u;
    pthread_mutex_lock(&window_input.lock);
    window_input.mods = mod == 0u ? (unsigned)mods & 15u : action == GLFW_RELEASE ? window_input.mods & ~mod : window_input.mods | mod;
    pthread_mutex_unlock(&window_input.lock);
    if (action == GLFW_PRESS && (mods & (GLFW_MOD_CONTROL | GLFW_MOD_SUPER)) != 0)
    {
        char * const text = copy_text(glfwGetClipboardString(window));
        pthread_mutex_lock(&window_input.lock);
        free(window_input.clipboard);
        window_input.clipboard = text;
        pthread_mutex_unlock(&window_input.lock);
    }
    push_key((harness_key){
        .key = key == GLFW_KEY_TAB ? 9u : (unsigned)key,
        .mods = (unsigned)mods & 15u,
        .action = action == GLFW_PRESS ? 0u : action == GLFW_REPEAT ? 1u : 2u,
    });
}

// text typed: a key of its codepoint
static void glfw_char(GLFWwindow * const window, const unsigned codepoint)
{
    (void)window;
    push_key((harness_key){ .codepoint = codepoint });
}

// (the render thread's: a copy of the clipboard, kept until the next read)
static const char * window_get_clipboard(void)
{
    static char * copy;
    free(copy);
    pthread_mutex_lock(&window_input.lock);
    copy = copy_text(window_input.clipboard);
    pthread_mutex_unlock(&window_input.lock);
    return copy;
}

static void window_set_clipboard(const char * const text)
{
    char * const a = copy_text(text), * const b = copy_text(text);
    pthread_mutex_lock(&window_input.lock);
    free(window_input.clipboard);
    free(window_input.clipboard_set);
    window_input.clipboard = a;
    window_input.clipboard_set = b;
    pthread_mutex_unlock(&window_input.lock);
    glfwPostEmptyEvent();
}

// the input since the last frame, as harness_now: the cursor in the scene's
// pixels (the framebuffer's, less the scene's offset in it)
static void window_input_take(const int fb_width, const int fb_height, const float x0, const float y0)
{
    pthread_mutex_lock(&window_input.lock);
    const float sx = window_input.width > 0 ? (float)fb_width / (float)window_input.width : 1.0f;
    const float sy = window_input.height > 0 ? (float)fb_height / (float)window_input.height : 1.0f;
    harness_now.mouse_x = (float)window_input.mouse_x * sx - x0;
    harness_now.mouse_y = (float)window_input.mouse_y * sy - y0;
    harness_now.buttons = window_input.buttons;
    harness_now.wheel_x = window_input.wheel_x, harness_now.wheel_y = window_input.wheel_y;
    memcpy(harness_now.keys, window_input.keys, sizeof(harness_key) * (size_t)window_input.keys_n);
    harness_now.keys_n = window_input.keys_n;
    harness_now.mods = window_input.mods;
    window_input.wheel_x = window_input.wheel_y = 0.0f;
    window_input.keys_n = 0;
    pthread_mutex_unlock(&window_input.lock);
}

typedef struct harness
{
    kvg_bool headless;
    kvg_target_format format;
    long frames;
    const char * out;
    // with out: the target's floats too (<scene>.f32); diff: compared with
    // another run's
    kvg_bool raw;
    const char * diff;
    long bench;
    // --sync: each benchmarked frame waited for before the next
    kvg_bool sync;
    // --hot: the benchmarking thread at the highest priority, polling for
    // frames instead of sleeping
    kvg_bool hot;
    // --capture: the first timed frame's GPU work captured there
    const char * capture;
    long profile;
    // windowed: the window and its presenter, the backend asked for, and
    // koivg's largest frame (the largest monitor's pixels)
    GLFWwindow * window;
    kvg_present * present;
    kvg_present_kind kind;
    int max_width, max_height;
} harness;

// draws a scene for the frames asked for (windowed: or until the window
// closes), then writes its PNG
static double now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

static int compare_doubles(const void * const a, const void * const b)
{
    const double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

// this thread's instructions and cycles retired: macOS's thread_selfcounts
// (no SDK header: looked up), else none (has false)
typedef struct bench_counts
{
    uint64_t instructions, cycles;
} bench_counts;

static kvg_bool bench_counts_get(bench_counts * const counts)
{
#ifdef __APPLE__
    static int (*selfcounts)(int, void *, size_t);
    static int looked;
    if (!looked)
    {
        looked = 1;
        selfcounts = (int (*)(int, void *, size_t))dlsym(RTLD_DEFAULT, "thread_selfcounts");
    }
    uint64_t c[2];
    if (selfcounts != NULL && selfcounts(1, c, sizeof(c)) == 0)
    {
        *counts = (bench_counts){ c[0], c[1] };
        return kvg_true;
    }
#endif
    *counts = (bench_counts){ 0, 0 };
    return kvg_false;
}

// the process's instructions retired, all its threads' (0: unknown)
static uint64_t bench_process_instructions(void)
{
#ifdef __APPLE__
    struct rusage_info_v4 r;
    if (proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&r) == 0) return r.ri_instructions;
#endif
    return 0;
}

// a sorted array's value at fraction q
static double bench_quantile(const double * const sorted, const long n, const double q)
{
    return n > 0 ? sorted[(long)(q * (double)(n - 1) + 0.5)] : 0.0;
}

// instructions this thread spent polling (--hot), left out of the process's
static uint64_t bench_polled;

// a frame waited for: polled (--hot), else slept on
static koi_result bench_wait(const harness * const h, koi_event * const event)
{
    if (!h->hot) return koi_event_wait(event);
    bench_counts from, to;
    const kvg_bool counted = bench_counts_get(&from);
    koi_result result;
    while ((result = koi_event_query(event)) == KOI_NOT_READY) {}
    if (counted && bench_counts_get(&to)) bench_polled += to.instructions - from.instructions;
    return result;
}

typedef struct profile_entry
{
    const char * name;
    double ms;
    long count;
} profile_entry;

static int compare_entries(const void * const a, const void * const b)
{
    const double x = ((const profile_entry *)a)->ms, y = ((const profile_entry *)b)->ms;
    return x > y ? -1 : x < y;
}

// --cpu --profile: each stage's time, from the CPU backend's stage hook
typedef struct cpu_profile
{
    double last;
    profile_entry entries[16];
    size_t entries_n;
} cpu_profile;

static void cpu_stage_done(void * const user, const char * const stage)
{
    cpu_profile * const p = (cpu_profile *)user;
    const double t = now_ms();
    size_t e = 0;
    while (e < p->entries_n && strcmp(p->entries[e].name, stage) != 0) e++;
    if (e == p->entries_n && p->entries_n < 16) p->entries[p->entries_n++] = (profile_entry){ .name = stage };
    if (e < p->entries_n)
    {
        p->entries[e].ms += t - p->last;
        p->entries[e].count++;
    }
    p->last = t;
}

static int profile_cpu_scene(harness * const h, const harness_scene * const scene, const long first_frame)
{
    const kvg_color background = { .c = { 1.0f, 1.0f, 1.0f, 1.0f } };
    kvg_api * const api = kvg_get_api();
    cpu_profile p = {0};
    api->cpu.stage_done = cpu_stage_done;
    api->cpu.stage_user = &p;
    double total = 0.0;
    for (long frame = 0; frame < h->profile; frame++)
    {
        if (kvg_begin_frame() != kvg_ok || kvg_clear_viewport(background) != kvg_ok) return 0;
        scene->draw((float)(first_frame + frame) / 60.0f);
        p.last = now_ms();
        const double start = p.last;
        if (kvg_end_frame() != kvg_ok) return 0;
        total += now_ms() - start;
    }
    api->cpu.stage_done = NULL;
    printf("%s: CPU render %.3f ms a frame (%ld frames)\n", scene->name, total / (double)h->profile, h->profile);
    for (size_t e = 0; e < p.entries_n; e++)
    {
        printf("  %8.3f ms %5.1f%%  %s\n", p.entries[e].ms / (double)h->profile, 100.0 * p.entries[e].ms / total, p.entries[e].name);
    }
    return 1;
}

// the GPU time of a scene's frames, by kernel and render pass (see --profile)
static int profile_scene(harness * const h, const harness_scene * const scene, const long first_frame)
{
    if (harness_cpu) return profile_cpu_scene(h, scene, first_frame);
    const kvg_color background = { .c = { 1.0f, 1.0f, 1.0f, 1.0f } };
    const uint32_t capacity = 2048;
    koi_profile_record * const records = malloc(capacity * sizeof(koi_profile_record));
    if (koi_profile_begin(capacity) != KOI_SUCCESS)
    {
        fprintf(stderr, "glfw3-harness: no GPU timestamps here (%s)\n", koi_get_error_string());
        free(records);
        return 0;
    }
    for (long frame = 0; frame < h->profile; frame++)
    {
        koi_timestamp_mark("frame");
        if (kvg_begin_frame() != kvg_ok || kvg_clear_viewport(background) != kvg_ok) return 0;
        scene->draw((float)(first_frame + frame) / 60.0f);
        if (kvg_end_frame() != kvg_ok) return 0;
    }
    koi_timestamp_mark("frame");
    uint32_t n = capacity;
    const koi_result ended = koi_profile_end(records, &n);
    if (ended != KOI_SUCCESS && ended != KOI_ERROR_OUT_OF_MEMORY) { free(records); return 0; }

    // each name's time, and the frames' busy time
    profile_entry * const entries = calloc(n + 1u, sizeof(profile_entry));
    size_t entries_n = 0;
    double busy = 0.0;
    long frames = 0;
    for (uint32_t i = 0; i < n; i++)
    {
        const koi_profile_record * const r = &records[i];
        if (r->kind == KOI_PROFILE_MARK)
        {
            frames++;
            continue;
        }
        const double ms = (double)(r->end_ns - r->start_ns) / 1e6;
        busy += ms;
        size_t e = 0;
        while (e < entries_n && strcmp(entries[e].name, r->name) != 0) e++;
        if (e == entries_n) entries[entries_n++] = (profile_entry){ .name = r->name };
        entries[e].ms += ms;
        entries[e].count++;
    }
    frames = frames > 1 ? frames - 1 : 1;
    qsort(entries, entries_n, sizeof(profile_entry), compare_entries);
    printf("%s: GPU busy %.3f ms a frame (%ld frames%s)\n",
        scene->name, busy / (double)frames, frames, ended == KOI_SUCCESS ? "" : ", records overflowed");
    for (size_t e = 0; e < entries_n; e++)
    {
        printf("  %8.3f ms %5.1f%%  x%-4.1f %s\n", entries[e].ms / (double)frames, 100.0 * entries[e].ms / busy,
            (double)entries[e].count / (double)frames, entries[e].name);
    }
    free(entries);
    free(records);
    return 1;
}

// frames in flight while benchmarking: the GPU is never left idle waiting
// for the CPU (an idle GPU between frames keeps Apple GPUs at a low clock)
#define BENCH_IN_FLIGHT 2

// a scene's frames timed (see --bench)
static int bench_scene(harness * const h, const harness_scene * const scene)
{
    const kvg_color background = { .c = { 1.0f, 1.0f, 1.0f, 1.0f } };
    const long warm = 30;
    double * const encode = malloc((size_t)h->bench * sizeof(double));
    double * const gpu = malloc((size_t)h->bench * sizeof(double));
    double * const submit = malloc((size_t)h->bench * sizeof(double));
    double * const total = malloc((size_t)h->bench * sizeof(double));
    // each timed frame's start (its period: to the next's), and the thread's
    // instructions and cycles encoding and in kvg_end_frame
    double * const starts = malloc((size_t)(h->bench + 1) * sizeof(double));
    double * const encode_ins = malloc((size_t)h->bench * sizeof(double));
    double * const submit_ins = malloc((size_t)h->bench * sizeof(double));
    double * const encode_cycles = malloc((size_t)h->bench * sizeof(double));
    double * const submit_cycles = malloc((size_t)h->bench * sizeof(double));
    kvg_bool counted = kvg_true;
    uint64_t process_from = 0;
    koi_event * in_flight[BENCH_IN_FLIGHT] = {0};
    double timed_from = 0.0;
#ifdef __APPLE__
    if (h->hot) pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#endif
    for (long frame = 0; frame < warm + h->bench; frame++)
    {
        // warmed up under next frame (the buffers grown to fit), the timed
        // frames read nothing back
        if (frame == warm && kvg_set_overflow_policy(kvg_overflow_policy_none) != kvg_ok) return 0;
        if (frame == warm)
        {
            timed_from = now_ms();
            process_from = bench_process_instructions();
            bench_polled = 0;
        }
        if (frame == warm && h->capture != NULL && koi_capture_begin(h->capture) != KOI_SUCCESS)
        {
            fprintf(stderr, "glfw3-harness: --capture: %s\n", koi_get_error_string());
            return 0;
        }
        const double t0 = now_ms();
        bench_counts c0, c1, c2;
        counted &= bench_counts_get(&c0);
        if (kvg_begin_frame() != kvg_ok || kvg_clear_viewport(background) != kvg_ok) return 0;
        scene->draw((float)frame / 60.0f);
        counted &= bench_counts_get(&c1);
        const double t1 = now_ms();
        if (kvg_end_frame() != kvg_ok)
        {
            fprintf(stderr, "glfw3-harness: %s: kvg_end_frame failed (%s)\n", scene->name, koi_get_error_string());
            return 0;
        }
        counted &= bench_counts_get(&c2);
        const double ts = now_ms();
        if (h->sync)
        {
            if (koi_device_synchronize() != KOI_SUCCESS) return 0;
        }
        else
        {
            // submitted; waits only for the frame BENCH_IN_FLIGHT back
            koi_event ** const slot = &in_flight[frame % BENCH_IN_FLIGHT];
            if (*slot != NULL)
            {
                if (bench_wait(h, *slot) != KOI_SUCCESS) return 0;
                koi_event_destroy(*slot);
                *slot = NULL;
            }
            if (koi_submit() != KOI_SUCCESS || koi_event_record(slot) != KOI_SUCCESS) return 0;
        }
        if (frame == warm && h->capture != NULL)
        {
            if (koi_device_synchronize() != KOI_SUCCESS || koi_capture_end() != KOI_SUCCESS) return 0;
            printf("glfw3-harness: %s: captured a frame to %s\n", scene->name, h->capture);
        }
        const double t2 = now_ms();
        if (frame < warm) continue;
        starts[frame - warm] = t0;
        encode_ins[frame - warm] = (double)(c1.instructions - c0.instructions);
        submit_ins[frame - warm] = (double)(c2.instructions - c1.instructions);
        encode_cycles[frame - warm] = (double)(c1.cycles - c0.cycles);
        submit_cycles[frame - warm] = (double)(c2.cycles - c1.cycles);
        encode[frame - warm] = t1 - t0;
        submit[frame - warm] = ts - t1;
        gpu[frame - warm] = t2 - t1;
        total[frame - warm] = t2 - t0;
    }
    const uint64_t process_to = bench_process_instructions() - bench_polled;
    starts[h->bench] = now_ms();
    for (int i = 0; i < BENCH_IN_FLIGHT; i++)
    {
        if (in_flight[i] == NULL) continue;
        if (bench_wait(h, in_flight[i]) != KOI_SUCCESS) return 0;
        koi_event_destroy(in_flight[i]);
    }
    if (koi_device_synchronize() != KOI_SUCCESS) return 0;
    const double per_frame = (now_ms() - timed_from) / (double)h->bench;
    if (kvg_set_overflow_policy(kvg_overflow_policy_default) != kvg_ok) return 0;
    kvg_frame_stats stats;
    kvg_get_frame_stats(&stats);
    qsort(encode, (size_t)h->bench, sizeof(double), compare_doubles);
    qsort(gpu, (size_t)h->bench, sizeof(double), compare_doubles);
    qsort(submit, (size_t)h->bench, sizeof(double), compare_doubles);
    qsort(total, (size_t)h->bench, sizeof(double), compare_doubles);
    const long m = h->bench / 2;
    if (h->sync)
    {
        printf("%-12s encode %7.3f ms   submit+gpu %7.3f ms (submit %.3f)   frame %7.3f ms (median of %ld, synchronized%s; overflowed %u)\n",
            scene->name, encode[m], gpu[m], submit[m], total[m], h->bench, h->hot ? ", hot" : "", (unsigned)stats.overflowed_frames);
    }
    else
    {
        printf("%-12s encode %7.3f ms   submit %7.3f ms   frame %7.3f ms (%ld frames, %d in flight%s; overflowed %u)\n",
            scene->name, encode[m], submit[m], per_frame, h->bench, BENCH_IN_FLIGHT, h->hot ? ", hot" : "", (unsigned)stats.overflowed_frames);
    }
    // the frames' periods (start to start: stalls show in the tail), and
    // the work: the thread's instructions and cycles (medians), the
    // process's instructions (all its threads, the driver's too) a frame
    for (long i = 0; i < h->bench; i++) starts[i] = starts[i + 1] - starts[i];
    qsort(starts, (size_t)h->bench, sizeof(double), compare_doubles);
    printf("%-12s period %7.3f ms   p90 %7.3f ms   p99 %7.3f ms   max %7.3f ms\n", scene->name,
        bench_quantile(starts, h->bench, 0.5), bench_quantile(starts, h->bench, 0.9),
        bench_quantile(starts, h->bench, 0.99), starts[h->bench - 1]);
    if (counted && process_to > 0)
    {
        qsort(encode_ins, (size_t)h->bench, sizeof(double), compare_doubles);
        qsort(submit_ins, (size_t)h->bench, sizeof(double), compare_doubles);
        qsort(encode_cycles, (size_t)h->bench, sizeof(double), compare_doubles);
        qsort(submit_cycles, (size_t)h->bench, sizeof(double), compare_doubles);
        printf("%-12s instructions encode %9.4f M   submit %9.4f M   process %9.4f M a frame   cycles encode %9.4f M   submit %9.4f M\n",
            scene->name, encode_ins[m] / 1e6, submit_ins[m] / 1e6, (double)(process_to - process_from) / (double)h->bench / 1e6,
            encode_cycles[m] / 1e6, submit_cycles[m] / 1e6);
    }
    free(starts);
    free(encode_ins);
    free(submit_ins);
    free(encode_cycles);
    free(submit_cycles);
    free(encode);
    free(gpu);
    free(submit);
    free(total);
    return h->profile > 0 ? profile_scene(h, scene, warm + h->bench) : 1;
}

// the target as floats (RGBA16F's halves widened)
static float * target_floats(void)
{
    const size_t n = (size_t)HARNESS_SIZE * HARNESS_SIZE * 4u;
    float * const out = malloc(n * sizeof(float));
    uint16_t * const half = malloc(n * sizeof(uint16_t));
    if (out == NULL || half == NULL || !read_target(half, kvg_true, kvg_false))
    {
        free(out);
        free(half);
        return NULL;
    }
    for (size_t i = 0; i < n; i++) out[i] = half_to_float(half[i]);
    free(half);
    return out;
}

// --raw writes the floats, --diff compares them with another run's
static int raw_scene(harness * const h, const harness_scene * const scene)
{
    const size_t n = (size_t)HARNESS_SIZE * HARNESS_SIZE * 4u;
    float * const pixels = target_floats();
    if (pixels == NULL) return 0;
    char path[1024];
    if (h->raw && h->out != NULL)
    {
        snprintf(path, sizeof(path), "%s/%s.f32", h->out, scene->name);
        FILE * const file = fopen(path, "wb");
        if (file == NULL || fwrite(pixels, sizeof(float), n, file) != n) fprintf(stderr, "glfw3-harness: writing %s failed\n", path);
        if (file != NULL) fclose(file);
    }
    if (h->diff != NULL)
    {
        snprintf(path, sizeof(path), "%s/%s.f32", h->diff, scene->name);
        float * const other = malloc(n * sizeof(float));
        FILE * const file = fopen(path, "rb");
        if (other == NULL || file == NULL || fread(other, sizeof(float), n, file) != n)
        {
            printf("%-12s diff: no %s\n", scene->name, path);
        }
        else
        {
            double worst = 0.0, sum = 0.0;
            size_t over = 0, far = 0, worst_i = 0;
            for (size_t i = 0; i < n; i++)
            {
                const double d = fabs((double)pixels[i] - (double)other[i]);
                if (d > worst) { worst = d; worst_i = i; }
                sum += d;
                if (d > 0.004) over++;
                if (d > 0.05) far++;
            }
            printf("%-12s diff: max %.4f at (%u, %u) mean %.6f  > 0.004: %.3f%%  > 0.05: %.3f%%\n", scene->name, worst,
                (unsigned)((worst_i / 4u) % HARNESS_SIZE), (unsigned)((worst_i / 4u) / HARNESS_SIZE), sum / (double)n,
                100.0 * (double)over / (double)n, 100.0 * (double)far / (double)n);
        }
        if (file != NULL) fclose(file);
        free(other);
    }
    free(pixels);
    return 1;
}

static int run_scene(harness * const h, const harness_scene * const scene)
{
    if (h->bench > 0) return bench_scene(h, scene);
    const kvg_color background = { .c = { 1.0f, 1.0f, 1.0f, 1.0f } };
    kvg_frame_stats stats;
    kvg_get_frame_stats(&stats);
    kvg_size overflowed = stats.overflowed_frames;
    for (long frame = 0; h->frames == 0 || frame < h->frames; frame++)
    {
        if (kvg_begin_frame() != kvg_ok || kvg_clear_viewport(background) != kvg_ok)
        {
            fprintf(stderr, "glfw3-harness: %s: starting frame %ld failed\n", scene->name, frame);
            return 0;
        }
        scene->draw((float)frame / 60.0f);
        harness_now.wheel_x = harness_now.wheel_y = 0.0f;
        harness_now.keys_n = 0;
        if (kvg_end_frame() != kvg_ok)
        {
            fprintf(stderr, "glfw3-harness: %s: kvg_end_frame failed (%s)\n", scene->name, koi_get_error_string());
            return 0;
        }

        kvg_get_frame_stats(&stats);
        if (stats.overflowed_frames != overflowed)
        {
            printf("glfw3-harness: %s: frame %ld: an earlier frame overflowed and drew nothing; buffers grown\n", scene->name, frame);
            overflowed = stats.overflowed_frames;
        }
        if (stats.runs > 1) printf("glfw3-harness: %s: frame %ld ran %u times to fit\n", scene->name, frame, stats.runs);
    }

    if (h->out != NULL)
    {
        char path[1024];
        snprintf(path, sizeof(path), "%s/%s.png", h->out, scene->name);
        if (!write_png(path, h->format == kvg_target_format_rgba16f, h->format == kvg_target_format_rgba8_srgb)) return 0;
        printf("glfw3-harness: wrote %s\n", path);
    }
    if (h->raw || h->diff != NULL) return raw_scene(h, scene);
    return 1;
}

// what main's options ask of koivg
typedef struct harness_setup
{
    kvg_u32 threads;
    kvg_overflow_policy policy;
    kvg_bool coarse, kernel_fine, radix, no_subgroups;
    int hybrid_bin;
} harness_setup;

// koivg's api on backend, its frames up to width by height (with --threads
// on the CPU: a pool's), made current; NULL if it couldn't be
static kvg_api * harness_start(
    const harness * const h, const harness_setup * const setup, const kvg_backend backend,
    const int width, const int height, kvg_cpu_pool ** const pool, const char * const backend_name
)
{
    *pool = NULL;
    if (backend != kvg_backend_koi && setup->threads > 1u && kvg_cpu_pool_create(setup->threads, pool) != kvg_ok)
    {
        fprintf(stderr, "glfw3-harness: making %u threads failed\n", (unsigned)setup->threads);
        return NULL;
    }
    kvg_options options = {
        .start_jobs = *pool != NULL ? kvg_cpu_pool_start : NULL,
        .finish_jobs = *pool != NULL ? kvg_cpu_pool_finish : NULL,
        .jobs_user = *pool,
        .max_dimensions = { .x = (kvg_u16)width, .y = (kvg_u16)height },
        .target_format = h->headless ? h->format : kvg_target_format_default,
        .overflow_policy = setup->policy,
        // the filters scene's blurred and shadowed layers
        .max_filter_layers = 16,
        .backend = backend,
        // the CPU's frame work: Paris 30k's batches and strips
        .cpu_frame_capacity = backend == kvg_backend_cpu ? (kvg_size)1024 * 1024 * 1024 : 0,
        // the noto scenes: Noto Color Emoji (24 MB), its glyphs' scenes and
        // their gradients
        .fonts_options = { .capacity = (scripz_size)64 << 20 },
        .gradients_capacity = 8192,
        .gradient_color_stops_capacity = 1u << 17,
        .gradient_colors_capacity = (kvg_size)16 << 20,
        .max_color_glyphs = 4096,
        .max_color_scenes = 4096,
        .color_scenes_capacity = (kvg_size)64 << 20,
    };
    kvg_api * api = NULL;
    if (kvg_api_init_alloc(&api, &options, &mems_system_allocator) != kvg_ok)
    {
        fprintf(stderr, "glfw3-harness: kvg_api_init failed (%s)\n", koi_get_error_string());
        kvg_cpu_pool_destroy(*pool);
        *pool = NULL;
        return NULL;
    }
    kvg_set_api(api);
    api->device.force_coarse = setup->coarse;
    if (setup->kernel_fine) api->device.pls = kvg_false;
    api->device.radix_sort = setup->radix;
    if (setup->no_subgroups) api->device.segsort_subgroups = kvg_false;
    if (setup->hybrid_bin >= 0) api->device.segsort_hybrid_bin = (kvg_u32)setup->hybrid_bin;
    const kvg_bool on_koi = backend == kvg_backend_koi;
    printf("glfw3-harness: %s, %s", backend_name, h->headless ?
        (h->format == kvg_target_format_rgba8 ? "rgba8 target, headless" : h->format == kvg_target_format_rgba8_srgb ? "rgba8_srgb target, headless" : "rgba16f target, headless") :
        "windowed");
    if (on_koi)
    {
        printf("%s%s, tiles sorted %s", setup->coarse ? ", all coarse" : "", api->device.pls ? ", fine in the render pass" : "",
            api->device.radix_sort ? "by radix" : api->device.segsort_subgroups ? "per draw (subgroups" : "per draw (workgroups");
        if (!api->device.radix_sort && api->device.segsort_hybrid_bin != 0u) printf(", hybrid from bucket %u", (unsigned)api->device.segsort_hybrid_bin);
        if (!api->device.radix_sort) printf(")");
    }
    else printf("; on the CPU, %u thread%s", (unsigned)setup->threads, setup->threads == 1u ? "" : "s");
    printf("\n");
    return api;
}

static void harness_stop(kvg_api * const api, kvg_cpu_pool * const pool)
{
    kvg_set_api(NULL);
    kvg_api_deinit_alloc(api, &mems_system_allocator);
    kvg_cpu_pool_destroy(pool);
}

// a window's frame (RGBA8, sRGB, opaque) as an 8-bit PNG
static int write_window_png(const char * const path, const unsigned char * const rgba, const int width, const int height)
{
    FILE * const file = fopen(path, "wb");
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png != NULL ? png_create_info_struct(png) : NULL;
    int ok = file != NULL && info != NULL;
    if (ok && !setjmp(png_jmpbuf(png)))
    {
        png_init_io(png, file);
        png_set_IHDR(png, info, (png_uint_32)width, (png_uint_32)height, 8, PNG_COLOR_TYPE_RGBA, PNG_INTERLACE_NONE,
            PNG_COMPRESSION_TYPE_BASE, PNG_FILTER_TYPE_BASE);
        png_write_info(png, info);
        for (int y = 0; y < height; y++) png_write_row(png, (png_bytep)(rgba + (size_t)y * (size_t)width * 4u));
        png_write_end(png, NULL);
    }
    else ok = 0;
    png_destroy_write_struct(&png, &info);
    if (file != NULL && fclose(file) != 0) ok = 0;
    if (!ok) fprintf(stderr, "glfw3-harness: writing %s failed\n", path);
    return ok;
}

// the render thread's frames: the scene, the window's largest square,
// centered in its framebuffer, until the window closes (or --frames)
static int window_frames(harness * const h, const harness_scene * const scene)
{
    const kvg_color background = { .c = { 1.0f, 1.0f, 1.0f, 1.0f } };
    kvg_frame_stats stats;
    kvg_get_frame_stats(&stats);
    kvg_size overflowed = stats.overflowed_frames;
    unsigned char * shot = NULL;
    int shot_done = 0, shot_w = 0, shot_h = 0;
    for (long frame = 0; !glfwWindowShouldClose(h->window) && (h->frames == 0 || frame < h->frames); frame++)
    {
        int width, height;
        kvg_present_size(h->present, &width, &height);
        if (width > h->max_width) width = h->max_width;
        if (height > h->max_height) height = h->max_height;
        if (width < 16 || height < 16)
        {
            // (minimized: nothing to draw)
            const struct timespec wait = { 0, 16 * 1000 * 1000 };
            nanosleep(&wait, NULL);
            frame--;
            continue;
        }
        harness_size = width < height ? width : height;
        const float x0 = (float)((width - harness_size) / 2), y0 = (float)((height - harness_size) / 2);
        window_input_take(width, height, x0, y0);
        kvg_set_viewport(0u, 0u, (kvg_u32)width, (kvg_u32)height);
        if (kvg_begin_frame() != kvg_ok || kvg_clear_viewport(background) != kvg_ok)
        {
            fprintf(stderr, "glfw3-harness: %s: starting frame %ld failed\n", scene->name, frame);
            free(shot);
            return 0;
        }
        kvg_push_scope();
        kvg_translate(x0, y0);
        harness_cursor = NULL;
        scene->draw((float)glfwGetTime());
        kvg_pop_scope();
        kvg_present_cursor(h->present, harness_cursor);
        if (kvg_end_frame() != kvg_ok)
        {
            fprintf(stderr, "glfw3-harness: %s: kvg_end_frame failed (%s)\n", scene->name, koi_get_error_string());
            free(shot);
            return 0;
        }
        kvg_get_frame_stats(&stats);
        if (stats.overflowed_frames != overflowed)
        {
            printf("glfw3-harness: %s: frame %ld: an earlier frame overflowed and drew nothing; buffers grown\n", scene->name, frame);
            overflowed = stats.overflowed_frames;
        }
        // (--out: the last frame, read back as it's shown)
        if (h->out != NULL && h->frames > 0 && frame + 1 == h->frames)
        {
            shot = malloc((size_t)width * (size_t)height * 4u);
            shot_w = width, shot_h = height;
            if (shot != NULL) kvg_present_capture(h->present, shot, width, height, &shot_done);
        }
        if (kvg_present_frame(h->present) != kvg_ok && frame < 3)
        {
            fprintf(stderr, "glfw3-harness: showing a frame failed (%s)\n", koi_get_error_string());
        }
    }
    int ok = 1;
    if (shot_done)
    {
        char path[1024];
        snprintf(path, sizeof(path), "%s/%s.png", h->out, scene->name);
        ok = write_window_png(path, shot, shot_w, shot_h);
        if (ok) printf("glfw3-harness: wrote %s\n", path);
    }
    free(shot);
    return ok;
}

typedef struct window_run
{
    harness * h;
    const harness_setup * setup;
    const harness_scene * scene;
    int status;
} window_run;

static void * window_render(void * const arg)
{
    window_run * const run = (window_run *)arg;
    harness * const h = run->h;
    run->status = 1;
    if (kvg_present_attach(h->present) == kvg_ok)
    {
        kvg_cpu_pool * pool = NULL;
        kvg_api * const api = harness_start(h, run->setup, kvg_present_kvg_backend(h->present), h->max_width, h->max_height,
            &pool, kvg_present_name(kvg_present_kind_of(h->present)));
        if (api != NULL)
        {
            run->status = window_frames(h, run->scene) ? 0 : 1;
            if (kvg_present_kvg_backend(h->present) != kvg_backend_cpu) koi_device_synchronize();
            harness_stop(api, pool);
        }
        kvg_present_detach(h->present);
    }
    else
    {
        fprintf(stderr, "glfw3-harness: starting %s failed (%s)\n", kvg_present_name(kvg_present_kind_of(h->present)), koi_get_error_string());
    }
    glfwSetWindowShouldClose(h->window, GLFW_TRUE);
    glfwPostEmptyEvent();
    return NULL;
}

// a scene in a window: the main thread waits for its events (and sets the
// clipboard); a render thread draws
static int run_window(harness * const h, const harness_setup * const setup, const harness_scene * const scene)
{
    glfwSetErrorCallback(glfw_error);
    if (!glfwInit())
    {
        fprintf(stderr, "glfw3-harness: no window system (try --headless)\n");
        return 1;
    }
    kvg_present_hints(h->kind);
    char title[128];
    snprintf(title, sizeof(title), "koivg: %s", scene->name);
    h->window = glfwCreateWindow(WINDOW_SIZE, WINDOW_SIZE, title, NULL, NULL);
    if (h->window == NULL || kvg_present_create(&h->present, h->window, h->kind) != kvg_ok)
    {
        fprintf(stderr, "glfw3-harness: showing koivg in a window failed (%s)\n", koi_get_error_string());
        glfwTerminate();
        return 1;
    }
    window_present = h->present;
    glfwGetWindowSize(h->window, &window_input.width, &window_input.height);
    glfwSetFramebufferSizeCallback(h->window, glfw_framebuffer);
    glfwSetWindowSizeCallback(h->window, glfw_size);
    glfwSetCursorPosCallback(h->window, glfw_cursor);
    glfwSetMouseButtonCallback(h->window, glfw_button);
    glfwSetScrollCallback(h->window, glfw_scroll);
    glfwSetKeyCallback(h->window, glfw_key);
    glfwSetCharCallback(h->window, glfw_char);
    window_input.clipboard = copy_text(glfwGetClipboardString(h->window));
    harness_get_clipboard = window_get_clipboard;
    harness_set_clipboard = window_set_clipboard;

    // (koivg's frames up to the largest monitor's pixels)
    int monitors_n = 0;
    GLFWmonitor ** const monitors = glfwGetMonitors(&monitors_n);
    for (int i = 0; i < monitors_n; i++)
    {
        const GLFWvidmode * const mode = glfwGetVideoMode(monitors[i]);
        float sx = 1.0f, sy = 1.0f;
        glfwGetMonitorContentScale(monitors[i], &sx, &sy);
        if (mode != NULL && (int)(mode->width * sx) > h->max_width) h->max_width = (int)(mode->width * sx);
        if (mode != NULL && (int)(mode->height * sy) > h->max_height) h->max_height = (int)(mode->height * sy);
    }
    if (h->max_width < 2048) h->max_width = 2048;
    if (h->max_height < 2048) h->max_height = 2048;

    window_run run = { .h = h, .setup = setup, .scene = scene, .status = 1 };
    pthread_t thread;
    if (pthread_create(&thread, NULL, window_render, &run) != 0) return 1;
    while (!glfwWindowShouldClose(h->window))
    {
        glfwWaitEvents();
        kvg_present_update_cursor(h->present);
        pthread_mutex_lock(&window_input.lock);
        char * const set = window_input.clipboard_set;
        window_input.clipboard_set = NULL;
        pthread_mutex_unlock(&window_input.lock);
        if (set != NULL) glfwSetClipboardString(h->window, set);
        free(set);
    }
    pthread_join(thread, NULL);

    harness_get_clipboard = NULL;
    harness_set_clipboard = NULL;
    kvg_present_destroy(h->present);
    glfwDestroyWindow(h->window);
    glfwTerminate();
    free(window_input.clipboard);
    free(window_input.clipboard_set);
    return run.status;
}

int main(int argc, char ** argv)
{
    kvg_u32 cpu_threads = 1u;
    harness h = { .frames = -1 };
    const harness_scene * scenes[MAX_SCENES];
    int scenes_n = 0;
    kvg_overflow_policy policy = kvg_overflow_policy_default;
    kvg_bool coarse = kvg_false, kernel_fine = kvg_false, radix = kvg_false, no_subgroups = kvg_false;
    int hybrid_bin = -1;
    for (int i = 1; i < argc; i++)
    {
        if (strcmp(argv[i], "--list") == 0)
        {
            list_scenes();
            return 0;
        }
        else if (strcmp(argv[i], "--headless") == 0)
        {
            h.headless = kvg_true;
        }
        else if (strcmp(argv[i], "--policy") == 0 && i + 1 < argc)
        {
            const char * const p = argv[++i];
            if (strcmp(p, "rerun") == 0) policy = kvg_overflow_policy_rerun;
            else if (strcmp(p, "next-frame") == 0) policy = kvg_overflow_policy_next_frame;
            else if (strcmp(p, "none") == 0) policy = kvg_overflow_policy_none;
            else return usage(), 2;
        }
        else if (strcmp(argv[i], "--format") == 0 && i + 1 < argc)
        {
            const char * const f = argv[++i];
            if (strcmp(f, "rgba16f") == 0) h.format = kvg_target_format_rgba16f;
            else if (strcmp(f, "rgba8") == 0) h.format = kvg_target_format_rgba8;
            else if (strcmp(f, "rgba8_srgb") == 0) h.format = kvg_target_format_rgba8_srgb;
            else return usage(), 2;
        }
        else if (strcmp(argv[i], "--size") == 0 && i + 1 < argc)
        {
            harness_size = (int)strtol(argv[++i], NULL, 10);
            if (harness_size < 16 || harness_size > 16384) return usage(), 2;
        }
        else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc)
        {
            h.frames = strtol(argv[++i], NULL, 10);
        }
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc)
        {
            h.out = argv[++i];
        }
        else if (strcmp(argv[i], "--svg") == 0 && i + 1 < argc)
        {
            harness_set_svg(argv[++i]);
        }
        else if (strcmp(argv[i], "--svg-size") == 0 && i + 1 < argc)
        {
            harness_set_svg_size(strtof(argv[++i], NULL));
        }
        else if (strcmp(argv[i], "--bench") == 0 && i + 1 < argc)
        {
            h.bench = strtol(argv[++i], NULL, 10);
            h.headless = kvg_true;
        }
        else if (strcmp(argv[i], "--sync") == 0)
        {
            h.sync = kvg_true;
        }
        else if (strcmp(argv[i], "--hot") == 0)
        {
            h.hot = kvg_true;
        }
        else if (strcmp(argv[i], "--capture") == 0 && i + 1 < argc)
        {
            h.capture = argv[++i];
        }
        else if (strcmp(argv[i], "--profile") == 0 && i + 1 < argc)
        {
            h.profile = strtol(argv[++i], NULL, 10);
        }
        else if (strcmp(argv[i], "--no-subgroups") == 0)
        {
            no_subgroups = kvg_true;
        }
        else if (strcmp(argv[i], "--hybrid") == 0 && i + 1 < argc)
        {
            hybrid_bin = atoi(argv[++i]);
        }
        else if (strcmp(argv[i], "--radix") == 0)
        {
            radix = kvg_true;
        }
        else if (strcmp(argv[i], "--raw") == 0)
        {
            h.raw = kvg_true;
        }
        else if (strcmp(argv[i], "--diff") == 0 && i + 1 < argc)
        {
            h.diff = argv[++i];
        }
        else if (strcmp(argv[i], "--cpu") == 0)
        {
            harness_cpu = kvg_true;
        }
        else if (strcmp(argv[i], "--backend") == 0 && i + 1 < argc)
        {
            h.kind = kvg_present_parse(argv[++i]);
            if (h.kind == ~0u) return usage(), 2;
        }
        else if (strcmp(argv[i], "--threads") == 0 && i + 1 < argc)
        {
            cpu_threads = (kvg_u32)atoi(argv[++i]);
        }
        else if (strcmp(argv[i], "--coarse") == 0)
        {
            coarse = kvg_true;
        }
        else if (strcmp(argv[i], "--kernel-fine") == 0)
        {
            kernel_fine = kvg_true;
        }
        else if (strcmp(argv[i], "all") == 0)
        {
            for (int s = 0; s < harness_scenes_n && scenes_n < MAX_SCENES; s++) scenes[scenes_n++] = &harness_scenes[s];
        }
        else if (argv[i][0] != '-' && scenes_n < MAX_SCENES)
        {
            scenes[scenes_n] = harness_find_scene(argv[i]);
            if (scenes[scenes_n] == NULL)
            {
                fprintf(stderr, "glfw3-harness: no scene named %s; the scenes are:\n", argv[i]);
                list_scenes();
                return 2;
            }
            scenes_n++;
        }
        else
        {
            return usage(), 2;
        }
    }
    if (scenes_n == 0 || (!h.headless && scenes_n != 1))
    {
        if (scenes_n > 1) fprintf(stderr, "glfw3-harness: a window shows one scene; draw several with --headless\n");
        return usage(), 2;
    }
    if (h.frames < 0) h.frames = h.headless ? 1 : 0;
    if (h.headless && h.frames == 0) h.frames = 1;
    if (h.bench > 0 && policy == kvg_overflow_policy_default) policy = kvg_overflow_policy_next_frame;
    if (h.headless && policy == kvg_overflow_policy_default) policy = kvg_overflow_policy_rerun;

    harness_setup setup = {
        .threads = cpu_threads, .policy = policy, .coarse = coarse, .kernel_fine = kernel_fine,
        .radix = radix, .no_subgroups = no_subgroups, .hybrid_bin = hybrid_bin,
    };
    if (!h.headless)
    {
        if (harness_cpu && h.kind == kvg_present_auto) h.kind = kvg_present_cpu;
        return run_window(&h, &setup, scenes[0]);
    }

    const char * const backend_env = getenv("KOI_BACKEND");
    const koi_backend gpu_order[] = { KOI_BACKEND_METAL, KOI_BACKEND_VULKAN, KOI_BACKEND_WEBGPU, KOI_BACKEND_NONE };
    koi_context * context = NULL;
    if (koi_init(backend_env != NULL ? NULL : gpu_order, &context) != KOI_SUCCESS)
    {
        fprintf(stderr, "glfw3-harness: koi_init: %s\n", koi_get_error_string());
        return 1;
    }
    koi_set_context(context);
    const koi_backend backend = koi_context_get_backend(context);
    if (backend == KOI_BACKEND_CPU || backend == KOI_BACKEND_GLES20)
    {
        fprintf(stderr, "glfw3-harness: koi started a backend this harness can't draw with (set KOI_BACKEND)\n");
        return 1;
    }
    if (h.format == kvg_target_format_default) h.format = kvg_target_format_rgba16f;

    kvg_cpu_pool * pool = NULL;
    kvg_api * const api = harness_start(&h, &setup, harness_cpu ? kvg_backend_cpu : kvg_backend_koi,
        HARNESS_SIZE, HARNESS_SIZE, &pool, koi_backend_name(backend));
    if (api == NULL) return 1;

    int status = 0;
    for (int s = 0; s < scenes_n && status == 0; s++)
    {
        if (!run_scene(&h, scenes[s])) status = 1;
    }

    harness_stop(api, pool);
    koi_context_destroy(context);
    return status;
}
