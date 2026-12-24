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

// a frame whose paths draw only what each test sets (the default fill is
// nonzero)
static void begin_frame(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_none));
}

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

    begin_frame();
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

static kvg__draw_tag draw_tag_at(const kvg_size i)
{
    const kvg__draw_tag * const tag = kvg__draw_tags_get(&api->encoder.draw_tags, i);
    TEST_ASSERT_NOT_NULL(tag);
    return *tag;
}

// word k of draw i's paint
static kvg_u32 paint_word(const kvg_size draw_i, const kvg_size k)
{
    kvg_size offset = 0;
    for (kvg_size i = 0; i < draw_i; i++) offset += kvg__draw_tag_paint_size(draw_tag_at(i));
    TEST_ASSERT_TRUE(k < kvg__draw_tag_paint_size(draw_tag_at(draw_i)));

    const kvg_u32 * const word = kvg__draw_paints_get(&api->encoder.draw_paints, offset + k);
    TEST_ASSERT_NOT_NULL(word);
    return *word;
}

static kvg_color rgba(const float r, const float g, const float b, const float a)
{
    return (kvg_color){ .s = { r, g, b, a } };
}

static kvg_brush color_brush(const kvg_color color)
{
    return (kvg_brush){ .kind = kvg_brush_kind_color, .data.color = color };
}

// kvg__encoder_draw plus an empty path, as kvg_end_path always pairs them
static void draw(const kvg__draw_desc * const desc)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg__encoder_draw(&api->encoder, desc));

    const kvg__path_tags no_tags = { 0 };
    const kvg__points no_points = { 0 };
    TEST_ASSERT_EQUAL(kvg_ok, kvg__encoder_push_path(&api->encoder, &no_tags, &no_points));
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
    const kvg_encoder * const encoder = &api->encoder;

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

    // draw stream: draw i <-> coverage i
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(encoder->coverage_tags.len, encoder->draw_tags.len, "draws != coverage entries");

    kvg_size brush_transform_n = 0;
    kvg_size paint_n = 0;
    kvg_size layer_depth = 0;
    kvg_bool seen_shape = kvg_false;
    for (kvg_size i = 0; i < encoder->draw_tags.len; i++)
    {
        const kvg_u32 tag = draw_tag_at(i);
        const kvg_u32 kind = tag & kvg__draw_tag_kind_mask;
        const kvg_u32 mix = tag & kvg__draw_tag_mix_mask;
        const kvg_u32 compose = tag & kvg__draw_tag_compose_mask;
        const kvg_bool is_layer = kind == kvg__draw_tag_begin_layer || kind == kvg__draw_tag_end_layer;
        const kvg_bool has_coverage = (coverage_at(i) & kvg__coverage_tag_kind_mask) != kvg__coverage_tag_none;

        // a clip's begin has its coverage entry; other layers have none
        const kvg_bool clip_begin = kind == kvg__draw_tag_begin_layer && (tag & kvg__draw_tag_clip) != 0u;
        TEST_ASSERT_EQUAL_MESSAGE(
            has_coverage,
            (kind != kvg__draw_tag_none && !is_layer) || clip_begin,
            "draw kind disagrees with its coverage entry"
        );
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, tag & (0x00fffe00u & ~(kvg_u32)(kvg__draw_tag_backdrop | kvg__draw_tag_fast_clip | kvg__draw_tag_mask_clip)), "reserved draw tag bits set");
        if (!is_layer) TEST_ASSERT_FALSE_MESSAGE(tag & kvg__draw_tag_clip, "CLIP on a draw that isn't a layer");
        paint_n += kvg__draw_tag_paint_size(tag);

        // shapes only mix; compose is bounded by a layer
        if (!is_layer)
        {
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, compose, "compose on a draw that isn't a layer");
        }
        if (is_layer)
        {
            TEST_ASSERT_FALSE_MESSAGE(tag & kvg__draw_tag_opacity, "layer with OPACITY: its opacity is its begin's word");
        }
        if (kind == kvg__draw_tag_end_layer)
        {
            // the end names its begin, which has the same blend and clip bit
            const kvg_size begin = paint_word(i, 0);
            TEST_ASSERT_TRUE_MESSAGE(begin < i, "end_layer's begin after it");
            const kvg_u32 begin_tag = draw_tag_at(begin);
            TEST_ASSERT_EQUAL_HEX32_MESSAGE(
                kvg__draw_tag_begin_layer | (tag & ~kvg__draw_tag_kind_mask), begin_tag & ~(kvg_u32)kvg__draw_tag_backdrop, "end_layer's begin disagrees"
            );
        }
        if (kind == kvg__draw_tag_solid)
        {
            TEST_ASSERT_FALSE_MESSAGE(tag & kvg__draw_tag_opacity, "solid with OPACITY: it belongs in the alpha");
        }
        TEST_ASSERT_EQUAL_MESSAGE(
            is_layer || mix != 0 || kind == kvg__draw_tag_capture,
            (tag & kvg__draw_tag_coarse) != 0,
            "coarse bit disagrees with the mix, layer or capture"
        );

        if (kind == kvg__draw_tag_begin_layer) layer_depth++;
        if (kind == kvg__draw_tag_end_layer)
        {
            TEST_ASSERT_TRUE_MESSAGE(layer_depth > 0, "end_layer without begin_layer");
            layer_depth--;
        }

        // only shape draws use brush transforms; the first one must push
        if (is_layer || kind == kvg__draw_tag_none)
        {
            TEST_ASSERT_FALSE_MESSAGE(tag & kvg__draw_tag_brush_transform, "layer with BRUSH_TRANSFORM");
        }
        else if (!seen_shape)
        {
            TEST_ASSERT_TRUE_MESSAGE(tag & kvg__draw_tag_brush_transform, "first shape draw without BRUSH_TRANSFORM");
            seen_shape = kvg_true;
        }
        if (tag & kvg__draw_tag_brush_transform) brush_transform_n++;
    }
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(0, layer_depth, "unbalanced layers");
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(encoder->draw_paints.len, paint_n, "paint words != Σ paint sizes");
    TEST_ASSERT_EQUAL_UINT64_MESSAGE(
        encoder->brush_transforms.len,
        brush_transform_n,
        "BRUSH_TRANSFORM bits != brush transforms"
    );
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

