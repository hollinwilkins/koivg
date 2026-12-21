#include "unity.h"
#include "unity_internals.h"

#define MEMS_IMPLEMENTATION
#define HWDS_IMPLEMENTATION
#define SCRIPZ_IMPLEMENTATION
#define KB_TEXT_SHAPE_IMPLEMENTATION
#define HWOTF_IMPLEMENTATION
#include "scripz.h"

#include <stdio.h>
#include <stdlib.h>

#define PLEX_REGULAR "tests/assets/fonts/IBM_Plex_Mono/IBMPlexMono-Regular.ttf"
#define PLEX_BOLD "tests/assets/fonts/IBM_Plex_Mono/IBMPlexMono-Bold.ttf"
#define OPEN_SANS "tests/assets/fonts/open-sans/OpenSans[wdth,wght].ttf"
#define ADOBE_VF "tests/assets/fonts/adobe-vf-prototype/AdobeVFPrototype.otf"

static scripz_fonts * fonts;
static scripz_api * sz;
static scripz_display_iter * iter;

static void add_font(const char * path)
{
    FILE * fp = fopen(path, "rb");
    TEST_ASSERT_NOT_NULL_MESSAGE(fp, path);
    fseek(fp, 0, SEEK_END);
    const long size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    void * data = malloc((size_t)size);
    TEST_ASSERT_EQUAL(1, fread(data, (size_t)size, 1, fp));
    fclose(fp);
    TEST_ASSERT_EQUAL(scripz_ok, scripz_fonts_add_font(fonts, (scripz_size)size, data));
    free(data);
}

void setUp(void)
{
}

void tearDown(void)
{
}

static scripz_text * text_new(void)
{
    scripz_text * text = NULL;
    TEST_ASSERT_EQUAL(scripz_ok, scripz_text_init_alloc(&text, 1 << 20, &mems_system_allocator));
    return text;
}

static void finish(scripz_text * text)
{
    TEST_ASSERT_EQUAL(scripz_ok, scripz_end(sz));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_text_flow(text, 100000.0f));
}

// Every glyph's shaped advance (kerning off) equals hw_otf's at its run's coordinates (to a
// rounded unit): shaping and outlines vary with the same instance.
static int check_advances(scripz_text * text)
{
    TEST_ASSERT_EQUAL(scripz_ok, scripz_display_iter_begin(iter, text, scripz_align_left));
    scripz_display display;
    scripz_display_segment segment = {0};
    hwotf_font * otf = NULL;
    float coords[HWOTF_MAX_AXES] = {0};
    int glyphs = 0;
    while (scripz_display_iter_next(iter, &display))
    {
        if (display.kind == scripz_display_kind_segment)
        {
            segment = display.data.segment;
            TEST_ASSERT_EQUAL(scripz_ok, scripz_fonts_get_font_otf(fonts, segment.font_id, &otf));
            for (int a = 0; a < HWOTF_MAX_AXES; a++) coords[a] = 0.0f;
            for (scripz_u32 a = 0; a < segment.axis_count; a++) coords[a] = (float)segment.coords[a] / 16384.0f;
            TEST_ASSERT_TRUE(segment.axis_count == 0u || segment.coords != NULL);
        }
        else if (display.kind == scripz_display_kind_glyph)
        {
            float advance;
            TEST_ASSERT_EQUAL(hwotf_ok, hwotf_glyph_advance(otf, coords, display.data.glyph.id, 0, NULL, NULL, &advance));
            // kbts rounds advances to whole font units
            TEST_ASSERT_FLOAT_WITHIN(0.51f, advance, display.data.glyph.advance_x / segment.scale);
            glyphs++;
        }
    }
    return glyphs;
}

// the first segment's coordinates and font
static scripz_display_segment first_segment(scripz_text * text)
{
    TEST_ASSERT_EQUAL(scripz_ok, scripz_display_iter_begin(iter, text, scripz_align_left));
    scripz_display display;
    while (scripz_display_iter_next(iter, &display))
    {
        if (display.kind == scripz_display_kind_segment) return display.data.segment;
    }
    TEST_FAIL_MESSAGE("no segment");
    return (scripz_display_segment){0};
}

