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

// Tiling (kvg__tile_setup, kvg__tile_lines): frames are encoded through the
// public API, written, scanned, flattened and tiled on the device, and the
// tile soup is read back. It must match the same walk run on the host
// (kvg__tile_walk is __host__ __device__), and, independently of the walk:
// every tile lies in the viewport's tiles; each row a line crosses the top
// edge of has exactly one winding tile, at the column of the crossing; and
// every point along a line lies in one of its tiles. Every test runs on
// Koi's CPU runtime, then again on the default GPU backend when one starts.

static const char * backend_name = "";
static void * api_buffer;
static kvg_api * api;

#define KAPPA 0.5522847498f

void setUp(void)
{
    const kvg_options options = {
        .max_dimensions = { .x = 512, .y = 384 },
        .path_capacity = 512 * 1024,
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

static kvg__bump read_bump(void)
{
    kvg__bump bump;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_read_bump(&api->device, &bump));
    return bump;
}

// restarts the frame with a viewport
static void use_viewport(const kvg_u32 x, const kvg_u32 y, const kvg_u32 width, const kvg_u32 height)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_viewport(x, y, width, height));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

/************** running the pipeline ****************/

typedef struct tiled_frame
{
    kvg__line * lines;
    kvg_u32 lines_n;
    kvg__tile * tiles;
    kvg_u32 tiles_n;
    kvg__bbox * clips;  // per coverage entry
} tiled_frame;

static void free_frame(tiled_frame * const f)
{
    free(f->lines);
    free(f->tiles);
    free(f->clips);
}

// the scans, flatten, and the clip bounds: everything tiling needs
static void scan_and_flatten(void)
{
    kvg__device * const device = &api->device;
    const kvg__frame_buffers * const b = &device->buffers;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_strip_pool(device));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__path_tag_scan_launch(b->path_tags, b->path_reduced, b->path_monoids, b->info.path_tags_n));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__coverage_tag_scan_launch(b->coverage_tags, b->coverage_reduced, b->coverage_monoids, b->info.draws_n));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__draw_tag_scan_launch(b->draw_tags, b->draw_reduced, b->draw_monoids, b->info.draws_n));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__layer_scan_launch(
        b->draw_tags, b->draw_monoids, b->layer_events, b->layer_reduced, b->layer_monoids,
        b->layer_block_min, b->layer_links, b->info.draws_n, b->info.layers_n
    ));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_flatten(device));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_clip(device));
}

static void read_tiles(tiled_frame * const f, const kvg__bump bump)
{
    const kvg__frame_buffers * const b = &api->device.buffers;
    f->lines_n = bump.lines;
    f->tiles_n = bump.tiles;
    f->lines = read_back(b->lines, f->lines_n * sizeof(kvg__line));
    f->tiles = read_back(b->tiles, f->tiles_n * sizeof(kvg__tile));
    // each draw's clip bounds, resolved: its layer_clips entry or the viewport
    kvg_u32 * const indices = read_back(b->draw_clip_indices, b->info.draws_n * sizeof(kvg_u32));
    kvg_size layer_clips_size = 0;
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_get_size(b->layer_clips, &layer_clips_size));
    kvg__bbox * const layer_clips = read_back(b->layer_clips, layer_clips_size);
    const kvg__bbox viewport = {
        (kvg_i32)b->info.viewport_x,
        (kvg_i32)b->info.viewport_y,
        (kvg_i32)(b->info.viewport_x + b->info.viewport_width),
        (kvg_i32)(b->info.viewport_y + b->info.viewport_height),
    };
    f->clips = malloc((b->info.draws_n > 0 ? b->info.draws_n : 1) * sizeof(kvg__bbox));
    for (kvg_u32 i = 0; i < b->info.draws_n; i++)
    {
        TEST_ASSERT_TRUE(indices[i] == KVG__NOT_FOUND || indices[i] < layer_clips_size / sizeof(kvg__bbox));
        f->clips[i] = indices[i] == KVG__NOT_FOUND ? viewport : layer_clips[indices[i]];
    }
    free(indices);
    free(layer_clips);
}

// writes, scans, flattens and tiles the frame, growing the soups until they
// fit
static tiled_frame tile_frame(void)
{
    kvg__device * const device = &api->device;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__api_write_frame(api));

    scan_and_flatten();
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_tile(device));
    kvg__bump bump = read_bump();

    if (bump.failed & kvg__bump_stage_flatten)
    {
        // a failed flatten tiles nothing
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, bump.tiles, backend_name);
        TEST_ASSERT_EQUAL(kvg_ok, KVG__GPU_BUFFER_RESERVE(device->buffers.lines, bump.lines * sizeof(kvg__line), KVG_NULL));
        scan_and_flatten();
        TEST_ASSERT_EQUAL(kvg_ok, kvg__device_tile(device));
        bump = read_bump();
    }
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, bump.failed & kvg__bump_stage_flatten, backend_name);

    kvg_size capacity;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_tiles_capacity(device, &capacity));
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(bump.tiles > capacity ? kvg__bump_stage_tile : 0u, bump.failed, backend_name);
    if (bump.failed & kvg__bump_stage_tile)
    {
        TEST_ASSERT_EQUAL(kvg_ok, KVG__GPU_BUFFER_RESERVE(device->buffers.tiles, bump.tiles * sizeof(kvg__tile), KVG_NULL));
        scan_and_flatten();
        TEST_ASSERT_EQUAL(kvg_ok, kvg__device_tile(device));
        const kvg__bump again = read_bump();
        TEST_ASSERT_EQUAL_UINT32(bump.tiles, again.tiles);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, again.failed, backend_name);
    }

    tiled_frame f;
    read_tiles(&f, read_bump());
    return f;
}

