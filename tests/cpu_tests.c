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
#define KVG_CPU_POOL

#include "koivg.h"
#define SPRITEZ_IMPLEMENTATION
#include "spritez.h"

#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>

// The CPU backend against the GPU pipeline's kernels run by koi's CPU
// runtime: the same strips (its front end takes each path through the
// kernels' per-element bodies), alphas to a level (a row's carries summed in
// order, not in a tree); then against Metal's pixels, on threads, and when
// memory runs out.

typedef struct test_api
{
    kvg_api * api;
    void * buffer;
} test_api;

static koi_context * host;
static test_api koi_api;
static test_api cpu_api;

static kvg_cpu_pool * pool;
// the gradient format the next apis made take
static kvg_gradient_format test_gradient_format = kvg_gradient_format_half16;

static test_api make_api_sized(const kvg_backend backend, const kvg_bool threaded, const kvg_size cpu_frame)
{
    const kvg_options options = {
        .start_jobs = threaded ? kvg_cpu_pool_start : KVG_NULL,
        .finish_jobs = threaded ? kvg_cpu_pool_finish : KVG_NULL,
        .jobs_user = threaded ? pool : KVG_NULL,
        .cpu_frame_capacity = cpu_frame,
        .max_dimensions = { .x = 512, .y = 512 },
        .backend = backend,
        .gradient_format = test_gradient_format,
        .path_capacity = 1024 * 1024,
        .frame_capacity = 32 * 1024 * 1024,
        .max_scopes = 16,
        .max_filter_layers = 12,
    };
    test_api t = {0};
    kvg_size size = 0;
    TEST_ASSERT_EQUAL(kvg_alloc, kvg_api_init(&t.api, &options, 0, KVG_NULL, &size));
    t.buffer = malloc(size);
    TEST_ASSERT_NOT_NULL(t.buffer);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_api_init(&t.api, &options, size, t.buffer, &size));
    return t;
}

static test_api make_api_with(const kvg_backend backend, const kvg_bool threaded)
{
    return make_api_sized(backend, threaded, 256u * 1024u * 1024u);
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

#define ok(r) TEST_ASSERT_EQUAL(kvg_ok, (r))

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

/************** strips ****************/

// the koi run's strips and alpha columns (the GPU pipeline's, through
// strips)
static void koi_strips(const kvg_u32 seed, const kvg_u32 paths_n, kvg__strip ** const strips, kvg_u32 * const strips_n, kvg_u32 ** const alphas, kvg_size * const alphas_n)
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
        ok(kvg__device_strip_pool(device));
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
    *strips_n = bump.strips;
    *strips = read_back(b->strips, bump.strips * sizeof(kvg__strip));
    *alphas_n = (kvg_size)device->alphas_rows * KVG__ALPHAS_TEXTURE_WIDTH * 4u;
    *alphas = malloc((*alphas_n > 0 ? *alphas_n : 1) * sizeof(kvg_u32));
    TEST_ASSERT_NOT_NULL(*alphas);
    if (*alphas_n > 0) TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(device->alphas, 0, 0, *alphas, 0));
    ok(kvg_end_frame());
}

static void cpu_frame(const test_api * const t, const kvg_u32 seed, const kvg_u32 paths_n)
{
    kvg_set_api(t->api);
    ok(kvg_clear((kvg_color){ .c = { 1.0f, 1.0f, 1.0f, 1.0f } }));
    ok(kvg_begin_frame());
    scene(seed, paths_n);
    ok(kvg_end_frame());
}

static kvg_u32 batches_n(const test_api * const t)
{
    kvg_u32 n = 0;
    for (const kvg__cpu_batch * b = t->api->cpu.batches; b != KVG_NULL; b = b->next) n++;
    return n;
}

// the CPU's strips are the GPU pipeline's (layers aside: the CPU bounds
// tiles by the target, not by clips), its alphas within a level
static void check_strips(const kvg_u32 seed, const kvg_u32 paths_n)
{
    scene_layers = kvg_false;
    kvg__strip * strips;
    kvg_u32 strips_n;
    kvg_u32 * alphas;
    kvg_size alphas_n;
    koi_strips(seed, paths_n, &strips, &strips_n, &alphas, &alphas_n);
    cpu_frame(&cpu_api, seed, paths_n);
    scene_layers = kvg_true;

    const kvg__cpu_frame * const f = &cpu_api.api->cpu.frame;
    TEST_ASSERT_EQUAL_UINT32(strips_n, f->strips_n);
    TEST_ASSERT_EQUAL_MEMORY(strips, f->strips, strips_n * sizeof(kvg__strip));
    TEST_ASSERT_TRUE(alphas_n >= f->alphas_n);
    kvg_size off = 0;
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
    TEST_ASSERT_TRUE(off * 1000u <= (kvg_size)f->alphas_n * 4u);
    free(alphas);
    free(strips);
}

void test_strips_small(void)
{
    check_strips(1u, 12u);
}

// many batches (started while the scene's encoded), transforms and styles
// carried into them
void test_strips_many(void)
{
    check_strips(7u, 600u);
    TEST_ASSERT_TRUE(batches_n(&cpu_api) > 1u);
    check_strips(99u, 3000u);
    TEST_ASSERT_TRUE(batches_n(&cpu_api) > 4u);
}

// a path with more lines than a job's first room: the batch runs again in
// more
static void big_path(void)
{
    ok(kvg_set_stroke(&(kvg_stroke){ .width = 3.0f }));
    ok(kvg_set_fill(kvg_fill_non_zero));
    ok(kvg_begin_path());
    ok(kvg_move_to(256.0f, 6.0f));
    for (kvg_u32 k = 1u; k <= 4000u; k++)
    {
        const float a = (float)k * 0.0157f, r = 250.0f - (float)(k % 7u) * 3.0f;
        ok(kvg_quad_to(256.0f + r * cosf(a - 0.008f) * 1.01f, 256.0f + r * sinf(a - 0.008f) * 1.01f, 256.0f + r * cosf(a), 256.0f + r * sinf(a)));
    }
    ok(kvg_close());
    ok(kvg_end_path());
}

void test_big_path(void)
{
    kvg_set_api(cpu_api.api);
    ok(kvg_clear((kvg_color){ .c = { 1.0f, 1.0f, 1.0f, 1.0f } }));
    ok(kvg_begin_frame());
    big_path();
    ok(kvg_end_frame());
    const kvg__cpu_scratch * grown = KVG_NULL;
    for (kvg_u32 i = 0; i < KVG__CPU_SCRATCH_SLOTS; i++)
    {
        if (cpu_api.api->cpu.scratch[i].temp_cap > KVG__CPU_SCRATCH_TEMP) grown = &cpu_api.api->cpu.scratch[i];
    }
    TEST_ASSERT_NOT_NULL(grown);
    TEST_ASSERT_TRUE(cpu_api.api->cpu.frame.strips_n > 100u);
}

// a frame past the CPU arena draws nothing and says so; the next that fits
// draws
void test_frame_overflow(void)
{
    test_api small = make_api_sized(kvg_backend_cpu, kvg_false, 3u * 1024u * 1024u);
    kvg_set_api(small.api);
    ok(kvg_begin_frame());
    scene(3u, 6000u);
    TEST_ASSERT_EQUAL(kvg_alloc, kvg_end_frame());
    kvg_frame_stats stats;
    ok(kvg_get_frame_stats(&stats));
    TEST_ASSERT_EQUAL_UINT64(1, stats.overflowed_frames);
    ok(kvg_begin_frame());
    scene(3u, 5u);
    ok(kvg_end_frame());
    TEST_ASSERT_TRUE(small.api->cpu.frame.strips_n > 0);
    kvg_set_api(KVG_NULL);
    free_api(&small);
}

/************** threads ****************/

// the same frames on 4 threads: the same strips, alphas and pixels (a
// batch's work doesn't depend on which thread ran it)
void test_threads_match(void)
{
    test_api threaded = make_api_with(kvg_backend_cpu, kvg_true);
    for (kvg_u32 seed = 21u; seed < 25u; seed++)
    {
        const kvg_u32 paths_n = seed == 21u ? 20u : 4000u;
        cpu_frame(&cpu_api, seed, paths_n);
        cpu_frame(&threaded, seed, paths_n);
        const kvg__cpu_frame * const a = &cpu_api.api->cpu.frame;
        const kvg__cpu_frame * const b = &threaded.api->cpu.frame;
        TEST_ASSERT_EQUAL_UINT32(a->strips_n, b->strips_n);
        TEST_ASSERT_EQUAL_MEMORY(a->strips, b->strips, a->strips_n * sizeof(kvg__strip));
        TEST_ASSERT_EQUAL_UINT32(a->alphas_n, b->alphas_n);
        TEST_ASSERT_EQUAL_MEMORY(a->alphas, b->alphas, a->alphas_n * sizeof(kvg_u32));
        TEST_ASSERT_EQUAL_MEMORY(cpu_api.api->cpu.target, threaded.api->cpu.target, 512u * 512u * 4u * sizeof(float));
    }
    kvg_set_api(KVG_NULL);
    free_api(&threaded);
}

// a pool runs every call once, started runs overlapping
static _Atomic kvg_u32 pool_hits[1000];

static void pool_mark(void * const job, const kvg_u32 i)
{
    atomic_fetch_add(&pool_hits[(kvg_u32)(uintptr_t)job + i], 1u);
}

void test_pool_runs_each_once(void)
{
    for (kvg_u32 run = 0; run < 200u; run++)
    {
        const kvg_u32 n = 1u + (run * 37u) % 500u;
        for (kvg_u32 i = 0; i < 1000u; i++) atomic_store(&pool_hits[i], 0u);
        kvg_cpu_pool_start(pool, pool_mark, (void *)(uintptr_t)0u, n);
        kvg_cpu_pool_start(pool, pool_mark, (void *)(uintptr_t)500u, n);
        kvg_cpu_pool_finish(pool);
        for (kvg_u32 i = 0; i < 1000u; i++)
        {
            TEST_ASSERT_EQUAL_UINT32((i % 500u) < n ? 1u : 0u, atomic_load(&pool_hits[i]));
        }
    }
}

/************** pixels ****************/

static koi_context * gpu;

static void circle(float cx, float cy, float r);
static void fill_color(float r, float g, float b, float a);
static void circle_commands(float cx, float cy, float r);

// external textures: an 8-bit 2-layer array (layer 1) and a float one, as
// koi textures on the GPU and kvg_cpu_texture on the CPU
static kvg_u8 rings8[2][16 * 16 * 4];
static float ramp32[4 * 2 * 4];

static void textures_scene(const kvg_u32 frame)
{
    (void)frame;
    for (int l = 0; l < 2; l++)
    {
        for (int i = 0; i < 16 * 16; i++)
        {
            const int x = i % 16, y = i / 16;
            const kvg_u8 a = (kvg_u8)(((x + y) & 3) ? 255 : 120);
            rings8[l][i * 4 + 0] = (kvg_u8)((l ? x * 16 : 200) * a / 255);
            rings8[l][i * 4 + 1] = (kvg_u8)((y * 16) * a / 255);
            rings8[l][i * 4 + 2] = (kvg_u8)((l ? 60 : 255 - x * 16) * a / 255);
            rings8[l][i * 4 + 3] = a;
        }
    }
    for (int i = 0; i < 8; i++)
    {
        ramp32[i * 4 + 0] = 0.25f * (float)(i % 4) + 0.1f;
        ramp32[i * 4 + 1] = i < 4 ? 0.8f : 1.6f;
        ramp32[i * 4 + 2] = 0.3f;
        ramp32[i * 4 + 3] = 1.0f;
    }
    static koi_texture * rings = KVG_NULL;
    static koi_texture * ramp = KVG_NULL;
    const kvg_bool cpu = kvg_get_backend() == kvg_backend_cpu;
    if (!cpu && rings == KVG_NULL)
    {
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_create(koi_texture_desc(.format = KOI_FORMAT_RGBA8_UNORM, .width = 16, .height = 16, .depth_or_layers = 2), &rings));
        for (int l = 0; l < 2; l++) TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_write(rings, 0, (uint32_t)l, rings8[l], 0));
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_create(koi_texture_desc(.format = KOI_FORMAT_RGBA32_FLOAT, .width = 4, .height = 2), &ramp));
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_write(ramp, 0, 0, ramp32, 0));
    }
    static const kvg_cpu_texture rings_cpu = { .pixels = rings8, .format = kvg_pixel_format_rgba8, .width = 16, .height = 16, .layers = 2 };
    static const kvg_cpu_texture ramp_cpu = { .pixels = ramp32, .format = kvg_pixel_format_rgba32f, .width = 4, .height = 2, .layers = 1 };

    ok(kvg_set_stroke(&(kvg_stroke){ 0 }));
    ok(kvg_set_fill(kvg_fill_non_zero));
    kvg_transform a;
    kvg_transform_init_translate(&a, 30.0f, 30.0f);
    kvg_transform_scale(&a, 8.0f, 8.0f);
    ok(kvg_set_fill_texture(&(kvg_texture){ .transform = &a, .texture = rings, .cpu = &rings_cpu, .layer = 1, .quality = kvg_quality_high, .extend_x = kvg_extend_reflect, .extend_y = kvg_extend_repeat }));
    ok(kvg_draw_rect(30.0f, 30.0f, 300.0f, 200.0f));
    kvg_transform b;
    kvg_transform_init_translate(&b, 100.0f, 260.0f);
    kvg_transform_scale(&b, 60.0f, 90.0f);
    ok(kvg_set_fill_texture(&(kvg_texture){ .transform = &b, .texture = ramp, .cpu = &ramp_cpu, .quality = kvg_quality_medium }));
    circle(220.0f, 350.0f, 120.0f);
    ok(kvg_set_fill_texture(&(kvg_texture){ .transform = &a, .texture = rings, .cpu = &rings_cpu, .layer = 0 }));
    circle(400.0f, 120.0f, 80.0f);
}

static float half_to_float(const kvg_u16 h)
{
    const int e = (h >> 10) & 0x1f;
    const int m = h & 0x3ff;
    float v = e == 0 ? (float)m / 1024.0f / 16384.0f : (1.0f + (float)m / 1024.0f) * (float)(1 << e) / 32768.0f;
    return (h & 0x8000) ? -v : v;
}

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

// kvg_clear_viewport clears the viewport only, under the frame's draws
// (after kvg_clear's whole target)
void test_cpu_clear_viewport(void)
{
    kvg_set_api(cpu_api.api);
    ok(kvg_clear((kvg_color){ .c = { 0.0f, 0.0f, 1.0f, 1.0f } }));
    ok(kvg_set_viewport(32, 32, 64, 64));
    ok(kvg_begin_frame());
    ok(kvg_clear_viewport((kvg_color){ .c = { 1.0f, 0.0f, 0.0f, 1.0f } }));
    ok(kvg_set_stroke(&(kvg_stroke){ 0 }));
    ok(kvg_set_fill(kvg_fill_non_zero));
    ok(kvg_set_fill_color((kvg_color){ .c = { 0.0f, 1.0f, 0.0f, 1.0f } }));
    ok(kvg_draw_rect(0.0f, 0.0f, 16.0f, 16.0f));
    ok(kvg_end_frame());
    ok(kvg_set_viewport(0, 0, 512, 512));
    const float * const px = cpu_pixels();
    for (kvg_u32 y = 0; y < 128u; y++)
    {
        for (kvg_u32 x = 0; x < 128u; x++)
        {
            const float * const c = &px[((kvg_size)y * 512u + x) * 4u];
            const kvg_bool in = x >= 32u && x < 96u && y >= 32u && y < 96u;
            const kvg_bool drawn = x >= 32u && x < 48u && y >= 32u && y < 48u;
            TEST_ASSERT_EQUAL_FLOAT(in && !drawn ? 1.0f : 0.0f, c[0]);
            TEST_ASSERT_EQUAL_FLOAT(drawn ? 1.0f : 0.0f, c[1]);
            TEST_ASSERT_EQUAL_FLOAT(in ? 0.0f : 1.0f, c[2]);
        }
    }
}

// a profiled stroke on the CPU: its widest all along (its profile's on
// koi's backend alone)
void test_cpu_profiled_stroke(void)
{
    kvg_set_api(cpu_api.api);
    ok(kvg_clear((kvg_color){ .c = { 0.0f, 0.0f, 0.0f, 1.0f } }));
    ok(kvg_begin_frame());
    ok(kvg_set_fill(kvg_fill_none));
    const kvg_stroke_knot taper[] = { { 0.0f, 0.0f, 0.0f }, { 1.0f, 3.0f, 5.0f } };
    const kvg_stroke_profile profile = { .along = kvg_stroke_along_fraction, .knots_len = 2, .knots = taper };
    ok(kvg_set_stroke(&(kvg_stroke){ .width = 1.0f, .profile = &profile }));
    ok(kvg_set_stroke_color((kvg_color){ .c = { 1.0f, 0.0f, 0.0f, 1.0f } }));
    ok(kvg_begin_path());
    ok(kvg_move_to(20.0f, 40.0f));
    ok(kvg_line_to(300.0f, 40.0f));
    ok(kvg_end_path());
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();
    for (kvg_u32 y = 30; y < 50u; y++)
    {
        const float * const c = &px[((kvg_size)y * 512u + 100u) * 4u];
        TEST_ASSERT_EQUAL_FLOAT(y >= 35u && y < 45u ? 1.0f : 0.0f, c[0]);
    }
}

// a dashed line on whole pixels: its color in the dashes, none in the gaps
void test_cpu_dashed_line(void)
{
    kvg_set_api(cpu_api.api);
    ok(kvg_clear((kvg_color){ .c = { 0.0f, 0.0f, 0.0f, 1.0f } }));
    ok(kvg_begin_frame());
    ok(kvg_set_fill(kvg_fill_none));
    float dashes[] = { 20.0f, 10.0f };
    ok(kvg_set_stroke(&(kvg_stroke){ .width = 6.0f, .dashes = dashes, .dashes_len = 2 }));
    ok(kvg_set_stroke_color((kvg_color){ .c = { 1.0f, 0.0f, 0.0f, 1.0f } }));
    ok(kvg_begin_path());
    ok(kvg_move_to(10.0f, 20.0f));
    ok(kvg_line_to(310.0f, 20.0f));
    ok(kvg_end_path());
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();
    for (kvg_u32 y = 0; y < 40u; y++)
    {
        for (kvg_u32 x = 0; x < 330u; x++)
        {
            const float * const c = &px[((kvg_size)y * 512u + x) * 4u];
            const kvg_bool in = x >= 10u && x < 310u && (x - 10u) % 30u < 20u && y >= 17u && y < 23u;
            TEST_ASSERT_EQUAL_FLOAT(in ? 1.0f : 0.0f, c[0]);
        }
    }
}

static const float * pixel_at(const float * const px, const kvg_u32 x, const kvg_u32 y)
{
    return &px[((kvg_size)y * 512u + x) * 4u];
}

static void assert_pixel(const float * const px, const kvg_u32 x, const kvg_u32 y, const float r, const float g, const float b, const float a)
{
    const float * const p = pixel_at(px, x, y);
    char message[96];
    snprintf(message, sizeof(message), "(%u, %u): %.4f %.4f %.4f %.4f", x, y, p[0], p[1], p[2], p[3]);
    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(2e-3f, r, p[0], message);
    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(2e-3f, g, p[1], message);
    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(2e-3f, b, p[2], message);
    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(2e-3f, a, p[3], message);
}

// kvg_svg_path: each command as its path commands (relative ones, numbers
// run together, a command's repeats, S's and T's reflected controls) the
// same pixels; arcs mapped by a transform scaled, rotated, mirrored (its
// sweep flipped); malformed data what's before it, the api not in error
static void svg_frame(const kvg_bool svg)
{
    ok(kvg_clear((kvg_color){ .c = { 0.0f, 0.0f, 0.0f, 1.0f } }));
    ok(kvg_begin_frame());
    ok(kvg_set_stroke(&(kvg_stroke){ 0 }));
    ok(kvg_set_fill(kvg_fill_non_zero));
    ok(kvg_set_fill_color((kvg_color){ .c = { 1.0f, 0.0f, 0.0f, 1.0f } }));
    ok(kvg_begin_path());
    if (svg)
    {
        const char * const d = "M10 10h40v20l-20 10z m60-30 c10-10 30-10 40 0s30 10 40 0v30h-80z"
            "M200 10q20-10 40 0t40 0 40 0v40h-120zM10 100L50 100 60 140 20 150z m100.5.5 l1e1 0 0 20-1e+1 0z";
        ok(kvg_svg_path(d, strlen(d), NULL));
    }
    else
    {
        ok(kvg_move_to(10, 10)); ok(kvg_line_to(50, 10)); ok(kvg_line_to(50, 30)); ok(kvg_line_to(30, 40)); ok(kvg_close());
        ok(kvg_move_to(70, -20)); ok(kvg_cubic_to(80, -30, 100, -30, 110, -20)); ok(kvg_cubic_to(120, -10, 140, -10, 150, -20));
        ok(kvg_line_to(150, 10)); ok(kvg_line_to(70, 10)); ok(kvg_close());
        ok(kvg_move_to(200, 10)); ok(kvg_quad_to(220, 0, 240, 10)); ok(kvg_quad_to(260, 20, 280, 10)); ok(kvg_quad_to(300, 0, 320, 10));
        ok(kvg_line_to(320, 50)); ok(kvg_line_to(200, 50)); ok(kvg_close());
        ok(kvg_move_to(10, 100)); ok(kvg_line_to(50, 100)); ok(kvg_line_to(60, 140)); ok(kvg_line_to(20, 150)); ok(kvg_close());
        ok(kvg_move_to(110.5f, 100.5f)); ok(kvg_line_to(120.5f, 100.5f)); ok(kvg_line_to(120.5f, 120.5f)); ok(kvg_line_to(110.5f, 120.5f)); ok(kvg_close());
    }
    ok(kvg_end_path());
    ok(kvg_end_frame());
}

void test_svg_path(void)
{
    kvg_set_api(cpu_api.api);
    svg_frame(kvg_false);
    const float * px = cpu_pixels();
    float * const want = malloc(512u * 512u * 4u * sizeof(float));
    TEST_ASSERT_NOT_NULL(want);
    memcpy(want, px, 512u * 512u * 4u * sizeof(float));
    svg_frame(kvg_true);
    px = cpu_pixels();
    TEST_ASSERT_EQUAL_MEMORY(want, px, 512u * 512u * 4u * sizeof(float));
    free(want);

    ok(kvg_clear((kvg_color){ .c = { 0.0f, 0.0f, 0.0f, 1.0f } }));
    ok(kvg_begin_frame());
    ok(kvg_set_stroke(&(kvg_stroke){ 0 }));
    ok(kvg_set_fill(kvg_fill_non_zero));
    ok(kvg_set_fill_color((kvg_color){ .c = { 1.0f, 0.0f, 0.0f, 1.0f } }));
    // (a circle scaled 2 by 1 about (200, 250): an ellipse 100 by 50)
    const char * const circle = "M0 50A50 50 0 1 0 100 50A50 50 0 1 0 0 50Z";
    const kvg_transform wide = { { 2.0f, 0.0f, 0.0f, 1.0f, 100.0f, 200.0f } };
    ok(kvg_begin_path());
    ok(kvg_svg_path(circle, strlen(circle), &wide));
    ok(kvg_end_path());
    // (an ellipse 60 by 20 turned a quarter about (400, 200): 20 by 60)
    const char * const flat = "M-60 0A60 20 0 1 0 60 0A60 20 0 1 0-60 0Z";
    const kvg_transform turned = { { 0.0f, 1.0f, -1.0f, 0.0f, 400.0f, 200.0f } };
    ok(kvg_begin_path());
    ok(kvg_svg_path(flat, strlen(flat), &turned));
    ok(kvg_end_path());
    // (a half circle over its chord, y-down clockwise: mirrored, under it)
    const char * const half = "M0 0A50 50 0 0 1 100 0Z";
    const kvg_transform mirrored = { { 1.0f, 0.0f, 0.0f, -1.0f, 100.0f, 400.0f } };
    ok(kvg_begin_path());
    ok(kvg_svg_path(half, strlen(half), &mirrored));
    ok(kvg_end_path());
    // (malformed: the move and first line kept, the rest not)
    const char * const bad = "M300 400L350 400 350 450L400";
    ok(kvg_begin_path());
    TEST_ASSERT_EQUAL_INT(kvg_error, kvg_svg_path(bad, strlen(bad), NULL));
    ok(kvg_end_path());
    ok(kvg_end_frame());
    px = cpu_pixels();
    assert_pixel(px, 200, 250, 1, 0, 0, 1);
    assert_pixel(px, 292, 250, 1, 0, 0, 1);
    assert_pixel(px, 308, 250, 0, 0, 0, 1);
    assert_pixel(px, 200, 293, 1, 0, 0, 1);
    assert_pixel(px, 200, 307, 0, 0, 0, 1);
    assert_pixel(px, 260, 280, 1, 0, 0, 1);
    assert_pixel(px, 282, 292, 0, 0, 0, 1);
    assert_pixel(px, 400, 253, 1, 0, 0, 1);
    assert_pixel(px, 400, 266, 0, 0, 0, 1);
    assert_pixel(px, 413, 200, 1, 0, 0, 1);
    assert_pixel(px, 426, 200, 0, 0, 0, 1);
    assert_pixel(px, 150, 440, 1, 0, 0, 1);
    assert_pixel(px, 150, 360, 0, 0, 0, 1);
    assert_pixel(px, 340, 410, 1, 0, 0, 1);
    assert_pixel(px, 390, 440, 0, 0, 0, 1);
}

