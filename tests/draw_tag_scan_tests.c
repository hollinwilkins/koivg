#include "unity.h"
#include "unity_internals.h"

#ifndef KOIVG_IMPLEMENTATION
#   define KOIVG_IMPLEMENTATION
#endif
#define MEMS_IMPLEMENTATION
#define HWDS_IMPLEMENTATION
#define HWRP_IMPLEMENTATION
#define SLUGZ_IMPLEMENTATION
#define SCRIPZ_IMPLEMENTATION
#define KB_TEXT_SHAPE_IMPLEMENTATION
#define STB_TRUETYPE_IMPLEMENTATION

#include "koivg.h"

#include <stdlib.h>

// Runs the GPU draw tag scan (kvg__draw_tag_prefix_*) and the layer scan
// after it (compaction into layer events, then kvg__layer_event_prefix_*),
// and checks them against sequential CPU references. Every test runs on Koi's
// CPU runtime, then again on the default GPU backend when one starts.

static const char * backend_name = "";

void setUp(void)
{
}

void tearDown(void)
{
}

/************** reference ****************/

static kvg__draw_monoid reference_draw_monoid(const kvg__draw_tag tag)
{
    const kvg_u32 kind = tag & kvg__draw_tag_kind_mask;
    kvg__draw_monoid m = { 0 };
    m.paint_offset = kvg__draw_tag_paint_size(tag);
    m.brush_transform_index = (tag & kvg__draw_tag_brush_transform) != 0;
    m.layer_index = kind == kvg__draw_tag_begin_layer || kind == kvg__draw_tag_end_layer;
    return m;
}

static void assert_draw_monoid_equal(
    const kvg__draw_monoid expected,
    const kvg__draw_monoid actual,
    const kvg_size draw_i
)
{
    char message[128];
    snprintf(message, sizeof(message), "%s: draw %zu", backend_name, (size_t)draw_i);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected.paint_offset, actual.paint_offset, message);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected.brush_transform_index, actual.brush_transform_index, message);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected.layer_index, actual.layer_index, message);
}

static void assert_layer_monoid_equal(
    const kvg__layer_monoid expected,
    const kvg__layer_monoid actual,
    const kvg_size event_i
)
{
    char message[128];
    snprintf(message, sizeof(message), "%s: layer event %zu", backend_name, (size_t)event_i);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected.pops, actual.pops, message);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected.pushes, actual.pushes, message);
}

/************** running the scans ****************/

typedef struct scan_result
{
    kvg__draw_monoid * draws;
    kvg_u32 * events;
    kvg__layer_monoid * layers;
    kvg_u32 * links;
    kvg_size layers_n;
} scan_result;

static void free_result(scan_result * const r)
{
    free(r->draws);
    free(r->events);
    free(r->layers);
    free(r->links);
}

