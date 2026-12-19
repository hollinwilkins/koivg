// glfw3-harness: draws test scenes with koivg into its 1024x1024 backing
// texture, shows them in a 512x512 window, and writes them as PNGs.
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
//   --policy next-frame|rerun
//                     kvg's overflow policy (windowed default next-frame,
//                     headless default rerun, so every saved frame is whole)
//   --format rgba16f|rgba8
//                     the backing texture (default rgba16f; rgba8 on
//                     OpenGL ES 2.0, which reads back only RGBA8)
//
// Scenes animate with t, the time in seconds: the clock when windowed,
// frame / 60 when headless, so headless images are the same every run.
//
// The koi backend is koi's choice (KOI_BACKEND=metal, vulkan, webgpu or
// gles20 picks one). How the texture reaches the window:
//
// - Metal, Vulkan, WebGPU: the window has a desktop OpenGL context; each
//   frame the texture is read back, uploaded and blitted to the window
//   (scaled to its framebuffer, 1024x1024 on a 2x display).
// - OpenGL ES 2.0: the window has an EGL OpenGL ES 2.0 context, which koi
//   wraps, and a draw samples the texture into the window directly. GLFW
//   and koi must load the same libEGL (on macOS, ANGLE's: GLFW finds it by
//   name through the rpath koicc adds; else put its directory on
//   DYLD_LIBRARY_PATH); the harness stops if koi's context isn't the
//   window's. Headless, koi makes a context of its own.

#define KOIVG_IMPLEMENTATION
#define MEMS_IMPLEMENTATION
#define HWDS_IMPLEMENTATION
#define HWRP_IMPLEMENTATION
#define SLUGZ_IMPLEMENTATION
#include "koivg.h"

#include "scenes.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
// glfw3native.h's, without needing EGL's headers (EGLContext is a pointer)
GLFWAPI void * glfwGetEGLContext(GLFWwindow * window);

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
static int blitter_present(blitter * const b, koi_texture * const target, const int width, const int height)
{
    if (koi_texture_read(target, 0, 0, b->pixels, 0) != KOI_SUCCESS)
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

/************** OpenGL ES 2.0 ****************/

typedef struct harness_blit_varyings
{
    koi_f32_4 position __position__;
    koi_f32_2 uv;
} harness_blit_varyings;

// two triangles over the window; the target's row 0 (v = 0) at the top
__koigles20_vertex__ harness_blit_varyings harness_blit_vs(const float scale)
{
    const unsigned corner = koi_vertex_index;
    const float x = corner == 1u || corner == 2u || corner == 4u ? 1.0f : -1.0f;
    const float y = corner == 2u || corner == 4u || corner == 5u ? -1.0f : 1.0f;
    harness_blit_varyings out;
    out.position = koi_f32_4_make(x * scale, y * scale, 0.0f, 1.0f);
    out.uv = koi_f32_2_make((x + 1.0f) * 0.5f, (1.0f - y) * 0.5f);
    return out;
}

__koigles20_fragment__ koi_f32_4 harness_blit_fs(const harness_blit_varyings in, koi_texture2d target, koi_sampler sampler)
{
    return koi_texture2d_sample(target, sampler, in.uv);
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

static int write_png_rows(FILE * const file, const void * const pixels, const kvg_bool half)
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
                    row[x * 4u + (size_t)k] = (unsigned char)(clamp01(straight) * 255.0f + 0.5f);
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

static int write_png(const char * const path, koi_texture * const target, const kvg_bool half)
{
    void * const pixels = malloc((size_t)HARNESS_SIZE * HARNESS_SIZE * (half ? 8u : 4u));
    FILE * const file = fopen(path, "wb");
    int ok = pixels != NULL && file != NULL && koi_texture_read(target, 0, 0, pixels, 0) == KOI_SUCCESS;
    if (ok) ok = write_png_rows(file, pixels, half);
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
        "options: --frames N  --out DIR  --policy next-frame|rerun  --format rgba16f|rgba8\n");
}

static void list_scenes(void)
{
    for (int i = 0; i < harness_scenes_n; i++)
    {
        printf("%-10s %s\n", harness_scenes[i].name, harness_scenes[i].description);
    }
}

static void glfw_error(const int code, const char * const description)
{
    fprintf(stderr, "glfw3-harness: GLFW error %d: %s\n", code, description);
}

typedef struct harness
{
    kvg_bool headless;
    kvg_bool gles;
    kvg_target_format format;
    long frames;
    const char * out;
    GLFWwindow * window;
    blitter blit;
    koi_sampler sampler;
} harness;

// shows the frame in the window
static int present(harness * const h)
{
    int width, height;
    glfwGetFramebufferSize(h->window, &width, &height);
    if (h->gles)
    {
#ifdef KOI_GLES20
        const koi_result drawn = koigles20_draw(
            harness_blit_vs,
            harness_blit_fs,
            koigles20_draw_config(.vertex_count = 6, .viewport = { 0, 0, (double)width, (double)height }),
            (1.0f),
            (kvg_get_target(), h->sampler)
        );
        if (drawn != KOI_SUCCESS)
        {
            fprintf(stderr, "glfw3-harness: drawing to the window: %s\n", koi_get_error_string());
            return 0;
        }
#endif
    }
    else if (!blitter_present(&h->blit, kvg_get_target(), width, height))
    {
        return 0;
    }
    glfwSwapBuffers(h->window);
    return 1;
}

// draws a scene for the frames asked for (windowed: or until the window
// closes), then writes its PNG
static int run_scene(harness * const h, const harness_scene * const scene)
{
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
        }
        if (kvg_begin_frame() != kvg_ok || kvg_clear(background) != kvg_ok)
        {
            fprintf(stderr, "glfw3-harness: %s: starting frame %ld failed\n", scene->name, frame);
            return 0;
        }
        scene->draw(h->headless ? (float)frame / 60.0f : (float)glfwGetTime());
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
        if (!write_png(path, kvg_get_target(), h->format == kvg_target_format_rgba16f)) return 0;
        printf("glfw3-harness: wrote %s\n", path);
    }
    return 1;
}

