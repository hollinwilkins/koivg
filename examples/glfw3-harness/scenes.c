#include "scenes.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int harness_size = 1024;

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

// a self-intersecting star's commands: points joined every `step` points
static void star_commands(const float cx, const float cy, const float r, const int points, const int step, const float rotation)
{
    for (int i = 0; i < points; i++)
    {
        const float a = rotation + 2.0f * PI * (float)((i * step) % points) / (float)points - PI / 2.0f;
        const float x = cx + r * cosf(a);
        const float y = cy + r * sinf(a);
        if (i == 0) kvg_move_to(x, y);
        else kvg_line_to(x, y);
    }
    kvg_close();
}

static void star_path(const float cx, const float cy, const float r, const int points, const int step, const float rotation)
{
    kvg_begin_path();
    star_commands(cx, cy, r, points, step, rotation);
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

// the strokes scene's curves dashed (the offset marching), then dashed closed shapes
static void scene_dashes(const float t)
{
    const kvg_join joins[3] = { kvg_join_miter, kvg_join_round, kvg_join_bevel };
    const kvg_cap caps[3] = { kvg_cap_butt, kvg_cap_round, kvg_cap_square };
    float patterns[3][4] = { { 30, 12 }, { 0, 18 }, { 24, 8, 4, 8 } };
    const kvg_size patterns_n[3] = { 2, 2, 4 };
    for (int i = 0; i < 6; i++)
    {
        const float x = 60.0f + (float)(i % 3) * 320.0f;
        const float y = 40.0f + (float)(i / 3) * 280.0f;
        const kvg_stroke stroke = {
            .width = 4.0f + 3.0f * (float)i,
            .join = joins[i % 3],
            .start_cap = caps[(i + i / 3) % 3],
            .end_cap = caps[(i + i / 3) % 3],
            .miter_limit = 4.0f,
            .dashes = patterns[i % 3],
            .dashes_len = patterns_n[i % 3],
            .dash_offset = t * 40.0f,
        };
        kvg_set_stroke(&stroke);
        kvg_set_fill(i < 3 ? kvg_fill_none : kvg_fill_non_zero);
        kvg_set_fill_color(rgba(0.95f, 0.85f, 0.4f, 1));
        kvg_set_stroke_color(rgba(0.15f, 0.2f, 0.45f, 1));
        kvg_begin_path();
        kvg_move_to(x + 20, y + 200);
        kvg_line_to(x + 100, y + 20);
        kvg_quad_to(x + 180, y + 120, x + 230, y + 30);
        kvg_cubic_to(x + 260, y + 150, x + 120, y + 240, x + 200, y + 220);
        kvg_end_path();
    }
    // closed: a circle, a star, a square under an opacity (its dashes wrap past the start)
    float ring[] = { 18, 10 };
    kvg_set_fill(kvg_fill_none);
    kvg_set_stroke(&(kvg_stroke){ .width = 10.0f, .start_cap = kvg_cap_round, .end_cap = kvg_cap_round, .dashes = ring, .dashes_len = 2, .dash_offset = -t * 30.0f });
    kvg_set_stroke_color(rgba(0.8f, 0.2f, 0.3f, 1));
    circle_path(200, 800, 130);
    float star[] = { 40, 15, 5, 15 };
    kvg_set_stroke(&(kvg_stroke){ .width = 6.0f, .join = kvg_join_miter, .miter_limit = 10.0f, .dashes = star, .dashes_len = 4, .dash_offset = t * 30.0f });
    kvg_set_stroke_color(rgba(0.1f, 0.5f, 0.3f, 1));
    kvg_begin_path();
    star_commands(520, 800, 140, 5, 2, t * 0.2f);
    kvg_end_path();
    float square[] = { 50, 20, 10 };
    kvg_push_scope();
    kvg_set_object_opacity(0.7f);
    kvg_set_fill(kvg_fill_non_zero);
    kvg_set_fill_color(rgba(0.3f, 0.6f, 0.9f, 1));
    kvg_set_stroke(&(kvg_stroke){ .width = 14.0f, .join = kvg_join_round, .dashes = square, .dashes_len = 3, .dash_offset = t * 50.0f });
    kvg_set_stroke_color(rgba(0.1f, 0.1f, 0.3f, 1));
    rect_path(730, 680, 960, 920);
    kvg_pop_scope();
}

// backdrop filters: frosted glass (a rounded clip, moving), a backdrop
// inside a layer (its root), one in a blurred layer, one under opacity
static void scene_backdrops(const float t)
{
    for (int i = 0; i < 8; i++)
    {
        fill_with(kvg_fill_non_zero, rgba(i & 1 ? 0.9f : 0.1f, (float)i / 8.0f, i & 2 ? 0.8f : 0.2f, 1));
        rect_path((float)i * 128.0f, 0, (float)(i + 1) * 128.0f, 1024);
    }
    fill_with(kvg_fill_non_zero, rgba(1, 1, 0.2f, 1));
    circle_path(400, 300, 120);

    const float cx = 440.0f + 60.0f * sinf(t);
    kvg_begin_clip();
    const float r = 180.0f, k = KAPPA * r;
    kvg_move_to(cx + r, 320);
    kvg_cubic_to(cx + r, 320 + k, cx + k, 320 + r, cx, 320 + r);
    kvg_cubic_to(cx - k, 320 + r, cx - r, 320 + k, cx - r, 320);
    kvg_cubic_to(cx - r, 320 - k, cx - k, 320 - r, cx, 320 - r);
    kvg_cubic_to(cx + k, 320 - r, cx + r, 320 - k, cx + r, 320);
    kvg_close();
    kvg_end_clip();
    const kvg_filter frost[] = {
        { .kind = kvg_filter_blur, .amount = 16.0f },
        { .kind = kvg_filter_saturate, .amount = 1.6f },
    };
    kvg_set_layer_backdrop_filters(frost, 2);
    fill_with(kvg_fill_non_zero, rgba(1, 1, 1, 0.2f));
    rect_path(0, 0, 1024, 1024);
    kvg_pop_clip();

    kvg_push_layer();
    kvg_clip_rect(600, 80, 400, 400);
    fill_with(kvg_fill_non_zero, rgba(0.9f, 0.3f, 0.1f, 1));
    circle_path(760, 240, 100);
    kvg_clip_rect(680, 120, 240, 240);
    kvg_set_layer_backdrop_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 6.0f });
    kvg_pop_clip();
    kvg_pop_clip();
    kvg_pop_layer();

    kvg_push_layer();
    kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 4.0f });
    fill_with(kvg_fill_non_zero, rgba(0.1f, 0.8f, 0.4f, 1));
    rect_path(120, 600, 440, 840);
    kvg_clip_rect(200, 640, 160, 160);
    kvg_set_layer_backdrop_filter(&(kvg_filter){ .kind = kvg_filter_invert, .amount = 1.0f });
    kvg_pop_clip();
    kvg_pop_layer();

    kvg_clip_rect(560, 560, 360, 320);
    kvg_set_layer_backdrop_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 24.0f });
    kvg_set_layer_opacity(0.7f);
    fill_with(kvg_fill_non_zero, rgba(0, 0, 0.3f, 0.3f));
    circle_path(740, 720, 80);
    kvg_pop_clip();
    fill_with(kvg_fill_non_zero, rgba(1, 0, 1, 1));
    rect_path(600, 840, 680, 920);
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

// linear, radial and sweep gradients, each extend mode; the bottom row is
// rotated with its gradients, and HDR
static void scene_gradients(const float t)
{
    kvg_color_stop rainbow[4] = {
        { .offset = 0.0f, .color = rgba(1, 0, 0, 1) },
        { .offset = 0.33f, .color = rgba(1, 1, 0, 1) },
        { .offset = 0.66f, .color = rgba(0, 0.6f, 1, 1) },
        { .offset = 1.0f, .color = rgba(0.5f, 0, 1, 1) },
    };
    const kvg_stops stops = { .len = 4, .stops = rainbow };
    const kvg_extend extends[3] = { kvg_extend_pad, kvg_extend_repeat, kvg_extend_reflect };
    const kvg_stroke none = { .width = 0.0f };
    kvg_set_stroke(&none);
    kvg_set_fill(kvg_fill_non_zero);

    for (int e = 0; e < 3; e++)
    {
        const float x = 40.0f + 330.0f * (float)e;
        // linear: the line is the middle third of the box
        const kvg_linear_gradient linear = {
            .extend = extends[e],
            .stops = stops,
            .line = { .p0 = { .x = x + 100.0f, .y = 0.0f }, .p1 = { .x = x + 200.0f, .y = 60.0f } },
        };
        kvg_set_fill_linear_gradient(&linear);
        rect_path(x, 40, x + 300, 300);

        // radial: focal, from an off-center point
        const kvg_radial_gradient radial = {
            .extend = extends[e],
            .stops = stops,
            .start_center = { .x = x + 110.0f, .y = 440.0f }, .start_radius = 10.0f,
            .end_center = { .x = x + 150.0f, .y = 470.0f }, .end_radius = 60.0f,
        };
        kvg_set_fill_radial_gradient(&radial);
        rect_path(x, 330, x + 300, 590);
    }

    // sweeps, the bottom row rotated (spinning) with HDR stops
    kvg_color_stop hdr[3] = {
        { .offset = 0.0f, .color = rgba(4.0f, 0.5f, 0, 1) },
        { .offset = 0.5f, .color = rgba(0, 1, 0.2f, 1) },
        { .offset = 1.0f, .color = rgba(0, 0.5f, 3.0f, 1) },
    };
    for (int e = 0; e < 3; e++)
    {
        const float cx = 190.0f + 330.0f * (float)e;
        kvg_push_scope();
        kvg_translate(cx, 800.0f);
        kvg_rotate(t * 0.5f);
        const kvg_sweep_gradient sweep = {
            .extend = extends[e],
            .stops = e == 2 ? (kvg_stops){ .len = 3, .stops = hdr } : stops,
            .center = { .x = 0.0f, .y = 0.0f },
            .start_angle = 0.5f,
            .end_angle = 2.5f,
        };
        kvg_set_fill_sweep_gradient(&sweep);
        rect_path(-150, -150, 150, 150);
        kvg_pop_scope();
    }
}

// one image at each quality, magnified, then tinted and rotated
static void scene_images(const float t)
{
    static kvg_u32 image = 0xffffffffu;
    if (image == 0xffffffffu)
    {
        kvg_u8 pixels[16 * 16 * 4];
        for (int y = 0; y < 16; y++)
        {
            for (int x = 0; x < 16; x++)
            {
                kvg_u8 * const p = &pixels[(y * 16 + x) * 4];
                const int checker = ((x / 4) + (y / 4)) & 1;
                p[0] = (kvg_u8)(x * 16);
                p[1] = (kvg_u8)(checker ? 220 : 40);
                p[2] = (kvg_u8)(y * 16);
                p[3] = (kvg_u8)(x == 0 || y == 0 ? 128 : 255);
            }
        }
        kvg_create_image(16, 16, &image);
        kvg_upload_image(image, kvg_pixel_format_rgba8, pixels);
    }
    const kvg_stroke none = { .width = 0.0f };
    kvg_set_stroke(&none);
    kvg_set_fill(kvg_fill_non_zero);

    const kvg_quality qualities[3] = { kvg_quality_low, kvg_quality_medium, kvg_quality_high };
    const kvg_extend extends[3] = { kvg_extend_pad, kvg_extend_repeat, kvg_extend_reflect };
    for (int q = 0; q < 3; q++)
    {
        const float x = 40.0f + 330.0f * (float)q;
        kvg_transform place;
        kvg_transform_init_translate(&place, x + 70.0f, 110.0f);
        kvg_transform_scale(&place, 10.0f, 10.0f);
        const kvg_image brush = { .transform = &place, .extend_x = extends[q], .extend_y = extends[q], .quality = qualities[q], .image_id = image };
        kvg_set_fill_image(&brush);
        rect_path(x, 40, x + 300, 420);
    }

    const kvg_tint tints[2] = {
        { .mode = kvg_tint_alpha_mask, .color = rgba(0.1f, 0.4f, 1.0f, 1.0f) },
        { .mode = kvg_tint_multiply, .color = rgba(1.0f, 0.6f, 0.2f, 1.0f) },
    };
    for (int k = 0; k < 3; k++)
    {
        kvg_push_scope();
        kvg_translate(190.0f + 330.0f * (float)k, 720.0f);
        kvg_rotate(t * 0.4f + (float)k);
        kvg_transform place;
        kvg_transform_init_translate(&place, -120.0f, -120.0f);
        kvg_transform_scale(&place, 15.0f, 15.0f);
        const kvg_image brush = { .transform = &place, .quality = kvg_quality_high, .image_id = image, .tint = k < 2 ? &tints[k] : NULL };
        kvg_set_fill_image(&brush);
        circle_path(0, 0, 140);
        kvg_pop_scope();
    }
}

// the same pixels for the CPU backend (kvg_texture.cpu)
static kvg_u8 ring_pixels[32 * 32 * 4];
static float ramp_pixels[8 * 2 * 4];
static const kvg_cpu_texture rings_cpu = { .pixels = ring_pixels, .format = kvg_pixel_format_rgba8, .width = 32, .height = 32, .layers = 1 };
static const kvg_cpu_texture ramp_cpu = { .pixels = ramp_pixels, .format = kvg_pixel_format_rgba32f, .width = 8, .height = 2, .layers = 1 };

