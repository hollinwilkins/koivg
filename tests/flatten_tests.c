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

// Flattening (kvg__flatten) and the path -> coverage search it uses
// (kvg__coverage_find_path). Frames are encoded through the public API,
// written to the device, scanned and flattened; the line soup is read back
// and checked against references computed on the host from the encoder's
// streams: every line carries a fill entry's coverage index, each entry's
// lines form closed loops (exact endpoint matches), and its signed area
// matches the path's exact area within the flattening tolerance. Every test
// runs on Koi's CPU runtime, then again on the default GPU backend when one
// starts.

static const char * backend_name = "";
static void * api_buffer;
static kvg_api * api;

#define KAPPA 0.5522847498f

void setUp(void)
{
    const kvg_options options = {
        .path_capacity = 64 * 1024,
        .frame_capacity = 16 * 1024 * 1024,
        .max_scopes = 16,
        .gradients_capacity = 8,
        .gradient_color_stops_capacity = 256,
        .gradient_colors_capacity = 64 * 1024,
        .max_images = 8,
        .atlas_dimensions = { .x = 256, .y = 256 },
    };
    kvg_size required_size = 0;
    TEST_ASSERT_EQUAL(kvg_alloc, kvg_api_init(&api, &options, 0, KVG_NULL, &required_size));
    api_buffer = malloc(required_size);
    TEST_ASSERT_NOT_NULL(api_buffer);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_api_init(&api, &options, required_size, api_buffer, &required_size));
    kvg_set_api(api);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

void tearDown(void)
{
    kvg_api_release_device(api);
    kvg_set_api(KVG_NULL);
    free(api_buffer);
    api_buffer = KVG_NULL;
}

static void * read_back(koi_dptr(const void) const buffer, const kvg_size n)
{
    void * const host = malloc(n > 0 ? n : 1);
    TEST_ASSERT_NOT_NULL(host);
    if (n > 0) TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(host, buffer, n));
    return host;
}

/************** path -> coverage search ****************/

__compute__ koi_workgroup_size(64, 1, 1)
void find_paths(
    const unsigned * const tag_words,
    const kvg__coverage_monoid * const word_monoids,
    unsigned * const found,
    const unsigned words_n,
    const unsigned queries_n
)
{
    const unsigned k = koi_global_id.x;
    if (k < queries_n) found[k] = kvg__coverage_find_path(tag_words, word_monoids, words_n, k);
}

// path entries: kind path, not PREVIOUS
static kvg_bool counts_as_path(const kvg_u8 tag)
{
    return (tag & kvg__coverage_tag_kind_mask) == kvg__coverage_tag_path &&
        (tag & kvg__coverage_tag_previous) == 0;
}

// scans the tags and checks the search for every path, plus one past the last
static void check_find_paths(const kvg_u8 * const tags, const kvg_size tags_n)
{
    const kvg_u32 words_n = kvg__coverage_tag_prefix_tag_words_n((unsigned)tags_n);
    const kvg_u32 groups_n = kvg__coverage_tag_scan_groups_n(tags_n);
    kvg_u32 * const words = calloc(words_n > 0 ? words_n : 1, sizeof(kvg_u32));
    TEST_ASSERT_NOT_NULL(words);
    memcpy(words, tags, tags_n);

    // linear reference
    kvg_u32 * const expected = malloc((tags_n + 1) * sizeof(kvg_u32));
    TEST_ASSERT_NOT_NULL(expected);
    kvg_u32 paths_n = 0;
    for (kvg_size i = 0; i < tags_n; i++)
    {
        if (counts_as_path(tags[i])) expected[paths_n++] = (kvg_u32)i;
    }
    expected[paths_n] = KVG__NOT_FOUND;
    const kvg_u32 queries_n = paths_n + 1;

    koi_dptr(kvg_u32) d_words;
    koi_dptr(kvg__coverage_monoid) d_reduced;
    koi_dptr(kvg__coverage_monoid) d_monoids;
    koi_dptr(kvg_u32) d_found;
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_words, (words_n > 0 ? words_n : 1) * sizeof(kvg_u32)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_reduced, (groups_n > 0 ? groups_n : 1) * sizeof(kvg__coverage_monoid)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_monoids, (words_n > 0 ? words_n : 1) * sizeof(kvg__coverage_monoid)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_found, queries_n * sizeof(kvg_u32)));
    if (words_n > 0) TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(d_words, words, words_n * sizeof(kvg_u32)));

    TEST_ASSERT_EQUAL(kvg_ok, kvg__coverage_tag_scan_launch(d_words, d_reduced, d_monoids, tags_n));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_launch(
        find_paths,
        koi_dim3_make((queries_n + 63u) / 64u, 1, 1),
        d_words, d_monoids, d_found, words_n, queries_n
    ));
    kvg_u32 * const actual = read_back(d_found, queries_n * sizeof(kvg_u32));

    // and on the host, from the read-back scan
    kvg__coverage_monoid * const monoids = read_back(d_monoids, words_n * sizeof(kvg__coverage_monoid));

    char message[128];
    for (kvg_u32 k = 0; k < queries_n; k++)
    {
        snprintf(message, sizeof(message), "%s: path %u of %u, %zu tags", backend_name, k, paths_n, (size_t)tags_n);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected[k], actual[k], message);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(
            expected[k],
            kvg__coverage_find_path(words, monoids, words_n, k),
            message
        );
    }

    free(monoids);
    free(actual);
    free(expected);
    free(words);
    koi_free(d_words);
    koi_free(d_reduced);
    koi_free(d_monoids);
    koi_free(d_found);
}

static void check_find_random(const kvg_size tags_n, const unsigned seed)
{
    kvg_u8 * const tags = malloc(tags_n > 0 ? tags_n : 1);
    TEST_ASSERT_NOT_NULL(tags);
    unsigned state = seed;
    for (kvg_size i = 0; i < tags_n; i++)
    {
        state = state * 1664525u + 1013904223u;
        tags[i] = (kvg_u8)(state >> 24);
    }
    check_find_paths(tags, tags_n);
    free(tags);
}

void test_find_path_in_random_streams(void)
{
    const kvg_size sizes[] = { 0, 1, 3, 4, 5, 1023, 1024, 1025, 4099, 70000, 300001 };
    for (kvg_size i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++)
    {
        check_find_random(sizes[i], 17u + (unsigned)i);
    }
}

// paths far apart, at word and workgroup edges, with fills' strokes and
// placeholders between them
void test_find_path_across_sparse_streams(void)
{
    const kvg_size tags_n = 6 * 1024 + 7;
    kvg_u8 * const tags = calloc(tags_n, 1);
    TEST_ASSERT_NOT_NULL(tags);
    for (kvg_size i = 0; i < tags_n; i++)
    {
        tags[i] = (i % 3 == 0) ? kvg__coverage_tag_rectangle : kvg__coverage_tag_none;
    }
    const kvg_size at[] = { 0, 3, 4, 1023, 1024, 2047, 2048, 3000, 5119, 5120, 6 * 1024 + 6 };
    for (kvg_size i = 0; i < sizeof(at) / sizeof(at[0]); i++)
    {
        tags[at[i]] = kvg__coverage_tag_path | kvg__coverage_tag_fill;
        if (at[i] + 1 < tags_n && i % 2 == 0)
        {
            tags[at[i] + 1] = kvg__coverage_tag_path | kvg__coverage_tag_stroke | kvg__coverage_tag_previous;
        }
    }
    check_find_paths(tags, tags_n);
    free(tags);
}

/************** host reference ****************/

typedef struct line_ref
{
    float x0, y0, x1, y1;
} line_ref;

