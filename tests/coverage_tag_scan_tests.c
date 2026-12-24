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

// Runs the GPU coverage tag scan (koi_algo.h's prefix sum, instanced as
// kvg__coverage_tag_prefix_*) and checks every tag's monoid against a
// sequential CPU reference that reads the tag bits one at a time. Every test
// runs on Koi's CPU runtime, then again on the default GPU backend when one
// starts.

static const char * backend_name = "";

void setUp(void)
{
}

void tearDown(void)
{
}

/************** reference ****************/

// vec4<u32> words of coverage data per kind, spelled out
static kvg_u32 reference_data_size(const kvg_u32 kind)
{
    switch (kind)
    {
        case kvg__coverage_tag_blur: return 11;
        case kvg__coverage_tag_mask: return 4;
        case kvg__coverage_tag_wind: return 6;
        case kvg__coverage_tag_rectangle: return 4;
        case kvg__coverage_tag_masks: return 2;
        case kvg__coverage_tag_winds: return 2;
        default: return 0;
    }
}

// one tag's contribution, bit by bit (no packed-byte tricks)
static kvg__coverage_monoid reference_tag_monoid(const kvg_u8 tag)
{
    const kvg_u32 kind = tag & kvg__coverage_tag_kind_mask;
    const kvg_bool style = (tag & kvg__coverage_tag_style) != 0;
    const kvg_bool fill = (tag & kvg__coverage_tag_fill) != 0;
    const kvg_bool stroke = (tag & kvg__coverage_tag_stroke) != 0;
    const kvg_bool previous = (tag & kvg__coverage_tag_previous) != 0;

    kvg__coverage_monoid m = { 0 };
    m.transform_index = (tag & kvg__coverage_tag_transform) != 0;
    m.fill_style_index = style && fill;
    m.stroke_style_index = style && stroke;
    m.path_index = kind == kvg__coverage_tag_path && !previous;
    m.data_offset = previous ? 0 : reference_data_size(kind);
    return m;
}

static void assert_monoid_equal(
    const kvg__coverage_monoid expected,
    const kvg__coverage_monoid actual,
    const kvg_size tag_i
)
{
    char message[128];
    snprintf(message, sizeof(message), "%s: tag %zu", backend_name, (size_t)tag_i);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected.transform_index, actual.transform_index, message);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected.fill_style_index, actual.fill_style_index, message);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected.stroke_style_index, actual.stroke_style_index, message);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected.path_index, actual.path_index, message);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected.data_offset, actual.data_offset, message);
}

/************** running the scan ****************/

// what a consumer such as flatten does: expand one tag's monoid on the device
__compute__ koi_workgroup_size(64, 1, 1)
void expand_tags(
    const unsigned * const tag_words,
    const kvg__coverage_monoid * const word_monoids,
    kvg__coverage_monoid * const tag_monoids,
    const unsigned tags_n
)
{
    const unsigned i = koi_global_id.x;
    if (i < tags_n) tag_monoids[i] = kvg__coverage_tag_prefix_tag_monoid(tag_words, word_monoids, i);
}