// premultiplied: a ring pattern in 8 bits and an HDR ramp in floats
static void make_textures(koi_texture ** const rings, koi_texture ** const ramp)
{
    for (int y = 0; y < 32; y++)
    {
        for (int x = 0; x < 32; x++)
        {
            kvg_u8 * const p = &ring_pixels[(y * 32 + x) * 4];
            const float d = sqrtf((float)((x - 16) * (x - 16) + (y - 16) * (y - 16)));
            const int on = ((int)d / 3) & 1;
            const kvg_u8 a = on ? 255 : 90;
            p[0] = (kvg_u8)(on ? 240 : 20 * a / 255);
            p[1] = (kvg_u8)((x * 8) * a / 255);
            p[2] = (kvg_u8)((255 - y * 8) * a / 255);
            p[3] = a;
        }
    }
    koi_texture_create(koi_texture_desc(.format = KOI_FORMAT_RGBA8_UNORM, .width = 32, .height = 32), rings);
    koi_texture_write(*rings, 0, 0, ring_pixels, 0);

    for (int y = 0; y < 2; y++)
    {
        for (int x = 0; x < 8; x++)
        {
            float * const p = &ramp_pixels[(y * 8 + x) * 4];
            const float v = 0.5f * (float)(x + 1);
            p[0] = y == 0 ? v : 0.2f;
            p[1] = y == 0 ? 0.3f : v * 0.5f;
            p[2] = y == 0 ? 0.1f : v;
            p[3] = 1.0f;
        }
    }
    koi_texture_create(koi_texture_desc(.format = KOI_FORMAT_RGBA32_FLOAT, .width = 8, .height = 2), ramp);
    koi_texture_write(*ramp, 0, 0, ramp_pixels, 0);
}

static void scene_textures(const float t)
{
    static koi_texture * rings = NULL;
    static koi_texture * ramp = NULL;
    static kvg_u32 image = 0xffffffffu;
    if (rings == NULL)
    {
        make_textures(&rings, &ramp);
        kvg_u8 pixels[8 * 8 * 4];
        for (int i = 0; i < 8 * 8; i++)
        {
            const int checker = ((i % 8) + (i / 8)) & 1;
            pixels[i * 4 + 0] = (kvg_u8)(checker ? 255 : 30);
            pixels[i * 4 + 1] = (kvg_u8)(checker ? 255 : 30);
            pixels[i * 4 + 2] = (kvg_u8)(checker ? 255 : 30);
            pixels[i * 4 + 3] = 255;
        }
        kvg_create_image(8, 8, &image);
        kvg_upload_image(image, kvg_pixel_format_rgba8, pixels);
    }
    const kvg_stroke none = { .width = 0.0f };
    kvg_set_stroke(&none);
    kvg_set_fill(kvg_fill_non_zero);

    // alternating sources, overlapping: each change is a new draw call
    for (int k = 0; k < 6; k++)
    {
        const float x = 60.0f + 140.0f * (float)k;
        const float y = 60.0f + 70.0f * (float)k;
        kvg_transform place;
        kvg_transform_init_translate(&place, x, y);
        if (k % 3 == 0)
        {
            kvg_transform_scale(&place, 24.0f, 24.0f);
            const kvg_image brush = { .transform = &place, .extend_x = kvg_extend_repeat, .extend_y = kvg_extend_repeat, .image_id = image };
            kvg_set_fill_image(&brush);
        }
        else if (k % 3 == 1)
        {
            kvg_transform_scale(&place, 10.0f, 10.0f);
            const kvg_texture brush = { .transform = &place, .texture = rings, .cpu = &rings_cpu, .quality = kvg_quality_high, .extend_x = kvg_extend_reflect, .extend_y = kvg_extend_reflect };
            kvg_set_fill_texture(&brush);
        }
        else
        {
            kvg_transform_scale(&place, 40.0f, 160.0f);
            const kvg_texture brush = { .transform = &place, .texture = ramp, .cpu = &ramp_cpu, .quality = kvg_quality_medium };
            kvg_set_fill_texture(&brush);
        }
        rect_path(x, y, x + 320.0f, y + 320.0f);
    }

    kvg_push_scope();
    kvg_translate(512.0f, 512.0f);
    kvg_rotate(t * 0.3f);
    kvg_transform place;
    kvg_transform_init_translate(&place, -160.0f, -160.0f);
    kvg_transform_scale(&place, 10.0f, 10.0f);
    const kvg_tint tint = { .mode = kvg_tint_multiply, .color = rgba(1.0f, 1.0f, 1.0f, 0.6f) };
    const kvg_texture brush = { .transform = &place, .texture = rings, .cpu = &rings_cpu, .quality = kvg_quality_high, .tint = &tint };
    kvg_set_fill_texture(&brush);
    circle_path(0, 0, 160);
    kvg_pop_scope();
}

static void wind_ring(windz_api * const sapi, const float r, const kvg_bool clockwise)
{
    const float k = 0.5522847498f * r;
    const float s = clockwise ? 1.0f : -1.0f;
    windz_move_to(sapi, r, 0.0f);
    windz_cubic_to(sapi, r, s * k, k, s * r, 0.0f, s * r);
    windz_cubic_to(sapi, -k, s * r, -r, s * k, -r, 0.0f);
    windz_cubic_to(sapi, -r, -s * k, -k, -s * r, 0.0f, -s * r);
    windz_cubic_to(sapi, k, -s * r, r, -s * k, r, 0.0f);
    windz_close(sapi);
}

static void scene_coverage(const float t)
{
    static kvg_u32 mask = 0xffffffffu;
    static kvg_u64 ring = 0;
    static kvg_u64 star = 0;
    if (mask == 0xffffffffu)
    {
        kvg_u8 coverage[32 * 32];
        for (int y = 0; y < 32; y++)
        {
            for (int x = 0; x < 32; x++)
            {
                const float d = sqrtf((float)((x - 16) * (x - 16) + (y - 16) * (y - 16)));
                coverage[y * 32 + x] = (kvg_u8)(((int)(d / 3.0f) & 1) != 0 ? 255 : (int)(d * 6.0f) & 0xff);
            }
        }
        kvg_create_mask(32, 32, &mask);
        kvg_upload_mask(mask, coverage);

        windz_api * sapi = NULL;
        windz_api_init_alloc(&sapi, NULL, &mems_system_allocator);
        windz_begin(sapi, kvg_get_wind_bundle());
        windz_begin_shape(sapi);
        wind_ring(sapi, 50.0f, kvg_true);
        wind_ring(sapi, 30.0f, kvg_false);
        windz_end_shape(sapi, &ring);
        windz_begin_shape(sapi);
        for (int i = 0; i < 5; i++)
        {
            const float a = (float)(i * 2) * 2.0f * PI / 5.0f - PI / 2.0f;
            if (i == 0) windz_move_to(sapi, 50.0f * cosf(a), 50.0f * sinf(a));
            else windz_quad_to(sapi, 0.0f, 0.0f, 50.0f * cosf(a), 50.0f * sinf(a));
        }
        windz_close(sapi);
        windz_end_shape(sapi, &star);
        windz_end(sapi);
        windz_api_deinit_alloc(sapi, &mems_system_allocator);
    }
    const kvg_stroke none = { .width = 0.0f };
    kvg_set_stroke(&none);
    kvg_set_fill(kvg_fill_non_zero);

    // rects: aligned, fractional, a gradient one, under a quarter turn
    for (int i = 0; i < 4; i++)
    {
        kvg_set_fill_color(rgba(0.2f + 0.2f * (float)i, 0.4f, 1.0f - 0.2f * (float)i, 0.85f));
        kvg_draw_rect(40.0f + 60.0f * (float)i + 0.3f * (float)i, 40.0f + 0.25f * (float)i, 50.5f, 120.0f);
    }
    kvg_push_scope();
    kvg_translate(400.0f, 40.0f);
    kvg_rotate(PI / 2.0f);
    kvg_set_fill_color(rgba(1.0f, 0.8f, 0.1f, 0.9f));
    kvg_draw_rect(0.0f, -160.0f, 120.0f, 100.0f);
    kvg_pop_scope();

    // blurs: plain, a ring (inner rect and radius), turning
    kvg_set_fill_color(rgba(0.1f, 0.1f, 0.1f, 1.0f));
    const kvg_blur shadow = { .rect = { { 560.0f, 50.0f }, { 760.0f, 170.0f } }, .radii = { 24.0f, 24.0f, 24.0f, 24.0f }, .stddev = 12.0f };
    kvg_draw_blur(&shadow);
    kvg_set_fill_color(rgba(0.2f, 0.7f, 1.0f, 1.0f));
    const kvg_blur ring_blur = {
        .rect = { { 790.0f, 40.0f }, { 990.0f, 180.0f } }, .radii = { 40.0f, 40.0f, 40.0f, 40.0f }, .stddev = 6.0f,
        .border = kvg_true, .inner_rect = { { 820.0f, 70.0f }, { 960.0f, 150.0f } }, .inner_radii = { 20.0f, 20.0f, 20.0f, 20.0f },
    };
    kvg_draw_blur(&ring_blur);

    // masks at each quality, one turning
    const kvg_quality qualities[3] = { kvg_quality_low, kvg_quality_medium, kvg_quality_high };
    for (int q = 0; q < 3; q++)
    {
        kvg_transform place;
        kvg_transform_init_translate(&place, 40.0f + 200.0f * (float)q, 240.0f);
        kvg_transform_scale(&place, 5.0f, 5.0f);
        kvg_set_fill_color(rgba(1.0f, 0.3f + 0.3f * (float)q, 0.2f, 1.0f));
        kvg_draw_mask(&(kvg_mask){ .transform = &place, .mask_id = mask, .quality = qualities[q] });
    }
    kvg_push_scope();
    kvg_translate(800.0f, 320.0f);
    kvg_rotate(t * 0.5f);
    kvg_transform centered;
    kvg_transform_init_translate(&centered, -80.0f, -80.0f);
    kvg_transform_scale(&centered, 5.0f, 5.0f);
    kvg_set_fill_color(rgba(0.6f, 1.0f, 0.4f, 1.0f));
    kvg_draw_mask(&(kvg_mask){ .transform = &centered, .mask_id = mask, .quality = kvg_quality_high });
    kvg_pop_scope();

    // winds: a ring, a star (nonzero, even-odd), small to large
    for (int i = 0; i < 6; i++)
    {
        const float scale = 0.25f + 0.35f * (float)i;
        kvg_transform s;
        kvg_transform_init_scale(&s, scale, scale);
        kvg_set_fill(i % 2 == 0 ? kvg_fill_non_zero : kvg_fill_even_odd);
        kvg_set_fill_color(rgba(0.1f, 0.15f, 0.3f, 1.0f));
        float x = 60.0f;
        for (int j = 0; j < i; j++) x += 20.0f + 100.0f * (0.25f + 0.35f * (float)j);
        kvg_draw_wind(&(kvg_wind){ .transform = &s, .x = (x + 50.0f * scale) / scale, .y = 640.0f / scale, .id = ring });
        kvg_draw_wind(&(kvg_wind){ .transform = &s, .x = (x + 50.0f * scale) / scale, .y = 860.0f / scale, .id = star });
    }
}

// blurred layers: a soft shadow under a card, text-like bars blurred more
// with time, and a blurred group inside a blurred group
static void scene_filters(const float t)
{
    const kvg_stroke none = { .width = 0.0f };
    kvg_set_stroke(&none);
    kvg_set_fill(kvg_fill_non_zero);

    kvg_push_layer();
    kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 12.0f });
    kvg_set_layer_opacity(0.6f);
    kvg_set_fill_color(rgba(0.0f, 0.0f, 0.0f, 1.0f));
    kvg_draw_rect(110.0f, 120.0f, 320.0f, 200.0f);
    kvg_pop_layer();
    kvg_set_fill_color(rgba(0.95f, 0.95f, 0.98f, 1.0f));
    kvg_draw_rect(100.0f, 100.0f, 320.0f, 200.0f);

    kvg_push_layer();
    kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 1.0f + 6.0f * (0.5f + 0.5f * sinf(t)) });
    for (int i = 0; i < 4; i++)
    {
        kvg_set_fill_color(rgba(0.2f + 0.2f * (float)i, 0.3f, 0.9f - 0.2f * (float)i, 1.0f));
        kvg_draw_rect(130.0f, 130.0f + 40.0f * (float)i, 160.0f + 40.0f * (float)i, 20.0f);
    }
    kvg_pop_layer();

    // color filters on the same circles, and a card with a drop shadow
    const kvg_filter colors[6] = {
        { .kind = kvg_filter_grayscale, .amount = 1.0f },
        { .kind = kvg_filter_sepia, .amount = 1.0f },
        { .kind = kvg_filter_invert, .amount = 1.0f },
        { .kind = kvg_filter_hue_rotate, .amount = t },
        { .kind = kvg_filter_saturate, .amount = 2.5f },
        { .kind = kvg_filter_contrast, .amount = 0.4f },
    };
    for (int i = 0; i < 6; i++)
    {
        kvg_push_layer();
        kvg_set_layer_filter(&colors[i]);
        kvg_set_fill_color(rgba(1.0f, 0.5f, 0.1f, 1.0f));
        circle_path(110.0f + 140.0f * (float)i, 560.0f, 50.0f);
        kvg_set_fill_color(rgba(0.1f, 0.6f, 1.0f, 1.0f));
        circle_path(140.0f + 140.0f * (float)i, 590.0f, 30.0f);
        kvg_pop_layer();
    }
    kvg_push_layer();
    kvg_set_layer_filter(&(kvg_filter){
        .kind = kvg_filter_drop_shadow, .amount = 10.0f, .offset = { 12.0f, 16.0f }, .color = rgba(0.0f, 0.0f, 0.2f, 0.6f)
    });
    kvg_set_fill_color(rgba(1.0f, 0.95f, 0.85f, 1.0f));
    kvg_draw_rect(380.0f, 720.0f, 300.0f, 180.0f);
    kvg_set_fill_color(rgba(0.9f, 0.3f, 0.2f, 1.0f));
    circle_path(530.0f, 810.0f, 60.0f);
    kvg_pop_layer();

    kvg_push_layer();
    kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 3.0f });
    kvg_set_fill_color(rgba(1.0f, 0.5f, 0.1f, 1.0f));
    circle_path(700.0f, 250.0f, 120.0f);
    kvg_push_layer();
    kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 10.0f });
    kvg_set_fill_color(rgba(0.1f, 0.6f, 1.0f, 1.0f));
    circle_path(760.0f, 300.0f, 70.0f);
    kvg_pop_layer();
    kvg_pop_layer();
}