typedef struct entry_ref
{
    kvg_bool is_fill;     // a fill entry
    kvg_bool is_stroke;   // a stroke entry (after its fill, flagged PREVIOUS)
    double area;          // exact signed area of the path, device space
    double length;        // control polygon length, bounds the curve length
} entry_ref;

static void transform_point(const kvg_transform * const t, const float x, const float y, double * const ox, double * const oy)
{
    *ox = (double)t->c[0] * x + (double)t->c[2] * y + t->c[4];
    *oy = (double)t->c[1] * x + (double)t->c[3] * y + t->c[5];
}

// (1/2) integral of x dy - y dx over a Bezier with n + 1 control points
// (n <= 3): the integrand has degree 2n - 1 <= 5, so 3-point Gauss-Legendre
// is exact
static double bezier_area(const double * const px, const double * const py, const int n)
{
    static const double nodes[3] = { -0.7745966692414834, 0.0, 0.7745966692414834 };
    static const double weights[3] = { 5.0 / 9.0, 8.0 / 9.0, 5.0 / 9.0 };

    double area = 0.0;
    for (int g = 0; g < 3; g++)
    {
        const double t = 0.5 * (nodes[g] + 1.0);
        const double m = 1.0 - t;
        double x, y, dx, dy;
        if (n == 1)
        {
            x = m * px[0] + t * px[1];
            y = m * py[0] + t * py[1];
            dx = px[1] - px[0];
            dy = py[1] - py[0];
        }
        else if (n == 2)
        {
            x = m * m * px[0] + 2 * m * t * px[1] + t * t * px[2];
            y = m * m * py[0] + 2 * m * t * py[1] + t * t * py[2];
            dx = 2 * m * (px[1] - px[0]) + 2 * t * (px[2] - px[1]);
            dy = 2 * m * (py[1] - py[0]) + 2 * t * (py[2] - py[1]);
        }
        else
        {
            x = m * m * m * px[0] + 3 * m * m * t * px[1] + 3 * m * t * t * px[2] + t * t * t * px[3];
            y = m * m * m * py[0] + 3 * m * m * t * py[1] + 3 * m * t * t * py[2] + t * t * t * py[3];
            dx = 3 * m * m * (px[1] - px[0]) + 6 * m * t * (px[2] - px[1]) + 3 * t * t * (px[3] - px[2]);
            dy = 3 * m * m * (py[1] - py[0]) + 6 * m * t * (py[2] - py[1]) + 3 * t * t * (py[3] - py[2]);
        }
        area += weights[g] * 0.5 * (x * dy - y * dx);
    }
    return 0.5 * area;
}

// one entry per coverage entry, from the encoder's streams, walked one tag
// at a time (no scans)
static entry_ref * reference_entries(void)
{
    const kvg_encoder * const e = &api->encoder;
    const kvg_size coverage_n = e->coverage_tags.len;
    entry_ref * const entries = calloc(coverage_n > 0 ? coverage_n : 1, sizeof(entry_ref));
    TEST_ASSERT_NOT_NULL(entries);

    // coverage index and transform of each path
    kvg_size path_i = 0;
    kvg_size transform_n = 0;
    kvg_size * const path_entry = malloc((e->paths_n > 0 ? e->paths_n : 1) * sizeof(kvg_size));
    kvg_size * const path_transform = malloc((e->paths_n > 0 ? e->paths_n : 1) * sizeof(kvg_size));
    for (kvg_size c = 0; c < coverage_n; c++)
    {
        const kvg_u8 tag = *kvg__coverage_tags_get(&e->coverage_tags, c);
        if (tag & kvg__coverage_tag_transform) transform_n++;
        entries[c].is_fill = (tag & kvg__coverage_tag_fill) != 0;
        entries[c].is_stroke = (tag & kvg__coverage_tag_stroke) != 0;
        if (counts_as_path(tag))
        {
            path_entry[path_i] = c;
            path_transform[path_i] = transform_n - 1;
            path_i++;
        }
    }
    TEST_ASSERT_EQUAL(e->paths_n, path_i);

    kvg_size point_i = 0;
    path_i = 0;
    kvg_size entry = 0;
    const kvg_transform * transform = KVG_NULL;
    double start_x = 0, start_y = 0;
    for (kvg_size i = 0; i < e->path_tags.len; i++)
    {
        const kvg_u8 tag = *kvg__path_tags_get(&e->path_tags, i);
        if (tag & kvg__path_tag_path)
        {
            entry = path_entry[path_i];
            transform = kvg__transforms_get(&e->transforms, path_transform[path_i]);
            path_i++;
        }
        const int seg = tag & kvg__path_tag_segment_mask;
        if (seg == 0) continue;

        double px[4], py[4];
        for (int k = 0; k <= seg; k++)
        {
            const kvg_point * const p = kvg__points_get(&e->points, point_i + k);
            transform_point(transform, p->x, p->y, &px[k], &py[k]);
        }
        if (tag & kvg__path_tag_subpath_start)
        {
            start_x = px[0];
            start_y = py[0];
        }
        entries[entry].area += bezier_area(px, py, seg);
        for (int k = 0; k < seg; k++) entries[entry].length += hypot(px[k + 1] - px[k], py[k + 1] - py[k]);

        if (tag & kvg__path_tag_subpath_end)
        {
            const double close_x[2] = { px[seg], start_x };
            const double close_y[2] = { py[seg], start_y };
            entries[entry].area += bezier_area(close_x, close_y, 1);
            entries[entry].length += hypot(start_x - px[seg], start_y - py[seg]);
            point_i += 1;
        }
        point_i += seg;
    }
    TEST_ASSERT_EQUAL(e->points.len, point_i);

    free(path_entry);
    free(path_transform);
    return entries;
}

/************** flattening a frame ****************/

static void scan_frame(void)
{
    const kvg__frame_buffers * const b = &api->device.buffers;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_strip_pool(&api->device));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__path_tag_scan_launch(b->path_tags, b->path_reduced, b->path_monoids, b->info.path_tags_n));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__coverage_tag_scan_launch(b->coverage_tags, b->coverage_reduced, b->coverage_monoids, b->info.draws_n));
}

static kvg__bump read_bump(void)
{
    kvg__bump bump;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_read_bump(&api->device, &bump));
    return bump;
}

// writes, scans and flattens the frame, growing the line soup until it fits
static kvg__line * flatten_frame(kvg_u32 * const lines_n)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg__api_write_frame(api));
    scan_frame();

    kvg__device * const device = &api->device;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_flatten(device));
    kvg__bump bump = read_bump();
    *lines_n = bump.lines;

    // flatten fails exactly when the soup overflows; grow it and rerun
    kvg_size capacity;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_lines_capacity(device, &capacity));
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(*lines_n > capacity ? kvg__bump_stage_flatten : 0u, bump.failed, backend_name);
    if (bump.failed & kvg__bump_stage_flatten)
    {
        TEST_ASSERT_EQUAL(kvg_ok, KVG__GPU_BUFFER_RESERVE(device->buffers.lines, *lines_n * sizeof(kvg__line), KVG_NULL));
        TEST_ASSERT_EQUAL(kvg_ok, kvg__device_flatten(device));
        bump = read_bump();
        TEST_ASSERT_EQUAL_UINT32(*lines_n, bump.lines);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, bump.failed, backend_name);
    }

    return read_back(device->buffers.lines, *lines_n * sizeof(kvg__line));
}

static int compare_points(const void * const a, const void * const b)
{
    const float * const pa = a;
    const float * const pb = b;
    if (pa[0] != pb[0]) return pa[0] < pb[0] ? -1 : 1;
    if (pa[1] != pb[1]) return pa[1] < pb[1] ? -1 : 1;
    return 0;
}

