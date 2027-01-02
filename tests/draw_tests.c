#include "unity.h"
#include "unity_internals.h"

#ifndef KOIVG_IMPLEMENTATION
#   define KOIVG_IMPLEMENTATION
#endif
#define MEMS_IMPLEMENTATION
#define HWDS_IMPLEMENTATION
#define HWRP_IMPLEMENTATION
#define WINDZ_IMPLEMENTATION
#define SCRIPZ_IMPLEMENTATION
#define KB_TEXT_SHAPE_IMPLEMENTATION
#define HWOTF_IMPLEMENTATION
#define HWOTF_WRITER

#include "koivg.h"
#define SPRITEZ_IMPLEMENTATION
#include "spritez.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

// The fast path's draw (kvg__strip_vs, kvg__strip_fs, kvg__device_draw):
// frames run on the device from the scans to the strips, then draw one
// instanced quad per strip record, the count coming from the device. The
// backing texture, read back, must match the same records composited on the
// host (src-over, premultiplied, in record order), and a few pixels must
// have the colors drawn there. The CPU runtime has no draws, so these run
// on the GPU backend only.

static const char * backend_name = "";
static void * api_buffer;
static kvg_api * api;
static kvg_target_format default_format = kvg_target_format_default;
// draw_and_check draws with coarse rendering, not the fast path
static kvg_bool use_coarse;
// coarse's fine as a kernel even where it could run in the render pass
static kvg_bool use_compute_fine;

#define KAPPA 0.5522847498f
static int target_w = 320;
static kvg_u32 atlas_layers = 1;
static int target_h = 200;
// with a glyph fallback test: this few masks (0: the default)
static kvg_size max_masks;
#define MAX_DRAWS 1024

// each draw's color, premultiplied, as the encoder quantizes it
static float colors[MAX_DRAWS][4];
static kvg_u32 colors_n;
// each draw's external texture, for the composite (texels NULL: the atlas)
// what the host reference samples (the GPU's textures, as the CPU backend
// holds them)
typedef struct atlas_copy
{
    const float * texels;
    int width;
    int height;
} atlas_copy;

static kvg__cpu_textures host;

static void set_atlas(const atlas_copy a)
{
    host.atlas = a.texels;
    host.atlas_width = a.width;
    host.atlas_height = a.height;
    host.atlas_format = kvg_pixel_format_rgba32f;
    host.atlas_stride = 0;
    host.atlas_layer_stride = 0;
}

static atlas_copy get_atlas(void)
{
    return (atlas_copy){ .texels = (const float *)host.atlas, .width = host.atlas_width, .height = host.atlas_height };
}

static atlas_copy sources[MAX_DRAWS];

static kvg_options options_for(const kvg_target_format format)
{
    return (kvg_options){
        .max_dimensions = { .x = target_w, .y = target_h },
        .target_format = format,
        .path_capacity = 64 * 1024,
        .frame_capacity = 16 * 1024 * 1024,
        .max_scopes = 16,
        .gradients_capacity = 8,
        .gradient_color_stops_capacity = 256,
        .gradient_colors_capacity = 64 * 1024,
        .max_images = 8,
        .atlas_dimensions = { .x = 256, .y = 256 },
        .atlas_layers = atlas_layers,
        .mask_atlas_dimensions = { .x = 256, .y = 256 },
        .max_filter_layers = 8,
        .max_masks = max_masks,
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
    api->device.force_coarse = use_coarse;
    if (use_compute_fine) api->device.pls = kvg_false;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    colors_n = 0;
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
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_strip_pool(device));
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
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_segsort(device));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_strips(device));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_coarse_prepare(device));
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
        if (bump.failed & (kvg__bump_stage_table | kvg__bump_stage_ptcl | kvg__bump_stage_blend)) TEST_ASSERT_EQUAL(kvg_ok, kvg__device_grow(&api->device, &bump));
        else if (bump.failed & kvg__bump_stage_flatten) TEST_ASSERT_EQUAL(kvg_ok, KVG__GPU_BUFFER_RESERVE(b->lines, bump.lines * sizeof(kvg__line), KVG_NULL));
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

// an 8-bit target's (and atlas's) byte i as a linear value: its color
// channels sRGB-encoded for rgba8_srgb
static kvg_bool target_is_8bit(void)
{
    return api->options.target_format == kvg_target_format_rgba8 || api->options.target_format == kvg_target_format_rgba8_srgb;
}

static float byte_value(const kvg_u8 b, const size_t i)
{
    const float v = b / 255.0f;
    if (api->options.target_format != kvg_target_format_rgba8_srgb || i % 4 == 3) return v;
    return v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f);
}

// the backing texture as floats, 4 per pixel
static float * read_target(void)
{
    float * const pixels = malloc((size_t)target_w * target_h * 4 * sizeof(float));
    if (target_is_8bit())
    {
        kvg_u8 * const raw = malloc((size_t)target_w * target_h * 4);
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(api->device.target, 0, 0, raw, 0));
        for (size_t i = 0; i < (size_t)target_w * target_h * 4; i++) pixels[i] = byte_value(raw[i], i);
        free(raw);
    }
    else
    {
        kvg_u16 * const raw = malloc((size_t)target_w * target_h * 4 * sizeof(kvg_u16));
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(api->device.target, 0, 0, raw, 0));
        for (size_t i = 0; i < (size_t)target_w * target_h * 4; i++) pixels[i] = half_to_float(raw[i]);
        free(raw);
    }
    return pixels;
}

// a coarse draw's index among the coarse passes' draws
// a coarse draw's index: coarse draws are numbered in run order (the
// passes' order, merged), each range's from its first
static kvg_u32 coarse_index(const kvg_u32 draw)
{
    const kvg__passes * const passes = &api->encoder.scheduler.passes;
    kvg_u32 c = 0u;
    for (hwds_size i = 0; i < passes->len; i++)
    {
        const kvg__pass * const pass = kvg__passes_get(passes, i);
        if (!pass->coarse) continue;
        if (draw >= pass->first && draw < pass->last) return c + draw - pass->first;
        c += pass->last - pass->first;
    }
    TEST_FAIL_MESSAGE("not a coarse draw");
    return 0u;
}

// the records composited on the host
// a clip's coverage, from its begin's strips (0 off them)
static void clip_cover(const kvg__strip * const strips, const kvg_u32 * const firsts, const kvg_u32 * const alphas, const kvg_u32 begin, float * const cover)
{
    for (size_t i = 0; i < (size_t)target_w * target_h; i++) cover[i] = 0.0f;
    for (kvg_u32 s = firsts[begin]; s < firsts[begin + 1u]; s++)
    {
        const kvg__strip strip = strips[s];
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
                float a = i < dense ? (float)((alphas[strip.alpha + i] >> (8u * r)) & 0xffu) / 255.0f : 1.0f;
                if (rect) a = kvg__cpu_analytic_coverage(&host, strip.alpha, koi_f32_2_make((float)(x + i) + 0.5f, (float)(y + r) + 0.5f));
                cover[(size_t)(y + r) * target_w + x + i] = a;
            }
        }
    }
}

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
    // (a view into an upload: its size is the encoder's)
    const kvg_size coverage_data_size = (api->encoder.coverage_data.len + api->encoder.mask_instances.len) * sizeof(koi_u32_4);
    koi_u32_4 * const coverage_data = read_back(b->coverage_data, coverage_data_size);

    // the ramps as the fragment shader reads them
    const kvg_u16 * const halves = (const kvg_u16 *)api->gradients.colors.items;
    float * const ramp = malloc(((size_t)info.gradient_texels_n + 1u) * 4u * sizeof(float));
    TEST_ASSERT_NOT_NULL(ramp);
    for (kvg_u32 i = 0; i < info.gradient_texels_n * 4u; i++) ramp[i] = half_to_float(halves[i]);
    host.ramp = ramp;
    host.coverage = coverage_data;
    host.paints = (const koi_u32_4 *)paints;

    // unorm targets clamp what the shader writes, and what blending makes
    const kvg_bool unorm = target_is_8bit();
    const size_t pixels_n = (size_t)target_w * target_h;
    float * pixels = calloc(pixels_n * 4, sizeof(float));
    // layers: what each began over; a clip's coverage
    float * stack[64];
    int depth = 0;
    float * const cover = malloc(pixels_n * sizeof(float));
    // mask clips: each one's coverage (times those it's in at its depth), and
    // the layer depth it opened at
    float * masks[64];
    int mask_depths[64];
    int masks_n = 0;
    kvg_size boxes_size = 0;
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_get_size(b->coarse_boxes, &boxes_size));
    kvg_u32 * const boxes = boxes_size > 0 ? read_back(b->coarse_boxes, boxes_size) : KVG_NULL;
    // each draw's strips (they are in draw order)
    kvg_u32 * const firsts = calloc((size_t)info.draws_n + 1u, sizeof(kvg_u32));
    for (kvg_u32 s = 0, d = 0; d <= info.draws_n; d++)
    {
        while (s < bump.strips && strips[s].coverage_index < d) s++;
        firsts[d] = s;
    }
    const atlas_copy atlas = get_atlas();
    for (kvg_u32 d = 0; d < info.draws_n; d++)
    {
        const kvg__paint paint = paints[d];
        const unsigned kind = paint.t0.x & KVG__PAINT_KIND_MASK;
        // the atlases' draws aren't on the backing texture
        if ((draw_tags[d] & kvg__draw_tag_target_bits) != 0u) continue;
        const float * const mask = masks_n > 0 && mask_depths[masks_n - 1] == depth ? masks[masks_n - 1] : NULL;
        if (kind == KVG__PAINT_BEGIN_LAYER && (paint.t0.x & KVG__PAINT_LAYER_MASK) != 0u)
        {
            TEST_ASSERT_TRUE(masks_n < 64);
            float * const m = calloc(pixels_n, sizeof(float));
            clip_cover(strips, firsts, alphas, d, m);
            for (size_t i = 0; mask != NULL && i < pixels_n; i++) m[i] *= mask[i];
            masks[masks_n] = m;
            mask_depths[masks_n++] = depth;
            continue;
        }
        if (kind == KVG__PAINT_END_LAYER && (paint.t0.x & KVG__PAINT_LAYER_MASK) != 0u)
        {
            TEST_ASSERT_TRUE(masks_n > 0);
            free(masks[--masks_n]);
            continue;
        }
        if (kind == KVG__PAINT_BEGIN_LAYER)
        {
            TEST_ASSERT_TRUE(depth < 64);
            stack[depth++] = pixels;
            pixels = calloc(pixels_n * 4, sizeof(float));
            continue;
        }
        if (kind == KVG__PAINT_END_LAYER)
        {
            TEST_ASSERT_TRUE(depth > 0);
            const kvg_u32 begin = paint.t0.y;
            const kvg_u32 * const bounds = &boxes[coarse_index(begin) * KVG__COARSE_BOX_WORDS + KVG__COARSE_BOUNDS];
            const kvg_bool clip = (paint.t0.x & KVG__PAINT_LAYER_CLIP) != 0u;
            for (size_t i = 0; i < pixels_n; i++) cover[i] = 1.0f;
            if (clip) clip_cover(strips, firsts, alphas, begin, cover);
            const unsigned mix = (paint.t0.x & KVG__PAINT_MIX_MASK) >> KVG__PAINT_MIX_SHIFT;
            const unsigned compose = (paint.t0.x & KVG__PAINT_COMPOSE_MASK) >> KVG__PAINT_COMPOSE_SHIFT;
            const float opacity = koi_u32_as_f32(paint.t0.z);
            if ((paint.t0.x & KVG__PAINT_LAYER_FILTER) != 0u)
            {
                const koi_f32_4 fr = kvg__u32_4_as_f32_4(paint.t1);
                const koi_f32_4 fg = kvg__u32_4_as_f32_4(paint.t2);
                const koi_f32_4 fb = kvg__u32_4_as_f32_4(paint.t3);
                for (size_t i = 0; i < pixels_n; i++)
                {
                    float * const q = &pixels[i * 4];
                    const koi_f32_4 f = kvg__color_apply(koi_f32_4_make(q[0], q[1], q[2], q[3]), fr, fg, fb, koi_u32_as_f32(paint.t0.w));
                    q[0] = f.x, q[1] = f.y, q[2] = f.z, q[3] = f.w;
                }
            }
            float * const back = stack[--depth];
            // masked as what's around it is
            const float * const around = masks_n > 0 && mask_depths[masks_n - 1] == depth ? masks[masks_n - 1] : NULL;
            for (size_t i = 0; around != NULL && i < pixels_n; i++) cover[i] *= around[i];
            for (size_t i = 0; i < pixels_n; i++)
            {
                const kvg_u32 x = (kvg_u32)(i % target_w);
                const kvg_u32 y = (kvg_u32)(i / target_w);
                const kvg_bool inside = x >= bounds[0] && y >= bounds[1] && x < bounds[2] && y < bounds[3];
                const float k = inside ? cover[i] : 0.0f;
                if (k == 0.0f) continue;
                float * const q = &pixels[i * 4];
                float * const p = &back[i * 4];
                const koi_f32_4 under = koi_f32_4_make(p[0], p[1], p[2], p[3]);
                koi_f32_4 out = kvg__blend(under, koi_f32_4_make(q[0] * opacity, q[1] * opacity, q[2] * opacity, q[3] * opacity), mix, compose, api->luma);
                if (unorm) out = koi_f32_4_make(fminf(out.x, 1.0f), fminf(out.y, 1.0f), fminf(out.z, 1.0f), fminf(out.w, 1.0f));
                out = kvg__f32_4_mix(under, out, k);
                p[0] = out.x, p[1] = out.y, p[2] = out.z, p[3] = out.w;
            }
            free(pixels);
            pixels = back;
            continue;
        }
        if (firsts[d] == firsts[d + 1u]) continue;
        TEST_ASSERT_TRUE(d < colors_n);
        const kvg_bool painted = (draw_tags[d] & kvg__draw_tag_kind_mask) != kvg__draw_tag_solid;
        const unsigned mix = (paint.t0.x & KVG__PAINT_MIX_MASK) >> KVG__PAINT_MIX_SHIFT;
        set_atlas(sources[d].texels != KVG_NULL ? sources[d] : atlas);
        for (kvg_u32 s = firsts[d]; s < firsts[d + 1u]; s++)
        {
            const kvg__strip strip = strips[s];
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
                    const float * color = colors[d];
                    if (painted)
                    {
                        const koi_f32_4 x0 = kvg__u32_4_as_f32_4(paint.t2);
                        const koi_f32_4 x1 = kvg__u32_4_as_f32_4(paint.t3);
                        const koi_f32_2 g = kvg__paint_point(paint.t0.x, x0, x1, px, py);
                        const koi_f32_4 c = kvg__cpu_paint_eval(&host, paint.t0.x, d, g);
                        color_painted[0] = c.x, color_painted[1] = c.y, color_painted[2] = c.z, color_painted[3] = c.w;
                        color = color_painted;
                    }
                    float a = i < dense ? (float)((alphas[strip.alpha + i] >> (8u * r)) & 0xffu) / 255.0f : 1.0f;
                    if (rect) a = kvg__cpu_analytic_coverage(&host, strip.alpha, koi_f32_2_make(px, py));
                    if (mask != NULL) a *= mask[(size_t)(y + r) * target_w + x + i];
                    float * const p = &pixels[((size_t)(y + r) * target_w + x + i) * 4];
                    const koi_f32_4 out = kvg__fine_blend(
                        koi_f32_4_make(color[0], color[1], color[2], color[3]), a,
                        koi_f32_4_make(p[0], p[1], p[2], p[3]), mix, unorm ? 1u : 0u, api->luma
                    );
                    p[0] = out.x, p[1] = out.y, p[2] = out.z, p[3] = out.w;
                }
            }
        }
    }
    TEST_ASSERT_EQUAL_INT(0, depth);
    TEST_ASSERT_EQUAL_INT(0, masks_n);
    free(cover);
    free(boxes);
    free(firsts);
    set_atlas(atlas);
    host.ramp = NULL;
    host.coverage = NULL;
    host.paints = NULL;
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
    // (an sRGB step near white is about 2.3 linear 8-bit steps)
    const float tolerance = api->options.target_format == kvg_target_format_rgba8_srgb ? 6.0f / 255.0f :
        api->options.target_format == kvg_target_format_rgba8 ? 2.5f / 255.0f : 1.5f / 255.0f;
    kvg_u32 wrong = 0;
    for (size_t i = 0; i < (size_t)target_w * target_h * 4; i++)
    {
        if (fabsf(actual[i] - expected[i]) <= tolerance) continue;
        if (wrong < 8)
        {
            printf("%s: pixel %zu, %zu channel %zu: %f, expected %f\n",
                backend_name, (i / 4) % target_w, (i / 4) / target_w, i % 4, actual[i], expected[i]);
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
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, read_bump().failed, backend_name);
    return check_target(bump);
}

static void check_pixel(const float * const pixels, const int x, const int y, const float r, const float g, const float b, const float a)
{
    const float * const p = &pixels[((size_t)y * target_w + x) * 4];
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
    sources[colors_n] = (atlas_copy){0};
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

// a draw with no color of its own (a layer's begin or end, a clip)
static void skip_draw(void)
{
    TEST_ASSERT_TRUE(colors_n < MAX_DRAWS);
    sources[colors_n] = (atlas_copy){0};
    colors_n++;
}

static void circle_commands(const float cx, const float cy, const float r)
{
    const float k = KAPPA * r;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(cx + r, cy));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_cubic_to(cx + r, cy + k, cx + k, cy + r, cx, cy + r));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_cubic_to(cx - k, cy + r, cx - r, cy + k, cx - r, cy));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_cubic_to(cx - r, cy - k, cx - k, cy - r, cx, cy - r));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_cubic_to(cx + k, cy - r, cx + r, cy - k, cx + r, cy));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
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
    check_pixel(pixels, 60, 60, target_is_8bit() ? 1.0f : 2.0f, 0.5f, 0.25f, 1.0f);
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
    for (size_t i = 0; i < (size_t)target_w * target_h * 4; i++) TEST_ASSERT_EQUAL_FLOAT(0.0f, pixels[i]);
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

static void record_painted(void);
static void no_stroke(void);
static float * read_atlas(void);

// the sRGB 8-bit target: blending linear, stored encoded; an sRGB image
void test_rgba8_srgb_target(void)
{
    release_api();
    init_api(kvg_target_format_rgba8_srgb);
    fill_with(rgba(1, 0.5f, 0, 1));
    record_color(rgba(1, 0.5f, 0, 1));
    circle(160.0f, 100.0f, 60.0f);
    fill_with(rgba(0, 0, 1, 0.5f));
    record_color(rgba(0, 0, 1, 0.5f));
    rect_path(100.0f, 80.0f, 300.0f, 120.0f);

    kvg_u32 id;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_image(4, 4, &id));
    kvg_u8 png[4 * 4 * 4];
    for (int i = 0; i < 16; i++)
    {
        png[i * 4] = (kvg_u8)(i * 16);
        png[i * 4 + 1] = 188;
        png[i * 4 + 2] = (kvg_u8)(255 - i * 16);
        png[i * 4 + 3] = (kvg_u8)(i < 8 ? 255 : 128);
    }
    TEST_ASSERT_EQUAL(kvg_ok, kvg_upload_image(id, kvg_pixel_format_rgba8_srgb, png));
    kvg_transform place = KVG_IDENTITY;
    kvg_transform_init_translate(&place, 20.0f, 140.0f);
    kvg_transform_scale(&place, 10.0f, 10.0f);
    no_stroke();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_image(&(kvg_image){ .transform = &place, .quality = kvg_quality_low, .image_id = id }));
    record_painted();
    rect_path(20.0f, 140.0f, 60.0f, 180.0f);

    float * const atlas = read_atlas();
    float * const pixels = draw_and_check();
    set_atlas((atlas_copy){0});
    free(atlas);
    // 0.5 stored encoded (188), read back within an encoded step
    check_pixel(pixels, 160, 60, 1, 0.5f, 0, 1);
    // the image's 188 green: sRGB 188 is 0.503 linear
    const float * const g = &pixels[((size_t)145 * target_w + 25) * 4];
    TEST_ASSERT_FLOAT_WITHIN(4e-3f, powf((188.0f / 255.0f + 0.055f) / 1.055f, 2.4f), g[1]);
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

// the default cache: 256 gradients of three stops (1024-texel ramps) in a frame
static void test_gradient_default_capacity(void)
{
    release_api();
    kvg_options options = options_for(default_format);
    options.gradients_capacity = 0, options.gradient_color_stops_capacity = 0, options.gradient_colors_capacity = 0;
    kvg_size required_size = 0;
    TEST_ASSERT_EQUAL(kvg_alloc, kvg_api_init(&api, &options, 0, KVG_NULL, &required_size));
    api_buffer = malloc(required_size);
    TEST_ASSERT_NOT_NULL(api_buffer);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_api_init(&api, &options, required_size, api_buffer, &required_size));
    kvg_set_api(api);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    for (int i = 0; i < 256; i++)
    {
        kvg_color_stop stops[3] = { { 0.0f, rgba((float)i / 255.0f, 0, 0, 1) }, { 0.5f, rgba(0, 1, 0, 1) }, { 1.0f, rgba(0, 0, 1, 1) } };
        const kvg_linear_gradient g = { .stops = { .len = 3, .stops = stops }, .line = { .p0 = { 0.0f, 0.0f }, .p1 = { 10.0f, 0.0f } } };
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_linear_gradient(&g));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect((float)(i % 16) * 4.0f, (float)(i / 16) * 4.0f, 4.0f, 4.0f));
    }
    TEST_ASSERT_EQUAL_UINT32(256u, (unsigned)api->gradients.len);
    TEST_ASSERT_EQUAL_UINT32(256u * 1024u * 8u, (unsigned)api->gradients.colors.len);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

// a gradient dragged (new stops every frame) for many more frames than the
// cache holds ramps (8): each frame's ramps kept, the last frame's unused
// ones evicted as the next begins; one drawn every frame kept where it is;
// a frame drawing none leaves none
static void test_gradient_ramps_evicted(void)
{
    kvg_color_stop held[2], moving[2];
    const kvg_stops still = two_stops(held, rgba(1, 0, 0, 1), rgba(0, 0, 1, 1));
    kvg_u32 still_at = 0xffffffffu;
    for (int frame = 0; frame < 200; frame++)
    {
        const kvg_linear_gradient a = { .stops = still, .line = { .p0 = { 0.0f, 0.0f }, .p1 = { 10.0f, 0.0f } } };
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_linear_gradient(&a));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(0.0f, 0.0f, 10.0f, 10.0f));
        const kvg_linear_gradient b = { .stops = two_stops(moving, rgba((float)frame / 200.0f, 1, 0, 1), rgba(0, 0, 0, 1)),
            .line = { .p0 = { 0.0f, 0.0f }, .p1 = { 10.0f, 0.0f } } };
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_linear_gradient(&b));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(10.0f, 0.0f, 10.0f, 10.0f));
        TEST_ASSERT_LESS_OR_EQUAL(3u, (unsigned)api->gradients.len);
        const kvg_u32 * const at = kvg__gradient_cache_map_get(&api->gradients.map, still);
        TEST_ASSERT_NOT_NULL(at);
        if (frame > 1) TEST_ASSERT_EQUAL_UINT32(still_at, *at);
        still_at = *at;
        TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    }
    TEST_ASSERT_EQUAL_UINT32(2u, (unsigned)api->gradients.len);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    TEST_ASSERT_EQUAL_UINT32(0u, (unsigned)api->gradients.len);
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
    const float * const repeat = &pixels[((size_t)45 * target_w + 61) * 4];
    const float * const reflect = &pixels[((size_t)75 * target_w + 61) * 4];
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
    if (target_is_8bit())
    {
        kvg_u8 * const raw = malloc(n);
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(api->device.atlas, 0, 0, raw, 0));
        for (kvg_size i = 0; i < n; i++) texels[i] = byte_value(raw[i], i);
        free(raw);
    }
    else
    {
        kvg_u16 * const raw = malloc(n * sizeof(kvg_u16));
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(api->device.atlas, 0, 0, raw, 0));
        for (kvg_size i = 0; i < n; i++) texels[i] = half_to_float(raw[i]);
        free(raw);
    }
    set_atlas((atlas_copy){
        .texels = texels,
        .width = api->options.atlas_dimensions.x,
        .height = api->options.atlas_dimensions.y,
    });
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
    set_atlas((atlas_copy){0});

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
    const float * const texels, atlas_copy * const copy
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
    *copy = (atlas_copy){ .texels = texels, .width = width, .height = height };
    return texture;
}

static void fill_texture(const kvg_texture * const texture, const atlas_copy source)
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
    // 2x2, HDR
    const float b_texels[2 * 2 * 4] = { 3, 0.5f, 0, 1,  0, 2, 0.25f, 1,  0.5f, 0, 0.5f, 0.5f,  1, 1, 1, 1 };

    atlas_copy a_copy, b_copy;
    koi_texture * const a = external_texture(KOI_FORMAT_RGBA8_UNORM, 4, 3, a_texels, &a_copy);
    koi_texture * const b = external_texture(KOI_FORMAT_RGBA16_FLOAT, 2, 2, b_texels, &b_copy);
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
    set_atlas((atlas_copy){0});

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
    const atlas_copy copy = { .texels = texels, .width = 2, .height = 2 };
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
// Shapes centered at the pen (reverse ones cut holes under nonzero) and
// SVG arcs (a half disc over the chord, and radii too small scaled up).
void test_shape_helpers(void)
{
    no_stroke();
    fill_with(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    record_color(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(60.0f, 60.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_circle(40.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_circle_reverse(20.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());

    fill_with(rgba(0.0f, 1.0f, 0.0f, 1.0f));
    record_color(rgba(0.0f, 1.0f, 0.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(170.0f, 60.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rectangle(80.0f, 60.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_square_reverse(20.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());

    fill_with(rgba(0.0f, 0.0f, 1.0f, 1.0f));
    record_color(rgba(0.0f, 0.0f, 1.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(265.0f, 60.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_ellipse(40.0f, 20.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());

    fill_with(rgba(1.0f, 1.0f, 0.0f, 1.0f));
    record_color(rgba(1.0f, 1.0f, 0.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(20.0f, 160.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_arc_to(100.0f, 160.0f, 40.0f, 40.0f, 0.0f, kvg_false, kvg_true));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(120.0f, 140.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_arc_to(200.0f, 140.0f, 1.0f, 1.0f, 0.0f, kvg_false, kvg_false));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());

    float * const pixels = draw_and_check();
    check_pixel(pixels, 60, 60, 0.0f, 0.0f, 0.0f, 0.0f);     // the circle's hole
    check_pixel(pixels, 90, 60, 1.0f, 0.0f, 0.0f, 1.0f);     // its ring
    check_pixel(pixels, 60, 28, 1.0f, 0.0f, 0.0f, 1.0f);
    check_pixel(pixels, 103, 60, 0.0f, 0.0f, 0.0f, 0.0f);    // past the edge
    check_pixel(pixels, 170, 60, 0.0f, 0.0f, 0.0f, 0.0f);    // the square's hole
    check_pixel(pixels, 140, 60, 0.0f, 1.0f, 0.0f, 1.0f);
    check_pixel(pixels, 170, 35, 0.0f, 1.0f, 0.0f, 1.0f);
    check_pixel(pixels, 265, 60, 0.0f, 0.0f, 1.0f, 1.0f);    // the ellipse
    check_pixel(pixels, 300, 60, 0.0f, 0.0f, 1.0f, 1.0f);
    check_pixel(pixels, 265, 85, 0.0f, 0.0f, 0.0f, 0.0f);
    check_pixel(pixels, 60, 135, 1.0f, 1.0f, 0.0f, 1.0f);    // sweep: over the chord
    check_pixel(pixels, 60, 170, 0.0f, 0.0f, 0.0f, 0.0f);
    check_pixel(pixels, 160, 165, 1.0f, 1.0f, 0.0f, 1.0f);   // no sweep, radii scaled: under it
    check_pixel(pixels, 160, 130, 0.0f, 0.0f, 0.0f, 0.0f);
    free(pixels);
}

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
        .radii = { 10.0f, 10.0f, 10.0f, 10.0f },
        .stddev = 4.0f,
    };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_blur(&plain));

    fill_with(rgba(0.0f, 0.5f, 1.0f, 1.0f));
    record_color(rgba(0.0f, 0.5f, 1.0f, 1.0f));
    const kvg_blur ring = {
        .rect = { { 130.0f, 20.0f }, { 230.0f, 100.0f } },
        .radii = { 16.0f, 16.0f, 16.0f, 16.0f },
        .stddev = 3.0f,
        .border = kvg_true,
        .inner_rect = { { 145.0f, 35.0f }, { 215.0f, 85.0f } },
        .inner_radii = { 8.0f, 8.0f, 8.0f, 8.0f },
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
        .radii = { 6.0f, 6.0f, 6.0f, 6.0f },
        .stddev = 5.0f,
    };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_blur(&turned));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());

    fill_with(rgba(0.0f, 0.0f, 0.0f, 0.5f));
    record_color(rgba(0.0f, 0.0f, 0.0f, 0.5f));
    const kvg_blur inverted = {
        .rect = { { 40.0f, 110.0f }, { 160.0f, 190.0f } },
        .radii = { 20.0f, 20.0f, 20.0f, 20.0f },
        .stddev = 6.0f,
        .invert = kvg_true,
    };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_blur(&inverted));

    float * const pixels = draw_and_check();
    TEST_ASSERT_EQUAL_UINT32(4, rect_strips());

    const float * const center = &pixels[((size_t)50 * target_w + 60) * 4];
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 1.0f, center[3]);
    // the ring: covered on it, open inside the inner rect (where only the
    // inverted blur's shade, drawn last, is)
    check_pixel(pixels, 137, 60, 0.0f, 0.25f, 0.5f, 1.0f);
    check_pixel(pixels, 180, 60, 0.0f, 0.0f, 0.0f, 0.5f);
    // inverted: the half-transparent shade outside, none in the middle
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.5f, pixels[((size_t)195 * target_w + 10) * 4 + 3]);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, pixels[((size_t)150 * target_w + 100) * 4 + 3]);
    free(pixels);
}

// A sharp blur with its own radius a corner: square at the top left and
// bottom right, round at the others; and a ring with its own inner radii.
void test_blur_corners(void)
{
    fill_with(rgba(1.0f, 1.0f, 1.0f, 1.0f));
    record_color(rgba(1.0f, 1.0f, 1.0f, 1.0f));
    const kvg_blur corners = {
        .rect = { { 20.0f, 20.0f }, { 120.0f, 100.0f } },
        .radii = { 0.0f, 30.0f, 0.0f, 30.0f },
        .stddev = 0.5f,
    };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_blur(&corners));
    record_color(rgba(1.0f, 1.0f, 1.0f, 1.0f));
    const kvg_blur ring = {
        .rect = { { 140.0f, 20.0f }, { 240.0f, 100.0f } },
        .radii = { 30.0f, 0.0f, 30.0f, 0.0f },
        .stddev = 0.5f,
        .border = kvg_true,
        .inner_rect = { { 150.0f, 30.0f }, { 230.0f, 90.0f } },
        .inner_radii = { 20.0f, 0.0f, 20.0f, 0.0f },
    };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_blur(&ring));

    float * const pixels = draw_and_check();
    const float tl = pixels[((size_t)21 * target_w + 21) * 4 + 3];
    const float tr = pixels[((size_t)21 * target_w + 118) * 4 + 3];
    const float br = pixels[((size_t)98 * target_w + 118) * 4 + 3];
    const float bl = pixels[((size_t)98 * target_w + 21) * 4 + 3];
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 1.0f, tl);
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 0.0f, tr);
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 1.0f, br);
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 0.0f, bl);
    // straight edges between corners of different radii: whole
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 1.0f, pixels[((size_t)21 * target_w + 70) * 4 + 3]);
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 1.0f, pixels[((size_t)60 * target_w + 118) * 4 + 3]);
    // the ring: open at its round corners, covered at its square ones, and
    // open inside
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 0.0f, pixels[((size_t)21 * target_w + 141) * 4 + 3]);
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 1.0f, pixels[((size_t)21 * target_w + 238) * 4 + 3]);
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 0.0f, pixels[((size_t)60 * target_w + 190) * 4 + 3]);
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
    host.masks = texels;
    host.mask_width = api->options.mask_atlas_dimensions.x;
    host.mask_height = api->options.mask_atlas_dimensions.y;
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
    host.masks = NULL;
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

