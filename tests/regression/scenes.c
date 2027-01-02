// The regression scenes ported from scriblz's (examples/scenes in scriblz),
// drawn the same way with koivg's api, plus koivg's own (the harness's).
// scriblz's slug scenes draw winds here, and its text cache modes are
// koivg's two glyph paths: masks (upright) and winds (rotated).

#include "regression.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265f
#define HDR_MAX 8.0f
// scriblz's regression runs draw text and the worm at half size
#define TEXT_SCALE 0.5f

#define STOPS(...) (kvg_stops){ \
    .stops = (kvg_color_stop[]){__VA_ARGS__}, \
    .len = sizeof((kvg_color_stop[]){__VA_ARGS__}) / sizeof(kvg_color_stop) \
}

#define RAINBOW(scale, last) STOPS( \
    { 0.0f, kvg_color_scale_rgb(kvg_color_shsla(0.0f, 1.0f, 0.5f, 1.0f), scale) }, \
    { 1.0f / 6.0f, kvg_color_scale_rgb(kvg_color_shsla(60.0f, 1.0f, 0.5f, 1.0f), scale) }, \
    { 2.0f / 6.0f, kvg_color_scale_rgb(kvg_color_shsla(120.0f, 1.0f, 0.5f, 1.0f), scale) }, \
    { 3.0f / 6.0f, kvg_color_scale_rgb(kvg_color_shsla(180.0f, 1.0f, 0.5f, 1.0f), scale) }, \
    { 4.0f / 6.0f, kvg_color_scale_rgb(kvg_color_shsla(240.0f, 1.0f, 0.5f, 1.0f), scale) }, \
    { 5.0f / 6.0f, kvg_color_scale_rgb(kvg_color_shsla(300.0f, 1.0f, 0.5f, 1.0f), scale) }, \
    { 1.0f, kvg_color_scale_rgb(last, scale) }, \
)

/************** scriblz's default theme ****************/

typedef struct theme
{
    kvg_color theme0[7];
    kvg_color theme1[7];
    kvg_color black;
    kvg_color text;
} theme;

static const theme * get_theme(void)
{
    static theme t;
    static int ready = 0;
    if (!ready)
    {
        const kvg_u8 c0[7][3] = { { 232, 236, 73 }, { 192, 196, 59 }, { 154, 157, 45 }, { 120, 123, 34 }, { 85, 87, 21 }, { 50, 52, 9 }, { 19, 20, 2 } };
        const kvg_u8 c1[7][3] = { { 224, 228, 248 }, { 177, 187, 238 }, { 132, 146, 228 }, { 95, 105, 219 }, { 63, 59, 196 }, { 36, 34, 124 }, { 12, 11, 58 } };
        for (int i = 0; i < 7; i++)
        {
            t.theme0[i] = kvg_color_srgba8(c0[i][0], c0[i][1], c0[i][2], 255);
            t.theme1[i] = kvg_color_srgba8(c1[i][0], c1[i][1], c1[i][2], 255);
        }
        t.black = kvg_color_srgba8(17, 17, 20, 255);
        t.text = kvg_color_srgba8(185, 195, 241, 255);
        ready = 1;
    }
    return &t;
}

static void fail(const char * const what)
{
    fprintf(stderr, "regression: %s\n", what);
    exit(1);
}

/************** paths ****************/

static void star_commands(const float width, const float height)
{
    const float r = height * 0.5f * 0.8f;
    kvg_translate(width * 0.5f, height * 0.5f);
    for (int i = 0; i < 5; i++)
    {
        const float a = (float)(((i * 2) % 5) * 72 - 90) * (PI / 180.0f);
        if (i == 0) kvg_move_to(r * cosf(a), r * sinf(a));
        else kvg_line_to(r * cosf(a), r * sinf(a));
    }
    kvg_close();
}

static void paths_star(const float width, const float height)
{
    kvg_begin_path();
    kvg_set_fill_color(get_theme()->theme0[1]);
    star_commands(width, height);
    kvg_end_path();
}

static void paths_star_even_odd(const float width, const float height)
{
    kvg_begin_path();
    kvg_set_fill(kvg_fill_even_odd);
    kvg_set_fill_color(get_theme()->theme0[1]);
    star_commands(width, height);
    kvg_end_path();
}

static void paths_star_stroke(const float width, const float height)
{
    kvg_begin_path();
    kvg_set_fill(kvg_fill_none);
    kvg_set_stroke_color(get_theme()->theme0[1]);
    kvg_set_stroke(&(kvg_stroke){ .width = 4.0f, .join = kvg_join_round, .start_cap = kvg_cap_round, .end_cap = kvg_cap_round });
    star_commands(width, height);
    kvg_end_path();
}

static void paths_star_dash(const float width, const float height)
{
    kvg_begin_path();
    kvg_set_fill(kvg_fill_none);
    kvg_set_stroke_color(get_theme()->theme0[1]);
    kvg_set_stroke(&(kvg_stroke){
        .width = 4.0f, .join = kvg_join_round, .start_cap = kvg_cap_round, .end_cap = kvg_cap_round,
        .dashes_len = 2, .dashes = (float[]){ 8.0f, 8.0f },
    });
    star_commands(width, height);
    kvg_end_path();
}

// scriblz's heart, scale_dim tall
static void heart_commands(const float scale_dim)
{
    const float s = scale_dim * 0.5f * 0.9f / 580.0f;
    kvg_move_to(0.0f * s, 290.0f * s);
    kvg_cubic_to(-20.0f * s, 270.0f * s, -250.0f * s, 70.0f * s, -250.0f * s, -130.0f * s);
    kvg_cubic_to(-250.0f * s, -260.0f * s, -120.0f * s, -290.0f * s, -40.0f * s, -210.0f * s);
    kvg_cubic_to(-20.0f * s, -190.0f * s, -10.0f * s, -170.0f * s, 0.0f * s, -160.0f * s);
    kvg_cubic_to(10.0f * s, -170.0f * s, 20.0f * s, -190.0f * s, 40.0f * s, -210.0f * s);
    kvg_cubic_to(120.0f * s, -290.0f * s, 250.0f * s, -260.0f * s, 250.0f * s, -130.0f * s);
    kvg_cubic_to(250.0f * s, 70.0f * s, 20.0f * s, 270.0f * s, 0.0f * s, 290.0f * s);
    kvg_close();
}

static void paths_heart(const float width, const float height)
{
    kvg_begin_path();
    kvg_translate(width * 0.5f, height * 0.5f);
    kvg_set_fill_color(get_theme()->theme0[1]);
    heart_commands(height);
    kvg_end_path();
}