// Checks the line soup against the encoder's paths: coverage indices (fill
// and stroke entries only), closed loops per entry, fill areas. Returns lines
// per coverage entry (caller frees).
static kvg_u32 * check_lines(const kvg__line * const lines, const kvg_u32 lines_n)
{
    const kvg_size coverage_n = api->encoder.coverage_tags.len;
    entry_ref * const entries = reference_entries();
    kvg_u32 * const counts = calloc(coverage_n > 0 ? coverage_n : 1, sizeof(kvg_u32));
    double * const areas = calloc(coverage_n > 0 ? coverage_n : 1, sizeof(double));
    TEST_ASSERT_NOT_NULL(counts);
    TEST_ASSERT_NOT_NULL(areas);

    char message[160];
    for (kvg_u32 i = 0; i < lines_n; i++)
    {
        const kvg__line l = lines[i];
        snprintf(message, sizeof(message), "%s: line %u", backend_name, i);
        TEST_ASSERT_TRUE_MESSAGE(l.coverage_index < coverage_n, message);
        TEST_ASSERT_TRUE_MESSAGE(entries[l.coverage_index].is_fill || entries[l.coverage_index].is_stroke, message);
        TEST_ASSERT_TRUE_MESSAGE(isfinite(l.p0.x) && isfinite(l.p0.y) && isfinite(l.p1.x) && isfinite(l.p1.y), message);
        counts[l.coverage_index]++;
        areas[l.coverage_index] += 0.5 * ((double)l.p0.x * l.p1.y - (double)l.p1.x * l.p0.y);
    }

    // each entry's lines form closed loops: every start point is some line's
    // end point, bit for bit
    kvg_u32 * const offsets = calloc(coverage_n + 1, sizeof(kvg_u32));
    for (kvg_size c = 0; c < coverage_n; c++) offsets[c + 1] = offsets[c] + counts[c];
    float * const starts = malloc((lines_n > 0 ? lines_n : 1) * 2 * sizeof(float));
    float * const ends = malloc((lines_n > 0 ? lines_n : 1) * 2 * sizeof(float));
    kvg_u32 * const fill = calloc(coverage_n > 0 ? coverage_n : 1, sizeof(kvg_u32));
    for (kvg_u32 i = 0; i < lines_n; i++)
    {
        const kvg_u32 c = lines[i].coverage_index;
        const kvg_u32 at = offsets[c] + fill[c]++;
        starts[at * 2] = lines[i].p0.x;
        starts[at * 2 + 1] = lines[i].p0.y;
        ends[at * 2] = lines[i].p1.x;
        ends[at * 2 + 1] = lines[i].p1.y;
    }

    for (kvg_size c = 0; c < coverage_n; c++)
    {
        snprintf(message, sizeof(message), "%s: entry %zu", backend_name, (size_t)c);
        if (!entries[c].is_fill && !entries[c].is_stroke)
        {
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, counts[c], message);
            continue;
        }

        qsort(starts + offsets[c] * 2, counts[c], 2 * sizeof(float), compare_points);
        qsort(ends + offsets[c] * 2, counts[c], 2 * sizeof(float), compare_points);
        TEST_ASSERT_EQUAL_MEMORY_MESSAGE(starts + offsets[c] * 2, ends + offsets[c] * 2, counts[c] * 2 * sizeof(float), message);
        if (!entries[c].is_fill) continue;

        // flattening moves the outline at most the tolerance (plus float
        // rounding), so the area moves at most tolerance * length
        const double allowed = KVG__FLATTEN_TOLERANCE * entries[c].length + 1e-4 * fabs(entries[c].area) + 1e-3;
        snprintf(message, sizeof(message), "%s: entry %zu area %f, expected %f", backend_name, (size_t)c, areas[c], entries[c].area);
        TEST_ASSERT_TRUE_MESSAGE(fabs(areas[c] - entries[c].area) <= allowed, message);
    }

    // each entry's bbox is its lines' box rounded out to whole pixels, and
    // stays empty without lines
    kvg__bbox * const expected = malloc((coverage_n > 0 ? coverage_n : 1) * sizeof(kvg__bbox));
    for (kvg_size c = 0; c < coverage_n; c++)
    {
        expected[c] = (kvg__bbox){ KVG__BBOX_EMPTY_MIN, KVG__BBOX_EMPTY_MIN, KVG__BBOX_EMPTY_MAX, KVG__BBOX_EMPTY_MAX };
    }
    float * const box = malloc((coverage_n > 0 ? coverage_n : 1) * 4 * sizeof(float));
    for (kvg_size c = 0; c < coverage_n; c++)
    {
        box[c * 4] = INFINITY;
        box[c * 4 + 1] = INFINITY;
        box[c * 4 + 2] = -INFINITY;
        box[c * 4 + 3] = -INFINITY;
    }
    for (kvg_u32 i = 0; i < lines_n; i++)
    {
        float * const b = box + lines[i].coverage_index * 4;
        b[0] = fminf(b[0], fminf(lines[i].p0.x, lines[i].p1.x));
        b[1] = fminf(b[1], fminf(lines[i].p0.y, lines[i].p1.y));
        b[2] = fmaxf(b[2], fmaxf(lines[i].p0.x, lines[i].p1.x));
        b[3] = fmaxf(b[3], fmaxf(lines[i].p0.y, lines[i].p1.y));
    }
    for (kvg_size c = 0; c < coverage_n; c++)
    {
        if (counts[c] == 0) continue;
        expected[c] = (kvg__bbox){
            (kvg_i32)floorf(box[c * 4]),
            (kvg_i32)floorf(box[c * 4 + 1]),
            (kvg_i32)ceilf(box[c * 4 + 2]),
            (kvg_i32)ceilf(box[c * 4 + 3]),
        };
    }
    if (coverage_n > 0)
    {
        kvg__bbox * const actual = malloc(coverage_n * sizeof(kvg__bbox));
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(actual, api->device.buffers.coverage_bboxes, coverage_n * sizeof(kvg__bbox)));
        for (kvg_size c = 0; c < coverage_n; c++)
        {
            snprintf(message, sizeof(message), "%s: entry %zu bbox (%d %d %d %d), expected (%d %d %d %d)", backend_name, (size_t)c,
                actual[c].x0, actual[c].y0, actual[c].x1, actual[c].y1,
                expected[c].x0, expected[c].y0, expected[c].x1, expected[c].y1);
            TEST_ASSERT_EQUAL_MEMORY_MESSAGE(&expected[c], &actual[c], sizeof(kvg__bbox), message);
        }
        free(actual);
    }
    free(box);
    free(expected);

    free(offsets);
    free(starts);
    free(ends);
    free(fill);
    free(areas);
    free(entries);
    return counts;
}

/************** scenes ****************/

static void fill_only(void)
{
    const kvg_stroke no_stroke = { .width = 0.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&no_stroke));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_non_zero));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color((kvg_color){ .s = { 1.0f, 0.0f, 0.0f, 1.0f } }));
}

static void circle(const float cx, const float cy, const float r)
{
    const float k = KAPPA * r;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(cx + r, cy));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_cubic_to(cx + r, cy + k, cx + k, cy + r, cx, cy + r));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_cubic_to(cx - k, cy + r, cx - r, cy + k, cx - r, cy));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_cubic_to(cx - r, cy - k, cx - k, cy - r, cx, cy - r));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_cubic_to(cx + k, cy - r, cx + r, cy - k, cx + r, cy));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
}

