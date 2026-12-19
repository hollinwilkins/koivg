#include "unity.h"
#include "unity_internals.h"

#ifndef KOIVG_IMPLEMENTATION
#   define KOIVG_IMPLEMENTATION
#endif
#define MEMS_IMPLEMENTATION
#define HWDS_IMPLEMENTATION
#define HWRP_IMPLEMENTATION
#define SLUGZ_IMPLEMENTATION

#include "koivg.h"

#include <math.h>
#include <stdlib.h>

// The fast path's draw (kvg__strip_vs, kvg__strip_fs, kvg__device_draw):
// frames run on the device from the scans to the strips, then draw one
// instanced quad per strip record, the count coming from the device. The
// backing texture, read back, must match the same records composited on the
// host (src-over, premultiplied, in record order), and a few pixels must
// have the colors drawn there. The CPU runtime has no draws, so these run
// on the GPU backend only. On OpenGL ES 2.0 (KOI_BACKEND=gles20) the
// records are packed on the host and drawn from the alpha atlas, as
// instances and again as 6 vertices each; its targets are RGBA8, the only
// format it reads back.

static const char * backend_name = "";
static void * api_buffer;
static kvg_api * api;
static kvg_target_format default_format = kvg_target_format_default;
static kvg_bool gles_expanded;
static kvg_point_u16 alpha_atlas_dimensions;

#define KAPPA 0.5522847498f
#define WIDTH 320
#define HEIGHT 200
#define MAX_DRAWS 256

// each draw's color, premultiplied, as the encoder quantizes it
static float colors[MAX_DRAWS][4];
static kvg_u32 colors_n;
// each draw's external texture, for the composite (texels NULL: the atlas)
static kvg__host_atlas_copy sources[MAX_DRAWS];

static kvg_options options_for(const kvg_target_format format)
{
    return (kvg_options){
        .max_dimensions = { .x = WIDTH, .y = HEIGHT },
        .target_format = format,
        .alpha_atlas_dimensions = alpha_atlas_dimensions,
        .path_capacity = 64 * 1024,
        .frame_capacity = 16 * 1024 * 1024,
        .max_scopes = 16,
        .gradients_capacity = 8,
        .gradient_color_stops_capacity = 256,
        .gradient_colors_capacity = 64 * 1024,
        .max_images = 8,
        .atlas_dimensions = { .x = 256, .y = 256 },
        .atlas_layers = 1,
    };
}

static void init_api(const kvg_target_format format)
{
    const kvg_options options = options_for(format);
    kvg_size required_size = 0;
    TEST_ASSERT_EQUAL(kvg_alloc, kvg_api_init(&api, &options, 0, KVG_NULL, &required_size));
    api_buffer = malloc(required_size);
    TEST_ASSERT_NOT_NULL(api_buffer);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_api_init(&api, &options, required_size, api_buffer, &required_size));
    kvg_set_api(api);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    colors_n = 0;
    if (gles_expanded) api->device.gles_instanced = kvg_false;
}

static void release_api(void)
{
    kvg_api_release_device(api);
    kvg_set_api(KVG_NULL);
    free(api_buffer);
    api_buffer = KVG_NULL;
}

void setUp(void)
{
    init_api(default_format);
}

void tearDown(void)
{
    release_api();
}

static kvg_bool is_gles(void)
{
    return koi_context_get_backend(KVG_NULL) == KOI_BACKEND_GLES20;
}

static void * read_back(koi_dptr(const void) const buffer, const kvg_size n)
{
    void * const host = malloc(n > 0 ? n : 1);
    TEST_ASSERT_NOT_NULL(host);
    if (n > 0) TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(host, buffer, n));
    return host;
}

static kvg__bump read_bump(void)
{
    kvg__bump bump;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_read_bump(&api->device, &bump));
    return bump;
}

static void use_viewport(const kvg_u32 x, const kvg_u32 y, const kvg_u32 width, const kvg_u32 height)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_viewport(x, y, width, height));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

/************** running the pipeline ****************/

static void run_pipeline(void)
{
    kvg__device * const device = &api->device;
    const kvg__frame_buffers * const b = &device->buffers;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__path_tag_scan_launch(b->path_tags, b->path_reduced, b->path_monoids, b->info.path_tags_n));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__coverage_tag_scan_launch(b->coverage_tags, b->coverage_reduced, b->coverage_monoids, b->info.draws_n));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__draw_tag_scan_launch(b->draw_tags, b->draw_reduced, b->draw_monoids, b->info.draws_n));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__paint_decode_launch(device));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__layer_scan_launch(
        b->draw_tags, b->draw_monoids, b->layer_events, b->layer_reduced, b->layer_monoids,
        b->layer_block_min, b->layer_links, b->info.draws_n, b->info.layers_n
    ));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_flatten(device));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_clip(device));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_tile(device));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_sort_tiles(device));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_strips(device));
}

// writes and runs the frame, growing what overflowed until it fits
static kvg__bump run_until_it_fits(void)
{
    kvg__frame_buffers * const b = &api->device.buffers;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__api_write_frame(api));
    run_pipeline();
    kvg__bump bump = read_bump();
    for (int attempt = 0; attempt < 4 && bump.failed != 0u; attempt++)
    {
        kvg_size locations_capacity;
        TEST_ASSERT_EQUAL(kvg_ok, kvg__device_locations_capacity(&api->device, &locations_capacity));
        if (bump.failed & kvg__bump_stage_flatten) TEST_ASSERT_EQUAL(kvg_ok, KVG__GPU_BUFFER_RESERVE(b->lines, bump.lines * sizeof(kvg__line), KVG_NULL));
        else if (bump.failed & kvg__bump_stage_tile) TEST_ASSERT_EQUAL(kvg_ok, KVG__GPU_BUFFER_RESERVE(b->tiles, bump.tiles * sizeof(kvg__tile), KVG_NULL));
        else if (bump.locations > locations_capacity) TEST_ASSERT_EQUAL(kvg_ok, kvg__device_alphas_reserve(&api->device, bump.locations));
        else TEST_ASSERT_EQUAL(kvg_ok, KVG__GPU_BUFFER_RESERVE(b->strips, bump.strips * sizeof(kvg__strip), KVG_NULL));
        run_pipeline();
        bump = read_bump();
    }
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, bump.failed, backend_name);
    return bump;
}

static void clear_target(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_target_reserve(&api->device, &api->options));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_clear(api->device.target, &(koi_clear_value){ .color = { 0, 0, 0, 0 } }));
}

static float half_to_float(const kvg_u16 h)
{
    const int e = (h >> 10) & 0x1f;
    const int m = h & 0x3ff;
    float v;
    if (e == 0) v = ldexpf((float)m, -24);
    else if (e == 31) v = m ? NAN : INFINITY;
    else v = ldexpf((float)(m | 0x400), e - 25);
    return (h & 0x8000) ? -v : v;
}

// the backing texture as floats, 4 per pixel
static float * read_target(void)
{
    float * const pixels = malloc((size_t)WIDTH * HEIGHT * 4 * sizeof(float));
    if (api->options.target_format == kvg_target_format_rgba8)
    {
        kvg_u8 * const raw = malloc((size_t)WIDTH * HEIGHT * 4);
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(api->device.target, 0, 0, raw, 0));
        for (size_t i = 0; i < (size_t)WIDTH * HEIGHT * 4; i++) pixels[i] = raw[i] / 255.0f;
        free(raw);
    }
    else
    {
        kvg_u16 * const raw = malloc((size_t)WIDTH * HEIGHT * 4 * sizeof(kvg_u16));
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(api->device.target, 0, 0, raw, 0));
        for (size_t i = 0; i < (size_t)WIDTH * HEIGHT * 4; i++) pixels[i] = half_to_float(raw[i]);
        free(raw);
    }
    return pixels;
}