// Upright masks with the same paint share a draw (a run of up to 64): a run
// splits past 64, ends at another draw, and its instances are clipped one
// by one (some wholly outside)
void test_mask_runs(void)
{
    kvg_u32 id;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_mask(4, 4, &id));
    kvg_u8 coverage[16];
    for (int i = 0; i < 16; i++) coverage[i] = (kvg_u8)(i * 17);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_upload_mask(id, coverage));
    no_stroke();
    const kvg_color red = rgba(1.0f, 0.0f, 0.0f, 0.8f);
    const kvg_color blue = rgba(0.0f, 0.0f, 1.0f, 1.0f);
    const kvg_color green = rgba(0.0f, 0.8f, 0.2f, 0.9f);
    const kvg_size draws = api->encoder.draw_tags.len;

    // 70: two runs
    fill_with(red);
    record_color(red);
    record_color(red);
    for (int i = 0; i < 70; i++)
    {
        kvg_transform place;
        kvg_transform_init_translate(&place, 4.0f + (float)(i % 14) * 13.0f, 4.0f + (float)(i / 14) * 13.0f + 0.25f * (float)(i % 3));
        // (14 pixels wide, 13 apart: each overlaps the next)
        kvg_transform_scale(&place, 3.5f, 2.5f);
        const kvg_mask mask = { .transform = &place, .mask_id = id, .quality = kvg_quality_medium };
        TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_mask(&mask));
    }
    TEST_ASSERT_EQUAL_UINT32(draws + 2u, api->encoder.draw_tags.len);

    // a path between: the masks after it are a run of their own
    fill_with(blue);
    record_color(blue);
    rect_path(20.0f, 20.0f, 60.0f, 40.0f);
    fill_with(red);
    record_color(red);
    for (int i = 0; i < 3; i++)
    {
        kvg_transform place;
        kvg_transform_init_translate(&place, 30.0f + 9.0f * (float)i, 25.0f);
        kvg_transform_scale(&place, 2.0f, 2.0f);
        const kvg_mask mask = { .transform = &place, .mask_id = id, .quality = kvg_quality_low };
        TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_mask(&mask));
    }
    TEST_ASSERT_EQUAL_UINT32(draws + 4u, api->encoder.draw_tags.len);

    // in a clip: across its edges, and past it
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clip_rect(200.0f, 40.0f, 70.0f, 50.0f));
    skip_draw();
    fill_with(green);
    record_color(green);
    for (int i = 0; i < 24; i++)
    {
        kvg_transform place;
        kvg_transform_init_translate(&place, 180.0f + (float)(i % 6) * 19.0f, 30.0f + (float)(i / 6) * 19.0f);
        kvg_transform_scale(&place, 4.0f, 4.0f);
        const kvg_mask mask = { .transform = &place, .mask_id = id, .quality = kvg_quality_high };
        TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_mask(&mask));
    }
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_clip());
    skip_draw();
    TEST_ASSERT_EQUAL_UINT32(draws + 7u, api->encoder.draw_tags.len);

    float * const masks = read_masks();
    float * const pixels = draw_and_check();
    host.masks = NULL;
    free(pixels);
    free(masks);
}

static void wind_square(windz_api * const sapi, const float x0, const float y0, const float x1, const float y1)
{
    TEST_ASSERT_EQUAL(windz_ok, windz_move_to(sapi, x0, y0));
    TEST_ASSERT_EQUAL(windz_ok, windz_line_to(sapi, x1, y0));
    TEST_ASSERT_EQUAL(windz_ok, windz_line_to(sapi, x1, y1));
    TEST_ASSERT_EQUAL(windz_ok, windz_line_to(sapi, x0, y1));
    TEST_ASSERT_EQUAL(windz_ok, windz_close(sapi));
}

// the reference reads the bundle's curves and rows
static void read_winds(void)
{
    windz_size curves_len, curves_capacity, rows_len, rows_capacity;
    const windz_piece * const curves = windz_bundle_get_curves(kvg_get_wind_bundle(), &curves_len, &curves_capacity);
    const windz_u32 * const rows = windz_bundle_get_rows(kvg_get_wind_bundle(), &rows_len, &rows_capacity);
    host.wind_points = &curves->p0.x;
    host.wind_rows = rows;
}

// Wind shapes: a lens of quadratics, a circle of cubics, a square with a
// hole wound the other way (open under nonzero) and one wound the same way
// under even-odd, transformed and between paths.
void test_winds(void)
{
    windz_api * sapi = KVG_NULL;
    TEST_ASSERT_EQUAL(windz_ok, windz_api_init_alloc(&sapi, KVG_NULL, &mems_system_allocator));
    kvg_u64 lens, circle_id, opposite, same;
    TEST_ASSERT_EQUAL(windz_ok, windz_begin(sapi, kvg_get_wind_bundle()));
    TEST_ASSERT_EQUAL(windz_ok, windz_begin_shape(sapi));
    TEST_ASSERT_EQUAL(windz_ok, windz_move_to(sapi, -10.0f, 0.0f));
    TEST_ASSERT_EQUAL(windz_ok, windz_quad_to(sapi, 0.0f, -10.0f, 10.0f, 0.0f));
    TEST_ASSERT_EQUAL(windz_ok, windz_quad_to(sapi, 0.0f, 10.0f, -10.0f, 0.0f));
    TEST_ASSERT_EQUAL(windz_ok, windz_close(sapi));
    TEST_ASSERT_EQUAL(windz_ok, windz_end_shape(sapi, &lens));
    TEST_ASSERT_EQUAL(windz_ok, windz_begin_shape(sapi));
    const float k = 0.5522847498f * 10.0f;
    TEST_ASSERT_EQUAL(windz_ok, windz_move_to(sapi, 10.0f, 0.0f));
    TEST_ASSERT_EQUAL(windz_ok, windz_cubic_to(sapi, 10.0f, k, k, 10.0f, 0.0f, 10.0f));
    TEST_ASSERT_EQUAL(windz_ok, windz_cubic_to(sapi, -k, 10.0f, -10.0f, k, -10.0f, 0.0f));
    TEST_ASSERT_EQUAL(windz_ok, windz_cubic_to(sapi, -10.0f, -k, -k, -10.0f, 0.0f, -10.0f));
    TEST_ASSERT_EQUAL(windz_ok, windz_cubic_to(sapi, k, -10.0f, 10.0f, -k, 10.0f, 0.0f));
    TEST_ASSERT_EQUAL(windz_ok, windz_close(sapi));
    TEST_ASSERT_EQUAL(windz_ok, windz_end_shape(sapi, &circle_id));
    TEST_ASSERT_EQUAL(windz_ok, windz_begin_shape(sapi));
    wind_square(sapi, 0.0f, 0.0f, 30.0f, 30.0f);
    wind_square(sapi, 10.0f, 20.0f, 20.0f, 10.0f);
    TEST_ASSERT_EQUAL(windz_ok, windz_end_shape(sapi, &opposite));
    TEST_ASSERT_EQUAL(windz_ok, windz_begin_shape(sapi));
    wind_square(sapi, 0.0f, 0.0f, 30.0f, 30.0f);
    wind_square(sapi, 10.0f, 10.0f, 20.0f, 20.0f);
    TEST_ASSERT_EQUAL(windz_ok, windz_end_shape(sapi, &same));
    TEST_ASSERT_EQUAL(windz_ok, windz_end(sapi));
    no_stroke();

    fill_with(rgba(0.2f, 0.2f, 0.2f, 1.0f));
    record_color(rgba(0.2f, 0.2f, 0.2f, 1.0f));
    rect_path(0.0f, 0.0f, 300.0f, 20.0f);

    kvg_transform big = KVG_IDENTITY;
    kvg_transform_scale(&big, 3.0f, 3.0f);
    fill_with(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    record_color(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_wind(&(kvg_wind){ .transform = &big, .x = 15.0f, .y = 10.0f, .id = lens }));

    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(120.0f, 40.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_rotate(0.3f));
    fill_with(rgba(0.0f, 0.8f, 0.2f, 0.75f));
    record_color(rgba(0.0f, 0.8f, 0.2f, 0.75f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_wind(&(kvg_wind){ .transform = &big, .id = circle_id }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());

    kvg_transform twice = KVG_IDENTITY;
    kvg_transform_scale(&twice, 2.0f, 2.0f);
    fill_with(rgba(0.0f, 0.3f, 1.0f, 1.0f));
    record_color(rgba(0.0f, 0.3f, 1.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_wind(&(kvg_wind){ .transform = &twice, .x = 85.0f, .y = 40.0f, .id = opposite }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_even_odd));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(1.0f, 0.6f, 0.0f, 1.0f)));
    record_color(rgba(1.0f, 0.6f, 0.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_wind(&(kvg_wind){ .transform = &twice, .x = 125.0f, .y = 40.0f, .id = same }));

    read_winds();
    float * const pixels = draw_and_check();
    host.wind_points = NULL;
    host.wind_rows = NULL;
    TEST_ASSERT_EQUAL_UINT32(4, rect_strips());

    // the lens' middle, the squares' rims, and their holes
    check_pixel(pixels, 45, 30, 1.0f, 0.0f, 0.0f, 1.0f);
    check_pixel(pixels, 175, 85, 0.0f, 0.3f, 1.0f, 1.0f);
    check_pixel(pixels, 200, 110, 0.0f, 0.0f, 0.0f, 0.0f);
    check_pixel(pixels, 255, 85, 1.0f, 0.6f, 0.0f, 1.0f);
    check_pixel(pixels, 280, 110, 0.0f, 0.0f, 0.0f, 0.0f);
    free(pixels);
    windz_api_deinit_alloc(sapi, &mems_system_allocator);
}

// analytic entries take a location each but no alpha columns: a frame of
// only rects and blurs needs none
// a point's winding from a shape's outline (monotone pieces, a +x ray)
static int wind_winding(const windz_shape * const shape, const double px, const double py)
{
    windz_size len, capacity;
    const windz_piece * const pieces = windz_bundle_get_curves(kvg_get_wind_bundle(), &len, &capacity) + shape->curves_index;
    int w = 0;
    for (windz_u32 i = 0; i < shape->outline_len; i++)
    {
        const windz_piece * const p = pieces + i;
        const double y0 = p->p0.y, y1 = p->p1.y, y2 = p->p2.y;
        if (py < fmin(y0, y2) || py >= fmax(y0, y2)) continue;
        const double a = y0 - 2.0 * y1 + y2, b = 2.0 * (y1 - y0), c = y0 - py;
        double t;
        if (fabs(a) < 1e-12) t = -c / b;
        else
        {
            const double sq = sqrt(fmax(b * b - 4.0 * a * c, 0.0));
            t = (-b + sq) / (2.0 * a);
            if (t < 0.0 || t > 1.0) t = (-b - sq) / (2.0 * a);
        }
        const double mt = 1.0 - t;
        const double x = mt * mt * p->p0.x + 2.0 * mt * t * p->p1.x + t * t * p->p2.x;
        if (x > px) w += y2 > y0 ? 1 : -1;
    }
    return w;
}

// The harness' star (quadratics through its center), nonzero and even-odd,
// against a supersampled reference: no speckles at the arm tips, and off
// only where a pixel spans more than two winding levels (its crossings).
void test_wind_star(void)
{
    windz_api * sapi = KVG_NULL;
    TEST_ASSERT_EQUAL(windz_ok, windz_api_init_alloc(&sapi, KVG_NULL, &mems_system_allocator));
    kvg_u64 star = 0;
    TEST_ASSERT_EQUAL(windz_ok, windz_begin(sapi, kvg_get_wind_bundle()));
    TEST_ASSERT_EQUAL(windz_ok, windz_begin_shape(sapi));
    const float pi = 3.14159265f;
    for (int i = 0; i < 5; i++)
    {
        const float a = (float)(i * 2) * 2.0f * pi / 5.0f - pi / 2.0f;
        if (i == 0) TEST_ASSERT_EQUAL(windz_ok, windz_move_to(sapi, 50.0f * cosf(a), 50.0f * sinf(a)));
        else TEST_ASSERT_EQUAL(windz_ok, windz_quad_to(sapi, 0.0f, 0.0f, 50.0f * cosf(a), 50.0f * sinf(a)));
    }
    TEST_ASSERT_EQUAL(windz_ok, windz_close(sapi));
    TEST_ASSERT_EQUAL(windz_ok, windz_end_shape(sapi, &star));
    TEST_ASSERT_EQUAL(windz_ok, windz_end(sapi));
    no_stroke();

    const float scales[2] = { 0.95f, 1.3f };
    const float xs[2] = { 80.3f, 220.6f };
    const float y = 100.25f;
    for (int k = 0; k < 2; k++)
    {
        kvg_transform s = KVG_IDENTITY;
        kvg_transform_scale(&s, scales[k], scales[k]);
        fill_with(rgba(1.0f, 1.0f, 1.0f, 1.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(k == 0 ? kvg_fill_non_zero : kvg_fill_even_odd));
        record_color(rgba(1.0f, 1.0f, 1.0f, 1.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_wind(&(kvg_wind){ .transform = &s, .x = xs[k] / scales[k], .y = y / scales[k], .id = star }));
    }

    read_winds();
    float * const pixels = draw_and_check();
    host.wind_points = NULL;
    host.wind_rows = NULL;
    const windz_shape * const shape = windz_bundle_get_shape(kvg_get_wind_bundle(), star);
    TEST_ASSERT_NOT_NULL(shape);

    for (int k = 0; k < 2; k++)
    {
        const float scale = scales[k];
        kvg_u32 off = 0;
        float tip_error = 0.0f;
        for (int py = (int)(y - 52.0f * scale); py <= (int)(y + 52.0f * scale); py++)
        {
            for (int px = (int)(xs[k] - 52.0f * scale); px <= (int)(xs[k] + 52.0f * scale); px++)
            {
                int inside = 0;
                for (int j = 0; j < 16; j++)
                {
                    for (int i = 0; i < 16; i++)
                    {
                        const double lx = ((double)px + (i + 0.5) / 16.0 - xs[k]) / scale;
                        const double ly = ((double)py + (j + 0.5) / 16.0 - y) / scale;
                        const int w = wind_winding(shape, lx, ly);
                        inside += k == 0 ? w != 0 : (w & 1) != 0;
                    }
                }
                const float error = fabsf(pixels[((size_t)py * target_w + px) * 4 + 3] - (float)inside / 256.0f);
                if (error > 0.1f) off++;
                const float lx = ((float)px + 0.5f - xs[k]) / scale;
                const float ly = ((float)py + 0.5f - y) / scale;
                if (lx * lx + ly * ly > 44.0f * 44.0f) tip_error = fmaxf(tip_error, error);
            }
        }
        char message[96];
        snprintf(message, sizeof(message), "%s: star %d: %u pixels off, tips %f", backend_name, k, off, tip_error);
        TEST_ASSERT_TRUE_MESSAGE(off <= 6u, message);
        TEST_ASSERT_TRUE_MESSAGE(tip_error < 0.06f, message);
    }
    free(pixels);
    windz_api_deinit_alloc(sapi, &mems_system_allocator);
}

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
    const kvg_blur blur = { .rect = { { 100.0f, 50.0f }, { 200.0f, 150.0f } }, .radii = { 12.0f, 12.0f, 12.0f, 12.0f }, .stddev = 5.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_blur(&blur));

    float * const pixels = draw_and_check();
    const kvg__bump bump = read_bump();
    TEST_ASSERT_EQUAL_UINT32(0, bump.locations);
    TEST_ASSERT_EQUAL_UINT32(7, bump.strips);
    TEST_ASSERT_EQUAL_UINT32(7, rect_strips());
    free(pixels);
}

/************** the frame driver ****************/

static void check_rgba(const koi_f32_4 c, const float r, const float g, const float b, const float a)
{
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, r, c.x);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, g, c.y);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, b, c.z);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, a, c.w);
}

// kvg__blend's math by hand (host only)
void test_blend_functions(void)
{
    // the W3C Compositing spec's weights (kvg_luma_compositing)
    const koi_f32_4 w3c = koi_f32_4_make(0.3f, 0.59f, 0.11f, 0.0f);
    const koi_f32_4 cb = koi_f32_4_make(0.2f, 0.4f, 0.6f, 0.0f);
    const koi_f32_4 cs = koi_f32_4_make(0.9f, 0.1f, 0.5f, 0.0f);
    // hue: cs's saturation moved to cb's (0.4), then cb's luminosity (0.362)
    const koi_f32_4 hue = kvg__blend_mix(cb, cs, kvg_mix_hue, w3c);
    check_rgba(koi_f32_4_make(hue.x, hue.y, hue.z, 0.0f), 0.62f, 0.22f, 0.42f, 0.0f);
    const koi_f32_4 lum = kvg__blend_mix(cb, cs, kvg_mix_luminosity, w3c);
    check_rgba(koi_f32_4_make(lum.x, lum.y, lum.z, 0.0f), 0.222f, 0.422f, 0.622f, 0.0f);

    const koi_f32_4 red = koi_f32_4_make(1.0f, 0.0f, 0.0f, 0.0f);
    const koi_f32_4 green = koi_f32_4_make(0.0f, 1.0f, 0.0f, 0.0f);
    check_rgba(kvg__blend_compose(green, red, 0.5f, 0.8f, kvg_compose_src_in), 0.4f, 0.0f, 0.0f, 0.4f);
    check_rgba(kvg__blend_compose(green, red, 0.5f, 0.8f, kvg_compose_xor), 0.4f, 0.1f, 0.0f, 0.5f);
    check_rgba(kvg__blend_compose(green, red, 0.5f, 0.8f, kvg_compose_clear), 0.0f, 0.0f, 0.0f, 0.0f);

    // a mix over nothing is the source
    const koi_f32_4 src = koi_f32_4_make(0.3f, 0.0f, 0.0f, 0.5f);
    check_rgba(kvg__blend(koi_f32_4_make(0.0f, 0.0f, 0.0f, 0.0f), src, kvg_mix_multiply, kvg_compose_src_over, w3c), 0.3f, 0.0f, 0.0f, 0.5f);
    // multiply over opaque white is the source over it
    check_rgba(kvg__blend(koi_f32_4_make(1.0f, 1.0f, 1.0f, 1.0f), src, kvg_mix_multiply, kvg_compose_src_over, w3c), 0.8f, 0.5f, 0.5f, 1.0f);
}

// past white (HDR): continuous at 1, never darkening a bright backdrop
void test_blend_functions_hdr(void)
{
    const koi_f32_4 w709 = koi_f32_4_make(0.2126f, 0.7152f, 0.0722f, 0.0f);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 2.0f, kvg__blend_screen(2.0f, 0.5f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.75f, kvg__blend_screen(0.5f, 0.5f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.0f, kvg__blend_screen(1.0f, 1.0f));
    // dodge: up to the brighter of white and the backdrop
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 2.0f, kvg__blend_dodge(2.0f, 0.5f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.0f, kvg__blend_dodge(0.8f, 0.5f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 3.0f, kvg__blend_dodge(3.0f, 1.5f));
    // burn and soft light leave a backdrop past white
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 2.0f, kvg__blend_burn(2.0f, 0.3f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 2.0f, kvg__blend_soft_light(2.0f, 0.3f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, kvg__blend_soft_light(0.4f, 1.0f), kvg__blend_soft_light(0.4f, 3.0f));
    // hard light past white is the screen's brighter
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 2.0f, kvg__blend_hard_light(0.5f, 1.5f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.5f, kvg__blend_exclusion(2.0f, 0.5f));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.5f, kvg__blend_exclusion(0.5f, 0.5f));
    // luminosity: an HDR luma isn't clipped to white
    const koi_f32_4 lum = kvg__blend_mix(koi_f32_4_make(0.2f, 0.4f, 0.6f, 0.0f), koi_f32_4_make(3.0f, 3.0f, 3.0f, 0.0f), kvg_mix_luminosity, w709);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 3.0f, 0.2126f * lum.x + 0.7152f * lum.y + 0.0722f * lum.z);
    TEST_ASSERT_TRUE(fmaxf(lum.x, fmaxf(lum.y, lum.z)) <= 3.0f + 1e-5f);
    // and an SDR one is as before (clipped to white)
    const koi_f32_4 sdr = kvg__blend_mix(koi_f32_4_make(0.2f, 0.4f, 0.6f, 0.0f), koi_f32_4_make(0.9f, 0.9f, 0.9f, 0.0f), kvg_mix_luminosity, w709);
    TEST_ASSERT_TRUE(fmaxf(sdr.x, fmaxf(sdr.y, sdr.z)) <= 1.0f + 1e-6f);
}

// Every mix over an opaque backdrop and over a translucent one; the fast
// path leaves them out, coarse rendering mixes them. A few pixels check the
// separable modes by hand.
void test_mix_modes(void)
{
    no_stroke();
    const kvg_color under = rgba(0.5f, 0.25f, 1.0f, 1.0f);
    fill_with(under);
    record_color(under);
    rect_path(0.0f, 0.0f, 320.0f, 100.0f);
    const kvg_color thin = rgba(0.2f, 0.8f, 0.4f, 0.5f);
    fill_with(thin);
    record_color(thin);
    rect_path(0.0f, 100.0f, 320.0f, 200.0f);

    const kvg_color over = rgba(0.5f, 1.0f, 0.5f, 1.0f);
    for (int m = 0; m < 16; m++)
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_mix((kvg_mix)m));
        const kvg_color c = m % 2 == 0 ? over : rgba(0.9f, 0.3f, 0.1f, 0.6f);
        fill_with(c);
        record_color(c);
        circle(20.0f + (float)(m % 8) * 40.0f, m < 8 ? 50.0f : 150.0f, 14.0f);
    }
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_mix(kvg_mix_normal));
    float * const pixels = draw_and_check();
    // opaque (0.5, 1, 0.5) over opaque (0.5, 0.25, 1)
    check_pixel(pixels, 20, 50, 0.5f, 1.0f, 0.5f, 1.0f);
    check_pixel(pixels, 100, 50, 0.75f, 1.0f, 1.0f, 1.0f); // screen
    check_pixel(pixels, 180, 50, 0.5f, 0.25f, 0.5f, 1.0f); // darken
    check_pixel(pixels, 260, 50, 1.0f, 1.0f, 1.0f, 1.0f);  // color dodge
    free(pixels);
}

// Layers: group opacity (the overlap blends once), a mix, and nesting past
// the blend stack's registers. The fast path leaves layers out (their
// contents draw as they are).
void test_layers(void)
{
    no_stroke();
    const kvg_color under = rgba(0.2f, 0.4f, 0.8f, 1.0f);
    fill_with(under);
    record_color(under);
    rect_path(0.0f, 0.0f, 320.0f, 200.0f);

    const kvg_color red = rgba(1.0f, 0.0f, 0.0f, 1.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    skip_draw();
    fill_with(red);
    record_color(red);
    circle(40.0f, 50.0f, 25.0f);
    record_color(red);
    circle(60.0f, 50.0f, 25.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_opacity(0.5f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    skip_draw();

    const kvg_color green = rgba(0.5f, 1.0f, 0.5f, 1.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    skip_draw();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_mix(kvg_mix_multiply));
    fill_with(green);
    record_color(green);
    circle(150.0f, 50.0f, 25.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    skip_draw();

    for (int k = 0; k < 6; k++)
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
        skip_draw();
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_opacity(0.9f));
        const kvg_color c = rgba((float)k / 5.0f, 0.5f, 1.0f - (float)k / 5.0f, 0.5f);
        fill_with(c);
        record_color(c);
        rect_path(220.0f + (float)k * 8.0f, 80.0f, 300.0f, 160.0f - (float)k * 8.0f);
    }
    for (int k = 0; k < 6; k++)
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
        skip_draw();
    }

    float * const pixels = draw_and_check();
    {
        check_pixel(pixels, 50, 50, 0.6f, 0.2f, 0.4f, 1.0f);  // half red, once
        check_pixel(pixels, 150, 50, 0.1f, 0.4f, 0.4f, 1.0f); // multiply
    }
    free(pixels);
}

// A destructive compose at the top level reaches the whole viewport: dst-in
// keeps what is under the layer's content and clears the rest.
void test_destructive_layer(void)
{
    no_stroke();
    const kvg_color under = rgba(0.2f, 0.4f, 0.8f, 1.0f);
    fill_with(under);
    record_color(under);
    rect_path(0.0f, 0.0f, 320.0f, 200.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    skip_draw();
    const kvg_color red = rgba(1.0f, 0.0f, 0.0f, 1.0f);
    fill_with(red);
    record_color(red);
    circle(160.0f, 100.0f, 40.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_compose(kvg_compose_dst_in));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    skip_draw();

    float * const pixels = draw_and_check();
    {
        check_pixel(pixels, 160, 100, 0.2f, 0.4f, 0.8f, 1.0f);
        check_pixel(pixels, 10, 10, 0.0f, 0.0f, 0.0f, 0.0f);
        check_pixel(pixels, 310, 190, 0.0f, 0.0f, 0.0f, 0.0f);
    }
    free(pixels);
}

// Clips: a path, a rect nested in it (their intersection), an empty clip
// (hides everything), a blur, and a destructive layer inside a clip (only
// the clip's region changes).
void test_clips(void)
{
    no_stroke();
    const kvg_color under = rgba(0.2f, 0.4f, 0.8f, 1.0f);
    fill_with(under);
    record_color(under);
    rect_path(0.0f, 0.0f, 320.0f, 200.0f);

    const kvg_color red = rgba(1.0f, 0.0f, 0.0f, 1.0f);
    const kvg_color green = rgba(0.0f, 1.0f, 0.0f, 1.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_clip());
    circle_commands(60.0f, 60.0f, 40.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_clip());
    skip_draw();
    fill_with(red);
    record_color(red);
    rect_path(0.0f, 0.0f, 320.0f, 200.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clip_rect(60.0f, 0.0f, 100.0f, 200.0f));
    skip_draw();
    fill_with(green);
    record_color(green);
    rect_path(0.0f, 0.0f, 320.0f, 200.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_clip());
    skip_draw();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_clip());
    skip_draw();

    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_clip());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_clip());
    skip_draw();
    fill_with(red);
    record_color(red);
    rect_path(0.0f, 0.0f, 320.0f, 200.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_clip());
    skip_draw();

    const kvg_blur blur = { .rect = { { 200.0f, 20.0f }, { 280.0f, 80.0f } }, .radii = { 6.0f, 6.0f, 6.0f, 6.0f }, .stddev = 4.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clip_blur(&blur));
    skip_draw();
    fill_with(green);
    record_color(green);
    rect_path(180.0f, 0.0f, 320.0f, 100.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_clip());
    skip_draw();

    TEST_ASSERT_EQUAL(kvg_ok, kvg_clip_rect(200.0f, 120.0f, 80.0f, 60.0f));
    skip_draw();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    skip_draw();
    fill_with(red);
    record_color(red);
    circle(240.0f, 150.0f, 20.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_compose(kvg_compose_src));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    skip_draw();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_clip());
    skip_draw();

    float * const pixels = draw_and_check();
    {
        check_pixel(pixels, 40, 60, 1.0f, 0.0f, 0.0f, 1.0f);   // circle, left of the rect clip
        check_pixel(pixels, 80, 60, 0.0f, 1.0f, 0.0f, 1.0f);   // circle and rect
        check_pixel(pixels, 140, 60, 0.2f, 0.4f, 0.8f, 1.0f);  // outside the circle
        check_pixel(pixels, 60, 150, 0.2f, 0.4f, 0.8f, 1.0f);  // the empty clip hid its rect
        check_pixel(pixels, 240, 50, 0.0f, 1.0f, 0.0f, 1.0f);  // inside the blur
        check_pixel(pixels, 190, 90, 0.2f, 0.4f, 0.8f, 1.0f);  // well outside it
        check_pixel(pixels, 240, 150, 1.0f, 0.0f, 0.0f, 1.0f); // the src layer's circle
        check_pixel(pixels, 205, 125, 0.0f, 0.0f, 0.0f, 0.0f); // src replaces the target in the clip (a canvas's clips are state)
        check_pixel(pixels, 190, 150, 0.2f, 0.4f, 0.8f, 1.0f); // outside the clip
    }
    free(pixels);
}