static void paths_hearts(const float width, const float height)
{
    const float scale_dim = fminf(width / 3.0f * 0.9f, height);
    const float cx = width / 3.0f;
    const float cy = height * 0.5f;
    const float cx2 = cx * 0.5f;
    const kvg_color color = get_theme()->theme0[1];

    kvg_begin_path();
    kvg_translate(cx2, cy);
    kvg_scale_uniform(scale_dim / 200.0f);
    kvg_set_fill_color(color);
    heart_commands(200.0f);
    kvg_end_path();

    kvg_begin_path();
    kvg_translate(cx * 2.0f - cx2, cy);
    kvg_scale_uniform(scale_dim / 200.0f);
    kvg_set_fill(kvg_fill_none);
    kvg_set_stroke_color(color);
    kvg_set_stroke(&(kvg_stroke){ .width = 4.0f });
    heart_commands(200.0f);
    kvg_end_path();

    kvg_begin_path();
    kvg_translate(cx * 3.0f - cx2, cy);
    kvg_scale_uniform(scale_dim / 200.0f);
    kvg_set_fill(kvg_fill_none);
    kvg_set_stroke_color(color);
    kvg_set_stroke(&(kvg_stroke){
        .width = 4.0f, .join = kvg_join_round, .start_cap = kvg_cap_round, .end_cap = kvg_cap_round,
        .dashes_len = 2, .dashes = (float[]){ 8.0f, 8.0f },
    });
    heart_commands(200.0f);
    kvg_end_path();
}

// scriblz's cached hearts: the fill, stroke and dashed stroke as masks (its
// bitmap cache) at twice the strike
static void paths_hearts_cached(const float width, const float height)
{
    static kvg_cache_state cache[3];
    const float scale_dim = fminf(width / 3.0f * 0.9f, height);
    const float cx = width / 3.0f;
    const float cy = height * 0.5f;
    const float cx2 = cx * 0.5f;
    const kvg_color color = get_theme()->theme0[1];

    kvg_push_scope();
    kvg_scale_uniform(scale_dim / 200.0f);
    if (kvg_cache_fill(kvg_cache_mask, 2.0f, &cache[0]))
    {
        heart_commands(200.0f);
        kvg_end_path();
    }
    if (kvg_cache_stroke(kvg_cache_mask, 2.0f, &cache[1]))
    {
        kvg_set_stroke(&(kvg_stroke){ .width = 4.0f });
        heart_commands(200.0f);
        kvg_end_path();
    }
    if (kvg_cache_stroke(kvg_cache_mask, 2.0f, &cache[2]))
    {
        kvg_set_stroke(&(kvg_stroke){ .width = 4.0f, .dashes_len = 2, .dashes = (float[]){ 8.0f, 8.0f } });
        heart_commands(200.0f);
        kvg_end_path();
    }
    kvg_pop_scope();

    const float xs[3] = { cx2, cx * 2.0f - cx2, cx * 3.0f - cx2 };
    for (int i = 0; i < 3; i++)
    {
        kvg_push_scope();
        kvg_translate(xs[i], cy);
        kvg_scale_uniform(scale_dim / 200.0f);
        kvg_set_fill_color(color);
        kvg_set_stroke_color(color);
        kvg_draw_cache(&(kvg_cache){ .state = &cache[i] });
        kvg_pop_scope();
    }
}

/************** colors ****************/

static const float sdr_palette[] = { 247.0f, 285.0f, 323.0f, 360.0f, 32.0f, 68.0f, 100.0f, 180.0f };

static void color_grid(const float scale, const float width, const float height)
{
    const int n = 8;
    const float scale_dim = fminf(width, height);
    const float cell = scale_dim / (float)n;
    kvg_push_scope();
    kvg_translate(width * 0.5f - scale_dim * 0.5f, height * 0.5f - scale_dim * 0.5f);
    for (int row = 0; row < n; row++)
    {
        for (int col = 0; col < n; col++)
        {
            const float l = 0.5f - (float)(col + 1) * (1.0f / (float)n) * 0.45f;
            kvg_begin_path();
            kvg_set_fill_color(kvg_color_scale_rgb(kvg_color_hsla(sdr_palette[row], 1.0f, l, 1.0f), scale));
            kvg_move_to(cell * (float)col + cell * 0.5f, cell * (float)row + cell * 0.5f);
            kvg_draw_rectangle(cell * 0.9f, cell * 0.9f);
            kvg_end_path();
        }
    }
    kvg_pop_scope();
}

static void white_grid(const float max, const float width, const float height)
{
    const int n = 8;
    const float scale_dim = fminf(width, height);
    const float cell = scale_dim / (float)n;
    kvg_push_scope();
    kvg_translate(width * 0.5f - scale_dim * 0.5f, height * 0.5f - scale_dim * 0.5f);
    for (int row = 0; row < n; row++)
    {
        for (int col = 0; col < n; col++)
        {
            const float l = (float)(row * n + col + 1) * (1.0f / (float)(n * n)) * max;
            kvg_begin_path();
            kvg_set_fill_color(kvg_color_rgba(l, l, l, 1.0f));
            kvg_move_to(cell * (float)col + cell * 0.5f, cell * (float)row + cell * 0.5f);
            kvg_draw_rectangle(cell * 0.9f, cell * 0.9f);
            kvg_end_path();
        }
    }
    kvg_pop_scope();
}

static void colors_sdr(const float width, const float height) { color_grid(1.0f, width, height); }
static void colors_hdr(const float width, const float height) { color_grid(HDR_MAX, width, height); }
static void colors_sdr_whites(const float width, const float height) { white_grid(1.0f, width, height); }
static void colors_hdr_whites(const float width, const float height) { white_grid(HDR_MAX, width, height); }

/************** blurs ****************/

static const float blur_palette[] = { 260.0f, 199.0f, 168.0f, 20.0f };

static void blur_rectangles(const float scale, const float width, const float height)
{
    const int n = 4;
    const float scale_dim = fminf(width, height);
    const float cell = scale_dim / (float)n;
    const float bw = cell * 0.4f;
    const float bh = cell * 0.2f;
    kvg_push_scope();
    kvg_translate(width * 0.5f - scale_dim * 0.5f, height * 0.5f - scale_dim * 0.5f);
    for (int row = 0; row < n; row++)
    {
        for (int col = 0; col < n; col++)
        {
            kvg_push_scope();
            kvg_translate(cell * (float)col + cell * 0.5f, cell * (float)row + cell * 0.5f);
            kvg_set_fill_color(kvg_color_scale_rgb(kvg_color_hsla(blur_palette[row], 1.0f, 0.5f, 1.0f), scale));
            const float r = (float)col * (cell * 0.9f * 0.5f / (float)n);
            kvg_draw_blur(&(kvg_blur){
                .rect = { { -bw * 0.5f, -bh * 0.5f }, { bw * 0.5f, bh * 0.5f } },
                .radii = { r, r, r, r },
                .stddev = 1.0f + (float)row * 4.0f,
            });
            kvg_pop_scope();
        }
    }
    kvg_pop_scope();
}

// as scriblz draws them: cells on the grid, each blur scaled by its column
static void blur_circles(const float scale, const float width, const float height)
{
    const int n = 4;
    const float scale_dim = fminf(width, height);
    const float cell = scale_dim / (float)n;
    const float bd = cell * 0.2f;
    kvg_push_scope();
    kvg_translate(width * 0.5f - scale_dim * 0.5f, height * 0.5f - scale_dim * 0.5f);
    for (int row = 0; row < n; row++)
    {
        for (int col = 0; col < n; col++)
        {
            kvg_push_scope();
            kvg_translate(cell * (float)col + cell * 0.5f, cell * (float)row + cell * 0.5f);
            kvg_scale_uniform((float)(col + 1) * (1.0f / (float)n));
            kvg_set_fill_color(kvg_color_scale_rgb(kvg_color_hsla(blur_palette[row], 1.0f, 0.5f, 1.0f), scale));
            const float r = cell * 0.9f * 0.5f;
            kvg_draw_blur(&(kvg_blur){
                .rect = { { -bd * 0.5f, -bd * 0.5f }, { bd * 0.5f, bd * 0.5f } },
                .radii = { r, r, r, r },
                .stddev = 1.0f + (float)row * 4.0f,
            });
            kvg_pop_scope();
        }
    }
    kvg_pop_scope();
}

