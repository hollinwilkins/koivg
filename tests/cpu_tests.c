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
#define KVG_CPU_POOL

#include "koivg.h"

#include <stdlib.h>
#include <string.h>
#include <math.h>

// The CPU backend's stages against the same kernels run by koi's CPU
// runtime: both call the same per-element bodies, so outputs match exactly
// (lines in any order: the runtime bump-allocates from many threads).

typedef struct test_api
{
    kvg_api * api;
    void * buffer;
} test_api;

static koi_context * host;
static test_api koi_api;
static test_api cpu_api;

static kvg_cpu_pool * pool;

static test_api make_api_with(const kvg_backend backend, const kvg_bool threaded)
{
    const kvg_options options = {
        .run_jobs = threaded ? kvg_cpu_pool_run : KVG_NULL,
        .run_jobs_user = threaded ? pool : KVG_NULL,
        .cpu_threads = threaded ? 4u : 0u,
        .max_dimensions = { .x = 512, .y = 512 },
        .backend = backend,
        .path_capacity = 1024 * 1024,
        .frame_capacity = 32 * 1024 * 1024,
        .max_scopes = 16,
    };
    test_api t = {0};
    kvg_size size = 0;
    TEST_ASSERT_EQUAL(kvg_alloc, kvg_api_init(&t.api, &options, 0, KVG_NULL, &size));
    t.buffer = malloc(size);
    TEST_ASSERT_NOT_NULL(t.buffer);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_api_init(&t.api, &options, size, t.buffer, &size));
    return t;
}

static test_api make_api(const kvg_backend backend)
{
    return make_api_with(backend, kvg_false);
}

static void free_api(test_api * const t)
{
    kvg_api_release_device(t->api);
    free(t->buffer);
    *t = (test_api){0};
}

void setUp(void)
{
    koi_api = make_api(kvg_backend_koi);
    cpu_api = make_api(kvg_backend_cpu);
}

void tearDown(void)
{
    kvg_set_api(KVG_NULL);
    free_api(&cpu_api);
    free_api(&koi_api);
}

static void * read_back(koi_dptr(const void) const buffer, const kvg_size n)
{
    void * const out = malloc(n > 0 ? n : 1);
    TEST_ASSERT_NOT_NULL(out);
    if (n > 0) TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(out, buffer, n));
    return out;
}

/************** scenes ****************/

static kvg_u32 rng_state;

static float rnd(const float lo, const float hi)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return lo + (hi - lo) * (float)(rng_state >> 8) / (float)(1u << 24);
}

static void ok(const kvg_result r)
{
    TEST_ASSERT_EQUAL(kvg_ok, r);
}

static void shape(const kvg_u32 kind)
{
    ok(kvg_begin_path());
    const float x = rnd(-40.0f, 500.0f), y = rnd(-40.0f, 500.0f);
    ok(kvg_move_to(x, y));
    const kvg_u32 n = 1u + (kvg_u32)rnd(0.0f, 5.0f);
    for (kvg_u32 i = 0; i < n; i++)
    {
        const kvg_u32 seg = (kind + i) % 3u;
        if (seg == 0u) ok(kvg_line_to(rnd(-40.0f, 550.0f), rnd(-40.0f, 550.0f)));
        else if (seg == 1u) ok(kvg_quad_to(rnd(-40.0f, 550.0f), rnd(-40.0f, 550.0f), rnd(-40.0f, 550.0f), rnd(-40.0f, 550.0f)));
        else ok(kvg_cubic_to(rnd(-40.0f, 550.0f), rnd(-40.0f, 550.0f), rnd(-40.0f, 550.0f), rnd(-40.0f, 550.0f), rnd(-40.0f, 550.0f), rnd(-40.0f, 550.0f)));
    }
    if (kind & 1u) ok(kvg_close());
    if (kind % 5u == 0u)
    {
        ok(kvg_move_to(x + 10.0f, y + 10.0f));
        ok(kvg_line_to(x + 40.0f, y + 12.0f));
        ok(kvg_quad_to(x + 30.0f, y + 50.0f, x + 8.0f, y + 30.0f));
    }
    ok(kvg_end_path());
}

// fills, strokes (every join and cap), both, under transforms; rects;
// layers and path and rect clips, nested
static kvg_bool scene_layers = kvg_true;