// a frame's paths fill nonzero until told otherwise, as scriblz's and a
// canvas's do
void test_default_fill_is_nonzero(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
    TEST_ASSERT_EQUAL_UINT32(kvg_fill_non_zero, kvg__api_get_current_scope()->fill);
    triangle(0.0f);
    ASSERT_TAGS(PATH, TRI);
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

/************** dashes ****************/

static void set_dashes(const float * const dashes, const kvg_size n, const float offset)
{
    stroke.width = 1.0f;
    stroke.dashes = (float *)dashes;
    stroke.dashes_len = n;
    stroke.dash_offset = offset;
    apply_stroke();
}

static void assert_point(const kvg_size i, const float x, const float y)
{
    const kvg_point * const p = kvg__points_get(&api->encoder.points, i);
    TEST_ASSERT_NOT_NULL(p);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, x, p->x);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, y, p->y);
}

static void line(const float x0, const float x1)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(x0, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x1, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
}

// a closed 10x10 square from (0, 0), clockwise in y-down
static void square(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(0.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(10.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(10.0f, 10.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(0.0f, 10.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
}

void test_dashed_line(void)
{
    const float dashes[] = { 10.0f, 5.0f };
    set_dashes(dashes, 2, 0.0f);
    line(0.0f, 40.0f);

    ASSERT_TAGS(PATH, LINE | START | END, LINE | START | END, LINE | START | END);
    TEST_ASSERT_EQUAL_UINT64(6, api->encoder.points.len);
    assert_point(0, 0.0f, 0.0f);
    assert_point(1, 10.0f, 0.0f);
    assert_point(2, 15.0f, 0.0f);
    assert_point(3, 25.0f, 0.0f);
    assert_point(4, 30.0f, 0.0f);
    assert_point(5, 40.0f, 0.0f);
    ASSERT_COVERAGE(CPATH | STROKE | STYLE | XFORM);
    TEST_ASSERT_EQUAL_UINT64(1, api->encoder.paths_n);
    assert_stream_invariants();
}

void test_dash_offset_and_odd_count(void)
{
    // { 10 } is { 10, 10 }; 25 in: 5 left of a dash
    const float dashes[] = { 10.0f };
    set_dashes(dashes, 1, 25.0f);
    line(0.0f, 40.0f);

    ASSERT_TAGS(PATH, LINE | START | END, LINE | START | END, LINE | START | END);
    assert_point(0, 0.0f, 0.0f);
    assert_point(1, 5.0f, 0.0f);
    assert_point(2, 15.0f, 0.0f);
    assert_point(3, 25.0f, 0.0f);
    assert_point(4, 35.0f, 0.0f);
    assert_point(5, 40.0f, 0.0f);
    assert_stream_invariants();
}

void test_negative_dash_offset_wraps(void)
{
    const float dashes[] = { 10.0f, 5.0f };
    set_dashes(dashes, 2, -5.0f);
    line(0.0f, 20.0f);

    // -5 is 10 in: the gap first
    ASSERT_TAGS(PATH, LINE | START | END);
    assert_point(0, 5.0f, 0.0f);
    assert_point(1, 15.0f, 0.0f);
    assert_stream_invariants();
}

// the last dash of a closed subpath runs on into its first
void test_closed_dashes_join_at_the_start(void)
{
    const float dashes[] = { 5.0f, 5.0f };
    set_dashes(dashes, 2, 2.0f);
    square();

    // on [8, 13], [18, 23], [28, 33], then [38, 40] + [0, 3]
    ASSERT_TAGS(
        PATH,
        LINE | START, LINE | END,
        LINE | START, LINE | END,
        LINE | START, LINE | END,
        LINE | START, LINE | END
    );
    assert_point(0, 8.0f, 0.0f);
    assert_point(1, 10.0f, 0.0f);
    assert_point(2, 10.0f, 3.0f);
    assert_point(9, 0.0f, 2.0f);
    assert_point(10, 0.0f, 0.0f);
    assert_point(11, 3.0f, 0.0f);
    assert_stream_invariants();
}

void test_closed_subpath_in_one_dash_stays_closed(void)
{
    const float dashes[] = { 100.0f, 1.0f };
    set_dashes(dashes, 2, 0.0f);
    square();

    ASSERT_TAGS(PATH, LINE | START | CLOSED, LINE, LINE, LINE | END);
    assert_stream_invariants();
}

// the fill keeps the path, the stroke draws the dashes
void test_dashed_fill_and_stroke(void)
{
    set_fill(kvg_fill_non_zero);
    const float dashes[] = { 10.0f, 5.0f };
    set_dashes(dashes, 2, 0.0f);
    line(0.0f, 20.0f);

    ASSERT_TAGS(PATH, LINE | START | END, PATH, LINE | START | END, LINE | START | END);
    ASSERT_COVERAGE(CPATH | FILL | STYLE | XFORM, CPATH | STROKE | STYLE);
    TEST_ASSERT_EQUAL_UINT64(2, api->encoder.paths_n);
    assert_stream_invariants();
}

// a fill and its dashes under an opacity: one layer, as without dashes
void test_dashed_fill_and_stroke_share_a_layer(void)
{
    set_fill(kvg_fill_non_zero);
    const float dashes[] = { 10.0f, 5.0f };
    set_dashes(dashes, 2, 0.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_opacity(0.5f));
    line(0.0f, 20.0f);

    TEST_ASSERT_EQUAL_UINT64(4, api->encoder.draw_tags.len);
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_begin_layer, draw_tag_at(0) & kvg__draw_tag_begin_layer);
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_end_layer, draw_tag_at(3) & kvg__draw_tag_end_layer);
    assert_stream_invariants();
}

void test_zero_dashes_draw_solid(void)
{
    const float dashes[] = { 0.0f, 0.0f };
    set_dashes(dashes, 2, 0.0f);
    line(0.0f, 20.0f);

    ASSERT_TAGS(PATH, LINE | START | END);
    assert_point(0, 0.0f, 0.0f);
    assert_point(1, 20.0f, 0.0f);
    assert_stream_invariants();
}

void test_negative_dash_is_an_error(void)
{
    const float dashes[] = { 10.0f, -5.0f };
    set_dashes(dashes, 2, 0.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(0.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(20.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_error, kvg_end_path());
}

// zero-length dashes are dots under round caps, nothing under butt ones
void test_zero_length_dashes_are_dots(void)
{
    const float dashes[] = { 0.0f, 10.0f };
    stroke.start_cap = stroke.end_cap = kvg_cap_round;
    set_dashes(dashes, 2, 0.0f);
    line(0.0f, 20.0f);

    ASSERT_TAGS(PATH, LINE | START | END, LINE | START | END, LINE | START | END);
    assert_point(0, 0.0f, 0.0f);
    assert_point(2, 10.0f, 0.0f);
    assert_point(4, 20.0f, 0.0f);
    TEST_ASSERT_TRUE(kvg__points_get(&api->encoder.points, 1)->x > 0.0f);

    stroke.start_cap = stroke.end_cap = kvg_cap_butt;
    set_dashes(dashes, 2, 0.0f);
    const kvg_size tags = api->encoder.path_tags.len;
    line(0.0f, 20.0f);
    TEST_ASSERT_EQUAL_UINT64(tags, api->encoder.path_tags.len);
    assert_stream_invariants();
}

// a curve's dashes split it at its arc length: each piece the same curve
void test_dashed_cubic(void)
{
    const float dashes[] = { 5.0f, 5.0f };
    set_dashes(dashes, 2, 0.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(0.0f, 0.0f));
    // a straight cubic, evenly parameterized: its arc length is 30 t
    TEST_ASSERT_EQUAL(kvg_ok, kvg_cubic_to(10.0f, 0.0f, 20.0f, 0.0f, 30.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());

    const kvg_u8 cubic = kvg__path_tag_cubic_to;
    ASSERT_TAGS(PATH, cubic | START | END, cubic | START | END, cubic | START | END);
    assert_point(0, 0.0f, 0.0f);
    assert_point(1, 5.0f / 3.0f, 0.0f);
    assert_point(3, 5.0f, 0.0f);
    assert_point(4, 10.0f, 0.0f);
    assert_point(7, 15.0f, 0.0f);
    assert_stream_invariants();
}

/************** frames ****************/

void test_new_frame_starts_a_fresh_encoding(void)
{
    set_fill(kvg_fill_non_zero);
    set_stroke_width(2.0f);
    triangle(0.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());

    begin_frame();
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

/************** draws ****************/

void test_fill_and_stroke_get_one_draw_each(void)
{
    set_fill(kvg_fill_non_zero);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(1.0f, 0.0f, 0.0f, 1.0f)));
    set_stroke_width(2.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_color(rgba(0.0f, 0.0f, 1.0f, 0.5f)));
    triangle(0.0f);

    TEST_ASSERT_EQUAL_UINT64(2, api->encoder.draw_tags.len);
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_solid | kvg__draw_tag_brush_transform, draw_tag_at(0));
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_solid, draw_tag_at(1));

    // one word each: straight-alpha rgba8, red in the low byte
    TEST_ASSERT_EQUAL_UINT64(2, api->encoder.draw_paints.len);
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, paint_word(0, 0));
    // quantizing truncates: 0.5 -> 127
    TEST_ASSERT_EQUAL_HEX32(0x7fff0000u, paint_word(1, 0));
    assert_stream_invariants();
}

void test_default_brush_is_transparent(void)
{
    set_fill(kvg_fill_non_zero);
    triangle(0.0f);

    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_solid, draw_tag_at(0) & kvg__draw_tag_kind_mask);
    TEST_ASSERT_EQUAL_HEX32(0, paint_word(0, 0));
    assert_stream_invariants();
}

