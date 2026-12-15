#include "unity.h"
#include "unity_internals.h"

#ifndef KOIVG_IMPLEMENTATION
#   define KOIVG_IMPLEMENTATION
#endif
#define MEMS_IMPLEMENTATION
#define HWDS_IMPLEMENTATION

#include "koivg.h"

static char test_buffer[1 << 20];
static mems_bump test_bump;
static mems_allocator test_allocator;
static kvg__path_builder pb;

enum
{
    LINE = kvg__path_tag_line_to,
    QUAD = kvg__path_tag_quad_to,
    CUBIC = kvg__path_tag_cubic_to,
    START = kvg__path_tag_subpath_start,
    END = kvg__path_tag_subpath_end,
    CLOSED = kvg__path_tag_subpath_closed,
};

void setUp(void)
{
    mems_bump_init(&test_bump, sizeof(test_buffer), test_buffer);
    mems_bump_allocator_init(&test_bump, &test_allocator);
}

void tearDown(void)
{
}

static void begin_fill(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg__path_builder_init(&pb, kvg_true, &test_allocator));
}

static void begin_stroke(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg__path_builder_init(&pb, kvg_false, &test_allocator));
}

static void assert_tags(const kvg_u8 * const expected, const kvg_size n)
{
    TEST_ASSERT_EQUAL_UINT64(n, pb.tags.len);
    for (kvg_size i = 0; i < n; i++)
    {
        const kvg__path_tag * const tag = kvg__path_tags_get(&pb.tags, i);
        TEST_ASSERT_NOT_NULL(tag);
        TEST_ASSERT_EQUAL_HEX8(expected[i], *tag);
    }
}

static void assert_points(const kvg_point * const expected, const kvg_size n)
{
    TEST_ASSERT_EQUAL_UINT64(n, pb.points.len);
    for (kvg_size i = 0; i < n; i++)
    {
        const kvg_point * const point = kvg__points_get(&pb.points, i);
        TEST_ASSERT_NOT_NULL(point);
        TEST_ASSERT_EQUAL_FLOAT(expected[i].x, point->x);
        TEST_ASSERT_EQUAL_FLOAT(expected[i].y, point->y);
    }
}

#define ASSERT_TAGS(...) do { \
    const kvg_u8 expected_[] = { __VA_ARGS__ }; \
    assert_tags(expected_, sizeof(expected_) / sizeof(expected_[0])); \
} while (0)

#define ASSERT_POINTS(...) do { \
    const kvg_point expected_[] = { __VA_ARGS__ }; \
    assert_points(expected_, sizeof(expected_) / sizeof(expected_[0])); \
} while (0)

#define P(x, y) ((kvg_point){ (x), (y) })

// The GPU locates each segment's points with a prefix sum over the tags: a
// segment adds (tag & segment_mask) points, and each subpath end adds one more
// for the next subpath's move point. The point stream must always agree.
static void assert_point_count_matches_tags(void)
{
    kvg_size expected = 0;
    for (kvg_size i = 0; i < pb.tags.len; i++)
    {
        const kvg__path_tag tag = *kvg__path_tags_get(&pb.tags, i);
        expected += tag & kvg__path_tag_segment_mask;
        if (tag & kvg__path_tag_subpath_end) expected += 1;
    }
    TEST_ASSERT_EQUAL_UINT64(expected, pb.points.len);
}

/************** open / closed subpaths ****************/

void test_stroke_open_subpath(void)
{
    begin_stroke();
    kvg__path_builder_move_to(&pb, 0.0f, 0.0f);
    kvg__path_builder_line_to(&pb, 1.0f, 0.0f);
    kvg__path_builder_line_to(&pb, 1.0f, 1.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg__path_builder_finish(&pb));

    ASSERT_TAGS(LINE | START, LINE | END);
    ASSERT_POINTS(P(0, 0), P(1, 0), P(1, 1));
    assert_point_count_matches_tags();
}

void test_stroke_close_adds_closing_line(void)
{
    begin_stroke();
    kvg__path_builder_move_to(&pb, 0.0f, 0.0f);
    kvg__path_builder_line_to(&pb, 1.0f, 0.0f);
    kvg__path_builder_line_to(&pb, 1.0f, 1.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg__path_builder_close(&pb));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__path_builder_finish(&pb));

    ASSERT_TAGS(LINE | START | CLOSED, LINE, LINE | END);
    ASSERT_POINTS(P(0, 0), P(1, 0), P(1, 1), P(0, 0));
    assert_point_count_matches_tags();
}

