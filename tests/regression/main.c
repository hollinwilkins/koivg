// regression: draws each scene once and compares it with its golden image,
// tests/regression/screenshots/<scene>.png: scriblz's scenes (scenes.c) at
// 512x512 and the harness's (examples/glfw3-harness, "harness_" names) at
// 1024x1024, all into an RGBA16F target, written as 16-bit PNGs as
// scriblz writes them (BT.2020 primaries tag, PQ at 203 nits for 1.0).
//
//   regression [options] [scene...]    every scene, or those named
//
// Options:
//   --update        write the goldens (new and changed) instead of comparing
//   --list          the scenes
//   --cpu           render on the CPU (kvg_backend_cpu)
//   --hybrid        render on the CPU's front end and the device's draws
//                   (kvg_backend_hybrid; KOI_BACKEND=gles30 for OpenGL ES)
//   --out DIR       where a failed scene's image and difference go
//                   (default tests/regression/failures)
//   --tolerance N   a channel differs past N 8-bit steps (default 2)
//   --max-differing F
//                   a scene fails past this fraction of differing pixels
//                   (default 0.001; with --cpu 0.01: the goldens are the
//                   GPU's, and image edges sample a little differently)
//
// A scene without a golden gets one (CREATED). Run from the repository's root
// (ctest does). Exits 1 if any scene failed.

#define KOIVG_IMPLEMENTATION
#define KVG_CPU_POOL
#define MEMS_IMPLEMENTATION
#define HWDS_IMPLEMENTATION
#define HWRP_IMPLEMENTATION
#define WINDZ_IMPLEMENTATION
#define SCRIPZ_IMPLEMENTATION
#define KB_TEXT_SHAPE_IMPLEMENTATION
#define HWOTF_IMPLEMENTATION
#include "regression.h"
#include "scenes.h"

#include <png.h>

#include <math.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define GOLDEN_DIR "tests/regression/screenshots"
#define SDR_NITS 203.0f
#define PQ_PEAK_NITS 10000.0f

static const char * const fonts[] = {
    "tests/assets/fonts/IBM_Plex_Mono/IBMPlexMono-Regular.ttf",
    "tests/assets/fonts/IBM_Plex_Mono/IBMPlexMono-Italic.ttf",
    "tests/assets/fonts/IBM_Plex_Mono/IBMPlexMono-Thin.ttf",
    "tests/assets/fonts/IBM_Plex_Mono/IBMPlexMono-ExtraLight.ttf",
    "tests/assets/fonts/IBM_Plex_Mono/IBMPlexMono-Light.ttf",
    "tests/assets/fonts/IBM_Plex_Mono/IBMPlexMono-Medium.ttf",
    "tests/assets/fonts/IBM_Plex_Mono/IBMPlexMono-SemiBold.ttf",
    "tests/assets/fonts/IBM_Plex_Mono/IBMPlexMono-Bold.ttf",
    "tests/assets/fonts/ithaca/ithaca.ttf",
    "tests/assets/fonts/open-sans/OpenSans[wdth,wght].ttf",
    "tests/assets/fonts/adobe-vf-prototype/AdobeVFPrototype.otf",
    "tests/assets/fonts/noto-sans-arabic/noto-sans-arabic-arabic-400-normal.ttf",
    "tests/assets/fonts/noto-sans-arabic/noto-sans-arabic-latin-400-normal.ttf",
    "tests/assets/fonts/noto-sans-traditional-chinese/NotoSansCJKtc-Regular.otf",
};

typedef struct runner
{
    kvg_bool update;
    kvg_bool cpu;
    kvg_bool hybrid;
    const char * out;
    float tolerance;
    double max_differing;
    int passed, failed, created, updated;
} runner;

/************** files ****************/