// the records composited on the host
static float * composite(const kvg__bump bump)
{
    const kvg__frame_buffers * const b = &api->device.buffers;
    kvg__strip * const strips = read_back(b->strips, bump.strips * sizeof(kvg__strip));
    // the alpha texture, a location's 4 columns a texel
    kvg_u32 * const alphas = malloc((size_t)api->device.alphas_rows * KVG__ALPHAS_TEXTURE_WIDTH * 4u * sizeof(kvg_u32));
    TEST_ASSERT_NOT_NULL(alphas);
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(api->device.alphas, 0, 0, alphas, 0));

    // each draw's decoded paint, evaluated per pixel as the fragment shader does
    const kvg__frame_info info = b->info;
    kvg__draw_tag * const draw_tags = read_back(b->draw_tags, info.draws_n * sizeof(kvg__draw_tag));
    // the paint texture, KVG__PAINT_TEXELS a draw
    kvg__paint * const paints = malloc((size_t)api->device.paints_rows * KVG__PAINT_TEXTURE_WIDTH * sizeof(koi_u32_4));
    TEST_ASSERT_NOT_NULL(paints);
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(api->device.paints, 0, 0, paints, 0));
    kvg_size coverage_data_size = 0;
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_get_size(b->coverage_data, &coverage_data_size));
    koi_u32_4 * const coverage_data = read_back(b->coverage_data, coverage_data_size);

    // the ramps as the fragment shader reads them: OpenGL ES 2.0's are in the
    // target's format
    const kvg_u16 * const halves = (const kvg_u16 *)api->gradients.colors.items;
    float * const ramp = malloc(((size_t)info.gradient_texels_n + 1u) * 4u * sizeof(float));
    TEST_ASSERT_NOT_NULL(ramp);
    const kvg_bool ramp_unorm = is_gles() && api->options.target_format == kvg_target_format_rgba8;
    for (kvg_u32 i = 0; i < info.gradient_texels_n * 4u; i++)
    {
        const float v = half_to_float(halves[i]);
        ramp[i] = ramp_unorm ? (float)(kvg_u8)(fminf(fmaxf(v, 0.0f), 1.0f) * 255.0f + 0.5f) / 255.0f : v;
    }
    kvg__host_ramp = (kvg__host_ramp_copy){ .texels = ramp };
    kvg__host_coverage = (kvg__host_coverage_copy){ .words = coverage_data };
    kvg__host_paints = (kvg__host_paints_copy){ .texels = (const koi_u32_4 *)paints };

    // unorm targets clamp what the shader writes, and what blending makes
    const kvg_bool unorm = api->options.target_format == kvg_target_format_rgba8;
    float * const pixels = calloc((size_t)WIDTH * HEIGHT * 4, sizeof(float));
    const kvg__host_atlas_copy atlas = kvg__host_atlas;
    for (kvg_u32 s = 0; s < bump.strips; s++)
    {
        const kvg__strip strip = strips[s];
        TEST_ASSERT_TRUE(strip.coverage_index < colors_n);
        const kvg_bool painted = (draw_tags[strip.coverage_index] & kvg__draw_tag_kind_mask) != kvg__draw_tag_solid;
        const kvg__paint paint = paints[strip.coverage_index];
        kvg__host_atlas = sources[strip.coverage_index].texels != KVG_NULL ? sources[strip.coverage_index] : atlas;
        const kvg_u32 x = strip.xy & 0xffffu;
        const kvg_u32 y = strip.xy >> 16u;
        const kvg_bool rect = (strip.widths & KVG__STRIP_RECT) != 0u;
        const kvg_u32 dense = rect ? 0u : kvg__strip_dense(strip);
        const kvg_u32 width = rect ? strip.widths & 0xffffu : dense + kvg__strip_solid(strip);
        const kvg_u32 height = rect ? (strip.widths >> 16u) & 0x7fffu : 4u;
        for (kvg_u32 r = 0; r < height; r++)
        {
            if (!rect && !(kvg__strip_rows(strip) & (1u << r))) continue;
            for (kvg_u32 i = 0; i < width; i++)
            {
                const float px = (float)(x + i) + 0.5f;
                const float py = (float)(y + r) + 0.5f;
                float color_painted[4];
                const float * color = colors[strip.coverage_index];
                if (painted)
                {
                    const koi_f32_4 x0 = kvg__u32_4_as_f32_4(paint.t2);
                    const koi_f32_4 x1 = kvg__u32_4_as_f32_4(paint.t3);
                    const koi_f32_2 g = koi_f32_2_make(x0.x * px + x0.y * py + x0.z, x1.x * px + x1.y * py + x1.z);
                    const koi_f32_4 c = kvg__paint_eval(paint.t0.x, strip.coverage_index, g, KVG_NULL, KVG_NULL, KVG_NULL);
                    color_painted[0] = c.x, color_painted[1] = c.y, color_painted[2] = c.z, color_painted[3] = c.w;
                    color = color_painted;
                }
                float a = i < dense ? (float)((alphas[strip.alpha + i] >> (8u * r)) & 0xffu) / 255.0f : 1.0f;
                if (rect) a = kvg__analytic_coverage(KVG_NULL, strip.alpha, koi_f32_2_make(px, py), KVG_NULL, KVG_NULL, KVG_NULL);
                float * const p = &pixels[((size_t)(y + r) * WIDTH + x + i) * 4];
                const float sa = color[3] * a;
                for (int k = 0; k < 4; k++)
                {
                    const float src = unorm ? fminf(color[k] * a, 1.0f) : color[k] * a;
                    p[k] = src + p[k] * (1.0f - sa);
                    if (unorm) p[k] = fminf(p[k], 1.0f);
                }
            }
        }
    }
    kvg__host_atlas = atlas;
    kvg__host_ramp = (kvg__host_ramp_copy){0};
    kvg__host_coverage = (kvg__host_coverage_copy){0};
    kvg__host_paints = (kvg__host_paints_copy){0};
    free(strips);
    free(alphas);
    free(draw_tags);
    free(paints);
    free(ramp);
    free(coverage_data);
    return pixels;
}

// checks the texture against the composite of the frame's records
static float * check_target(const kvg__bump bump)
{
    float * const actual = read_target();
    float * const expected = composite(bump);

    // rgba8 rounds each blend; half floats keep 11 bits
    const float tolerance = api->options.target_format == kvg_target_format_rgba8 ? 2.5f / 255.0f : 1.5f / 255.0f;
    kvg_u32 wrong = 0;
    for (size_t i = 0; i < (size_t)WIDTH * HEIGHT * 4; i++)
    {
        if (fabsf(actual[i] - expected[i]) <= tolerance) continue;
        if (wrong < 8)
        {
            printf("%s: pixel %zu, %zu channel %zu: %f, expected %f\n",
                backend_name, (i / 4) % WIDTH, (i / 4) / WIDTH, i % 4, actual[i], expected[i]);
        }
        wrong++;
    }
    char message[96];
    snprintf(message, sizeof(message), "%s: %u channels off the composite", backend_name, wrong);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, wrong, message);
    free(expected);
    return actual;
}

// draws the frame and checks the texture against the composite
static float * draw_and_check(void)
{
    const kvg__bump bump = run_until_it_fits();
    clear_target();
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_draw(&api->device, &api->options));
    return check_target(bump);
}

static void check_pixel(const float * const pixels, const int x, const int y, const float r, const float g, const float b, const float a)
{
    const float * const p = &pixels[((size_t)y * WIDTH + x) * 4];
    char message[160];
    snprintf(message, sizeof(message), "%s: pixel %d, %d is %f %f %f %f", backend_name, x, y, p[0], p[1], p[2], p[3]);
    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(2.5f / 255.0f, r, p[0], message);
    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(2.5f / 255.0f, g, p[1], message);
    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(2.5f / 255.0f, b, p[2], message);
    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(2.5f / 255.0f, a, p[3], message);
}

/************** scenes ****************/

// records the draw's color as the encoder stores it: 8 bits per channel,
// straight alpha, then premultiplied
static void record_color(const kvg_color color)
{
    TEST_ASSERT_TRUE(colors_n < MAX_DRAWS);
    const float a = kvg_color_is_hdr(color) ? color.c[3] : (float)(kvg_u8)(fminf(fmaxf(color.c[3], 0.0f), 1.0f) * 255.0f) / 255.0f;
    for (int k = 0; k < 3; k++)
    {
        const float c = kvg_color_is_hdr(color) ? color.c[k] : (float)(kvg_u8)(fminf(fmaxf(color.c[k], 0.0f), 1.0f) * 255.0f) / 255.0f;
        colors[colors_n][k] = c * a;
    }
    colors[colors_n][3] = a;
    sources[colors_n] = (kvg__host_atlas_copy){0};
    colors_n++;
}

static void fill_with(const kvg_color color)
{
    const kvg_stroke no_stroke = { .width = 0.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&no_stroke));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_non_zero));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(color));
}

static void rect_path(const float x0, const float y0, const float x1, const float y1)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(x0, y0));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x1, y0));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x1, y1));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x0, y1));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
}

static void circle(const float cx, const float cy, const float r)
{
    const float k = KAPPA * r;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(cx + r, cy));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_cubic_to(cx + r, cy + k, cx + k, cy + r, cx, cy + r));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_cubic_to(cx - k, cy + r, cx - r, cy + k, cx - r, cy));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_cubic_to(cx - r, cy - k, cx - k, cy - r, cx, cy - r));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_cubic_to(cx + k, cy - r, cx + r, cy - k, cx + r, cy));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
}

static kvg_color rgba(const float r, const float g, const float b, const float a)
{
    return (kvg_color){ .c = { r, g, b, a } };
}

/************** tests ****************/

void test_empty_frame_draws_nothing(void)
{
    float * const pixels = draw_and_check();
    check_pixel(pixels, 10, 10, 0, 0, 0, 0);
    free(pixels);
}

// later draws blend over earlier ones, in order
void test_draw_order_and_blending(void)
{
    fill_with(rgba(1, 0, 0, 1));
    record_color(rgba(1, 0, 0, 1));
    rect_path(20.0f, 20.0f, 120.0f, 100.0f);
    fill_with(rgba(0, 0, 1, 0.5f));
    record_color(rgba(0, 0, 1, 0.5f));
    rect_path(70.0f, 50.0f, 170.0f, 150.0f);
    fill_with(rgba(0, 1, 0, 1));
    record_color(rgba(0, 1, 0, 1));
    rect_path(10.5f, 120.25f, 40.75f, 190.5f);
    float * const pixels = draw_and_check();

    check_pixel(pixels, 30, 30, 1, 0, 0, 1);
    // blue at half (127 / 255) over red
    const float a = 127.0f / 255.0f;
    check_pixel(pixels, 100, 80, 1.0f - a, 0, a, 1);
    check_pixel(pixels, 150, 140, 0, 0, a, a);
    check_pixel(pixels, 25, 150, 0, 1, 0, 1);
    check_pixel(pixels, 200, 30, 0, 0, 0, 0);
    // a quarter-covered edge pixel: the green rectangle's left edge at 10.5
    check_pixel(pixels, 10, 150, 0, 0.5f, 0, 0.5f);
    free(pixels);
}