// a star, a circle over it and a thin bar: what each effect tile filters
static void effect_subject(const float cx, const float cy, const float t)
{
    fill_with(kvg_fill_non_zero, rgba(1.0f, 0.55f, 0.1f, 1));
    star_path(cx - 10, cy - 10, 80, 5, 2, 0.2f * t);
    fill_with(kvg_fill_non_zero, rgba(0.1f, 0.45f, 0.95f, 1));
    circle_path(cx + 45, cy + 40, 42);
    fill_with(kvg_fill_non_zero, rgba(0.15f, 0.7f, 0.3f, 1));
    rect_path(cx - 95, cy + 100, cx + 95, cy + 106);
}

static void effect_tile(const int i, const kvg_filter * const filters, const kvg_size n, const float t)
{
    const float x = (float)(i % 4) * 256.0f;
    const float y = (float)(i / 4) * 340.0f;
    fill_with(kvg_fill_non_zero, (i / 4 + i % 4) & 1 ? rgba(0.86f, 0.87f, 0.9f, 1) : rgba(0.93f, 0.93f, 0.95f, 1));
    rect_path(x, y, x + 256, y + 340);
    kvg_push_layer();
    if (n > 0) kvg_set_layer_filters(filters, n);
    effect_subject(x + 128, y + 160, t);
    kvg_pop_layer();
}

// the filter effects, a tile each: the subject plain; dilated; eroded (the
// bar gone); a glow (dilated, blurred, tinted, under the subject); a color
// matrix (channels rotated); luminance to alpha; a blur sharpened; an
// emboss; edges; and lit (a blurred height map): a distant light, a
// specular point light circling, a spot light sweeping
static void scene_effects(const float t)
{
    const float rotate[20] = { 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 0 };
    const float tint[20] = { 0, 0, 0, 0, 0.1f, 0, 0, 0, 0, 0.9f, 0, 0, 0, 0, 1.0f, 0, 0, 0, 0.9f, 0 };
    const float sharpen[9] = { 0, -1, 0, -1, 5, -1, 0, -1, 0 };
    const float emboss[9] = { -2, -1, 0, -1, 1, 1, 0, 1, 2 };
    const float edges[9] = { -1, -1, -1, -1, 8, -1, -1, -1, -1 };
    const kvg_convolution c_sharpen = { .width = 3, .height = 3, .kernel = sharpen };
    const kvg_convolution c_emboss = { .width = 3, .height = 3, .kernel = emboss, .preserve_alpha = kvg_true };
    const kvg_convolution c_edges = { .width = 3, .height = 3, .kernel = edges, .divisor = 1 };

    effect_tile(0, KVG_NULL, 0, t);
    effect_tile(1, &(kvg_filter){ .kind = kvg_filter_dilate, .amount = 6 }, 1, t);
    effect_tile(2, &(kvg_filter){ .kind = kvg_filter_erode, .amount = 4 }, 1, t);
    const kvg_filter glow[] = {
        { .kind = kvg_filter_dilate, .amount = 4 },
        { .kind = kvg_filter_blur, .amount = 8 },
        { .kind = kvg_filter_color_matrix, .matrix = tint },
    };
    effect_tile(3, glow, 3, t);
    kvg_push_layer();
    effect_subject(3 * 256 + 128, 160, t);
    kvg_pop_layer();

    effect_tile(4, &(kvg_filter){ .kind = kvg_filter_color_matrix, .matrix = rotate }, 1, t);
    effect_tile(5, &(kvg_filter){ .kind = kvg_filter_luminance_to_alpha }, 1, t);
    const kvg_filter sharpened[] = { { .kind = kvg_filter_blur, .amount = 2 }, { .kind = kvg_filter_convolve, .convolution = &c_sharpen } };
    effect_tile(6, sharpened, 2, t);
    effect_tile(7, &(kvg_filter){ .kind = kvg_filter_convolve, .convolution = &c_emboss }, 1, t);

    effect_tile(8, &(kvg_filter){ .kind = kvg_filter_convolve, .convolution = &c_edges }, 1, t);
    const kvg_lighting sun = {
        .light = kvg_light_distant, .color = rgba(1, 1, 1, 1), .surface_scale = 6, .constant = 1.2f, .azimuth = 3.9f, .elevation = 0.6f
    };
    const kvg_filter lit[] = { { .kind = kvg_filter_blur, .amount = 3 }, { .kind = kvg_filter_diffuse_lighting, .lighting = &sun } };
    effect_tile(9, lit, 2, t);
    const kvg_lighting shine = {
        .light = kvg_light_point, .color = rgba(1, 1, 1, 1), .surface_scale = 6, .constant = 1, .specular_exponent = 20,
        .x = 2 * 256 + 128 + 80 * cosf(t), .y = 680 + 160 + 80 * sinf(t), .z = 120
    };
    const kvg_filter shiny[] = { { .kind = kvg_filter_blur, .amount = 3 }, { .kind = kvg_filter_specular_lighting, .lighting = &shine } };
    effect_tile(10, shiny, 2, t);
    const kvg_lighting spot = {
        .light = kvg_light_spot, .color = rgba(1.4f, 1.3f, 1.0f, 1), .surface_scale = 6, .constant = 1, .x = 3 * 256 + 128, .y = 680 + 20, .z = 200,
        .to_x = 3 * 256 + 128 + 90 * sinf(t), .to_y = 680 + 180, .to_z = 0, .spot_exponent = 4, .cone = 0.5f
    };
    const kvg_filter spotlit[] = { { .kind = kvg_filter_blur, .amount = 3 }, { .kind = kvg_filter_diffuse_lighting, .lighting = &spot } };
    effect_tile(11, spotlit, 2, t);
}

// layers: every mix mode (a layer and a shape each), every compose mode,
// layer opacity, color filters, path and rect clips (nested, one rotating)
static int layers_part = 15;

static void scene_layers(const float t)
{
    fill_with(kvg_fill_non_zero, rgba(0.15f, 0.2f, 0.35f, 1));
    rect_path(0, 0, 1024, 1024);
    for (int i = 0; (layers_part & 1) && i < 16; i++)
    {
        const float x = 20.0f + (float)(i % 8) * 125.0f;
        const float y = 20.0f + (float)(i / 8) * 125.0f;
        fill_with(kvg_fill_non_zero, rgba(0.9f, 0.5f, 0.1f, 0.9f));
        rect_path(x, y, x + 70, y + 100);
        kvg_push_layer();
        kvg_set_layer_mix((kvg_mix)i);
        fill_with(kvg_fill_non_zero, rgba(0.2f, 0.6f, 0.95f, 0.8f));
        circle_path(x + 70, y + 50, 45);
        kvg_pop_layer();
        // the same mix as a shape's
        kvg_push_scope();
        kvg_set_object_mix((kvg_mix)i);
        fill_with(kvg_fill_non_zero, rgba(0.95f, 0.9f, 0.2f, 0.7f));
        rect_path(x + 10, y + 80, x + 110, y + 110);
        kvg_pop_scope();
    }
    for (int i = 0; (layers_part & 2) && i < 14; i++)
    {
        const float x = 20.0f + (float)(i % 7) * 140.0f;
        const float y = 290.0f + (float)(i / 7) * 130.0f;
        // the compose's backdrop: kept, though it changes nothing itself
        kvg_push_layer();
        fill_with(kvg_fill_non_zero, rgba(0.9f, 0.1f, 0.3f, 1));
        rect_path(x, y, x + 80, y + 80);
        kvg_push_layer();
        kvg_set_layer_compose((kvg_compose)i);
        kvg_set_layer_opacity(0.85f);
        fill_with(kvg_fill_non_zero, rgba(0.1f, 0.4f, 0.95f, 1));
        circle_path(x + 80, y + 80, 50);
        kvg_pop_layer();
        kvg_pop_layer();
    }
    // a rotating path clip around nested layers, a rect clip inside it
    if (layers_part & 4)
    {
    kvg_push_scope();
    kvg_translate(300, 800);
    kvg_rotate(t * 0.5f);
    fill_with(kvg_fill_non_zero, rgba(1, 1, 1, 1));
    kvg_begin_clip();
    star_commands(0, 0, 180, 5, 2, 0);
    kvg_end_clip();
    kvg_set_transform(&(kvg_transform)KVG_IDENTITY);
    fill_with(kvg_fill_non_zero, rgba(0.3f, 0.9f, 0.4f, 1));
    rect_path(100, 600, 500, 1000);
    kvg_push_layer();
    kvg_set_layer_opacity(0.6f);
    kvg_clip_rect(200, 700, 200, 200);
    fill_with(kvg_fill_even_odd, rgba(0.9f, 0.2f, 0.8f, 1));
    star_path(300, 800, 160, 7, 3, t);
    kvg_pop_clip();
    kvg_pop_layer();
    kvg_pop_clip();
    kvg_pop_scope();
    }
    if (!(layers_part & 8)) return;
    // color filters on a layer
    const kvg_filter filters[] = {
        { .kind = kvg_filter_hue_rotate, .amount = 1.5f },
        { .kind = kvg_filter_saturate, .amount = 2.0f },
    };
    kvg_push_layer();
    kvg_set_layer_filters(filters, 2);
    fill_with(kvg_fill_non_zero, rgba(0.9f, 0.5f, 0.1f, 1));
    circle_path(780, 800, 150);
    fill_with(kvg_fill_non_zero, rgba(0.1f, 0.5f, 0.9f, 0.7f));
    rect_path(700, 700, 980, 900);
    kvg_pop_layer();
}

static void scene_layers_mix(const float t) { layers_part = 1; scene_layers(t); layers_part = 15; }
static void scene_layers_compose(const float t) { layers_part = 2; scene_layers(t); layers_part = 15; }
static void scene_layers_clip(const float t) { layers_part = 4; scene_layers(t); layers_part = 15; }
static void scene_layers_filter(const float t) { layers_part = 8; scene_layers(t); layers_part = 15; }

/************** FAST PATH: a UI of rects, rect clips and blurs ****************/

// 30 panels like an app's cards: a blurred shadow, the panel and its header,
// then a scrolling list in a rect clip (rows, icons) with its text bars in a
// nested rect clip, and a floating button with its own shadow. About 3,700
// rects, 60 rect clips and 60 blurs, all on koivg's fast path (analytic
// coverage, no strips or coarse ranges). fast-path-paths draws the same
// rects and clips as paths, to compare.
static kvg_bool fast_path_as_paths;

static void fast_rect(const float x, const float y, const float w, const float h)
{
    if (fast_path_as_paths) rect_path(x, y, x + w, y + h);
    else kvg_draw_rect(x, y, w, h);
}

static void fast_clip(const float x, const float y, const float w, const float h)
{
    if (!fast_path_as_paths)
    {
        kvg_clip_rect(x, y, w, h);
        return;
    }
    kvg_begin_clip();
    kvg_move_to(x, y);
    kvg_line_to(x + w, y);
    kvg_line_to(x + w, y + h);
    kvg_line_to(x, y + h);
    kvg_close();
    kvg_end_clip();
}

static void fast_shadow(const float x, const float y, const float w, const float h, const float radius, const float stddev)
{
    kvg_set_fill_color(rgba(0, 0, 0, 0.35f));
    const kvg_blur blur = { .rect = { { x, y }, { x + w, y + h } }, .radii = { radius, radius, radius, radius }, .stddev = stddev };
    kvg_draw_blur(&blur);
}

// fast-path-large's text: words for its rows' titles and details, and the
// panels' headers, made once (Open Sans)
#define FAST_TEXTS 64
static scripz_text * fast_titles[FAST_TEXTS];
static scripz_text * fast_details[FAST_TEXTS];
static scripz_text * fast_headers[FAST_TEXTS];

static const char * const fast_words[] = {
    "inbox", "report", "draft", "meeting", "invoice", "travel", "notes", "budget", "design", "review",
    "launch", "photos", "summer", "project", "weekly", "update", "server", "backup", "music", "recipe",
    "garden", "family", "orders", "client", "roadmap", "tickets", "release", "metrics", "chart", "story",
};
#define FAST_WORDS (int)(sizeof(fast_words) / sizeof(fast_words[0]))

static kvg_bool fast_text(scripz_text ** const text, const float size, const char * const s)
{
    if (scripz_text_init_alloc(text, 4096, &mems_system_allocator) != scripz_ok) return kvg_false;
    scripz_api * const sz = kvg_get_text_builder();
    scripz_begin(sz, *text);
    scripz_set_family(sz, "Open Sans");
    scripz_set_size(sz, size);
    scripz_write(sz, s);
    return scripz_end(sz) == scripz_ok && scripz_text_flow(*text, 0.0f) == scripz_ok;
}

harness_input harness_now;
const char * harness_cursor;
const char * (*harness_get_clipboard)(void);
void (*harness_set_clipboard)(const char * text);

kvg_bool harness_open_sans(void)
{
    static kvg_bool font_added;
    if (font_added) return kvg_true;
    FILE * const file = fopen("tests/assets/fonts/open-sans/OpenSans[wdth,wght].ttf", "rb");
    if (file == KVG_NULL) return kvg_false;
    fseek(file, 0, SEEK_END);
    const long size = ftell(file);
    fseek(file, 0, SEEK_SET);
    void * const ttf = malloc((size_t)size);
    const kvg_bool read = ttf != KVG_NULL && fread(ttf, (size_t)size, 1, file) == 1;
    fclose(file);
    font_added = read && kvg_add_font(ttf, (kvg_size)size) == kvg_ok;
    free(ttf);
    return font_added;
}