// Runs the draw scan, then the layer scan, on the current context. The
// sequential host versions must agree.
static scan_result gpu_scan(const kvg_u32 * const tags, const kvg_size draws_n)
{
    scan_result r = { 0 };
    for (kvg_size i = 0; i < draws_n; i++) r.layers_n += kvg__draw_tag_is_layer(tags[i]);

    const kvg_size draws_alloc = draws_n > 0 ? draws_n : 1;
    const kvg_size layers_alloc = r.layers_n > 0 ? r.layers_n : 1;
    const kvg_u32 draw_groups_n = kvg__draw_tag_scan_groups_n(draws_n);
    const kvg_u32 layer_groups_n = kvg__layer_scan_groups_n(r.layers_n);

    koi_dptr(kvg_u32) d_tags;
    koi_dptr(kvg__draw_monoid) d_draw_reduced;
    koi_dptr(kvg__draw_monoid) d_draws;
    koi_dptr(kvg_u32) d_events;
    koi_dptr(kvg__layer_monoid) d_layer_reduced;
    koi_dptr(kvg__layer_monoid) d_layers;
    koi_dptr(kvg_u32) d_block_min;
    koi_dptr(kvg_u32) d_links;
    const kvg_u32 blocks_n = kvg__layer_link_blocks_n(r.layers_n);
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_block_min, (blocks_n > 0 ? blocks_n : 1) * sizeof(kvg_u32)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_links, layers_alloc * sizeof(kvg_u32)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_tags, draws_alloc * sizeof(kvg_u32)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_draw_reduced, (draw_groups_n > 0 ? draw_groups_n : 1) * sizeof(kvg__draw_monoid)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_draws, draws_alloc * sizeof(kvg__draw_monoid)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_events, layers_alloc * sizeof(kvg_u32)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_layer_reduced, (layer_groups_n > 0 ? layer_groups_n : 1) * sizeof(kvg__layer_monoid)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_layers, layers_alloc * sizeof(kvg__layer_monoid)));
    if (draws_n > 0) TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(d_tags, tags, draws_n * sizeof(kvg_u32)));

    TEST_ASSERT_EQUAL(kvg_ok, kvg__draw_tag_scan_launch(d_tags, d_draw_reduced, d_draws, draws_n));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__layer_scan_launch(
        d_tags, d_draws, d_events, d_layer_reduced, d_layers, d_block_min, d_links, draws_n, r.layers_n
    ));

    r.draws = malloc(draws_alloc * sizeof(kvg__draw_monoid));
    r.events = malloc(layers_alloc * sizeof(kvg_u32));
    r.layers = malloc(layers_alloc * sizeof(kvg__layer_monoid));
    r.links = malloc(layers_alloc * sizeof(kvg_u32));
    TEST_ASSERT_NOT_NULL(r.links);
    TEST_ASSERT_NOT_NULL(r.draws);
    TEST_ASSERT_NOT_NULL(r.events);
    TEST_ASSERT_NOT_NULL(r.layers);
    if (draws_n > 0) TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(r.draws, d_draws, draws_n * sizeof(kvg__draw_monoid)));
    if (r.layers_n > 0)
    {
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(r.events, d_events, r.layers_n * sizeof(kvg_u32)));
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(r.layers, d_layers, r.layers_n * sizeof(kvg__layer_monoid)));
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(r.links, d_links, r.layers_n * sizeof(kvg_u32)));
    }

    // the sequential host versions (the CPU fallback) agree
    kvg__draw_monoid * const draws_seq = malloc(draws_alloc * sizeof(kvg__draw_monoid));
    kvg__layer_monoid * const layers_seq = malloc(layers_alloc * sizeof(kvg__layer_monoid));
    TEST_ASSERT_NOT_NULL(draws_seq);
    TEST_ASSERT_NOT_NULL(layers_seq);
    kvg__draw_tag_prefix_sum_sequential(tags, draws_seq, (unsigned)draws_n);
    for (kvg_size i = 0; i < draws_n; i++) assert_draw_monoid_equal(draws_seq[i], r.draws[i], i);
    kvg__layer_event_prefix_sum_sequential(r.events, layers_seq, (unsigned)r.layers_n);
    for (kvg_size i = 0; i < r.layers_n; i++) assert_layer_monoid_equal(layers_seq[i], r.layers[i], i);
    free(draws_seq);
    free(layers_seq);

    koi_free(d_tags);
    koi_free(d_draw_reduced);
    koi_free(d_draws);
    koi_free(d_events);
    koi_free(d_layer_reduced);
    koi_free(d_layers);
    koi_free(d_block_min);
    koi_free(d_links);
    return r;
}