// fills, strokes over them, even-odd, and wide shapes with solid-only records
void test_scene(void)
{
    const kvg_stroke stroke = { .width = 3.0f, .join = kvg_join_round, .start_cap = kvg_cap_round, .end_cap = kvg_cap_round, .miter_limit = 4.0f };
    for (int i = 0; i < 40; i++)
    {
        const kvg_color fill = rgba((float)(i % 5) / 4.0f, (float)(i % 3) / 2.0f, 0.5f, 0.6f + 0.01f * (float)i);
        const kvg_color edge = rgba(0.1f, 0.2f, (float)(i % 4) / 3.0f, 1.0f);
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&stroke));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(i % 2 ? kvg_fill_non_zero : kvg_fill_even_odd));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(fill));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_color(edge));
        record_color(fill);
        record_color(edge);
        circle(20.0f + (float)(i % 8) * 40.0f, 20.0f + (float)(i / 8) * 40.0f, 8.0f + (float)(i % 5) * 3.0f);
    }
    fill_with(rgba(0.9f, 0.9f, 0.2f, 0.4f));
    record_color(rgba(0.9f, 0.9f, 0.2f, 0.4f));
    rect_path(2.5f, 90.0f, 317.5f, 110.0f);
    float * const pixels = draw_and_check();
    free(pixels);
}

// HDR colors keep values above 1 in the half-float target (an RGBA8 one
// clamps them); they take two paint words, so the draws after them find
// theirs by the scanned offset
void test_hdr_color(void)
{
    fill_with(rgba(2.0f, 0.5f, 0.25f, 1.0f));
    record_color(rgba(2.0f, 0.5f, 0.25f, 1.0f));
    rect_path(40.0f, 40.0f, 80.0f, 80.0f);
    fill_with(rgba(0.0f, 0.75f, 1.0f, 1.0f));
    record_color(rgba(0.0f, 0.75f, 1.0f, 1.0f));
    rect_path(100.0f, 40.0f, 140.0f, 80.0f);
    fill_with(rgba(1.0f, 0.0f, 1.0f, 1.0f));
    record_color(rgba(1.0f, 0.0f, 1.0f, 1.0f));
    rect_path(160.0f, 40.0f, 200.0f, 80.0f);
    float * const pixels = draw_and_check();
    check_pixel(pixels, 60, 60, api->options.target_format == kvg_target_format_rgba8 ? 1.0f : 2.0f, 0.5f, 0.25f, 1.0f);
    check_pixel(pixels, 120, 60, 0.0f, 191.0f / 255.0f, 1.0f, 1.0f);
    check_pixel(pixels, 180, 60, 1.0f, 0.0f, 1.0f, 1.0f);
    free(pixels);
}

// a viewport offsets the drawing and bounds it
void test_viewport(void)
{
    use_viewport(50, 30, 100, 60);
    fill_with(rgba(0, 1, 1, 1));
    record_color(rgba(0, 1, 1, 1));
    rect_path(-20.0f, -20.0f, 200.0f, 200.0f);
    float * const pixels = draw_and_check();
    check_pixel(pixels, 50, 30, 0, 1, 1, 1);
    check_pixel(pixels, 149, 89, 0, 1, 1, 1);
    check_pixel(pixels, 49, 30, 0, 0, 0, 0);
    check_pixel(pixels, 150, 89, 0, 0, 0, 0);
    check_pixel(pixels, 100, 90, 0, 0, 0, 0);
    free(pixels);
}

// A failed stage draws nothing: the instance count is zero. Too few strip
// records fails last, with records written up to the capacity.
void test_failed_frame_draws_nothing(void)
{
    fill_with(rgba(1, 1, 1, 1));
    record_color(rgba(1, 1, 1, 1));
    for (int i = 0; i < 10; i++) circle(30.0f + 25.0f * (float)i, 100.0f, 20.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg__api_write_frame(api));
    kvg__frame_buffers * const b = &api->device.buffers;
    kvg__gpu_buffer_free((koi_dptr(void) *)&b->strips);
    TEST_ASSERT_EQUAL(kvg_ok, KVG__GPU_BUFFER_RESERVE(b->strips, 16 * sizeof(kvg__strip), KVG_NULL));
    run_pipeline();
    const kvg__bump bump = read_bump();
    TEST_ASSERT_EQUAL_UINT32(kvg__bump_stage_strip, bump.failed);
    TEST_ASSERT_TRUE(bump.strips > 16);

    kvg_u32 args[4];
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(args, b->draw_args, sizeof(args)));
    TEST_ASSERT_EQUAL_UINT32(4, args[0]);
    TEST_ASSERT_EQUAL_UINT32(0, args[1]);

    clear_target();
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_draw(&api->device, &api->options));
    float * const pixels = read_target();
    for (size_t i = 0; i < (size_t)WIDTH * HEIGHT * 4; i++) TEST_ASSERT_EQUAL_FLOAT(0.0f, pixels[i]);
    free(pixels);
}

// the 8-bit target, by option
void test_rgba8_target(void)
{
    release_api();
    init_api(kvg_target_format_rgba8);
    fill_with(rgba(1, 0.5f, 0, 1));
    record_color(rgba(1, 0.5f, 0, 1));
    circle(160.0f, 100.0f, 60.0f);
    fill_with(rgba(0, 0, 1, 0.5f));
    record_color(rgba(0, 0, 1, 0.5f));
    rect_path(100.0f, 80.0f, 300.0f, 120.0f);
    float * const pixels = draw_and_check();
    check_pixel(pixels, 160, 60, 1, 127.0f / 255.0f, 0, 1);
    free(pixels);
}

/************** gradients ****************/

// a draw whose paint the composite evaluates (its colors entry is unused)
static void record_painted(void)
{
    record_color(rgba(0, 0, 0, 0));
}

static kvg_stops two_stops(kvg_color_stop stops[2], const kvg_color a, const kvg_color b)
{
    stops[0] = (kvg_color_stop){ .offset = 0.0f, .color = a };
    stops[1] = (kvg_color_stop){ .offset = 1.0f, .color = b };
    return (kvg_stops){ .len = 2, .stops = stops };
}

static void no_stroke(void)
{
    const kvg_stroke none = { .width = 0.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&none));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_non_zero));
}

// every gradient kind and extend mode, an HDR ramp, a transformed shape
// (the paint moves with it) and object opacity, against the composite
void test_gradients(void)
{
    kvg_color_stop stops[2];
    kvg_color_stop three[3] = {
        { .offset = 0.0f, .color = rgba(1, 0, 0, 1) },
        { .offset = 0.5f, .color = rgba(0, 1, 0, 0.5f) },
        { .offset = 1.0f, .color = rgba(0, 0, 1, 1) },
    };
    no_stroke();

    // linear, pad / repeat / reflect: red to blue over 40 pixels
    const kvg_extend extends[3] = { kvg_extend_pad, kvg_extend_repeat, kvg_extend_reflect };
    for (int e = 0; e < 3; e++)
    {
        const float y0 = 5.0f + 30.0f * (float)e;
        const kvg_linear_gradient linear = {
            .extend = extends[e],
            .stops = two_stops(stops, rgba(1, 0, 0, 1), rgba(0, 0, 1, 1)),
            .line = { .p0 = { .x = 20.0f, .y = 0.0f }, .p1 = { .x = 60.0f, .y = 0.0f } },
        };
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_linear_gradient(&linear));
        record_painted();
        rect_path(5.0f, y0, 145.0f, y0 + 25.0f);
    }

    // radial: concentric (three stops, translucent middle), a strip (equal
    // radii) and focal (off-center start)
    const kvg_radial_gradient radials[3] = {
        {
            .extend = kvg_extend_pad,
            .stops = { .len = 3, .stops = three },
            .start_center = { .x = 190.0f, .y = 40.0f }, .start_radius = 5.0f,
            .end_center = { .x = 190.0f, .y = 40.0f }, .end_radius = 35.0f,
        },
        {
            .extend = kvg_extend_repeat,
            .stops = { .len = 3, .stops = three },
            .start_center = { .x = 250.0f, .y = 40.0f }, .start_radius = 10.0f,
            .end_center = { .x = 280.0f, .y = 50.0f }, .end_radius = 10.0f,
        },
        {
            .extend = kvg_extend_reflect,
            .stops = { .len = 3, .stops = three },
            .start_center = { .x = 180.0f, .y = 120.0f }, .start_radius = 0.0f,
            .end_center = { .x = 195.0f, .y = 130.0f }, .end_radius = 30.0f,
        },
    };
    const float centers[3][2] = { { 190, 40 }, { 260, 45 }, { 190, 125 } };
    for (int k = 0; k < 3; k++)
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_radial_gradient(&radials[k]));
        record_painted();
        circle(centers[k][0], centers[k][1], 32.0f);
    }

    // sweep, a quarter turn repeated
    const kvg_sweep_gradient sweep = {
        .extend = kvg_extend_repeat,
        .stops = { .len = 3, .stops = three },
        .center = { .x = 260.0f, .y = 125.0f },
        .start_angle = 0.0f,
        .end_angle = 1.5707963f,
    };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_sweep_gradient(&sweep));
    record_painted();
    circle(260.0f, 125.0f, 32.0f);

    // HDR stops, in a rotated and scaled scope at half opacity: the
    // gradient line is in the shape's space
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(75.0f, 160.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_rotate(0.3f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_scale(1.5f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_opacity(0.5f));
    const kvg_linear_gradient hdr = {
        .extend = kvg_extend_pad,
        .stops = two_stops(stops, rgba(3.0f, 0.5f, 0.0f, 1), rgba(0.0f, 0.5f, 2.0f, 1)),
        .line = { .p0 = { .x = -30.0f, .y = 0.0f }, .p1 = { .x = 30.0f, .y = 0.0f } },
    };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_linear_gradient(&hdr));
    record_painted();
    rect_path(-30.0f, -15.0f, 30.0f, 15.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());

    float * const pixels = draw_and_check();
    // the linear pad: red before the line, blue after it
    check_pixel(pixels, 10, 15, 1, 0, 0, 1);
    check_pixel(pixels, 100, 15, 0, 0, 1, 1);
    // past the line's end at 60, repeat starts over at red and reflect
    // turns back from blue (pixel 61's center is 1/27 of the way in)
    const float * const repeat = &pixels[((size_t)45 * WIDTH + 61) * 4];
    const float * const reflect = &pixels[((size_t)75 * WIDTH + 61) * 4];
    TEST_ASSERT_TRUE(repeat[0] > 0.9f && repeat[2] < 0.1f);
    TEST_ASSERT_TRUE(reflect[2] > 0.9f && reflect[0] < 0.1f);
    free(pixels);
}

