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
#define STB_TRUETYPE_IMPLEMENTATION

#include "koivg.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

// Brush encoding: the gradient ramp cache, the image atlas, and the per-frame
// brush table that indexed draws point into. Brushes are stored in their own
// space: the scope transform is not baked in.

static void * api_buffer;
static kvg_api * api;

// f16 bit patterns
enum
{
    H0 = 0x0000,
    H_HALF = 0x3800,
    H1 = 0x3c00,
};

void setUp(void)
{
    // koi's (no context: the encoder only; texture brushes take koi textures)
    const kvg_options options = {
        .backend = kvg_backend_koi,
        .path_capacity = 64 * 1024,
        .frame_capacity = 1024 * 1024,
        .max_scopes = 16,
        .gradients_capacity = 8,
        .gradient_color_stops_capacity = 256,
        .gradient_colors_capacity = 64 * 1024,
        .max_images = 8,
        .atlas_dimensions = { .x = 256, .y = 256 },
    };

    kvg_size required_size = 0;
    TEST_ASSERT_EQUAL(kvg_alloc, kvg_api_init(&api, &options, 0, KVG_NULL, &required_size));
    api_buffer = malloc(required_size);
    TEST_ASSERT_NOT_NULL(api_buffer);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_api_init(&api, &options, required_size, api_buffer, &required_size));
    kvg_set_api(api);

    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

void tearDown(void)
{
    kvg_set_api(KVG_NULL);
    free(api_buffer);
    api_buffer = KVG_NULL;
    api = KVG_NULL;
}

/************** helpers ****************/

static kvg_color rgba(const float r, const float g, const float b, const float a)
{
    return (kvg_color){ .s = { r, g, b, a } };
}

static kvg_color_stop red_blue[] = {
    { .offset = 0.0f, .color = { .s = { 1.0f, 0.0f, 0.0f, 1.0f } } },
    { .offset = 1.0f, .color = { .s = { 0.0f, 0.0f, 1.0f, 1.0f } } },
};

static kvg_color_stop green_white[] = {
    { .offset = 0.0f, .color = { .s = { 0.0f, 1.0f, 0.0f, 1.0f } } },
    { .offset = 1.0f, .color = { .s = { 1.0f, 1.0f, 1.0f, 1.0f } } },
};

static kvg_stops stops_of(kvg_color_stop * const stops, const kvg_u32 n)
{
    return (kvg_stops){ .len = n, .stops = stops };
}

#define STOPS(array) stops_of(array, (kvg_u32)(sizeof(array) / sizeof(array[0])))

static kvg_line line(const float x0, const float y0, const float x1, const float y1)
{
    return (kvg_line){ .p0 = { .x = x0, .y = y0 }, .p1 = { .x = x1, .y = y1 } };
}

static kvg_brush linear(const kvg_stops stops, const kvg_line l, const kvg_transform * const transform)
{
    const kvg_linear_gradient gradient = {
        .transform = transform,
        .extend = kvg_extend_repeat,
        .stops = stops,
        .line = l,
    };
    kvg_brush brush;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_linear_gradient_brush(&gradient, &brush));
    TEST_ASSERT_EQUAL(kvg_brush_kind_index, brush.kind);
    return brush;
}

static const kvg__brush_record * record_of(const kvg_brush brush)
{
    TEST_ASSERT_EQUAL(kvg_brush_kind_index, brush.kind);
    const kvg__brush_record * const record = kvg__brush_records_get(&api->encoder.brush_records, brush.data.index);
    TEST_ASSERT_NOT_NULL(record);
    return record;
}

// copies a brush's GPU struct out of the brush data stream
static void brush_data(const kvg_brush brush, void * const out, const kvg_size size)
{
    const kvg__brush_record * const record = record_of(brush);
    TEST_ASSERT_EQUAL(0, size % sizeof(koi_u32_4));
    for (kvg_size i = 0; i < size / sizeof(koi_u32_4); i++)
    {
        const koi_u32_4 * const word = kvg__brush_data_get(&api->encoder.brush_data, record->data_offset + i);
        TEST_ASSERT_NOT_NULL(word);
        memcpy((kvg_u8 *)out + i * sizeof(koi_u32_4), word, sizeof(koi_u32_4));
    }
}

static void assert_maps(const kvg_transform * const t, const float x, const float y, const float ex, const float ey)
{
    float tx = x, ty = y;
    kvg_transform_apply_xy(t, &tx, &ty);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, ex, tx);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, ey, ty);
}

