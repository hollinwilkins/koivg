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
// transforms and styles.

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
    T = kvg__path_tag_transform,
    STYLE = kvg__path_tag_style,

    // on PATH markers, the subpath start/end bits mean fill/stroke
    F = kvg__path_tag_subpath_start,
    S = kvg__path_tag_subpath_end,
};

// the tags of one closed triangle (see triangle())
#define TRI LINE | START | CLOSED, LINE, LINE | END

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
    const kvg__path_tag * const tag = kvg__path_tags_get(&api->encoder.tags, i);
    TEST_ASSERT_NOT_NULL(tag);
    return *tag;
}

static kvg__style style_at(const kvg_size i)
{
    const kvg__style * const style = kvg__styles_get(&api->encoder.styles, i);
    TEST_ASSERT_NOT_NULL(style);
    return *style;
}

static kvg_transform transform_at(const kvg_size i)
{
    const kvg_transform * const transform = kvg__transforms_get(&api->encoder.transforms, i);
    TEST_ASSERT_NOT_NULL(transform);
    return *transform;
}

static void assert_tags(const kvg_u8 * const expected, const kvg_size n)
{
    TEST_ASSERT_EQUAL_UINT64(n, api->encoder.tags.len);
    for (kvg_size i = 0; i < n; i++)
    {
        TEST_ASSERT_EQUAL_HEX8_MESSAGE(expected[i], tag_at(i), "tag mismatch");
    }
}

#define ASSERT_TAGS(...) do { \
    const kvg_u8 expected_[] = { __VA_ARGS__ }; \
    assert_tags(expected_, sizeof(expected_) / sizeof(expected_[0])); \
} while (0)