static void scene(const kvg_u32 seed, const kvg_u32 paths_n)
{
    rng_state = seed;
    kvg_u32 open[8];
    kvg_u32 open_n = 0;
    for (kvg_u32 i = 0; i < paths_n; i++)
    {
        const kvg_u32 kind = (kvg_u32)rnd(0.0f, 1000.0f);
        if (scene_layers && i % 23u == 7u && open_n < 8u)
        {
            const kvg_u32 what = kind % 3u;
            if (what == 0u) ok(kvg_push_layer());
            else if (what == 1u)
            {
                ok(kvg_set_transform(&(kvg_transform)KVG_IDENTITY));
                ok(kvg_clip_rect(rnd(-20.0f, 300.0f), rnd(-20.0f, 300.0f), rnd(10.0f, 400.0f), rnd(10.0f, 400.0f)));
            }
            else
            {
                ok(kvg_set_fill(kvg_fill_non_zero));
                ok(kvg_begin_clip());
                ok(kvg_move_to(rnd(-20.0f, 200.0f), rnd(-20.0f, 200.0f)));
                ok(kvg_cubic_to(rnd(0.0f, 500.0f), rnd(0.0f, 500.0f), rnd(0.0f, 500.0f), rnd(0.0f, 500.0f), rnd(100.0f, 500.0f), rnd(100.0f, 500.0f)));
                ok(kvg_line_to(rnd(0.0f, 100.0f), rnd(200.0f, 500.0f)));
                ok(kvg_close());
                ok(kvg_end_clip());
            }
            open[open_n++] = what;
        }
        if (i % 31u == 30u && open_n > 0u) ok(open[--open_n] == 0u ? kvg_pop_layer() : kvg_pop_clip());
        if (i % 13u == 5u)
        {
            ok(kvg_push_scope());
            ok(kvg_set_transform(&(kvg_transform)KVG_IDENTITY));
            ok(kvg_set_stroke(&(kvg_stroke){ 0 }));
            ok(kvg_set_fill(kvg_fill_non_zero));
            ok(kvg_set_fill_color((kvg_color){ .c = { rnd(0, 1), rnd(0, 1), rnd(0, 1), 1.0f } }));
            ok(kvg_draw_rect(rnd(-30.0f, 480.0f), rnd(-30.0f, 480.0f), rnd(1.0f, 200.0f), rnd(1.0f, 200.0f)));
            ok(kvg_pop_scope());
        }
        if (i % 17u == 0u)
        {
            const kvg_transform t = { .c = { rnd(0.5f, 1.5f), rnd(-0.3f, 0.3f), rnd(-0.3f, 0.3f), rnd(0.5f, 1.5f), rnd(-20.0f, 20.0f), rnd(-20.0f, 20.0f) } };
            ok(kvg_set_transform(&t));
        }
        const kvg_bool fill = kind % 3u != 2u;
        const kvg_bool stroke = kind % 3u != 0u;
        ok(kvg_set_fill(fill ? (kind & 8u ? kvg_fill_even_odd : kvg_fill_non_zero) : kvg_fill_none));
        const kvg_stroke s = {
            .width = stroke ? rnd(0.5f, 12.0f) : 0.0f,
            .join = (kvg_join)(kind % 3u),
            .miter_limit = rnd(1.0f, 8.0f),
            .start_cap = (kvg_cap)((kind / 3u) % 3u),
            .end_cap = (kvg_cap)((kind / 9u) % 3u),
        };
        ok(kvg_set_stroke(&s));
        ok(kvg_set_fill_color((kvg_color){ .c = { rnd(0, 1), rnd(0, 1), rnd(0, 1), 1.0f } }));
        ok(kvg_set_stroke_color((kvg_color){ .c = { rnd(0, 1), rnd(0, 1), rnd(0, 1), 1.0f } }));
        shape(kind);
    }
    while (open_n > 0u) ok(open[--open_n] == 0u ? kvg_pop_layer() : kvg_pop_clip());
}

/************** running both ****************/

static int compare_lines(const void * const a, const void * const b)
{
    return memcmp(a, b, sizeof(kvg__line));
}

static void check_layers_and_clips(const kvg__frame_buffers * const b, const kvg__cpu_frame * const f)
{
    const kvg__frame_info info = f->info;
    void * const draw_monoids = read_back(b->draw_monoids, info.draws_n * sizeof(kvg__draw_monoid));
    void * const events = read_back(b->layer_events, info.layers_n * sizeof(kvg_u32));
    void * const layer_monoids = read_back(b->layer_monoids, info.layers_n * sizeof(kvg__layer_monoid));
    void * const links = read_back(b->layer_links, info.layers_n * sizeof(kvg_u32));
    const kvg_size begins_n = cpu_api.api->encoder.layer_begins_n;
    void * const clips = read_back(b->layer_clips, begins_n * sizeof(kvg__bbox));
    void * const clip_indices = read_back(b->draw_clip_indices, info.draws_n * sizeof(kvg_u32));
    void * const bboxes = read_back(b->coverage_bboxes, info.draws_n * sizeof(kvg__bbox));
    TEST_ASSERT_EQUAL_MEMORY(draw_monoids, f->draw_monoids, info.draws_n * sizeof(kvg__draw_monoid));
    TEST_ASSERT_EQUAL_MEMORY(events, f->layer_events, info.layers_n * sizeof(kvg_u32));
    TEST_ASSERT_EQUAL_MEMORY(layer_monoids, f->layer_monoids, info.layers_n * sizeof(kvg__layer_monoid));
    TEST_ASSERT_EQUAL_MEMORY(links, f->layer_links, info.layers_n * sizeof(kvg_u32));
    TEST_ASSERT_EQUAL_MEMORY(clips, f->layer_clips, begins_n * sizeof(kvg__bbox));
    TEST_ASSERT_EQUAL_MEMORY(clip_indices, f->draw_clip_indices, info.draws_n * sizeof(kvg_u32));
    TEST_ASSERT_EQUAL_MEMORY(bboxes, f->coverage_bboxes, info.draws_n * sizeof(kvg__bbox));
    free(bboxes);
    free(clip_indices);
    free(clips);
    free(links);
    free(layer_monoids);
    free(events);
    free(draw_monoids);
}

