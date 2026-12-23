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

#include "koivg.h"

#include <stdlib.h>

// Writes encoded frames to the device buffers (kvg__api_write_frame), reads
// every buffer back and compares it with the encoder's streams, then runs the
// scans on the written buffers. Every test runs on Koi's CPU runtime, then
// again on the default GPU backend when one starts.

static const char * backend_name = "";
static void * api_buffer;
static kvg_api * api;

static kvg_color_stop stops_a[] = {
    { .offset = 0.0f, .color = { .s = { 1.0f, 0.0f, 0.0f, 1.0f } } },
    { .offset = 1.0f, .color = { .s = { 0.0f, 0.0f, 1.0f, 1.0f } } },
};
static kvg_color_stop stops_b[] = {
    { .offset = 0.0f, .color = { .s = { 0.0f, 1.0f, 0.0f, 1.0f } } },
    { .offset = 1.0f, .color = { .s = { 1.0f, 1.0f, 1.0f, 0.5f } } },
};
static kvg_color_stop stops_c[] = {
    { .offset = 0.0f, .color = { .s = { 2.0f, 0.0f, 0.0f, 1.0f } } },
    { .offset = 1.0f, .color = { .s = { 0.0f, 0.0f, 0.0f, 1.0f } } },
};
static kvg_color_stop stops_d[] = {
    { .offset = 0.0f, .color = { .s = { 0.0f, 0.0f, 0.0f, 0.0f } } },
    { .offset = 1.0f, .color = { .s = { 0.5f, 0.5f, 0.5f, 1.0f } } },
};

#define STOPS(array) ((kvg_stops){ .len = (kvg_u32)(sizeof(array) / sizeof(array[0])), .stops = array })

void setUp(void)
{
    const kvg_options options = {
        .path_capacity = 64 * 1024,
        .frame_capacity = 8 * 1024 * 1024,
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
    kvg_api_release_device(api);
    kvg_set_api(KVG_NULL);
    free(api_buffer);
    api_buffer = KVG_NULL;
}

static void next_frame(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

static void write_frame(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg__api_write_frame(api));
}

/************** scenes ****************/

static kvg_brush gradient(const kvg_stops stops)
{
    const kvg_linear_gradient g = {
        .extend = kvg_extend_pad,
        .stops = stops,
        .line = { .p0 = { .x = 0.0f, .y = 0.0f }, .p1 = { .x = 10.0f, .y = 0.0f } },
    };
    kvg_brush brush;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_create_linear_gradient_brush(&g, &brush));
    return brush;
}

// n paths of fills, strokes, both, with solid, HDR and gradient paint,
// transform and style changes, implicit layers, and per-draw brush
// transforms; extra_segments adds a lone line to the last path, to vary the
// tag count's remainder mod 4
static void encode_scene(const int n, const int extra_segments)
{
    const kvg_brush brushes[2] = { gradient(STOPS(stops_a)), gradient(STOPS(stops_b)) };
    kvg_transform brush_transform;
    kvg_transform_init_scale(&brush_transform, 2.0f, 3.0f);

    for (int i = 0; i < n; i++)
    {
        const kvg_fill_kind fill = i % 3 == 2 ? kvg_fill_none : (i % 5 == 0 ? kvg_fill_even_odd : kvg_fill_non_zero);
        const kvg_stroke stroke = { .width = (i % 3 == 0) ? 0.0f : 1.0f + (float)(i % 4) };
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(fill));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&stroke));
        if (i % 7 == 0) TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(1.0f, 0.5f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_mix(i % 11 == 1 ? kvg_mix_multiply : kvg_mix_normal));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_opacity(i % 13 == 4 ? 0.5f : 1.0f));

        switch (i % 4)
        {
            case 0: TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color((kvg_color){ .s = { 0.25f, 0.5f, 1.0f, 1.0f } })); break;
            case 1: TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color((kvg_color){ .s = { 2.0f, 0.5f, 0.0f, 1.0f } })); break;
            default: TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_brush(brushes[i % 2])); break;
        }
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_brush(brushes[(i + 1) % 2]));

        const float x = (float)i;
        TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(x, 0.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x + 1.0f, 0.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_quad_to(x + 2.0f, 1.0f, x + 1.0f, 2.0f));
        if (i % 2 == 0) TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
        if (i == n - 1)
        {
            for (int k = 0; k < extra_segments; k++) TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x, 3.0f + (float)k));
        }
        TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());

        // the public API doesn't take brush transforms yet: draw one directly
        if (i % 9 == 3)
        {
            const kvg__draw_desc desc = {
                .kind = kvg__coverage_tag_rectangle,
                .transform = &(kvg_transform)KVG_IDENTITY,
                .fill = kvg_fill_non_zero,
                .fill_brush = brushes[0],
                .fill_brush_transform = (i % 2) ? &brush_transform : KVG_NULL,
                .mix = kvg_mix_normal,
                .opacity = 1.0f,
            };
            TEST_ASSERT_EQUAL(kvg_ok, kvg__encoder_draw(&api->encoder, &desc));
        }
    }
}