static void assert_empty_encoding(void)
{
    TEST_ASSERT_EQUAL_UINT64(0, api->encoder.tags.len);
    TEST_ASSERT_EQUAL_UINT64(0, api->encoder.points.len);
    TEST_ASSERT_EQUAL_UINT64(0, api->encoder.transforms.len);
    TEST_ASSERT_EQUAL_UINT64(0, api->encoder.styles.len);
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

/************** GPU-side resolution ****************/

// What the GPU derives for one path from the tag monoid alone.
typedef struct resolved_path
{
    kvg_bool is_fill;
    kvg_bool is_stroke;
    kvg_u32 transform_ix;
    kvg_u32 fill_style_ix;
    kvg_u32 stroke_style_ix;
} resolved_path;

// Mirrors the GPU monoid lanes over the tag stream, branchless like the shader:
//   transform_n += TRANSFORM
//   style_n     += STYLE * (fill + stroke)
// At the path's marker: transform = transform_n - 1, styles start at
// style_n - (fill + stroke) with fill first and stroke at base + fill.
static resolved_path resolve_path(const kvg_size path_ix)
{
    kvg_u32 transform_n = 0;
    kvg_u32 style_n = 0;
    kvg_u32 path_n = 0;

    for (kvg_size i = 0; i < api->encoder.tags.len; i++)
    {
        const kvg_u32 tag = tag_at(i);
        const kvg_u32 is_path = (tag >> 5u) & 1u;
        const kvg_u32 is_style = (tag >> 7u) & 1u;
        const kvg_u32 fill = (tag >> 2u) & 1u;
        const kvg_u32 stroke = (tag >> 3u) & 1u;

        transform_n += (tag >> 6u) & 1u;
        style_n += is_style * (fill + stroke);
        path_n += is_path;

        if (is_path && path_n - 1 == path_ix)
        {
            TEST_ASSERT_TRUE_MESSAGE(transform_n > 0, "path has no transform");
            const kvg_u32 base = style_n - (fill + stroke);
            return (resolved_path){
                .is_fill = fill != 0,
                .is_stroke = stroke != 0,
                .transform_ix = transform_n - 1,
                .fill_style_ix = base,
                .stroke_style_ix = base + fill,
            };
        }
    }

    TEST_FAIL_MESSAGE("path index out of range");
    return (resolved_path){ 0 };
}

// Invariants that hold for any encoding, checked after every test that
// encodes something.
static void assert_stream_invariants(void)
{
    const kvg__encoder * const encoder = &api->encoder;

    kvg_size path_n = 0;
    kvg_size transform_n = 0;
    kvg_size style_n = 0;
    kvg_size point_n = 0;

    for (kvg_size i = 0; i < encoder->tags.len; i++)
    {
        const kvg_u32 tag = tag_at(i);
        const kvg_u32 seg = tag & kvg__path_tag_segment_mask;
        const kvg_u32 fill = (tag >> 2u) & 1u;
        const kvg_u32 stroke = (tag >> 3u) & 1u;

        if (tag & PATH)
        {
            // a marker is not a segment and always has some coverage
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, seg, "PATH marker with a segment type");
            TEST_ASSERT_TRUE_MESSAGE(fill + stroke > 0, "PATH marker with neither fill nor stroke");
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, tag & CLOSED, "PATH marker with CLOSED");
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, tag & T, "PATH marker with TRANSFORM");
            path_n++;
        }
        else
        {
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, tag & STYLE, "STYLE outside a PATH marker");
        }

        if (tag & T)
        {
            TEST_ASSERT_EQUAL_HEX8_MESSAGE(T, tag, "TRANSFORM tag with other bits");
            transform_n++;
        }

        if (tag & STYLE) style_n += fill + stroke;

        // the point lane must ignore the fill/stroke bits on markers, which
        // share bits with subpath start/end: only count on segments
        const kvg_u32 is_seg = seg != 0;
        point_n += seg + (stroke & is_seg);
    }

    TEST_ASSERT_EQUAL_UINT64_MESSAGE(encoder->paths_n, path_n, "paths_n != PATH markers");
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(encoder->transforms.len, transform_n, "transforms != TRANSFORM tags");
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(encoder->styles.len, style_n, "styles != sum of STYLE group sizes");
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(encoder->points.len, point_n, "points != point lane");

    // every path resolves to styles of the right kind, in range
    for (kvg_size p = 0; p < path_n; p++)
    {
        const resolved_path r = resolve_path(p);
        TEST_ASSERT_TRUE(r.transform_ix < encoder->transforms.len);
        if (r.is_fill)
        {
            TEST_ASSERT_TRUE(r.fill_style_ix < encoder->styles.len);
            TEST_ASSERT_FALSE_MESSAGE(is_stroke_style(style_at(r.fill_style_ix)), "fill resolves to a stroke style");
        }
        if (r.is_stroke)
        {
            TEST_ASSERT_TRUE(r.stroke_style_ix < encoder->styles.len);
            TEST_ASSERT_TRUE_MESSAGE(is_stroke_style(style_at(r.stroke_style_ix)), "stroke resolves to a fill style");
        }
    }
}

/************** markers ****************/

void test_fill_path(void)
{
    set_fill(kvg_fill_non_zero);
    triangle(0.0f);

    ASSERT_TAGS(T, PATH | F | STYLE, TRI);
    TEST_ASSERT_EQUAL_UINT64(4, api->encoder.points.len);
    TEST_ASSERT_EQUAL_UINT64(1, api->encoder.paths_n);
    TEST_ASSERT_EQUAL_UINT64(1, api->encoder.styles.len);
    TEST_ASSERT_EQUAL_HEX32(kvg__style_kind_fill | kvg__style_fill_kind_non_zero, style_at(0).flags);
    assert_stream_invariants();
}

void test_stroke_path(void)
{
    set_stroke_width(2.0f);
    triangle(0.0f);

    ASSERT_TAGS(T, PATH | S | STYLE, TRI);
    TEST_ASSERT_EQUAL_UINT64(1, api->encoder.styles.len);
    TEST_ASSERT_TRUE(is_stroke_style(style_at(0)));
    TEST_ASSERT_EQUAL_FLOAT(2.0f, style_at(0).line_width);
    assert_stream_invariants();
}

