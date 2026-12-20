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

// Runs the GPU path tag scan (koi_algo.h's prefix sum, instanced as
// kvg__path_tag_prefix_*)
// and checks every tag's monoid against a sequential CPU reference that reads
// the tag bits one at a time. Every test runs on Koi's CPU runtime, then again
// on the default GPU backend when one starts.

static const char * backend_name = "";

void setUp(void)
{
}

void tearDown(void)
{
}

/************** reference ****************/

// one tag's contribution, bit by bit (no packed-byte tricks); tag_i is its
// position in the stream, for the subpath_start lane
static kvg__path_monoid reference_tag_monoid(const kvg_u8 tag, const kvg_size tag_i)
{
    const kvg_u32 seg = tag & kvg__path_tag_segment_mask;
    const kvg_u32 is_seg = seg != 0;
    const kvg_u32 end = (tag & kvg__path_tag_subpath_end) != 0;

    kvg__path_monoid m = { 0 };
    m.segment_index = is_seg;
    m.segment_offset = seg + (is_seg ? end : 0);
    m.path_index = (tag & kvg__path_tag_path) != 0;
    m.subpath_start = (tag & kvg__path_tag_subpath_start) ? (kvg_u32)tag_i + 1u : 0u;
    return m;
}

static void assert_monoid_equal(
    const kvg__path_monoid expected,
    const kvg__path_monoid actual,
    const kvg_size tag_i
)
{
    char message[128];
    snprintf(message, sizeof(message), "%s: tag %zu", backend_name, (size_t)tag_i);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected.segment_index, actual.segment_index, message);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected.segment_offset, actual.segment_offset, message);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected.path_index, actual.path_index, message);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected.subpath_start, actual.subpath_start, message);
}

/************** running the scan ****************/

// what a consumer such as flatten does: expand one tag's monoid on the device
__compute__ koi_workgroup_size(64, 1, 1)
void expand_tags(
    const unsigned * const tag_words,
    const kvg__path_monoid * const word_monoids,
    kvg__path_monoid * const tag_monoids,
    const unsigned tags_n
)
{
    const unsigned i = koi_global_id.x;
    if (i < tags_n) tag_monoids[i] = kvg__path_tag_prefix_tag_monoid(tag_words, word_monoids, i);
}

// Scans tags_n tags (packed into words) on the current context and returns
// the per-word monoids (words_n of them), which the caller frees.
static kvg__path_monoid * gpu_scan(const kvg_u32 * const words, const kvg_size tags_n)
{
    const kvg_u32 words_n = kvg__path_tag_prefix_tag_words_n((unsigned)tags_n);
    const kvg_u32 groups_n = kvg__path_tag_scan_groups_n(tags_n);
    const kvg_size monoids_n = words_n;

    koi_dptr(kvg_u32) d_words;
    koi_dptr(kvg__path_monoid) d_reduced;
    koi_dptr(kvg__path_monoid) d_monoids;
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_words, words_n * sizeof(kvg_u32)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_reduced, groups_n * sizeof(kvg__path_monoid)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_monoids, monoids_n * sizeof(kvg__path_monoid)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(d_words, words, words_n * sizeof(kvg_u32)));

    TEST_ASSERT_EQUAL(kvg_ok, kvg__path_tag_scan_launch(d_words, d_reduced, d_monoids, tags_n));

    kvg__path_monoid * const monoids = malloc(monoids_n * sizeof(kvg__path_monoid));
    TEST_ASSERT_NOT_NULL(monoids);
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(monoids, d_monoids, monoids_n * sizeof(kvg__path_monoid)));

    // the sequential host version (the CPU fallback) agrees
    kvg__path_monoid * const sequential = malloc((monoids_n > 0 ? monoids_n : 1) * sizeof(kvg__path_monoid));
    TEST_ASSERT_NOT_NULL(sequential);
    kvg__path_tag_prefix_sum_sequential(words, sequential, words_n);
    for (kvg_size i = 0; i < monoids_n; i++)
    {
        assert_monoid_equal(sequential[i], monoids[i], i * 4u);
    }
    free(sequential);

    // the same expansion on the device must agree with the host's
    if (tags_n > 0)
    {
        koi_dptr(kvg__path_monoid) d_tag_monoids;
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_tag_monoids, tags_n * sizeof(kvg__path_monoid)));
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_launch(
            expand_tags,
            koi_dim3_make((unsigned)((tags_n + 63u) / 64u), 1, 1),
            d_words, d_monoids, d_tag_monoids, (unsigned)tags_n
        ));
        kvg__path_monoid * const tag_monoids = malloc(tags_n * sizeof(kvg__path_monoid));
        TEST_ASSERT_NOT_NULL(tag_monoids);
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(tag_monoids, d_tag_monoids, tags_n * sizeof(kvg__path_monoid)));
        for (kvg_size i = 0; i < tags_n; i++)
        {
            assert_monoid_equal(kvg__path_tag_prefix_tag_monoid(words, monoids, (unsigned)i), tag_monoids[i], i);
        }
        free(tag_monoids);
        koi_free(d_tag_monoids);
    }

    koi_free(d_words);
    koi_free(d_reduced);
    koi_free(d_monoids);
    return monoids;
}