// Scans the tags and checks every draw's exclusive monoid, every layer
// event, every event's exclusive layer monoid, and every event's link,
// against references that walk the draws in order. The layer reference
// keeps a stack depth and a count of ends with nothing open; the links
// reference a stack of open begins (a begin links to the top, its parent; an
// end to the top, its begin, which it pops).
static scan_result check_scan(const kvg_u32 * const tags, const kvg_size draws_n)
{
    scan_result r = gpu_scan(tags, draws_n);

    kvg_u32 * const stack = malloc((r.layers_n > 0 ? r.layers_n : 1) * sizeof(kvg_u32));
    TEST_ASSERT_NOT_NULL(stack);
    kvg_size top = 0;
    char link_message[128];
    for (kvg_size e = 0; e < r.layers_n; e++)
    {
        const kvg_bool is_begin = (r.events[e] & KVG__LAYER_EVENT_BEGIN) != 0;
        const kvg_u32 expected_link = top > 0 ? stack[top - 1] : KVG__NOT_FOUND;
        snprintf(link_message, sizeof(link_message), "%s: layer event %zu link", backend_name, (size_t)e);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected_link, r.links[e], link_message);
        if (is_begin) stack[top++] = (kvg_u32)e;
        else if (top > 0) top--;
    }
    free(stack);

    kvg__draw_monoid expected = { 0 };
    kvg_u32 open = 0;
    kvg_u32 unmatched = 0;
    kvg_size event_i = 0;
    for (kvg_size i = 0; i < draws_n; i++)
    {
        assert_draw_monoid_equal(expected, r.draws[i], i);
        expected = kvg__draw_monoid_combine(expected, reference_draw_monoid(tags[i]));

        const kvg_u32 kind = tags[i] & kvg__draw_tag_kind_mask;
        if (kind != kvg__draw_tag_begin_layer && kind != kvg__draw_tag_end_layer) continue;

        const kvg_bool is_begin = kind == kvg__draw_tag_begin_layer;
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(i, kvg__layer_event_draw_index(r.events[event_i]), backend_name);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(is_begin, r.events[event_i] & KVG__LAYER_EVENT_BEGIN, backend_name);
        assert_layer_monoid_equal((kvg__layer_monoid){ .pops = unmatched, .pushes = open }, r.layers[event_i], event_i);
        event_i++;

        if (is_begin) open++;
        else if (open > 0) open--;
        else unmatched++;
    }
    TEST_ASSERT_EQUAL_UINT32(r.layers_n, event_i);
    TEST_ASSERT_EQUAL_UINT32(r.layers_n, expected.layer_index);
    return r;
}

static unsigned next_random(unsigned * const state)
{
    *state = *state * 1664525u + 1013904223u;
    return *state;
}

// any u32, so every kind (including unused ones) and flag combination
static void check_random_tags(const kvg_size draws_n, const unsigned seed)
{
    kvg_u32 * const tags = malloc((draws_n > 0 ? draws_n : 1) * sizeof(kvg_u32));
    TEST_ASSERT_NOT_NULL(tags);
    unsigned state = seed;
    for (kvg_size i = 0; i < draws_n; i++)
    {
        const unsigned hi = next_random(&state) >> 16;
        tags[i] = (hi << 16) | (next_random(&state) >> 16);
    }
    scan_result r = check_scan(tags, draws_n);
    free_result(&r);
    free(tags);
}

// Shapes and properly nested layers: depth before each event is its
// exclusive pushes, and no event sees an unmatched pop.
static void check_nested_layers(const kvg_size draws_n, const unsigned seed)
{
    kvg_u32 * const tags = malloc((draws_n > 0 ? draws_n : 1) * sizeof(kvg_u32));
    TEST_ASSERT_NOT_NULL(tags);
    unsigned state = seed;
    kvg_u32 depth = 0;
    for (kvg_size i = 0; i < draws_n; i++)
    {
        const kvg_size left = draws_n - i;
        const unsigned roll = (next_random(&state) >> 16) % 4u;
        if (depth >= left || (roll == 3u && depth > 0))
        {
            tags[i] = kvg__draw_tag_end_layer | kvg__draw_tag_coarse;
            depth--;
        }
        else if (roll == 2u && depth + 1 < left)
        {
            tags[i] = kvg__draw_tag_begin_layer | kvg__draw_tag_coarse | kvg__draw_tag_opacity;
            depth++;
        }
        else
        {
            tags[i] = kvg__draw_tag_solid | ((roll & 1u) ? kvg__draw_tag_hdr : 0u);
        }
    }
    TEST_ASSERT_EQUAL_UINT32(0, depth);

    scan_result r = check_scan(tags, draws_n);
    for (kvg_size k = 0; k < r.layers_n; k++) TEST_ASSERT_EQUAL_UINT32(0, r.layers[k].pops);
    free_result(&r);
    free(tags);
}

/************** draw scan ****************/

void test_draw_monoid_from_tag_for_every_kind_and_flag(void)
{
    // the low byte holds the kind and all the flags; the blend can't matter
    for (kvg_u32 low = 0; low < 256; low++)
    {
        for (kvg_u32 blend = 0; blend < 256; blend += 85)
        {
            const kvg__draw_tag tag = low | blend << 24;
            const kvg__draw_monoid actual = kvg__draw_monoid_from_tag(tag, 9);
            assert_draw_monoid_equal(reference_draw_monoid(tag), actual, low);
        }
    }
}

