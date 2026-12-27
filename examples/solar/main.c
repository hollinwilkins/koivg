// solar: the solar system, drawn by koivg: the Sun, its glow, and its
// planets on their orbits, seen from a little above its plane, turning (the
// inner faster; the distances and sizes not to scale). The planets lit from
// the Sun, Jupiter's bands and spot, Earth's land and Moon, Saturn's rings
// around it (their back behind it, their front before), the asteroid belt,
// the stars and a band of the Milky Way behind. In a window on any of
// koivg's backends (examples/present), or a page (the wasm presets).
//
//     solar [--backend metal|webgpu|vulkan|gl|cpu] [--size WxH]
//           [--shot file.png [--frames N]]
//
// --shot: N frames (300), a 60th of a second each, then the frame as a PNG
// and the frames' mean time, and out.

#define KOIVG_IMPLEMENTATION
#define MEMS_IMPLEMENTATION
#define HWDS_IMPLEMENTATION
#define HWRP_IMPLEMENTATION
#define WINDZ_IMPLEMENTATION
#define SCRIPZ_IMPLEMENTATION
#define KB_TEXT_SHAPE_IMPLEMENTATION
#define HWOTF_IMPLEMENTATION

#include "koivg.h"
#include "kvg_present.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#ifdef __EMSCRIPTEN__
#   include <GLFW/emscripten_glfw3.h>
#   include <emscripten/emscripten.h>
#else
#   include <png.h>
#endif

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef SOLAR_FONT
#   define SOLAR_FONT "tests/assets/fonts/open-sans/OpenSans[wdth,wght].ttf"
#endif
#define SOLAR_FAMILY "Open Sans"

#define PI 3.14159265f
// the orbits' plane, seen from above it: a circle's height over its width
#define TILT 0.36f
#define STARS 420
#define ASTEROIDS 650

typedef enum look
{
    look_plain,
    look_earth,
    look_mars,
    look_jupiter,
    look_saturn,
    look_uranus,
    look_neptune,
} look;

typedef struct planet
{
    const char * name;
    // its orbit (the outermost's 1), its radius (u: the view's unit), a year
    // (the Earth's 1)
    float orbit, radius, year;
    float rgb[3];
    look look;
} planet;

#define PLANETS 8
static const planet planets[PLANETS] = {
    { "Mercury", 0.16f, 0.5f, 0.24f, { 0.66f, 0.63f, 0.6f }, look_plain },
    { "Venus", 0.2f, 0.85f, 0.62f, { 0.93f, 0.81f, 0.58f }, look_plain },
    { "Earth", 0.26f, 0.9f, 1.0f, { 0.2f, 0.42f, 0.86f }, look_earth },
    { "Mars", 0.32f, 0.7f, 1.88f, { 0.82f, 0.42f, 0.26f }, look_mars },
    { "Jupiter", 0.5f, 2.6f, 11.9f, { 0.85f, 0.75f, 0.62f }, look_jupiter },
    { "Saturn", 0.65f, 2.2f, 29.5f, { 0.9f, 0.82f, 0.6f }, look_saturn },
    { "Uranus", 0.8f, 1.5f, 84.0f, { 0.6f, 0.86f, 0.9f }, look_uranus },
    { "Neptune", 0.94f, 1.45f, 165.0f, { 0.28f, 0.45f, 0.95f }, look_neptune },
};

typedef struct star
{
    float x, y, r, bright, twinkle, phase;
} star;

typedef struct asteroid
{
    float orbit, angle, r, shade;
} asteroid;

static star stars[STARS];
static asteroid asteroids[ASTEROIDS];
static float phases[PLANETS];

// (a seeded generator: the same sky every run)
static uint32_t seed = 0x51a7e5u;

static float next_random(void)
{
    seed += 0x6d2b79f5u;
    uint32_t t = (seed ^ (seed >> 15)) * (1u | seed);
    t = (t + (t ^ (t >> 7)) * (61u | t)) ^ t;
    return (float)((double)(t ^ (t >> 14)) / 4294967296.0);
}

static void make_sky(void)
{
    for (int i = 0; i < STARS; i++)
    {
        const float b = next_random();
        stars[i] = (star){
            .x = next_random(), .y = next_random(), .r = 0.35f + 0.9f * b * b * b,
            .bright = 0.25f + 0.75f * next_random(), .twinkle = 0.5f + 2.0f * next_random(), .phase = 2.0f * PI * next_random(),
        };
    }
    for (int i = 0; i < ASTEROIDS; i++)
    {
        // (more at the belt's middle)
        const float spread = (next_random() + next_random() + next_random()) / 3.0f;
        asteroids[i] = (asteroid){
            .orbit = 0.37f + 0.09f * spread, .angle = 2.0f * PI * next_random(),
            .r = 0.35f + 0.6f * next_random(), .shade = 0.45f + 0.4f * next_random(),
        };
    }
    for (int i = 0; i < PLANETS; i++) phases[i] = 2.0f * PI * next_random();
}

