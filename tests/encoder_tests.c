#include "unity.h"
#include "unity_internals.h"

#ifndef KOIVG_IMPLEMENTATION
#   define KOIVG_IMPLEMENTATION
#endif
#define MEMS_IMPLEMENTATION
#define HWDS_IMPLEMENTATION

#include "koivg.h"

#include <math.h>
#include <stdlib.h>

// Drives the public path API (begin_frame/set_fill/set_stroke/begin_path/...
// /end_path) and checks the streams the encoder produces: path tags, points,
// coverage tags, transforms and the fill and stroke style lists. Paths link
// to their styles and transforms through the coverage stream.

static void * api_buffer;
static kvg_api * api;

// the stroke the tests edit field by field and hand to kvg_set_stroke
static kvg_stroke stroke;

enum
{
    LINE = kvg__path_tag_line_to,
    START = kvg__path_tag_subpath_start,
    END = kvg__path_tag_subpath_end,
    CLOSED = kvg__path_tag_subpath_closed,
    PATH = kvg__path_tag_path,
};

// the tags of one closed triangle (see triangle())
#define TRI LINE | START | CLOSED, LINE, LINE | END

// coverage tag bits
enum
{
    CPATH = kvg__coverage_tag_path,
    FILL = kvg__coverage_tag_fill,
    STROKE = kvg__coverage_tag_stroke,
    STYLE = kvg__coverage_tag_style,
    PREV = kvg__coverage_tag_previous,
    XFORM = kvg__coverage_tag_transform,
};

void setUp(void)
{
    const kvg_options options = {
        .path_capacity = 64 * 1024,
        .frame_capacity = 1024 * 1024,
        .max_scopes = 16,
    };

    kvg_size required_size = 0;
    TEST_ASSERT_EQUAL(kvg_alloc, kvg_api_init(&api, &options, 0, KVG_NULL, &required_size));
    api_buffer = malloc(required_size);
    TEST_ASSERT_NOT_NULL(api_buffer);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_api_init(&api, &options, required_size, api_buffer, &required_size));
    kvg_set_api(api);
    stroke = (kvg_stroke){ 0 };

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

static kvg__scope * scope(void)
{
    return kvg__api_get_current_scope();
}

static void set_fill(const kvg_fill_kind fill)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(fill));
}

static void apply_stroke(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&stroke));
}

static void set_stroke_width(const float width)
{
    stroke.width = width;
    apply_stroke();
}

// a closed triangle at (x, 0): 3 tags, 4 points
static void triangle(const float x)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(x, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x + 1.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x + 1.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
}

static kvg__path_tag tag_at(const kvg_size i)
{
    const kvg__path_tag * const tag = kvg__path_tags_get(&api->encoder.path_tags, i);
    TEST_ASSERT_NOT_NULL(tag);
    return *tag;
}

static kvg__coverage_tag coverage_at(const kvg_size i)
{
    const kvg__coverage_tag * const tag = kvg__coverage_tags_get(&api->encoder.coverage_tags, i);
    TEST_ASSERT_NOT_NULL(tag);
    return *tag;
}

static kvg__style fill_style_at(const kvg_size i)
{
    const kvg__style * const style = kvg__styles_get(&api->encoder.fill_styles, i);
    TEST_ASSERT_NOT_NULL(style);
    return *style;
}

static kvg__style stroke_style_at(const kvg_size i)
{
    const kvg__style * const style = kvg__styles_get(&api->encoder.stroke_styles, i);
    TEST_ASSERT_NOT_NULL(style);
    return *style;
}

static kvg_size fill_styles_n(void)
{
    return api->encoder.fill_styles.len;
}

static kvg_size stroke_styles_n(void)
{
    return api->encoder.stroke_styles.len;
}

static kvg_transform transform_at(const kvg_size i)
{
    const kvg_transform * const transform = kvg__transforms_get(&api->encoder.transforms, i);
    TEST_ASSERT_NOT_NULL(transform);
    return *transform;
}