static kvg_bool fast_texts_init(void)
{
    if (fast_titles[0] != KVG_NULL) return kvg_true;
    if (!harness_open_sans()) return kvg_false;
    for (int i = 0; i < FAST_TEXTS; i++)
    {
        char s[128];
        const char * const a = fast_words[(i * 7) % FAST_WORDS];
        const char * const b = fast_words[(i * 13 + 5) % FAST_WORDS];
        const char * const c = fast_words[(i * 17 + 11) % FAST_WORDS];
        snprintf(s, sizeof(s), "%c%s %s %d", a[0] - 32, a + 1, b, 100 + i * 37 % 900);
        if (!fast_text(&fast_titles[i], 10.0f, s)) return kvg_false;
        snprintf(s, sizeof(s), "%s, %s and %s: %d items", b, c, a, 2 + i * 11 % 40);
        if (!fast_text(&fast_details[i], 8.0f, s)) return kvg_false;
        snprintf(s, sizeof(s), "%c%s %s", c[0] - 32, c + 1, a);
        if (!fast_text(&fast_headers[i], 13.0f, s)) return kvg_false;
    }
    return kvg_true;
}

// fast-path's panels (cols x rows of them); with text, the header's title
// and each row's two lines are text, not bars
static void fast_path_panels(const float t, const int cols, const int rows_of_panels, const kvg_bool text)
{
    fill_with(kvg_fill_non_zero, rgba(0.93f, 0.94f, 0.96f, 1));
    fast_rect(0, 0, HARNESS_SIZE, HARNESS_SIZE);
    const float pw = 150.0f, ph = 180.0f, header = 24.0f, row = text ? 24.0f : 16.0f;
    const int rows = 30;
    for (int p = 0; p < cols * rows_of_panels; p++)
    {
        const float x = 12.0f + (float)(p % cols) * 168.0f, y = 12.0f + (float)(p / cols) * 202.0f;
        fast_shadow(x, y + 4.0f, pw, ph, 8.0f, 6.0f);
        kvg_set_fill_color(rgba(1, 1, 1, 1));
        fast_rect(x, y, pw, ph);
        kvg_set_fill_color(rgba(0.25f, 0.45f + 0.015f * (float)(p % 30), 0.85f, 1));
        fast_rect(x, y, pw, header);
        if (text)
        {
            kvg_set_fill_color(rgba(1, 1, 1, 1));
            kvg_draw_text(fast_headers[p % FAST_TEXTS], x + 8.0f, y + 4.0f, kvg_anchor_top_left, scripz_align_margin_left);
        }

        // the list scrolls; each panel at its own speed, wrapping
        const float list = ph - header, span = row * (float)rows;
        const float scroll = fmodf(t * (20.0f + 3.0f * (float)p), span - list);
        fast_clip(x, y + header, pw, list);
        for (int r = 0; r < rows; r++)
        {
            const float ry = y + header + (float)r * row - scroll;
            kvg_set_fill_color((r & 1) ? rgba(0.96f, 0.97f, 0.99f, 1) : rgba(1, 1, 1, 1));
            fast_rect(x, ry, pw, row);
            kvg_set_fill_color(rgba(0.9f, 0.5f + 0.01f * (float)r, 0.2f, 1));
            fast_rect(x + 4.0f, ry + (row - 10.0f) * 0.5f, 10.0f, 10.0f);
        }
        // the text column, clipped again
        fast_clip(x + 20.0f, y + header, pw - 28.0f, list);
        for (int r = 0; r < rows && text; r++)
        {
            const float ry = y + header + (float)r * row - scroll;
            const int k = (r * 37 + p * 11) % FAST_TEXTS;
            kvg_set_fill_color(rgba(0.2f, 0.22f, 0.25f, 1));
            kvg_draw_text(fast_titles[k], x + 20.0f, ry - 1.0f, kvg_anchor_top_left, scripz_align_margin_left);
            kvg_set_fill_color(rgba(0.45f, 0.47f, 0.52f, 1));
            kvg_draw_text(fast_details[(k * 5 + 3) % FAST_TEXTS], x + 20.0f, ry + 11.0f, kvg_anchor_top_left, scripz_align_margin_left);
        }
        for (int r = 0; r < rows && !text; r++)
        {
            const float ry = y + header + (float)r * row - scroll;
            kvg_set_fill_color(rgba(0.2f, 0.22f, 0.25f, 1));
            fast_rect(x + 20.0f, ry + 4.0f, 40.0f + (float)((r * 37 + p * 11) % 90), 4.0f);
            kvg_set_fill_color(rgba(0.6f, 0.62f, 0.66f, 1));
            fast_rect(x + 20.0f, ry + 10.0f, 30.0f + (float)((r * 53 + p * 7) % 70), 3.0f);
        }
        kvg_pop_clip();
        kvg_pop_clip();

        // a floating button
        const float bx = x + pw - 34.0f, by = y + ph - 34.0f;
        fast_shadow(bx, by + 3.0f, 26.0f, 26.0f, 6.0f, 4.0f);
        kvg_set_fill_color(rgba(0.95f, 0.3f, 0.4f, 1));
        fast_rect(bx, by, 26.0f, 26.0f);
    }
}

static void scene_fast_path(const float t)
{
    fast_path_panels(t, 6, 5, kvg_false);
}

// as many panels as fit, with text
static void scene_fast_path_large(const float t)
{
    if (!fast_texts_init()) return;
    fast_path_panels(t, (HARNESS_SIZE - 12) / 168, (HARNESS_SIZE - 12) / 202, kvg_true);
}

static void scene_fast_path_paths(const float t)
{
    fast_path_as_paths = kvg_true;
    scene_fast_path(t);
    fast_path_as_paths = kvg_false;
}

// a camera at the origin looking down -z, 50 degrees: its focal length
#define PLANE_FOCAL (1.0f / tanf(0.5f * 0.8726646f))

// What that camera sees of a plane posed in view space: the target's pixels
// (y down) about (px, py), scale view units a pixel, turned by yaw about y
// then pitch about x, (px, py) at (x, y, z)
static kvg_projection plane_projection_pose(
    const float px, const float py, const float x, const float y, const float z,
    const float yaw, const float pitch, const float scale
)
{
    const float w = (float)HARNESS_SIZE, h = (float)HARNESS_SIZE;
    const float f = PLANE_FOCAL;
    const float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch);
    // the plane's (x, y, 0, 1) in view space
    const float m[3][4] = {
        { cy * scale, 0.0f, 0.0f, -cy * scale * px + x },
        { sp * sy * scale, -cp * scale, 0.0f, -sp * sy * scale * px + cp * scale * py + y },
        { -cp * sy * scale, -sp * scale, 0.0f, cp * sy * scale * px + sp * scale * py + z },
    };
    const float n = 1.0f, fa = 10000.0f;
    float columns[16];
    for (int c = 0; c < 4; c++)
    {
        columns[c * 4 + 0] = f * m[0][c];
        columns[c * 4 + 1] = f * m[1][c];
        columns[c * 4 + 2] = (fa + n) / (n - fa) * m[2][c] + (c == 3 ? 2.0f * fa * n / (n - fa) : 0.0f);
        columns[c * 4 + 3] = -m[2][c];
    }
    kvg_projection p;
    kvg_projection_init(&p, columns, 0.0f, 0.0f, w, h);
    return p;
}

// the plane about (px, py), turned, with (px, py) d in front where it is on
// the target (a pixel a unit when it faces the camera)
static kvg_projection plane_projection_at(const float px, const float py, const float yaw, const float pitch, const float d)
{
    const float size = (float)HARNESS_SIZE;
    const float scale = d / (0.5f * size * PLANE_FOCAL);
    return plane_projection_pose(px, py, (px - 0.5f * size) * scale, -(py - 0.5f * size) * scale, -d, yaw, pitch, scale);
}

// about the target's center
static kvg_projection plane_projection(const float yaw, const float pitch, const float d)
{
    return plane_projection_at(0.5f * (float)HARNESS_SIZE, 0.5f * (float)HARNESS_SIZE, yaw, pitch, d);
}


// fast-path-large's UI on a plane in perspective, turning
static void scene_perspective(const float t)
{
    if (!fast_texts_init()) return;
    const kvg_projection p = plane_projection(0.55f * sinf(0.4f * t) + 0.35f, 0.3f, 1.3f * (float)HARNESS_SIZE);
    kvg_push_scope();
    kvg_set_projection(&p);
    fast_path_panels(t, (HARNESS_SIZE - 12) / 168, (HARNESS_SIZE - 12) / 202, kvg_true);
    kvg_pop_scope();
}

/************** hud: a holographic heads-up display ****************/

// A HUD of light: a grid floor, a core dial, panels turned toward the eye,
// a glow under it all (the line work again, blurred, screened)

#define HUD_TEXTS 320
static scripz_text * hud_texts[HUD_TEXTS];
static int hud_text_n;

static kvg_bool hud_font(void)
{
    static kvg_bool added;
    if (added) return kvg_true;
    FILE * const file = fopen("tests/assets/fonts/IBM_Plex_Mono/IBMPlexMono-Regular.ttf", "rb");
    if (file == KVG_NULL) return kvg_false;
    fseek(file, 0, SEEK_END);
    const long size = ftell(file);
    fseek(file, 0, SEEK_SET);
    void * const ttf = malloc((size_t)size);
    const kvg_bool read = ttf != KVG_NULL && fread(ttf, (size_t)size, 1, file) == 1;
    fclose(file);
    added = read && kvg_add_font(ttf, (kvg_size)size) == kvg_ok;
    free(ttf);
    return added;
}

static kvg_color hud_cyan(const float a)
{
    return rgba(0.35f, 0.85f, 1.0f, a);
}

static kvg_color hud_amber(const float a)
{
    return rgba(1.0f, 0.62f, 0.2f, a);
}

static void hud_stroke(const float width, const kvg_color c)
{
    kvg_set_fill(kvg_fill_none);
    kvg_set_stroke(&(kvg_stroke){ .width = width });
    kvg_set_stroke_color(c);
}

static void hud_fill(const kvg_color c)
{
    fill_with(kvg_fill_non_zero, c);
}

// text, laid out again each time it's drawn (its numbers change)
static void hud_say(const float size, const float x, const float y, const kvg_anchor anchor, const kvg_color c, const char * const format, ...)
{
    char s[128];
    va_list args;
    va_start(args, format);
    vsnprintf(s, sizeof(s), format, args);
    va_end(args);
    scripz_text ** const text = &hud_texts[hud_text_n++ % HUD_TEXTS];
    if (*text == KVG_NULL && scripz_text_init_alloc(text, 4096, &mems_system_allocator) != scripz_ok) return;
    scripz_api * const sz = kvg_get_text_builder();
    scripz_begin(sz, *text);
    scripz_set_family(sz, "IBM Plex Mono");
    scripz_set_size(sz, size);
    scripz_write(sz, s);
    if (scripz_end(sz) != scripz_ok || scripz_text_flow(*text, 0.0f) != scripz_ok) return;
    hud_fill(c);
    kvg_draw_text(*text, x, y, anchor, scripz_align_left);
}

// an arc of the circle at (cx, cy), from angle a0 to a1 (clockwise, y down)
static void hud_arc(const float cx, const float cy, const float r, const float a0, const float a1)
{
    const float span = a1 - a0;
    if (span >= 2.0f * PI - 1e-4f)
    {
        circle_path(cx, cy, r);
        return;
    }
    kvg_begin_path();
    kvg_move_to(cx + r * cosf(a0), cy + r * sinf(a0));
    const int parts = span > PI ? 2 : 1;
    for (int i = 1; i <= parts; i++)
    {
        const float a = a0 + span * (float)i / (float)parts;
        kvg_arc_to(cx + r * cosf(a), cy + r * sinf(a), r, r, 0.0f, kvg_false, kvg_true);
    }
    kvg_end_path();
}

static void hud_line(const float x0, const float y0, const float x1, const float y1)
{
    kvg_begin_path();
    kvg_move_to(x0, y0);
    kvg_line_to(x1, y1);
    kvg_end_path();
}

// corner brackets about the box
static void hud_brackets(const float x0, const float y0, const float x1, const float y1, const float l)
{
    const float xs[2] = { x0, x1 }, ys[2] = { y0, y1 };
    for (int i = 0; i < 4; i++)
    {
        const float x = xs[i & 1], y = ys[i >> 1];
        const float dx = i & 1 ? -l : l, dy = i >> 1 ? -l : l;
        kvg_begin_path();
        kvg_move_to(x + dx, y);
        kvg_line_to(x, y);
        kvg_line_to(x, y + dy);
        kvg_end_path();
    }
}

static float hud_wave(const float x, const float t)
{
    return 0.55f * sinf(x * 9.0f + t * 2.1f) + 0.3f * sinf(x * 23.0f - t * 3.7f) + 0.15f * sinf(x * 57.0f + t * 1.3f);
}

// the grid floor, receding, and pulses running out over it
static void hud_floor(const float t, const float k)
{
    const float size = (float)HARNESS_SIZE;
    const float px = 0.5f * size, py = 0.97f * size;
    const kvg_projection p = plane_projection_at(px, py, 0.0f, -1.22f, 1.25f * size);
    kvg_push_scope();
    kvg_set_projection(&p);
    const float step = 56.0f * k, reach = 22.0f * step;
    const float drift = fmodf(t * 30.0f * k, step);
    hud_stroke(1.0f * k, hud_cyan(0.16f));
    for (float x = -reach; x <= reach; x += step) hud_line(px + x, py - 2.0f * reach, px + x, py + 4.0f * step);
    for (float y = -2.0f * reach; y <= 4.0f * step; y += step) hud_line(px - reach, py + y + drift, px + reach, py + y + drift);
    for (int i = 0; i < 3; i++)
    {
        const float phase = fmodf(t * 0.25f + (float)i / 3.0f, 1.0f);
        hud_stroke(2.0f * k, hud_cyan(0.5f * (1.0f - phase)));
        hud_arc(px, py - 7.0f * step, phase * 10.0f * step, 0.0f, 2.0f * PI);
    }
    kvg_pop_scope();
}