// The scheduler alternates fast and coarse passes in draw order: each one
// overlaps the last, so a pass out of order shows.
void test_schedule_interleaves(void)
{
    no_stroke();
    const kvg_color a = rgba(0.9f, 0.2f, 0.1f, 0.8f);
    const kvg_color b = rgba(0.1f, 0.8f, 0.3f, 0.7f);
    const kvg_color c = rgba(0.2f, 0.3f, 0.9f, 0.6f);
    for (int k = 0; k < 3; k++)
    {
        const float x = 20.0f + (float)k * 90.0f;
        fill_with(a);
        record_color(a);
        rect_path(x, 20.0f, x + 80.0f, 120.0f);
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_mix(kvg_mix_multiply));
        fill_with(b);
        record_color(b);
        circle(x + 40.0f, 70.0f, 35.0f);
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_mix(kvg_mix_normal));
        fill_with(c);
        record_color(c);
        rect_path(x + 10.0f, 60.0f, x + 70.0f, 160.0f);
        TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
        skip_draw();
        fill_with(a);
        record_color(a);
        circle(x + 40.0f, 140.0f, 30.0f);
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_opacity(0.5f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
        skip_draw();
    }
    float * const pixels = draw_and_check();
    free(pixels);
    if (!use_coarse)
    {
        // [fast, coarse (the mix), fast, coarse (the layer)] three times
        const kvg__passes * const passes = &api->encoder.scheduler.passes;
        TEST_ASSERT_EQUAL_UINT64(12, passes->len);
        for (hwds_size i = 0; i < passes->len; i++) TEST_ASSERT_EQUAL(i % 2 == 1, kvg__passes_get(passes, i)->coarse);
    }
}

// coarse passes that continue the one before (a texture split)
static kvg_u32 continuing_passes(void)
{
    const kvg__passes * const passes = &api->encoder.scheduler.passes;
    kvg_u32 n = 0;
    for (hwds_size i = 0; i < passes->len; i++)
    {
        const kvg__pass * const pass = kvg__passes_get(passes, i);
        if (pass->coarse && pass->continues) n++;
    }
    return n;
}

// A coarse pass binds one external texture: a layer using two is split
// into passes, its stack suspended between them (deeper than the registers
// too).
void test_coarse_textures(void)
{
    float texels[2 * 2 * 4] = { 1, 0, 0, 1,  0, 1, 0, 1,  0, 0, 1, 1,  1, 1, 1, 1 };
    atlas_copy copy_a, copy_b;
    koi_texture * const ta = external_texture(KOI_FORMAT_RGBA16_FLOAT, 2, 2, texels, &copy_a);
    koi_texture * const tb = external_texture(KOI_FORMAT_RGBA16_FLOAT, 2, 2, texels, &copy_b);
    no_stroke();
    kvg_transform place = KVG_IDENTITY;
    kvg_transform_init_translate(&place, 20.0f, 20.0f);
    kvg_transform_scale(&place, 40.0f, 40.0f);
    const kvg_texture brush_a = { .transform = &place, .texture = ta };
    const kvg_texture brush_b = { .transform = &place, .texture = tb };

    fill_texture(&brush_b, copy_b);
    rect_path(0.0f, 0.0f, 100.0f, 100.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    skip_draw();
    fill_texture(&brush_a, copy_a);
    rect_path(20.0f, 20.0f, 100.0f, 100.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_opacity(0.5f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    skip_draw();
    float * const pixels = draw_and_check();
    free(pixels);

    // two textures inside one layer: a pass each, the layer open across them
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    colors_n = 0;
    no_stroke();
    fill_with(rgba(0.3f, 0.3f, 0.3f, 1.0f));
    record_color(rgba(0.3f, 0.3f, 0.3f, 1.0f));
    rect_path(0.0f, 0.0f, 320.0f, 200.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    skip_draw();
    fill_texture(&brush_a, copy_a);
    rect_path(20.0f, 20.0f, 100.0f, 100.0f);
    fill_texture(&brush_b, copy_b);
    rect_path(40.0f, 40.0f, 120.0f, 120.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_opacity(0.5f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    skip_draw();
    float * const split = draw_and_check();
    free(split);
    TEST_ASSERT_EQUAL_UINT32(1, continuing_passes());

    // three layers open across the split
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    colors_n = 0;
    no_stroke();
    fill_with(rgba(0.3f, 0.2f, 0.1f, 1.0f));
    record_color(rgba(0.3f, 0.2f, 0.1f, 1.0f));
    rect_path(0.0f, 0.0f, 320.0f, 200.0f);
    for (int k = 0; k < 3; k++)
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
        skip_draw();
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_opacity(0.8f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_mix(k == 1 ? kvg_mix_screen : kvg_mix_normal));
        fill_texture(&brush_a, copy_a);
        rect_path(10.0f + 20.0f * (float)k, 10.0f + 15.0f * (float)k, 250.0f - 20.0f * (float)k, 180.0f - 15.0f * (float)k);
    }
    fill_texture(&brush_b, copy_b);
    rect_path(60.0f, 50.0f, 200.0f, 150.0f);
    for (int k = 0; k < 3; k++)
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
        skip_draw();
    }
    float * const three = draw_and_check();
    free(three);
    TEST_ASSERT_EQUAL_UINT32(1, continuing_passes());

    // switches deeper than the registers and pixel-local storage hold,
    // nested layers each blending
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    colors_n = 0;
    no_stroke();
    fill_with(rgba(0.1f, 0.2f, 0.4f, 1.0f));
    record_color(rgba(0.1f, 0.2f, 0.4f, 1.0f));
    rect_path(0.0f, 0.0f, 320.0f, 200.0f);
    for (int k = 0; k < 8; k++)
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
        skip_draw();
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_opacity(0.9f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_mix(k % 2 == 0 ? kvg_mix_multiply : kvg_mix_screen));
        fill_texture(k % 2 == 0 ? &brush_a : &brush_b, k % 2 == 0 ? copy_a : copy_b);
        rect_path(10.0f + 12.0f * (float)k, 10.0f + 8.0f * (float)k, 300.0f - 12.0f * (float)k, 190.0f - 8.0f * (float)k);
    }
    for (int k = 0; k < 8; k++)
    {
        fill_texture(k % 2 == 0 ? &brush_b : &brush_a, k % 2 == 0 ? copy_b : copy_a);
        rect_path(100.0f + 10.0f * (float)k, 60.0f, 140.0f + 10.0f * (float)k, 140.0f);
        TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
        skip_draw();
    }
    float * const deep = draw_and_check();
    free(deep);
    // A B A B A B A B, then B A B A B A B A: fourteen switches
    TEST_ASSERT_EQUAL_UINT32(14, continuing_passes());
    koi_texture_destroy(ta);
    koi_texture_destroy(tb);
}

static kvg_frame_stats frame_stats(void);
static void end_frame_cleared(void);

// with the rerun policy, coarse's memory (commands, the blend stack's
// spill) grows before the frame draws: a deep pile of draws in nested layers
void test_end_frame_coarse_reruns(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    no_stroke();
    const kvg_color under = rgba(0.2f, 0.4f, 0.8f, 1.0f);
    fill_with(under);
    record_color(under);
    rect_path(0.0f, 0.0f, 320.0f, 200.0f);
    for (int k = 0; k < 6; k++)
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
        skip_draw();
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_opacity(0.95f));
    }
    for (int i = 0; i < 300; i++)
    {
        const kvg_color fill = rgba((float)(i % 4) / 3.0f, 0.5f, (float)(i % 6) / 5.0f, 0.05f);
        fill_with(fill);
        record_color(fill);
        rect_path(20.0f + (float)(i % 10), 20.0f + (float)(i % 7), 300.0f - (float)(i % 13), 180.0f);
    }
    for (int k = 0; k < 6; k++)
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
        skip_draw();
    }
    end_frame_cleared();
    TEST_ASSERT_TRUE(frame_stats().runs > 1);
    TEST_ASSERT_EQUAL(0, frame_stats().overflowed_frames);
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    free(check_target(read_bump()));
}

// Render targets: the mask atlas and an image atlas layer drawn before the
// backing texture (which draws the mask), each from its own pixels, cleared
// where asked, with layers of their own; a layer and a clip open around the
// pushes don't reach into them.
void test_render_targets(void)
{
    release_api();
    atlas_layers = 2;
    init_api(default_format);
    no_stroke();
    kvg_u32 mask_id;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_mask(64, 64, &mask_id));
    const kvg__atlas_allocation * const at = kvg__atlas_get_allocation(&api->masks, mask_id);
    TEST_ASSERT_NOT_NULL(at);
    const float mx = (float)at->rect.x;
    const float my = (float)at->rect.y;

    const kvg_color under = rgba(0.2f, 0.4f, 0.8f, 1.0f);
    fill_with(under);
    record_color(under);
    rect_path(0.0f, 0.0f, 320.0f, 200.0f);
    // far from what the targets draw: if it reached in, they'd be empty
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clip_rect(300.0f, 180.0f, 10.0f, 10.0f));
    skip_draw();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    skip_draw();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_opacity(0.5f));

    const kvg_color white = rgba(1.0f, 1.0f, 1.0f, 1.0f);
    // the targets' draws are their own streams: not recorded here
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_target(kvg_target_mask_atlas, 0));
    no_stroke();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clear_rect(mx, my, 64.0f, 64.0f));
    fill_with(white);
    circle(mx + 32.0f, my + 32.0f, 24.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_opacity(0.5f));
    rect_path(mx, my, mx + 16.0f, my + 16.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_target());

    const kvg_color red = rgba(1.0f, 0.0f, 0.0f, 1.0f);
    const kvg_color green = rgba(0.5f, 1.0f, 0.5f, 1.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_target(kvg_target_image_atlas, 1));
    no_stroke();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clear_rect(0.0f, 0.0f, 256.0f, 256.0f));
    fill_with(red);
    rect_path(10.0f, 10.0f, 60.0f, 60.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_mix(kvg_mix_multiply));
    fill_with(green);
    circle(40.0f, 40.0f, 15.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_target());

    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    skip_draw();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_clip());
    skip_draw();

    // the mask, drawn on the backing texture
    fill_with(green);
    record_color(green);
    kvg_transform place = KVG_IDENTITY;
    kvg_transform_init_translate(&place, 100.0f, 50.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_mask(&(kvg_mask){ .mask_id = mask_id, .transform = &place }));

    clear_target();
    TEST_ASSERT_EQUAL(kvg_ok, kvg__api_render_targets(api));
    const kvg__bump bump = run_until_it_fits();
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_draw(&api->device, &api->options));
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, read_bump().failed, backend_name);

    // the mask atlas: the circle, the half square in its corner, nothing else
    float * const masks = read_masks();
    const int mw = (int)api->options.mask_atlas_dimensions.x;
    TEST_ASSERT_FLOAT_WITHIN(1.5f / 255.0f, 1.0f, masks[(int)(my + 32.0f) * mw + (int)(mx + 32.0f)]);
    TEST_ASSERT_FLOAT_WITHIN(1.5f / 255.0f, 0.5f, masks[(int)(my + 4.0f) * mw + (int)(mx + 4.0f)]);
    TEST_ASSERT_FLOAT_WITHIN(1.5f / 255.0f, 0.0f, masks[(int)(my + 60.0f) * mw + (int)(mx + 4.0f)]);

    // the image atlas's layer 1: red, the multiplied circle, cleared elsewhere
    const kvg_size n = (kvg_size)api->options.atlas_dimensions.x * api->options.atlas_dimensions.y * 4;
    float * const layer = malloc(n * sizeof(float));
    if (target_is_8bit())
    {
        kvg_u8 * const raw = malloc(n);
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(api->device.atlas, 0, 1, raw, 0));
        for (kvg_size i = 0; i < n; i++) layer[i] = byte_value(raw[i], i);
        free(raw);
    }
    else
    {
        kvg_u16 * const raw = malloc(n * sizeof(kvg_u16));
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(api->device.atlas, 0, 1, raw, 0));
        for (kvg_size i = 0; i < n; i++) layer[i] = half_to_float(raw[i]);
        free(raw);
    }
    const int aw = (int)api->options.atlas_dimensions.x;
    const float * p = &layer[((size_t)15 * aw + 15) * 4];
    TEST_ASSERT_FLOAT_WITHIN(2.0f / 255.0f, 1.0f, p[0]);
    TEST_ASSERT_FLOAT_WITHIN(2.0f / 255.0f, 1.0f, p[3]);
    p = &layer[((size_t)40 * aw + 40) * 4];
    TEST_ASSERT_FLOAT_WITHIN(2.0f / 255.0f, 0.5f, p[0]);
    TEST_ASSERT_FLOAT_WITHIN(2.0f / 255.0f, 0.0f, p[1]);
    p = &layer[((size_t)200 * aw + 200) * 4];
    TEST_ASSERT_FLOAT_WITHIN(2.0f / 255.0f, 0.0f, p[3]);
    free(layer);

    // the backing texture, the mask drawn from what the mask target drew
    float * const pixels = check_target(bump);
    check_pixel(pixels, 132, 82, 0.5f, 1.0f, 0.5f, 1.0f);
    check_pixel(pixels, 20, 20, 0.2f, 0.4f, 0.8f, 1.0f);
    free(pixels);
    free(masks);
    host.masks = NULL;

    release_api();
    atlas_layers = 1;
    init_api(default_format);
}

// kvg_end_frame draws a target's stream before the main one: the mask drawn
// in the frame is the one the frame's main draw uses
void test_end_frame_targets(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    kvg_u32 mask_id;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_mask(32, 32, &mask_id));
    const kvg__atlas_allocation * const at = kvg__atlas_get_allocation(&api->masks, mask_id);
    const float mx = (float)at->rect.x;
    const float my = (float)at->rect.y;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_target(kvg_target_mask_atlas, 0));
    no_stroke();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clear_rect(mx, my, 32.0f, 32.0f));
    fill_with(rgba(1.0f, 1.0f, 1.0f, 1.0f));
    rect_path(mx + 8.0f, my + 8.0f, mx + 24.0f, my + 24.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_target());

    no_stroke();
    fill_with(rgba(0.0f, 1.0f, 0.0f, 1.0f));
    kvg_transform place = KVG_IDENTITY;
    kvg_transform_init_translate(&place, 100.0f, 50.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_mask(&(kvg_mask){ .mask_id = mask_id, .transform = &place }));
    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    float * const pixels = read_target();
    check_pixel(pixels, 116, 66, 0.0f, 1.0f, 0.0f, 1.0f);
    check_pixel(pixels, 102, 52, 0.0f, 0.0f, 0.0f, 0.0f);
    free(pixels);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

// a discrete gaussian (sigma, 3 sigma taps) of [lo, hi)'s pixels at p
static float blurred_step(const int p, const int lo, const int hi, const float sigma)
{
    const int radius = (int)ceilf(3.0f * sigma);
    float sum = 0.0f, total = 0.0f;
    for (int i = -radius; i <= radius; i++)
    {
        const float w = expf(-0.5f * (float)(i * i) / (sigma * sigma));
        total += w;
        if (p + i >= lo && p + i < hi) sum += w;
    }
    return sum / total;
}

// Blurred layers: a rect's blur against a discrete gaussian, one at half
// opacity (the layer's), one under a scale (stddev in the layer's units),
// one nested in another, an empty one, and one in a clip.
void test_layer_filter_blur(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    no_stroke();
    const kvg_filter blur4 = { .kind = kvg_filter_blur, .amount = 4.0f };

    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_filter(&blur4));
    fill_with(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    rect_path(20.0f, 20.0f, 60.0f, 60.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());

    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_filter(&blur4));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_opacity(0.5f));
    fill_with(rgba(0.0f, 1.0f, 0.0f, 1.0f));
    rect_path(100.0f, 20.0f, 140.0f, 60.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());

    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_scale(2.0f, 2.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 1.5f }));
    fill_with(rgba(0.0f, 0.0f, 1.0f, 1.0f));
    rect_path(90.0f, 10.0f, 110.0f, 30.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());

    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 2.0f }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 2.0f }));
    fill_with(rgba(1.0f, 1.0f, 1.0f, 1.0f));
    rect_path(20.0f, 120.0f, 60.0f, 160.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());

    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_filter(&blur4));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());

    // a clip outside clips the blurred result
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clip_rect(200.0f, 100.0f, 40.0f, 40.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_filter(&blur4));
    fill_with(rgba(1.0f, 1.0f, 0.0f, 1.0f));
    rect_path(180.0f, 80.0f, 260.0f, 160.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_clip());

    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    float * const pixels = read_target();
    const int xs[] = { 14, 18, 20, 21, 24, 40, 58, 61, 66 };
    for (size_t i = 0; i < sizeof(xs) / sizeof(xs[0]); i++)
    {
        for (size_t j = 0; j < sizeof(xs) / sizeof(xs[0]); j++)
        {
            const float a = blurred_step(xs[i], 20, 60, 4.0f) * blurred_step(xs[j], 20, 60, 4.0f);
            check_pixel(pixels, xs[i], xs[j], a, 0.0f, 0.0f, a);
            const float h = 0.5f * a;
            check_pixel(pixels, xs[i] + 80, xs[j], 0.0f, h, 0.0f, h);
        }
    }
    // scaled: a 40 pixel square blurred by 3 pixels
    const int ys[] = { 14, 19, 20, 22, 40, 59, 60, 65 };
    for (size_t i = 0; i < sizeof(ys) / sizeof(ys[0]); i++)
    {
        const float a = blurred_step(ys[i] + 160, 180, 220, 3.0f) * blurred_step(ys[i], 20, 60, 3.0f);
        check_pixel(pixels, ys[i] + 160, ys[i], 0.0f, 0.0f, a, a);
    }
    check_pixel(pixels, 220, 120, 1.0f, 1.0f, 0.0f, 1.0f);
    check_pixel(pixels, 196, 120, 0.0f, 0.0f, 0.0f, 0.0f);
    check_pixel(pixels, 242, 120, 0.0f, 0.0f, 0.0f, 0.0f);
    // nested: blurred twice, past both reaches nothing
    check_pixel(pixels, 40, 140, 1.0f, 1.0f, 1.0f, 1.0f);
    check_pixel(pixels, 40, 107, 0.0f, 0.0f, 0.0f, 0.0f);
    const float edge = pixels[((size_t)140 * target_w + 20) * 4 + 3];
    TEST_ASSERT_TRUE(edge > 0.4f && edge < 0.6f);
    TEST_ASSERT_TRUE(pixels[((size_t)140 * target_w + 14) * 4 + 3] > 0.0f);
    free(pixels);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

// a blurred layer and an external texture inside one layer: two textures
// in one coarse range, split into passes
void test_layer_filter_with_texture(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    float texels[4] = { 0, 1, 0, 1 };
    atlas_copy copy;
    koi_texture * const green = external_texture(KOI_FORMAT_RGBA16_FLOAT, 1, 1, texels, &copy);
    no_stroke();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_opacity(0.5f));
    kvg_transform place = KVG_IDENTITY;
    kvg_transform_scale(&place, 320.0f, 200.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_texture(&(kvg_texture){ .transform = &place, .texture = green }));
    rect_path(10.0f, 10.0f, 50.0f, 50.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 2.0f }));
    fill_with(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    rect_path(100.0f, 10.0f, 160.0f, 70.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    float * const pixels = read_target();
    check_pixel(pixels, 30, 30, 0.0f, 0.5f, 0.0f, 0.5f);
    check_pixel(pixels, 130, 40, 0.5f, 0.0f, 0.0f, 0.5f);
    free(pixels);
    koi_texture_destroy(green);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

// An effect (the program's own filter): its code moves the layer right by a
// uniform's pixels, reading the layer through its source slot. Bad code: an
// error, at its line.
void test_layer_effect(void)
{
    static const char * const shift_source =
        "koi_hook_uniform float shift;\n"
        "koi_f32_4 kvg_effect_color(koi_f32_2 pixel, koi_f32_2 to_uv, koi_f32_4 color, int at)\n"
        "{\n"
        "    koi_f32_2 from = koi_f32_2_make(pixel.x - shift, pixel.y);\n"
        "    return koi_hook_sample_level(source, koi_mul(from, to_uv), 0.0f);\n"
        "}\n";
    kvg_effect * effect = NULL;
    kvg_effect_error error;
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_effect(shift_source, &effect, &error), error.message);
    const float shift = 20.0f;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_effect_uniform(effect, "shift", &shift, 1u));

    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    no_stroke();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_effect, .amount = 25.0f, .effect = effect }));
    fill_with(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    rect_path(40.0f, 20.0f, 80.0f, 60.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    float * const pixels = read_target();
    // the rect from 60 to 100: nothing where it began, all of it past its end
    check_pixel(pixels, 50, 40, 0.0f, 0.0f, 0.0f, 0.0f);
    check_pixel(pixels, 65, 40, 1.0f, 0.0f, 0.0f, 1.0f);
    check_pixel(pixels, 95, 40, 1.0f, 0.0f, 0.0f, 1.0f);
    check_pixel(pixels, 105, 40, 0.0f, 0.0f, 0.0f, 0.0f);
    free(pixels);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    kvg_delete_effect(effect);

    effect = NULL;
    TEST_ASSERT_EQUAL(kvg_error, kvg_create_effect("koi_f32_4 kvg_effect_color(koi_f32_2 pixel, koi_f32_2 to_uv, koi_f32_4 color, int at)\n{\n    return nope;\n}\n", &effect, &error));
    TEST_ASSERT_NULL(effect);
    TEST_ASSERT_EQUAL_INT(3, error.line);
}

// One effect, two layers, each its own parameters (a shift, a tint) by the
// index the effect's given; and a use with none.
void test_layer_effect_params(void)
{
    static const char * const source =
        "koi_f32_4 kvg_effect_color(koi_f32_2 pixel, koi_f32_2 to_uv, koi_f32_4 color, int at)\n"
        "{\n"
        "    float shift = koi_hook_load(params, at);\n"
        "    koi_f32_4 tint = koi_hook_load_f32_4(params, at / 4 + 1);\n"
        "    koi_f32_2 from = koi_f32_2_make(pixel.x - shift, pixel.y);\n"
        "    return koi_mul(koi_hook_sample_level(source, koi_mul(from, to_uv), 0.0f), tint);\n"
        "}\n";
    kvg_effect * effect = NULL;
    kvg_effect_error error;
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_effect(source, &effect, &error), error.message);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    no_stroke();
    static const float red[8] = { 20.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f };
    static const float green[8] = { -10.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 1.0f };
    const float * const params[3] = { red, green, NULL };
    for (int i = 0; i < 3; i++)
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_filter(&(kvg_filter){
            .kind = kvg_filter_effect, .amount = 25.0f, .effect = effect, .params = params[i], .params_n = params[i] != NULL ? 8u : 0u
        }));
        fill_with(rgba(1.0f, 1.0f, 1.0f, 1.0f));
        const float x = 40.0f + 100.0f * (float)i;
        rect_path(x, 20.0f, x + 40.0f, 60.0f);
        TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    }
    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    float * const pixels = read_target();
    // red from 60 to 100; green from 130 to 170
    check_pixel(pixels, 50, 40, 0.0f, 0.0f, 0.0f, 0.0f);
    check_pixel(pixels, 65, 40, 1.0f, 0.0f, 0.0f, 1.0f);
    check_pixel(pixels, 95, 40, 1.0f, 0.0f, 0.0f, 1.0f);
    check_pixel(pixels, 105, 40, 0.0f, 0.0f, 0.0f, 0.0f);
    check_pixel(pixels, 135, 40, 0.0f, 1.0f, 0.0f, 1.0f);
    check_pixel(pixels, 165, 40, 0.0f, 1.0f, 0.0f, 1.0f);
    check_pixel(pixels, 175, 40, 0.0f, 0.0f, 0.0f, 0.0f);
    // none: words past the frame's are 0 (a shift of 0, no tint: nothing)
    check_pixel(pixels, 260, 40, 0.0f, 0.0f, 0.0f, 0.0f);
    free(pixels);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    kvg_delete_effect(effect);
}

// A shader (a paint of the program's own): its parameters by use, its point
// in the shading's space (scaled 2: half the user's), and the point's change
// a pixel over (dx, dy). A path and a fast path rect, each its own colors.
void test_shading(void)
{
    static const char * const source =
        "koi_f32_4 kvg_shading_color(koi_f32_2 p, koi_f32_2 dx, koi_f32_2 dy, int at)\n"
        "{\n"
        "    if (p.x < koi_hook_load(params, at + 4)) return koi_f32_4_make(dx.x, dy.y, dx.y + dy.x, 1.0f);\n"
        "    return koi_hook_load_f32_4(params, at / 4);\n"
        "}\n";
    kvg_shader * shader = NULL;
    kvg_effect_error error;
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_shader(source, &shader, &error), error.message);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    no_stroke();
    kvg_transform twice = KVG_IDENTITY;
    kvg_transform_scale(&twice, 2.0f, 2.0f);
    // blue past x 40 (p.x 20); green past x 140
    static const float blue[5] = { 0.0f, 0.0f, 1.0f, 1.0f, 20.0f };
    static const float green[5] = { 0.0f, 1.0f, 0.0f, 1.0f, 70.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_shading(&(kvg_shading){ .shader = shader, .transform = &twice, .params = blue, .params_n = 5u }));
    rect_path(20.0f, 20.0f, 60.0f, 60.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_shading(&(kvg_shading){ .shader = shader, .transform = &twice, .params = green, .params_n = 5u }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(120.0f, 20.0f, 40.0f, 40.0f));
    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    float * const pixels = read_target();
    check_pixel(pixels, 30, 40, 0.5f, 0.5f, 0.0f, 1.0f);
    check_pixel(pixels, 50, 40, 0.0f, 0.0f, 1.0f, 1.0f);
    check_pixel(pixels, 70, 40, 0.0f, 0.0f, 0.0f, 0.0f);
    check_pixel(pixels, 130, 40, 0.5f, 0.5f, 0.0f, 1.0f);
    check_pixel(pixels, 150, 40, 0.0f, 1.0f, 0.0f, 1.0f);
    free(pixels);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    kvg_delete_shader(shader);

    shader = NULL;
    TEST_ASSERT_EQUAL(kvg_error, kvg_create_shader("koi_f32_4 kvg_shading_color(koi_f32_2 p, koi_f32_2 dx, koi_f32_2 dy, int at)\n{\n    return nope;\n}\n", &shader, &error));
    TEST_ASSERT_NULL(shader);
    TEST_ASSERT_EQUAL_INT(3, error.line);
}

// A shader's named parameters (koi_hook_param): listed (names, sizes,
// offsets, defaults), read as variables, each use its own (packed in their
// order). Assigning one: an error.
void test_shading_params(void)
{
    static const char * const source =
        "koi_hook_param float split = 20.0f;\n"
        "koi_hook_param koi_f32_4 tint = koi_f32_4_make(1.0f, 0.0f, 0.0f, 1.0f);\n"
        "koi_f32_4 kvg_shading_color(koi_f32_2 p, koi_f32_2 dx, koi_f32_2 dy, int at)\n"
        "{\n"
        "    return p.x < split ? tint : koi_f32_4_make(0.0f, 0.0f, 0.0f, 1.0f);\n"
        "}\n";
    kvg_shader * shader = NULL;
    kvg_effect_error error;
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_shader(source, &shader, &error), error.message);
    TEST_ASSERT_EQUAL_UINT32(2u, kvg_shader_param_count(shader));
    TEST_ASSERT_EQUAL_UINT32(5u, kvg_shader_param_words(shader));
    kvg_shader_param param;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_shader_param_get(shader, 0u, &param));
    TEST_ASSERT_EQUAL_STRING("split", param.name);
    TEST_ASSERT_EQUAL_UINT32(1u, param.components);
    TEST_ASSERT_EQUAL_UINT32(0u, param.offset);
    TEST_ASSERT_EQUAL_FLOAT(20.0f, param.defaults[0]);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_shader_param_get(shader, 1u, &param));
    TEST_ASSERT_EQUAL_STRING("tint", param.name);
    TEST_ASSERT_EQUAL_UINT32(4u, param.components);
    TEST_ASSERT_EQUAL_UINT32(1u, param.offset);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, param.defaults[0]);
    TEST_ASSERT_EQUAL(kvg_error, kvg_shader_param_get(shader, 2u, &param));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    no_stroke();
    // green left of x 40 (its own split and tint); the second rect's: blue left of 130
    static const float green[5] = { 40.0f, 0.0f, 1.0f, 0.0f, 1.0f };
    static const float blue[5] = { 130.0f, 0.0f, 0.0f, 1.0f, 1.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_shading(&(kvg_shading){ .shader = shader, .params = green, .params_n = 5u }));
    rect_path(20.0f, 20.0f, 60.0f, 60.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_shading(&(kvg_shading){ .shader = shader, .params = blue, .params_n = 5u }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(120.0f, 20.0f, 40.0f, 40.0f));
    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    float * const pixels = read_target();
    check_pixel(pixels, 30, 40, 0.0f, 1.0f, 0.0f, 1.0f);
    check_pixel(pixels, 50, 40, 0.0f, 0.0f, 0.0f, 1.0f);
    check_pixel(pixels, 125, 40, 0.0f, 0.0f, 1.0f, 1.0f);
    check_pixel(pixels, 150, 40, 0.0f, 0.0f, 0.0f, 1.0f);
    free(pixels);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    kvg_delete_shader(shader);

    shader = NULL;
    TEST_ASSERT_EQUAL(kvg_error, kvg_create_shader("koi_hook_param float k = 1.0f;\nkoi_f32_4 kvg_shading_color(koi_f32_2 p, koi_f32_2 dx, koi_f32_2 dy, int at)\n{\n    k = 2.0f;\n    return koi_f32_4_make(k, k, k, 1.0f);\n}\n", &shader, &error));
    TEST_ASSERT_NULL(shader);
    TEST_ASSERT_EQUAL_INT(4, error.line);
}

static kvg_projection plane_projection(float yaw, float pitch, float d);