static void assert_tags(const kvg_u8 * const expected, const kvg_size n)
{
    TEST_ASSERT_EQUAL_UINT64(n, api->encoder.path_tags.len);
    for (kvg_size i = 0; i < n; i++)
    {
        TEST_ASSERT_EQUAL_HEX8_MESSAGE(expected[i], tag_at(i), "tag mismatch");
    }
}

#define ASSERT_TAGS(...) do { \
    const kvg_u8 expected_[] = { __VA_ARGS__ }; \
    assert_tags(expected_, sizeof(expected_) / sizeof(expected_[0])); \
} while (0)

static void assert_coverage(const kvg_u8 * const expected, const kvg_size n)
{
    TEST_ASSERT_EQUAL_UINT64(n, api->encoder.coverage_tags.len);
    for (kvg_size i = 0; i < n; i++)
    {
        TEST_ASSERT_EQUAL_HEX8_MESSAGE(expected[i], coverage_at(i), "coverage tag mismatch");
    }
}

#define ASSERT_COVERAGE(...) do { \
    const kvg_u8 expected_[] = { __VA_ARGS__ }; \
    assert_coverage(expected_, sizeof(expected_) / sizeof(expected_[0])); \
} while (0)

static void assert_empty_encoding(void)
{
    TEST_ASSERT_EQUAL_UINT64(0, api->encoder.path_tags.len);
    TEST_ASSERT_EQUAL_UINT64(0, api->encoder.points.len);
    TEST_ASSERT_EQUAL_UINT64(0, api->encoder.transforms.len);
    TEST_ASSERT_EQUAL_UINT64(0, api->encoder.coverage_tags.len);
    TEST_ASSERT_EQUAL_UINT64(0, fill_styles_n());
    TEST_ASSERT_EQUAL_UINT64(0, stroke_styles_n());
    TEST_ASSERT_EQUAL_UINT64(0, api->encoder.paths_n);
}

static void assert_transform_equal(const kvg_transform expected, const kvg_transform actual)
{
    for (int i = 0; i < 6; i++)
    {
        TEST_ASSERT_EQUAL_FLOAT(expected.c[i], actual.c[i]);
    }
}

static kvg_bool is_stroke_style(const kvg__style style)
{
    return (style.flags & kvg__style_kind_stroke) != 0;
}

static kvg_transform translation(const float x, const float y)
{
    kvg_transform transform = KVG_IDENTITY;
    kvg_transform_translate(&transform, x, y);
    return transform;
}