// the core: rings of ticks and arcs about a readout, a sweep going round
static void hud_core(const float t, const float k)
{
    const float size = (float)HARNESS_SIZE;
    const float cx = 0.5f * size, cy = 0.45f * size;
    const kvg_projection p = plane_projection_at(cx, cy, 0.1f * sinf(0.3f * t), 0.16f, 1.4f * size);
    kvg_push_scope();
    kvg_set_projection(&p);

    // a haze behind it
    kvg_color_stop haze[2] = { { 0.0f, hud_cyan(0.16f) }, { 1.0f, hud_cyan(0.0f) } };
    kvg_set_stroke(&(kvg_stroke){ .width = 0.0f });
    kvg_set_fill(kvg_fill_non_zero);
    kvg_set_fill_radial_gradient(&(kvg_radial_gradient){
        .stops = { .len = 2, .stops = haze },
        .start_center = { cx, cy }, .start_radius = 0.0f, .end_center = { cx, cy }, .end_radius = 290.0f * k,
    });
    circle_path(cx, cy, 290.0f * k);

    hud_stroke(1.0f * k, hud_cyan(0.35f));
    hud_arc(cx, cy, 262.0f * k, 0.0f, 2.0f * PI);
    // ticks, every tenth long
    for (int i = 0; i < 120; i++)
    {
        const float a = (float)i * 2.0f * PI / 120.0f + 0.05f * t;
        const float r0 = (i % 10 == 0 ? 228.0f : 238.0f) * k, r1 = 248.0f * k;
        hud_stroke((i % 10 == 0 ? 2.5f : 1.2f) * k, hud_cyan(i % 10 == 0 ? 0.9f : 0.55f));
        hud_line(cx + r0 * cosf(a), cy + r0 * sinf(a), cx + r1 * cosf(a), cy + r1 * sinf(a));
    }
    // a dashed ring, crawling
    float dashes[2] = { 4.0f * k, 9.0f * k };
    kvg_set_fill(kvg_fill_none);
    kvg_set_stroke(&(kvg_stroke){ .width = 3.0f * k, .dashes = dashes, .dashes_len = 2, .dash_offset = t * 40.0f * k });
    kvg_set_stroke_color(hud_cyan(0.7f));
    hud_arc(cx, cy, 214.0f * k, 0.0f, 2.0f * PI);
    // heavy segments one way, light arcs the other
    const float segments[5][2] = { { 0.0f, 0.9f }, { 1.2f, 0.4f }, { 1.9f, 1.3f }, { 3.6f, 0.25f }, { 4.1f, 1.5f } };
    for (int i = 0; i < 5; i++)
    {
        hud_stroke(13.0f * k, i == 3 ? hud_amber(0.8f) : hud_cyan(0.5f));
        hud_arc(cx, cy, 190.0f * k, segments[i][0] + 0.35f * t, segments[i][0] + segments[i][1] + 0.35f * t);
    }
    for (int i = 0; i < 3; i++)
    {
        const float a = (float)i * 2.0f * PI / 3.0f - 0.7f * t;
        hud_stroke(2.5f * k, hud_cyan(0.8f));
        hud_arc(cx, cy, 166.0f * k, a, a + 1.5f);
    }
    // the sweep
    kvg_color_stop trail[3] = {
        { 0.0f, hud_cyan(0.0f) }, { 0.8f, hud_cyan(0.0f) }, { 1.0f, hud_cyan(0.4f) },
    };
    kvg_push_scope();
    kvg_translate(cx, cy);
    kvg_rotate(1.1f * t);
    kvg_set_stroke(&(kvg_stroke){ .width = 0.0f });
    kvg_set_fill(kvg_fill_non_zero);
    kvg_set_fill_sweep_gradient(&(kvg_sweep_gradient){
        .stops = { .len = 3, .stops = trail }, .center = { 0.0f, 0.0f }, .start_angle = 0.0f, .end_angle = 2.0f * PI,
    });
    circle_path(0.0f, 0.0f, 150.0f * k);
    hud_stroke(2.0f * k, hud_cyan(0.9f));
    hud_line(0.0f, 0.0f, 150.0f * k, 0.0f);
    kvg_pop_scope();
    // the gauge, and the readout it's for
    const float level = 0.62f + 0.3f * sinf(0.6f * t) * sinf(0.23f * t + 1.0f);
    const float g0 = 0.75f * PI, g1 = 2.25f * PI;
    hud_stroke(8.0f * k, hud_cyan(0.15f));
    hud_arc(cx, cy, 122.0f * k, g0, g1);
    hud_stroke(8.0f * k, level > 0.85f ? hud_amber(0.95f) : hud_cyan(0.95f));
    hud_arc(cx, cy, 122.0f * k, g0, g0 + (g1 - g0) * level);
    hud_stroke(1.5f * k, hud_cyan(0.6f));
    hud_arc(cx, cy, 96.0f * k, 0.0f, 2.0f * PI);
    for (int i = 0; i < 4; i++)
    {
        const float a = (float)i * 0.5f * PI + 0.25f * PI;
        hud_line(cx + 70.0f * k * cosf(a), cy + 70.0f * k * sinf(a), cx + 88.0f * k * cosf(a), cy + 88.0f * k * sinf(a));
    }
    hud_say(12.0f * k, cx, cy - 40.0f * k, kvg_anchor_center, hud_cyan(0.75f), "CORE OUTPUT");
    hud_say(46.0f * k, cx, cy + 4.0f * k, kvg_anchor_center, rgba(0.85f, 0.97f, 1.0f, 1.0f), "%04.1f", 100.0f * level);
    hud_say(12.0f * k, cx, cy + 44.0f * k, kvg_anchor_center, hud_cyan(0.75f), "PERCENT  //  STABLE");
    // a satellite, and its trail
    const float orbit = 0.9f * t;
    hud_stroke(2.0f * k, hud_cyan(0.4f));
    hud_arc(cx, cy, 226.0f * k, orbit - 0.6f, orbit);
    hud_fill(hud_cyan(1.0f));
    circle_path(cx + 226.0f * k * cosf(orbit), cy + 226.0f * k * sinf(orbit), 5.0f * k);
    kvg_pop_scope();
}

// a panel's frame: glass, an edge, brackets and a header
static void hud_panel_frame(const float x0, const float y0, const float x1, const float y1, const float k, const char * const title, const float t)
{
    hud_fill(hud_cyan(0.07f));
    rect_path(x0, y0, x1, y1);
    hud_stroke(1.0f * k, hud_cyan(0.45f));
    rect_path(x0, y0, x1, y1);
    hud_stroke(3.0f * k, hud_cyan(0.95f));
    hud_brackets(x0 - 6.0f * k, y0 - 6.0f * k, x1 + 6.0f * k, y1 + 6.0f * k, 22.0f * k);
    hud_say(15.0f * k, x0 + 16.0f * k, y0 + 14.0f * k, kvg_anchor_top_left, rgba(0.85f, 0.97f, 1.0f, 1.0f), "%s", title);
    hud_say(9.0f * k, x1 - 16.0f * k, y0 + 18.0f * k, kvg_anchor_top_right, hud_cyan(0.6f), "CH-%02d", (int)(t * 0.5f) % 24 + 1);
    hud_stroke(1.0f * k, hud_cyan(0.4f));
    hud_line(x0 + 16.0f * k, y0 + 40.0f * k, x1 - 16.0f * k, y0 + 40.0f * k);
}

// diagnostics: bars, and a trace under them
static void hud_left(const float t, const float k)
{
    const float size = (float)HARNESS_SIZE;
    const float px = 0.165f * size, py = 0.47f * size;
    const kvg_projection p = plane_projection_at(px, py, -0.62f, 0.04f, 1.4f * size);
    kvg_push_scope();
    kvg_set_projection(&p);
    const float w = 280.0f * k, h = 440.0f * k, x0 = px - 0.5f * w, y0 = py - 0.5f * h, x1 = x0 + w, y1 = y0 + h;
    hud_panel_frame(x0, y0, x1, y1, k, "DIAGNOSTICS", t);
    for (int i = 0; i < 9; i++)
    {
        const float y = y0 + 56.0f * k + (float)i * 23.0f * k;
        const float v = 0.5f + 0.42f * sinf(0.8f * t + 1.7f * (float)i) * cosf(0.31f * t + (float)i);
        hud_say(9.0f * k, x0 + 16.0f * k, y, kvg_anchor_top_left, hud_cyan(0.7f), "NODE-%02d", i + 1);
        const float bx = x0 + 84.0f * k, bw = 140.0f * k;
        hud_fill(hud_cyan(0.12f));
        rect_path(bx, y + 2.0f * k, bx + bw, y + 10.0f * k);
        hud_fill(v > 0.85f ? hud_amber(0.9f) : hud_cyan(0.85f));
        rect_path(bx, y + 2.0f * k, bx + bw * v, y + 10.0f * k);
        hud_say(9.0f * k, x1 - 16.0f * k, y, kvg_anchor_top_right, rgba(0.85f, 0.97f, 1.0f, 1.0f), "%3d", (int)(v * 100.0f));
    }
    // the trace, in its box
    const float tx0 = x0 + 16.0f * k, tx1 = x1 - 16.0f * k, ty0 = y1 - 140.0f * k, ty1 = y1 - 22.0f * k, mid = 0.5f * (ty0 + ty1);
    hud_say(9.0f * k, tx0, ty0 - 18.0f * k, kvg_anchor_top_left, hud_cyan(0.7f), "SIGNAL  %.2f kHz", 2.4f + 0.3f * sinf(t));
    hud_stroke(1.0f * k, hud_cyan(0.14f));
    for (int i = 0; i <= 4; i++) hud_line(tx0, ty0 + (ty1 - ty0) * (float)i / 4.0f, tx1, ty0 + (ty1 - ty0) * (float)i / 4.0f);
    for (int i = 0; i <= 6; i++) hud_line(tx0 + (tx1 - tx0) * (float)i / 6.0f, ty0, tx0 + (tx1 - tx0) * (float)i / 6.0f, ty1);
    hud_stroke(1.8f * k, hud_cyan(0.95f));
    kvg_begin_path();
    for (int i = 0; i <= 96; i++)
    {
        const float u = (float)i / 96.0f;
        const float x = tx0 + (tx1 - tx0) * u, y = mid - 0.42f * (ty1 - ty0) * hud_wave(u, t) * sinf(PI * u);
        if (i == 0) kvg_move_to(x, y);
        else kvg_line_to(x, y);
    }
    kvg_end_path();
    kvg_pop_scope();
}

// telemetry: a chart, gauges and a log
static void hud_right(const float t, const float k)
{
    static const char * const words[] = { "SYNC", "LINK", "TRIM", "GRID", "VECT", "FLUX", "HOLD", "PING", "SCAN", "LOCK" };
    const float size = (float)HARNESS_SIZE;
    const float px = 0.835f * size, py = 0.47f * size;
    const kvg_projection p = plane_projection_at(px, py, 0.62f, 0.04f, 1.4f * size);
    kvg_push_scope();
    kvg_set_projection(&p);
    const float w = 280.0f * k, h = 440.0f * k, x0 = px - 0.5f * w, y0 = py - 0.5f * h, x1 = x0 + w, y1 = y0 + h;
    hud_panel_frame(x0, y0, x1, y1, k, "TELEMETRY", t);
    // the chart: two series scrolling, the first over a fill
    const float cx0 = x0 + 16.0f * k, cx1 = x1 - 16.0f * k, cy0 = y0 + 56.0f * k, cy1 = y0 + 186.0f * k;
    hud_stroke(1.0f * k, hud_cyan(0.14f));
    for (int i = 0; i <= 4; i++) hud_line(cx0, cy0 + (cy1 - cy0) * (float)i / 4.0f, cx1, cy0 + (cy1 - cy0) * (float)i / 4.0f);
    for (int s = 0; s < 2; s++)
    {
        kvg_begin_path();
        for (int i = 0; i <= 48; i++)
        {
            const float u = (float)i / 48.0f, q = u * 3.0f + t * 0.6f + (float)s * 1.3f;
            const float v = 0.5f + 0.28f * sinf(q * 2.3f) + 0.14f * sinf(q * 5.1f + (float)s);
            const float x = cx0 + (cx1 - cx0) * u, y = cy1 - (cy1 - cy0) * v;
            if (i == 0) kvg_move_to(x, y);
            else kvg_line_to(x, y);
        }
        if (s == 0)
        {
            kvg_line_to(cx1, cy1);
            kvg_line_to(cx0, cy1);
            kvg_close();
            kvg_color_stop under[2] = { { 0.0f, hud_cyan(0.3f) }, { 1.0f, hud_cyan(0.0f) } };
            kvg_set_stroke(&(kvg_stroke){ .width = 1.8f * k });
            kvg_set_stroke_color(hud_cyan(0.95f));
            kvg_set_fill(kvg_fill_non_zero);
            kvg_set_fill_linear_gradient(&(kvg_linear_gradient){
                .stops = { .len = 2, .stops = under }, .line = { .p0 = { cx0, cy0 }, .p1 = { cx0, cy1 } },
            });
        }
        else hud_stroke(1.5f * k, hud_amber(0.85f));
        kvg_end_path();
    }
    // three gauges
    for (int i = 0; i < 3; i++)
    {
        const float gx = cx0 + (cx1 - cx0) * (0.5f + (float)i) / 3.0f, gy = y0 + 236.0f * k, r = 28.0f * k;
        const float v = 0.5f + 0.4f * sinf(0.5f * t + 2.1f * (float)i);
        hud_stroke(5.0f * k, hud_cyan(0.15f));
        hud_arc(gx, gy, r, 0.0f, 2.0f * PI);
        hud_stroke(5.0f * k, i == 1 ? hud_amber(0.9f) : hud_cyan(0.9f));
        hud_arc(gx, gy, r, -0.5f * PI, -0.5f * PI + 2.0f * PI * v);
        hud_say(11.0f * k, gx, gy, kvg_anchor_center, rgba(0.85f, 0.97f, 1.0f, 1.0f), "%02d", (int)(v * 99.0f));
        hud_say(8.0f * k, gx, gy + r + 12.0f * k, kvg_anchor_center, hud_cyan(0.6f), "%s", words[(i * 3 + 1) % 10]);
    }
    // the log, scrolling up a line at a time
    const int line = (int)(t * 2.5f);
    for (int i = 0; i < 6; i++)
    {
        const int n = line + i;
        const unsigned code = (unsigned)(n * 2654435761u) >> 16;
        const kvg_color c = i == 5 ? hud_amber(0.95f) : hud_cyan(0.35f + 0.1f * (float)i);
        hud_say(9.0f * k, cx0, y0 + 300.0f * k + (float)i * 20.0f * k, kvg_anchor_top_left, c, "0x%04X  %s  %s  %3d", code & 0xffffu, words[n % 10], words[(n * 7 + 3) % 10], (int)(code % 1000u));
    }
    kvg_pop_scope();
}

