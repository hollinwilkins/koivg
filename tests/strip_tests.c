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

// Strip generation (kvg__strip_locate, kvg__strip_alphas, kvg__strip_emit):
// frames are encoded through the public API and run on the device from the
// scans to the strips, which are read back with their alphas. Painting each
// coverage entry's strips into a mask must give the same pixels as a simple
// reference rasterizer run on the host over the same line soup (exact area
// coverage, accumulated along each pixel row), within a tolerance. Strips
// must also stay inside their clip bounds and one wide tile, never overlap,
// and come in (coverage, y, x) order. Every test runs on Koi's CPU runtime,
// then again on the default GPU backend when one starts.

static const char * backend_name = "";
static void * api_buffer;
static kvg_api * api;

#define KAPPA 0.5522847498f
#define WIDTH 1024
#define HEIGHT 256
// in 1/255 units
#define TOLERANCE 2

void setUp(void)
{
    const kvg_options options = {
        .max_dimensions = { .x = WIDTH, .y = HEIGHT },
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

static kvg_size buffer_size(koi_dptr(const void) const buffer)
{
    kvg_size size = 0;
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_get_size(buffer, &size));
    return size;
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

typedef struct strip_frame
{
    kvg_u32 draws_n;
    kvg__line * lines;
    kvg_u32 lines_n;
    kvg__strip * strips;
    kvg_u32 strips_n;
    kvg_u32 * alphas;
    kvg_size alphas_n;
    kvg__bbox * clips;     // per coverage entry
    kvg_bool * even_odd;   // per coverage entry
    kvg_bool * exact;      // per coverage entry (kvg_feature_exact_coverage)
} strip_frame;

static int compare_u64(const void * const a, const void * const b)
{
    const unsigned long long x = *(const unsigned long long *)a;
    const unsigned long long y = *(const unsigned long long *)b;
    return x < y ? -1 : (x > y ? 1 : 0);
}

// the locations are the tiles' distinct (coverage, y, x)
static void check_locations(const kvg__bump bump)
{
    kvg__tile * const tiles = malloc((bump.tiles > 0 ? bump.tiles : 1) * sizeof(kvg__tile));
    if (bump.tiles > 0) TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(tiles, api->device.buffers.tiles, bump.tiles * sizeof(kvg__tile)));
    unsigned long long * const keys = malloc((bump.tiles > 0 ? bump.tiles : 1) * sizeof(unsigned long long));
    for (kvg_u32 i = 0; i < bump.tiles; i++) keys[i] = ((unsigned long long)tiles[i].coverage_index << 32) | tiles[i].xy;
    qsort(keys, bump.tiles, sizeof(unsigned long long), compare_u64);
    kvg_u32 distinct = 0;
    for (kvg_u32 i = 0; i < bump.tiles; i++) distinct += i == 0 || keys[i] != keys[i - 1];
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(distinct, bump.locations, backend_name);
    free(keys);
    free(tiles);
}

static void free_frame(strip_frame * const f)
{
    free(f->lines);
    free(f->strips);
    free(f->alphas);
    free(f->clips);
    free(f->even_odd);
    free(f->exact);
}

static void scan_flatten_and_clip(void)
{
    kvg__device * const device = &api->device;
    const kvg__frame_buffers * const b = &device->buffers;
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

// tiling to strips, with whatever clip bounds are on the device
static void tile_sort_and_strip(void)
{
    kvg__device * const device = &api->device;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_tile(device));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_sort_tiles(device));
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_strips(device));
}

static void run_pipeline(void)
{
    scan_flatten_and_clip();
    tile_sort_and_strip();
}

// runs again with the buffer that overflowed grown, until nothing fails
static kvg__bump run_until_it_fits(void)
{
    kvg__frame_buffers * const b = &api->device.buffers;
    run_pipeline();
    kvg__bump bump = read_bump();
    for (int attempt = 0; attempt < 4 && bump.failed != 0u; attempt++)
    {
        if (bump.failed & kvg__bump_stage_flatten)
        {
            TEST_ASSERT_EQUAL(kvg_ok, KVG__GPU_BUFFER_RESERVE(b->lines, bump.lines * sizeof(kvg__line), KVG_NULL));
        }
        else if (bump.failed & kvg__bump_stage_tile)
        {
            TEST_ASSERT_EQUAL(kvg_ok, KVG__GPU_BUFFER_RESERVE(b->tiles, bump.tiles * sizeof(kvg__tile), KVG_NULL));
        }
        else
        {
            kvg_size locations_capacity;
            TEST_ASSERT_EQUAL(kvg_ok, kvg__device_locations_capacity(&api->device, &locations_capacity));
            if (bump.locations > locations_capacity)
            {
                TEST_ASSERT_EQUAL(kvg_ok, kvg__device_alphas_reserve(&api->device, bump.locations));
            }
            else
            {
                TEST_ASSERT_EQUAL(kvg_ok, KVG__GPU_BUFFER_RESERVE(b->strips, bump.strips * sizeof(kvg__strip), KVG_NULL));
            }
        }
        run_pipeline();
        bump = read_bump();
    }
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, bump.failed, backend_name);
    check_locations(bump);
    return bump;
}