// a color as designed (sRGB), as koivg takes it (linear)
static float linear(const float c)
{
    return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}

static kvg_color rgba(const float r, const float g, const float b, const float a)
{
    return (kvg_color){ .c = { linear(r), linear(g), linear(b), a } };
}

static void ellipse_commands(const float x, const float y, const float rx, const float ry)
{
    const float kx = 0.5522847f * rx, ky = 0.5522847f * ry;
    kvg_move_to(x + rx, y);
    kvg_cubic_to(x + rx, y + ky, x + kx, y + ry, x, y + ry);
    kvg_cubic_to(x - kx, y + ry, x - rx, y + ky, x - rx, y);
    kvg_cubic_to(x - rx, y - ky, x - kx, y - ry, x, y - ry);
    kvg_cubic_to(x + kx, y - ry, x + rx, y - ky, x + rx, y);
    kvg_close();
}

static void ellipse(const float x, const float y, const float rx, const float ry)
{
    kvg_begin_path();
    ellipse_commands(x, y, rx, ry);
    kvg_end_path();
}

static void fill_color(const kvg_color c)
{
    kvg_set_stroke(&(kvg_stroke){ .width = 0.0f });
    kvg_set_fill(kvg_fill_non_zero);
    kvg_set_fill_color(c);
}

static void fill_radial(const float x0, const float y0, const float r0, const float x1, const float y1, const float r1,
    kvg_color_stop * const stops, const kvg_size n)
{
    kvg_set_stroke(&(kvg_stroke){ .width = 0.0f });
    kvg_set_fill(kvg_fill_non_zero);
    kvg_set_fill_radial_gradient(&(kvg_radial_gradient){
        .stops = { .len = n, .stops = stops },
        .start_center = { x0, y0 }, .start_radius = r0,
        .end_center = { x1, y1 }, .end_radius = r1,
    });
}

// the view: the Sun at (cx, cy), the outermost orbit r wide, u a planet's
// unit, ratio pixels a point, t seconds in
typedef struct view
{
    float cx, cy, r, u, ratio, t;
} view;

static void place(const view * const v, const float orbit, const float angle, float * const x, float * const y)
{
    *x = v->cx + orbit * v->r * cosf(angle);
    *y = v->cy + orbit * v->r * TILT * sinf(angle);
}

static float angle_of(const view * const v, const int i)
{
    // (an Earth year in 12 seconds; the outer planets' years shortened)
    return phases[i] + 2.0f * PI * v->t / (12.0f * powf(planets[i].year, 0.6f));
}

// the orbit, its back half (behind the Sun) or its front
static void orbit_line(const view * const v, const float orbit, const int front, const kvg_color color)
{
    kvg_set_stroke(&(kvg_stroke){ .width = 1.0f * v->ratio, .join = kvg_join_round });
    kvg_set_stroke_color(color);
    kvg_set_fill(kvg_fill_none);
    kvg_begin_path();
    for (int s = 0; s <= 96; s++)
    {
        const float a = (front ? 0.0f : PI) + PI * (float)s / 96.0f;
        float x, y;
        place(v, orbit, a, &x, &y);
        if (s == 0) kvg_move_to(x, y);
        else kvg_line_to(x, y);
    }
    kvg_end_path();
}

static void draw_sky(const view * const v, const float width, const float height)
{
    kvg_color_stop night[2] = { { 0.0f, rgba(0.035f, 0.04f, 0.085f, 1.0f) }, { 1.0f, rgba(0.005f, 0.006f, 0.016f, 1.0f) } };
    fill_radial(v->cx, v->cy, 0.0f, v->cx, v->cy, 0.8f * fmaxf(width, height), night, 2);
    kvg_draw_rect(0.0f, 0.0f, width, height);

    // the Milky Way: a faint band across, brighter at its middle
    kvg_push_scope();
    kvg_translate(0.5f * width, 0.5f * height);
    kvg_rotate(-0.42f);
    kvg_scale(1.0f, 0.16f);
    kvg_color_stop band[4] = {
        { 0.0f, rgba(0.42f, 0.4f, 0.62f, 0.16f) },
        { 0.35f, rgba(0.3f, 0.3f, 0.52f, 0.1f) },
        { 0.7f, rgba(0.2f, 0.22f, 0.4f, 0.04f) },
        { 1.0f, rgba(0.2f, 0.22f, 0.4f, 0.0f) },
    };
    const float reach = 0.75f * hypotf(width, height);
    fill_radial(0.1f * reach, 0.0f, 0.0f, 0.0f, 0.0f, reach, band, 4);
    ellipse(0.0f, 0.0f, reach, reach);
    kvg_pop_scope();

    for (int i = 0; i < STARS; i++)
    {
        const star * const s = &stars[i];
        const float a = s->bright * (0.75f + 0.25f * sinf(s->phase + v->t * s->twinkle));
        fill_color(rgba(0.85f + 0.15f * s->phase / (2.0f * PI), 0.9f, 1.0f, a));
        ellipse(s->x * width, s->y * height, s->r * v->ratio, s->r * v->ratio);
    }
}