void test_color_follows_scope(void)
{
    set_fill(kvg_fill_non_zero);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(1.0f, 0.0f, 0.0f, 1.0f)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(0.0f, 1.0f, 0.0f, 1.0f)));
    triangle(0.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
    triangle(5.0f);

    TEST_ASSERT_EQUAL_HEX32(0xff00ff00u, paint_word(0, 0));
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, paint_word(1, 0));
    assert_stream_invariants();
}

void test_sdr_channels_are_clamped(void)
{
    set_fill(kvg_fill_non_zero);
    // negatives clamp to 0; quantizing truncates (0.5 -> 127)
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(-1.0f, 1.0f, 0.5f, 1.0f)));
    triangle(0.0f);

    TEST_ASSERT_FALSE(draw_tag_at(0) & kvg__draw_tag_hdr);
    TEST_ASSERT_EQUAL_HEX32(0xff7fff00u, paint_word(0, 0));
    assert_stream_invariants();
}

void test_hdr_color_uses_halves(void)
{
    set_fill(kvg_fill_non_zero);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(2.0f, 0.5f, 4.0f, 0.5f)));
    triangle(0.0f);

    // two words of f16: 2.0 = 0x4000, 0.5 = 0x3800, 4.0 = 0x4400
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_solid | kvg__draw_tag_hdr, draw_tag_at(0) & (kvg__draw_tag_kind_mask | kvg__draw_tag_hdr));
    TEST_ASSERT_EQUAL_UINT32(2, kvg__draw_tag_paint_size(draw_tag_at(0)));
    TEST_ASSERT_EQUAL_HEX32(0x4000u | 0x3800u << 16u, paint_word(0, 0));
    TEST_ASSERT_EQUAL_HEX32(0x4400u | 0x3800u << 16u, paint_word(0, 1));

    // any one channel above 1 makes it HDR; alpha is clamped to 1.
    // f16: 0.25 = 0x3400, 1.0 = 0x3c00
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(0.25f, 0.5f, 2.0f, 3.0f)));
    triangle(5.0f);
    TEST_ASSERT_TRUE(draw_tag_at(1) & kvg__draw_tag_hdr);
    TEST_ASSERT_EQUAL_HEX32(0x3400u | 0x3800u << 16u, paint_word(1, 0));
    TEST_ASSERT_EQUAL_HEX32(0x4000u | 0x3c00u << 16u, paint_word(1, 1));
    // NaN and negatives go to 0, huge values saturate at the largest f16
    // (0x7bff) rather than inf
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(-1.0f, 1.0e9f, NAN, 1.0f)));
    triangle(10.0f);
    TEST_ASSERT_TRUE(draw_tag_at(2) & kvg__draw_tag_hdr);
    TEST_ASSERT_EQUAL_HEX32(0x0000u | 0x7bffu << 16u, paint_word(2, 0));
    TEST_ASSERT_EQUAL_HEX32(0x0000u | 0x3c00u << 16u, paint_word(2, 1));
    // alpha above 1 alone makes it HDR too (as in scriblz)
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(0.25f, 0.5f, 0.5f, 2.0f)));
    triangle(15.0f);
    TEST_ASSERT_TRUE(draw_tag_at(3) & kvg__draw_tag_hdr);
    TEST_ASSERT_EQUAL_HEX32(0x3400u | 0x3800u << 16u, paint_word(3, 0));
    TEST_ASSERT_EQUAL_HEX32(0x3800u | 0x3c00u << 16u, paint_word(3, 1));

    // an SDR draw after HDR ones: one word, at the right offset
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(1.0f, 0.0f, 0.0f, 1.0f)));
    triangle(20.0f);
    TEST_ASSERT_FALSE(draw_tag_at(4) & kvg__draw_tag_hdr);
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, paint_word(4, 0));
    TEST_ASSERT_EQUAL_UINT64(9, api->encoder.draw_paints.len);
    assert_stream_invariants();
}