/************** images ****************/

// the reference samples a float copy of the atlas (layer 0)
static float * read_atlas(void)
{
    const kvg_size n = (kvg_size)api->options.atlas_dimensions.x * api->options.atlas_dimensions.y * 4;
    float * const texels = malloc(n * sizeof(float));
    if (api->options.target_format == kvg_target_format_rgba8)
    {
        kvg_u8 * const raw = malloc(n);
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(api->device.atlas, 0, 0, raw, 0));
        for (kvg_size i = 0; i < n; i++) texels[i] = raw[i] / 255.0f;
        free(raw);
    }
    else
    {
        kvg_u16 * const raw = malloc(n * sizeof(kvg_u16));
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(api->device.atlas, 0, 0, raw, 0));
        for (kvg_size i = 0; i < n; i++) texels[i] = half_to_float(raw[i]);
        free(raw);
    }
    kvg__host_atlas = (kvg__host_atlas_copy){
        .texels = texels,
        .width = api->options.atlas_dimensions.x,
        .height = api->options.atlas_dimensions.y,
    };
    return texels;
}

// 6x5 texels: hues across, alpha falling down the rows
static kvg_u32 upload_test_image(void)
{
    kvg_u32 id;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_image(6, 5, &id));
    kvg_u8 pixels[6 * 5 * 4];
    for (int y = 0; y < 5; y++)
    {
        for (int x = 0; x < 6; x++)
        {
            kvg_u8 * const p = &pixels[(y * 6 + x) * 4];
            p[0] = (kvg_u8)(x * 50);
            p[1] = (kvg_u8)(255 - x * 40);
            p[2] = (kvg_u8)((x * 97 + y * 31) & 0xff);
            p[3] = (kvg_u8)(255 - y * 40);
        }
    }
    TEST_ASSERT_EQUAL(kvg_ok, kvg_upload_image(id, kvg_pixel_format_rgba8, pixels));
    return id;
}

// each quality, extend mode and tint mode, an HDR float image, an image
// under a rotated scope, at opacity
void test_images(void)
{
    const kvg_u32 id = upload_test_image();
    kvg_u32 hdr_id;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_image(2, 2, &hdr_id));
    const float hdr[2 * 2 * 4] = { 3, 0.5f, 0, 1,  0, 2, 0, 1,  0, 0, 4, 0.5f,  1, 1, 1, 1 };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_upload_image(hdr_id, kvg_pixel_format_rgba32f, hdr));
    TEST_ASSERT_FALSE(api->atlas.allocations.items[hdr_id].is_opaque);
    no_stroke();

    // qualities, magnified 7x: nearest, bilinear, bicubic; repeat, reflect,
    // pad across
    const kvg_quality qualities[3] = { kvg_quality_low, kvg_quality_medium, kvg_quality_high };
    const kvg_extend extends[3] = { kvg_extend_repeat, kvg_extend_reflect, kvg_extend_pad };
    for (int q = 0; q < 3; q++)
    {
        const float x0 = 4.0f + 104.0f * (float)q;
        kvg_transform place = KVG_IDENTITY;
        kvg_transform_init_translate(&place, x0 + 10.0f, 6.0f);
        kvg_transform_scale(&place, 7.0f, 7.0f);
        const kvg_image image = {
            .transform = &place,
            .extend_x = extends[q],
            .extend_y = extends[(q + 1) % 3],
            .quality = qualities[q],
            .image_id = id,
        };
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_image(&image));
        record_painted();
        rect_path(x0, 2.0f, x0 + 100.0f, 80.0f);
    }

    // tints: an alpha mask and a multiply
    const kvg_tint tints[2] = {
        { .mode = kvg_tint_alpha_mask, .color = rgba(0.2f, 0.4f, 1.0f, 1.0f) },
        { .mode = kvg_tint_multiply, .color = rgba(1.0f, 0.5f, 0.25f, 0.75f) },
    };
    for (int k = 0; k < 2; k++)
    {
        const float x0 = 4.0f + 60.0f * (float)k;
        kvg_transform place = KVG_IDENTITY;
        kvg_transform_init_translate(&place, x0, 90.0f);
        kvg_transform_scale(&place, 9.0f, 9.0f);
        const kvg_image image = {
            .transform = &place,
            .quality = kvg_quality_low,
            .image_id = id,
            .tint = &tints[k],
        };
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_image(&image));
        record_painted();
        rect_path(x0, 90.0f, x0 + 54.0f, 135.0f);
    }

    // the HDR image bilinear, and the test image bicubic under a rotated
    // scope at half opacity
    kvg_transform big = KVG_IDENTITY;
    kvg_transform_init_translate(&big, 140.0f, 90.0f);
    kvg_transform_scale(&big, 20.0f, 20.0f);
    const kvg_image hdr_image = { .transform = &big, .quality = kvg_quality_medium, .image_id = hdr_id };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_image(&hdr_image));
    record_painted();
    rect_path(140.0f, 90.0f, 180.0f, 130.0f);

    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(250.0f, 140.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_rotate(0.4f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_opacity(0.5f));
    kvg_transform centered = KVG_IDENTITY;
    kvg_transform_init_translate(&centered, -30.0f, -25.0f);
    kvg_transform_scale(&centered, 10.0f, 10.0f);
    const kvg_image rotated = { .transform = &centered, .quality = kvg_quality_high, .image_id = id };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_image(&rotated));
    record_painted();
    rect_path(-30.0f, -25.0f, 30.0f, 25.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());

    float * const atlas = read_atlas();
    float * const pixels = draw_and_check();
    kvg__host_atlas = (kvg__host_atlas_copy){0};

    // nearest: texel (1, 0) magnified, premultiplied
    check_pixel(pixels, 14 + 7 + 3, 6 + 3, 50.0f / 255.0f, 215.0f / 255.0f, 97.0f / 255.0f, 1.0f);
    // the alpha mask: the tint through texel (0, 1)'s alpha (215)
    const float a = 215.0f / 255.0f;
    check_pixel(pixels, 4 + 4, 90 + 9 + 4, 0.2f * a, 0.4f * a, 1.0f * a, a);
    free(pixels);
    free(atlas);
}

/************** external textures ****************/

static koi_texture * external_texture(
    const koi_format format, const int width, const int height,
    const float * const texels, kvg__host_atlas_copy * const copy
)
{
    koi_texture * texture = KVG_NULL;
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_create(koi_texture_desc(.format = format, .width = width, .height = height), &texture));
    const int n = width * height * 4;
    if (format == KOI_FORMAT_RGBA8_UNORM)
    {
        kvg_u8 * const raw = malloc((size_t)n);
        for (int i = 0; i < n; i++) raw[i] = (kvg_u8)lrintf(texels[i] * 255.0f);
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_write(texture, 0, 0, raw, 0));
        free(raw);
    }
    else
    {
        kvg_u16 * const raw = malloc((size_t)n * sizeof(kvg_u16));
        for (int i = 0; i < n; i += 4) kvg__float_to_halves(texels + i, raw + i);
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_write(texture, 0, 0, raw, 0));
        free(raw);
    }
    *copy = (kvg__host_atlas_copy){ .texels = texels, .width = width, .height = height };
    return texture;
}

static void fill_texture(const kvg_texture * const texture, const kvg__host_atlas_copy source)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_texture(texture));
    const kvg_u32 draw = colors_n;
    record_painted();
    sources[draw] = source;
}

static void fill_image(const kvg_image * const image)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_image(image));
    record_painted();
}