/************** checks ****************/

static int compare_tiles(const void * const a, const void * const b)
{
    const kvg__tile * const ta = a;
    const kvg__tile * const tb = b;
    if (ta->coverage_index != tb->coverage_index) return ta->coverage_index < tb->coverage_index ? -1 : 1;
    if (ta->xy != tb->xy) return ta->xy < tb->xy ? -1 : 1;
    if (ta->line != tb->line) return ta->line < tb->line ? -1 : 1;
    return 0;
}

// the tiles a line walks: its draw's clip bounds
static kvg__tile_bounds line_bounds(const tiled_frame * const f, const kvg_u32 line_i)
{
    return kvg__tile_bounds_from_clip(f->clips[f->lines[line_i].coverage_index]);
}

// the device's tiles are the host walk's, as a multiset
static void check_matches_host_walk(const tiled_frame * const f)
{
    kvg_u32 expected_n = 0;
    for (kvg_u32 i = 0; i < f->lines_n; i++)
    {
        expected_n += kvg__tile_walk(f->lines[i], i, line_bounds(f, i), KVG_NULL, 0, 0, kvg_false);
    }
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected_n, f->tiles_n, backend_name);

    kvg__tile * const expected = malloc((expected_n > 0 ? expected_n : 1) * sizeof(kvg__tile));
    kvg_u32 at = 0;
    for (kvg_u32 i = 0; i < f->lines_n; i++)
    {
        at += kvg__tile_walk(f->lines[i], i, line_bounds(f, i), expected, at, expected_n, kvg_true);
    }

    kvg__tile * const actual = malloc((expected_n > 0 ? expected_n : 1) * sizeof(kvg__tile));
    memcpy(actual, f->tiles, expected_n * sizeof(kvg__tile));
    qsort(expected, expected_n, sizeof(kvg__tile), compare_tiles);
    qsort(actual, expected_n, sizeof(kvg__tile), compare_tiles);
    TEST_ASSERT_EQUAL_MEMORY_MESSAGE(expected, actual, expected_n * sizeof(kvg__tile), backend_name);

    free(expected);
    free(actual);
}

// tiles of one line, by row and column: bit 0 present, bit 1 winding
typedef struct line_tiles
{
    kvg_u32 x0, y0, width, height;
    kvg_u8 * cells;
} line_tiles;

static kvg_u8 * line_cell(const line_tiles * const t, const kvg_u32 x, const kvg_u32 y)
{
    return &t->cells[(y - t->y0) * t->width + (x - t->x0)];
}