// a tile by what it is, not its line's index (lines differ in order)
typedef struct tile_key
{
    kvg_u32 xy;
    kvg_u32 winding;
    kvg__line line;
} tile_key;

static int compare_keys(const void * const a, const void * const b)
{
    return memcmp(a, b, sizeof(tile_key));
}

static tile_key key_of(const kvg__tile t, const kvg__line * const lines)
{
    tile_key k;
    memset(&k, 0, sizeof(k));
    k.xy = t.xy;
    if (t.line == KVG__TILE_ANALYTIC)
    {
        k.winding = 2u;
        return k;
    }
    k.winding = kvg__tile_winding(t.line) ? 1u : 0u;
    k.line = lines[t.line >> 1u];
    return k;
}

// each draw's tiles: the same ones, sorted by position
static void check_tiles(const kvg__frame_buffers * const b, const kvg__cpu_frame * const f, const kvg_u32 tiles_n)
{
    const kvg_u32 draws_n = f->info.draws_n;
    TEST_ASSERT_EQUAL_UINT32(tiles_n, f->tiles_n);
    kvg_u32 * const offsets = read_back(b->draw_tile_offsets, (draws_n + 1u) * sizeof(kvg_u32));
    TEST_ASSERT_EQUAL_MEMORY(offsets, f->tile_offsets, (draws_n + 1u) * sizeof(kvg_u32));
    kvg__tile * const tiles = read_back(b->tiles_scratch, tiles_n * sizeof(kvg__tile));
    kvg__line * const lines = read_back(b->lines, f->lines_n * sizeof(kvg__line));
    tile_key * const a = malloc((tiles_n > 0 ? tiles_n : 1) * sizeof(tile_key));
    tile_key * const c = malloc((tiles_n > 0 ? tiles_n : 1) * sizeof(tile_key));
    TEST_ASSERT_NOT_NULL(a);
    TEST_ASSERT_NOT_NULL(c);
    for (kvg_u32 d = 0; d < draws_n; d++)
    {
        const kvg_u32 first = offsets[d], end = offsets[d + 1u];
        for (kvg_u32 i = first; i < end; i++)
        {
            TEST_ASSERT_EQUAL_UINT32(d, f->tiles[i].coverage_index);
            TEST_ASSERT_EQUAL_UINT32(d, tiles[i].coverage_index);
            if (i > first) TEST_ASSERT_TRUE(f->tiles[i - 1u].xy <= f->tiles[i].xy);
            if (i > first) TEST_ASSERT_TRUE(tiles[i - 1u].xy <= tiles[i].xy);
            a[i] = key_of(tiles[i], lines);
            c[i] = key_of(f->tiles[i], f->lines);
        }
        qsort(a + first, end - first, sizeof(tile_key), compare_keys);
        qsort(c + first, end - first, sizeof(tile_key), compare_keys);
    }
    TEST_ASSERT_EQUAL_MEMORY(a, c, tiles_n * sizeof(tile_key));
    free(c);
    free(a);
    free(lines);
    free(tiles);
    free(offsets);
}

