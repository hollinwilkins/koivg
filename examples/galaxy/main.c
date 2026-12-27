// galaxy: a strategy game's map of a spiral galaxy, drawn by koivg: its
// plane in perspective (kvg_set_projection), turning slowly. Its arms' dust
// a blurred layer, its core's glow, its stars; its systems joined by
// hyperlanes; empires' territories over them, each its systems' discs
// smooth-unioned in a coverage shader (a signed distance, its gradient
// carried through the unions, measured in pixels in perspective: a glow
// inside the border, and the border's line), named across them. In a window
// on any of koivg's backends (examples/present), or a page (the wasm
// presets).
//
//     galaxy [--backend metal|webgpu|vulkan|gl|cpu] [--size WxH]
//            [--shot file.png [--frames N]]
//
// --shot: N frames (300), a 60th of a second each, then the frame as a PNG
// and the frames' mean time, and out. The CPU backend has no coverage
// shaders: its territories are their discs.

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

#ifndef GALAXY_FONT
#   define GALAXY_FONT "tests/assets/fonts/open-sans/OpenSans[wdth,wght].ttf"
#endif
#define GALAXY_FAMILY "Open Sans"

#define PI 3.14159265f
#define ARMS 4
#define SYSTEMS 240
#define MAX_LANES 720
#define EMPIRES 6
// the most systems an empire holds (its discs, in its shader's parameters)
#define MAX_HELD 60
#define DUST 700
#define FIELD 2200
#define SKY 300

// An empire's territory: its systems' discs, each smooth-unioned into those
// before (the polynomial smooth minimum), a signed distance; its gradient
// carried through the unions, so the distance is measured in pixels
// wherever the plane's seen from (its change a pixel over, each way, along
// the gradient; for the glow deep in, where discs' gradients cancel, no
// less than the pixel's own size). Filled: inside, glowing toward the border, faint deep in;
// or (a width given) the border's line. Its parameters: (systems, k, the
// border's width in pixels or 0, the glow's in pixels), then a system a
// vector: (x, y, radius, -).
static const char territory_source[] =
    "float kvg_shading_coverage(koi_f32_2 p, koi_f32_2 dx, koi_f32_2 dy, int at)\n"
    "{\n"
    "    int v = at / 4;\n"
    "    koi_f32_4 head = koi_hook_load_f32_4(params, v);\n"
    "    int n = (int)head.x;\n"
    "    float k = head.y;\n"
    "    float d = 1e30f;\n"
    "    float gx = 0.0f;\n"
    "    float gy = 0.0f;\n"
    "    for (int i = 0; i < 60; i++)\n"
    "    {\n"
    "        if (i >= n) break;\n"
    "        koi_f32_4 c = koi_hook_load_f32_4(params, v + 1 + i);\n"
    "        float ex = p.x - c.x;\n"
    "        float ey = p.y - c.y;\n"
    "        float l = sqrtf(ex * ex + ey * ey) + 1e-6f;\n"
    "        float di = l - c.z;\n"
    "        float h = fmaxf(k - fabsf(d - di), 0.0f) / k;\n"
    "        float t = di < d ? 1.0f - 0.5f * h : 0.5f * h;\n"
    "        gx = gx + (ex / l - gx) * t;\n"
    "        gy = gy + (ey / l - gy) * t;\n"
    "        d = fminf(d, di) - h * h * k * 0.25f;\n"
    "    }\n"
    "    float sx = gx * dx.x + gy * dx.y;\n"
    "    float sy = gx * dy.x + gy * dy.y;\n"
    "    float s = sqrtf(sx * sx + sy * sy);\n"
    "    float e = d / fmaxf(s, 1e-6f);\n"
    "    if (head.z > 0.0f) return fminf(fmaxf(0.5f * head.z - fabsf(e) + 0.5f, 0.0f), 1.0f);\n"
    "    float floor = 0.7f * sqrtf(fminf(dx.x * dx.x + dx.y * dx.y, dy.x * dy.x + dy.y * dy.y));\n"
    "    float deep = d / fmaxf(s, floor);\n"
    "    float inside = fminf(fmaxf(0.5f - e, 0.0f), 1.0f);\n"
    "    return inside * (0.2f + 0.8f * expf(fminf(deep, 0.0f) / head.w));\n"
    "}\n";