// The walk's invariants, checked against the lines themselves: tiles stay in
// their draw's clip bounds; each tile row whose top edge a line crosses
// (inside the bounds' columns) has exactly one winding tile for it, at the
// crossing's column (clamped to the bounds' first); and points along the
// line fall in its tiles.
static void check_invariants(const tiled_frame * const f)
{
    char message[200];

    // a grid over the whole backing texture, which every bounds fit in
    const kvg__tile_bounds texture = kvg__tile_bounds_from_pixels(
        0, 0, api->options.max_dimensions.x, api->options.max_dimensions.y
    );
    line_tiles t = { 0, 0, texture.x1, texture.y1, KVG_NULL };
    const kvg_size cells_n = (kvg_size)t.width * t.height;
    t.cells = malloc(cells_n > 0 ? cells_n : 1);

    // tiles grouped by line
    kvg_u32 * const counts = calloc(f->lines_n + 1, sizeof(kvg_u32));
    for (kvg_u32 i = 0; i < f->tiles_n; i++)
    {
        const kvg__tile tile = f->tiles[i];
        const kvg_u32 x = kvg__tile_x(tile.xy);
        const kvg_u32 y = kvg__tile_y(tile.xy);
        const kvg_u32 line_i = kvg__tile_line_index(tile.line);
        snprintf(message, sizeof(message), "%s: tile %u at %u, %u, line %u", backend_name, i, x, y, line_i);
        TEST_ASSERT_TRUE_MESSAGE(line_i < f->lines_n, message);
        const kvg__tile_bounds tb = line_bounds(f, line_i);
        TEST_ASSERT_TRUE_MESSAGE(x >= tb.x0 && x < tb.x1 && y >= tb.y0 && y < tb.y1, message);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(f->lines[line_i].coverage_index, tile.coverage_index, message);
        counts[line_i + 1]++;
    }
    for (kvg_u32 i = 0; i < f->lines_n; i++) counts[i + 1] += counts[i];
    kvg__tile * const by_line = malloc((f->tiles_n > 0 ? f->tiles_n : 1) * sizeof(kvg__tile));
    kvg_u32 * const fill = calloc(f->lines_n + 1, sizeof(kvg_u32));
    for (kvg_u32 i = 0; i < f->tiles_n; i++)
    {
        const kvg_u32 line_i = kvg__tile_line_index(f->tiles[i].line);
        by_line[counts[line_i] + fill[line_i]++] = f->tiles[i];
    }

    for (kvg_u32 line_i = 0; line_i < f->lines_n; line_i++)
    {
        const kvg__line line = f->lines[line_i];
        const kvg__tile_bounds tb = line_bounds(f, line_i);
        memset(t.cells, 0, cells_n);
        for (kvg_u32 k = counts[line_i]; k < counts[line_i + 1]; k++)
        {
            const kvg__tile tile = by_line[k];
            kvg_u8 * const cell = line_cell(&t, kvg__tile_x(tile.xy), kvg__tile_y(tile.xy));
            snprintf(message, sizeof(message), "%s: line %u repeats tile %u, %u", backend_name, line_i, kvg__tile_x(tile.xy), kvg__tile_y(tile.xy));
            TEST_ASSERT_EQUAL_UINT8_MESSAGE(0, *cell, message);
            *cell = 1 | (kvg__tile_winding(tile.line) ? 2 : 0);
        }

        // in tile units
        const double x0 = line.p0.x / 4.0, y0 = line.p0.y / 4.0;
        const double x1 = line.p1.x / 4.0, y1 = line.p1.y / 4.0;
        const double top = fmin(y0, y1), bottom = fmax(y0, y1);

        // winding: one per crossed row top edge, at the crossing
        for (kvg_u32 y = tb.y0; y < tb.y1; y++)
        {
            kvg_u32 windings = 0, winding_x = 0;
            for (kvg_u32 x = tb.x0; x < tb.x1; x++)
            {
                if (*line_cell(&t, x, y) & 2)
                {
                    windings++;
                    winding_x = x;
                }
            }
            const kvg_bool crosses = top <= y && y < bottom;
            const double xc = y0 == y1 ? x0 : x0 + (y - y0) * (x1 - x0) / (y1 - y0);
            // right of the bounds the crossing doesn't matter
            if (crosses && xc >= tb.x1) continue;
            snprintf(message, sizeof(message), "%s: line %u (%g, %g)-(%g, %g) row %u: %u windings, at %u, crossing %g",
                backend_name, line_i, x0, y0, x1, y1, y, windings, winding_x, xc);
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(crosses ? 1 : 0, windings, message);
            if (crosses)
            {
                const double expected_x = fmax(xc, (double)tb.x0);
                TEST_ASSERT_TRUE_MESSAGE(expected_x >= winding_x - 1e-4 && expected_x <= winding_x + 1.0 + 1e-4, message);
            }
        }

        // coverage: points along the line
        const int samples = 64;
        for (int k = 1; k < samples; k++)
        {
            const double u = (k + 0.37) / (samples + 1);
            const double px = x0 + (x1 - x0) * u;
            const double py = y0 + (y1 - y0) * u;
            if (py < tb.y0 || py >= tb.y1 || px >= tb.x1) continue;
            // skip points on grid lines, where either side is fair
            if (fabs(px - round(px)) < 1e-3 || fabs(py - round(py)) < 1e-3) continue;
            const kvg_u32 cx = px < tb.x0 ? tb.x0 : (kvg_u32)floor(px);
            const kvg_u32 cy = (kvg_u32)floor(py);
            snprintf(message, sizeof(message), "%s: line %u point (%g, %g) not in its tiles", backend_name, line_i, px, py);
            TEST_ASSERT_TRUE_MESSAGE(*line_cell(&t, cx, cy) & 1, message);
        }
    }

    free(by_line);
    free(fill);
    free(counts);
    free(t.cells);
}

static kvg__tile_sort_key sort_key;

// a tile and its position in the unsorted soup
typedef struct indexed_tile
{
    kvg__tile tile;
    kvg_u32 index;
} indexed_tile;

// a tile's sort key as 64 bits: coverage | y | x
static unsigned long long tile_key(const kvg__tile t)
{
    const kvg_u32 x_bits = sort_key.param & 0xffu;
    const kvg_u32 y_bits = (sort_key.param >> 8u) & 0xffu;
    return ((unsigned long long)t.coverage_index << (x_bits + y_bits)) |
        ((unsigned long long)kvg__tile_y(t.xy) << x_bits) |
        kvg__tile_x(t.xy);
}

// by key, then position in the unsorted soup: a stable sort
static int compare_sorted(const void * const a, const void * const b)
{
    const indexed_tile * const ta = a;
    const indexed_tile * const tb = b;
    const unsigned long long ka = tile_key(ta->tile);
    const unsigned long long kb = tile_key(tb->tile);
    if (ka != kb) return ka < kb ? -1 : 1;
    return ta->index < tb->index ? -1 : (ta->index > tb->index ? 1 : 0);
}

// kvg__device_segsort runs once per tile stage (which zeroes the grouping's
// bucket cursors); the tests sort a frame again in another mode
static void reset_sort(kvg__device * const device)
{
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memset(
        device->buffers.segsort_counts + KVG__SEGSORT_BINS, 0, KVG__SEGSORT_BINS * sizeof(kvg_u32)
    ));
}