/************** reading back ****************/

// the bytes readable from buffer: an allocation's size, or for a stream (a
// view into an upload buffer), what's left of its upload buffer
static kvg_size capacity_of(koi_dptr(const void) const buffer)
{
    const kvg__frame_buffers * const b = &api->device.buffers;
    for (kvg_size g = 0; buffer != KVG_NULL && g < kvg__upload_group_n; g++)
    {
        size_t size = 0;
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_get_size(b->uploads[g], &size));
        const kvg_u8 * const base = (const kvg_u8 *)b->uploads[g];
        const kvg_u8 * const at = (const kvg_u8 *)buffer;
        if (base != KVG_NULL && at >= base && at < base + size) return size - (kvg_size)(at - base);
    }
    size_t size = 1;
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_get_size(buffer, &size));
    return size;
}

static void * read_back(koi_dptr(const void) const buffer, const kvg_size n)
{
    TEST_ASSERT_TRUE(n <= capacity_of(buffer));
    void * const host = malloc(n > 0 ? n : 1);
    TEST_ASSERT_NOT_NULL(host);
    if (n > 0) TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(host, buffer, n));
    return host;
}

// the buffer's first len items are the list's, item by item
#define ASSERT_LIST_WRITTEN(LIST, ITEM, list, buffer, offset) do { \
    const kvg_size len_ = (list)->len; \
    kvg_u8 * const bytes_ = read_back((buffer), (offset) + len_ * sizeof(ITEM)); \
    for (kvg_size i_ = 0; i_ < len_; i_++) \
    { \
        char message_[96]; \
        snprintf(message_, sizeof(message_), "%s: %s item %zu", backend_name, #list, (size_t)i_); \
        TEST_ASSERT_EQUAL_MEMORY_MESSAGE(LIST##_get((list), i_), bytes_ + (offset) + i_ * sizeof(ITEM), sizeof(ITEM), message_); \
    } \
    free(bytes_); \
} while (0)

// u8 tags in whole words, the padding zero
static void assert_tags_written(const kvg_u8 * const expected, const kvg_size tags_n, koi_dptr(const void) const buffer)
{
    const kvg_size words_n = (tags_n + 3u) / 4u;
    kvg_u8 * const bytes = read_back(buffer, words_n * 4u);
    if (tags_n > 0) TEST_ASSERT_EQUAL_MEMORY_MESSAGE(expected, bytes, tags_n, backend_name);
    for (kvg_size i = tags_n; i < words_n * 4u; i++)
    {
        TEST_ASSERT_EQUAL_HEX8_MESSAGE(0, bytes[i], "tag padding not zero");
    }
    free(bytes);
}

static void assert_frame_written(void)
{
    const kvg_encoder * const e = &api->encoder;
    const kvg__frame_buffers * const b = &api->device.buffers;

    // the info buffer holds the counts
    kvg__frame_info * const info = read_back(b->info_buffer, sizeof(kvg__frame_info));
    TEST_ASSERT_EQUAL_MEMORY(&b->info, info, sizeof(kvg__frame_info));
    TEST_ASSERT_EQUAL_UINT32(e->path_tags.len, info->path_tags_n);
    TEST_ASSERT_EQUAL_UINT32(e->points.len, info->points_n);
    TEST_ASSERT_EQUAL_UINT32(e->paths_n, info->paths_n);
    TEST_ASSERT_EQUAL_UINT32(e->draw_tags.len, info->draws_n);
    TEST_ASSERT_EQUAL_UINT32(e->coverage_tags.len, info->draws_n);
    TEST_ASSERT_EQUAL_UINT32(e->transforms.len, info->transforms_n);
    TEST_ASSERT_EQUAL_UINT32(e->fill_styles.len + e->stroke_styles.len, info->styles_n);
    TEST_ASSERT_EQUAL_UINT32(e->fill_styles.len, info->stroke_base);
    TEST_ASSERT_EQUAL_UINT32(e->draw_paints.len, info->draw_paints_n);
    TEST_ASSERT_EQUAL_UINT32(e->brush_transforms.len, info->brush_transforms_n);
    TEST_ASSERT_EQUAL_UINT32(e->brush_data.len, info->brush_data_n);
    TEST_ASSERT_EQUAL_UINT32(e->layers_n, info->layers_n);
    TEST_ASSERT_EQUAL_UINT32(api->gradients.colors.len / 8u, info->gradient_texels_n);
    free(info);

    // the tags as the scans read them: the packers' words
    kvg_u32 * const path_words = malloc((e->path_tags.len / 4u + 1u) * sizeof(kvg_u32));
    kvg_u32 * const coverage_words = malloc((e->coverage_tags.len / 4u + 1u) * sizeof(kvg_u32));
    TEST_ASSERT_NOT_NULL(path_words);
    TEST_ASSERT_NOT_NULL(coverage_words);
    kvg__encoder_pack_tags(e, path_words);
    kvg__encoder_pack_coverage_tags(e, coverage_words);
    assert_tags_written((const kvg_u8 *)path_words, e->path_tags.len, b->path_tags);
    assert_tags_written((const kvg_u8 *)coverage_words, e->coverage_tags.len, b->coverage_tags);
    free(path_words);
    free(coverage_words);

    ASSERT_LIST_WRITTEN(kvg__points, kvg_point, &e->points, b->points, 0);
    ASSERT_LIST_WRITTEN(kvg__transforms, kvg_transform, &e->transforms, b->transforms, 0);
    ASSERT_LIST_WRITTEN(kvg__styles, kvg__style, &e->fill_styles, b->styles, 0);
    ASSERT_LIST_WRITTEN(kvg__styles, kvg__style, &e->stroke_styles, b->styles, e->fill_styles.len * sizeof(kvg__style));
    ASSERT_LIST_WRITTEN(kvg__draw_tags, kvg__draw_tag, &e->draw_tags, b->draw_tags, 0);
    ASSERT_LIST_WRITTEN(kvg__draw_paints, kvg_u32, &e->draw_paints, b->draw_paints, 0);
    ASSERT_LIST_WRITTEN(kvg__transforms, kvg_transform, &e->brush_transforms, b->brush_transforms, 0);
    ASSERT_LIST_WRITTEN(kvg__brush_data, koi_u32_4, &e->brush_data, b->brush_data, 0);
}

// the ramp texture's bytes: rgba16float, rows of KVG__RAMP_WIDTH texels
static kvg_size ramp_capacity(void)
{
    return (kvg_size)api->device.ramp_rows * KVG__RAMP_WIDTH * 8u;
}

static kvg_u8 * read_ramp(void)
{
    kvg_u8 * const bytes = malloc(ramp_capacity());
    TEST_ASSERT_NOT_NULL(bytes);
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(api->device.ramp, 0, 0, bytes, 0));
    return bytes;
}