// Scans tags_n tags (packed into words) on the current context and returns
// the per-word monoids, which the caller frees.
static kvg__coverage_monoid * gpu_scan(const kvg_u32 * const words, const kvg_size tags_n)
{
    const kvg_u32 words_n = kvg__coverage_tag_prefix_tag_words_n((unsigned)tags_n);
    const kvg_u32 groups_n = kvg__coverage_tag_scan_groups_n(tags_n);
    const kvg_size monoids_n = words_n;

    koi_dptr(kvg_u32) d_words;
    koi_dptr(kvg__coverage_monoid) d_reduced;
    koi_dptr(kvg__coverage_monoid) d_monoids;
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_words, words_n * sizeof(kvg_u32)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_reduced, groups_n * sizeof(kvg__coverage_monoid)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_monoids, monoids_n * sizeof(kvg__coverage_monoid)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(d_words, words, words_n * sizeof(kvg_u32)));

    TEST_ASSERT_EQUAL(kvg_ok, kvg__coverage_tag_scan_launch(d_words, d_reduced, d_monoids, tags_n));

    kvg__coverage_monoid * const monoids = malloc(monoids_n * sizeof(kvg__coverage_monoid));
    TEST_ASSERT_NOT_NULL(monoids);
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(monoids, d_monoids, monoids_n * sizeof(kvg__coverage_monoid)));

    // the sequential host version (the CPU fallback) agrees
    kvg__coverage_monoid * const sequential = malloc((monoids_n > 0 ? monoids_n : 1) * sizeof(kvg__coverage_monoid));
    TEST_ASSERT_NOT_NULL(sequential);
    kvg__coverage_tag_prefix_sum_sequential(words, sequential, words_n);
    for (kvg_size i = 0; i < monoids_n; i++)
    {
        assert_monoid_equal(sequential[i], monoids[i], i * 4u);
    }
    free(sequential);

    // the same expansion on the device must agree with the host's
    if (tags_n > 0)
    {
        koi_dptr(kvg__coverage_monoid) d_tag_monoids;
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_tag_monoids, tags_n * sizeof(kvg__coverage_monoid)));
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_launch(
            expand_tags,
            koi_dim3_make((unsigned)((tags_n + 63u) / 64u), 1, 1),
            d_words, d_monoids, d_tag_monoids, (unsigned)tags_n
        ));
        kvg__coverage_monoid * const tag_monoids = malloc(tags_n * sizeof(kvg__coverage_monoid));
        TEST_ASSERT_NOT_NULL(tag_monoids);
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(tag_monoids, d_tag_monoids, tags_n * sizeof(kvg__coverage_monoid)));
        for (kvg_size i = 0; i < tags_n; i++)
        {
            assert_monoid_equal(kvg__coverage_tag_prefix_tag_monoid(words, monoids, (unsigned)i), tag_monoids[i], i);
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
    const kvg_u32 words_n = kvg__coverage_tag_prefix_tag_words_n((unsigned)tags_n);
    kvg_u32 * const words = calloc(words_n > 0 ? words_n : 1, sizeof(kvg_u32));
    TEST_ASSERT_NOT_NULL(words);
    memcpy(words, tags, tags_n);

    kvg__coverage_monoid * const monoids = gpu_scan(words, tags_n);

    kvg__coverage_monoid expected = { 0 };
    for (kvg_size i = 0; i < tags_n; i++)
    {
        if ((i & 3u) == 0) assert_monoid_equal(expected, monoids[i / 4u], i);
        assert_monoid_equal(expected, kvg__coverage_tag_prefix_tag_monoid(words, monoids, (unsigned)i), i);
        expected = kvg__coverage_monoid_combine(expected, reference_tag_monoid(tags[i]));
        assert_monoid_equal(expected, kvg__coverage_tag_prefix_tag_monoid_inclusive(words, monoids, (unsigned)i), i);
    }

    free(monoids);
    free(words);
}

// every byte value, including ones the encoder never produces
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
        for (unsigned k = 0; k < 4; k++)
        {
            const kvg__coverage_monoid actual = kvg__coverage_monoid_from_word(tag << (8u * k), 5);
            assert_monoid_equal(reference_tag_monoid((kvg_u8)tag), actual, tag);
        }
    }
}

void test_word_monoid_sums_four_tags_without_carries(void)
{
    // every flag set in all four bytes, for each kind
    for (unsigned kind = 0; kind < 8; kind++)
    {
        const kvg_u8 tag = (kvg_u8)(0xf8u | kind);
        const kvg_u8 no_previous = (kvg_u8)(tag & ~kvg__coverage_tag_previous);
        const kvg__coverage_monoid one = reference_tag_monoid(tag);
        const kvg__coverage_monoid one_np = reference_tag_monoid(no_previous);

        const kvg__coverage_monoid all = kvg__coverage_monoid_from_word(tag * 0x01010101u, 0);
        TEST_ASSERT_EQUAL_UINT32(4 * one.transform_index, all.transform_index);
        TEST_ASSERT_EQUAL_UINT32(4 * one.fill_style_index, all.fill_style_index);
        TEST_ASSERT_EQUAL_UINT32(4 * one.stroke_style_index, all.stroke_style_index);
        TEST_ASSERT_EQUAL_UINT32(0, all.path_index);
        TEST_ASSERT_EQUAL_UINT32(0, all.data_offset);

        const kvg__coverage_monoid all_np = kvg__coverage_monoid_from_word(no_previous * 0x01010101u, 0);
        TEST_ASSERT_EQUAL_UINT32(4 * one_np.path_index, all_np.path_index);
        TEST_ASSERT_EQUAL_UINT32(4 * one_np.data_offset, all_np.data_offset);
    }
}