// sorts the soup on the device and checks it against a stable host sort of
// the unsorted tiles by (coverage, y, x): the segmented sort (with 32-wide
// subgroup kernels where there are, and with workgroup ones), then the radix
// sort (which sorts the soup in place, so last)
static void check_sorted(const tiled_frame * const f)
{
    kvg__device * const device = &api->device;
    sort_key = kvg__tile_sort_key_for(device->buffers.info);
    indexed_tile * const indexed = malloc((f->tiles_n > 0 ? f->tiles_n : 1) * sizeof(indexed_tile));
    for (kvg_u32 i = 0; i < f->tiles_n; i++) indexed[i] = (indexed_tile){ f->tiles[i], i };
    qsort(indexed, f->tiles_n, sizeof(indexed_tile), compare_sorted);
    kvg__tile * const expected = malloc((f->tiles_n > 0 ? f->tiles_n : 1) * sizeof(kvg__tile));
    for (kvg_u32 i = 0; i < f->tiles_n; i++) expected[i] = indexed[i].tile;
    free(indexed);

    const kvg_bool subgroups = device->segsort_subgroups;
    const kvg_u32 hybrid_bin = device->segsort_hybrid_bin;
    // per draw (subgroups, workgroups), hybrid from bucket 9 and from 1
    // (everything longer than one key merge sorted), then radix
    static const kvg_u32 hybrid_bins[] = { 0u, 0u, 9u, 1u };
    for (int pass = 0; pass < 5; pass++)
    {
        if (pass == 0 && !subgroups) continue;
        char message[96];
        if (pass < 4)
        {
            device->segsort_subgroups = pass == 0 ? kvg_true : pass == 1 ? kvg_false : subgroups;
            device->segsort_hybrid_bin = hybrid_bins[pass];
            // every mode sorts into tiles_scratch: none sees another's result
            if (device->buffers.tiles_scratch != KVG_NULL && f->tiles_n > 0)
            {
                TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memset(device->buffers.tiles_scratch, 0xff, f->tiles_n * sizeof(kvg__tile)));
            }
            reset_sort(device);
            TEST_ASSERT_EQUAL(kvg_ok, kvg__device_segsort(device));
            snprintf(
                message, sizeof(message), "%s: segmented sort, %s, hybrid bin %u", backend_name,
                device->segsort_subgroups ? "subgroups" : "workgroups", hybrid_bins[pass]
            );
        }
        else
        {
            TEST_ASSERT_EQUAL(kvg_ok, kvg__device_sort_tiles(device));
            snprintf(message, sizeof(message), "%s: radix sort", backend_name);
        }
        kvg__tile * const actual = read_back(device->buffers.sorted_tiles, f->tiles_n * sizeof(kvg__tile));
        if (f->tiles_n > 0) TEST_ASSERT_EQUAL_MEMORY_MESSAGE(expected, actual, f->tiles_n * sizeof(kvg__tile), message);
        free(actual);
    }
    device->segsort_subgroups = subgroups;
    device->segsort_hybrid_bin = hybrid_bin;
    free(expected);
}

static void check_frame(const tiled_frame * const f)
{
    check_matches_host_walk(f);
    check_invariants(f);
    check_sorted(f);
}

/************** scenes ****************/

static void fill_only(void)
{
    const kvg_stroke no_stroke = { .width = 0.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&no_stroke));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(kvg_fill_non_zero));
}

static void rect_path(const float x0, const float y0, const float x1, const float y1)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(x0, y0));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x1, y0));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x1, y1));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x0, y1));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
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

static kvg_bool has_tile(const tiled_frame * const f, const kvg_u32 line_i, const kvg_u32 x, const kvg_u32 y, const int winding)
{
    for (kvg_u32 i = 0; i < f->tiles_n; i++)
    {
        const kvg__tile tile = f->tiles[i];
        if (kvg__tile_line_index(tile.line) != line_i || tile.xy != kvg__tile_xy(x, y)) continue;
        if (winding < 0 || kvg__tile_winding(tile.line) == (winding != 0)) return kvg_true;
    }
    return kvg_false;
}

// the line soup's index of the line from (x0, y0) to (x1, y1)
static kvg_u32 find_line(const tiled_frame * const f, const float x0, const float y0, const float x1, const float y1)
{
    for (kvg_u32 i = 0; i < f->lines_n; i++)
    {
        const kvg__line l = f->lines[i];
        if (l.p0.x == x0 && l.p0.y == y0 && l.p1.x == x1 && l.p1.y == y1) return i;
    }
    TEST_FAIL_MESSAGE("line not found");
    return 0;
}

static kvg_u32 tiles_of_line(const tiled_frame * const f, const kvg_u32 line_i)
{
    kvg_u32 n = 0;
    for (kvg_u32 i = 0; i < f->tiles_n; i++) n += kvg__tile_line_index(f->tiles[i].line) == line_i;
    return n;
}

/************** tests ****************/