void test_rgba8_conversions(void)
{
    const kvg_rgba8 c = { .r = 0x12, .g = 0x34, .b = 0x56, .a = 0x78 };

    TEST_ASSERT_EQUAL_HEX32(0x78563412u, kvg_rgba8_pack(c));
    const kvg_rgba8 u = kvg_rgba8_unpack(0x78563412u);
    TEST_ASSERT_EQUAL_HEX8(0x12, u.r);
    TEST_ASSERT_EQUAL_HEX8(0x34, u.g);
    TEST_ASSERT_EQUAL_HEX8(0x56, u.b);
    TEST_ASSERT_EQUAL_HEX8(0x78, u.a);

    // every 8-bit value survives a round trip through a float color
    for (kvg_u32 v = 0; v < 256; v++)
    {
        const kvg_rgba8 x = { (kvg_u8)v, (kvg_u8)(255 - v), (kvg_u8)v, (kvg_u8)(255 - v) };
        TEST_ASSERT_EQUAL_HEX32(kvg_rgba8_pack(x), kvg_rgba8_pack(kvg_color_to_rgba8(kvg_rgba8_to_color(x))));
    }

    // pack_sdr is to_rgba8 + pack
    const kvg_color color = rgba(0.1f, 0.6f, -2.0f, 3.0f);
    TEST_ASSERT_EQUAL_HEX32(kvg_rgba8_pack(kvg_color_to_rgba8(color)), kvg_color_pack_sdr(color));
}

void test_normal_src_over_stays_on_the_fast_path(void)
{
    draw(&(kvg__draw_desc){
        .kind = kvg__coverage_tag_path,
        .transform = &(kvg_transform)KVG_IDENTITY,
        .opacity = 1.0f,
        .fill = kvg_fill_non_zero,
    });

    TEST_ASSERT_EQUAL_HEX32(0, draw_tag_at(0) & (kvg__draw_tag_blend_mask | kvg__draw_tag_coarse));
    assert_stream_invariants();
}

void test_mix_is_encoded_and_forces_coarse(void)
{
    draw(&(kvg__draw_desc){
        .kind = kvg__coverage_tag_path,
        .transform = &(kvg_transform)KVG_IDENTITY,
        .fill = kvg_fill_non_zero,
        .mix = kvg_mix_luminosity,
        .opacity = 1.0f,
    });
    draw(&(kvg__draw_desc){
        .kind = kvg__coverage_tag_path,
        .transform = &(kvg_transform)KVG_IDENTITY,
        .stroke = &(kvg_stroke){ .width = 1.0f },
        .mix = kvg_mix_multiply,
        .opacity = 1.0f,
    });

    // a single entry keeps its mix inline: no layer
    TEST_ASSERT_EQUAL_UINT64(2, api->encoder.draw_tags.len);
    TEST_ASSERT_EQUAL_HEX32(
        kvg_mix_luminosity << kvg__draw_tag_mix_shift | kvg__draw_tag_coarse,
        draw_tag_at(0) & (kvg__draw_tag_blend_mask | kvg__draw_tag_coarse)
    );
    TEST_ASSERT_EQUAL_HEX32(
        kvg_mix_multiply << kvg__draw_tag_mix_shift | kvg__draw_tag_coarse,
        draw_tag_at(1) & (kvg__draw_tag_blend_mask | kvg__draw_tag_coarse)
    );
    assert_stream_invariants();
}

void test_fill_and_stroke_with_a_mix_use_an_implicit_layer(void)
{
    set_fill(kvg_fill_non_zero);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(1.0f, 0.0f, 0.0f, 1.0f)));
    set_stroke_width(2.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_mix(kvg_mix_multiply));
    triangle(0.0f);

    // the layer blends the group once; inside, plain src-over
    ASSERT_COVERAGE(
        0,
        CPATH | FILL | STYLE | XFORM,
        CPATH | STROKE | STYLE | PREV,
        0
    );
    TEST_ASSERT_EQUAL_HEX32(
        kvg__draw_tag_begin_layer | kvg__draw_tag_coarse | kvg_mix_multiply << kvg__draw_tag_mix_shift,
        draw_tag_at(0)
    );
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_solid | kvg__draw_tag_brush_transform, draw_tag_at(1));
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_solid, draw_tag_at(2));
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_end_layer | kvg__draw_tag_coarse | kvg_mix_multiply << kvg__draw_tag_mix_shift, draw_tag_at(3));

    // the begin's opacity, the end's begin
    TEST_ASSERT_EQUAL_UINT64(4, api->encoder.draw_paints.len);
    TEST_ASSERT_EQUAL_HEX32(0x3f800000u, paint_word(0, 0));
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, paint_word(1, 0));
    TEST_ASSERT_EQUAL_UINT32(0, paint_word(3, 0));
    assert_stream_invariants();
}

void test_fill_and_stroke_with_opacity_use_an_implicit_layer(void)
{
    set_fill(kvg_fill_non_zero);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(1.0f, 0.0f, 0.0f, 1.0f)));
    set_stroke_width(2.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_opacity(0.5f));
    triangle(0.0f);

    TEST_ASSERT_EQUAL_UINT64(4, api->encoder.draw_tags.len);
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_begin_layer | kvg__draw_tag_coarse, draw_tag_at(0));
    // the opacity is the begin's paint word, as f32 bits
    TEST_ASSERT_EQUAL_HEX32(0x3f000000u, paint_word(0, 0));

    // inside the layer the fill is fully opaque and on the fast path
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_solid | kvg__draw_tag_brush_transform, draw_tag_at(1));
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, paint_word(1, 0));
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_end_layer | kvg__draw_tag_coarse, draw_tag_at(3));
    TEST_ASSERT_EQUAL_UINT64(4, api->encoder.draw_paints.len);
    assert_stream_invariants();
}