typedef struct empire
{
    const char * name;
    float rgb[3];
} empire;

static const empire empires[EMPIRES] = {
    { "Veyari Concord", { 0.35f, 0.62f, 1.0f } },
    { "Ossuan Hegemony", { 0.98f, 0.36f, 0.3f } },
    { "Thalix Collective", { 0.42f, 0.92f, 0.5f } },
    { "Free Drift League", { 1.0f, 0.78f, 0.28f } },
    { "Kesh Dominion", { 0.78f, 0.42f, 1.0f } },
    { "Aurelian Covenant", { 0.3f, 0.9f, 0.92f } },
};

// stars' colors: blue, white, yellow, orange, red
static const float star_rgb[5][3] = {
    { 0.62f, 0.75f, 1.0f }, { 0.95f, 0.96f, 1.0f }, { 1.0f, 0.92f, 0.62f }, { 1.0f, 0.7f, 0.4f }, { 1.0f, 0.48f, 0.38f },
};

typedef struct node
{
    // the galaxy's units (its radius 1)
    float x, y;
    int kind, owner, degree;
} node;

typedef struct lane
{
    int a, b;
} lane;

typedef struct mote
{
    float x, y, r, a;
    float rgb[3];
} mote;

static node systems[SYSTEMS];
static int systems_n;
static lane lanes[MAX_LANES];
static int lanes_n;
static int capitals[EMPIRES];
static int held[EMPIRES][MAX_HELD];
static int held_n[EMPIRES];
static mote dust[DUST];
static mote field[FIELD];
static mote sky[SKY];

// (a seeded generator: the same galaxy every run)
static uint32_t seed = 0x6a1a7e5u;

static float next_random(void)
{
    seed += 0x6d2b79f5u;
    uint32_t t = (seed ^ (seed >> 15)) * (1u | seed);
    t = (t + (t ^ (t >> 7)) * (61u | t)) ^ t;
    return (float)((double)(t ^ (t >> 14)) / 4294967296.0);
}

static float next_normal(void)
{
    const float u = fmaxf(next_random(), 1e-6f), v = next_random();
    return sqrtf(-2.0f * logf(u)) * cosf(2.0f * PI * v);
}

// a point on an arm, r out (the arms wound 1.1 turns to the rim), scattered
// across it by spread
static void arm_point(const float r, const float spread, float * const x, float * const y)
{
    const int arm = (int)(next_random() * ARMS) % ARMS;
    const float a = 2.0f * PI * arm / ARMS + 2.0f * PI * 1.1f * r + next_normal() * spread / fmaxf(r, 0.15f);
    *x = r * cosf(a);
    *y = r * sinf(a);
}

static float dist2(const node * const a, const node * const b)
{
    return (a->x - b->x) * (a->x - b->x) + (a->y - b->y) * (a->y - b->y);
}