void test_viewport_must_fit_the_backing_texture(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_frame());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_viewport(0, 0, 512, 384));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_viewport(100, 50, 412, 334));
    TEST_ASSERT_EQUAL(kvg_error, kvg_set_viewport(100, 50, 413, 10));
    kvg_get_api()->last_error = kvg_ok;
    TEST_ASSERT_EQUAL(kvg_error, kvg_set_viewport(0, 385, 10, 0));
    kvg_get_api()->last_error = kvg_ok;
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_frame());
}

// tiles covering pixel bounds; like scriblz, columns run one past the last
// pixel (for lines on the right edge), rows don't; empty bounds give none
void test_tile_bounds_from_pixels(void)
{
    const kvg__tile_bounds a = kvg__tile_bounds_from_pixels(6, 10, 56, 40);
    TEST_ASSERT_EQUAL_UINT32(1, a.x0);
    TEST_ASSERT_EQUAL_UINT32(2, a.y0);
    TEST_ASSERT_EQUAL_UINT32(15, a.x1);
    TEST_ASSERT_EQUAL_UINT32(10, a.y1);

    const kvg__tile_bounds b = kvg__tile_bounds_from_pixels(0, 0, 57, 41);
    TEST_ASSERT_EQUAL_UINT32(15, b.x1);
    TEST_ASSERT_EQUAL_UINT32(11, b.y1);

    const kvg__tile_bounds e = kvg__tile_bounds_from_pixels(8, 8, 8, 20);
    TEST_ASSERT_EQUAL_UINT32(e.x0, e.x1);
    TEST_ASSERT_EQUAL_UINT32(e.y0, e.y1);
}

// keys wider than 32 bits: every 4-bit digit matches the 64-bit key's
void test_sort_digits_span_the_key(void)
{
    const kvg_u32 x_bits = 15, y_bits = 14, coverage_bits = 30;
    const kvg_u32 param = x_bits | (y_bits << 8);
    unsigned state = 7;
    for (int k = 0; k < 2000; k++)
    {
        state = state * 1664525u + 1013904223u;
        const kvg_u32 x = state >> (32 - x_bits);
        state = state * 1664525u + 1013904223u;
        const kvg_u32 y = state >> (32 - y_bits);
        state = state * 1664525u + 1013904223u;
        const kvg_u32 coverage = state >> (32 - coverage_bits);
        const kvg__tile t = { .coverage_index = coverage, .xy = kvg__tile_xy(x, y), .line = 0 };
        const unsigned long long key = ((unsigned long long)coverage << (x_bits + y_bits)) | ((unsigned long long)y << x_bits) | x;
        for (kvg_u32 shift = 0; shift < x_bits + y_bits + coverage_bits; shift += 4)
        {
            TEST_ASSERT_EQUAL_UINT32((kvg_u32)(key >> shift) & 15u, kvg__tile_sort_digit(t, shift, param) & 15u);
        }
    }

    // the layout for a frame: 512 x 384 viewport (129 tile columns: 8 bits,
    // 96 rows: 7 bits), 13 draws (4 bits)
    kvg__frame_info info = { 0 };
    info.viewport_width = 512;
    info.viewport_height = 384;
    info.draws_n = 13;
    const kvg__tile_sort_key key = kvg__tile_sort_key_for(info);
    TEST_ASSERT_EQUAL_UINT32(19, key.bits);
    TEST_ASSERT_EQUAL_UINT32(8u | (7u << 8), key.param);
    info.draws_n = 16;
    TEST_ASSERT_EQUAL_UINT32(19, kvg__tile_sort_key_for(info).bits);
    info.draws_n = 17;
    TEST_ASSERT_EQUAL_UINT32(20, kvg__tile_sort_key_for(info).bits);

    TEST_ASSERT_EQUAL_UINT32(0, kvg__bits_below(0));
    TEST_ASSERT_EQUAL_UINT32(0, kvg__bits_below(1));
    TEST_ASSERT_EQUAL_UINT32(1, kvg__bits_below(2));
    TEST_ASSERT_EQUAL_UINT32(7, kvg__bits_below(128));
    TEST_ASSERT_EQUAL_UINT32(8, kvg__bits_below(129));
}

void test_empty_frame(void)
{
    tiled_frame f = tile_frame();
    TEST_ASSERT_EQUAL_UINT32(0, f.tiles_n);
    free_frame(&f);
}

// a rectangle on tile boundaries: exact tiles and windings
void test_rectangle_on_tile_edges(void)
{
    fill_only();
    rect_path(8.0f, 8.0f, 24.0f, 20.0f);
    tiled_frame f = tile_frame();
    check_frame(&f);
    TEST_ASSERT_EQUAL_UINT32(4, f.lines_n);

    // the right edge, x = 24 (column 6), going down rows 2-4: windings on each
    const kvg_u32 right = find_line(&f, 24.0f, 8.0f, 24.0f, 20.0f);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(3, tiles_of_line(&f, right), backend_name);
    for (kvg_u32 y = 2; y < 5; y++) TEST_ASSERT_TRUE_MESSAGE(has_tile(&f, right, 6, y, 1), backend_name);

    // the left edge, x = 8 (column 2), going up
    const kvg_u32 left = find_line(&f, 8.0f, 20.0f, 8.0f, 8.0f);
    for (kvg_u32 y = 2; y < 5; y++) TEST_ASSERT_TRUE_MESSAGE(has_tile(&f, left, 2, y, 1), backend_name);

    // the top edge lies on the row boundary y = 8: no rows, no tiles
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, tiles_of_line(&f, find_line(&f, 8.0f, 8.0f, 24.0f, 8.0f)), backend_name);

    // the bottom edge, y = 20, is inside row 5... (20 / 4 = 5 exactly): none either
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, tiles_of_line(&f, find_line(&f, 24.0f, 20.0f, 8.0f, 20.0f)), backend_name);
    free_frame(&f);
}

