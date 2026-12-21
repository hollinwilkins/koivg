#include "unity.h"
#include "unity_internals.h"

#define HWOTF_IMPLEMENTATION
#include "hw_otf.h"
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#define KB_TEXT_SHAPE_IMPLEMENTATION
#include "kb_text_shape.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PLEX "tests/assets/fonts/IBM_Plex_Mono/IBMPlexMono-Regular.ttf"
#define ARABIC "tests/assets/fonts/noto-sans-arabic/noto-sans-arabic-arabic-400-normal.ttf"
#define ITHACA "tests/assets/fonts/ithaca/ithaca.ttf"
#define CJK "tests/assets/fonts/noto-sans-traditional-chinese/NotoSansCJKtc-Regular.otf"
#define OPEN_SANS "tests/assets/fonts/open-sans/OpenSans[wdth,wght].ttf"
#define ADOBE_VF "tests/assets/fonts/adobe-vf-prototype/AdobeVFPrototype.otf"
#define COLR_STATIC "tests/assets/fonts/colr-test/test_glyphs-glyf_colr_1.ttf"
#define COLR_VARIABLE "tests/assets/fonts/colr-test/test_glyphs-glyf_colr_1_variable.ttf"

typedef struct file
{
    unsigned char * data;
    long size;
} file;