void test_data_size_per_kind(void)
{
    for (kvg_u32 kind = 0; kind < 8; kind++)
    {
        TEST_ASSERT_EQUAL_UINT32(reference_data_size(kind), kvg__coverage_tag_data_size((kvg__coverage_tag)kind));
        // the flags don't change it
        TEST_ASSERT_EQUAL_UINT32(reference_data_size(kind), kvg__coverage_tag_data_size((kvg__coverage_tag)(kind | 0xf8u)));
    }
}

/************** sizes ****************/

void test_single_tag(void)
{
    const kvg_u8 tags[] = { kvg__coverage_tag_path | kvg__coverage_tag_fill | kvg__coverage_tag_style | kvg__coverage_tag_transform };
    check_scan(tags, 1);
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
    check_random_tags(KVG__COVERAGE_TAG_SCAN_TAGS_PER_WG - 1, 3);
}

void test_one_workgroup(void)
{
    check_random_tags(KVG__COVERAGE_TAG_SCAN_TAGS_PER_WG, 4);
}

void test_one_workgroup_plus_one(void)
{
    check_random_tags(KVG__COVERAGE_TAG_SCAN_TAGS_PER_WG + 1, 5);
}

void test_many_workgroups(void)
{
    check_random_tags(KVG__COVERAGE_TAG_SCAN_TAGS_PER_WG * 37 + 123, 6);
}

void test_more_workgroups_than_one_reduced_chunk(void)
{
    check_random_tags(KVG__COVERAGE_TAG_SCAN_TAGS_PER_WG * (KVG__COVERAGE_TAG_SCAN_WG * 2 + 3) + 7, 7);
}

/************** encoder streams ****************/

#define SCENE_PATHS 2000

// what path p was drawn with
typedef struct expected_path
{
    kvg_fill_kind fill;
    float stroke_width;
    float translate_x;
} expected_path;