void test_fill_and_stroke_path_shares_geometry(void)
{
    set_fill(kvg_fill_even_odd);
    set_stroke_width(2.0f);
    triangle(0.0f);

    // one copy of the segments serves both the fill and the stroke
    ASSERT_TAGS(T, PATH | F | S | STYLE, TRI);
    TEST_ASSERT_EQUAL_UINT64(4, api->encoder.points.len);

    // the group is fill then stroke
    TEST_ASSERT_EQUAL_UINT64(2, api->encoder.styles.len);
    TEST_ASSERT_EQUAL_HEX32(kvg__style_kind_fill | kvg__style_fill_kind_even_odd, style_at(0).flags);
    TEST_ASSERT_TRUE(is_stroke_style(style_at(1)));
    TEST_ASSERT_EQUAL_FLOAT(2.0f, style_at(1).line_width);

    const resolved_path r = resolve_path(0);
    TEST_ASSERT_EQUAL_UINT32(0, r.fill_style_ix);
    TEST_ASSERT_EQUAL_UINT32(1, r.stroke_style_ix);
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

    ASSERT_TAGS(T, PATH | F | STYLE, TRI);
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
        T, PATH | F | S | STYLE, TRI,
        PATH | F | S, TRI,
        PATH | F | S, TRI
    );
    TEST_ASSERT_EQUAL_UINT64(2, api->encoder.styles.len);

    for (kvg_size p = 0; p < 3; p++)
    {
        const resolved_path r = resolve_path(p);
        TEST_ASSERT_EQUAL_UINT32(0, r.fill_style_ix);
        TEST_ASSERT_EQUAL_UINT32(1, r.stroke_style_ix);
    }
    assert_stream_invariants();
}

void test_changed_stroke_pushes_whole_group(void)
{
    set_fill(kvg_fill_non_zero);
    set_stroke_width(2.0f);
    triangle(0.0f);
    triangle(5.0f);
    set_stroke_width(3.0f);
    triangle(10.0f);

    ASSERT_TAGS(
        T, PATH | F | S | STYLE, TRI,
        PATH | F | S, TRI,
        PATH | F | S | STYLE, TRI
    );
    // the unchanged fill is pushed again with the new stroke
    TEST_ASSERT_EQUAL_UINT64(4, api->encoder.styles.len);

    const resolved_path r = resolve_path(2);
    TEST_ASSERT_EQUAL_UINT32(2, r.fill_style_ix);
    TEST_ASSERT_EQUAL_UINT32(3, r.stroke_style_ix);
    TEST_ASSERT_EQUAL_FLOAT(3.0f, style_at(r.stroke_style_ix).line_width);
    assert_stream_invariants();
}

void test_changed_fill_rule_pushes(void)
{
    set_fill(kvg_fill_non_zero);
    triangle(0.0f);
    set_fill(kvg_fill_even_odd);
    triangle(5.0f);

    ASSERT_TAGS(T, PATH | F | STYLE, TRI, PATH | F | STYLE, TRI);
    TEST_ASSERT_EQUAL_HEX32(kvg__style_fill_kind_even_odd, style_at(resolve_path(1).fill_style_ix).flags);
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

    TEST_ASSERT_EQUAL_UINT64(6, api->encoder.styles.len);
    for (kvg_size p = 0; p < 6; p++)
    {
        TEST_ASSERT_EQUAL_UINT32(p, resolve_path(p).stroke_style_ix);
    }
    TEST_ASSERT_EQUAL_HEX32(
        kvg__style_join_miter,
        style_at(4).flags & kvg__style_join_mask
    );
    assert_stream_invariants();
}