static kvg_bool has_line(
    const kvg__line * const lines,
    const kvg_u32 lines_n,
    const float x0, const float y0,
    const float x1, const float y1
)
{
    for (kvg_u32 i = 0; i < lines_n; i++)
    {
        if (
            lines[i].p0.x == x0 && lines[i].p0.y == y0 &&
            lines[i].p1.x == x1 && lines[i].p1.y == y1
        ) return kvg_true;
    }
    return kvg_false;
}

/************** tests ****************/

void test_empty_frame_has_no_lines(void)
{
    kvg_u32 lines_n;
    kvg__line * const lines = flatten_frame(&lines_n);
    TEST_ASSERT_EQUAL_UINT32(0, lines_n);
    free(lines);
}

// line segments come out as exactly their transformed edges
void test_polygon_lines_are_its_edges(void)
{
    fill_only();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(10.0f, 20.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_scale(2.0f, 4.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(0.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(5.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(5.0f, 5.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(0.0f, 5.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());

    kvg_u32 lines_n;
    kvg__line * const lines = flatten_frame(&lines_n);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(4, lines_n, backend_name);

    const kvg_transform * const t = kvg__transforms_get(&api->encoder.transforms, 0);
    float x[4] = { 0, 5, 5, 0 };
    float y[4] = { 0, 0, 5, 5 };
    for (int i = 0; i < 4; i++) kvg_transform_apply_xy(t, &x[i], &y[i]);
    for (int i = 0; i < 4; i++)
    {
        TEST_ASSERT_TRUE_MESSAGE(has_line(lines, lines_n, x[i], y[i], x[(i + 1) % 4], y[(i + 1) % 4]), backend_name);
        TEST_ASSERT_EQUAL_UINT32(0, lines[i].coverage_index);
    }

    free(check_lines(lines, lines_n));
    free(lines);
}

// a fill closes an open subpath; a closed one gets no extra line
void test_open_subpaths_close(void)
{
    fill_only();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(0.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(10.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(10.0f, 10.0f));
    // second subpath, open, ending in a curve
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(20.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(30.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_quad_to(30.0f, 10.0f, 25.0f, 10.0f));
    // third, closed
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(40.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(50.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(50.0f, 10.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());

    kvg_u32 lines_n;
    kvg__line * const lines = flatten_frame(&lines_n);
    TEST_ASSERT_TRUE_MESSAGE(has_line(lines, lines_n, 10.0f, 10.0f, 0.0f, 0.0f), backend_name);
    TEST_ASSERT_TRUE_MESSAGE(has_line(lines, lines_n, 25.0f, 10.0f, 20.0f, 0.0f), backend_name);
    TEST_ASSERT_TRUE_MESSAGE(has_line(lines, lines_n, 50.0f, 10.0f, 40.0f, 0.0f), backend_name);

    kvg_u32 closed = 0;
    for (kvg_u32 i = 0; i < lines_n; i++)
    {
        if (lines[i].p0.x >= 40.0f) closed++;
    }
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(3, closed, backend_name);

    free(check_lines(lines, lines_n));
    free(lines);
}

// a circle's lines stay within the tolerance of the circle
void test_circle_within_tolerance(void)
{
    const float r = 100.0f;
    fill_only();
    circle(200.0f, 150.0f, r);

    kvg_u32 lines_n;
    kvg__line * const lines = flatten_frame(&lines_n);
    // a 100 px circle at 0.25 px needs ~ pi / acos(1 - 0.25 / 100) = 44 lines
    char message[128];
    snprintf(message, sizeof(message), "%s: %u lines", backend_name, lines_n);
    TEST_ASSERT_TRUE_MESSAGE(lines_n >= 30 && lines_n <= 80, message);

    // the cubics stray from the circle by ~0.03 px at this radius
    const float slack = 0.05f;
    for (kvg_u32 i = 0; i < lines_n; i++)
    {
        const float d0 = hypotf(lines[i].p0.x - 200.0f, lines[i].p0.y - 150.0f);
        const float dm = hypotf(
            0.5f * (lines[i].p0.x + lines[i].p1.x) - 200.0f,
            0.5f * (lines[i].p0.y + lines[i].p1.y) - 150.0f
        );
        snprintf(message, sizeof(message), "%s: line %u: %f, %f", backend_name, i, d0, dm);
        TEST_ASSERT_TRUE_MESSAGE(fabsf(d0 - r) <= KVG__FLATTEN_TOLERANCE + slack, message);
        TEST_ASSERT_TRUE_MESSAGE(dm >= r - KVG__FLATTEN_TOLERANCE - slack, message);
    }

    free(check_lines(lines, lines_n));
    free(lines);
}

// the tolerance is in device space: scaling a small circle up flattens it
// like a big one
void test_tolerance_is_in_device_space(void)
{
    fill_only();
    circle(0.0f, 0.0f, 100.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_scale(10.0f, 10.0f));
    circle(0.0f, 0.0f, 10.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_transform(&(kvg_transform)KVG_IDENTITY));
    circle(0.0f, 0.0f, 10.0f);

    kvg_u32 lines_n;
    kvg__line * const lines = flatten_frame(&lines_n);
    kvg_u32 * const counts = check_lines(lines, lines_n);

    char message[128];
    snprintf(message, sizeof(message), "%s: %u %u %u", backend_name, counts[0], counts[1], counts[2]);
    TEST_ASSERT_TRUE_MESSAGE(counts[1] + 2 >= counts[0] && counts[1] <= counts[0] + 2, message);
    TEST_ASSERT_TRUE_MESSAGE(counts[2] * 2 < counts[1], message);

    free(counts);
    free(lines);
}

// curves of every kind, cusps and degenerate controls
void test_curves_match_their_areas(void)
{
    fill_only();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(0.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_quad_to(50.0f, -40.0f, 100.0f, 0.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_cubic_to(140.0f, 60.0f, 40.0f, 60.0f, 100.0f, 100.0f));
    // a cusp
    TEST_ASSERT_EQUAL(kvg_ok, kvg_cubic_to(0.0f, 150.0f, 100.0f, 150.0f, 0.0f, 100.0f));
    // control points on the endpoints
    TEST_ASSERT_EQUAL(kvg_ok, kvg_cubic_to(0.0f, 100.0f, -20.0f, 50.0f, -20.0f, 50.0f));
    // a quad folding back on itself
    TEST_ASSERT_EQUAL(kvg_ok, kvg_quad_to(-80.0f, 25.0f, -10.0f, 10.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());

    // rotated and sheared
    kvg_transform t = { .c = { 0.8f, 0.6f, -0.9f, 1.2f, 300.0f, 40.0f } };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_transform(&t));
    circle(50.0f, 50.0f, 30.0f);

    kvg_u32 lines_n;
    kvg__line * const lines = flatten_frame(&lines_n);
    free(check_lines(lines, lines_n));
    free(lines);
}

// fills, strokes, both, and implicit layers: every fill and stroke entry
// gets lines with its own coverage index; enough paths and entries to cross
// workgroups in both scans
void test_mixed_scene(void)
{
    for (int i = 0; i < 1500; i++)
    {
        const kvg_fill_kind fill = i % 3 == 2 ? kvg_fill_none : (i % 5 == 0 ? kvg_fill_even_odd : kvg_fill_non_zero);
        const kvg_stroke stroke = { .width = (i % 3 == 0) ? 0.0f : 1.0f + (float)(i % 4) };
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(fill));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&stroke));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill_color((kvg_color){ .s = { 0.25f, 0.5f, 1.0f, 1.0f } }));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_color((kvg_color){ .s = { 0.0f, 0.0f, 0.0f, 1.0f } }));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_opacity(i % 13 == 4 ? 0.5f : 1.0f));
        if (i % 7 == 0) TEST_ASSERT_EQUAL(kvg_ok, kvg_translate(1.0f, 0.5f));
        if (i % 50 == 0) TEST_ASSERT_EQUAL(kvg_ok, kvg_rotate(0.1f));

        const float x = (float)(i % 40) * 10.0f;
        const float y = (float)(i / 40) * 10.0f;
        TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(x, y));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x + 8.0f, y));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_quad_to(x + 10.0f, y + 4.0f, x + 8.0f, y + 8.0f));
        if (i % 4 == 1) TEST_ASSERT_EQUAL(kvg_ok, kvg_cubic_to(x + 6.0f, y + 12.0f, x + 2.0f, y + 4.0f, x, y + 8.0f));
        if (i % 2 == 0) TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
        if (i % 6 == 3)
        {
            TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(x + 2.0f, y + 2.0f));
            TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x + 4.0f, y + 2.0f));
            TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x + 4.0f, y + 4.0f));
        }
        TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
    }
    TEST_ASSERT_TRUE(api->encoder.coverage_tags.len > 2 * KVG__COVERAGE_TAG_SCAN_TAGS_PER_WG);
    TEST_ASSERT_TRUE(api->encoder.path_tags.len > 2 * KVG__FLATTEN_WG);

    kvg_u32 lines_n;
    kvg__line * const lines = flatten_frame(&lines_n);
    kvg_u32 * const counts = check_lines(lines, lines_n);

    // every fill and stroke got its lines; a fill's stroke is the next entry
    for (kvg_size c = 0; c < api->encoder.coverage_tags.len; c++)
    {
        const kvg_u8 tag = *kvg__coverage_tags_get(&api->encoder.coverage_tags, c);
        if (tag & kvg__coverage_tag_fill) TEST_ASSERT_TRUE_MESSAGE(counts[c] >= 3, backend_name);
        if (tag & kvg__coverage_tag_stroke) TEST_ASSERT_TRUE_MESSAGE(counts[c] >= 6, backend_name);
        if (tag & kvg__coverage_tag_previous)
        {
            TEST_ASSERT_TRUE(c > 0);
            TEST_ASSERT_TRUE(*kvg__coverage_tags_get(&api->encoder.coverage_tags, c - 1) & kvg__coverage_tag_fill);
        }
    }

    free(counts);
    free(lines);
}