// Coverage shaders (shapes of the program's own): a draw's, in its user
// space (scaled 2), with its parameters (a split: wholly covered left of it,
// dx.x times the second right of it); a clip by one, a path drawn inside;
// another's, beside them, each its slot. Then the first in perspective.
void test_coverage_shader(void)
{
    static const char * const split =
        "float kvg_shading_coverage(koi_f32_2 p, koi_f32_2 dx, koi_f32_2 dy, int at)\n"
        "{\n"
        "    if (p.x < koi_hook_load(params, at)) return 1.0f;\n"
        "    return dx.x * koi_hook_load(params, at + 1);\n"
        "}\n";
    static const char * const quarter =
        "float kvg_shading_coverage(koi_f32_2 p, koi_f32_2 dx, koi_f32_2 dy, int at)\n"
        "{\n"
        "    return 0.25f;\n"
        "}\n";
    kvg_shader * shader = NULL;
    kvg_shader * other = NULL;
    kvg_effect_error error;
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_coverage_shader(split, &shader, &error), error.message);
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_coverage_shader(quarter, &other, &error), error.message);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    no_stroke();
    // red: whole to x 40 (p.x 20), half to 80
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_scale(2.0f, 2.0f));
    fill_with(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    static const float red[2] = { 20.0f, 1.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_coverage(&(kvg_coverage){ .shader = shader, .x = 10.0f, .y = 10.0f, .width = 30.0f, .height = 20.0f, .params = red, .params_n = 2u }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
    // blue: inside the clip, left of 150
    static const float clip[2] = { 150.0f, 0.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clip_coverage(&(kvg_coverage){ .shader = shader, .x = 120.0f, .y = 20.0f, .width = 60.0f, .height = 40.0f, .params = clip, .params_n = 2u }));
    fill_with(rgba(0.0f, 0.0f, 1.0f, 1.0f));
    rect_path(100.0f, 20.0f, 200.0f, 60.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_clip());
    fill_with(rgba(0.0f, 1.0f, 0.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_coverage(&(kvg_coverage){ .shader = other, .x = 220.0f, .y = 20.0f, .width = 40.0f, .height = 40.0f }));
    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    float * const pixels = read_target();
    check_pixel(pixels, 30, 40, 1.0f, 0.0f, 0.0f, 1.0f);
    check_pixel(pixels, 60, 40, 0.5f, 0.0f, 0.0f, 0.5f);
    check_pixel(pixels, 90, 40, 0.0f, 0.0f, 0.0f, 0.0f);
    check_pixel(pixels, 110, 40, 0.0f, 0.0f, 0.0f, 0.0f);
    check_pixel(pixels, 130, 40, 0.0f, 0.0f, 1.0f, 1.0f);
    check_pixel(pixels, 170, 40, 0.0f, 0.0f, 0.0f, 0.0f);
    check_pixel(pixels, 240, 40, 0.0f, 0.25f, 0.0f, 0.25f);
    free(pixels);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());

    // in perspective: the split at the plane's x 90, the rect 40 to 140
    const kvg_projection plane = plane_projection(0.6f, 0.25f, 500.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_projection(&plane));
    fill_with(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    static const float far[2] = { 90.0f, 0.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_coverage(&(kvg_coverage){ .shader = shader, .x = 40.0f, .y = 40.0f, .width = 100.0f, .height = 80.0f, .params = far, .params_n = 2u }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    float * const seen = read_target();
    const float at[3][2] = { { 60.0f, 80.0f }, { 120.0f, 80.0f }, { 20.0f, 80.0f } };
    for (int i = 0; i < 3; i++)
    {
        float x = at[i][0], y = at[i][1];
        TEST_ASSERT_TRUE(kvg_projection_apply(&plane, &x, &y));
        if (i == 0) check_pixel(seen, (int)x, (int)y, 1.0f, 0.0f, 0.0f, 1.0f);
        else check_pixel(seen, (int)x, (int)y, 0.0f, 0.0f, 0.0f, 0.0f);
    }
    free(seen);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    // a coverage shader isn't a paint
    kvg_brush brush;
    TEST_ASSERT_EQUAL(kvg_error, kvg_create_shading_brush(&(kvg_shading){ .shader = shader }, &brush));
    kvg_delete_shader(shader);
    kvg_delete_shader(other);
}

// Many shaders a frame (each kind its hook point's list, in the order of
// first use): ten paints and six coverage shaders, each its own uniform;
// then the same in reverse order, a few of them, a uniform changed, and one
// deleted.
#define LIST_PAINTS 10
#define LIST_COVERAGES 6
static void shader_lists_frame(kvg_shader * const * const paints, kvg_shader * const * const coverages, const int * const order, const int n)
{
    no_stroke();
    for (int k = 0; k < n; k++)
    {
        const int i = order[k];
        if (i < LIST_PAINTS)
        {
            TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_shading(&(kvg_shading){ .shader = paints[i] }));
            TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(10.0f + 30.0f * (float)i, 20.0f, 20.0f, 30.0f));
        }
        else
        {
            const int j = i - LIST_PAINTS;
            fill_with(rgba(0.0f, 0.0f, 1.0f, 1.0f));
            TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_coverage(&(kvg_coverage){ .shader = coverages[j], .x = 10.0f + 40.0f * (float)j, .y = 80.0f, .width = 30.0f, .height = 30.0f }));
        }
    }
    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
}

// (a level or k below 0: not drawn)
static void check_shader_lists(const float * const pixels, const float * const levels, const float * const ks)
{
    for (int i = 0; i < LIST_PAINTS; i++)
    {
        const int x = 20 + 30 * i;
        if (levels[i] < 0.0f) check_pixel(pixels, x, 35, 0.0f, 0.0f, 0.0f, 0.0f);
        else check_pixel(pixels, x, 35, levels[i], 1.0f - levels[i], 0.0f, 1.0f);
    }
    for (int j = 0; j < LIST_COVERAGES; j++)
    {
        const int x = 25 + 40 * j;
        if (ks[j] < 0.0f) check_pixel(pixels, x, 95, 0.0f, 0.0f, 0.0f, 0.0f);
        else check_pixel(pixels, x, 95, 0.0f, 0.0f, ks[j], ks[j]);
    }
}

void test_shader_lists(void)
{
    static const char * const paint =
        "koi_hook_uniform float level;\n"
        "koi_f32_4 kvg_shading_color(koi_f32_2 p, koi_f32_2 dx, koi_f32_2 dy, int at)\n"
        "{\n"
        "    return koi_f32_4_make(level, 1.0f - level, 0.0f, 1.0f);\n"
        "}\n";
    static const char * const cover =
        "koi_hook_uniform float k;\n"
        "float kvg_shading_coverage(koi_f32_2 p, koi_f32_2 dx, koi_f32_2 dy, int at)\n"
        "{\n"
        "    return k;\n"
        "}\n";
    kvg_shader * paints[LIST_PAINTS];
    kvg_shader * coverages[LIST_COVERAGES];
    float levels[LIST_PAINTS], ks[LIST_COVERAGES];
    kvg_effect_error error;
    for (int i = 0; i < LIST_PAINTS; i++)
    {
        TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_shader(paint, &paints[i], &error), error.message);
        levels[i] = (float)(i + 1) / (float)(LIST_PAINTS + 1);
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_shader_uniform(paints[i], "level", &levels[i], 1u));
    }
    for (int j = 0; j < LIST_COVERAGES; j++)
    {
        TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_coverage_shader(cover, &coverages[j], &error), error.message);
        ks[j] = (float)(j + 1) / 8.0f;
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_shader_uniform(coverages[j], "k", &ks[j], 1u));
    }
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    int order[LIST_PAINTS + LIST_COVERAGES];
    const int all = LIST_PAINTS + LIST_COVERAGES;

    // in order, then reversed (other lists, the same pixels)
    for (int pass = 0; pass < 2; pass++)
    {
        for (int k = 0; k < all; k++) order[k] = pass == 0 ? k : all - 1 - k;
        shader_lists_frame(paints, coverages, order, all);
        float * const pixels = read_target();
        check_shader_lists(pixels, levels, ks);
        free(pixels);
        TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    }

    // a few, one's uniform changed: the others not drawn
    levels[7] = 0.9f;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_shader_uniform(paints[7], "level", &levels[7], 1u));
    const int few[3] = { 7, LIST_PAINTS + 4, 2 };
    shader_lists_frame(paints, coverages, few, 3);
    float few_levels[LIST_PAINTS], few_ks[LIST_COVERAGES];
    for (int i = 0; i < LIST_PAINTS; i++) few_levels[i] = i == 7 || i == 2 ? levels[i] : -1.0f;
    for (int j = 0; j < LIST_COVERAGES; j++) few_ks[j] = j == 4 ? ks[j] : -1.0f;
    float * const pixels = read_target();
    check_shader_lists(pixels, few_levels, few_ks);
    free(pixels);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());

    // one deleted: the rest as before
    kvg_delete_shader(paints[0]);
    for (int k = 0; k < all - 1; k++) order[k] = k + 1;
    shader_lists_frame(paints, coverages, order, all - 1);
    levels[0] = -1.0f;
    float * const after = read_target();
    check_shader_lists(after, levels, ks);
    free(after);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    for (int i = 1; i < LIST_PAINTS; i++) kvg_delete_shader(paints[i]);
    for (int j = 0; j < LIST_COVERAGES; j++) kvg_delete_shader(coverages[j]);
}

// a paint shader's rect, a coverage shader's draw and a clip by it (a path
// inside), in their own space
static void scene_shaders_content(kvg_shader * const paint, kvg_shader * const cover)
{
    no_stroke();
    kvg_transform twice = KVG_IDENTITY;
    kvg_transform_scale(&twice, 2.0f, 2.0f);
    static const float blue[5] = { 0.0f, 0.0f, 1.0f, 1.0f, 20.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_shading(&(kvg_shading){ .shader = paint, .transform = &twice, .params = blue, .params_n = 5u }));
    rect_path(20.0f, 20.0f, 60.0f, 60.0f);
    fill_with(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    static const float red[2] = { 40.0f, 1.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_coverage(&(kvg_coverage){ .shader = cover, .x = 10.0f, .y = 70.0f, .width = 60.0f, .height = 30.0f, .params = red, .params_n = 2u }));
    static const float clip[2] = { 110.0f, 0.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clip_coverage(&(kvg_coverage){ .shader = cover, .x = 80.0f, .y = 20.0f, .width = 60.0f, .height = 40.0f, .params = clip, .params_n = 2u }));
    fill_with(rgba(0.0f, 1.0f, 0.0f, 1.0f));
    rect_path(70.0f, 10.0f, 150.0f, 70.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_clip());
}

// where the content goes: i 0 and 1 two places, 2 on a plane
static void scene_shaders_place(const int i, const kvg_projection * const plane)
{
    if (i == 0)
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(10.0f, 5.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_scale(0.9f, 0.8f));
    }
    else if (i == 1)
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(170.0f, 70.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_rotate(0.3f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_scale(0.7f, 0.7f));
    }
    else
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_projection(plane));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(60.0f, 40.0f));
    }
}

// the same pixels (within rounding), and something drawn
static void check_same_target(const float * const a, const float * const b)
{
    int off = 0, drawn = 0;
    for (int i = 0; i < target_w * target_h * 4; i++)
    {
        if (a[i] > 0.1f) drawn++;
        if (fabsf(a[i] - b[i]) <= 3.0f / 255.0f) continue;
        if (off < 8) printf("%s: pixel %d, %d channel %d: %f, directly %f\n", backend_name, (i / 4) % target_w, (i / 4) / target_w, i % 4, b[i], a[i]);
        off++;
    }
    TEST_ASSERT_TRUE(drawn > 1000);
    TEST_ASSERT_EQUAL_INT(0, off);
}

// Shaders in scenes: drawn directly, then as a scene recorded once (its
// uses' parameters its own, its coverage shaders' rects placed again where
// it's drawn): in two places, on a plane, and inside another scene.
void test_scene_shaders(void)
{
    static const char * const paint_source =
        "koi_f32_4 kvg_shading_color(koi_f32_2 p, koi_f32_2 dx, koi_f32_2 dy, int at)\n"
        "{\n"
        "    if (p.x < koi_hook_load(params, at + 4)) return koi_f32_4_make(dx.x, dy.y, 0.5f, 1.0f);\n"
        "    return koi_hook_load_f32_4(params, at / 4);\n"
        "}\n";
    static const char * const cover_source =
        "float kvg_shading_coverage(koi_f32_2 p, koi_f32_2 dx, koi_f32_2 dy, int at)\n"
        "{\n"
        "    if (p.x < koi_hook_load(params, at)) return 1.0f;\n"
        "    return 0.5f * fminf(dx.x * koi_hook_load(params, at + 1), 1.0f);\n"
        "}\n";
    kvg_shader * paint = NULL;
    kvg_shader * cover = NULL;
    kvg_effect_error error;
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_shader(paint_source, &paint, &error), error.message);
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_coverage_shader(cover_source, &cover, &error), error.message);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    const kvg_projection plane = plane_projection(0.5f, 0.3f, 500.0f);

    // two places, then a plane: directly, then the scene
    kvg_scene * scene = NULL;
    for (int pass = 0; pass < 2; pass++)
    {
        float * direct = NULL;
        for (int way = 0; way < 2; way++)
        {
            if (way == 1 && scene == NULL)
            {
                TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_scene());
                scene_shaders_content(paint, cover);
                TEST_ASSERT_EQUAL(kvg_ok, kvg_end_scene_alloc(NULL, &mems_system_allocator, &scene));
            }
            for (int i = pass == 0 ? 0 : 2; i < (pass == 0 ? 2 : 3); i++)
            {
                TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
                scene_shaders_place(i, &plane);
                if (way == 0) scene_shaders_content(paint, cover);
                else TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_scene(scene));
                TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
            }
            end_frame_cleared();
            TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
            float * const pixels = read_target();
            TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
            if (way == 0)
            {
                direct = pixels;
                continue;
            }
            check_same_target(direct, pixels);
            free(pixels);
        }
        free(direct);
    }

    // inside another scene, moved there; that one drawn in place 1
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    scene_shaders_place(1, &plane);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(20.0f, -10.0f));
    scene_shaders_content(paint, cover);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
    end_frame_cleared();
    float * const direct = read_target();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    kvg_scene * outer = NULL;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_scene());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(20.0f, -10.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_scene(scene));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_scene_alloc(NULL, &mems_system_allocator, &outer));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    scene_shaders_place(1, &plane);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_scene(outer));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    float * const nested = read_target();
    check_same_target(direct, nested);
    free(direct);
    free(nested);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    kvg_scene_deinit_alloc(outer, &mems_system_allocator);
    kvg_scene_deinit_alloc(scene, &mems_system_allocator);
    kvg_delete_shader(paint);
    kvg_delete_shader(cover);
}

// a blend shader: the backdrop's channels moved one on (r to g, g to b, b
// to r), times k (its parameter), whatever the source's color
static const char * const blend_swap_source =
    "koi_f32_4 kvg_blend_color(koi_f32_4 b, koi_f32_4 s, koi_f32_2 pixel, int at)\n"
    "{\n"
    "    float k = koi_hook_load(params, at);\n"
    "    return koi_f32_4_make(b.z * k, b.x * k, b.y * k, 1.0f);\n"
    "}\n";

// a layer mixed by shader (k its parameter), with opacity and compose, a
// rect in it
static void blend_shader_layer(kvg_shader * const shader, const float k, const float opacity, const kvg_compose compose, const float x0, const float y0, const float x1, const float y1, const kvg_color color)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_blending(&(kvg_blending){ .shader = shader, .params = &k, .params_n = 1u }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_opacity(opacity));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_compose(compose));
    fill_with(color);
    rect_path(x0, y0, x1, y1);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
}

// Blend shaders: layers mixed by the program's own code, each use its own
// parameters, with the layer's opacity, shown by the backdrop's alpha (as a
// mix), then composed by the layer's compose (src-in: nothing outside it
// left). Then what isn't one: a call after the layer drew, outside a
// layer, a paint shader.
void test_blend_shader(void)
{
    kvg_shader * swap = NULL;
    kvg_effect_error error;
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_blend_shader(blend_swap_source, &swap, &error), error.message);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    no_stroke();
    const kvg_color green = rgba(0.0f, 1.0f, 0.0f, 1.0f);
    const kvg_color blue = rgba(0.0f, 0.0f, 1.0f, 1.0f);
    fill_with(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    rect_path(0.0f, 0.0f, (float)target_w, 100.0f);
    fill_with(rgba(1.0f, 0.0f, 0.0f, 0.5f));
    rect_path(110.0f, 110.0f, 170.0f, 170.0f);
    blend_shader_layer(swap, 0.5f, 1.0f, kvg_compose_src_over, 10.0f, 20.0f, 50.0f, 60.0f, green);
    blend_shader_layer(swap, 1.0f, 0.5f, kvg_compose_src_over, 60.0f, 20.0f, 100.0f, 60.0f, green);
    blend_shader_layer(swap, 1.0f, 1.0f, kvg_compose_src_over, 130.0f, 130.0f, 150.0f, 150.0f, blue);
    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    float * const pixels = read_target();
    check_pixel(pixels, 30, 40, 0.0f, 0.5f, 0.0f, 1.0f);
    check_pixel(pixels, 80, 40, 0.5f, 0.5f, 0.0f, 1.0f);
    // (half the backdrop's alpha: half blue, half the mix's green)
    check_pixel(pixels, 140, 140, 0.0f, 0.5f, 0.5f, 1.0f);
    check_pixel(pixels, 120, 115, 0.5f, 0.0f, 0.0f, 0.5f);
    check_pixel(pixels, 250, 50, 1.0f, 0.0f, 0.0f, 1.0f);
    check_pixel(pixels, 30, 150, 0.0f, 0.0f, 0.0f, 0.0f);
    free(pixels);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());

    fill_with(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    rect_path(0.0f, 0.0f, (float)target_w, (float)target_h);
    blend_shader_layer(swap, 1.0f, 1.0f, kvg_compose_src_in, 200.0f, 150.0f, 240.0f, 190.0f, blue);
    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    float * const composed = read_target();
    check_pixel(composed, 220, 170, 0.0f, 1.0f, 0.0f, 1.0f);
    check_pixel(composed, 30, 40, 0.0f, 0.0f, 0.0f, 0.0f);
    check_pixel(composed, 300, 20, 0.0f, 0.0f, 0.0f, 0.0f);
    free(composed);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());

    // not blend shaders' layers
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    fill_with(green);
    rect_path(10.0f, 20.0f, 50.0f, 60.0f);
    TEST_ASSERT_EQUAL(kvg_error, kvg_set_layer_blending(&(kvg_blending){ .shader = swap }));
    api->last_error = kvg_ok;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    TEST_ASSERT_EQUAL(kvg_error, kvg_set_layer_blending(&(kvg_blending){ .shader = swap }));
    api->last_error = kvg_ok;
    kvg_shader * paint = NULL;
    static const char * const paint_source =
        "koi_f32_4 kvg_shading_color(koi_f32_2 p, koi_f32_2 dx, koi_f32_2 dy, int at)\n"
        "{\n"
        "    return koi_f32_4_make(1.0f, 1.0f, 1.0f, 1.0f);\n"
        "}\n";
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_shader(paint_source, &paint, &error), error.message);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_error, kvg_set_layer_blending(&(kvg_blending){ .shader = paint }));
    api->last_error = kvg_ok;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    end_frame_cleared();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    kvg_delete_shader(paint);
    kvg_delete_shader(swap);
}

// a red rect and two blend shader layers over it, in their own space
static void scene_blend_content(kvg_shader * const swap)
{
    no_stroke();
    fill_with(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    rect_path(0.0f, 0.0f, 140.0f, 100.0f);
    blend_shader_layer(swap, 0.5f, 1.0f, kvg_compose_src_over, 10.0f, 20.0f, 60.0f, 70.0f, rgba(0.0f, 1.0f, 0.0f, 1.0f));
    blend_shader_layer(swap, 1.0f, 0.5f, kvg_compose_src_over, 70.0f, 20.0f, 130.0f, 90.0f, rgba(0.0f, 1.0f, 0.0f, 1.0f));
}

// Blend shaders in scenes: drawn directly, then as a scene (its layers'
// words pointing at the frame's list and parameters wherever it's drawn):
// in two places, on a plane, and inside another scene.
void test_scene_blend_shaders(void)
{
    kvg_shader * swap = NULL;
    kvg_effect_error error;
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_blend_shader(blend_swap_source, &swap, &error), error.message);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    const kvg_projection plane = plane_projection(0.5f, 0.3f, 500.0f);
    kvg_scene * scene = NULL;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_scene());
    scene_blend_content(swap);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_scene_alloc(NULL, &mems_system_allocator, &scene));
    for (int pass = 0; pass < 2; pass++)
    {
        float * direct = NULL;
        for (int way = 0; way < 2; way++)
        {
            for (int i = pass == 0 ? 0 : 2; i < (pass == 0 ? 2 : 3); i++)
            {
                TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
                scene_shaders_place(i, &plane);
                if (way == 0) scene_blend_content(swap);
                else TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_scene(scene));
                TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
            }
            end_frame_cleared();
            TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
            float * const pixels = read_target();
            TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
            if (way == 0)
            {
                direct = pixels;
                continue;
            }
            check_same_target(direct, pixels);
            free(pixels);
        }
        free(direct);
    }

    // inside another scene, after a layer of its own
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    scene_shaders_place(1, &plane);
    blend_shader_layer(swap, 0.25f, 1.0f, kvg_compose_src_over, 0.0f, 0.0f, 20.0f, 20.0f, rgba(0.0f, 1.0f, 0.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(20.0f, -10.0f));
    scene_blend_content(swap);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
    end_frame_cleared();
    float * const direct = read_target();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    kvg_scene * outer = NULL;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_scene());
    blend_shader_layer(swap, 0.25f, 1.0f, kvg_compose_src_over, 0.0f, 0.0f, 20.0f, 20.0f, rgba(0.0f, 1.0f, 0.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(20.0f, -10.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_scene(scene));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_scene_alloc(NULL, &mems_system_allocator, &outer));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    scene_shaders_place(1, &plane);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_scene(outer));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    float * const nested = read_target();
    check_same_target(direct, nested);
    free(direct);
    free(nested);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    kvg_scene_deinit_alloc(outer, &mems_system_allocator);
    kvg_scene_deinit_alloc(scene, &mems_system_allocator);
    kvg_delete_shader(swap);
}

// a layer filtered by filters, one rect of color in it
static void filtered_rect(const kvg_filter * const filters, const kvg_size n, const float x, const kvg_color color)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    skip_draw();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_filters(filters, n));
    fill_with(color);
    record_color(color);
    rect_path(x, 20.0f, x + 30.0f, 60.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    skip_draw();
}

// Color filters (CSS's matrices on unpremultiplied, linear color), applied
// as their layers end, alone and chained.
void test_layer_color_filters(void)
{
    no_stroke();
    const float pi = 3.14159265f;
    filtered_rect(&(kvg_filter){ .kind = kvg_filter_grayscale, .amount = 1.0f }, 1, 0.0f, rgba(1.0f, 0.0f, 0.0f, 1.0f));
    filtered_rect(&(kvg_filter){ .kind = kvg_filter_invert, .amount = 1.0f }, 1, 35.0f, rgba(0.2f, 0.4f, 0.6f, 1.0f));
    const kvg_filter chain[2] = { { .kind = kvg_filter_brightness, .amount = 0.5f }, { .kind = kvg_filter_contrast, .amount = 2.0f } };
    filtered_rect(chain, 2, 70.0f, rgba(0.8f, 0.6f, 1.0f, 1.0f));
    filtered_rect(&(kvg_filter){ .kind = kvg_filter_opacity, .amount = 0.5f }, 1, 105.0f, rgba(1.0f, 0.0f, 0.0f, 0.5f));
    filtered_rect(&(kvg_filter){ .kind = kvg_filter_sepia, .amount = 1.0f }, 1, 140.0f, rgba(1.0f, 1.0f, 1.0f, 1.0f));
    filtered_rect(&(kvg_filter){ .kind = kvg_filter_hue_rotate, .amount = pi }, 1, 175.0f, rgba(1.0f, 0.0f, 0.0f, 1.0f));
    filtered_rect(&(kvg_filter){ .kind = kvg_filter_saturate, .amount = 0.0f }, 1, 210.0f, rgba(1.0f, 0.0f, 0.0f, 1.0f));
    // half the way to gray, then the layer's own opacity
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    skip_draw();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_grayscale, .amount = 0.5f }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_opacity(0.5f));
    fill_with(rgba(0.0f, 1.0f, 0.0f, 1.0f));
    record_color(rgba(0.0f, 1.0f, 0.0f, 1.0f));
    rect_path(245.0f, 20.0f, 275.0f, 60.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    skip_draw();

    float * const pixels = draw_and_check();
    check_pixel(pixels, 15, 40, 0.2126f, 0.2126f, 0.2126f, 1.0f);
    check_pixel(pixels, 50, 40, 0.8f, 0.6f, 0.4f, 1.0f);
    check_pixel(pixels, 85, 40, 0.3f, 0.1f, 0.5f, 1.0f);
    check_pixel(pixels, 120, 40, 0.25f, 0.0f, 0.0f, 0.25f);
    check_pixel(pixels, 155, 40, 1.351f, 1.203f, 0.937f, 1.0f);
    check_pixel(pixels, 190, 40, 0.0f, 0.426f, 0.426f, 1.0f);
    check_pixel(pixels, 225, 40, 0.213f, 0.213f, 0.213f, 1.0f);
    // green half grayed: (0.3576, 0.8576, 0.3576), at half opacity
    check_pixel(pixels, 260, 40, 0.1788f, 0.4288f, 0.1788f, 0.5f);
    free(pixels);
}

// Filters on a slice: a chain around a blur (grayscale, blur, invert), a
// drop shadow (sharp, then blurred), each against a discrete gaussian.
void test_layer_filter_steps(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    no_stroke();
    const kvg_filter chain[3] = {
        { .kind = kvg_filter_grayscale, .amount = 1.0f },
        { .kind = kvg_filter_blur, .amount = 2.0f },
        { .kind = kvg_filter_invert, .amount = 1.0f },
    };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_filters(chain, 3));
    fill_with(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    rect_path(20.0f, 20.0f, 60.0f, 60.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());

    const kvg_color shade = rgba(0.0f, 0.0f, 1.0f, 0.5f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_filter(&(kvg_filter){
        .kind = kvg_filter_drop_shadow, .amount = 0.0f, .offset = { 10.0f, 8.0f }, .color = shade
    }));
    fill_with(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    rect_path(100.0f, 20.0f, 140.0f, 60.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());

    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_filter(&(kvg_filter){
        .kind = kvg_filter_drop_shadow, .amount = 3.0f, .offset = { 10.0f, 8.0f }, .color = shade
    }));
    fill_with(rgba(0.0f, 1.0f, 0.0f, 1.0f));
    rect_path(200.0f, 20.0f, 240.0f, 60.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());

    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    float * const pixels = read_target();
    // the chain: gray 0.2126 blurred, inverted (premultiplied by its alpha)
    const int xs[] = { 15, 19, 20, 22, 40, 58, 60, 64 };
    for (size_t i = 0; i < sizeof(xs) / sizeof(xs[0]); i++)
    {
        const float a = blurred_step(xs[i], 20, 60, 2.0f) * blurred_step(40, 20, 60, 2.0f);
        const float v = a > 0.0f ? 0.7874f * a : 0.0f;
        check_pixel(pixels, xs[i], 40, v, v, v, a);
    }
    // sharp: the layer, its shadow out from under it, nothing past
    check_pixel(pixels, 120, 40, 1.0f, 0.0f, 0.0f, 1.0f);
    check_pixel(pixels, 145, 64, 0.0f, 0.0f, 0.5f, 0.5f);
    check_pixel(pixels, 105, 25, 1.0f, 0.0f, 0.0f, 1.0f);
    check_pixel(pixels, 152, 40, 0.0f, 0.0f, 0.0f, 0.0f);
    check_pixel(pixels, 105, 66, 0.0f, 0.0f, 0.0f, 0.0f);
    // blurred: the shadow (moved 10, 8) where the layer isn't
    const int sx[] = { 240, 244, 248, 252 };
    for (size_t i = 0; i < sizeof(sx) / sizeof(sx[0]); i++)
    {
        const float a = 0.5f * blurred_step(sx[i], 210, 250, 3.0f) * blurred_step(50, 28, 68, 3.0f);
        check_pixel(pixels, sx[i], 50, 0.0f, 0.0f, a, a);
    }
    check_pixel(pixels, 220, 40, 0.0f, 1.0f, 0.0f, 1.0f);
    free(pixels);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

// a layer filtered by filters, one rect of color in it (target pixels)
static void filtered_box(const kvg_filter * const filters, const kvg_size n, const float x0, const float y0, const float x1, const float y1, const kvg_color color)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_filters(filters, n));
    fill_with(color);
    rect_path(x0, y0, x1, y1);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
}

// Morphology: a rect dilated and eroded by 3 pixels, dilated under a scale
// (radius in the layer's units), and eroded away.
void test_layer_filter_morphology(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    no_stroke();
    filtered_box(&(kvg_filter){ .kind = kvg_filter_dilate, .amount = 3.0f }, 1, 20, 20, 60, 60, rgba(1, 0, 0, 1));
    filtered_box(&(kvg_filter){ .kind = kvg_filter_erode, .amount = 3.0f }, 1, 100, 20, 140, 60, rgba(0, 1, 0, 1));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_scale(2.0f, 2.0f));
    filtered_box(&(kvg_filter){ .kind = kvg_filter_dilate, .amount = 1.5f }, 1, 90, 10, 110, 30, rgba(0, 0, 1, 1));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
    filtered_box(&(kvg_filter){ .kind = kvg_filter_erode, .amount = 3.0f }, 1, 260, 20, 264, 60, rgba(1, 1, 1, 1));
    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    float * const pixels = read_target();
    check_pixel(pixels, 17, 40, 1, 0, 0, 1);
    check_pixel(pixels, 16, 40, 0, 0, 0, 0);
    check_pixel(pixels, 40, 17, 1, 0, 0, 1);
    check_pixel(pixels, 62, 62, 1, 0, 0, 1);
    check_pixel(pixels, 63, 40, 0, 0, 0, 0);
    check_pixel(pixels, 103, 40, 0, 1, 0, 1);
    check_pixel(pixels, 102, 40, 0, 0, 0, 0);
    check_pixel(pixels, 136, 56, 0, 1, 0, 1);
    check_pixel(pixels, 137, 40, 0, 0, 0, 0);
    check_pixel(pixels, 177, 40, 0, 0, 1, 1);
    check_pixel(pixels, 176, 40, 0, 0, 0, 0);
    check_pixel(pixels, 262, 40, 0, 0, 0, 0);
    free(pixels);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