// the same strips; alphas to a level (the GPU sums a row's carries in a
// tree, the CPU in order)
static void check_strips(const kvg__frame_buffers * const b, const kvg__cpu_frame * const f, const kvg_u32 strips_n)
{
    TEST_ASSERT_EQUAL_UINT32(strips_n, f->strips_n);
    kvg__strip * const strips = read_back(b->strips, strips_n * sizeof(kvg__strip));
    TEST_ASSERT_EQUAL_MEMORY(strips, f->strips, strips_n * sizeof(kvg__strip));
    const kvg__device * const device = &koi_api.api->device;
    const kvg_size texels_n = (kvg_size)device->alphas_rows * KVG__ALPHAS_TEXTURE_WIDTH * 4u;
    TEST_ASSERT_TRUE(texels_n >= f->alphas_n);
    kvg_u32 * const alphas = malloc((texels_n > 0 ? texels_n : 1) * sizeof(kvg_u32));
    TEST_ASSERT_NOT_NULL(alphas);
    if (texels_n > 0) TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(device->alphas, 0, 0, alphas, 0));
    kvg_u32 off = 0;
    for (kvg_u32 i = 0; i < f->alphas_n; i++)
    {
        for (kvg_u32 r = 0; r < 4u; r++)
        {
            const int a = (int)((alphas[i] >> (8u * r)) & 0xffu);
            const int c = (int)((f->alphas[i] >> (8u * r)) & 0xffu);
            TEST_ASSERT_TRUE(a - c <= 1 && c - a <= 1);
            if (a != c) off++;
        }
    }
    TEST_ASSERT_TRUE(off * 1000u <= f->alphas_n * 4u);
    free(alphas);
    free(strips);
}

// the koi run of the frame the koi api encoded, then the CPU's of the same
static void run_front(const kvg_u32 seed, const kvg_u32 paths_n)
{
    kvg_set_api(koi_api.api);
    ok(kvg_begin_frame());
    scene(seed, paths_n);
    ok(kvg__api_write_frame(koi_api.api));
    kvg__device * const device = &koi_api.api->device;
    const kvg__frame_buffers * const b = &device->buffers;
    kvg__bump bump;
    for (kvg_u32 run = 0; run < 6u; run++)
    {
        ok(kvg__path_tag_scan_launch(b->path_tags, b->path_reduced, b->path_monoids, b->info.path_tags_n));
        ok(kvg__coverage_tag_scan_launch(b->coverage_tags, b->coverage_reduced, b->coverage_monoids, b->info.draws_n));
        ok(kvg__draw_tag_scan_launch(b->draw_tags, b->draw_reduced, b->draw_monoids, b->info.draws_n));
        ok(kvg__layer_scan_launch(
            b->draw_tags, b->draw_monoids, b->layer_events, b->layer_reduced, b->layer_monoids,
            b->layer_block_min, b->layer_links, b->info.draws_n, b->info.layers_n
        ));
        ok(kvg__device_flatten(device));
        ok(kvg__device_clip(device));
        ok(kvg__device_tile(device));
        ok(kvg__device_segsort(device));
        ok(kvg__device_strips(device));
        ok(kvg__device_read_bump(device, &bump));
        if (bump.failed == 0u) break;
        ok(kvg__device_grow(device, &bump));
    }
    TEST_ASSERT_EQUAL_UINT32(0, bump.failed);

    kvg_set_api(cpu_api.api);
    ok(kvg_begin_frame());
    scene(seed, paths_n);
    ok(kvg_end_frame());
    const kvg__cpu_frame * const f = &cpu_api.api->cpu.frame;
    const kvg__frame_info info = b->info;
    TEST_ASSERT_EQUAL_MEMORY(&info, &f->info, sizeof(info));
    if (paths_n >= 100u)
    {
        TEST_ASSERT_TRUE(info.layers_n > 0u);
        TEST_ASSERT_TRUE(f->analytic_n > 0u);
        TEST_ASSERT_TRUE(cpu_api.api->encoder.layer_begins_n > 0u);
    }

    const kvg_u32 path_words_n = kvg__path_tag_prefix_tag_words_n(info.path_tags_n);
    const kvg_u32 coverage_words_n = kvg__coverage_tag_prefix_tag_words_n(info.draws_n);
    void * const path_monoids = read_back(b->path_monoids, path_words_n * sizeof(kvg__path_monoid));
    void * const coverage_monoids = read_back(b->coverage_monoids, coverage_words_n * sizeof(kvg__coverage_monoid));
    TEST_ASSERT_EQUAL_MEMORY(path_monoids, f->path_monoids, path_words_n * sizeof(kvg__path_monoid));
    TEST_ASSERT_EQUAL_MEMORY(coverage_monoids, f->coverage_monoids, coverage_words_n * sizeof(kvg__coverage_monoid));

    void * const entries = read_back(b->path_entries, info.paths_n * sizeof(kvg__path_entry));
    void * const bboxes = read_back(b->coverage_bboxes, info.draws_n * sizeof(kvg__bbox));
    kvg__segment * const segments = read_back(b->segments, info.path_tags_n * sizeof(kvg__segment));
    koi_f32_2 * const starts = read_back(b->fill_starts, info.path_tags_n * sizeof(koi_f32_2));
    TEST_ASSERT_EQUAL_MEMORY(entries, f->path_entries, info.paths_n * sizeof(kvg__path_entry));
    TEST_ASSERT_EQUAL_MEMORY(bboxes, f->coverage_bboxes, info.draws_n * sizeof(kvg__bbox));

    // only the entries flatten reads are written: segments of stroked
    // paths' tags, fill starts of filled paths' tags
    const kvg__path_entry * const pe = f->path_entries;
    kvg_u32 compared = 0;
    for (kvg_u32 i = 0; i < info.path_tags_n; i++)
    {
        const kvg_u32 tag = kvg__tag_byte(f->path_tags, i);
        if ((tag & kvg__path_tag_segment_mask) == 0u) continue;
        const kvg__path_monoid m = kvg__path_tag_prefix_tag_monoid(f->path_tags, f->path_monoids, i);
        const kvg__path_entry e = kvg__path_entry_of(pe, info.paths_n, m.path_index - 1u);
        if (e.fill != KVG__NOT_FOUND) TEST_ASSERT_EQUAL_MEMORY(&starts[i], &f->fill_starts[i], sizeof(koi_f32_2));
        if (e.stroke != KVG__NOT_FOUND) TEST_ASSERT_EQUAL_MEMORY(&segments[i], &f->segments[i], sizeof(kvg__segment));
        compared++;
    }
    TEST_ASSERT_TRUE(compared > 0);

    TEST_ASSERT_EQUAL_UINT32(bump.lines, f->lines_n);
    kvg__line * const koi_lines = read_back(b->lines, bump.lines * sizeof(kvg__line));
    kvg__line * const cpu_lines = malloc((bump.lines > 0 ? bump.lines : 1) * sizeof(kvg__line));
    TEST_ASSERT_NOT_NULL(cpu_lines);
    memcpy(cpu_lines, f->lines, bump.lines * sizeof(kvg__line));
    qsort(koi_lines, bump.lines, sizeof(kvg__line), compare_lines);
    qsort(cpu_lines, bump.lines, sizeof(kvg__line), compare_lines);
    TEST_ASSERT_EQUAL_MEMORY(koi_lines, cpu_lines, bump.lines * sizeof(kvg__line));

    check_layers_and_clips(b, f);
    check_tiles(b, f, bump.tiles);
    check_strips(b, f, bump.strips);

    free(cpu_lines);
    free(koi_lines);
    free(starts);
    free(segments);
    free(bboxes);
    free(entries);
    free(coverage_monoids);
    free(path_monoids);

    kvg_set_api(koi_api.api);
    ok(kvg_end_frame());
}