// past the capacity, lines are counted but not written
void test_overflow_counts_without_writing(void)
{
    fill_only();
    for (int i = 0; i < 20; i++) circle(50.0f * (float)i, 0.0f, 20.0f);

    kvg_u32 lines_n;
    kvg__line * const lines = flatten_frame(&lines_n);
    TEST_ASSERT_TRUE(lines_n > 40);

    const kvg__frame_buffers * const b = &api->device.buffers;
    kvg__line * const sentinel = malloc(lines_n * sizeof(kvg__line));
    memset(sentinel, 0xab, lines_n * sizeof(kvg__line));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(b->lines, sentinel, lines_n * sizeof(kvg__line)));

    const kvg_u32 capacity = lines_n / 3;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__flatten_launch(
        (koi_dptr(void))b->uploads[kvg__upload_group_scene], b->path_tags, b->path_monoids, b->points,
        b->coverage_tags, b->coverage_monoids,
        b->transforms, b->styles, b->segments, b->path_entries, b->fill_starts, b->projections, b->lines, b->bump, b->coverage_bboxes,
        b->info.path_tags_n, b->info.draws_n, b->info.paths_n, b->info.stroke_base, b->info.projections_n, capacity
    ));
    const kvg__bump bump = read_bump();
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(lines_n, bump.lines, backend_name);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(kvg__bump_stage_flatten, bump.failed, backend_name);

    kvg__line * const after = read_back(b->lines, lines_n * sizeof(kvg__line));
    TEST_ASSERT_EQUAL_MEMORY_MESSAGE(sentinel + capacity, after + capacity, (lines_n - capacity) * sizeof(kvg__line), backend_name);
    // the ones that fit were written (lines land in allocation order, from
    // any path)
    for (kvg_u32 i = 0; i < capacity; i++)
    {
        TEST_ASSERT_TRUE_MESSAGE(after[i].coverage_index < 20, backend_name);
        TEST_ASSERT_TRUE_MESSAGE(isfinite(after[i].p0.x) && isfinite(after[i].p1.y), backend_name);
    }

    // exactly enough room is not a failure
    TEST_ASSERT_EQUAL(kvg_ok, kvg__flatten_launch(
        (koi_dptr(void))b->uploads[kvg__upload_group_scene], b->path_tags, b->path_monoids, b->points,
        b->coverage_tags, b->coverage_monoids,
        b->transforms, b->styles, b->segments, b->path_entries, b->fill_starts, b->projections, b->lines, b->bump, b->coverage_bboxes,
        b->info.path_tags_n, b->info.draws_n, b->info.paths_n, b->info.stroke_base, b->info.projections_n, lines_n
    ));
    const kvg__bump exact = read_bump();
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(lines_n, exact.lines, backend_name);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, exact.failed, backend_name);

    // one short is
    TEST_ASSERT_EQUAL(kvg_ok, kvg__flatten_launch(
        (koi_dptr(void))b->uploads[kvg__upload_group_scene], b->path_tags, b->path_monoids, b->points,
        b->coverage_tags, b->coverage_monoids,
        b->transforms, b->styles, b->segments, b->path_entries, b->fill_starts, b->projections, b->lines, b->bump, b->coverage_bboxes,
        b->info.path_tags_n, b->info.draws_n, b->info.paths_n, b->info.stroke_base, b->info.projections_n, lines_n - 1
    ));
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(kvg__bump_stage_flatten, read_bump().failed, backend_name);

    free(after);
    free(sentinel);
    free(lines);
}

/************** strokes ****************/

static void stroke_only(const float width, const kvg_join join, const kvg_cap cap, const float miter_limit)
{
    const kvg_stroke stroke = {
        .width = width,
        .join = join,
        .start_cap = cap,
        .end_cap = cap,
        .miter_limit = miter_limit,
    };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_none));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&stroke));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke_color((kvg_color){ .s = { 0.0f, 0.0f, 0.0f, 1.0f } }));
}

// nonzero winding of one entry's lines at (x, y)
static int winding_at(const kvg__line * const lines, const kvg_u32 lines_n, const kvg_u32 coverage, const double x, const double y)
{
    int w = 0;
    for (kvg_u32 i = 0; i < lines_n; i++)
    {
        if (lines[i].coverage_index != coverage) continue;
        const double x0 = lines[i].p0.x, y0 = lines[i].p0.y;
        const double x1 = lines[i].p1.x, y1 = lines[i].p1.y;
        if ((y0 <= y) == (y1 <= y)) continue;
        const double xc = x0 + (y - y0) * (x1 - x0) / (y1 - y0);
        if (xc > x) w += y1 > y0 ? 1 : -1;
    }
    return w;
}

// A region in device space: negative inside, positive outside, and at least
// roughly a distance near the boundary.
typedef double (*region_fn)(const void * ctx, double x, double y);

// Samples a grid over [x0, x1] x [y0, y1]: points farther than margin from
// the region's boundary must have nonzero winding exactly when inside.
static void check_region(
    const kvg__line * const lines,
    const kvg_u32 lines_n,
    const kvg_u32 coverage,
    const region_fn region,
    const void * const ctx,
    const double x0, const double y0,
    const double x1, const double y1,
    const double step,
    const double margin
)
{
    char message[160];
    kvg_u32 inside = 0;
    for (double y = y0; y <= y1; y += step)
    {
        for (double x = x0; x <= x1; x += step)
        {
            const double d = region(ctx, x, y);
            if (fabs(d) < margin) continue;
            const int w = winding_at(lines, lines_n, coverage, x, y);
            snprintf(message, sizeof(message), "%s: (%.2f, %.2f) winding %d, region %f", backend_name, x, y, w, d);
            TEST_ASSERT_TRUE_MESSAGE((w != 0) == (d < 0), message);
            inside += d < 0;
        }
    }
    TEST_ASSERT_TRUE_MESSAGE(inside > 0, backend_name);
}