// red left of x 256, blue right
static void halves(void)
{
    fill_color(1, 0, 0, 1);
    ok(kvg_draw_rect(0, 0, 256, 512));
    fill_color(0, 0, 1, 1);
    ok(kvg_draw_rect(256, 0, 256, 512));
}

// inside its clip, the target blurred (a truncated gaussian, as the
// filters'); outside, untouched; a draw after it, on top
void test_cpu_backdrop_blur(void)
{
    kvg_set_api(cpu_api.api);
    ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
    ok(kvg_begin_frame());
    halves();
    ok(kvg_clip_rect(156, 100, 200, 200));
    ok(kvg_set_layer_backdrop_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 10.0f }));
    ok(kvg_pop_clip());
    fill_color(0, 1, 0, 1);
    ok(kvg_draw_rect(250, 140, 4, 4));
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();

    // across the edge (each row's the same): red's share at x
    double weights[61], total = 0.0;
    for (int i = -30; i <= 30; i++) total += weights[i + 30] = exp(-0.5 * (double)(i * i) / 100.0);
    for (kvg_u32 x = 200; x < 312; x += 3)
    {
        double red = 0.0;
        for (int i = -30; i <= 30; i++) if ((int)x + i < 256) red += weights[i + 30];
        red /= total;
        assert_pixel(px, x, 200, (float)red, 0, (float)(1.0 - red), 1);
    }
    assert_pixel(px, 150, 200, 1, 0, 0, 1);
    assert_pixel(px, 360, 200, 0, 0, 1, 1);
    assert_pixel(px, 251, 141, 0, 1, 0, 1);
}

// The root: a layer around it (the green under that not in its backdrop),
// else the target. brightness(0) makes the backdrop black where it's opaque.
static void root_scene(const kvg_bool root, const float opacity)
{
    kvg_set_api(cpu_api.api);
    ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
    ok(kvg_begin_frame());
    fill_color(0, 1, 0, 1);
    ok(kvg_draw_rect(0, 0, 512, 512));
    if (root) ok(kvg_push_layer());
    fill_color(1, 0, 0, 1);
    ok(kvg_draw_rect(100, 100, 100, 100));
    ok(kvg_clip_rect(150, 150, 150, 100));
    ok(kvg_set_layer_backdrop_filter(&(kvg_filter){ .kind = kvg_filter_brightness, .amount = 0.0f }));
    ok(kvg_set_layer_opacity(opacity));
    ok(kvg_pop_clip());
    if (root) ok(kvg_pop_layer());
    ok(kvg_end_frame());
}

void test_cpu_backdrop_root(void)
{
    root_scene(kvg_true, 1.0f);
    const float * px = cpu_pixels();
    // over the red, black; past it, the layer's transparent: green shows
    assert_pixel(px, 175, 175, 0, 0, 0, 1);
    assert_pixel(px, 250, 175, 0, 1, 0, 1);
    assert_pixel(px, 120, 120, 1, 0, 0, 1);

    root_scene(kvg_false, 1.0f);
    px = cpu_pixels();
    assert_pixel(px, 175, 175, 0, 0, 0, 1);
    assert_pixel(px, 250, 175, 0, 0, 0, 1);
    assert_pixel(px, 320, 175, 0, 1, 0, 1);
}

// the layer's opacity fades its backdrop too
void test_cpu_backdrop_opacity(void)
{
    root_scene(kvg_false, 0.25f);
    const float * const px = cpu_pixels();
    assert_pixel(px, 250, 175, 0, 0.75f, 0, 1);
    assert_pixel(px, 175, 175, 0.75f, 0, 0, 1);
}

// layers' backdrops in turn: the second sees the first's
void test_cpu_backdrops_nest_and_follow(void)
{
    kvg_set_api(cpu_api.api);
    ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
    ok(kvg_begin_frame());
    halves();
    ok(kvg_clip_rect(200, 100, 100, 100));
    ok(kvg_set_layer_backdrop_filter(&(kvg_filter){ .kind = kvg_filter_invert, .amount = 1.0f }));
    // inside it, another: its root is the first (a clip), whose contents so
    // far are its backdrop inverted
    ok(kvg_clip_rect(220, 120, 20, 20));
    ok(kvg_set_layer_backdrop_filter(&(kvg_filter){ .kind = kvg_filter_invert, .amount = 1.0f }));
    ok(kvg_pop_clip());
    ok(kvg_pop_clip());
    ok(kvg_clip_rect(240, 300, 40, 40));
    ok(kvg_set_layer_backdrop_filter(&(kvg_filter){ .kind = kvg_filter_grayscale, .amount = 1.0f }));
    ok(kvg_pop_clip());
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();
    assert_pixel(px, 210, 110, 0, 1, 1, 1);
    assert_pixel(px, 290, 110, 1, 1, 0, 1);
    assert_pixel(px, 225, 125, 1, 0, 0, 1);
    assert_pixel(px, 250, 320, 0.2126f, 0.2126f, 0.2126f, 1);
    assert_pixel(px, 270, 320, 0.0722f, 0.0722f, 0.0722f, 1);
}

static void fast_clip_begin(void)
{
    kvg_set_api(cpu_api.api);
    ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
    ok(kvg_begin_frame());
}

static void red_everywhere(void)
{
    fill_color(1, 0, 0, 1);
    ok(kvg_draw_rect(0, 0, 512, 512));
}

// a rect clip off whole pixels: its edges' shares, as a clip layer's
void test_cpu_fast_clip_edges(void)
{
    fast_clip_begin();
    ok(kvg_clip_rect(10.5f, 20.25f, 100.0f, 50.0f));
    red_everywhere();
    ok(kvg_pop_clip());
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();
    assert_pixel(px, 9, 30, 0, 0, 0, 0);
    assert_pixel(px, 10, 30, 0.5f, 0, 0, 0.5f);
    assert_pixel(px, 50, 20, 0.75f, 0, 0, 0.75f);
    assert_pixel(px, 10, 20, 0.375f, 0, 0, 0.375f);
    assert_pixel(px, 60, 40, 1, 0, 0, 1);
    assert_pixel(px, 110, 40, 0.5f, 0, 0, 0.5f);
    assert_pixel(px, 60, 70, 0.25f, 0, 0, 0.25f);
    assert_pixel(px, 60, 71, 0, 0, 0, 0);
}

// fast clips inside each other: their intersection
void test_cpu_fast_clips_nest(void)
{
    fast_clip_begin();
    ok(kvg_clip_rect(50.5f, 0, 200, 100));
    ok(kvg_clip_rect(0, 0, 100.5f, 100));
    red_everywhere();
    ok(kvg_pop_clip());
    ok(kvg_pop_clip());
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();
    assert_pixel(px, 49, 50, 0, 0, 0, 0);
    assert_pixel(px, 50, 50, 0.5f, 0, 0, 0.5f);
    assert_pixel(px, 75, 50, 1, 0, 0, 1);
    assert_pixel(px, 100, 50, 0.5f, 0, 0, 0.5f);
    assert_pixel(px, 101, 50, 0, 0, 0, 0);
}

// a layer in a fast clip is clipped once, as it ends
void test_cpu_layer_in_fast_clip(void)
{
    fast_clip_begin();
    ok(kvg_clip_rect(10.5f, 0, 100, 100));
    ok(kvg_push_layer());
    ok(kvg_set_layer_opacity(0.5f));
    red_everywhere();
    ok(kvg_pop_layer());
    ok(kvg_pop_clip());
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();
    assert_pixel(px, 10, 50, 0.25f, 0, 0, 0.25f);
    assert_pixel(px, 50, 50, 0.5f, 0, 0, 0.5f);
    assert_pixel(px, 200, 50, 0, 0, 0, 0);
}

// opacity set after it drew: a clip layer after all
void test_cpu_rect_clip_set_late(void)
{
    fast_clip_begin();
    ok(kvg_clip_rect(10.5f, 0, 100, 100));
    red_everywhere();
    ok(kvg_set_layer_opacity(0.5f));
    ok(kvg_pop_clip());
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();
    assert_pixel(px, 10, 50, 0.25f, 0, 0, 0.25f);
    assert_pixel(px, 50, 50, 0.5f, 0, 0, 0.5f);
    assert_pixel(px, 200, 50, 0, 0, 0, 0);
}

// a blend in a rect clip reads through it (a canvas's clips are state)
void test_cpu_blend_in_rect_clip(void)
{
    fast_clip_begin();
    fill_color(0.5f, 0.5f, 0.5f, 1);
    ok(kvg_draw_rect(0, 0, 512, 512));
    ok(kvg_clip_rect(10, 10, 100, 100));
    ok(kvg_push_scope());
    ok(kvg_set_object_mix(kvg_mix_multiply));
    fill_color(1, 0, 0, 1);
    ok(kvg_draw_rect(0, 0, 512, 512));
    ok(kvg_pop_scope());
    ok(kvg_pop_clip());
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();
    assert_pixel(px, 50, 50, 0.498f, 0, 0, 1);
    assert_pixel(px, 200, 50, 0.498f, 0.498f, 0.498f, 1);
}

// a clear in a rect clip clears the target where both are
void test_cpu_clear_in_rect_clip(void)
{
    fast_clip_begin();
    red_everywhere();
    ok(kvg_clip_rect(100, 100, 100, 100));
    ok(kvg_clear_rect(50, 50, 100, 100));
    ok(kvg_pop_clip());
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();
    assert_pixel(px, 120, 120, 0, 0, 0, 0);
    assert_pixel(px, 60, 60, 1, 0, 0, 1);
    assert_pixel(px, 160, 160, 1, 0, 0, 1);
}

static void circle_clip(const float cx, const float cy, const float r)
{
    ok(kvg_begin_clip());
    circle_commands(cx, cy, r);
    ok(kvg_end_clip());
}

// a path clip is a mask (a canvas's clips are state): a blend in it reads
// the target
void test_cpu_blend_in_path_clip(void)
{
    fast_clip_begin();
    fill_color(0.5f, 0.5f, 0.5f, 1);
    ok(kvg_draw_rect(0, 0, 512, 512));
    circle_clip(150, 150, 60);
    ok(kvg_push_scope());
    ok(kvg_set_object_mix(kvg_mix_multiply));
    fill_color(1, 0, 0, 1);
    ok(kvg_draw_rect(0, 0, 512, 512));
    ok(kvg_pop_scope());
    ok(kvg_pop_clip());
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();
    assert_pixel(px, 150, 150, 0.498f, 0, 0, 1);
    assert_pixel(px, 300, 150, 0.498f, 0.498f, 0.498f, 1);
}

// a clear in a path clip clears the target inside it
void test_cpu_clear_in_path_clip(void)
{
    fast_clip_begin();
    red_everywhere();
    circle_clip(150, 150, 60);
    ok(kvg_clear_rect(100, 100, 100, 100));
    ok(kvg_pop_clip());
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();
    assert_pixel(px, 150, 150, 0, 0, 0, 0);
    assert_pixel(px, 104, 104, 1, 0, 0, 1);
    assert_pixel(px, 250, 150, 1, 0, 0, 1);
}

// a backdrop in a path clip reads past it: brightness(0) blacks the target
void test_cpu_backdrop_in_path_clip(void)
{
    fast_clip_begin();
    fill_color(0, 1, 0, 1);
    ok(kvg_draw_rect(0, 0, 512, 512));
    circle_clip(200, 200, 100);
    ok(kvg_clip_rect(150, 150, 100, 100));
    ok(kvg_set_layer_backdrop_filter(&(kvg_filter){ .kind = kvg_filter_brightness, .amount = 0.0f }));
    ok(kvg_pop_clip());
    ok(kvg_pop_clip());
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();
    assert_pixel(px, 200, 200, 0, 0, 0, 1);
    assert_pixel(px, 120, 200, 0, 1, 0, 1);
}

// a layer in a path clip is clipped once, as it ends
void test_cpu_layer_in_path_clip(void)
{
    fast_clip_begin();
    circle_clip(150, 150, 60);
    ok(kvg_push_layer());
    ok(kvg_set_layer_opacity(0.5f));
    red_everywhere();
    ok(kvg_pop_layer());
    ok(kvg_pop_clip());
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();
    assert_pixel(px, 150, 150, 0.5f, 0, 0, 0.5f);
    assert_pixel(px, 250, 150, 0, 0, 0, 0);
}

// what's drawn in a clip is only rasterized where the clip is
static kvg_u32 clipped_circle_strips(const kvg_bool path_clip)
{
    fast_clip_begin();
    if (path_clip) circle_clip(255, 255, 6);
    else ok(kvg_clip_rect(250, 250, 10, 10));
    fill_color(1, 0, 0, 1);
    circle(256, 256, 200);
    ok(kvg_pop_clip());
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();
    assert_pixel(px, 255, 255, 1, 0, 0, 1);
    assert_pixel(px, 240, 255, 0, 0, 0, 0);
    return cpu_api.api->cpu.frame.strips_n;
}

void test_cpu_clips_trim(void)
{
    // untrimmed: a few for every 4 rows of the circle, hundreds
    const kvg_u32 rect = clipped_circle_strips(kvg_false);
    const kvg_u32 path = clipped_circle_strips(kvg_true);
    TEST_ASSERT_TRUE(rect < 12u);
    // (the clip's own circle's strips too)
    TEST_ASSERT_TRUE(path < 40u);
}

// the newest frame hit tested stepped to (the queue drained; the one read
// stays when there's none)
static kvg_u64 newest_hits(void)
{
    kvg_u64 newest = 0, f = 0;
    while (kvg_next_hits(&f) == kvg_ok && f != 0) newest = f;
    return newest;
}

static kvg_size hits_of(const kvg_u32 probe, kvg_hit * const hits, kvg_u64 * const frame)
{
    kvg_size n = 0;
    newest_hits();
    ok(kvg_get_hits(probe, hits, KVG_MAX_HITS, &n, frame));
    return n;
}

static void hit_rect(const kvg_u32 id, const float x, const float y, const float w, const float h)
{
    ok(kvg_set_hit_id(id));
    ok(kvg_draw_rect(x, y, w, h));
    ok(kvg_set_hit_id(0));
}

// under a point: the tagged draws covering it, topmost first; a frame says when
void test_cpu_hits_under_a_point(void)
{
    fast_clip_begin();
    const kvg_hit_probe probes[] = {
        { .id = 7, .point = { 60.5f, 60.5f } },
        { .id = 8, .point = { 20.5f, 20.5f } },
        { .id = 9, .point = { 300.5f, 300.5f } },
    };
    ok(kvg_set_hit_probes(probes, 3));
    fill_color(1, 0, 0, 1);
    hit_rect(1, 10, 10, 100, 100);
    hit_rect(2, 50, 50, 100, 100);
    ok(kvg_draw_rect(200, 200, 200, 200));
    ok(kvg_end_frame());

    kvg_hit hits[KVG_MAX_HITS];
    kvg_u64 frame = 0;
    TEST_ASSERT_EQUAL_UINT64(2, hits_of(7, hits, &frame));
    TEST_ASSERT_TRUE(frame > 0);
    TEST_ASSERT_EQUAL_UINT32(2, hits[0].id);
    TEST_ASSERT_EQUAL_UINT32(1, hits[1].id);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, hits[0].distance);
    TEST_ASSERT_TRUE(hits[0].order > hits[1].order);
    TEST_ASSERT_EQUAL_UINT64(1, hits_of(8, hits, &frame));
    TEST_ASSERT_EQUAL_UINT32(1, hits[0].id);
    // an untagged draw isn't hit
    TEST_ASSERT_EQUAL_UINT64(0, hits_of(9, hits, &frame));
    TEST_ASSERT_TRUE(frame > 0);
    // not a probe
    TEST_ASSERT_EQUAL_UINT64(0, hits_of(10, hits, &frame));
    TEST_ASSERT_EQUAL_UINT64(0, frame);
}

// slop: under the point first, then the nearest within reach
void test_cpu_hit_slop(void)
{
    fast_clip_begin();
    const kvg_hit_probe probes[] = {
        { .id = 1, .point = { 104.5f, 50.5f }, .slop = 8.0f },
        { .id = 2, .point = { 115.5f, 50.5f }, .slop = 8.0f },
        { .id = 3, .point = { 130.5f, 50.5f }, .slop = 8.0f },
    };
    ok(kvg_set_hit_probes(probes, 3));
    fill_color(1, 0, 0, 1);
    hit_rect(1, 10, 10, 100, 100);  // its right edge at 110
    hit_rect(2, 120, 10, 100, 100); // its left at 120
    ok(kvg_end_frame());

    kvg_hit hits[KVG_MAX_HITS];
    kvg_u64 frame;
    // under rect 1, and 120 - 105 = 15 from rect 2: beyond the slop
    TEST_ASSERT_EQUAL_UINT64(1, hits_of(1, hits, &frame));
    TEST_ASSERT_EQUAL_UINT32(1, hits[0].id);
    // between them: 5 from rect 1's edge (115 - 110), 4.5 from rect 2's (120 - 115.5)
    TEST_ASSERT_EQUAL_UINT64(2, hits_of(2, hits, &frame));
    TEST_ASSERT_EQUAL_UINT32(2, hits[0].id);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 4.5f, hits[0].distance);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 5.5f, hits[1].distance);
    TEST_ASSERT_EQUAL_UINT64(1, hits_of(3, hits, &frame));
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.0f, hits[0].distance);
}

// a pixel is hit at the threshold's coverage
void test_cpu_hit_threshold(void)
{
    const kvg_hit_probe probe = { .id = 1, .point = { 10.5f, 50.5f } };
    kvg_hit hits[KVG_MAX_HITS];
    kvg_u64 frame;
    for (int i = 0; i < 2; i++)
    {
        fast_clip_begin();
        ok(kvg_set_hit_probes(&probe, 1));
        ok(kvg_set_hit_threshold(i == 0 ? 0.5f : 0.25f));
        fill_color(1, 0, 0, 1);
        // a third of pixel 10's column
        hit_rect(1, 10.7f, 10, 100, 100);
        ok(kvg_end_frame());
        TEST_ASSERT_EQUAL_UINT64(i == 0 ? 0u : 1u, hits_of(1, hits, &frame));
    }
    ok(kvg_set_hit_threshold(0.5f));
}

// a hit's color: its draw's paint at the pixel hit, alpha straight (times
// the object opacity), before coverage: a color's own (as drawn: 8 bits a
// channel), a gradient's there
void test_cpu_hit_colors(void)
{
    fast_clip_begin();
    const kvg_hit_probe probes[] = {
        { .id = 1, .point = { 20.5f, 20.5f } },
        { .id = 2, .point = { 20.5f, 60.5f } },
        // (pixel 64's center: 64.5 of 256 along the gradient)
        { .id = 3, .point = { 64.5f, 100.5f } },
    };
    ok(kvg_set_hit_probes(probes, 3));
    fill_color(1.0f, 0.5f, 0.25f, 1.0f);
    hit_rect(1, 10, 10, 100, 20);
    // (translucent, under an object opacity: alpha times it, as paints carry it)
    ok(kvg_push_scope());
    ok(kvg_set_object_opacity(0.5f));
    fill_color(0.2f, 0.4f, 0.6f, 0.5f);
    hit_rect(2, 10, 50, 100, 20);
    ok(kvg_pop_scope());
    kvg_color_stop gray[] = { { 0.0f, { .c = { 0, 0, 0, 1 } } }, { 1.0f, { .c = { 1, 1, 1, 1 } } } };
    ok(kvg_set_fill_linear_gradient(&(kvg_linear_gradient){ .line = { { 0, 0 }, { 256, 0 } }, .stops = { .len = 2, .stops = gray } }));
    hit_rect(3, 0, 90, 256, 20);
    ok(kvg_end_frame());

    kvg_hit hits[KVG_MAX_HITS];
    kvg_u64 frame;
    const float q = 1.0f / 255.0f;
    TEST_ASSERT_EQUAL_UINT64(1, hits_of(1, hits, &frame));
    TEST_ASSERT_FLOAT_WITHIN(q, 1.0f, hits[0].color.c[0]);
    TEST_ASSERT_FLOAT_WITHIN(q, 0.5f, hits[0].color.c[1]);
    TEST_ASSERT_FLOAT_WITHIN(q, 0.25f, hits[0].color.c[2]);
    TEST_ASSERT_FLOAT_WITHIN(q, 1.0f, hits[0].color.c[3]);
    // (the hit threshold's coverage met: alpha 0.5 covers the pixel wholly)
    TEST_ASSERT_EQUAL_UINT64(1, hits_of(2, hits, &frame));
    TEST_ASSERT_FLOAT_WITHIN(q, 0.2f, hits[0].color.c[0]);
    TEST_ASSERT_FLOAT_WITHIN(q, 0.4f, hits[0].color.c[1]);
    TEST_ASSERT_FLOAT_WITHIN(q, 0.6f, hits[0].color.c[2]);
    TEST_ASSERT_FLOAT_WITHIN(q, 0.25f, hits[0].color.c[3]);
    // (the ramp's texel there: 1024 of them)
    TEST_ASSERT_EQUAL_UINT64(1, hits_of(3, hits, &frame));
    TEST_ASSERT_FLOAT_WITHIN(2.0f / 1024.0f, 64.5f / 256.0f, hits[0].color.c[0]);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, hits[0].color.c[0], hits[0].color.c[2]);
    TEST_ASSERT_FLOAT_WITHIN(q, 1.0f, hits[0].color.c[3]);
}

// clips bound hits: a rect clip's, a path clip's
void test_cpu_hits_in_clips(void)
{
    fast_clip_begin();
    const kvg_hit_probe probes[] = {
        { .id = 1, .point = { 30.5f, 30.5f } },
        { .id = 2, .point = { 70.5f, 70.5f } },
        { .id = 3, .point = { 230.5f, 230.5f } },
        { .id = 4, .point = { 205.5f, 205.5f } },
    };
    ok(kvg_set_hit_probes(probes, 4));
    fill_color(1, 0, 0, 1);
    ok(kvg_clip_rect(50, 50, 100, 100));
    hit_rect(1, 0, 0, 200, 200);
    ok(kvg_pop_clip());
    circle_clip(250, 250, 40);
    hit_rect(2, 200, 200, 100, 100);
    ok(kvg_pop_clip());
    ok(kvg_end_frame());

    kvg_hit hits[KVG_MAX_HITS];
    kvg_u64 frame;
    TEST_ASSERT_EQUAL_UINT64(0, hits_of(1, hits, &frame));
    TEST_ASSERT_EQUAL_UINT64(1, hits_of(2, hits, &frame));
    TEST_ASSERT_EQUAL_UINT64(1, hits_of(3, hits, &frame));
    TEST_ASSERT_EQUAL_UINT32(2, hits[0].id);
    // in the rect, outside the circle
    TEST_ASSERT_EQUAL_UINT64(0, hits_of(4, hits, &frame));
}