void test_front_small(void)
{
    run_front(1u, 12u);
}

void test_front_many(void)
{
    run_front(7u, 600u);
    run_front(99u, 3000u);
}

// the CPU frame's wide tiles' strips end the arena (the line soup did
// while flattening, then the tiles, then the strips)
void test_wide_strips_end_the_arena(void)
{
    kvg_set_api(cpu_api.api);
    ok(kvg_begin_frame());
    scene(5u, 50u);
    ok(kvg_end_frame());
    const kvg__cpu_frame * const f = &cpu_api.api->cpu.frame;
    const mems_bump * const arena = &cpu_api.api->frame_arena;
    TEST_ASSERT_TRUE(f->strips_n > 0);
    const kvg_u32 n = f->wide_offsets[f->wide_columns * f->wide_rows];
    TEST_ASSERT_TRUE(n >= f->strips_n);
    TEST_ASSERT_TRUE((kvg_u8 *)(f->wide_strips + n) == (kvg_u8 *)arena->buffer + arena->len);
}

// a frame whose lines don't fit the arena fails with kvg_alloc
void test_lines_overflow(void)
{
    free_api(&cpu_api);
    const kvg_options options = {
        .max_dimensions = { .x = 512, .y = 512 },
        .backend = kvg_backend_cpu,
        .path_capacity = 1024 * 1024,
        .frame_capacity = 512 * 1024,
        .max_scopes = 16,
    };
    kvg_size size = 0;
    TEST_ASSERT_EQUAL(kvg_alloc, kvg_api_init(&cpu_api.api, &options, 0, KVG_NULL, &size));
    cpu_api.buffer = malloc(size);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_api_init(&cpu_api.api, &options, size, cpu_api.buffer, &size));
    kvg_set_api(cpu_api.api);
    ok(kvg_begin_frame());
    scene(3u, 1000u);
    TEST_ASSERT_TRUE(cpu_api.api->frame_arena.len < cpu_api.api->frame_arena.capacity / 2u);
    TEST_ASSERT_EQUAL(kvg_alloc, kvg_end_frame());
    kvg_frame_stats stats;
    ok(kvg_get_frame_stats(&stats));
    TEST_ASSERT_EQUAL_UINT64(1, stats.overflowed_frames);

    // and the next frame that fits draws
    ok(kvg_begin_frame());
    scene(3u, 10u);
    ok(kvg_end_frame());
    TEST_ASSERT_TRUE(cpu_api.api->cpu.frame.lines_n > 0);
}