void test_single_entry_folds_opacity_into_alpha(void)
{
    set_fill(kvg_fill_non_zero);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(1.0f, 0.0f, 0.0f, 1.0f)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_opacity(0.5f));
    triangle(0.0f);

    // no layer, no extra word, still the fast path; 0.5 truncates to 127
    TEST_ASSERT_EQUAL_UINT64(1, api->encoder.draw_tags.len);
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_solid | kvg__draw_tag_brush_transform, draw_tag_at(0));
    TEST_ASSERT_EQUAL_HEX32(0x7f0000ffu, paint_word(0, 0));

    // HDR alpha is scaled the same way: 0.5 -> f16 0x3800
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(2.0f, 0.0f, 0.0f, 1.0f)));
    triangle(5.0f);
    TEST_ASSERT_EQUAL_HEX32(0x0000u | 0x3800u << 16u, paint_word(1, 1));

    // a stroke alone works the same, and keeps a mix inline
    set_fill(kvg_fill_none);
    set_stroke_width(2.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_color(rgba(0.0f, 0.0f, 1.0f, 1.0f)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_mix(kvg_mix_screen));
    triangle(10.0f);
    TEST_ASSERT_EQUAL_UINT64(3, api->encoder.draw_tags.len);
    TEST_ASSERT_EQUAL_HEX32(
        kvg__draw_tag_solid | kvg__draw_tag_coarse | kvg_mix_screen << kvg__draw_tag_mix_shift,
        draw_tag_at(2)
    );
    TEST_ASSERT_EQUAL_HEX32(0x7fff0000u, paint_word(2, 0));
    assert_stream_invariants();
}

void test_transparent_draws_nothing(void)
{
    set_fill(kvg_fill_non_zero);
    set_stroke_width(2.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_opacity(0.0f));
    triangle(0.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_opacity(-1.0f));
    triangle(0.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_opacity(NAN));
    triangle(0.0f);

    // not even the geometry
    assert_empty_encoding();
    TEST_ASSERT_EQUAL_UINT64(0, api->encoder.draw_tags.len);
}

void test_opacity_above_one_is_opaque(void)
{
    set_fill(kvg_fill_non_zero);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color(rgba(1.0f, 0.0f, 0.0f, 1.0f)));
    set_stroke_width(2.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_opacity(2.0f));
    triangle(0.0f);

    // clamped to 1: no layer, alpha unchanged
    ASSERT_COVERAGE(
        CPATH | FILL | STYLE | XFORM,
        CPATH | STROKE | STYLE | PREV
    );
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, paint_word(0, 0));
    assert_stream_invariants();
}

void test_mix_and_opacity_follow_scope(void)
{
    set_fill(kvg_fill_non_zero);
    set_stroke_width(2.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_scope());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_mix(kvg_mix_darken));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_opacity(0.25f));
    triangle(0.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_scope());
    triangle(5.0f);

    // [begin fill stroke end] then a plain [fill stroke]
    TEST_ASSERT_EQUAL_UINT64(6, api->encoder.draw_tags.len);
    TEST_ASSERT_EQUAL_HEX32(
        kvg__draw_tag_begin_layer | kvg__draw_tag_coarse | kvg_mix_darken << kvg__draw_tag_mix_shift,
        draw_tag_at(0)
    );
    TEST_ASSERT_EQUAL_HEX32(0x3e800000u, paint_word(0, 0));
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_end_layer | kvg__draw_tag_coarse | kvg_mix_darken << kvg__draw_tag_mix_shift, draw_tag_at(3));
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_solid, draw_tag_at(4));
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_solid, draw_tag_at(5));
    assert_stream_invariants();
}

// kvg_set_layer_* inside the layer configure it: its blend is written into
// its begin when it pops
void test_push_layer_takes_its_blend_at_pop(void)
{
    set_fill(kvg_fill_non_zero);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    triangle(0.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_opacity(0.75f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_blend(kvg_mix_screen, kvg_compose_src_in));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_mix(kvg_mix_overlay));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());

    ASSERT_COVERAGE(0, CPATH | FILL | STYLE | XFORM, 0);
    const kvg_u32 blend = kvg_mix_overlay << kvg__draw_tag_mix_shift | kvg_compose_src_in << kvg__draw_tag_compose_shift;
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_begin_layer | kvg__draw_tag_coarse | blend, draw_tag_at(0));
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_end_layer | kvg__draw_tag_coarse | blend, draw_tag_at(2));
    TEST_ASSERT_EQUAL_HEX32(0x3f400000u, paint_word(0, 0));
    TEST_ASSERT_EQUAL_UINT32(0, paint_word(2, 0));
    TEST_ASSERT_EQUAL_UINT64(2, api->encoder.layers_n);
    TEST_ASSERT_EQUAL_UINT64(1, api->encoder.layer_begins_n);
    assert_stream_invariants();
}

// a plain layer around a composed one is its backdrop: kept (a begin and
// an end, src-over at full opacity); the composed one's begin and end
// inside it
void test_layer_around_compose_is_kept(void)
{
    set_fill(kvg_fill_non_zero);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    triangle(0.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_compose(kvg_compose_src));
    triangle(1.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());

    TEST_ASSERT_EQUAL_UINT64(6, api->encoder.draw_tags.len);
    const kvg_u32 src = kvg_compose_src << kvg__draw_tag_compose_shift;
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_begin_layer | kvg__draw_tag_coarse, draw_tag_at(0));
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_begin_layer | kvg__draw_tag_coarse | src, draw_tag_at(2));
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_end_layer | kvg__draw_tag_coarse | src, draw_tag_at(4));
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_end_layer | kvg__draw_tag_coarse, draw_tag_at(5));
    TEST_ASSERT_EQUAL_HEX32(0x3f800000u, paint_word(0, 0));
    TEST_ASSERT_EQUAL_UINT32(0, paint_word(5, 0));
    TEST_ASSERT_EQUAL_UINT64(4, api->encoder.layers_n);
    TEST_ASSERT_EQUAL_UINT64(2, api->encoder.layer_begins_n);
    assert_stream_invariants();
}

// a mix reads what's under it in the layer around it: that one's kept, its
// backdrop
void test_layer_around_mix_is_kept(void)
{
    set_fill(kvg_fill_non_zero);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_mix(kvg_mix_multiply));
    triangle(0.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());

    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_begin_layer | kvg__draw_tag_coarse, draw_tag_at(0));
    TEST_ASSERT_EQUAL_UINT64(4, api->encoder.layers_n);
    TEST_ASSERT_EQUAL_UINT64(2, api->encoder.layer_begins_n);
    assert_stream_invariants();
}

// a layer that changes nothing leaves a placeholder and no end
void test_trivial_layer_is_dropped(void)
{
    set_fill(kvg_fill_non_zero);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    triangle(0.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());

    TEST_ASSERT_EQUAL_UINT64(2, api->encoder.draw_tags.len);
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_none | kvg__draw_tag_opacity, draw_tag_at(0));
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_solid | kvg__draw_tag_brush_transform, draw_tag_at(1));
    TEST_ASSERT_EQUAL_UINT64(0, api->encoder.layers_n);
    TEST_ASSERT_EQUAL_UINT64(0, api->encoder.layer_begins_n);
    assert_stream_invariants();
}