static void blurs_rectangle(const float width, const float height) { blur_rectangles(1.0f, width, height); }
static void blurs_rectangle_hdr(const float width, const float height) { blur_rectangles(HDR_MAX, width, height); }
static void blurs_circle(const float width, const float height) { blur_circles(1.0f, width, height); }
static void blurs_circle_hdr(const float width, const float height) { blur_circles(HDR_MAX, width, height); }

/************** gradients ****************/

static void gradient_rect(const float width, const float height)
{
    kvg_move_to(width * 0.5f, height * 0.5f);
    kvg_draw_rectangle(width, height);
}

static void gradients_linear_at(const float scale, const float width, const float height)
{
    kvg_begin_path();
    kvg_set_fill_linear_gradient(&(kvg_linear_gradient){
        .extend = kvg_extend_reflect,
        .line = { { 0.0f, 0.0f }, { width, height } },
        .stops = RAINBOW(scale, kvg_color_shsla(360.0f, 1.0f, 0.5f, 1.0f)),
    });
    gradient_rect(width, height);
    kvg_end_path();
}

static void gradients_radial_at(const float scale, const float width, const float height)
{
    const kvg_transform center = KVG_TRANSLATE(width * 0.5f, height * 0.5f);
    kvg_begin_path();
    kvg_set_fill_radial_gradient(&(kvg_radial_gradient){
        .transform = &center,
        .extend = kvg_extend_reflect,
        .start_radius = height * 0.2f,
        .end_radius = height * 0.4f,
        .stops = RAINBOW(scale, kvg_color_shsla(360.0f, 1.0f, 0.5f, 1.0f)),
    });
    gradient_rect(width, height);
    kvg_end_path();
}

static void gradients_sweep_at(const float scale, const float width, const float height)
{
    const kvg_transform center = KVG_TRANSLATE(width * 0.5f, height * 0.5f);
    kvg_begin_path();
    kvg_set_fill_sweep_gradient(&(kvg_sweep_gradient){
        .transform = &center,
        .extend = kvg_extend_reflect,
        .start_angle = 0.0f,
        .end_angle = PI * 2.0f,
        .stops = RAINBOW(scale, kvg_color_shsla(360.0f, 1.0f, 0.5f, 1.0f)),
    });
    gradient_rect(width, height);
    kvg_end_path();
}

static void gradients_linear(const float width, const float height) { gradients_linear_at(1.0f, width, height); }
static void gradients_linear_hdr(const float width, const float height) { gradients_linear_at(HDR_MAX, width, height); }
static void gradients_radial(const float width, const float height) { gradients_radial_at(1.0f, width, height); }
static void gradients_radial_hdr(const float width, const float height) { gradients_radial_at(HDR_MAX, width, height); }
static void gradients_sweep(const float width, const float height) { gradients_sweep_at(1.0f, width, height); }
static void gradients_sweep_hdr(const float width, const float height) { gradients_sweep_at(HDR_MAX, width, height); }

/************** images, layers, clips ****************/

static kvg_u32 whale_id;
static float whale_w, whale_h;
static kvg_u32 terrain_id;

static void whale_init(void)
{
    if (whale_w > 0.0f) return;
    kvg_u32 w, h;
    if (!regression_load_image("tests/assets/images/whale.png", &whale_id, &w, &h)) fail("loading whale.png failed");
    whale_w = (float)w;
    whale_h = (float)h;
}

static const kvg_extend extends[] = { kvg_extend_pad, kvg_extend_reflect, kvg_extend_repeat };

static void images(const float width, const float height)
{
    const int n = 3;
    const float scale_dim = fminf(width, height);
    const float cell = scale_dim / (float)n;
    const float icell = cell * 0.9f;
    const float sx = icell / whale_w * 0.5f;
    const float sy = icell / whale_h * 0.5f;
    kvg_transform place = KVG_SCALE(sx, sy);
    kvg_transform_then_translate(&place, -(whale_w * sx * 0.5f), -(whale_h * sy * 0.5f));

    kvg_push_scope();
    kvg_translate(width * 0.5f - scale_dim * 0.5f, height * 0.5f - scale_dim * 0.5f);
    for (int row = 0; row < n; row++)
    {
        for (int col = 0; col < n; col++)
        {
            const float cx = cell * (float)col + cell * 0.5f;
            const float cy = cell * (float)row + cell * 0.5f;
            kvg_begin_path();
            kvg_translate(cx, cy);
            kvg_set_fill_image(&(kvg_image){ .transform = &place, .image_id = whale_id, .extend_x = extends[row], .extend_y = extends[col] });
            kvg_move_to(0.0f, 0.0f);
            kvg_draw_rectangle(icell, icell);
            kvg_end_path();

            kvg_begin_path();
            kvg_translate(cx, cy);
            kvg_set_fill(kvg_fill_none);
            kvg_set_stroke_color(get_theme()->black);
            kvg_set_stroke(&(kvg_stroke){ .width = 4.0f });
            kvg_move_to(0.0f, 0.0f);
            kvg_draw_rectangle(icell, icell);
            kvg_end_path();
        }
    }
    kvg_pop_scope();
}

static const kvg_mix mixes[] = {
    kvg_mix_normal, kvg_mix_multiply, kvg_mix_screen, kvg_mix_overlay, kvg_mix_darken, kvg_mix_lighten,
    kvg_mix_color_dodge, kvg_mix_color_burn, kvg_mix_hard_light, kvg_mix_soft_light, kvg_mix_difference,
    kvg_mix_exclusion, kvg_mix_hue, kvg_mix_saturation, kvg_mix_color, kvg_mix_luminosity,
};
static const kvg_compose composes[] = {
    kvg_compose_clear, kvg_compose_src, kvg_compose_dst, kvg_compose_src_over, kvg_compose_dst_over,
    kvg_compose_src_in, kvg_compose_dst_in, kvg_compose_src_out, kvg_compose_dst_out, kvg_compose_src_atop,
    kvg_compose_dst_atop, kvg_compose_xor, kvg_compose_plus, kvg_compose_plus_lighter,
};
#define MIXES_N ((int)(sizeof(mixes) / sizeof(mixes[0])))
#define COMPOSES_N ((int)(sizeof(composes) / sizeof(composes[0])))