int main(int argc, char ** argv)
{
    harness h = { .frames = -1 };
    const harness_scene * scenes[MAX_SCENES];
    int scenes_n = 0;
    kvg_overflow_policy policy = kvg_overflow_policy_default;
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
            else return usage(), 2;
        }
        else if (strcmp(argv[i], "--format") == 0 && i + 1 < argc)
        {
            const char * const f = argv[++i];
            if (strcmp(f, "rgba16f") == 0) h.format = kvg_target_format_rgba16f;
            else if (strcmp(f, "rgba8") == 0) h.format = kvg_target_format_rgba8;
            else return usage(), 2;
        }
        else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc)
        {
            h.frames = strtol(argv[++i], NULL, 10);
        }
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc)
        {
            h.out = argv[++i];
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
    if (h.headless && policy == kvg_overflow_policy_default) policy = kvg_overflow_policy_rerun;

    const char * const backend_env = getenv("KOI_BACKEND");
    h.gles = backend_env != NULL && strcmp(backend_env, "gles20") == 0;

    if (!h.headless)
    {
        glfwSetErrorCallback(glfw_error);
        if (!glfwInit())
        {
            fprintf(stderr, "glfw3-harness: no window system (try --headless)\n");
            return 1;
        }
        glfwWindowHint(GLFW_RESIZABLE, GLFW_FALSE);
        if (h.gles)
        {
            glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_ES_API);
            glfwWindowHint(GLFW_CONTEXT_CREATION_API, GLFW_EGL_CONTEXT_API);
            glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 2);
            glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
        }
        else
        {
            glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_API);
            glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
            glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
            glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
            glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
        }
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
    }

    // OpenGL ES 2.0 wraps the window's context, current on this thread
    // (headless: makes one of its own)
    const koi_backend gpu_order[] = { KOI_BACKEND_METAL, KOI_BACKEND_VULKAN, KOI_BACKEND_WEBGPU, KOI_BACKEND_NONE };
    koi_context * context = NULL;
    if (koi_init(backend_env != NULL ? NULL : gpu_order, &context) != KOI_SUCCESS)
    {
        fprintf(stderr, "glfw3-harness: koi_init: %s\n", koi_get_error_string());
        return 1;
    }
    koi_set_context(context);
    const koi_backend backend = koi_context_get_backend(context);
    if (backend == KOI_BACKEND_CPU || (backend == KOI_BACKEND_GLES20) != h.gles)
    {
        fprintf(stderr, "glfw3-harness: koi started a backend this harness can't draw with (set KOI_BACKEND)\n");
        return 1;
    }
#ifdef KOI_GLES20
    // koi must draw with the window's context, not one of its own: both
    // must have loaded the same libEGL
    if (h.gles && !h.headless && koigles20_context_get_egl_context(context) != glfwGetEGLContext(h.window))
    {
        fprintf(stderr, "glfw3-harness: koi didn't wrap the window's EGL context (GLFW and koi loaded different libEGLs?)\n");
        return 1;
    }
#endif
    if (h.format == kvg_target_format_default) h.format = h.gles ? kvg_target_format_rgba8 : kvg_target_format_rgba16f;

    kvg_options options = {
        .max_dimensions = { .x = HARNESS_SIZE, .y = HARNESS_SIZE },
        .target_format = h.format,
        .overflow_policy = policy,
    };
    kvg_api * api = NULL;
    if (kvg_api_init_alloc(&api, &options, &mems_system_allocator) != kvg_ok)
    {
        fprintf(stderr, "glfw3-harness: kvg_api_init failed (%s)\n", koi_get_error_string());
        return 1;
    }
    kvg_set_api(api);
    printf("glfw3-harness: %s, %s target, %s\n", koi_backend_name(backend),
        h.format == kvg_target_format_rgba8 ? "rgba8" : "rgba16f", h.headless ? "headless" : "windowed");

    int status = 0;
    if (!h.headless)
    {
        if (h.gles)
        {
            if (koi_sampler_create(koi_sampler_desc(.min_filter = KOI_FILTER_LINEAR, .mag_filter = KOI_FILTER_LINEAR), &h.sampler) != KOI_SUCCESS)
            {
                fprintf(stderr, "glfw3-harness: koi_sampler_create: %s\n", koi_get_error_string());
                status = 1;
            }
        }
        else
        {
            blitter_init(&h.blit, h.format == kvg_target_format_rgba16f);
        }
    }

    for (int s = 0; s < scenes_n && status == 0; s++)
    {
        if (!run_scene(&h, scenes[s])) status = 1;
    }

    free(h.blit.pixels);
    if (h.sampler != NULL) koi_sampler_destroy(h.sampler);
    kvg_api_deinit_alloc(api, &mems_system_allocator);
    koi_context_destroy(context);
    if (h.window != NULL) glfwDestroyWindow(h.window);
    if (!h.headless) glfwTerminate();
    return status;
}