// the top strip, flat
static void hud_top(const float t, const float k)
{
    const float size = (float)HARNESS_SIZE, y = 46.0f * k;
    hud_stroke(1.0f * k, hud_cyan(0.4f));
    hud_line(60.0f * k, y, size - 60.0f * k, y);
    for (int i = 0; i <= 40; i++)
    {
        const float x = 60.0f * k + (size - 120.0f * k) * (float)i / 40.0f;
        hud_line(x, y, x, y + (i % 5 == 0 ? 10.0f : 5.0f) * k);
    }
    hud_stroke(3.0f * k, hud_cyan(0.95f));
    const float marker = 60.0f * k + (size - 120.0f * k) * (0.5f + 0.45f * sinf(0.4f * t));
    hud_line(marker, y - 8.0f * k, marker, y + 12.0f * k);
    hud_say(12.0f * k, 60.0f * k, y - 12.0f * k, kvg_anchor_bottom_left, hud_cyan(0.9f), "HUD // ALL SYSTEMS NOMINAL");
    const int seconds = (int)t;
    hud_say(12.0f * k, size - 60.0f * k, y - 12.0f * k, kvg_anchor_bottom_right, hud_cyan(0.9f), "T+%02d:%02d:%02d.%d", seconds / 3600, seconds / 60 % 60, seconds % 60, (int)(t * 10.0f) % 10);
    hud_say(10.0f * k, 0.5f * size, y - 12.0f * k, kvg_anchor_bottom_center, hud_amber(0.9f), "< %03d >", (int)(marker / k) % 1000);
}

static void hud_content(const float t, const float k)
{
    hud_floor(t, k);
    hud_core(t, k);
    hud_left(t, k);
    hud_right(t, k);
    hud_top(t, k);
}

static void scene_hud(const float t)
{
    const float size = (float)HARNESS_SIZE, k = size / 1024.0f;
    hud_text_n = 0;
    kvg_color_stop night[2] = { { 0.0f, rgba(0.03f, 0.09f, 0.14f, 1) }, { 1.0f, rgba(0.0f, 0.01f, 0.03f, 1) } };
    kvg_set_stroke(&(kvg_stroke){ .width = 0.0f });
    kvg_set_fill(kvg_fill_non_zero);
    kvg_set_fill_radial_gradient(&(kvg_radial_gradient){
        .stops = { .len = 2, .stops = night },
        .start_center = { 0.5f * size, 0.45f * size }, .start_radius = 0.0f, .end_center = { 0.5f * size, 0.45f * size }, .end_radius = 0.8f * size,
    });
    kvg_draw_rect(0, 0, size, size);
    if (!hud_font()) return;
    // the glow: it all again, blurred, screened over
    kvg_push_layer();
    kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 7.0f * k });
    kvg_set_layer_mix(kvg_mix_screen);
    hud_content(t, k);
    kvg_pop_layer();
    hud_content(t, k);
    // a scan line going down
    const float band = 140.0f * k, y = fmodf(t * 0.2f, 1.0f) * (size + band) - band;
    kvg_color_stop scan[3] = { { 0.0f, hud_cyan(0.0f) }, { 0.8f, hud_cyan(0.07f) }, { 1.0f, hud_cyan(0.0f) } };
    kvg_push_scope();
    kvg_set_object_mix(kvg_mix_screen);
    kvg_set_fill_linear_gradient(&(kvg_linear_gradient){ .stops = { .len = 3, .stops = scan }, .line = { .p0 = { 0.0f, y }, .p1 = { 0.0f, y + band } } });
    rect_path(0.0f, y, size, y + band);
    kvg_pop_scope();
}

/************** white-room: glass interfaces in a white room ****************/

// Clear sheets in a white space, only grey line work on them: keys with a
// corner cut in staircased clusters, rings with a notch and lines through
// them, fine grids, waves, rows of dots, outlined numerals. Sheets alike
// stand on a circle, seen from behind (mirrored), round it further off and
// out of focus; one stands near, facing us, in focus.

static kvg_color wr_ink(const float a)
{
    return rgba(0.2f, 0.22f, 0.24f, a);
}

static float wr_hash(const int n)
{
    const unsigned h = (unsigned)n * 2654435761u;
    return (float)((h >> 8) & 0xffffu) / 65535.0f;
}

// text in outline (the scope's stroke, no fill)
static void wr_outline(const float size, const float x, const float y, const kvg_anchor anchor, const float k, const float ink, const char * const format, ...)
{
    char s[64];
    va_list args;
    va_start(args, format);
    vsnprintf(s, sizeof(s), format, args);
    va_end(args);
    scripz_text ** const text = &hud_texts[hud_text_n++ % HUD_TEXTS];
    if (*text == KVG_NULL && scripz_text_init_alloc(text, 4096, &mems_system_allocator) != scripz_ok) return;
    scripz_api * const sz = kvg_get_text_builder();
    scripz_begin(sz, *text);
    scripz_set_family(sz, "IBM Plex Mono");
    scripz_set_size(sz, size);
    scripz_write(sz, s);
    if (scripz_end(sz) != scripz_ok || scripz_text_flow(*text, 0.0f) != scripz_ok) return;
    hud_stroke(1.2f * k, wr_ink(ink));
    kvg_draw_text(*text, x, y, anchor, scripz_align_left);
}

// a key: a box, one corner cut, marks at its top left (and a word, maybe)
static void wr_key(const float x, const float y, const float w, const float h, const float k, const int corner, const int marks, const float lit, const float ink)
{
    const float c = 0.32f * h;
    const float px[4] = { x, x + w, x + w, x }, py[4] = { y, y, y + h, y + h };
    kvg_begin_path();
    for (int i = 0; i < 4; i++)
    {
        if (i != corner)
        {
            if (i == 0) kvg_move_to(px[i], py[i]);
            else kvg_line_to(px[i], py[i]);
            continue;
        }
        // the cut: from along the edge in, to along the next one
        const int prev = (i + 3) & 3, next = (i + 1) & 3;
        const float ax = px[i] + (px[prev] - px[i]) * c / fmaxf(fabsf(px[prev] - px[i]) + fabsf(py[prev] - py[i]), 1e-3f);
        const float ay = py[i] + (py[prev] - py[i]) * c / fmaxf(fabsf(px[prev] - px[i]) + fabsf(py[prev] - py[i]), 1e-3f);
        const float bx = px[i] + (px[next] - px[i]) * c / fmaxf(fabsf(px[next] - px[i]) + fabsf(py[next] - py[i]), 1e-3f);
        const float by = py[i] + (py[next] - py[i]) * c / fmaxf(fabsf(px[next] - px[i]) + fabsf(py[next] - py[i]), 1e-3f);
        if (i == 0) kvg_move_to(ax, ay);
        else kvg_line_to(ax, ay);
        kvg_line_to(bx, by);
    }
    kvg_close();
    kvg_set_stroke(&(kvg_stroke){ .width = 1.25f * k });
    kvg_set_stroke_color(wr_ink(ink));
    if (lit > 0.0f)
    {
        kvg_set_fill(kvg_fill_non_zero);
        kvg_set_fill_color(wr_ink(0.14f * lit * ink));
    }
    else kvg_set_fill(kvg_fill_none);
    kvg_end_path();
    const float m = 0.2f * h;
    hud_stroke(1.0f * k, wr_ink(0.9f * ink));
    for (int i = 0; i < marks; i++)
    {
        const float mx = x + 0.16f * w + (float)i * 1.5f * m, my = y + 0.2f * h;
        rect_path(mx, my, mx + m, my + 1.5f * m);
    }
}

// keys in rows, each row stepped along (a staircase), some missing, one lit
static void wr_cluster(const float x, const float y, const int cols, const int rows, const float size, const float k, const int seed, const float t, const float ink)
{
    const int lit = (int)(t * 1.3f + (float)seed * 3.0f) % (cols * rows);
    for (int r = 0; r < rows; r++)
    {
        for (int c = 0; c < cols; c++)
        {
            const int n = seed * 131 + r * cols + c;
            if (wr_hash(n) < 0.12f) continue;
            const float w = size, h = 0.66f * size;
            const float kx = x + (float)c * 1.08f * size + (float)r * 0.42f * size, ky = y + (float)r * 0.74f * size + 0.06f * size * (float)c;
            wr_key(kx, ky, w, h, k, (int)(wr_hash(n + 5) * 4.0f) & 1 ? 1 : 0, 1 + (int)(wr_hash(n + 3) * 3.0f), r * cols + c == lit ? 1.0f : 0.0f, ink);
        }
    }
}

// rings: two whole, one outside with a notch stepped in, ticks, and long
// lines running through
static void wr_rings(const float cx, const float cy, const float r, const float k, const float t, const float ink, const float reach)
{
    hud_stroke(1.3f * k, wr_ink(0.85f * ink));
    hud_arc(cx, cy, r, 0.0f, 2.0f * PI);
    hud_stroke(1.0f * k, wr_ink(0.6f * ink));
    hud_arc(cx, cy, 0.74f * r, 0.0f, 2.0f * PI);
    // the outer one: round from the notch, stepped in, round again
    const float o = 1.16f * r, turn = 0.05f * sinf(0.25f * t), a0 = -2.2f + turn, a1 = -1.75f + turn;
    hud_stroke(1.2f * k, wr_ink(0.75f * ink));
    kvg_begin_path();
    kvg_move_to(cx + o * cosf(a1), cy + o * sinf(a1));
    kvg_arc_to(cx + o * cosf(a1 + PI), cy + o * sinf(a1 + PI), o, o, 0.0f, kvg_false, kvg_true);
    kvg_arc_to(cx + o * cosf(a0), cy + o * sinf(a0), o, o, 0.0f, kvg_false, kvg_true);
    const float q = 1.06f * r, am = 0.5f * (a0 + a1);
    kvg_line_to(cx + q * cosf(a0 + 0.06f), cy + q * sinf(a0 + 0.06f));
    kvg_line_to(cx + q * cosf(am), cy + q * sinf(am));
    kvg_line_to(cx + o * cosf(a1 - 0.08f), cy + o * sinf(a1 - 0.08f));
    kvg_end_path();
    // nested brackets on its left
    hud_stroke(0.9f * k, wr_ink(0.45f * ink));
    for (int i = 0; i < 4; i++)
    {
        const float b = r * (0.62f + 0.12f * (float)i), x0 = cx - b, y0 = cy - 0.55f * b, y1 = cy + 0.55f * b;
        kvg_begin_path();
        kvg_move_to(x0 + 0.3f * b, y0 - 0.1f * b);
        kvg_line_to(x0, y0);
        kvg_line_to(x0, y1);
        kvg_line_to(x0 + 0.3f * b, y1 + 0.1f * b);
        kvg_end_path();
    }
    // ticks on the inner ring, and short marks inside
    hud_stroke(1.0f * k, wr_ink(0.6f * ink));
    for (int i = 0; i < 12; i++)
    {
        const float a = (float)i * PI / 6.0f + 0.1f * t;
        hud_line(cx + 0.74f * r * cosf(a), cy + 0.74f * r * sinf(a), cx + 0.84f * r * cosf(a), cy + 0.84f * r * sinf(a));
    }
    for (int i = 0; i < 9; i++)
    {
        const float mx = cx - 0.5f * r + r * wr_hash(i + 40), my = cy - 0.4f * r + 0.8f * r * wr_hash(i + 50);
        hud_line(mx, my, mx + 0.08f * r, my);
    }
    // the lines through
    hud_stroke(0.8f * k, wr_ink(0.4f * ink));
    for (int i = 0; i < 6; i++)
    {
        const float ly = cy - 0.25f * r + 0.1f * r * (float)i + 0.04f * r * wr_hash(i + 60);
        hud_line(cx - reach * (0.6f + 0.4f * wr_hash(i + 70)), ly, cx + reach * (0.4f + 0.3f * wr_hash(i + 80)), ly - 0.03f * r * (float)i);
    }
}

// a fine lattice
static void wr_grid(const float x, const float y, const float w, const float h, const int nx, const int ny, const float k, const float ink)
{
    hud_stroke(0.7f * k, wr_ink(0.4f * ink));
    for (int i = 0; i <= nx; i++) hud_line(x + w * (float)i / (float)nx, y, x + w * (float)i / (float)nx, y + h);
    for (int i = 0; i <= ny; i++) hud_line(x, y + h * (float)i / (float)ny, x + w, y + h * (float)i / (float)ny);
}