static strip_frame read_frame(const kvg__bump bump)
{
    const kvg__frame_buffers * const b = &api->device.buffers;
    strip_frame f;
    f.draws_n = b->info.draws_n;
    f.lines_n = bump.lines;
    f.strips_n = bump.strips;
    f.lines = read_back(b->lines, f.lines_n * sizeof(kvg__line));
    f.strips = read_back(b->strips, f.strips_n * sizeof(kvg__strip));
    // the alpha texture, a location's 4 columns a texel
    f.alphas_n = (kvg_size)api->device.alphas_rows * KVG__ALPHAS_TEXTURE_WIDTH * 4u;
    f.alphas = malloc(f.alphas_n * sizeof(kvg_u32));
    TEST_ASSERT_NOT_NULL(f.alphas);
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_texture_read(api->device.alphas, 0, 0, f.alphas, 0));

    // each draw's clip bounds, resolved: its layer_clips entry or the viewport
    kvg_u32 * const indices = read_back(b->draw_clip_indices, f.draws_n * sizeof(kvg_u32));
    const kvg_size layer_clips_size = buffer_size(b->layer_clips);
    kvg__bbox * const layer_clips = read_back(b->layer_clips, layer_clips_size);
    const kvg__bbox viewport = {
        (kvg_i32)b->info.viewport_x,
        (kvg_i32)b->info.viewport_y,
        (kvg_i32)(b->info.viewport_x + b->info.viewport_width),
        (kvg_i32)(b->info.viewport_y + b->info.viewport_height),
    };
    f.clips = malloc((f.draws_n > 0 ? f.draws_n : 1) * sizeof(kvg__bbox));
    for (kvg_u32 i = 0; i < f.draws_n; i++)
    {
        TEST_ASSERT_TRUE(indices[i] == KVG__NOT_FOUND || indices[i] < layer_clips_size / sizeof(kvg__bbox));
        f.clips[i] = indices[i] == KVG__NOT_FOUND ? viewport : layer_clips[indices[i]];
    }
    free(indices);
    free(layer_clips);

    // each entry's fill rule, the way the device reads it
    const kvg_u32 words_n = kvg__coverage_tag_prefix_tag_words_n(f.draws_n);
    kvg_u32 * const words = read_back(b->coverage_tags, words_n * sizeof(kvg_u32));
    kvg__coverage_monoid * const monoids = read_back(b->coverage_monoids, words_n * sizeof(kvg__coverage_monoid));
    kvg__style * const styles = read_back(b->styles, b->info.styles_n * sizeof(kvg__style));
    f.even_odd = malloc((f.draws_n > 0 ? f.draws_n : 1) * sizeof(kvg_bool));
    for (kvg_u32 i = 0; i < f.draws_n; i++) f.even_odd[i] = kvg__strip_even_odd(words, monoids, styles, i);
    f.exact = malloc((f.draws_n > 0 ? f.draws_n : 1) * sizeof(kvg_bool));
    for (kvg_u32 i = 0; i < f.draws_n; i++) f.exact[i] = kvg__strip_exact_coverage(words, monoids, styles, b->info.stroke_base, i);
    free(words);
    free(monoids);
    free(styles);
    return f;
}

static strip_frame strip_frame_run(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg__api_write_frame(api));
    return read_frame(run_until_it_fits());
}

/************** the reference ****************/

static double alpha_of(const double area, const kvg_bool even_odd)
{
    double coverage = fabs(area);
    if (even_odd) coverage = fabs(area - 2.0 * floor(area * 0.5 + 0.5));
    return fmin(coverage * 255.0 + 0.5, 255.0);
}