// Atlas images and two external textures (8-bit and HDR half floats)
// interleaved and overlapping: five spans that keep the draw order across
// them.
void test_external_textures(void)
{
    // 4x3, premultiplied: opaque across the top, fading below
    float a_texels[4 * 3 * 4];
    for (int y = 0; y < 3; y++)
    {
        for (int x = 0; x < 4; x++)
        {
            float * const t = &a_texels[(y * 4 + x) * 4];
            const float alpha = (float)(255 - y * 85) / 255.0f;
            t[0] = (float)(x * 60) / 255.0f * alpha;
            t[1] = (float)(200 - x * 50) / 255.0f * alpha;
            t[2] = (float)(y * 100) / 255.0f * alpha;
            t[3] = alpha;
        }
    }
    for (int i = 0; i < 4 * 3 * 4; i++) a_texels[i] = (float)lrintf(a_texels[i] * 255.0f) / 255.0f;
    // 2x2, HDR (8 bits, clamped, on OpenGL ES 2.0)
    float b_texels[2 * 2 * 4] = { 3, 0.5f, 0, 1,  0, 2, 0.25f, 1,  0.5f, 0, 0.5f, 0.5f,  1, 1, 1, 1 };
    if (is_gles())
    {
        for (int i = 0; i < 2 * 2 * 4; i++) b_texels[i] = (float)lrintf(fminf(b_texels[i], 1.0f) * 255.0f) / 255.0f;
    }

    kvg__host_atlas_copy a_copy, b_copy;
    koi_texture * const a = external_texture(KOI_FORMAT_RGBA8_UNORM, 4, 3, a_texels, &a_copy);
    koi_texture * const b = external_texture(is_gles() ? KOI_FORMAT_RGBA8_UNORM : KOI_FORMAT_RGBA16_FLOAT, 2, 2, b_texels, &b_copy);
    const kvg_u32 id = upload_test_image();
    no_stroke();

    kvg_transform at_a = KVG_IDENTITY;
    kvg_transform_init_translate(&at_a, 70.0f, 10.0f);
    kvg_transform_scale(&at_a, 10.0f, 10.0f);
    kvg_transform at_image = KVG_IDENTITY;
    kvg_transform_init_translate(&at_image, 10.0f, 10.0f);
    kvg_transform_scale(&at_image, 8.0f, 8.0f);
    kvg_transform at_b = KVG_IDENTITY;
    kvg_transform_init_translate(&at_b, 150.0f, 20.0f);
    kvg_transform_scale(&at_b, 16.0f, 16.0f);

    const kvg_image image = { .transform = &at_image, .extend_x = kvg_extend_repeat, .extend_y = kvg_extend_reflect, .image_id = id };
    const kvg_texture texture_a = { .transform = &at_a, .texture = a, .extend_x = kvg_extend_repeat, .extend_y = kvg_extend_pad };
    const kvg_texture texture_a_smooth = { .transform = &at_a, .texture = a, .quality = kvg_quality_medium, .extend_x = kvg_extend_reflect };
    const kvg_texture texture_b = { .transform = &at_b, .texture = b, .quality = kvg_quality_medium };
    const kvg_bounds_u16 corner = { .min = { 1, 0 }, .max = { 3, 2 } };
    const kvg_tint tint = { .mode = kvg_tint_multiply, .color = rgba(1.0f, 0.5f, 0.25f, 0.75f) };
    const kvg_texture texture_a_corner = {
        .transform = &at_a, .texture = a, .rect = &corner, .tint = &tint,
        .extend_x = kvg_extend_repeat, .extend_y = kvg_extend_repeat,
    };

    fill_with(rgba(0.1f, 0.2f, 0.3f, 1.0f));     // 0: span 0, the atlas
    record_color(rgba(0.1f, 0.2f, 0.3f, 1.0f));
    rect_path(0.0f, 0.0f, 300.0f, 200.0f);
    fill_image(&image);                         // 1
    rect_path(10.0f, 10.0f, 90.0f, 90.0f);
    fill_texture(&texture_a, a_copy);           // 2: span 1, a
    rect_path(60.0f, 5.0f, 140.0f, 70.0f);
    fill_with(rgba(1.0f, 0.0f, 0.0f, 0.5f));      // 3
    record_color(rgba(1.0f, 0.0f, 0.0f, 0.5f));
    rect_path(40.0f, 40.0f, 120.0f, 60.0f);
    fill_texture(&texture_a_smooth, a_copy);    // 4
    rect_path(20.0f, 100.0f, 130.0f, 150.0f);
    fill_texture(&texture_b, b_copy);           // 5: span 2, b
    rect_path(130.0f, 10.0f, 200.0f, 90.0f);
    fill_image(&image);                         // 6: span 3, the atlas
    rect_path(170.0f, 60.0f, 260.0f, 130.0f);
    fill_texture(&texture_a_corner, a_copy);    // 7: span 4, a
    rect_path(100.0f, 120.0f, 290.0f, 190.0f);

    TEST_ASSERT_EQUAL_UINT64(5, api->encoder.scheduler.span_draws.len);

    float * const atlas = read_atlas();
    float * const pixels = draw_and_check();
    kvg__host_atlas = (kvg__host_atlas_copy){0};

    // nearest: a's texel (1, 0)
    check_pixel(pixels, 70 + 10 + 5, 10 + 5, a_texels[4], a_texels[5], a_texels[6], a_texels[7]);
    free(pixels);
    free(atlas);
    koi_texture_destroy(a);
    koi_texture_destroy(b);
}

// a layer of a 2D array texture: layer 1 of two
void test_external_texture_array_layer(void)
{
    float texels[2 * 2 * 2 * 4] = {
        1, 0, 0, 1,  1, 0, 0, 1,  1, 0, 0, 1,  1, 0, 0, 1,
        0, 1, 0, 1,  0, 0, 1, 1,  0, 0.5f, 0.5f, 1,  0.25f, 0.25f, 0.25f, 0.5f,
    };
    koi_texture * texture = KVG_NULL;
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_create(
        koi_texture_desc(.format = KOI_FORMAT_RGBA16_FLOAT, .width = 2, .height = 2, .depth_or_layers = 2),
        &texture
    ));
    for (int layer = 0; layer < 2; layer++)
    {
        kvg_u16 raw[2 * 2 * 4];
        for (int i = 0; i < 2 * 2 * 4; i += 4) kvg__float_to_halves(texels + layer * 16 + i, raw + i);
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_write(texture, 0, (uint32_t)layer, raw, 0));
    }
    // the composite reads layer 1 of the copy
    const kvg__host_atlas_copy copy = { .texels = texels, .width = 2, .height = 2 };
    no_stroke();

    kvg_transform place = KVG_IDENTITY;
    kvg_transform_init_translate(&place, 20.0f, 20.0f);
    kvg_transform_scale(&place, 20.0f, 20.0f);
    const kvg_texture brush = { .transform = &place, .texture = texture, .layer = 1 };
    fill_texture(&brush, copy);
    rect_path(20.0f, 20.0f, 60.0f, 60.0f);

    const kvg_texture out_of_range = { .texture = texture, .layer = 2 };
    kvg_brush unused;
    TEST_ASSERT_EQUAL(kvg_error, kvg_create_texture_brush(&out_of_range, &unused));

    float * const pixels = draw_and_check();
    check_pixel(pixels, 30, 30, 0.0f, 1.0f, 0.0f, 1.0f);
    check_pixel(pixels, 50, 30, 0.0f, 0.0f, 1.0f, 1.0f);
    free(pixels);
    koi_texture_destroy(texture);
}

/************** analytic coverage ****************/

static kvg_u32 rect_strips(void)
{
    const kvg__bump bump = read_bump();
    kvg__strip * const strips = read_back(api->device.buffers.strips, bump.strips * sizeof(kvg__strip));
    kvg_u32 n = 0;
    for (kvg_u32 i = 0; i < bump.strips; i++) n += (strips[i].widths & KVG__STRIP_RECT) != 0u;
    free(strips);
    return n;
}

// Rectangles: pixel-aligned, fractional edges, under a scale and a quarter
// turn (still axis-aligned: rect strips), with a gradient, interleaved with
// paths so draw order crosses both kinds; a rotated and a stroked one are
// paths.
void test_rects(void)
{
    no_stroke();
    fill_with(rgba(0.2f, 0.3f, 0.4f, 1.0f));
    record_color(rgba(0.2f, 0.3f, 0.4f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(10.0f, 10.0f, 40.0f, 30.0f));          // 0: aligned
    fill_with(rgba(1.0f, 0.0f, 0.0f, 0.5f));
    record_color(rgba(1.0f, 0.0f, 0.0f, 0.5f));
    circle(40.0f, 30.0f, 20.0f);                                                   // 1: a path over it
    fill_with(rgba(0.0f, 1.0f, 0.0f, 0.75f));
    record_color(rgba(0.0f, 1.0f, 0.0f, 0.75f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(30.25f, 20.5f, 30.5f, 0.5f));          // 2: fractional, thin
    record_color(rgba(0.0f, 1.0f, 0.0f, 0.75f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(70.75f, 5.25f, 20.0f, 40.25f));        // 3

    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(150.0f, 20.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_scale(1.5f, 2.25f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_rotate(1.5707963f));
    kvg_transform at = KVG_IDENTITY;
    kvg_transform_scale(&at, 20.0f, 20.0f);
    kvg_color_stop stops[2];
    const kvg_linear_gradient gradient = {
        .transform = &at,
        .stops = two_stops(stops, rgba(1, 0, 1, 1), rgba(0, 1, 1, 1)),
        .line = { .p0 = { 0.0f, 0.0f }, .p1 = { 1.0f, 0.0f } },
    };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_linear_gradient(&gradient));
    record_painted();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(0.0f, -10.0f, 30.0f, 12.3f));         // 4: quarter turn
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());

    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(230.0f, 60.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_rotate(0.5f));
    fill_with(rgba(0.0f, 0.0f, 1.0f, 0.6f));
    record_color(rgba(0.0f, 0.0f, 1.0f, 0.6f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(-20.0f, -15.0f, 40.0f, 30.0f));        // 5: rotated: a path
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());

    fill_with(rgba(0.5f, 0.5f, 0.5f, 1.0f));
    const kvg_stroke stroke = { .width = 3.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&stroke));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_color(rgba(1.0f, 1.0f, 0.0f, 1.0f)));
    record_color(rgba(0.5f, 0.5f, 0.5f, 1.0f));
    record_color(rgba(1.0f, 1.0f, 0.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(20.0f, 120.0f, 60.0f, 40.0f));         // 6, 7: stroked: a path
    no_stroke();
    fill_with(rgba(1.0f, 0.5f, 0.0f, 0.8f));
    record_color(rgba(1.0f, 0.5f, 0.0f, 0.8f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(60.0f, 140.0f, 200.0f, 50.0f));        // 8: over the stroke

    TEST_ASSERT_EQUAL_UINT64(5, api->encoder.analytic_n);
    float * const pixels = draw_and_check();
    TEST_ASSERT_EQUAL_UINT32(5, rect_strips());

    // inside the first rect, clear of the circle
    check_pixel(pixels, 12, 12, 0.2f, 0.3f, 0.4f, 1.0f);
    // the thin rect's row: half a pixel tall
    const float g = 0.75f * 0.5f;
    check_pixel(pixels, 59, 20, 0.0f, g, 0.0f, g);
    // a fractional corner: 1/4 across, 3/4 down
    const float c = 0.75f * 0.25f * 0.75f;
    check_pixel(pixels, 70, 5, 0.0f, c, 0.0f, c);
    free(pixels);
}

// Blurred rounded rects: plain, with a border (an inner rect and radius),
// inverted, and under a transform.
void test_blurs(void)
{
    fill_with(rgba(1.0f, 1.0f, 1.0f, 1.0f));
    record_color(rgba(1.0f, 1.0f, 1.0f, 1.0f));
    const kvg_blur plain = {
        .rect = { { 20.0f, 20.0f }, { 100.0f, 80.0f } },
        .radius = 10.0f,
        .stddev = 4.0f,
    };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_blur(&plain));

    fill_with(rgba(0.0f, 0.5f, 1.0f, 1.0f));
    record_color(rgba(0.0f, 0.5f, 1.0f, 1.0f));
    const kvg_blur ring = {
        .rect = { { 130.0f, 20.0f }, { 230.0f, 100.0f } },
        .radius = 16.0f,
        .stddev = 3.0f,
        .border = kvg_true,
        .inner_rect = { { 145.0f, 35.0f }, { 215.0f, 85.0f } },
        .inner_radius = 8.0f,
    };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_blur(&ring));

    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(260.0f, 150.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_rotate(0.6f));
    fill_with(rgba(1.0f, 0.2f, 0.2f, 0.7f));
    record_color(rgba(1.0f, 0.2f, 0.2f, 0.7f));
    kvg_transform skew = KVG_IDENTITY;
    kvg_transform_scale(&skew, 1.5f, 1.0f);
    const kvg_blur turned = {
        .transform = &skew,
        .rect = { { -20.0f, -15.0f }, { 20.0f, 15.0f } },
        .radius = 6.0f,
        .stddev = 5.0f,
    };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_blur(&turned));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());

    fill_with(rgba(0.0f, 0.0f, 0.0f, 0.5f));
    record_color(rgba(0.0f, 0.0f, 0.0f, 0.5f));
    const kvg_blur inverted = {
        .rect = { { 40.0f, 110.0f }, { 160.0f, 190.0f } },
        .radius = 20.0f,
        .stddev = 6.0f,
        .invert = kvg_true,
    };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_blur(&inverted));

    float * const pixels = draw_and_check();
    TEST_ASSERT_EQUAL_UINT32(4, rect_strips());

    const float * const center = &pixels[((size_t)50 * WIDTH + 60) * 4];
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.0f, center[3]);
    // the ring: covered on it, open inside the inner rect (where only the
    // inverted blur's shade, drawn last, is)
    check_pixel(pixels, 137, 60, 0.0f, 0.25f, 0.5f, 1.0f);
    check_pixel(pixels, 180, 60, 0.0f, 0.0f, 0.0f, 0.5f);
    // inverted: the half-transparent shade outside, none in the middle
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.5f, pixels[((size_t)195 * WIDTH + 10) * 4 + 3]);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, pixels[((size_t)150 * WIDTH + 100) * 4 + 3]);
    free(pixels);
}