static void assert_gradients_written(void)
{
    const kvg_size n = api->gradients.colors.len;
    kvg_u8 * const bytes = read_ramp();
    if (n > 0) TEST_ASSERT_EQUAL_MEMORY_MESSAGE(api->gradients.colors.items, bytes, n, backend_name);
    free(bytes);
}

/************** buffers ****************/

void test_empty_frame(void)
{
    write_frame();
    const kvg__frame_buffers * const b = &api->device.buffers;

    // every stream exists, so kernels can bind them: views into the uploads
    koi_dptr(const void) const streams[] = {
        b->info_buffer, b->path_tags, b->points, b->transforms, b->styles,
        b->coverage_tags, b->draw_tags, b->draw_paints, b->brush_transforms,
        b->brush_data,
    };
    for (kvg_size i = 0; i < sizeof(streams) / sizeof(streams[0]); i++)
    {
        TEST_ASSERT_NOT_NULL(streams[i]);
        TEST_ASSERT_TRUE(capacity_of(streams[i]) >= 16u);
    }
    for (kvg_size g = 0; g < kvg__upload_group_n; g++)
    {
        // (a stream at least 256 bytes: the u32 upload holds five)
        TEST_ASSERT_TRUE(capacity_of(b->uploads[g]) >= KVG__GPU_BUFFER_MIN_CAPACITY);
    }
    // and the other buffers (the path monoids: a view into the scene's
    // upload, after its streams)
    TEST_ASSERT_NOT_NULL(b->path_monoids);
    koi_dptr(const void) const buffers[] = {
        b->path_reduced, b->coverage_monoids, b->coverage_reduced,
        b->draw_monoids, b->draw_reduced, b->layer_events, b->layer_monoids,
        b->layer_reduced,
    };
    for (kvg_size i = 0; i < sizeof(buffers) / sizeof(buffers[0]); i++)
    {
        TEST_ASSERT_NOT_NULL(buffers[i]);
        TEST_ASSERT_EQUAL_UINT32(KVG__GPU_BUFFER_MIN_CAPACITY, capacity_of(buffers[i]));
    }
    assert_frame_written();
}