void test_group_length_change_pushes(void)
{
    set_fill(kvg_fill_non_zero);
    set_stroke_width(2.0f);
    triangle(0.0f);
    // same fill as before, but now alone: a new group of one
    set_stroke_width(0.0f);
    triangle(5.0f);
    // back to fill + stroke: pushed again
    set_stroke_width(2.0f);
    triangle(10.0f);

    ASSERT_TAGS(
        T, PATH | F | S | STYLE, TRI,
        PATH | F | STYLE, TRI,
        PATH | F | S | STYLE, TRI
    );
    TEST_ASSERT_EQUAL_UINT64(5, api->encoder.styles.len);
    TEST_ASSERT_EQUAL_UINT32(2, resolve_path(1).fill_style_ix);
    TEST_ASSERT_EQUAL_UINT32(3, resolve_path(2).fill_style_ix);
    TEST_ASSERT_EQUAL_UINT32(4, resolve_path(2).stroke_style_ix);
    assert_stream_invariants();
}

void test_fill_only_and_stroke_only_do_not_alias(void)
{
    // both are groups of one, so only the style contents tell them apart
    set_fill(kvg_fill_non_zero);
    triangle(0.0f);
    set_fill(kvg_fill_none);
    set_stroke_width(2.0f);
    triangle(5.0f);

    ASSERT_TAGS(T, PATH | F | STYLE, TRI, PATH | S | STYLE, TRI);
    TEST_ASSERT_EQUAL_UINT64(2, api->encoder.styles.len);
    assert_stream_invariants();
}

void test_dedupe_spans_transform_changes(void)
{
    set_fill(kvg_fill_non_zero);
    triangle(0.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(10.0f, 0.0f));
    triangle(0.0f);

    ASSERT_TAGS(T, PATH | F | STYLE, TRI, T, PATH | F, TRI);
    TEST_ASSERT_EQUAL_UINT64(1, api->encoder.styles.len);
    assert_stream_invariants();
}

/************** transforms ****************/

void test_same_transform_is_pushed_once(void)
{
    set_fill(kvg_fill_non_zero);
    triangle(0.0f);
    triangle(5.0f);

    ASSERT_TAGS(T, PATH | F | STYLE, TRI, PATH | F, TRI);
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
    TEST_ASSERT_EQUAL_UINT32(0, resolve_path(0).transform_ix);
    TEST_ASSERT_EQUAL_UINT32(1, resolve_path(1).transform_ix);
    assert_transform_equal(translation(3.0f, 4.0f), transform_at(1));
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
    ASSERT_TAGS(T, PATH | F | STYLE, TRI, T, PATH | F, TRI, T, PATH | F, TRI);
    TEST_ASSERT_EQUAL_UINT32(2, resolve_path(2).transform_ix);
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
    ASSERT_TAGS(T, PATH | F | STYLE, TRI);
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

    ASSERT_TAGS(T, PATH | F | S | STYLE, LINE | START | END);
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

    // back to fill only: a new group, since dedupe only knows the last one
    ASSERT_TAGS(
        T, PATH | F | STYLE, TRI,
        PATH | F | S | STYLE, TRI,
        PATH | F | STYLE, TRI
    );
    TEST_ASSERT_EQUAL_HEX32(
        kvg__style_fill_kind_non_zero,
        style_at(resolve_path(2).fill_style_ix).flags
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
    ASSERT_TAGS(T, PATH | F | S | STYLE, TRI);
    TEST_ASSERT_EQUAL_UINT64(2, api->encoder.styles.len);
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
    RUN_TEST(test_changed_stroke_pushes_whole_group);
    RUN_TEST(test_changed_fill_rule_pushes);
    RUN_TEST(test_changed_join_and_caps_push);
    RUN_TEST(test_group_length_change_pushes);
    RUN_TEST(test_fill_only_and_stroke_only_do_not_alias);
    RUN_TEST(test_dedupe_spans_transform_changes);

    RUN_TEST(test_same_transform_is_pushed_once);
    RUN_TEST(test_changed_transform_is_pushed);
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