// a polyline sampled densely from the path's segments, for distances
typedef struct sampled_path
{
    double * x;
    double * y;
    kvg_size n;
    float offset;
    kvg_transform inverse;   // device to local
} sampled_path;

static void sample_cubic(sampled_path * const s, const double * px, const double * py)
{
    const int samples = 400;
    for (int i = 0; i <= samples; i++)
    {
        const double t = (double)i / samples;
        const double m = 1.0 - t;
        s->x[s->n] = m * m * m * px[0] + 3 * m * m * t * px[1] + 3 * m * t * t * px[2] + t * t * t * px[3];
        s->y[s->n] = m * m * m * py[0] + 3 * m * m * t * py[1] + 3 * m * t * t * py[2] + t * t * t * py[3];
        s->n++;
    }
}

static double distance_to_segment(const double px, const double py, const double ax, const double ay, const double bx, const double by)
{
    const double dx = bx - ax, dy = by - ay;
    const double ll = dx * dx + dy * dy;
    double t = ll > 0 ? ((px - ax) * dx + (py - ay) * dy) / ll : 0;
    t = t < 0 ? 0 : (t > 1 ? 1 : t);
    return hypot(px - (ax + t * dx), py - (ay + t * dy));
}

// round joins and caps: the stroke is every point within offset of the path
// (in local space)
static double round_stroke_region(const void * const ctx, const double x, const double y)
{
    const sampled_path * const s = ctx;
    float lx = (float)x, ly = (float)y;
    kvg_transform_apply_xy(&s->inverse, &lx, &ly);
    double best = 1e30;
    for (kvg_size i = 0; i + 1 < s->n; i++)
    {
        const double d = distance_to_segment(lx, ly, s->x[i], s->y[i], s->x[i + 1], s->y[i + 1]);
        if (d < best) best = d;
    }
    return best - s->offset;
}