static void layers(const float width, const float height)
{
    const int n = MIXES_N > COMPOSES_N ? MIXES_N : COMPOSES_N;
    const float scale_dim = fminf(width, height);
    const float cell = fmaxf(scale_dim / (float)n, 30.0f);
    const float icell = cell * 0.9f;
    const float icell3 = icell / 3.0f;
    kvg_transform place = KVG_TRANSLATE(-whale_w * 0.5f, -whale_h * 0.5f);
    kvg_transform_mul_reverse(&place, &(kvg_transform)KVG_SCALE(icell / whale_w, icell / whale_h));
    const kvg_stops stops = STOPS(
        { 0.0f, kvg_color_srgba(1.0f, 0.9f, 0.0f, 1.0f) },
        { 0.5f, kvg_color_srgba(1.0f, 0.2f, 0.6f, 1.0f) },
        { 1.0f, kvg_color_srgba(0.6f, 0.0f, 1.0f, 1.0f) },
    );

    kvg_push_scope();
    kvg_translate(width * 0.5f - cell * (float)COMPOSES_N * 0.5f, height * 0.5f - cell * (float)MIXES_N * 0.5f);
    for (int row = 0; row < MIXES_N; row++)
    {
        for (int col = 0; col < COMPOSES_N; col++)
        {
            kvg_push_scope();
            kvg_translate((float)col * cell + cell * 0.5f, (float)row * cell + cell * 0.5f);

            kvg_begin_clip();
            kvg_move_to(0.0f, 0.0f);
            kvg_draw_rectangle(icell, icell);
            kvg_end_clip();

            kvg_begin_path();
            kvg_translate(-icell3 * 0.5f, -icell3 * 0.5f);
            kvg_set_fill_linear_gradient(&(kvg_linear_gradient){
                .extend = kvg_extend_reflect,
                .line = { { 0.0f, 0.0f }, { icell3 * 0.2f, icell3 * 0.2f } },
                .stops = stops,
            });
            kvg_move_to(0.0f, 0.0f);
            kvg_draw_rectangle(icell3 * 2.0f, icell3 * 2.0f);
            kvg_end_path();

            kvg_push_layer();
            kvg_set_layer_blend(mixes[row], composes[col]);
            kvg_begin_path();
            kvg_set_fill_image(&(kvg_image){ .transform = &place, .image_id = whale_id });
            kvg_move_to(0.0f, 0.0f);
            kvg_draw_rectangle(icell, icell);
            kvg_end_path();
            kvg_pop_layer();
            kvg_pop_clip();

            kvg_begin_path();
            kvg_set_fill(kvg_fill_none);
            kvg_set_stroke(&(kvg_stroke){ .width = 2.0f });
            kvg_set_stroke_color(get_theme()->theme1[3]);
            kvg_move_to(0.0f, 0.0f);
            kvg_draw_rectangle(icell, icell);
            kvg_end_path();
            kvg_pop_scope();
        }
    }
    kvg_pop_scope();
}

typedef void (*clip_part)(float dim);

static void clip_circle(const float dim)
{
    kvg_begin_clip();
    kvg_move_to(0.0f, 0.0f);
    kvg_draw_circle(dim / 3.0f);
    kvg_end_clip();
}

static void clip_blur(const float dim)
{
    const float r = dim * 0.5f * 0.4f;
    kvg_clip_blur(&(kvg_blur){ .rect = { { -r, -r }, { r, r } }, .radii = { r, r, r, r }, .stddev = 12.0f });
}

static void clip_heart(const float dim)
{
    kvg_begin_clip();
    heart_commands(dim * 0.8f * 2.0f);
    kvg_end_clip();
}

static void clip_circles(const float dim)
{
    kvg_begin_clip();
    kvg_move_to(-dim / 3.0f, 0.0f);
    kvg_draw_circle(dim / 2.0f);
    kvg_end_clip();
    kvg_begin_clip();
    kvg_move_to(dim / 3.0f, 0.0f);
    kvg_draw_circle(dim / 2.0f);
    kvg_end_clip();
}

static void draw_color(const float dim)
{
    kvg_begin_path();
    kvg_set_fill_color(kvg_color_shsla(200.0f, 1.0f, 0.5f, 1.0f));
    kvg_move_to(0.0f, 0.0f);
    kvg_draw_rectangle(dim, dim);
    kvg_end_path();
}

static void draw_gradient(const float dim)
{
    kvg_begin_path();
    kvg_set_fill_radial_gradient(&(kvg_radial_gradient){
        .extend = kvg_extend_reflect,
        .start_radius = dim * 0.1f,
        .end_radius = dim * 0.4f,
        .stops = STOPS(
            { 0.0f, kvg_color_shsla(200.0f, 1.0f, 0.5f, 1.0f) },
            { 0.25f, kvg_color_shsla(280.0f, 1.0f, 0.5f, 1.0f) },
            { 0.5f, kvg_color_shsla(320.0f, 1.0f, 0.5f, 1.0f) },
            { 0.75f, kvg_color_shsla(20.0f, 1.0f, 0.5f, 1.0f) },
            { 1.0f, kvg_color_shsla(50.0f, 1.0f, 0.5f, 1.0f) },
        ),
    });
    kvg_move_to(0.0f, 0.0f);
    kvg_draw_rectangle(dim, dim);
    kvg_end_path();
}

static void draw_image(const float dim)
{
    const float sx = dim / whale_w;
    const float sy = dim / whale_h;
    kvg_transform place = KVG_SCALE(sx, sy);
    kvg_transform_then_translate(&place, -(whale_w * sx * 0.5f), -(whale_h * sy * 0.5f));
    kvg_begin_path();
    kvg_set_fill_image(&(kvg_image){ .transform = &place, .image_id = whale_id });
    kvg_move_to(0.0f, 0.0f);
    kvg_draw_rectangle(dim, dim);
    kvg_end_path();
}

static void draw_blur(const float dim)
{
    const float r = dim * 0.5f * 0.4f;
    kvg_push_scope();
    kvg_set_fill_color(kvg_color_shsla(40.0f, 1.0f, 0.5f, 1.0f));
    kvg_draw_blur(&(kvg_blur){ .rect = { { -r, -r }, { r, r } }, .radii = { r, r, r, r }, .stddev = 12.0f });
    kvg_pop_scope();
}

static void clips(const float width, const float height)
{
    const clip_part clip_with[4] = { clip_circle, clip_blur, clip_heart, clip_circles };
    const int pops[4] = { 1, 1, 1, 2 };
    const clip_part draw_with[4] = { draw_color, draw_gradient, draw_image, draw_blur };
    const int n = 4;
    const float scale_dim = fminf(width, height);
    const float cell = scale_dim / (float)n;
    kvg_push_scope();
    kvg_translate(width * 0.5f - scale_dim * 0.5f, height * 0.5f - scale_dim * 0.5f);
    for (int row = 0; row < n; row++)
    {
        for (int col = 0; col < n; col++)
        {
            kvg_push_scope();
            kvg_translate(cell * (float)col + cell * 0.5f, cell * (float)row + cell * 0.5f);
            clip_with[row](cell * 0.9f);
            draw_with[col](cell * 0.9f);
            for (int i = 0; i < pops[row]; i++) kvg_pop_clip();
            kvg_pop_scope();
        }
    }
    kvg_pop_scope();
}

/************** text ****************/

static scripz_text * text_new(void)
{
    scripz_text * text = KVG_NULL;
    if (scripz_text_init_alloc(&text, 1024 * 1024, &mems_system_allocator) != scripz_ok) fail("scripz_text_init failed");
    return text;
}