/************** pixels ****************/

static const float * cpu_pixels(void)
{
    kvg_pixels p;
    ok(kvg_get_target_pixels(&p));
    TEST_ASSERT_EQUAL_UINT32(512, p.width);
    return p.data;
}

// a rect on whole pixels: exactly its color there, the clear color around
void test_cpu_rect(void)
{
    kvg_set_api(cpu_api.api);
    ok(kvg_clear((kvg_color){ .c = { 0.0f, 0.0f, 0.0f, 1.0f } }));
    ok(kvg_begin_frame());
    ok(kvg_set_stroke(&(kvg_stroke){ 0 }));
    ok(kvg_set_fill(kvg_fill_non_zero));
    ok(kvg_set_fill_color((kvg_color){ .c = { 1.0f, 0.0f, 0.0f, 1.0f } }));
    ok(kvg_draw_rect(10.0f, 20.0f, 300.0f, 7.0f));
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();
    for (kvg_u32 y = 0; y < 40u; y++)
    {
        for (kvg_u32 x = 0; x < 330u; x++)
        {
            const float * const c = &px[((kvg_size)y * 512u + x) * 4u];
            const kvg_bool in = x >= 10u && x < 310u && y >= 20u && y < 27u;
            TEST_ASSERT_EQUAL_FLOAT(in ? 1.0f : 0.0f, c[0]);
            TEST_ASSERT_EQUAL_FLOAT(0.0f, c[1]);
            TEST_ASSERT_EQUAL_FLOAT(1.0f, c[3]);
        }
    }
}

// a triangle's coverage adds up to its area; half-transparent over it
// blends src-over
void test_cpu_triangle_area(void)
{
    kvg_set_api(cpu_api.api);
    ok(kvg_clear((kvg_color){ .c = { 0.0f, 0.0f, 0.0f, 0.0f } }));
    ok(kvg_begin_frame());
    ok(kvg_set_stroke(&(kvg_stroke){ 0 }));
    ok(kvg_set_fill(kvg_fill_non_zero));
    ok(kvg_set_fill_color((kvg_color){ .c = { 1.0f, 1.0f, 1.0f, 1.0f } }));
    ok(kvg_begin_path());
    ok(kvg_move_to(13.3f, 7.1f));
    ok(kvg_line_to(480.2f, 90.7f));
    ok(kvg_line_to(101.9f, 333.6f));
    ok(kvg_close());
    ok(kvg_end_path());
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();
    double sum = 0.0;
    for (kvg_size i = 0; i < 512u * 512u; i++) sum += px[i * 4u + 3u];
    const double area = 0.5 * fabs((480.2 - 13.3) * (333.6 - 7.1) - (101.9 - 13.3) * (90.7 - 7.1));
    TEST_ASSERT_TRUE(fabs(sum - area) < area * 0.002);
}

static koi_context * gpu;

static float half_to_float(const kvg_u16 h)
{
    const int e = (h >> 10) & 0x1f;
    const int m = h & 0x3ff;
    float v = e == 0 ? (float)m / 1024.0f / 16384.0f : (1.0f + (float)m / 1024.0f) * (float)(1 << e) / 32768.0f;
    return (h & 0x8000) ? -v : v;
}

// the same scene (no layers or clips: those are coarse) drawn by the GPU's
// fast path and the CPU: alike to the alphas' and the target's precision
void test_cpu_matches_gpu(void)
{
    if (gpu == KVG_NULL) TEST_IGNORE_MESSAGE("no GPU");
    koi_set_context(gpu);
    test_api g = make_api(kvg_backend_koi);
    TEST_ASSERT_TRUE(g.api->device.active);
    const kvg_color background = { .c = { 1.0f, 1.0f, 1.0f, 1.0f } };
    scene_layers = kvg_false;
    for (kvg_u32 seed = 11u; seed < 14u; seed++)
    {
        kvg_set_api(g.api);
        ok(kvg_set_overflow_policy(kvg_overflow_policy_rerun));
        ok(kvg_clear(background));
        ok(kvg_begin_frame());
        scene(seed, 400u);
        ok(kvg_end_frame());
        kvg_u16 * const half = malloc(512u * 512u * 4u * sizeof(kvg_u16));
        TEST_ASSERT_NOT_NULL(half);
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(kvg_get_target(), 0, 0, half, 0));

        kvg_set_api(cpu_api.api);
        ok(kvg_clear(background));
        ok(kvg_begin_frame());
        scene(seed, 400u);
        ok(kvg_end_frame());
        const float * const px = cpu_pixels();
        double worst = 0.0;
        kvg_size off = 0;
        for (kvg_size i = 0; i < 512u * 512u * 4u; i++)
        {
            const double d = fabs((double)half_to_float(half[i]) - (double)px[i]);
            if (d > worst) worst = d;
            if (d > 0.004) off++;
        }
        free(half);
        TEST_ASSERT_TRUE_MESSAGE(worst < 0.03, "a pixel far from the GPU's");
        TEST_ASSERT_TRUE_MESSAGE(off < 512u * 512u * 4u / 1000u, "too many pixels off the GPU's");
    }
    scene_layers = kvg_true;
    kvg_set_api(KVG_NULL);
    free_api(&g);
    koi_set_context(host);
}

