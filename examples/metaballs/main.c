// metaballs: a field of drifting metaballs (after redraw's "Metaball Field"),
// each group's discs one shape, a signed distance fused by smooth unions, in
// a coverage shader (kvg_create_coverage_shader). One draw a group: its
// translucent fill blends once where its discs overlap, and the last group's
// stroke follows the shape's outline, a band around its edge from the same
// shader. In a window on any of koivg's backends (examples/present), or a
// page (the wasm presets).
//
//     metaballs [--backend metal|webgpu|vulkan|gl|cpu] [--size WxH]
//               [--shot file.png [--frames N]]
//
// --shot: N frames (300), a 60th of a second each, then the frame as a PNG
// and the frames' mean time, and out. The CPU backend has no coverage
// shaders: its discs are drawn as circles, overlaps and all.

#define KOIVG_IMPLEMENTATION
#define MEMS_IMPLEMENTATION
#define HWDS_IMPLEMENTATION
#define HWRP_IMPLEMENTATION
#define WINDZ_IMPLEMENTATION
#define SCRIPZ_IMPLEMENTATION
#define KB_TEXT_SHAPE_IMPLEMENTATION
#define HWOTF_IMPLEMENTATION

#include "koivg.h"
#include "kvg_present.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#ifdef __EMSCRIPTEN__
#   include <GLFW/emscripten_glfw3.h>
#   include <emscripten/emscripten.h>
#else
#   include <png.h>
#endif

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GROUPS 4
#define MAX_DISCS 36

// A group's shape: its discs' distances, each smooth-unioned into those
// before it (the polynomial smooth minimum, its blend k pixels), and how
// much of the pixel is inside it, or (a stroke's width given) within half
// that of its edge (its distance over its gradient's length, carried through
// the unions: a smooth union's distance grows slower than a pixel a pixel in
// its necks). Its parameters: (discs, k, stroke width in pixels or 0, -),
// then a disc a vector: (x, y, radius, -).
static const char blobs_source[] =
    "float kvg_shading_coverage(koi_f32_2 p, koi_f32_2 dx, koi_f32_2 dy, int at)\n"
    "{\n"
    "    int v = at / 4;\n"
    "    koi_f32_4 head = koi_hook_load_f32_4(params, v);\n"
    "    int n = (int)head.x;\n"
    "    float k = head.y;\n"
    "    float d = 1e30f;\n"
    "    float gx = 0.0f;\n"
    "    float gy = 0.0f;\n"
    "    for (int i = 0; i < 36; i++)\n"
    "    {\n"
    "        if (i >= n) break;\n"
    "        koi_f32_4 c = koi_hook_load_f32_4(params, v + 1 + i);\n"
    "        float ex = p.x - c.x;\n"
    "        float ey = p.y - c.y;\n"
    "        float l = sqrtf(ex * ex + ey * ey) + 1e-6f;\n"
    "        float di = l - c.z;\n"
    "        float h = fmaxf(k - fabsf(d - di), 0.0f) / k;\n"
    "        float t = di < d ? 1.0f - 0.5f * h : 0.5f * h;\n"
    "        gx = gx + (ex / l - gx) * t;\n"
    "        gy = gy + (ey / l - gy) * t;\n"
    "        d = fminf(d, di) - h * h * k * 0.25f;\n"
    "    }\n"
    "    float g = fmaxf(sqrtf(gx * gx + gy * gy), 0.1f);\n"
    "    float e = d / (g * sqrtf(dx.x * dx.x + dx.y * dx.y));\n"
    "    float cover = head.z > 0.0f ? 0.5f * head.z - fabsf(e) + 0.5f : 0.5f - e;\n"
    "    return fminf(fmaxf(cover, 0.0f), 1.0f);\n"
    "}\n";

typedef struct group
{
    int count;
    float k, speed, scale;
    float rgba[4];
} group;

static const group groups[GROUPS] = {
    { 24, 40.0f, 0.35f, 2.2f, { 42.0f / 255.0f, 50.0f / 255.0f, 86.0f / 255.0f, 1.0f } },
    { 36, 28.0f, 0.55f, 1.0f, { 32.0f / 255.0f, 128.0f / 255.0f, 141.0f / 255.0f, 0.92f } },
    { 36, 22.0f, 0.8f, 1.0f, { 186.0f / 255.0f, 104.0f / 255.0f, 200.0f / 255.0f, 0.82f } },
    { 28, 18.0f, 1.15f, 1.0f, { 255.0f / 255.0f, 176.0f / 255.0f, 59.0f / 255.0f, 0.85f } },
};