// many segments in every list, and every tag count remainder mod 4
void test_scene_is_written(void)
{
    for (int extra = 0; extra < 4; extra++)
    {
        encode_scene(1500, extra);
        TEST_ASSERT_TRUE(api->encoder.path_tags.len > 64u * 64u);
        write_frame();
        assert_frame_written();
        assert_gradients_written();
        next_frame();
    }
}

void test_tag_tails_cover_every_remainder(void)
{
    kvg_bool path_seen[4] = { 0 };
    kvg_bool coverage_seen[4] = { 0 };
    for (int n = 1; n <= 24; n++)
    {
        for (int extra = 0; extra < 4; extra++)
        {
            encode_scene(n, extra);
            path_seen[api->encoder.path_tags.len % 4] = kvg_true;
            coverage_seen[api->encoder.coverage_tags.len % 4] = kvg_true;
            write_frame();
            assert_frame_written();
            next_frame();
        }
    }
    for (int r = 0; r < 4; r++)
    {
        TEST_ASSERT_TRUE(path_seen[r]);
        TEST_ASSERT_TRUE(coverage_seen[r]);
    }
}

// buffers grow for a bigger frame and are kept for a smaller one
void test_buffers_grow_and_are_reused(void)
{
    encode_scene(10, 0);
    write_frame();
    // (the points: a view into the scene's upload)
    const kvg_size small_capacity = capacity_of(api->device.buffers.uploads[kvg__upload_group_scene]);
    next_frame();

    encode_scene(2000, 1);
    write_frame();
    assert_frame_written();
    const kvg_size big_capacity = capacity_of(api->device.buffers.uploads[kvg__upload_group_scene]);
    koi_dptr(kvg_u8) const big_ptr = api->device.buffers.uploads[kvg__upload_group_scene];
    TEST_ASSERT_TRUE(big_capacity > small_capacity);
    TEST_ASSERT_TRUE(big_capacity >= api->encoder.points.len * sizeof(kvg_point));
    next_frame();

    encode_scene(10, 2);
    write_frame();
    assert_frame_written();
    TEST_ASSERT_EQUAL_UINT32(big_capacity, capacity_of(api->device.buffers.uploads[kvg__upload_group_scene]));
    TEST_ASSERT_TRUE(big_ptr == api->device.buffers.uploads[kvg__upload_group_scene]);
}

