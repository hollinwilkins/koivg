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

// Clip bounds (kvg__layer_clip, kvg__draw_clip) on hand-built streams of
// draw tags, coverage tags and coverage bboxes, run through the draw scan,
// the layer scan and the clip kernels. Every draw's bounds must match a
// reference that walks the draws with a stack of clip boxes: the viewport at
// the bottom; a begin draw gets the top, then pushes the top narrowed by its
// box (unless its coverage is none); an end gets the top, then pops; other
// draws get the top. Every test runs on Koi's CPU runtime, then again on the
// default GPU backend when one starts.

static const char * backend_name = "";

void setUp(void)
{
}

void tearDown(void)
{
}

typedef struct stream
{
    kvg_u32 * draw_tags;
    kvg_u8 * coverage_tags;
    kvg__bbox * bboxes;
    kvg_size n;
} stream;

static stream stream_alloc(const kvg_size n)
{
    stream s;
    s.n = n;
    s.draw_tags = calloc(n > 0 ? n : 1, sizeof(kvg_u32));
    s.coverage_tags = calloc(n + 4, 1);
    s.bboxes = calloc(n > 0 ? n : 1, sizeof(kvg__bbox));
    TEST_ASSERT_NOT_NULL(s.draw_tags);
    TEST_ASSERT_NOT_NULL(s.coverage_tags);
    TEST_ASSERT_NOT_NULL(s.bboxes);
    return s;
}

static void stream_free(stream * const s)
{
    free(s->draw_tags);
    free(s->coverage_tags);
    free(s->bboxes);
}

static const kvg__bbox empty_bbox = { KVG__BBOX_EMPTY_MIN, KVG__BBOX_EMPTY_MIN, KVG__BBOX_EMPTY_MAX, KVG__BBOX_EMPTY_MAX };

static void set_draw(stream * const s, const kvg_size i, const kvg_u32 draw_tag, const kvg_u8 coverage_tag, const kvg__bbox bbox)
{
    s->draw_tags[i] = draw_tag;
    s->coverage_tags[i] = coverage_tag;
    s->bboxes[i] = bbox;
}

static kvg__frame_info viewport_info(const kvg_u32 x, const kvg_u32 y, const kvg_u32 width, const kvg_u32 height)
{
    kvg__frame_info info = { 0 };
    info.viewport_x = x;
    info.viewport_y = y;
    info.viewport_width = width;
    info.viewport_height = height;
    return info;
}

/************** reference ****************/

static kvg__bbox * reference_clips(const stream * const s, const kvg__frame_info info)
{
    kvg__bbox * const clips = malloc((s->n > 0 ? s->n : 1) * sizeof(kvg__bbox));
    kvg__bbox * const stack = malloc((s->n + 1) * sizeof(kvg__bbox));
    TEST_ASSERT_NOT_NULL(clips);
    TEST_ASSERT_NOT_NULL(stack);
    kvg_size top = 0;
    stack[0] = (kvg__bbox){
        (kvg_i32)info.viewport_x,
        (kvg_i32)info.viewport_y,
        (kvg_i32)(info.viewport_x + info.viewport_width),
        (kvg_i32)(info.viewport_y + info.viewport_height),
    };

    for (kvg_size i = 0; i < s->n; i++)
    {
        const kvg_u32 kind = s->draw_tags[i] & kvg__draw_tag_kind_mask;
        clips[i] = stack[top];
        if (kind == kvg__draw_tag_begin_layer)
        {
            kvg__bbox next = stack[top];
            if ((s->coverage_tags[i] & kvg__coverage_tag_kind_mask) != kvg__coverage_tag_none)
            {
                next = kvg__bbox_intersect(next, s->bboxes[i]);
            }
            stack[++top] = next;
        }
        else if (kind == kvg__draw_tag_end_layer && top > 0)
        {
            top--;
        }
    }

    free(stack);
    return clips;
}

/************** running the kernels ****************/