static void fill_with(const kvg_brush brush)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_non_zero));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_brush(brush));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(0.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(1.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(1.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
}

static kvg__draw_tag draw_tag_at(const kvg_size i)
{
    const kvg__draw_tag * const tag = kvg__draw_tags_get(&api->encoder.draw_tags, i);
    TEST_ASSERT_NOT_NULL(tag);
    return *tag;
}

static kvg_u32 paint_at(const kvg_size i)
{
    const kvg_u32 * const word = kvg__draw_paints_get(&api->encoder.draw_paints, i);
    TEST_ASSERT_NOT_NULL(word);
    return *word;
}

// texel `step` of a ramp: four f16
static void ramp_texel(const kvg__gradient_ramp * const ramp, const kvg_u32 step, kvg_u16 out[4])
{
    TEST_ASSERT_TRUE(step < ramp->steps);
    memcpy(out, api->gradients.colors.items + ramp->byte_index + step * 8u, 8);
}

static void assert_texel(const kvg__gradient_ramp * const ramp, const kvg_u32 step,
    const kvg_u16 r, const kvg_u16 g, const kvg_u16 b, const kvg_u16 a)
{
    kvg_u16 t[4];
    ramp_texel(ramp, step, t);
    TEST_ASSERT_EQUAL_HEX16(r, t[0]);
    TEST_ASSERT_EQUAL_HEX16(g, t[1]);
    TEST_ASSERT_EQUAL_HEX16(b, t[2]);
    TEST_ASSERT_EQUAL_HEX16(a, t[3]);
}

static const kvg__gradient_ramp * cached_ramp(kvg_stops stops)
{
    const kvg_u32 * const index = kvg__gradient_cache_map_get(&api->gradients.map, stops);
    TEST_ASSERT_NOT_NULL(index);
    return &api->gradients.ramps[*index];
}

static void next_frame(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

/************** linear ****************/

static void check_color(const kvg_color c, const float r, const float g, const float b, const float a)
{
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, r, c.s.r);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, g, c.s.g);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, b, c.s.b);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, a, c.s.a);
}

// linear and sRGB inputs (alpha never encoded), 8-bit, and hues that wrap
void test_color_constructors(void)
{
    check_color(kvg_color_rgba(0.1f, 0.2f, 0.3f, 0.4f), 0.1f, 0.2f, 0.3f, 0.4f);
    check_color(kvg_color_srgba(0.5f, 1.0f, 0.04f, 0.5f), 0.21404f, 1.0f, 0.04f / 12.92f, 0.5f);
    check_color(kvg_color_rgba8(255, 0, 51, 128), 1.0f, 0.0f, 0.2f, 128.0f / 255.0f);
    check_color(kvg_color_srgba8(128, 255, 0, 255), 0.21586f, 1.0f, 0.0f, 1.0f);
    check_color(kvg_color_hsla(0.0f, 1.0f, 0.5f, 1.0f), 1.0f, 0.0f, 0.0f, 1.0f);
    check_color(kvg_color_hsla(120.0f, 1.0f, 0.5f, 1.0f), 0.0f, 1.0f, 0.0f, 1.0f);
    check_color(kvg_color_hsla(-120.0f, 1.0f, 0.5f, 1.0f), 0.0f, 0.0f, 1.0f, 1.0f);
    check_color(kvg_color_hsla(420.0f, 1.0f, 0.5f, 0.25f), 1.0f, 1.0f, 0.0f, 0.25f);
    check_color(kvg_color_hsla(30.0f, 0.0f, 0.25f, 1.0f), 0.25f, 0.25f, 0.25f, 1.0f);
    check_color(kvg_color_shsla(0.0f, 1.0f, 0.75f, 1.0f), 1.0f, 0.21404f, 0.21404f, 1.0f);
}

void test_linear_gradient_brush(void)
{
    const kvg_brush brush = linear(STOPS(red_blue), line(2.0f, 0.0f, 12.0f, 0.0f), KVG_NULL);

    const kvg__brush_record * const record = record_of(brush);
    TEST_ASSERT_EQUAL(kvg__brush_record_kind_linear_gradient, record->kind);
    TEST_ASSERT_EQUAL_UINT32(0, record->data_offset);
    TEST_ASSERT_TRUE(record->is_opaque);
    TEST_ASSERT_FALSE(record->is_hdr);

    kvg__gpu_linear_gradient data;
    brush_data(brush, &data, sizeof(data));
    // two stops expand to 512 steps; extend in the top two bits
    TEST_ASSERT_EQUAL_HEX32(512u | (kvg_u32)kvg_extend_repeat << 30u, data.width_extend);
    TEST_ASSERT_EQUAL_UINT32(0, data.gradient_start);
    // the gradient's line maps to (0, 0)-(1, 0)
    assert_maps(&data.transform, 2.0f, 0.0f, 0.0f, 0.0f);
    assert_maps(&data.transform, 12.0f, 0.0f, 1.0f, 0.0f);
    assert_maps(&data.transform, 7.0f, 0.0f, 0.5f, 0.0f);
}