void test_release_frees_the_buffers(void)
{
    encode_scene(20, 0);
    write_frame();
    kvg_api_release_device(api);
    TEST_ASSERT_NULL(api->device.buffers.points);
    TEST_ASSERT_NULL(api->device.buffers.uploads[kvg__upload_group_scene]);
    TEST_ASSERT_EQUAL_UINT32(0, capacity_of(api->device.buffers.uploads[kvg__upload_group_scene]));

    // and the next write starts over
    write_frame();
    assert_frame_written();
    assert_gradients_written();
}

/************** gradient colors ****************/

// overwrites the device copy, so a later check shows which bytes were written
static void scribble_gradients(void)
{
    kvg_u8 * const bytes = malloc(ramp_capacity());
    TEST_ASSERT_NOT_NULL(bytes);
    memset(bytes, 0xa5, ramp_capacity());
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_write(api->device.ramp, 0, 0, bytes, 0));
    free(bytes);
}

static kvg_size scribbled_bytes(const kvg_size from, const kvg_size to)
{
    kvg_u8 * const bytes = read_ramp();
    kvg_size n = 0;
    for (kvg_size i = from; i < to; i++) n += bytes[i] == 0xa5;
    free(bytes);
    return n;
}

void test_gradient_colors_write_only_what_changed(void)
{
    // three ramps fill a buffer with room for a fourth
    gradient(STOPS(stops_a));
    gradient(STOPS(stops_b));
    gradient(STOPS(stops_c));
    write_frame();
    assert_gradients_written();
    const kvg_size three = api->gradients.colors.len;
    const kvg_size capacity = ramp_capacity();
    TEST_ASSERT_EQUAL_UINT32(KVG__CLEAN, api->gradients.colors_dirty_from);

    // nothing changed: nothing is written
    next_frame();
    gradient(STOPS(stops_a));
    scribble_gradients();
    write_frame();
    TEST_ASSERT_EQUAL_UINT32(three, scribbled_bytes(0, three));

    // a new ramp: only it is written
    next_frame();
    gradient(STOPS(stops_d));
    const kvg_size four = api->gradients.colors.len;
    TEST_ASSERT_TRUE(four <= capacity);
    TEST_ASSERT_EQUAL_UINT32(three, api->gradients.colors_dirty_from);
    scribble_gradients();
    write_frame();
    TEST_ASSERT_EQUAL_UINT32(capacity, ramp_capacity());
    TEST_ASSERT_EQUAL_UINT32(three, scribbled_bytes(0, three));
    kvg_u8 * const bytes = read_ramp();
    TEST_ASSERT_EQUAL_MEMORY(api->gradients.colors.items + three, bytes + three, four - three);
    free(bytes);
}

void test_gradient_colors_rewritten_after_eviction(void)
{
    gradient(STOPS(stops_a));
    gradient(STOPS(stops_b));
    gradient(STOPS(stops_c));
    write_frame();

    // a stops being used: once evicted, b and c move down into its bytes
    const kvg_size len_before = api->gradients.colors.len;
    for (int frame = 0; frame < 200 && api->gradients.colors.len == len_before; frame++)
    {
        next_frame();
        gradient(STOPS(stops_b));
        gradient(STOPS(stops_c));
    }
    TEST_ASSERT_TRUE(api->gradients.colors.len < len_before);
    TEST_ASSERT_EQUAL_UINT32(0, api->gradients.colors_dirty_from);

    scribble_gradients();
    write_frame();
    assert_gradients_written();
}