void test_stroke_close_at_start_point_adds_no_line(void)
{
    begin_stroke();
    kvg__path_builder_move_to(&pb, 0.0f, 0.0f);
    kvg__path_builder_line_to(&pb, 1.0f, 0.0f);
    kvg__path_builder_line_to(&pb, 1.0f, 1.0f);
    kvg__path_builder_line_to(&pb, 0.0f, 0.0f);
    kvg__path_builder_close(&pb);

    ASSERT_TAGS(LINE | START | CLOSED, LINE, LINE | END);
    ASSERT_POINTS(P(0, 0), P(1, 0), P(1, 1), P(0, 0));
}

void test_single_segment_subpath_is_start_and_end(void)
{
    begin_stroke();
    kvg__path_builder_move_to(&pb, 0.0f, 0.0f);
    kvg__path_builder_line_to(&pb, 1.0f, 0.0f);
    kvg__path_builder_finish(&pb);

    ASSERT_TAGS(LINE | START | END);
    ASSERT_POINTS(P(0, 0), P(1, 0));
}

void test_stroke_move_to_ends_subpath_open(void)
{
    begin_stroke();
    kvg__path_builder_move_to(&pb, 0.0f, 0.0f);
    kvg__path_builder_line_to(&pb, 1.0f, 0.0f);
    kvg__path_builder_move_to(&pb, 5.0f, 5.0f);
    kvg__path_builder_line_to(&pb, 6.0f, 5.0f);
    kvg__path_builder_finish(&pb);

    ASSERT_TAGS(LINE | START | END, LINE | START | END);
    ASSERT_POINTS(P(0, 0), P(1, 0), P(5, 5), P(6, 5));
    assert_point_count_matches_tags();
}

/************** fills ****************/

void test_fill_finish_closes_implicitly(void)
{
    begin_fill();
    kvg__path_builder_move_to(&pb, 0.0f, 0.0f);
    kvg__path_builder_line_to(&pb, 1.0f, 0.0f);
    kvg__path_builder_line_to(&pb, 1.0f, 1.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg__path_builder_finish(&pb));

    ASSERT_TAGS(LINE | START | CLOSED, LINE, LINE | END);
    ASSERT_POINTS(P(0, 0), P(1, 0), P(1, 1), P(0, 0));
}

void test_fill_move_to_closes_implicitly(void)
{
    begin_fill();
    kvg__path_builder_move_to(&pb, 0.0f, 0.0f);
    kvg__path_builder_line_to(&pb, 1.0f, 0.0f);
    kvg__path_builder_line_to(&pb, 1.0f, 1.0f);
    kvg__path_builder_move_to(&pb, 5.0f, 5.0f);
    kvg__path_builder_line_to(&pb, 6.0f, 5.0f);
    kvg__path_builder_line_to(&pb, 6.0f, 6.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg__path_builder_finish(&pb));

    ASSERT_TAGS(
        LINE | START | CLOSED, LINE, LINE | END,
        LINE | START | CLOSED, LINE, LINE | END
    );
    ASSERT_POINTS(
        P(0, 0), P(1, 0), P(1, 1), P(0, 0),
        P(5, 5), P(6, 5), P(6, 6), P(5, 5)
    );
    assert_point_count_matches_tags();
}

/************** move_to handling ****************/

void test_repeated_move_to_replaces_point(void)
{
    begin_stroke();
    kvg__path_builder_move_to(&pb, 0.0f, 0.0f);
    kvg__path_builder_move_to(&pb, 2.0f, 2.0f);
    kvg__path_builder_line_to(&pb, 3.0f, 3.0f);
    kvg__path_builder_finish(&pb);

    ASSERT_TAGS(LINE | START | END);
    ASSERT_POINTS(P(2, 2), P(3, 3));
}

void test_trailing_move_to_is_dropped(void)
{
    begin_stroke();
    kvg__path_builder_move_to(&pb, 0.0f, 0.0f);
    kvg__path_builder_line_to(&pb, 1.0f, 0.0f);
    kvg__path_builder_move_to(&pb, 9.0f, 9.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg__path_builder_finish(&pb));

    ASSERT_TAGS(LINE | START | END);
    ASSERT_POINTS(P(0, 0), P(1, 0));
    assert_point_count_matches_tags();
}

void test_move_to_only_produces_nothing(void)
{
    begin_fill();
    kvg__path_builder_move_to(&pb, 1.0f, 1.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg__path_builder_finish(&pb));

    TEST_ASSERT_EQUAL_UINT64(0, pb.tags.len);
    TEST_ASSERT_EQUAL_UINT64(0, pb.points.len);
}