// every frame with probes, in order: a probe answered by its own frame (a
// press, then the next frame's), frames without probes not queued, and past
// KVG_HIT_QUEUE unread, the oldest dropped
void test_cpu_hits_every_frame_in_order(void)
{
    kvg_set_api(cpu_api.api);
    newest_hits();
    kvg_frame_stats stats;
    ok(kvg_get_frame_stats(&stats));
    const kvg_size dropped = stats.dropped_hit_frames;
    kvg_u64 frames[3];
    for (kvg_u32 i = 0; i < 3u; i++)
    {
        fast_clip_begin();
        // frame 0: a press over rect 1; frame 1: none; frame 2: over rect 2
        const kvg_hit_probe probe = {
            .id = 100u + i, .point = { i == 0 ? 20.5f : 220.5f, 20.5f }, .userdata = (void *)(uintptr_t)(7u + i),
        };
        ok(kvg_set_hit_probes(&probe, i == 1u ? 0u : 1u));
        fill_color(1, 0, 0, 1);
        hit_rect(1, 10, 10, 100, 100);
        hit_rect(2, 210, 10, 100, 100);
        ok(kvg_end_frame());
        frames[i] = cpu_api.api->frames;
    }
    kvg_hit hits[KVG_MAX_HITS];
    kvg_size n = 0;
    kvg_u64 f = 0, at = 0;
    ok(kvg_next_hits(&f));
    TEST_ASSERT_EQUAL_UINT64(frames[0], f);
    // (its probes as set: the app's userdata with them)
    kvg_hit_probe probes[KVG_MAX_HIT_PROBES];
    kvg_size probes_n = 0;
    ok(kvg_get_hit_probes(probes, KVG_MAX_HIT_PROBES, &probes_n));
    TEST_ASSERT_EQUAL_UINT64(1, probes_n);
    TEST_ASSERT_EQUAL_UINT32(100, probes[0].id);
    TEST_ASSERT_EQUAL_UINT64(7u, (uintptr_t)probes[0].userdata);
    ok(kvg_get_hits(100, hits, KVG_MAX_HITS, &n, &at));
    TEST_ASSERT_EQUAL_UINT64(frames[0], at);
    TEST_ASSERT_EQUAL_UINT64(1, n);
    TEST_ASSERT_EQUAL_UINT32(1, hits[0].id);
    // (frame 2's probe isn't frame 0's)
    ok(kvg_get_hits(102, hits, KVG_MAX_HITS, &n, &at));
    TEST_ASSERT_EQUAL_UINT64(0, at);
    ok(kvg_next_hits(&f));
    TEST_ASSERT_EQUAL_UINT64(frames[2], f);
    ok(kvg_get_hits(102, hits, KVG_MAX_HITS, &n, &at));
    TEST_ASSERT_EQUAL_UINT64(1, n);
    TEST_ASSERT_EQUAL_UINT32(2, hits[0].id);
    ok(kvg_next_hits(&f));
    TEST_ASSERT_EQUAL_UINT64(0, f);
    // (none left: frame 2 still read)
    ok(kvg_get_hits(102, hits, KVG_MAX_HITS, &n, &at));
    TEST_ASSERT_EQUAL_UINT64(frames[2], at);

    // unread past the queue: the oldest dropped, the newest kept
    const kvg_hit_probe probe = { .id = 200, .point = { 20.5f, 20.5f } };
    for (kvg_u32 i = 0; i < KVG_HIT_QUEUE + 2u; i++)
    {
        fast_clip_begin();
        ok(kvg_set_hit_probes(&probe, 1));
        ok(kvg_end_frame());
    }
    ok(kvg_set_hit_probes(KVG_NULL, 0));
    ok(kvg_get_frame_stats(&stats));
    TEST_ASSERT_EQUAL_UINT64(dropped + 2u, stats.dropped_hit_frames);
    ok(kvg_next_hits(&f));
    TEST_ASSERT_EQUAL_UINT64(cpu_api.api->frames - KVG_HIT_QUEUE + 1u, f);
    TEST_ASSERT_EQUAL_UINT64(cpu_api.api->frames, newest_hits());
}

// a hit-only draw: hit, not drawn; a scope's id goes with it
void test_cpu_hit_only(void)
{
    fast_clip_begin();
    const kvg_hit_probe probe = { .id = 1, .point = { 60.5f, 60.5f } };
    ok(kvg_set_hit_probes(&probe, 1));
    fill_color(1, 0, 0, 1);
    ok(kvg_push_scope());
    ok(kvg_set_hit_id(5));
    ok(kvg_set_hit_only(kvg_true));
    ok(kvg_draw_rect(10, 10, 100, 100));
    circle(60, 60, 20);
    ok(kvg_pop_scope());
    // the scope's gone: untagged, drawn
    ok(kvg_draw_rect(300, 300, 10, 10));
    ok(kvg_end_frame());

    kvg_hit hits[KVG_MAX_HITS];
    kvg_u64 frame;
    // the rect and circle both 5: one hit
    TEST_ASSERT_EQUAL_UINT64(1, hits_of(1, hits, &frame));
    TEST_ASSERT_EQUAL_UINT32(5, hits[0].id);
    const float * const px = cpu_pixels();
    assert_pixel(px, 60, 60, 0, 0, 0, 0);
    assert_pixel(px, 305, 305, 1, 0, 0, 1);
}

// luminosity of red over gray: gray at red's weight, by the frame's luma
void test_cpu_luma_blend_modes(void)
{
    const kvg_luma_preset presets[] = { kvg_luma_rec709, kvg_luma_display_p3, kvg_luma_rec2020, kvg_luma_compositing };
    const float red_weight[] = { 0.2126f, 0.2289746f, 0.2627f, 0.3f };
    kvg_set_api(cpu_api.api);
    for (int i = 0; i < 4; i++)
    {
        ok(kvg_set_luma_preset(presets[i]));
        ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
        ok(kvg_begin_frame());
        fill_color(0.5f, 0.5f, 0.5f, 1);
        ok(kvg_draw_rect(0, 0, 100, 100));
        ok(kvg_push_scope());
        ok(kvg_set_object_mix(kvg_mix_luminosity));
        fill_color(1, 0, 0, 1);
        ok(kvg_draw_rect(0, 0, 100, 100));
        ok(kvg_pop_scope());
        ok(kvg_end_frame());
        const float * const px = cpu_pixels();
        // (rgba8 colors: 0.5 is 0.498)
        const float l = red_weight[i];
        assert_pixel(px, 50, 50, l, l, l, 1);
    }
    ok(kvg_set_luma_preset(kvg_luma_rec709));
}

// grayscale to the weights; hue-rotate keeps gray and (in gamut) luma
void test_cpu_luma_filters(void)
{
    kvg_set_api(cpu_api.api);
    ok(kvg_set_luma_preset(kvg_luma_display_p3));
    ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
    ok(kvg_begin_frame());
    ok(kvg_push_layer());
    ok(kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_grayscale, .amount = 1.0f }));
    fill_color(1, 0, 0, 1);
    ok(kvg_draw_rect(0, 0, 100, 100));
    ok(kvg_pop_layer());
    ok(kvg_push_layer());
    ok(kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_hue_rotate, .amount = 2.0f }));
    fill_color(0.5f, 0.5f, 0.5f, 1);
    ok(kvg_draw_rect(100, 0, 100, 100));
    // (in gamut once turned: a saturated one would clamp below 0)
    fill_color(0.6f, 0.45f, 0.4f, 1);
    ok(kvg_draw_rect(200, 0, 100, 100));
    ok(kvg_pop_layer());
    fill_color(0.6f, 0.45f, 0.4f, 1);
    ok(kvg_draw_rect(300, 0, 100, 100));
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();
    assert_pixel(px, 50, 50, 0.2289746f, 0.2289746f, 0.2289746f, 1);
    assert_pixel(px, 150, 50, 0.498f, 0.498f, 0.498f, 1);
    const float * const p = pixel_at(px, 250, 50);
    // the same color unfiltered (solid colors are 8-bit)
    const float * const q = pixel_at(px, 350, 50);
    const float in = 0.2289746f * q[0] + 0.6917385f * q[1] + 0.0792869f * q[2];
    TEST_ASSERT_FLOAT_WITHIN(2e-3f, in, 0.2289746f * p[0] + 0.6917385f * p[1] + 0.0792869f * p[2]);
    TEST_ASSERT_TRUE(fabsf(p[0] - q[0]) > 0.05f);
    ok(kvg_set_luma_preset(kvg_luma_rec709));
}

// a frame's own: not set in one; weights that sum to 1
void test_luma_errors(void)
{
    kvg_set_api(cpu_api.api);
    TEST_ASSERT_EQUAL(kvg_error, kvg_set_luma(0.5f, 0.5f, 0.5f));
    cpu_api.api->last_error = kvg_ok;
    ok(kvg_begin_frame());
    TEST_ASSERT_EQUAL(kvg_error, kvg_set_luma_preset(kvg_luma_rec2020));
    cpu_api.api->last_error = kvg_ok;
    ok(kvg_end_frame());
}

// a horizontal gradient over x 0..256, its pixel 128's color (t 128.5 / 256)
static const float * gradient_pixel(const kvg_color a, const kvg_color b, const kvg_interpolation space, const kvg_hue_direction hue, const kvg_bool unpremultiplied)
{
    kvg_set_api(cpu_api.api);
    ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
    ok(kvg_begin_frame());
    kvg_color_stop stops[] = { { 0.0f, a }, { 1.0f, b } };
    ok(kvg_set_stroke(&(kvg_stroke){ 0 }));
    ok(kvg_set_fill(kvg_fill_non_zero));
    ok(kvg_set_fill_linear_gradient(&(kvg_linear_gradient){
        .line = { { 0, 0 }, { 256, 0 } },
        .stops = { .len = 2, .stops = stops, .interpolation = space, .hue = hue, .unpremultiplied = unpremultiplied },
    }));
    ok(kvg_draw_rect(0, 0, 256, 16));
    ok(kvg_end_frame());
    return pixel_at(cpu_pixels(), 128, 8);
}

void test_cpu_gradient_spaces(void)
{
    const kvg_color black = { .c = { 0, 0, 0, 1 } }, white = { .c = { 1, 1, 1, 1 } };
    const float t = 128.5f / 256.0f;
    // in sRGB: the midpoint's the sRGB curve's
    const float s = powf((t + 0.055f) / 1.055f, 2.4f);
    const float * p = gradient_pixel(black, white, kvg_interpolation_srgb, kvg_hue_shorter, kvg_false);
    TEST_ASSERT_FLOAT_WITHIN(5e-3f, s, p[0]);
    // in Oklab: L is luminance's cube root
    p = gradient_pixel(black, white, kvg_interpolation_oklab, kvg_hue_shorter, kvg_false);
    TEST_ASSERT_FLOAT_WITHIN(5e-3f, t * t * t, p[0]);
    TEST_ASSERT_FLOAT_WITHIN(5e-3f, p[0], p[1]);
    // linear: t
    p = gradient_pixel(black, white, kvg_interpolation_linear, kvg_hue_shorter, kvg_false);
    TEST_ASSERT_FLOAT_WITHIN(5e-3f, t, p[0]);

    // OkLCh, red to blue: the shorter way through magenta, the longer through green
    const kvg_color red = { .c = { 1, 0, 0, 1 } }, blue = { .c = { 0, 0, 1, 1 } };
    p = gradient_pixel(red, blue, kvg_interpolation_oklch, kvg_hue_shorter, kvg_false);
    TEST_ASSERT_TRUE(p[0] > p[1] && p[2] > p[1]);
    p = gradient_pixel(red, blue, kvg_interpolation_oklch, kvg_hue_longer, kvg_false);
    TEST_ASSERT_TRUE(p[1] > p[0] && p[1] > p[2]);

    // premultiplied, transparent red's color doesn't show; unpremultiplied, it does
    const kvg_color clear_red = { .c = { 1, 0, 0, 0 } };
    p = gradient_pixel(clear_red, blue, kvg_interpolation_linear, kvg_hue_shorter, kvg_false);
    TEST_ASSERT_FLOAT_WITHIN(5e-3f, 0.0f, p[0]);
    TEST_ASSERT_FLOAT_WITHIN(5e-3f, t, p[3]);
    p = gradient_pixel(clear_red, blue, kvg_interpolation_linear, kvg_hue_shorter, kvg_true);
    TEST_ASSERT_FLOAT_WITHIN(5e-3f, (1.0f - t) * t, p[0]);
}

// each ramp format: black to white near exact in halves, within a step in 8
// bits (linear, or sRGB-encoded); an HDR stop kept in halves, clamped in 8
void test_cpu_gradient_formats(void)
{
    const kvg_gradient_format formats[] = { kvg_gradient_format_half16, kvg_gradient_format_unorm, kvg_gradient_format_unorm_srgb };
    const float t = 128.5f / 256.0f;
    for (int i = 0; i < 3; i++)
    {
        test_gradient_format = formats[i];
        test_api a = make_api(kvg_backend_cpu);
        kvg_set_api(a.api);
        ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
        ok(kvg_begin_frame());
        kvg_color_stop gray[] = { { 0.0f, { .c = { 0, 0, 0, 1 } } }, { 1.0f, { .c = { 1, 1, 1, 1 } } } };
        kvg_color_stop bright[] = { { 0.0f, { .c = { 3, 3, 3, 1 } } }, { 1.0f, { .c = { 3, 3, 3, 1 } } } };
        ok(kvg_set_stroke(&(kvg_stroke){ 0 }));
        ok(kvg_set_fill(kvg_fill_non_zero));
        ok(kvg_set_fill_linear_gradient(&(kvg_linear_gradient){ .line = { { 0, 0 }, { 256, 0 } }, .stops = { .len = 2, .stops = gray } }));
        ok(kvg_draw_rect(0, 0, 256, 16));
        ok(kvg_set_fill_linear_gradient(&(kvg_linear_gradient){ .line = { { 0, 0 }, { 256, 0 } }, .stops = { .len = 2, .stops = bright } }));
        ok(kvg_draw_rect(0, 20, 256, 16));
        ok(kvg_end_frame());
        const float * const px = cpu_pixels();
        const float * const p = pixel_at(px, 128, 8);
        const float step = i == 0 ? 2e-3f : i == 1 ? 1.0f / 255.0f : 4.0f / 255.0f;
        TEST_ASSERT_FLOAT_WITHIN(step + 2e-3f, t, p[0]);
        TEST_ASSERT_FLOAT_WITHIN(1e-6f, p[0], p[1]);
        TEST_ASSERT_FLOAT_WITHIN(i == 0 ? 1e-2f : 1e-6f, i == 0 ? 3.0f : 1.0f, pixel_at(px, 128, 28)[0]);
        kvg_set_api(KVG_NULL);
        free_api(&a);
    }
    test_gradient_format = kvg_gradient_format_half16;
}

static float srgb_encode(const float v)
{
    return v <= 0.0031308f ? 12.92f * v : 1.055f * powf(v, 1.0f / 2.4f) - 0.055f;
}

// the target encoded into the program's pixels: sRGB into 8 bits (dithered
// within a step), the same through an rgba8_srgb destination, linear floats
// as they are, PQ at 203 nits for 1.0
void test_cpu_encode(void)
{
    kvg_set_api(cpu_api.api);
    ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
    ok(kvg_begin_frame());
    fill_color(0.5f, 0.5f, 0.5f, 1);
    ok(kvg_draw_rect(0, 0, 64, 64));
    fill_color(1, 1, 1, 1);
    ok(kvg_draw_rect(64, 0, 64, 64));
    ok(kvg_end_frame());
    const float gray = pixel_at(cpu_pixels(), 10, 10)[0];

    static kvg_u8 bytes[512 * 512 * 4], bytes_srgb[512 * 512 * 4];
    static float floats[512 * 512 * 4];
    const kvg_cpu_texture b8 = { .pixels = bytes, .format = kvg_pixel_format_rgba8, .width = 512, .height = 512, .layers = 1 };
    const kvg_cpu_texture bs = { .pixels = bytes_srgb, .format = kvg_pixel_format_rgba8_srgb, .width = 512, .height = 512, .layers = 1 };
    const kvg_cpu_texture f32 = { .pixels = floats, .format = kvg_pixel_format_rgba32f, .width = 512, .height = 512, .layers = 1 };
    ok(kvg_encode(&(kvg_texture){ .cpu = &b8 }, kvg_encoding_srgb));
    ok(kvg_encode(&(kvg_texture){ .cpu = &bs }, kvg_encoding_linear));
    ok(kvg_encode(&(kvg_texture){ .cpu = &f32 }, kvg_encoding_linear));
    const float want = srgb_encode(gray) * 255.0f;
    for (int y = 8; y < 12; y++)
    {
        for (int x = 8; x < 12; x++)
        {
            const size_t i = ((size_t)y * 512 + x) * 4;
            TEST_ASSERT_FLOAT_WITHIN(1.0f, want, (float)bytes[i]);
            TEST_ASSERT_EQUAL_UINT8(bytes[i], bytes_srgb[i]);
            TEST_ASSERT_EQUAL_UINT8(255, bytes[i + 3]);
            TEST_ASSERT_FLOAT_WITHIN(1e-6f, gray, floats[i]);
        }
    }
    ok(kvg_encode(&(kvg_texture){ .cpu = &f32 }, kvg_encoding_pq));
    const float y = 203.0f / 10000.0f, p = powf(y, 0.1593017578125f);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, powf((0.8359375f + 18.8515625f * p) / (1.0f + 18.6875f * p), 78.84375f), floats[(10 * 512 + 70) * 4]);
    TEST_ASSERT_EQUAL(kvg_error, kvg_encode(&(kvg_texture){ 0 }, kvg_encoding_srgb));
    cpu_api.api->last_error = kvg_ok;
}

// a triangle's coverage adds up to its area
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

// a clear with nothing drawn after it, and one under a frame that leaves
// most of the target bare
void test_cpu_clear(void)
{
    kvg_set_api(cpu_api.api);
    ok(kvg_clear((kvg_color){ .c = { 0.5f, 0.25f, 0.0f, 1.0f } }));
    ok(kvg_begin_frame());
    ok(kvg_end_frame());
    TEST_ASSERT_EQUAL_FLOAT(0.25f, cpu_pixels()[(100u * 512u + 400u) * 4u + 1u]);
    ok(kvg_clear((kvg_color){ .c = { 0.0f, 0.0f, 1.0f, 1.0f } }));
    ok(kvg_begin_frame());
    ok(kvg_set_stroke(&(kvg_stroke){ 0 }));
    ok(kvg_set_fill(kvg_fill_non_zero));
    ok(kvg_set_fill_color((kvg_color){ .c = { 1.0f, 0.0f, 0.0f, 1.0f } }));
    ok(kvg_draw_rect(0.0f, 0.0f, 4.0f, 4.0f));
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();
    TEST_ASSERT_EQUAL_FLOAT(1.0f, px[0]);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, px[(500u * 512u + 500u) * 4u + 2u]);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, px[(500u * 512u + 500u) * 4u + 0u]);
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

/************** features, against the GPU ****************/

static void * read_asset(const char * const name, kvg_size * const len)
{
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

static void fill_color(const float r, const float g, const float b, const float a)
{
    ok(kvg_set_stroke(&(kvg_stroke){ 0 }));
    ok(kvg_set_fill(kvg_fill_non_zero));
    ok(kvg_set_fill_color((kvg_color){ .c = { r, g, b, a } }));
}

static void circle_commands(const float cx, const float cy, const float r)
{
    const float k = 0.5522847498f * r;
    ok(kvg_move_to(cx + r, cy));
    ok(kvg_cubic_to(cx + r, cy + k, cx + k, cy + r, cx, cy + r));
    ok(kvg_cubic_to(cx - k, cy + r, cx - r, cy + k, cx - r, cy));
    ok(kvg_cubic_to(cx - r, cy - k, cx - k, cy - r, cx, cy - r));
    ok(kvg_cubic_to(cx + k, cy - r, cx + r, cy - k, cx + r, cy));
    ok(kvg_close());
}

static void circle(const float cx, const float cy, const float r)
{
    ok(kvg_begin_path());
    circle_commands(cx, cy, r);
    ok(kvg_end_path());
}

// drawn into the mask atlas and an image atlas layer, then both used
static void targets_scene(const kvg_u32 frame)
{
    (void)frame;
    kvg_api * const api = kvg_get_api();
    kvg_u32 mask_id, image_id;
    ok(kvg_create_mask(64, 64, &mask_id));
    ok(kvg_create_image(64, 64, &image_id));
    const kvg__atlas_allocation * const m = kvg__atlas_get_allocation(&api->masks, mask_id);
    const kvg__atlas_allocation * const im = kvg__atlas_get_allocation(&api->atlas, image_id);
    const float mx = (float)m->rect.x, my = (float)m->rect.y;
    const float ix = (float)im->rect.x, iy = (float)im->rect.y;

    ok(kvg_push_target(kvg_target_mask_atlas, 0));
    ok(kvg_clear_rect(mx, my, 64.0f, 64.0f));
    // a color: the mask keeps its alpha
    fill_color(0.3f, 0.1f, 0.6f, 0.8f);
    circle(mx + 32.0f, my + 32.0f, 24.0f);
    ok(kvg_push_layer());
    ok(kvg_set_layer_opacity(0.5f));
    ok(kvg_draw_rect(mx, my, 16.0f, 16.0f));
    ok(kvg_pop_layer());
    ok(kvg_pop_target());

    ok(kvg_push_target(kvg_target_image_atlas, (kvg_u32)im->layer));
    ok(kvg_clear_rect(ix, iy, 64.0f, 64.0f));
    fill_color(1, 0, 0, 1);
    ok(kvg_draw_rect(ix + 4.0f, iy + 4.0f, 40.0f, 40.0f));
    ok(kvg_push_scope());
    ok(kvg_set_object_mix(kvg_mix_multiply));
    fill_color(0.5f, 1, 0.5f, 1);
    circle(ix + 40.0f, iy + 40.0f, 20.0f);
    ok(kvg_pop_scope());
    ok(kvg_pop_target());

    fill_color(0.2f, 0.4f, 0.8f, 1);
    ok(kvg_draw_rect(0.0f, 0.0f, 320.0f, 200.0f));
    fill_color(0, 1, 0, 1);
    kvg_transform place;
    kvg_transform_init_translate(&place, 100.0f, 50.0f);
    ok(kvg_draw_mask(&(kvg_mask){ .mask_id = mask_id, .transform = &place }));
    kvg_transform at;
    kvg_transform_init_translate(&at, 300.0f, 260.0f);
    kvg_transform_scale(&at, 2.0f, 2.0f);
    ok(kvg_set_fill_image(&(kvg_image){ .transform = &at, .image_id = image_id, .quality = kvg_quality_medium }));
    ok(kvg_draw_rect(300.0f, 260.0f, 128.0f, 128.0f));
}

// mask and wind caches built, reused, and remade at another strike
static kvg_cache_state cache_fill, cache_stroke, cache_wind;

static void cache_scene(const kvg_u32 frame)
{
    if (frame == 0) cache_fill = cache_stroke = cache_wind = (kvg_cache_state){0};
    ok(kvg_set_fill(kvg_fill_non_zero));
    ok(kvg_set_fill_color((kvg_color){ .c = { 1, 0, 0, 1 } }));
    ok(kvg_set_stroke_color((kvg_color){ .c = { 0, 1, 0, 1 } }));
    ok(kvg_set_stroke(&(kvg_stroke){ .width = 4.0f }));
    ok(kvg_push_scope());
    if (frame == 2) ok(kvg_scale(2.0f, 2.0f));
    if (kvg_cache_fill(kvg_cache_mask, 1.0f, &cache_fill)) { circle_commands(0, 0, 20); ok(kvg_end_path()); }
    if (kvg_cache_stroke(kvg_cache_mask, 1.0f, &cache_stroke)) { circle_commands(0, 0, 20); ok(kvg_end_path()); }
    if (kvg_cache_fill(kvg_cache_wind, 1.0f, &cache_wind)) { circle_commands(0, 0, 20); ok(kvg_end_path()); }
    const float k = frame == 2 ? 0.5f : 1.0f;
    ok(kvg_draw_cache(&(kvg_cache){ .x = 40.0f * k, .y = 40.0f * k, .state = &cache_fill }));
    ok(kvg_draw_cache(&(kvg_cache){ .x = 100.0f, .y = 40.0f, .state = &cache_fill }));
    ok(kvg_pop_scope());
    ok(kvg_draw_cache(&(kvg_cache){ .x = 160.0f, .y = 40.0f, .state = &cache_stroke }));
    ok(kvg_draw_cache(&(kvg_cache){ .x = 220.0f, .y = 40.0f, .state = &cache_wind }));
}

// text: filled and outlined runs, underlined, upright and rotated
static void text_scene(const kvg_u32 frame)
{
    (void)frame;
    kvg_size len;
    void * const ttf = read_asset("fonts/IBM_Plex_Mono/IBMPlexMono-Regular.ttf", &len);
    if (kvg_set_default_font_family("IBM Plex Mono") != kvg_ok)
    {
        kvg_get_api()->last_error = kvg_ok;
        ok(kvg_add_font(ttf, len));
        ok(kvg_set_default_font_family("IBM Plex Mono"));
    }
    free(ttf);
    kvg_u32 style, outline;
    ok(kvg_create_text_style(&(kvg_text_style){
        .text = { .fill = { .kind = kvg_paint_color, .data.color = { .c = { 1, 0, 0, 1 } } } },
        .underline = { .fill = { .kind = kvg_paint_color, .data.color = { .c = { 0, 1, 0, 1 } } } },
    }, &style));
    ok(kvg_create_text_style(&(kvg_text_style){
        .text = {
            .stroke = { .kind = kvg_paint_color, .data.color = { .c = { 1, 0, 1, 1 } } },
            .stroke_style = { .width = 2.0f, .join = kvg_join_round },
        },
    }, &outline));
    scripz_size required = 0;
    scripz_text * text = KVG_NULL;
    TEST_ASSERT_EQUAL(scripz_alloc, scripz_text_init(&text, 64 * 1024, 0, KVG_NULL, &required));
    void * const text_buffer = malloc(required);
    TEST_ASSERT_EQUAL(scripz_ok, scripz_text_init(&text, 64 * 1024, required, text_buffer, &required));
    scripz_api * const sz = kvg_get_text_builder();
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
    fill_color(0, 0, 1, 1);
    ok(kvg_draw_text(text, 10.0f, 10.0f, kvg_anchor_top_left, scripz_align_left));
    ok(kvg_push_scope());
    ok(kvg_translate(180.0f, 140.0f));
    ok(kvg_rotate(0.3f));
    ok(kvg_draw_text(text, 0.0f, 0.0f, kvg_anchor_center, scripz_align_left));
    ok(kvg_pop_scope());
    free(text_buffer);
}

// pixel fonts on scripz's pixel grid: MxPlus's strikes and 5by7 in pixel
// mode at 1x to 3x, and under a 2x transform
static void pixel_text_scene(const kvg_u32 frame)
{
    (void)frame;
    const char * const files[2] = { "fonts/mxplus-ibm-bios/MxPlus_IBM_BIOS.ttf", "fonts/5by7/5by7.ttf" };
    const char * const families[2] = { "MxPlus IBM BIOS", "5by7" };
    // (once an api: the second frame draws from the cached bitmaps)
    static kvg_api * added[8];
    kvg_bool seen = kvg_false;
    for (int i = 0; i < 8; i++) seen |= added[i] == kvg_get_api();
    for (int i = 0; i < 8 && !seen; i++)
    {
        if (added[i] == KVG_NULL) { added[i] = kvg_get_api(); break; }
    }
    for (int f = 0; f < 2 && !seen; f++)
    {
        kvg_size len;
        void * const ttf = read_asset(files[f], &len);
        ok(kvg_add_font(ttf, len));
        free(ttf);
    }
    // and a color one: UI.png's glyph sheet as a CBDT font
    if (!seen)
    {
        kvg_size png_len;
        void * const png = read_asset("texture-ui/UI.png", &png_len);
        hwotf_size need = 0;
        hwotf_u8 * sheet;
        hwotf_u32 w, h;
        TEST_ASSERT_EQUAL(hwotf_alloc, hwotf_decode_png(png, png_len, KVG_NULL, 0, &need, &sheet, &w, &h));
        void * const pixels = malloc(need);
        TEST_ASSERT_EQUAL(hwotf_ok, hwotf_decode_png(png, png_len, pixels, need, &need, &sheet, &w, &h));
        free(png);
        hwotf_u32 cps[128], n = 0;
        for (hwotf_u32 c = 29; c <= 126; c++) cps[n++] = c;
        hwotf_bitmap_glyph_in glyphs[128];
        hwotf_u32 count = 0;
        TEST_ASSERT_EQUAL(hwotf_ok, hwotf_grid_sheet_glyphs(&(hwotf_grid_sheet){
            .pixels = sheet, .width = (hwotf_u16)w, .height = (hwotf_u16)h, .channels = 4,
            .x = 770, .y = 2, .cell_width = 10, .cell_height = 13, .columns = 25, .baseline = 9,
            .codepoints = cps, .codepoint_count = n, .spacing = 1,
        }, glyphs, 128, &count));
        const hwotf_u8 * const pages[1] = { sheet };
        const hwotf_bitmap_font_in in = {
            .family = "UI Sheet", .line_height = 13, .base = 9, .glyphs = glyphs, .glyph_count = count,
            .pages = pages, .page_count = 1, .page_width = (hwotf_u16)w, .page_height = (hwotf_u16)h, .page_channels = 4,
        };
        hwotf_size size = 0;
        TEST_ASSERT_EQUAL(hwotf_alloc, hwotf_build_bitmap_font(&in, KVG_NULL, 0, &size));
        void * const font = malloc(size);
        TEST_ASSERT_EQUAL(hwotf_ok, hwotf_build_bitmap_font(&in, font, size, &size));
        ok(kvg_add_font(font, size));
        free(font);
        free(pixels);
    }
    scripz_size required = 0;
    scripz_text * text = KVG_NULL;
    TEST_ASSERT_EQUAL(scripz_alloc, scripz_text_init(&text, 64 * 1024, 0, KVG_NULL, &required));
    void * const text_buffer = malloc(required);
    TEST_ASSERT_EQUAL(scripz_ok, scripz_text_init(&text, 64 * 1024, required, text_buffer, &required));
    scripz_api * const sz = kvg_get_text_builder();
    TEST_ASSERT_EQUAL(scripz_ok, scripz_begin(sz, text));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_set_pixel_grid(sz, scripz_true));
    for (int k = 1; k <= 3; k++)
    {
        for (int f = 0; f < 2; f++)
        {
            TEST_ASSERT_EQUAL(scripz_ok, scripz_push_scope(sz));
            TEST_ASSERT_EQUAL(scripz_ok, scripz_set_family(sz, families[f]));
            TEST_ASSERT_EQUAL(scripz_ok, scripz_set_size(sz, (f == 0 ? 8.0f : 10.0f) * (float)k));
            TEST_ASSERT_EQUAL(scripz_ok, scripz_write(sz, "Pixel fonts, AVA 1x2x3x! "));
            TEST_ASSERT_EQUAL(scripz_ok, scripz_pop_scope(sz));
        }
        TEST_ASSERT_EQUAL(scripz_ok, scripz_push_scope(sz));
        TEST_ASSERT_EQUAL(scripz_ok, scripz_set_family(sz, "UI Sheet"));
        TEST_ASSERT_EQUAL(scripz_ok, scripz_set_size(sz, 13.0f * (float)k));
        TEST_ASSERT_EQUAL(scripz_ok, scripz_write(sz, "Sheet {Ag}!"));
        TEST_ASSERT_EQUAL(scripz_ok, scripz_pop_scope(sz));
        TEST_ASSERT_EQUAL(scripz_ok, scripz_write(sz, "\n"));
    }
    TEST_ASSERT_EQUAL(scripz_ok, scripz_end(sz));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_text_flow(text, 500.0f));
    fill_color(0.1f, 0.1f, 0.2f, 1);
    ok(kvg_draw_rect(0, 0, 512, 512));
    fill_color(1, 0.9f, 0.3f, 1);
    ok(kvg_draw_text(text, 6.0f, 4.0f, kvg_anchor_top_left, scripz_align_left));
    ok(kvg_push_scope());
    ok(kvg_translate(3.0f, 300.0f));
    ok(kvg_scale(2.0f, 2.0f));
    ok(kvg_draw_text(text, 0.0f, 0.0f, kvg_anchor_top_left, scripz_align_center));
    ok(kvg_pop_scope());
    free(text_buffer);
}