// a horizontal line inside a row spans its tiles, with no winding
void test_horizontal_and_diagonal_lines(void)
{
    fill_only();
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(2.0f, 6.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(30.0f, 6.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(2.0f, 34.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
    tiled_frame f = tile_frame();
    check_frame(&f);

    const kvg_u32 h = find_line(&f, 2.0f, 6.0f, 30.0f, 6.0f);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(8, tiles_of_line(&f, h), backend_name);
    for (kvg_u32 x = 0; x < 8; x++) TEST_ASSERT_TRUE_MESSAGE(has_tile(&f, h, x, 1, 0), backend_name);
    free_frame(&f);
}

// curves, strokes and many paths: more lines and tiles than one workgroup
void test_scene(void)
{
    const kvg_stroke stroke = { .width = 3.0f, .join = kvg_join_round, .start_cap = kvg_cap_round, .end_cap = kvg_cap_round, .miter_limit = 4.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&stroke));
    for (int i = 0; i < 60; i++)
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(i % 3 == 0 ? kvg_fill_none : kvg_fill_non_zero));
        circle(20.0f + (float)(i % 10) * 49.3f, 20.0f + (float)(i / 10) * 61.7f, 6.0f + (float)(i % 7) * 3.1f);
    }
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_object_opacity(0.5f));
    circle(300.0f, 200.0f, 40.0f);
    tiled_frame f = tile_frame();
    TEST_ASSERT_TRUE(f.lines_n > 2 * KVG__TILE_WG);
    check_frame(&f);

    // no clip layers (the last circle's implicit layer has coverage none):
    // every draw's bounds are the viewport
    const kvg__bbox viewport = { 0, 0, 512, 384 };
    TEST_ASSERT_TRUE(api->device.buffers.info.layers_n > 0);
    for (kvg_u32 i = 0; i < api->device.buffers.info.draws_n; i++)
    {
        TEST_ASSERT_EQUAL_MEMORY_MESSAGE(&viewport, &f.clips[i], sizeof(kvg__bbox), backend_name);
    }
    free_frame(&f);
}

// Each draw tiles within its own clip bounds: over the computed ones, write
// a different box per entry (inside the viewport, off tile edges, empty, and
// one far right so lines left of it clamp to its first column), then tile.
void test_tiles_stay_in_their_clip(void)
{
    fill_only();
    for (int i = 0; i < 12; i++) circle(40.0f + 40.0f * (float)(i % 6), 50.0f + 90.0f * (float)(i / 6), 30.0f);
    rect_path(10.0f, 250.0f, 500.0f, 370.0f);
    tiled_frame f = tile_frame();
    free_frame(&f);

    kvg__device * const device = &api->device;
    const kvg__frame_buffers * const b = &device->buffers;
    const kvg_u32 draws_n = b->info.draws_n;
    TEST_ASSERT_EQUAL_UINT32(13, draws_n);
    kvg__bbox clips[13];
    for (kvg_u32 i = 0; i < draws_n; i++)
    {
        const kvg_i32 k = (kvg_i32)i;
        clips[i] = (kvg__bbox){ 13 + 37 * (k % 6), 21 + 11 * k, 61 + 37 * (k % 6), 101 + 13 * k };
    }
    clips[3] = (kvg__bbox){ 50, 50, 50, 90 };
    clips[12] = (kvg__bbox){ 301, 263, 455, 330 };

    // entry i's bounds are layer_clips[i]
    kvg_u32 indices[13];
    for (kvg_u32 i = 0; i < draws_n; i++) indices[i] = i;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_flatten(device));
    TEST_ASSERT_EQUAL(kvg_ok, KVG__GPU_BUFFER_RESERVE(device->buffers.layer_clips, sizeof(clips), KVG_NULL));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(b->draw_clip_indices, indices, sizeof(indices)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(b->layer_clips, clips, sizeof(clips)));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_tile(device));
    const kvg__bump bump = read_bump();
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, bump.failed, backend_name);

    read_tiles(&f, bump);
    TEST_ASSERT_EQUAL_MEMORY(clips, f.clips, sizeof(clips));
    check_frame(&f);

    // the empty clip tiles nothing; the rectangle's left edge (x = 10) is
    // left of its clip, so its tiles sit in the clip's first column
    kvg_u32 rect_left_tiles = 0;
    for (kvg_u32 i = 0; i < f.tiles_n; i++)
    {
        TEST_ASSERT_NOT_EQUAL_UINT32(3, f.tiles[i].coverage_index);
        const kvg__line l = f.lines[kvg__tile_line_index(f.tiles[i].line)];
        if (f.tiles[i].coverage_index == 12 && l.p0.x == 10.0f && l.p1.x == 10.0f)
        {
            TEST_ASSERT_EQUAL_UINT32(301 / 4, kvg__tile_x(f.tiles[i].xy));
            rect_left_tiles++;
        }
    }
    TEST_ASSERT_TRUE(rect_left_tiles > 0);
    free_frame(&f);
}