/************** initial segments (no move_to) ****************/

void test_initial_line_is_move_to(void)
{
    begin_stroke();
    kvg__path_builder_line_to(&pb, 2.0f, 2.0f);
    kvg__path_builder_line_to(&pb, 3.0f, 3.0f);
    kvg__path_builder_finish(&pb);

    ASSERT_TAGS(LINE | START | END);
    ASSERT_POINTS(P(2, 2), P(3, 3));
}

void test_initial_quad_is_move_to_end_point(void)
{
    begin_stroke();
    kvg__path_builder_quad_to(&pb, 1.0f, 1.0f, 2.0f, 2.0f);
    kvg__path_builder_line_to(&pb, 3.0f, 3.0f);
    kvg__path_builder_finish(&pb);

    ASSERT_TAGS(LINE | START | END);
    ASSERT_POINTS(P(2, 2), P(3, 3));
}

void test_initial_cubic_is_move_to_end_point(void)
{
    begin_stroke();
    kvg__path_builder_cubic_to(&pb, 1.0f, 1.0f, 2.0f, 2.0f, 3.0f, 3.0f);
    kvg__path_builder_line_to(&pb, 4.0f, 4.0f);
    kvg__path_builder_finish(&pb);

    ASSERT_TAGS(LINE | START | END);
    ASSERT_POINTS(P(3, 3), P(4, 4));
}

/************** segments after close ****************/

void test_segment_after_close_starts_at_closed_start_point(void)
{
    begin_stroke();
    kvg__path_builder_move_to(&pb, 0.0f, 0.0f);
    kvg__path_builder_line_to(&pb, 1.0f, 0.0f);
    kvg__path_builder_line_to(&pb, 1.0f, 1.0f);
    kvg__path_builder_close(&pb);
    kvg__path_builder_line_to(&pb, 5.0f, 5.0f);
    kvg__path_builder_finish(&pb);

    ASSERT_TAGS(
        LINE | START | CLOSED, LINE, LINE | END,
        LINE | START | END
    );
    ASSERT_POINTS(
        P(0, 0), P(1, 0), P(1, 1), P(0, 0),
        P(0, 0), P(5, 5)
    );
    assert_point_count_matches_tags();
}

void test_segment_after_empty_close_is_move_to(void)
{
    begin_stroke();
    kvg__path_builder_move_to(&pb, 0.0f, 0.0f);
    kvg__path_builder_close(&pb);
    kvg__path_builder_line_to(&pb, 5.0f, 5.0f);
    kvg__path_builder_line_to(&pb, 6.0f, 6.0f);
    kvg__path_builder_finish(&pb);

    ASSERT_TAGS(LINE | START | END);
    ASSERT_POINTS(P(5, 5), P(6, 6));
}

/************** close edge cases ****************/

void test_close_on_empty_builder_is_noop(void)
{
    begin_stroke();
    TEST_ASSERT_EQUAL(kvg_ok, kvg__path_builder_close(&pb));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__path_builder_close(&pb));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__path_builder_finish(&pb));

    TEST_ASSERT_EQUAL_UINT64(0, pb.tags.len);
    TEST_ASSERT_EQUAL_UINT64(0, pb.points.len);
    TEST_ASSERT_EQUAL(kvg_ok, pb.last_error);
}

void test_move_close_drops_move_point(void)
{
    begin_stroke();
    kvg__path_builder_move_to(&pb, 1.0f, 1.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg__path_builder_close(&pb));

    TEST_ASSERT_EQUAL_UINT64(0, pb.tags.len);
    TEST_ASSERT_EQUAL_UINT64(0, pb.points.len);
}

void test_double_close_is_noop(void)
{
    begin_stroke();
    kvg__path_builder_move_to(&pb, 0.0f, 0.0f);
    kvg__path_builder_line_to(&pb, 1.0f, 0.0f);
    kvg__path_builder_close(&pb);
    TEST_ASSERT_EQUAL(kvg_ok, kvg__path_builder_close(&pb));

    ASSERT_TAGS(LINE | START | CLOSED, LINE | END);
    ASSERT_POINTS(P(0, 0), P(1, 0), P(0, 0));
}

/************** zero-length segments ****************/