// Uploads the stream, scans it, computes the clip bounds and checks every
// draw's (its layer_clips entry by its index, or the viewport) against the
// reference. Returns the device's draw clips, resolved (caller frees).
static kvg__bbox * check_clips(const stream * const s, const kvg__frame_info info)
{
    const kvg_size n = s->n;
    kvg_size layers_n = 0;
    kvg_size begins_n = 0;
    for (kvg_size i = 0; i < n; i++)
    {
        layers_n += kvg__draw_tag_is_layer(s->draw_tags[i]);
        begins_n += (s->draw_tags[i] & kvg__draw_tag_kind_mask) == kvg__draw_tag_begin_layer;
    }

    const kvg_size alloc_n = n > 0 ? n : 1;
    const kvg_size layers_alloc = layers_n > 0 ? layers_n : 1;
    const kvg_u32 coverage_words_n = kvg__coverage_tag_prefix_tag_words_n((unsigned)n);
    const kvg_u32 draw_groups_n = kvg__draw_tag_scan_groups_n(n);
    const kvg_u32 layer_groups_n = kvg__layer_scan_groups_n(layers_n);
    const kvg_u32 blocks_n = kvg__layer_link_blocks_n(layers_n);

    koi_dptr(kvg__frame_info) d_info;
    koi_dptr(kvg_u32) d_tags;
    koi_dptr(kvg_u32) d_coverage;
    koi_dptr(kvg__bbox) d_bboxes;
    koi_dptr(kvg__draw_monoid) d_draw_reduced;
    koi_dptr(kvg__draw_monoid) d_draws;
    koi_dptr(kvg_u32) d_events;
    koi_dptr(kvg__layer_monoid) d_layer_reduced;
    koi_dptr(kvg__layer_monoid) d_layers;
    koi_dptr(kvg_u32) d_block_min;
    koi_dptr(kvg_u32) d_links;
    koi_dptr(kvg__bbox) d_layer_clips;
    koi_dptr(kvg_u32) d_indices;
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc2(&d_info, sizeof(kvg__frame_info), &(koi_malloc_options){ .uniform = 1 }));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_tags, alloc_n * sizeof(kvg_u32)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_coverage, (coverage_words_n > 0 ? coverage_words_n : 1) * sizeof(kvg_u32)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_bboxes, alloc_n * sizeof(kvg__bbox)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_draw_reduced, (draw_groups_n > 0 ? draw_groups_n : 1) * sizeof(kvg__draw_monoid)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_draws, alloc_n * sizeof(kvg__draw_monoid)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_events, layers_alloc * sizeof(kvg_u32)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_layer_reduced, (layer_groups_n > 0 ? layer_groups_n : 1) * sizeof(kvg__layer_monoid)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_layers, layers_alloc * sizeof(kvg__layer_monoid)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_block_min, (blocks_n > 0 ? blocks_n : 1) * sizeof(kvg_u32)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_links, layers_alloc * sizeof(kvg_u32)));
    // one clip per begin
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_layer_clips, (begins_n > 0 ? begins_n : 1) * sizeof(kvg__bbox)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_indices, alloc_n * sizeof(kvg_u32)));

    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(d_info, &info, sizeof(info)));
    if (n > 0)
    {
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(d_tags, s->draw_tags, n * sizeof(kvg_u32)));
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(d_coverage, s->coverage_tags, coverage_words_n * sizeof(kvg_u32)));
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(d_bboxes, s->bboxes, n * sizeof(kvg__bbox)));
    }

    TEST_ASSERT_EQUAL(kvg_ok, kvg__draw_tag_scan_launch(d_tags, d_draw_reduced, d_draws, n));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__layer_scan_launch(
        d_tags, d_draws, d_events, d_layer_reduced, d_layers, d_block_min, d_links, n, layers_n
    ));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__clip_launch(
        d_info, d_coverage, d_bboxes, d_tags, d_draws, d_events, d_links, d_layers, d_layer_clips, d_indices, n, layers_n
    ));

    kvg__bbox * const actual = malloc(alloc_n * sizeof(kvg__bbox));
    TEST_ASSERT_NOT_NULL(actual);
    kvg_u32 * const indices = malloc(alloc_n * sizeof(kvg_u32));
    kvg__bbox * const layer_clips = malloc((begins_n > 0 ? begins_n : 1) * sizeof(kvg__bbox));
    TEST_ASSERT_NOT_NULL(indices);
    TEST_ASSERT_NOT_NULL(layer_clips);
    if (n > 0) TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(indices, d_indices, n * sizeof(kvg_u32)));
    if (begins_n > 0) TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(layer_clips, d_layer_clips, begins_n * sizeof(kvg__bbox)));
    const kvg__bbox viewport = {
        (kvg_i32)info.viewport_x,
        (kvg_i32)info.viewport_y,
        (kvg_i32)(info.viewport_x + info.viewport_width),
        (kvg_i32)(info.viewport_y + info.viewport_height),
    };
    for (kvg_size i = 0; i < n; i++)
    {
        TEST_ASSERT_TRUE_MESSAGE(indices[i] == KVG__NOT_FOUND || indices[i] < begins_n, backend_name);
        actual[i] = indices[i] == KVG__NOT_FOUND ? viewport : layer_clips[indices[i]];
    }
    free(indices);
    free(layer_clips);

    kvg__bbox * const expected = reference_clips(s, info);
    char message[200];
    for (kvg_size i = 0; i < n; i++)
    {
        snprintf(message, sizeof(message), "%s: draw %zu (tag %#x): (%d %d %d %d), expected (%d %d %d %d)",
            backend_name, (size_t)i, s->draw_tags[i],
            actual[i].x0, actual[i].y0, actual[i].x1, actual[i].y1,
            expected[i].x0, expected[i].y0, expected[i].x1, expected[i].y1);
        TEST_ASSERT_EQUAL_MEMORY_MESSAGE(&expected[i], &actual[i], sizeof(kvg__bbox), message);
    }
    free(expected);

    koi_free(d_info);
    koi_free(d_tags);
    koi_free(d_coverage);
    koi_free(d_bboxes);
    koi_free(d_draw_reduced);
    koi_free(d_draws);
    koi_free(d_events);
    koi_free(d_layer_reduced);
    koi_free(d_layers);
    koi_free(d_block_min);
    koi_free(d_links);
    koi_free(d_layer_clips);
    koi_free(d_indices);
    return actual;
}

