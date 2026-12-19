#include "scenes.h"

#include <math.h>
#include <string.h>

#define KAPPA 0.5522847498f
#define PI 3.14159265f

/************** helpers ****************/

static kvg_color rgba(const float r, const float g, const float b, const float a)
{
    return (kvg_color){ .c = { r, g, b, a } };
}

static void fill_with(const kvg_fill_kind kind, const kvg_color color)
{
    const kvg_stroke no_stroke = { .width = 0.0f };
    kvg_set_stroke(&no_stroke);
    kvg_set_fill(kind);
    kvg_set_fill_color(color);
}

static void rect_path(const float x0, const float y0, const float x1, const float y1)
{
    kvg_begin_path();
    kvg_move_to(x0, y0);
    kvg_line_to(x1, y0);
    kvg_line_to(x1, y1);
    kvg_line_to(x0, y1);
    kvg_close();
    kvg_end_path();
}

static void circle_path(const float cx, const float cy, const float r)
{
    const float k = KAPPA * r;
    kvg_begin_path();
    kvg_move_to(cx + r, cy);
    kvg_cubic_to(cx + r, cy + k, cx + k, cy + r, cx, cy + r);
    kvg_cubic_to(cx - k, cy + r, cx - r, cy + k, cx - r, cy);
    kvg_cubic_to(cx - r, cy - k, cx - k, cy - r, cx, cy - r);
    kvg_cubic_to(cx + k, cy - r, cx + r, cy - k, cx + r, cy);
    kvg_close();
    kvg_end_path();
}

// a self-intersecting star: points joined every `step` points
static void star_path(const float cx, const float cy, const float r, const int points, const int step, const float rotation)
{
    kvg_begin_path();
    for (int i = 0; i < points; i++)
    {
        const float a = rotation + 2.0f * PI * (float)((i * step) % points) / (float)points - PI / 2.0f;
        const float x = cx + r * cosf(a);
        const float y = cy + r * sinf(a);
        if (i == 0) kvg_move_to(x, y);
        else kvg_line_to(x, y);
    }
    kvg_close();
    kvg_end_path();
}

/************** scenes ****************/

// overlapping translucent rectangles: draw order and src-over blending
static void scene_blend(const float t)
{
    (void)t;
    fill_with(kvg_fill_non_zero, rgba(1, 0, 0, 1));
    rect_path(100, 100, 600, 500);
    fill_with(kvg_fill_non_zero, rgba(0, 0, 1, 0.5f));
    rect_path(350, 250, 850, 750);
    fill_with(kvg_fill_non_zero, rgba(0, 1, 0, 0.75f));
    rect_path(200.5f, 600.25f, 500.75f, 920.5f);
    fill_with(kvg_fill_non_zero, rgba(1, 1, 0, 0.3f));
    rect_path(50, 450, 980, 560);
}

// nonzero and even-odd self-intersecting stars side by side
static void scene_stars(const float t)
{
    const float spin = t * 0.25f;
    fill_with(kvg_fill_non_zero, rgba(0.9f, 0.4f, 0.1f, 1));
    star_path(270, 300, 220, 5, 2, spin);
    fill_with(kvg_fill_even_odd, rgba(0.1f, 0.5f, 0.9f, 1));
    star_path(750, 300, 220, 5, 2, spin);
    fill_with(kvg_fill_non_zero, rgba(0.6f, 0.2f, 0.7f, 1));
    star_path(270, 760, 220, 7, 3, -spin);
    fill_with(kvg_fill_even_odd, rgba(0.2f, 0.7f, 0.3f, 1));
    star_path(750, 760, 220, 7, 3, -spin);
}

// many small circles across tile edges
static void scene_circles(const float t)
{
    for (int i = 0; i < 400; i++)
    {
        const float x = 26.0f + (float)(i % 20) * 50.0f + 3.0f * sinf(t + (float)i);
        const float y = 26.0f + (float)(i / 20) * 50.0f;
        fill_with(kvg_fill_non_zero, rgba((float)(i % 5) / 4.0f, (float)(i % 3) / 2.0f, 0.5f, 0.75f));
        circle_path(x, y, 6.0f + (float)(i % 7) * 3.0f);
    }
}

// fills with strokes over them: joins, caps, widths
static void scene_strokes(const float t)
{
    (void)t;
    const kvg_join joins[3] = { kvg_join_miter, kvg_join_round, kvg_join_bevel };
    const kvg_cap caps[3] = { kvg_cap_butt, kvg_cap_round, kvg_cap_square };
    for (int i = 0; i < 9; i++)
    {
        const float x = 60.0f + (float)(i % 3) * 320.0f;
        const float y = 60.0f + (float)(i / 3) * 320.0f;
        const kvg_stroke stroke = {
            .width = 4.0f + 6.0f * (float)i,
            .join = joins[i % 3],
            .start_cap = caps[i / 3],
            .end_cap = caps[i / 3],
            .miter_limit = 4.0f,
        };
        kvg_set_stroke(&stroke);
        kvg_set_fill(kvg_fill_non_zero);
        kvg_set_fill_color(rgba(0.95f, 0.85f, 0.4f, 1));
        kvg_set_stroke_color(rgba(0.15f, 0.2f, 0.45f, 1));
        kvg_begin_path();
        kvg_move_to(x + 20, y + 200);
        kvg_line_to(x + 100, y + 20);
        kvg_quad_to(x + 180, y + 120, x + 230, y + 30);
        kvg_cubic_to(x + 260, y + 150, x + 120, y + 240, x + 200, y + 220);
        kvg_end_path();
    }
}

// a few huge circles: more lines and tiles than the buffers start with
static void scene_big(const float t)
{
    for (int i = 0; i < 6; i++)
    {
        const float a = t * 0.5f + (float)i * PI / 3.0f;
        fill_with(kvg_fill_non_zero, rgba(0.2f + 0.13f * (float)i, 0.5f, 1.0f - 0.13f * (float)i, 0.5f));
        circle_path(512.0f + 200.0f * cosf(a), 512.0f + 200.0f * sinf(a), 300.0f);
    }
}

// values above 1: kept by an RGBA16F target, clamped by RGBA8
static void scene_hdr(const float t)
{
    (void)t;
    for (int i = 0; i < 8; i++)
    {
        const float v = 0.25f + 0.5f * (float)i;
        fill_with(kvg_fill_non_zero, rgba(v, v * 0.5f, v * 0.25f, 1));
        rect_path(40.0f + (float)i * 120.0f, 400, 140.0f + (float)i * 120.0f, 620);
    }
}

const harness_scene harness_scenes[] = {
    { "blend", "translucent rectangles in draw order", scene_blend },
    { "stars", "nonzero and even-odd stars (spinning)", scene_stars },
    { "circles", "400 small circles across tile edges", scene_circles },
    { "strokes", "stroked curves: joins, caps, widths", scene_strokes },
    { "big", "huge circles that overflow the first buffer sizes", scene_big },
    { "hdr", "colors above 1 (an RGBA8 target clamps them)", scene_hdr },
};

const int harness_scenes_n = (int)(sizeof(harness_scenes) / sizeof(harness_scenes[0]));

const harness_scene * harness_find_scene(const char * const name)
{
    for (int i = 0; i < harness_scenes_n; i++)
    {
        if (strcmp(harness_scenes[i].name, name) == 0) return &harness_scenes[i];
    }
    return KVG_NULL;
}