typedef struct disc
{
    float x, y, r, amp, fx, fy, phase;
} disc;

static disc discs[GROUPS][MAX_DISCS];

// (a seeded generator, the same field every run: redraw's, word for word)
static uint32_t seed = 0x9e3779b9u;

static float next_random(void)
{
    seed += 0x6d2b79f5u;
    uint32_t t = (seed ^ (seed >> 15)) * (1u | seed);
    t = (t + (t ^ (t >> 7)) * (61u | t)) ^ t;
    return (float)((double)(t ^ (t >> 14)) / 4294967296.0);
}

static void make_discs(void)
{
    for (int gi = 0; gi < GROUPS; gi++)
    {
        for (int i = 0; i < groups[gi].count; i++)
        {
            disc * const d = &discs[gi][i];
            d->x = -0.06f + next_random() * 1.12f;
            d->y = -0.06f + next_random() * 1.12f;
            d->r = 0.03f + next_random() * 0.055f;
            d->amp = 0.02f + next_random() * 0.035f;
            d->fx = 0.00015f + next_random() * 0.00035f;
            d->fy = 0.00015f + next_random() * 0.00035f;
            d->phase = next_random() * 6.2831853f;
        }
    }
}

// a color as designed (sRGB), as koivg takes it (linear)
static float linear(const float c)
{
    return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}

static kvg_color rgba(const float * const c)
{
    return (kvg_color){ .c = { linear(c[0]), linear(c[1]), linear(c[2]), c[3] } };
}

static void circle(const float x, const float y, const float r)
{
    const float k = 0.5522847f * r;
    kvg_begin_path();
    kvg_move_to(x + r, y);
    kvg_cubic_to(x + r, y + k, x + k, y + r, x, y + r);
    kvg_cubic_to(x - k, y + r, x - r, y + k, x - r, y);
    kvg_cubic_to(x - r, y - k, x - k, y - r, x, y - r);
    kvg_cubic_to(x + k, y - r, x + r, y - k, x + r, y);
    kvg_close();
    kvg_end_path();
}

// the field at time ms, width by height pixels, ratio of them a point (its
// blends and stroke in points)
static void draw_field(kvg_shader * const blobs, const float width, const float height, const float ratio, const double time)
{
    static const float ground[4] = { 14.0f / 255.0f, 16.0f / 255.0f, 26.0f / 255.0f, 1.0f };
    static const float rim[4] = { 1.0f, 236.0f / 255.0f, 200.0f / 255.0f, 0.5f };
    kvg_set_stroke(&(kvg_stroke){ .width = 0.0f });
    kvg_set_fill(kvg_fill_non_zero);
    kvg_set_fill_color(rgba(ground));
    kvg_draw_rect(0.0f, 0.0f, width, height);

    for (int gi = 0; gi < GROUPS; gi++)
    {
        const group * const g = &groups[gi];
        float params[4 + 4 * MAX_DISCS] = { (float)g->count, g->k * ratio, 0.0f, 0.0f };
        float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
        const double t = time * g->speed;
        for (int i = 0; i < g->count; i++)
        {
            const disc * const d = &discs[gi][i];
            const float cx = d->x * width + d->amp * height * (float)cos(t * d->fx + d->phase);
            const float cy = d->y * height + d->amp * height * (float)sin(t * d->fy + d->phase);
            const float r = d->r * g->scale * height;
            float * const c = params + 4 + 4 * i;
            c[0] = cx, c[1] = cy, c[2] = r, c[3] = 0.0f;
            x0 = fminf(x0, cx - r), y0 = fminf(y0, cy - r);
            x1 = fmaxf(x1, cx + r), y1 = fmaxf(y1, cy + r);
        }
        kvg_set_fill_color(rgba(g->rgba));
        if (blobs == NULL)
        {
            for (int i = 0; i < g->count; i++) circle(params[4 + 4 * i], params[5 + 4 * i], params[6 + 4 * i]);
            continue;
        }
        // (the union reaches no further than its discs; room for the
        // stroke's outer half and a pixel's antialiasing)
        const float pad = 4.0f * ratio;
        kvg_coverage coverage = {
            .shader = blobs, .x = x0 - pad, .y = y0 - pad, .width = x1 - x0 + 2.0f * pad, .height = y1 - y0 + 2.0f * pad,
            .params = params, .params_n = (kvg_u32)(4 + 4 * g->count),
        };
        kvg_draw_coverage(&coverage);
        if (gi == GROUPS - 1)
        {
            params[2] = 3.0f * ratio;
            kvg_set_fill_color(rgba(rim));
            kvg_draw_coverage(&coverage);
        }
    }
}