void test_single_draw(void)
{
    const kvg_u32 tags[] = { kvg__draw_tag_solid | kvg__draw_tag_brush_transform };
    scan_result r = check_scan(tags, 1);
    free_result(&r);
}

void test_one_workgroup_minus_one(void)
{
    check_random_tags(KVG__DRAW_TAG_SCAN_WG - 1, 1);
}

void test_one_workgroup(void)
{
    check_random_tags(KVG__DRAW_TAG_SCAN_WG, 2);
}

void test_one_workgroup_plus_one(void)
{
    check_random_tags(KVG__DRAW_TAG_SCAN_WG + 1, 3);
}

void test_many_workgroups(void)
{
    check_random_tags(KVG__DRAW_TAG_SCAN_WG * 37 + 123, 4);
}

void test_more_workgroups_than_one_reduced_chunk(void)
{
    // > 256 workgroups for both scans: scan_reduced loops with a carry
    check_random_tags(KVG__DRAW_TAG_SCAN_WG * (KVG__DRAW_TAG_SCAN_WG * 4 + 3) + 7, 5);
}

/************** layer scan ****************/

void test_no_layers(void)
{
    kvg_u32 tags[300];
    for (kvg_size i = 0; i < 300; i++) tags[i] = kvg__draw_tag_solid;
    scan_result r = check_scan(tags, 300);
    TEST_ASSERT_EQUAL_UINT32(0, r.layers_n);
    free_result(&r);
}

void test_one_layer(void)
{
    const kvg_u32 tags[] = {
        kvg__draw_tag_solid,
        kvg__draw_tag_begin_layer | kvg__draw_tag_coarse,
        kvg__draw_tag_solid,
        kvg__draw_tag_solid,
        kvg__draw_tag_end_layer | kvg__draw_tag_coarse,
    };
    scan_result r = check_scan(tags, 5);
    TEST_ASSERT_EQUAL_UINT32(2, r.layers_n);
    TEST_ASSERT_EQUAL_HEX32((1u << 1) | KVG__LAYER_EVENT_BEGIN, r.events[0]);
    TEST_ASSERT_EQUAL_HEX32(4u << 1, r.events[1]);
    TEST_ASSERT_EQUAL_UINT32(0, r.layers[0].pushes);
    TEST_ASSERT_EQUAL_UINT32(1, r.layers[1].pushes);
    free_result(&r);
}

// one layer nested thousands deep: the depth is carried through both scans'
// workgroups
void test_deep_nesting_crosses_workgroups(void)
{
    const kvg_size depth = KVG__LAYER_SCAN_WG * 3 + 5;
    const kvg_size draws_n = depth * 2 + 1;
    kvg_u32 * const tags = malloc(draws_n * sizeof(kvg_u32));
    TEST_ASSERT_NOT_NULL(tags);
    for (kvg_size i = 0; i < depth; i++) tags[i] = kvg__draw_tag_begin_layer;
    tags[depth] = kvg__draw_tag_solid;
    for (kvg_size i = 0; i < depth; i++) tags[depth + 1 + i] = kvg__draw_tag_end_layer;

    scan_result r = check_scan(tags, draws_n);
    TEST_ASSERT_EQUAL_UINT32(depth * 2, r.layers_n);
    TEST_ASSERT_EQUAL_UINT32(depth, r.layers[depth].pushes);
    TEST_ASSERT_EQUAL_UINT32(1, r.layers[depth * 2 - 1].pushes);
    free_result(&r);
    free(tags);
}

// ends before their begins: the scan counts the unmatched pops
void test_unbalanced_layers(void)
{
    const kvg_u32 tags[] = {
        kvg__draw_tag_end_layer,
        kvg__draw_tag_end_layer,
        kvg__draw_tag_begin_layer,
        kvg__draw_tag_solid,
        kvg__draw_tag_end_layer,
        kvg__draw_tag_end_layer,
        kvg__draw_tag_begin_layer,
    };
    scan_result r = check_scan(tags, 7);
    TEST_ASSERT_EQUAL_UINT32(2, r.layers[2].pops);
    TEST_ASSERT_EQUAL_UINT32(1, r.layers[3].pushes);
    TEST_ASSERT_EQUAL_UINT32(3, r.layers[5].pops);
    free_result(&r);
}