static float cross(const float ax, const float ay, const float bx, const float by, const float cx, const float cy)
{
    return (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
}

// does lane (a, b) cross one made (other than at their ends)?
static int crosses(const int a, const int b)
{
    const node * const p = &systems[a], * const q = &systems[b];
    for (int i = 0; i < lanes_n; i++)
    {
        const int c = lanes[i].a, d = lanes[i].b;
        if (c == a || c == b || d == a || d == b) continue;
        const node * const r = &systems[c], * const s = &systems[d];
        const float d1 = cross(p->x, p->y, q->x, q->y, r->x, r->y), d2 = cross(p->x, p->y, q->x, q->y, s->x, s->y);
        const float d3 = cross(r->x, r->y, s->x, s->y, p->x, p->y), d4 = cross(r->x, r->y, s->x, s->y, q->x, q->y);
        if (((d1 > 0) != (d2 > 0)) && ((d3 > 0) != (d4 > 0))) return 1;
    }
    return 0;
}

static int linked(const int a, const int b)
{
    for (int i = 0; i < lanes_n; i++)
    {
        if ((lanes[i].a == a && lanes[i].b == b) || (lanes[i].a == b && lanes[i].b == a)) return 1;
    }
    return 0;
}

typedef struct candidate
{
    float d2;
    int a, b;
} candidate;

static int by_length(const void * const a, const void * const b)
{
    const float x = ((const candidate *)a)->d2, y = ((const candidate *)b)->d2;
    return x < y ? -1 : x > y;
}

// is s near a system of an empire other than e's (their territories'd
// touch)?
static int borders_other(const int s, const int e)
{
    for (int o = 0; o < systems_n; o++)
    {
        if (systems[o].owner >= 0 && systems[o].owner != e && dist2(&systems[s], &systems[o]) < 0.2f * 0.2f) return 1;
    }
    return 0;
}

static void make_galaxy(void)
{
    // the systems: on the arms mostly, some between; none in the core, none
    // too near another
    for (int tries = 0; tries < 40000 && systems_n < SYSTEMS; tries++)
    {
        const float r = 0.2f + 0.78f * sqrtf(next_random());
        node s = { .owner = -1 };
        if (next_random() < 0.78f) arm_point(r, 0.07f, &s.x, &s.y);
        else
        {
            const float a = 2.0f * PI * next_random();
            s.x = r * cosf(a), s.y = r * sinf(a);
        }
        int near = 0;
        for (int i = 0; i < systems_n && !near; i++) near = dist2(&s, &systems[i]) < 0.052f * 0.052f;
        if (near) continue;
        const float k = next_random();
        s.kind = k < 0.12f ? 0 : k < 0.35f ? 1 : k < 0.65f ? 2 : k < 0.85f ? 3 : 4;
        systems[systems_n++] = s;
    }

    // the hyperlanes: the shortest first, none crossing, at most 4 a system
    static candidate candidates[SYSTEMS * 16];
    int candidates_n = 0;
    for (int a = 0; a < systems_n; a++)
    {
        for (int b = a + 1; b < systems_n; b++)
        {
            const float d = dist2(&systems[a], &systems[b]);
            if (d < 0.13f * 0.13f && candidates_n < SYSTEMS * 16) candidates[candidates_n++] = (candidate){ d, a, b };
        }
    }
    qsort(candidates, (size_t)candidates_n, sizeof(candidate), by_length);
    for (int i = 0; i < candidates_n && lanes_n < MAX_LANES; i++)
    {
        const candidate * const c = &candidates[i];
        if (systems[c->a].degree >= 4 || systems[c->b].degree >= 4) continue;
        // (a few left out: not every neighbor's a lane)
        if (systems[c->a].degree >= 2 && systems[c->b].degree >= 2 && next_random() < 0.3f) continue;
        if (crosses(c->a, c->b)) continue;
        lanes[lanes_n++] = (lane){ c->a, c->b };
        systems[c->a].degree++, systems[c->b].degree++;
    }
    // (none left alone: its nearest, crossing or not)
    for (int a = 0; a < systems_n; a++)
    {
        if (systems[a].degree > 0 || lanes_n >= MAX_LANES) continue;
        int best = -1;
        for (int b = 0; b < systems_n; b++)
        {
            if (b != a && (best < 0 || dist2(&systems[a], &systems[b]) < dist2(&systems[a], &systems[best]))) best = b;
        }
        if (best >= 0 && !linked(a, best))
        {
            lanes[lanes_n++] = (lane){ a, best };
            systems[a].degree++, systems[best].degree++;
        }
    }

    // the empires' capitals: far apart, out of the core and off the rim
    for (int e = 0; e < EMPIRES; e++)
    {
        int best = -1;
        float best_d = -1.0f;
        for (int s = 0; s < systems_n; s++)
        {
            const float r = hypotf(systems[s].x, systems[s].y);
            if (r < 0.33f || r > 0.88f || systems[s].owner >= 0) continue;
            float d = e == 0 ? next_random() : 1e9f;
            for (int c = 0; c < e; c++) d = fminf(d, dist2(&systems[s], &systems[capitals[c]]));
            if (d > best_d) best_d = d, best = s;
        }
        capitals[e] = best;
        systems[best].owner = e;
        held[e][0] = best;
        held_n[e] = 1;
    }
    // their growth along the lanes, a system each in turn, to their sizes;
    // never next to another's (the space between unclaimed)
    int sizes[EMPIRES];
    for (int e = 0; e < EMPIRES; e++) sizes[e] = 16 + (int)(next_random() * 26.0f);
    for (int grew = 1; grew;)
    {
        grew = 0;
        for (int e = 0; e < EMPIRES; e++)
        {
            if (held_n[e] >= sizes[e]) continue;
            // the unclaimed neighbor nearest its capital
            int best = -1;
            for (int h = 0; h < held_n[e]; h++)
            {
                for (int i = 0; i < lanes_n; i++)
                {
                    const int s = held[e][h];
                    const int o = lanes[i].a == s ? lanes[i].b : lanes[i].b == s ? lanes[i].a : -1;
                    if (o < 0 || systems[o].owner >= 0 || borders_other(o, e)) continue;
                    if (best < 0 || dist2(&systems[o], &systems[capitals[e]]) < dist2(&systems[best], &systems[capitals[e]])) best = o;
                }
            }
            if (best < 0) continue;
            systems[best].owner = e;
            held[e][held_n[e]++] = best;
            grew = 1;
        }
    }

    // the arms' dust, its glow: violet, blue, rose, some teal
    static const float dust_rgb[4][3] = { { 0.5f, 0.35f, 0.95f }, { 0.3f, 0.45f, 1.0f }, { 0.95f, 0.4f, 0.75f }, { 0.25f, 0.75f, 0.85f } };
    for (int i = 0; i < DUST; i++)
    {
        mote * const m = &dust[i];
        const float r = 0.12f + 0.9f * powf(next_random(), 0.8f);
        arm_point(r, 0.05f + 0.04f * r, &m->x, &m->y);
        m->r = 0.025f + 0.06f * next_random();
        m->a = 0.05f + 0.1f * next_random();
        const float * const c = dust_rgb[(int)(next_random() * 3.999f)];
        memcpy(m->rgb, c, sizeof(m->rgb));
    }
    // the arms' stars, and some between
    for (int i = 0; i < FIELD; i++)
    {
        mote * const m = &field[i];
        const float r = 0.05f + 1.0f * powf(next_random(), 0.7f);
        if (next_random() < 0.7f) arm_point(r, 0.06f, &m->x, &m->y);
        else
        {
            const float a = 2.0f * PI * next_random();
            m->x = r * cosf(a), m->y = r * sinf(a);
        }
        m->r = 0.0015f + 0.003f * next_random() * next_random();
        m->a = 0.25f + 0.6f * next_random();
        const float * const c = star_rgb[(int)(next_random() * 4.999f)];
        memcpy(m->rgb, c, sizeof(m->rgb));
    }
    // the sky's beyond it (the screen's)
    for (int i = 0; i < SKY; i++)
    {
        sky[i] = (mote){ .x = next_random(), .y = next_random(), .r = 0.4f + 0.8f * next_random() * next_random(), .a = 0.15f + 0.5f * next_random() };
    }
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

static kvg_color tint(const float * const rgb, const float lift, const float a)
{
    return rgba(rgb[0] + (1.0f - rgb[0]) * lift, rgb[1] + (1.0f - rgb[1]) * lift, rgb[2] + (1.0f - rgb[2]) * lift, a);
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

static void circle(const float x, const float y, const float r)
{
    kvg_begin_path();
    ellipse_commands(x, y, r, r);
    kvg_end_path();
}

static void fill_color(const kvg_color c)
{
    kvg_set_stroke(&(kvg_stroke){ .width = 0.0f });
    kvg_set_fill(kvg_fill_non_zero);
    kvg_set_fill_color(c);
}

static void fill_radial(const float x, const float y, const float r, kvg_color_stop * const stops, const kvg_size n)
{
    kvg_set_stroke(&(kvg_stroke){ .width = 0.0f });
    kvg_set_fill(kvg_fill_non_zero);
    kvg_set_fill_radial_gradient(&(kvg_radial_gradient){
        .stops = { .len = n, .stops = stops },
        .start_center = { x, y }, .start_radius = 0.0f,
        .end_center = { x, y }, .end_radius = r,
    });
}

// The plane (x, y, 0) seen from a camera pitched down onto it: its points'
// units the target's pixels where it's d away (the middle of the screen),
// the screen's middle its (w/2, h/2).
static kvg_projection plane_projection(const float w, const float h, const float pitch, const float d)
{
    const float f = 1.0f / tanf(0.5f * 0.9f);
    const float scale = d / (0.5f * h * f);
    const float cp = cosf(pitch), sp = sinf(pitch);
    // the plane's (x, y, 0, 1) in view space: rows of Rx S T, then -d in z
    const float m[3][4] = {
        { scale, 0.0f, 0.0f, -scale * 0.5f * w },
        { 0.0f, -cp * scale, 0.0f, cp * scale * 0.5f * h },
        { 0.0f, -sp * scale, 0.0f, sp * scale * 0.5f * h - d },
    };
    // clip = P view (aspect w / h; near 1, far 10000), column-major
    const float a = h / w;
    const float n = 1.0f, fa = 10000.0f;
    float clip[4][4];
    for (int c = 0; c < 4; c++)
    {
        clip[0][c] = f * a * m[0][c];
        clip[1][c] = f * m[1][c];
        clip[2][c] = (fa + n) / (n - fa) * m[2][c] + (c == 3 ? 2.0f * fa * n / (n - fa) : 0.0f);
        clip[3][c] = -m[2][c];
    }
    float columns[16];
    for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) columns[c * 4 + r] = clip[r][c];
    kvg_projection p;
    kvg_projection_init(&p, columns, 0.0f, 0.0f, w, h);
    return p;
}

static scripz_text * names[EMPIRES];
static scripz_text * legend[EMPIRES + 1];

static scripz_text * make_text(const char * const s, const float size, const float spacing, const unsigned weight)
{
    scripz_text * text = NULL;
    if (scripz_text_init_alloc(&text, 4096, &mems_system_allocator) != scripz_ok) return NULL;
    scripz_api * const sz = kvg_get_text_builder();
    scripz_begin(sz, text);
    scripz_set_family(sz, GALAXY_FAMILY);
    scripz_set_size(sz, size);
    scripz_set_weight(sz, weight);
    scripz_set_letter_spacing_x(sz, spacing);
    scripz_write(sz, s);
    if (scripz_end(sz) != scripz_ok || scripz_text_flow(text, 0.0f) != scripz_ok)
    {
        scripz_text_deinit_alloc(text, &mems_system_allocator);
        return NULL;
    }
    return text;
}

// the names, set once: across the territories (the galaxy's units, its
// radius 1000), and the legend's (points times ratio)
static void make_names(const float ratio)
{
    for (int e = 0; e < EMPIRES; e++)
    {
        char upper[64];
        size_t i = 0;
        for (; empires[e].name[i] != '\0' && i + 1 < sizeof(upper); i++)
        {
            const char c = empires[e].name[i];
            upper[i] = c >= 'a' && c <= 'z' ? (char)(c - 32) : c;
        }
        upper[i] = '\0';
        const float size = 20.0f + 1.1f * (float)held_n[e];
        names[e] = make_text(upper, size, 0.28f * size, 600u);
        legend[e] = make_text(empires[e].name, 12.0f * ratio, 0.0f, 400u);
    }
    legend[EMPIRES] = make_text("GALACTIC MAP", 13.0f * ratio, 3.0f * ratio, 600u);
}

static void draw_text(scripz_text * const text, const float x, const float y, const kvg_anchor anchor, const kvg_color color)
{
    if (text == NULL) return;
    fill_color(color);
    kvg_draw_text(text, x, y, anchor, scripz_align_left);
}

// the galaxy at t seconds, width by height pixels, ratio of them a point
static void draw_galaxy(kvg_shader * const territory, const float width, const float height, const float ratio, const float t)
{
    // the space behind (the screen's)
    kvg_color_stop night[2] = { { 0.0f, rgba(0.04f, 0.035f, 0.08f, 1.0f) }, { 1.0f, rgba(0.004f, 0.004f, 0.012f, 1.0f) } };
    fill_radial(0.5f * width, 0.45f * height, 0.8f * fmaxf(width, height), night, 2);
    kvg_draw_rect(0.0f, 0.0f, width, height);
    for (int i = 0; i < SKY; i++)
    {
        const mote * const m = &sky[i];
        fill_color(rgba(0.8f, 0.85f, 1.0f, m->a));
        circle(m->x * width, m->y * height, m->r * ratio);
    }

    // the plane, seen from above it: its units 1000 to the galaxy's radius,
    // about the middle, turning
    const float g = 1000.0f;
    const kvg_projection plane = plane_projection(width, height, -0.7f, 1.6f * fmaxf(width, height));
    kvg_push_scope();
    kvg_set_projection(&plane);
    kvg_translate(0.5f * width, 0.43f * height);
    kvg_scale_uniform(0.34f * fminf(width, 1.6f * height) / g);
    kvg_rotate(0.012f * t);

    // the core's glow, wide and dim, then the dust's (blurred, screened)
    kvg_color_stop halo[5] = {
        { 0.0f, rgba(1.0f, 0.86f, 0.66f, 0.55f) },
        { 0.18f, rgba(0.95f, 0.62f, 0.5f, 0.3f) },
        { 0.45f, rgba(0.55f, 0.35f, 0.7f, 0.12f) },
        { 0.8f, rgba(0.25f, 0.2f, 0.5f, 0.04f) },
        { 1.0f, rgba(0.2f, 0.2f, 0.5f, 0.0f) },
    };
    fill_radial(0.0f, 0.0f, 1.15f * g, halo, 5);
    circle(0.0f, 0.0f, 1.15f * g);
    kvg_push_layer();
    kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 14.0f * ratio });
    kvg_set_layer_mix(kvg_mix_screen);
    for (int i = 0; i < DUST; i++)
    {
        const mote * const m = &dust[i];
        fill_color(rgba(m->rgb[0], m->rgb[1], m->rgb[2], m->a));
        circle(m->x * g, m->y * g, m->r * g);
    }
    kvg_pop_layer();
    for (int i = 0; i < FIELD; i++)
    {
        const mote * const m = &field[i];
        const float a = m->a * (0.8f + 0.2f * sinf(3.0f * t + 17.0f * (float)i));
        fill_color(rgba(m->rgb[0], m->rgb[1], m->rgb[2], a));
        circle(m->x * g, m->y * g, m->r * g);
    }
    // its heart
    kvg_color_stop core[4] = {
        { 0.0f, rgba(1.0f, 0.98f, 0.92f, 1.0f) },
        { 0.25f, rgba(1.0f, 0.9f, 0.7f, 0.85f) },
        { 0.6f, rgba(1.0f, 0.7f, 0.5f, 0.3f) },
        { 1.0f, rgba(0.9f, 0.5f, 0.5f, 0.0f) },
    };
    fill_radial(0.0f, 0.0f, 0.17f * g, core, 4);
    circle(0.0f, 0.0f, 0.17f * g);

    // the territories: each its glow inside, then its border
    const float disc = 0.085f * g;
    for (int e = 0; e < EMPIRES; e++)
    {
        const float * const c = empires[e].rgb;
        float params[4 + 4 * MAX_HELD] = { (float)held_n[e], 0.07f * g, 0.0f, 9.0f * ratio };
        float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
        for (int h = 0; h < held_n[e]; h++)
        {
            const node * const s = &systems[held[e][h]];
            float * const p = params + 4 + 4 * h;
            p[0] = s->x * g, p[1] = s->y * g, p[2] = disc, p[3] = 0.0f;
            x0 = fminf(x0, p[0] - disc), y0 = fminf(y0, p[1] - disc);
            x1 = fmaxf(x1, p[0] + disc), y1 = fmaxf(y1, p[1] + disc);
        }
        if (territory == NULL)
        {
            fill_color(tint(c, 0.0f, 0.18f));
            for (int h = 0; h < held_n[e]; h++) circle(params[4 + 4 * h], params[5 + 4 * h], disc);
            continue;
        }
        const float pad = 0.02f * g;
        kvg_coverage coverage = {
            .shader = territory, .x = x0 - pad, .y = y0 - pad, .width = x1 - x0 + 2.0f * pad, .height = y1 - y0 + 2.0f * pad,
            .params = params, .params_n = (kvg_u32)(4 + 4 * held_n[e]),
        };
        fill_color(tint(c, 0.0f, 0.3f));
        kvg_draw_coverage(&coverage);
        params[2] = 2.2f * ratio;
        fill_color(tint(c, 0.25f, 0.95f));
        kvg_draw_coverage(&coverage);
    }

    // the hyperlanes: an empire's own its color
    kvg_set_fill(kvg_fill_none);
    for (int i = 0; i < lanes_n; i++)
    {
        const node * const a = &systems[lanes[i].a], * const b = &systems[lanes[i].b];
        const int own = a->owner >= 0 && a->owner == b->owner;
        kvg_set_stroke(&(kvg_stroke){ .width = 1.6f, .start_cap = kvg_cap_round, .end_cap = kvg_cap_round });
        kvg_set_stroke_color(own ? tint(empires[a->owner].rgb, 0.55f, 0.6f) : rgba(0.62f, 0.72f, 1.0f, 0.38f));
        kvg_begin_path();
        kvg_move_to(a->x * g, a->y * g);
        kvg_line_to(b->x * g, b->y * g);
        kvg_end_path();
    }

    // the systems: a star's glow and its point; a capital ringed
    for (int s = 0; s < systems_n; s++)
    {
        const node * const y = &systems[s];
        const float * const c = star_rgb[y->kind];
        const float x = y->x * g, z = y->y * g;
        kvg_color_stop glow[3] = { { 0.0f, rgba(c[0], c[1], c[2], 0.7f) }, { 0.35f, rgba(c[0], c[1], c[2], 0.22f) }, { 1.0f, rgba(c[0], c[1], c[2], 0.0f) } };
        fill_radial(x, z, 16.0f, glow, 3);
        circle(x, z, 16.0f);
        fill_color(rgba(0.5f + 0.5f * c[0], 0.5f + 0.5f * c[1], 0.5f + 0.5f * c[2], 1.0f));
        circle(x, z, 3.6f);
    }
    for (int e = 0; e < EMPIRES; e++)
    {
        const node * const y = &systems[capitals[e]];
        kvg_set_fill(kvg_fill_none);
        kvg_set_stroke(&(kvg_stroke){ .width = 2.4f });
        kvg_set_stroke_color(tint(empires[e].rgb, 0.4f, 1.0f));
        circle(y->x * g, y->y * g, 10.0f + 1.5f * sinf(2.0f * t + (float)e));
    }

    // the empires' names, across their territories (each at its systems'
    // middle)
    for (int e = 0; e < EMPIRES; e++)
    {
        float mx = 0.0f, my = 0.0f;
        for (int h = 0; h < held_n[e]; h++) mx += systems[held[e][h]].x, my += systems[held[e][h]].y;
        mx /= (float)held_n[e], my /= (float)held_n[e];
        kvg_push_scope();
        kvg_translate(mx * g, my * g);
        // (upright to the camera, however the plane's turned)
        kvg_rotate(-0.012f * t);
        draw_text(names[e], 0.0f, 0.0f, kvg_anchor_center, tint(empires[e].rgb, 0.45f, 0.82f));
        kvg_pop_scope();
    }
    kvg_pop_scope();

    // the legend (the screen's)
    const float lx = 26.0f * ratio, ly = 24.0f * ratio;
    draw_text(legend[EMPIRES], lx, ly, kvg_anchor_top_left, rgba(0.85f, 0.9f, 1.0f, 0.9f));
    for (int e = 0; e < EMPIRES; e++)
    {
        const float y = ly + (30.0f + 20.0f * (float)e) * ratio;
        fill_color(tint(empires[e].rgb, 0.1f, 0.95f));
        kvg_draw_rect(lx, y + 3.0f * ratio, 10.0f * ratio, 10.0f * ratio);
        draw_text(legend[e], lx + 18.0f * ratio, y, kvg_anchor_top_left, rgba(0.8f, 0.85f, 0.95f, 0.85f));
    }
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
    printf("galaxy: no --shot on the web (%s)\n", path);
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
    printf(ok ? "galaxy: wrote %s\n" : "galaxy: writing %s failed\n", path);
}
#endif