// a viewport offsets drawing and bounds the tiles: geometry off each side,
// and left of it (clamped to its first column)
void test_viewport(void)
{
    use_viewport(6, 10, 50, 30);
    fill_only();

    // drawing coordinates are relative to the viewport
    rect_path(1.0f, 1.0f, 9.0f, 5.0f);
    // off every side
    rect_path(-30.0f, -20.0f, 80.0f, 60.0f);
    // left of the viewport entirely, spanning rows inside
    rect_path(-40.0f, 3.0f, -20.0f, 21.0f);
    // a diagonal entering from the left
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(-25.0f, 2.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(20.0f, 25.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(-25.0f, 25.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
    // below and right of it entirely
    rect_path(70.0f, 50.0f, 90.0f, 70.0f);

    tiled_frame f = tile_frame();
    check_frame(&f);

    // offset by the viewport
    find_line(&f, 7.0f, 11.0f, 15.0f, 11.0f);

    // the off-screen-left rectangle's right edge (x = -14) clamps to column 1
    // (pixel 6), one winding per row it crosses: y 13..31 is rows 3..7
    const kvg_u32 left = find_line(&f, -14.0f, 13.0f, -14.0f, 31.0f);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(5, tiles_of_line(&f, left), backend_name);
    for (kvg_u32 y = 4; y < 8; y++) TEST_ASSERT_TRUE_MESSAGE(has_tile(&f, left, 1, y, 1), backend_name);
    TEST_ASSERT_TRUE_MESSAGE(has_tile(&f, left, 1, 3, 0), backend_name);

    // nothing from the rectangle below and right
    for (kvg_u32 i = 0; i < f.tiles_n; i++)
    {
        const kvg__line l = f.lines[kvg__tile_line_index(f.tiles[i].line)];
        TEST_ASSERT_TRUE(fminf(l.p0.x, l.p1.x) < 76.0f || fminf(l.p0.y, l.p1.y) < 60.0f);
    }
    free_frame(&f);
}

// a viewport that isn't tile aligned, at the far corner of the texture
void test_viewport_at_the_texture_corner(void)
{
    use_viewport(501, 377, 11, 7);
    fill_only();
    circle(5.0f, 3.0f, 9.0f);
    rect_path(-3.0f, -3.0f, 14.0f, 10.0f);
    tiled_frame f = tile_frame();
    TEST_ASSERT_TRUE(f.tiles_n > 0);
    check_frame(&f);
    free_frame(&f);
}

// past the capacity, tiles are counted but not written; exactly enough room
// is no failure
void test_overflow(void)
{
    fill_only();
    for (int i = 0; i < 12; i++) circle(30.0f + 40.0f * (float)(i % 6), 40.0f + 80.0f * (float)(i / 6), 18.0f);
    tiled_frame f = tile_frame();
    TEST_ASSERT_TRUE(f.tiles_n > 100);

    kvg__device * const device = &api->device;
    const kvg__frame_buffers * const b = &device->buffers;
    kvg_size lines_capacity;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_lines_capacity(device, &lines_capacity));

    kvg__tile * const sentinel = malloc(f.tiles_n * sizeof(kvg__tile));
    memset(sentinel, 0xab, f.tiles_n * sizeof(kvg__tile));
    const kvg_u32 capacities[] = { f.tiles_n / 3, f.tiles_n - 1, f.tiles_n };
    for (int c = 0; c < 3; c++)
    {
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(b->tiles, sentinel, f.tiles_n * sizeof(kvg__tile)));
        scan_and_flatten();
        TEST_ASSERT_EQUAL(kvg_ok, kvg__device_tile_with(device, lines_capacity, capacities[c]));
        const kvg__bump bump = read_bump();
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(f.tiles_n, bump.tiles, backend_name);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(capacities[c] < f.tiles_n ? kvg__bump_stage_tile : 0u, bump.failed, backend_name);

        kvg__tile * const after = read_back(b->tiles, f.tiles_n * sizeof(kvg__tile));
        if (capacities[c] < f.tiles_n)
        {
            TEST_ASSERT_EQUAL_MEMORY_MESSAGE(
                sentinel + capacities[c],
                after + capacities[c],
                (f.tiles_n - capacities[c]) * sizeof(kvg__tile),
                backend_name
            );
        }
        for (kvg_u32 i = 0; i < capacities[c]; i++) TEST_ASSERT_TRUE(after[i].coverage_index < 12);
        free(after);
    }

    free(sentinel);
    free_frame(&f);
}

// a frame whose tiles overflowed the buffer is still sorted before its rerun:
// its segments reach past every buffer, so the sort must do nothing
void test_overflowed_frame_sorts_nothing(void)
{
    fill_only();
    circle(256.0f, 192.0f, 180.0f);
    kvg__device * const device = &api->device;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__api_write_frame(api));
    scan_and_flatten();
    kvg__bump bump = read_bump();
    if (bump.failed & kvg__bump_stage_flatten)
    {
        TEST_ASSERT_EQUAL(kvg_ok, KVG__GPU_BUFFER_RESERVE(device->buffers.lines, bump.lines * sizeof(kvg__line), KVG_NULL));
        scan_and_flatten();
    }
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_tile(device));
    bump = read_bump();
    kvg_size capacity;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_tiles_capacity(device, &capacity));
    TEST_ASSERT_TRUE_MESSAGE(bump.tiles > 4u * capacity, "the frame overflows its tiles several times over");
    TEST_ASSERT_TRUE(bump.failed & kvg__bump_stage_tile);

    static const kvg_u32 hybrid_bins[] = { 0u, 9u, 1u };
    for (int mode = 0; mode < 3; mode++)
    {
        device->segsort_hybrid_bin = hybrid_bins[mode];
        reset_sort(device);
        TEST_ASSERT_EQUAL(kvg_ok, kvg__device_segsort(device));
        kvg_u32 * const offsets = read_back(device->buffers.segsort_bin_offsets, KVG__SEGSORT_BINS * sizeof(kvg_u32));
        for (kvg_u32 i = 0; i < KVG__SEGSORT_BINS; i++) TEST_ASSERT_EQUAL_UINT32_MESSAGE(0u, offsets[i], backend_name);
        free(offsets);
    }
}