// image pieces: a nine-slice of UI.png's stone panel tiled, stretched and
// rounded, at 1x, 2x and 3x (an offset a fraction: snapped), nearest
static void pieces_scene(const kvg_u32 frame)
{
    (void)frame;
    kvg_size png_len;
    void * const png = read_asset("texture-ui/UI.png", &png_len);
    hwotf_size need = 0;
    hwotf_u8 * rgba;
    hwotf_u32 w, h;
    TEST_ASSERT_EQUAL(hwotf_alloc, hwotf_decode_png(png, png_len, KVG_NULL, 0, &need, &rgba, &w, &h));
    void * const buffer = malloc(need);
    TEST_ASSERT_EQUAL(hwotf_ok, hwotf_decode_png(png, png_len, buffer, need, &need, &rgba, &w, &h));
    free(png);
    static hwotf_u8 crop[96 * 72 * 4];
    for (int y = 0; y < 72; y++) memcpy(crop + (size_t)y * 96 * 4, rgba + ((size_t)(200 + y) * w) * 4, 96 * 4);
    free(buffer);
    kvg_u32 image;
    ok(kvg_create_image(96, 72, &image));
    ok(kvg_upload_image(image, kvg_pixel_format_rgba8_srgb, crop));
    spritez_set * sz;
    const spritez_set_options so = { .max_images = 1, .max_sprites = 4, .max_frames = 1, .max_animations = 1, .names_capacity = 256 };
    TEST_ASSERT_EQUAL(spritez_ok, spritez_set_init_alloc(&sz, &so, &mems_system_allocator));
    TEST_ASSERT_EQUAL(spritez_ok, spritez_add_image(sz, "panel", 96, 72, KVG_NULL));
    const float zooms[3] = { 1.0f, 2.0f, 3.0f }, at[3][2] = { { 0, 0 }, { 150.3f, 10.7f }, { 20.4f, 200.6f } };
    for (int f = 0; f < 3; f++)
    {
        const char * const names[3] = { "tile", "stretch", "round" };
        spritez_u32 sprite;
        TEST_ASSERT_EQUAL(spritez_ok, spritez_add_sprite(sz, &(spritez_sprite_desc){
            .name = names[f], .rect = { 30, 20, 24, 24 }, .slice_l = 8, .slice_t = 8, .slice_r = 8, .slice_b = 8, .fill = (spritez_u8)f,
        }, &sprite));
        spritez_piece sp[256];
        kvg_image_piece kp[256];
        const spritez_size n = spritez_nine_slice(sz, sprite, 4.0f, 3.0f, 70.0f, 45.0f, sp, 256);
        for (spritez_size i = 0; i < n; i++) kp[i] = (kvg_image_piece){ sp[i].sx, sp[i].sy, sp[i].sw, sp[i].sh, sp[i].dx, sp[i].dy, sp[i].dw, sp[i].dh };
        ok(kvg_push_scope());
        ok(kvg_translate(at[f][0], at[f][1]));
        ok(kvg_scale(zooms[f], zooms[f]));
        ok(kvg_draw_image_pieces(image, kp, n, kvg_quality_nearest, KVG_NULL));
        ok(kvg_pop_scope());
    }
    spritez_set_deinit_alloc(sz, &mems_system_allocator);
}

// filtered layers: a blur, a drop shadow over color filters, nested
static void filters_scene(const kvg_u32 frame)
{
    (void)frame;
    fill_color(0.9f, 0.9f, 0.8f, 1);
    ok(kvg_draw_rect(0, 0, 512, 512));
    ok(kvg_push_layer());
    ok(kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 6.0f }));
    fill_color(0.9f, 0.2f, 0.1f, 1);
    circle(120, 120, 60);
    ok(kvg_pop_layer());
    const kvg_filter shadow[] = {
        { .kind = kvg_filter_grayscale, .amount = 0.7f },
        { .kind = kvg_filter_drop_shadow, .amount = 4.0f, .offset = { 10, 12 }, .color = { .c = { 0, 0, 0, 0.6f } } },
        { .kind = kvg_filter_hue_rotate, .amount = 1.0f },
    };
    ok(kvg_push_layer());
    ok(kvg_set_layer_filters(shadow, 3));
    fill_color(0.1f, 0.5f, 0.9f, 1);
    ok(kvg_draw_rect(260, 60, 160, 120));
    ok(kvg_push_layer());
    ok(kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 3.0f }));
    fill_color(1, 1, 0.2f, 1);
    circle(340, 120, 40);
    ok(kvg_pop_layer());
    ok(kvg_pop_layer());
}


// a circle and a rect over it, filtered by filters
static void effect_layer(const kvg_filter * const filters, const kvg_size n, const float x, const float y)
{
    ok(kvg_push_layer());
    ok(kvg_set_layer_filters(filters, n));
    fill_color(0.9f, 0.5f, 0.1f, 1);
    circle(x, y, 40);
    fill_color(0.1f, 0.4f, 0.9f, 0.8f);
    ok(kvg_draw_rect(x, y - 10, 50, 50));
    ok(kvg_pop_layer());
}

// the filter effects (morphology, matrices, convolution, lighting), each
// with color filters around it, rotated
static void effects_scene(const kvg_u32 frame)
{
    (void)frame;
    fill_color(0.9f, 0.9f, 0.8f, 1);
    ok(kvg_draw_rect(0, 0, 512, 512));
    const float alpha_from_red[20] = { 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0.3f, 0, 0.8f, 0, 0, 0.2f, 0 };
    const float emboss[9] = { -2, -1, 0, -1, 1, 1, 0, 1, 2 };
    const float box[15] = { 1, 1, 1, 2, 2, 2, 1, 1, 1, 0, 1, 0, 1, 0, 1 };
    const kvg_convolution c_emboss = { .width = 3, .height = 3, .kernel = emboss, .preserve_alpha = kvg_true };
    const kvg_convolution c_box = { .width = 5, .height = 3, .kernel = box, .bias = 0.05f };
    const kvg_lighting sun = { .light = kvg_light_distant, .color = { .c = { 1, 0.9f, 0.8f, 1 } }, .surface_scale = 5, .constant = 1.1f, .azimuth = 3.9f, .elevation = 0.6f };
    const kvg_lighting shine = {
        .light = kvg_light_point, .color = { .c = { 1, 1, 1, 1 } }, .surface_scale = 5, .constant = 1, .specular_exponent = 12, .x = 420, .y = 140, .z = 90
    };
    const kvg_lighting spot = {
        .light = kvg_light_spot, .color = { .c = { 1.2f, 1.1f, 1, 1 } }, .surface_scale = 5, .constant = 1, .x = 420, .y = 300, .z = 150,
        .to_x = 400, .to_y = 400, .to_z = 0, .spot_exponent = 3, .cone = 0.6f
    };
    effect_layer((kvg_filter[]){ { .kind = kvg_filter_dilate, .amount = 5 }, { .kind = kvg_filter_sepia, .amount = 0.5f } }, 2, 80, 80);
    effect_layer((kvg_filter[]){ { .kind = kvg_filter_erode, .amount = 4 } }, 1, 200, 80);
    effect_layer((kvg_filter[]){ { .kind = kvg_filter_color_matrix, .matrix = alpha_from_red }, { .kind = kvg_filter_blur, .amount = 2 } }, 2, 320, 80);
    effect_layer((kvg_filter[]){ { .kind = kvg_filter_luminance_to_alpha } }, 1, 80, 220);
    ok(kvg_push_scope());
    ok(kvg_translate(200, 220));
    ok(kvg_rotate(0.4f));
    effect_layer((kvg_filter[]){ { .kind = kvg_filter_convolve, .convolution = &c_emboss } }, 1, 0, 0);
    ok(kvg_pop_scope());
    effect_layer((kvg_filter[]){ { .kind = kvg_filter_convolve, .convolution = &c_box }, { .kind = kvg_filter_invert, .amount = 0.3f } }, 2, 320, 220);
    effect_layer((kvg_filter[]){ { .kind = kvg_filter_blur, .amount = 3 }, { .kind = kvg_filter_diffuse_lighting, .lighting = &sun } }, 2, 80, 380);
    ok(kvg_push_scope());
    ok(kvg_translate(200, 380));
    ok(kvg_scale(1.2f, 0.9f));
    effect_layer((kvg_filter[]){ { .kind = kvg_filter_blur, .amount = 3 }, { .kind = kvg_filter_specular_lighting, .lighting = &shine } }, 2, 0, 0);
    ok(kvg_pop_scope());
    effect_layer((kvg_filter[]){ { .kind = kvg_filter_blur, .amount = 3 }, { .kind = kvg_filter_diffuse_lighting, .lighting = &spot } }, 2, 380, 380);
    // a backdrop eroded and embossed
    ok(kvg_clip_rect(40, 180, 400, 80));
    ok(kvg_set_layer_backdrop_filters((kvg_filter[]){ { .kind = kvg_filter_erode, .amount = 3 }, { .kind = kvg_filter_convolve, .convolution = &c_emboss } }, 2));
    ok(kvg_pop_clip());
}

static void stroke_color(const float r, const float g, const float b, const float a)
{
    ok(kvg_set_stroke_color((kvg_color){ .c = { r, g, b, a } }));
}

static void dashes_scene(const kvg_u32 frame)
{
    (void)frame;
    fill_color(0.95f, 0.95f, 0.9f, 1);
    ok(kvg_draw_rect(0, 0, 512, 512));
    // a dashed circle, round caps on its curves, offset into a dash
    ok(kvg_set_fill(kvg_fill_none));
    float circle_dashes[] = { 24.0f, 12.0f, 4.0f, 12.0f };
    ok(kvg_set_stroke(&(kvg_stroke){ .width = 8.0f, .start_cap = kvg_cap_round, .end_cap = kvg_cap_round, .dashes = circle_dashes, .dashes_len = 4, .dash_offset = 7.0f }));
    stroke_color(0.1f, 0.3f, 0.8f, 1);
    circle(130, 130, 90);
    // dots
    float dots[] = { 0.0f, 14.0f };
    ok(kvg_set_stroke(&(kvg_stroke){ .width = 6.0f, .start_cap = kvg_cap_round, .end_cap = kvg_cap_round, .dashes = dots, .dashes_len = 2 }));
    stroke_color(0.8f, 0.1f, 0.2f, 1);
    ok(kvg_begin_path());
    ok(kvg_move_to(260, 40));
    ok(kvg_quad_to(380, 200, 490, 40));
    ok(kvg_end_path());
    // a filled square with a dashed miter outline, under an opacity
    float odd[] = { 30.0f, 10.0f, 5.0f };
    ok(kvg_push_scope());
    ok(kvg_set_object_opacity(0.6f));
    ok(kvg_set_fill(kvg_fill_non_zero));
    ok(kvg_set_fill_color((kvg_color){ .c = { 0.9f, 0.7f, 0.1f, 1 } }));
    ok(kvg_set_stroke(&(kvg_stroke){ .width = 10.0f, .join = kvg_join_miter, .miter_limit = 4.0f, .dashes = odd, .dashes_len = 3, .dash_offset = -12.0f }));
    stroke_color(0.2f, 0.5f, 0.2f, 1);
    ok(kvg_begin_path());
    ok(kvg_move_to(280, 260));
    ok(kvg_line_to(470, 260));
    ok(kvg_line_to(470, 450));
    ok(kvg_line_to(280, 450));
    ok(kvg_close());
    ok(kvg_end_path());
    ok(kvg_pop_scope());
    // a dashed open zigzag, transformed
    float zig[] = { 15.0f, 6.0f };
    ok(kvg_push_scope());
    kvg_transform m;
    kvg_transform_init_translate(&m, 40, 300);
    kvg_transform_scale(&m, 1.5f, 1.5f);
    ok(kvg_set_transform(&m));
    ok(kvg_set_fill(kvg_fill_none));
    ok(kvg_set_stroke(&(kvg_stroke){ .width = 4.0f, .join = kvg_join_round, .dashes = zig, .dashes_len = 2 }));
    stroke_color(0.4f, 0.1f, 0.6f, 1);
    ok(kvg_begin_path());
    ok(kvg_move_to(0, 0));
    for (int i = 1; i <= 6; i++) ok(kvg_line_to(25.0f * (float)i, (i & 1) ? 40.0f : 0.0f));
    ok(kvg_move_to(0, 70));
    ok(kvg_cubic_to(50, 20, 100, 120, 150, 70));
    ok(kvg_end_path());
    ok(kvg_pop_scope());
}


// frosted glass (a rounded clip), a backdrop in a clip and one in a
// blurred layer's stream, one under opacity, and draws after them
static void backdrops_scene(const kvg_u32 frame)
{
    (void)frame;
    for (int i = 0; i < 8; i++)
    {
        fill_color(i & 1 ? 0.9f : 0.1f, (float)i / 8.0f, i & 2 ? 0.8f : 0.2f, 1);
        ok(kvg_draw_rect((float)i * 64.0f, 0, 64, 512));
    }
    fill_color(1, 1, 0.2f, 1);
    circle(200, 150, 60);

    // frosted: blurred, saturated, tinted
    ok(kvg_begin_clip());
    circle_commands(220, 160, 90);
    ok(kvg_end_clip());
    const kvg_filter frost[] = {
        { .kind = kvg_filter_blur, .amount = 8.0f },
        { .kind = kvg_filter_saturate, .amount = 1.6f },
    };
    ok(kvg_set_layer_backdrop_filters(frost, 2));
    fill_color(1, 1, 1, 0.2f);
    ok(kvg_draw_rect(0, 0, 512, 512));
    ok(kvg_pop_clip());

    // a layer's a root: its own contents only (a rect clip around bounds it)
    ok(kvg_push_layer());
    ok(kvg_clip_rect(300, 40, 200, 200));
    fill_color(0.9f, 0.3f, 0.1f, 1);
    circle(380, 120, 50);
    ok(kvg_clip_rect(340, 60, 120, 120));
    ok(kvg_set_layer_backdrop_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 3.0f }));
    ok(kvg_pop_clip());
    ok(kvg_pop_clip());
    ok(kvg_pop_layer());

    // in a blurred layer: its root's that layer's slice
    ok(kvg_push_layer());
    ok(kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 2.0f }));
    fill_color(0.1f, 0.8f, 0.4f, 1);
    ok(kvg_draw_rect(60, 300, 160, 120));
    ok(kvg_clip_rect(100, 320, 80, 80));
    ok(kvg_set_layer_backdrop_filter(&(kvg_filter){ .kind = kvg_filter_invert, .amount = 1.0f }));
    ok(kvg_pop_clip());
    ok(kvg_pop_layer());

    // under opacity, then a draw over it
    ok(kvg_clip_rect(280, 280, 180, 160));
    ok(kvg_set_layer_backdrop_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 12.0f }));
    ok(kvg_set_layer_opacity(0.7f));
    fill_color(0, 0, 0.3f, 0.3f);
    circle(370, 360, 40);
    ok(kvg_pop_clip());
    fill_color(1, 0, 1, 1);
    ok(kvg_draw_rect(300, 420, 40, 40));
}


// rect clips: fractional, nested, scaled, around a layer, set late, around
// a multiply and a gradient; a rotated one (a path clip)
static void fast_clips_scene(const kvg_u32 frame)
{
    (void)frame;
    fill_color(0.9f, 0.9f, 0.85f, 1);
    ok(kvg_draw_rect(0, 0, 512, 512));

    ok(kvg_clip_rect(20.5f, 20.25f, 150.3f, 100.6f));
    fill_color(0.8f, 0.2f, 0.1f, 1);
    circle(90, 70, 80);
    ok(kvg_clip_rect(60.75f, 0, 200, 90.5f));
    fill_color(0.1f, 0.3f, 0.9f, 1);
    circle(140, 60, 60);
    ok(kvg_pop_clip());
    ok(kvg_pop_clip());

    ok(kvg_push_scope());
    ok(kvg_scale(1.37f, 0.83f));
    ok(kvg_clip_rect(150.2f, 20.1f, 120.0f, 110.0f));
    fill_color(0.1f, 0.7f, 0.3f, 1);
    circle(210, 80, 70);
    ok(kvg_pop_clip());
    ok(kvg_pop_scope());

    ok(kvg_clip_rect(30.5f, 160.5f, 140, 120));
    ok(kvg_push_layer());
    ok(kvg_set_layer_opacity(0.6f));
    fill_color(0.6f, 0.1f, 0.6f, 1);
    circle(100, 220, 90);
    ok(kvg_pop_layer());
    ok(kvg_pop_clip());

    ok(kvg_clip_rect(200.3f, 160.7f, 120, 120));
    fill_color(0.9f, 0.6f, 0.1f, 1);
    circle(260, 220, 80);
    ok(kvg_set_layer_opacity(0.5f));
    ok(kvg_pop_clip());

    ok(kvg_clip_rect(340.4f, 160.4f, 150, 120));
    fill_color(0.2f, 0.6f, 0.9f, 1);
    circle(400, 220, 70);
    ok(kvg_push_scope());
    ok(kvg_set_object_mix(kvg_mix_multiply));
    fill_color(0.9f, 0.5f, 0.2f, 1);
    circle(450, 240, 60);
    ok(kvg_pop_scope());
    ok(kvg_pop_clip());

    ok(kvg_clip_rect(30.5f, 320.5f, 200, 160));
    const kvg_color_stop stops[] = { { 0.0f, { .c = { 1, 0, 0, 1 } } }, { 1.0f, { .c = { 0, 0, 1, 1 } } } };
    ok(kvg_set_stroke(&(kvg_stroke){ 0 }));
    ok(kvg_set_fill(kvg_fill_non_zero));
    ok(kvg_set_fill_linear_gradient(&(kvg_linear_gradient){ .line = { { 0, 300 }, { 260, 500 } }, .stops = { .len = 2, .stops = (kvg_color_stop *)stops } }));
    ok(kvg_draw_rect(0, 300, 300, 212));
    ok(kvg_pop_clip());

    ok(kvg_push_scope());
    ok(kvg_translate(380, 400));
    ok(kvg_rotate(0.3f));
    ok(kvg_clip_rect(-70, -50, 140, 100));
    fill_color(0.3f, 0.3f, 0.3f, 1);
    circle(0, 0, 90);
    ok(kvg_pop_clip());
    ok(kvg_pop_scope());
}