// round joins and caps on an open and a closed path with lines and curves,
// under a non-uniform transform
void test_round_stroke_covers_the_path_neighbourhood(void)
{
    const float offset = 6.0f;
    stroke_only(2.0f * offset, kvg_join_round, kvg_cap_round, 4.0f);
    kvg_transform t = { .c = { 2.0f, 0.0f, 0.5f, 1.0f, 10.0f, 5.0f } };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_transform(&t));

    // open: line, cubic, line (a sharp turn), quad
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(20.0f, 20.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(80.0f, 20.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_cubic_to(110.0f, 20.0f, 110.0f, 70.0f, 80.0f, 80.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(40.0f, 50.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_quad_to(20.0f, 90.0f, 50.0f, 100.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());

    // closed: a triangle and a curve back to the start
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(140.0f, 20.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(190.0f, 30.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(170.0f, 90.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_quad_to(130.0f, 70.0f, 140.0f, 20.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());

    kvg_u32 lines_n;
    kvg__line * const lines = flatten_frame(&lines_n);
    free(check_lines(lines, lines_n));

    sampled_path s = { .x = malloc(4096 * sizeof(double)), .y = malloc(4096 * sizeof(double)), .offset = offset, .inverse = t };
    kvg_transform_inverse(&s.inverse);

    // the paths as cubics (lines and quads raised), in local space
    double px[4], py[4];
    #define LINE(ax, ay, bx, by) do { px[0] = ax; py[0] = ay; px[3] = bx; py[3] = by; \
        px[1] = ax + (bx - ax) / 3; py[1] = ay + (by - ay) / 3; px[2] = ax + 2 * (bx - ax) / 3; py[2] = ay + 2 * (by - ay) / 3; \
        sample_cubic(&s, px, py); } while (0)
    #define QUAD(ax, ay, cx, cy, bx, by) do { px[0] = ax; py[0] = ay; px[3] = bx; py[3] = by; \
        px[1] = ax + 2.0 * (cx - ax) / 3; py[1] = ay + 2.0 * (cy - ay) / 3; px[2] = bx + 2.0 * (cx - bx) / 3; py[2] = by + 2.0 * (cy - by) / 3; \
        sample_cubic(&s, px, py); } while (0)
    LINE(20, 20, 80, 20);
    px[0] = 80; py[0] = 20; px[1] = 110; py[1] = 20; px[2] = 110; py[2] = 70; px[3] = 80; py[3] = 80;
    sample_cubic(&s, px, py);
    LINE(80, 80, 40, 50);
    QUAD(40, 50, 20, 90, 50, 100);
    check_region(lines, lines_n, 0, round_stroke_region, &s, 0, 0, 480, 120, 1.7, 0.6);

    s.n = 0;
    LINE(140, 20, 190, 30);
    LINE(190, 30, 170, 90);
    QUAD(170, 90, 130, 70, 140, 20);
    check_region(lines, lines_n, 1, round_stroke_region, &s, 0, 0, 480, 120, 1.7, 0.6);
    #undef LINE
    #undef QUAD

    free(s.x);
    free(s.y);
    free(lines);
}

typedef struct square_stroke
{
    double cx, cy, half, offset;
    kvg_join join;
} square_stroke;

// a closed square's stroke: inside the outer square (corners cut by a bevel
// across each), outside the inner one
static double square_stroke_region(const void * const ctx, const double x, const double y)
{
    const square_stroke * const s = ctx;
    const double ax = fabs(x - s->cx) - s->half;
    const double ay = fabs(y - s->cy) - s->half;
    double outer = fmax(ax, ay) - s->offset;
    if (s->join == kvg_join_bevel) outer = fmax(outer, (ax + ay - s->offset) / sqrt(2.0));
    const double inner = fmax(ax, ay) + s->offset;
    return fmax(outer, -inner);
}

void test_square_stroke_joins(void)
{
    const kvg_join joins[] = { kvg_join_miter, kvg_join_bevel };
    for (int j = 0; j < 2; j++)
    {
        tearDown();
        setUp();
        stroke_only(10.0f, joins[j], kvg_cap_butt, 4.0f);
        TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(30.0f, 30.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(90.0f, 30.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(90.0f, 90.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(30.0f, 90.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());

        kvg_u32 lines_n;
        kvg__line * const lines = flatten_frame(&lines_n);
        free(check_lines(lines, lines_n));
        const square_stroke s = { .cx = 60, .cy = 60, .half = 30, .offset = 5, .join = joins[j] };
        check_region(lines, lines_n, 0, square_stroke_region, &s, 10, 10, 110, 110, 0.9, 0.3);
        free(lines);
    }
}

typedef struct line_stroke
{
    double x0, x1, y, offset;
    kvg_cap start_cap;  // at x0
    kvg_cap end_cap;    // at x1
} line_stroke;

// one end of a horizontal line's stroke: the half plane past the end (sign
// -1 at x0, +1 at x1), shaped by the cap
static double line_cap_region(const line_stroke * const s, const kvg_cap cap, const double end, const double sign, const double x, const double y)
{
    const double along = sign * (x - end);
    const double dy = fabs(y - s->y) - s->offset;
    switch (cap)
    {
        case kvg_cap_butt: return fmax(dy, along);
        case kvg_cap_square: return fmax(dy, along - s->offset);
        default: return along <= 0 ? dy : hypot(x - end, y - s->y) - s->offset;
    }
}

// a horizontal line's stroke with its caps
static double line_stroke_region(const void * const ctx, const double x, const double y)
{
    const line_stroke * const s = ctx;
    return fmax(
        line_cap_region(s, s->start_cap, s->x0, -1.0, x, y),
        line_cap_region(s, s->end_cap, s->x1, 1.0, x, y)
    );
}

static void stroke_line_with_caps(const kvg_cap start_cap, const kvg_cap end_cap)
{
    tearDown();
    setUp();
    const kvg_stroke stroke = {
        .width = 16.0f,
        .join = kvg_join_miter,
        .start_cap = start_cap,
        .end_cap = end_cap,
        .miter_limit = 4.0f,
    };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_none));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&stroke));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(30.0f, 40.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(70.0f, 40.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(110.0f, 40.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());

    kvg_u32 lines_n;
    kvg__line * const lines = flatten_frame(&lines_n);
    free(check_lines(lines, lines_n));
    const line_stroke s = { .x0 = 30, .x1 = 110, .y = 40, .offset = 8, .start_cap = start_cap, .end_cap = end_cap };
    check_region(lines, lines_n, 0, line_stroke_region, &s, 0, 20, 140, 60, 0.7, 0.3);
    free(lines);
}

// every pairing of start and end caps
void test_caps(void)
{
    const kvg_cap caps[] = { kvg_cap_butt, kvg_cap_square, kvg_cap_round };
    for (int a = 0; a < 3; a++)
    {
        for (int b = 0; b < 3; b++) stroke_line_with_caps(caps[a], caps[b]);
    }
}

// past the miter limit, a miter join falls back to a bevel
void test_miter_limit(void)
{
    // just above and below the join's ratio, and far above
    const float limits[] = { 2.5f, 2.0f, 10.0f };
    for (int l = 0; l < 3; l++)
    {
        tearDown();
        setUp();
        // the apex turns by 2 atan(1/2): miter length / half width = sqrt(5) ~ 2.24
        stroke_only(10.0f, kvg_join_miter, kvg_cap_butt, limits[l]);
        TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(20.0f, 100.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(60.0f, 20.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(100.0f, 100.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());

        kvg_u32 lines_n;
        kvg__line * const lines = flatten_frame(&lines_n);
        free(check_lines(lines, lines_n));

        // the miter tip is 5 sqrt(5) ~ 11.2 above the apex, the bevel ~2.2
        TEST_ASSERT_EQUAL_MESSAGE(l != 1, winding_at(lines, lines_n, 0, 60.0, 11.0) != 0, backend_name);
        TEST_ASSERT_TRUE_MESSAGE(winding_at(lines, lines_n, 0, 60.0, 19.0) != 0, backend_name);
        TEST_ASSERT_TRUE_MESSAGE(winding_at(lines, lines_n, 0, 60.0, 7.0) == 0, backend_name);
        free(lines);
    }
}

// Each stroke reads its own style and transform: straight open lines with
// butt caps, so a stroke's lines span exactly the line's length by its
// width. Widths repeat (deduplicated styles), some paths have fills (the
// stroke is the PREVIOUS entry after the fill) and transforms change.
void test_stroke_styles_and_transforms(void)
{
    const float widths[] = { 2.0f, 2.0f, 4.0f, 6.0f, 6.0f, 6.0f, 3.0f, 3.0f, 8.0f, 1.0f, 1.0f, 5.0f };
    const int n = (int)(sizeof(widths) / sizeof(widths[0]));
    float scales[12];
    for (int i = 0; i < n; i++)
    {
        const kvg_stroke stroke = { .width = widths[i], .join = kvg_join_miter, .start_cap = kvg_cap_butt, .end_cap = kvg_cap_butt, .miter_limit = 4.0f };
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&stroke));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(i % 3 == 1 ? kvg_fill_non_zero : kvg_fill_none));
        scales[i] = 1.0f + (float)(i / 4);
        kvg_transform t;
        kvg_transform_init_scale(&t, scales[i], scales[i]);
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_transform(&t));

        TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(10.0f, 10.0f * (float)i + 10.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(30.0f, 10.0f * (float)i + 10.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
    }

    kvg_u32 lines_n;
    kvg__line * const lines = flatten_frame(&lines_n);
    free(check_lines(lines, lines_n));

    kvg_u32 entry = 0;
    char message[160];
    for (int i = 0; i < n; i++)
    {
        if (i % 3 == 1) entry++;  // the fill
        float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
        for (kvg_u32 k = 0; k < lines_n; k++)
        {
            if (lines[k].coverage_index != entry) continue;
            x0 = fminf(x0, fminf(lines[k].p0.x, lines[k].p1.x));
            x1 = fmaxf(x1, fmaxf(lines[k].p0.x, lines[k].p1.x));
            y0 = fminf(y0, fminf(lines[k].p0.y, lines[k].p1.y));
            y1 = fmaxf(y1, fmaxf(lines[k].p0.y, lines[k].p1.y));
        }
        snprintf(message, sizeof(message), "%s: path %d entry %u: %f x %f", backend_name, i, entry, x1 - x0, y1 - y0);
        TEST_ASSERT_FLOAT_WITHIN_MESSAGE(1e-3f, 20.0f * scales[i], x1 - x0, message);
        TEST_ASSERT_FLOAT_WITHIN_MESSAGE(1e-3f, widths[i] * scales[i], y1 - y0, message);
        entry++;
    }
    TEST_ASSERT_EQUAL_UINT32(api->encoder.coverage_tags.len, entry);
    free(lines);
}

/************** offset curves ****************/

// flattens one cubic's parallel curve, as stroke expansion will
__compute__ koi_workgroup_size(1, 1, 1)
void flatten_offset(
    const kvg__cubic * const cubic,
    const kvg_transform * const transform,
    kvg__line * const lines,
    _Atomic unsigned * const bump,
    const float offset,
    const unsigned capacity
)
{
    const kvg__cubic c = cubic[0];
    const kvg_transform t = transform[0];
    const koi_f32_2 n0 = koi_f32_2_scale(koi_f32_2_normalize(koi_f32_2_sub(c.p1, c.p0)), offset);
    const koi_f32_2 n3 = koi_f32_2_scale(koi_f32_2_normalize(koi_f32_2_sub(c.p3, c.p2)), offset);
    kvg__line_sink sink = kvg__line_sink_make(capacity, 7u);
    kvg__flatten_euler(
        lines,
        bump,
        &sink,
        c,
        t,
        offset,
        kvg__map(&sink, kvg__transform_apply(t, koi_f32_2_add(c.p0, koi_f32_2_make(-n0.y, n0.x)))),
        kvg__map(&sink, kvg__transform_apply(t, koi_f32_2_add(c.p3, koi_f32_2_make(-n3.y, n3.x))))
    );
}

// a quarter circle's parallel curves are quarter circles at r + offset (the
// offset is along the left normal, -y x)
static void check_offset(const float offset, const kvg_transform transform, const float scale)
{
    const float r = 50.0f;
    const kvg__cubic cubic = {
        .p0 = { r, 0.0f },
        .p1 = { r, KAPPA * r },
        .p2 = { KAPPA * r, r },
        .p3 = { 0.0f, r },
    };
    const kvg_u32 capacity = 1024;

    koi_dptr(kvg__cubic) d_cubic;
    koi_dptr(kvg_transform) d_transform;
    koi_dptr(kvg__line) d_lines;
    koi_dptr(kvg__bump) d_bump;
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_cubic, sizeof(cubic)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_transform, sizeof(transform)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_lines, capacity * sizeof(kvg__line)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_bump, sizeof(kvg__bump)));
    const kvg__bump zero = { 0 };
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(d_cubic, &cubic, sizeof(cubic)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(d_transform, &transform, sizeof(transform)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(d_bump, &zero, sizeof(zero)));

    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_launch(
        flatten_offset,
        koi_dim3_make(1, 1, 1),
        d_cubic, d_transform, d_lines, (koi_dptr(void))d_bump, offset, capacity
    ));

    kvg__bump bump;
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(&bump, d_bump, sizeof(bump)));
    TEST_ASSERT_EQUAL_UINT32(0, bump.failed);
    const kvg_u32 lines_n = bump.lines;
    TEST_ASSERT_TRUE(lines_n > 0 && lines_n <= capacity);
    kvg__line * const lines = read_back(d_lines, lines_n * sizeof(kvg__line));

    // in device space: the circle is centred on the transformed origin, with
    // radius scale * (r - offset) (the left normal points inward)
    float cx = 0.0f, cy = 0.0f;
    kvg_transform_apply_xy(&transform, &cx, &cy);
    const float expected = scale * (r - offset);
    char message[160];
    for (kvg_u32 i = 0; i < lines_n; i++)
    {
        const float d0 = hypotf(lines[i].p0.x - cx, lines[i].p0.y - cy);
        const float d1 = hypotf(lines[i].p1.x - cx, lines[i].p1.y - cy);
        snprintf(message, sizeof(message), "%s: offset %f line %u: %f %f, expected %f", backend_name, offset, i, d0, d1, expected);
        TEST_ASSERT_TRUE_MESSAGE(fabsf(d0 - expected) <= 0.3f, message);
        TEST_ASSERT_TRUE_MESSAGE(fabsf(d1 - expected) <= 0.3f, message);
        TEST_ASSERT_EQUAL_UINT32(7, lines[i].coverage_index);
        if (i > 0)
        {
            // one connected chain, reversed for a negative offset
            const kvg_bool chained = offset >= 0.0f ?
                (lines[i].p0.x == lines[i - 1].p1.x && lines[i].p0.y == lines[i - 1].p1.y) :
                (lines[i].p1.x == lines[i - 1].p0.x && lines[i].p1.y == lines[i - 1].p0.y);
            TEST_ASSERT_TRUE_MESSAGE(chained, message);
        }
    }

    free(lines);
    koi_free(d_cubic);
    koi_free(d_transform);
    koi_free(d_lines);
    koi_free(d_bump);
}

// distance from (x, y) to a cubic, by dense sampling
static double distance_to_cubic(const kvg__cubic * const c, const double x, const double y)
{
    double best = 1e30;
    const int samples = 4000;
    for (int i = 0; i <= samples; i++)
    {
        const double t = (double)i / samples;
        const double m = 1.0 - t;
        const double px = m * m * m * c->p0.x + 3 * m * m * t * c->p1.x + 3 * m * t * t * c->p2.x + t * t * t * c->p3.x;
        const double py = m * m * m * c->p0.y + 3 * m * m * t * c->p1.y + 3 * m * t * t * c->p2.y + t * t * t * c->p3.y;
        const double d = hypot(px - x, py - y);
        if (d < best) best = d;
    }
    return best;
}

// A curve whose curvature changes along it (the main branch of the
// parallel-curve flattening, not the near-arc or near-zero-offset ones):
// every line's endpoints and midpoint sit |offset| from the curve.
static void check_offset_varying(const float offset)
{
    const kvg__cubic cubic = {
        .p0 = { 0.0f, 0.0f },
        .p1 = { 120.0f, 0.0f },
        .p2 = { 150.0f, 40.0f },
        .p3 = { 150.0f, 160.0f },
    };
    const kvg_transform identity = KVG_IDENTITY;
    const kvg_u32 capacity = 1024;

    koi_dptr(kvg__cubic) d_cubic;
    koi_dptr(kvg_transform) d_transform;
    koi_dptr(kvg__line) d_lines;
    koi_dptr(kvg__bump) d_bump;
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_cubic, sizeof(cubic)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_transform, sizeof(identity)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_lines, capacity * sizeof(kvg__line)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_bump, sizeof(kvg__bump)));
    const kvg__bump zero = { 0 };
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(d_cubic, &cubic, sizeof(cubic)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(d_transform, &identity, sizeof(identity)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(d_bump, &zero, sizeof(zero)));

    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_launch(
        flatten_offset,
        koi_dim3_make(1, 1, 1),
        d_cubic, d_transform, d_lines, (koi_dptr(void))d_bump, offset, capacity
    ));

    kvg__bump bump;
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(&bump, d_bump, sizeof(bump)));
    TEST_ASSERT_EQUAL_UINT32(0, bump.failed);
    const kvg_u32 lines_n = bump.lines;
    TEST_ASSERT_TRUE(lines_n > 1 && lines_n <= capacity);
    kvg__line * const lines = read_back(d_lines, lines_n * sizeof(kvg__line));

    // two approximations, each within the tolerance: cubic to Euler
    // spirals (so the endpoints sit on the spirals' parallel curves), then
    // parallel curves to lines
    const double expected = fabs((double)offset);
    char message[160];
    for (kvg_u32 i = 0; i < lines_n; i++)
    {
        const double d0 = distance_to_cubic(&cubic, lines[i].p0.x, lines[i].p0.y);
        const double dm = distance_to_cubic(
            &cubic,
            0.5 * ((double)lines[i].p0.x + lines[i].p1.x),
            0.5 * ((double)lines[i].p0.y + lines[i].p1.y)
        );
        snprintf(message, sizeof(message), "%s: offset %f line %u of %u: %f %f", backend_name, offset, i, lines_n, d0, dm);
        TEST_ASSERT_TRUE_MESSAGE(fabs(d0 - expected) <= KVG__FLATTEN_TOLERANCE, message);
        TEST_ASSERT_TRUE_MESSAGE(fabs(dm - expected) <= 2.0 * KVG__FLATTEN_TOLERANCE, message);
    }

    free(lines);
    koi_free(d_cubic);
    koi_free(d_transform);
    koi_free(d_lines);
    koi_free(d_bump);
}