static file load(const char * path)
{
    file f = { 0 };
    FILE * fp = fopen(path, "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(fp, path);
    fseek(fp, 0, SEEK_END);
    f.size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    f.data = malloc((size_t)f.size);
    TEST_ASSERT_EQUAL(1, fread(f.data, (size_t)f.size, 1, fp));
    fclose(fp);
    return f;
}

static hwotf_font init(file f)
{
    hwotf_font font;
    TEST_ASSERT_EQUAL(hwotf_ok, hwotf_font_init(&font, f.data, (hwotf_size)f.size, 0));
    return font;
}

static void * glyph_buffer;
static hwotf_size glyph_buffer_size;

static void * buffer_for(const hwotf_font * font)
{
    const hwotf_size size = hwotf_font_buffer_size(font);
    if (size > glyph_buffer_size)
    {
        glyph_buffer = realloc(glyph_buffer, size);
        glyph_buffer_size = size;
    }
    return glyph_buffer;
}

void setUp(void)
{
}

void tearDown(void)
{
}

/************** recording outlines ****************/

typedef struct command
{
    char op; // m, l, q
    float cx, cy, x, y;
} command;

typedef struct recording
{
    command commands[4096];
    int len;
    float sx, sy, x, y;
} recording;

static void push(recording * r, char op, float cx, float cy, float x, float y)
{
    // drop zero-length lines: stb closes every contour with one, hwotf only when it moves
    if (op == 'l' && x == r->x && y == r->y) return;
    TEST_ASSERT_LESS_THAN(4096, r->len);
    r->commands[r->len++] = (command){ op, cx, cy, x, y };
    r->x = x;
    r->y = y;
}

static void rec_move(void * user, float x, float y)
{
    recording * r = user;
    r->sx = x;
    r->sy = y;
    r->x = x + 1.0f;
    push(r, 'm', 0.0f, 0.0f, x, y);
}

static void rec_line(void * user, float x, float y) { push(user, 'l', 0.0f, 0.0f, x, y); }
static void rec_quad(void * user, float cx, float cy, float x, float y) { push(user, 'q', cx, cy, x, y); }
static void rec_cubic(void * user, float c1x, float c1y, float c2x, float c2y, float x, float y)
{
    recording * r = user;
    push(r, 'c', c1x, c1y, c2x, c2y);
    push(r, 'C', 0.0f, 0.0f, x, y);
}

static void rec_close(void * user)
{
    recording * r = user;
    push(r, 'l', 0.0f, 0.0f, r->sx, r->sy);
}

static const hwotf_sink recording_sink = {
    .move_to = rec_move, .line_to = rec_line, .quad_to = rec_quad, .cubic_to = rec_cubic, .close = rec_close,
};

static void stb_record(const stbtt_fontinfo * info, int glyph, recording * r)
{
    stbtt_vertex * v = NULL;
    const int n = stbtt_GetGlyphShape(info, glyph, &v);
    r->len = 0;
    for (int i = 0; i < n; i++)
    {
        if (v[i].type == STBTT_vmove) rec_move(r, v[i].x, v[i].y);
        else if (v[i].type == STBTT_vline) rec_line(r, v[i].x, v[i].y);
        else if (v[i].type == STBTT_vcurve) rec_quad(r, v[i].cx, v[i].cy, v[i].x, v[i].y);
        else if (v[i].type == STBTT_vcubic) rec_cubic(r, v[i].cx, v[i].cy, v[i].cx1, v[i].cy1, v[i].x, v[i].y);
    }
    stbtt_FreeShape(info, v);
}

// stb rounds implied midpoints and component transforms to integers
static int compare_with_stb(const char * path)
{
    file f = load(path);
    hwotf_font font = init(f);
    stbtt_fontinfo info;
    TEST_ASSERT_TRUE(stbtt_InitFont(&info, f.data, 0));
    void * buffer = buffer_for(&font);
    static recording a, b;
    int checked = 0;
    for (hwotf_u32 g = 0; g < font.glyph_count; g++)
    {
        a = (recording){ 0 };
        hwotf_size need;
        hwotf_sink sink = recording_sink;
        sink.user = &a;
        TEST_ASSERT_EQUAL(hwotf_ok, hwotf_glyph_outline(&font, NULL, g, &sink, glyph_buffer_size, buffer, &need));
        stb_record(&info, (int)g, &b);
        char message[64];
        snprintf(message, sizeof(message), "%s glyph %u", path, g);
        TEST_ASSERT_EQUAL_INT_MESSAGE(b.len, a.len, message);
        for (int i = 0; i < a.len; i++)
        {
            TEST_ASSERT_EQUAL_CHAR_MESSAGE(b.commands[i].op, a.commands[i].op, message);
            TEST_ASSERT_FLOAT_WITHIN_MESSAGE(1.0f, b.commands[i].x, a.commands[i].x, message);
            TEST_ASSERT_FLOAT_WITHIN_MESSAGE(1.0f, b.commands[i].y, a.commands[i].y, message);
            TEST_ASSERT_FLOAT_WITHIN_MESSAGE(1.0f, b.commands[i].cx, a.commands[i].cx, message);
            TEST_ASSERT_FLOAT_WITHIN_MESSAGE(1.0f, b.commands[i].cy, a.commands[i].cy, message);
        }

        int x0, y0, x1, y1;
        hwotf_box box;
        TEST_ASSERT_EQUAL(hwotf_ok, hwotf_glyph_box(&font, NULL, g, 0, NULL, NULL, &box));
        if (stbtt_GetGlyphBox(&info, (int)g, &x0, &y0, &x1, &y1))
        {
            TEST_ASSERT_EQUAL_FLOAT_MESSAGE((float)x0, box.x0, message);
            TEST_ASSERT_EQUAL_FLOAT_MESSAGE((float)y1, box.y1, message);
        }

        int advance, lsb;
        float hw_advance;
        stbtt_GetGlyphHMetrics(&info, (int)g, &advance, &lsb);
        TEST_ASSERT_EQUAL(hwotf_ok, hwotf_glyph_advance(&font, NULL, g, 0, NULL, NULL, &hw_advance));
        TEST_ASSERT_EQUAL_FLOAT_MESSAGE((float)advance, hw_advance, message);
        checked++;
    }
    free(f.data);
    return checked;
}

/************** tests ****************/

static void test_font_count(void)
{
    file f = load(PLEX);
    TEST_ASSERT_EQUAL_UINT32(1, hwotf_font_count(f.data, (hwotf_size)f.size));
    TEST_ASSERT_EQUAL_UINT32(0, hwotf_font_count(f.data + 1, (hwotf_size)f.size - 1));
    TEST_ASSERT_EQUAL_UINT32(0, hwotf_font_count(f.data, 4));
    hwotf_font font;
    TEST_ASSERT_EQUAL(hwotf_error, hwotf_font_init(&font, f.data, (hwotf_size)f.size, 1));
    TEST_ASSERT_EQUAL(hwotf_error, hwotf_font_init(&font, f.data, 64, 0));
    font = init(f);
    TEST_ASSERT_EQUAL(hwotf_outlines_glyf, font.outlines);
    TEST_ASSERT_EQUAL_UINT32(0, hwotf_axis_count(&font));
    free(f.data);
}

static void test_static_outlines_match_stb(void)
{
    TEST_ASSERT_GREATER_THAN(1000, compare_with_stb(PLEX));
    TEST_ASSERT_GREATER_THAN(1000, compare_with_stb(ARABIC));
    TEST_ASSERT_GREATER_THAN(1000, compare_with_stb(ITHACA));
}

static void test_cmap_matches_stb(void)
{
    const char * paths[] = { PLEX, ARABIC, CJK, OPEN_SANS };
    for (int p = 0; p < 4; p++)
    {
        file f = load(paths[p]);
        hwotf_font font = init(f);
        stbtt_fontinfo info;
        TEST_ASSERT_TRUE(stbtt_InitFont(&info, f.data, 0));
        int mapped = 0;
        for (hwotf_u32 c = 0; c < 0x30000u; c++)
        {
            const hwotf_u32 g = hwotf_glyph_index(&font, c);
            TEST_ASSERT_EQUAL_UINT32_MESSAGE((hwotf_u32)stbtt_FindGlyphIndex(&info, (int)c), g, paths[p]);
            mapped += g != 0u;
        }
        TEST_ASSERT_GREATER_THAN(200, mapped);
        free(f.data);
    }
}

static void test_names_match_stb(void)
{
    file f = load(OPEN_SANS);
    hwotf_font font = init(f);
    stbtt_fontinfo info;
    TEST_ASSERT_TRUE(stbtt_InitFont(&info, f.data, 0));
    const hwotf_u8 * name;
    hwotf_u32 len;
    TEST_ASSERT_EQUAL(hwotf_ok, hwotf_font_name(&font, 1, 3, 1, 0x409, &name, &len));
    int stb_len;
    const char * stb_name = stbtt_GetFontNameString(&info, &stb_len, 3, 1, 0x409, 1);
    TEST_ASSERT_EQUAL_INT(stb_len, (int)len);
    TEST_ASSERT_EQUAL_PTR(stb_name, name);
    // "Open Sans" in UTF-16BE
    TEST_ASSERT_EQUAL_UINT32(18, len);
    TEST_ASSERT_EQUAL_UINT8('O', name[1]);
    TEST_ASSERT_EQUAL(hwotf_error, hwotf_font_name(&font, 1, 3, 1, 0x1234, &name, &len));
    free(f.data);
}

static void test_cff_outlines_match_stb(void)
{
    // CID-keyed CFF, every glyph
    TEST_ASSERT_GREATER_THAN(60000, compare_with_stb(CJK));

    file f = load(CJK);
    hwotf_font font = init(f);
    TEST_ASSERT_EQUAL(hwotf_outlines_cff, font.outlines);
    const hwotf_u32 g = hwotf_glyph_index(&font, 0x4E2D);
    TEST_ASSERT_NOT_EQUAL(0, g);
    hwotf_points points;
    TEST_ASSERT_EQUAL(hwotf_unsupported, hwotf_glyph_points(&font, NULL, g, 0, NULL, NULL, &points));
    float advance;
    TEST_ASSERT_EQUAL(hwotf_ok, hwotf_glyph_advance(&font, NULL, g, 0, NULL, NULL, &advance));
    TEST_ASSERT_EQUAL_FLOAT(1000.0f, advance);
    TEST_ASSERT_EQUAL_UINT16(1000, hwotf_font_metrics(&font).units_per_em);
    free(f.data);
}

static void test_axes_and_instances(void)
{
    file f = load(OPEN_SANS);
    hwotf_font font = init(f);
    TEST_ASSERT_EQUAL_UINT32(2, hwotf_axis_count(&font));
    hwotf_axis axis;
    TEST_ASSERT_EQUAL(hwotf_ok, hwotf_get_axis(&font, 0, &axis));
    TEST_ASSERT_EQUAL_HEX32(HWOTF_TAG('w', 'g', 'h', 't'), axis.tag);
    TEST_ASSERT_EQUAL_FLOAT(300.0f, axis.min);
    TEST_ASSERT_EQUAL_FLOAT(400.0f, axis.def);
    TEST_ASSERT_EQUAL_FLOAT(800.0f, axis.max);
    TEST_ASSERT_EQUAL(hwotf_ok, hwotf_get_axis(&font, 1, &axis));
    TEST_ASSERT_EQUAL_HEX32(HWOTF_TAG('w', 'd', 't', 'h'), axis.tag);
    TEST_ASSERT_EQUAL_FLOAT(75.0f, axis.min);
    TEST_ASSERT_EQUAL(hwotf_error, hwotf_get_axis(&font, 2, &axis));

    TEST_ASSERT_EQUAL_UINT32(10, hwotf_instance_count(&font));
    int bold = 0;
    for (hwotf_u32 i = 0; i < hwotf_instance_count(&font); i++)
    {
        hwotf_instance instance;
        float user[2];
        TEST_ASSERT_EQUAL(hwotf_ok, hwotf_get_instance(&font, i, &instance, user));
        const hwotf_u8 * name;
        hwotf_u32 len;
        TEST_ASSERT_EQUAL(hwotf_ok, hwotf_font_name(&font, instance.subfamily_name_id, 3, 1, 0x409, &name, &len));
        if (len == 8 && name[1] == 'B' && name[3] == 'o' && name[5] == 'l' && name[7] == 'd')
        {
            bold++;
            TEST_ASSERT_EQUAL_FLOAT(700.0f, user[0]);
            TEST_ASSERT_EQUAL_FLOAT(100.0f, user[1]);
        }
    }
    TEST_ASSERT_EQUAL_INT(1, bold);
    free(f.data);
}

static void test_normalize_matches_kbts(void)
{
    const char * paths[] = { OPEN_SANS, ADOBE_VF };
    for (int p = 0; p < 2; p++)
    {
        file f = load(paths[p]);
        hwotf_font font = init(f);
        kbts_font kf = kbts_FontFromMemory(f.data, (int)f.size, 0, 0, 0);
        TEST_ASSERT_TRUE(kbts_FontIsValid(&kf));
        const hwotf_u32 axes = hwotf_axis_count(&font);
        TEST_ASSERT_EQUAL_UINT32(2, axes);
        hwotf_axis axis[2];
        for (hwotf_u32 a = 0; a < axes; a++) hwotf_get_axis(&font, a, &axis[a]);
        srand(7);
        for (int t = 0; t < 20000; t++)
        {
            float user[2], coords[2];
            kbts_s16 expected[2];
            for (hwotf_u32 a = 0; a < axes; a++)
            {
                const float span = axis[a].max - axis[a].min;
                user[a] = axis[a].min - 0.1f * span + 1.2f * span * (float)rand() / (float)RAND_MAX;
            }
            hwotf_normalize(&font, user, coords);
            kbts_NormalizeVariationVector(&kf, user, expected);
            TEST_ASSERT_EQUAL_INT_MESSAGE((int)expected[0], (int)(coords[0] * 16384.0f), paths[p]);
            TEST_ASSERT_EQUAL_INT_MESSAGE((int)expected[1], (int)(coords[1] * 16384.0f), paths[p]);
        }
        float user[2] = { axis[0].def, axis[1].def }, coords[2];
        hwotf_normalize(&font, user, coords);
        TEST_ASSERT_EQUAL_FLOAT(0.0f, coords[0]);
        user[0] = axis[0].max + 100.0f;
        user[1] = axis[1].min - 100.0f;
        hwotf_normalize(&font, user, coords);
        TEST_ASSERT_EQUAL_FLOAT(1.0f, coords[0]);
        TEST_ASSERT_EQUAL_FLOAT(axis[1].min < axis[1].def ? -1.0f : 0.0f, coords[1]);
        kbts_FreeFont(&kf);
        free(f.data);
    }
}

// from fontTools 4.x: the glyph set at the same normalized location, decomposed
typedef struct reference
{
    hwotf_u32 glyph;
    float wght, wdth;
    hwotf_u32 points;
    float sum_x, sum_y;
    float advance;
} reference;

static const reference references[] = {
    { 68, 700.000000f, 100.000000f, 41u, 23423.9999f, 20702.0000f, 1237.0000f }, // a
    { 74, 700.000000f, 100.000000f, 76u, 40397.9999f, 26873.0000f, 1157.0000f }, // g
    { 163, 700.000000f, 100.000000f, 54u, 32606.9999f, 38953.0000f, 1237.0000f }, // aacute
    { 696, 700.000000f, 100.000000f, 34u, 30393.9996f, 33133.9999f, 1788.0000f }, // uni04C2
    { 9, 700.000000f, 100.000000f, 61u, 41145.0000f, 43598.0000f, 1536.0000f }, // ampersand
    { 899, 700.000000f, 100.000000f, 34u, 31409.9999f, 12119.9999f, 1665.0000f }, // Eng.alt2
    { 68, 300.000000f, 75.000000f, 41u, 15540.0000f, 20469.0000f, 788.0000f }, // a
    { 74, 300.000000f, 75.000000f, 76u, 25718.0000f, 26291.0000f, 715.0000f }, // g
    { 163, 300.000000f, 75.000000f, 54u, 21041.0000f, 38707.0000f, 788.0000f }, // aacute
    { 696, 300.000000f, 75.000000f, 34u, 16284.0000f, 31979.0000f, 953.0000f }, // uni04C2
    { 9, 300.000000f, 75.000000f, 61u, 24929.0000f, 42809.0000f, 859.0000f }, // ampersand
    { 899, 300.000000f, 75.000000f, 34u, 20965.0000f, 11135.0000f, 1084.0000f }, // Eng.alt2
    { 68, 550.000000f, 87.500000f, 41u, 19798.3715f, 20575.0763f, 1028.5049f }, // a
    { 74, 550.000000f, 87.500000f, 76u, 34814.1517f, 26608.0249f, 987.1921f }, // g
    { 163, 550.000000f, 87.500000f, 54u, 27456.1102f, 38838.9523f, 1028.5049f }, // aacute
    { 696, 550.000000f, 87.500000f, 34u, 24303.3721f, 32564.2208f, 1426.6394f }, // uni04C2
    { 9, 550.000000f, 87.500000f, 61u, 34822.0731f, 43411.2064f, 1275.0065f }, // ampersand
    { 899, 550.000000f, 87.500000f, 34u, 26512.7779f, 11527.7845f, 1392.6309f }, // Eng.alt2
};

static void test_variable_glyphs_match_fonttools(void)
{
    file f = load(OPEN_SANS);
    hwotf_font font = init(f);
    void * buffer = buffer_for(&font);
    for (size_t i = 0; i < sizeof(references) / sizeof(references[0]); i++)
    {
        const reference * r = &references[i];
        float user[2] = { r->wght, r->wdth }, coords[2];
        hwotf_normalize(&font, user, coords);
        hwotf_points points;
        TEST_ASSERT_EQUAL(hwotf_ok, hwotf_glyph_points(&font, coords, r->glyph, glyph_buffer_size, buffer, NULL, &points));
        TEST_ASSERT_EQUAL_UINT32(r->points, points.point_count);
        double sx = 0.0, sy = 0.0;
        for (hwotf_u32 p = 0; p < points.point_count; p++)
        {
            sx += points.x[p];
            sy += points.y[p];
        }
        TEST_ASSERT_FLOAT_WITHIN(0.01f, r->sum_x, (float)sx);
        TEST_ASSERT_FLOAT_WITHIN(0.01f, r->sum_y, (float)sy);
        float advance;
        TEST_ASSERT_EQUAL(hwotf_ok, hwotf_glyph_advance(&font, coords, r->glyph, glyph_buffer_size, buffer, NULL, &advance));
        TEST_ASSERT_FLOAT_WITHIN(0.001f, r->advance, advance);
    }
    free(f.data);
}

// without HVAR the advance comes from gvar's phantom points. Fonts round HVAR and the
// phantom deltas separately (up to a unit apart), and may skip empty glyphs in gvar.
static void test_phantom_advances_match_hvar(void)
{
    file f = load(OPEN_SANS);
    hwotf_font font = init(f);
    void * buffer = buffer_for(&font);
    const float users[3][2] = { { 700.0f, 100.0f }, { 333.0f, 80.0f }, { 800.0f, 75.0f } };
    for (int u = 0; u < 3; u++)
    {
        float coords[2];
        hwotf_normalize(&font, users[u], coords);
        for (hwotf_u32 g = 0; g < font.glyph_count; g++)
        {
            hwotf_points points;
            float advance;
            TEST_ASSERT_EQUAL(hwotf_ok, hwotf_glyph_points(&font, coords, g, glyph_buffer_size, buffer, NULL, &points));
            if (points.point_count == 0u) continue;
            const float phantom = points.phantom_x[1] - points.phantom_x[0];
            TEST_ASSERT_EQUAL(hwotf_ok, hwotf_glyph_advance(&font, coords, g, 0, NULL, NULL, &advance));
            char message[32];
            snprintf(message, sizeof(message), "glyph %u user %d", g, u);
            TEST_ASSERT_FLOAT_WITHIN_MESSAGE(1.01f, advance, phantom, message);
        }
    }
    free(f.data);
}

static void test_varied_box(void)
{
    file f = load(OPEN_SANS);
    hwotf_font font = init(f);
    void * buffer = buffer_for(&font);
    const hwotf_u32 g = hwotf_glyph_index(&font, 'H');
    hwotf_box light, regular, bold;
    float user[2] = { 300.0f, 100.0f }, coords[2];
    hwotf_normalize(&font, user, coords);
    TEST_ASSERT_EQUAL(hwotf_ok, hwotf_glyph_box(&font, coords, g, glyph_buffer_size, buffer, NULL, &light));
    TEST_ASSERT_EQUAL(hwotf_ok, hwotf_glyph_box(&font, NULL, g, 0, NULL, NULL, &regular));
    user[0] = 800.0f;
    hwotf_normalize(&font, user, coords);
    TEST_ASSERT_EQUAL(hwotf_ok, hwotf_glyph_box(&font, coords, g, glyph_buffer_size, buffer, NULL, &bold));
    TEST_ASSERT_LESS_THAN_FLOAT(regular.x1, light.x1);
    TEST_ASSERT_GREATER_THAN_FLOAT(regular.x1, bold.x1);
    // the default coordinates read glyf's box
    const float zero[2] = { 0.0f, 0.0f };
    hwotf_box same;
    TEST_ASSERT_EQUAL(hwotf_ok, hwotf_glyph_box(&font, zero, g, 0, NULL, NULL, &same));
    TEST_ASSERT_EQUAL_FLOAT(regular.x1, same.x1);
    free(f.data);
}

static void test_buffer_sizes(void)
{
    file f = load(OPEN_SANS);
    hwotf_font font = init(f);
    float user[2] = { 700.0f, 80.0f }, coords[2];
    hwotf_normalize(&font, user, coords);
    const hwotf_u32 g = 163; // aacute, a composite
    hwotf_points points;
    hwotf_size need = 0;
    TEST_ASSERT_EQUAL(hwotf_alloc, hwotf_glyph_points(&font, coords, g, 0, NULL, &need, &points));
    TEST_ASSERT_GREATER_THAN(0, need);
    TEST_ASSERT_LESS_OR_EQUAL(hwotf_font_buffer_size(&font), need);
    void * exact = malloc(need);
    hwotf_size again;
    TEST_ASSERT_EQUAL(hwotf_alloc, hwotf_glyph_points(&font, coords, g, need - 1, exact, &again, &points));
    TEST_ASSERT_EQUAL(need, again);
    TEST_ASSERT_EQUAL(hwotf_ok, hwotf_glyph_points(&font, coords, g, need, exact, &again, &points));
    TEST_ASSERT_EQUAL_UINT32(54, points.point_count);
    free(exact);

    TEST_ASSERT_EQUAL(hwotf_error, hwotf_glyph_points(&font, coords, font.glyph_count, 0, NULL, &need, &points));
    free(f.data);
}

// fontTools' RecordingPen at the same normalized location: points summed over every command
static const reference cff2_references[] = {
    { 34, 900.000000f, 0.000000f, 28u, 8119.0000f, 3946.0000f, 680.0000f }, // A
    { 72, 900.000000f, 0.000000f, 77u, 17974.0000f, 11222.0000f, 553.0000f }, // g
    { 5, 900.000000f, 0.000000f, 65u, 18241.0000f, 19698.0000f, 560.0000f }, // dollar
    { 7, 900.000000f, 0.000000f, 84u, 31206.0000f, 24813.0000f, 721.0000f }, // ampersand
    { 52, 900.000000f, 0.000000f, 49u, 13665.0000f, 15703.0000f, 553.0000f }, // S
    { 34, 200.000000f, 100.000000f, 28u, 8326.0000f, 4151.0000f, 653.0000f }, // A
    { 72, 200.000000f, 100.000000f, 77u, 17880.0000f, 9420.0000f, 510.0000f }, // g
    { 5, 200.000000f, 100.000000f, 65u, 16267.0000f, 20585.0000f, 490.0000f }, // dollar
    { 7, 200.000000f, 100.000000f, 84u, 29929.0000f, 25364.0000f, 711.0000f }, // ampersand
    { 52, 200.000000f, 100.000000f, 49u, 12622.0000f, 16502.0000f, 515.0000f }, // S
    { 34, 612.500000f, 37.000000f, 28u, 8207.3334f, 4010.9723f, 669.9934f }, // A
    { 72, 612.500000f, 37.000000f, 77u, 17951.7518f, 10328.2508f, 531.2209f }, // g
    { 5, 612.500000f, 37.000000f, 65u, 17228.6349f, 20023.0527f, 522.9168f }, // dollar
    { 7, 612.500000f, 37.000000f, 84u, 30121.3363f, 24977.0267f, 720.4114f }, // ampersand
    { 52, 612.500000f, 37.000000f, 49u, 12882.6030f, 15986.6380f, 527.6892f }, // S
};

typedef struct point_sum
{
    hwotf_u32 points;
    double x, y;
} point_sum;

static void sum_point(void * user, float x, float y)
{
    point_sum * sum = user;
    sum->points++;
    sum->x += x;
    sum->y += y;
}
static void sum_quad(void * user, float cx, float cy, float x, float y) { sum_point(user, cx, cy); sum_point(user, x, y); }
static void sum_cubic(void * user, float c1x, float c1y, float c2x, float c2y, float x, float y)
{
    sum_point(user, c1x, c1y);
    sum_point(user, c2x, c2y);
    sum_point(user, x, y);
}
static void sum_close(void * user) { (void)user; }

static void test_cff2_glyphs_match_fonttools(void)
{
    file f = load(ADOBE_VF);
    hwotf_font font = init(f);
    TEST_ASSERT_EQUAL(hwotf_outlines_cff2, font.outlines);
    for (size_t i = 0; i < sizeof(cff2_references) / sizeof(cff2_references[0]); i++)
    {
        const reference * r = &cff2_references[i];
        float user[2] = { r->wght, r->wdth }, coords[2];
        hwotf_normalize(&font, user, coords);
        point_sum sum = {0};
        const hwotf_sink sink = { .user = &sum, .move_to = sum_point, .line_to = sum_point, .quad_to = sum_quad, .cubic_to = sum_cubic, .close = sum_close };
        hwotf_size need = 1;
        TEST_ASSERT_EQUAL(hwotf_ok, hwotf_glyph_outline(&font, coords, r->glyph, &sink, 0, NULL, &need));
        TEST_ASSERT_EQUAL(0, need);
        TEST_ASSERT_EQUAL_UINT32(r->points, sum.points);
        TEST_ASSERT_FLOAT_WITHIN(0.01f, r->sum_x, (float)sum.x);
        TEST_ASSERT_FLOAT_WITHIN(0.01f, r->sum_y, (float)sum.y);
        float advance;
        TEST_ASSERT_EQUAL(hwotf_ok, hwotf_glyph_advance(&font, coords, r->glyph, 0, NULL, NULL, &advance));
        TEST_ASSERT_FLOAT_WITHIN(0.001f, r->advance, advance);
        hwotf_box box;
        TEST_ASSERT_EQUAL(hwotf_ok, hwotf_glyph_box(&font, coords, r->glyph, 0, NULL, NULL, &box));
        TEST_ASSERT_TRUE(box.x1 > box.x0 && box.y1 > box.y0);
    }
    free(f.data);
}

/************** color glyphs ****************/

// a paint stream's shape: calls by kind, nesting balanced
typedef struct paint_count
{
    int transforms, clip_glyphs, clip_boxes, groups, fills, fill_glyphs, depth, max_depth;
    int bad_stops;
    hwotf_u32 last_composite;
} paint_count;

static void pc_push(paint_count * c) { if (++c->depth > c->max_depth) c->max_depth = c->depth; }
static void pc_transform(void * u, const float * m) { (void)m; ((paint_count *)u)->transforms++; pc_push(u); }
static void pc_pop(void * u) { ((paint_count *)u)->depth--; }
static void pc_clip_glyph(void * u, hwotf_u32 g) { (void)g; ((paint_count *)u)->clip_glyphs++; pc_push(u); }
static void pc_clip_box(void * u, const hwotf_box * b) { (void)b; ((paint_count *)u)->clip_boxes++; pc_push(u); }
static void pc_group(void * u, hwotf_composite m) { ((paint_count *)u)->groups++; ((paint_count *)u)->last_composite = m; pc_push(u); }
static void pc_check(paint_count * c, const hwotf_fill * f)
{
    if (f->kind == hwotf_fill_solid) return;
    if (f->stops_len < 2u || f->stops[0].offset != 0.0f || f->stops[f->stops_len - 1u].offset != 1.0f) c->bad_stops++;
    for (hwotf_u32 i = 1; i < f->stops_len; i++)
    {
        if (f->stops[i].offset < f->stops[i - 1u].offset) c->bad_stops++;
    }
}
static void pc_fill(void * u, const hwotf_fill * f) { ((paint_count *)u)->fills++; pc_check(u, f); }
static void pc_fill_glyph(void * u, hwotf_u32 g, const float * t, const hwotf_fill * f) { (void)g; (void)t; ((paint_count *)u)->fill_glyphs++; pc_check(u, f); }

static const hwotf_paint_sink counting_sink = {
    .push_transform = pc_transform, .pop_transform = pc_pop, .push_clip_glyph = pc_clip_glyph,
    .push_clip_box = pc_clip_box, .pop_clip = pc_pop, .push_group = pc_group, .pop_group = pc_pop,
    .fill = pc_fill, .fill_glyph = pc_fill_glyph,
};

static paint_count paint_of(const hwotf_font * font, const float * coords, hwotf_u32 glyph, hwotf_bool shortcut)
{
    paint_count c = {0};
    hwotf_paint_sink sink = counting_sink;
    sink.user = &c;
    if (!shortcut) sink.fill_glyph = NULL;
    TEST_ASSERT_EQUAL(hwotf_ok, hwotf_glyph_paint(font, coords, glyph, NULL, &sink));
    TEST_ASSERT_EQUAL_INT(0, c.depth);
    TEST_ASSERT_EQUAL_INT(0, c.bad_stops);
    return c;
}

// every color glyph of Google's COLRv1 test fonts walks, balanced, with good stops
static void test_colr_glyphs_walk(void)
{
    const char * paths[] = { COLR_STATIC, COLR_VARIABLE };
    for (int p = 0; p < 2; p++)
    {
        file f = load(paths[p]);
        hwotf_font font = init(f);
        TEST_ASSERT_EQUAL_UINT32(3, hwotf_palette_count(&font));
        float coords[HWOTF_MAX_AXES] = {0};
        float user[HWOTF_MAX_AXES] = {0};
        for (hwotf_u32 a = 0; a < hwotf_axis_count(&font); a++)
        {
            hwotf_axis axis;
            hwotf_get_axis(&font, a, &axis);
            user[a] = axis.min + 0.7f * (axis.max - axis.min);
        }
        hwotf_normalize(&font, user, coords);
        int colored = 0;
        for (hwotf_u32 g = 0; g < font.glyph_count; g++)
        {
            if (!hwotf_glyph_has_color(&font, g)) continue;
            colored++;
            const paint_count direct = paint_of(&font, NULL, g, hwotf_true);
            const paint_count plain = paint_of(&font, NULL, g, hwotf_false);
            // without fill_glyph: a clip and a fill each instead (a fill that draws
            // nothing leaves an empty clip there, and nothing with fill_glyph)
            TEST_ASSERT_EQUAL_INT(direct.fills + direct.fill_glyphs, plain.fills);
            TEST_ASSERT_LESS_OR_EQUAL_INT(plain.clip_glyphs, direct.clip_glyphs + direct.fill_glyphs);
            if (hwotf_axis_count(&font) > 0u) paint_of(&font, coords, g, hwotf_true);
            hwotf_box box;
            TEST_ASSERT_EQUAL(hwotf_ok, hwotf_glyph_paint_box(&font, NULL, g, &box));
        }
        TEST_ASSERT_GREATER_THAN(190, colored);
        TEST_ASSERT_FALSE(hwotf_glyph_has_color(&font, 0));
        paint_count none = {0};
        hwotf_paint_sink sink = counting_sink;
        sink.user = &none;
        TEST_ASSERT_EQUAL(hwotf_unsupported, hwotf_glyph_paint(&font, NULL, 0, NULL, &sink));
        free(f.data);
    }
}

// CPAL: BGRA records as sRGB floats; foreground and overrides
static void test_colr_palettes(void)
{
    file f = load(COLR_STATIC);
    hwotf_font font = init(f);
    TEST_ASSERT_EQUAL_UINT32(14, hwotf_palette_size(&font));
    hwotf_color c;
    TEST_ASSERT_EQUAL(hwotf_ok, hwotf_palette_color(&font, 0, 0, &c));
    TEST_ASSERT_TRUE(c.a > 0.0f);
    TEST_ASSERT_EQUAL(hwotf_error, hwotf_palette_color(&font, 0, 14, &c));
    // an out of range palette is palette 0
    hwotf_color c99;
    TEST_ASSERT_EQUAL(hwotf_ok, hwotf_palette_color(&font, 99, 0, &c99));
    TEST_ASSERT_EQUAL_FLOAT(c.r, c99.r);
    free(f.data);
}

// a cycle of PaintColrGlyph draws nothing for that branch, the rest stays
static void test_colr_cycles(void)
{
    file f = load(COLR_STATIC);
    hwotf_font font = init(f);
    // paintcolrglyph_cycle_first / _second
    const hwotf_u32 first = hwotf_glyph_index(&font, 0xF1100), second = hwotf_glyph_index(&font, 0xF1101);
    TEST_ASSERT_TRUE(hwotf_glyph_has_color(&font, first));
    TEST_ASSERT_TRUE(hwotf_glyph_has_color(&font, second));
    paint_of(&font, NULL, first, hwotf_true);
    paint_of(&font, NULL, second, hwotf_true);
    free(f.data);
}

static void sink_nothing(void * user, float x, float y) { (void)user; (void)x; (void)y; }
static void sink_quad_nothing(void * user, float cx, float cy, float x, float y) { (void)user; (void)cx; (void)cy; (void)x; (void)y; }
static void sink_cubic_nothing(void * user, float a, float b, float c, float d, float x, float y)
{
    (void)user; (void)a; (void)b; (void)c; (void)d; (void)x; (void)y;
}
static void sink_close_nothing(void * user) { (void)user; }

// malformed fonts must fail cleanly, not crash or read out of bounds
static void corrupt(const char * path, int runs)
{
    file f = load(path);
    unsigned char * copy = malloc((size_t)f.size);
    const hwotf_sink sink = {
        .move_to = sink_nothing, .line_to = sink_nothing, .quad_to = sink_quad_nothing,
        .cubic_to = sink_cubic_nothing, .close = sink_close_nothing,
    };
    srand(11);
    for (int t = 0; t < runs; t++)
    {
        memcpy(copy, f.data, (size_t)f.size);
        const int flips = 1 + rand() % 64;
        for (int i = 0; i < flips; i++)
        {
            // favour the table directory and the start of tables
            const long at = (rand() % 4 == 0) ? rand() % 512 : (long)(((unsigned)rand() << 8 ^ (unsigned)rand()) % (unsigned long)f.size);
            copy[at] = (unsigned char)rand();
        }
        const long size = (rand() % 8 == 0) ? rand() % f.size : f.size;
        hwotf_font font;
        if (hwotf_font_init(&font, copy, (hwotf_size)size, 0) != hwotf_ok) continue;
        float user[HWOTF_MAX_AXES] = { 0 }, coords[HWOTF_MAX_AXES];
        for (hwotf_u32 a = 0; a < hwotf_axis_count(&font); a++) user[a] = (float)(rand() % 1000);
        hwotf_normalize(&font, user, coords);
        hwotf_size size_hint = hwotf_font_buffer_size(&font);
        if (size_hint > (64u << 20)) size_hint = 64u << 20;
        void * buffer = malloc(size_hint + 1);
        const hwotf_u32 step = font.glyph_count > 4096u ? 97u : 7u;
        for (hwotf_u32 g = 0; g < font.glyph_count; g += 1 + (hwotf_u32)rand() % step)
        {
            hwotf_size need;
            hwotf_box box;
            float advance;
            hwotf_result result = hwotf_glyph_outline(&font, coords, g, &sink, size_hint, buffer, &need);
            if (result == hwotf_alloc && need < (64u << 20))
            {
                void * bigger = malloc(need);
                hwotf_glyph_outline(&font, coords, g, &sink, need, bigger, &need);
                free(bigger);
            }
            hwotf_glyph_box(&font, coords, g, size_hint, buffer, &need, &box);
            hwotf_glyph_advance(&font, coords, g, size_hint, buffer, &need, &advance);
            if (hwotf_glyph_has_color(&font, g))
            {
                paint_count count = {0};
                hwotf_paint_sink paint = counting_sink;
                paint.user = &count;
                hwotf_glyph_paint(&font, coords, g, NULL, &paint);
                TEST_ASSERT_EQUAL_INT(0, count.depth);
                hwotf_glyph_paint_box(&font, coords, g, &box);
            }
            hwotf_glyph_index(&font, (hwotf_u32)rand());
        }
        free(buffer);
    }
    free(copy);
    free(f.data);
}

static void test_corrupted_fonts(void)
{
    corrupt(OPEN_SANS, 300);
    corrupt(ADOBE_VF, 300);
    corrupt(CJK, 30);
    corrupt(COLR_VARIABLE, 300);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_font_count);
    RUN_TEST(test_static_outlines_match_stb);
    RUN_TEST(test_cmap_matches_stb);
    RUN_TEST(test_names_match_stb);
    RUN_TEST(test_cff_outlines_match_stb);
    RUN_TEST(test_axes_and_instances);
    RUN_TEST(test_normalize_matches_kbts);
    RUN_TEST(test_variable_glyphs_match_fonttools);
    RUN_TEST(test_cff2_glyphs_match_fonttools);
    RUN_TEST(test_phantom_advances_match_hvar);
    RUN_TEST(test_varied_box);
    RUN_TEST(test_buffer_sizes);
    RUN_TEST(test_colr_glyphs_walk);
    RUN_TEST(test_colr_palettes);
    RUN_TEST(test_colr_cycles);
    RUN_TEST(test_corrupted_fonts);
    free(glyph_buffer);
    return UNITY_END();
}