// mask clips: a path clip around a multiply and a clear, around a layer,
// rect and path clips in each other, a blur clip, a backdrop in a path clip
static void mask_clips_scene(const kvg_u32 frame)
{
    (void)frame;
    for (int i = 0; i < 8; i++)
    {
        fill_color(i & 1 ? 0.8f : 0.3f, (float)i / 8.0f, i & 2 ? 0.7f : 0.2f, 1);
        ok(kvg_draw_rect((float)i * 64.0f, 0, 64, 512));
    }

    ok(kvg_begin_clip());
    circle_commands(110, 110, 80);
    ok(kvg_end_clip());
    ok(kvg_push_scope());
    ok(kvg_set_object_mix(kvg_mix_multiply));
    fill_color(1, 0.6f, 0.2f, 1);
    ok(kvg_draw_rect(0, 0, 220, 220));
    ok(kvg_pop_scope());
    ok(kvg_clear_rect(90, 40, 60, 40));
    ok(kvg_pop_clip());

    ok(kvg_begin_clip());
    circle_commands(330, 110, 80);
    ok(kvg_end_clip());
    ok(kvg_push_layer());
    ok(kvg_set_layer_opacity(0.6f));
    fill_color(0.1f, 0.2f, 0.9f, 1);
    ok(kvg_draw_rect(240, 20, 200, 200));
    fill_color(0.9f, 0.9f, 0.1f, 1);
    circle(360, 90, 40);
    ok(kvg_pop_layer());
    ok(kvg_pop_clip());

    ok(kvg_clip_rect(30.5f, 250.25f, 180, 120));
    ok(kvg_begin_clip());
    circle_commands(120, 310, 90);
    ok(kvg_end_clip());
    ok(kvg_clip_rect(60.75f, 200, 80, 200));
    fill_color(0.9f, 0.2f, 0.5f, 1);
    ok(kvg_draw_rect(0, 200, 300, 300));
    ok(kvg_pop_clip());
    ok(kvg_pop_clip());
    ok(kvg_pop_clip());

    const kvg_blur blur = { .rect = { { 260.0f, 260.0f }, { 380.0f, 340.0f } }, .radii = { 10.0f, 10.0f, 10.0f, 10.0f }, .stddev = 6.0f };
    ok(kvg_clip_blur(&blur));
    fill_color(0.1f, 0.8f, 0.3f, 1);
    circle(320, 300, 70);
    ok(kvg_pop_clip());

    ok(kvg_begin_clip());
    circle_commands(420, 420, 80);
    ok(kvg_end_clip());
    ok(kvg_clip_rect(370, 370, 100, 100));
    ok(kvg_set_layer_backdrop_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 5.0f }));
    fill_color(1, 1, 1, 0.2f);
    ok(kvg_draw_rect(370, 370, 100, 100));
    ok(kvg_pop_clip());
    ok(kvg_pop_clip());
}


// tagged draws of each kind, in clips, hit-only, under probes with slop
static const kvg_hit_probe hits_probes[] = {
    { .id = 1, .point = { 60.5f, 60.5f } },
    { .id = 2, .point = { 160.5f, 70.5f }, .slop = 10.0f },
    { .id = 3, .point = { 300.25f, 120.75f }, .slop = 6.0f },
    { .id = 4, .point = { 420.5f, 300.5f } },
    { .id = 5, .point = { 250.5f, 420.5f }, .slop = 12.0f },
    { .id = 6, .point = { 5.5f, 500.5f } },
    { .id = 7, .point = { 100.5f, 480.5f } },
};

static void hits_scene(const kvg_u32 frame)
{
    (void)frame;
    ok(kvg_set_hit_probes(hits_probes, sizeof(hits_probes) / sizeof(hits_probes[0])));
    fill_color(0.9f, 0.9f, 0.9f, 1);
    ok(kvg_draw_rect(0, 0, 512, 512));
    fill_color(0.8f, 0.2f, 0.2f, 1);
    hit_rect(10, 20.5f, 20.5f, 100, 100);
    ok(kvg_set_hit_id(11));
    circle(80, 80, 40);
    ok(kvg_set_hit_id(12));
    ok(kvg_set_stroke(&(kvg_stroke){ .width = 3.0f }));
    ok(kvg_set_fill(kvg_fill_none));
    ok(kvg_set_stroke_color((kvg_color){ .c = { 0, 0, 0, 1 } }));
    ok(kvg_begin_path());
    ok(kvg_move_to(140, 40));
    ok(kvg_cubic_to(170, 120, 200, 0, 240, 90));
    ok(kvg_end_path());
    ok(kvg_set_hit_id(0));
    // (the stroke's scope state, reset)
    fill_color(0.2f, 0.5f, 0.8f, 1);
    ok(kvg_clip_rect(260.5f, 90.25f, 80, 60));
    hit_rect(13, 200, 50, 200, 200);
    ok(kvg_pop_clip());
    ok(kvg_begin_clip());
    circle_commands(420, 300, 50);
    ok(kvg_end_clip());
    hit_rect(14, 360, 240, 120, 120);
    ok(kvg_pop_clip());
    ok(kvg_push_scope());
    ok(kvg_set_hit_id(15));
    ok(kvg_set_hit_only(kvg_true));
    circle(250, 430, 15);
    ok(kvg_pop_scope());
    // (a gradient's color hit)
    kvg_color_stop stops[] = { { 0.0f, { .c = { 1, 0, 0, 1 } } }, { 1.0f, { .c = { 0, 0, 1, 1 } } } };
    ok(kvg_set_fill_linear_gradient(&(kvg_linear_gradient){ .line = { { 20, 0 }, { 220, 0 } }, .stops = { .len = 2, .stops = stops } }));
    hit_rect(16, 20, 470, 200, 20);
}

// the GPU's hits (read back after the frame) are the CPU's
void test_gpu_hits_match_cpu(void)
{
    if (gpu == KVG_NULL) TEST_IGNORE_MESSAGE("no GPU");
    koi_set_context(gpu);
    test_api g = make_api(kvg_backend_koi);
    test_api c = make_api(kvg_backend_cpu);
    const kvg_size probes_n = sizeof(hits_probes) / sizeof(hits_probes[0]);
    kvg_hit gh[KVG_MAX_HIT_PROBES][KVG_MAX_HITS], ch[KVG_MAX_HIT_PROBES][KVG_MAX_HITS];
    kvg_size gn[KVG_MAX_HIT_PROBES], cn[KVG_MAX_HIT_PROBES];
    kvg_u64 frame = 0;

    kvg_set_api(g.api);
    ok(kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    for (kvg_u32 f = 0; f < 2u; f++)
    {
        ok(kvg_begin_frame());
        hits_scene(f);
        ok(kvg_end_frame());
    }
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_device_synchronize());
    newest_hits();
    for (kvg_size p = 0; p < probes_n; p++)
    {
        ok(kvg_get_hits(hits_probes[p].id, gh[p], KVG_MAX_HITS, &gn[p], &frame));
        TEST_ASSERT_TRUE_MESSAGE(frame > 0, "no GPU hits read back");
    }

    kvg_set_api(c.api);
    ok(kvg_begin_frame());
    hits_scene(0);
    ok(kvg_end_frame());
    newest_hits();
    for (kvg_size p = 0; p < probes_n; p++) ok(kvg_get_hits(hits_probes[p].id, ch[p], KVG_MAX_HITS, &cn[p], &frame));

    kvg_size total = 0;
    for (kvg_size p = 0; p < probes_n; p++)
    {
        char message[96];
        snprintf(message, sizeof(message), "probe %u: GPU %u hits, CPU %u", (unsigned)hits_probes[p].id, (unsigned)gn[p], (unsigned)cn[p]);
        TEST_ASSERT_EQUAL_UINT64_MESSAGE(cn[p], gn[p], message);
        for (kvg_size i = 0; i < cn[p]; i++)
        {
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(ch[p][i].id, gh[p][i].id, message);
            TEST_ASSERT_FLOAT_WITHIN_MESSAGE(1e-4f, ch[p][i].distance, gh[p][i].distance, message);
            // (their paints' colors: a ramp's half floats on the GPU)
            for (int k = 0; k < 4; k++) TEST_ASSERT_FLOAT_WITHIN_MESSAGE(2e-3f, ch[p][i].color.c[k], gh[p][i].color.c[k], message);
        }
        total += cn[p];
    }
    TEST_ASSERT_TRUE_MESSAGE(total >= 7u, "the scene's hits");
    // (the gradient's: 80.5 of 200 along it, red to blue)
    const kvg_hit * const gradient = &ch[sizeof(hits_probes) / sizeof(hits_probes[0]) - 1u][0];
    TEST_ASSERT_EQUAL_UINT32(16, gradient->id);
    TEST_ASSERT_FLOAT_WITHIN(4e-3f, 1.0f - 80.5f / 200.0f, gradient->color.c[0]);
    TEST_ASSERT_FLOAT_WITHIN(4e-3f, 80.5f / 200.0f, gradient->color.c[2]);
    kvg_set_api(KVG_NULL);
    free_api(&c);
    free_api(&g);
    koi_set_context(host);
}

// the GPU's: every frame with probes tested and read back in order, past
// its ring of tests in flight
void test_gpu_hits_every_frame_in_order(void)
{
    if (gpu == KVG_NULL) TEST_IGNORE_MESSAGE("no GPU");
    koi_set_context(gpu);
    test_api g = make_api(kvg_backend_koi);
    kvg_set_api(g.api);
    ok(kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    enum { FRAMES = 7 };
    for (kvg_u32 i = 0; i < FRAMES; i++)
    {
        ok(kvg_begin_frame());
        // each frame's probe its own, over rect 1 on even frames, 2 on odd
        const kvg_hit_probe probe = {
            .id = 300u + i, .point = { i % 2u == 0u ? 20.5f : 220.5f, 20.5f }, .userdata = (void *)(uintptr_t)(1000u + i),
        };
        ok(kvg_set_hit_probes(&probe, 1));
        fill_color(1, 0, 0, 1);
        hit_rect(1, 10, 10, 100, 100);
        hit_rect(2, 210, 10, 100, 100);
        ok(kvg_end_frame());
    }
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_device_synchronize());
    kvg_u64 f = 0, last = 0;
    kvg_u32 seen = 0;
    while (kvg_next_hits(&f) == kvg_ok && f != 0)
    {
        TEST_ASSERT_TRUE(f > last);
        last = f;
        kvg_hit_probe probes[KVG_MAX_HIT_PROBES];
        kvg_size probes_n = 0;
        ok(kvg_get_hit_probes(probes, KVG_MAX_HIT_PROBES, &probes_n));
        TEST_ASSERT_EQUAL_UINT64(1, probes_n);
        TEST_ASSERT_EQUAL_UINT64(1000u + (probes[0].id - 300u), (uintptr_t)probes[0].userdata);
        kvg_bool found = kvg_false;
        for (kvg_u32 i = 0; i < FRAMES; i++)
        {
            kvg_hit hits[KVG_MAX_HITS];
            kvg_size n = 0;
            kvg_u64 at = 0;
            ok(kvg_get_hits(300u + i, hits, KVG_MAX_HITS, &n, &at));
            if (at == 0) continue;
            found = kvg_true;
            TEST_ASSERT_EQUAL_UINT64(1, n);
            TEST_ASSERT_EQUAL_UINT32(i % 2u == 0u ? 1u : 2u, hits[0].id);
        }
        TEST_ASSERT_TRUE(found);
        seen++;
    }
    kvg_frame_stats stats;
    ok(kvg_get_frame_stats(&stats));
    TEST_ASSERT_EQUAL_UINT64(0, stats.dropped_hit_frames);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(FRAMES, seen, "a frame with probes not read back");
    kvg_set_api(KVG_NULL);
    free_api(&g);
    koi_set_context(host);
}

// gradients in each interpolation space, kind and extend
static void gradients_scene(const kvg_u32 frame)
{
    (void)frame;
    kvg_color_stop warm[] = {
        { 0.0f, { .c = { 0.9f, 0.1f, 0.1f, 1 } } }, { 0.4f, { .c = { 0.95f, 0.8f, 0.1f, 0.8f } } }, { 1.0f, { .c = { 0.1f, 0.2f, 0.9f, 1 } } },
    };
    const kvg_interpolation spaces[] = { kvg_interpolation_linear, kvg_interpolation_srgb, kvg_interpolation_oklab, kvg_interpolation_oklch };
    ok(kvg_set_stroke(&(kvg_stroke){ 0 }));
    ok(kvg_set_fill(kvg_fill_non_zero));
    for (int i = 0; i < 4; i++)
    {
        const kvg_stops stops = { .len = 3, .stops = warm, .interpolation = spaces[i], .hue = (kvg_hue_direction)i, .unpremultiplied = i == 2 };
        const float y = 16.0f + (float)i * 60.0f;
        ok(kvg_set_fill_linear_gradient(&(kvg_linear_gradient){ .line = { { 20, y }, { 492, y } }, .stops = stops }));
        ok(kvg_draw_rect(10, y - 20, 492, 40));
    }
    ok(kvg_set_fill_radial_gradient(&(kvg_radial_gradient){
        .start_center = { 130, 380 }, .end_center = { 130, 380 }, .end_radius = 110,
        .stops = { .len = 3, .stops = warm, .interpolation = kvg_interpolation_oklch, .hue = kvg_hue_longer },
    }));
    ok(kvg_draw_rect(10, 260, 240, 240));
    ok(kvg_set_fill_sweep_gradient(&(kvg_sweep_gradient){
        .center = { 380, 380 }, .start_angle = 0, .end_angle = 6.2831853f,
        .stops = { .len = 3, .stops = warm, .interpolation = kvg_interpolation_oklab, .primaries = kvg_primaries_display_p3 },
    }));
    ok(kvg_draw_rect(260, 260, 240, 240));
}

static void compare_with_gpu(void (* scene)(kvg_u32), kvg_u32 frames, double worst_allowed);

static void gradients_in(const kvg_gradient_format format)
{
    test_gradient_format = format;
    compare_with_gpu(gradients_scene, 1u, 0.02);
    test_gradient_format = kvg_gradient_format_half16;
}

// the GPU's encode (waited for) is the CPU's, dither and all
void test_gpu_encode_matches_cpu(void)
{
    if (gpu == KVG_NULL) TEST_IGNORE_MESSAGE("no GPU");
    koi_set_context(gpu);
    test_api g = make_api(kvg_backend_koi);
    test_api c = make_api(kvg_backend_cpu);
    const size_t n = 512u * 512u * 4u;
    kvg_u8 * const from_gpu = malloc(n);
    kvg_u8 * const from_cpu = malloc(n);
    TEST_ASSERT_NOT_NULL(from_gpu);
    TEST_ASSERT_NOT_NULL(from_cpu);

    kvg_set_api(g.api);
    ok(kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
    ok(kvg_begin_frame());
    gradients_scene(0);
    ok(kvg_end_frame());
    koi_texture * out = KVG_NULL;
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_create(
        koi_texture_desc(.format = KOI_FORMAT_RGBA8_UNORM, .width = 512, .height = 512, .usage = KOI_TEXTURE_USAGE_RENDER_TARGET | KOI_TEXTURE_USAGE_SAMPLED),
        &out
    ));
    ok(kvg_encode(&(kvg_texture){ .texture = out }, kvg_encoding_srgb));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(out, 0, 0, from_gpu, 0));
    koi_texture_destroy(out);

    kvg_set_api(c.api);
    ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
    ok(kvg_begin_frame());
    gradients_scene(0);
    ok(kvg_end_frame());
    const kvg_cpu_texture b8 = { .pixels = from_cpu, .format = kvg_pixel_format_rgba8, .width = 512, .height = 512, .layers = 1 };
    ok(kvg_encode(&(kvg_texture){ .cpu = &b8 }, kvg_encoding_srgb));

    size_t off = 0, worst_i = 0;
    int worst = 0;
    for (size_t i = 0; i < n; i++)
    {
        const int d = abs((int)from_gpu[i] - (int)from_cpu[i]);
        if (d > worst) { worst = d; worst_i = i; }
        if (d > 1) off++;
    }
    char message[128];
    snprintf(message, sizeof(message), "worst %d at (%u, %u), %u bytes off by more than 1", worst, (unsigned)((worst_i / 4u) % 512u), (unsigned)((worst_i / 4u) / 512u), (unsigned)off);
    TEST_ASSERT_TRUE_MESSAGE(worst <= 3 && off < n / 1000u, message);
    free(from_gpu);
    free(from_cpu);
    kvg_set_api(KVG_NULL);
    free_api(&c);
    free_api(&g);
    koi_set_context(host);
}

#ifdef KOI_METAL
#include <objc/message.h>
#include <objc/runtime.h>

static void * objc_call(void * const object, const char * const selector)
{
    return ((void * (*)(void *, SEL))objc_msgSend)(object, sel_registerName(selector));
}

// into the program's own command buffer (on koi's queue), committed by it:
// the same bytes as kvg_encode's
void test_gpu_encode_metal(void)
{
    if (gpu == KVG_NULL || koi_context_get_backend(gpu) != KOI_BACKEND_METAL) TEST_IGNORE_MESSAGE("no Metal");
    koi_set_context(gpu);
    test_api g = make_api(kvg_backend_koi);
    const size_t n = 512u * 512u * 4u;
    kvg_u8 * const generic = malloc(n);
    kvg_u8 * const native = malloc(n);
    TEST_ASSERT_NOT_NULL(generic);
    TEST_ASSERT_NOT_NULL(native);
    kvg_set_api(g.api);
    ok(kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
    ok(kvg_begin_frame());
    gradients_scene(0);
    ok(kvg_end_frame());
    koi_texture * a = KVG_NULL;
    koi_texture * b = KVG_NULL;
    const koi_texture_desc * const desc = koi_texture_desc(.format = KOI_FORMAT_RGBA8_UNORM, .width = 512, .height = 512, .usage = KOI_TEXTURE_USAGE_RENDER_TARGET | KOI_TEXTURE_USAGE_SAMPLED);
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_create(desc, &a));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_create(desc, &b));
    ok(kvg_encode(&(kvg_texture){ .texture = a }, kvg_encoding_srgb));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(a, 0, 0, generic, 0));

    void * const command_buffer = objc_call(koim_context_get_queue(gpu), "commandBuffer");
    TEST_ASSERT_NOT_NULL(command_buffer);
    ok(kvg_encode_metal(command_buffer, koi_texture_get_koim(b).texture, 0, kvg_encoding_srgb));
    objc_call(command_buffer, "commit");
    objc_call(command_buffer, "waitUntilCompleted");
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(b, 0, 0, native, 0));
    TEST_ASSERT_EQUAL_MEMORY(generic, native, n);

    koi_texture_destroy(a);
    koi_texture_destroy(b);
    free(generic);
    free(native);
    kvg_set_api(KVG_NULL);
    free_api(&g);
    koi_set_context(host);
}
#endif

#ifdef KOI_WEBGPU
// into the program's own command encoder on a WebGPU context, submitted by
// it: the same bytes as kvg_encode's
void test_gpu_encode_webgpu(void)
{
    const koi_backend order[] = { KOI_BACKEND_WEBGPU, KOI_BACKEND_NONE };
    koi_context * wgpu = KVG_NULL;
    if (getenv("KOI_BACKEND") != KVG_NULL || koi_init(order, &wgpu) != KOI_SUCCESS) TEST_IGNORE_MESSAGE("no WebGPU");
    koi_set_context(wgpu);
    test_api g = make_api(kvg_backend_koi);
    const size_t n = 512u * 512u * 4u;
    kvg_u8 * const generic = malloc(n);
    kvg_u8 * const native = malloc(n);
    TEST_ASSERT_NOT_NULL(generic);
    TEST_ASSERT_NOT_NULL(native);
    kvg_set_api(g.api);
    ok(kvg_set_overflow_policy(kvg_overflow_policy_rerun));
    ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
    ok(kvg_begin_frame());
    gradients_scene(0);
    ok(kvg_end_frame());
    koi_texture * a = KVG_NULL;
    koi_texture * b = KVG_NULL;
    const koi_texture_desc * const desc = koi_texture_desc(.format = KOI_FORMAT_RGBA8_UNORM, .width = 512, .height = 512, .usage = KOI_TEXTURE_USAGE_RENDER_TARGET | KOI_TEXTURE_USAGE_SAMPLED);
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_create(desc, &a));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_create(desc, &b));
    ok(kvg_encode(&(kvg_texture){ .texture = a }, kvg_encoding_srgb));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(a, 0, 0, generic, 0));

    WGPUDevice device = koiw_context_get_device(wgpu);
    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(device, KVG_NULL);
    TEST_ASSERT_NOT_NULL(encoder);
    ok(kvg_encode_webgpu(encoder, koi_texture_get_koiw(b).texture, 0, kvg_encoding_srgb));
    WGPUCommandBuffer commands = wgpuCommandEncoderFinish(encoder, KVG_NULL);
    WGPUQueue queue = wgpuDeviceGetQueue(device);
    wgpuQueueSubmit(queue, 1, &commands);
    wgpuCommandBufferRelease(commands);
    wgpuCommandEncoderRelease(encoder);
    wgpuQueueRelease(queue);
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(b, 0, 0, native, 0));
    TEST_ASSERT_EQUAL_MEMORY(generic, native, n);

    koi_texture_destroy(a);
    koi_texture_destroy(b);
    free(generic);
    free(native);
    kvg_set_api(KVG_NULL);
    free_api(&g);
    koi_context_destroy(wgpu);
    koi_set_context(host);
}
#endif

// a scene's frames drawn by the GPU and the CPU, the last's pixels compared
static kvg_bool compare_cpu_dashes;

static void compare_with_gpu(void (* const scene)(kvg_u32), const kvg_u32 frames, const double worst_allowed)
{
    if (gpu == KVG_NULL) TEST_IGNORE_MESSAGE("no GPU");
    koi_set_context(gpu);
    test_api g = make_api(kvg_backend_koi);
    // (dashes on the CPU for both, when it's the rest compared)
    g.api->device.force_cpu_dashes = compare_cpu_dashes;
    test_api c = make_api(kvg_backend_cpu);
    const kvg_color background = { .c = { 0, 0, 0, 0 } };
    for (kvg_u32 frame = 0; frame < frames; frame++)
    {
        kvg_set_api(g.api);
        ok(kvg_set_overflow_policy(kvg_overflow_policy_rerun));
        ok(kvg_clear(background));
        ok(kvg_begin_frame());
        scene(frame);
        ok(kvg_end_frame());
    }
    kvg_u16 * const half = malloc(512u * 512u * 4u * sizeof(kvg_u16));
    TEST_ASSERT_NOT_NULL(half);
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(kvg_get_target(), 0, 0, half, 0));
    for (kvg_u32 frame = 0; frame < frames; frame++)
    {
        kvg_set_api(c.api);
        ok(kvg_clear(background));
        ok(kvg_begin_frame());
        scene(frame);
        ok(kvg_end_frame());
    }
    const float * const px = cpu_pixels();
    double worst = 0.0, sum = 0.0;
    kvg_size off = 0, worst_i = 0;
    for (kvg_size i = 0; i < 512u * 512u * 4u; i++)
    {
        const double d = fabs((double)half_to_float(half[i]) - (double)px[i]);
        if (d > worst) { worst = d; worst_i = i; }
        sum += half_to_float(half[i]);
        if (d > 0.004) off++;
    }
    char message[160];
    snprintf(message, sizeof(message), "worst %.4f at (%u, %u), %u values off", worst, (unsigned)((worst_i / 4u) % 512u), (unsigned)((worst_i / 4u) / 512u), (unsigned)off);
    TEST_ASSERT_TRUE_MESSAGE(sum > 100.0, "the GPU drew nothing");
    TEST_ASSERT_TRUE_MESSAGE(worst <= worst_allowed, message);
    TEST_ASSERT_TRUE_MESSAGE(off < 512u * 512u * 4u / 2000u, message);
    free(half);
    kvg_set_api(KVG_NULL);
    free_api(&c);
    free_api(&g);
    koi_set_context(host);
}


/************** freeform gradients ****************/

static const kvg_freeform_point ff_points[] = {
    { { 60.5f, 60.5f }, { .c = { 1, 0, 0, 1 } } },
    { { 200.5f, 80.5f }, { .c = { 0, 0.8f, 0.2f, 1 } } },
    { { 120.5f, 200.5f }, { .c = { 0.1f, 0.2f, 1, 1 } } },
    { { 40.5f, 220.5f }, { .c = { 1, 0.9f, 0.1f, 0.6f } }, 16.0f },
};
// (a straight guide, and a curved one closed back to its start: their
// colors along them)
static const kvg_freeform_stop ff_line_colors[] = {
    { 0.0f, { .c = { 1, 1, 1, 1 } } }, { 0.4f, { .c = { 0.4f, 0, 0.6f, 1 } } }, { 1.0f, { .c = { 0, 0, 0, 1 } } },
};
static const kvg_freeform_stop ff_curve_colors[] = {
    { 0.0f, { .c = { 0, 0.9f, 0.9f, 1 } } }, { 0.33f, { .c = { 0.9f, 0, 0.8f, 1 } } },
    { 0.66f, { .c = { 0.9f, 0.5f, 0, 1 } } }, { 1.0f, { .c = { 0, 0.9f, 0.9f, 1 } } },
};

// (its guides drawn in the frame (or the scene) it's made in)
static kvg_freeform_gradient ff_gradient(const kvg_freeform_mode mode, const kvg_interpolation space, const kvg_bool lines)
{
    static kvg_freeform_path two[2];
    kvg_guide line = { 0 }, curve = { 0 };
    if (lines)
    {
        ok(kvg_begin_guide_path());
        ok(kvg_move_to(160.5f, 160.5f));
        ok(kvg_line_to(230.5f, 190.5f));
        ok(kvg_line_to(230.5f, 240.5f));
        ok(kvg_end_guide_path(&line));
        ok(kvg_begin_guide_path());
        ok(kvg_move_to(20.5f, 120.5f));
        ok(kvg_cubic_to(40.0f, 80.0f, 100.0f, 100.0f, 110.5f, 150.5f));
        ok(kvg_cubic_to(130.0f, 190.0f, 90.0f, 200.0f, 60.5f, 170.5f));
        ok(kvg_cubic_to(20.0f, 160.0f, 0.0f, 140.0f, 20.5f, 120.5f));
        ok(kvg_close());
        ok(kvg_end_guide_path(&curve));
    }
    two[0] = (kvg_freeform_path){ .guide = line, .colors = ff_line_colors, .colors_n = 3 };
    two[1] = (kvg_freeform_path){ .guide = curve, .colors = ff_curve_colors, .colors_n = 4 };
    return (kvg_freeform_gradient){
        .mode = mode, .interpolation = space,
        .points = ff_points, .points_n = 4,
        .paths = lines ? two : KVG_NULL, .paths_n = lines ? 2u : 0u,
    };
}