void test_linear_gradient_draw_points_at_its_data(void)
{
    const kvg_brush a = linear(STOPS(red_blue), line(0.0f, 0.0f, 1.0f, 0.0f), KVG_NULL);
    const kvg_brush b = linear(STOPS(red_blue), line(0.0f, 0.0f, 2.0f, 0.0f), KVG_NULL);

    // each linear gradient is two vec4s of brush data
    TEST_ASSERT_EQUAL_UINT32(2, record_of(b)->data_offset);
    TEST_ASSERT_EQUAL_UINT64(4, api->encoder.brush_data.len);

    fill_with(a);
    fill_with(b);

    TEST_ASSERT_EQUAL_HEX32(
        kvg__draw_tag_linear_gradient,
        draw_tag_at(0) & (kvg__draw_tag_kind_mask | kvg__draw_tag_hdr | kvg__draw_tag_opacity)
    );
    TEST_ASSERT_EQUAL_UINT32(1, kvg__draw_tag_paint_size(draw_tag_at(0)));
    TEST_ASSERT_EQUAL_UINT32(0, paint_at(0));
    TEST_ASSERT_EQUAL_UINT32(2, paint_at(1));
}

void test_brush_space_ignores_the_scope_transform(void)
{
    const kvg_transform moved = KVG_TRANSLATE(5.0f, 0.0f);

    // the scope transform belongs to the geometry, not the brush
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(100.0f, 0.0f));
    const kvg_brush brush = linear(STOPS(red_blue), line(2.0f, 0.0f, 12.0f, 0.0f), &moved);

    kvg__gpu_linear_gradient data;
    brush_data(brush, &data, sizeof(data));
    // the brush's own transform is undone: its line now runs 7..17
    assert_maps(&data.transform, 7.0f, 0.0f, 0.0f, 0.0f);
    assert_maps(&data.transform, 17.0f, 0.0f, 1.0f, 0.0f);
}

void test_set_fill_linear_gradient_sets_the_brush(void)
{
    const kvg_linear_gradient gradient = {
        .stops = STOPS(red_blue),
        .line = line(0.0f, 0.0f, 1.0f, 0.0f),
    };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_linear_gradient(&gradient));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_linear_gradient(&gradient));

    kvg_brush fill, stroke;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_get_fill_brush(&fill));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_get_stroke_brush(&stroke));
    TEST_ASSERT_EQUAL(kvg_brush_kind_index, fill.kind);
    TEST_ASSERT_EQUAL_UINT32(0, fill.data.index);
    TEST_ASSERT_EQUAL_UINT32(1, stroke.data.index);

    // a saved brush can be put back without re-encoding it
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(1.0f, 0.0f, 0.0f, 1.0f)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_brush(fill));
    kvg_brush again;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_get_fill_brush(&again));
    TEST_ASSERT_EQUAL_UINT32(0, again.data.index);
    TEST_ASSERT_EQUAL_UINT64(2, api->encoder.brush_records.len);
}

/************** ramps ****************/

void test_gradient_ramp_contents(void)
{
    linear(STOPS(red_blue), line(0.0f, 0.0f, 1.0f, 0.0f), KVG_NULL);

    const kvg__gradient_ramp * const ramp = cached_ramp(STOPS(red_blue));
    TEST_ASSERT_EQUAL_UINT16(512, ramp->steps);
    TEST_ASSERT_EQUAL_UINT32(512 * 8, ramp->byte_len);
    assert_texel(ramp, 0, H1, H0, H0, H1);
    assert_texel(ramp, 511, H0, H0, H1, H1);

    // the ramp is premultiplied
    kvg_color_stop half_red[] = {
        { .offset = 0.0f, .color = { .s = { 1.0f, 0.0f, 0.0f, 0.5f } } },
        { .offset = 1.0f, .color = { .s = { 1.0f, 0.0f, 0.0f, 0.5f } } },
    };
    const kvg_brush brush = linear(STOPS(half_red), line(0.0f, 0.0f, 1.0f, 0.0f), KVG_NULL);
    TEST_ASSERT_FALSE(record_of(brush)->is_opaque);
    assert_texel(cached_ramp(STOPS(half_red)), 0, H_HALF, H0, H0, H_HALF);
}

void test_close_stops_get_more_steps(void)
{
    kvg_color_stop tight[] = {
        { .offset = 0.0f, .color = { .s = { 1.0f, 0.0f, 0.0f, 1.0f } } },
        { .offset = 0.001f, .color = { .s = { 0.0f, 1.0f, 0.0f, 1.0f } } },
        { .offset = 1.0f, .color = { .s = { 0.0f, 0.0f, 1.0f, 1.0f } } },
    };
    linear(STOPS(tight), line(0.0f, 0.0f, 1.0f, 0.0f), KVG_NULL);

    // 1 / 0.001 = 1000, rounded up to a power of two
    TEST_ASSERT_EQUAL_UINT16(1024, cached_ramp(STOPS(tight))->steps);

    kvg_color_stop tighter[] = {
        { .offset = 0.0f, .color = { .s = { 1.0f, 0.0f, 0.0f, 1.0f } } },
        // 1 / gap is just past 65536, so a u16 cast would wrap it to ~64
        { .offset = 1.0f / 65600.0f, .color = { .s = { 0.0f, 1.0f, 0.0f, 1.0f } } },
        { .offset = 1.0f, .color = { .s = { 0.0f, 0.0f, 1.0f, 1.0f } } },
    };
    linear(STOPS(tighter), line(0.0f, 0.0f, 1.0f, 0.0f), KVG_NULL);

    // capped at the largest LUT, not wrapped through the u16
    TEST_ASSERT_EQUAL_UINT16(4096, cached_ramp(STOPS(tighter))->steps);
}