static void text_end(scripz_api * const sz)
{
    if (scripz_end(sz) != scripz_ok) fail("scripz_end failed");
}

static const float font_sizes[] = { 36.0f, 32.0f, 28.0f, 24.0f, 20.0f, 16.0f, 12.0f, 8.0f };

static scripz_text * text_all;

static void text_all_init(void)
{
    if (text_all != KVG_NULL) return;
    text_all = text_new();
    scripz_api * const sz = kvg_get_text_builder();
    scripz_begin(sz, text_all);
    scripz_set_family(sz, "IBM Plex Mono");
    for (int i = 0; i < 8; i++)
    {
        scripz_set_size(sz, font_sizes[i] * TEXT_SCALE);
        scripz_write(sz, "The quick brown fox jumps over the lazy dog.\n");
    }
    scripz_write(sz, "\n");
    scripz_set_family(sz, "Noto Sans Arabic");
    for (int i = 0; i < 8; i++)
    {
        scripz_set_size(sz, font_sizes[i] * TEXT_SCALE);
        scripz_write(sz, "نَصٌّ حَكِيمٌ لَهُ سِرٌّ قَاطِعٌ وَذُو شَأْنٍ عَظِيمٍ مَكْتُوبٌ عَلَى ثَوْبٍ أَخْضَرَ.\n");
    }
    scripz_write(sz, "\n");
    scripz_set_family(sz, "Noto Sans CJK TC");
    for (int i = 0; i < 8; i++)
    {
        scripz_set_size(sz, font_sizes[i] * TEXT_SCALE);
        scripz_write(sz, "那隻敏捷的棕色狐狸跳過了 23 隻懶狗和 42 隻大貓熊!\n");
    }
    text_end(sz);
}

static void draw_text_block(scripz_text * const text, const float width)
{
    if (scripz_text_flow(text, width) != scripz_ok) fail("scripz_text_flow failed");
    kvg_push_scope();
    kvg_set_fill_color(get_theme()->text);
    kvg_draw_text(text, 0.0f, 0.0f, kvg_anchor_top_left, scripz_align_margin_left);
    kvg_pop_scope();
}

// upright: glyphs from masks
static void text_all_masks(const float width, const float height)
{
    (void)height;
    draw_text_block(text_all, width);
}

// turned a little: glyphs from winds
static void text_all_winds(const float width, const float height)
{
    kvg_push_scope();
    kvg_translate(width * 0.5f, height * 0.5f);
    kvg_rotate(0.05f);
    kvg_translate(-width * 0.5f, -height * 0.5f);
    draw_text_block(text_all, width);
    kvg_pop_scope();
}

static scripz_text * text_styling_text;

static kvg_paint color_paint(const kvg_color color)
{
    return (kvg_paint){ .kind = kvg_paint_color, .data.color = color };
}

static void text_styling_init(void)
{
    if (text_styling_text != KVG_NULL) return;
    const theme * const th = get_theme();
    kvg_u32 all_colors, gradients, outlines;
    kvg_create_text_style(&(kvg_text_style){
        .text = { .fill = color_paint(th->text) },
        .underline = { .fill = color_paint(kvg_color_shsla(120.0f, 1.0f, 0.5f, 1.0f)) },
        .strike = { .fill = color_paint(kvg_color_shsla(240.0f, 1.0f, 0.5f, 1.0f)) },
    }, &all_colors);
    const kvg_paint rainbow = {
        .kind = kvg_paint_linear_gradient,
        .data.linear_gradient = {
            .extend = kvg_extend_reflect,
            .line = { { 0.0f, 0.0f }, { 32.0f, 0.0f } },
            .stops = RAINBOW(1.0f, kvg_color_shsla(360.0f, 1.0f, 0.5f, 1.0f)),
        },
    };
    kvg_create_text_style(&(kvg_text_style){
        .text = { .fill = rainbow }, .underline = { .fill = rainbow }, .strike = { .fill = rainbow },
    }, &gradients);
    const kvg_stroke outline = { .width = 4.0f * TEXT_SCALE };
    const kvg_paint blue = color_paint(kvg_color_shsla(240.0f, 1.0f, 0.5f, 1.0f));
    kvg_create_text_style(&(kvg_text_style){
        .text = { .fill = color_paint(th->text), .stroke = color_paint(th->theme1[4]), .stroke_style = outline },
        .underline = { .fill = color_paint(th->text), .stroke = blue, .stroke_style = outline },
        .strike = { .fill = color_paint(th->text), .stroke = blue, .stroke_style = outline },
    }, &outlines);

    text_styling_text = text_new();
    scripz_api * const sz = kvg_get_text_builder();
    scripz_begin(sz, text_styling_text);
    scripz_set_family(sz, "IBM Plex Mono");
    scripz_set_size(sz, 36.0f * TEXT_SCALE);

    scripz_push_scope(sz);
    scripz_set_tag(sz, all_colors);
    scripz_set_underline(sz, scripz_true);
    scripz_set_strike(sz, scripz_true);
    scripz_write(sz, "You can paint text, underlines, and strikethroughs individually.\n");
    scripz_pop_scope(sz);
    scripz_write(sz, "\n");

    scripz_push_scope(sz);
    scripz_set_tag(sz, gradients);
    scripz_write(sz, "You can even color with gradients or other brush types.\n");
    scripz_pop_scope(sz);
    scripz_write(sz, "\n");

    scripz_push_scope(sz);
    scripz_set_tag(sz, outlines);
    scripz_set_weight(sz, 700);
    scripz_set_size(sz, 64.0f * TEXT_SCALE);
    scripz_write(sz, "You can outline text,");
    scripz_push_scope(sz);
    scripz_set_underline(sz, scripz_true);
    scripz_write(sz, " underlines,");
    scripz_pop_scope(sz);
    scripz_push_scope(sz);
    scripz_set_strike(sz, scripz_true);
    scripz_write(sz, " and strikethroughs.\n");
    scripz_pop_scope(sz);
    scripz_pop_scope(sz);
    scripz_write(sz, "\n");

    scripz_push_scope(sz);
    scripz_write(sz, "You can set weight: ");
    scripz_push_scope(sz);
    const char * const weights[7] = { " thin,", " extra-light,", " light,", " regular,", " medium,", " semi-bold,", " bold," };
    for (int i = 0; i < 7; i++)
    {
        scripz_set_weight(sz, (scripz_u32)(100 * (i + 1)));
        scripz_write(sz, weights[i]);
    }
    scripz_pop_scope(sz);
    scripz_write(sz, " and");
    scripz_push_scope(sz);
    scripz_set_italic(sz, scripz_true);
    scripz_write(sz, " italicize.");
    scripz_pop_scope(sz);
    scripz_pop_scope(sz);
    text_end(sz);
}

static void text_styling(const float width, const float height)
{
    (void)height;
    draw_text_block(text_styling_text, width);
}

static scripz_text * text_bidi_text;