static void wr_wave(const float x, const float y, const float w, const float h, const float k, const float t, const float ink)
{
    hud_stroke(1.0f * k, wr_ink(0.6f * ink));
    kvg_begin_path();
    for (int i = 0; i <= 60; i++)
    {
        const float u = (float)i / 60.0f;
        const float v = y + 0.5f * h * (1.0f - sinf(u * 4.0f * PI + t) * (0.6f + 0.4f * sinf(u * 3.0f - 0.5f * t)));
        if (i == 0) kvg_move_to(x + w * u, v);
        else kvg_line_to(x + w * u, v);
    }
    kvg_end_path();
}

static void wr_dots(const float x, const float y, const int cols, const int rows, const float step, const float k, const float ink)
{
    hud_fill(wr_ink(0.9f * ink));
    for (int r = 0; r < rows; r++)
    {
        for (int c = 0; c < cols; c++) rect_path(x + (float)c * step, y + (float)r * step, x + (float)c * step + 3.0f * k, y + (float)r * step + 3.0f * k);
    }
}

// a few lines of small text
static void wr_notes(const float x, const float y, const float size, const float k, const float ink, const int seed, const int lines)
{
    static const char * const words[] = { "TRK", "HLD", "STBY", "GATE", "RLY", "CNTCT", "SECT", "VCTR", "DOCK", "LIFT", "SEAL", "PWR" };
    for (int i = 0; i < lines; i++)
    {
        const int n = seed * 17 + i;
        hud_say(size, x, y + (float)i * 1.45f * size, kvg_anchor_top_left, wr_ink(ink),
            "%s %02d.%d %s", words[n % 12], (int)(wr_hash(n) * 99.0f), (int)(wr_hash(n + 1) * 9.0f), words[(n * 5 + 3) % 12]);
    }
    (void)k;
}

// a sheet on the circle (as wide as a wall panel): dense, of everything
static void wr_sheet(const int i, const float x0, const float y0, const float w, const float h, const float k, const float t, const float ink)
{
    wr_grid(x0 + 0.04f * w, y0 + 0.5f * h, 0.3f * w, 0.42f * h, 10, 8, k, ink);
    wr_wave(x0 + 0.04f * w, y0 + 0.2f * h, 0.45f * w, 0.2f * h, k, t + (float)i, ink);
    wr_rings(x0 + 0.72f * w, y0 + 0.42f * h, 0.2f * h, k, t + (float)i, ink, 0.4f * w);
    wr_cluster(x0 + 0.36f * w, y0 + 0.58f * h, 3, 3, 0.075f * w, k, i + 1, t, ink);
    wr_dots(x0 + 0.06f * w, y0 + 0.08f * h, 8, 1, 0.035f * w, k, ink);
    wr_notes(x0 + 0.72f * w, y0 + 0.72f * h, 7.0f * k, k, 0.7f * ink, i, 4);
    wr_outline(30.0f * k, x0 + 0.5f * w, y0 + 0.05f * h, kvg_anchor_top_left, k, 0.6f * ink, "%d%c", 1 + i, 'A' + i);
}

// the near sheet: a ring and its grid, keys round it, its title
static void wr_near(const float x0, const float y0, const float w, const float h, const float k, const float t)
{
    wr_outline(56.0f * k, x0 + 0.08f * w, y0 + 0.04f * h, kvg_anchor_top_left, k, 0.55f, "04");
    hud_say(17.0f * k, x0 + 0.08f * w, y0 + 0.04f * h + 66.0f * k, kvg_anchor_top_left, wr_ink(0.9f), "SECT GRID");
    hud_stroke(0.8f * k, wr_ink(0.4f));
    hud_line(x0 + 0.08f * w, y0 + 0.04f * h + 92.0f * k, x0 + 0.08f * w, y0 + 0.9f * h);
    wr_rings(x0 + 0.64f * w, y0 + 0.46f * h, 0.3f * h, k, t, 1.0f, 0.5f * w);
    wr_cluster(x0 + 0.13f * w, y0 + 0.38f * h, 2, 2, 64.0f * k, k, 11, t, 1.0f);
    wr_cluster(x0 + 0.17f * w, y0 + 0.66f * h, 4, 2, 64.0f * k, k, 23, t * 0.8f, 1.0f);
    wr_cluster(x0 + 0.55f * w, y0 + 0.76f * h, 2, 2, 70.0f * k, k, 37, t * 1.1f, 1.0f);
    hud_say(11.0f * k, x0 + 0.3f * w, y0 + 0.42f * h, kvg_anchor_top_left, wr_ink(0.85f), "DFNC CONFLICT");
    hud_say(11.0f * k, x0 + 0.3f * w, y0 + 0.42f * h + 16.0f * k, kvg_anchor_top_left, wr_ink(0.85f), "(GATE %02d)", 4 + (int)(t * 0.25f) % 6);
    wr_notes(x0 + 0.3f * w, y0 + 0.36f * h, 6.0f * k, k, 0.6f, 3, 2);
    // a stack of slots, and a bar beside them
    hud_stroke(1.0f * k, wr_ink(0.55f));
    for (int i = 0; i < 4; i++) rect_path(x0 + 0.32f * w, y0 + (0.2f + 0.045f * (float)i) * h, x0 + 0.36f * w, y0 + (0.225f + 0.045f * (float)i) * h);
    rect_path(x0 + 0.27f * w, y0 + 0.14f * h, x0 + 0.282f * w, y0 + 0.4f * h);
    wr_notes(x0 + 0.8f * w, y0 + 0.8f * h, 6.0f * k, k, 0.6f, 7, 3);
    wr_dots(x0 + 0.88f * w, y0 + 0.3f * h, 5, 3, 13.0f * k, k, 0.7f);
    wr_dots(x0 + 0.88f * w, y0 + 0.4f * h, 5, 2, 13.0f * k, k, 0.7f);
    hud_stroke(1.0f * k, wr_ink(0.5f));
    rect_path(x0 + 0.93f * w, y0 + 0.08f * h, x0 + 0.99f * w, y0 + 0.16f * h);
}

static void scene_white_room(const float t)
{
    const float size = (float)HARNESS_SIZE, k = size / 1024.0f;
    hud_text_n = 0;
    // the room: white, the light falling off below, shapes in it out of focus
    kvg_color_stop space[2] = { { 0.0f, rgba(0.97f, 0.97f, 0.97f, 1) }, { 1.0f, rgba(0.9f, 0.91f, 0.92f, 1) } };
    kvg_set_stroke(&(kvg_stroke){ .width = 0.0f });
    kvg_set_fill(kvg_fill_non_zero);
    kvg_set_fill_linear_gradient(&(kvg_linear_gradient){ .stops = { .len = 2, .stops = space }, .line = { .p0 = { 0.0f, 0.3f * size }, .p1 = { 0.0f, size } } });
    kvg_draw_rect(0, 0, size, size);
    for (int i = 0; i < 6; i++)
    {
        const float bx = size * (0.04f + 0.17f * (float)i + 0.05f * wr_hash(i)), by = size * (0.45f + 0.1f * wr_hash(i + 9));
        const float bw = size * (0.08f + 0.05f * wr_hash(i + 3)), bh = size * (0.25f + 0.15f * wr_hash(i + 5));
        kvg_set_fill_color(rgba(0.8f, 0.81f, 0.83f, 0.3f + 0.2f * wr_hash(i + 1)));
        kvg_draw_blur(&(kvg_blur){ .rect = { { bx, by }, { bx + bw, by + bh } }, .radii = { 0.45f * bw, 0.45f * bw, 0.15f * bw, 0.15f * bw }, .stddev = 22.0f * k });
    }
    if (!hud_font()) return;

    // the sheets on the circle, alike, in two tiers (the upper half a step
    // round), swaying round it, drawn far to near, seen from behind; each
    // out of focus as far as it is round
    const float front = 1.7f * size, scale = 1.35f * size / (0.5f * size * PLANE_FOCAL);
    const float radius = 900.0f * k * scale, step = 0.42f, sway = 0.12f * sinf(0.15f * t);
    const float w = 360.0f * k, h = 270.0f * k;
    enum { sheets = 10 };
    float angle[sheets], depth[sheets];
    int order[sheets];
    for (int i = 0; i < sheets; i++)
    {
        angle[i] = i < 5 ? step * (float)(i - 2) + sway : step * ((float)(i - 5) - 1.5f) - 0.7f * sway;
        depth[i] = cosf(angle[i]) - (i < 5 ? 0.0f : 0.02f);
        order[i] = i;
    }
    for (int i = 1; i < sheets; i++)
    {
        for (int j = i; j > 0 && depth[order[j]] < depth[order[j - 1]]; j--)
        {
            const int swap = order[j];
            order[j] = order[j - 1];
            order[j - 1] = swap;
        }
    }
    for (int o = 0; o < sheets; o++)
    {
        const int i = order[o];
        const float a = angle[i], up = i < 5 ? 0.0f : 0.31f * size;
        const float px = 0.5f * size, py = 0.38f * size + 5.0f * k * sinf(0.6f * t + (float)i);
        const kvg_projection p = plane_projection_pose(
            px, py, radius * sinf(a), (0.12f * size + up) * scale, -front - radius + radius * cosf(a), a, i < 5 ? 0.02f : -0.08f, scale
        );
        kvg_push_layer();
        kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = (1.2f + (i < 5 ? 0.0f : 1.5f) + 6.0f * (1.0f - depth[i])) * k });
        kvg_push_scope();
        kvg_set_projection(&p);
        kvg_translate(px, py);
        kvg_scale(-1.0f, 1.0f);
        kvg_translate(-px, -py);
        wr_sheet(i, px - 0.5f * w, py - 0.5f * h, w, h, k, t, (i < 5 ? 0.5f : 0.4f) + 0.4f * depth[i]);
        kvg_pop_scope();
        kvg_pop_layer();
    }

    // the near sheet: close, turned a little, facing us
    const float nx = 0.5f * size, ny = 0.6f * size;
    const kvg_projection p = plane_projection_at(nx, ny, 0.16f + 0.03f * sinf(0.17f * t), 0.03f, 1.0f * size);
    kvg_push_scope();
    kvg_set_projection(&p);
    const float nw = 1.02f * size, nh = 0.56f * size;
    wr_near(nx - 0.5f * nw, ny - 0.5f * nh, nw, nh, k, t);
    kvg_pop_scope();
}

/************** COLRv1: Google's color-fonts test glyphs ****************/

// test_glyphs-glyf_colr_1.ttf's color glyphs, in code point order
static const kvg_u32 colr_codepoints[] = {
    0xf0100, 0xf0101, 0xf0102, 0xf0103, 0xf0200, 0xf0201, 0xf0202, 0xf0203, 0xf0204, 0xf0205,
    0xf0206, 0xf0207, 0xf0208, 0xf0209, 0xf020a, 0xf020b, 0xf020c, 0xf020d, 0xf020e, 0xf020f,
    0xf0210, 0xf0211, 0xf0212, 0xf0213, 0xf0214, 0xf0215, 0xf0216, 0xf0217, 0xf0218, 0xf0219,
    0xf021a, 0xf021b, 0xf021c, 0xf021d, 0xf021e, 0xf021f, 0xf0220, 0xf0221, 0xf0222, 0xf0223,
    0xf0224, 0xf0225, 0xf0226, 0xf0227, 0xf0228, 0xf0229, 0xf022a, 0xf022b, 0xf022c, 0xf022d,
    0xf022e, 0xf022f, 0xf0230, 0xf0231, 0xf0232, 0xf0233, 0xf0234, 0xf0235, 0xf0236, 0xf0237,
    0xf0238, 0xf0239, 0xf023a, 0xf023b, 0xf023c, 0xf023d, 0xf023e, 0xf023f, 0xf0240, 0xf0241,
    0xf0242, 0xf0243, 0xf0244, 0xf0245, 0xf0246, 0xf0247, 0xf0300, 0xf0301, 0xf0302, 0xf0303,
    0xf0304, 0xf0305, 0xf0500, 0xf0501, 0xf0502, 0xf0503, 0xf0504, 0xf0505, 0xf0506, 0xf0507,
    0xf0508, 0xf0600, 0xf0601, 0xf0602, 0xf0603, 0xf0700, 0xf0701, 0xf0702, 0xf0703, 0xf0704,
    0xf0705, 0xf0800, 0xf0801, 0xf0802, 0xf0803, 0xf0900, 0xf0901, 0xf0902, 0xf0903, 0xf0904,
    0xf0905, 0xf0906, 0xf0a00, 0xf0a01, 0xf0a02, 0xf0a03, 0xf0a04, 0xf0a05, 0xf0a06, 0xf0a07,
    0xf0a08, 0xf0a09, 0xf0a0a, 0xf0a0b, 0xf0a0c, 0xf0a0d, 0xf0a0e, 0xf0a0f, 0xf0a10, 0xf0a11,
    0xf0a12, 0xf0a13, 0xf0a14, 0xf0a15, 0xf0a16, 0xf0a17, 0xf0a18, 0xf0a19, 0xf0a1a, 0xf0a1b,
    0xf0b00, 0xf0b01, 0xf0b02, 0xf0b03, 0xf0b04, 0xf0b05, 0xf0b06, 0xf0b07, 0xf0c00, 0xf0c01,
    0xf0c02, 0xf0c03, 0xf0c04, 0xf0c0a, 0xf0d00, 0xf0e01, 0xf1000, 0xf1100, 0xf1101, 0xf1200,
    0xf1300, 0xf1301, 0xf1302, 0xf1303, 0xf1304, 0xf1305, 0xf1306, 0xf1307, 0xf1308, 0xf1309,
    0xf130a, 0xf130b, 0xf130c, 0xf130d, 0xf130e, 0xf130f, 0xf1310, 0xf1311, 0xf1312, 0xf1313,
    0xf1314, 0xf1315, 0xf1316, 0xf1317, 0xf1400, 0xf1401, 0xf1402, 0xf1403, 0xf1404, 0xf1405,
    0xf1406, 0xf1407, 0xf1408, 0xf1409, 0xf140a, 0xf140b, 0xf140c, 0xf140d, 0xf140e, 0xf140f,
};
#define COLR_N (sizeof(colr_codepoints) / sizeof(colr_codepoints[0]))