void test_gradient_colors_rewritten_when_the_ramp_grows(void)
{
    gradient(STOPS(stops_a));
    write_frame();
    const kvg_size capacity = ramp_capacity();

    next_frame();
    gradient(STOPS(stops_a));
    gradient(STOPS(stops_b));
    gradient(STOPS(stops_c));
    TEST_ASSERT_TRUE(api->gradients.colors.len > capacity);
    // only b and c are dirty, but the new texture needs a too
    TEST_ASSERT_TRUE(api->gradients.colors_dirty_from > 0);
    write_frame();
    assert_gradients_written();
}

/************** scanning the written buffers ****************/

// the scans run on the written buffers, with the scan buffers the write
// sized, and agree with the sequential scans of the encoder's streams
void test_scans_run_on_the_written_buffers(void)
{
    encode_scene(1500, 3);
    write_frame();
    const kvg_encoder * const e = &api->encoder;
    const kvg__frame_buffers * const b = &api->device.buffers;
    const kvg__frame_info info = b->info;

    TEST_ASSERT_EQUAL(kvg_ok, kvg__path_tag_scan_launch(
        b->path_tags,
        b->path_reduced,
        b->path_monoids,
        info.path_tags_n
    ));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__coverage_tag_scan_launch(
        b->coverage_tags,
        b->coverage_reduced,
        b->coverage_monoids,
        info.draws_n
    ));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__draw_tag_scan_launch(
        b->draw_tags,
        b->draw_reduced,
        b->draw_monoids,
        info.draws_n
    ));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__layer_scan_launch(
        b->draw_tags,
        b->draw_monoids,
        b->layer_events,
        b->layer_reduced,
        b->layer_monoids,
        b->layer_block_min,
        b->layer_links,
        info.draws_n,
        info.layers_n
    ));
    TEST_ASSERT_TRUE(info.layers_n > 0);

    // path
    const kvg_size path_words_n = kvg__path_tag_prefix_tag_words_n(info.path_tags_n);
    kvg_u32 * const path_words = malloc(path_words_n * sizeof(kvg_u32));
    kvg__path_monoid * const path_expected = malloc(path_words_n * sizeof(kvg__path_monoid));
    kvg__encoder_pack_tags(e, path_words);
    kvg__path_tag_prefix_sum_sequential(path_words, path_expected, (unsigned)path_words_n);
    kvg__path_monoid * const path_actual = read_back(b->path_monoids, path_words_n * sizeof(kvg__path_monoid));
    TEST_ASSERT_EQUAL_MEMORY_MESSAGE(path_expected, path_actual, path_words_n * sizeof(kvg__path_monoid), backend_name);
    free(path_words);
    free(path_expected);
    free(path_actual);

    // coverage
    const kvg_size coverage_words_n = kvg__coverage_tag_prefix_tag_words_n(info.draws_n);
    kvg_u32 * const coverage_words = malloc(coverage_words_n * sizeof(kvg_u32));
    kvg__coverage_monoid * const coverage_expected = malloc(coverage_words_n * sizeof(kvg__coverage_monoid));
    kvg__encoder_pack_coverage_tags(e, coverage_words);
    kvg__coverage_tag_prefix_sum_sequential(coverage_words, coverage_expected, (unsigned)coverage_words_n);
    kvg__coverage_monoid * const coverage_actual = read_back(b->coverage_monoids, coverage_words_n * sizeof(kvg__coverage_monoid));
    TEST_ASSERT_EQUAL_MEMORY_MESSAGE(coverage_expected, coverage_actual, coverage_words_n * sizeof(kvg__coverage_monoid), backend_name);
    free(coverage_words);
    free(coverage_expected);
    free(coverage_actual);

    // draw
    kvg_u32 * const draw_tags = malloc(info.draws_n * sizeof(kvg_u32));
    kvg__draw_monoid * const draw_expected = malloc(info.draws_n * sizeof(kvg__draw_monoid));
    kvg__encoder_pack_draw_tags(e, draw_tags);
    kvg__draw_tag_prefix_sum_sequential(draw_tags, draw_expected, info.draws_n);
    kvg__draw_monoid * const draw_actual = read_back(b->draw_monoids, info.draws_n * sizeof(kvg__draw_monoid));
    TEST_ASSERT_EQUAL_MEMORY_MESSAGE(draw_expected, draw_actual, info.draws_n * sizeof(kvg__draw_monoid), backend_name);

    // layer: the events are the layer draws in order
    kvg_u32 * const events = malloc(info.layers_n * sizeof(kvg_u32));
    kvg_size k = 0;
    for (kvg_u32 i = 0; i < info.draws_n; i++)
    {
        if (!kvg__draw_tag_is_layer(draw_tags[i])) continue;
        const kvg_bool is_begin = (draw_tags[i] & kvg__draw_tag_kind_mask) == kvg__draw_tag_begin_layer;
        events[k++] = (i << 1) | (is_begin ? KVG__LAYER_EVENT_BEGIN : 0u);
    }
    TEST_ASSERT_EQUAL_UINT32(info.layers_n, k);
    kvg__layer_monoid * const layer_expected = malloc(info.layers_n * sizeof(kvg__layer_monoid));
    kvg__layer_event_prefix_sum_sequential(events, layer_expected, info.layers_n);
    kvg_u32 * const events_actual = read_back(b->layer_events, info.layers_n * sizeof(kvg_u32));
    kvg__layer_monoid * const layer_actual = read_back(b->layer_monoids, info.layers_n * sizeof(kvg__layer_monoid));
    TEST_ASSERT_EQUAL_MEMORY_MESSAGE(events, events_actual, info.layers_n * sizeof(kvg_u32), backend_name);
    TEST_ASSERT_EQUAL_MEMORY_MESSAGE(layer_expected, layer_actual, info.layers_n * sizeof(kvg__layer_monoid), backend_name);
    free(draw_tags);
    free(draw_expected);
    free(draw_actual);
    free(events);
    free(events_actual);
    free(layer_expected);
    free(layer_actual);
}