void test_hdr_gradient_marks_the_draw(void)
{
    kvg_color_stop bright[] = {
        { .offset = 0.0f, .color = { .s = { 2.0f, 0.0f, 0.0f, 1.0f } } },
        { .offset = 1.0f, .color = { .s = { 0.0f, 0.0f, 1.0f, 1.0f } } },
    };
    const kvg_brush brush = linear(STOPS(bright), line(0.0f, 0.0f, 1.0f, 0.0f), KVG_NULL);
    TEST_ASSERT_TRUE(record_of(brush)->is_hdr);

    fill_with(brush);

    // HDR lives in the ramp: the draw is still one word
    TEST_ASSERT_TRUE(draw_tag_at(0) & kvg__draw_tag_hdr);
    TEST_ASSERT_EQUAL_UINT32(1, kvg__draw_tag_paint_size(draw_tag_at(0)));
}

void test_gradient_cache_dedupes_across_frames(void)
{
    const kvg_brush a = linear(STOPS(red_blue), line(0.0f, 0.0f, 1.0f, 0.0f), KVG_NULL);
    const kvg_brush b = linear(STOPS(red_blue), line(0.0f, 0.0f, 5.0f, 0.0f), KVG_NULL);
    TEST_ASSERT_EQUAL_UINT64(1, api->gradients.len);

    kvg__gpu_linear_gradient da, db;
    brush_data(a, &da, sizeof(da));
    brush_data(b, &db, sizeof(db));
    TEST_ASSERT_EQUAL_UINT32(da.gradient_start, db.gradient_start);

    // brushes are per frame, ramps are not
    next_frame();
    TEST_ASSERT_EQUAL_UINT64(0, api->encoder.brush_records.len);
    TEST_ASSERT_EQUAL_UINT64(0, api->encoder.brush_data.len);
    linear(STOPS(red_blue), line(0.0f, 0.0f, 1.0f, 0.0f), KVG_NULL);
    TEST_ASSERT_EQUAL_UINT64(1, api->gradients.len);

    // the cache owns a copy of the stops, so the caller's array can change
    kvg_color_stop mine[2];
    memcpy(mine, green_white, sizeof(mine));
    linear(STOPS(mine), line(0.0f, 0.0f, 1.0f, 0.0f), KVG_NULL);
    TEST_ASSERT_EQUAL_UINT64(2, api->gradients.len);
    mine[0].color = rgba(0.0f, 0.0f, 0.0f, 0.0f);
    linear(STOPS(green_white), line(0.0f, 0.0f, 1.0f, 0.0f), KVG_NULL);
    TEST_ASSERT_EQUAL_UINT64(2, api->gradients.len);
}

void test_unused_ramps_are_evicted_and_the_rest_compacted(void)
{
    linear(STOPS(red_blue), line(0.0f, 0.0f, 1.0f, 0.0f), KVG_NULL);
    linear(STOPS(green_white), line(0.0f, 0.0f, 1.0f, 0.0f), KVG_NULL);
    TEST_ASSERT_EQUAL_UINT32(512 * 8, cached_ramp(STOPS(green_white))->byte_index);

    kvg_u16 before[4];
    ramp_texel(cached_ramp(STOPS(green_white)), 100, before);

    // keep using green_white only
    while (api->epoch <= 121)
    {
        next_frame();
        linear(STOPS(green_white), line(0.0f, 0.0f, 1.0f, 0.0f), KVG_NULL);
    }

    TEST_ASSERT_EQUAL_UINT64(1, api->gradients.len);
    TEST_ASSERT_NULL(kvg__gradient_cache_map_get(&api->gradients.map, STOPS(red_blue)));

    // green_white moved down to the start, contents intact
    const kvg__gradient_ramp * const ramp = cached_ramp(STOPS(green_white));
    TEST_ASSERT_EQUAL_UINT32(0, ramp->byte_index);
    TEST_ASSERT_EQUAL_UINT64(512 * 8, api->gradients.colors.len);
    kvg_u16 after[4];
    ramp_texel(ramp, 100, after);
    TEST_ASSERT_EQUAL_HEX16_ARRAY(before, after, 4);

    const kvg_brush brush = linear(STOPS(green_white), line(0.0f, 0.0f, 1.0f, 0.0f), KVG_NULL);
    kvg__gpu_linear_gradient data;
    brush_data(brush, &data, sizeof(data));
    TEST_ASSERT_EQUAL_UINT32(0, data.gradient_start);
}

/************** radial and sweep ****************/

