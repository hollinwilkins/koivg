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

#include <stdlib.h>
#ifndef _WIN32
#   include <pthread.h>
#endif

// A kvg_api renders with koi or on the CPU; both kinds live in one process
// and each thread has its own current api. No koi context is made here.

#define WIDTH 64
#define HEIGHT 32

typedef struct test_api
{
    kvg_api * api;
    void * buffer;
    kvg_size size;
} test_api;

static test_api make_api(const kvg_backend backend)
{
    const kvg_options options = {
        .max_dimensions = { .x = WIDTH, .y = HEIGHT },
        .backend = backend,
        .path_capacity = 64 * 1024,
        .frame_capacity = 256 * 1024,
        .max_scopes = 16,
    };
    test_api t = {0};
    TEST_ASSERT_EQUAL(kvg_alloc, kvg_api_init(&t.api, &options, 0, KVG_NULL, &t.size));
    t.buffer = malloc(t.size);
    TEST_ASSERT_NOT_NULL(t.buffer);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_api_init(&t.api, &options, t.size, t.buffer, &t.size));
    return t;
}

static void free_api(test_api * const t)
{
    kvg_api_release_device(t->api);
    if (kvg_get_api() == t->api) kvg_set_api(KVG_NULL);
    free(t->buffer);
    *t = (test_api){0};
}

static void check_pixels(const kvg_color color)
{
    kvg_pixels pixels;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_get_target_pixels(&pixels));
    TEST_ASSERT_EQUAL_UINT32(WIDTH, pixels.width);
    TEST_ASSERT_EQUAL_UINT32(HEIGHT, pixels.height);
    TEST_ASSERT_EQUAL_UINT32(WIDTH * 4u, pixels.stride);
    for (kvg_u32 y = 0; y < pixels.height; y++)
    {
        for (kvg_u32 x = 0; x < pixels.width; x++)
        {
            for (kvg_u32 c = 0; c < 4u; c++) TEST_ASSERT_EQUAL_FLOAT(color.c[c], pixels.data[y * pixels.stride + x * 4u + c]);
        }
    }
}

void setUp(void) {}

void tearDown(void)
{
    kvg_set_api(KVG_NULL);
}

// with no koi context current the default is the CPU, with a target sized
// in the api's memory
void test_default_without_koi_is_cpu(void)
{
    test_api cpu = make_api(kvg_backend_default);
    test_api koi = make_api(kvg_backend_koi);
    kvg_set_api(cpu.api);
    TEST_ASSERT_EQUAL_UINT32(kvg_backend_cpu, kvg_get_backend());
    TEST_ASSERT_EQUAL_UINT64((kvg_size)WIDTH * HEIGHT * 4u * sizeof(float), cpu.api->memory.cpu_target_bytes);
    TEST_ASSERT_EQUAL_UINT64(0, koi.api->memory.cpu_target_bytes);
    TEST_ASSERT_TRUE(cpu.size >= koi.size + cpu.api->memory.cpu_target_bytes);
    check_pixels((kvg_color){ .c = { 0.0f, 0.0f, 0.0f, 0.0f } });
    free_api(&koi);
    free_api(&cpu);
}

void test_cpu_clear_and_frame(void)
{
    test_api cpu = make_api(kvg_backend_cpu);
    kvg_set_api(cpu.api);
    TEST_ASSERT_NULL(kvg_get_target());
    const kvg_color color = { .c = { 0.25f, 0.5f, 0.75f, 1.0f } };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clear(color));
    check_pixels(color);

    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
    kvg_frame_stats stats;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_get_frame_stats(&stats));
    TEST_ASSERT_EQUAL_UINT32(1, stats.runs);
    TEST_ASSERT_FALSE(stats.pending);
    free_api(&cpu);
}

// the koi backend has no CPU pixels
void test_koi_has_no_pixels(void)
{
    test_api koi = make_api(kvg_backend_koi);
    kvg_set_api(koi.api);
    TEST_ASSERT_EQUAL_UINT32(kvg_backend_koi, kvg_get_backend());
    kvg_pixels pixels;
    TEST_ASSERT_EQUAL(kvg_error, kvg_get_target_pixels(&pixels));
    free_api(&koi);
}

// two CPU apis keep their own targets, switched with kvg_set_api
void test_apis_side_by_side(void)
{
    test_api a = make_api(kvg_backend_cpu);
    test_api b = make_api(kvg_backend_cpu);
    test_api koi = make_api(kvg_backend_koi);
    const kvg_color red = { .c = { 1.0f, 0.0f, 0.0f, 1.0f } };
    const kvg_color blue = { .c = { 0.0f, 0.0f, 1.0f, 1.0f } };
    kvg_set_api(a.api);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clear(red));
    kvg_set_api(koi.api);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    kvg_set_api(b.api);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clear(blue));
    kvg_set_api(koi.api);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
    kvg_set_api(a.api);
    check_pixels(red);
    kvg_set_api(b.api);
    check_pixels(blue);
    free_api(&koi);
    free_api(&b);
    free_api(&a);
}

#ifndef _WIN32
typedef struct thread_job
{
    test_api * api;
    kvg_api * seen_before;
    kvg_api * seen_after;
    kvg_result cleared;
} thread_job;

static void * thread_main(void * const p)
{
    thread_job * const job = (thread_job *)p;
    job->seen_before = kvg_get_api();
    kvg_set_api(job->api->api);
    job->seen_after = kvg_get_api();
    job->cleared = kvg_clear((kvg_color){ .c = { 0.0f, 1.0f, 0.0f, 1.0f } });
    return KVG_NULL;
}

// another thread starts with no api and setting one there leaves this
// thread's alone
void test_api_is_per_thread(void)
{
    test_api mine = make_api(kvg_backend_cpu);
    test_api theirs = make_api(kvg_backend_cpu);
    kvg_set_api(mine.api);

    thread_job job = { .api = &theirs };
    pthread_t thread;
    TEST_ASSERT_EQUAL(0, pthread_create(&thread, KVG_NULL, thread_main, &job));
    TEST_ASSERT_EQUAL(0, pthread_join(thread, KVG_NULL));

    TEST_ASSERT_NULL(job.seen_before);
    TEST_ASSERT_TRUE(job.seen_after == theirs.api);
    TEST_ASSERT_EQUAL(kvg_ok, job.cleared);
    TEST_ASSERT_TRUE(kvg_get_api() == mine.api);
    check_pixels((kvg_color){ .c = { 0.0f, 0.0f, 0.0f, 0.0f } });
    kvg_set_api(theirs.api);
    check_pixels((kvg_color){ .c = { 0.0f, 1.0f, 0.0f, 1.0f } });
    free_api(&theirs);
    free_api(&mine);
}
#endif

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_default_without_koi_is_cpu);
    RUN_TEST(test_cpu_clear_and_frame);
    RUN_TEST(test_koi_has_no_pixels);
    RUN_TEST(test_apis_side_by_side);
#ifndef _WIN32
    RUN_TEST(test_api_is_per_thread);
#endif
    return UNITY_END();
}