// Coverage of one entry's lines over its clip, from scratch: each line adds,
// per pixel row it crosses and per pixel column it passes through, the
// signed area right of it in that pixel and its full height to every pixel
// after; a prefix sum along the row gives each pixel's winding area. The
// grid starts left of every line, so lines left of the clip need no special
// case.
static kvg_u8 * reference_mask(const strip_frame * const f, const kvg_u32 c, const kvg__bbox clip)
{
    const int width = clip.x1 - clip.x0;
    const int height = clip.y1 - clip.y0;
    kvg_u8 * const mask = calloc((size_t)(width > 0 && height > 0 ? width * height : 1), 1);
    if (width <= 0 || height <= 0) return mask;

    int gx0 = clip.x0;
    for (kvg_u32 i = 0; i < f->lines_n; i++)
    {
        if (f->lines[i].coverage_index != c) continue;
        const double lx = fmin(f->lines[i].p0.x, f->lines[i].p1.x);
        if (floor(lx) - 1.0 < gx0) gx0 = (int)floor(lx) - 1;
    }
    const int gw = clip.x1 - gx0 + 2;
    double * const acc = calloc((size_t)gw * (size_t)height, sizeof(double));

    for (kvg_u32 i = 0; i < f->lines_n; i++)
    {
        const kvg__line l = f->lines[i];
        if (l.coverage_index != c || l.p0.y == l.p1.y) continue;
        const double x0 = l.p0.x, y0 = l.p0.y, x1 = l.p1.x, y1 = l.p1.y;
        const double sign = y0 > y1 ? 1.0 : -1.0;
        const double top = fmin(y0, y1), bottom = fmax(y0, y1);
        const int r0 = (int)fmax(floor(top), clip.y0);
        const int r1 = (int)fmin(ceil(bottom), clip.y1);
        for (int r = r0; r < r1; r++)
        {
            const double ya = fmax(top, r), yb = fmin(bottom, r + 1.0);
            if (yb <= ya) continue;
            const double xa = x0 + (ya - y0) * (x1 - x0) / (y1 - y0);
            const double xb = x0 + (yb - y0) * (x1 - x0) / (y1 - y0);
            const double u0 = fmin(xa, xb), u1 = fmax(xa, xb);
            const double h = sign * (yb - ya);
            double * const row = acc + (size_t)(r - clip.y0) * (size_t)gw;
            for (int px = (int)floor(u0); px <= (int)floor(u1); px++)
            {
                const double a = fmax(u0, px), b = fmin(u1, px + 1.0);
                if (b < a) continue;
                if (b == a && u1 > u0) continue;
                const double hp = u1 > u0 ? h * (b - a) / (u1 - u0) : h;
                const double mid = 0.5 * (a + b);
                const int k = px - gx0;
                if (k >= gw - 1) break;
                row[k] += hp * (px + 1.0 - mid);
                row[k + 1] += hp * (mid - px);
            }
        }
    }

    for (int y = 0; y < height; y++)
    {
        double winding = 0.0;
        for (int k = 0; k < gw; k++)
        {
            winding += acc[(size_t)y * (size_t)gw + (size_t)k];
            const int px = gx0 + k;
            if (px >= clip.x0 && px < clip.x1) mask[y * width + (px - clip.x0)] = (kvg_u8)alpha_of(winding, f->even_odd[c]);
        }
    }
    free(acc);
    return mask;
}

// Supersampled coverage, independent of the analytic one: SUBROWS sub-rows a
// pixel (at their centers), each covered exactly in x from the sorted
// crossings of the entry's lines. Pixels where the winding varies by more
// than one take (near enough) this rather than the analytic area.
#define SUBROWS 64
static kvg_u8 * subrow_mask(const strip_frame * const f, const kvg_u32 c, const kvg__bbox clip)
{
    const int width = clip.x1 - clip.x0;
    const int height = clip.y1 - clip.y0;
    kvg_u8 * const mask = calloc((size_t)(width > 0 && height > 0 ? width * height : 1), 1);
    if (width <= 0 || height <= 0) return mask;
    double * const cover = calloc((size_t)width, sizeof(double));
    double * const xs = malloc((f->lines_n + 1u) * sizeof(double));
    int * const ds = malloc((f->lines_n + 1u) * sizeof(int));
    for (int y = 0; y < height; y++)
    {
        for (int x = 0; x < width; x++) cover[x] = 0.0;
        for (int k = 0; k < SUBROWS; k++)
        {
            const double sy = clip.y0 + y + (k + 0.5) / SUBROWS;
            int n = 0;
            for (kvg_u32 i = 0; i < f->lines_n; i++)
            {
                const kvg__line l = f->lines[i];
                if (l.coverage_index != c || l.p0.y == l.p1.y) continue;
                const double top = fmin(l.p0.y, l.p1.y), bottom = fmax(l.p0.y, l.p1.y);
                if (sy < top || sy >= bottom) continue;
                const double t = (sy - l.p0.y) / ((double)l.p1.y - l.p0.y);
                const double x = l.p0.x + t * ((double)l.p1.x - l.p0.x);
                int j = n++;
                for (; j > 0 && xs[j - 1] > x; j--)
                {
                    xs[j] = xs[j - 1];
                    ds[j] = ds[j - 1];
                }
                xs[j] = x;
                ds[j] = l.p0.y > l.p1.y ? 1 : -1;
            }
            int w = 0;
            for (int j = 0; j < n; j++)
            {
                w += ds[j];
                const int filled = f->even_odd[c] ? (w & 1) : w != 0;
                if (!filled || j + 1 == n) continue;
                const double a = fmax(xs[j], clip.x0), b = fmin(xs[j + 1], clip.x1);
                for (int px = (int)floor(a); px < b && px < clip.x1; px++)
                {
                    if (px < clip.x0) continue;
                    cover[px - clip.x0] += fmin(b, px + 1.0) - fmax(a, px);
                }
            }
        }
        for (int x = 0; x < width; x++) mask[y * width + x] = (kvg_u8)fmin(cover[x] / SUBROWS * 255.0 + 0.5, 255.0);
    }
    free(cover);
    free(xs);
    free(ds);
    return mask;
}

/************** checks ****************/

static kvg__bbox clip_in_texture(const kvg__bbox clip)
{
    kvg__bbox b = clip;
    if (b.x0 < 0) b.x0 = 0;
    if (b.y0 < 0) b.y0 = 0;
    if (b.x1 > WIDTH) b.x1 = WIDTH;
    if (b.y1 > HEIGHT) b.y1 = HEIGHT;
    if (b.x1 < b.x0) b.x1 = b.x0;
    if (b.y1 < b.y0) b.y1 = b.y0;
    return b;
}