static kvg__gpu_radial_gradient radial(
    const kvg_point c0, const float r0,
    const kvg_point c1, const float r1
)
{
    const kvg_radial_gradient gradient = {
        .stops = STOPS(red_blue),
        .start_center = c0,
        .start_radius = r0,
        .end_center = c1,
        .end_radius = r1,
    };
    kvg_brush brush;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_radial_gradient_brush(&gradient, &brush));
    TEST_ASSERT_EQUAL(kvg__brush_record_kind_radial_gradient, record_of(brush)->kind);

    kvg__gpu_radial_gradient data;
    brush_data(brush, &data, sizeof(data));
    return data;
}

void test_radial_gradient_kinds(void)
{
    // concentric
    const kvg__gpu_radial_gradient concentric = radial(
        (kvg_point){ 5.0f, 5.0f }, 2.0f,
        (kvg_point){ 5.0f, 5.0f }, 6.0f
    );
    TEST_ASSERT_EQUAL_HEX32(kvg__radial_kind_radial, concentric.kind_swapped);
    assert_maps(&concentric.transform, 11.0f, 5.0f, 1.0f, 0.0f);
    TEST_ASSERT_EQUAL_FLOAT(1.5f, concentric.scale);
    TEST_ASSERT_EQUAL_FLOAT(-0.5f, concentric.bias);

    // equal radii: a strip
    const kvg__gpu_radial_gradient strip = radial(
        (kvg_point){ 0.0f, 0.0f }, 3.0f,
        (kvg_point){ 10.0f, 0.0f }, 3.0f
    );
    TEST_ASSERT_EQUAL_HEX32(kvg__radial_kind_strip, strip.kind_swapped);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.09f, strip.scaled_r0_draw_squared);

    // two-point conical
    const kvg__gpu_radial_gradient focal = radial(
        (kvg_point){ 0.0f, 0.0f }, 0.0f,
        (kvg_point){ 10.0f, 0.0f }, 5.0f
    );
    TEST_ASSERT_EQUAL_HEX32(kvg__radial_kind_focal, focal.kind_swapped & 3u);

    // four vec4s each
    TEST_ASSERT_EQUAL_UINT64(12, api->encoder.brush_data.len);
}

void test_sweep_gradient_brush(void)
{
    const kvg_sweep_gradient gradient = {
        .stops = STOPS(red_blue),
        .center = { 3.0f, 4.0f },
        .start_angle = 0.0f,
        .end_angle = 3.14159265f / 2.0f,
    };
    kvg_brush brush;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_sweep_gradient_brush(&gradient, &brush));
    TEST_ASSERT_EQUAL(kvg__brush_record_kind_sweep_gradient, record_of(brush)->kind);

    kvg__gpu_sweep_gradient data;
    brush_data(brush, &data, sizeof(data));
    assert_maps(&data.transform, 3.0f, 4.0f, 0.0f, 0.0f);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 2.0f / 3.14159265f, data.inv_angle_delta);

    fill_with(brush);
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_sweep_gradient, draw_tag_at(0) & kvg__draw_tag_kind_mask);
}

/************** images and textures ****************/

void test_image_brush(void)
{
    // a first image, so the one under test isn't at the atlas origin
    kvg_u32 first, id;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_image(128, 128, &first));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_image(64, 32, &id));
    const kvg__atlas_allocation * const allocation = kvg__atlas_get_allocation(&api->atlas, id);
    TEST_ASSERT_NOT_NULL(allocation);
    TEST_ASSERT_EQUAL_UINT32(64, allocation->rect.width);
    TEST_ASSERT_EQUAL_UINT32(32, allocation->rect.height);
    TEST_ASSERT_TRUE(allocation->rect.x > 0 || allocation->rect.y > 0);

    const kvg_bounds_u16 rect = { .min = { 8, 4 }, .max = { 24, 20 } };
    const kvg_tint tint = { .mode = kvg_tint_multiply, .color = { .s = { 1.0f, 0.0f, 0.0f, 0.5f } } };
    const kvg_image image = {
        .extend_x = kvg_extend_repeat,
        .extend_y = kvg_extend_reflect,
        .quality = kvg_quality_high,
        .image_id = id,
        .tint = &tint,
        .rect = &rect,
    };
    kvg_brush brush;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_image_brush(&image, &brush));
    TEST_ASSERT_EQUAL(kvg__brush_record_kind_image, record_of(brush)->kind);

    kvg__gpu_image data;
    brush_data(brush, &data, sizeof(data));
    TEST_ASSERT_EQUAL_HEX32(
        kvg_quality_high | kvg_extend_repeat << 2u | kvg_extend_reflect << 4u | (kvg_u32)allocation->layer << 6u,
        data.atlas_index
    );
    // the rect is relative to the image's place in the atlas
    TEST_ASSERT_EQUAL_HEX32(16u | 16u << 16u, data.size);
    TEST_ASSERT_EQUAL_HEX32((allocation->rect.y + 4u) | (allocation->rect.x + 8u) << 16u, data.offset);
    // premultiplied, truncated: 0.5 -> 127
    TEST_ASSERT_EQUAL_HEX32(0x7f00007fu, data.tint_color);
    TEST_ASSERT_EQUAL_HEX32(kvg_tint_multiply, data.tint_mode);

    fill_with(brush);
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_image, draw_tag_at(0) & kvg__draw_tag_kind_mask);
}