// a user value on one axis (the rest at their defaults), normalized
static float user_to_coord(scripz_u32 font_id, hwotf_u32 axis_index, float value)
{
    hwotf_font * otf;
    scripz_fonts_get_font_otf(fonts, font_id, &otf);
    float user[HWOTF_MAX_AXES], coords[HWOTF_MAX_AXES];
    for (hwotf_u32 a = 0; a < hwotf_axis_count(otf); a++)
    {
        hwotf_axis axis;
        hwotf_get_axis(otf, a, &axis);
        user[a] = a == axis_index ? value : axis.def;
    }
    hwotf_normalize(otf, user, coords);
    return coords[axis_index];
}

static void test_variations_vary_shaping_and_outlines(void)
{
    const char * families[] = { "Open Sans", "Adobe Variable Font Prototype" };
    for (int f = 0; f < 2; f++)
    {
        scripz_text * text = text_new();
        TEST_ASSERT_EQUAL(scripz_ok, scripz_begin(sz, text));
        scripz_set_family(sz, families[f]);
        scripz_set_feature(sz, scripz_feature_kerning, 0);
        for (scripz_u32 weight = 200; weight <= 900; weight += 100)
        {
            scripz_push_scope(sz);
            scripz_set_weight(sz, weight);
            scripz_write(sz, "Wght Agjx ");
            scripz_pop_scope(sz);
        }
        scripz_push_scope(sz);
        scripz_set_variation(sz, SCRIPZ_TAG('w', 'd', 't', 'h'), 75.0f);
        scripz_set_variation(sz, SCRIPZ_TAG('C', 'N', 'T', 'R'), 80.0f);
        scripz_write(sz, "Wdth Cntr");
        scripz_pop_scope(sz);
        finish(text);
        TEST_ASSERT_GREATER_THAN(80, check_advances(text));
        scripz_text_deinit_alloc(text, &mems_system_allocator);
    }
}

static void test_variation_coordinates(void)
{
    // wdth 75 is the axis minimum: -1, and narrower than the default
    scripz_text * narrow = text_new();
    TEST_ASSERT_EQUAL(scripz_ok, scripz_begin(sz, narrow));
    scripz_set_family(sz, "Open Sans");
    scripz_set_variation(sz, SCRIPZ_TAG('w', 'd', 't', 'h'), 75.0f);
    scripz_write(sz, "Wdth");
    finish(narrow);
    const scripz_display_segment s = first_segment(narrow);
    TEST_ASSERT_EQUAL_UINT32(2, s.axis_count);
    TEST_ASSERT_EQUAL_INT16(0, s.coords[0]);
    TEST_ASSERT_EQUAL_INT16(-16384, s.coords[1]);

    scripz_text * wide = text_new();
    TEST_ASSERT_EQUAL(scripz_ok, scripz_begin(sz, wide));
    scripz_set_family(sz, "Open Sans");
    scripz_write(sz, "Wdth");
    finish(wide);
    TEST_ASSERT_EQUAL_UINT32(0, first_segment(wide).axis_count);
    TEST_ASSERT_NULL(first_segment(wide).coords);

    float narrow_width, wide_width, height;
    scripz_text_measure(narrow, &narrow_width, &height);
    scripz_text_measure(wide, &wide_width, &height);
    TEST_ASSERT_LESS_THAN_FLOAT(wide_width * 0.8f, narrow_width);

    // the weight drives wght, and an explicit wght wins over it
    scripz_text * bold = text_new();
    TEST_ASSERT_EQUAL(scripz_ok, scripz_begin(sz, bold));
    scripz_set_family(sz, "Open Sans");
    scripz_set_weight(sz, 650);
    scripz_write(sz, "a");
    scripz_push_scope(sz);
    scripz_set_variation(sz, SCRIPZ_TAG('w', 'g', 'h', 't'), 350.0f);
    scripz_write(sz, "b");
    scripz_pop_scope(sz);
    finish(bold);
    const scripz_display_segment b = first_segment(bold);
    TEST_ASSERT_EQUAL_INT((int)(user_to_coord(b.font_id, 0, 650.0f) * 16384.0f), b.coords[0]);
    const scripz_run * light = scripz_text_get_run(bold, 1);
    TEST_ASSERT_NOT_NULL(light);
    TEST_ASSERT_EQUAL_INT((int)(user_to_coord(b.font_id, 0, 350.0f) * 16384.0f), light->coords[0]);

    scripz_text_deinit_alloc(narrow, &mems_system_allocator);
    scripz_text_deinit_alloc(wide, &mems_system_allocator);
    scripz_text_deinit_alloc(bold, &mems_system_allocator);
}