// Color matrices: one a layer's end applies (r and g swapped, alpha
// halved), alpha from red and color from alpha (on a slice), luminance to
// alpha, and a NULL matrix refused.
void test_layer_filter_color_matrix(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    no_stroke();
    const float swap[20] = { 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0.5f, 0 };
    const float alpha_from_red[20] = { 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0 };
    const float red_from_alpha[20] = { 1, 0, 0, 0.5f, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0 };
    filtered_box(&(kvg_filter){ .kind = kvg_filter_color_matrix, .matrix = swap }, 1, 20, 20, 60, 60, rgba(1, 0, 0, 1));
    filtered_box(&(kvg_filter){ .kind = kvg_filter_color_matrix, .matrix = alpha_from_red }, 1, 100, 20, 140, 60, rgba(0.5f, 0.2f, 0, 1));
    filtered_box(&(kvg_filter){ .kind = kvg_filter_luminance_to_alpha }, 1, 180, 20, 220, 60, rgba(1, 0, 0, 1));
    filtered_box(&(kvg_filter){ .kind = kvg_filter_color_matrix, .matrix = red_from_alpha }, 1, 260, 20, 300, 60, rgba(0, 0, 1, 1));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_error, kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_color_matrix }));
    api->last_error = kvg_ok;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    float * const pixels = read_target();
    check_pixel(pixels, 40, 40, 0, 0.5f, 0, 0.5f);
    check_pixel(pixels, 120, 40, 0.25f, 0.1f, 0, 0.5f);
    check_pixel(pixels, 200, 40, 0, 0, 0, 0.2126f);
    check_pixel(pixels, 280, 40, 0.5f, 0, 1, 1);
    check_pixel(pixels, 80, 40, 0, 0, 0, 0);
    free(pixels);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

// Convolution: a kernel flipped as SVG's (a shift by one), a 3x3 box, one on
// unpremultiplied color keeping alpha, a bias; an even kernel refused.
void test_layer_filter_convolve(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    no_stroke();
    const float shift[3] = { 1, 0, 0 };
    const float box[9] = { 1, 1, 1, 1, 1, 1, 1, 1, 1 };
    const float twice[1] = { 2 };
    const float one[1] = { 1 };
    const kvg_convolution c_shift = { .width = 3, .height = 1, .kernel = shift };
    const kvg_convolution c_box = { .width = 3, .height = 3, .kernel = box };
    const kvg_convolution c_twice = { .width = 1, .height = 1, .kernel = twice, .divisor = 1, .preserve_alpha = kvg_true };
    const kvg_convolution c_bias = { .width = 1, .height = 1, .kernel = one, .bias = 0.25f };
    filtered_box(&(kvg_filter){ .kind = kvg_filter_convolve, .convolution = &c_shift }, 1, 20, 20, 60, 60, rgba(1, 0, 0, 1));
    filtered_box(&(kvg_filter){ .kind = kvg_filter_convolve, .convolution = &c_box }, 1, 100, 20, 140, 60, rgba(1, 0, 0, 1));
    filtered_box(&(kvg_filter){ .kind = kvg_filter_convolve, .convolution = &c_twice }, 1, 180, 20, 220, 60, rgba(0.25f, 0.1f, 0, 0.5f));
    filtered_box(&(kvg_filter){ .kind = kvg_filter_convolve, .convolution = &c_bias }, 1, 260, 20, 300, 60, rgba(0, 0, 1, 1));
    const kvg_convolution even = { .width = 2, .height = 1, .kernel = box };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_error, kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_convolve, .convolution = &even }));
    api->last_error = kvg_ok;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    float * const pixels = read_target();
    check_pixel(pixels, 19, 40, 1, 0, 0, 1);
    check_pixel(pixels, 58, 40, 1, 0, 0, 1);
    check_pixel(pixels, 59, 40, 0, 0, 0, 0);
    check_pixel(pixels, 120, 40, 1, 0, 0, 1);
    check_pixel(pixels, 100, 40, 6.0f / 9.0f, 0, 0, 6.0f / 9.0f);
    check_pixel(pixels, 99, 40, 3.0f / 9.0f, 0, 0, 3.0f / 9.0f);
    check_pixel(pixels, 99, 19, 1.0f / 9.0f, 0, 0, 1.0f / 9.0f);
    check_pixel(pixels, 200, 40, 0.25f, 0.1f, 0, 0.5f);
    check_pixel(pixels, 280, 40, 0.25f, 0.25f, 1.25f, 1);
    free(pixels);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

// Lighting on flat rects (alpha 1): a distant light overhead (diffuse
// halves, specular adds), a point light just above, a spot aimed away; at
// an edge the surface tilts toward or away from a low light.
void test_layer_filter_lighting(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    no_stroke();
    const float up = 1.5707963f;
    const kvg_lighting overhead = { .light = kvg_light_distant, .color = rgba(1, 1, 1, 1), .surface_scale = 1, .constant = 0.5f, .specular_exponent = 1, .elevation = up };
    const kvg_lighting point = { .light = kvg_light_point, .color = rgba(0.5f, 0.5f, 0.5f, 1), .surface_scale = 1, .constant = 1, .x = 200.5f, .y = 40.5f, .z = 50 };
    const kvg_lighting spot = {
        .light = kvg_light_spot, .color = rgba(1, 1, 1, 1), .surface_scale = 1, .constant = 1, .x = 280, .y = 40, .z = 100,
        .to_x = 600, .to_y = 40, .to_z = 0, .spot_exponent = 1, .cone = 0.1f
    };
    const kvg_lighting low = { .light = kvg_light_distant, .color = rgba(1, 1, 1, 1), .surface_scale = 10, .constant = 1, .elevation = 0.3f };
    filtered_box(&(kvg_filter){ .kind = kvg_filter_diffuse_lighting, .lighting = &overhead }, 1, 20, 20, 60, 60, rgba(1, 0, 0, 1));
    filtered_box(&(kvg_filter){ .kind = kvg_filter_specular_lighting, .lighting = &overhead }, 1, 100, 20, 140, 60, rgba(1, 0, 0, 1));
    filtered_box(&(kvg_filter){ .kind = kvg_filter_diffuse_lighting, .lighting = &point }, 1, 180, 20, 220, 60, rgba(1, 0, 0, 1));
    filtered_box(&(kvg_filter){ .kind = kvg_filter_diffuse_lighting, .lighting = &spot }, 1, 260, 20, 300, 60, rgba(1, 0, 0, 1));
    filtered_box(&(kvg_filter){ .kind = kvg_filter_diffuse_lighting, .lighting = &low }, 1, 20, 120, 60, 160, rgba(1, 1, 1, 1));
    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    float * const pixels = read_target();
    check_pixel(pixels, 40, 40, 0.5f, 0, 0, 1);
    check_pixel(pixels, 120, 40, 1.5f, 0.5f, 0.5f, 1);
    check_pixel(pixels, 200, 40, 0.5f, 0, 0, 1);
    check_pixel(pixels, 280, 40, 0, 0, 0, 1);
    check_pixel(pixels, 10, 40, 0, 0, 0, 0);
    // the light from +x at elevation 0.3: flat is sin 0.3, the left edge
    // (rising away from the light) darker, the right edge (facing it) brighter
    const float flat = sinf(0.3f);
    check_pixel(pixels, 40, 140, flat, flat, flat, 1);
    TEST_ASSERT_TRUE(pixels[((size_t)140 * target_w + 20) * 4] < flat - 0.1f);
    TEST_ASSERT_TRUE(pixels[((size_t)140 * target_w + 59) * 4] > flat + 0.1f);
    free(pixels);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

// Caching: a circle's fill as a mask (drawn twice, rebuilt only when the
// strike changes), its stroke as a mask (with the stroke brush), its fill as
// a wind; a wind stroke isn't a thing.
static void cached_circle(void)
{
    circle_commands(0.0f, 0.0f, 20.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
}

static void draw_cached(kvg_cache_state * const state, const float x, const float y)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_cache(&(kvg_cache){ .x = x, .y = y, .state = state }));
}

void test_cache(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    kvg_cache_state fill = {0}, stroke = {0}, wind = {0};
    const kvg_color red = rgba(1.0f, 0.0f, 0.0f, 1.0f);
    const kvg_color green = rgba(0.0f, 1.0f, 0.0f, 1.0f);
    for (int frame = 0; frame < 3; frame++)
    {
        if (frame > 0) TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
        no_stroke();
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(red));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_color(green));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 4.0f }));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
        // the third frame draws at twice the size: a new strike
        if (frame == 2) TEST_ASSERT_EQUAL(kvg_ok, kvg_scale(2.0f, 2.0f));
        const kvg_bool built = kvg_cache_fill(kvg_cache_mask, 1.0f, &fill);
        TEST_ASSERT_EQUAL(frame != 1, built);
        if (built) cached_circle();
        if (kvg_cache_stroke(kvg_cache_mask, 1.0f, &stroke)) cached_circle();
        if (kvg_cache_fill(kvg_cache_wind, 1.0f, &wind)) cached_circle();
        TEST_ASSERT_EQUAL(kvg_ok, api->last_error);
        const float k = frame == 2 ? 0.5f : 1.0f;
        draw_cached(&fill, 40.0f * k, 40.0f * k);
        if (frame < 2) draw_cached(&fill, 100.0f, 40.0f);
        TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
        if (frame < 2)
        {
            draw_cached(&stroke, 160.0f, 40.0f);
            draw_cached(&wind, 220.0f, 40.0f);
        }
        end_frame_cleared();
        TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);

        float * const pixels = read_target();
        check_pixel(pixels, 40, 40, 1.0f, 0.0f, 0.0f, 1.0f);
        if (frame < 2)
        {
            check_pixel(pixels, 100, 40, 1.0f, 0.0f, 0.0f, 1.0f);
            check_pixel(pixels, 70, 40, 0.0f, 0.0f, 0.0f, 0.0f);
            check_pixel(pixels, 180, 40, 0.0f, 1.0f, 0.0f, 1.0f); // on the stroke
            check_pixel(pixels, 160, 40, 0.0f, 0.0f, 0.0f, 0.0f); // its middle
            check_pixel(pixels, 220, 40, 1.0f, 0.0f, 0.0f, 1.0f); // the wind
            check_pixel(pixels, 220, 70, 0.0f, 0.0f, 0.0f, 0.0f);
        }
        else
        {
            // twice the size: 40 across, from a mask of twice the strike
            TEST_ASSERT_EQUAL_FLOAT(2.0f, fill.strike);
            check_pixel(pixels, 40 + 36, 40, 1.0f, 0.0f, 0.0f, 1.0f);
            check_pixel(pixels, 40 + 44, 40, 0.0f, 0.0f, 0.0f, 0.0f);
        }
        free(pixels);
    }
    // the wind's outline as a path: stroked, not filled
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_none));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_color(rgba(0.0f, 1.0f, 0.0f, 1.0f)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 4.0f }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_path_from_wind(&(kvg_wind){ .id = wind.id, .x = 220.0f, .y = 120.0f }));
    end_frame_cleared();
    {
        float * const pixels = read_target();
        check_pixel(pixels, 240, 120, 0.0f, 1.0f, 0.0f, 1.0f);
        check_pixel(pixels, 220, 120, 0.0f, 0.0f, 0.0f, 0.0f);
        free(pixels);
    }

    // a cache unused for 60 frames is evicted: built again
    for (int frame = 0; frame < 130; frame++)
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
    }
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    no_stroke();
    TEST_ASSERT_TRUE(kvg_cache_fill(kvg_cache_mask, 1.0f, &fill));
    cached_circle();
    TEST_ASSERT_TRUE(kvg_cache_fill(kvg_cache_wind, 1.0f, &wind));
    cached_circle();
    TEST_ASSERT_FALSE(kvg_cache_stroke(kvg_cache_wind, 1.0f, &wind));
    TEST_ASSERT_EQUAL(kvg_error, api->last_error);
    api->last_error = kvg_ok;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_release_cache(&fill));
    TEST_ASSERT_EQUAL(kvg_cache_none, fill.kind);
}

/************** text ****************/

static void * read_asset(const char * const name, kvg_size * const len)
{
    // next to this file
    char path[1024];
    const char * const file = __FILE__;
    const char * const slash = strrchr(file, '/');
    snprintf(path, sizeof(path), "%.*s/assets/%s", (int)(slash != KVG_NULL ? slash - file : 1), slash != KVG_NULL ? file : ".", name);
    FILE * const f = fopen(path, "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(f, path);
    fseek(f, 0, SEEK_END);
    *len = (kvg_size)ftell(f);
    fseek(f, 0, SEEK_SET);
    void * const data = malloc(*len);
    TEST_ASSERT_EQUAL(*len, fread(data, 1, *len, f));
    fclose(f);
    return data;
}

static kvg_u32 count_pixels(const float * const pixels, const int x0, const int y0, const int x1, const int y1, const float r, const float g, const float b)
{
    kvg_u32 n = 0;
    for (int y = y0; y < y1; y++)
    {
        for (int x = x0; x < x1; x++)
        {
            const float * const p = &pixels[((size_t)y * target_w + x) * 4];
            if (p[3] > 0.5f && fabsf(p[0] - r) < 0.2f && fabsf(p[1] - g) < 0.2f && fabsf(p[2] - b) < 0.2f) n++;
        }
    }
    return n;
}

// Text: a span with a style (red glyphs, a green underline), a span with
// none (the scope's blue fill); upright (glyph masks) and rotated (winds).
void test_text(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    kvg_size len;
    void * const ttf = read_asset("fonts/IBM_Plex_Mono/IBMPlexMono-Regular.ttf", &len);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_add_font(ttf, len));
    free(ttf);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_default_font_family("IBM Plex Mono"));

    kvg_u32 style;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_text_style(&(kvg_text_style){
        .text = { .fill = { .kind = kvg_paint_color, .data.color = rgba(1.0f, 0.0f, 0.0f, 1.0f) } },
        .underline = { .fill = { .kind = kvg_paint_color, .data.color = rgba(0.0f, 1.0f, 0.0f, 1.0f) } },
    }, &style));
    // outlined, not filled
    kvg_u32 outline;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_text_style(&(kvg_text_style){
        .text = {
            .stroke = { .kind = kvg_paint_color, .data.color = rgba(1.0f, 0.0f, 1.0f, 1.0f) },
            .stroke_style = { .width = 2.0f, .join = kvg_join_round },
        },
    }, &outline));

    scripz_size required = 0;
    scripz_text * text = KVG_NULL;
    TEST_ASSERT_EQUAL(scripz_alloc, scripz_text_init(&text, 64 * 1024, 0, KVG_NULL, &required));
    void * const text_buffer = malloc(required);
    TEST_ASSERT_EQUAL(scripz_ok, scripz_text_init(&text, 64 * 1024, required, text_buffer, &required));
    scripz_api * const sz = kvg_get_text_builder();
    TEST_ASSERT_NOT_NULL(sz);
    TEST_ASSERT_EQUAL(scripz_ok, scripz_begin(sz, text));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_set_size(sz, 40.0f));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_push_scope(sz));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_set_tag(sz, style));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_set_underline(sz, scripz_true));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_write(sz, "HI"));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_pop_scope(sz));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_write(sz, " ok"));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_push_scope(sz));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_set_tag(sz, outline));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_write(sz, " W"));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_pop_scope(sz));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_end(sz));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_text_flow(text, 0.0f));

    no_stroke();
    fill_with(rgba(0.0f, 0.0f, 1.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_text(text, 10.0f, 10.0f, kvg_anchor_top_left, scripz_align_left));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(180.0f, 140.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_rotate(0.3f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_text(text, 0.0f, 0.0f, kvg_anchor_center, scripz_align_left));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
    end_frame_cleared();
    TEST_ASSERT_EQUAL(kvg_ok, api->last_error);
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);

    float * const pixels = read_target();
    // upright: red "HI", a green underline under it, blue "ok"
    const kvg_u32 red = count_pixels(pixels, 0, 0, 220, 80, 1.0f, 0.0f, 0.0f);
    const kvg_u32 green = count_pixels(pixels, 0, 0, 220, 80, 0.0f, 1.0f, 0.0f);
    const kvg_u32 blue = count_pixels(pixels, 0, 0, 220, 80, 0.0f, 0.0f, 1.0f);
    const kvg_u32 magenta = count_pixels(pixels, 0, 0, 220, 80, 1.0f, 0.0f, 1.0f);
    TEST_ASSERT_TRUE(red > 150u);
    TEST_ASSERT_TRUE(green > 30u);
    TEST_ASSERT_TRUE(blue > 150u);
    TEST_ASSERT_TRUE(magenta > 60u);
    // rotated: the same colors through winds (fills) and paths (outlines)
    TEST_ASSERT_TRUE(count_pixels(pixels, 60, 80, 320, 200, 1.0f, 0.0f, 0.0f) > 150u);
    TEST_ASSERT_TRUE(count_pixels(pixels, 60, 80, 320, 200, 0.0f, 0.0f, 1.0f) > 150u);
    TEST_ASSERT_TRUE(count_pixels(pixels, 60, 80, 320, 200, 1.0f, 0.0f, 1.0f) > 60u);
    free(pixels);
    free(text_buffer);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

// Pixel fonts: MxPlus (its strikes) and 5by7 (outlines in pixel mode) on
// scripz's pixel grid at 1x to 4x, and under a 2x transform, pixel for
// pixel: each glyph pixel a k-by-k block of its fill, nothing else touched
// (the expected image from the fonts' own bitmaps, at scripz's pens)
static void pixel_text_case(const char * family, const float size, const float zoom, const int ox, const int oy)
{
    scripz_size required = 0;
    scripz_text * text = KVG_NULL;
    TEST_ASSERT_EQUAL(scripz_alloc, scripz_text_init(&text, 64 * 1024, 0, KVG_NULL, &required));
    void * const text_buffer = malloc(required);
    TEST_ASSERT_EQUAL(scripz_ok, scripz_text_init(&text, 64 * 1024, required, text_buffer, &required));
    scripz_api * const sz = kvg_get_text_builder();
    TEST_ASSERT_EQUAL(scripz_ok, scripz_begin(sz, text));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_set_family(sz, family));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_set_size(sz, size));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_set_pixel_grid(sz, scripz_true));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_write(sz, "Ag!{8"));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_end(sz));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_text_flow(text, 0.0f));

    // expected: each glyph's native pixels (MxPlus's 8 ppem strike, 5by7's
    // pixel mode) at its pen, k by k, times the zoom
    float * const expected = calloc((size_t)target_w * target_h, sizeof(float));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_display_iter_begin(api->display_iter, text, scripz_align_left));
    scripz_display d;
    hwotf_font * otf = KVG_NULL;
    scripz_u32 k = 0, font_id = 0;
    int glyphs = 0;
    static hwotf_u8 buffer[1 << 20];
    while (scripz_display_iter_next(api->display_iter, &d))
    {
        if (d.kind == scripz_display_kind_segment)
        {
            TEST_ASSERT_EQUAL(scripz_ok, scripz_fonts_get_font_otf(api->fonts, d.data.segment.font_id, &otf));
            k = d.data.segment.pixel_scale, font_id = d.data.segment.font_id;
            TEST_ASSERT_TRUE(k > 0);
        }
        if (d.kind != scripz_display_kind_glyph) continue;
        hwotf_glyph_bitmap b;
        hwotf_u8 px[64 * 64];
        const hwotf_u8 * pixels = px;
        if (hwotf_strike_count(otf) > 0)
        {
            if (hwotf_get_glyph_bitmap(otf, 0, d.data.glyph.id, &b) != hwotf_ok) continue;
            TEST_ASSERT_EQUAL(hwotf_ok, hwotf_unpack_glyph_bitmap(otf, 0, d.data.glyph.id, px, sizeof(px), KVG_NULL));
        }
        else
        {
            hwotf_u8 * out;
            hwotf_size need;
            TEST_ASSERT_EQUAL(hwotf_ok, hwotf_rasterize_pixels(otf, KVG_NULL, d.data.glyph.id, 100, 1, sizeof(buffer), buffer, &need, &b, &out));
            pixels = out;
        }
        const float pen_x = (float)ox + d.data.glyph.x + d.data.glyph.offset_x, pen_y = (float)oy + d.data.glyph.y + d.data.glyph.offset_y;
        for (int j = 0; j < b.height; j++)
        {
            for (int i = 0; i < b.width; i++)
            {
                if (pixels[j * b.width + i] < 128) continue;
                const float x0 = (pen_x + (float)((b.bearing_x + i) * (int)k)) * zoom, y0 = (pen_y + (float)((j - b.bearing_y) * (int)k)) * zoom;
                const int side = (int)((float)k * zoom);
                for (int y = 0; y < side; y++)
                {
                    for (int x = 0; x < side; x++)
                    {
                        const int tx = (int)x0 + x, ty = (int)y0 + y;
                        TEST_ASSERT_TRUE(tx >= 0 && ty >= 0 && tx < target_w && ty < target_h);
                        expected[(size_t)ty * target_w + tx] = 1.0f;
                    }
                }
            }
        }
        glyphs++;
    }
    TEST_ASSERT_TRUE(glyphs >= 4);

    no_stroke();
    fill_with(rgba(1.0f, 1.0f, 1.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_scale(zoom, zoom));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_text(text, (float)ox, (float)oy, kvg_anchor_top_left, scripz_align_left));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
    // (drawn as bitmaps: their entries cached)
    kvg__glyph_cache_map_iter iter;
    kvg__glyph_cache_map_entry_ptr e;
    kvg__glyph_cache_map_iter_init(&iter, &api->glyphs);
    kvg_u32 bitmaps = 0;
    while (kvg__glyph_cache_map_iter_next(&iter, &e)) bitmaps += e.value->state.kind == KVG__CACHE_BITMAP && e.key->font_id == font_id;
    TEST_ASSERT_TRUE(bitmaps >= 4u);
    end_frame_cleared();
    TEST_ASSERT_EQUAL(kvg_ok, api->last_error);
    float * const got = read_target();
    kvg_u32 off = 0;
    for (int y = 0; y < target_h; y++)
    {
        for (int x = 0; x < target_w; x++)
        {
            const float * const p = &got[((size_t)y * target_w + x) * 4];
            const float e = expected[(size_t)y * target_w + x];
            if (fabsf(p[3] - e) > 0.01f || fabsf(p[0] - e) > 0.01f)
            {
                if (off < 6) printf("%s %s %g x%g: pixel %d, %d is %g (expected %g)\n", backend_name, family, size, zoom, x, y, p[3], e);
                off++;
            }
        }
    }
    char message[160];
    snprintf(message, sizeof(message), "%s: %s at %g, x%g: %u pixels off", backend_name, family, size, zoom, off);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, off, message);
    free(got);
    free(expected);
    free(text_buffer);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

void test_pixel_text(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    const char * const files[2] = { "fonts/mxplus-ibm-bios/MxPlus_IBM_BIOS.ttf", "fonts/5by7/5by7.ttf" };
    for (int f = 0; f < 2; f++)
    {
        kvg_size len;
        void * const ttf = read_asset(files[f], &len);
        TEST_ASSERT_EQUAL(kvg_ok, kvg_add_font(ttf, len));
        free(ttf);
    }
    for (int k = 1; k <= 4; k++)
    {
        pixel_text_case("MxPlus IBM BIOS", 8.0f * (float)k, 1.0f, 3, 5);
        pixel_text_case("5by7", 10.0f * (float)k + 3.0f, 1.0f, 7, 2);
    }
    pixel_text_case("MxPlus IBM BIOS", 16.0f, 2.0f, 4, 3);
    pixel_text_case("5by7", 10.0f, 3.0f, 2, 1);
}

// A color bitmap font: UI.png's glyph sheet (light glyphs, dark shadows)
// built as a CBDT font, on the pixel grid at 1x to 3x and under 2x: each
// glyph pixel a k-by-k block of the sheet's color (premultiplied, linear)
static void color_text_case(const hwotf_u8 * const sheet, const kvg_u32 sheet_w, const float size, const float zoom, const int ox, const int oy)
{
    scripz_size required = 0;
    scripz_text * text = KVG_NULL;
    TEST_ASSERT_EQUAL(scripz_alloc, scripz_text_init(&text, 64 * 1024, 0, KVG_NULL, &required));
    void * const text_buffer = malloc(required);
    TEST_ASSERT_EQUAL(scripz_ok, scripz_text_init(&text, 64 * 1024, required, text_buffer, &required));
    scripz_api * const sz = kvg_get_text_builder();
    TEST_ASSERT_EQUAL(scripz_ok, scripz_begin(sz, text));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_set_family(sz, "UI Sheet"));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_set_size(sz, size));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_set_pixel_grid(sz, scripz_true));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_write(sz, "Ag{Q!"));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_end(sz));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_text_flow(text, 0.0f));

    // expected: each glyph's cell crop (its bitmap's place in the sheet: the
    // glyph's PNG decoded) at its pen
    float * const expected = calloc((size_t)target_w * target_h * 4, sizeof(float));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_display_iter_begin(api->display_iter, text, scripz_align_left));
    scripz_display d;
    hwotf_font * otf = KVG_NULL;
    scripz_u32 k = 0;
    int glyphs = 0;
    while (scripz_display_iter_next(api->display_iter, &d))
    {
        if (d.kind == scripz_display_kind_segment)
        {
            TEST_ASSERT_EQUAL(scripz_ok, scripz_fonts_get_font_otf(api->fonts, d.data.segment.font_id, &otf));
            k = d.data.segment.pixel_scale;
            TEST_ASSERT_TRUE(k > 0);
        }
        if (d.kind != scripz_display_kind_glyph) continue;
        hwotf_glyph_bitmap b;
        if (hwotf_get_glyph_bitmap(otf, 0, d.data.glyph.id, &b) != hwotf_ok) continue;
        TEST_ASSERT_EQUAL(hwotf_bitmap_png, b.format);
        static hwotf_u8 buffer[1 << 16];
        hwotf_size need;
        hwotf_u8 * rgba;
        hwotf_u32 w, h;
        TEST_ASSERT_EQUAL(hwotf_ok, hwotf_decode_png(b.data, b.data_len, buffer, sizeof(buffer), &need, &rgba, &w, &h));
        const float pen_x = (float)ox + d.data.glyph.x + d.data.glyph.offset_x, pen_y = (float)oy + d.data.glyph.y + d.data.glyph.offset_y;
        for (kvg_u32 j = 0; j < h; j++)
        {
            for (kvg_u32 i = 0; i < w; i++)
            {
                const hwotf_u8 * const s = rgba + ((size_t)j * w + i) * 4;
                if (s[3] == 0) continue;
                const float a = s[3] / 255.0f;
                float c[4];
                for (int q = 0; q < 3; q++) { const float v = s[q] / 255.0f; c[q] = (v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f)) * a; }
                c[3] = a;
                const float x0 = (pen_x + (float)((b.bearing_x + (int)i) * (int)k)) * zoom, y0 = (pen_y + (float)(((int)j - b.bearing_y) * (int)k)) * zoom;
                const int side = (int)((float)k * zoom);
                for (int y = 0; y < side; y++)
                {
                    for (int x = 0; x < side; x++) memcpy(&expected[((size_t)((int)y0 + y) * target_w + (int)x0 + x) * 4], c, sizeof(c));
                }
            }
        }
        glyphs++;
    }
    TEST_ASSERT_TRUE(glyphs >= 4);
    (void)sheet, (void)sheet_w;

    fill_with(rgba(1.0f, 1.0f, 1.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_scale(zoom, zoom));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_text(text, (float)ox, (float)oy, kvg_anchor_top_left, scripz_align_left));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
    end_frame_cleared();
    TEST_ASSERT_EQUAL(kvg_ok, api->last_error);
    float * const got = read_target();
    kvg_u32 off = 0;
    for (size_t i = 0; i < (size_t)target_w * target_h * 4; i++)
    {
        if (fabsf(got[i] - expected[i]) > 0.02f)
        {
            if (off < 6) printf("%s color %g x%g: pixel %d, %d channel %d is %g (expected %g)\n", backend_name, size, zoom, (int)(i / 4) % target_w, (int)(i / 4) / target_w, (int)(i % 4), got[i], expected[i]);
            off++;
        }
    }
    char message[160];
    snprintf(message, sizeof(message), "%s: color font at %g, x%g: %u channels off", backend_name, size, zoom, off);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, off, message);
    free(got);
    free(expected);
    free(text_buffer);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

void test_color_pixel_text(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    kvg_size png_len;
    void * const png = read_asset("texture-ui/UI.png", &png_len);
    hwotf_size need = 0;
    hwotf_u8 * sheet;
    hwotf_u32 w, h;
    TEST_ASSERT_EQUAL(hwotf_alloc, hwotf_decode_png(png, png_len, KVG_NULL, 0, &need, &sheet, &w, &h));
    void * const pixels = malloc(need);
    TEST_ASSERT_EQUAL(hwotf_ok, hwotf_decode_png(png, png_len, pixels, need, &need, &sheet, &w, &h));
    free(png);
    hwotf_u32 cps[256], n = 0;
    for (hwotf_u32 c = 29; c <= 126; c++) cps[n++] = c;
    hwotf_bitmap_glyph_in glyphs[256];
    hwotf_u32 count = 0;
    TEST_ASSERT_EQUAL(hwotf_ok, hwotf_grid_sheet_glyphs(&(hwotf_grid_sheet){
        .pixels = sheet, .width = (hwotf_u16)w, .height = (hwotf_u16)h, .channels = 4,
        .x = 770, .y = 2, .cell_width = 10, .cell_height = 13, .columns = 25, .baseline = 9,
        .codepoints = cps, .codepoint_count = n, .spacing = 1,
    }, glyphs, 256, &count));
    const hwotf_u8 * const pages[1] = { sheet };
    const hwotf_bitmap_font_in in = {
        .family = "UI Sheet", .line_height = 13, .base = 9, .glyphs = glyphs, .glyph_count = count,
        .pages = pages, .page_count = 1, .page_width = (hwotf_u16)w, .page_height = (hwotf_u16)h, .page_channels = 4,
    };
    hwotf_size size = 0;
    TEST_ASSERT_EQUAL(hwotf_alloc, hwotf_build_bitmap_font(&in, KVG_NULL, 0, &size));
    void * const font = malloc(size);
    TEST_ASSERT_EQUAL(hwotf_ok, hwotf_build_bitmap_font(&in, font, size, &size));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_add_font(font, size));
    free(font);
    no_stroke();
    for (int k = 1; k <= 3; k++) color_text_case(sheet, w, 13.0f * (float)k, 1.0f, 5, 3);
    color_text_case(sheet, w, 13.0f, 2.0f, 4, 2);
    free(pixels);
}