void test_nested_layers_small(void)
{
    check_nested_layers(KVG__LAYER_SCAN_WG - 3, 11);
}

void test_nested_layers_many_workgroups(void)
{
    check_nested_layers(KVG__DRAW_TAG_SCAN_WG * 23 + 9, 12);
}

void test_nested_layers_more_events_than_one_reduced_chunk(void)
{
    // about half the draws are layer events: > 256 layer scan workgroups
    check_nested_layers(KVG__LAYER_SCAN_WG * KVG__LAYER_SCAN_WG * 3, 13);
}

// one layer around thousands of siblings: its end, and every sibling's
// begin, link back across many blocks of events to its begin
void test_links_span_many_blocks(void)
{
    const kvg_size siblings = KVG__LAYER_LINK_BLOCK * 9 + 17;
    const kvg_size draws_n = siblings * 3 + 2;
    kvg_u32 * const tags = malloc(draws_n * sizeof(kvg_u32));
    TEST_ASSERT_NOT_NULL(tags);
    kvg_size i = 0;
    tags[i++] = kvg__draw_tag_begin_layer;
    for (kvg_size k = 0; k < siblings; k++)
    {
        tags[i++] = kvg__draw_tag_begin_layer;
        tags[i++] = kvg__draw_tag_solid;
        tags[i++] = kvg__draw_tag_end_layer;
    }
    tags[i++] = kvg__draw_tag_end_layer;
    TEST_ASSERT_EQUAL(draws_n, i);

    scan_result r = check_scan(tags, draws_n);
    TEST_ASSERT_EQUAL_UINT32(KVG__NOT_FOUND, r.links[0]);
    TEST_ASSERT_EQUAL_UINT32(0, r.links[r.layers_n - 1]);
    TEST_ASSERT_EQUAL_UINT32(0, r.links[r.layers_n - 3]);
    free_result(&r);
    free(tags);
}

/************** encoder streams ****************/

#define SCENE_DRAWS 700

static void * api_buffer;

static kvg_color_stop scene_stops[] = {
    { .offset = 0.0f, .color = { .s = { 1.0f, 0.0f, 0.0f, 1.0f } } },
    { .offset = 1.0f, .color = { .s = { 0.0f, 0.0f, 1.0f, 1.0f } } },
};

static void begin_scene(void)
{
    const kvg_options options = {
        .path_capacity = 64 * 1024,
        .frame_capacity = 4 * 1024 * 1024,
        .max_scopes = 16,
        .gradients_capacity = 8,
        .gradient_color_stops_capacity = 256,
        .gradient_colors_capacity = 64 * 1024,
        .max_images = 8,
        .atlas_dimensions = { .x = 256, .y = 256 },
    };
    kvg_api * api = KVG_NULL;
    kvg_size required_size = 0;
    TEST_ASSERT_EQUAL(kvg_alloc, kvg_api_init(&api, &options, 0, KVG_NULL, &required_size));
    api_buffer = malloc(required_size);
    TEST_ASSERT_NOT_NULL(api_buffer);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_api_init(&api, &options, required_size, api_buffer, &required_size));
    kvg_set_api(api);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

static void free_scene(void)
{
    kvg_set_api(KVG_NULL);
    free(api_buffer);
    api_buffer = KVG_NULL;
}

// the brush draw i paints with: solid SDR, solid HDR, or a gradient
static kvg_brush scene_brush(const int i, const kvg_brush * const gradients)
{
    switch (i % 4)
    {
        case 0: return (kvg_brush){ .kind = kvg_brush_kind_color, .data.color = { .s = { 0.25f, 0.5f, 1.0f, 1.0f } } };
        case 1: return (kvg_brush){ .kind = kvg_brush_kind_color, .data.color = { .s = { 2.0f, 0.5f, 0.0f, 1.0f } } };
        default: return gradients[i % 3];
    }
}