// scans the tags and checks every tag's exclusive monoid against the reference
static void check_scan(const kvg_u8 * const tags, const kvg_size tags_n)
{
    const kvg_u32 words_n = kvg__path_tag_prefix_tag_words_n((unsigned)tags_n);
    kvg_u32 * const words = calloc(words_n > 0 ? words_n : 1, sizeof(kvg_u32));
    TEST_ASSERT_NOT_NULL(words);
    memcpy(words, tags, tags_n);

    kvg__path_monoid * const monoids = gpu_scan(words, tags_n);

    kvg__path_monoid expected = { 0 };
    for (kvg_size i = 0; i < tags_n; i++)
    {
        // the word's monoid is its first tag's
        if ((i & 3u) == 0) assert_monoid_equal(expected, monoids[i / 4u], i);
        assert_monoid_equal(expected, kvg__path_tag_prefix_tag_monoid(words, monoids, (unsigned)i), i);
        expected = kvg__path_monoid_combine(expected, reference_tag_monoid(tags[i], i));
        assert_monoid_equal(expected, kvg__path_tag_prefix_tag_monoid_inclusive(words, monoids, (unsigned)i), i);
    }

    free(monoids);
    free(words);
}

// every byte value, so the packed arithmetic is checked on all bit patterns,
// including ones the encoder never produces
static void check_random_tags(const kvg_size tags_n, const unsigned seed)
{
    kvg_u8 * const tags = malloc(tags_n > 0 ? tags_n : 1);
    TEST_ASSERT_NOT_NULL(tags);
    unsigned state = seed;
    for (kvg_size i = 0; i < tags_n; i++)
    {
        state = state * 1664525u + 1013904223u;
        tags[i] = (kvg_u8)(state >> 24);
    }
    check_scan(tags, tags_n);
    free(tags);
}

/************** word arithmetic ****************/

void test_word_monoid_matches_reference_for_every_tag(void)
{
    for (unsigned tag = 0; tag < 256; tag++)
    {
        // in each byte position of the word, at a nonzero word index
        const unsigned word_i = 5;
        for (unsigned k = 0; k < 4; k++)
        {
            const kvg__path_monoid actual = kvg__path_monoid_from_word(tag << (8u * k), word_i);
            assert_monoid_equal(reference_tag_monoid((kvg_u8)tag, word_i * 4u + k), actual, tag);
        }
    }
}

void test_word_monoid_sums_four_maximal_tags(void)
{
    // the largest per-byte values in all four bytes: no carries between bytes
    const kvg_u8 tag = 0xff;
    const kvg__path_monoid one = reference_tag_monoid(tag, 0);
    const kvg__path_monoid actual = kvg__path_monoid_from_word(0xffffffffu, 0);
    TEST_ASSERT_EQUAL_UINT32(4 * one.segment_index, actual.segment_index);
    TEST_ASSERT_EQUAL_UINT32(4 * one.segment_offset, actual.segment_offset);
    TEST_ASSERT_EQUAL_UINT32(4 * one.path_index, actual.path_index);
    // the last of the four STARTs wins
    TEST_ASSERT_EQUAL_UINT32(4, actual.subpath_start);
}