static unsigned next_random(unsigned * const state)
{
    *state = *state * 1664525u + 1013904223u;
    return *state >> 8;
}

static kvg__bbox random_bbox(unsigned * const state)
{
    if (next_random(state) % 16u == 0u) return empty_bbox;
    const kvg_i32 x0 = (kvg_i32)(next_random(state) % 700u) - 100;
    const kvg_i32 y0 = (kvg_i32)(next_random(state) % 500u) - 100;
    return (kvg__bbox){
        x0,
        y0,
        x0 + (kvg_i32)(next_random(state) % 400u),
        y0 + (kvg_i32)(next_random(state) % 300u),
    };
}

// Random draws: shapes, clip layers, plain layers (coverage none), and,
// when `unbalanced`, ends with nothing open.
static void check_random(const kvg_size n, const unsigned seed, const kvg_bool unbalanced)
{
    stream s = stream_alloc(n);
    unsigned state = seed;
    kvg_u32 depth = 0;
    for (kvg_size i = 0; i < n; i++)
    {
        const unsigned roll = next_random(&state) % 8u;
        if (roll == 0u)
        {
            const kvg_bool clip = next_random(&state) % 3u != 0u;
            set_draw(&s, i, kvg__draw_tag_begin_layer | kvg__draw_tag_coarse,
                clip ? kvg__coverage_tag_path | kvg__coverage_tag_fill : kvg__coverage_tag_none,
                clip ? random_bbox(&state) : empty_bbox);
            depth++;
        }
        else if (roll == 1u && (depth > 0 || unbalanced))
        {
            set_draw(&s, i, kvg__draw_tag_end_layer | kvg__draw_tag_coarse, kvg__coverage_tag_none, empty_bbox);
            if (depth > 0) depth--;
        }
        else
        {
            set_draw(&s, i, kvg__draw_tag_solid, kvg__coverage_tag_path | kvg__coverage_tag_fill, random_bbox(&state));
        }
    }
    free(check_clips(&s, viewport_info(10, 20, 500, 300)));
    stream_free(&s);
}

/************** tests ****************/

void test_no_draws(void)
{
    stream s = stream_alloc(0);
    free(check_clips(&s, viewport_info(0, 0, 100, 100)));
    stream_free(&s);
}

// without layers every draw gets the viewport
void test_no_layers(void)
{
    stream s = stream_alloc(5);
    for (kvg_size i = 0; i < 5; i++)
    {
        set_draw(&s, i, kvg__draw_tag_solid, kvg__coverage_tag_path | kvg__coverage_tag_fill, (kvg__bbox){ 1, 2, 3, 4 });
    }
    kvg__bbox * const clips = check_clips(&s, viewport_info(7, 8, 50, 60));
    TEST_ASSERT_EQUAL_INT32(7, clips[4].x0);
    TEST_ASSERT_EQUAL_INT32(68, clips[4].y1);
    free(clips);
    stream_free(&s);
}