// the belt's asteroids behind the Sun, or before it
static void draw_belt(const view * const v, const int front)
{
    for (int i = 0; i < ASTEROIDS; i++)
    {
        const asteroid * const a = &asteroids[i];
        // (Kepler's: the further, the slower)
        const float angle = a->angle + 2.0f * PI * v->t / (12.0f * powf(a->orbit / 0.26f, 0.9f));
        if ((sinf(angle) >= 0.0f) != front) continue;
        float x, y;
        place(v, a->orbit, angle, &x, &y);
        const float r = a->r * v->ratio * (1.0f + 0.15f * sinf(angle));
        fill_color(rgba(0.7f * a->shade + 0.15f, 0.62f * a->shade + 0.12f, 0.52f * a->shade + 0.1f, 0.85f));
        ellipse(x, y, r, r);
    }
}

static void draw_sun(const view * const v)
{
    const float r = 4.2f * v->u;
    kvg_color_stop glow[5] = {
        { 0.0f, rgba(1.0f, 0.93f, 0.7f, 0.9f) },
        { 0.18f, rgba(1.0f, 0.75f, 0.35f, 0.55f) },
        { 0.4f, rgba(1.0f, 0.6f, 0.25f, 0.12f) },
        { 0.7f, rgba(1.0f, 0.5f, 0.2f, 0.03f) },
        { 1.0f, rgba(0.9f, 0.3f, 0.1f, 0.0f) },
    };
    const float reach = 3.6f * r;
    fill_radial(v->cx, v->cy, 0.0f, v->cx, v->cy, reach, glow, 5);
    ellipse(v->cx, v->cy, reach, reach);

    // the corona's streamers: a sweep's light around, faint
    kvg_color_stop rays[9];
    for (int i = 0; i < 9; i++) rays[i] = (kvg_color_stop){ (float)i / 8.0f, rgba(1.0f, 0.8f, 0.45f, i % 2 ? 0.0f : 0.22f) };
    kvg_set_stroke(&(kvg_stroke){ .width = 0.0f });
    kvg_set_fill(kvg_fill_non_zero);
    kvg_set_fill_sweep_gradient(&(kvg_sweep_gradient){
        .extend = kvg_extend_repeat, .stops = { .len = 9, .stops = rays },
        .center = { v->cx, v->cy }, .start_angle = 0.05f * v->t, .end_angle = 0.05f * v->t + PI / 3.0f,
    });
    kvg_push_layer();
    ellipse(v->cx, v->cy, 2.2f * r, 2.2f * r);
    // (faded out from the disc: the layer kept where a radial's opaque)
    kvg_push_layer();
    kvg_set_layer_blend(kvg_mix_normal, kvg_compose_dst_in);
    kvg_color_stop fade[3] = { { 0.0f, rgba(0, 0, 0, 1) }, { 0.45f, rgba(0, 0, 0, 1) }, { 1.0f, rgba(0, 0, 0, 0) } };
    fill_radial(v->cx, v->cy, 0.0f, v->cx, v->cy, 2.2f * r, fade, 3);
    ellipse(v->cx, v->cy, 2.2f * r, 2.2f * r);
    kvg_pop_layer();
    kvg_pop_layer();

    // its disc, darker at its limb
    kvg_color_stop disc[4] = {
        { 0.0f, rgba(1.0f, 0.99f, 0.9f, 1.0f) },
        { 0.55f, rgba(1.0f, 0.88f, 0.5f, 1.0f) },
        { 0.88f, rgba(1.0f, 0.68f, 0.24f, 1.0f) },
        { 1.0f, rgba(0.95f, 0.5f, 0.15f, 1.0f) },
    };
    fill_radial(v->cx, v->cy, 0.0f, v->cx, v->cy, r, disc, 4);
    ellipse(v->cx, v->cy, r, r);
}