static void * read_file(const char * const path, kvg_size * const len)
{
    FILE * const f = fopen(path, "rb");
    if (f == NULL) return NULL;
    fseek(f, 0, SEEK_END);
    *len = (kvg_size)ftell(f);
    fseek(f, 0, SEEK_SET);
    void * const data = malloc(*len);
    const kvg_bool ok = data != NULL && fread(data, 1, *len, f) == *len;
    fclose(f);
    if (!ok) free(data);
    return ok ? data : NULL;
}

kvg_bool regression_load_image(const char * const path, kvg_u32 * const id, kvg_u32 * const width, kvg_u32 * const height)
{
    png_image image;
    memset(&image, 0, sizeof(image));
    image.version = PNG_IMAGE_VERSION;
    if (!png_image_begin_read_from_file(&image, path)) return kvg_false;
    image.format = PNG_FORMAT_RGBA;
    void * const pixels = malloc(PNG_IMAGE_SIZE(image));
    kvg_bool ok = pixels != NULL && png_image_finish_read(&image, NULL, pixels, 0, NULL);
    if (ok) ok = kvg_create_image(image.width, image.height, id) == kvg_ok;
    if (ok) ok = kvg_upload_image(*id, kvg_pixel_format_rgba8_srgb, pixels) == kvg_ok;
    free(pixels);
    png_image_free(&image);
    *width = image.width;
    *height = image.height;
    return ok;
}

/************** pixels ****************/

static float half_to_float(const uint16_t h)
{
    const uint32_t sign = (uint32_t)(h >> 15) << 31;
    uint32_t exponent = (h >> 10) & 0x1fu;
    uint32_t mantissa = h & 0x3ffu;
    uint32_t bits;
    if (exponent == 0u)
    {
        if (mantissa == 0u) bits = sign;
        else
        {
            exponent = 113u;
            while ((mantissa & 0x400u) == 0u)
            {
                mantissa <<= 1;
                exponent--;
            }
            bits = sign | exponent << 23 | (mantissa & 0x3ffu) << 13;
        }
    }
    else if (exponent == 31u) bits = sign | 0x7f800000u | mantissa << 13;
    else bits = sign | (exponent + 112u) << 23 | mantissa << 13;
    float f;
    memcpy(&f, &bits, sizeof(f));
    return f;
}

static float linear_to_pq(const float y)
{
    if (!(y > 0.0f)) return 0.0f;
    if (y >= 1.0f) return 1.0f;
    const float m1 = 0.1593017578125f, m2 = 78.84375f;
    const float c1 = 0.8359375f, c2 = 18.8515625f, c3 = 18.6875f;
    const float ym1 = powf(y, m1);
    return powf((c1 + c2 * ym1) / (1.0f + c3 * ym1), m2);
}