// Paints entry c's strips into a mask over its clip (checking each lands
// inside it, in one wide tile, on no pixel twice) and compares the mask with
// the reference. Returns the number of pixels painted.
static kvg_u32 check_coverage(const strip_frame * const f, const kvg_u32 c)
{
    char message[256];
    const kvg__bbox clip = clip_in_texture(f->clips[c]);
    const int width = clip.x1 - clip.x0;
    const int height = clip.y1 - clip.y0;
    const size_t n = (size_t)(width > 0 && height > 0 ? width * height : 1);
    int * const painted = malloc(n * sizeof(int));
    for (size_t i = 0; i < n; i++) painted[i] = -1;
    kvg_u32 painted_n = 0;

    for (kvg_u32 s = 0; s < f->strips_n; s++)
    {
        const kvg__strip strip = f->strips[s];
        if (strip.coverage_index != c) continue;
        const kvg_u32 x = strip.xy & 0xffffu;
        const kvg_u32 y = strip.xy >> 16u;
        const kvg_u32 dense = kvg__strip_dense(strip);
        const kvg_u32 solid = kvg__strip_solid(strip);
        const kvg_u32 rows = kvg__strip_rows(strip);
        snprintf(message, sizeof(message), "%s: entry %u strip %u at %u, %u dense %u solid %u rows %x",
            backend_name, c, s, x, y, dense, solid, rows);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, y % KVG__TILE_HEIGHT, message);
        if (dense + solid > 0)
        {
            TEST_ASSERT_EQUAL_UINT32_MESSAGE(x / KVG__WIDE_TILE_WIDTH, (x + dense + solid - 1) / KVG__WIDE_TILE_WIDTH, message);
        }
        TEST_ASSERT_TRUE_MESSAGE(rows != 0 && dense + solid > 0, message);
        if (dense > 0)
        {
            TEST_ASSERT_TRUE_MESSAGE(strip.alpha + dense <= f->alphas_n, message);
            // culled: the dense part starts on a column with coverage in
            // its rows, and ends on one unless a solid part follows
            kvg_u32 mask = 0;
            for (kvg_u32 r = 0; r < KVG__TILE_HEIGHT; r++) mask |= (rows & (1u << r)) ? 0xffu << (8u * r) : 0u;
            TEST_ASSERT_TRUE_MESSAGE((f->alphas[strip.alpha] & mask) != 0, message);
            if (solid == 0) TEST_ASSERT_TRUE_MESSAGE((f->alphas[strip.alpha + dense - 1] & mask) != 0, message);
        }

        for (kvg_u32 r = 0; r < KVG__TILE_HEIGHT; r++)
        {
            if (!(rows & (1u << r))) continue;
            const int py = (int)(y + r);
            for (kvg_u32 i = 0; i < dense + solid; i++)
            {
                const int px = (int)(x + i);
                snprintf(message, sizeof(message), "%s: entry %u strip %u paints %d, %d outside its clip %d, %d, %d, %d or twice",
                    backend_name, c, s, px, py, clip.x0, clip.y0, clip.x1, clip.y1);
                TEST_ASSERT_TRUE_MESSAGE(px >= clip.x0 && px < clip.x1 && py >= clip.y0 && py < clip.y1, message);
                int * const at = &painted[(py - clip.y0) * width + (px - clip.x0)];
                TEST_ASSERT_EQUAL_INT_MESSAGE(-1, *at, message);
                *at = i < dense ? (int)((f->alphas[strip.alpha + i] >> (8u * r)) & 0xffu) : 255;
                painted_n++;
            }
        }
    }

    kvg_u8 * const expected = reference_mask(f, c, clip);
    kvg_u8 * const sampled = subrow_mask(f, c, clip);
    kvg_u32 wrong = 0;
    for (int y = 0; y < height; y++)
    {
        for (int x = 0; x < width; x++)
        {
            const int got = painted[y * width + x] < 0 ? 0 : painted[y * width + x];
            const int want = expected[y * width + x];
            // exact coverage: the supersampled reference's (to its own
            // sampling); else area's
            if (f->exact[c] ? abs(got - sampled[y * width + x]) <= TOLERANCE + 3 : abs(got - want) <= TOLERANCE) continue;
            if (wrong < 8)
            {
                printf("%s: entry %u pixel %d, %d: %d, expected %d (sampled %d)\n",
                    backend_name, c, clip.x0 + x, clip.y0 + y, got, want, sampled[y * width + x]);
            }
            wrong++;
        }
    }
    snprintf(message, sizeof(message), "%s: entry %u has %u pixels off the reference", backend_name, c, wrong);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, wrong, message);

    free(expected);
    free(sampled);
    free(painted);
    return painted_n;
}