// Saturn's rings around (x, y), the planet r; their back half, or front
static void draw_rings(const float x, const float y, const float r, const int front)
{
    kvg_push_scope();
    kvg_translate(x, y);
    kvg_rotate(-0.32f);
    kvg_scale(1.0f, 0.3f);
    const float inner = 1.25f * r, outer = 2.35f * r;
    if (front)
    {
        // (the front: the half below the planet's middle)
        kvg_begin_clip();
        kvg_move_to(-outer - 2.0f, 0.0f);
        kvg_line_to(outer + 2.0f, 0.0f);
        kvg_line_to(outer + 2.0f, outer + 2.0f);
        kvg_line_to(-outer - 2.0f, outer + 2.0f);
        kvg_close();
        kvg_end_clip();
    }
    kvg_color_stop bands[9] = {
        { 0.0f, rgba(0.7f, 0.65f, 0.55f, 0.0f) },
        { inner / outer, rgba(0.6f, 0.55f, 0.48f, 0.3f) },
        { 0.62f, rgba(0.86f, 0.79f, 0.63f, 0.85f) },
        { 0.77f, rgba(0.93f, 0.86f, 0.68f, 0.95f) },
        { 0.79f, rgba(0.15f, 0.14f, 0.12f, 0.15f) },
        { 0.82f, rgba(0.15f, 0.14f, 0.12f, 0.15f) },
        { 0.84f, rgba(0.82f, 0.76f, 0.62f, 0.8f) },
        { 0.97f, rgba(0.74f, 0.69f, 0.58f, 0.65f) },
        { 1.0f, rgba(0.7f, 0.65f, 0.55f, 0.0f) },
    };
    fill_radial(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, outer, bands, 9);
    kvg_set_fill(kvg_fill_even_odd);
    kvg_begin_path();
    ellipse_commands(0.0f, 0.0f, outer, outer);
    ellipse_commands(0.0f, 0.0f, inner, inner);
    kvg_end_path();
    if (front) kvg_pop_clip();
    kvg_pop_scope();
}

// what's on a planet: its bands, its land, its caps (clipped to it)
static void draw_surface(const view * const v, const planet * const p, const float x, const float y, const float r)
{
    const float t = v->t;
    switch (p->look)
    {
    case look_earth:
    {
        // land drifting east, around, and the poles' ice
        static const float land[4][4] = { { -0.1f, -0.25f, 0.42f, 0.3f }, { 0.25f, 0.2f, 0.3f, 0.42f }, { 0.75f, -0.1f, 0.35f, 0.25f }, { 1.3f, 0.3f, 0.22f, 0.3f } };
        fill_color(rgba(0.3f, 0.6f, 0.3f, 0.95f));
        for (int i = 0; i < 4; i++)
        {
            const float lx = fmodf(land[i][0] + 0.06f * t + 10.0f, 2.0f) - 0.8f;
            ellipse(x + lx * r * 1.4f, y + land[i][1] * r, land[i][2] * r, land[i][3] * r);
        }
        fill_color(rgba(0.95f, 0.97f, 1.0f, 0.9f));
        ellipse(x, y - r, 0.6f * r, 0.18f * r);
        ellipse(x, y + r, 0.5f * r, 0.15f * r);
        // clouds
        fill_color(rgba(1.0f, 1.0f, 1.0f, 0.35f));
        for (int i = 0; i < 3; i++)
        {
            const float cx = fmodf(0.7f * i + 0.1f * t + 10.0f, 2.0f) - 1.0f;
            ellipse(x + cx * r * 1.3f, y + (0.4f * i - 0.45f) * r, 0.5f * r, 0.08f * r);
        }
        break;
    }
    case look_mars:
        fill_color(rgba(0.6f, 0.26f, 0.15f, 0.6f));
        ellipse(x - 0.2f * r, y + 0.15f * r, 0.45f * r, 0.2f * r);
        fill_color(rgba(1.0f, 0.97f, 0.95f, 0.9f));
        ellipse(x, y - r, 0.45f * r, 0.15f * r);
        break;
    case look_jupiter:
    {
        static const float bands[][3] = {
            { -0.75f, 0.12f, 0.0f }, { -0.5f, 0.1f, 1.0f }, { -0.28f, 0.14f, 0.0f }, { -0.02f, 0.1f, 1.0f },
            { 0.22f, 0.16f, 0.0f }, { 0.45f, 0.08f, 1.0f }, { 0.66f, 0.12f, 0.0f },
        };
        for (int i = 0; i < 7; i++)
        {
            fill_color(bands[i][2] > 0.5f ? rgba(0.96f, 0.9f, 0.8f, 0.55f) : rgba(0.62f, 0.44f, 0.3f, 0.6f));
            kvg_draw_rect(x - r, y + bands[i][0] * r, 2.0f * r, bands[i][1] * r);
        }
        // its great red spot, turning past
        const float sx = fmodf(0.05f * t + 0.3f, 2.0f) - 1.0f;
        fill_color(rgba(0.78f, 0.36f, 0.24f, 0.85f));
        ellipse(x + sx * 1.2f * r, y + 0.3f * r, 0.2f * r, 0.11f * r);
        break;
    }
    case look_saturn:
        for (int i = -3; i <= 3; i++)
        {
            fill_color(i % 2 ? rgba(0.75f, 0.64f, 0.44f, 0.35f) : rgba(1.0f, 0.95f, 0.78f, 0.3f));
            kvg_draw_rect(x - r, y + (0.24f * i - 0.08f) * r, 2.0f * r, 0.14f * r);
        }
        break;
    case look_uranus:
        fill_color(rgba(0.85f, 0.97f, 1.0f, 0.25f));
        ellipse(x, y - 0.55f * r, 0.7f * r, 0.4f * r);
        break;
    case look_neptune:
        fill_color(rgba(0.12f, 0.2f, 0.55f, 0.7f));
        ellipse(x + (fmodf(0.08f * t, 2.0f) - 1.0f) * r, y - 0.2f * r, 0.22f * r, 0.12f * r);
        fill_color(rgba(0.85f, 0.92f, 1.0f, 0.5f));
        ellipse(x + 0.2f * r, y - 0.42f * r, 0.18f * r, 0.04f * r);
        break;
    default:
        break;
    }
}