static float clamp01(const float v)
{
    return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

// the target's top-left size x size as the PNG's samples: PQ color
// (unpremultiplied), linear alpha
static kvg_bool read_samples(const kvg_bool cpu, const kvg_u32 size, uint16_t * const samples)
{
    const kvg_size n = (kvg_size)size * size * 4u;
    float * const linear = malloc(n * sizeof(float));
    if (linear == NULL) return kvg_false;
    kvg_bool ok;
    if (cpu)
    {
        kvg_pixels p;
        ok = kvg_get_target_pixels(&p) == kvg_ok;
        for (kvg_u32 y = 0; ok && y < size; y++) memcpy(&linear[(kvg_size)y * size * 4u], &p.data[(kvg_size)y * p.stride], (kvg_size)size * 4u * sizeof(float));
    }
    else
    {
        koi_texture * const target = kvg_get_target();
        const kvg_u32 tw = koi_texture_get_desc(target).width;
        uint16_t * const halves = malloc((kvg_size)tw * koi_texture_get_desc(target).height * 8u);
        ok = halves != NULL && koi_texture_read(target, 0, 0, halves, 0) == KOI_SUCCESS;
        if (!ok) fprintf(stderr, "regression: koi_texture_read: %s\n", koi_get_error_string());
        for (kvg_u32 y = 0; ok && y < size; y++)
        {
            for (kvg_u32 x = 0; x < size * 4u; x++) linear[(kvg_size)y * size * 4u + x] = half_to_float(halves[(kvg_size)y * tw * 4u + x]);
        }
        free(halves);
    }
    const float scale = SDR_NITS / PQ_PEAK_NITS;
    for (kvg_size i = 0; ok && i < n; i += 4u)
    {
        const float a = clamp01(linear[i + 3u]);
        for (int k = 0; k < 3; k++)
        {
            const float straight = a > 0.0f ? linear[i + (kvg_size)k] / a : 0.0f;
            samples[i + (kvg_size)k] = (uint16_t)(clamp01(linear_to_pq(straight * scale)) * 65535.0f + 0.5f);
        }
        samples[i + 3u] = (uint16_t)(a * 65535.0f + 0.5f);
    }
    free(linear);
    return ok;
}

// how far apart two pixels are, in 8-bit steps: color (unpremultiplied, so
// arbitrary where nearly transparent) weighted by the more opaque one's alpha
static float pixel_difference(const uint16_t * const a, const uint16_t * const b)
{
    const float alpha = fmaxf((float)a[3], (float)b[3]) / 65535.0f;
    float d = fabsf((float)a[3] - (float)b[3]);
    for (int k = 0; k < 3; k++) d = fmaxf(d, fabsf((float)a[k] - (float)b[k]) * alpha);
    return d / 257.0f;
}

/************** PNGs ****************/

static kvg_bool write_png16(const char * const path, const uint16_t * const samples, const kvg_u32 size)
{
    FILE * const file = fopen(path, "wb");
    if (file == NULL) return kvg_false;
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png != NULL ? png_create_info_struct(png) : NULL;
    unsigned char * volatile row = malloc((size_t)size * 8u);
    if (png == NULL || info == NULL || row == NULL || setjmp(png_jmpbuf(png)))
    {
        png_destroy_write_struct(&png, &info);
        free(row);
        fclose(file);
        return kvg_false;
    }
    png_init_io(png, file);
    png_set_IHDR(png, info, size, size, 16, PNG_COLOR_TYPE_RGBA, PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_BASE, PNG_FILTER_TYPE_BASE);
    png_set_cICP(png, info, 9, 16, 0, 1);
    png_write_info(png, info);
    for (kvg_u32 y = 0; y < size; y++)
    {
        for (kvg_u32 i = 0; i < size * 4u; i++)
        {
            const uint16_t v = samples[(size_t)y * size * 4u + i];
            row[i * 2u] = (unsigned char)(v >> 8);
            row[i * 2u + 1u] = (unsigned char)(v & 0xffu);
        }
        png_write_row(png, row);
    }
    png_write_end(png, NULL);
    png_destroy_write_struct(&png, &info);
    free(row);
    return fclose(file) == 0;
}

// a 16-bit RGBA PNG's samples (size x size), else NULL
static uint16_t * read_png16(const char * const path, const kvg_u32 size)
{
    FILE * const file = fopen(path, "rb");
    if (file == NULL) return NULL;
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png != NULL ? png_create_info_struct(png) : NULL;
    uint16_t * volatile samples = NULL;
    unsigned char * volatile row = NULL;
    if (png == NULL || info == NULL || setjmp(png_jmpbuf(png)))
    {
        png_destroy_read_struct(&png, &info, NULL);
        free(samples);
        free(row);
        fclose(file);
        return NULL;
    }
    png_init_io(png, file);
    png_read_info(png, info);
    if (png_get_image_width(png, info) != size || png_get_image_height(png, info) != size ||
        png_get_bit_depth(png, info) != 16 || png_get_color_type(png, info) != PNG_COLOR_TYPE_RGBA)
    {
        png_destroy_read_struct(&png, &info, NULL);
        fclose(file);
        return NULL;
    }
    samples = malloc((size_t)size * size * 8u);
    row = malloc((size_t)size * 8u);
    if (samples == NULL || row == NULL) png_error(png, "out of memory");
    for (kvg_u32 y = 0; y < size; y++)
    {
        png_read_row(png, row, NULL);
        for (kvg_u32 i = 0; i < size * 4u; i++) samples[(size_t)y * size * 4u + i] = (uint16_t)(row[i * 2u] << 8 | row[i * 2u + 1u]);
    }
    png_destroy_read_struct(&png, &info, NULL);
    free(row);
    fclose(file);
    return samples;
}

// where they differ, scaled up (an 8-bit PNG): white past the tolerance
static void write_difference(const char * const path, const uint16_t * const a, const uint16_t * const b, const kvg_u32 size, const float tolerance)
{
    png_image image;
    memset(&image, 0, sizeof(image));
    image.version = PNG_IMAGE_VERSION;
    image.width = size;
    image.height = size;
    image.format = PNG_FORMAT_GRAY;
    unsigned char * const gray = malloc((size_t)size * size);
    if (gray == NULL) return;
    for (size_t p = 0; p < (size_t)size * size; p++)
    {
        const float worst = pixel_difference(&a[p * 4u], &b[p * 4u]);
        gray[p] = (unsigned char)(worst > tolerance ? 255 : (int)fminf(worst * 32.0f, 200.0f));
    }
    png_image_write_to_file(&image, path, 0, gray, 0, NULL);
    free(gray);
}

/************** running ****************/

static kvg_bool selected(const char * const name, char ** const names, const int names_n)
{
    if (names_n == 0) return kvg_true;
    for (int i = 0; i < names_n; i++) if (strcmp(names[i], name) == 0) return kvg_true;
    return kvg_false;
}

// the frame drawn: compared with (or written as) its golden
static kvg_bool check(runner * const r, const char * const name, const kvg_u32 size)
{
    const kvg_size n = (kvg_size)size * size * 4u;
    uint16_t * const samples = malloc(n * sizeof(uint16_t));
    if (samples == NULL || !read_samples(r->cpu, size, samples))
    {
        fprintf(stderr, "%-28s reading the target failed\n", name);
        free(samples);
        return kvg_false;
    }
    char golden[1024];
    snprintf(golden, sizeof(golden), "%s/%s.png", GOLDEN_DIR, name);
    uint16_t * const expected = read_png16(golden, size);
    kvg_bool ok = kvg_true;
    if (expected == NULL || r->update)
    {
        kvg_bool same = expected != NULL && memcmp(expected, samples, n * sizeof(uint16_t)) == 0;
        mkdir(GOLDEN_DIR, 0755);
        if (!same && !write_png16(golden, samples, size))
        {
            fprintf(stderr, "%-28s writing %s failed\n", name, golden);
            ok = kvg_false;
        }
        else if (expected == NULL)
        {
            printf("%-28s CREATED\n", name);
            r->created++;
        }
        else if (!same)
        {
            printf("%-28s UPDATED\n", name);
            r->updated++;
        }
        else r->passed++;
    }
    else
    {
        float worst = 0.0f;
        kvg_size differing = 0;
        for (kvg_size p = 0; p < n; p += 4u)
        {
            const float d = pixel_difference(&samples[p], &expected[p]);
            worst = fmaxf(worst, d);
            if (d > r->tolerance) differing++;
        }
        const double fraction = (double)differing / (double)(n / 4u);
        if (fraction > r->max_differing)
        {
            printf("%-28s FAILED: %.3f%% of pixels differ (worst %.1f steps)\n", name, fraction * 100.0, worst);
            r->failed++;
            mkdir(r->out, 0755);
            char path[1024];
            snprintf(path, sizeof(path), "%s/%s.png", r->out, name);
            write_png16(path, samples, size);
            snprintf(path, sizeof(path), "%s/%s.diff.png", r->out, name);
            write_difference(path, samples, expected, size, r->tolerance);
        }
        else
        {
            printf("%-28s PASSED%s\n", name, worst > 0.0f ? "" : " (exact)");
            r->passed++;
        }
    }
    free(expected);
    free(samples);
    return ok;
}

static kvg_api * start_api(const runner * const r, const kvg_u32 size)
{
    kvg_options options = {
        .max_dimensions = { .x = size, .y = size },
        .target_format = kvg_target_format_rgba16f,
        .overflow_policy = kvg_overflow_policy_rerun,
        .max_filter_layers = 16,
        .backend = r->cpu ? kvg_backend_cpu : r->hybrid ? kvg_backend_hybrid : kvg_backend_koi,
        .cpu_frame_capacity = r->cpu || r->hybrid ? (kvg_size)512 * 1024 * 1024 : 0,
        // the text scenes' fonts, and Noto Color Emoji (24 MB): its glyphs'
        // scenes and their gradients
        .fonts_options = { .capacity = (kvg_size)128 * 1024 * 1024 },
        .gradients_capacity = 8192,
        .gradient_color_stops_capacity = 1u << 17,
        .gradient_colors_capacity = (kvg_size)16 * 1024 * 1024,
        .max_color_glyphs = 4096,
        .max_color_scenes = 4096,
        .color_scenes_capacity = (kvg_size)64 * 1024 * 1024,
        // the text scenes: three scripts at eight sizes, a mask a glyph and size
        .max_masks = 4096,
        .max_glyphs = 8192,
        .mask_atlas_dimensions = { .x = 2048, .y = 2048 },
    };
    kvg_api * api = NULL;
    if (kvg_api_init_alloc(&api, &options, &mems_system_allocator) != kvg_ok) return NULL;
    kvg_set_api(api);
    for (size_t i = 0; i < sizeof(fonts) / sizeof(fonts[0]); i++)
    {
        kvg_size len;
        void * const ttf = read_file(fonts[i], &len);
        const kvg_bool ok = ttf != NULL && kvg_add_font(ttf, len) == kvg_ok;
        free(ttf);
        if (!ok)
        {
            fprintf(stderr, "regression: loading %s failed\n", fonts[i]);
            kvg_set_api(NULL);
            kvg_api_deinit_alloc(api, &mems_system_allocator);
            return NULL;
        }
    }
    kvg_set_default_font_family("IBM Plex Mono");
    return api;
}

static kvg_bool frame(void (*draw)(float, float), void (*harness_draw)(float), const float size, const char * const name)
{
    if (kvg_begin_frame() != kvg_ok || kvg_clear_viewport((kvg_color){ .c = { 0.0f, 0.0f, 0.0f, 1.0f } }) != kvg_ok)
    {
        fprintf(stderr, "%-28s starting the frame failed\n", name);
        return kvg_false;
    }
    if (draw != NULL) draw(size, size);
    else harness_draw(0.0f);
    const kvg_result drawn = kvg_get_api()->last_error;
    if (drawn != kvg_ok)
    {
        // end the frame anyway so the next scene can begin one
        fprintf(stderr, "%-28s drawing failed (kvg_result %d)\n", name, (int)drawn);
        kvg_get_api()->last_error = kvg_ok;
        kvg_end_frame();
        return kvg_false;
    }
    if (kvg_end_frame() != kvg_ok)
    {
        fprintf(stderr, "%-28s drawing failed (%s)\n", name, koi_get_error_string());
        kvg_get_api()->last_error = kvg_ok;
        return kvg_false;
    }
    return kvg_true;
}

int main(int argc, char ** argv)
{
    runner r = { .out = "tests/regression/failures", .tolerance = 2.0f, .max_differing = -1.0 };
    char * names[256];
    int names_n = 0;
    for (int i = 1; i < argc; i++)
    {
        if (strcmp(argv[i], "--update") == 0) r.update = kvg_true;
        else if (strcmp(argv[i], "--cpu") == 0) r.cpu = kvg_true;
        else if (strcmp(argv[i], "--hybrid") == 0) r.hybrid = kvg_true;
        else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) r.out = argv[++i];
        else if (strcmp(argv[i], "--tolerance") == 0 && i + 1 < argc) r.tolerance = strtof(argv[++i], NULL);
        else if (strcmp(argv[i], "--max-differing") == 0 && i + 1 < argc) r.max_differing = strtod(argv[++i], NULL);
        else if (strcmp(argv[i], "--list") == 0)
        {
            for (int s = 0; s < regression_scenes_n; s++) printf("%s\n", regression_scenes[s].name);
            for (int s = 0; s < harness_scenes_n; s++) printf("harness_%s\n", harness_scenes[s].name);
            for (int s = 0; s < harness_tiger_scenes_n; s++) printf("harness_%s\n", harness_tiger_scenes[s].name);
            return 0;
        }
        else if (argv[i][0] == '-')
        {
            fprintf(stderr, "usage: regression [--update] [--cpu] [--hybrid] [--out DIR] [--tolerance N] [--max-differing F] [--list] [scene...]\n");
            return 2;
        }
        else if (names_n < 256) names[names_n++] = argv[i];
    }

    if (r.max_differing < 0.0) r.max_differing = r.cpu || r.hybrid ? 0.01 : 0.001;

    const koi_backend order[] = { KOI_BACKEND_METAL, KOI_BACKEND_VULKAN, KOI_BACKEND_WEBGPU, KOI_BACKEND_NONE };
    koi_context * context = NULL;
    if (koi_init(getenv("KOI_BACKEND") != NULL ? NULL : order, &context) != KOI_SUCCESS)
    {
        fprintf(stderr, "regression: koi_init: %s\n", koi_get_error_string());
        return 1;
    }
    koi_set_context(context);
    printf("regression: %s%s\n", koi_backend_name(koi_context_get_backend(context)), r.cpu ? ", rendered on the CPU" : r.hybrid ? ", hybrid" : "");

    int errors = 0;
    kvg_api * api = start_api(&r, REGRESSION_SIZE);
    if (api == NULL) return 1;
    for (int s = 0; s < regression_scenes_n; s++)
    {
        const regression_scene * const scene = &regression_scenes[s];
        if (!selected(scene->name, names, names_n)) continue;
        if (scene->init != NULL) scene->init();
        if (!frame(scene->draw, NULL, (float)REGRESSION_SIZE, scene->name) || !check(&r, scene->name, REGRESSION_SIZE)) errors++;
    }
    kvg_set_api(NULL);
    kvg_api_deinit_alloc(api, &mems_system_allocator);

    api = start_api(&r, HARNESS_SIZE);
    if (api == NULL) return 1;
    for (int s = 0; s < harness_scenes_n; s++)
    {
        char name[128];
        snprintf(name, sizeof(name), "harness_%s", harness_scenes[s].name);
        if (!selected(name, names, names_n)) continue;
        if (!frame(NULL, harness_scenes[s].draw, (float)HARNESS_SIZE, name) || !check(&r, name, HARNESS_SIZE)) errors++;
    }
    // the SVG scenes: the tiger and Paris 30k (tests/assets/svg)
    for (int s = 0; s < harness_tiger_scenes_n; s++)
    {
        char name[128];
        snprintf(name, sizeof(name), "harness_%s", harness_tiger_scenes[s].name);
        if (!selected(name, names, names_n)) continue;
        if (!frame(NULL, harness_tiger_scenes[s].draw, (float)HARNESS_SIZE, name) || !check(&r, name, HARNESS_SIZE)) errors++;
    }
    kvg_set_api(NULL);
    kvg_api_deinit_alloc(api, &mems_system_allocator);
    koi_context_destroy(context);

    printf("regression: %d passed, %d failed, %d created, %d updated%s\n", r.passed, r.failed, r.created, r.updated,
        errors > 0 ? " (and errors)" : "");
    return r.failed > 0 || errors > 0 ? 1 : 0;
}