static void check_frame(const strip_frame * const f)
{
    char message[200];
    for (kvg_u32 s = 1; s < f->strips_n; s++)
    {
        const kvg__strip a = f->strips[s - 1];
        const kvg__strip b = f->strips[s];
        snprintf(message, sizeof(message), "%s: strip %u out of order", backend_name, s);
        TEST_ASSERT_TRUE_MESSAGE(a.coverage_index <= b.coverage_index, message);
        if (a.coverage_index == b.coverage_index)
        {
            TEST_ASSERT_TRUE_MESSAGE((a.xy >> 16u) < (b.xy >> 16u) ||
                ((a.xy >> 16u) == (b.xy >> 16u) && (a.xy & 0xffffu) <= (b.xy & 0xffffu)), message);
        }
    }
    for (kvg_u32 s = 0; s < f->strips_n; s++) TEST_ASSERT_TRUE(f->strips[s].coverage_index < f->draws_n);
    for (kvg_u32 c = 0; c < f->draws_n; c++) check_coverage(f, c);
}

/************** scenes ****************/

static void fill_only(const kvg_fill_kind fill)
{
    const kvg_stroke no_stroke = { .width = 0.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&no_stroke));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(fill));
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

// a five-pointed star drawn in one stroke: its center winds twice
static void star(const float cx, const float cy, const float r)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    for (int i = 0; i < 5; i++)
    {
        const float a = -1.5707963f + (float)(i * 2 % 5) * 1.2566371f;
        const float x = cx + r * cosf(a);
        const float y = cy + r * sinf(a);
        TEST_ASSERT_EQUAL(kvg_ok, i == 0 ? kvg_move_to(x, y) : kvg_line_to(x, y));
    }
    TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
}

// the painted value of entry c at a pixel (0 when unpainted)
static int painted_at(const strip_frame * const f, const kvg_u32 c, const kvg_u32 px, const kvg_u32 py)
{
    for (kvg_u32 s = 0; s < f->strips_n; s++)
    {
        const kvg__strip strip = f->strips[s];
        if (strip.coverage_index != c) continue;
        const kvg_u32 x = strip.xy & 0xffffu;
        const kvg_u32 y = strip.xy >> 16u;
        const kvg_u32 dense = kvg__strip_dense(strip);
        if (py < y || py >= y + KVG__TILE_HEIGHT || !(kvg__strip_rows(strip) & (1u << (py - y)))) continue;
        if (px < x || px >= x + dense + kvg__strip_solid(strip)) continue;
        return px < x + dense ? (int)((f->alphas[strip.alpha + px - x] >> (8u * (py - y))) & 0xffu) : 255;
    }
    return 0;
}

/************** tests ****************/

void test_empty_frame(void)
{
    strip_frame f = strip_frame_run();
    TEST_ASSERT_EQUAL_UINT32(0, f.strips_n);
    free_frame(&f);
}

void test_rectangles(void)
{
    fill_only(kvg_fill_non_zero);
    rect_path(8.0f, 8.0f, 40.0f, 24.0f);
    rect_path(10.3f, 5.6f, 77.7f, 30.2f);
    rect_path(100.2f, 100.2f, 100.7f, 100.9f);
    rect_path(300.0f, 40.0f, 200.0f, 90.0f);
    strip_frame f = strip_frame_run();
    check_frame(&f);

    // pixel aligned: exact inside and outside
    TEST_ASSERT_EQUAL_INT(255, painted_at(&f, 0, 8, 8));
    TEST_ASSERT_EQUAL_INT(255, painted_at(&f, 0, 39, 23));
    TEST_ASSERT_EQUAL_INT(0, painted_at(&f, 0, 40, 23));
    TEST_ASSERT_EQUAL_INT(0, painted_at(&f, 0, 7, 8));
    // a quarter of the half-pixel square's area
    TEST_ASSERT_INT_WITHIN(1, (int)(0.5 * 0.7 * 255.0 + 0.5), painted_at(&f, 2, 100, 100));
    // wound the other way
    TEST_ASSERT_EQUAL_INT(255, painted_at(&f, 3, 250, 60));
    free_frame(&f);
}

static void fill_rules(const kvg_bool exact)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_feature(kvg_feature_exact_coverage, exact));
    fill_only(kvg_fill_non_zero);
    star(80.0f, 80.0f, 60.0f);
    fill_only(kvg_fill_even_odd);
    star(240.0f, 80.0f, 60.0f);

    // two squares wound the same way in one path: nonzero fills the
    // inner one, even-odd leaves it a hole
    for (int i = 0; i < 2; i++)
    {
        fill_only(i == 0 ? kvg_fill_non_zero : kvg_fill_even_odd);
        const float x = 400.0f + 160.0f * (float)i;
        TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(x, 20.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x + 120.0f, 20.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x + 120.0f, 140.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x, 140.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(x + 30.0f, 50.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x + 90.0f, 50.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x + 90.0f, 110.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(x + 30.0f, 110.0f));
        TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
        TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
    }
    strip_frame f = strip_frame_run();
    TEST_ASSERT_FALSE(f.even_odd[0]);
    TEST_ASSERT_TRUE(f.even_odd[1]);
    for (kvg_u32 c = 0; c < 4u; c++) TEST_ASSERT_EQUAL(exact, f.exact[c]);
    check_frame(&f);

    TEST_ASSERT_EQUAL_INT(255, painted_at(&f, 0, 80, 80));
    TEST_ASSERT_EQUAL_INT(0, painted_at(&f, 1, 240, 80));
    TEST_ASSERT_EQUAL_INT(255, painted_at(&f, 2, 460, 80));
    TEST_ASSERT_EQUAL_INT(0, painted_at(&f, 3, 620, 80));
    TEST_ASSERT_EQUAL_INT(255, painted_at(&f, 3, 570, 80));
    free_frame(&f);
}