static void text_bidi_init(void)
{
    if (text_bidi_text != KVG_NULL) return;
    text_bidi_text = text_new();
    scripz_api * const sz = kvg_get_text_builder();
    scripz_begin(sz, text_bidi_text);
    scripz_set_family(sz, "IBM Plex Mono");
    scripz_set_size(sz, 36.0f * TEXT_SCALE);

    scripz_push_scope(sz);
    scripz_set_family(sz, "IBM Plex Mono; Noto Sans Arabic");
    scripz_write(sz, "يمكنك استخدام different languages بحرية.\n");
    scripz_pop_scope(sz);
    scripz_write(sz, "\n");

    scripz_push_scope(sz);
    scripz_set_family(sz, "IBM Plex Mono; Noto Sans Arabic");
    scripz_set_line_height(sz, 48.0f * TEXT_SCALE);
    scripz_write(sz, "Scripz implements the complete Unicode Bidirectional Algorithm:\n");
    scripz_write(sz, "Implicit Bidi: I have 3 apples و 5 برتقالات.\n");
    scripz_write(sz, "Override right-to-left: (STOP sign) -> (" SCRIPZ_RLO "STOP" SCRIPZ_PDF " sign)\n");
    scripz_write(sz, "Override left-to-right: (عربي end) -> (" SCRIPZ_LRO "عربي" SCRIPZ_PDF " end)\n");
    scripz_write(sz, "Isolates (first strong): (أحمد, John) -> (" SCRIPZ_FSI "أحمد" SCRIPZ_PDI ", " SCRIPZ_FSI "John" SCRIPZ_PDI ").\n");
    scripz_write(sz, "Isolates (right-to-left): (abc شمس . قمر xyz) -> (abc " SCRIPZ_RLI "شمس" SCRIPZ_PDI " . " SCRIPZ_RLI "قمر" SCRIPZ_PDI " xyz)\n");
    scripz_write(sz, "Isolates (left-to-right): ("
        SCRIPZ_RLI "شمس abc . xyz قمر" SCRIPZ_PDI
        ") -> ("
        SCRIPZ_RLI "شمس " SCRIPZ_LRI "abc" SCRIPZ_PDI " . " SCRIPZ_LRI "xyz" SCRIPZ_PDI " قمر" SCRIPZ_PDI
        ")\n");
    scripz_pop_scope(sz);
    text_end(sz);
}

static void text_bidi(const float width, const float height)
{
    (void)height;
    draw_text_block(text_bidi_text, width);
}

/************** blit: a tiled image and a title ****************/

static scripz_text * terrain_text;

static void blit_init(void)
{
    if (terrain_text != KVG_NULL) return;
    kvg_u32 w, h;
    if (!regression_load_image("tests/assets/images/terrain.png", &terrain_id, &w, &h)) fail("loading terrain.png failed");
    terrain_text = text_new();
    scripz_api * const sz = kvg_get_text_builder();
    scripz_begin(sz, terrain_text);
    scripz_set_family(sz, "Ithaca");
    scripz_set_size(sz, 160.0f);
    scripz_write(sz, "TERRAIN");
    text_end(sz);
    if (scripz_text_flow(terrain_text, 0.0f) != scripz_ok) fail("scripz_text_flow failed");
}

static const kvg_bounds_u16 * tile(const kvg_u16 x, const kvg_u16 y)
{
    static kvg_bounds_u16 tiles[4];
    static int next;
    kvg_bounds_u16 * const t = &tiles[next++ & 3];
    *t = (kvg_bounds_u16){ { x, y }, { (kvg_u16)(x + 16u), (kvg_u16)(y + 16u) } };
    return t;
}

static void blit(const float width, const float height)
{
    const float size = 16.0f;
    const kvg_u32 rows = (kvg_u32)(height / size) + 1u;
    const kvg_u32 cols = (kvg_u32)(width / size) + 1u;
    const kvg_transform offset = KVG_TRANSLATE(-size * 0.5f, -size * 0.5f);
    const kvg_u16 bushes[3][2] = { { 16, 16 }, { 0, 16 }, { 16, 0 } };

    kvg_push_scope();
    kvg_begin_path();
    kvg_set_fill_image(&(kvg_image){
        .image_id = terrain_id, .extend_x = kvg_extend_repeat, .extend_y = kvg_extend_repeat, .rect = tile(32, 16),
    });
    kvg_move_to(width * 0.5f, height * 0.5f);
    kvg_draw_rectangle(width, height);
    kvg_end_path();

    for (kvg_u32 row = 0; row < rows; row++)
    {
        for (kvg_u32 col = 0; col < cols; col++)
        {
            const kvg_u32 key[2] = { row, col };
            const kvg_u32 which = hwds_jenkins32(key, sizeof(key)) % 5u;
            if (which > 2u) continue;
            kvg_begin_path();
            kvg_translate((float)col * size + size * 0.5f, (float)row * size + size * 0.5f);
            kvg_set_fill_image(&(kvg_image){ .transform = &offset, .image_id = terrain_id, .rect = tile(bushes[which][0], bushes[which][1]) });
            kvg_move_to(0.0f, 0.0f);
            kvg_draw_rectangle(size, size);
            kvg_end_path();
        }
    }

    kvg_push_scope();
    kvg_translate(width * 0.5f, height * 0.5f);
    kvg_set_stroke(&(kvg_stroke){ .width = 8.0f });
    kvg_set_fill_color(get_theme()->theme0[1]);
    kvg_set_stroke_color(get_theme()->theme1[4]);
    kvg_draw_text(terrain_text, 0.0f, 0.0f, kvg_anchor_center, scripz_align_center);
    kvg_pop_scope();
    kvg_pop_scope();
}

/************** winds (scriblz's slugs) ****************/

static kvg_u64 heart_wind;

static void wind_init(void)
{
    static int ready;
    if (ready) return;
    windz_api * sapi = KVG_NULL;
    if (windz_api_init_alloc(&sapi, KVG_NULL, &mems_system_allocator) != windz_ok) fail("windz_api_init failed");
    windz_begin(sapi, kvg_get_wind_bundle());
    windz_begin_shape(sapi);
    windz_move_to(sapi, 0.0f, 290.0f);
    windz_cubic_to(sapi, -20.0f, 270.0f, -250.0f, 70.0f, -250.0f, -130.0f);
    windz_cubic_to(sapi, -250.0f, -260.0f, -120.0f, -290.0f, -40.0f, -210.0f);
    windz_cubic_to(sapi, -20.0f, -190.0f, -10.0f, -170.0f, 0.0f, -160.0f);
    windz_cubic_to(sapi, 10.0f, -170.0f, 20.0f, -190.0f, 40.0f, -210.0f);
    windz_cubic_to(sapi, 120.0f, -290.0f, 250.0f, -260.0f, 250.0f, -130.0f);
    windz_cubic_to(sapi, 250.0f, 70.0f, 20.0f, 270.0f, 0.0f, 290.0f);
    windz_close(sapi);
    windz_end_shape(sapi, &heart_wind);
    if (windz_end(sapi) != windz_ok) fail("windz_end failed");
    windz_api_deinit_alloc(sapi, &mems_system_allocator);
    ready = 1;
}

static void rainbow_fill(const float width, const float height)
{
    kvg_set_fill_linear_gradient(&(kvg_linear_gradient){
        .extend = kvg_extend_reflect,
        .line = { { 0.0f, 0.0f }, { width, height } },
        .stops = RAINBOW(1.0f, kvg_color_shsla(360.0f, 1.0f, 0.5f, 1.0f)),
    });
}