// Invariants that hold for any encoding, checked after every test that
// encodes something.
static void assert_stream_invariants(void)
{
    const kvg__encoder * const encoder = &api->encoder;

    kvg_size path_n = 0;
    kvg_size point_n = 0;

    for (kvg_size i = 0; i < encoder->path_tags.len; i++)
    {
        const kvg_u32 tag = tag_at(i);
        const kvg_u32 seg = tag & kvg__path_tag_segment_mask;
        const kvg_u32 end = (tag >> 3u) & 1u;

        // the path stream is geometry only: markers carry no other bits
        if (tag & PATH)
        {
            TEST_ASSERT_EQUAL_HEX8_MESSAGE(PATH, tag, "PATH marker with other bits");
            path_n++;
        }
        else
        {
            TEST_ASSERT_TRUE_MESSAGE(seg != 0, "tag that is neither a marker nor a segment");
        }

        TEST_ASSERT_EQUAL_UINT32_MESSAGE(
            0,
            tag & (kvg__path_tag_reserved0 | kvg__path_tag_reserved1),
            "reserved bits set"
        );

        // matches the GPU point lane (masked, though markers no longer set END)
        point_n += seg + (end & (seg != 0));
    }

    TEST_ASSERT_EQUAL_UINT64_MESSAGE(encoder->paths_n, path_n, "paths_n != PATH markers");
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(encoder->points.len, point_n, "points != point lane");

    // dedupe can only remove: at most one transform per path, and every
    // path has a transform
    TEST_ASSERT_TRUE_MESSAGE(encoder->transforms.len <= path_n, "more transforms than paths");
    TEST_ASSERT_EQUAL_MESSAGE(path_n > 0, encoder->transforms.len > 0, "paths without a transform");

    // coverage stream
    kvg_size coverage_path_n = 0;
    kvg_size fill_style_n = 0;
    kvg_size stroke_style_n = 0;
    kvg_size transform_n = 0;

    for (kvg_size i = 0; i < encoder->coverage_tags.len; i++)
    {
        const kvg_u32 tag = coverage_at(i);
        const kvg_u32 kind = tag & kvg__coverage_tag_kind_mask;
        const kvg_bool is_fill = (tag & FILL) != 0;
        const kvg_bool is_stroke = (tag & STROKE) != 0;

        if (kind == kvg__coverage_tag_none)
        {
            TEST_ASSERT_EQUAL_HEX8_MESSAGE(0, tag, "none entry with bits");
            continue;
        }

        TEST_ASSERT_TRUE_MESSAGE(is_fill != is_stroke, "entry must be exactly one of fill or stroke");

        if (tag & PREV)
        {
            TEST_ASSERT_TRUE_MESSAGE(is_stroke, "PREVIOUS on a fill");
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, tag & XFORM, "TRANSFORM on a PREVIOUS entry");
            TEST_ASSERT_TRUE_MESSAGE(i > 0, "PREVIOUS on the first entry");
            const kvg_u32 prev = coverage_at(i - 1);
            TEST_ASSERT_TRUE_MESSAGE((prev & FILL) != 0, "PREVIOUS after a non-fill");
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(kind, prev & kvg__coverage_tag_kind_mask, "PREVIOUS after another kind");
        }

        if (kind == kvg__coverage_tag_path && !(tag & PREV)) coverage_path_n++;

        // the first entry of each list needs its STYLE (index would be -1)
        if (is_fill && fill_style_n == 0) TEST_ASSERT_TRUE_MESSAGE(tag & STYLE, "first fill without STYLE");
        if (is_stroke && stroke_style_n == 0) TEST_ASSERT_TRUE_MESSAGE(tag & STYLE, "first stroke without STYLE");
        if (transform_n == 0) TEST_ASSERT_TRUE_MESSAGE(tag & XFORM, "first entry without TRANSFORM");

        if ((tag & STYLE) && is_fill) fill_style_n++;
        if ((tag & STYLE) && is_stroke) stroke_style_n++;
        if (tag & XFORM) transform_n++;
    }

    TEST_ASSERT_EQUAL_UINT64_MESSAGE(path_n, coverage_path_n, "path entries != PATH markers");
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(encoder->fill_styles.len, fill_style_n, "fill STYLE bits != fill styles");
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(encoder->stroke_styles.len, stroke_style_n, "stroke STYLE bits != stroke styles");
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(encoder->transforms.len, transform_n, "TRANSFORM bits != transforms");

    for (kvg_size i = 0; i < encoder->fill_styles.len; i++)
    {
        TEST_ASSERT_FALSE_MESSAGE(is_stroke_style(fill_style_at(i)), "stroke style in the fill list");
    }
    for (kvg_size i = 0; i < encoder->stroke_styles.len; i++)
    {
        TEST_ASSERT_TRUE_MESSAGE(is_stroke_style(stroke_style_at(i)), "fill style in the stroke list");
    }
}

/************** markers ****************/

