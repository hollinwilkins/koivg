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
// The koi backend is koi's choice (KOI_BACKEND=metal, vulkan or webgpu
// picks one). The window has a desktop OpenGL context; each frame the
// texture is read back, uploaded and blitted to the window (scaled to its
// framebuffer, 1024x1024 on a 2x display).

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

#define WINDOW_SIZE 512
#define MAX_SCENES 64

/************** desktop OpenGL (Metal, Vulkan, WebGPU) ****************/

// the few OpenGL 3.2 functions the blit needs, from glfwGetProcAddress
typedef unsigned int GLuint;
typedef unsigned int GLenum;
typedef int GLint;
typedef int GLsizei;
typedef unsigned int GLbitfield;

enum
{
    GL_TEXTURE_2D = 0x0DE1,
    GL_TEXTURE_MIN_FILTER = 0x2801,
    GL_TEXTURE_MAG_FILTER = 0x2800,
    GL_LINEAR = 0x2601,
    GL_RGBA = 0x1908,
    GL_RGBA8 = 0x8058,
    GL_RGBA16F = 0x881A,
    GL_UNSIGNED_BYTE = 0x1401,
    GL_HALF_FLOAT = 0x140B,
    GL_READ_FRAMEBUFFER = 0x8CA8,
    GL_DRAW_FRAMEBUFFER = 0x8CA9,
    GL_COLOR_ATTACHMENT0 = 0x8CE0,
    GL_COLOR_BUFFER_BIT = 0x4000,
    GL_UNPACK_ALIGNMENT = 0x0CF5,
};

static struct
{
    void (*GenTextures)(GLsizei, GLuint *);
    void (*BindTexture)(GLenum, GLuint);
    void (*TexParameteri)(GLenum, GLenum, GLint);
    void (*TexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *);
    void (*TexSubImage2D)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *);
    void (*PixelStorei)(GLenum, GLint);
    void (*GenFramebuffers)(GLsizei, GLuint *);
    void (*BindFramebuffer)(GLenum, GLuint);
    void (*FramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
    void (*BlitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
    void (*ClearColor)(float, float, float, float);
    void (*Clear)(GLbitfield);
} gl;

static void gl_load(void ** const fn, const char * const name)
{
    *fn = (void *)glfwGetProcAddress(name);
    if (*fn == NULL)
    {
        fprintf(stderr, "glfw3-harness: OpenGL has no %s\n", name);
        exit(1);
    }
}
#define GL_LOAD(name) gl_load((void **)&gl.name, "gl" #name)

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

typedef struct blitter
{
    GLuint texture;
    GLuint framebuffer;
    kvg_bool half;
    void * pixels;
} blitter;

static void blitter_init(blitter * const b, const kvg_bool half)
{
    GL_LOAD(GenTextures), GL_LOAD(BindTexture), GL_LOAD(TexParameteri), GL_LOAD(TexImage2D);
    GL_LOAD(TexSubImage2D), GL_LOAD(PixelStorei), GL_LOAD(GenFramebuffers), GL_LOAD(BindFramebuffer);
    GL_LOAD(FramebufferTexture2D), GL_LOAD(BlitFramebuffer), GL_LOAD(ClearColor), GL_LOAD(Clear);

    b->half = half;
    b->pixels = malloc((size_t)HARNESS_SIZE * HARNESS_SIZE * (half ? 8u : 4u));
    gl.GenTextures(1, &b->texture);
    gl.BindTexture(GL_TEXTURE_2D, b->texture);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gl.TexImage2D(
        GL_TEXTURE_2D, 0, half ? GL_RGBA16F : GL_RGBA8, HARNESS_SIZE, HARNESS_SIZE, 0,
        GL_RGBA, half ? GL_HALF_FLOAT : GL_UNSIGNED_BYTE, NULL
    );
    gl.GenFramebuffers(1, &b->framebuffer);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, b->framebuffer);
    gl.FramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, b->texture, 0);
}

// the target's row 0 is the image's top: uploaded as GL's row 0 (its
// bottom), so the blit flips it
static int blitter_present(blitter * const b, const int width, const int height)
{
    if (!read_target(b->pixels, b->half, kvg_false))
    {
        fprintf(stderr, "glfw3-harness: reading the target: %s\n", koi_get_error_string());
        return 0;
    }
    gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
    gl.BindTexture(GL_TEXTURE_2D, b->texture);
    gl.TexSubImage2D(
        GL_TEXTURE_2D, 0, 0, 0, HARNESS_SIZE, HARNESS_SIZE,
        GL_RGBA, b->half ? GL_HALF_FLOAT : GL_UNSIGNED_BYTE, b->pixels
    );
    gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    gl.ClearColor(0, 0, 0, 1);
    gl.Clear(GL_COLOR_BUFFER_BIT);
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, b->framebuffer);
    gl.BlitFramebuffer(0, 0, HARNESS_SIZE, HARNESS_SIZE, 0, height, width, 0, GL_COLOR_BUFFER_BIT, GL_LINEAR);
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
        "options: --frames N  --out DIR  --policy next-frame|rerun|none  --format rgba16f|rgba8|rgba8_srgb\n");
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