static void draw_planet(const view * const v, const planet * const p, const float x, const float y, const float r)
{
    // (the Sun's way, from it)
    float lx = v->cx - x, ly = v->cy - y;
    const float l = hypotf(lx, ly) + 1e-3f;
    lx /= l, ly /= l;

    if (p->look == look_saturn) draw_rings(x, y, r, 0);
    if (p->look == look_uranus)
    {
        // its faint rings, nearly upright
        kvg_set_stroke(&(kvg_stroke){ .width = 0.8f * v->ratio });
        kvg_set_stroke_color(rgba(0.7f, 0.9f, 0.95f, 0.35f));
        kvg_set_fill(kvg_fill_none);
        ellipse(x, y, 0.45f * r, 1.9f * r);
    }
    fill_color(rgba(p->rgb[0], p->rgb[1], p->rgb[2], 1.0f));
    ellipse(x, y, r, r);
    if (p->look != look_plain)
    {
        kvg_begin_clip();
        ellipse_commands(x, y, r, r);
        kvg_end_clip();
        draw_surface(v, p, x, y, r);
        kvg_pop_clip();
    }
    // lit from the Sun's side, night on the other
    kvg_color_stop shade[4] = {
        { 0.0f, rgba(1.0f, 1.0f, 0.95f, 0.3f) },
        { 0.35f, rgba(1.0f, 1.0f, 1.0f, 0.0f) },
        { 0.7f, rgba(0.0f, 0.0f, 0.02f, 0.6f) },
        { 1.0f, rgba(0.0f, 0.0f, 0.02f, 0.92f) },
    };
    fill_radial(x + 0.6f * r * lx, y + 0.6f * r * ly, 0.0f, x + 0.6f * r * lx, y + 0.6f * r * ly, 1.4f * r, shade, 4);
    ellipse(x, y, r, r);
    if (p->look == look_earth)
    {
        // its air, a blue rim
        kvg_set_stroke(&(kvg_stroke){ .width = 1.2f * v->ratio });
        kvg_set_stroke_color(rgba(0.5f, 0.75f, 1.0f, 0.45f));
        kvg_set_fill(kvg_fill_none);
        ellipse(x, y, r + 0.6f * v->ratio, r + 0.6f * v->ratio);
    }
    if (p->look == look_saturn) draw_rings(x, y, r, 1);
}