/************** main ****************/

static void run_all(void)
{
    RUN_TEST(test_empty_frame);
    RUN_TEST(test_scene_is_written);
    RUN_TEST(test_tag_tails_cover_every_remainder);
    RUN_TEST(test_buffers_grow_and_are_reused);
    RUN_TEST(test_release_frees_the_buffers);
    RUN_TEST(test_gradient_colors_write_only_what_changed);
    RUN_TEST(test_gradient_colors_rewritten_after_eviction);
    RUN_TEST(test_gradient_colors_rewritten_when_the_ramp_grows);
    RUN_TEST(test_scans_run_on_the_written_buffers);
}

int main(void)
{
    UNITY_BEGIN();

    koi_context * cpu = KVG_NULL;
    if (koi_init_host(&cpu) == KOI_SUCCESS)
    {
        koi_set_context(cpu);
        backend_name = "cpu";
        run_all();
        koi_context_destroy(cpu);
    }
    else
    {
        printf("koi_init_host failed: %s\n", koi_get_error_string());
    }

    // the first GPU backend that starts (KOI_BACKEND picks one); koivg
    // doesn't run on OpenGL ES 2.0
    const koi_backend gpu_order[] = { KOI_BACKEND_METAL, KOI_BACKEND_VULKAN, KOI_BACKEND_WEBGPU, KOI_BACKEND_NONE };
    koi_context * gpu = KVG_NULL;
    if (koi_init(getenv("KOI_BACKEND") ? KVG_NULL : gpu_order, &gpu) == KOI_SUCCESS &&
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
        run_all();
        koi_context_destroy(gpu);
    }
    else
    {
        printf("no GPU context, GPU runs skipped: %s\n", koi_get_error_string());
    }

    return UNITY_END();
}