void test_zero_length_segments_are_dropped(void)
{
    begin_stroke();
    kvg__path_builder_move_to(&pb, 0.0f, 0.0f);
    kvg__path_builder_line_to(&pb, 0.0f, 0.0f);
    kvg__path_builder_quad_to(&pb, 0.0f, 0.0f, 0.0f, 0.0f);
    kvg__path_builder_cubic_to(&pb, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f);
    kvg__path_builder_line_to(&pb, 1.0f, 0.0f);
    kvg__path_builder_line_to(&pb, 1.0f, 0.0f);
    kvg__path_builder_finish(&pb);

    ASSERT_TAGS(LINE | START | END);
    ASSERT_POINTS(P(0, 0), P(1, 0));
}

void test_partially_degenerate_curves_are_kept(void)
{
    begin_stroke();
    kvg__path_builder_move_to(&pb, 0.0f, 0.0f);
    kvg__path_builder_quad_to(&pb, 0.0f, 0.0f, 1.0f, 0.0f);
    kvg__path_builder_cubic_to(&pb, 1.0f, 0.0f, 2.0f, 0.0f, 3.0f, 0.0f);
    kvg__path_builder_finish(&pb);

    ASSERT_TAGS(QUAD | START, CUBIC | END);
    ASSERT_POINTS(P(0, 0), P(0, 0), P(1, 0), P(1, 0), P(2, 0), P(3, 0));
    assert_point_count_matches_tags();
}

void test_subpath_of_only_zero_length_segments_is_dropped(void)
{
    begin_stroke();
    kvg__path_builder_move_to(&pb, 0.0f, 0.0f);
    kvg__path_builder_line_to(&pb, 1.0f, 0.0f);
    kvg__path_builder_move_to(&pb, 5.0f, 5.0f);
    kvg__path_builder_line_to(&pb, 5.0f, 5.0f);
    kvg__path_builder_finish(&pb);

    ASSERT_TAGS(LINE | START | END);
    ASSERT_POINTS(P(0, 0), P(1, 0));
}

/************** curves ****************/

void test_mixed_segments_point_layout(void)
{
    begin_fill();
    kvg__path_builder_move_to(&pb, 0.0f, 0.0f);
    kvg__path_builder_quad_to(&pb, 1.0f, 1.0f, 2.0f, 0.0f);
    kvg__path_builder_cubic_to(&pb, 3.0f, 1.0f, 4.0f, -1.0f, 5.0f, 0.0f);
    kvg__path_builder_move_to(&pb, 10.0f, 10.0f);
    kvg__path_builder_cubic_to(&pb, 11.0f, 11.0f, 12.0f, 11.0f, 13.0f, 10.0f);
    kvg__path_builder_finish(&pb);

    ASSERT_TAGS(
        QUAD | START | CLOSED, CUBIC, LINE | END,
        CUBIC | START | CLOSED, LINE | END
    );
    ASSERT_POINTS(
        P(0, 0), P(1, 1), P(2, 0), P(3, 1), P(4, -1), P(5, 0), P(0, 0),
        P(10, 10), P(11, 11), P(12, 11), P(13, 10), P(10, 10)
    );
    assert_point_count_matches_tags();
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_stroke_open_subpath);
    RUN_TEST(test_stroke_close_adds_closing_line);
    RUN_TEST(test_stroke_close_at_start_point_adds_no_line);
    RUN_TEST(test_single_segment_subpath_is_start_and_end);
    RUN_TEST(test_stroke_move_to_ends_subpath_open);

    RUN_TEST(test_fill_finish_closes_implicitly);
    RUN_TEST(test_fill_move_to_closes_implicitly);

    RUN_TEST(test_repeated_move_to_replaces_point);
    RUN_TEST(test_trailing_move_to_is_dropped);
    RUN_TEST(test_move_to_only_produces_nothing);

    RUN_TEST(test_initial_line_is_move_to);
    RUN_TEST(test_initial_quad_is_move_to_end_point);
    RUN_TEST(test_initial_cubic_is_move_to_end_point);

    RUN_TEST(test_segment_after_close_starts_at_closed_start_point);
    RUN_TEST(test_segment_after_empty_close_is_move_to);

    RUN_TEST(test_close_on_empty_builder_is_noop);
    RUN_TEST(test_move_close_drops_move_point);
    RUN_TEST(test_double_close_is_noop);

    RUN_TEST(test_zero_length_segments_are_dropped);
    RUN_TEST(test_partially_degenerate_curves_are_kept);
    RUN_TEST(test_subpath_of_only_zero_length_segments_is_dropped);

    RUN_TEST(test_mixed_segments_point_layout);

    return UNITY_END();
}