void test_offset_curves(void)
{
    check_offset_varying(20.0f);
    check_offset_varying(-20.0f);
    check_offset_varying(45.0f);

    const kvg_transform identity = KVG_IDENTITY;
    const kvg_transform scaled = { .c = { 3.0f, 0.0f, 0.0f, 3.0f, 100.0f, -40.0f } };
    check_offset(10.0f, identity, 1.0f);
    check_offset(-10.0f, identity, 1.0f);
    check_offset(30.0f, identity, 1.0f);
    check_offset(5.0f, scaled, 3.0f);
}

/************** main ****************/

static void run_all(void)
{
    RUN_TEST(test_find_path_in_random_streams);
    RUN_TEST(test_find_path_across_sparse_streams);
    RUN_TEST(test_empty_frame_has_no_lines);
    RUN_TEST(test_polygon_lines_are_its_edges);
    RUN_TEST(test_open_subpaths_close);
    RUN_TEST(test_circle_within_tolerance);
    RUN_TEST(test_tolerance_is_in_device_space);
    RUN_TEST(test_curves_match_their_areas);
    RUN_TEST(test_mixed_scene);
    RUN_TEST(test_overflow_counts_without_writing);
    RUN_TEST(test_round_stroke_covers_the_path_neighbourhood);
    RUN_TEST(test_square_stroke_joins);
    RUN_TEST(test_caps);
    RUN_TEST(test_miter_limit);
    RUN_TEST(test_stroke_styles_and_transforms);
    RUN_TEST(test_offset_curves);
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