static void * api_buffer;
static expected_path scene[SCENE_PATHS];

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

    // fills, strokes, both, transform and style changes, and implicit layers
    // (fill + stroke with a mix or opacity), whose none entries sit between
    // the paths in the coverage stream
    float translate_x = 0.0f;
    for (int i = 0; i < SCENE_PATHS; i++)
    {
        const kvg_fill_kind fill = i % 3 == 2 ? kvg_fill_none : (i % 5 == 0 ? kvg_fill_even_odd : kvg_fill_non_zero);
        const float width = (i % 3 == 0) ? 0.0f : 1.0f + (float)(i % 4);
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(fill));
        const kvg_stroke stroke = { .width = width };
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&stroke));
        if (i % 7 == 0)
        {
            TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(1.0f, 0.0f));
            translate_x += 1.0f;
        }
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_mix(i % 11 == 1 ? kvg_mix_multiply : kvg_mix_normal));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_opacity(i % 13 == 4 ? 0.5f : 1.0f));
        scene[i] = (expected_path){ .fill = fill, .stroke_width = width, .translate_x = translate_x };

        const float x = (float)i;
        TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(x, 0.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x + 1.0f, 0.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x + 1.0f, 1.0f));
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
    const kvg_encoder * const encoder = &kvg_get_api()->encoder;
    const kvg_size tags_n = encoder->coverage_tags.len;
    TEST_ASSERT_TRUE(tags_n > KVG__COVERAGE_TAG_SCAN_TAGS_PER_WG * 2);
    TEST_ASSERT_EQUAL_UINT32(SCENE_PATHS, encoder->paths_n);

    const kvg_u32 words_n = kvg__coverage_tag_prefix_tag_words_n((unsigned)tags_n);
    kvg_u32 * const words = malloc(words_n * sizeof(kvg_u32));
    TEST_ASSERT_NOT_NULL(words);
    // garbage the packer must overwrite, padding included
    memset(words, 0xa5, words_n * sizeof(kvg_u32));
    kvg__encoder_pack_coverage_tags(encoder, words);

    const kvg_u8 * const bytes = (const kvg_u8 *)words;
    for (kvg_size i = 0; i < tags_n; i++)
    {
        TEST_ASSERT_EQUAL_HEX8(*kvg__coverage_tags_get(&encoder->coverage_tags, i), bytes[i]);
    }
    for (kvg_size i = tags_n; i < (kvg_size)words_n * 4u; i++)
    {
        TEST_ASSERT_EQUAL_HEX8_MESSAGE(0, bytes[i], "padding not zero");
    }

    kvg__coverage_monoid * const monoids = gpu_scan(words, tags_n);

    // What the later stages read: each entry's lanes must land on the
    // transform and style it was drawn with, and its path.
    kvg__coverage_monoid expected = { 0 };
    kvg_size path_i = 0;
    kvg_size none_n = 0;
    kvg__coverage_monoid fill_m = { 0 };
    for (kvg_size i = 0; i < tags_n; i++)
    {
        const kvg_u8 tag = bytes[i];
        const kvg__coverage_monoid m = kvg__coverage_tag_prefix_tag_monoid(words, monoids, (unsigned)i);
        const kvg__coverage_monoid inclusive = kvg__coverage_tag_prefix_tag_monoid_inclusive(words, monoids, (unsigned)i);
        assert_monoid_equal(expected, m, i);
        expected = kvg__coverage_monoid_combine(expected, reference_tag_monoid(tag));

        const kvg_u32 kind = tag & kvg__coverage_tag_kind_mask;
        if (kind == kvg__coverage_tag_none)
        {
            TEST_ASSERT_EQUAL_HEX8(0, tag);
            none_n++;
            continue;
        }
        TEST_ASSERT_EQUAL_UINT32(kvg__coverage_tag_path, kind);

        const kvg_bool previous = (tag & kvg__coverage_tag_previous) != 0;
        if (previous)
        {
            // the stroke of the fill just before: same path and transform
            TEST_ASSERT_TRUE(i > 0);
            TEST_ASSERT_EQUAL_UINT32(fill_m.path_index + 1, m.path_index);
            TEST_ASSERT_EQUAL_UINT32(fill_m.transform_index, inclusive.transform_index);
        }
        else
        {
            // the path index counts only the paths: none entries don't move it
            TEST_ASSERT_EQUAL_UINT32(path_i, m.path_index);
            path_i++;
        }
        const expected_path * const p = &scene[path_i - 1];

        // the transform in effect: the scene only translates
        TEST_ASSERT_TRUE(inclusive.transform_index >= 1);
        TEST_ASSERT_TRUE(inclusive.transform_index <= encoder->transforms.len);
        const kvg_transform * const t = kvg__transforms_get(&encoder->transforms, inclusive.transform_index - 1);
        float x = 0.0f, y = 0.0f;
        kvg_transform_apply_xy(t, &x, &y);
        TEST_ASSERT_EQUAL_FLOAT(p->translate_x, x);

        if (tag & kvg__coverage_tag_fill)
        {
            TEST_ASSERT_TRUE(p->fill != kvg_fill_none);
            TEST_ASSERT_TRUE(inclusive.fill_style_index >= 1);
            const kvg__style * const style = kvg__styles_get(&encoder->fill_styles, inclusive.fill_style_index - 1);
            const kvg_u32 even_odd = p->fill == kvg_fill_even_odd ? kvg__style_fill_kind_even_odd : 0;
            TEST_ASSERT_EQUAL_HEX32(even_odd, style->flags & kvg__style_fill_kind_even_odd);
            fill_m = (kvg__coverage_monoid){ .path_index = m.path_index, .transform_index = inclusive.transform_index };
        }
        else
        {
            TEST_ASSERT_TRUE(tag & kvg__coverage_tag_stroke);
            TEST_ASSERT_TRUE(p->stroke_width > 0.0f);
            TEST_ASSERT_TRUE(inclusive.stroke_style_index >= 1);
            const kvg__style * const style = kvg__styles_get(&encoder->stroke_styles, inclusive.stroke_style_index - 1);
            TEST_ASSERT_EQUAL_FLOAT(p->stroke_width, style->line_width);
        }
    }

    // implicit layers were drawn, so paths are separated by none entries
    TEST_ASSERT_TRUE(none_n > 0);

    // the totals are the encoder's counts
    TEST_ASSERT_EQUAL_UINT32(encoder->paths_n, expected.path_index);
    TEST_ASSERT_EQUAL_UINT32(encoder->transforms.len, expected.transform_index);
    TEST_ASSERT_EQUAL_UINT32(encoder->fill_styles.len, expected.fill_style_index);
    TEST_ASSERT_EQUAL_UINT32(encoder->stroke_styles.len, expected.stroke_style_index);
    TEST_ASSERT_EQUAL_UINT32(0, expected.data_offset);

    free(monoids);
    free(words);
    free_scene();
}

/************** main ****************/

static void run_all(void)
{
    RUN_TEST(test_single_tag);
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
    RUN_TEST(test_word_monoid_sums_four_tags_without_carries);
    RUN_TEST(test_data_size_per_kind);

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