void test_image_rect_is_offset_by_the_atlas_position(void)
{
    const kvg_u32 sizes[][2] = { { 128, 128 }, { 64, 32 }, { 128, 64 }, { 32, 32 } };
    const kvg_bounds_u16 rect = { .min = { 3, 2 }, .max = { 13, 7 } };
    kvg_bool seen_x = kvg_false, seen_y = kvg_false;

    for (kvg_size i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++)
    {
        kvg_u32 id;
        TEST_ASSERT_EQUAL(kvg_ok, kvg_create_image(sizes[i][0], sizes[i][1], &id));
        const kvg__atlas_allocation * const allocation = kvg__atlas_get_allocation(&api->atlas, id);
        seen_x |= allocation->rect.x > 0;
        seen_y |= allocation->rect.y > 0;

        const kvg_image image = { .image_id = id, .rect = &rect };
        kvg_brush brush;
        TEST_ASSERT_EQUAL(kvg_ok, kvg_create_image_brush(&image, &brush));
        kvg__gpu_image data;
        brush_data(brush, &data, sizeof(data));
        TEST_ASSERT_EQUAL_HEX32((allocation->rect.y + 2u) | (allocation->rect.x + 3u) << 16u, data.offset);
        TEST_ASSERT_EQUAL_HEX32(5u | 10u << 16u, data.size);
    }

    // the placements covered both axes
    TEST_ASSERT_TRUE(seen_x);
    TEST_ASSERT_TRUE(seen_y);
}

void test_image_brush_rejects_a_rect_outside_the_image(void)
{
    kvg_u32 id;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_image(16, 16, &id));

    const kvg_bounds_u16 rect = { .min = { 8, 8 }, .max = { 32, 12 } };
    const kvg_image image = { .image_id = id, .rect = &rect };
    kvg_brush brush;
    TEST_ASSERT_EQUAL(kvg_error, kvg_create_image_brush(&image, &brush));
}

void test_image_brush_rejects_an_unknown_image(void)
{
    const kvg_image image = { .image_id = 3 };
    kvg_brush brush;
    TEST_ASSERT_EQUAL(kvg_error, kvg_create_image_brush(&image, &brush));
}

void test_image_ids_are_reused(void)
{
    kvg_u32 a, b, c;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_image(16, 16, &a));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_image(16, 16, &b));
    TEST_ASSERT_NOT_EQUAL(a, b);

    TEST_ASSERT_EQUAL(kvg_ok, kvg_delete_images(1, &a));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_image(32, 8, &c));
    TEST_ASSERT_EQUAL_UINT32(a, c);
    TEST_ASSERT_EQUAL_UINT32(32, kvg__atlas_get_allocation(&api->atlas, c)->rect.width);
}

void test_image_that_does_not_fit_is_refused(void)
{
    kvg_u32 id;
    TEST_ASSERT_EQUAL(kvg_alloc, kvg_create_image(512, 16, &id));
}

void test_reset_images_frees_everything(void)
{
    kvg_u32 id;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_image(256, 256, &id));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());

    TEST_ASSERT_EQUAL(kvg_ok, kvg_reset_images());
    TEST_ASSERT_EQUAL_UINT64(0, api->atlas.allocations.len);

    // the whole atlas is free again
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_image(256, 256, &id));
    TEST_ASSERT_EQUAL_UINT32(0, id);
}

void test_texture_brush(void)
{
    // never read: a rect keeps the brush from asking the texture its size
    int texture;
    const kvg_bounds_u16 rect = { .min = { 2, 3 }, .max = { 12, 23 } };
    const kvg_texture tex = {
        .texture = (koi_texture *)&texture,
        .is_opaque = kvg_true,
        .quality = kvg_quality_low,
        .rect = &rect,
    };
    kvg_brush brush;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_texture_brush(&tex, &brush));

    const kvg__brush_record * const record = record_of(brush);
    TEST_ASSERT_EQUAL(kvg__brush_record_kind_texture, record->kind);
    TEST_ASSERT_EQUAL_PTR(&texture, record->texture);
    TEST_ASSERT_TRUE(record->is_opaque);

    kvg__gpu_image data;
    brush_data(brush, &data, sizeof(data));
    TEST_ASSERT_TRUE(data.atlas_index & KVG__EXTERNAL_IMAGE_SOURCE_FLAG);
    TEST_ASSERT_EQUAL_HEX32(20u | (10u << 16u), data.size);
    TEST_ASSERT_EQUAL_HEX32(3u | (2u << 16u), data.offset);

    fill_with(brush);
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_external_texture, draw_tag_at(0) & kvg__draw_tag_kind_mask);
}