// clips: a path's coverage entry on the begin, analytic ones too; an empty
// path clips everything (an empty rect). The rect ones stay fast clips, the
// path one a mask clip.
void test_clips(void)
{
    set_fill(kvg_fill_even_odd);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_clip());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(0.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(1.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(1.0f, 1.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_clip());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clip_rect(0.0f, 0.0f, 2.0f, 2.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_clip());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_clip());
    TEST_ASSERT_EQUAL(kvg_error, kvg_pop_layer());
    api->last_error = kvg_ok;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_clip());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_clip());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_clip());

    const kvg_u32 clip = kvg__draw_tag_coarse | kvg__draw_tag_clip;
    const kvg_u32 fast = clip | kvg__draw_tag_fast_clip;
    const kvg_u32 mask = clip | kvg__draw_tag_mask_clip;
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_begin_layer | mask, draw_tag_at(0));
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_begin_layer | fast, draw_tag_at(1));
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_begin_layer | fast, draw_tag_at(2));
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_end_layer | fast, draw_tag_at(3));
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_end_layer | fast, draw_tag_at(4));
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_end_layer | mask, draw_tag_at(5));
    TEST_ASSERT_EQUAL_UINT32(2, paint_word(3, 0));
    TEST_ASSERT_EQUAL_UINT32(1, paint_word(4, 0));
    TEST_ASSERT_EQUAL_UINT32(0, paint_word(5, 0));
    TEST_ASSERT_EQUAL_UINT32(CPATH | FILL | STYLE | XFORM, coverage_at(0));
    TEST_ASSERT_EQUAL_UINT32(kvg__coverage_tag_rectangle | FILL, coverage_at(1));
    TEST_ASSERT_EQUAL_UINT32(kvg__coverage_tag_rectangle | FILL, coverage_at(2));
    TEST_ASSERT_EQUAL_UINT64(1, api->encoder.paths_n);
    TEST_ASSERT_EQUAL_UINT64(2, api->encoder.analytic_n);
    assert_stream_invariants();
}

// a frame ends with every layer popped; scopes pop in order
void test_layers_must_balance(void)
{
    TEST_ASSERT_EQUAL(kvg_error, kvg_set_layer_opacity(0.5f));
    api->last_error = kvg_ok;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_error, kvg_pop_scope());
    api->last_error = kvg_ok;
    TEST_ASSERT_EQUAL(kvg_error, kvg_pop_clip());
    api->last_error = kvg_ok;
    TEST_ASSERT_EQUAL(kvg_error, kvg_end_frame());
    api->last_error = kvg_ok;
}

// The scheduler's passes: fast runs, and coarse ranges (a mix draw, a
// layer that blends, a mix inside a layer joins it); adjacent coarse ranges
// join; a trivial layer stays fast.
// mask clips nest KVG__MASK_DEPTH deep; one around more stays a layer
void test_mask_clips_nest_to_a_limit(void)
{
    set_fill(kvg_fill_non_zero);
    triangle(9.0f);
    for (kvg_u32 i = 0; i <= KVG__MASK_DEPTH; i++)
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_clip());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(0.0f, 0.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(10.0f, 0.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(10.0f, 10.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_end_clip());
    }
    triangle(0.0f);
    for (kvg_u32 i = 0; i <= KVG__MASK_DEPTH; i++) TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_clip());

    TEST_ASSERT_EQUAL_HEX32(0, draw_tag_at(1) & kvg__draw_tag_mask_clip);
    for (kvg_u32 i = 2; i <= KVG__MASK_DEPTH + 1u; i++) TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_mask_clip, draw_tag_at(i) & kvg__draw_tag_mask_clip);
    assert_stream_invariants();
}

// a blend, a draw's or a layer's, reads through rect clips (canvas clips are
// state): they stay fast
void test_blends_read_through_rect_clips(void)
{
    set_fill(kvg_fill_non_zero);
    triangle(9.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clip_rect(0.0f, 0.0f, 10.0f, 10.0f));   // 1
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_mix(kvg_mix_multiply));
    triangle(0.0f);                                                     // 2
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_mix(kvg_mix_normal));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_clip());                          // 3
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clip_rect(0.0f, 0.0f, 10.0f, 10.0f));   // 4
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());                        // 5
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_mix(kvg_mix_screen));
    triangle(1.0f);                                                     // 6
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());                         // 7
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_clip());                          // 8
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clip_rect(0.0f, 0.0f, 10.0f, 10.0f));   // 9
    triangle(2.0f);                                                     // 10
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_clip());                          // 11

    TEST_ASSERT_EQUAL_UINT64(12, api->encoder.draw_tags.len);
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_fast_clip, draw_tag_at(1) & kvg__draw_tag_fast_clip);
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_fast_clip, draw_tag_at(4) & kvg__draw_tag_fast_clip);
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_begin_layer | kvg__draw_tag_coarse | (kvg_u32)kvg_mix_screen << kvg__draw_tag_mix_shift, draw_tag_at(5));
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_fast_clip, draw_tag_at(9) & kvg__draw_tag_fast_clip);
    assert_stream_invariants();
}

// a plain rect clip and its contents stay on the fast path; a backdrop's
// clip is a layer, its capture ending its pass (its filter between), the
// rest of the clip continuing it
void test_rect_clips_stay_fast_and_backdrops_cut_passes(void)
{
    set_fill(kvg_fill_non_zero);
    triangle(0.0f);                                                // 0 fast..
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clip_rect(0.0f, 0.0f, 10.0f, 10.0f)); // 1 a fast clip
    triangle(1.0f);                                                // 2
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_clip());                     // 3
    triangle(2.0f);                                                // ..4
    TEST_ASSERT_EQUAL(kvg_ok, kvg_clip_rect(0.0f, 0.0f, 10.0f, 10.0f)); // 5 coarse
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_backdrop_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 2.0f })); // 6 capture, 7 its slice
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_clip());                     // 8

    kvg__scheduler * const scheduler = &api->encoder.scheduler;
    TEST_ASSERT_EQUAL_UINT64(9, api->encoder.draw_tags.len);
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_capture, draw_tag_at(6) & kvg__draw_tag_kind_mask);
    TEST_ASSERT_EQUAL(kvg_ok, kvg__scheduler_build(&api->encoder, scheduler, &api->encoder.allocator, 9u, kvg_false));
    TEST_ASSERT_EQUAL_HEX32(kvg__draw_tag_fast_clip, draw_tag_at(1) & kvg__draw_tag_fast_clip);
    TEST_ASSERT_EQUAL_HEX32(0, draw_tag_at(5) & kvg__draw_tag_fast_clip);
    const kvg_u32 firsts[] = { 0, 5, 7 };
    const kvg_bool coarse[] = { kvg_false, kvg_true, kvg_true };
    const kvg_u32 backdrop[] = { 0, 1, 0 };
    const kvg_bool continues[] = { kvg_false, kvg_false, kvg_true };
    TEST_ASSERT_EQUAL_UINT64(3, scheduler->passes.len);
    for (kvg_u32 i = 0; i < 3; i++)
    {
        const kvg__pass * const pass = kvg__passes_get(&scheduler->passes, i);
        TEST_ASSERT_EQUAL_UINT32(firsts[i], pass->first);
        TEST_ASSERT_EQUAL(coarse[i], pass->coarse);
        TEST_ASSERT_EQUAL_UINT32(backdrop[i], pass->backdrop);
        TEST_ASSERT_EQUAL(continues[i], pass->continues);
    }
    assert_stream_invariants();
}