void test_fill_path(void)
{
    set_fill(kvg_fill_non_zero);
    triangle(0.0f);

    ASSERT_TAGS(PATH, TRI);
    ASSERT_COVERAGE(CPATH | FILL | STYLE | XFORM);
    TEST_ASSERT_EQUAL_UINT64(4, api->encoder.points.len);
    TEST_ASSERT_EQUAL_UINT64(1, api->encoder.paths_n);
    TEST_ASSERT_EQUAL_UINT64(1, fill_styles_n());
    TEST_ASSERT_EQUAL_UINT64(0, stroke_styles_n());
    TEST_ASSERT_EQUAL_HEX32(kvg__style_kind_fill | kvg__style_fill_kind_non_zero, fill_style_at(0).flags);
    assert_stream_invariants();
}

void test_stroke_path(void)
{
    set_stroke_width(2.0f);
    triangle(0.0f);

    ASSERT_TAGS(PATH, TRI);
    // a stroke-only path has no fill to refer to: no PREVIOUS, and it
    // carries the transform itself
    ASSERT_COVERAGE(CPATH | STROKE | STYLE | XFORM);
    TEST_ASSERT_EQUAL_UINT64(0, fill_styles_n());
    TEST_ASSERT_EQUAL_UINT64(1, stroke_styles_n());
    TEST_ASSERT_EQUAL_FLOAT(2.0f, stroke_style_at(0).line_width);
    assert_stream_invariants();
}

void test_fill_and_stroke_path_shares_geometry(void)
{
    set_fill(kvg_fill_even_odd);
    set_stroke_width(2.0f);
    triangle(0.0f);

    // one copy of the segments serves both the fill and the stroke
    ASSERT_TAGS(PATH, TRI);
    TEST_ASSERT_EQUAL_UINT64(4, api->encoder.points.len);

    // fill then stroke; the stroke is PREVIOUS and shares the fill's
    // transform
    ASSERT_COVERAGE(
        CPATH | FILL | STYLE | XFORM,
        CPATH | STROKE | STYLE | PREV
    );
    TEST_ASSERT_EQUAL_UINT64(1, fill_styles_n());
    TEST_ASSERT_EQUAL_UINT64(1, stroke_styles_n());
    TEST_ASSERT_EQUAL_HEX32(kvg__style_kind_fill | kvg__style_fill_kind_even_odd, fill_style_at(0).flags);
    TEST_ASSERT_EQUAL_FLOAT(2.0f, stroke_style_at(0).line_width);
    assert_stream_invariants();
}

/************** dropped paths ****************/

void test_unstyled_path_is_dropped(void)
{
    triangle(0.0f);
    assert_empty_encoding();
}

void test_empty_path_is_dropped(void)
{
    set_fill(kvg_fill_non_zero);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
    assert_empty_encoding();
}