static void draw_moon(const view * const v, const float x, const float y, const float r)
{
    float lx = v->cx - x, ly = v->cy - y;
    const float l = hypotf(lx, ly) + 1e-3f;
    lx /= l, ly /= l;
    kvg_color_stop shade[3] = {
        { 0.0f, rgba(0.85f, 0.85f, 0.83f, 1.0f) },
        { 0.5f, rgba(0.55f, 0.55f, 0.55f, 1.0f) },
        { 1.0f, rgba(0.08f, 0.08f, 0.1f, 1.0f) },
    };
    fill_radial(x + 0.5f * r * lx, y + 0.5f * r * ly, 0.0f, x + 0.5f * r * lx, y + 0.5f * r * ly, 1.5f * r, shade, 3);
    ellipse(x, y, r, r);
}

typedef struct label
{
    scripz_text * text;
} label;

static label labels[PLANETS + 2];

// the labels set once: the planets' names, the title, its note
static void make_labels(const float ratio)
{
    scripz_api * const sz = kvg_get_text_builder();
    for (int i = 0; i < PLANETS + 2; i++)
    {
        if (scripz_text_init_alloc(&labels[i].text, 4096, &mems_system_allocator) != scripz_ok)
        {
            labels[i].text = NULL;
            continue;
        }
        const char * const s = i < PLANETS ? planets[i].name : i == PLANETS ? "The Solar System" : "distances and sizes not to scale";
        scripz_begin(sz, labels[i].text);
        scripz_set_family(sz, SOLAR_FAMILY);
        scripz_set_size(sz, (i < PLANETS ? 11.0f : i == PLANETS ? 22.0f : 11.0f) * ratio);
        scripz_write(sz, s);
        if (scripz_end(sz) != scripz_ok || scripz_text_flow(labels[i].text, 0.0f) != scripz_ok)
        {
            scripz_text_deinit_alloc(labels[i].text, &mems_system_allocator);
            labels[i].text = NULL;
        }
    }
}

static void draw_label(const int i, const float x, const float y, const kvg_anchor anchor, const kvg_color color)
{
    if (labels[i].text == NULL) return;
    fill_color(color);
    kvg_draw_text(labels[i].text, x, y, anchor, scripz_align_left);
}

typedef struct body
{
    int planet;
    float x, y, r;
} body;

static int by_depth(const void * const a, const void * const b)
{
    const float ya = ((const body *)a)->y, yb = ((const body *)b)->y;
    return ya < yb ? -1 : ya > yb;
}

// the system at t seconds, width by height pixels, ratio of them a point
static void draw_system(const float width, const float height, const float ratio, const float t)
{
    view v = { .cx = 0.5f * width, .cy = 0.53f * height, .ratio = ratio, .t = t };
    v.r = fminf(0.47f * width, 0.4f * height / TILT);
    v.u = v.r / 58.0f;

    draw_sky(&v, width, height);

    // the planets, nearer the lower: those behind the Sun first
    body bodies[PLANETS];
    for (int i = 0; i < PLANETS; i++)
    {
        const float a = angle_of(&v, i);
        bodies[i].planet = i;
        place(&v, planets[i].orbit, a, &bodies[i].x, &bodies[i].y);
        bodies[i].r = planets[i].radius * v.u * (1.0f + 0.08f * sinf(a));
    }
    qsort(bodies, PLANETS, sizeof(body), by_depth);
    const kvg_color line = rgba(0.55f, 0.65f, 0.9f, 0.2f);

    for (int front = 0; front < 2; front++)
    {
        for (int i = 0; i < PLANETS; i++) orbit_line(&v, planets[i].orbit, front, line);
        draw_belt(&v, front);
        for (int i = 0; i < PLANETS; i++)
        {
            const body * const b = &bodies[i];
            if ((b->y >= v.cy) != front) continue;
            const planet * const p = &planets[b->planet];
            float mx = 0.0f, my = 0.0f, mr = 0.0f;
            int moon_behind = 0;
            if (p->look == look_earth)
            {
                // the Moon around it, a month a 12th of its year
                const float ma = 2.0f * PI * t / 1.0f + 1.0f;
                mx = b->x + 2.6f * b->r * cosf(ma);
                my = b->y + 2.6f * b->r * TILT * sinf(ma);
                mr = 0.27f * b->r;
                moon_behind = sinf(ma) < 0.0f;
                if (moon_behind) draw_moon(&v, mx, my, mr);
            }
            draw_planet(&v, p, b->x, b->y, b->r);
            if (p->look == look_earth && !moon_behind) draw_moon(&v, mx, my, mr);
        }
        if (!front) draw_sun(&v);
    }

    // the names, below each
    for (int i = 0; i < PLANETS; i++)
    {
        const body * const b = &bodies[i];
        const look k = planets[b->planet].look;
        const float below = b->r * (k == look_saturn ? 0.9f : k == look_uranus ? 1.9f : 1.0f) + 5.0f * ratio;
        draw_label(b->planet, b->x, b->y + below, kvg_anchor_top_center, rgba(0.78f, 0.83f, 0.95f, 0.75f));
    }
    draw_label(PLANETS, 24.0f * ratio, 20.0f * ratio, kvg_anchor_top_left, rgba(0.92f, 0.94f, 1.0f, 0.95f));
    draw_label(PLANETS + 1, 24.0f * ratio, 52.0f * ratio, kvg_anchor_top_left, rgba(0.6f, 0.66f, 0.8f, 0.7f));
}