// the reference samples a float copy of the mask atlas
static float * read_masks(void)
{
    const kvg_size n = (kvg_size)api->options.mask_atlas_dimensions.x * api->options.mask_atlas_dimensions.y;
    kvg_u8 * const raw = malloc(n);
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(api->device.masks, 0, 0, raw, 0));
    float * const texels = malloc(n * sizeof(float));
    for (kvg_size i = 0; i < n; i++) texels[i] = raw[i] / 255.0f;
    free(raw);
    kvg__host_mask = (kvg__host_mask_copy){
        .texels = texels,
        .width = api->options.mask_atlas_dimensions.x,
        .height = api->options.mask_atlas_dimensions.y,
    };
    return texels;
}

// Masks at each quality, a rect of one, inverted, with a gradient, under a
// rotation, between paths.
void test_masks(void)
{
    // a first mask, so the one under test isn't at the atlas origin
    kvg_u32 first, id;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_mask(16, 16, &first));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_mask(8, 6, &id));
    kvg_u8 coverage[8 * 6];
    for (int y = 0; y < 6; y++)
    {
        for (int x = 0; x < 8; x++) coverage[y * 8 + x] = (kvg_u8)(((x + y) & 1) != 0 ? 255 : x * 30);
    }
    TEST_ASSERT_EQUAL(kvg_ok, kvg_upload_mask(id, coverage));
    no_stroke();

    fill_with(rgba(0.3f, 0.3f, 0.3f, 1.0f));
    record_color(rgba(0.3f, 0.3f, 0.3f, 1.0f));
    circle(60.0f, 40.0f, 30.0f);

    const kvg_quality qualities[3] = { kvg_quality_low, kvg_quality_medium, kvg_quality_high };
    for (int q = 0; q < 3; q++)
    {
        kvg_transform place = KVG_IDENTITY;
        kvg_transform_init_translate(&place, 10.25f + 95.0f * (float)q, 10.0f);
        kvg_transform_scale(&place, 10.5f, 10.0f);
        const kvg_mask mask = { .transform = &place, .mask_id = id, .quality = qualities[q] };
        fill_with(rgba(1.0f, 0.5f * (float)q, 0.0f, 0.9f));
        record_color(rgba(1.0f, 0.5f * (float)q, 0.0f, 0.9f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_mask(&mask));
    }

    const kvg_bounds_u16 rect = { .min = { 2, 1 }, .max = { 6, 5 } };
    kvg_transform turned = KVG_IDENTITY;
    kvg_transform_init_translate(&turned, 80.0f, 110.0f);
    kvg_transform_rotate(&turned, 0.4f);
    kvg_transform_scale(&turned, 12.0f, 12.0f);
    kvg_transform at = KVG_IDENTITY;
    kvg_transform_scale(&at, 60.0f, 60.0f);
    kvg_color_stop stops[2];
    const kvg_linear_gradient gradient = {
        .transform = &at,
        .stops = two_stops(stops, rgba(0, 0, 1, 1), rgba(0, 1, 0, 1)),
        .line = { .p0 = { 0.0f, 0.0f }, .p1 = { 1.0f, 0.0f } },
    };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_linear_gradient(&gradient));
    record_painted();
    const kvg_mask part = { .transform = &turned, .mask_id = id, .rect = &rect, .quality = kvg_quality_medium };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_mask(&part));

    fill_with(rgba(0.0f, 0.0f, 0.0f, 0.4f));
    record_color(rgba(0.0f, 0.0f, 0.0f, 0.4f));
    kvg_transform hole = KVG_IDENTITY;
    kvg_transform_init_translate(&hole, 200.0f, 110.0f);
    kvg_transform_scale(&hole, 8.0f, 8.0f);
    const kvg_mask inverted = { .transform = &hole, .mask_id = id, .invert = kvg_true };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_mask(&inverted));

    fill_with(rgba(0.0f, 1.0f, 1.0f, 0.5f));
    record_color(rgba(0.0f, 1.0f, 1.0f, 0.5f));
    circle(120.0f, 40.0f, 25.0f);

    float * const masks = read_masks();
    float * const pixels = draw_and_check();
    kvg__host_mask = (kvg__host_mask_copy){0};
    TEST_ASSERT_EQUAL_UINT32(5, rect_strips());

    // nearest: texel (2, 0) (60) under the low mask, clear of the circle and
    // the inverted shade (which covers everything outside its mask)
    const float a = 0.9f * 60.0f / 255.0f;
    const float shade = 0.6f;
    check_pixel(pixels, 10 + 21 + 5, 15, a * shade, 0.0f, 0.0f, a + (1.0f - a) * 0.4f);
    free(pixels);
    free(masks);

    const kvg_mask unknown = { .mask_id = 77 };
    TEST_ASSERT_EQUAL(kvg_error, kvg_draw_mask(&unknown));
}

static void slug_square(slugz_api * const sapi, const float x0, const float y0, const float x1, const float y1)
{
    TEST_ASSERT_EQUAL(slugz_ok, slugz_move_to(sapi, x0, y0));
    TEST_ASSERT_EQUAL(slugz_ok, slugz_line_to(sapi, x1, y0));
    TEST_ASSERT_EQUAL(slugz_ok, slugz_line_to(sapi, x1, y1));
    TEST_ASSERT_EQUAL(slugz_ok, slugz_line_to(sapi, x0, y1));
    TEST_ASSERT_EQUAL(slugz_ok, slugz_close(sapi));
}

// the reference reads the bundle's curves (as floats) and bands
static float * read_slugs(void)
{
    slugz_size curves_len, curves_capacity, bands_len, bands_capacity;
    const hwsimd_f16x4 * const curves = slugz_bundle_get_curves(kvg_get_slug_bundle(), &curves_len, &curves_capacity);
    const slugz_u32 * const bands = slugz_bundle_get_bands(kvg_get_slug_bundle(), &bands_len, &bands_capacity);
    const kvg_u16 * const halves = (const kvg_u16 *)(const void *)curves;
    float * const points = malloc((size_t)curves_len * 4 * sizeof(float) + 1);
    for (size_t i = 0; i < (size_t)curves_len * 4; i++) points[i] = half_to_float(halves[i]);
    kvg__host_slug = (kvg__host_slug_copy){ .points = points, .bands = bands };
    return points;
}