void test_encoder_stream(void)
{
    begin_scene();
    kvg__encoder * const encoder = &kvg_get_api()->encoder;

    kvg_brush gradients[3];
    for (int g = 0; g < 3; g++)
    {
        const kvg_linear_gradient gradient = {
            .extend = kvg_extend_pad,
            .stops = { .len = 2, .stops = scene_stops },
            .line = { .p0 = { .x = (float)g, .y = 0.0f }, .p1 = { .x = 10.0f, .y = 0.0f } },
        };
        TEST_ASSERT_EQUAL(kvg_ok, kvg_create_linear_gradient_brush(&gradient, &gradients[g]));
    }

    kvg_transform brush_transforms[2];
    kvg_transform_init_scale(&brush_transforms[0], 2.0f, 2.0f);
    kvg_transform_init_translate(&brush_transforms[1], 3.0f, 0.0f);
    const kvg_transform transform = KVG_IDENTITY;
    const kvg_stroke stroke = { .width = 2.0f };

    // per draw (index in the draw stream), the brush transform it was given
    const kvg_transform * expected_bt[SCENE_DRAWS * 4] = { 0 };
    kvg_bool is_shape[SCENE_DRAWS * 4] = { 0 };
    // per shape draw, the opacity folded into a solid color's alpha
    float opacity[SCENE_DRAWS * 4] = { 0 };

    for (int i = 0; i < SCENE_DRAWS; i++)
    {
        const kvg_transform * const fill_bt = i % 6 == 0 ? &brush_transforms[i % 12 == 0] : KVG_NULL;
        const kvg_transform * const stroke_bt = i % 5 == 0 ? &brush_transforms[1] : KVG_NULL;
        const kvg_bool fill = i % 5 != 2;
        const kvg_bool stroked = !fill || i % 3 != 0;
        const kvg__draw_desc desc = {
            .kind = kvg__coverage_tag_path,
            .transform = &transform,
            .fill = fill ? kvg_fill_non_zero : kvg_fill_none,
            .fill_brush = scene_brush(i, gradients),
            .fill_brush_transform = fill_bt,
            .stroke = stroked ? &stroke : KVG_NULL,
            .stroke_brush = scene_brush(i + 1, gradients),
            .stroke_brush_transform = stroke_bt,
            // fill + stroke with a mix or opacity draws an implicit layer
            .mix = i % 7 == 0 ? kvg_mix_screen : kvg_mix_normal,
            .opacity = i % 9 == 0 ? 0.5f : 1.0f,
        };

        const kvg_size first = encoder->draw_tags.len;
        TEST_ASSERT_EQUAL(kvg_ok, kvg__encoder_draw(encoder, &desc));
        // the shape draws, between an implicit layer's begin and end
        for (kvg_size d = first; d < encoder->draw_tags.len; d++)
        {
            if (kvg__draw_tag_is_layer(*kvg__draw_tags_get(&encoder->draw_tags, d))) continue;
            is_shape[d] = kvg_true;
        }
        // the first shape draw is the fill when there is one; inside an
        // implicit layer the layer carries the opacity
        kvg_size d = first;
        while (d < encoder->draw_tags.len && !is_shape[d]) d++;
        for (kvg_size k = d; k < encoder->draw_tags.len; k++) opacity[k] = d > first ? 1.0f : desc.opacity;
        if (fill)
        {
            expected_bt[d] = fill_bt;
            d++;
        }
        if (stroked) expected_bt[d] = stroke_bt;
    }

    const kvg_size draws_n = encoder->draw_tags.len;
    TEST_ASSERT_TRUE(draws_n > KVG__DRAW_TAG_SCAN_WG * 2);
    TEST_ASSERT_TRUE(encoder->layers_n > 0);

    kvg_u32 * const tags = malloc(draws_n * sizeof(kvg_u32));
    TEST_ASSERT_NOT_NULL(tags);
    kvg__encoder_pack_draw_tags(encoder, tags);
    for (kvg_size i = 0; i < draws_n; i++)
    {
        TEST_ASSERT_EQUAL_HEX32(*kvg__draw_tags_get(&encoder->draw_tags, i), tags[i]);
    }

    scan_result r = check_scan(tags, draws_n);
    TEST_ASSERT_EQUAL_UINT32(encoder->layers_n, r.layers_n);

    // What the later stages read: each draw's paint offset lands on its paint
    // words, and its brush transform index on the transform it was given.
    for (kvg_size i = 0; i < draws_n; i++)
    {
        const kvg__draw_monoid m = r.draws[i];
        const kvg_u32 size = kvg__draw_tag_paint_size(tags[i]);
        TEST_ASSERT_TRUE(m.paint_offset + size <= encoder->draw_paints.len);

        if (!is_shape[i]) continue;

        const kvg_u32 kind = tags[i] & kvg__draw_tag_kind_mask;
        const kvg_u32 paint = *kvg__draw_paints_get(&encoder->draw_paints, m.paint_offset);
        if (kind == kvg__draw_tag_linear_gradient)
        {
            // the brush's data offset: one of the three gradients'
            kvg_bool found = kvg_false;
            for (int g = 0; g < 3; g++)
            {
                const kvg__brush_record * const record = kvg__brush_records_get(&encoder->brush_records, gradients[g].data.index);
                found |= record->data_offset == paint;
            }
            TEST_ASSERT_TRUE_MESSAGE(found, "gradient paint word is no brush's data offset");
        }
        else
        {
            TEST_ASSERT_EQUAL_UINT32(kvg__draw_tag_solid, kind);
            if (tags[i] & kvg__draw_tag_hdr)
            {
                // r = 2.0 in f16, in the low half of the first word
                TEST_ASSERT_EQUAL_HEX16(0x4000, paint & 0xffffu);
            }
            else
            {
                TEST_ASSERT_EQUAL_HEX32(kvg_color_pack_sdr((kvg_color){ .s = { 0.25f, 0.5f, 1.0f, opacity[i] } }), paint);
            }
        }

        // the sticky brush transform in effect for this draw
        const kvg_u32 bt_index = m.brush_transform_index + ((tags[i] & kvg__draw_tag_brush_transform) ? 1u : 0u);
        TEST_ASSERT_TRUE(bt_index >= 1);
        const kvg_transform * const actual = kvg__transforms_get(&encoder->brush_transforms, bt_index - 1);
        const kvg_transform identity = KVG_IDENTITY;
        const kvg_transform * const want = expected_bt[i] != KVG_NULL ? expected_bt[i] : &identity;
        TEST_ASSERT_TRUE_MESSAGE(kvg_transform_equal(want, actual), "wrong brush transform");
    }

    // implicit layers never nest: begin at depth 0, end at depth 1
    for (kvg_size k = 0; k < r.layers_n; k++)
    {
        const kvg_bool is_begin = (r.events[k] & KVG__LAYER_EVENT_BEGIN) != 0;
        TEST_ASSERT_EQUAL_UINT32(0, r.layers[k].pops);
        TEST_ASSERT_EQUAL_UINT32(is_begin ? 0 : 1, r.layers[k].pushes);
    }

    // the totals are the encoder's counts
    const kvg__draw_monoid last = r.draws[draws_n - 1];
    const kvg__draw_monoid total = kvg__draw_monoid_combine(last, reference_draw_monoid(tags[draws_n - 1]));
    TEST_ASSERT_EQUAL_UINT32(encoder->draw_paints.len, total.paint_offset);
    TEST_ASSERT_EQUAL_UINT32(encoder->brush_transforms.len, total.brush_transform_index);
    TEST_ASSERT_EQUAL_UINT32(encoder->layers_n, total.layer_index);

    free_result(&r);
    free(tags);
    free_scene();
}

/************** main ****************/

static void run_all(void)
{
    RUN_TEST(test_single_draw);
    RUN_TEST(test_one_workgroup_minus_one);
    RUN_TEST(test_one_workgroup);
    RUN_TEST(test_one_workgroup_plus_one);
    RUN_TEST(test_many_workgroups);
    RUN_TEST(test_more_workgroups_than_one_reduced_chunk);
    RUN_TEST(test_no_layers);
    RUN_TEST(test_one_layer);
    RUN_TEST(test_deep_nesting_crosses_workgroups);
    RUN_TEST(test_unbalanced_layers);
    RUN_TEST(test_links_span_many_blocks);
    RUN_TEST(test_nested_layers_small);
    RUN_TEST(test_nested_layers_many_workgroups);
    RUN_TEST(test_nested_layers_more_events_than_one_reduced_chunk);
    RUN_TEST(test_encoder_stream);
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_draw_monoid_from_tag_for_every_kind_and_flag);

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