void test_word_monoid_picks_last_start(void)
{
    const kvg_u8 seg_start = kvg__path_tag_line_to | kvg__path_tag_subpath_start;
    const kvg_u8 seg = kvg__path_tag_line_to;
    // START in bytes 0 and 2, not 3: the last is byte 2 -> tag 4 * 7 + 2
    const kvg_u32 word = seg_start | (seg << 8u) | ((kvg_u32)seg_start << 16u) | ((kvg_u32)seg << 24u);
    TEST_ASSERT_EQUAL_UINT32(4u * 7u + 2u + 1u, kvg__path_monoid_from_word(word, 7).subpath_start);
    // no START at all
    TEST_ASSERT_EQUAL_UINT32(0, kvg__path_monoid_from_word(seg * 0x01010101u, 7).subpath_start);
}

/************** sizes ****************/

void test_single_tag(void)
{
    const kvg_u8 tags[] = { kvg__path_tag_path };
    check_scan(tags, 1);
}

// one subpath longer than many workgroups: every tag's start is carried
// through the reduce and scan_reduced from tag 1
void test_subpath_start_crosses_workgroups(void)
{
    const kvg_size tags_n = KVG__PATH_TAG_SCAN_TAGS_PER_WG * 5 + 17;
    kvg_u8 * const tags = malloc(tags_n);
    TEST_ASSERT_NOT_NULL(tags);
    tags[0] = kvg__path_tag_path;
    tags[1] = kvg__path_tag_line_to | kvg__path_tag_subpath_start;
    for (kvg_size i = 2; i < tags_n; i++) tags[i] = kvg__path_tag_cubic_to;
    tags[tags_n - 1] |= kvg__path_tag_subpath_end;
    check_scan(tags, tags_n);
    free(tags);
}

void test_partial_word(void)
{
    check_random_tags(3, 1);
}

void test_one_word(void)
{
    check_random_tags(4, 2);
}

void test_one_workgroup_minus_one(void)
{
    check_random_tags(KVG__PATH_TAG_SCAN_TAGS_PER_WG - 1, 3);
}

void test_one_workgroup(void)
{
    check_random_tags(KVG__PATH_TAG_SCAN_TAGS_PER_WG, 4);
}

void test_one_workgroup_plus_one(void)
{
    check_random_tags(KVG__PATH_TAG_SCAN_TAGS_PER_WG + 1, 5);
}

void test_many_workgroups(void)
{
    check_random_tags(KVG__PATH_TAG_SCAN_TAGS_PER_WG * 37 + 123, 6);
}

void test_more_workgroups_than_one_reduced_chunk(void)
{
    // > KVG__PATH_TAG_SCAN_WG workgroups: scan_reduced loops with a carry
    check_random_tags(KVG__PATH_TAG_SCAN_TAGS_PER_WG * (KVG__PATH_TAG_SCAN_WG * 2 + 3) + 7, 7);
}

/************** encoder streams ****************/

static void * api_buffer;

static void encode_scene(void)
{
    const kvg_options options = {
        .path_capacity = 64 * 1024,
        .frame_capacity = 4 * 1024 * 1024,
        .max_scopes = 16,
    };
    kvg_api * api = KVG_NULL;
    kvg_size required_size = 0;
    TEST_ASSERT_EQUAL(kvg_alloc, kvg_api_init(&api, &options, 0, KVG_NULL, &required_size));
    api_buffer = malloc(required_size);
    TEST_ASSERT_NOT_NULL(api_buffer);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_api_init(&api, &options, required_size, api_buffer, &required_size));
    kvg_set_api(api);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());

    // a mix of fills, strokes, both, transform changes, style changes, curves and
    // subpaths, enough to span several workgroups
    for (int i = 0; i < 600; i++)
    {
        const float x = (float)i;
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(i % 3 == 2 ? kvg_fill_none : (i % 5 == 0 ? kvg_fill_even_odd : kvg_fill_non_zero)));
        const kvg_stroke stroke = { .width = (i % 3 == 0) ? 0.0f : 1.0f + (float)(i % 4) };
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&stroke));
        if (i % 7 == 0) TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(1.0f, 0.0f));

        TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(x, 0.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x + 1.0f, 0.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_quad_to(x + 2.0f, 1.0f, x + 1.0f, 2.0f));
        if (i % 2 == 0) TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(x, 5.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_cubic_to(x + 1.0f, 6.0f, x + 2.0f, 6.0f, x + 3.0f, 5.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
    }
}