static kvg_brush texture_brush(koi_texture * const texture)
{
    const kvg_bounds_u16 rect = { .min = { 0, 0 }, .max = { 4, 4 } };
    const kvg_texture tex = { .texture = texture, .rect = &rect };
    kvg_brush brush;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_texture_brush(&tex, &brush));
    return brush;
}

static void assert_span(const kvg_size i, const kvg_u32 draw, koi_texture * const texture)
{
    const kvg__scheduler * const scheduler = &api->encoder.scheduler;
    TEST_ASSERT_EQUAL_UINT32(draw, *kvg__span_draws_get(&scheduler->span_draws, i));
    TEST_ASSERT_EQUAL_PTR(texture, *kvg__span_textures_get(&scheduler->span_textures, i));
}

// A span starts where a draw reads a texture other than the current span's:
// draws that read none join whichever span they're in.
void test_scheduler_splits_at_texture_changes(void)
{
    int a_storage, b_storage;
    koi_texture * const a = (koi_texture *)&a_storage;
    koi_texture * const b = (koi_texture *)&b_storage;
    kvg_u32 id;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_image(8, 8, &id));
    const kvg_image image = { .image_id = id };
    kvg_brush image_brush;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_image_brush(&image, &image_brush));
    const kvg_brush solid = { .kind = kvg_brush_kind_color, .data.color = rgba(1, 0, 0, 1) };

    fill_with(solid);              // 0
    fill_with(image_brush);        // 1: the atlas, from draw 0
    fill_with(texture_brush(a));   // 2
    fill_with(solid);              // 3
    fill_with(texture_brush(a));   // 4
    fill_with(texture_brush(b));   // 5
    fill_with(image_brush);        // 6
    fill_with(image_brush);        // 7

    TEST_ASSERT_EQUAL_UINT64(4, api->encoder.scheduler.span_draws.len);
    assert_span(0, 0, KVG_NULL);
    assert_span(1, 2, a);
    assert_span(2, 5, b);
    assert_span(3, 6, KVG_NULL);
}

void test_scheduler_first_texture_span_starts_at_draw_zero(void)
{
    int a_storage;
    koi_texture * const a = (koi_texture *)&a_storage;
    const kvg_brush solid = { .kind = kvg_brush_kind_color, .data.color = rgba(1, 0, 0, 1) };
    fill_with(solid);
    fill_with(texture_brush(a));
    TEST_ASSERT_EQUAL_UINT64(1, api->encoder.scheduler.span_draws.len);
    assert_span(0, 0, a);
}

/************** draws ****************/

void test_indexed_brush_with_opacity_adds_a_word(void)
{
    const kvg_brush brush = linear(STOPS(red_blue), line(0.0f, 0.0f, 1.0f, 0.0f), KVG_NULL);
    linear(STOPS(red_blue), line(0.0f, 0.0f, 1.0f, 0.0f), KVG_NULL);
    const kvg_brush second = { .kind = kvg_brush_kind_index, .data.index = 1 };

    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_opacity(0.5f));
    fill_with(second);
    fill_with(brush);

    TEST_ASSERT_TRUE(draw_tag_at(0) & kvg__draw_tag_opacity);
    TEST_ASSERT_EQUAL_UINT32(2, kvg__draw_tag_paint_size(draw_tag_at(0)));
    TEST_ASSERT_EQUAL_UINT32(2, paint_at(0));
    TEST_ASSERT_EQUAL_HEX32(0x3f000000u, paint_at(1));
    TEST_ASSERT_EQUAL_UINT32(0, paint_at(2));
}

/************** text styles ****************/

static kvg_color_stop style_green_white[] = {
    { .offset = 0.0f, .color = { .s = { 0.0f, 1.0f, 0.0f, 1.0f } } },
    { .offset = 1.0f, .color = { .s = { 1.0f, 1.0f, 1.0f, 1.0f } } },
};

static kvg_paint gradient_paint(kvg_color_stop * const stops, const kvg_transform * const transform)
{
    return (kvg_paint){
        .kind = kvg_paint_linear_gradient,
        .data.linear_gradient = {
            .transform = transform,
            .stops = { .len = 2, .stops = stops },
            .line = { { 0.0f, 0.0f }, { 10.0f, 0.0f } },
        },
    };
}

static void frames(const int n)
{
    for (int i = 0; i < n; i++)
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    }
}