static int add_font(const char * const path)
{
    FILE * const f = fopen(path, "rb");
    if (f == NULL) return 0;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    void * const bytes = n > 0 ? malloc((size_t)n) : NULL;
    const int read = bytes != NULL && fread(bytes, 1, (size_t)n, f) == (size_t)n;
    fclose(f);
    const int ok = read && kvg_add_font(bytes, (kvg_size)n) == kvg_ok;
    free(bytes);
    return ok;
}

#ifdef __EMSCRIPTEN__
static void write_png(const char * const path, unsigned char * const pixels, const int width, const int height)
{
    (void)pixels, (void)width, (void)height;
    printf("solar: no --shot on the web (%s)\n", path);
}
#else
// RGBA bytes (sRGB, premultiplied) as a PNG, unpremultiplied
static void write_png(const char * const path, unsigned char * const pixels, const int width, const int height)
{
    FILE * const file = fopen(path, "wb");
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png != NULL ? png_create_info_struct(png) : NULL;
    int ok = file != NULL && info != NULL;
    if (ok && !setjmp(png_jmpbuf(png)))
    {
        png_init_io(png, file);
        png_set_IHDR(png, info, (png_uint_32)width, (png_uint_32)height, 8, PNG_COLOR_TYPE_RGBA, PNG_INTERLACE_NONE,
            PNG_COMPRESSION_TYPE_BASE, PNG_FILTER_TYPE_BASE);
        png_write_info(png, info);
        for (int y = 0; y < height; y++)
        {
            unsigned char * const row = pixels + (size_t)y * (size_t)width * 4u;
            for (int x = 0; x < width; x++)
            {
                unsigned char * const p = row + x * 4;
                for (int k = 0; k < 3 && p[3] != 0u; k++) p[k] = (unsigned char)(p[k] * 255u / p[3] > 255u ? 255u : p[k] * 255u / p[3]);
            }
            png_write_row(png, row);
        }
        png_write_end(png, NULL);
    }
    else ok = 0;
    png_destroy_write_struct(&png, &info);
    if (file != NULL) fclose(file);
    printf(ok ? "solar: wrote %s\n" : "solar: writing %s failed\n", path);
}
#endif

static void on_framebuffer(GLFWwindow * const window, const int width, const int height)
{
    kvg_present_resize((kvg_present *)glfwGetWindowUserPointer(window), width, height);
}

static int usage(void)
{
    fprintf(stderr, "usage: solar [--backend metal|webgpu|vulkan|gl|cpu] [--size WxH] [--shot file.png [--frames N]]\n");
    return 2;
}