// input for interactive scenes (harness_now): the wheel and keys since the
// last frame (the cursor and buttons read each frame)
static void glfw_scroll(GLFWwindow * const window, const double x, const double y)
{
    (void)window;
    harness_now.wheel_x += (float)x * 60.0f;
    harness_now.wheel_y += (float)y * 60.0f;
}

static void glfw_key(GLFWwindow * const window, const int key, const int scancode, const int action, const int mods)
{
    (void)window, (void)scancode;
    if (harness_now.keys_n >= (int)(sizeof(harness_now.keys) / sizeof(harness_now.keys[0]))) return;
    harness_now.keys[harness_now.keys_n++] = (harness_key){
        .key = key == GLFW_KEY_TAB ? 9u : (unsigned)key,
        .mods = (unsigned)mods & 15u,
        .action = action == GLFW_PRESS ? 0u : action == GLFW_REPEAT ? 1u : 2u,
    };
}

// text typed: a key of its codepoint
static void glfw_char(GLFWwindow * const window, const unsigned codepoint)
{
    (void)window;
    if (harness_now.keys_n >= (int)(sizeof(harness_now.keys) / sizeof(harness_now.keys[0]))) return;
    harness_now.keys[harness_now.keys_n++] = (harness_key){ .codepoint = codepoint };
}

static GLFWwindow * clipboard_window;

static const char * glfw_get_clipboard(void)
{
    return clipboard_window != NULL ? glfwGetClipboardString(clipboard_window) : NULL;
}

static void glfw_set_clipboard(const char * const text)
{
    if (clipboard_window != NULL) glfwSetClipboardString(clipboard_window, text);
}

static void read_input(GLFWwindow * const window)
{
    double x, y;
    int width, height;
    glfwGetCursorPos(window, &x, &y);
    glfwGetWindowSize(window, &width, &height);
    harness_now.mouse_x = width > 0 ? (float)(x * HARNESS_SIZE / width) : 0.0f;
    harness_now.mouse_y = height > 0 ? (float)(y * HARNESS_SIZE / height) : 0.0f;
    harness_now.buttons =
        (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS ? 1u : 0u) |
        (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS ? 2u : 0u) |
        (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS ? 4u : 0u);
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
    // --capture: the first timed frame's GPU work captured there
    const char * capture;
    long profile;
    GLFWwindow * window;
    blitter blit;
} harness;

// shows the frame in the window
static int present(harness * const h)
{
    int width, height;
    glfwGetFramebufferSize(h->window, &width, &height);
    if (!blitter_present(&h->blit, width, height))
    {
        return 0;
    }
    glfwSwapBuffers(h->window);
    return 1;
}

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
    koi_event * in_flight[BENCH_IN_FLIGHT] = {0};
    double timed_from = 0.0;
    for (long frame = 0; frame < warm + h->bench; frame++)
    {
        // warmed up under next frame (the buffers grown to fit), the timed
        // frames read nothing back
        if (frame == warm && kvg_set_overflow_policy(kvg_overflow_policy_none) != kvg_ok) return 0;
        if (frame == warm) timed_from = now_ms();
        if (frame == warm && h->capture != NULL && koi_capture_begin(h->capture) != KOI_SUCCESS)
        {
            fprintf(stderr, "glfw3-harness: --capture: %s\n", koi_get_error_string());
            return 0;
        }
        const double t0 = now_ms();
        if (kvg_begin_frame() != kvg_ok || kvg_clear_viewport(background) != kvg_ok) return 0;
        scene->draw((float)frame / 60.0f);
        const double t1 = now_ms();
        if (kvg_end_frame() != kvg_ok)
        {
            fprintf(stderr, "glfw3-harness: %s: kvg_end_frame failed (%s)\n", scene->name, koi_get_error_string());
            return 0;
        }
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
                if (koi_event_wait(*slot) != KOI_SUCCESS) return 0;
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
        encode[frame - warm] = t1 - t0;
        submit[frame - warm] = ts - t1;
        gpu[frame - warm] = t2 - t1;
        total[frame - warm] = t2 - t0;
    }
    for (int i = 0; i < BENCH_IN_FLIGHT; i++)
    {
        if (in_flight[i] == NULL) continue;
        if (koi_event_wait(in_flight[i]) != KOI_SUCCESS) return 0;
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
        printf("%-12s encode %7.3f ms   submit+gpu %7.3f ms (submit %.3f)   frame %7.3f ms (median of %ld, synchronized; overflowed %u)\n",
            scene->name, encode[m], gpu[m], submit[m], total[m], h->bench, (unsigned)stats.overflowed_frames);
    }
    else
    {
        printf("%-12s encode %7.3f ms   submit %7.3f ms   frame %7.3f ms (%ld frames, %d in flight; overflowed %u)\n",
            scene->name, encode[m], submit[m], per_frame, h->bench, BENCH_IN_FLIGHT, (unsigned)stats.overflowed_frames);
    }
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
        if (!h->headless)
        {
            glfwPollEvents();
            if (glfwWindowShouldClose(h->window)) break;
            read_input(h->window);
        }
        if (kvg_begin_frame() != kvg_ok || kvg_clear_viewport(background) != kvg_ok)
        {
            fprintf(stderr, "glfw3-harness: %s: starting frame %ld failed\n", scene->name, frame);
            return 0;
        }
        scene->draw(h->headless ? (float)frame / 60.0f : (float)glfwGetTime());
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
        if (!h->headless && !present(h)) return 0;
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