static void wind(const float width, const float height)
{
    const kvg_transform scale = KVG_SCALE_UNIFORM(0.6f);
    kvg_push_scope();
    kvg_translate(width * 0.5f, height * 0.5f);
    rainbow_fill(width, height);
    kvg_draw_wind(&(kvg_wind){ .transform = &scale, .id = heart_wind });
    kvg_pop_scope();
}

static void wind_clip(const float width, const float height)
{
    const kvg_transform scale = KVG_SCALE_UNIFORM(0.6f);
    kvg_push_scope();
    kvg_translate(width * 0.5f, height * 0.5f);
    kvg_clip_wind(&(kvg_wind){ .transform = &scale, .id = heart_wind });
    kvg_begin_path();
    rainbow_fill(width, height);
    kvg_move_to(0.0f, 0.0f);
    kvg_draw_rectangle(width, height);
    kvg_end_path();
    kvg_pop_clip();
    kvg_pop_scope();
}

/************** variable fonts: weights, widths and other axes ****************/

static scripz_text * text_variable_text;

static void text_variable_init(void)
{
    if (text_variable_text != KVG_NULL) return;
    text_variable_text = text_new();
    scripz_api * const sz = kvg_get_text_builder();
    scripz_begin(sz, text_variable_text);
    scripz_set_size(sz, 22.0f);

    // TrueType (gvar): wght from the weight, wdth set
    scripz_set_family(sz, "Open Sans");
    for (kvg_u32 weight = 300; weight <= 800; weight += 100)
    {
        scripz_push_scope(sz);
        scripz_set_weight(sz, weight);
        scripz_write(sz, "Wght ");
        scripz_pop_scope(sz);
    }
    scripz_write(sz, "\n");
    for (int width = 75; width <= 100; width += 5)
    {
        scripz_push_scope(sz);
        scripz_set_weight(sz, 600);
        scripz_set_variation(sz, SCRIPZ_TAG('w', 'd', 't', 'h'), (float)width);
        scripz_write(sz, "Wdth ");
        scripz_pop_scope(sz);
    }
    scripz_write(sz, "\nÅccénts ﬁt: ÄÖÜ àéîõü\n");

    // CFF2 (blend): wght and the prototype's contrast axis
    scripz_set_family(sz, "Adobe Variable Font Prototype");
    for (kvg_u32 weight = 200; weight <= 900; weight += 140)
    {
        scripz_push_scope(sz);
        scripz_set_weight(sz, weight);
        scripz_write(sz, "Wght ");
        scripz_pop_scope(sz);
    }
    scripz_write(sz, "\n");
    for (int contrast = 0; contrast <= 100; contrast += 25)
    {
        scripz_push_scope(sz);
        scripz_set_weight(sz, 700);
        scripz_set_variation(sz, SCRIPZ_TAG('C', 'N', 'T', 'R'), (float)contrast);
        scripz_write(sz, "Cntr ");
        scripz_pop_scope(sz);
    }
    scripz_write(sz, "\n");
    text_end(sz);
}

// upright from masks, then turned a little from winds
static void text_variable(const float width, const float height)
{
    draw_text_block(text_variable_text, width);
    kvg_push_scope();
    kvg_translate(width * 0.5f, height * 0.5f);
    kvg_rotate(-0.08f);
    kvg_translate(-width * 0.5f, 0.0f);
    draw_text_block(text_variable_text, width);
    kvg_pop_scope();
}

/************** the worm: text flowed around circles ****************/

#define WORM_N 10

static scripz_text * worm_text;
static kvg_u32 worm_style;
static kvg_transform worm_gradient_at;

static void worm_init(void)
{
    if (worm_text != KVG_NULL) return;
    worm_gradient_at = (kvg_transform)KVG_IDENTITY;
    kvg_create_text_style(&(kvg_text_style){
        .text = {
            .fill = {
                .kind = kvg_paint_radial_gradient,
                .data.radial_gradient = {
                    .transform = &worm_gradient_at,
                    .extend = kvg_extend_pad,
                    .start_radius = 100.0f,
                    .end_radius = 300.0f,
                    .stops = RAINBOW(1.0f, get_theme()->text),
                },
            },
        },
    }, &worm_style);

    worm_text = text_new();
    scripz_api * const sz = kvg_get_text_builder();
    scripz_begin(sz, worm_text);
    scripz_set_family(sz, "IBM Plex Mono; Noto Sans Arabic; Noto Sans CJK TC");
    scripz_set_size(sz, 32.0f * TEXT_SCALE);
    for (int i = 0; i < 18; i++)
    {
        scripz_set_tag(sz, worm_style);
        scripz_write(sz, SCRIPZ_FSI "تسبح الدودة عبر النص بلا مبالاة، فيتصدّع النص في مسارها." SCRIPZ_PDI);
        scripz_write(sz, " The worm swims through the text, without a care. The text breaks in its path.\n");
        scripz_write(sz, "那條蟲在文本中游弋，無憂無慮。文本在它的行進途中斷裂開來。");
        scripz_write(sz, SCRIPZ_FSI "تسبح الدودة عبر النص بلا مبالاة، فيتصدّع النص في مسارها." SCRIPZ_PDI "\n");
        scripz_write(sz, "The worm swims through the text, without a care. The text breaks in its path. ");
        scripz_write(sz, "那條蟲在文本中游弋，無憂無慮。文本在它的行進途中斷裂開來。\n");
    }
    text_end(sz);
}