static kvg_scene * ff_recorded;

// both modes, three spaces, lines, a stroke, a scene's freeform drawn twice
static void freeform_scene(const kvg_u32 frame)
{
    (void)frame;
    ok(kvg_set_stroke(&(kvg_stroke){ 0 }));
    ok(kvg_set_fill(kvg_fill_non_zero));
    kvg_freeform_gradient g = ff_gradient(kvg_freeform_shepard, kvg_interpolation_linear, kvg_true);
    ok(kvg_set_fill_freeform_gradient(&g));
    ok(kvg_draw_rect(0, 0, 256, 256));
    kvg_transform right;
    kvg_transform_init_translate(&right, 256.0f, 0.0f);
    g = ff_gradient(kvg_freeform_smooth, kvg_interpolation_srgb, kvg_false);
    g.transform = &right;
    ok(kvg_set_fill_freeform_gradient(&g));
    ok(kvg_draw_rect(256, 0, 256, 256));
    kvg_transform down;
    kvg_transform_init_translate(&down, 0.0f, 256.0f);
    g = ff_gradient(kvg_freeform_smooth, kvg_interpolation_oklab, kvg_true);
    g.transform = &down;
    ok(kvg_set_fill_freeform_gradient(&g));
    ok(kvg_draw_rect(0, 256, 256, 256));
    // (a stroke's)
    ok(kvg_set_fill(kvg_fill_none));
    ok(kvg_set_stroke(&(kvg_stroke){ .width = 12.0f }));
    g = ff_gradient(kvg_freeform_shepard, kvg_interpolation_srgb, kvg_false);
    g.transform = &right;
    ok(kvg_set_stroke_freeform_gradient(&g));
    circle(384, 128, 80);
    // (many places, smooth: the GPU's float solve against the CPU's doubles)
    {
        static kvg_freeform_point many[48];
        kvg_u32 seed = 7u;
        for (int i = 0; i < 48; i++)
        {
            seed = seed * 1664525u + 1013904223u;
            const float x = 256.0f + (float)((seed >> 8) % 256u);
            seed = seed * 1664525u + 1013904223u;
            const float y = 256.0f + (float)((seed >> 8) % 128u);
            seed = seed * 1664525u + 1013904223u;
            many[i] = (kvg_freeform_point){ { x + 0.5f, y + 0.5f }, { .c = { (float)(seed >> 24) / 255.0f, (float)((seed >> 16) & 255u) / 255.0f, (float)((seed >> 8) & 255u) / 255.0f, 1 } } };
        }
        ok(kvg_set_stroke(&(kvg_stroke){ 0 }));
        ok(kvg_set_fill(kvg_fill_non_zero));
        ok(kvg_set_fill_freeform_gradient(&(kvg_freeform_gradient){ .mode = kvg_freeform_smooth, .interpolation = kvg_interpolation_oklab, .points = many, .points_n = 48 }));
        ok(kvg_draw_rect(256, 256, 256, 128));
    }
    // (recorded in a scene after another freeform, drawn twice: its record moved)
    if (ff_recorded != KVG_NULL) kvg_scene_deinit_alloc(ff_recorded, &mems_system_allocator);
    ok(kvg_begin_scene());
    ok(kvg_set_stroke(&(kvg_stroke){ 0 }));
    ok(kvg_set_fill(kvg_fill_non_zero));
    g = ff_gradient(kvg_freeform_smooth, kvg_interpolation_linear, kvg_true);
    ok(kvg_set_fill_freeform_gradient(&g));
    ok(kvg_draw_rect(0, 0, 256, 256));
    ok(kvg_end_scene_alloc(KVG_NULL, &mems_system_allocator, &ff_recorded));
    for (int i = 0; i < 2; i++)
    {
        ok(kvg_push_scope());
        ok(kvg_translate(256.0f + 128.0f * (float)i, 256.0f + 128.0f * (float)i));
        ok(kvg_scale(0.5f, 0.5f));
        ok(kvg_draw_scene(ff_recorded));
        ok(kvg_pop_scope());
    }
}

void test_cpu_freeform(void)
{
    // (three frames: the later ones' records the cache's, on both)
    compare_with_gpu(freeform_scene, 3u, 0.01);
    kvg_scene_deinit_alloc(ff_recorded, &mems_system_allocator);
    ff_recorded = KVG_NULL;
}

// guide paths: kept (their tags, points and the scope's transform), not
// drawn; handles one after another; an empty one none
void test_guide_paths(void)
{
    kvg_set_api(cpu_api.api);
    kvg_api * const api = cpu_api.api;
    ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
    ok(kvg_begin_frame());
    ok(kvg_push_scope());
    ok(kvg_translate(10.0f, 20.0f));
    kvg_guide a, b, empty;
    ok(kvg_begin_guide_path());
    ok(kvg_move_to(0, 0));
    ok(kvg_cubic_to(10, 0, 20, 10, 30, 30));
    ok(kvg_end_guide_path(&a));
    ok(kvg_pop_scope());
    ok(kvg_begin_guide_path());
    ok(kvg_move_to(5, 5));
    ok(kvg_line_to(50, 5));
    ok(kvg_line_to(50, 50));
    ok(kvg_end_guide_path(&b));
    ok(kvg_begin_guide_path());
    ok(kvg_end_guide_path(&empty));
    TEST_ASSERT_EQUAL_UINT32(0, a.index);
    TEST_ASSERT_EQUAL_UINT32(1, b.index);
    TEST_ASSERT_EQUAL_UINT32(0xffffffffu, empty.index);
    const kvg_encoder * const e = &api->encoder;
    TEST_ASSERT_EQUAL_UINT64(6, e->guides.len);
    const koi_u32_4 ra = *kvg__brush_data_get(&e->guides, 0), rb = *kvg__brush_data_get(&e->guides, 3);
    TEST_ASSERT_EQUAL_UINT32(0, ra.x);
    TEST_ASSERT_EQUAL_UINT32(ra.y, rb.x);
    TEST_ASSERT_EQUAL_UINT32(4, ra.w);
    TEST_ASSERT_EQUAL_UINT32(3, rb.w);
    TEST_ASSERT_EQUAL_UINT64((kvg_size)(ra.w + rb.w), e->guide_points.len);
    // (a's transform: the scope's translate)
    const koi_u32_4 t1 = *kvg__brush_data_get(&e->guides, 2);
    TEST_ASSERT_EQUAL_FLOAT(10.0f, koi_u32_as_f32(t1.x));
    TEST_ASSERT_EQUAL_FLOAT(20.0f, koi_u32_as_f32(t1.y));
    // (nothing drawn: no paths in the stream)
    TEST_ASSERT_EQUAL_UINT64(0, e->paths_n);
    ok(kvg_end_frame());
}

// the freeform cache: a frame's GPU work (curves, solves) stored, the next
// frame's loaded (its pixels the same), a scene's too; a cache too small:
// nothing stored, cleared at the frame's end
void test_cpu_freeform_cache(void)
{
    kvg_set_api(cpu_api.api);
    kvg_api * const api = cpu_api.api;
    float * const first = malloc(512u * 512u * 4u * sizeof(float));
    TEST_ASSERT_NOT_NULL(first);
    kvg_size loads[3], stores[3];
    for (int f = 0; f < 3; f++)
    {
        ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
        ok(kvg_begin_frame());
        freeform_scene(0);
        ok(kvg_end_frame());
        loads[f] = api->encoder.freeform_loads.len;
        stores[f] = api->encoder.freeform_stores.len;
        const float * const px = cpu_pixels();
        if (f == 0) memcpy(first, px, 512u * 512u * 4u * sizeof(float));
        else TEST_ASSERT_EQUAL_MEMORY(first, px, 512u * 512u * 4u * sizeof(float));
    }
    TEST_ASSERT_EQUAL_UINT64(0, loads[0]);
    TEST_ASSERT_TRUE(stores[0] >= 4u);
    // (the scene's freeform drawn twice: stored once, loaded twice)
    TEST_ASSERT_EQUAL_UINT64(stores[0] + 1u, loads[1]);
    TEST_ASSERT_EQUAL_UINT64(0, stores[1]);
    TEST_ASSERT_EQUAL_UINT64(loads[1], loads[2]);
    // (room for none: none stored, the cache cleared)
    const kvg_u32 room = api->freeform_cache.capacity;
    api->freeform_cache.n = 0u, api->freeform_cache.used = 0u;
    api->freeform_cache.capacity = 8u;
    ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
    ok(kvg_begin_frame());
    freeform_scene(0);
    ok(kvg_end_frame());
    TEST_ASSERT_EQUAL_UINT64(0, api->encoder.freeform_stores.len);
    TEST_ASSERT_EQUAL_UINT32(0, api->freeform_cache.n);
    TEST_ASSERT_EQUAL_MEMORY(first, cpu_pixels(), 512u * 512u * 4u * sizeof(float));
    api->freeform_cache.capacity = room;
    free(first);
    kvg_scene_deinit_alloc(ff_recorded, &mems_system_allocator);
    ff_recorded = KVG_NULL;
}

// a freeform's colors: each exact at its place (Shepard's and smooth), a
// line's along it, Shepard's even between two equidistant points; a hit's
// the same
void test_cpu_freeform_colors(void)
{
    kvg_set_api(cpu_api.api);
    const kvg_freeform_point two[] = {
        { { 20.5f, 20.5f }, { .c = { 1, 0, 0, 1 } } },
        { { 100.5f, 20.5f }, { .c = { 0, 0, 1, 1 } } },
    };
    // (a spread's: solid its color within it)
    const kvg_freeform_point spread[] = {
        { { 20.5f, 40.5f }, { .c = { 1, 0, 0, 1 } }, 10.0f },
        { { 100.5f, 40.5f }, { .c = { 0, 0, 1, 1 } } },
    };
    const kvg_freeform_stop red_green[] = { { 0.0f, { .c = { 1, 0, 0, 1 } } }, { 1.0f, { .c = { 0, 1, 0, 1 } } } };
    const kvg_freeform_stop red_blue[] = { { 0.0f, { .c = { 1, 0, 0, 1 } } }, { 1.0f, { .c = { 0, 0, 1, 1 } } } };
    const kvg_hit_probe probe = { .id = 1, .point = { 60.5f, 100.5f } };
    ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
    ok(kvg_set_hit_probes(&probe, 1));
    ok(kvg_begin_frame());
    ok(kvg_set_stroke(&(kvg_stroke){ 0 }));
    ok(kvg_set_fill(kvg_fill_non_zero));
    ok(kvg_set_fill_freeform_gradient(&(kvg_freeform_gradient){ .mode = kvg_freeform_shepard, .points = two, .points_n = 2 }));
    ok(kvg_draw_rect(0, 0, 128, 32));
    ok(kvg_set_fill_freeform_gradient(&(kvg_freeform_gradient){ .mode = kvg_freeform_shepard, .points = spread, .points_n = 2 }));
    ok(kvg_draw_rect(0, 32, 128, 32));
    // (a curve: its ends' colors at its ends)
    kvg_guide curve_guide, line_guide;
    ok(kvg_begin_guide_path());
    ok(kvg_move_to(140.5f, 20.5f));
    ok(kvg_cubic_to(160.0f, 60.0f, 200.0f, -20.0f, 220.5f, 20.5f));
    ok(kvg_end_guide_path(&curve_guide));
    ok(kvg_begin_guide_path());
    ok(kvg_move_to(20.5f, 100.5f));
    ok(kvg_line_to(100.5f, 100.5f));
    ok(kvg_end_guide_path(&line_guide));
    const kvg_freeform_path curve = { .guide = curve_guide, .colors = red_blue, .colors_n = 2 };
    const kvg_freeform_path line = { .guide = line_guide, .colors = red_green, .colors_n = 2 };
    ok(kvg_set_fill_freeform_gradient(&(kvg_freeform_gradient){ .mode = kvg_freeform_shepard, .paths = &curve, .paths_n = 1 }));
    ok(kvg_draw_rect(128, 0, 128, 64));
    ok(kvg_set_hit_id(1));
    ok(kvg_set_fill_freeform_gradient(&(kvg_freeform_gradient){ .mode = kvg_freeform_shepard, .paths = &line, .paths_n = 1 }));
    ok(kvg_draw_rect(0, 64, 128, 64));
    ok(kvg_set_hit_id(0));
    kvg_transform right;
    kvg_transform_init_translate(&right, 256.0f, 0.0f);
    ok(kvg_set_fill_freeform_gradient(&(kvg_freeform_gradient){ .transform = &right, .mode = kvg_freeform_smooth, .points = ff_points, .points_n = 3 }));
    ok(kvg_draw_rect(256, 0, 256, 256));
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();
    #define FF_PX(x, y, k) px[((kvg_size)(y) * 512u + (kvg_size)(x)) * 4u + (k)]
    // (at each point its color; half way, half each)
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 1.0f, FF_PX(20, 20, 0));
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 1.0f, FF_PX(100, 20, 2));
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.5f, FF_PX(60, 20, 0));
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.5f, FF_PX(60, 20, 2));
    // (8 from the spread point: within its 10, its color alone; past it, blended)
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.0f, FF_PX(28, 40, 0));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, FF_PX(28, 40, 2));
    TEST_ASSERT_TRUE(FF_PX(40, 40, 2) > 0.0f);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 1.0f, FF_PX(140, 20, 0));
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 1.0f, FF_PX(220, 20, 2));
    // (between, on neither end: both)
    TEST_ASSERT_TRUE(FF_PX(180, 20, 0) > 0.05f && FF_PX(180, 20, 2) > 0.05f);
    // (along the line: its colors between its ends')
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.5f, FF_PX(60, 100, 0));
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.5f, FF_PX(60, 100, 1));
    // (smooth: exact at its points, in its color range between)
    for (int i = 0; i < 3; i++)
    {
        const kvg_freeform_point p = ff_points[i];
        for (int k = 0; k < 4; k++) TEST_ASSERT_FLOAT_WITHIN(2e-3f, p.color.c[k], FF_PX((kvg_u32)p.at.x + 256u, (kvg_u32)p.at.y, k));
    }
    #undef FF_PX
    kvg_hit hits[KVG_MAX_HITS];
    kvg_size n = 0;
    kvg_u64 f = 0;
    while (kvg_next_hits(&f) == kvg_ok && f != 0) {}
    ok(kvg_get_hits(1, hits, KVG_MAX_HITS, &n, &f));
    TEST_ASSERT_EQUAL_UINT64(1, n);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.5f, hits[0].color.c[0]);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.5f, hits[0].color.c[1]);
}

// a guide past the guides' lines' first room (4096): grown, the frame run again
static void many_guide_lines_scene(const kvg_u32 frame)
{
    (void)frame;
    kvg_guide wave;
    ok(kvg_begin_guide_path());
    ok(kvg_move_to(16.5f, 256.5f));
    for (int i = 0; i < 160; i++)
    {
        const float x = 16.5f + 3.0f * (float)i;
        ok(kvg_cubic_to(x + 1.0f, 56.0f, x + 2.0f, 456.0f, x + 3.0f, 256.5f));
    }
    ok(kvg_end_guide_path(&wave));
    const kvg_freeform_stop colors[] = { { 0.0f, { .c = { 1, 0.2f, 0.1f, 1 } } }, { 1.0f, { .c = { 0.1f, 0.3f, 1, 1 } } } };
    const kvg_freeform_path path = { .guide = wave, .colors = colors, .colors_n = 2 };
    const kvg_freeform_point corner = { { 500.5f, 500.5f }, { .c = { 0.2f, 0.9f, 0.3f, 1 } } };
    ok(kvg_set_stroke(&(kvg_stroke){ 0 }));
    ok(kvg_set_fill(kvg_fill_non_zero));
    ok(kvg_set_fill_freeform_gradient(&(kvg_freeform_gradient){ .mode = kvg_freeform_shepard, .points = &corner, .points_n = 1, .paths = &path, .paths_n = 1 }));
    ok(kvg_draw_rect(0, 0, 512, 512));
}

void test_cpu_freeform_many_guide_lines(void) { compare_with_gpu(many_guide_lines_scene, 1u, 0.01); }

void test_cpu_targets(void) { compare_with_gpu(targets_scene, 1u, 0.02); }
void test_cpu_caches(void) { compare_with_gpu(cache_scene, 3u, 0.02); }
void test_cpu_text(void) { compare_with_gpu(text_scene, 1u, 0.05); }
void test_cpu_pixel_text(void) { compare_with_gpu(pixel_text_scene, 2u, 0.001); }
void test_cpu_image_pieces(void) { compare_with_gpu(pieces_scene, 1u, 0.005); }
void test_cpu_filters(void) { compare_with_gpu(filters_scene, 1u, 0.02); }
void test_cpu_filter_effects(void) { compare_with_gpu(effects_scene, 1u, 0.02); }
void test_cpu_textures(void) { compare_with_gpu(textures_scene, 1u, 0.02); }

/************** perspective ****************/

// row-major 4x4s: a = a b
static void mat4_mul(float a[16], const float b[16])
{
    float out[16];
    for (int r = 0; r < 4; r++)
    {
        for (int c = 0; c < 4; c++)
        {
            float v = 0.0f;
            for (int k = 0; k < 4; k++) v += a[r * 4 + k] * b[k * 4 + c];
            out[r * 4 + c] = v;
        }
    }
    memcpy(a, out, sizeof(out));
}

// A camera at the origin looking down -z (60 degrees, near 1, far 10000)
// seeing the plane: koivg's units (y down) about (cx, cy), scale world units
// each, turned by yaw about y and then pitch about x, d in front. Column-
// major, as kvg_projection_init takes it.
static void plane_matrix(float out[16], const float cx, const float cy, const float scale, const float yaw, const float pitch, const float d)
{
    const float f = 1.0f / tanf(0.5f * 1.0471976f);
    const float n = 1.0f, fa = 10000.0f;
    float m[16] = { f, 0, 0, 0,  0, f, 0, 0,  0, 0, (fa + n) / (n - fa), 2.0f * fa * n / (n - fa),  0, 0, -1, 0 };
    const float t[16] = { 1, 0, 0, 0,  0, 1, 0, 0,  0, 0, 1, -d,  0, 0, 0, 1 };
    const float rx[16] = { 1, 0, 0, 0,  0, cosf(pitch), -sinf(pitch), 0,  0, sinf(pitch), cosf(pitch), 0,  0, 0, 0, 1 };
    const float ry[16] = { cosf(yaw), 0, sinf(yaw), 0,  0, 1, 0, 0,  -sinf(yaw), 0, cosf(yaw), 0,  0, 0, 0, 1 };
    const float s[16] = { scale, 0, 0, -scale * cx,  0, -scale, 0, scale * cy,  0, 0, 1, 0,  0, 0, 0, 1 };
    mat4_mul(m, t);
    mat4_mul(m, rx);
    mat4_mul(m, ry);
    mat4_mul(m, s);
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) out[c * 4 + r] = m[r * 4 + c];
}

// a plane on the 512 x 512 target
static kvg_projection plane(const float yaw, const float pitch, const float d)
{
    // (at yaw and pitch 0, a unit is a pixel)
    const float scale = d / (256.0f * (1.0f / tanf(0.5f * 1.0471976f)));
    float m[16];
    plane_matrix(m, 256.0f, 256.0f, scale, yaw, pitch, d);
    kvg_projection p;
    kvg_projection_init(&p, m, 0.0f, 0.0f, 512.0f, 512.0f);
    return p;
}

// facing the camera, a unit is a pixel; turned, a point and back; behind the
// camera, nowhere
void test_projection_math(void)
{
    const kvg_projection flat = plane(0.0f, 0.0f, 800.0f);
    float x = 100.0f, y = 400.0f;
    TEST_ASSERT_TRUE(kvg_projection_apply(&flat, &x, &y));
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 100.0f, x);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 400.0f, y);

    const kvg_projection turned = plane(0.7f, -0.4f, 800.0f);
    x = 120.0f;
    y = 330.0f;
    TEST_ASSERT_TRUE(kvg_projection_apply(&turned, &x, &y));
    TEST_ASSERT_TRUE(fabsf(x - 120.0f) > 1.0f);
    TEST_ASSERT_TRUE(kvg_projection_unproject(&turned, &x, &y));
    TEST_ASSERT_FLOAT_WITHIN(1e-2f, 120.0f, x);
    TEST_ASSERT_FLOAT_WITHIN(1e-2f, 330.0f, y);

    // a floor: far down the plane (y up the screen runs away) is behind the
    // camera, and above the horizon nothing's on it
    const kvg_projection ground = plane(0.0f, -1.4f, 300.0f);
    x = 256.0f;
    y = 5000.0f;
    TEST_ASSERT_FALSE(kvg_projection_apply(&ground, &x, &y));
    x = 256.0f;
    y = 5.0f;
    TEST_ASSERT_FALSE(kvg_projection_unproject(&ground, &x, &y));
}

// whether (px, py) is inside the quad's edges by more than m (negative:
// outside by more than -m), its corners in order
static kvg_bool quad_inside(const float q[4][2], const float px, const float py, const float m)
{
    float area = 0.0f;
    for (int i = 0; i < 4; i++) area += q[i][0] * q[(i + 1) % 4][1] - q[(i + 1) % 4][0] * q[i][1];
    const float sign = area > 0.0f ? 1.0f : -1.0f;
    float least = INFINITY;
    for (int i = 0; i < 4; i++)
    {
        const float ex = q[(i + 1) % 4][0] - q[i][0], ey = q[(i + 1) % 4][1] - q[i][1];
        const float d = sign * (ex * (py - q[i][1]) - ey * (px - q[i][0])) / sqrtf(ex * ex + ey * ey);
        least = fminf(least, d);
    }
    return m >= 0.0f ? least > m : least < m;
}

// a rect on a turned plane (a rect record in perspective): covered inside its corners' quad,
// clear outside it; nothing projected in a frame without a projection
void test_cpu_perspective_rect(void)
{
    kvg_set_api(cpu_api.api);
    ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
    ok(kvg_begin_frame());
    fill_color(1, 0, 0, 1);
    ok(kvg_draw_rect(10, 10, 20, 20));
    TEST_ASSERT_NULL(cpu_api.api->encoder.projected);
    TEST_ASSERT_FALSE(kvg_get_projection(KVG_NULL));
    const kvg_projection p = plane(0.6f, 0.25f, 700.0f);
    ok(kvg_push_scope());
    ok(kvg_set_projection(&p));
    kvg_projection got;
    TEST_ASSERT_TRUE(kvg_get_projection(&got));
    TEST_ASSERT_EQUAL_MEMORY(&p, &got, sizeof(p));
    ok(kvg_draw_rect(100, 150, 300, 200));
    // (a rect record in perspective, not a path)
    const kvg__coverage_tag tag = *kvg__coverage_tags_get_last(&cpu_api.api->encoder.coverage_tags);
    TEST_ASSERT_EQUAL_UINT32(kvg__coverage_tag_rectangle, tag & kvg__coverage_tag_kind_mask);
    ok(kvg_pop_scope());
    TEST_ASSERT_FALSE(kvg_get_projection(KVG_NULL));
    ok(kvg_end_frame());

    float q[4][2] = { { 100, 150 }, { 400, 150 }, { 400, 350 }, { 100, 350 } };
    for (int i = 0; i < 4; i++) TEST_ASSERT_TRUE(kvg_projection_apply(&p, &q[i][0], &q[i][1]));
    const float * const px = cpu_pixels();
    kvg_u32 inside = 0, outside = 0;
    for (kvg_u32 y = 40u; y < 512u; y++)
    {
        for (kvg_u32 x = 40u; x < 512u; x++)
        {
            const float cx = (float)x + 0.5f, cy = (float)y + 0.5f;
            const float * const c = pixel_at(px, x, y);
            char message[96];
            snprintf(message, sizeof(message), "(%u, %u): %.3f %.3f", x, y, c[0], c[3]);
            if (quad_inside(q, cx, cy, 1.0f))
            {
                TEST_ASSERT_FLOAT_WITHIN_MESSAGE(2e-3f, 1.0f, c[3], message);
                inside++;
            }
            else if (quad_inside(q, cx, cy, -1.0f))
            {
                TEST_ASSERT_FLOAT_WITHIN_MESSAGE(2e-3f, 0.0f, c[3], message);
                outside++;
            }
        }
    }
    TEST_ASSERT_TRUE(inside > 20000u && outside > 20000u);
}