// Image pieces: a nine-slice of a crop of UI.png's stone panel (spritez.h's
// pieces), tiled, stretched and rounded, at 1x, 2x and 3x (its offset a
// fraction: snapped), pixel for pixel against nearest sampling done here
static float srgb_to_linear(const float v) { return v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f); }

// (texture: drawn from it, its rows bottom up when flip, else from image)
static const kvg_texture * pieces_texture;
static kvg_bool pieces_flip;

static void pieces_case(spritez_set * const sz, const spritez_u32 sprite, const hwotf_u8 * const crop, const int crop_w,
    const kvg_u32 image, const float zoom, const float tx, const float ty, const float w, const float h)
{
    spritez_piece sp[256];
    const spritez_size n = spritez_nine_slice(sz, sprite, 4.0f, 3.0f, w, h, sp, 256);
    TEST_ASSERT_TRUE(n > 0 && n <= 256);
    kvg_image_piece kp[256];
    for (spritez_size i = 0; i < n; i++) kp[i] = (kvg_image_piece){ sp[i].sx, sp[i].sy, sp[i].sw, sp[i].sh, sp[i].dx, sp[i].dy, sp[i].dw, sp[i].dh };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(tx, ty));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_scale(zoom, zoom));
    if (pieces_texture != KVG_NULL)
        TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_texture_pieces(pieces_texture, kp, n, kvg_quality_nearest, KVG_NULL, pieces_flip));
    else TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_image_pieces(image, kp, n, kvg_quality_nearest, KVG_NULL));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
    end_frame_cleared();
    TEST_ASSERT_EQUAL(kvg_ok, api->last_error);
    // expected: each piece's target pixels (its corners rounded to whole
    // pixels), each from its texel (nearest)
    float * const expected = calloc((size_t)target_w * target_h * 4, sizeof(float));
    for (spritez_size i = 0; i < n; i++)
    {
        const float X0 = floorf(tx + zoom * sp[i].dx + 0.5f), X1 = floorf(tx + zoom * (sp[i].dx + sp[i].dw) + 0.5f);
        const float Y0 = floorf(ty + zoom * sp[i].dy + 0.5f), Y1 = floorf(ty + zoom * (sp[i].dy + sp[i].dh) + 0.5f);
        for (int y = (int)Y0; y < (int)Y1; y++)
        {
            for (int x = (int)X0; x < (int)X1; x++)
            {
                const int u = (int)sp[i].sx + (int)floorf(((float)x + 0.5f - X0) / (X1 - X0) * sp[i].sw);
                const int v = (int)sp[i].sy + (int)floorf(((float)y + 0.5f - Y0) / (Y1 - Y0) * sp[i].sh);
                const hwotf_u8 * const t = crop + ((size_t)v * crop_w + u) * 4;
                const float a = t[3] / 255.0f;
                float * const e = &expected[((size_t)y * target_w + x) * 4];
                for (int c = 0; c < 3; c++) e[c] = srgb_to_linear(t[c] / 255.0f) * a;
                e[3] = a;
            }
        }
    }
    float * const got = read_target();
    kvg_u32 off = 0;
    for (size_t i = 0; i < (size_t)target_w * target_h * 4; i++)
    {
        if (fabsf(got[i] - expected[i]) > 0.01f)
        {
            if (off < 6) printf("%s pieces x%g: pixel %d, %d channel %d is %g (expected %g)\n", backend_name, zoom, (int)(i / 4) % target_w, (int)(i / 4) / target_w, (int)(i % 4), got[i], expected[i]);
            off++;
        }
    }
    char message[128];
    snprintf(message, sizeof(message), "%s: pieces at x%g: %u channels off", backend_name, zoom, off);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, off, message);
    free(got);
    free(expected);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

void test_image_pieces(void)
{
    // (a failed run's left set: drawn from the image again)
    pieces_texture = KVG_NULL, pieces_flip = kvg_false;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    kvg_size png_len;
    void * const png = read_asset("texture-ui/UI.png", &png_len);
    hwotf_size need = 0;
    hwotf_u8 * rgba;
    hwotf_u32 w, h;
    TEST_ASSERT_EQUAL(hwotf_alloc, hwotf_decode_png(png, png_len, KVG_NULL, 0, &need, &rgba, &w, &h));
    void * const buffer = malloc(need);
    TEST_ASSERT_EQUAL(hwotf_ok, hwotf_decode_png(png, png_len, buffer, need, &need, &rgba, &w, &h));
    free(png);
    // the stone panel's corner: 96 x 72 from (0, 200)
    enum { CW = 96, CH = 72 };
    static hwotf_u8 crop[CW * CH * 4];
    for (int y = 0; y < CH; y++) memcpy(crop + (size_t)y * CW * 4, rgba + ((size_t)(200 + y) * w) * 4, CW * 4);
    free(buffer);
    kvg_u32 image;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_image(CW, CH, &image));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_upload_image(image, kvg_pixel_format_rgba8_srgb, crop));
    // a 24 x 24 frame of it, insets 8, in each fill
    spritez_set * sz;
    const spritez_set_options so = { .max_images = 1, .max_sprites = 4, .max_frames = 1, .max_animations = 1, .names_capacity = 256 };
    TEST_ASSERT_EQUAL(spritez_ok, spritez_set_init_alloc(&sz, &so, &mems_system_allocator));
    TEST_ASSERT_EQUAL(spritez_ok, spritez_add_image(sz, "panel", CW, CH, KVG_NULL));
    spritez_u32 fills[3];
    const char * const names[3] = { "tile", "stretch", "round" };
    for (int f = 0; f < 3; f++)
    {
        TEST_ASSERT_EQUAL(spritez_ok, spritez_add_sprite(sz, &(spritez_sprite_desc){
            .name = names[f], .rect = { 30, 20, 24, 24 }, .slice_l = 8, .slice_t = 8, .slice_r = 8, .slice_b = 8, .fill = (spritez_u8)f,
        }, &fills[f]));
    }
    no_stroke();
    pieces_case(sz, fills[0], crop, CW, image, 1.0f, 0.0f, 0.0f, 70.0f, 45.0f);
    pieces_case(sz, fills[1], crop, CW, image, 1.0f, 0.0f, 0.0f, 70.0f, 45.0f);
    pieces_case(sz, fills[2], crop, CW, image, 1.0f, 0.0f, 0.0f, 70.0f, 45.0f);
    pieces_case(sz, fills[0], crop, CW, image, 2.0f, 2.0f, 4.0f, 60.0f, 44.0f);
    pieces_case(sz, fills[0], crop, CW, image, 3.0f, 0.4f, 1.6f, 40.0f, 40.0f);
    // the same from a texture (an engine's), its rows top down, then
    // bottom up (Unity's): the same pixels (the GPU's backends)
    if (kvg_get_backend() == kvg_backend_koi || kvg_get_backend() == kvg_backend_default)
    {
        // (the panel's top left corner: not the same upside down, as the
        // frames' middles are; tiled: a stretch's nearest texel at a tie
        // differs here from the expected's, images' too)
        spritez_u32 corner;
        TEST_ASSERT_EQUAL(spritez_ok, spritez_add_sprite(sz, &(spritez_sprite_desc){
            .name = "corner", .rect = { 0, 0, 24, 24 }, .slice_l = 8, .slice_t = 8, .slice_r = 8, .slice_b = 8, .fill = spritez_fill_tile,
        }, &corner));

        static hwotf_u8 flipped[CW * CH * 4];
        for (int y = 0; y < CH; y++) memcpy(flipped + (size_t)(CH - 1 - y) * CW * 4, crop + (size_t)y * CW * 4, CW * 4);
        for (int f = 0; f < 2; f++)
        {
            koi_texture * t = KVG_NULL;
            TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_create(koi_texture_desc(.format = KOI_FORMAT_RGBA8_UNORM_SRGB, .width = CW, .height = CH), &t));
            TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_write(t, 0, 0, f ? flipped : crop, 0));
            const kvg_texture texture = { .texture = t };
            pieces_texture = &texture, pieces_flip = f != 0;
            pieces_case(sz, fills[0], crop, CW, image, 1.0f, 0.0f, 0.0f, 70.0f, 45.0f);
            pieces_case(sz, corner, crop, CW, image, 1.0f, 0.0f, 0.0f, 70.0f, 45.0f);
            pieces_case(sz, corner, crop, CW, image, 2.0f, 2.0f, 4.0f, 60.0f, 44.0f);
            pieces_case(sz, fills[2], crop, CW, image, 3.0f, 0.4f, 1.6f, 40.0f, 40.0f);
            pieces_texture = KVG_NULL, pieces_flip = kvg_false;
            TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_device_synchronize());
            koi_texture_destroy(t);
        }
    }
    spritez_set_deinit_alloc(sz, &mems_system_allocator);
}

// every glyph entry resolved now has its mask: live, where it says
static void check_resolved_entries(void)
{
    kvg__glyph_cache_map_iter iter;
    kvg__glyph_cache_map_entry_ptr e;
    kvg__glyph_cache_map_iter_init(&iter, &api->glyphs);
    kvg_u32 resolved = 0;
    while (kvg__glyph_cache_map_iter_next(&iter, &e))
    {
        const kvg__glyph_entry * const g = e.value;
        if (g->generation != api->masks_generation || g->state.kind != kvg_cache_mask || g->state.id == KVG__CACHE_EMPTY) continue;
        const struct kvg__mask_cache_entry * const entry = kvg__mask_cache_get(api, g->state.id);
        TEST_ASSERT_NOT_NULL_MESSAGE(entry, "a resolved glyph's mask is gone");
        const kvg__atlas_allocation * const a = kvg__atlas_get_allocation(&api->masks, entry->mask_id);
        TEST_ASSERT_NOT_NULL(a);
        TEST_ASSERT_TRUE(a->rect.x == g->atlas[0] && a->rect.y == g->atlas[1] && a->rect.width == g->atlas[2] && a->rect.height == g->atlas[3]);
        resolved++;
    }
    TEST_ASSERT_TRUE(resolved > 0u);
}

static scripz_text * text_of(const char * const string, const float size, void ** const buffer)
{
    scripz_size required = 0;
    scripz_text * text = KVG_NULL;
    TEST_ASSERT_EQUAL(scripz_alloc, scripz_text_init(&text, 64 * 1024, 0, KVG_NULL, &required));
    *buffer = malloc(required);
    TEST_ASSERT_EQUAL(scripz_ok, scripz_text_init(&text, 64 * 1024, required, *buffer, &required));
    scripz_api * const sz = kvg_get_text_builder();
    TEST_ASSERT_EQUAL(scripz_ok, scripz_begin(sz, text));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_set_size(sz, size));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_write(sz, string));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_end(sz));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_text_flow(text, 0.0f));
    return text;
}

// the frame's pixels in rows [0, rows) (other text drawn below them first)
static float * text_frame(const scripz_text * const text, const scripz_text * const other, const int rows)
{
    no_stroke();
    fill_with(rgba(0.9f, 0.4f, 0.1f, 0.8f));
    if (other != KVG_NULL) TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_text(other, 10.0f, (float)rows + 10.0f, kvg_anchor_top_left, scripz_align_left));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_text(text, 10.25f, 8.0f, kvg_anchor_top_left, scripz_align_left));
    check_resolved_entries();
    end_frame_cleared();
    TEST_ASSERT_EQUAL(kvg_ok, api->last_error);
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    float * const pixels = read_target();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    for (size_t i = (size_t)rows * target_w * 4; i < (size_t)target_w * target_h * 4; i++) pixels[i] = 0.0f;
    return pixels;
}

// (tolerance: masks made again elsewhere in the atlas rasterize a hair
// differently)
static void same_pixels(const float * const a, const float * const b, const float tolerance, const char * const what)
{
    kvg_u32 wrong = 0;
    for (size_t i = 0; i < (size_t)target_w * target_h * 4; i++) wrong += fabsf(a[i] - b[i]) > tolerance;
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, wrong, what);
}

// Glyphs drawn from their resolved masks (their glyph entries) look as the
// first time, and after their masks go (evicted, their atlas space taken by
// others') or the glyph cache starts over, they're resolved again.
void test_text_resolved_masks(void)
{
    kvg_size len;
    void * const ttf = read_asset("fonts/IBM_Plex_Mono/IBMPlexMono-Regular.ttf", &len);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_add_font(ttf, len));
    free(ttf);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_default_font_family("IBM Plex Mono"));
    void * buffers[2];
    scripz_text * const text = text_of("ABBA gag ABBA", 28.0f, &buffers[0]);
    scripz_text * const other = text_of("WXYZ qmw WXYZ", 28.0f, &buffers[1]);
    const int rows = 60;

    float * const first = text_frame(text, KVG_NULL, rows);
    TEST_ASSERT_TRUE(count_pixels(first, 0, 0, target_w, rows, 0.9f, 0.4f, 0.1f) > 200u);
    const kvg_u32 generation = api->masks_generation;
    float * const again = text_frame(text, KVG_NULL, rows);
    same_pixels(first, again, 0.0f, "drawn from resolved masks");
    TEST_ASSERT_EQUAL_UINT32(generation, api->masks_generation);

    // every mask evicted (61 frames unused), and others in their atlas space
    api->epoch += 61u;
    kvg__mask_cache_maintain(api, 60u);
    TEST_ASSERT_TRUE(api->masks_generation != generation);
    float * const evicted = text_frame(text, other, rows);
    same_pixels(first, evicted, 1.0f / 255.0f, "after the masks were evicted");

    kvg__glyph_cache_map_reset(&api->glyphs);
    float * const reset = text_frame(text, other, rows);
    same_pixels(first, reset, 1.0f / 255.0f, "after the glyph cache started over");

    // freed in the frame that resolved them (their entries' epoch current),
    // others in their atlas space, then drawn again
    no_stroke();
    fill_with(rgba(0.9f, 0.4f, 0.1f, 0.8f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_text(text, 10.25f, (float)rows + 70.0f, kvg_anchor_top_left, scripz_align_left));
    const kvg_u32 resolved = api->masks_generation;
    for (kvg_size slot = 0; slot < api->options.max_masks; slot++)
    {
        const struct kvg__mask_cache_entry * const entry = &api->mask_cache[slot];
        if (entry->mask_id != KVG__MASK_CACHE_FREE) kvg__mask_cache_free(api, (kvg_u64)slot | (kvg_u64)entry->generation << 32u);
    }
    TEST_ASSERT_TRUE(api->masks_generation != resolved);
    float * const freed = text_frame(text, other, rows);
    same_pixels(first, freed, 1.0f / 255.0f, "after the masks were freed in the frame");
    free(freed);

    free(first);
    free(again);
    free(evicted);
    free(reset);
    free(buffers[0]);
    free(buffers[1]);
}

// "ABCDEFGH" upright, red, outlined in green when stroked, with masks for
// two glyphs only: what kvg_draw_text says
static kvg_result draw_glyphs_past_masks(const kvg_feature features, const kvg_bool stroked)
{
    release_api();
    max_masks = 2;
    init_api(default_format);
    max_masks = 0;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    kvg_size len;
    void * const ttf = read_asset("fonts/IBM_Plex_Mono/IBMPlexMono-Regular.ttf", &len);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_add_font(ttf, len));
    free(ttf);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_default_font_family("IBM Plex Mono"));
    scripz_size required = 0;
    scripz_text * text = KVG_NULL;
    TEST_ASSERT_EQUAL(scripz_alloc, scripz_text_init(&text, 16 * 1024, 0, KVG_NULL, &required));
    void * const text_buffer = malloc(required);
    TEST_ASSERT_EQUAL(scripz_ok, scripz_text_init(&text, 16 * 1024, required, text_buffer, &required));
    scripz_api * const sz = kvg_get_text_builder();
    TEST_ASSERT_EQUAL(scripz_ok, scripz_begin(sz, text));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_set_size(sz, 40.0f));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_write(sz, "ABCDEFGH"));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_end(sz));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_text_flow(text, 0.0f));

    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_feature(features, kvg_true));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(1.0f, 0.0f, 0.0f, 1.0f)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = stroked ? 2.0f : 0.0f }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_color(rgba(0.0f, 1.0f, 0.0f, 1.0f)));
    const kvg_result drawn = kvg_draw_text(text, 10.0f, 10.0f, kvg_anchor_top_left, scripz_align_left);
    free(text_buffer);
    return drawn;
}

// Glyphs past the mask atlas: an error by default (no abort, the frame
// says so); drawn from windfoils (fills) or as paths (fills and outlines)
// when the scope's features allow it.
void test_text_glyph_fallbacks(void)
{
    TEST_ASSERT_NOT_EQUAL(kvg_ok, draw_glyphs_past_masks(0u, kvg_false));
    TEST_ASSERT_NOT_EQUAL(kvg_ok, api->last_error);
    api->last_error = kvg_ok;

    // windfoils for fills, but an outline has no fallback to them
    TEST_ASSERT_EQUAL(kvg_ok, draw_glyphs_past_masks(kvg_feature_glyph_fallback_wind, kvg_false));
    end_frame_cleared();
    TEST_ASSERT_EQUAL(kvg_ok, api->last_error);
    float * pixels = read_target();
    const kvg_u32 wind_red = count_pixels(pixels, 0, 0, 320, 80, 1.0f, 0.0f, 0.0f);
    TEST_ASSERT_TRUE(wind_red > 400u);
    free(pixels);
    TEST_ASSERT_NOT_EQUAL(kvg_ok, draw_glyphs_past_masks(kvg_feature_glyph_fallback_wind, kvg_true));
    api->last_error = kvg_ok;

    // paths for both
    TEST_ASSERT_EQUAL(kvg_ok, draw_glyphs_past_masks(kvg_feature_glyph_fallback_path, kvg_true));
    end_frame_cleared();
    TEST_ASSERT_EQUAL(kvg_ok, api->last_error);
    pixels = read_target();
    TEST_ASSERT_TRUE(count_pixels(pixels, 0, 0, 320, 80, 1.0f, 0.0f, 0.0f) > 200u);
    TEST_ASSERT_TRUE(count_pixels(pixels, 0, 0, 320, 80, 0.0f, 1.0f, 0.0f) > 200u);
    // the last glyph (past the masks) is there too
    TEST_ASSERT_TRUE(count_pixels(pixels, 150, 0, 320, 80, 1.0f, 0.0f, 0.0f) > 40u);
    free(pixels);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

// Coarse over several bins (KVG__BIN_TILES_X x KVG__BIN_TILES_Y wide tiles)
// and chunks of draws: translucent shapes everywhere, hundreds piled on one
// spot (their wide tiles' commands jump to more words, and those grow), and
// an opaque rect covering whole wide tiles part way through.
void test_coarse_bins(void)
{
    release_api();
    target_w = 1300;
    target_h = 300;
    init_api(default_format);
    no_stroke();
    for (int i = 0; i < 300; i++)
    {
        const kvg_color fill = rgba((float)(i % 7) / 6.0f, (float)(i % 5) / 4.0f, (float)(i % 3) / 2.0f, 0.6f);
        fill_with(fill);
        record_color(fill);
        circle(20.0f + (float)(i * 37 % 1260), 20.0f + (float)(i * 53 % 260), 6.0f + (float)(i % 9));
    }
    const kvg_color opaque = rgba(0.1f, 0.3f, 0.9f, 1.0f);
    fill_with(opaque);
    record_color(opaque);
    rect_path(256.0f, 40.0f, 856.0f, 120.0f);
    for (int i = 0; i < 400; i++)
    {
        const kvg_color fill = rgba((float)(i % 4) / 3.0f, 0.5f, (float)(i % 6) / 5.0f, 0.05f);
        fill_with(fill);
        record_color(fill);
        rect_path(500.0f + (float)(i % 10), 60.0f + (float)(i % 7), 900.0f - (float)(i % 13), 110.0f);
    }
    float * const pixels = draw_and_check();
    free(pixels);
    release_api();
    target_w = 320;
    target_h = 200;
    init_api(default_format);
}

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
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clear_viewport(rgba(0, 0, 0, 0)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
}

static void check_blank(void)
{
    float * const pixels = read_target();
    for (size_t i = 0; i < (size_t)target_w * target_h * 4; i++) TEST_ASSERT_EQUAL_FLOAT(0.0f, pixels[i]);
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
// same frame then draws.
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

// kvg_clear_viewport's color under a frame's draws (cleared as their pass
// begins), and replacing the last frame's
void test_end_frame_clear_under_draws(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clear_viewport(rgba(0.2f, 0.4f, 0.6f, 1)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(1, 0, 0, 1)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(10.0f, 10.0f, 40.0f, 30.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
    float * pixels = read_target();
    check_pixel(pixels, 20, 20, 1, 0, 0, 1);
    check_pixel(pixels, 100, 100, 0.2f, 0.4f, 0.6f, 1);
    free(pixels);

    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clear_viewport(rgba(0, 1, 0, 1)));
    fill_with(rgba(0, 0, 1, 1));
    rect_path(90.0f, 90.0f, 120.0f, 120.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
    pixels = read_target();
    check_pixel(pixels, 20, 20, 0, 1, 0, 1);
    check_pixel(pixels, 100, 100, 0, 0, 1, 1);
    free(pixels);
}

// kvg_clear_viewport clears the viewport only, under the frame's draws
// (in the viewport's coordinates); kvg_clear, between frames, all of it
void test_end_frame_clear_viewport(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clear(rgba(0, 0, 1, 1)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_viewport(32, 32, 64, 64));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clear_viewport(rgba(1, 0, 0, 1)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(0, 1, 0, 1)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(0.0f, 0.0f, 16.0f, 16.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
    float * pixels = read_target();
    check_pixel(pixels, 10, 10, 0, 0, 1, 1);
    check_pixel(pixels, 40, 40, 0, 1, 0, 1);
    check_pixel(pixels, 80, 80, 1, 0, 0, 1);
    check_pixel(pixels, 95, 95, 1, 0, 0, 1);
    check_pixel(pixels, 96, 96, 0, 0, 1, 1);
    check_pixel(pixels, 200, 100, 0, 0, 1, 1);
    free(pixels);

    TEST_ASSERT_EQUAL(kvg_ok, kvg_clear(rgba(1, 1, 1, 1)));
    pixels = read_target();
    check_pixel(pixels, 5, 5, 1, 1, 1, 1);
    check_pixel(pixels, 40, 40, 1, 1, 1, 1);
    check_pixel(pixels, 200, 100, 1, 1, 1, 1);
    free(pixels);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

// kvg_clear in a frame is an error, as is kvg_clear_viewport outside one
void test_clear_in_frame(void)
{
    TEST_ASSERT_EQUAL(kvg_error, kvg_clear(rgba(0, 0, 1, 1)));
}

void test_clear_viewport_between_frames(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
    TEST_ASSERT_EQUAL(kvg_error, kvg_clear_viewport(rgba(0, 0, 1, 1)));
}

// a frame without draws leaves the target as cleared
void test_end_frame_empty(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clear_viewport(rgba(0, 0, 0, 0)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
    TEST_ASSERT_EQUAL_UINT32(0, frame_stats().runs);
    check_blank();
}

/************** main ****************/

/************** the strip pool ****************/

// a run's locations grown: the strip pool's copy of the frame's coverage
// tags stays where it is in the pool (a pool with room for more locations
// isn't made again, and nothing copies them), and is still the frame's
void test_strip_pool_keeps_coverage_tags(void)
{
    for (int i = 0; i < 40; i++)
    {
        fill_with(rgba(0.1f * (float)(i % 10), 0.5f, 0.2f, 1));
        record_color(rgba(0.1f * (float)(i % 10), 0.5f, 0.2f, 1));
        circle(20.0f + 7.0f * (float)i, 60.0f, 6.0f);
    }
    free(draw_and_check());
    kvg__device * const device = &api->device;
    kvg__frame_buffers * const b = &device->buffers;
    const kvg_size bytes = kvg__coverage_tag_prefix_tag_words_n(b->info.draws_n) * sizeof(kvg_u32);
    kvg_u32 * const want = read_back(b->coverage_tags, bytes);
    // (more locations, a row at a time)
    for (int step = 0; step < 4; step++)
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg__device_alphas_reserve(device, ((kvg_size)device->alphas_rows + 1u) * KVG__ALPHAS_TEXTURE_WIDTH));
        TEST_ASSERT_EQUAL(kvg_ok, kvg__device_strip_pool(device));
        TEST_ASSERT_EQUAL_PTR_MESSAGE(b->strip_pool, b->strip_coverage_tags, backend_name);
        kvg_u32 * const got = read_back(b->strip_coverage_tags, bytes);
        TEST_ASSERT_EQUAL_MEMORY_MESSAGE(want, got, bytes, backend_name);
        free(got);
    }
    free(want);
}

/************** wind runs ****************/

static kvg_u32 coverage_tags_of(const kvg__coverage_tag kind)
{
    kvg_u32 n = 0;
    for (hwds_size i = 0; i < api->encoder.coverage_tags.len; i++)
    {
        if ((*kvg__coverage_tags_get(&api->encoder.coverage_tags, i) & kvg__coverage_tag_kind_mask) == kind) n++;
    }
    return n;
}

static kvg_projection plane_projection(float yaw, float pitch, float d);

// winds with one paint and one linear part, placed apart (in the shapes'
// units, before the scale), as text's glyphs are: a run, one draw; turned,
// another; in perspective, another. Each square's middle its color, a ring's
// hole none.
void test_wind_runs(void)
{
    windz_api * sapi = KVG_NULL;
    TEST_ASSERT_EQUAL(windz_ok, windz_api_init_alloc(&sapi, KVG_NULL, &mems_system_allocator));
    kvg_u64 square, ring;
    TEST_ASSERT_EQUAL(windz_ok, windz_begin(sapi, kvg_get_wind_bundle()));
    TEST_ASSERT_EQUAL(windz_ok, windz_begin_shape(sapi));
    wind_square(sapi, 0.0f, 0.0f, 10.0f, 10.0f);
    TEST_ASSERT_EQUAL(windz_ok, windz_end_shape(sapi, &square));
    TEST_ASSERT_EQUAL(windz_ok, windz_begin_shape(sapi));
    wind_square(sapi, 0.0f, 0.0f, 10.0f, 10.0f);
    wind_square(sapi, 3.0f, 7.0f, 7.0f, 3.0f);
    TEST_ASSERT_EQUAL(windz_ok, windz_end_shape(sapi, &ring));
    TEST_ASSERT_EQUAL(windz_ok, windz_end(sapi));
    no_stroke();

    kvg_transform scale = KVG_IDENTITY;
    kvg_transform_scale(&scale, 2.0f, 2.0f);
    fill_with(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    record_color(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    for (int i = 0; i < 6; i++)
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_wind(&(kvg_wind){ .transform = &scale, .x = 5.0f + 15.0f * (float)i, .y = 5.0f, .id = i % 2 ? ring : square }));
    }
    TEST_ASSERT_EQUAL_UINT32(1, coverage_tags_of(kvg__coverage_tag_winds));

    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(60.0f, 80.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_rotate(0.4f));
    fill_with(rgba(0.0f, 0.0f, 1.0f, 1.0f));
    record_color(rgba(0.0f, 0.0f, 1.0f, 1.0f));
    for (int i = 0; i < 4; i++)
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_wind(&(kvg_wind){ .transform = &scale, .x = 15.0f * (float)i, .y = 0.0f, .id = square }));
    }
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
    TEST_ASSERT_EQUAL_UINT32(2, coverage_tags_of(kvg__coverage_tag_winds));

    const kvg_projection p = plane_projection(0.5f, 0.2f, 500.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_projection(&p));
    fill_with(rgba(0.0f, 0.6f, 0.0f, 1.0f));
    record_color(rgba(0.0f, 0.6f, 0.0f, 1.0f));
    for (int i = 0; i < 5; i++)
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_wind(&(kvg_wind){ .transform = &scale, .x = 40.0f + 12.0f * (float)i, .y = 30.0f, .id = square }));
    }
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
    TEST_ASSERT_EQUAL_UINT32(3, coverage_tags_of(kvg__coverage_tag_winds));
    windz_api_deinit_alloc(sapi, &mems_system_allocator);

    read_winds();
    float * const pixels = draw_and_check();
    // (the first square 10 to 30, the ring 40 to 60 with its hole 46 to 54)
    check_pixel(pixels, 20, 20, 1, 0, 0, 1);
    check_pixel(pixels, 42, 20, 1, 0, 0, 1);
    check_pixel(pixels, 50, 20, 0, 0, 0, 0);
    check_pixel(pixels, 80, 20, 1, 0, 0, 1);
    // (the turned run's first square: its middle, (10, 10), turned)
    float tx = 10.0f, ty = 10.0f;
    kvg_transform turned = KVG_IDENTITY;
    kvg_transform_init_translate(&turned, 60.0f, 80.0f);
    kvg_transform_rotate(&turned, 0.4f);
    kvg_transform_apply_xy(&turned, &tx, &ty);
    check_pixel(pixels, (int)tx, (int)ty, 0, 0, 1, 1);
    float cx = 90.0f, cy = 70.0f;
    TEST_ASSERT_TRUE(kvg_projection_apply(&p, &cx, &cy));
    check_pixel(pixels, (int)cx, (int)cy, 0, 0.6f, 0, 1);
    free(pixels);
}

/************** perspective ****************/

// A plane seen by a camera at the origin looking down -z (60 degrees): its
// units (y down) about the target's center, turned by yaw about y then
// pitch about x, d in front; a unit a pixel when it faces the camera
static kvg_projection plane_projection(const float yaw, const float pitch, const float d)
{
    const float w = (float)target_w, h = (float)target_h;
    const float f = 1.0f / tanf(0.5f * 1.0471976f);
    const float scale = d / (0.5f * h * f);
    const float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch);
    // the plane's (x, y, 0, 1) in view space: rows of Rx Ry S T, then -d in z
    const float m[3][4] = {
        { cy * scale, 0.0f, 0.0f, -cy * scale * 0.5f * w },
        { sp * sy * scale, -cp * scale, 0.0f, -sp * sy * scale * 0.5f * w + cp * scale * 0.5f * h },
        { -cp * sy * scale, -sp * scale, 0.0f, cp * sy * scale * 0.5f * w + sp * scale * 0.5f * h - d },
    };
    // clip = P view (aspect w / h; near 1, far 10000), column-major
    const float a = h / w;
    const float n = 1.0f, fa = 10000.0f;
    float clip[4][4];
    for (int c = 0; c < 4; c++)
    {
        clip[0][c] = f * a * m[0][c];
        clip[1][c] = f * m[1][c];
        clip[2][c] = (fa + n) / (n - fa) * m[2][c] + (c == 3 ? 2.0f * fa * n / (n - fa) : 0.0f);
        clip[3][c] = -m[2][c];
    }
    float columns[16];
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) columns[c * 4 + r] = clip[r][c];
    kvg_projection p;
    kvg_projection_init(&p, columns, 0.0f, 0.0f, w, h);
    return p;
}