int main(int argc, char ** argv)
{
    kvg_u32 cpu_threads = 1u;
    kvg_cpu_pool * pool = NULL;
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

    const char * const backend_env = getenv("KOI_BACKEND");

    if (!h.headless)
    {
        glfwSetErrorCallback(glfw_error);
        if (!glfwInit())
        {
            fprintf(stderr, "glfw3-harness: no window system (try --headless)\n");
            return 1;
        }
        glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
        glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_API);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
        char title[128];
        snprintf(title, sizeof(title), "koivg: %s", scenes[0]->name);
        h.window = glfwCreateWindow(WINDOW_SIZE, WINDOW_SIZE, title, NULL, NULL);
        if (h.window == NULL)
        {
            glfwTerminate();
            return 1;
        }
        glfwMakeContextCurrent(h.window);
        glfwSwapInterval(1);
        glfwSetScrollCallback(h.window, glfw_scroll);
        glfwSetKeyCallback(h.window, glfw_key);
        glfwSetCharCallback(h.window, glfw_char);
        clipboard_window = h.window;
        harness_get_clipboard = glfw_get_clipboard;
        harness_set_clipboard = glfw_set_clipboard;
    }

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

    if (harness_cpu && cpu_threads > 1u && kvg_cpu_pool_create(cpu_threads, &pool) != kvg_ok)
    {
        fprintf(stderr, "glfw3-harness: making %u threads failed\n", (unsigned)cpu_threads);
        return 1;
    }
    kvg_options options = {
        .start_jobs = pool != NULL ? kvg_cpu_pool_start : NULL,
        .finish_jobs = pool != NULL ? kvg_cpu_pool_finish : NULL,
        .jobs_user = pool,
        .max_dimensions = { .x = HARNESS_SIZE, .y = HARNESS_SIZE },
        .target_format = h.format,
        .overflow_policy = policy,
        // the filters scene's blurred and shadowed layers
        .max_filter_layers = 16,
        .backend = harness_cpu ? kvg_backend_cpu : kvg_backend_koi,
        // the CPU's frame work: Paris 30k's batches and strips
        .cpu_frame_capacity = harness_cpu ? (kvg_size)1024 * 1024 * 1024 : 0,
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
        return 1;
    }
    kvg_set_api(api);
    api->device.force_coarse = coarse;
    if (kernel_fine) api->device.pls = kvg_false;
    api->device.radix_sort = radix;
    if (no_subgroups) api->device.segsort_subgroups = kvg_false;
    if (hybrid_bin >= 0) api->device.segsort_hybrid_bin = (kvg_u32)hybrid_bin;
    printf("glfw3-harness: %s, %s target, %s%s%s, tiles sorted %s", koi_backend_name(backend),
        h.format == kvg_target_format_rgba8 ? "rgba8" : h.format == kvg_target_format_rgba8_srgb ? "rgba8_srgb" : "rgba16f", h.headless ? "headless" : "windowed",
        coarse ? ", all coarse" : "", api->device.pls ? ", fine in the render pass" : "",
        api->device.radix_sort ? "by radix" : api->device.segsort_subgroups ? "per draw (subgroups" : "per draw (workgroups");
    if (!api->device.radix_sort && api->device.segsort_hybrid_bin != 0u) printf(", hybrid from bucket %u", (unsigned)api->device.segsort_hybrid_bin);
    printf("%s%s\n", api->device.radix_sort ? "" : ")", harness_cpu ? "; rendered on the CPU" : "");
    if (harness_cpu) printf("glfw3-harness: %u CPU thread%s\n", (unsigned)cpu_threads, cpu_threads == 1u ? "" : "s");

    int status = 0;
    if (!h.headless) blitter_init(&h.blit, h.format == kvg_target_format_rgba16f);

    for (int s = 0; s < scenes_n && status == 0; s++)
    {
        if (!run_scene(&h, scenes[s])) status = 1;
    }

    free(h.blit.pixels);
    kvg_api_deinit_alloc(api, &mems_system_allocator);
    kvg_cpu_pool_destroy(pool);
    koi_context_destroy(context);
    if (h.window != NULL) glfwDestroyWindow(h.window);
    if (!h.headless) glfwTerminate();
    return status;
}