void test_schedule_passes(void)
{
    set_fill(kvg_fill_non_zero);
    triangle(0.0f);                                              // 0 fast
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_mix(kvg_mix_multiply));
    triangle(1.0f);                                              // 1 coarse
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_mix(kvg_mix_normal));
    triangle(2.0f);                                              // 2 fast
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());                 // 3 coarse..
    triangle(3.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_mix(kvg_mix_screen));
    triangle(4.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_mix(kvg_mix_normal));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_opacity(0.5f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());                  // ..6
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());                 // 7..9, joined
    triangle(5.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_mix(kvg_mix_darken));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());                 // 10 placeholder, fast
    triangle(6.0f);                                              // 11 fast
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());

    kvg__scheduler * const scheduler = &api->encoder.scheduler;
    TEST_ASSERT_EQUAL_UINT64(12, api->encoder.draw_tags.len);
    TEST_ASSERT_EQUAL(kvg_ok, kvg__scheduler_build(&api->encoder, scheduler, &api->encoder.allocator, 12u, kvg_false));
    const kvg_u32 firsts[] = { 0, 1, 2, 3, 10 };
    const kvg_bool coarse[] = { kvg_false, kvg_true, kvg_false, kvg_true, kvg_false };
    TEST_ASSERT_EQUAL_UINT64(5, scheduler->passes.len);
    for (hwds_size i = 0; i < 5; i++)
    {
        TEST_ASSERT_EQUAL_UINT32(firsts[i], kvg__passes_get(&scheduler->passes, i)->first);
        TEST_ASSERT_EQUAL(coarse[i], kvg__passes_get(&scheduler->passes, i)->coarse);
    }
    assert_stream_invariants();
}

// panels apart from each other, each a rect, a clip with a mix inside (a
// coarse range) and a rect over it after: draw order matters only where
// they overlap, so the panels' first rects run in one fast pass, their clips
// in one coarse pass and their last rects in one fast pass; a path outside
// any clip (it could reach anywhere) keeps its place
void test_schedule_merges_passes_apart(void)
{
    set_fill(kvg_fill_non_zero);
    // (a path first, away from them: it stays first)
    triangle(400.0f);
    for (int p = 0; p < 3; p++)
    {
        const float x = 40.0f * (float)p;
        TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(x, 0.0f, 30.0f, 30.0f));             // fast
        TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());                                 // coarse..
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_mix(kvg_mix_multiply));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_clip_rect(x, 0.0f, 30.0f, 30.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(x, 0.0f, 30.0f, 10.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_clip());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());                                  // ..coarse
        TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(x + 20.0f, 20.0f, 8.0f, 8.0f));      // fast, over the clip
    }
    kvg__scheduler * const scheduler = &api->encoder.scheduler;
    const kvg_u32 draws_n = (kvg_u32)api->encoder.draw_tags.len;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__scheduler_build(&api->encoder, scheduler, &api->encoder.allocator, draws_n, kvg_false));
    TEST_ASSERT_EQUAL_UINT64(9, scheduler->passes.len);
    // (in run order: three groups, each in draw order)
    const kvg_bool coarse[9] = { kvg_false, kvg_false, kvg_false, kvg_true, kvg_true, kvg_true, kvg_false, kvg_false, kvg_false };
    kvg_u32 last_first[3] = { 0, 0, 0 };
    for (hwds_size i = 0; i < 9; i++)
    {
        const kvg__pass * const pass = kvg__passes_get(&scheduler->passes, i);
        TEST_ASSERT_EQUAL(coarse[i], pass->coarse);
        TEST_ASSERT_EQUAL_UINT32(kvg__passes_get(&scheduler->passes, i - i % 3u)->group, pass->group);
        if (i % 3u > 0u) TEST_ASSERT_TRUE(pass->first > last_first[i / 3u]);
        last_first[i / 3u] = pass->first;
    }

    // a path outside any clip after them: everything stays after its own
    triangle(200.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(0.0f, 0.0f, 5.0f, 5.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_mix(kvg_mix_multiply));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_draw_rect(0.0f, 0.0f, 5.0f, 5.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    const kvg_u32 more = (kvg_u32)api->encoder.draw_tags.len;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__scheduler_build(&api->encoder, scheduler, &api->encoder.allocator, more, kvg_false));
    const kvg__pass * const last = kvg__passes_get(&scheduler->passes, scheduler->passes.len - 1u);
    TEST_ASSERT_TRUE(last->coarse);
    TEST_ASSERT_TRUE(last->first >= draws_n);
    assert_stream_invariants();
}

// targets: a layer within range, not nested; their layers close in them;
// a frame ends outside them; their draws go to their own stream
void test_targets(void)
{
    TEST_ASSERT_EQUAL(kvg_error, kvg_push_target(kvg_target_mask_atlas, 1));
    api->last_error = kvg_ok;
    set_fill(kvg_fill_non_zero);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_target(kvg_target_mask_atlas, 0));
    TEST_ASSERT_EQUAL(kvg_error, kvg_push_target(kvg_target_image_atlas, 0));
    api->last_error = kvg_ok;
    TEST_ASSERT_EQUAL_UINT64(0, api->encoder.layers.len);
    set_fill(kvg_fill_non_zero);
    triangle(0.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_push_layer());
    TEST_ASSERT_EQUAL(kvg_error, kvg_pop_target());
    api->last_error = kvg_ok;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_opacity(0.5f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
    TEST_ASSERT_EQUAL(kvg_error, kvg_end_frame());
    api->last_error = kvg_ok;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_target());

    // the main stream has only its layer's begin; the mask's has its draws
    TEST_ASSERT_EQUAL_UINT64(1, api->encoder.draw_tags.len);
    TEST_ASSERT_EQUAL_UINT64(1, api->encoder.layers.len);
    const kvg_encoder * const mask = &api->target_encoders[0];
    TEST_ASSERT_EQUAL_UINT64(3, mask->draw_tags.len);
    TEST_ASSERT_EQUAL_HEX32(
        (kvg_u32)kvg_target_mask_atlas << kvg__draw_tag_target_shift,
        *kvg__draw_tags_get(&mask->draw_tags, 1) & kvg__draw_tag_target_bits
    );
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_layer_opacity(0.5f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_pop_layer());
}