// a rect, a stroked curve and a gradient on a turned plane, and a floor
// running past the camera: the composite's, and a rect's pixels inside its
// corners' quad
void test_perspective(void)
{
    static kvg_color_stop stops[2] = { { 0.0f, { .c = { 1, 0, 0, 1 } } }, { 1.0f, { .c = { 0, 0, 1, 1 } } } };
    const kvg_projection floor_plane = plane_projection(0.2f, -1.35f, 120.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_projection(&floor_plane));
    fill_with(rgba(0, 0.5f, 0, 1));
    record_color(rgba(0, 0.5f, 0, 1));
    rect_path(-20000.0f, -20000.0f, 20000.0f, 20000.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());

    const kvg_projection p = plane_projection(0.6f, 0.25f, 500.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_projection(&p));
    // (a rect record in perspective)
    fill_with(rgba(1, 0.5f, 0, 1));
    record_color(rgba(1, 0.5f, 0, 1));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(40.0f, 40.0f, 100.0f, 80.0f));
    no_stroke();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_linear_gradient(&(kvg_linear_gradient){
        .line = { { 170, 0 }, { 290, 0 } }, .stops = { .len = 2, .stops = stops },
    }));
    record_painted();
    circle(230.0f, 100.0f, 55.0f);
    const kvg_stroke stroke = { .width = 6.0f, .join = kvg_join_round, .start_cap = kvg_cap_round, .end_cap = kvg_cap_round };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_none));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&stroke));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_color(rgba(0, 0, 1, 1)));
    record_color(rgba(0, 0, 1, 1));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(50.0f, 160.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_cubic_to(100.0f, 130.0f, 200.0f, 200.0f, 280.0f, 150.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());

    float * const pixels = draw_and_check();
    float q[4][2] = { { 40, 40 }, { 140, 40 }, { 140, 120 }, { 40, 120 } };
    for (int i = 0; i < 4; i++) TEST_ASSERT_TRUE(kvg_projection_apply(&p, &q[i][0], &q[i][1]));
    kvg_u32 inside = 0;
    for (int y = 0; y < target_h; y++)
    {
        for (int x = 0; x < target_w; x++)
        {
            const float cx = (float)x + 0.5f, cy = (float)y + 0.5f;
            kvg_bool in = kvg_true;
            float area = 0.0f;
            for (int i = 0; i < 4; i++) area += q[i][0] * q[(i + 1) % 4][1] - q[(i + 1) % 4][0] * q[i][1];
            for (int i = 0; i < 4 && in; i++)
            {
                const float ex = q[(i + 1) % 4][0] - q[i][0], ey = q[(i + 1) % 4][1] - q[i][1];
                const float d = (area > 0.0f ? 1.0f : -1.0f) * (ex * (cy - q[i][1]) - ey * (cx - q[i][0])) / sqrtf(ex * ex + ey * ey);
                in = d > 1.0f;
            }
            if (!in) continue;
            check_pixel(pixels, x, y, 1, 0.5f, 0, 1);
            inside++;
        }
    }
    TEST_ASSERT_TRUE(inside > 2000u);
    free(pixels);
}

// Filtered layers in perspective: a blurred layer's contents on the plane,
// its slice drawn back where they are (in the target's pixels, not through
// the plane again); a backdrop's, pushed in a projected scope, over what's
// under it where it is.
void test_layer_filter_projected(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    no_stroke();
    // under it, in pixels: a green square
    fill_with(rgba(0.0f, 1.0f, 0.0f, 1.0f));
    rect_path(240.0f, 150.0f, 290.0f, 190.0f);
    const kvg_projection plane = plane_projection(0.6f, 0.25f, 500.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_projection(&plane));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 0.5f }));
    fill_with(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    rect_path(40.0f, 40.0f, 140.0f, 120.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_backdrop_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 0.5f }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    float * const seen = read_target();
    // the plane's rect: its middle red, past its sides nothing
    const float at[3][2] = { { 90.0f, 80.0f }, { 20.0f, 80.0f }, { 90.0f, 150.0f } };
    for (int i = 0; i < 3; i++)
    {
        float x = at[i][0], y = at[i][1];
        TEST_ASSERT_TRUE(kvg_projection_apply(&plane, &x, &y));
        if (i == 0) check_pixel(seen, (int)x, (int)y, 1.0f, 0.0f, 0.0f, 1.0f);
        else check_pixel(seen, (int)x, (int)y, 0.0f, 0.0f, 0.0f, 0.0f);
    }
    // the green square where it was drawn
    check_pixel(seen, 265, 170, 0.0f, 1.0f, 0.0f, 1.0f);
    check_pixel(seen, 225, 170, 0.0f, 0.0f, 0.0f, 0.0f);
    free(seen);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

static void run_coarse_tests(void)
{
    RUN_TEST(test_layer_color_filters);
    RUN_TEST(test_draw_order_and_blending);
    RUN_TEST(test_scene);
    RUN_TEST(test_gradient_ramps_evicted);
    RUN_TEST(test_gradient_default_capacity);
    RUN_TEST(test_hdr_color);
    RUN_TEST(test_viewport);
    RUN_TEST(test_rgba8_target);
    RUN_TEST(test_gradients);
    RUN_TEST(test_images);
    RUN_TEST(test_external_textures);
    RUN_TEST(test_external_texture_array_layer);
    RUN_TEST(test_rects);
    RUN_TEST(test_shape_helpers);
    RUN_TEST(test_blurs);
    RUN_TEST(test_blur_corners);
    RUN_TEST(test_masks);
    RUN_TEST(test_mask_runs);
    RUN_TEST(test_winds);
    RUN_TEST(test_wind_star);
    RUN_TEST(test_mix_modes);
    RUN_TEST(test_layers);
    RUN_TEST(test_destructive_layer);
    RUN_TEST(test_blend_shader);
    RUN_TEST(test_clips);
    RUN_TEST(test_schedule_interleaves);
    RUN_TEST(test_render_targets);
    RUN_TEST(test_coarse_bins);
    RUN_TEST(test_perspective);
    RUN_TEST(test_wind_runs);
    RUN_TEST(test_pixel_text);
    RUN_TEST(test_color_pixel_text);
    RUN_TEST(test_image_pieces);
}

/************** stroke profiles ****************/

static void stroke_only(const kvg_stroke * const stroke, const kvg_color color)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_none));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(stroke));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_color(color));
    record_color(color);
}

static void line_path(const float x0, const float y0, const float x1, const float y1)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(x0, y0));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x1, y1));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
}

// a gentle curve, a corner and a line (no offset folds at these widths)
static void wave_path(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(30.0f, 60.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_cubic_to(80.0f, 10.0f, 140.0f, 110.0f, 200.0f, 60.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(260.0f, 150.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_quad_to(200.0f, 190.0f, 120.0f, 160.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
}

static float * next_frame_pixels(void)
{
    float * const pixels = draw_and_check();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    colors_n = 0;
    return pixels;
}

static kvg_bool covered(const float * const pixels, const int x, const int y)
{
    return pixels[((size_t)y * target_w + x) * 4 + 3] > 0.5f;
}

// A profile that's the same all along strokes as its width does (its
// sides flattened their own way: edges a hair apart); a taper from nothing;
// one side alone (the front, right of the way it runs on a y-down target);
// knots every period along a distance.
void test_stroke_profiles(void)
{
    const kvg_color white = rgba(1.0f, 1.0f, 1.0f, 1.0f);
    const kvg_stroke plain = { .width = 8.0f, .join = kvg_join_round, .start_cap = kvg_cap_round, .end_cap = kvg_cap_round, .miter_limit = 4.0f };
    stroke_only(&plain, white);
    wave_path();
    float * const a = next_frame_pixels();

    const kvg_stroke_knot even[] = { { 0.0f, 4.0f, 4.0f } };
    const kvg_stroke_profile even_profile = { .along = kvg_stroke_along_fraction, .knots_len = 1, .knots = even };
    kvg_stroke profiled = plain;
    profiled.profile = &even_profile;
    stroke_only(&profiled, white);
    wave_path();
    float * const b = next_frame_pixels();
    // (against the ideal: how far each pixel's centre is from the cubic, a
    // straight edge's box coverage there; the plain stroke's fit is checked
    // on the centre line, so it's further off where the curve is tight)
    float worst = 0.0f, worst_plain = 0.0f;
    for (int y = 20; y < 110; y++)
    {
        for (int x = 40; x < 190; x++)
        {
            float best = 1e9f;
            for (int k = 0; k <= 4000; k++)
            {
                const float t = (float)k / 4000.0f, m = 1.0f - t;
                const float cx = m * m * m * 30.0f + 3.0f * m * m * t * 80.0f + 3.0f * m * t * t * 140.0f + t * t * t * 200.0f;
                const float cy = m * m * m * 60.0f + 3.0f * m * m * t * 10.0f + 3.0f * m * t * t * 110.0f + t * t * t * 60.0f;
                best = fminf(best, hypotf(cx - ((float)x + 0.5f), cy - ((float)y + 0.5f)));
            }
            if (best < 2.5f || best > 6.5f) continue;
            const float ideal = fminf(fmaxf(4.5f - best, 0.0f), 1.0f);
            const size_t i = ((size_t)y * target_w + x) * 4 + 3;
            worst = fmaxf(worst, fabsf(b[i] - ideal));
            worst_plain = fmaxf(worst_plain, fabsf(a[i] - ideal));
        }
    }
    printf("%s: an even profile's edges off the ideal by %.3f at worst (the width's by %.3f)\n", backend_name, worst, worst_plain);
    // (a quarter pixel's tolerance, and the box's estimate an eighth off on a diagonal)
    TEST_ASSERT_TRUE_MESSAGE(worst < 0.3f, "an even profile's edges where they should be");
    free(a);
    free(b);

    // a taper: nothing at the start, 20 wide at the end
    const kvg_stroke_knot taper[] = { { 0.0f, 0.0f, 0.0f }, { 1.0f, 10.0f, 10.0f } };
    const kvg_stroke_profile taper_profile = { .along = kvg_stroke_along_fraction, .knots_len = 2, .knots = taper };
    kvg_stroke tapered = { .width = 1.0f, .profile = &taper_profile };
    stroke_only(&tapered, white);
    line_path(20.0f, 50.0f, 300.0f, 50.0f);
    // the right side alone, 6 from the centre
    const kvg_stroke_knot right[] = { { 0.0f, 0.0f, 6.0f } };
    const kvg_stroke_profile right_profile = { .along = kvg_stroke_along_fraction, .knots_len = 1, .knots = right };
    kvg_stroke one_side = { .width = 1.0f, .profile = &right_profile };
    stroke_only(&one_side, white);
    line_path(20.0f, 100.0f, 300.0f, 100.0f);
    // 2 from the centre, 8 at 20 along, every 40
    const kvg_stroke_knot bumps[] = { { 0.0f, 2.0f, 2.0f }, { 20.0f, 8.0f, 8.0f } };
    const kvg_stroke_profile bumps_profile = { .along = kvg_stroke_along_distance, .period = 40.0f, .knots_len = 2, .knots = bumps };
    kvg_stroke bumpy = { .width = 1.0f, .profile = &bumps_profile };
    stroke_only(&bumpy, white);
    line_path(20.0f, 150.0f, 300.0f, 150.0f);
    TEST_ASSERT_EQUAL(kvg_ok, api->last_error);
    float * const c = next_frame_pixels();
    // (the taper: about 0.7 from the centre at 40, about 9.3 at 280)
    TEST_ASSERT_FALSE(covered(c, 40, 52));
    TEST_ASSERT_TRUE(covered(c, 280, 57));
    TEST_ASSERT_FALSE(covered(c, 280, 61));
    // (one side: below the line, nothing above)
    TEST_ASSERT_TRUE(covered(c, 160, 104));
    TEST_ASSERT_FALSE(covered(c, 160, 98));
    // (bumps: 8 out at 20 along and every 40 after, 2 between)
    TEST_ASSERT_TRUE(covered(c, 40, 156));
    TEST_ASSERT_FALSE(covered(c, 60, 156));
    TEST_ASSERT_TRUE(covered(c, 80, 156));
    TEST_ASSERT_TRUE(covered(c, 60, 151));
    free(c);
}

// A profiled stroke wider than its curve is tight: its sides cross (h k > 1)
// and the evolutes fill what the normal sweeps, no holes inside.
void test_stroke_profile_evolutes(void)
{
    const kvg_color white = rgba(1.0f, 1.0f, 1.0f, 1.0f);
    const kvg_stroke_knot even[] = { { 0.0f, 14.0f, 14.0f } };
    const kvg_stroke_profile profile = { .along = kvg_stroke_along_fraction, .knots_len = 1, .knots = even };
    const kvg_stroke stroke = { .width = 1.0f, .profile = &profile, .join = kvg_join_round, .start_cap = kvg_cap_round, .end_cap = kvg_cap_round };
    stroke_only(&stroke, white);
    // a circle of 6 (its inner side 8 past the centre)
    circle(80.0f, 100.0f, 6.0f);
    // a tight hairpin
    stroke_only(&stroke, white);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(180.0f, 80.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_cubic_to(260.0f, 80.0f, 260.0f, 90.0f, 180.0f, 90.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
    float * const pixels = next_frame_pixels();
    kvg_u32 holes = 0;
    for (int y = 80; y < 121; y++)
    {
        for (int x = 60; x < 101; x++)
        {
            if (hypotf((float)x + 0.5f - 80.0f, (float)y + 0.5f - 100.0f) < 19.0f) holes += !covered(pixels, x, y);
        }
    }
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, holes, "the circle's stroke solid");
    // (between the hairpin's legs and around its turn)
    TEST_ASSERT_TRUE(covered(pixels, 200, 85));
    TEST_ASSERT_TRUE(covered(pixels, 235, 85));
    TEST_ASSERT_TRUE(covered(pixels, 245, 85));
    free(pixels);
}

static float * offset_frame_pixels(void)
{
    end_frame_cleared();
    TEST_ASSERT_EQUAL_UINT32(0, read_bump().failed);
    float * const pixels = read_target();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    colors_n = 0;
    return pixels;
}

// Offset shaders: one that tapers as a profile's knots do strokes as they
// do; a wave on one side (its parameters'); a nib's, thick where the path
// runs across and thin where it runs down (its tangent's); held to its
// widest; in a scene as drawn directly.
void test_stroke_offset_shader(void)
{
    static const char * const taper_source =
        "float kvg_stroke_offset(float x, float s, float length, koi_f32_2 tangent, int side, int at)\n"
        "{\n"
        "    return x * 10.0f;\n"
        "}\n";
    static const char * const wave_source =
        "float kvg_stroke_offset(float x, float s, float length, koi_f32_2 tangent, int side, int at)\n"
        "{\n"
        "    float w = koi_hook_load(params, at);\n"
        "    return side == 0 ? w * (1.5f + sinf(s * 6.2831853f / koi_hook_load(params, at + 1))) : 1.0f;\n"
        "}\n";
    static const char * const nib_source =
        "float kvg_stroke_offset(float x, float s, float length, koi_f32_2 tangent, int side, int at)\n"
        "{\n"
        "    return 1.0f + 7.0f * fabsf(tangent.x);\n"
        "}\n";
    static const char * const wide_source =
        "float kvg_stroke_offset(float x, float s, float length, koi_f32_2 tangent, int side, int at)\n"
        "{\n"
        "    return 100.0f;\n"
        "}\n";
    kvg_shader * taper = NULL;
    kvg_shader * wave = NULL;
    kvg_shader * nib = NULL;
    kvg_shader * wide = NULL;
    kvg_effect_error error;
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_offset_shader(taper_source, &taper, &error), error.message);
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_offset_shader(wave_source, &wave, &error), error.message);
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_offset_shader(nib_source, &nib, &error), error.message);
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_offset_shader(wide_source, &wide, &error), error.message);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    const kvg_color white = rgba(1.0f, 1.0f, 1.0f, 1.0f);

    // the taper: as knots, then as the shader
    const kvg_stroke_knot knots[] = { { 0.0f, 0.0f, 0.0f }, { 1.0f, 10.0f, 10.0f } };
    const kvg_stroke_profile by_knots = { .along = kvg_stroke_along_fraction, .knots_len = 2, .knots = knots };
    stroke_only(&(kvg_stroke){ .width = 1.0f, .profile = &by_knots }, white);
    wave_path();
    float * const a = offset_frame_pixels();
    const kvg_stroke_profile by_shader = { .along = kvg_stroke_along_fraction, .shader = taper, .widest = 10.0f };
    stroke_only(&(kvg_stroke){ .width = 1.0f, .profile = &by_shader }, white);
    wave_path();
    float * const b = offset_frame_pixels();
    // (its pieces flattened a few pixels at a time: their lines placed
    // otherwise, within the quarter pixel's tolerance)
    same_pixels(a, b, 0.3f, "a shader's taper as its knots'");
    free(a);
    free(b);

    // the wave (4 across, a period of 70) below a line, 1 above; the nib
    // along a square; the wide one held to 5
    static const float wave_params[2] = { 4.0f, 70.0f };
    const kvg_stroke_profile waved = { .along = kvg_stroke_along_distance, .shader = wave, .params = wave_params, .params_n = 2, .widest = 10.0f };
    stroke_only(&(kvg_stroke){ .width = 1.0f, .profile = &waved }, white);
    line_path(20.0f, 40.0f, 300.0f, 40.0f);
    const kvg_stroke_profile nibbed = { .along = kvg_stroke_along_distance, .shader = nib, .widest = 8.0f };
    stroke_only(&(kvg_stroke){ .width = 1.0f, .profile = &nibbed, .join = kvg_join_miter, .miter_limit = 4.0f }, white);
    rect_path(40.0f, 90.0f, 140.0f, 170.0f);
    const kvg_stroke_profile widened = { .along = kvg_stroke_along_fraction, .shader = wide, .widest = 5.0f };
    stroke_only(&(kvg_stroke){ .width = 1.0f, .profile = &widened }, white);
    line_path(180.0f, 130.0f, 300.0f, 130.0f);
    TEST_ASSERT_EQUAL(kvg_ok, api->last_error);
    float * const c = offset_frame_pixels();
    // (the wave: 4 x 2.5 = 10 below at 17.5 along, 4 x 0.5 = 2 at 52.5; 1 above)
    TEST_ASSERT_TRUE(covered(c, 37, 48));
    TEST_ASSERT_FALSE(covered(c, 72, 44));
    TEST_ASSERT_TRUE(covered(c, 72, 41));
    TEST_ASSERT_FALSE(covered(c, 160, 38));
    // (the nib: 8 each side of the top, 1 of the right side)
    TEST_ASSERT_TRUE(covered(c, 90, 96));
    TEST_ASSERT_TRUE(covered(c, 90, 84));
    TEST_ASSERT_FALSE(covered(c, 146, 130));
    TEST_ASSERT_FALSE(covered(c, 134, 130));
    // (the wide one: 5 each side, no further)
    TEST_ASSERT_TRUE(covered(c, 240, 134));
    TEST_ASSERT_FALSE(covered(c, 240, 136));
    TEST_ASSERT_FALSE(covered(c, 240, 124));

    // the same in a scene
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_scene());
    stroke_only(&(kvg_stroke){ .width = 1.0f, .profile = &waved }, white);
    line_path(20.0f, 40.0f, 300.0f, 40.0f);
    stroke_only(&(kvg_stroke){ .width = 1.0f, .profile = &nibbed, .join = kvg_join_miter, .miter_limit = 4.0f }, white);
    rect_path(40.0f, 90.0f, 140.0f, 170.0f);
    stroke_only(&(kvg_stroke){ .width = 1.0f, .profile = &widened }, white);
    line_path(180.0f, 130.0f, 300.0f, 130.0f);
    kvg_scene * scene = KVG_NULL;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_scene_alloc(KVG_NULL, &mems_system_allocator, &scene));
    // (a profile drawn first of the frame's own: the scene's after it)
    const kvg_stroke_profile other = { .along = kvg_stroke_along_fraction, .shader = taper, .widest = 10.0f };
    stroke_only(&(kvg_stroke){ .width = 1.0f, .profile = &other }, rgba(0.0f, 0.0f, 0.0f, 0.0f));
    line_path(0.0f, 0.0f, 1.0f, 0.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_scene(scene));
    float * const d = offset_frame_pixels();
    same_pixels(c, d, 1.0f / 255.0f, "a scene's offset shaders");
    kvg_scene_deinit_alloc(scene, &mems_system_allocator);
    free(c);
    free(d);
    kvg_delete_shader(taper);
    kvg_delete_shader(wave);
    kvg_delete_shader(nib);
    kvg_delete_shader(wide);
}

// Guide paths under path and tessellation shaders (their points moved, or
// tessellated, before they're flattened, as a drawn path's): a freeform
// gradient's color on the moved guide its own there (exact), where it was
// a blend with the point above it.
void test_guide_path_shaders(void)
{
    static const char * const move_source =
        "koi_f32_2 kvg_path_point(koi_f32_2 p, float s, float length, koi_f32_2 tangent, int at)\n"
        "{\n"
        "    return koi_f32_2_make(p.x, p.y + 60.0f);\n"
        "}\n";
    static const char * const tess_source =
        "int kvg_tess_size(koi_f32_2 p0, koi_f32_2 p1, koi_f32_2 p2, koi_f32_2 p3, float s, float len, float length, int i, int at)\n"
        "{\n"
        "    return i >= 0 ? 3 : 2;\n"
        "}\n"
        "koi_f32_2 kvg_tess_point(koi_f32_2 p0, koi_f32_2 p1, koi_f32_2 p2, koi_f32_2 p3, float s, float len, float length, int i, int n, int k, int at)\n"
        "{\n"
        "    // (its halves, straight, 60 down)\n"
        "    float t = ((float)i + (float)k / 3.0f) / (float)n;\n"
        "    koi_f32_2 q = koi_f32_2_add(p0, koi_f32_2_scale(koi_f32_2_sub(p3, p0), t));\n"
        "    return koi_f32_2_make(q.x, q.y + 60.0f);\n"
        "}\n";
    kvg_shader * move = NULL;
    kvg_shader * tess = NULL;
    kvg_effect_error error;
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_path_shader(move_source, &move, &error), error.message);
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_tessellation_shader(tess_source, &tess, &error), error.message);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    const kvg_freeform_stop colors[] = { { 0.0f, rgba(1.0f, 0.0f, 0.0f, 1.0f) }, { 1.0f, rgba(0.0f, 0.0f, 1.0f, 1.0f) } };
    const kvg_freeform_point above = { { 120.5f, 20.5f }, rgba(0.0f, 1.0f, 0.0f, 1.0f) };
    const kvg_shader * const shaders[2] = { move, tess };
    for (int i = 0; i < 2; i++)
    {
        const kvg_path_shading use = { .shader = shaders[i], .reach = 60.0f };
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_path_shading(&use));
        kvg_guide guide;
        TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_guide_path());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(20.5f, 100.5f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(220.5f, 100.5f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_end_guide_path(&guide));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_path_shading(NULL));
        const kvg_freeform_path path = { .guide = guide, .colors = colors, .colors_n = 2 };
        no_stroke();
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_non_zero));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_freeform_gradient(&(kvg_freeform_gradient){
            .mode = kvg_freeform_shepard, .points = &above, .points_n = 1, .paths = &path, .paths_n = 1 }));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(0.0f, 0.0f, 240.0f, 200.0f));
        TEST_ASSERT_EQUAL(kvg_ok, api->last_error);
        float * const px = offset_frame_pixels();
        // (on the moved guide, half way: its own color; where it was, green's too)
        const float * const on = &px[((size_t)160 * target_w + 120) * 4];
        const float * const was = &px[((size_t)100 * target_w + 120) * 4];
        char message[96];
        snprintf(message, sizeof(message), "%s: on (%.3f %.3f %.3f) was green %.3f", i == 0 ? "path shader" : "tessellation", on[0], on[1], on[2], was[1]);
        TEST_ASSERT_FLOAT_WITHIN_MESSAGE(0.02f, 0.5f, on[0], message);
        TEST_ASSERT_FLOAT_WITHIN_MESSAGE(0.02f, 0.0f, on[1], message);
        TEST_ASSERT_FLOAT_WITHIN_MESSAGE(0.02f, 0.5f, on[2], message);
        TEST_ASSERT_TRUE_MESSAGE(was[1] > 0.05f, message);
        free(px);
    }
    kvg_delete_shader(move);
    kvg_delete_shader(tess);
}

// Path shaders: a fill moved by its parameters; a fill and a stroke with
// shaders of their own (drawn as two, in a layer under an opacity); a
// wave across a line of short segments; a profile along a moved path (its
// lengths the moved path's); bounds as far as it says it reaches; in a
// scene as drawn directly.
void test_path_shaders(void)
{
    static const char * const move_source =
        "koi_f32_2 kvg_path_point(koi_f32_2 p, float s, float length, koi_f32_2 tangent, int at)\n"
        "{\n"
        "    return koi_f32_2_make(p.x + koi_hook_load(params, at), p.y + koi_hook_load(params, at + 1));\n"
        "}\n";
    static const char * const wave_source =
        "koi_f32_2 kvg_path_point(koi_f32_2 p, float s, float length, koi_f32_2 tangent, int at)\n"
        "{\n"
        "    float h = 8.0f * sinf(s * 6.2831853f / 80.0f);\n"
        "    return koi_f32_2_make(p.x - tangent.y * h, p.y + tangent.x * h);\n"
        "}\n";
    static const char * const stretch_source =
        "koi_f32_2 kvg_path_point(koi_f32_2 p, float s, float length, koi_f32_2 tangent, int at)\n"
        "{\n"
        "    return koi_f32_2_make(20.0f + (p.x - 20.0f) * 2.0f, p.y);\n"
        "}\n";
    kvg_shader * move = NULL;
    kvg_shader * wave = NULL;
    kvg_shader * stretch = NULL;
    kvg_effect_error error;
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_path_shader(move_source, &move, &error), error.message);
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_path_shader(wave_source, &wave, &error), error.message);
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_path_shader(stretch_source, &stretch, &error), error.message);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));

    // red: a square at 20, 20 moved 30 right and 10 down
    static const float by[2] = { 30.0f, 10.0f };
    const kvg_path_shading moved = { .shader = move, .params = by, .params_n = 2, .reach = 32.0f };
    no_stroke();
    fill_with(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_path_shading(&moved));
    rect_path(20.0f, 20.0f, 40.0f, 40.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_path_shading(NULL));
    // green filled where it is, its blue stroke moved 30 right (both at 0.5)
    static const float right[2] = { 30.0f, 0.0f };
    const kvg_path_shading stroke_moved = { .shader = move, .params = right, .params_n = 2, .reach = 30.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_opacity(0.5f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_non_zero));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(0.0f, 1.0f, 0.0f, 1.0f)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 4.0f }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_color(rgba(0.0f, 0.0f, 1.0f, 1.0f)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_path_shading(&stroke_moved));
    rect_path(120.0f, 20.0f, 160.0f, 60.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_path_shading(NULL));
    // white: a wave 8 across a line of 2-long segments at y 120
    const kvg_path_shading waved = { .shader = wave, .reach = 8.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_none));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 2.0f }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_color(rgba(1.0f, 1.0f, 1.0f, 1.0f)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_path_shading(&waved));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(20.0f, 120.0f));
    for (int i = 1; i <= 140; i++) TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(20.0f + 2.0f * (float)i, 120.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
    // white: a taper over a line stretched from 20..120 to 20..220 (its
    // length the stretched one's: 10 at the end, 5 halfway)
    const kvg_stroke_knot taper[] = { { 0.0f, 0.0f, 0.0f }, { 1.0f, 10.0f, 10.0f } };
    const kvg_stroke_profile taper_profile = { .along = kvg_stroke_along_fraction, .knots_len = 2, .knots = taper };
    const kvg_path_shading stretched = { .shader = stretch, .grow = 2.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 1.0f, .profile = &taper_profile }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_path_shading(&stretched));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(20.0f, 170.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(70.0f, 170.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(120.0f, 170.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_path_shading(NULL));
    TEST_ASSERT_EQUAL(kvg_ok, api->last_error);
    float * const c = offset_frame_pixels();
    check_pixel(c, 60, 40, 1.0f, 0.0f, 0.0f, 1.0f);
    check_pixel(c, 25, 25, 0.0f, 0.0f, 0.0f, 0.0f);
    // (the fill where it is, the stroke 30 right of it: at 150 the fill
    // alone; at 190, 40 the stroke's right side alone)
    check_pixel(c, 130, 40, 0.0f, 0.5f, 0.0f, 0.5f);
    check_pixel(c, 190, 40, 0.0f, 0.0f, 0.5f, 0.5f);
    check_pixel(c, 162, 40, 0.0f, 0.0f, 0.0f, 0.0f);
    // (the wave: 8 below at 20 along, 8 above at 60, on the line at 40)
    TEST_ASSERT_TRUE(covered(c, 40, 128));
    TEST_ASSERT_FALSE(covered(c, 40, 120));
    TEST_ASSERT_TRUE(covered(c, 80, 112));
    TEST_ASSERT_TRUE(covered(c, 60, 120));
    // (the taper: 5 out at 120, 10 at 215, none past 220)
    TEST_ASSERT_TRUE(covered(c, 120, 174));
    TEST_ASSERT_FALSE(covered(c, 120, 177));
    TEST_ASSERT_TRUE(covered(c, 215, 178));
    TEST_ASSERT_FALSE(covered(c, 226, 170));

    // a scene: its bounds as far as the shader reaches, drawn as directly
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_scene());
    no_stroke();
    fill_with(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_path_shading(&moved));
    rect_path(20.0f, 20.0f, 40.0f, 40.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_path_shading(NULL));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_opacity(0.5f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_non_zero));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(0.0f, 1.0f, 0.0f, 1.0f)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 4.0f }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_color(rgba(0.0f, 0.0f, 1.0f, 1.0f)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_path_shading(&stroke_moved));
    rect_path(120.0f, 20.0f, 160.0f, 60.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_none));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 2.0f }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_color(rgba(1.0f, 1.0f, 1.0f, 1.0f)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_path_shading(&waved));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(20.0f, 120.0f));
    for (int i = 1; i <= 140; i++) TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(20.0f + 2.0f * (float)i, 120.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 1.0f, .profile = &taper_profile }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_path_shading(&stretched));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(20.0f, 170.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(70.0f, 170.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(120.0f, 170.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_path_shading(NULL));
    kvg_scene * scene = KVG_NULL;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_scene_alloc(KVG_NULL, &mems_system_allocator, &scene));
    // (the moved fill, the stroke moved off its fill, the wave, the stretch)
    TEST_ASSERT_EQUAL_UINT32(4, (kvg_u32)scene->path_shaders.len);
    // (a shaded path of the frame's own first: the scene's after it)
    no_stroke();
    fill_with(rgba(0.0f, 0.0f, 0.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_path_shading(&moved));
    rect_path(300.0f, 190.0f, 301.0f, 191.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_path_shading(NULL));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_scene(scene));
    float * const d = offset_frame_pixels();
    same_pixels(c, d, 1.0f / 255.0f, "a scene's path shaders");
    kvg_scene_deinit_alloc(scene, &mems_system_allocator);
    free(c);
    free(d);

    // in a filtered layer: its extent as far as the shader reaches (a
    // square moved 100 right drawn there), or where the path is without
    static const float far_right[2] = { 100.0f, 0.0f };
    const kvg_path_shading far = { .shader = move, .params = far_right, .params_n = 2, .reach = 100.0f };
    const kvg_path_shading unsaid = { .shader = move, .params = far_right, .params_n = 2 };
    const kvg_filter blur = { .kind = kvg_filter_blur, .amount = 1.0f };
    no_stroke();
    fill_with(rgba(1.0f, 0.0f, 0.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_filter(&blur));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_path_shading(&far));
    rect_path(20.0f, 20.0f, 60.0f, 60.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_filter(&blur));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_path_shading(&unsaid));
    rect_path(20.0f, 120.0f, 60.0f, 160.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_path_shading(NULL));
    float * const e = offset_frame_pixels();
    check_pixel(e, 140, 40, 1.0f, 0.0f, 0.0f, 1.0f);
    // (unsaid: the layer's extent the square's own, where it isn't)
    TEST_ASSERT_FALSE(covered(e, 140, 140));
    free(e);
    kvg_delete_shader(move);
    kvg_delete_shader(wave);
    kvg_delete_shader(stretch);
}