// the same frames on 4 threads: the same lines, tiles, strips and pixels
// (jobs split work in order, so nothing depends on which thread ran what)
void test_threads_match(void)
{
    test_api threaded = make_api_with(kvg_backend_cpu, kvg_true);
    const kvg_color background = { .c = { 1.0f, 1.0f, 1.0f, 1.0f } };
    for (kvg_u32 seed = 21u; seed < 25u; seed++)
    {
        const kvg_u32 paths_n = seed == 21u ? 20u : 4000u;
        kvg_set_api(cpu_api.api);
        ok(kvg_clear(background));
        ok(kvg_begin_frame());
        scene(seed, paths_n);
        ok(kvg_end_frame());
        kvg_set_api(threaded.api);
        ok(kvg_clear(background));
        ok(kvg_begin_frame());
        scene(seed, paths_n);
        ok(kvg_end_frame());

        const kvg__cpu_frame * const a = &cpu_api.api->cpu.frame;
        const kvg__cpu_frame * const b = &threaded.api->cpu.frame;
        TEST_ASSERT_EQUAL_UINT32(a->lines_n, b->lines_n);
        TEST_ASSERT_EQUAL_MEMORY(a->lines, b->lines, a->lines_n * sizeof(kvg__line));
        TEST_ASSERT_EQUAL_MEMORY(a->coverage_bboxes, b->coverage_bboxes, a->info.draws_n * sizeof(kvg__bbox));
        TEST_ASSERT_EQUAL_UINT32(a->tiles_n, b->tiles_n);
        TEST_ASSERT_EQUAL_MEMORY(a->tile_offsets, b->tile_offsets, (a->info.draws_n + 1u) * sizeof(kvg_u32));
        TEST_ASSERT_EQUAL_MEMORY(a->tiles, b->tiles, a->tiles_n * sizeof(kvg__tile));
        TEST_ASSERT_EQUAL_UINT32(a->alphas_n, b->alphas_n);
        TEST_ASSERT_EQUAL_MEMORY(a->alphas, b->alphas, a->alphas_n * sizeof(kvg_u32));
        TEST_ASSERT_EQUAL_UINT32(a->strips_n, b->strips_n);
        TEST_ASSERT_EQUAL_MEMORY(a->strips, b->strips, a->strips_n * sizeof(kvg__strip));
        TEST_ASSERT_EQUAL_MEMORY(cpu_api.api->cpu.target, threaded.api->cpu.target, 512u * 512u * 4u * sizeof(float));
    }
    kvg_set_api(KVG_NULL);
    free_api(&threaded);
}

// a few big round paths, then many small ones: the first jobs' lines
// outgrow their shares of a tight soup (and run again last)
static void lopsided_scene(void)
{
    ok(kvg_set_stroke(&(kvg_stroke){ 0 }));
    ok(kvg_set_fill(kvg_fill_non_zero));
    for (kvg_u32 i = 0; i < 40u; i++)
    {
        const float r = 200.0f + (float)i;
        ok(kvg_begin_path());
        ok(kvg_move_to(256.0f + r, 256.0f));
        for (kvg_u32 k = 1u; k <= 16u; k++)
        {
            const float a0 = (float)(k - 1u) * 0.3926991f, a1 = (float)k * 0.3926991f;
            ok(kvg_cubic_to(256.0f + r * cosf(a0) - r * 0.13f * sinf(a0), 256.0f + r * sinf(a0) + r * 0.13f * cosf(a0),
                256.0f + r * cosf(a1) + r * 0.13f * sinf(a1), 256.0f + r * sinf(a1) - r * 0.13f * cosf(a1),
                256.0f + r * cosf(a1), 256.0f + r * sinf(a1)));
        }
        ok(kvg_close());
        ok(kvg_end_path());
    }
    for (kvg_u32 i = 0; i < 2000u; i++)
    {
        const float x = (float)(i % 50u) * 10.0f, y = (float)(i / 50u) * 10.0f;
        ok(kvg_begin_path());
        ok(kvg_move_to(x, y));
        ok(kvg_line_to(x + 5.0f, y));
        ok(kvg_line_to(x, y + 5.0f));
        ok(kvg_close());
        ok(kvg_end_path());
    }
}