// a floor running past the camera: drawn up to the horizon, nothing past
// it (what's behind the camera moved onto the near line, not wrapped round)
void test_cpu_perspective_floor(void)
{
    kvg_set_api(cpu_api.api);
    ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
    ok(kvg_begin_frame());
    const kvg_projection p = plane(0.3f, -1.35f, 150.0f);
    ok(kvg_set_projection(&p));
    fill_color(0, 1, 0, 1);
    ok(kvg_draw_rect(-20000, -20000, 40000, 40000));
    ok(kvg_set_projection(KVG_NULL));
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();
    kvg_u32 on = 0, above = 0;
    for (kvg_u32 y = 0; y < 512u; y += 3u)
    {
        for (kvg_u32 x = 0; x < 512u; x += 3u)
        {
            // the plane at the pixel and two pixels up and down
            // (on: the rect's at the pixel and 3 pixels each way; off: past
            // the horizon there, nothing of the plane)
            static const float around[5][2] = { { 0, 0 }, { -3, 0 }, { 3, 0 }, { 0, -3 }, { 0, 3 } };
            kvg_bool on_all = kvg_true, past_all = kvg_true;
            for (int k = 0; k < 5; k++)
            {
                float hx = (float)x + 0.5f + around[k][0], hy = (float)y + 0.5f + around[k][1];
                const kvg_bool past = !kvg_projection_unproject(&p, &hx, &hy);
                on_all = on_all && !past && fabsf(hx) < 20000.0f && fabsf(hy) < 20000.0f;
                past_all = past_all && past;
            }
            const float * const c = pixel_at(px, x, y);
            char message[96];
            snprintf(message, sizeof(message), "(%u, %u): %.3f", x, y, c[3]);
            if (on_all)
            {
                TEST_ASSERT_FLOAT_WITHIN_MESSAGE(2e-3f, 1.0f, c[3], message);
                on++;
            }
            else if (past_all)
            {
                TEST_ASSERT_FLOAT_WITHIN_MESSAGE(2e-3f, 0.0f, c[3], message);
                above++;
            }
        }
    }
    TEST_ASSERT_TRUE(on > 1000u && above > 1000u);
}

// a gradient on a turned plane: each pixel the color the plane has where it
// lands (the same gradient drawn flat, there)
void test_cpu_perspective_gradient(void)
{
    static kvg_color_stop stops[2] = { { 0.0f, { .c = { 1, 0, 0, 1 } } }, { 1.0f, { .c = { 0, 0, 1, 1 } } } };
    const kvg_linear_gradient g = { .line = { { 100, 0 }, { 400, 0 } }, .stops = { .len = 2, .stops = stops } };
    kvg_set_api(cpu_api.api);
    ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
    ok(kvg_begin_frame());
    ok(kvg_set_stroke(&(kvg_stroke){ 0 }));
    ok(kvg_set_fill(kvg_fill_non_zero));
    ok(kvg_set_fill_linear_gradient(&g));
    ok(kvg_draw_rect(0, 0, 512, 512));
    ok(kvg_end_frame());
    float * const flat = malloc(512u * 512u * 4u * sizeof(float));
    TEST_ASSERT_NOT_NULL(flat);
    memcpy(flat, cpu_pixels(), 512u * 512u * 4u * sizeof(float));

    const kvg_projection p = plane(-0.7f, 0.3f, 600.0f);
    ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
    ok(kvg_begin_frame());
    ok(kvg_set_projection(&p));
    ok(kvg_set_stroke(&(kvg_stroke){ 0 }));
    ok(kvg_set_fill(kvg_fill_non_zero));
    ok(kvg_set_fill_linear_gradient(&g));
    ok(kvg_draw_rect(60, 60, 392, 392));
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();
    kvg_u32 checked = 0;
    for (kvg_u32 y = 0; y < 512u; y += 7u)
    {
        for (kvg_u32 x = 0; x < 512u; x += 7u)
        {
            float qx = (float)x + 0.5f, qy = (float)y + 0.5f;
            if (!kvg_projection_unproject(&p, &qx, &qy)) continue;
            if (!(qx > 64.0f && qx < 448.0f && qy > 64.0f && qy < 448.0f)) continue;
            const float * const c = pixel_at(px, x, y);
            const float * const e = pixel_at(flat, (kvg_u32)qx, (kvg_u32)qy);
            char message[128];
            snprintf(message, sizeof(message), "(%u, %u) at (%.1f, %.1f): %.3f %.3f, flat %.3f %.3f", x, y, qx, qy, c[0], c[2], e[0], e[2]);
            // (within a flat pixel's step: 1/300 of the ramp)
            TEST_ASSERT_FLOAT_WITHIN_MESSAGE(0.01f, e[0], c[0], message);
            TEST_ASSERT_FLOAT_WITHIN_MESSAGE(0.01f, e[2], c[2], message);
            TEST_ASSERT_FLOAT_WITHIN_MESSAGE(2e-3f, 1.0f, c[3], message);
            checked++;
        }
    }
    free(flat);
    TEST_ASSERT_TRUE(checked > 500u);
}

// most of what's drawn, on two turned planes: fills, strokes (round joins,
// caps), gradients, a rect clip and a path clip, a layer with a mix (coarse),
// a blur, an image, a scene and a tilted child
static void perspective_scene(const kvg_u32 frame)
{
    (void)frame;
    static kvg_color_stop stops[3] = {
        { 0.0f, { .c = { 0.9f, 0.1f, 0.1f, 1 } } }, { 0.5f, { .c = { 0.95f, 0.8f, 0.1f, 0.7f } } }, { 1.0f, { .c = { 0.1f, 0.2f, 0.9f, 1 } } },
    };
    const kvg_projection p = plane(0.55f, 0.2f, 650.0f);
    ok(kvg_push_scope());
    ok(kvg_set_projection(&p));
    fill_color(0.95f, 0.95f, 0.9f, 1);
    ok(kvg_draw_rect(40, 40, 432, 432));
    fill_color(0.9f, 0.2f, 0.1f, 1);
    circle(140, 140, 60);
    ok(kvg_set_fill_linear_gradient(&(kvg_linear_gradient){ .line = { { 220, 0 }, { 440, 0 } }, .stops = { .len = 3, .stops = stops } }));
    ok(kvg_draw_rect(220, 80, 220, 120));
    ok(kvg_set_fill_radial_gradient(&(kvg_radial_gradient){
        .start_center = { 330, 330 }, .end_center = { 330, 330 }, .end_radius = 90, .stops = { .len = 3, .stops = stops },
    }));
    circle(330, 330, 90);
    ok(kvg_set_fill(kvg_fill_none));
    ok(kvg_set_stroke(&(kvg_stroke){ .width = 10.0f, .join = kvg_join_round, .start_cap = kvg_cap_round, .end_cap = kvg_cap_round }));
    stroke_color(0.1f, 0.6f, 0.3f, 1);
    ok(kvg_begin_path());
    ok(kvg_move_to(70, 420));
    ok(kvg_line_to(150, 260));
    ok(kvg_cubic_to(200, 200, 260, 460, 300, 420));
    ok(kvg_end_path());
    // a rect clip (a path under a projection) around a blurred shadow
    ok(kvg_clip_rect(60, 230, 160, 160));
    fill_color(0, 0, 0, 0.6f);
    ok(kvg_draw_blur(&(kvg_blur){ .rect = { { 90, 260 }, { 180, 340 } }, .radii = { 12, 12, 12, 12 }, .stddev = 8.0f }));
    ok(kvg_pop_clip());
    // a layer with a mix: drawn coarse
    ok(kvg_push_layer());
    ok(kvg_set_layer_mix(kvg_mix_multiply));
    ok(kvg_set_fill_linear_gradient(&(kvg_linear_gradient){ .line = { { 0, 300 }, { 0, 460 } }, .stops = { .len = 3, .stops = stops } }));
    circle(240, 380, 70);
    ok(kvg_pop_layer());
    ok(kvg_pop_scope());

    // a child turned on its own plane, steeper
    const kvg_projection child = plane(-0.9f, -0.5f, 500.0f);
    ok(kvg_push_scope());
    ok(kvg_set_projection(&child));
    ok(kvg_translate(300, 40));
    ok(kvg_rotate(0.2f));
    fill_color(0.2f, 0.3f, 0.9f, 0.8f);
    ok(kvg_draw_rect(0, 0, 150, 90));
    ok(kvg_pop_scope());
}

void test_cpu_perspective_matches_gpu(void) { compare_with_gpu(perspective_scene, 1u, 0.03); }

// panels as fast-path's UI draws them: a background, panels with headers,
// nested rect clips around rows; under a projection when facing is set
static const kvg_projection * facing;
static scripz_text * panels_text;
static int panels_n = 6, panels_columns = 3;
static float panels_step = 168.0f;
static void panels_scene(const kvg_u32 frame)
{
    (void)frame;
    if (panels_text == KVG_NULL)
    {
        kvg_size len;
        void * const ttf = read_asset("fonts/IBM_Plex_Mono/IBMPlexMono-Regular.ttf", &len);
        if (kvg_set_default_font_family("IBM Plex Mono") != kvg_ok)
        {
            kvg_get_api()->last_error = kvg_ok;
            ok(kvg_add_font(ttf, len));
            ok(kvg_set_default_font_family("IBM Plex Mono"));
        }
        scripz_size required = 0;
        TEST_ASSERT_EQUAL(scripz_alloc, scripz_text_init(&panels_text, 4096, 0, KVG_NULL, &required));
        void * const buffer = malloc(required);
        TEST_ASSERT_EQUAL(scripz_ok, scripz_text_init(&panels_text, 4096, required, buffer, &required));
        scripz_api * const sz = kvg_get_text_builder();
        TEST_ASSERT_EQUAL(scripz_ok, scripz_begin(sz, panels_text));
        TEST_ASSERT_EQUAL(scripz_ok, scripz_set_size(sz, 11.0f));
        TEST_ASSERT_EQUAL(scripz_ok, scripz_write(sz, "Weekly report 42"));
        TEST_ASSERT_EQUAL(scripz_ok, scripz_end(sz));
        free(ttf);
    }
    else if (kvg_set_default_font_family("IBM Plex Mono") != kvg_ok)
    {
        kvg_size len;
        void * const ttf = read_asset("fonts/IBM_Plex_Mono/IBMPlexMono-Regular.ttf", &len);
        kvg_get_api()->last_error = kvg_ok;
        ok(kvg_add_font(ttf, len));
        ok(kvg_set_default_font_family("IBM Plex Mono"));
        free(ttf);
    }
    if (facing != KVG_NULL) ok(kvg_set_projection(facing));
    fill_color(0.93f, 0.94f, 0.96f, 1);
    ok(kvg_draw_rect(0, 0, 512, 512));
    for (int p = 0; p < panels_n; p++)
    {
        const float x = 12.0f + (float)(p % panels_columns) * panels_step, y = 12.0f + (float)(p / panels_columns) * panels_step;
        ok(kvg_set_fill_color((kvg_color){ .c = { 1, 1, 1, 1 } }));
        ok(kvg_draw_rect(x, y, 150, 180));
        ok(kvg_set_fill_color((kvg_color){ .c = { 0.25f, 0.45f, 0.85f, 1 } }));
        ok(kvg_draw_rect(x, y, 150, 24));
        ok(kvg_clip_rect(x, y + 24, 150, 156));
        for (int r = 0; r < 10; r++)
        {
            const float ry = y + 24 + (float)r * 16 - 5.0f;
            ok(kvg_set_fill_color((kvg_color){ .c = { 0.9f, 0.5f, 0.2f, 1 } }));
            ok(kvg_draw_rect(x + 4, ry + 3, 10, 10));
        }
        ok(kvg_clip_rect(x + 20, y + 24, 122, 156));
        for (int r = 0; r < 10; r++)
        {
            ok(kvg_set_fill_color((kvg_color){ .c = { 0.2f, 0.22f, 0.25f, 1 } }));
            ok(kvg_draw_rect(x + 20, y + 24 + (float)r * 16, 40.0f + (float)(r * 9), 4));
            ok(kvg_draw_text(panels_text, x + 20, y + 28 + (float)r * 16, kvg_anchor_top_left, scripz_align_margin_left));
        }
        ok(kvg_pop_clip());
        ok(kvg_pop_clip());
        ok(kvg_set_fill_color((kvg_color){ .c = { 0.95f, 0.3f, 0.4f, 1 } }));
        ok(kvg_draw_rect(x + 116, y + 146, 26, 26));
    }
    if (facing != KVG_NULL) ok(kvg_set_projection(KVG_NULL));
}

// facing the camera a unit a pixel, a projection draws what's drawn without
// one: on the CPU, and on the GPU
void test_perspective_facing_matches_flat(void)
{
    const kvg_projection p = plane(0.0f, 0.0f, 800.0f);
    float * const flat = malloc(512u * 512u * 4u * sizeof(float));
    TEST_ASSERT_NOT_NULL(flat);
    kvg_set_api(cpu_api.api);
    facing = KVG_NULL;
    ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
    ok(kvg_begin_frame());
    panels_scene(0);
    ok(kvg_end_frame());
    memcpy(flat, cpu_pixels(), 512u * 512u * 4u * sizeof(float));
    facing = &p;
    ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
    ok(kvg_begin_frame());
    panels_scene(0);
    ok(kvg_end_frame());
    const float * const px = cpu_pixels();
    kvg_size off = 0, worst_i = 0;
    float worst = 0.0f;
    for (kvg_size i = 0; i < 512u * 512u * 4u; i++)
    {
        const float d = fabsf(px[i] - flat[i]);
        if (d > worst) { worst = d; worst_i = i; }
        if (d > 0.02f) off++;
    }
    free(flat);
    char message[128];
    snprintf(message, sizeof(message), "worst %.3f at (%u, %u), %u off", worst, (unsigned)((worst_i / 4u) % 512u), (unsigned)((worst_i / 4u) / 512u), (unsigned)off);
    // (text: masks flat, winds in perspective)
    TEST_ASSERT_TRUE_MESSAGE(off < 6000u, message);
    // and the GPU the CPU's, and with more panels (more clips, overlapping)
    compare_with_gpu(panels_scene, 1u, 0.03);
    panels_n = 20;
    panels_columns = 5;
    panels_step = 100.0f;
    compare_with_gpu(panels_scene, 1u, 0.03);
    panels_n = 6;
    panels_columns = 3;
    panels_step = 168.0f;
    facing = KVG_NULL;
}


// (the same dashes both ways: koi's backend dashes on the GPU, its lengths
// exact rather than a polyline's; GPU dashes are draw_tests')
void test_cpu_dashes(void)
{
    compare_cpu_dashes = kvg_true;
    compare_with_gpu(dashes_scene, 1u, 0.02);
    compare_cpu_dashes = kvg_false;
}
void test_cpu_backdrops(void) { compare_with_gpu(backdrops_scene, 1u, 0.02); }
void test_cpu_fast_clips(void) { compare_with_gpu(fast_clips_scene, 1u, 0.02); }
void test_cpu_gradients_half16(void) { gradients_in(kvg_gradient_format_half16); }
void test_cpu_gradients_unorm_srgb(void) { gradients_in(kvg_gradient_format_unorm_srgb); }
void test_cpu_mask_clips(void) { compare_with_gpu(mask_clips_scene, 1u, 0.02); }

/************** scenes ****************/

static kvg_color_stop scene_stops[] = {
    { 0.0f, { .c = { 0.9f, 0.1f, 0.1f, 1 } } }, { 0.5f, { .c = { 0.95f, 0.8f, 0.1f, 0.7f } } }, { 1.0f, { .c = { 0.1f, 0.2f, 0.9f, 1 } } },
};

// what the scenes hold: fills, a stroke, gradients, a rect, a rect clip, a
// path clip, a layer with opacity and a mix, a mix draw; in about 230 x 240
static void scene_content(void)
{
    fill_color(0.9f, 0.2f, 0.1f, 1);
    circle(60, 60, 40);
    ok(kvg_set_fill_linear_gradient(&(kvg_linear_gradient){ .line = { { 0, 0 }, { 120, 0 } }, .stops = { .len = 3, .stops = scene_stops } }));
    ok(kvg_draw_rect(0, 110, 120, 50));
    ok(kvg_set_fill_radial_gradient(&(kvg_radial_gradient){
        .start_center = { 170, 60 }, .end_center = { 170, 60 }, .end_radius = 50,
        .stops = { .len = 3, .stops = scene_stops, .interpolation = kvg_interpolation_oklab },
    }));
    ok(kvg_draw_rect(120, 10, 100, 100));

    ok(kvg_set_fill(kvg_fill_none));
    ok(kvg_set_stroke(&(kvg_stroke){ .width = 6.0f, .join = kvg_join_round }));
    stroke_color(0.1f, 0.8f, 0.3f, 1);
    ok(kvg_begin_path());
    ok(kvg_move_to(130, 120));
    ok(kvg_quad_to(180, 100, 220, 170));
    ok(kvg_line_to(140, 160));
    ok(kvg_end_path());

    ok(kvg_clip_rect(10, 170, 100, 60));
    fill_color(0.2f, 0.3f, 0.9f, 1);
    circle(60, 200, 50);
    ok(kvg_pop_clip());

    ok(kvg_push_layer());
    ok(kvg_set_layer_opacity(0.6f));
    ok(kvg_set_layer_blend(kvg_mix_multiply, kvg_compose_src_over));
    fill_color(0.9f, 0.9f, 0.1f, 1);
    circle(150, 200, 45);
    ok(kvg_pop_layer());

    ok(kvg_begin_clip());
    circle_commands(200, 220, 30);
    ok(kvg_end_clip());
    ok(kvg_set_fill_sweep_gradient(&(kvg_sweep_gradient){ .center = { 200, 220 }, .end_angle = 6.2831853f, .stops = { .len = 3, .stops = scene_stops } }));
    ok(kvg_draw_rect(160, 180, 80, 80));
    ok(kvg_pop_clip());

    ok(kvg_push_scope());
    ok(kvg_set_object_mix(kvg_mix_screen));
    fill_color(0.3f, 0.1f, 0.6f, 1);
    circle(100, 100, 25);
    ok(kvg_pop_scope());
}

// where the content goes: as is, moved, turned and scaled, skewed (each
// inside a quarter of the target)
static void scene_place(const int i)
{
    switch (i)
    {
        case 0: break;
        case 1: ok(kvg_translate(260.5f, 3.25f)); break;
        case 2:
            ok(kvg_translate(120, 270));
            ok(kvg_rotate(0.4f));
            ok(kvg_scale(0.8f, 0.9f));
            break;
        default: ok(kvg_mul_transform(&(kvg_transform){ { 0.9f, 0.15f, -0.3f, 0.85f, 330, 280 } })); break;
    }
}

static void scene_direct(const kvg_u32 frame)
{
    (void)frame;
    fill_color(0.95f, 0.95f, 0.9f, 1);
    ok(kvg_draw_rect(0, 0, 512, 512));
    for (int i = 0; i < 4; i++)
    {
        ok(kvg_push_scope());
        scene_place(i);
        scene_content();
        ok(kvg_pop_scope());
    }
}

static kvg_scene * recorded;

static void scene_record(void)
{
    if (recorded != KVG_NULL) kvg_scene_deinit_alloc(recorded, &mems_system_allocator);
    recorded = KVG_NULL;
    ok(kvg_begin_scene());
    scene_content();
    ok(kvg_end_scene_alloc(KVG_NULL, &mems_system_allocator, &recorded));
}

static void scene_appended(const kvg_u32 frame)
{
    // recorded in the first frame, drawn in each (its gradients expanded again)
    if (frame == 0u) scene_record();
    fill_color(0.95f, 0.95f, 0.9f, 1);
    ok(kvg_draw_rect(0, 0, 512, 512));
    for (int i = 0; i < 4; i++)
    {
        ok(kvg_push_scope());
        scene_place(i);
        ok(kvg_draw_scene(recorded));
        ok(kvg_pop_scope());
    }
}

static float * render_cpu(void (* const draw)(kvg_u32), const kvg_u32 frames)
{
    kvg_set_api(cpu_api.api);
    for (kvg_u32 f = 0; f < frames; f++)
    {
        ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 1 } }));
        ok(kvg_begin_frame());
        draw(f);
        ok(kvg_end_frame());
    }
    float * const copy = malloc(512u * 512u * 4u * sizeof(float));
    TEST_ASSERT_NOT_NULL(copy);
    memcpy(copy, cpu_pixels(), 512u * 512u * 4u * sizeof(float));
    return copy;
}

static void assert_same_pixels(const float * const a, const float * const b, const float tolerance)
{
    float worst = 0.0f;
    kvg_size worst_i = 0, differ = 0;
    for (kvg_size i = 0; i < 512u * 512u * 4u; i++)
    {
        const float d = fabsf(a[i] - b[i]);
        if (d > tolerance) differ++;
        if (d > worst) { worst = d; worst_i = i; }
    }
    char message[96];
    snprintf(message, sizeof(message), "worst %f at (%zu, %zu), %zu over", worst, (worst_i / 4u) % 512u, (worst_i / 4u) / 512u, differ);
    TEST_ASSERT_EQUAL_MESSAGE(0u, differ, message);
}

// Rects drawn directly on axis use analytic coverage, a scene's are paths
// (it's appended at any transform): their edge pixels round a little apart.
#define SCENE_TOLERANCE 0.004f

// a scene drawn at four transforms is its content drawn there
void test_cpu_scene_matches_direct(void)
{
    float * const direct = render_cpu(scene_direct, 1u);
    float * const appended = render_cpu(scene_appended, 2u);
    assert_same_pixels(direct, appended, SCENE_TOLERANCE);
    // something was drawn: not the background everywhere
    TEST_ASSERT_TRUE(direct[(60u * 512u + 60u) * 4u + 1u] < 0.5f);
    free(direct);
    free(appended);
}

// a scene's block moves: copied elsewhere, it draws the same
void test_cpu_scene_relocates(void)
{
    float * const before = render_cpu(scene_appended, 1u);
    const kvg_size size = kvg_scene_size(recorded);
    TEST_ASSERT_GREATER_THAN(sizeof(void *), size);
    kvg_scene * const moved = (kvg_scene *)mems_allocator_alloc(&mems_system_allocator, 16u, size);
    memcpy(moved, recorded, size);
    memset(recorded, 0xAB, size);
    kvg_scene_deinit_alloc(recorded, &mems_system_allocator);
    recorded = moved;
    // drawn by hand (scene_appended's frame 0 records again, freeing it)
    kvg_set_api(cpu_api.api);
    ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 1 } }));
    ok(kvg_begin_frame());
    fill_color(0.95f, 0.95f, 0.9f, 1);
    ok(kvg_draw_rect(0, 0, 512, 512));
    for (int i = 0; i < 4; i++)
    {
        ok(kvg_push_scope());
        scene_place(i);
        ok(kvg_draw_scene(moved));
        ok(kvg_pop_scope());
    }
    ok(kvg_end_frame());
    assert_same_pixels(before, cpu_pixels(), 0.0f);
    free(before);
}

static kvg_scene * nested_base;

// scenes in scenes: content as two scenes (the second after the first in one
// block), and that drawn into a third with draw_scene
static void scene_nested(const kvg_u32 frame)
{
    (void)frame;
    kvg_scene * first = KVG_NULL;
    kvg_scene * both = KVG_NULL;
    kvg_scene * outer = KVG_NULL;
    ok(kvg_begin_scene());
    fill_color(0.95f, 0.95f, 0.9f, 1);
    ok(kvg_draw_rect(0, 0, 512, 512));
    ok(kvg_end_scene_alloc(KVG_NULL, &mems_system_allocator, &first));
    ok(kvg_begin_scene());
    scene_content();
    ok(kvg_end_scene_alloc(first, &mems_system_allocator, &both));
    ok(kvg_begin_scene());
    ok(kvg_draw_scene(both));
    ok(kvg_end_scene_alloc(KVG_NULL, &mems_system_allocator, &outer));
    // the background once, then the content at each place
    ok(kvg_draw_scene(first));
    for (int i = 0; i < 4; i++)
    {
        ok(kvg_push_scope());
        scene_place(i);
        ok(kvg_begin_scene());
        scene_content();
        kvg_scene * one = KVG_NULL;
        ok(kvg_end_scene_alloc(KVG_NULL, &mems_system_allocator, &one));
        ok(kvg_draw_scene(one));
        kvg_scene_deinit_alloc(one, &mems_system_allocator);
        ok(kvg_pop_scope());
    }
    nested_base = outer;
    kvg_scene_deinit_alloc(first, &mems_system_allocator);
    kvg_scene_deinit_alloc(both, &mems_system_allocator);
}

static void scene_nested_outer(const kvg_u32 frame)
{
    (void)frame;
    // the outer scene: background + content at the origin; the rest placed
    ok(kvg_draw_scene(nested_base));
    for (int i = 1; i < 4; i++)
    {
        ok(kvg_push_scope());
        scene_place(i);
        scene_content();
        ok(kvg_pop_scope());
    }
}

void test_cpu_scenes_nest(void)
{
    float * const direct = render_cpu(scene_direct, 1u);
    float * const nested = render_cpu(scene_nested, 1u);
    assert_same_pixels(direct, nested, SCENE_TOLERANCE);
    float * const outer = render_cpu(scene_nested_outer, 1u);
    assert_same_pixels(direct, outer, SCENE_TOLERANCE);
    kvg_scene_deinit_alloc(nested_base, &mems_system_allocator);
    nested_base = KVG_NULL;
    free(direct);
    free(nested);
    free(outer);
}