// when flatten fails, tiling does nothing
void test_failed_flatten_tiles_nothing(void)
{
    fill_only();
    for (int i = 0; i < 4; i++) circle(30.0f + 60.0f * (float)i, 40.0f, 25.0f);
    tiled_frame f = tile_frame();

    const kvg__frame_buffers * const b = &api->device.buffers;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__flatten_launch(
        (koi_dptr(void))b->uploads[kvg__upload_group_scene], b->path_tags, b->path_monoids, b->points,
        b->coverage_tags, b->coverage_monoids,
        b->transforms, b->styles, b->segments, b->path_entries, b->fill_starts, b->projections, b->lines, b->bump, b->coverage_bboxes,
        b->info.path_tags_n, b->info.draws_n, b->info.paths_n, b->info.stroke_base, b->info.projections_n, f.lines_n / 2
    ));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_tile_with(&api->device, f.lines_n / 2, f.tiles_n));
    const kvg__bump bump = read_bump();
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(kvg__bump_stage_flatten, bump.failed, backend_name);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, bump.tiles, backend_name);
    free_frame(&f);
}

// draws of every segment length the segmented sort buckets (1 to 2048
// tiles), and one past 2048 (merged in 2048-tile runs)
void test_segment_buckets(void)
{
    fill_only();
    for (int i = 0; i < 14; i++)
    {
        const float r = 0.5f * (float)(1 << (i / 2)) + (float)(i % 2);
        circle(40.0f + 34.0f * (float)(i % 7), 40.0f + 60.0f * (float)(i / 7), r < 16.0f ? r : 16.0f);
    }
    // one draw of many small squares: thousands of tiles
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    for (int y = 0; y < 25; y++)
    {
        for (int x = 0; x < 40; x++)
        {
            const float x0 = 10.0f + 12.0f * (float)x;
            const float y0 = 150.0f + 9.0f * (float)y;
            TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(x0, y0));
            TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x0 + 5.0f, y0));
            TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x0 + 5.0f, y0 + 3.0f));
            TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x0, y0 + 3.0f));
            TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
        }
    }
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
    tiled_frame f = tile_frame();
    kvg_u32 * const per = calloc(64, sizeof(kvg_u32));
    for (kvg_u32 i = 0; i < f.tiles_n; i++) if (f.tiles[i].coverage_index < 64) per[f.tiles[i].coverage_index]++;
    kvg_u32 largest = 0;
    for (int d = 0; d < 64; d++) largest = per[d] > largest ? per[d] : largest;
    free(per);
    TEST_ASSERT_TRUE_MESSAGE(largest > 4096u, "a draw past two merge runs");
    check_frame(&f);
    free_frame(&f);
}

/************** main ****************/

static void run_all(void)
{
    RUN_TEST(test_viewport_must_fit_the_backing_texture);
    RUN_TEST(test_tile_bounds_from_pixels);
    RUN_TEST(test_sort_digits_span_the_key);
    RUN_TEST(test_empty_frame);
    RUN_TEST(test_rectangle_on_tile_edges);
    RUN_TEST(test_horizontal_and_diagonal_lines);
    RUN_TEST(test_scene);
    RUN_TEST(test_viewport);
    RUN_TEST(test_viewport_at_the_texture_corner);
    RUN_TEST(test_overflow);
    RUN_TEST(test_overflowed_frame_sorts_nothing);
    RUN_TEST(test_failed_flatten_tiles_nothing);
    RUN_TEST(test_tiles_stay_in_their_clip);
    RUN_TEST(test_segment_buckets);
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