// a job whose lines outgrow its share flattens again after the others are
// packed: the same lines (in another order), filling the soup exactly
void test_flatten_share_overflow(void)
{
    kvg_set_api(cpu_api.api);
    ok(kvg_begin_frame());
    lopsided_scene();
    kvg__cpu_frame * const a = &cpu_api.api->cpu.frame;
    ok(kvg__cpu_write_frame(cpu_api.api, a));
    ok(kvg__cpu_scan(cpu_api.api, a));
    ok(kvg__cpu_flatten(cpu_api.api, a));
    const kvg_size lines_at = (kvg_size)((kvg_u8 *)a->lines - (kvg_u8 *)cpu_api.api->frame_arena.buffer);

    test_api threaded = make_api_with(kvg_backend_cpu, kvg_true);
    kvg_set_api(threaded.api);
    ok(kvg_begin_frame());
    lopsided_scene();
    kvg__cpu_frame * const b = &threaded.api->cpu.frame;
    mems_bump * const arena = &threaded.api->frame_arena;
    ok(kvg__cpu_write_frame(threaded.api, b));
    ok(kvg__cpu_scan(threaded.api, b));
    const kvg_size capacity = arena->capacity;
    arena->capacity = lines_at + (kvg_size)a->lines_n * sizeof(kvg__line);
    ok(kvg__cpu_flatten(threaded.api, b));
    arena->capacity = capacity;

    TEST_ASSERT_EQUAL_UINT32(a->lines_n, b->lines_n);
    kvg__line * const x = malloc(a->lines_n * sizeof(kvg__line));
    kvg__line * const y = malloc(b->lines_n * sizeof(kvg__line));
    memcpy(x, a->lines, a->lines_n * sizeof(kvg__line));
    memcpy(y, b->lines, b->lines_n * sizeof(kvg__line));
    TEST_ASSERT_TRUE(memcmp(x, y, a->lines_n * sizeof(kvg__line)) != 0);
    qsort(x, a->lines_n, sizeof(kvg__line), compare_lines);
    qsort(y, b->lines_n, sizeof(kvg__line), compare_lines);
    TEST_ASSERT_EQUAL_MEMORY(x, y, a->lines_n * sizeof(kvg__line));
    free(y);
    free(x);
    ok(kvg_end_frame());
    kvg_set_api(cpu_api.api);
    ok(kvg_end_frame());
    kvg_set_api(KVG_NULL);
    free_api(&threaded);
}

// a pool runs every index once, run after run
static _Atomic kvg_u32 pool_hits[1000];

static void pool_mark(void * const job, const kvg_u32 i)
{
    (void)job;
    atomic_fetch_add(&pool_hits[i], 1u);
}

void test_pool_runs_each_once(void)
{
    for (kvg_u32 run = 0; run < 200u; run++)
    {
        const kvg_u32 n = 1u + (run * 37u) % 1000u;
        for (kvg_u32 i = 0; i < 1000u; i++) atomic_store(&pool_hits[i], 0u);
        kvg_cpu_pool_run(pool, pool_mark, KVG_NULL, n);
        for (kvg_u32 i = 0; i < 1000u; i++) TEST_ASSERT_EQUAL_UINT32(i < n ? 1u : 0u, atomic_load(&pool_hits[i]));
    }
}

int main(void)
{
    UNITY_BEGIN();
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_init_host(&host));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_cpu_pool_create(4u, &pool));
    koi_set_context(host);
    RUN_TEST(test_front_small);
    RUN_TEST(test_front_many);
    RUN_TEST(test_wide_strips_end_the_arena);
    RUN_TEST(test_lines_overflow);
    RUN_TEST(test_pool_runs_each_once);
    RUN_TEST(test_threads_match);
    RUN_TEST(test_flatten_share_overflow);
    RUN_TEST(test_cpu_rect);
    RUN_TEST(test_cpu_triangle_area);
    const koi_backend gpu_order[] = { KOI_BACKEND_METAL, KOI_BACKEND_VULKAN, KOI_BACKEND_WEBGPU, KOI_BACKEND_NONE };
    if (getenv("KOI_BACKEND") == KVG_NULL && koi_init(gpu_order, &gpu) == KOI_SUCCESS)
    {
        koi_set_context(host);
    }
    else
    {
        gpu = KVG_NULL;
    }
    RUN_TEST(test_cpu_matches_gpu);
    if (gpu != KVG_NULL) koi_context_destroy(gpu);
    kvg_cpu_pool_destroy(pool);
    koi_context_destroy(host);
    return UNITY_END();
}