// Slug shapes: a lens of quadratics, a circle of cubics, a square with a
// hole wound the other way (open under nonzero) and one wound the same way
// under even-odd, transformed and between paths.
void test_slugs(void)
{
    slugz_api * sapi = KVG_NULL;
    TEST_ASSERT_EQUAL(slugz_ok, slugz_api_init_alloc(&sapi, KVG_NULL, &mems_system_allocator));
    kvg_u64 lens, circle_id, opposite, same;
    TEST_ASSERT_EQUAL(slugz_ok, slugz_begin(sapi, kvg_get_slug_bundle()));
    TEST_ASSERT_EQUAL(slugz_ok, slugz_begin_shape(sapi));
    TEST_ASSERT_EQUAL(slugz_ok, slugz_move_to(sapi, -10.0f, 0.0f));
    TEST_ASSERT_EQUAL(slugz_ok, slugz_quad_to(sapi, 0.0f, -10.0f, 10.0f, 0.0f));
    TEST_ASSERT_EQUAL(slugz_ok, slugz_quad_to(sapi, 0.0f, 10.0f, -10.0f, 0.0f));
    TEST_ASSERT_EQUAL(slugz_ok, slugz_close(sapi));
    TEST_ASSERT_EQUAL(slugz_ok, slugz_end_shape(sapi, &lens));
    TEST_ASSERT_EQUAL(slugz_ok, slugz_begin_shape(sapi));
    const float k = 0.5522847498f * 10.0f;
    TEST_ASSERT_EQUAL(slugz_ok, slugz_move_to(sapi, 10.0f, 0.0f));
    TEST_ASSERT_EQUAL(slugz_ok, slugz_cubic_to(sapi, 10.0f, k, k, 10.0f, 0.0f, 10.0f));
    TEST_ASSERT_EQUAL(slugz_ok, slugz_cubic_to(sapi, -k, 10.0f, -10.0f, k, -10.0f, 0.0f));
    TEST_ASSERT_EQUAL(slugz_ok, slugz_cubic_to(sapi, -10.0f, -k, -k, -10.0f, 0.0f, -10.0f));
    TEST_ASSERT_EQUAL(slugz_ok, slugz_cubic_to(sapi, k, -10.0f, 10.0f, -k, 10.0f, 0.0f));
    TEST_ASSERT_EQUAL(slugz_ok, slugz_close(sapi));
    TEST_ASSERT_EQUAL(slugz_ok, slugz_end_shape(sapi, &circle_id));
    TEST_ASSERT_EQUAL(slugz_ok, slugz_begin_shape(sapi));
    slug_square(sapi, 0.0f, 0.0f, 30.0f, 30.0f);
    slug_square(sapi, 10.0f, 20.0f, 20.0f, 10.0f);
    TEST_ASSERT_EQUAL(slugz_ok, slugz_end_shape(sapi, &opposite));
    TEST_ASSERT_EQUAL(slugz_ok, slugz_begin_shape(sapi));
    slug_square(sapi, 0.0f, 0.0f, 30.0f, 30.0f);
    slug_square(sapi, 10.0f, 10.0f, 20.0f, 20.0f);
    TEST_ASSERT_EQUAL(slugz_ok, slugz_end_shape(sapi, &same));
    TEST_ASSERT_EQUAL(slugz_ok, slugz_end(sapi));
    no_stroke();

    fill_with(rgba(0.2f, 0.2f, 0.2f, 1.0f));
    record_color(rgba(0.2f, 0.2f, 0.2f, 1.0f));
    rect_path(0.0f, 0.0f, 300.0f, 20.0f);

    kvg_transform big = KVG_IDENTITY;
    kvg_transform_scale(&big, 3.0f, 3.0f);
    fill_with(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    record_color(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_slug(&(kvg_slug){ .transform = &big, .x = 15.0f, .y = 10.0f, .id = lens }));

    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(120.0f, 40.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_rotate(0.3f));
    fill_with(rgba(0.0f, 0.8f, 0.2f, 0.75f));
    record_color(rgba(0.0f, 0.8f, 0.2f, 0.75f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_slug(&(kvg_slug){ .transform = &big, .id = circle_id }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());

    kvg_transform twice = KVG_IDENTITY;
    kvg_transform_scale(&twice, 2.0f, 2.0f);
    fill_with(rgba(0.0f, 0.3f, 1.0f, 1.0f));
    record_color(rgba(0.0f, 0.3f, 1.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_slug(&(kvg_slug){ .transform = &twice, .x = 85.0f, .y = 40.0f, .id = opposite }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_even_odd));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(1.0f, 0.6f, 0.0f, 1.0f)));
    record_color(rgba(1.0f, 0.6f, 0.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_slug(&(kvg_slug){ .transform = &twice, .x = 125.0f, .y = 40.0f, .id = same }));

    float * const points = read_slugs();
    float * const pixels = draw_and_check();
    kvg__host_slug = (kvg__host_slug_copy){0};
    TEST_ASSERT_EQUAL_UINT32(4, rect_strips());

    // the lens' middle, the squares' rims, and their holes
    check_pixel(pixels, 45, 30, 1.0f, 0.0f, 0.0f, 1.0f);
    check_pixel(pixels, 175, 85, 0.0f, 0.3f, 1.0f, 1.0f);
    check_pixel(pixels, 200, 110, 0.0f, 0.0f, 0.0f, 0.0f);
    check_pixel(pixels, 255, 85, 1.0f, 0.6f, 0.0f, 1.0f);
    check_pixel(pixels, 280, 110, 0.0f, 0.0f, 0.0f, 0.0f);
    free(pixels);
    free(points);
    slugz_api_deinit_alloc(sapi, &mems_system_allocator);
}

// analytic entries take a location each but no alpha columns: a frame of
// only rects and blurs needs none
void test_analytic_takes_no_alphas(void)
{
    no_stroke();
    for (int i = 0; i < 6; i++)
    {
        fill_with(rgba(0.1f * (float)i, 0.5f, 1.0f - 0.1f * (float)i, 0.8f));
        record_color(rgba(0.1f * (float)i, 0.5f, 1.0f - 0.1f * (float)i, 0.8f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(10.5f + 30.0f * (float)i, 10.0f + 20.0f * (float)i, 50.25f, 40.0f));
    }
    fill_with(rgba(1.0f, 1.0f, 1.0f, 1.0f));
    record_color(rgba(1.0f, 1.0f, 1.0f, 1.0f));
    const kvg_blur blur = { .rect = { { 100.0f, 50.0f }, { 200.0f, 150.0f } }, .radius = 12.0f, .stddev = 5.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_blur(&blur));

    float * const pixels = draw_and_check();
    const kvg__bump bump = read_bump();
    TEST_ASSERT_EQUAL_UINT32(0, bump.locations);
    TEST_ASSERT_EQUAL_UINT32(7, bump.strips);
    TEST_ASSERT_EQUAL_UINT32(7, rect_strips());
    free(pixels);
}

// OpenGL ES 2.0 draws rects as paths and has no blurs yet
void test_gles_analytic(void)
{
    no_stroke();
    fill_with(rgba(0.2f, 0.6f, 0.2f, 1.0f));
    record_color(rgba(0.2f, 0.6f, 0.2f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(20.25f, 30.5f, 100.0f, 50.75f));
    TEST_ASSERT_EQUAL_UINT64(0, api->encoder.analytic_n);
    float * const pixels = draw_and_check();
    check_pixel(pixels, 60, 50, 0.2f, 0.6f, 0.2f, 1.0f);
    free(pixels);

    const kvg_blur blur = { .rect = { { 0.0f, 0.0f }, { 10.0f, 10.0f } }, .stddev = 2.0f };
    TEST_ASSERT_EQUAL(kvg_error, kvg_draw_blur(&blur));
    // errors are sticky
    api->last_error = kvg_ok;
    kvg_u32 id;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_mask(4, 4, &id));
    TEST_ASSERT_EQUAL(kvg_error, kvg_draw_mask(&(kvg_mask){ .mask_id = id }));
    api->last_error = kvg_ok;
    TEST_ASSERT_EQUAL(kvg_error, kvg_draw_slug(&(kvg_slug){ .id = 1 }));
}

/************** the frame driver ****************/

static kvg_frame_stats frame_stats(void)
{
    kvg_frame_stats stats;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_get_frame_stats(&stats));
    return stats;
}

// big circles: more lines per path tag, and tiles per line, than the
// buffers are first sized for
static void scene_big(void)
{
    for (int i = 0; i < 3; i++)
    {
        const kvg_color fill = rgba(0.2f + 0.3f * (float)i, 0.5f, 1.0f - 0.3f * (float)i, 0.8f);
        fill_with(fill);
        record_color(fill);
        circle(80.0f + 80.0f * (float)i, 100.0f, 95.0f);
    }
}

static void end_frame_cleared(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clear(rgba(0, 0, 0, 0)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
}

static void check_blank(void)
{
    float * const pixels = read_target();
    for (size_t i = 0; i < (size_t)WIDTH * HEIGHT * 4; i++) TEST_ASSERT_EQUAL_FLOAT(0.0f, pixels[i]);
    free(pixels);
}

// kvg_end_frame draws into kvg_get_target; with the rerun policy a frame
// that overflows grows the buffers and runs again, and the same frame
// after it fits the first time
void test_end_frame_reruns(void)
{
    TEST_ASSERT_TRUE(kvg_get_target() == api->device.target);
    TEST_ASSERT_NOT_NULL(kvg_get_target());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    scene_big();
    end_frame_cleared();
    TEST_ASSERT_TRUE(frame_stats().runs > 1);
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    free(check_target(read_bump()));

    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    colors_n = 0;
    scene_big();
    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(1, frame_stats().runs);
    TEST_ASSERT_EQUAL(0, frame_stats().overflowed_frames);
    free(check_target(read_bump()));
}

// the next frame policy: the frame that overflows draws nothing and runs
// once; its counts grow the buffers at a later kvg_end_frame, and the
// same frame then draws. OpenGL ES 2.0 reruns instead.
void test_end_frame_next_frame(void)
{
    TEST_ASSERT_EQUAL(kvg_overflow_policy_next_frame, api->options.overflow_policy);
    scene_big();
    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(1, frame_stats().runs);
    TEST_ASSERT_TRUE(read_bump().failed != 0u);
    TEST_ASSERT_TRUE(frame_stats().pending);
    check_blank();

    // the read has landed once the device is idle
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_device_synchronize());
    for (int frame = 0; frame < 5; frame++)
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
        colors_n = 0;
        scene_big();
        end_frame_cleared();
        TEST_ASSERT_EQUAL(kvg_ok, kvg__device_collect(&api->device));
        if (read_bump().failed == 0u) break;
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_device_synchronize());
    }
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    TEST_ASSERT_TRUE(frame_stats().overflowed_frames >= 1);
    free(check_target(read_bump()));
}

// a frame without draws leaves the target as cleared
void test_end_frame_empty(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clear(rgba(0, 0, 0, 0)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
    TEST_ASSERT_EQUAL_UINT32(0, frame_stats().runs);
    check_blank();
}

/************** OpenGL ES 2.0 ****************/

static void scene_circles(void)
{
    for (int i = 0; i < 40; i++)
    {
        const kvg_color fill = rgba((float)(i % 5) / 4.0f, (float)(i % 3) / 2.0f, 0.5f, 0.7f);
        fill_with(fill);
        record_color(fill);
        circle(20.0f + (float)(i % 8) * 40.0f, 20.0f + (float)(i / 8) * 40.0f, 10.0f + (float)(i % 5) * 3.0f);
    }
}

#ifdef KOI_GLES20

// a narrow atlas: the columns fill row after row, a record moving to the
// next row when it doesn't fit the rest of one
void test_gles_atlas_rows(void)
{
    release_api();
    alpha_atlas_dimensions = (kvg_point_u16){ .x = 256, .y = 64 };
    init_api(default_format);
    scene_circles();
    float * const pixels = draw_and_check();
    free(pixels);
    alpha_atlas_dimensions = (kvg_point_u16){0};
}

// a frame whose columns don't fit the atlas fails, and draws nothing
void test_gles_atlas_overflow(void)
{
    release_api();
    alpha_atlas_dimensions = (kvg_point_u16){ .x = 256, .y = 1 };
    init_api(default_format);
    scene_circles();
    run_until_it_fits();
    clear_target();
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_draw(&api->device, &api->options));
    TEST_ASSERT_EQUAL_UINT32(kvg__bump_stage_atlas, read_bump().failed);
    float * const pixels = read_target();
    for (size_t i = 0; i < (size_t)WIDTH * HEIGHT * 4; i++) TEST_ASSERT_EQUAL_FLOAT(0.0f, pixels[i]);
    free(pixels);
    alpha_atlas_dimensions = (kvg_point_u16){0};
}

static kvg_result try_init(const kvg_target_format format, const kvg_u16 atlas_width, const kvg_u16 atlas_height)
{
    kvg_options options = options_for(format);
    options.alpha_atlas_dimensions = (kvg_point_u16){ .x = atlas_width, .y = atlas_height };
    kvg_size required_size = 0;
    TEST_ASSERT_EQUAL(kvg_alloc, kvg_api_init(&api, &options, 0, KVG_NULL, &required_size));
    void * const buffer = malloc(required_size);
    kvg_api * other = KVG_NULL;
    const kvg_result result = kvg_api_init(&other, &options, required_size, buffer, &required_size);
    if (result == kvg_ok) kvg_api_release_device(other);
    free(buffer);
    return result;
}

// kvg_api_init checks the options against the context: an atlas narrower
// than a wide tile, or larger than its textures, and a half-float target it
// can't render to, are errors
// no array textures on OpenGL ES 2.0: a layer past 0, or atlas layers
void test_gles_rejects_layers(void)
{
    koi_texture * texture = KVG_NULL;
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_create(koi_texture_desc(.width = 2, .height = 2), &texture));
    const kvg_texture layered = { .texture = texture, .layer = 1 };
    kvg_brush brush;
    TEST_ASSERT_EQUAL(kvg_error, kvg_create_texture_brush(&layered, &brush));
    koi_texture_destroy(texture);

    kvg_options options = options_for(default_format);
    options.atlas_layers = 2;
    kvg_size required_size = 0;
    kvg_api * other = KVG_NULL;
    TEST_ASSERT_EQUAL(kvg_alloc, kvg_api_init(&other, &options, 0, KVG_NULL, &required_size));
    void * const buffer = malloc(required_size);
    TEST_ASSERT_EQUAL(kvg_error, kvg_api_init(&other, &options, required_size, buffer, &required_size));
    free(buffer);
    kvg_set_api(api);
}