static scripz_text * colr_texts[COLR_N];

static kvg_bool colr_init(void)
{
    if (colr_texts[0] != KVG_NULL) return kvg_true;
    FILE * const file = fopen("tests/assets/fonts/colr-test/test_glyphs-glyf_colr_1.ttf", "rb");
    if (file == KVG_NULL) return kvg_false;
    fseek(file, 0, SEEK_END);
    const long size = ftell(file);
    fseek(file, 0, SEEK_SET);
    void * const ttf = malloc((size_t)size);
    const kvg_bool read = ttf != KVG_NULL && fread(ttf, (size_t)size, 1, file) == 1;
    fclose(file);
    const kvg_bool added = read && kvg_add_font(ttf, (kvg_size)size) == kvg_ok;
    free(ttf);
    if (!added) return kvg_false;
    scripz_api * const sz = kvg_get_text_builder();
    for (kvg_size i = 0; i < COLR_N; i++)
    {
        if (scripz_text_init_alloc(&colr_texts[i], 4096, &mems_system_allocator) != scripz_ok) return kvg_false;
        char utf8[5] = {0};
        const kvg_u32 c = colr_codepoints[i];
        utf8[0] = (char)(0xF0 | (c >> 18));
        utf8[1] = (char)(0x80 | ((c >> 12) & 0x3F));
        utf8[2] = (char)(0x80 | ((c >> 6) & 0x3F));
        utf8[3] = (char)(0x80 | (c & 0x3F));
        scripz_begin(sz, colr_texts[i]);
        scripz_set_family(sz, "COLRv1 Static Test Glyphs");
        scripz_set_size(sz, 40.0f);
        scripz_write(sz, utf8);
        if (scripz_end(sz) != scripz_ok || scripz_text_flow(colr_texts[i], 1000.0f) != scripz_ok) return kvg_false;
    }
    return kvg_true;
}

static float colr_turn;
static kvg_bool colr_bitmaps;

// 20 x 10 cells of 50 px, each glyph at 40 px on a white background (turned
// by colr_turn about its cell; from bitmaps when colr_bitmaps)
static void scene_colr(const float t)
{
    (void)t;
    fill_with(kvg_fill_non_zero, rgba(1, 1, 1, 1));
    kvg_draw_rect(0, 0, HARNESS_SIZE, HARNESS_SIZE);
    if (!colr_init()) return;
    kvg_push_scope();
    kvg_set_fill_color(rgba(0, 0, 0, 1));
    kvg_set_feature(kvg_feature_color_glyph_bitmaps, colr_bitmaps);
    for (kvg_size i = 0; i < COLR_N; i++)
    {
        const float x = 10.0f + (float)(i % 20u) * 50.0f, y = 10.0f + (float)(i / 20u) * 50.0f;
        kvg_push_scope();
        kvg_translate(x + 25.0f, y + 25.0f);
        kvg_rotate(colr_turn);
        kvg_draw_text(colr_texts[i], -25.0f, -25.0f, kvg_anchor_top_left, scripz_align_margin_left);
        kvg_pop_scope();
    }
    kvg_pop_scope();
}

static void scene_colr_bitmaps(const float t)
{
    colr_bitmaps = kvg_true;
    scene_colr(t);
    colr_bitmaps = kvg_false;
}

static void scene_colr_turned(const float t)
{
    colr_turn = 0.2f;
    scene_colr(t);
    colr_turn = 0.0f;
}

// Noto Color Emoji (COLRv1): its single-codepoint color glyphs (those its
// cmap maps to a glyph with color), as texts at three sizes
#define NOTO_MAX 2048
static kvg_u32 noto_codepoints[NOTO_MAX];
static kvg_size noto_n;
static scripz_text * noto_texts[3][NOTO_MAX];
static const float noto_sizes[3] = { 24.0f, 96.0f, 48.0f };

static kvg_bool noto_text(scripz_text ** const text, const kvg_u32 c, const float size)
{
    if (scripz_text_init_alloc(text, 4096, &mems_system_allocator) != scripz_ok) return kvg_false;
    char utf8[5] = {0};
    if (c < 0x800) { utf8[0] = (char)(0xC0 | (c >> 6)); utf8[1] = (char)(0x80 | (c & 0x3F)); }
    else if (c < 0x10000) { utf8[0] = (char)(0xE0 | (c >> 12)); utf8[1] = (char)(0x80 | ((c >> 6) & 0x3F)); utf8[2] = (char)(0x80 | (c & 0x3F)); }
    else
    {
        utf8[0] = (char)(0xF0 | (c >> 18));
        utf8[1] = (char)(0x80 | ((c >> 12) & 0x3F));
        utf8[2] = (char)(0x80 | ((c >> 6) & 0x3F));
        utf8[3] = (char)(0x80 | (c & 0x3F));
    }
    scripz_api * const sz = kvg_get_text_builder();
    scripz_begin(sz, *text);
    scripz_set_family(sz, "Noto Color Emoji");
    scripz_set_size(sz, size);
    scripz_write(sz, utf8);
    return scripz_end(sz) == scripz_ok && scripz_text_flow(*text, 1000.0f) == scripz_ok;
}

static kvg_bool noto_init(void)
{
    if (noto_n > 0) return kvg_true;
    FILE * const file = fopen("tests/assets/fonts/noto-color-emoji/NotoColorEmoji-COLRv1.ttf", "rb");
    if (file == KVG_NULL) return kvg_false;
    fseek(file, 0, SEEK_END);
    const long size = ftell(file);
    fseek(file, 0, SEEK_SET);
    void * const ttf = malloc((size_t)size);
    const kvg_bool read = ttf != KVG_NULL && fread(ttf, (size_t)size, 1, file) == 1;
    fclose(file);
    hwotf_font font;
    kvg_bool ok = read && hwotf_font_init(&font, ttf, (hwotf_size)size, 0) == hwotf_ok;
    for (kvg_u32 c = 0x80; ok && c < 0x110000 && noto_n < NOTO_MAX; c++)
    {
        const hwotf_u32 glyph = hwotf_glyph_index(&font, c);
        if (glyph != 0 && hwotf_glyph_has_color(&font, glyph)) noto_codepoints[noto_n++] = c;
    }
    ok = ok && kvg_add_font(ttf, (kvg_size)size) == kvg_ok;
    free(ttf);
    for (kvg_size i = 0; ok && i < noto_n; i++)
    {
        for (int k = 0; ok && k < 3; k++) ok = noto_text(&noto_texts[k][i], noto_codepoints[i], noto_sizes[k]);
    }
    if (!ok) noto_n = 0;
    return ok && noto_n > 0;
}

// size k's glyphs (every step-th) in cols x cols cells, turned about them
static void noto_grid(const int k, const kvg_size step, const int cols, const float turn)
{
    fill_with(kvg_fill_non_zero, rgba(1, 1, 1, 1));
    kvg_draw_rect(0, 0, HARNESS_SIZE, HARNESS_SIZE);
    if (!noto_init()) return;
    const float cell = (float)HARNESS_SIZE / (float)cols;
    const float size = noto_sizes[k];
    kvg_push_scope();
    kvg_set_fill_color(rgba(0, 0, 0, 1));
    for (kvg_size i = 0, n = 0; i < noto_n && n < (kvg_size)(cols * cols); i += step, n++)
    {
        kvg_push_scope();
        kvg_translate((float)(n % (kvg_size)cols) * cell + cell * 0.5f, (float)(n / (kvg_size)cols) * cell + cell * 0.5f);
        kvg_rotate(turn);
        kvg_draw_text(noto_texts[k][i], -size * 0.5f, -size * 0.5f, kvg_anchor_top_left, scripz_align_margin_left);
        kvg_pop_scope();
    }
    kvg_pop_scope();
}

// all of them at 24 px
static void scene_noto(const float t)
{
    (void)t;
    noto_grid(0, 1, 39, 0.0f);
}

// every 14th at 96 px: their gradients and fine shapes
static void scene_noto_large(const float t)
{
    (void)t;
    noto_grid(1, 14, 10, 0.0f);
}

// every 6th at 48 px, turned
static void scene_noto_turned(const float t)
{
    (void)t;
    noto_grid(2, 6, 17, 0.3f);
}

const harness_scene harness_scenes[] = {
    { "blend", "translucent rectangles in draw order", scene_blend },
    { "stars", "nonzero and even-odd stars (spinning)", scene_stars },
    { "circles", "400 small circles across tile edges", scene_circles },
    { "strokes", "stroked curves: joins, caps, widths", scene_strokes },
    { "dashes", "dashed strokes: patterns, dots, offsets (marching), closed paths, a fill under an opacity", scene_dashes },
    { "backdrops", "backdrop filters: frosted glass (moving), in a clip, in a blurred layer, under opacity", scene_backdrops },
    { "big", "huge circles that overflow the first buffer sizes", scene_big },
    { "hdr", "colors above 1 (an RGBA8 target clamps them)", scene_hdr },
    { "images", "an atlas image at each quality and extend mode, tinted and rotated", scene_images },
    { "gradients", "linear, radial and sweep gradients in each extend mode", scene_gradients },
    { "textures", "external textures (8-bit and float) interleaved with an atlas image", scene_textures },
    { "coverage", "analytic coverage: rects, blurs (a ring, inverted), masks, winds", scene_coverage },
    { "filters", "layer filters: blurs (animated, nested), color filters, a drop shadow", scene_filters },
    { "effects", "filter effects: morphology, color matrices, convolution, lighting", scene_effects },
    { "colr", "COLRv1 test glyphs (Google color-fonts), from their scenes", scene_colr },
    { "colr-bitmaps", "COLRv1 test glyphs from color atlas bitmaps (quarter pixel phases)", scene_colr_bitmaps },
    { "colr-turned", "COLRv1 test glyphs turned: from their scenes", scene_colr_turned },
    { "noto", "Noto Color Emoji (COLRv1): every single-codepoint emoji at 24 px", scene_noto },
    { "noto-large", "Noto Color Emoji: every 14th at 96 px", scene_noto_large },
    { "noto-turned", "Noto Color Emoji: every 6th at 48 px, turned", scene_noto_turned },
    { "layers", "layers: every mix and compose mode, opacity, color filters, path and rect clips", scene_layers },
    { "layers-mix", "layers: the mix modes", scene_layers_mix },
    { "layers-compose", "layers: the compose modes", scene_layers_compose },
    { "layers-clip", "layers: clips", scene_layers_clip },
    { "layers-filter", "layers: color filters", scene_layers_filter },
    { "fast-path", "a UI: 3,700 rects, 60 rect clips, 60 blurs (scrolling), on the fast path", scene_fast_path },
    { "fast-path-paths", "fast-path's rects and clips as paths", scene_fast_path_paths },
    { "fast-path-large", "fast-path's UI filling the target (120 panels at 2048), with text: about 7,000 text runs", scene_fast_path_large },
    { "perspective", "fast-path-large's UI on a plane in perspective, turning (kvg_set_projection)", scene_perspective },
    { "hud", "a holographic heads-up display: a grid floor, a core dial and panels turned toward the eye, glowing", scene_hud },
    { "white-room", "glass interfaces in a white room: line work on clear sheets on a circle (seen from behind, further ones out of focus) and one near, facing us", scene_white_room },
    { "layz-demo", "a UI laid out by layz.h: buttons, a menu, a scroll list with a scrollbar, wrapping text, a slider (interactive in a window)", scene_layz_demo },
    { "kui-demo", "the layz demo's UI built with kui.h: elements styled by a CSS-like sheet (interactive in a window)", scene_kui_demo },
    { "kui-immediate", "the kui demo made each frame with kui's immediate API (the same picture; interactive in a window)", scene_kui_immediate },
    { "kui-js", "the kui demo as JSX components run by kuijs.h (QuickJS); in a window, kui_demo.jsx reloads when saved", scene_kui_js },
    { "kui-form", "kui's text inputs in a JSX form (kui_form.jsx): typing, selection, the clipboard, Enter; reloads when saved", scene_kui_form },
    { "kui-layout", "kui's layout, a gallery (examples/apps/gallery.jsx): flex weights, spreads, order, wrap, baseline, grid tracks, spans, areas, auto-fill and auto-fit, dense; reloads when saved", scene_kui_layout },
    { "kui-hud", "the hud scene as kui JSX (examples/apps/scenes/hud.jsx)", scene_kui_hud },
    { "kui-white-room", "the white-room scene as kui JSX (examples/apps/scenes/white-room.jsx)", scene_kui_white_room },
    { "kui-perspective", "the perspective scene as kui JSX (examples/apps/scenes/perspective.jsx)", scene_kui_perspective },
};

const int harness_scenes_n = (int)(sizeof(harness_scenes) / sizeof(harness_scenes[0]));

const harness_scene * harness_find_scene(const char * const name)
{
    for (int i = 0; i < harness_scenes_n; i++)
    {
        if (strcmp(harness_scenes[i].name, name) == 0) return &harness_scenes[i];
    }
    for (int i = 0; i < harness_tiger_scenes_n; i++)
    {
        if (strcmp(harness_tiger_scenes[i].name, name) == 0) return &harness_tiger_scenes[i];
    }
    return KVG_NULL;
}