#ifdef __EMSCRIPTEN__
static void write_png(const char * const path, unsigned char * const pixels, const int width, const int height)
{
    (void)pixels, (void)width, (void)height;
    printf("metaballs: no --shot on the web (%s)\n", path);
}
#else
// RGBA bytes (sRGB, premultiplied) as a PNG, unpremultiplied
static void write_png(const char * const path, unsigned char * const pixels, const int width, const int height)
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
        for (int y = 0; y < height; y++)
        {
            unsigned char * const row = pixels + (size_t)y * (size_t)width * 4u;
            for (int x = 0; x < width; x++)
            {
                unsigned char * const p = row + x * 4;
                for (int k = 0; k < 3 && p[3] != 0u; k++) p[k] = (unsigned char)(p[k] * 255u / p[3] > 255u ? 255u : p[k] * 255u / p[3]);
            }
            png_write_row(png, row);
        }
        png_write_end(png, NULL);
    }
    else ok = 0;
    png_destroy_write_struct(&png, &info);
    if (file != NULL) fclose(file);
    printf(ok ? "metaballs: wrote %s\n" : "metaballs: writing %s failed\n", path);
}
#endif

static void on_framebuffer(GLFWwindow * const window, const int width, const int height)
{
    kvg_present_resize((kvg_present *)glfwGetWindowUserPointer(window), width, height);
}

static int usage(void)
{
    fprintf(stderr, "usage: metaballs [--backend metal|webgpu|vulkan|gl|cpu] [--size WxH] [--shot file.png [--frames N]]\n");
    return 2;
}