// A text style keeps its paints (copies of what pointed elsewhere) and pins
// its gradients' ramps: maintenance keeps them while it uses them, and lets
// them go after it changes or is deleted.
void test_text_style_pins_its_gradients(void)
{
    kvg_transform moved = KVG_IDENTITY;
    kvg_transform_init_translate(&moved, 5.0f, 0.0f);
    kvg_text_style style = {
        .text = { .fill = gradient_paint(red_blue, &moved) },
        .underline = { .fill = { .kind = kvg_paint_color, .data.color = rgba(0, 0, 1, 1) } },
    };
    kvg_u32 id;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_text_style(&style, &id));
    TEST_ASSERT_NOT_EQUAL(0u, id & 0xffffu);
    moved.c[4] = 99.0f;
    TEST_ASSERT_EQUAL(1, api->gradients.len);

    // a hundred and thirty frames: its ramp stays, an unpinned one goes
    kvg_brush unused;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_linear_gradient_brush(&(kvg_linear_gradient){
        .stops = { .len = 2, .stops = style_green_white }, .line = { { 0, 0 }, { 1, 0 } } }, &unused));
    TEST_ASSERT_EQUAL(2, api->gradients.len);
    frames(130);
    TEST_ASSERT_EQUAL(1, api->gradients.len);
    TEST_ASSERT_NOT_NULL(kvg__gradient_cache_map_get(&api->gradients.map, (kvg_stops){ .len = 2, .stops = red_blue }));

    // this frame's brushes: the gradient's, made with its copied transform
    const kvg__text_style_slot * const slot = kvg__text_style_brushes(api, id);
    TEST_ASSERT_NOT_NULL(slot);
    TEST_ASSERT_EQUAL(kvg_brush_kind_index, slot->brushes[0].kind);
    TEST_ASSERT_EQUAL_FLOAT(5.0f, slot->paints[0].transform.c[4]);
    TEST_ASSERT_EQUAL(kvg_brush_kind_color, slot->brushes[4].kind);
    TEST_ASSERT_NULL(kvg__text_style_brushes(api, 0u));

    // changed to another gradient: the first is let go, the second kept
    style.text.fill = gradient_paint(style_green_white, KVG_NULL);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_text_style(id, &style));
    frames(130);
    TEST_ASSERT_EQUAL(1, api->gradients.len);
    TEST_ASSERT_NOT_NULL(kvg__gradient_cache_map_get(&api->gradients.map, (kvg_stops){ .len = 2, .stops = style_green_white }));

    // deleted: its id goes stale, its ramp ages out
    TEST_ASSERT_EQUAL(kvg_ok, kvg_delete_text_style(id));
    TEST_ASSERT_NULL(kvg__text_style_brushes(api, id));
    TEST_ASSERT_EQUAL(kvg_error, kvg_set_text_style(id, &style));
    api->last_error = kvg_ok;
    frames(130);
    TEST_ASSERT_EQUAL(0, api->gradients.len);

    // the slot's next style has a new id
    kvg_u32 again;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_text_style(&style, &again));
    TEST_ASSERT_EQUAL(id & 0xffffu, again & 0xffffu);
    TEST_ASSERT_NOT_EQUAL(id, again);
}

// a style that can't pin (bad stops) keeps nothing
void test_text_style_rejects_bad_stops(void)
{
    kvg_color_stop one[] = { { .offset = 0.0f, .color = { .s = { 1, 1, 1, 1 } } } };
    const kvg_text_style style = { .text = { .fill = { .kind = kvg_paint_linear_gradient, .data.linear_gradient = { .stops = { .len = 1, .stops = one } } } } };
    kvg_u32 id;
    TEST_ASSERT_EQUAL(kvg_error, kvg_create_text_style(&style, &id));
    api->last_error = kvg_ok;
    TEST_ASSERT_EQUAL(0, api->gradients.len);
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_color_constructors);
    RUN_TEST(test_linear_gradient_brush);
    RUN_TEST(test_linear_gradient_draw_points_at_its_data);
    RUN_TEST(test_brush_space_ignores_the_scope_transform);
    RUN_TEST(test_set_fill_linear_gradient_sets_the_brush);

    RUN_TEST(test_gradient_ramp_contents);
    RUN_TEST(test_close_stops_get_more_steps);
    RUN_TEST(test_hdr_gradient_marks_the_draw);
    RUN_TEST(test_gradient_cache_dedupes_across_frames);
    RUN_TEST(test_unused_ramps_are_evicted_and_the_rest_compacted);

    RUN_TEST(test_radial_gradient_kinds);
    RUN_TEST(test_sweep_gradient_brush);

    RUN_TEST(test_image_brush);
    RUN_TEST(test_image_rect_is_offset_by_the_atlas_position);
    RUN_TEST(test_image_brush_rejects_a_rect_outside_the_image);
    RUN_TEST(test_image_brush_rejects_an_unknown_image);
    RUN_TEST(test_image_ids_are_reused);
    RUN_TEST(test_image_that_does_not_fit_is_refused);
    RUN_TEST(test_reset_images_frees_everything);
    RUN_TEST(test_texture_brush);
    RUN_TEST(test_scheduler_splits_at_texture_changes);
    RUN_TEST(test_scheduler_first_texture_span_starts_at_draw_zero);

    RUN_TEST(test_indexed_brush_with_opacity_adds_a_word);
    RUN_TEST(test_text_style_pins_its_gradients);
    RUN_TEST(test_text_style_rejects_bad_stops);

    return UNITY_END();
}