static void on_framebuffer(GLFWwindow * const window, const int width, const int height)
{
    kvg_present_resize((kvg_present *)glfwGetWindowUserPointer(window), width, height);
}

static int usage(void)
{
    fprintf(stderr, "usage: galaxy [--backend metal|webgpu|vulkan|gl|cpu] [--size WxH] [--shot file.png [--frames N]]\n");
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
    make_galaxy();

    if (!glfwInit())
    {
        fprintf(stderr, "galaxy: no window system\n");
        return 1;
    }
    kvg_present_hints(kind);
    GLFWwindow * const window = glfwCreateWindow(width, height, "Galaxy", NULL, NULL);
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
        fprintf(stderr, "galaxy: showing koivg in the window failed (%s)\n", koi_get_error_string());
        glfwTerminate();
        return 1;
    }
    printf("galaxy: %s\n", kvg_present_name(kvg_present_kind_of(present)));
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
        .cpu_frame_capacity = backend == kvg_backend_cpu ? (kvg_size)512 << 20 : 0,
        .max_filter_layers = 2,
        .fonts_options = { .capacity = (scripz_size)8 << 20 },
    };
    kvg_api * api = NULL;
    if (kvg_api_init_alloc(&api, &options, &mems_system_allocator) != kvg_ok)
    {
        fprintf(stderr, "galaxy: koivg's start failed (%s)\n", koi_get_error_string());
        return 1;
    }
    kvg_set_api(api);
    if (!add_font(GALAXY_FONT)) fprintf(stderr, "galaxy: can't add the font %s (no names)\n", GALAXY_FONT);
    float ratio = 1.0f;
    glfwGetWindowContentScale(window, &ratio, NULL);
    make_names(ratio);
    kvg_shader * territory = NULL;
    if (backend != kvg_backend_cpu)
    {
        kvg_effect_error error;
        if (kvg_create_coverage_shader(territory_source, &territory, &error) != kvg_ok)
        {
            fprintf(stderr, "galaxy: the territories' shader: %d:%d: %s (discs instead)\n", error.line, error.column, error.message);
            territory = NULL;
        }
    }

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
        draw_galaxy(territory, (float)fw, (float)fh, ratio, (float)t);
        const kvg_result ended = kvg_end_frame();
        if (ended != kvg_ok)
        {
            fprintf(stderr, "galaxy: frame %d failed (%d: %s)\n", frame, (int)ended, koi_get_error_string());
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
            printf("galaxy: %.2f ms a frame (%d frames, %dx%d)\n", (glfwGetTime() - started) * 1000.0 / (frame + 1), frame + 1, fw, fh);
            break;
        }
    }
    free(shot);
    if (backend != kvg_backend_cpu) koi_device_synchronize();
    for (int e = 0; e < EMPIRES; e++)
    {
        if (names[e] != NULL) scripz_text_deinit_alloc(names[e], &mems_system_allocator);
    }
    for (int e = 0; e <= EMPIRES; e++)
    {
        if (legend[e] != NULL) scripz_text_deinit_alloc(legend[e], &mems_system_allocator);
    }
    if (territory != NULL) kvg_delete_shader(territory);
    kvg_set_api(NULL);
    kvg_api_deinit_alloc(api, &mems_system_allocator);
    kvg_present_detach(present);
    kvg_present_destroy(present);
    glfwDestroyWindow(window);
    glfwTerminate();
    return status;
}