int main(int argc, char ** argv)
{
    int width = 1280, height = 720, frames = 300;
    const char * shot_path = NULL;
    kvg_present_kind kind = kvg_present_auto;
    for (int i = 1; i < argc; i++)
    {
        const int more = i + 1 < argc;
        if (strcmp(argv[i], "--size") == 0 && more)
        {
            if (sscanf(argv[++i], "%dx%d", &width, &height) != 2 || width < 64 || height < 64) return usage();
        }
        else if (strcmp(argv[i], "--shot") == 0 && more) shot_path = argv[++i];
        else if (strcmp(argv[i], "--frames") == 0 && more) frames = atoi(argv[++i]);
        else if (strcmp(argv[i], "--backend") == 0 && more)
        {
            kind = kvg_present_parse(argv[++i]);
            if (kind == ~0u) return usage();
        }
        else return usage();
    }
    make_discs();

    if (!glfwInit())
    {
        fprintf(stderr, "metaballs: no window system\n");
        return 1;
    }
    kvg_present_hints(kind);
    GLFWwindow * const window = glfwCreateWindow(width, height, "Metaball Field", NULL, NULL);
    if (window == NULL)
    {
        glfwTerminate();
        return 1;
    }
#ifdef __EMSCRIPTEN__
    emscripten_glfw_make_canvas_resizable(window, "#canvas-container", NULL);
#endif
    kvg_present * present = NULL;
    if (kvg_present_create(&present, window, kind) != kvg_ok || kvg_present_attach(present) != kvg_ok)
    {
        fprintf(stderr, "metaballs: showing koivg in the window failed (%s)\n", koi_get_error_string());
        glfwTerminate();
        return 1;
    }
    printf("metaballs: %s\n", kvg_present_name(kvg_present_kind_of(present)));
    glfwSetWindowUserPointer(window, present);
    glfwSetFramebufferSizeCallback(window, on_framebuffer);

    // (koivg's frames up to the largest monitor's pixels)
    int max_w = 2048, max_h = 2048, monitors_n = 0;
    GLFWmonitor ** const monitors = glfwGetMonitors(&monitors_n);
    for (int i = 0; i < monitors_n; i++)
    {
        const GLFWvidmode * const mode = glfwGetVideoMode(monitors[i]);
        float sx = 1.0f, sy = 1.0f;
        glfwGetMonitorContentScale(monitors[i], &sx, &sy);
        if (mode != NULL && (int)(mode->width * sx) > max_w) max_w = (int)(mode->width * sx);
        if (mode != NULL && (int)(mode->height * sy) > max_h) max_h = (int)(mode->height * sy);
    }
    const kvg_backend backend = kvg_present_kvg_backend(present);
    const kvg_options options = {
        .max_dimensions = { .x = (kvg_u32)max_w, .y = (kvg_u32)max_h },
        .backend = backend,
        .cpu_frame_capacity = backend == kvg_backend_cpu ? (kvg_size)256 << 20 : 0,
    };
    kvg_api * api = NULL;
    if (kvg_api_init_alloc(&api, &options, &mems_system_allocator) != kvg_ok)
    {
        fprintf(stderr, "metaballs: koivg's start failed (%s)\n", koi_get_error_string());
        return 1;
    }
    kvg_set_api(api);
    kvg_shader * blobs = NULL;
    if (backend != kvg_backend_cpu)
    {
        kvg_effect_error error;
        if (kvg_create_coverage_shader(blobs_source, &blobs, &error) != kvg_ok)
        {
            fprintf(stderr, "metaballs: the shader: %d:%d: %s (circles instead)\n", error.line, error.column, error.message);
            blobs = NULL;
        }
    }

    unsigned char * shot = NULL;
    int shot_done = 0, status = 0;
    const double started = glfwGetTime();
    for (int frame = 0; !glfwWindowShouldClose(window); frame++)
    {
#ifdef __EMSCRIPTEN__
        if (frame > 0) koi_wait_frame();
#endif
        glfwPollEvents();
        int fw, fh;
        kvg_present_size(present, &fw, &fh);
        if (fw <= 0 || fh <= 0) continue;
        if (fw > max_w) fw = max_w;
        if (fh > max_h) fh = max_h;
        // (--shot: a 60th of a second a frame, whatever it took)
        const double time = shot_path != NULL ? frame * 1000.0 / 60.0 : (glfwGetTime() - started) * 1000.0;

        kvg_set_viewport(0u, 0u, (kvg_u32)fw, (kvg_u32)fh);
        kvg_clear((kvg_color){ .c = { 0.0f, 0.0f, 0.0f, 1.0f } });
        if (kvg_begin_frame() != kvg_ok) break;
        float ratio = 1.0f;
        glfwGetWindowContentScale(window, &ratio, NULL);
        draw_field(blobs, (float)fw, (float)fh, ratio, time);
        const kvg_result ended = kvg_end_frame();
        if (ended != kvg_ok)
        {
            fprintf(stderr, "metaballs: frame %d failed (%d: %s)\n", frame, (int)ended, koi_get_error_string());
            status = 1;
            break;
        }
        if (shot_path != NULL && frame + 1 >= frames && !shot_done)
        {
            unsigned char * const grown = (unsigned char *)realloc(shot, (size_t)fw * (size_t)fh * 4u);
            if (grown != NULL) shot = grown, kvg_present_capture(present, shot, fw, fh, &shot_done);
        }
        kvg_present_frame(present);
        if (shot_done)
        {
            write_png(shot_path, shot, fw, fh);
            printf("metaballs: %.2f ms a frame (%d frames, %dx%d)\n", (glfwGetTime() - started) * 1000.0 / (frame + 1), frame + 1, fw, fh);
            break;
        }
    }
    free(shot);
    if (backend != kvg_backend_cpu) koi_device_synchronize();
    if (blobs != NULL) kvg_delete_shader(blobs);
    kvg_set_api(NULL);
    kvg_api_deinit_alloc(api, &mems_system_allocator);
    kvg_present_detach(present);
    kvg_present_destroy(present);
    glfwDestroyWindow(window);
    glfwTerminate();
    return status;
}