static void scene_faded(const kvg_u32 frame)
{
    if (frame == 0u) scene_record();
    ok(kvg_push_scope());
    ok(kvg_translate(100, 100));
    ok(kvg_set_object_opacity(0.5f));
    ok(kvg_draw_scene(recorded));
    ok(kvg_pop_scope());
}

static void layer_faded(const kvg_u32 frame)
{
    (void)frame;
    ok(kvg_push_scope());
    ok(kvg_translate(100, 100));
    ok(kvg_push_layer());
    ok(kvg_set_layer_opacity(0.5f));
    scene_content();
    ok(kvg_pop_layer());
    ok(kvg_pop_scope());
}

// a scene's opacity is its whole content's, as a layer's
void test_cpu_scene_opacity(void)
{
    float * const a = render_cpu(layer_faded, 1u);
    float * const b = render_cpu(scene_faded, 1u);
    assert_same_pixels(a, b, SCENE_TOLERANCE);
    free(a);
    free(b);
}

// what a scene can't hold, and how it ends
void test_cpu_scene_errors(void)
{
    kvg_set_api(cpu_api.api);
    ok(kvg_begin_frame());
    // a dry run sizes it and keeps recording
    ok(kvg_begin_scene());
    fill_color(1, 0, 0, 1);
    circle(10, 10, 5);
    kvg_size size = 0;
    kvg_scene * scene = KVG_NULL;
    TEST_ASSERT_EQUAL(kvg_alloc, kvg_end_scene(KVG_NULL, 0, KVG_NULL, &size, &scene));
    TEST_ASSERT_GREATER_THAN(0, size);
    void * const buffer = mems_allocator_alloc(&mems_system_allocator, 16u, size);
    ok(kvg_end_scene(KVG_NULL, size, buffer, &size, &scene));
    TEST_ASSERT_EQUAL_PTR(buffer, scene);
    TEST_ASSERT_FALSE(kvg_scene_is_empty(scene));
    TEST_ASSERT_EQUAL(size, kvg_scene_size(scene));

    // no nesting recordings, no blurs, no caches, no targets, no filters
    ok(kvg_begin_scene());
    TEST_ASSERT_EQUAL(kvg_error, kvg_begin_scene());
    kvg_get_api()->last_error = kvg_ok;
    TEST_ASSERT_EQUAL(kvg_error, kvg_draw_blur(&(kvg_blur){ .rect = { { 0, 0 }, { 10, 10 } }, .stddev = 2 }));
    kvg_get_api()->last_error = kvg_ok;
    TEST_ASSERT_EQUAL(kvg_error, kvg_push_target(kvg_target_image_atlas, 0));
    kvg_get_api()->last_error = kvg_ok;
    kvg_cache_state cache = {0};
    TEST_ASSERT_FALSE(kvg_cache_fill(kvg_cache_mask, 1.0f, &cache));
    kvg_get_api()->last_error = kvg_ok;
    ok(kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_error, kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 2 }));
    kvg_get_api()->last_error = kvg_ok;
    // a layer left open can't end the scene
    kvg_scene * open = KVG_NULL;
    TEST_ASSERT_EQUAL(kvg_error, kvg_end_scene_alloc(KVG_NULL, &mems_system_allocator, &open));
    kvg_get_api()->last_error = kvg_ok;
    ok(kvg_pop_layer());
    ok(kvg_end_scene_alloc(KVG_NULL, &mems_system_allocator, &open));
    ok(kvg_draw_scene(open));
    ok(kvg_draw_scene(scene));
    ok(kvg_end_frame());
    kvg_scene_deinit_alloc(open, &mems_system_allocator);
    mems_allocator_free(&mems_system_allocator, buffer);
}

static void scenes_for_gpu(const kvg_u32 frame)
{
    scene_appended(frame);
}

// the GPU draws scenes as the CPU does
void test_gpu_scenes_match_cpu(void)
{
    compare_with_gpu(scenes_for_gpu, 2u, 0.02);
}

/************** texture edges ****************/

// a padded texture beyond its edges is its edge texels: red to the left,
// blue to the right (not the last two texels blended)
void test_cpu_texture_pad_edges(void)
{
    kvg_set_api(cpu_api.api);
    static const float texels[2 * 4] = { 1, 0, 0, 1, 0, 0, 1, 1 };
    const kvg_cpu_texture pixels = {
        .pixels = texels, .format = kvg_pixel_format_rgba32f, .width = 2, .height = 1, .layers = 1,
        .stride = 2 * 4 * sizeof(float), .layer_stride = 2 * 4 * sizeof(float),
    };
    // a texel 40 px wide, the texture at x 200..280
    const kvg_transform place = { { 40.0f, 0.0f, 0.0f, 40.0f, 200.0f, 100.0f } };
    for (int quality = kvg_quality_low; quality <= kvg_quality_high; quality++)
    {
        ok(kvg_clear((kvg_color){ .c = { 0, 0, 0, 1 } }));
        ok(kvg_begin_frame());
        ok(kvg_set_stroke(&(kvg_stroke){0}));
        ok(kvg_set_fill(kvg_fill_non_zero));
        ok(kvg_set_fill_texture(&(kvg_texture){ .transform = &place, .cpu = &pixels, .quality = (kvg_quality)quality }));
        ok(kvg_draw_rect(100, 100, 300, 40));
        ok(kvg_end_frame());
        const float * const px = cpu_pixels();
        const float * const left = &px[((kvg_size)120 * 512u + 120u) * 4u];
        const float * const right = &px[((kvg_size)120 * 512u + 380u) * 4u];
        TEST_ASSERT_FLOAT_WITHIN(1e-4f, 1.0f, left[0]);
        TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.0f, left[2]);
        TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.0f, right[0]);
        TEST_ASSERT_FLOAT_WITHIN(1e-4f, 1.0f, right[2]);
    }
}

/************** color glyphs ****************/

// a CPU api for color glyphs: colors slots and scene bytes (0: defaults)
static test_api make_color_api(const kvg_size max_color_glyphs, const kvg_size scenes)
{
    const kvg_options options = {
        .cpu_frame_capacity = 256u * 1024u * 1024u,
        .max_dimensions = { .x = 512, .y = 512 },
        .backend = kvg_backend_cpu,
        .path_capacity = 1024 * 1024,
        .frame_capacity = 32 * 1024 * 1024,
        .max_scopes = 32,
        .max_color_glyphs = max_color_glyphs,
        .color_scenes_capacity = scenes,
        .atlas_dimensions = { .x = 512, .y = 512 },
    };
    test_api t = {0};
    kvg_size size = 0;
    TEST_ASSERT_EQUAL(kvg_alloc, kvg_api_init(&t.api, &options, 0, KVG_NULL, &size));
    t.buffer = malloc(size);
    TEST_ASSERT_NOT_NULL(t.buffer);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_api_init(&t.api, &options, size, t.buffer, &size));
    kvg_set_api(t.api);
    kvg_size len;
    void * const ttf = read_asset("fonts/colr-test/test_glyphs-glyf_colr_1.ttf", &len);
    ok(kvg_add_font(ttf, len));
    free(ttf);
    return t;
}

// gradients, sweeps, a composite, transforms, a nested glyph: two rows
static const kvg_u32 colr_line[] = {
    0xF0100, 0xF0200, 0xF0300, 0xF0400, 0xF0500, 0xF0600, 0xF0700, 0xF0A0C,
    0xF0B00, 0xF0C00, 0xF0D00, 0xF1000, 0xF1200, 0xF1300, 0xF1400, 0xF0201,
};

// solid color glyphs (foreground, colored circles): their ink's center is
// where they sit (gradients' sharp seams would move it)
static const kvg_u32 colr_solid_line[] = {
    0xF0B06, 0xF0E01, 0xF0B06, 0xF0E01, 0xF0B06, 0xF0E01, 0xF0B06, 0xF0E01,
    0xF0E01, 0xF0B06, 0xF0E01, 0xF0B06, 0xF0E01, 0xF0B06, 0xF0E01, 0xF0B06,
};

static scripz_text * colr_text_of(const kvg_u32 * const line, const kvg_size line_n)
{
    char utf8[32 * 4 + 2] = {0};
    kvg_size n = 0;
    TEST_ASSERT_LESS_OR_EQUAL(32u, line_n);
    for (kvg_size i = 0; i < line_n; i++)
    {
        const kvg_u32 c = line[i];
        utf8[n++] = (char)(0xF0 | (c >> 18));
        utf8[n++] = (char)(0x80 | ((c >> 12) & 0x3F));
        utf8[n++] = (char)(0x80 | ((c >> 6) & 0x3F));
        utf8[n++] = (char)(0x80 | (c & 0x3F));
        if (i == 7) utf8[n++] = '\n';
    }
    scripz_text * text = KVG_NULL;
    TEST_ASSERT_EQUAL(scripz_ok, scripz_text_init_alloc(&text, 64 * 1024, &mems_system_allocator));
    scripz_api * const sz = kvg_get_text_builder();
    TEST_ASSERT_EQUAL(scripz_ok, scripz_begin(sz, text));
    scripz_set_family(sz, "COLRv1 Static Test Glyphs");
    scripz_set_size(sz, 48.0f);
    scripz_write(sz, utf8);
    TEST_ASSERT_EQUAL(scripz_ok, scripz_end(sz));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_text_flow(text, 1000.0f));
    return text;
}

static scripz_text * colr_text(void)
{
    return colr_text_of(colr_line, sizeof(colr_line) / sizeof(colr_line[0]));
}

// the line drawn (turned by angle) with features; the frame's result
static kvg_result colr_frame(scripz_text * const text, const float angle, const kvg_feature features, float * const out)
{
    ok(kvg_clear((kvg_color){ .c = { 1, 1, 1, 1 } }));
    ok(kvg_begin_frame());
    ok(kvg_push_scope());
    ok(kvg_set_feature(features, kvg_true));
    ok(kvg_translate(20, 40));
    if (angle != 0.0f) ok(kvg_rotate(angle));
    ok(kvg_set_fill_color((kvg_color){ .c = { 0, 0, 0, 1 } }));
    const kvg_result drawn = kvg_draw_text(text, 0, 0, kvg_anchor_top_left, scripz_align_margin_left);
    kvg_get_api()->last_error = kvg_ok;
    ok(kvg_pop_scope());
    ok(kvg_end_frame());
    if (out != KVG_NULL) memcpy(out, cpu_pixels(), 512u * 512u * 4u * sizeof(float));
    return drawn;
}

static void free_color_api(test_api * const t, scripz_text * const text)
{
    scripz_text_deinit_alloc(text, &mems_system_allocator);
    kvg_set_api(KVG_NULL);
    free_api(t);
}

// bitmaps (resampled) against the paint drawn as vectors: the mean is close,
// no pixel far off
static void assert_close_mean(const float * const a, const float * const b, const float mean_allowed, const float worst_allowed)
{
    double sum = 0.0;
    float worst = 0.0f;
    kvg_size inked = 0, worst_i = 0;
    for (kvg_size i = 0; i < 512u * 512u * 4u; i++)
    {
        const float d = fabsf(a[i] - b[i]);
        sum += d;
        if (d > worst) { worst = d; worst_i = i; }
        if (i % 4u == 0u && a[i] < 0.99f) inked++;
    }
    char message[128];
    snprintf(message, sizeof(message), "mean %f worst %f at (%zu, %zu) inked %zu", sum / (512.0 * 512.0 * 4.0), worst, (worst_i / 4u) % 512u, (worst_i / 4u) / 512u, inked);
    TEST_ASSERT_TRUE_MESSAGE(inked > 5000u, message);
    TEST_ASSERT_TRUE_MESSAGE(sum / (512.0 * 512.0 * 4.0) < mean_allowed, message);
    TEST_ASSERT_TRUE_MESSAGE(worst < worst_allowed, message);
}

// upright color glyphs from scenes (the default), from bitmaps (asked for),
// and from their paint (no room for scenes, allowed) look the same; bitmaps
// that can't be made are scenes
void test_cpu_color_glyph_tiers(void)
{
    float * const bitmaps = malloc(512u * 512u * 4u * sizeof(float));
    float * const scenes = malloc(512u * 512u * 4u * sizeof(float));
    float * const direct = malloc(512u * 512u * 4u * sizeof(float));
    float * const some = malloc(512u * 512u * 4u * sizeof(float));

    test_api t = make_color_api(0, 0);
    scripz_text * text = colr_text();
    ok(colr_frame(text, 0.0f, 0u, scenes));
    TEST_ASSERT_EQUAL(0u, t.api->colors.allocations.len);
    TEST_ASSERT_GREATER_THAN(10u, t.api->color_scene_map.len);
    ok(colr_frame(text, 0.0f, kvg_feature_color_glyph_bitmaps, bitmaps));
    // drawn again, from the same bitmaps
    const kvg_size allocations = t.api->colors.allocations.len;
    TEST_ASSERT_GREATER_THAN(10u, allocations);
    ok(colr_frame(text, 0.0f, kvg_feature_color_glyph_bitmaps, KVG_NULL));
    TEST_ASSERT_EQUAL(allocations, t.api->colors.allocations.len);
    free_color_api(&t, text);

    // two bitmap slots: the rest are scenes
    t = make_color_api(2, 0);
    text = colr_text();
    ok(colr_frame(text, 0.0f, kvg_feature_color_glyph_bitmaps, some));
    TEST_ASSERT_GREATER_THAN(0u, t.api->color_scene_map.len);
    free_color_api(&t, text);

    // no room for scenes: an error, or drawn from the paint when allowed
    t = make_color_api(0, 64);
    text = colr_text();
    TEST_ASSERT_EQUAL(kvg_alloc, colr_frame(text, 0.0f, 0u, KVG_NULL));
    ok(colr_frame(text, 0.0f, kvg_feature_color_glyph_fallback_direct, direct));
    free_color_api(&t, text);

    assert_close_mean(direct, scenes, 0.0005f, 0.02f);
    assert_close_mean(scenes, bitmaps, 0.01f, 0.6f);
    assert_close_mean(scenes, some, 0.01f, 0.6f);
    free(bitmaps);
    free(scenes);
    free(direct);
    free(some);
}

// the ink's (1 - red over white) center in x
static double ink_center_x(const float * const px)
{
    double sum = 0.0, weighted = 0.0;
    for (kvg_size y = 0; y < 512u; y++)
    {
        for (kvg_size x = 0; x < 512u; x++)
        {
            const float * const c = &px[(y * 512u + x) * 4u];
            const double ink = 3.0 - (double)c[0] - (double)c[1] - (double)c[2];
            sum += ink;
            weighted += ink * (double)x;
        }
    }
    return sum > 0.0 ? weighted / sum : 0.0;
}

// a bitmap a quarter pixel phase: a line of two glyphs drawn a quarter pixel
// further at a time makes each phase's two bitmaps once, and they land where
// their scenes do
void test_cpu_color_glyph_phases(void)
{
    float * const bitmaps = malloc(512u * 512u * 4u * sizeof(float));
    float * const scenes = malloc(512u * 512u * 4u * sizeof(float));
    test_api t = make_color_api(0, 0);
    scripz_text * text = colr_text_of(colr_solid_line, sizeof(colr_solid_line) / sizeof(colr_solid_line[0]));
    kvg_size before = 0;
    double first_drift = 0.0;
    for (int q = 0; q < 5; q++)
    {
        const float dx = 0.25f * (float)q;
        ok(kvg_clear((kvg_color){ .c = { 1, 1, 1, 1 } }));
        ok(kvg_begin_frame());
        ok(kvg_push_scope());
        ok(kvg_set_feature(kvg_feature_color_glyph_bitmaps, kvg_true));
        ok(kvg_set_fill_color((kvg_color){ .c = { 0, 0, 0, 1 } }));
        ok(kvg_draw_text(text, 20.0f + dx, 40.0f, kvg_anchor_top_left, scripz_align_margin_left));
        ok(kvg_pop_scope());
        ok(kvg_end_frame());
        memcpy(bitmaps, cpu_pixels(), 512u * 512u * 4u * sizeof(float));
        const kvg_size made = t.api->colors.allocations.len - before;
        before = t.api->colors.allocations.len;
        // the fifth (a whole pixel on) reuses the first phase's
        if (q < 4) TEST_ASSERT_EQUAL(2u, made);
        else TEST_ASSERT_EQUAL(0u, made);

        ok(kvg_clear((kvg_color){ .c = { 1, 1, 1, 1 } }));
        ok(kvg_begin_frame());
        ok(kvg_set_fill_color((kvg_color){ .c = { 0, 0, 0, 1 } }));
        ok(kvg_draw_text(text, 20.0f + dx, 40.0f, kvg_anchor_top_left, scripz_align_margin_left));
        ok(kvg_end_frame());
        memcpy(scenes, cpu_pixels(), 512u * 512u * 4u * sizeof(float));
        // where the ink sits across x against the scene's: the same at every
        // phase (the pens fall on quarters; whole pixels alone would move it a
        // quarter to a half), and close (y is sampled, not snapped: rows blur)
        const double drift = ink_center_x(bitmaps) - ink_center_x(scenes);
        if (q == 0) first_drift = drift;
        char message[64];
        snprintf(message, sizeof(message), "offset %.2f: ink %.4f px off", (double)dx, drift);
        TEST_ASSERT_TRUE_MESSAGE(drift > -0.08 && drift < 0.08, message);
        TEST_ASSERT_TRUE_MESSAGE(drift - first_drift > -0.02 && drift - first_drift < 0.02, message);
        assert_close_mean(scenes, bitmaps, 0.003f, 0.6f);
    }
    free_color_api(&t, text);
    free(bitmaps);
    free(scenes);
}

// turned, color glyphs are scenes (no feature needed), kept across frames,
// and look as their paint does
void test_cpu_color_glyph_scenes(void)
{
    float * const scenes = malloc(512u * 512u * 4u * sizeof(float));
    float * const direct = malloc(512u * 512u * 4u * sizeof(float));
    test_api t = make_color_api(0, 0);
    scripz_text * text = colr_text();
    ok(colr_frame(text, 0.3f, 0u, scenes));
    const kvg_size kept = t.api->color_scene_map.len;
    const kvg_size top = t.api->color_scenes_top;
    TEST_ASSERT_GREATER_THAN(10u, kept);
    TEST_ASSERT_EQUAL(0u, t.api->colors.allocations.len);
    ok(colr_frame(text, 0.3f, 0u, KVG_NULL));
    TEST_ASSERT_EQUAL(kept, t.api->color_scene_map.len);
    TEST_ASSERT_EQUAL(top, t.api->color_scenes_top);
    free_color_api(&t, text);

    t = make_color_api(2, 64);
    text = colr_text();
    ok(colr_frame(text, 0.3f, kvg_feature_color_glyph_fallback_direct, direct));
    free_color_api(&t, text);
    assert_close_mean(direct, scenes, 0.0005f, 0.02f);
    free(scenes);
    free(direct);
}

// a small scene buffer: frames drawing different glyphs evict and pack it,
// and what's drawn stays right
void test_cpu_color_scenes_maintained(void)
{
    float * const tight = malloc(512u * 512u * 4u * sizeof(float));
    float * const roomy = malloc(512u * 512u * 4u * sizeof(float));
    test_api t = make_color_api(0, 0);
    scripz_text * text = colr_text();
    ok(colr_frame(text, 0.3f, 0u, roomy));
    const kvg_size needed = t.api->color_scenes_top;
    free_color_api(&t, text);

    // room for about half the line's scenes: each frame packs what it drew
    t = make_color_api(0, needed / 2u);
    text = colr_text();
    TEST_ASSERT_EQUAL(kvg_alloc, colr_frame(text, 0.3f, 0u, KVG_NULL));
    ok(colr_frame(text, 0.3f, kvg_feature_color_glyph_fallback_direct, tight));
    TEST_ASSERT_LESS_OR_EQUAL(needed / 2u, t.api->color_scenes_top);
    free_color_api(&t, text);
    assert_close_mean(roomy, tight, 0.0005f, 0.02f);
    free(tight);
    free(roomy);
}

int main(void)
{
    UNITY_BEGIN();
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_init_host(&host));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_cpu_pool_create(4u, &pool));
    koi_set_context(host);
    RUN_TEST(test_strips_small);
    RUN_TEST(test_strips_many);
    RUN_TEST(test_big_path);
    RUN_TEST(test_frame_overflow);
    RUN_TEST(test_threads_match);
    RUN_TEST(test_pool_runs_each_once);
    RUN_TEST(test_cpu_rect);
    RUN_TEST(test_cpu_clear_viewport);
    RUN_TEST(test_cpu_triangle_area);
    RUN_TEST(test_cpu_clear);
    RUN_TEST(test_cpu_dashed_line);
    RUN_TEST(test_cpu_profiled_stroke);
    RUN_TEST(test_cpu_backdrop_blur);
    RUN_TEST(test_cpu_backdrop_root);
    RUN_TEST(test_cpu_backdrop_opacity);
    RUN_TEST(test_cpu_backdrops_nest_and_follow);
    RUN_TEST(test_cpu_fast_clip_edges);
    RUN_TEST(test_cpu_fast_clips_nest);
    RUN_TEST(test_cpu_layer_in_fast_clip);
    RUN_TEST(test_cpu_rect_clip_set_late);
    RUN_TEST(test_cpu_blend_in_rect_clip);
    RUN_TEST(test_cpu_clear_in_rect_clip);
    RUN_TEST(test_cpu_blend_in_path_clip);
    RUN_TEST(test_cpu_clear_in_path_clip);
    RUN_TEST(test_cpu_backdrop_in_path_clip);
    RUN_TEST(test_cpu_layer_in_path_clip);
    RUN_TEST(test_cpu_clips_trim);
    RUN_TEST(test_cpu_hits_under_a_point);
    RUN_TEST(test_cpu_hit_slop);
    RUN_TEST(test_cpu_hit_threshold);
    RUN_TEST(test_cpu_hit_colors);
    RUN_TEST(test_cpu_freeform_colors);
    RUN_TEST(test_cpu_freeform_cache);
    RUN_TEST(test_guide_paths);
    RUN_TEST(test_svg_path);
    RUN_TEST(test_cpu_hits_in_clips);
    RUN_TEST(test_cpu_hit_only);
    RUN_TEST(test_cpu_hits_every_frame_in_order);
    RUN_TEST(test_cpu_luma_blend_modes);
    RUN_TEST(test_cpu_luma_filters);
    RUN_TEST(test_luma_errors);
    RUN_TEST(test_cpu_gradient_spaces);
    RUN_TEST(test_cpu_gradient_formats);
    RUN_TEST(test_cpu_encode);
    RUN_TEST(test_projection_math);
    RUN_TEST(test_cpu_perspective_rect);
    RUN_TEST(test_cpu_perspective_floor);
    RUN_TEST(test_cpu_perspective_gradient);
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
    RUN_TEST(test_cpu_targets);
    RUN_TEST(test_cpu_freeform);
    RUN_TEST(test_cpu_freeform_many_guide_lines);
    RUN_TEST(test_cpu_caches);
    RUN_TEST(test_cpu_scene_matches_direct);
    RUN_TEST(test_cpu_scene_relocates);
    RUN_TEST(test_cpu_scenes_nest);
    RUN_TEST(test_cpu_scene_opacity);
    RUN_TEST(test_cpu_scene_errors);
    RUN_TEST(test_gpu_scenes_match_cpu);
    RUN_TEST(test_cpu_texture_pad_edges);
    RUN_TEST(test_cpu_color_glyph_tiers);
    RUN_TEST(test_cpu_color_glyph_phases);
    RUN_TEST(test_cpu_color_glyph_scenes);
    RUN_TEST(test_cpu_color_scenes_maintained);
    RUN_TEST(test_cpu_text);
    RUN_TEST(test_cpu_pixel_text);
    RUN_TEST(test_cpu_image_pieces);
    RUN_TEST(test_cpu_filters);
    RUN_TEST(test_cpu_filter_effects);
    RUN_TEST(test_cpu_textures);
    RUN_TEST(test_cpu_dashes);
    RUN_TEST(test_cpu_backdrops);
    RUN_TEST(test_cpu_fast_clips);
    RUN_TEST(test_cpu_mask_clips);
    RUN_TEST(test_cpu_perspective_matches_gpu);
    RUN_TEST(test_perspective_facing_matches_flat);
    RUN_TEST(test_gpu_hits_match_cpu);
    RUN_TEST(test_gpu_hits_every_frame_in_order);
    RUN_TEST(test_cpu_gradients_half16);
    RUN_TEST(test_cpu_gradients_unorm_srgb);
    RUN_TEST(test_gpu_encode_matches_cpu);
#ifdef KOI_METAL
    RUN_TEST(test_gpu_encode_metal);
#endif
#ifdef KOI_WEBGPU
    RUN_TEST(test_gpu_encode_webgpu);
#endif
    if (gpu != KVG_NULL) koi_context_destroy(gpu);
    kvg_cpu_pool_destroy(pool);
    koi_context_destroy(host);
    return UNITY_END();
}