#define TESS_SPLIT_SOURCE(N) \
    "int kvg_tess_size(koi_f32_2 p0, koi_f32_2 p1, koi_f32_2 p2, koi_f32_2 p3, float s, float len, float length, int i, int at)\n" \
    "{\n" \
    "    return i >= 0 ? 3 : " N ";\n" \
    "}\n" \
    "koi_f32_2 kvg_tess_point(koi_f32_2 p0, koi_f32_2 p1, koi_f32_2 p2, koi_f32_2 p3, float s, float len, float length, int i, int n, int k, int at)\n" \
    "{\n" \
    "    // the cubic's piece from t0 to t1, exactly\n" \
    "    float t0 = (float)i / (float)n;\n" \
    "    float t1 = (float)(i + 1) / (float)n;\n" \
    "    float t = k < 2 ? t0 : t1;\n" \
    "    float m = 1.0f - t;\n" \
    "    koi_f32_2 b = koi_f32_2_add(koi_f32_2_add(koi_f32_2_scale(p0, m * m * m), koi_f32_2_scale(p1, 3.0f * m * m * t)),\n" \
    "        koi_f32_2_add(koi_f32_2_scale(p2, 3.0f * m * t * t), koi_f32_2_scale(p3, t * t * t)));\n" \
    "    if (k == 0 || k == 3) return b;\n" \
    "    koi_f32_2 d = koi_f32_2_add(koi_f32_2_add(koi_f32_2_scale(koi_f32_2_sub(p1, p0), 3.0f * m * m), koi_f32_2_scale(koi_f32_2_sub(p2, p1), 6.0f * m * t)),\n" \
    "        koi_f32_2_scale(koi_f32_2_sub(p3, p2), 3.0f * t * t));\n" \
    "    float h = (t1 - t0) / 3.0f;\n" \
    "    return k == 1 ? koi_f32_2_add(b, koi_f32_2_scale(d, h)) : koi_f32_2_sub(b, koi_f32_2_scale(d, h));\n" \
    "}\n"

// a frame of paths: a circle filled and stroked, a wave stroked, a star
// filled, a square's outline (closed, miters)
static void tess_frame(const kvg_path_shading * const fill, const kvg_path_shading * const stroke)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_path_shading(fill));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_path_shading(stroke));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_non_zero));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(1.0f, 0.5f, 0.0f, 1.0f)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 3.0f, .join = kvg_join_round }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_color(rgba(0.0f, 0.5f, 1.0f, 1.0f)));
    circle(60.0f, 60.0f, 35.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_none));
    wave_path();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_even_odd));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 0.0f }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    for (int i = 0; i < 5; i++)
    {
        const float a = -1.5707963f + (float)i * 2.0f * 2.5132741f;
        if (i == 0) TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(250.0f + 40.0f * cosf(a), 60.0f + 40.0f * sinf(a)));
        else TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(250.0f + 40.0f * cosf(a), 60.0f + 40.0f * sinf(a)));
    }
    TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_none));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 4.0f, .join = kvg_join_miter, .miter_limit = 4.0f }));
    rect_path(230.0f, 130.0f, 300.0f, 185.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_path_shading(NULL));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_path_shading(NULL));
}

// Tessellation shaders: each segment split into 8 exact pieces draws as
// it was (fills, strokes, closed subpaths, joins); a zigzag along a line;
// a frame needing more than its stream holds grown and drawn again; a
// profile along a tessellated path; with path shaders and untouched paths
// beside; in a scene as directly.
void test_tessellation_shaders(void)
{
    static const char * const split_source = TESS_SPLIT_SOURCE("8");
    static const char * const many_source = TESS_SPLIT_SOURCE("3000");
    static const char * const zigzag_source =
        "int kvg_tess_size(koi_f32_2 p0, koi_f32_2 p1, koi_f32_2 p2, koi_f32_2 p3, float s, float len, float length, int i, int at)\n"
        "{\n"
        "    return i >= 0 ? 3 : (int)(len / 10.0f) + 1;\n"
        "}\n"
        "koi_f32_2 kvg_tess_point(koi_f32_2 p0, koi_f32_2 p1, koi_f32_2 p2, koi_f32_2 p3, float s, float len, float length, int i, int n, int k, int at)\n"
        "{\n"
        "    // straight lines, every other one's end 6 off the chord\n"
        "    int j = k == 0 ? i : i + 1;\n"
        "    float t = (float)j / (float)n;\n"
        "    float f = k == 1 ? 1.0f / 3.0f : k == 2 ? 2.0f / 3.0f : k == 0 ? 0.0f : 1.0f;\n"
        "    koi_f32_2 a = koi_f32_2_add(p0, koi_f32_2_scale(koi_f32_2_sub(p3, p0), (float)i / (float)n));\n"
        "    koi_f32_2 b = koi_f32_2_add(p0, koi_f32_2_scale(koi_f32_2_sub(p3, p0), (float)(i + 1) / (float)n));\n"
        "    koi_f32_2 d = koi_f32_2_normalize(koi_f32_2_sub(p3, p0));\n"
        "    koi_f32_2 up = koi_f32_2_make(-d.y * 6.0f, d.x * 6.0f);\n"
        "    if ((i & 1) == 0) b = koi_f32_2_add(b, up); else a = koi_f32_2_add(a, up);\n"
        "    if (j == n) b = p3;\n"
        "    if (i == 0) a = p0;\n"
        "    return koi_f32_2_add(a, koi_f32_2_scale(koi_f32_2_sub(b, a), f));\n"
        "}\n";
    kvg_shader * split = NULL;
    kvg_shader * many = NULL;
    kvg_shader * zigzag = NULL;
    kvg_effect_error error;
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_tessellation_shader(split_source, &split, &error), error.message);
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_tessellation_shader(many_source, &many, &error), error.message);
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_tessellation_shader(zigzag_source, &zigzag, &error), error.message);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));

    // as they are, then split into 8 (fill and stroke), then into 3000
    tess_frame(NULL, NULL);
    float * const a = offset_frame_pixels();
    const kvg_path_shading split_use = { .shader = split };
    tess_frame(&split_use, &split_use);
    float * const b = offset_frame_pixels();
    // (the wave's stroke where it turns tightest: the whole cubic's offset
    // fit half a pixel off there, its pieces' nearer)
    same_pixels(a, b, 0.5f, "each segment split into 8 as it was");
    const kvg_path_shading many_use = { .shader = many };
    tess_frame(&many_use, &many_use);
    float * const c = offset_frame_pixels();
    same_pixels(a, c, 0.5f, "each segment split into 3000 (its stream grown) as it was");
    printf("%s: the tessellated stream's capacity %u tags, %u points\n", backend_name, api->device.tess_tags_capacity, api->device.tess_points_capacity);
    TEST_ASSERT_TRUE(api->device.tess_tags_capacity >= 30000u);
    free(b);
    free(c);

    // the split fill beside an untouched stroke (the path drawn as two);
    // a zigzag along a line; a taper along the zigzag; the rest untouched
    tess_frame(&split_use, NULL);
    const kvg_path_shading zigzag_use = { .shader = zigzag, .reach = 6.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_path_shading(&zigzag_use));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 2.0f }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_color(rgba(1.0f, 1.0f, 1.0f, 1.0f)));
    line_path(20.0f, 150.0f, 200.0f, 150.0f);
    const kvg_stroke_knot taper[] = { { 0.0f, 0.0f, 0.0f }, { 1.0f, 4.0f, 4.0f } };
    const kvg_stroke_profile taper_profile = { .along = kvg_stroke_along_fraction, .knots_len = 2, .knots = taper };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 1.0f, .profile = &taper_profile }));
    line_path(20.0f, 185.0f, 200.0f, 185.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_path_shading(NULL));
    TEST_ASSERT_EQUAL(kvg_ok, api->last_error);
    float * const d = offset_frame_pixels();
    // (the paths as they were where the zigzags aren't)
    kvg_u32 off = 0;
    for (size_t i = 0; i < (size_t)target_w * 130u * 4u; i++) off += fabsf(a[i] - d[i]) > 0.5f;
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, off, "the split fill and the rest as they were");
    // (the zigzag: its pieces 9.5 long, the first's end 6 below the line
    // (the way d turned right runs, y down), the second's back on it)
    TEST_ASSERT_TRUE(covered(d, 30, 155));
    TEST_ASSERT_FALSE(covered(d, 30, 150));
    TEST_ASSERT_TRUE(covered(d, 22, 151));
    TEST_ASSERT_TRUE(covered(d, 38, 150));
    // (the tapered one along its zigzag (its lengths the zigzag's):
    // nothing at its start, near 8 across near its end)
    kvg_u32 at_start = 0, near_end = 0;
    for (int y = 170; y < 200; y++)
    {
        at_start += covered(d, 22, y);
        near_end += covered(d, 176, y);
    }
    TEST_ASSERT_EQUAL_UINT32(0, at_start);
    // (a column across a slant, at a join: wider than the stroke is)
    TEST_ASSERT_TRUE(near_end >= 7u && near_end <= 16u);

    // the same in a scene
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_scene());
    tess_frame(&split_use, NULL);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_path_shading(&zigzag_use));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 2.0f }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_color(rgba(1.0f, 1.0f, 1.0f, 1.0f)));
    line_path(20.0f, 150.0f, 200.0f, 150.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 1.0f, .profile = &taper_profile }));
    line_path(20.0f, 185.0f, 200.0f, 185.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_path_shading(NULL));
    kvg_scene * scene = KVG_NULL;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_scene_alloc(KVG_NULL, &mems_system_allocator, &scene));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_scene(scene));
    float * const e = offset_frame_pixels();
    same_pixels(d, e, 1.0f / 255.0f, "a scene's tessellation shaders");
    kvg_scene_deinit_alloc(scene, &mems_system_allocator);
    free(a);
    free(d);
    free(e);
    kvg_delete_shader(split);
    kvg_delete_shader(many);
    kvg_delete_shader(zigzag);
}

// Tessellation shaders' segments gone and of their own kinds: dashes (a
// line's every other segment gone: gaps, not joined across); a closed
// square's top gone (the rest open, no join across it); a subpath gone
// whole (its path's others drawn); a line made a line then a quad; in a
// scene as directly.
void test_tessellation_gaps_and_kinds(void)
{
    static const char * const dash_source =
        "int kvg_tess_size(koi_f32_2 p0, koi_f32_2 p1, koi_f32_2 p2, koi_f32_2 p3, float s, float len, float length, int i, int at)\n"
        "{\n"
        "    if (i >= 0) return 1;\n"
        "    int q = (int)(s / 20.0f + 0.5f);\n"
        "    return (q & 1) == 0 ? 1 : 0;\n"
        "}\n"
        "koi_f32_2 kvg_tess_point(koi_f32_2 p0, koi_f32_2 p1, koi_f32_2 p2, koi_f32_2 p3, float s, float len, float length, int i, int n, int k, int at)\n"
        "{\n"
        "    return k == 0 ? p0 : p3;\n"
        "}\n";
    static const char * const drop_source =
        "int kvg_tess_size(koi_f32_2 p0, koi_f32_2 p1, koi_f32_2 p2, koi_f32_2 p3, float s, float len, float length, int i, int at)\n"
        "{\n"
        "    if (i >= 0) return 3;\n"
        "    // (below 150: gone; along the top at 80: gone)\n"
        "    if (p0.y > 150.0f) return 0;\n"
        "    return p0.y < 81.0f && p3.y < 81.0f ? 0 : 1;\n"
        "}\n"
        "koi_f32_2 kvg_tess_point(koi_f32_2 p0, koi_f32_2 p1, koi_f32_2 p2, koi_f32_2 p3, float s, float len, float length, int i, int n, int k, int at)\n"
        "{\n"
        "    return k == 0 ? p0 : k == 1 ? p1 : k == 2 ? p2 : p3;\n"
        "}\n";
    static const char * const bend_source =
        "int kvg_tess_size(koi_f32_2 p0, koi_f32_2 p1, koi_f32_2 p2, koi_f32_2 p3, float s, float len, float length, int i, int at)\n"
        "{\n"
        "    // a line to halfway, then a quad 10 up at its middle\n"
        "    if (i < 0) return 2;\n"
        "    return i == 0 ? 1 : 2;\n"
        "}\n"
        "koi_f32_2 kvg_tess_point(koi_f32_2 p0, koi_f32_2 p1, koi_f32_2 p2, koi_f32_2 p3, float s, float len, float length, int i, int n, int k, int at)\n"
        "{\n"
        "    koi_f32_2 mid = koi_f32_2_scale(koi_f32_2_add(p0, p3), 0.5f);\n"
        "    if (i == 0) return k == 0 ? p0 : mid;\n"
        "    if (k == 0) return mid;\n"
        "    if (k == 2) return p3;\n"
        "    koi_f32_2 c = koi_f32_2_scale(koi_f32_2_add(mid, p3), 0.5f);\n"
        "    return koi_f32_2_make(c.x, c.y - 10.0f);\n"
        "}\n";
    kvg_shader * dash = NULL;
    kvg_shader * drop = NULL;
    kvg_shader * bend = NULL;
    kvg_effect_error error;
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_tessellation_shader(dash_source, &dash, &error), error.message);
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_tessellation_shader(drop_source, &drop, &error), error.message);
    TEST_ASSERT_EQUAL_MESSAGE(kvg_ok, kvg_create_tessellation_shader(bend_source, &bend, &error), error.message);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    const kvg_path_shading dash_use = { .shader = dash };
    const kvg_path_shading drop_use = { .shader = drop };
    const kvg_path_shading bend_use = { .shader = bend, .reach = 10.0f };

    for (int in_scene = 0; in_scene < 2; in_scene++)
    {
        if (in_scene) TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_scene());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_none));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_color(rgba(1.0f, 1.0f, 1.0f, 1.0f)));
        // dashes along a line of 20-long segments
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 4.0f, .join = kvg_join_round }));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_path_shading(&dash_use));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(20.0f, 40.0f));
        for (int i = 1; i <= 14; i++) TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(20.0f + 20.0f * (float)i, 40.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
        // a closed square (its top gone) and a triangle (gone whole)
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 4.0f, .join = kvg_join_miter, .miter_limit = 4.0f }));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_path_shading(&drop_use));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(40.0f, 80.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(100.0f, 80.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(100.0f, 140.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(40.0f, 140.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(200.0f, 155.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(260.0f, 155.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(230.0f, 170.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
        // a line, then a quad
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 2.0f }));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_path_shading(&bend_use));
        line_path(20.0f, 185.0f, 300.0f, 185.0f);
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_path_shading(NULL));
        if (in_scene)
        {
            kvg_scene * scene = KVG_NULL;
            TEST_ASSERT_EQUAL(kvg_ok, kvg_end_scene_alloc(KVG_NULL, &mems_system_allocator, &scene));
            TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_scene(scene));
            kvg_scene_deinit_alloc(scene, &mems_system_allocator);
        }
        TEST_ASSERT_EQUAL(kvg_ok, api->last_error);
        float * const c = offset_frame_pixels();
        // (dashes: the first segment, not the second, the third)
        TEST_ASSERT_TRUE(covered(c, 30, 40));
        TEST_ASSERT_FALSE(covered(c, 50, 40));
        TEST_ASSERT_TRUE(covered(c, 70, 40));
        TEST_ASSERT_FALSE(covered(c, 290, 40));
        // (the square: its sides and bottom, no top, no join across it)
        TEST_ASSERT_TRUE(covered(c, 100, 110));
        TEST_ASSERT_TRUE(covered(c, 70, 140));
        TEST_ASSERT_TRUE(covered(c, 40, 110));
        TEST_ASSERT_FALSE(covered(c, 70, 80));
        TEST_ASSERT_FALSE(covered(c, 40, 77));
        // (the triangle: gone)
        TEST_ASSERT_FALSE(covered(c, 230, 155));
        // (straight to halfway, then up 5 at the quad's middle)
        TEST_ASSERT_TRUE(covered(c, 90, 185));
        TEST_ASSERT_TRUE(covered(c, 230, 180));
        TEST_ASSERT_FALSE(covered(c, 230, 185));
        free(c);
    }
    kvg_delete_shader(dash);
    kvg_delete_shader(drop);
    kvg_delete_shader(bend);
}

// a frame of dashed strokes: a polyline's corners, a curve's round caps
// and dots (an odd pattern, offset back), closed ones (their first dash
// joining their last; one dash all round one), a pattern too fine, a
// filled one under an opacity
static void dash_frame(const kvg_bool lines, const kvg_bool curves)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_none));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_color(rgba(1.0f, 1.0f, 1.0f, 1.0f)));
    float a[] = { 14.0f, 6.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 4.0f, .join = kvg_join_miter, .miter_limit = 4.0f, .dashes = a, .dashes_len = 2 }));
    if (lines)
    {
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(15.0f, 20.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(100.0f, 20.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(100.0f, 60.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(40.0f, 45.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
    }
    float b[] = { 9.0f, 0.0f, 5.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 3.0f, .join = kvg_join_round, .start_cap = kvg_cap_round, .end_cap = kvg_cap_round,
        .dashes = b, .dashes_len = 3, .dash_offset = -4.0f }));
    if (curves) wave_path();
    float c[] = { 20.0f, 10.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 3.0f, .join = kvg_join_miter, .miter_limit = 4.0f, .dashes = c, .dashes_len = 2, .dash_offset = 5.0f }));
    if (lines) rect_path(130.0f, 100.0f, 190.0f, 140.0f);
    if (curves) circle(250.0f, 60.0f, 30.0f);
    float whole[] = { 1000.0f, 5.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 3.0f, .join = kvg_join_miter, .miter_limit = 4.0f, .dashes = whole, .dashes_len = 2 }));
    if (lines) rect_path(210.0f, 110.0f, 250.0f, 140.0f);
    float fine[] = { 0.001f, 0.001f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 2.0f, .dashes = fine, .dashes_len = 2 }));
    if (lines) line_path(20.0f, 190.0f, 120.0f, 190.0f);
    float d[] = { 8.0f, 8.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_opacity(0.6f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_non_zero));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(0.0f, 0.5f, 1.0f, 1.0f)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&(kvg_stroke){ .width = 4.0f, .dashes = d, .dashes_len = 2 }));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_color(rgba(1.0f, 0.2f, 0.0f, 1.0f)));
    if (lines) rect_path(270.0f, 120.0f, 310.0f, 180.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
}

// Dashes on the GPU draw as the CPU's do (their lengths exact rather than
// measured on lines: a dash's ends a hair apart on curves), in scenes too.
// the frame's lines (or curves) dashed on the CPU, then on the GPU
static void dash_frames(const kvg_bool lines, const kvg_bool curves, float ** const cpu, float ** const gpu)
{
    api->device.force_cpu_dashes = kvg_true;
    dash_frame(lines, curves);
    TEST_ASSERT_EQUAL_UINT32(0, (kvg_u32)api->encoder.stroke_dashes.len);
    *cpu = offset_frame_pixels();
    api->device.force_cpu_dashes = kvg_false;
    dash_frame(lines, curves);
    TEST_ASSERT_TRUE(api->encoder.stroke_dashes.len > 0u);
    *gpu = offset_frame_pixels();
}

void test_gpu_dashes(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    // (lines: measured exactly either way)
    float * cpu;
    float * gpu;
    dash_frames(kvg_true, kvg_false, &cpu, &gpu);
    kvg_u32 off = 0;
    for (size_t i = 0; i < (size_t)target_w * target_h * 4; i++) off += fabsf(cpu[i] - gpu[i]) > 0.25f;
    printf("%s: GPU dashes along lines vs the CPU's: %u channels past 0.25\n", backend_name, off);
    TEST_ASSERT_TRUE_MESSAGE(off <= 8u, "GPU dashes along lines as the CPU's");
    free(cpu);
    free(gpu);
    // (curves: the CPU's lengths a polyline's, a dash's ends a hair along)
    dash_frames(kvg_false, kvg_true, &cpu, &gpu);
    double cpu_sum = 0.0, gpu_sum = 0.0;
    for (size_t i = 0; i < (size_t)target_w * target_h; i++)
    {
        cpu_sum += cpu[i * 4 + 3];
        gpu_sum += gpu[i * 4 + 3];
    }
    printf("%s: GPU dashes along curves vs the CPU's: coverage %.1f vs %.1f\n", backend_name, gpu_sum, cpu_sum);
    TEST_ASSERT_TRUE_MESSAGE(fabs(gpu_sum - cpu_sum) <= 0.03 * cpu_sum, "GPU dashes along curves as the CPU's");
    free(cpu);
    api->device.force_cpu_dashes = kvg_false;
    dash_frame(kvg_true, kvg_true);
    float * const both = offset_frame_pixels();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_scene());
    dash_frame(kvg_true, kvg_true);
    kvg_scene * scene = KVG_NULL;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_scene_alloc(KVG_NULL, &mems_system_allocator, &scene));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_scene(scene));
    float * const drawn = offset_frame_pixels();
    same_pixels(both, drawn, 1.0f / 255.0f, "a scene's GPU dashes");
    kvg_scene_deinit_alloc(scene, &mems_system_allocator);
    free(gpu);
    free(both);
    free(drawn);
}

// A scene's profiled strokes drawn where it's drawn look as they do drawn
// directly (their profiles after the frame's own).
void test_stroke_profiles_in_scenes(void)
{
    const kvg_color red = rgba(1.0f, 0.0f, 0.0f, 1.0f);
    const kvg_color green = rgba(0.0f, 1.0f, 0.0f, 1.0f);
    const kvg_stroke_knot taper[] = { { 0.0f, 1.0f, 1.0f }, { 1.0f, 9.0f, 3.0f } };
    const kvg_stroke_profile taper_profile = { .along = kvg_stroke_along_fraction, .knots_len = 2, .knots = taper };
    const kvg_stroke_knot bumps[] = { { 0.0f, 2.0f, 2.0f }, { 15.0f, 6.0f, 6.0f } };
    const kvg_stroke_profile bumps_profile = { .along = kvg_stroke_along_distance, .period = 30.0f, .knots_len = 2, .knots = bumps };
    const kvg_stroke first = { .width = 1.0f, .profile = &taper_profile, .join = kvg_join_miter, .miter_limit = 4.0f };
    const kvg_stroke second = { .width = 1.0f, .profile = &bumps_profile };

    // directly: one of the frame's own first, then the two
    stroke_only(&second, green);
    line_path(10.0f, 20.0f, 310.0f, 20.0f);
    stroke_only(&first, red);
    wave_path();
    stroke_only(&second, green);
    line_path(20.0f, 180.0f, 300.0f, 120.0f);
    float * const direct = next_frame_pixels();

    // the two in a scene, after the same frame's own
    stroke_only(&second, green);
    line_path(10.0f, 20.0f, 310.0f, 20.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_scene());
    const kvg_size recorded = colors_n;
    stroke_only(&first, red);
    wave_path();
    stroke_only(&second, green);
    line_path(20.0f, 180.0f, 300.0f, 120.0f);
    kvg_scene * scene = KVG_NULL;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_scene_alloc(KVG_NULL, &mems_system_allocator, &scene));
    TEST_ASSERT_EQUAL_UINT32(2u + 2u * 2u, (kvg_u32)scene->stroke_profiles.len);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_scene(scene));
    TEST_ASSERT_EQUAL(recorded + 2u, colors_n);
    float * const drawn = next_frame_pixels();
    same_pixels(direct, drawn, 1.0f / 255.0f, "a scene's profiled strokes");
    kvg_scene_deinit_alloc(scene, &mems_system_allocator);
    free(direct);
    free(drawn);
}

int main(void)
{
    static char coarse_name[64];
    UNITY_BEGIN();
    RUN_TEST(test_blend_functions);
    RUN_TEST(test_blend_functions_hdr);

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
        RUN_TEST(test_rgba8_srgb_target);
        RUN_TEST(test_gradients);
        RUN_TEST(test_images);
        RUN_TEST(test_external_textures);
        RUN_TEST(test_external_texture_array_layer);
        RUN_TEST(test_rects);
        RUN_TEST(test_shape_helpers);
        RUN_TEST(test_blurs);
        RUN_TEST(test_blur_corners);
        RUN_TEST(test_masks);
        RUN_TEST(test_mask_runs);
        RUN_TEST(test_winds);
        RUN_TEST(test_wind_star);
        RUN_TEST(test_mix_modes);
        RUN_TEST(test_layers);
        RUN_TEST(test_destructive_layer);
        RUN_TEST(test_clips);
        RUN_TEST(test_schedule_interleaves);
        RUN_TEST(test_render_targets);
        RUN_TEST(test_end_frame_targets);
        RUN_TEST(test_layer_filter_blur);
        RUN_TEST(test_layer_filter_with_texture);
    RUN_TEST(test_layer_effect);
    RUN_TEST(test_layer_effect_params);
    RUN_TEST(test_shading);
    RUN_TEST(test_shading_params);
    RUN_TEST(test_coverage_shader);
    RUN_TEST(test_shader_lists);
    RUN_TEST(test_scene_shaders);
    RUN_TEST(test_blend_shader);
    RUN_TEST(test_scene_blend_shaders);
    RUN_TEST(test_layer_filter_projected);
        RUN_TEST(test_layer_color_filters);
        RUN_TEST(test_layer_filter_steps);
        RUN_TEST(test_layer_filter_morphology);
        RUN_TEST(test_layer_filter_color_matrix);
        RUN_TEST(test_layer_filter_convolve);
        RUN_TEST(test_layer_filter_lighting);
        RUN_TEST(test_cache);
        RUN_TEST(test_text);
        RUN_TEST(test_text_resolved_masks);
        RUN_TEST(test_text_glyph_fallbacks);
        RUN_TEST(test_pixel_text);
        RUN_TEST(test_color_pixel_text);
        RUN_TEST(test_image_pieces);
        RUN_TEST(test_stroke_profiles);
        RUN_TEST(test_stroke_profiles_in_scenes);
        RUN_TEST(test_stroke_profile_evolutes);
        RUN_TEST(test_stroke_offset_shader);
        RUN_TEST(test_path_shaders);
        RUN_TEST(test_guide_path_shaders);
        RUN_TEST(test_tessellation_shaders);
        RUN_TEST(test_tessellation_gaps_and_kinds);
        RUN_TEST(test_gpu_dashes);
        RUN_TEST(test_coarse_textures);
        RUN_TEST(test_end_frame_coarse_reruns);
        RUN_TEST(test_analytic_takes_no_alphas);
        RUN_TEST(test_end_frame_reruns);
        RUN_TEST(test_end_frame_next_frame);
        RUN_TEST(test_end_frame_empty);
        RUN_TEST(test_perspective);
        RUN_TEST(test_wind_runs);
        RUN_TEST(test_strip_pool_keeps_coverage_tags);
    RUN_TEST(test_end_frame_clear_under_draws);
    RUN_TEST(test_end_frame_clear_viewport);
    RUN_TEST(test_clear_in_frame);
    RUN_TEST(test_clear_viewport_between_frames);

        // the same frames with coarse rendering: fine in the render pass where
        // the backend reads attachments, and again as a kernel and a copy
        use_coarse = kvg_true;
        koi_limits limits;
        const kvg_bool pls = koi_context_get_limits(KVG_NULL, &limits) == KOI_SUCCESS &&
            limits.color_attachment_read != 0u && limits.pixel_local != 0u;
        const char * const name = backend_name;
        snprintf(coarse_name, sizeof(coarse_name), "%s (coarse%s)", name, pls ? ", in the render pass" : "");
        printf("pixel-local storage: %u bytes\n", pls ? limits.max_pixel_local_bytes : 0u);
        backend_name = coarse_name;
        printf("GPU backend: %s\n", backend_name);
        run_coarse_tests();
        if (pls)
        {
            use_compute_fine = kvg_true;
            snprintf(coarse_name, sizeof(coarse_name), "%s (coarse, kernel)", name);
            printf("GPU backend: %s\n", backend_name);
            run_coarse_tests();
            use_compute_fine = kvg_false;
        }
        use_coarse = kvg_false;
        koi_context_destroy(gpu);
    }
    else
    {
        printf("no GPU context with draws: draw tests skipped\n");
    }

    return UNITY_END();
}