// scriblz's regression frame: the worm's head at 161 degrees
static void worm(const float width, const float height)
{
    const float scale = TEXT_SCALE;
    const float cy = height * 0.5f;
    const float offset = 1100.0f * scale;
    const float angle = 161.0f * PI / 180.0f;
    const float r = 300.0f * scale + (0.5f - sinf(angle * 4.0f)) * 100.0f * scale;

    kvg_point joints[WORM_N];
    float radius[WORM_N];
    kvg_color colors[WORM_N];
    scripz_rect rects[WORM_N];
    for (int i = 0; i < WORM_N; i++)
    {
        joints[i] = (kvg_point){ 0.0f, 0.0f };
        radius[i] = (30.0f - 10.0f * ((float)i / (float)WORM_N)) * scale;
        colors[i] = kvg_color_shsla(360.0f * ((float)i * ((float)i / (float)WORM_N)), 1.0f, 0.5f, 1.0f);
    }
    joints[0] = (kvg_point){ r * cosf(angle), r * sinf(angle) };
    for (int i = 1; i < WORM_N; i++)
    {
        const kvg_point dir = kvg_point_normalize(kvg_point_sub(joints[i], joints[i - 1]));
        joints[i] = kvg_point_add(joints[i - 1], kvg_point_mul_scalar(dir, 20.0f * scale));
    }
    for (int i = 0; i < WORM_N; i++)
    {
        rects[i] = (scripz_rect){
            .x0 = joints[i].x - radius[i] + offset, .y0 = joints[i].y - radius[i] + cy,
            .x1 = joints[i].x + radius[i] + offset, .y1 = joints[i].y + radius[i] + cy,
        };
    }

    if (scripz_text_flow2(worm_text, 0.0f, &(scripz_flow_options){ .rects_len = WORM_N, .rects = rects }) != scripz_ok) fail("scripz_text_flow2 failed");
    float text_w, text_h;
    scripz_text_measure(worm_text, &text_w, &text_h);
    const float offset2 = fmaxf((width - text_w) / 2.0f, 0.0f);

    worm_gradient_at = (kvg_transform)KVG_TRANSLATE(joints[0].x + offset, joints[0].y + cy);
    kvg_text_style style;
    memset(&style, 0, sizeof(style));
    style.text.fill = (kvg_paint){
        .kind = kvg_paint_radial_gradient,
        .data.radial_gradient = {
            .transform = &worm_gradient_at,
            .extend = kvg_extend_pad,
            .start_radius = 100.0f,
            .end_radius = 300.0f,
            .stops = RAINBOW(1.0f, get_theme()->text),
        },
    };
    kvg_set_text_style(worm_style, &style);

    kvg_push_scope();
    kvg_translate(offset2, 0.0f);
    kvg_set_fill_color(get_theme()->text);
    kvg_draw_text(worm_text, 0.0f, 0.0f, kvg_anchor_top_left, scripz_align_right);
    kvg_pop_scope();

    kvg_push_scope();
    kvg_translate(offset + offset2, cy);
    kvg_set_fill(kvg_fill_none);
    kvg_set_stroke(&(kvg_stroke){ .width = 4.0f });
    for (int i = 0; i < WORM_N; i++)
    {
        kvg_begin_path();
        kvg_set_stroke_color(colors[i]);
        kvg_move_to(joints[i].x, joints[i].y);
        kvg_draw_circle(radius[i]);
        kvg_end_path();
    }
    kvg_pop_scope();
}

// freeform gradients: points, a straight guide and a closed curved one,
// Shepard's (with a spread) beside smooth's
static void gradients_freeform(const float width, const float height)
{
    const float w = width * 0.5f;
    const kvg_freeform_point points[] = {
        { { w * 0.2f, height * 0.2f }, kvg_color_srgba(0.95f, 0.2f, 0.2f, 1.0f), 0.0f },
        { { w * 0.8f, height * 0.3f }, kvg_color_srgba(0.2f, 0.8f, 0.3f, 1.0f), w * 0.05f },
        { { w * 0.5f, height * 0.8f }, kvg_color_srgba(0.2f, 0.3f, 0.95f, 1.0f), 0.0f },
    };
    // (a straight guide and a curved one closed back to its start, their
    // colors along them)
    kvg_guide straight, curved;
    kvg_begin_guide_path();
    kvg_move_to(w * 0.1f, height * 0.9f);
    kvg_line_to(w * 0.3f, height * 0.6f);
    kvg_end_guide_path(&straight);
    kvg_begin_guide_path();
    kvg_move_to(w * 0.55f, height * 0.45f);
    kvg_cubic_to(w * 0.75f, height * 0.35f, w * 0.95f, height * 0.5f, w * 0.85f, height * 0.7f);
    kvg_cubic_to(w * 0.6f, height * 0.95f, w * 0.4f, height * 0.6f, w * 0.55f, height * 0.45f);
    kvg_close();
    kvg_end_guide_path(&curved);
    const kvg_freeform_stop straight_colors[] = {
        { 0.0f, kvg_color_srgba(1.0f, 0.9f, 0.2f, 1.0f) }, { 1.0f, kvg_color_srgba(1.0f, 1.0f, 1.0f, 1.0f) },
    };
    const kvg_freeform_stop curved_colors[] = {
        { 0.0f, kvg_color_srgba(0.1f, 0.9f, 0.9f, 1.0f) }, { 0.5f, kvg_color_srgba(1.0f, 0.55f, 0.0f, 1.0f) }, { 1.0f, kvg_color_srgba(0.1f, 0.9f, 0.9f, 1.0f) },
    };
    const kvg_freeform_path paths[] = {
        { .guide = straight, .colors = straight_colors, .colors_n = 2 },
        { .guide = curved, .colors = curved_colors, .colors_n = 3 },
    };
    for (int i = 0; i < 2; i++)
    {
        const kvg_transform at = KVG_TRANSLATE(w * (float)i, 0.0f);
        kvg_begin_path();
        kvg_set_fill_freeform_gradient(&(kvg_freeform_gradient){
            .transform = &at,
            .mode = i == 0 ? kvg_freeform_shepard : kvg_freeform_smooth,
            .interpolation = kvg_interpolation_oklab,
            .points = points, .points_n = 3, .paths = paths, .paths_n = 2,
        });
        kvg_move_to(w * (float)i, 0.0f);
        kvg_line_to(w * (float)(i + 1), 0.0f);
        kvg_line_to(w * (float)(i + 1), height);
        kvg_line_to(w * (float)i, height);
        kvg_close();
        kvg_end_path();
    }
}

/************** the list ****************/

const regression_scene regression_scenes[] = {
    { "paths_heart", KVG_NULL, paths_heart },
    { "paths_hearts", KVG_NULL, paths_hearts },
    { "paths_hearts_cached", KVG_NULL, paths_hearts_cached },
    { "paths_star", KVG_NULL, paths_star },
    { "paths_star_even_odd", KVG_NULL, paths_star_even_odd },
    { "paths_star_stroke", KVG_NULL, paths_star_stroke },
    { "paths_star_dash", KVG_NULL, paths_star_dash },

    { "colors_sdr", KVG_NULL, colors_sdr },
    { "colors_hdr", KVG_NULL, colors_hdr },
    { "colors_sdr_whites", KVG_NULL, colors_sdr_whites },
    { "colors_hdr_whites", KVG_NULL, colors_hdr_whites },

    { "images", whale_init, images },
    { "layers", whale_init, layers },
    { "clips", whale_init, clips },
    { "blit", blit_init, blit },
    { "text_all_masks", text_all_init, text_all_masks },
    { "text_all_winds", text_all_init, text_all_winds },
    { "text_styling", text_styling_init, text_styling },
    { "text_bidi", text_bidi_init, text_bidi },
    { "text_variable", text_variable_init, text_variable },

    { "blurs_rectangle", KVG_NULL, blurs_rectangle },
    { "blurs_rectangle_hdr", KVG_NULL, blurs_rectangle_hdr },
    { "blurs_circle", KVG_NULL, blurs_circle },
    { "blurs_circle_hdr", KVG_NULL, blurs_circle_hdr },

    { "gradients_linear", KVG_NULL, gradients_linear },
    { "gradients_linear_hdr", KVG_NULL, gradients_linear_hdr },
    { "gradients_radial", KVG_NULL, gradients_radial },
    { "gradients_radial_hdr", KVG_NULL, gradients_radial_hdr },
    { "gradients_sweep", KVG_NULL, gradients_sweep },
    { "gradients_freeform", KVG_NULL, gradients_freeform },
    { "gradients_sweep_hdr", KVG_NULL, gradients_sweep_hdr },

    { "wind", wind_init, wind },
    { "wind_clip", wind_init, wind_clip },

    { "worm", worm_init, worm },
};

const int regression_scenes_n = (int)(sizeof(regression_scenes) / sizeof(regression_scenes[0]));