void test_brush_transforms_are_deduped(void)
{
    const kvg_transform moved = translation(3.0f, 4.0f);
    const kvg_brush red = color_brush(rgba(1.0f, 0.0f, 0.0f, 1.0f));

    // NULL is identity, pushed once by the first draw
    draw(&(kvg__draw_desc){
        .kind = kvg__coverage_tag_path,
        .transform = &(kvg_transform)KVG_IDENTITY,
        .opacity = 1.0f,
        .fill = kvg_fill_non_zero, .fill_brush = red,
    });
    draw(&(kvg__draw_desc){
        .kind = kvg__coverage_tag_path,
        .transform = &(kvg_transform)KVG_IDENTITY,
        .opacity = 1.0f,
        .fill = kvg_fill_non_zero, .fill_brush = red,
        .fill_brush_transform = &(kvg_transform)KVG_IDENTITY,
    });
    // fill and stroke can differ: each draw has its own
    draw(&(kvg__draw_desc){
        .kind = kvg__coverage_tag_path,
        .transform = &(kvg_transform)KVG_IDENTITY,
        .opacity = 1.0f,
        .fill = kvg_fill_non_zero, .fill_brush = red,
        .fill_brush_transform = &moved,
        .stroke = &(kvg_stroke){ .width = 1.0f }, .stroke_brush = red,
    });

    TEST_ASSERT_EQUAL_UINT64(4, api->encoder.draw_tags.len);
    TEST_ASSERT_TRUE(draw_tag_at(0) & kvg__draw_tag_brush_transform);
    TEST_ASSERT_FALSE(draw_tag_at(1) & kvg__draw_tag_brush_transform);
    TEST_ASSERT_TRUE(draw_tag_at(2) & kvg__draw_tag_brush_transform);
    TEST_ASSERT_TRUE(draw_tag_at(3) & kvg__draw_tag_brush_transform);

    TEST_ASSERT_EQUAL_UINT64(3, api->encoder.brush_transforms.len);
    assert_transform_equal((kvg_transform)KVG_IDENTITY, *kvg__transforms_get(&api->encoder.brush_transforms, 0));
    assert_transform_equal(moved, *kvg__transforms_get(&api->encoder.brush_transforms, 1));
    assert_transform_equal((kvg_transform)KVG_IDENTITY, *kvg__transforms_get(&api->encoder.brush_transforms, 2));

    // brush transforms don't touch the geometry transforms
    TEST_ASSERT_EQUAL_UINT64(1, api->encoder.transforms.len);
    assert_stream_invariants();
}

void test_draw_without_fill_or_stroke_pushes_nothing(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg__encoder_draw(&api->encoder, &(kvg__draw_desc){
        .kind = kvg__coverage_tag_path,
        .transform = &(kvg_transform)KVG_IDENTITY,
        .opacity = 1.0f,
        .stroke = &(kvg_stroke){ .width = 0.0f },
    }));

    assert_empty_encoding();
    TEST_ASSERT_EQUAL_UINT64(0, api->encoder.draw_tags.len);
    TEST_ASSERT_EQUAL_UINT64(0, api->encoder.brush_transforms.len);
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
    RUN_TEST(test_default_fill_is_nonzero);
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
    RUN_TEST(test_dashed_line);
    RUN_TEST(test_dash_offset_and_odd_count);
    RUN_TEST(test_negative_dash_offset_wraps);
    RUN_TEST(test_closed_dashes_join_at_the_start);
    RUN_TEST(test_closed_subpath_in_one_dash_stays_closed);
    RUN_TEST(test_dashed_fill_and_stroke);
    RUN_TEST(test_dashed_fill_and_stroke_share_a_layer);
    RUN_TEST(test_zero_dashes_draw_solid);
    RUN_TEST(test_negative_dash_is_an_error);
    RUN_TEST(test_zero_length_dashes_are_dots);
    RUN_TEST(test_dashed_cubic);

    RUN_TEST(test_new_frame_starts_a_fresh_encoding);

    RUN_TEST(test_fill_and_stroke_get_one_draw_each);
    RUN_TEST(test_default_brush_is_transparent);
    RUN_TEST(test_color_follows_scope);
    RUN_TEST(test_sdr_channels_are_clamped);
    RUN_TEST(test_hdr_color_uses_halves);
    RUN_TEST(test_rgba8_conversions);
    RUN_TEST(test_normal_src_over_stays_on_the_fast_path);
    RUN_TEST(test_mix_is_encoded_and_forces_coarse);
    RUN_TEST(test_fill_and_stroke_with_a_mix_use_an_implicit_layer);
    RUN_TEST(test_fill_and_stroke_with_opacity_use_an_implicit_layer);
    RUN_TEST(test_single_entry_folds_opacity_into_alpha);
    RUN_TEST(test_transparent_draws_nothing);
    RUN_TEST(test_opacity_above_one_is_opaque);
    RUN_TEST(test_mix_and_opacity_follow_scope);
    RUN_TEST(test_push_layer_takes_its_blend_at_pop);
    RUN_TEST(test_trivial_layer_is_dropped);
    RUN_TEST(test_clips);
    RUN_TEST(test_layer_around_compose_is_kept);
    RUN_TEST(test_layer_around_mix_is_kept);
    RUN_TEST(test_layers_must_balance);
    RUN_TEST(test_schedule_passes);
    RUN_TEST(test_schedule_merges_passes_apart);
    RUN_TEST(test_rect_clips_stay_fast_and_backdrops_cut_passes);
    RUN_TEST(test_blends_read_through_rect_clips);
    RUN_TEST(test_mask_clips_nest_to_a_limit);
    RUN_TEST(test_targets);
    RUN_TEST(test_brush_transforms_are_deduped);
    RUN_TEST(test_draw_without_fill_or_stroke_pushes_nothing);

    RUN_TEST(test_points_follow_paths_in_order);

    return UNITY_END();
}