void test_move_to_only_path_is_dropped(void)
{
    set_fill(kvg_fill_non_zero);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(1.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
    assert_empty_encoding();
}

void test_dropped_path_does_not_disturb_next_path(void)
{
    triangle(0.0f);
    set_fill(kvg_fill_non_zero);
    triangle(5.0f);

    ASSERT_TAGS(PATH, TRI);
    ASSERT_COVERAGE(CPATH | FILL | STYLE | XFORM);
    TEST_ASSERT_EQUAL_FLOAT(5.0f, kvg__points_get(&api->encoder.points, 0)->x);
    assert_stream_invariants();
}

/************** style dedupe ****************/

void test_same_styles_are_pushed_once(void)
{
    set_fill(kvg_fill_non_zero);
    set_stroke_width(2.0f);
    triangle(0.0f);
    triangle(5.0f);
    triangle(10.0f);

    ASSERT_TAGS(
        PATH, TRI,
        PATH, TRI,
        PATH, TRI
    );
    ASSERT_COVERAGE(
        CPATH | FILL | STYLE | XFORM, CPATH | STROKE | STYLE | PREV,
        CPATH | FILL,                 CPATH | STROKE | PREV,
        CPATH | FILL,                 CPATH | STROKE | PREV
    );
    TEST_ASSERT_EQUAL_UINT64(1, fill_styles_n());
    TEST_ASSERT_EQUAL_UINT64(1, stroke_styles_n());
    assert_stream_invariants();
}

void test_changed_stroke_pushes_only_the_stroke(void)
{
    set_fill(kvg_fill_non_zero);
    set_stroke_width(2.0f);
    triangle(0.0f);
    triangle(5.0f);
    set_stroke_width(3.0f);
    triangle(10.0f);

    // the lists dedupe independently: the unchanged fill is not pushed again
    ASSERT_COVERAGE(
        CPATH | FILL | STYLE | XFORM, CPATH | STROKE | STYLE | PREV,
        CPATH | FILL,                 CPATH | STROKE | PREV,
        CPATH | FILL,                 CPATH | STROKE | STYLE | PREV
    );
    TEST_ASSERT_EQUAL_UINT64(1, fill_styles_n());
    TEST_ASSERT_EQUAL_UINT64(2, stroke_styles_n());
    TEST_ASSERT_EQUAL_FLOAT(2.0f, stroke_style_at(0).line_width);
    TEST_ASSERT_EQUAL_FLOAT(3.0f, stroke_style_at(1).line_width);
    assert_stream_invariants();
}

void test_changed_fill_rule_pushes_only_the_fill(void)
{
    set_fill(kvg_fill_non_zero);
    set_stroke_width(2.0f);
    triangle(0.0f);
    set_fill(kvg_fill_even_odd);
    triangle(5.0f);

    ASSERT_COVERAGE(
        CPATH | FILL | STYLE | XFORM, CPATH | STROKE | STYLE | PREV,
        CPATH | FILL | STYLE,         CPATH | STROKE | PREV
    );
    TEST_ASSERT_EQUAL_UINT64(2, fill_styles_n());
    TEST_ASSERT_EQUAL_UINT64(1, stroke_styles_n());
    TEST_ASSERT_EQUAL_HEX32(kvg__style_kind_fill | kvg__style_fill_kind_even_odd, fill_style_at(1).flags);
    assert_stream_invariants();
}

void test_changed_join_and_caps_push(void)
{
    set_stroke_width(2.0f);
    triangle(0.0f);
    stroke.join = kvg_join_round;
    apply_stroke();
    triangle(5.0f);
    stroke.start_cap = kvg_cap_square;
    apply_stroke();
    triangle(10.0f);
    stroke.end_cap = kvg_cap_round;
    apply_stroke();
    triangle(15.0f);
    stroke.join = kvg_join_miter;
    stroke.miter_limit = 4.0f;
    apply_stroke();
    triangle(20.0f);
    stroke.miter_limit = 8.0f;
    apply_stroke();
    triangle(25.0f);

    // every change is a new stroke style, distinct from the one before
    TEST_ASSERT_EQUAL_UINT64(6, stroke_styles_n());
    TEST_ASSERT_EQUAL_UINT64(6, api->encoder.coverage_tags.len);
    for (kvg_size i = 0; i < 6; i++)
    {
        TEST_ASSERT_TRUE(coverage_at(i) & STYLE);
        if (i > 0) TEST_ASSERT_FALSE(kvg__style_equal(stroke_style_at(i - 1), stroke_style_at(i)));
    }
    TEST_ASSERT_EQUAL_HEX32(
        kvg__style_join_miter,
        stroke_style_at(4).flags & kvg__style_join_mask
    );
    assert_stream_invariants();
}

void test_stroke_cache_survives_fill_only_paths(void)
{
    set_fill(kvg_fill_non_zero);
    set_stroke_width(2.0f);
    triangle(0.0f);
    // same fill, now alone
    set_stroke_width(0.0f);
    triangle(5.0f);
    // the same stroke again: still the last stroke style, so not pushed
    set_stroke_width(2.0f);
    triangle(10.0f);

    ASSERT_COVERAGE(
        CPATH | FILL | STYLE | XFORM, CPATH | STROKE | STYLE | PREV,
        CPATH | FILL,
        CPATH | FILL,                 CPATH | STROKE | PREV
    );
    TEST_ASSERT_EQUAL_UINT64(1, fill_styles_n());
    TEST_ASSERT_EQUAL_UINT64(1, stroke_styles_n());
    assert_stream_invariants();
}

void test_fill_only_and_stroke_only_use_separate_lists(void)
{
    set_fill(kvg_fill_non_zero);
    triangle(0.0f);
    set_fill(kvg_fill_none);
    set_stroke_width(2.0f);
    triangle(5.0f);

    ASSERT_TAGS(PATH, TRI, PATH, TRI);
    // the stroke-only path follows a fill of another path: no PREVIOUS
    ASSERT_COVERAGE(
        CPATH | FILL | STYLE | XFORM,
        CPATH | STROKE | STYLE
    );
    TEST_ASSERT_EQUAL_UINT64(1, fill_styles_n());
    TEST_ASSERT_EQUAL_UINT64(1, stroke_styles_n());
    assert_stream_invariants();
}

void test_dedupe_spans_transform_changes(void)
{
    set_fill(kvg_fill_non_zero);
    triangle(0.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(10.0f, 0.0f));
    triangle(0.0f);

    ASSERT_TAGS(PATH, TRI, PATH, TRI);
    ASSERT_COVERAGE(
        CPATH | FILL | STYLE | XFORM,
        CPATH | FILL | XFORM
    );
    TEST_ASSERT_EQUAL_UINT64(1, fill_styles_n());
    TEST_ASSERT_EQUAL_UINT64(2, api->encoder.transforms.len);
    assert_stream_invariants();
}

/************** transforms ****************/

void test_same_transform_is_pushed_once(void)
{
    set_fill(kvg_fill_non_zero);
    triangle(0.0f);
    triangle(5.0f);

    ASSERT_TAGS(PATH, TRI, PATH, TRI);
    ASSERT_COVERAGE(
        CPATH | FILL | STYLE | XFORM,
        CPATH | FILL
    );
    TEST_ASSERT_EQUAL_UINT64(1, api->encoder.transforms.len);
    assert_transform_equal((kvg_transform)KVG_IDENTITY, transform_at(0));
    assert_stream_invariants();
}

void test_changed_transform_is_pushed(void)
{
    set_fill(kvg_fill_non_zero);
    triangle(0.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(3.0f, 4.0f));
    triangle(0.0f);

    TEST_ASSERT_EQUAL_UINT64(2, api->encoder.transforms.len);
    assert_transform_equal((kvg_transform)KVG_IDENTITY, transform_at(0));
    assert_transform_equal(translation(3.0f, 4.0f), transform_at(1));
    assert_stream_invariants();
}

void test_changed_transform_goes_on_the_fill_of_fill_and_stroke(void)
{
    set_fill(kvg_fill_non_zero);
    set_stroke_width(2.0f);
    triangle(0.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(3.0f, 4.0f));
    triangle(0.0f);

    ASSERT_COVERAGE(
        CPATH | FILL | STYLE | XFORM, CPATH | STROKE | STYLE | PREV,
        CPATH | FILL | XFORM,         CPATH | STROKE | PREV
    );
    TEST_ASSERT_EQUAL_UINT64(2, api->encoder.transforms.len);
    assert_stream_invariants();
}

void test_changed_transform_goes_on_a_stroke_only_path(void)
{
    set_stroke_width(2.0f);
    triangle(0.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(3.0f, 4.0f));
    triangle(0.0f);

    ASSERT_COVERAGE(
        CPATH | STROKE | STYLE | XFORM,
        CPATH | STROKE | XFORM
    );
    TEST_ASSERT_EQUAL_UINT64(2, api->encoder.transforms.len);
    assert_stream_invariants();
}

void test_transform_restored_by_pop_scope_is_pushed_again(void)
{
    set_fill(kvg_fill_non_zero);
    triangle(0.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(3.0f, 4.0f));
    triangle(0.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
    triangle(0.0f);

    // dedupe only compares against the last transform pushed
    ASSERT_TAGS(PATH, TRI, PATH, TRI, PATH, TRI);
    ASSERT_COVERAGE(
        CPATH | FILL | STYLE | XFORM,
        CPATH | FILL | XFORM,
        CPATH | FILL | XFORM
    );
    TEST_ASSERT_EQUAL_UINT64(3, api->encoder.transforms.len);
    assert_transform_equal((kvg_transform)KVG_IDENTITY, transform_at(2));
    assert_stream_invariants();
}

void test_transform_at_end_path_is_used(void)
{
    set_fill(kvg_fill_non_zero);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(0.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(1.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(3.0f, 4.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(1.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());

    TEST_ASSERT_EQUAL_UINT64(1, api->encoder.transforms.len);
    assert_transform_equal(translation(3.0f, 4.0f), transform_at(0));

    // points stay in local space: the GPU applies the transform
    const kvg_point * const p = kvg__points_get(&api->encoder.points, 2);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, p->x);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, p->y);
    assert_stream_invariants();
}

/************** setters ****************/

void test_nan_stroke_width_is_no_stroke(void)
{
    set_stroke_width(NAN);
    triangle(0.0f);
    assert_empty_encoding();

    // and doesn't add a stroke to a filled path
    set_fill(kvg_fill_non_zero);
    triangle(0.0f);
    ASSERT_TAGS(PATH, TRI);
    ASSERT_COVERAGE(CPATH | FILL | STYLE | XFORM);
    assert_stream_invariants();
}

void test_negative_stroke_width_is_no_stroke(void)
{
    set_stroke_width(-1.0f);
    triangle(0.0f);
    assert_empty_encoding();
}

void test_styles_set_inside_path_apply_at_end_path(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(0.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(1.0f, 0.0f));
    set_fill(kvg_fill_non_zero);
    set_stroke_width(2.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());

    ASSERT_TAGS(PATH, LINE | START | END);
    ASSERT_COVERAGE(
        CPATH | FILL | STYLE | XFORM,
        CPATH | STROKE | STYLE | PREV
    );
    assert_stream_invariants();
}

void test_pop_scope_restores_styles(void)
{
    set_fill(kvg_fill_non_zero);
    triangle(0.0f);

    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    set_fill(kvg_fill_even_odd);
    set_stroke_width(2.0f);
    triangle(5.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());

    triangle(10.0f);

    // back to non-zero fill only: pushed again, since dedupe only knows the
    // last fill style
    ASSERT_TAGS(
        PATH, TRI,
        PATH, TRI,
        PATH, TRI
    );
    ASSERT_COVERAGE(
        CPATH | FILL | STYLE | XFORM,
        CPATH | FILL | STYLE,         CPATH | STROKE | STYLE | PREV,
        CPATH | FILL | STYLE
    );
    TEST_ASSERT_EQUAL_UINT64(3, fill_styles_n());
    TEST_ASSERT_EQUAL_UINT64(1, stroke_styles_n());
    TEST_ASSERT_EQUAL_HEX32(
        kvg__style_kind_fill | kvg__style_fill_kind_non_zero,
        fill_style_at(2).flags
    );
    assert_stream_invariants();
}

void test_set_stroke_copies_dashes(void)
{
    float dashes[] = { 1.0f, 2.0f, 3.0f };
    stroke.width = 1.0f;
    stroke.dashes = dashes;
    stroke.dashes_len = 3;
    apply_stroke();

    // the caller's array can go away after the call
    dashes[0] = dashes[1] = dashes[2] = 0.0f;

    const kvg_stroke * const copy = &scope()->stroke;
    TEST_ASSERT_TRUE(copy->dashes != dashes);
    TEST_ASSERT_EQUAL_UINT64(3, copy->dashes_len);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, copy->dashes[0]);
    TEST_ASSERT_EQUAL_FLOAT(2.0f, copy->dashes[1]);
    TEST_ASSERT_EQUAL_FLOAT(3.0f, copy->dashes[2]);
}

/************** frames ****************/

void test_new_frame_starts_a_fresh_encoding(void)
{
    set_fill(kvg_fill_non_zero);
    set_stroke_width(2.0f);
    triangle(0.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());

    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    set_fill(kvg_fill_non_zero);
    set_stroke_width(2.0f);
    triangle(0.0f);

    // the style and transform caches reset with the frame
    ASSERT_TAGS(PATH, TRI);
    ASSERT_COVERAGE(
        CPATH | FILL | STYLE | XFORM,
        CPATH | STROKE | STYLE | PREV
    );
    TEST_ASSERT_EQUAL_UINT64(1, fill_styles_n());
    TEST_ASSERT_EQUAL_UINT64(1, stroke_styles_n());
    TEST_ASSERT_EQUAL_UINT64(1, api->encoder.transforms.len);
    TEST_ASSERT_EQUAL_UINT64(1, api->encoder.paths_n);
    assert_stream_invariants();
}

/************** mixed ****************/

void test_points_follow_paths_in_order(void)
{
    set_fill(kvg_fill_non_zero);
    triangle(0.0f);
    set_stroke_width(1.0f);
    triangle(5.0f);

    const kvg_point expected[] = {
        { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 0 },
        { 5, 0 }, { 6, 0 }, { 6, 1 }, { 5, 0 },
    };
    const kvg_size n = sizeof(expected) / sizeof(expected[0]);
    TEST_ASSERT_EQUAL_UINT64(n, api->encoder.points.len);
    for (kvg_size i = 0; i < n; i++)
    {
        const kvg_point * const p = kvg__points_get(&api->encoder.points, i);
        TEST_ASSERT_EQUAL_FLOAT(expected[i].x, p->x);
        TEST_ASSERT_EQUAL_FLOAT(expected[i].y, p->y);
    }
    assert_stream_invariants();
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_fill_path);
    RUN_TEST(test_stroke_path);
    RUN_TEST(test_fill_and_stroke_path_shares_geometry);

    RUN_TEST(test_unstyled_path_is_dropped);
    RUN_TEST(test_empty_path_is_dropped);
    RUN_TEST(test_move_to_only_path_is_dropped);
    RUN_TEST(test_dropped_path_does_not_disturb_next_path);

    RUN_TEST(test_same_styles_are_pushed_once);
    RUN_TEST(test_changed_stroke_pushes_only_the_stroke);
    RUN_TEST(test_changed_fill_rule_pushes_only_the_fill);
    RUN_TEST(test_changed_join_and_caps_push);
    RUN_TEST(test_stroke_cache_survives_fill_only_paths);
    RUN_TEST(test_fill_only_and_stroke_only_use_separate_lists);
    RUN_TEST(test_dedupe_spans_transform_changes);

    RUN_TEST(test_same_transform_is_pushed_once);
    RUN_TEST(test_changed_transform_is_pushed);
    RUN_TEST(test_changed_transform_goes_on_the_fill_of_fill_and_stroke);
    RUN_TEST(test_changed_transform_goes_on_a_stroke_only_path);
    RUN_TEST(test_transform_restored_by_pop_scope_is_pushed_again);
    RUN_TEST(test_transform_at_end_path_is_used);

    RUN_TEST(test_nan_stroke_width_is_no_stroke);
    RUN_TEST(test_negative_stroke_width_is_no_stroke);
    RUN_TEST(test_styles_set_inside_path_apply_at_end_path);
    RUN_TEST(test_pop_scope_restores_styles);
    RUN_TEST(test_set_stroke_copies_dashes);

    RUN_TEST(test_new_frame_starts_a_fresh_encoding);

    RUN_TEST(test_points_follow_paths_in_order);

    return UNITY_END();
}