int main(int argc, char ** argv)
{
    int width = 1280, height = 720, frames = 300;
    const char * shot_path = NULL;
    kvg_present_kind kind = kvg_present_auto;
    for (int i = 1; i < argc; i++)
    {
        const int more = i + 1 < argc;
        if (strcmp(argv[i], "--size") == 0 && more)
        {
            if (sscanf(argv[++i], "%dx%d", &width, &height) != 2 || width < 64 || height < 64) return usage();
        }
        else if (strcmp(argv[i], "--shot") == 0 && more) shot_path = argv[++i];
        else if (strcmp(argv[i], "--frames") == 0 && more) frames = atoi(argv[++i]);
        else if (strcmp(argv[i], "--backend") == 0 && more)
        {
            kind = kvg_present_parse(argv[++i]);
            if (kind == ~0u) return usage();
        }
        else return usage();
    }
    make_sky();

    if (!glfwInit())
    {
        fprintf(stderr, "solar: no window system\n");
        return 1;
    }
    kvg_present_hints(kind);
    GLFWwindow * const window = glfwCreateWindow(width, height, "The Solar System", NULL, NULL);
    if (window == NULL)
    {
        glfwTerminate();
        return 1;
    }
#ifdef __EMSCRIPTEN__
    emscripten_glfw_make_canvas_resizable(window, "#canvas-container", NULL);
#endif
    kvg_present * present = NULL;
    if (kvg_present_create(&present, window, kind) != kvg_ok || kvg_present_attach(present) != kvg_ok)
    {
        fprintf(stderr, "solar: showing koivg in the window failed (%s)\n", koi_get_error_string());
        glfwTerminate();
        return 1;
    }
    printf("solar: %s\n", kvg_present_name(kvg_present_kind_of(present)));
    glfwSetWindowUserPointer(window, present);
    glfwSetFramebufferSizeCallback(window, on_framebuffer);

    // (koivg's frames up to the largest monitor's pixels)
    int max_w = 2048, max_h = 2048, monitors_n = 0;
    GLFWmonitor ** const monitors = glfwGetMonitors(&monitors_n);
    for (int i = 0; i < monitors_n; i++)
    {
        const GLFWvidmode * const mode = glfwGetVideoMode(monitors[i]);
        float sx = 1.0f, sy = 1.0f;
        glfwGetMonitorContentScale(monitors[i], &sx, &sy);
        if (mode != NULL && (int)(mode->width * sx) > max_w) max_w = (int)(mode->width * sx);
        if (mode != NULL && (int)(mode->height * sy) > max_h) max_h = (int)(mode->height * sy);
    }
    const kvg_backend backend = kvg_present_kvg_backend(present);
    const kvg_options options = {
        .max_dimensions = { .x = (kvg_u32)max_w, .y = (kvg_u32)max_h },
        .backend = backend,
        .cpu_frame_capacity = backend == kvg_backend_cpu ? (kvg_size)256 << 20 : 0,
        .fonts_options = { .capacity = (scripz_size)8 << 20 },
    };
    kvg_api * api = NULL;
    if (kvg_api_init_alloc(&api, &options, &mems_system_allocator) != kvg_ok)
    {
        fprintf(stderr, "solar: koivg's start failed (%s)\n", koi_get_error_string());
        return 1;
    }
    kvg_set_api(api);
    if (!add_font(SOLAR_FONT)) fprintf(stderr, "solar: can't add the font %s (no labels)\n", SOLAR_FONT);
    float ratio = 1.0f;
    glfwGetWindowContentScale(window, &ratio, NULL);
    make_labels(ratio);

    unsigned char * shot = NULL;
    int shot_done = 0, status = 0;
    const double started = glfwGetTime();
    for (int frame = 0; !glfwWindowShouldClose(window); frame++)
    {
#ifdef __EMSCRIPTEN__
        if (frame > 0) koi_wait_frame();
#endif
        glfwPollEvents();
        int fw, fh;
        kvg_present_size(present, &fw, &fh);
        if (fw <= 0 || fh <= 0) continue;
        if (fw > max_w) fw = max_w;
        if (fh > max_h) fh = max_h;
        // (--shot: a 60th of a second a frame, whatever it took)
        const double t = shot_path != NULL ? frame / 60.0 : glfwGetTime() - started;

        kvg_set_viewport(0u, 0u, (kvg_u32)fw, (kvg_u32)fh);
        kvg_clear((kvg_color){ .c = { 0.0f, 0.0f, 0.0f, 1.0f } });
        if (kvg_begin_frame() != kvg_ok) break;
        draw_system((float)fw, (float)fh, ratio, (float)t);
        const kvg_result ended = kvg_end_frame();
        if (ended != kvg_ok)
        {
            fprintf(stderr, "solar: frame %d failed (%d: %s)\n", frame, (int)ended, koi_get_error_string());
            status = 1;
            break;
        }
        if (shot_path != NULL && frame + 1 >= frames && !shot_done)
        {
            unsigned char * const grown = (unsigned char *)realloc(shot, (size_t)fw * (size_t)fh * 4u);
            if (grown != NULL) shot = grown, kvg_present_capture(present, shot, fw, fh, &shot_done);
        }
        kvg_present_frame(present);
        if (shot_done)
        {
            write_png(shot_path, shot, fw, fh);
            printf("solar: %.2f ms a frame (%d frames, %dx%d)\n", (glfwGetTime() - started) * 1000.0 / (frame + 1), frame + 1, fw, fh);
            break;
        }
    }
    free(shot);
    if (backend != kvg_backend_cpu) koi_device_synchronize();
    for (int i = 0; i < PLANETS + 2; i++)
    {
        if (labels[i].text != NULL) scripz_text_deinit_alloc(labels[i].text, &mems_system_allocator);
    }
    kvg_set_api(NULL);
    kvg_api_deinit_alloc(api, &mems_system_allocator);
    kvg_present_detach(present);
    kvg_present_destroy(present);
    glfwDestroyWindow(window);
    glfwTerminate();
    return status;
}