static void test_static_fonts_have_no_coordinates(void)
{
    scripz_text * text = text_new();
    TEST_ASSERT_EQUAL(scripz_ok, scripz_begin(sz, text));
    scripz_set_family(sz, "IBM Plex Mono");
    scripz_set_weight(sz, 680);
    scripz_set_variation(sz, SCRIPZ_TAG('w', 'd', 't', 'h'), 75.0f);
    scripz_write(sz, "Plex");
    finish(text);
    const scripz_display_segment s = first_segment(text);
    TEST_ASSERT_EQUAL_UINT32(0, s.axis_count);
    // the closest static weight: bold
    hwotf_font * otf;
    scripz_fonts_get_font_otf(fonts, s.font_id, &otf);
    const hwotf_u8 * name;
    hwotf_u32 len;
    TEST_ASSERT_EQUAL(hwotf_ok, hwotf_font_name(otf, 2, 3, 1, 0x409, &name, &len));
    TEST_ASSERT_EQUAL_UINT32(8, len);
    TEST_ASSERT_EQUAL_UINT8('B', name[1]);
    TEST_ASSERT_GREATER_THAN(3, check_advances(text));
    scripz_text_deinit_alloc(text, &mems_system_allocator);
}

static void test_too_many_variations(void)
{
    scripz_text * text = text_new();
    TEST_ASSERT_EQUAL(scripz_ok, scripz_begin(sz, text));
    for (scripz_u32 i = 0; i < SCRIPZ_MAX_VARIATIONS; i++)
    {
        TEST_ASSERT_EQUAL(scripz_ok, scripz_set_variation(sz, SCRIPZ_TAG('x', 'x', 'x', (char)('a' + i)), 1.0f));
    }
    // setting one again replaces it
    TEST_ASSERT_EQUAL(scripz_ok, scripz_set_variation(sz, SCRIPZ_TAG('x', 'x', 'x', 'a'), 2.0f));
    TEST_ASSERT_EQUAL(scripz_error, scripz_set_variation(sz, SCRIPZ_TAG('w', 'g', 'h', 't'), 700.0f));
    scripz_end(sz);
    scripz_text_deinit_alloc(text, &mems_system_allocator);
}

int main(void)
{
    scripz_fonts_options fonts_options = { .capacity = (scripz_size)64 << 20 };
    scripz_fonts_options_init(&fonts_options);
    TEST_ASSERT_EQUAL(scripz_ok, scripz_fonts_init_alloc(&fonts, &fonts_options, &mems_system_allocator));
    add_font(PLEX_REGULAR);
    add_font(PLEX_BOLD);
    add_font(OPEN_SANS);
    add_font(ADOBE_VF);
    scripz_options options = {0};
    scripz_options_init(&options);
    TEST_ASSERT_EQUAL(scripz_ok, scripz_api_init_alloc(&sz, &options, fonts, &mems_system_allocator));
    TEST_ASSERT_EQUAL(scripz_ok, scripz_display_iter_init_alloc(&iter, &mems_system_allocator));

    UNITY_BEGIN();
    RUN_TEST(test_variations_vary_shaping_and_outlines);
    RUN_TEST(test_variation_coordinates);
    RUN_TEST(test_static_fonts_have_no_coordinates);
    RUN_TEST(test_too_many_variations);
    return UNITY_END();
}