// nested clips and a plain layer, spelled out
void test_nested_clips(void)
{
    const kvg_u8 clip = kvg__coverage_tag_path | kvg__coverage_tag_fill;
    const kvg_u8 shape = kvg__coverage_tag_path | kvg__coverage_tag_fill;
    const kvg__bbox a = { 10, 10, 60, 60 };
    const kvg__bbox b = { 40, 0, 90, 50 };
    stream s = stream_alloc(10);
    set_draw(&s, 0, kvg__draw_tag_begin_layer, clip, a);
    set_draw(&s, 1, kvg__draw_tag_solid, shape, (kvg__bbox){ 0, 0, 1, 1 });
    set_draw(&s, 2, kvg__draw_tag_begin_layer, clip, b);
    set_draw(&s, 3, kvg__draw_tag_solid, shape, (kvg__bbox){ 0, 0, 1, 1 });
    set_draw(&s, 4, kvg__draw_tag_begin_layer, kvg__coverage_tag_none, empty_bbox);
    set_draw(&s, 5, kvg__draw_tag_solid, shape, (kvg__bbox){ 0, 0, 1, 1 });
    set_draw(&s, 6, kvg__draw_tag_end_layer, kvg__coverage_tag_none, empty_bbox);
    set_draw(&s, 7, kvg__draw_tag_end_layer, kvg__coverage_tag_none, empty_bbox);
    set_draw(&s, 8, kvg__draw_tag_end_layer, kvg__coverage_tag_none, empty_bbox);
    set_draw(&s, 9, kvg__draw_tag_solid, shape, (kvg__bbox){ 0, 0, 1, 1 });

    kvg__bbox * const clips = check_clips(&s, viewport_info(0, 0, 100, 100));
    const kvg__bbox viewport = { 0, 0, 100, 100 };
    const kvg__bbox ab = { 40, 10, 60, 50 };
    const kvg__bbox expected[10] = { viewport, a, a, ab, ab, ab, ab, ab, a, viewport };
    TEST_ASSERT_EQUAL_MEMORY(expected, clips, sizeof(expected));
    free(clips);
    stream_free(&s);
}

// a clip that ended up empty (a path with no lines) clips everything inside
void test_empty_clip(void)
{
    stream s = stream_alloc(3);
    set_draw(&s, 0, kvg__draw_tag_begin_layer, kvg__coverage_tag_path | kvg__coverage_tag_fill, empty_bbox);
    set_draw(&s, 1, kvg__draw_tag_solid, kvg__coverage_tag_path | kvg__coverage_tag_fill, (kvg__bbox){ 0, 0, 5, 5 });
    set_draw(&s, 2, kvg__draw_tag_end_layer, kvg__coverage_tag_none, empty_bbox);
    kvg__bbox * const clips = check_clips(&s, viewport_info(0, 0, 100, 100));
    TEST_ASSERT_TRUE(clips[1].x0 >= clips[1].x1);
    free(clips);
    stream_free(&s);
}

void test_random_small(void)
{
    check_random(200, 1, kvg_false);
}

void test_random_many_workgroups(void)
{
    check_random(KVG__CLIP_WG * 60 + 13, 2, kvg_false);
}

void test_random_unbalanced(void)
{
    check_random(KVG__CLIP_WG * 7 + 5, 3, kvg_true);
}

// deep nesting across many link blocks: each level narrows a little
void test_deep_nesting(void)
{
    const kvg_size depth = KVG__LAYER_LINK_BLOCK * 2 + 9;
    stream s = stream_alloc(depth * 3);
    kvg_size i = 0;
    for (kvg_size d = 0; d < depth; d++)
    {
        const kvg_i32 k = (kvg_i32)(d % 200);
        set_draw(&s, i++, kvg__draw_tag_begin_layer, kvg__coverage_tag_path | kvg__coverage_tag_fill, (kvg__bbox){ k, 0, 1000 - k, 1000 });
        set_draw(&s, i++, kvg__draw_tag_solid, kvg__coverage_tag_path | kvg__coverage_tag_fill, (kvg__bbox){ 0, 0, 1, 1 });
    }
    for (kvg_size d = 0; d < depth; d++)
    {
        set_draw(&s, i++, kvg__draw_tag_end_layer, kvg__coverage_tag_none, empty_bbox);
    }
    free(check_clips(&s, viewport_info(0, 0, 1000, 1000)));
    stream_free(&s);
}

/************** main ****************/

static void run_all(void)
{
    RUN_TEST(test_no_draws);
    RUN_TEST(test_no_layers);
    RUN_TEST(test_nested_clips);
    RUN_TEST(test_empty_clip);
    RUN_TEST(test_random_small);
    RUN_TEST(test_random_many_workgroups);
    RUN_TEST(test_random_unbalanced);
    RUN_TEST(test_deep_nesting);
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