static void free_scene(void)
{
    kvg_set_api(KVG_NULL);
    free(api_buffer);
    api_buffer = KVG_NULL;
}

void test_encoder_stream(void)
{
    encode_scene();
    const kvg__encoder * const encoder = &kvg_get_api()->encoder;
    const kvg_size tags_n = encoder->path_tags.len;
    TEST_ASSERT_TRUE(tags_n > KVG__PATH_TAG_SCAN_TAGS_PER_WG * 2);

    const kvg_u32 words_n = kvg__path_tag_prefix_tag_words_n((unsigned)tags_n);
    kvg_u32 * const words = malloc(words_n * sizeof(kvg_u32));
    TEST_ASSERT_NOT_NULL(words);
    kvg__encoder_pack_tags(encoder, words);

    const kvg_u8 * const bytes = (const kvg_u8 *)words;
    for (kvg_size i = 0; i < tags_n; i++)
    {
        TEST_ASSERT_EQUAL_HEX8(*kvg__path_tags_get(&encoder->path_tags, i), bytes[i]);
    }
    for (kvg_size i = tags_n; i < (kvg_size)words_n * 4u; i++)
    {
        TEST_ASSERT_EQUAL_HEX8_MESSAGE(0, bytes[i], "padding not zero");
    }

    kvg__path_monoid * const monoids = gpu_scan(words, tags_n);

    // what the later stages read: at each segment, its points and its path
    // must agree with the encoder's streams
    kvg__path_monoid expected = { 0 };
    for (kvg_size i = 0; i < tags_n; i++)
    {
        const kvg_u8 tag = bytes[i];
        const kvg__path_monoid m = kvg__path_tag_prefix_tag_monoid(words, monoids, (unsigned)i);
        assert_monoid_equal(expected, m, i);
        expected = kvg__path_monoid_combine(expected, reference_tag_monoid(tag, i));

        const kvg_u32 seg = tag & kvg__path_tag_segment_mask;
        if (seg != 0)
        {
            TEST_ASSERT_TRUE(m.path_index >= 1);
            // the segment's last point is inside the point stream
            TEST_ASSERT_TRUE(m.segment_offset + seg < encoder->points.len);

            // the subpath starts at a START segment of the same path
            const kvg_bool is_start = (tag & kvg__path_tag_subpath_start) != 0;
            TEST_ASSERT_TRUE_MESSAGE(is_start || m.subpath_start > 0, "segment outside a subpath");
            const kvg_size start = is_start ? i : m.subpath_start - 1u;
            TEST_ASSERT_TRUE(start <= i);
            TEST_ASSERT_TRUE(bytes[start] & kvg__path_tag_subpath_start);
            const kvg__path_monoid start_m = kvg__path_tag_prefix_tag_monoid(words, monoids, (unsigned)start);
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(m.path_index, start_m.path_index, "subpath start in another path");
        }
    }

    // the totals are the encoder's counts
    TEST_ASSERT_EQUAL_UINT32(encoder->paths_n, expected.path_index);
    TEST_ASSERT_EQUAL_UINT32(encoder->points.len, expected.segment_offset);

    free(monoids);
    free(words);
    free_scene();
}

/************** main ****************/

static void run_all(void)
{
    RUN_TEST(test_single_tag);
    RUN_TEST(test_subpath_start_crosses_workgroups);
    RUN_TEST(test_partial_word);
    RUN_TEST(test_one_word);
    RUN_TEST(test_one_workgroup_minus_one);
    RUN_TEST(test_one_workgroup);
    RUN_TEST(test_one_workgroup_plus_one);
    RUN_TEST(test_many_workgroups);
    RUN_TEST(test_more_workgroups_than_one_reduced_chunk);
    RUN_TEST(test_encoder_stream);
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_word_monoid_matches_reference_for_every_tag);
    RUN_TEST(test_word_monoid_sums_four_maximal_tags);
    RUN_TEST(test_word_monoid_picks_last_start);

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