void test_fill_rules(void)
{
    fill_rules(kvg_false);
}

void test_fill_rules_exact(void)
{
    fill_rules(kvg_true);
}

// A square as two triangles wound opposite ways, in one nonzero path: area
// cancels along the diagonal they share (a seam), exact coverage doesn't.
// Returns the least alpha along it.
static int seam_least(const kvg_bool exact)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_feature(kvg_feature_exact_coverage, exact));
    fill_only(kvg_fill_non_zero);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(20.3f, 20.6f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(220.3f, 20.6f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(220.3f, 220.6f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(20.3f, 20.6f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(20.3f, 220.6f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(220.3f, 220.6f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
    strip_frame f = strip_frame_run();
    TEST_ASSERT_EQUAL(exact, f.exact[0]);
    if (exact) check_frame(&f);
    int least = 255;
    for (int i = 30; i < 210; i++)
    {
        const int a = painted_at(&f, 0, (kvg_u32)i, (kvg_u32)i);
        if (a < least) least = a;
    }
    free_frame(&f);
    return least;
}

void test_seams(void)
{
    // area leaves a seam; exact coverage none
    TEST_ASSERT_LESS_THAN_INT(200, seam_least(kvg_false));
}

void test_seams_exact(void)
{
    TEST_ASSERT_GREATER_OR_EQUAL_INT(253, seam_least(kvg_true));
}

// curves, strokes over fills, and enough of them for many workgroups
static void scene_circles(void)
{
    const kvg_stroke stroke = { .width = 3.0f, .join = kvg_join_round, .start_cap = kvg_cap_round, .end_cap = kvg_cap_round, .miter_limit = 4.0f };
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_stroke(&stroke));
    for (int i = 0; i < 60; i++)
    {
        TEST_ASSERT_EQUAL(kvg_ok, kvg_set_fill(i % 3 == 0 ? kvg_fill_none : (i % 3 == 1 ? kvg_fill_non_zero : kvg_fill_even_odd)));
        circle(20.0f + (float)(i % 12) * 83.3f, 20.0f + (float)(i / 12) * 47.7f, 6.0f + (float)(i % 7) * 3.1f);
    }
    strip_frame f = strip_frame_run();
    TEST_ASSERT_TRUE(f.strips_n > 2 * KVG__STRIP_WG);
    const kvg__bump bump = read_bump();
    printf("%s: scene: %u tiles, %u locations, %u strips\n", backend_name, bump.tiles, bump.locations, bump.strips);
    check_frame(&f);
    free_frame(&f);
}

void test_scene(void)
{
    scene_circles();
}

// the same with exact coverage: strokes' joins and caps overlap
void test_scene_exact(void)
{
    TEST_ASSERT_EQUAL(kvg_ok, kvg_set_feature(kvg_feature_exact_coverage, kvg_true));
    scene_circles();
}

// a shape wider than a wide tile: strips split at every wide tile, and its
// filled interior becomes solid-only strips past the first
void test_wide_shapes_split_at_wide_tiles(void)
{
    fill_only(kvg_fill_non_zero);
    rect_path(3.5f, 10.0f, 1000.5f, 50.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(10.0f, 60.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(1010.0f, 70.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(20.0f, 200.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
    strip_frame f = strip_frame_run();
    check_frame(&f);

    kvg_u32 solid_only = 0;
    for (kvg_u32 s = 0; s < f.strips_n; s++)
    {
        if (f.strips[s].coverage_index == 0 && kvg__strip_dense(f.strips[s]) == 0 && kvg__strip_solid(f.strips[s]) > 0) solid_only++;
    }
    // The rows from y = 12 to 44: in each, the wide tiles at 256, 512 and
    // 768 are solid. The rows at 8 and 48 hold the horizontal edges, which
    // tile their whole width.
    TEST_ASSERT_EQUAL_UINT32(27, solid_only);
    TEST_ASSERT_EQUAL_INT(255, painted_at(&f, 0, 600, 30));
    free_frame(&f);
}

// Clip bounds clip the strips to the pixel: write a box per entry over the
// computed ones (off tile edges, empty, inside a shape, and around shapes
// that cross it on every side), then run tiling and strips.
void test_strips_stay_in_their_clip(void)
{
    fill_only(kvg_fill_non_zero);
    for (int i = 0; i < 6; i++) circle(60.0f + 120.0f * (float)i, 70.0f, 50.0f);
    rect_path(-50.0f, -20.0f, 1100.0f, 300.0f);
    fill_only(kvg_fill_even_odd);
    star(500.0f, 180.0f, 70.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg__api_write_frame(api));
    run_until_it_fits();

    kvg__device * const device = &api->device;
    const kvg__frame_buffers * const b = &device->buffers;
    TEST_ASSERT_EQUAL_UINT32(8, b->info.draws_n);
    const kvg__bbox clips[8] = {
        { 13, 21, 61, 101 },
        { 150, 30, 151, 110 },
        { 250, 50, 250, 90 },      // empty
        { 383, 55, 397, 85 },      // inside the circle
        { 430, 0, 600, 256 },
        { 601, 37, 1003, 59 },     // the right half of a circle and beyond
        { 5, 133, 1019, 255 },     // the rectangle covers all of it
        { 455, 117, 545, 241 },
    };
    kvg_u32 indices[8];
    for (kvg_u32 i = 0; i < 8; i++) indices[i] = i;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_flatten(device));
    TEST_ASSERT_EQUAL(kvg_ok, KVG__GPU_BUFFER_RESERVE(device->buffers.layer_clips, sizeof(clips), KVG_NULL));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(b->draw_clip_indices, indices, sizeof(indices)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(b->layer_clips, clips, sizeof(clips)));
    tile_sort_and_strip();
    const kvg__bump bump = read_bump();
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, bump.failed, backend_name);

    strip_frame f = read_frame(bump);
    TEST_ASSERT_EQUAL_MEMORY(clips, f.clips, sizeof(clips));
    check_frame(&f);

    for (kvg_u32 s = 0; s < f.strips_n; s++) TEST_ASSERT_NOT_EQUAL_UINT32(2, f.strips[s].coverage_index);
    TEST_ASSERT_EQUAL_INT(255, painted_at(&f, 3, 383, 55));
    TEST_ASSERT_EQUAL_INT(255, painted_at(&f, 3, 396, 84));
    TEST_ASSERT_EQUAL_INT(255, painted_at(&f, 6, 5, 133));
    TEST_ASSERT_EQUAL_INT(255, painted_at(&f, 6, 1018, 254));
    TEST_ASSERT_EQUAL_UINT32(1018 - 5 + 1, (kvg_u32)check_coverage(&f, 6) / (254 - 133 + 1));
    free_frame(&f);
}

// A clip whose top edge cuts a tile row: columns covered only in the rows
// above it have nothing to show, so the strip starts after them.
void test_clip_rows_trim_strips(void)
{
    fill_only(kvg_fill_non_zero);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(40.0f, 100.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(80.0f, 100.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(80.0f, 110.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(60.0f, 110.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(60.0f, 102.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(40.0f, 102.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg__api_write_frame(api));
    run_until_it_fits();

    kvg__device * const device = &api->device;
    const kvg__frame_buffers * const b = &device->buffers;
    const kvg__bbox clip = { 0, 102, 1024, 256 };
    const kvg_u32 index = 0;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_flatten(device));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(b->draw_clip_indices, &index, sizeof(index)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(b->layer_clips, &clip, sizeof(clip)));
    tile_sort_and_strip();
    const kvg__bump bump = read_bump();
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(0, bump.failed, backend_name);
    strip_frame f = read_frame(bump);
    check_frame(&f);

    // the tile row at 100 starts at 60
    kvg_u32 found = 0;
    for (kvg_u32 s = 0; s < f.strips_n; s++)
    {
        if ((f.strips[s].xy >> 16u) != 100u) continue;
        TEST_ASSERT_EQUAL_UINT32(60, f.strips[s].xy & 0xffffu);
        TEST_ASSERT_EQUAL_UINT32(0xc, kvg__strip_rows(f.strips[s]));
        found++;
    }
    TEST_ASSERT_TRUE(found > 0);
    free_frame(&f);
}

// a viewport offsets drawing and bounds the strips
void test_viewport(void)
{
    use_viewport(6, 10, 50, 30);
    fill_only(kvg_fill_non_zero);
    rect_path(1.0f, 1.0f, 9.0f, 5.0f);
    rect_path(-30.0f, -20.0f, 80.0f, 60.0f);
    rect_path(-40.0f, 3.0f, -20.0f, 21.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg_begin_path());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_move_to(-25.0f, 2.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(20.0f, 25.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_line_to(-25.0f, 28.0f));
    TEST_ASSERT_EQUAL(kvg_ok, kvg_close());
    TEST_ASSERT_EQUAL(kvg_ok, kvg_end_path());
    strip_frame f = strip_frame_run();
    check_frame(&f);

    // the rectangle around the viewport fills all of it
    TEST_ASSERT_EQUAL_UINT32(50 * 30, check_coverage(&f, 1));
    // the one left of it has tiles in the first column, but its edges
    // cancel there: no coverage, so no strips
    for (kvg_u32 s = 0; s < f.strips_n; s++) TEST_ASSERT_NOT_EQUAL_UINT32(2, f.strips[s].coverage_index);
    free_frame(&f);
}

// too few strip records: the stage fails and says how many it needs
void test_overflow(void)
{
    fill_only(kvg_fill_non_zero);
    for (int i = 0; i < 40; i++) circle(30.0f + (float)(i % 10) * 98.0f, 30.0f + (float)(i / 10) * 60.0f, 25.0f);
    strip_frame f = strip_frame_run();
    const kvg_u32 needed = f.strips_n;
    TEST_ASSERT_TRUE(needed > 64);
    free_frame(&f);

    kvg__frame_buffers * const b = &api->device.buffers;
    kvg__gpu_buffer_free((koi_dptr(void) *)&b->strips);
    TEST_ASSERT_EQUAL(kvg_ok, KVG__GPU_BUFFER_RESERVE(b->strips, 64 * sizeof(kvg__strip), KVG_NULL));
    kvg_size capacity;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_strips_capacity(&api->device, &capacity));
    run_pipeline();
    kvg__bump bump = read_bump();
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(capacity < needed ? kvg__bump_stage_strip : 0u, bump.failed, backend_name);
    TEST_ASSERT_EQUAL_UINT32(needed, bump.strips);

    bump = run_until_it_fits();
    TEST_ASSERT_EQUAL_UINT32(needed, bump.strips);
    f = read_frame(bump);
    check_frame(&f);
    free_frame(&f);
}

// too few locations for the alphas: the stage fails before any strip, and
// says how many it needs
void test_location_overflow(void)
{
    fill_only(kvg_fill_non_zero);
    for (int i = 0; i < 40; i++) circle(30.0f + (float)(i % 10) * 98.0f, 30.0f + (float)(i / 10) * 60.0f, 60.0f);
    strip_frame f = strip_frame_run();
    const kvg_u32 needed = read_bump().locations;
    const kvg_u32 strips_n = f.strips_n;
    // more than the alpha texture's smallest capacity, a row
    TEST_ASSERT_TRUE(needed > KVG__ALPHAS_TEXTURE_WIDTH);
    free_frame(&f);

    kvg__device_alphas_free(&api->device);
    TEST_ASSERT_EQUAL(kvg_ok, kvg__device_alphas_reserve(&api->device, 64));
    run_pipeline();
    kvg__bump bump = read_bump();
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(kvg__bump_stage_strip, bump.failed, backend_name);
    TEST_ASSERT_EQUAL_UINT32(needed, bump.locations);
    TEST_ASSERT_EQUAL_UINT32(0, bump.strips);

    bump = run_until_it_fits();
    TEST_ASSERT_EQUAL_UINT32(needed, bump.locations);
    TEST_ASSERT_EQUAL_UINT32(strips_n, bump.strips);
    f = read_frame(bump);
    check_frame(&f);
    free_frame(&f);
}

// a failed tiling makes no strips
void test_failed_tiling_strips_nothing(void)
{
    fill_only(kvg_fill_non_zero);
    for (int i = 0; i < 20; i++) circle(30.0f + (float)(i % 10) * 98.0f, 30.0f + (float)(i / 10) * 60.0f, 25.0f);
    TEST_ASSERT_EQUAL(kvg_ok, kvg__api_write_frame(api));
    kvg__frame_buffers * const b = &api->device.buffers;
    kvg__gpu_buffer_free((koi_dptr(void) *)&b->tiles);
    TEST_ASSERT_EQUAL(kvg_ok, KVG__GPU_BUFFER_RESERVE(b->tiles, 16 * sizeof(kvg__tile), KVG_NULL));
    run_pipeline();
    const kvg__bump bump = read_bump();
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(kvg__bump_stage_tile, bump.failed, backend_name);
    TEST_ASSERT_EQUAL_UINT32(0, bump.strips);
}

// more distinct gradients than the cache holds (8 here): the one past it is
// kvg_alloc (not written past the cache's end); one it has still expands
void test_gradients_past_capacity(void)
{
    kvg__gradient_cache * const cache = &kvg_get_api()->gradients;
    kvg_color_stop stops[9][2];
    for (int i = 0; i < 9; i++)
    {
        stops[i][0] = (kvg_color_stop){ 0.0f, { .c = { 1, 0, 0, 1 } } };
        stops[i][1] = (kvg_color_stop){ 1.0f, { .c = { 0, (float)i / 10.0f, 1, 1 } } };
        kvg__gradient_ramp ramp;
        const kvg_result r = kvg__gradient_cache_expand(cache, (kvg_stops){ .len = 2, .stops = stops[i] }, &ramp);
        TEST_ASSERT_EQUAL(i < 8 ? kvg_ok : kvg_alloc, r);
    }
    kvg__gradient_ramp ramp;
    TEST_ASSERT_EQUAL(kvg_ok, kvg__gradient_cache_expand(cache, (kvg_stops){ .len = 2, .stops = stops[3] }, &ramp));
    TEST_ASSERT_EQUAL_UINT32(8, (kvg_u32)cache->len);
}

/************** main ****************/

static void run_all(void)
{
    RUN_TEST(test_empty_frame);
    RUN_TEST(test_rectangles);
    RUN_TEST(test_fill_rules);
    RUN_TEST(test_fill_rules_exact);
    RUN_TEST(test_seams);
    RUN_TEST(test_seams_exact);
    RUN_TEST(test_scene);
    RUN_TEST(test_scene_exact);
    RUN_TEST(test_wide_shapes_split_at_wide_tiles);
    RUN_TEST(test_strips_stay_in_their_clip);
    RUN_TEST(test_viewport);
    RUN_TEST(test_clip_rows_trim_strips);
    RUN_TEST(test_overflow);
    RUN_TEST(test_location_overflow);
    RUN_TEST(test_failed_tiling_strips_nothing);
    RUN_TEST(test_gradients_past_capacity);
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