void test_gles_init_checks(void)
{
    koi_limits limits;
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_context_get_limits(KVG_NULL, &limits));
    TEST_ASSERT_EQUAL(kvg_ok, try_init(kvg_target_format_rgba8, 256, 1));
    TEST_ASSERT_EQUAL(kvg_error, try_init(kvg_target_format_rgba8, 255, 64));
    if (limits.max_texture_2d < 0xffffu)
    {
        TEST_ASSERT_EQUAL(kvg_error, try_init(kvg_target_format_rgba8, (kvg_u16)(limits.max_texture_2d + 1u), 64));
        TEST_ASSERT_EQUAL(kvg_error, try_init(kvg_target_format_rgba8, 256, (kvg_u16)(limits.max_texture_2d + 1u)));
    }
    const kvg_bool renders_half =
        koigles20_has_extension("GL_EXT_color_buffer_half_float") ||
        koigles20_has_extension("GL_EXT_color_buffer_float");
    TEST_ASSERT_EQUAL(renders_half ? kvg_ok : kvg_error, try_init(kvg_target_format_rgba16f, 1024, 1024));
}

// The probe reads the atlas's last columns back. It passes on both draw
// paths, and fails when the atlas isn't the size the shaders address.
void test_gles_probe(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg__gles_probe(&api->device, &api->options));
    const kvg_bool instanced = api->device.gles_instanced;
    api->device.gles_instanced = !instanced;
    if (!instanced || !gles_expanded) TEST_ASSERT_EQUAL(kvg_ok, kvg__gles_probe(&api->device, &api->options));
    api->device.gles_instanced = instanced;

    kvg_options half = api->options;
    half.alpha_atlas_dimensions.x /= 2u;
    TEST_ASSERT_EQUAL(kvg_error, kvg__gles_probe(&api->device, &half));
}

#endif

/************** main ****************/

int main(void)
{
    UNITY_BEGIN();

    // the first GPU backend that starts (KOI_BACKEND picks one)
    const koi_backend gpu_order[] = { KOI_BACKEND_METAL, KOI_BACKEND_VULKAN, KOI_BACKEND_WEBGPU, KOI_BACKEND_NONE };
    koi_context * gpu = KVG_NULL;
    if (koi_init(getenv("KOI_BACKEND") ? KVG_NULL : gpu_order, &gpu) == KOI_SUCCESS &&
        koi_context_get_backend(gpu) != KOI_BACKEND_CPU &&
        koi_context_get_backend(gpu) != KOI_BACKEND_GLES20)
    {
        koi_set_context(gpu);
        switch (koi_context_get_backend(gpu))
        {
            case KOI_BACKEND_METAL: backend_name = "metal"; break;
            case KOI_BACKEND_VULKAN: backend_name = "vulkan"; break;
            case KOI_BACKEND_WEBGPU: backend_name = "webgpu"; break;
            default: backend_name = "other"; break;
        }
        printf("GPU backend: %s\n", backend_name);
        RUN_TEST(test_empty_frame_draws_nothing);
        RUN_TEST(test_draw_order_and_blending);
        RUN_TEST(test_scene);
        RUN_TEST(test_hdr_color);
        RUN_TEST(test_viewport);
        RUN_TEST(test_failed_frame_draws_nothing);
        RUN_TEST(test_rgba8_target);
        RUN_TEST(test_gradients);
        RUN_TEST(test_images);
        RUN_TEST(test_external_textures);
        RUN_TEST(test_external_texture_array_layer);
        RUN_TEST(test_rects);
        RUN_TEST(test_blurs);
        RUN_TEST(test_masks);
        RUN_TEST(test_slugs);
        RUN_TEST(test_analytic_takes_no_alphas);
        RUN_TEST(test_end_frame_reruns);
        RUN_TEST(test_end_frame_next_frame);
        RUN_TEST(test_end_frame_empty);
        koi_context_destroy(gpu);
    }
#ifdef KOI_GLES20
    else if (gpu != KVG_NULL && koi_context_get_backend(gpu) == KOI_BACKEND_GLES20)
    {
        koi_set_context(gpu);
        default_format = kvg_target_format_rgba8;
        const kvg_bool instancing =
            koigles20_has_extension("GL_ANGLE_instanced_arrays") ||
            koigles20_has_extension("GL_EXT_instanced_arrays");
        for (int pass = instancing ? 0 : 1; pass < 2; pass++)
        {
            gles_expanded = pass == 1;
            backend_name = gles_expanded ? "gles20 (vertices)" : "gles20 (instances)";
            printf("GPU backend: %s\n", backend_name);
            RUN_TEST(test_empty_frame_draws_nothing);
            RUN_TEST(test_draw_order_and_blending);
            RUN_TEST(test_scene);
            RUN_TEST(test_hdr_color);
            RUN_TEST(test_viewport);
            RUN_TEST(test_failed_frame_draws_nothing);
            RUN_TEST(test_rgba8_target);
            RUN_TEST(test_gradients);
            RUN_TEST(test_images);
            RUN_TEST(test_external_textures);
            RUN_TEST(test_end_frame_reruns);
            RUN_TEST(test_end_frame_empty);
            RUN_TEST(test_gles_analytic);
            RUN_TEST(test_gles_atlas_rows);
            RUN_TEST(test_gles_atlas_overflow);
            RUN_TEST(test_gles_probe);
        }
        RUN_TEST(test_gles_init_checks);
        RUN_TEST(test_gles_rejects_layers);
        koi_context_destroy(gpu);
    }
#endif
    else
    {
        printf("no GPU context with draws: draw tests skipped\n");
    }

    return UNITY_END();
}
