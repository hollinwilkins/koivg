// Lumen Swarm's rules and frame. A ship in an arena of light, on a grid that
// bends under what happens on it; five kinds of enemy, coming faster as the
// game goes on; shards they leave raise the score's multiplier.
//
// Drawn in world units (the arena, GAME_ARENA_W x GAME_ARENA_H) scaled to
// the window, everything bright drawn twice: blurred and screened under
// (its glow), then sharp. The grid is straight lines in a layer whose filter
// is an effect of koivg's (kvg_create_effect: a shader of the game's own,
// warp below): ripples run out from what happens, and sinks pull it in.

#include "game.h"
#include "synth.h"
#include "koivg.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265f
#define TAU 6.2831853f

#define MAX_BULLETS 512
#define MAX_ENEMIES 320
#define MAX_PARTICLES 6000
#define MAX_SHARDS 400
#define MAX_RINGS 64
#define MAX_TEXTS 64
// the grid's ripples at once (the warp's uniforms w0..w7) and sinks (s0, s1)
#define MAX_WAVES 8
// the ship's pull, and the first two sinks'
#define MAX_LENSES 3

// the grid: a point every GRID_STEP units
#define GRID_STEP 25.0f
#define GRID_W 65
#define GRID_H 37

#define SHIP_RADIUS 12.0f
#define SHIP_SPEED 430.0f
#define BULLET_SPEED 1100.0f
#define FIRE_INTERVAL 0.075f
#define LIVES 3
#define BOMBS 3
#define MAX_BOMBS 6
#define SPAWN_WARMUP 0.75f

typedef enum kind
{
    kind_drone,     // a kite that hunts the ship
    kind_dart,      // an arrow that flies straight, off the walls, faster
    kind_weaver,    // a spinning star that weaves in, away from shots
    kind_splitter,  // a hexagon that breaks into three when shot
    kind_mini,      // a splitter's piece
    kind_sink,      // a ring that pulls everything in; takes many shots
    kind_n,
} kind;

typedef struct color3
{
    float r, g, b;
} color3;

static const color3 kind_colors[kind_n] = {
    [kind_drone] = { 0.25f, 1.0f, 0.7f },
    [kind_dart] = { 1.0f, 0.62f, 0.15f },
    [kind_weaver] = { 0.78f, 0.45f, 1.0f },
    [kind_splitter] = { 1.0f, 0.3f, 0.72f },
    [kind_mini] = { 1.0f, 0.45f, 0.8f },
    [kind_sink] = { 1.0f, 0.28f, 0.22f },
};
static const float kind_radius[kind_n] = { 14.0f, 13.0f, 15.0f, 18.0f, 9.0f, 26.0f };
static const int kind_hp[kind_n] = { 1, 1, 1, 3, 1, 28 };
static const int kind_score[kind_n] = { 50, 75, 100, 150, 40, 600 };

// the palette particles are drawn in (an index each): the kinds', then the
// ship's, the shots', the shards'
enum { color_ship = kind_n, color_shot, color_shard, color_white, color_n };
static const color3 palette[color_n] = {
    { 0.25f, 1.0f, 0.7f }, { 1.0f, 0.62f, 0.15f }, { 0.78f, 0.45f, 1.0f }, { 1.0f, 0.3f, 0.72f },
    { 1.0f, 0.45f, 0.8f }, { 1.0f, 0.28f, 0.22f },
    { 0.55f, 0.85f, 1.0f }, { 1.0f, 0.95f, 0.5f }, { 0.7f, 1.0f, 0.35f }, { 1.0f, 1.0f, 1.0f },
};

typedef struct bullet
{
    float x, y, vx, vy, life;
} bullet;

typedef struct enemy
{
    kind kind;
    float x, y, vx, vy;
    float angle, spin;
    float r;
    int hp;
    float warmup;   // spawning: seconds left (it can't hit or be hit)
    float t;        // its age
    float phase;
    float flash;    // shot: a moment white
} enemy;

typedef struct particle
{
    float x, y, vx, vy, life, span, width;
    int color;
} particle;

typedef struct shard
{
    float x, y, vx, vy, life;
} shard;

typedef struct ring
{
    float x, y, r0, r1, t, span, width;
    color3 color;
    int bomb;       // a bomb's wave: ends what it passes
} ring;

// a ripple in the grid: a ring out from where it began, fading
typedef struct wave
{
    float x, y, t, speed, amp, span;
} wave;

typedef enum state
{
    state_title,
    state_playing,
    state_paused,
    state_over,
} state;

struct game
{
    unsigned rng;
    state state;
    float time;         // seconds played
    float clock;        // seconds since made (the title's, too)
    float state_t;      // seconds in the state

    // the ship
    float x, y, vx, vy, angle;
    int alive;
    float respawn;      // seconds till it's back
    float invulnerable;
    float fire_t;
    int lives, bombs;
    long long score, best;
    int multiplier;
    long long next_bomb_at;

    bullet bullets[MAX_BULLETS];
    int bullets_n;
    enemy enemies[MAX_ENEMIES];
    int enemies_n;
    particle particles[MAX_PARTICLES];
    int particles_n;
    shard shards[MAX_SHARDS];
    int shards_n;
    ring rings[MAX_RINGS];
    int rings_n;

    float spawn_t, formation_t;
    float shake;

    // the grid's ripples, and the effect that bends it by them (none: a
    // backend without effects, the grid straight)
    wave waves[MAX_WAVES];
    int waves_n;
    kvg_effect * warp;
    int warp_failed;
    kvg_shader * grid;
    int grid_failed;
    // the rings' shape: a shockwave, its wake fading behind it
    kvg_shader * shock;
    int shock_failed;

    // text laid out each frame
    scripz_text * texts[MAX_TEXTS];
    int texts_n;
};

/* ---- helpers ---- */

static float rnd(game * const g)
{
    g->rng ^= g->rng << 13;
    g->rng ^= g->rng >> 17;
    g->rng ^= g->rng << 5;
    return (float)(g->rng & 0xffffffu) / (float)0x1000000;
}

static float rnd_range(game * const g, const float a, const float b)
{
    return a + (b - a) * rnd(g);
}

static float clampf(const float v, const float a, const float b)
{
    return v < a ? a : v > b ? b : v;
}

static float pan_of(const float x)
{
    return clampf((x - 0.5f * GAME_ARENA_W) / (0.5f * GAME_ARENA_W), -1.0f, 1.0f) * 0.8f;
}

// a color as designed (sRGB), as koivg takes it (linear: it's encoded to
// sRGB on its way to the window)
static float linear(const float c)
{
    return c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f);
}

static kvg_color rgba(const float r, const float g, const float b, const float a)
{
    return (kvg_color){ .c = { linear(r), linear(g), linear(b), a } };
}

static kvg_color tint(const color3 c, const float a)
{
    return rgba(c.r, c.g, c.b, a);
}

/* ---- the grid ---- */

// The warp: the grid's layer, each pixel read from where the ripples and
// sinks have moved it from. Its parameters (the layer's use of it, from
// word at): the ripples' and sinks' counts and the band's width, then up to
// 8 ripples (x, y, radius, strength, target pixels), each pushing a band
// around its radius out, then up to 2 sinks (x, y, reach, pull), each
// drawing what's near it in. Where it's moved, the colors part a little and
// brighten. (Koi C's hook language: koicc's README.)
// The grid's lines as a coverage shader (kvg_create_coverage_shader): a
// pixel width wide at any scale, antialiased from how far a pixel moves the
// point (the "pristine grid": where the cells are smaller than a pixel or
// two, their lines fade to what they'd cover on average), filled with any
// brush. Its parameters: the cell, a line every so many cells, the lines'
// width in pixels; the grid's width and height (the lines stop at its
// edges). Drawn twice: the minor lines (every cell), the major over them.
static const char grid_source[] =
    "float grid_line(float u, float du, float width)\n"
    "{\n"
    "    float target = width * du;\n"
    "    float draw = fminf(fmaxf(target, du), 0.5f);\n"
    "    float aa = du * 1.5f;\n"
    "    float d = fabsf(u - floorf(u + 0.5f)) * 2.0f;\n"
    "    float t = fminf(fmaxf((draw + aa - d) / (2.0f * aa), 0.0f), 1.0f);\n"
    "    float k = t * t * (3.0f - 2.0f * t) * fminf(target / draw, 1.0f);\n"
    "    float far = fminf(fmaxf(du * 2.0f - 1.0f, 0.0f), 1.0f);\n"
    "    return k + (target - k) * far;\n"
    "}\n"
    "\n"
    "float inside(float v, float dv, float extent)\n"
    "{\n"
    "    return fminf(fmaxf(fminf(v, extent - v) / dv + 0.5f, 0.0f), 1.0f);\n"
    "}\n"
    "\n"
    "float kvg_shading_coverage(koi_f32_2 p, koi_f32_2 dx, koi_f32_2 dy, int at)\n"
    "{\n"
    "    koi_f32_4 head = koi_hook_load_f32_4(params, at / 4);\n"
    "    koi_f32_4 size = koi_hook_load_f32_4(params, at / 4 + 1);\n"
    "    float sx = sqrtf(dx.x * dx.x + dy.x * dy.x);\n"
    "    float sy = sqrtf(dx.y * dx.y + dy.y * dy.y);\n"
    "    float step = head.x * head.y;\n"
    "    float lx = grid_line(p.x / step, sx / step, head.z) * inside(p.y, sy, size.y);\n"
    "    float ly = grid_line(p.y / step, sy / step, head.z) * inside(p.x, sx, size.x);\n"
    "    return lx + ly - lx * ly;\n"
    "}\n";

// a ring at params (x, y, radius, width), its wake (params 4) inside it:
// the ring's edge antialiased by a pixel's length, the wake fading in
static const char shock_source[] =
    "float kvg_shading_coverage(koi_f32_2 p, koi_f32_2 dx, koi_f32_2 dy, int at)\n"
    "{\n"
    "    koi_f32_4 r = koi_hook_load_f32_4(params, at / 4);\n"
    "    float wake = koi_hook_load(params, at + 4);\n"
    "    float ex = p.x - r.x;\n"
    "    float ey = p.y - r.y;\n"
    "    float d = sqrtf(ex * ex + ey * ey);\n"
    "    float aa = sqrtf(dx.x * dx.x + dx.y * dx.y);\n"
    "    float edge = fminf(fmaxf((0.5f * r.w - fabsf(d - r.z)) / aa + 0.5f, 0.0f), 1.0f);\n"
    "    float u = fminf(fmaxf(1.0f - (r.z - d) / wake, 0.0f), 1.0f);\n"
    "    float behind = d < r.z ? 0.3f * u * u : 0.0f;\n"
    "    return fmaxf(edge, behind);\n"
    "}\n";

static const char warp_source[] =
    "koi_f32_2 ripple(koi_f32_2 p, koi_f32_4 w, float band)\n"
    "{\n"
    "    float dx = p.x - w.x;\n"
    "    float dy = p.y - w.y;\n"
    "    float r = sqrtf(dx * dx + dy * dy) + 0.001f;\n"
    "    float k = (r - w.z) / band;\n"
    "    float push = w.w * expf(-k * k);\n"
    "    return koi_f32_2_make(dx / r * push, dy / r * push);\n"
    "}\n"
    "\n"
    "koi_f32_2 lens(koi_f32_2 p, koi_f32_4 s)\n"
    "{\n"
    "    float dx = s.x - p.x;\n"
    "    float dy = s.y - p.y;\n"
    "    float pull = s.w * expf(-(dx * dx + dy * dy) / (s.z * s.z + 0.001f));\n"
    "    return koi_f32_2_make(dx * pull, dy * pull);\n"
    "}\n"
    "\n"
    "koi_f32_4 kvg_effect_color(koi_f32_2 pixel, koi_f32_2 to_uv, koi_f32_4 color, int at)\n"
    "{\n"
    "    int v = at / 4;\n"
    "    koi_f32_4 head = koi_hook_load_f32_4(params, v);\n"
    "    koi_f32_2 o = koi_f32_2_make(0.0f, 0.0f);\n"
    "    for (int i = 0; i < 8; i++)\n"
    "    {\n"
    "        if (i >= (int)head.x) break;\n"
    "        o = koi_add(o, ripple(pixel, koi_hook_load_f32_4(params, v + 1 + i), head.z));\n"
    "    }\n"
    "    for (int i = 0; i < 3; i++)\n"
    "    {\n"
    "        if (i >= (int)head.y) break;\n"
    "        o = koi_add(o, lens(pixel, koi_hook_load_f32_4(params, v + 9 + i)));\n"
    "    }\n"
    "    float m = sqrtf(o.x * o.x + o.y * o.y);\n"
    "    if (m < 0.01f) return color;\n"
    "    koi_f32_2 from = koi_f32_2_make(pixel.x - o.x, pixel.y - o.y);\n"
    "    koi_f32_2 part = koi_f32_2_make(o.x * 0.12f, o.y * 0.12f);\n"
    "    koi_f32_4 r = koi_hook_sample_level(source, koi_mul(koi_add(from, part), to_uv), 0.0f);\n"
    "    koi_f32_4 g = koi_hook_sample_level(source, koi_mul(from, to_uv), 0.0f);\n"
    "    koi_f32_4 b = koi_hook_sample_level(source, koi_mul(koi_sub(from, part), to_uv), 0.0f);\n"
    "    float lift = 1.0f + fminf(m * 0.04f, 1.5f);\n"
    "    float a = fminf(fmaxf(fmaxf(r.w, g.w), b.w) * lift, 1.0f);\n"
    "    return koi_f32_4_make(fminf(r.x * lift, a), fminf(g.y * lift, a), fminf(b.z * lift, a), a);\n"
    "}\n";

// a ripple from (x, y): amp world units at its strongest, out at speed,
// gone after span seconds (the weakest one's place when they're all going)
static void wave_add(game * const g, const float x, const float y, const float amp, const float speed, const float span)
{
    int at = g->waves_n;
    if (at == MAX_WAVES)
    {
        float least = 1e30f;
        for (int i = 0; i < MAX_WAVES; i++)
        {
            const float u = 1.0f - g->waves[i].t / g->waves[i].span;
            const float left = g->waves[i].amp * u * u;
            if (left < least) least = left, at = i;
        }
        if (least > amp) return;
    }
    else g->waves_n++;
    g->waves[at] = (wave){ x, y, 0.0f, speed, amp, span };
}

static void waves_update(game * const g, const float dt)
{
    for (int i = 0; i < g->waves_n;)
    {
        g->waves[i].t += dt;
        if (g->waves[i].t >= g->waves[i].span)
        {
            g->waves[i] = g->waves[--g->waves_n];
            continue;
        }
        i++;
    }
}

/* ---- effects ---- */

static void sparks(game * const g, const float x, const float y, const int n, const int color, const float speed, const float span)
{
    for (int i = 0; i < n && g->particles_n < MAX_PARTICLES; i++)
    {
        const float a = rnd(g) * TAU, s = speed * (0.25f + 0.75f * sqrtf(rnd(g)));
        g->particles[g->particles_n++] = (particle){
            .x = x, .y = y, .vx = cosf(a) * s, .vy = sinf(a) * s,
            .life = span * rnd_range(g, 0.5f, 1.0f), .span = span, .width = rnd_range(g, 1.2f, 2.6f), .color = color,
        };
    }
}

static void ring_add(game * const g, const float x, const float y, const float r0, const float r1, const float span, const color3 c, const float width, const int bomb)
{
    if (g->rings_n >= MAX_RINGS) return;
    g->rings[g->rings_n++] = (ring){ x, y, r0, r1, 0.0f, span, width, c, bomb };
}

/* ---- enemies ---- */

static int enemy_add(game * const g, const kind k, const float x, const float y, const float warmup)
{
    if (g->enemies_n >= MAX_ENEMIES) return -1;
    enemy * const e = &g->enemies[g->enemies_n++];
    *e = (enemy){ .kind = k, .x = x, .y = y, .r = kind_radius[k], .hp = kind_hp[k], .warmup = warmup, .phase = rnd(g) * TAU };
    e->angle = rnd(g) * TAU;
    if (k == kind_dart)
    {
        // across the arena, roughly at the ship
        const float a = atan2f(g->y - y, g->x - x) + rnd_range(g, -0.6f, 0.6f);
        e->vx = cosf(a) * 230.0f, e->vy = sinf(a) * 230.0f;
    }
    if (k == kind_weaver) e->spin = rnd(g) < 0.5f ? -5.0f : 5.0f;
    if (k == kind_sink) e->spin = 1.2f;
    if (warmup > 0.0f) synth_play(synth_spawn, pan_of(x), k == kind_sink ? 0.5f : 1.0f + 0.15f * (float)k);
    return g->enemies_n - 1;
}

// somewhere in the arena, away from the ship
static void spawn_point(game * const g, float * const x, float * const y, const float margin)
{
    for (int tries = 0; tries < 16; tries++)
    {
        *x = rnd_range(g, margin, GAME_ARENA_W - margin);
        *y = rnd_range(g, margin, GAME_ARENA_H - margin);
        const float dx = *x - g->x, dy = *y - g->y;
        if (dx * dx + dy * dy > 300.0f * 300.0f) return;
    }
}

static int count_kind(const game * const g, const kind k)
{
    int n = 0;
    for (int i = 0; i < g->enemies_n; i++) n += g->enemies[i].kind == k;
    return n;
}

static void spawn_update(game * const g, const float dt)
{
    const float t = g->time;
    g->spawn_t -= dt;
    if (g->spawn_t <= 0.0f)
    {
        g->spawn_t = clampf(1.15f - t * 0.012f, 0.18f, 1.15f);
        // which, by how far the game's gone
        float weights[kind_n] = { 0 };
        weights[kind_drone] = 1.0f;
        if (t > 8.0f) weights[kind_dart] = 0.6f;
        if (t > 20.0f) weights[kind_weaver] = 0.5f;
        if (t > 35.0f) weights[kind_splitter] = 0.4f;
        if (t > 55.0f && count_kind(g, kind_sink) < 2) weights[kind_sink] = 0.08f;
        float total = 0.0f;
        for (int k = 0; k < kind_n; k++) total += weights[k];
        float pick = rnd(g) * total;
        kind chosen = kind_drone;
        for (int k = 0; k < kind_n; k++)
        {
            if (pick < weights[k])
            {
                chosen = (kind)k;
                break;
            }
            pick -= weights[k];
        }
        // (later, in twos and threes)
        const int n = 1 + (t > 30.0f && rnd(g) < 0.35f) + (t > 70.0f && rnd(g) < 0.3f);
        for (int i = 0; i < n; i++)
        {
            float x, y;
            spawn_point(g, &x, &y, 60.0f);
            enemy_add(g, chosen, x, y, SPAWN_WARMUP + 0.1f * (float)i);
        }
    }
    // now and then, a formation: from the corners, or a ring round the ship
    g->formation_t -= dt;
    if (g->formation_t <= 0.0f)
    {
        g->formation_t = rnd_range(g, 14.0f, 22.0f);
        const int count = 6 + (int)(t / 15.0f);
        if (rnd(g) < 0.5f)
        {
            for (int c = 0; c < 4; c++)
            {
                const float cx = c & 1 ? GAME_ARENA_W - 70.0f : 70.0f, cy = c & 2 ? GAME_ARENA_H - 70.0f : 70.0f;
                for (int i = 0; i < count / 4 + 1; i++) enemy_add(g, t > 30.0f && i % 3 == 2 ? kind_dart : kind_drone, cx + rnd_range(g, -40.0f, 40.0f), cy + rnd_range(g, -40.0f, 40.0f), SPAWN_WARMUP + 0.05f * (float)i);
            }
        }
        else
        {
            for (int i = 0; i < count; i++)
            {
                const float a = TAU * (float)i / (float)count;
                const float x = clampf(g->x + cosf(a) * 340.0f, 40.0f, GAME_ARENA_W - 40.0f);
                const float y = clampf(g->y + sinf(a) * 340.0f, 40.0f, GAME_ARENA_H - 40.0f);
                enemy_add(g, t > 25.0f && i % 2 ? kind_weaver : kind_drone, x, y, SPAWN_WARMUP + 0.3f);
            }
        }
    }
}

static void shard_drop(game * const g, const float x, const float y, const int n)
{
    for (int i = 0; i < n && g->shards_n < MAX_SHARDS; i++)
    {
        const float a = rnd(g) * TAU, s = rnd_range(g, 40.0f, 160.0f);
        g->shards[g->shards_n++] = (shard){ x, y, cosf(a) * s, sinf(a) * s, 8.0f };
    }
}

// an enemy ended: shot (scored, its shards dropped), or swept away
static void enemy_kill(game * const g, const int index, const int scored)
{
    enemy e = g->enemies[index];
    g->enemies[index] = g->enemies[--g->enemies_n];
    const int big = e.kind == kind_sink || e.kind == kind_splitter;
    sparks(g, e.x, e.y, e.kind == kind_sink ? 260 : big ? 90 : 55, (int)e.kind, e.kind == kind_sink ? 700.0f : 480.0f, e.kind == kind_sink ? 1.6f : 1.0f);
    sparks(g, e.x, e.y, 12, color_white, 300.0f, 0.5f);
    wave_add(g, e.x, e.y, e.kind == kind_sink ? 30.0f : big ? 16.0f : 10.0f, e.kind == kind_sink ? 650.0f : 480.0f, e.kind == kind_sink ? 1.3f : 0.8f);
    ring_add(g, e.x, e.y, e.r, e.kind == kind_sink ? 260.0f : 70.0f, e.kind == kind_sink ? 0.7f : 0.35f, kind_colors[e.kind], 3.0f, 0);
    synth_play(big ? synth_boom : synth_pop, pan_of(e.x), big ? 1.0f : rnd_range(g, 0.85f, 1.2f));
    if (e.kind == kind_sink) g->shake = fmaxf(g->shake, 10.0f);
    if (!scored) return;
    g->score += (long long)kind_score[e.kind] * g->multiplier;
    shard_drop(g, e.x, e.y, e.kind == kind_sink ? 12 : e.kind == kind_splitter ? 3 : 1 + (rnd(g) < 0.4f));
    if (e.kind == kind_splitter)
    {
        for (int i = 0; i < 3; i++)
        {
            const float a = e.angle + TAU * (float)i / 3.0f;
            const int m = enemy_add(g, kind_mini, e.x + cosf(a) * 10.0f, e.y + sinf(a) * 10.0f, 0.0f);
            if (m >= 0) g->enemies[m].vx = cosf(a) * 320.0f, g->enemies[m].vy = sinf(a) * 320.0f;
        }
    }
    if (g->score >= g->next_bomb_at)
    {
        if (g->bombs < MAX_BOMBS) g->bombs++;
        g->next_bomb_at += 100000;
    }
}

static void enemy_update(game * const g, enemy * const e, const float dt)
{
    e->t += dt;
    e->flash = fmaxf(0.0f, e->flash - dt * 6.0f);
    if (e->warmup > 0.0f)
    {
        e->warmup -= dt;
        return;
    }
    const float dx = g->x - e->x, dy = g->y - e->y;
    const float d = fmaxf(1.0f, sqrtf(dx * dx + dy * dy));
    // (the ship gone: they wander)
    const float tx = g->alive ? dx / d : cosf(e->phase + e->t * 0.5f), ty = g->alive ? dy / d : sinf(e->phase + e->t * 0.5f);
    switch (e->kind)
    {
    case kind_drone:
    {
        const float speed = 165.0f + 20.0f * sinf(e->t * 3.0f + e->phase);
        const float k = fminf(1.0f, 2.6f * dt);
        e->vx += (tx * speed - e->vx) * k;
        e->vy += (ty * speed - e->vy) * k;
        e->angle = atan2f(e->vy, e->vx);
    } break;
    case kind_dart:
    {
        const float s = sqrtf(e->vx * e->vx + e->vy * e->vy);
        const float want = fminf(400.0f, s + 25.0f * dt);
        if (s > 1.0f) e->vx *= want / s, e->vy *= want / s;
        e->angle = atan2f(e->vy, e->vx);
    } break;
    case kind_weaver:
    {
        // in, along a weave; away from shots coming close
        const float speed = 135.0f;
        float wx = tx * speed - ty * sinf(e->t * 4.0f + e->phase) * 120.0f;
        float wy = ty * speed + tx * sinf(e->t * 4.0f + e->phase) * 120.0f;
        for (int b = 0; b < g->bullets_n; b++)
        {
            const float bx = e->x - g->bullets[b].x, by = e->y - g->bullets[b].y;
            const float bd = bx * bx + by * by;
            if (bd < 90.0f * 90.0f && bd > 1.0f)
            {
                const float s = 9000.0f / bd;
                wx += bx * s, wy += by * s;
            }
        }
        const float k = fminf(1.0f, 4.0f * dt);
        e->vx += (wx - e->vx) * k;
        e->vy += (wy - e->vy) * k;
        e->angle += e->spin * dt;
    } break;
    case kind_splitter:
    {
        const float k = fminf(1.0f, 1.5f * dt);
        e->vx += (tx * 95.0f - e->vx) * k;
        e->vy += (ty * 95.0f - e->vy) * k;
        e->angle += 0.8f * dt;
    } break;
    case kind_mini:
    {
        const float k = fminf(1.0f, 1.8f * dt);
        const float wob = sinf(e->t * 9.0f + e->phase) * 90.0f;
        e->vx += (tx * 230.0f - ty * wob - e->vx) * k;
        e->vy += (ty * 230.0f + tx * wob - e->vy) * k;
        e->angle += 6.0f * dt;
    } break;
    case kind_sink:
    {
        // drifts; pulls the ship, enemies, shards, sparks and the grid in
        e->vx = cosf(e->t * 0.3f + e->phase) * 25.0f;
        e->vy = sinf(e->t * 0.4f + e->phase) * 25.0f;
        e->angle += e->spin * dt;
        if (g->alive && d < 420.0f)
        {
            const float f = 260.0f * (1.0f - d / 420.0f);
            g->vx -= dx / d * f * dt * 3.0f;
            g->vy -= dy / d * f * dt * 3.0f;
        }
    } break;
    default: break;
    }
    e->x += e->vx * dt;
    e->y += e->vy * dt;
    // the walls: darts glance off them, the rest are kept in
    if (e->x < e->r) e->x = e->r, e->vx = e->kind == kind_dart ? fabsf(e->vx) : e->vx;
    if (e->x > GAME_ARENA_W - e->r) e->x = GAME_ARENA_W - e->r, e->vx = e->kind == kind_dart ? -fabsf(e->vx) : e->vx;
    if (e->y < e->r) e->y = e->r, e->vy = e->kind == kind_dart ? fabsf(e->vy) : e->vy;
    if (e->y > GAME_ARENA_H - e->r) e->y = GAME_ARENA_H - e->r, e->vy = e->kind == kind_dart ? -fabsf(e->vy) : e->vy;
}

/* ---- the ship ---- */

static void ship_place(game * const g)
{
    g->x = 0.5f * GAME_ARENA_W;
    g->y = 0.5f * GAME_ARENA_H;
    g->vx = g->vy = 0.0f;
    g->angle = -0.5f * PI;
    g->alive = 1;
    g->invulnerable = 2.5f;
}

static void ship_die(game * const g)
{
    g->alive = 0;
    g->respawn = 2.0f;
    g->multiplier = 1;
    g->shake = 18.0f;
    sparks(g, g->x, g->y, 360, color_ship, 750.0f, 1.8f);
    sparks(g, g->x, g->y, 120, color_white, 500.0f, 1.2f);
    ring_add(g, g->x, g->y, 10.0f, 600.0f, 1.1f, palette[color_ship], 5.0f, 0);
    wave_add(g, g->x, g->y, 45.0f, 750.0f, 1.6f);
    synth_play(synth_die, pan_of(g->x), 1.0f);
    // everything else swept away with it
    while (g->enemies_n > 0) enemy_kill(g, g->enemies_n - 1, 0);
    g->bullets_n = 0;
    g->shards_n = 0;
    if (g->lives == 0)
    {
        g->state = state_over;
        g->state_t = 0.0f;
        if (g->score > g->best) g->best = g->score;
        return;
    }
    g->lives--;
}

static void bomb(game * const g)
{
    if (!g->alive || g->bombs == 0) return;
    g->bombs--;
    ring_add(g, g->x, g->y, 10.0f, 1900.0f, 0.9f, (color3){ 1.0f, 1.0f, 1.0f }, 8.0f, 1);
    ring_add(g, g->x, g->y, 10.0f, 1600.0f, 1.1f, palette[color_ship], 4.0f, 0);
    wave_add(g, g->x, g->y, 50.0f, 1500.0f, 1.3f);
    g->shake = 14.0f;
    synth_play(synth_bomb, pan_of(g->x), 1.0f);
}

static void new_game(game * const g)
{
    g->state = state_playing;
    g->state_t = 0.0f;
    g->time = 0.0f;
    g->lives = LIVES;
    g->bombs = BOMBS;
    g->score = 0;
    g->multiplier = 1;
    g->next_bomb_at = 100000;
    g->bullets_n = g->enemies_n = g->shards_n = 0;
    g->spawn_t = 1.0f;
    g->formation_t = 12.0f;
    ship_place(g);
    synth_play(synth_ready, 0.0f, 1.0f);
}

/* ---- the game ---- */

game * game_create(const unsigned seed)
{
    game * const g = (game *)calloc(1, sizeof(game));
    if (g == NULL) return NULL;
    g->rng = seed != 0u ? seed : 0x9e3779b9u;
    g->state = state_title;
    ship_place(g);
    return g;
}

void game_destroy(game * const g)
{
    if (g == NULL) return;
    for (int i = 0; i < MAX_TEXTS; i++)
    {
        if (g->texts[i] != NULL) scripz_text_deinit_alloc(g->texts[i], &mems_system_allocator);
    }
    kvg_delete_effect(g->warp);
    kvg_delete_shader(g->grid);
    kvg_delete_shader(g->shock);
    free(g);
}

const char * game_font_family(void)
{
    return "IBM Plex Mono";
}

int game_playing(const game * const g)
{
    return g->state == state_playing;
}

int game_score(const game * const g)
{
    return (int)g->score;
}

void game_update(game * const g, const game_input * const in, const float dt_in)
{
    const float dt = clampf(dt_in, 0.0f, 1.0f / 30.0f);
    g->clock += dt;
    g->state_t += dt;
    g->shake *= expf(-7.0f * dt);

    if (g->state == state_title || g->state == state_over)
    {
        if (in->start && g->state_t > 0.6f) new_game(g);
    }
    else if (in->pause)
    {
        g->state = g->state == state_paused ? state_playing : state_paused;
        g->state_t = 0.0f;
    }
    if (g->state == state_paused) return;

    // the grid, sparks, rings and shards go on (the title and game over, too)
    waves_update(g, dt);
    for (int i = 0; i < g->particles_n;)
    {
        particle * const p = &g->particles[i];
        p->life -= dt;
        if (p->life <= 0.0f)
        {
            *p = g->particles[--g->particles_n];
            continue;
        }
        const float drag = expf(-2.6f * dt);
        p->vx *= drag, p->vy *= drag;
        p->x += p->vx * dt, p->y += p->vy * dt;
        if (p->x < 0.0f || p->x > GAME_ARENA_W) p->vx = -p->vx * 0.6f, p->x = clampf(p->x, 0.0f, GAME_ARENA_W);
        if (p->y < 0.0f || p->y > GAME_ARENA_H) p->vy = -p->vy * 0.6f, p->y = clampf(p->y, 0.0f, GAME_ARENA_H);
        i++;
    }
    for (int i = 0; i < g->rings_n;)
    {
        ring * const r = &g->rings[i];
        r->t += dt;
        if (r->t >= r->span)
        {
            *r = g->rings[--g->rings_n];
            continue;
        }
        i++;
    }

    if (g->state == state_title)
    {
        // the title: the grid breathing under it
        if (rnd(g) < dt * 1.2f) wave_add(g, rnd_range(g, 100.0f, GAME_ARENA_W - 100.0f), rnd_range(g, 100.0f, GAME_ARENA_H - 100.0f), 12.0f, 360.0f, 1.6f);
        return;
    }
    if (g->state == state_over) return;

    g->time += dt;

    // the ship
    if (!g->alive)
    {
        g->respawn -= dt;
        if (g->respawn <= 0.0f) ship_place(g);
    }
    else
    {
        float mx = in->move_x, my = in->move_y;
        const float m = sqrtf(mx * mx + my * my);
        if (m > 1.0f) mx /= m, my /= m;
        const float k = 1.0f - expf(-12.0f * dt);
        g->vx += (mx * SHIP_SPEED - g->vx) * k;
        g->vy += (my * SHIP_SPEED - g->vy) * k;
        g->x = clampf(g->x + g->vx * dt, SHIP_RADIUS, GAME_ARENA_W - SHIP_RADIUS);
        g->y = clampf(g->y + g->vy * dt, SHIP_RADIUS, GAME_ARENA_H - SHIP_RADIUS);
        g->invulnerable = fmaxf(0.0f, g->invulnerable - dt);
        // its wake in the grid, and its exhaust
        if (m > 0.1f)
        {
            if (g->particles_n < MAX_PARTICLES && rnd(g) < 0.7f)
            {
                const float a = atan2f(-g->vy, -g->vx) + rnd_range(g, -0.3f, 0.3f), s = rnd_range(g, 120.0f, 260.0f);
                g->particles[g->particles_n++] = (particle){ g->x - cosf(g->angle) * 10.0f, g->y - sinf(g->angle) * 10.0f, cosf(a) * s, sinf(a) * s, 0.35f, 0.35f, 1.6f, color_shot };
            }
        }
        // aim and fire
        float ax = 0.0f, ay = 0.0f;
        if (in->aim == game_aim_point) ax = in->aim_x - g->x, ay = in->aim_y - g->y;
        else if (in->aim == game_aim_direction) ax = in->aim_x, ay = in->aim_y;
        const float am = sqrtf(ax * ax + ay * ay);
        if (am > 1e-3f) g->angle = atan2f(ay, ax);
        else if (m > 0.1f) g->angle = atan2f(g->vy, g->vx);
        g->fire_t -= dt;
        if (in->fire && g->fire_t <= 0.0f)
        {
            g->fire_t = FIRE_INTERVAL;
            const float c = cosf(g->angle), s = sinf(g->angle);
            for (int i = -1; i <= 1; i += 2)
            {
                if (g->bullets_n >= MAX_BULLETS) break;
                // (side by side and parallel, either side of the aim: both
                // hit what's aimed at, however far)
                g->bullets[g->bullets_n++] = (bullet){
                    g->x + c * 16.0f - s * 5.0f * (float)i, g->y + s * 16.0f + c * 5.0f * (float)i,
                    c * BULLET_SPEED, s * BULLET_SPEED, 1.1f,
                };
            }
            synth_play(synth_shoot, pan_of(g->x), rnd_range(g, 0.95f, 1.05f));
        }
        if (in->bomb) bomb(g);
    }

    // shots
    for (int i = 0; i < g->bullets_n;)
    {
        bullet * const b = &g->bullets[i];
        b->life -= dt;
        // (a sink bends shots near it)
        for (int e = 0; e < g->enemies_n; e++)
        {
            const enemy * const s = &g->enemies[e];
            if (s->kind != kind_sink || s->warmup > 0.0f) continue;
            const float dx = s->x - b->x, dy = s->y - b->y, d2 = dx * dx + dy * dy;
            if (d2 < 220.0f * 220.0f && d2 > 1.0f)
            {
                const float f = 900000.0f / d2;
                b->vx += dx / sqrtf(d2) * f * dt, b->vy += dy / sqrtf(d2) * f * dt;
            }
        }
        b->x += b->vx * dt;
        b->y += b->vy * dt;
        int gone = b->life <= 0.0f;
        if (b->x < 0.0f || b->x > GAME_ARENA_W || b->y < 0.0f || b->y > GAME_ARENA_H)
        {
            gone = 1;
            sparks(g, clampf(b->x, 0.0f, GAME_ARENA_W), clampf(b->y, 0.0f, GAME_ARENA_H), 6, color_shot, 260.0f, 0.4f);
            wave_add(g, clampf(b->x, 0.0f, GAME_ARENA_W), clampf(b->y, 0.0f, GAME_ARENA_H), 4.0f, 320.0f, 0.5f);
        }
        for (int e = 0; !gone && e < g->enemies_n; e++)
        {
            enemy * const en = &g->enemies[e];
            if (en->warmup > 0.0f) continue;
            const float dx = en->x - b->x, dy = en->y - b->y;
            if (dx * dx + dy * dy > (en->r + 4.0f) * (en->r + 4.0f)) continue;
            gone = 1;
            en->flash = 1.0f;
            if (--en->hp <= 0) enemy_kill(g, e, 1);
            else
            {
                sparks(g, b->x, b->y, 8, (int)en->kind, 260.0f, 0.4f);
                wave_add(g, b->x, b->y, 3.0f, 300.0f, 0.4f);
            }
        }
        if (gone)
        {
            g->bullets[i] = g->bullets[--g->bullets_n];
            continue;
        }
        i++;
    }

    // enemies: moved, kept apart a little, against the ship
    for (int i = 0; i < g->enemies_n; i++) enemy_update(g, &g->enemies[i], dt);
    for (int i = 0; i < g->enemies_n; i++)
    {
        enemy * const a = &g->enemies[i];
        if (a->warmup > 0.0f) continue;
        for (int j = i + 1; j < g->enemies_n; j++)
        {
            enemy * const b = &g->enemies[j];
            if (b->warmup > 0.0f) continue;
            const float dx = b->x - a->x, dy = b->y - a->y, r = a->r + b->r;
            const float d2 = dx * dx + dy * dy;
            if (d2 >= r * r || d2 < 1e-4f) continue;
            const float d = sqrtf(d2), push = (r - d) * 0.5f;
            a->x -= dx / d * push, a->y -= dy / d * push;
            b->x += dx / d * push, b->y += dy / d * push;
        }
        if (g->alive && g->invulnerable <= 0.0f)
        {
            const float dx = g->x - a->x, dy = g->y - a->y, r = a->r + SHIP_RADIUS * 0.75f;
            if (dx * dx + dy * dy < r * r)
            {
                ship_die(g);
                break;
            }
        }
    }

    // bombs' waves end what they pass
    for (int i = 0; i < g->rings_n; i++)
    {
        const ring * const r = &g->rings[i];
        if (!r->bomb) continue;
        const float radius = r->r0 + (r->r1 - r->r0) * (r->t / r->span);
        for (int e = 0; e < g->enemies_n;)
        {
            const float dx = g->enemies[e].x - r->x, dy = g->enemies[e].y - r->y;
            if (dx * dx + dy * dy < radius * radius)
            {
                enemy_kill(g, e, 1);
                continue;
            }
            e++;
        }
    }

    // shards: drift, fade, drawn in near the ship, picked up
    for (int i = 0; i < g->shards_n;)
    {
        shard * const s = &g->shards[i];
        s->life -= dt;
        const float dx = g->x - s->x, dy = g->y - s->y, d = sqrtf(dx * dx + dy * dy);
        if (g->alive && d < 150.0f && d > 1e-3f)
        {
            const float pull = 2400.0f * (1.0f - d / 150.0f) + 300.0f;
            s->vx += dx / d * pull * dt, s->vy += dy / d * pull * dt;
        }
        const float drag = expf(-2.0f * dt);
        s->vx *= drag, s->vy *= drag;
        s->x = clampf(s->x + s->vx * dt, 4.0f, GAME_ARENA_W - 4.0f);
        s->y = clampf(s->y + s->vy * dt, 4.0f, GAME_ARENA_H - 4.0f);
        if (g->alive && d < 22.0f)
        {
            g->multiplier = g->multiplier < 99 ? g->multiplier + 1 : 99;
            synth_play(synth_shard, pan_of(s->x), 1.0f + 0.02f * (float)g->multiplier);
            sparks(g, s->x, s->y, 5, color_shard, 160.0f, 0.3f);
            *s = g->shards[--g->shards_n];
            continue;
        }
        if (s->life <= 0.0f)
        {
            *s = g->shards[--g->shards_n];
            continue;
        }
        i++;
    }

    spawn_update(g, dt);
}

/* ---- the autopilot ---- */

void game_demo_input(const game * const g, game_input * const in)
{
    memset(in, 0, sizeof(*in));
    in->start = 1;
    // away from enemies near, toward the middle; at the nearest one
    float mx = (0.5f * GAME_ARENA_W - g->x) * 0.002f, my = (0.5f * GAME_ARENA_H - g->y) * 0.002f;
    float best = 1e30f, ax = 0.0f, ay = 0.0f;
    int close = 0;
    for (int i = 0; i < g->enemies_n; i++)
    {
        const enemy * const e = &g->enemies[i];
        const float dx = e->x - g->x, dy = e->y - g->y, d2 = dx * dx + dy * dy;
        if (d2 < best && e->warmup <= 0.0f) best = d2, ax = dx, ay = dy;
        if (d2 < 260.0f * 260.0f && d2 > 1.0f)
        {
            const float s = 26000.0f / d2;
            mx -= dx / sqrtf(d2) * s, my -= dy / sqrtf(d2) * s;
        }
        close += d2 < 70.0f * 70.0f && e->warmup <= 0.0f;
    }
    // (and circling, so it's never still)
    mx += cosf(g->clock * 0.7f) * 0.4f;
    my += sinf(g->clock * 0.7f) * 0.4f;
    in->move_x = mx, in->move_y = my;
    in->aim = game_aim_direction;
    in->aim_x = ax, in->aim_y = ay;
    in->fire = best < 1e29f;
    in->bomb = close > 1;
}

/* ---- drawing ---- */

// the world's place on the screen: the arena (and its border) fit in it,
// under the score's line
typedef struct view
{
    float scale, x, y;
} view;

static view view_of(const game * const g, const float width, const float height)
{
    const float top = 0.06f * height;
    const float scale = fminf(width / (GAME_ARENA_W + 60.0f), (height - top) / (GAME_ARENA_H + 50.0f));
    view v = { scale, 0.5f * (width - GAME_ARENA_W * scale), top + 0.5f * (height - top - GAME_ARENA_H * scale) };
    if (g->shake > 0.05f)
    {
        // (screen shake, the same each frame for a clock)
        v.x += sinf(g->clock * 91.0f) * g->shake * scale;
        v.y += cosf(g->clock * 77.0f) * g->shake * scale;
    }
    return v;
}

void game_screen_to_world(const game * const g, const float width, const float height, const float x, const float y, float * const wx, float * const wy)
{
    const view v = view_of(g, width, height);
    *wx = (x - v.x) / v.scale;
    *wy = (y - v.y) / v.scale;
}

static void stroke_style(const float width, const kvg_color color)
{
    kvg_set_fill(kvg_fill_none);
    kvg_set_stroke(&(kvg_stroke){ .width = width, .join = kvg_join_round, .start_cap = kvg_cap_round, .end_cap = kvg_cap_round });
    kvg_set_stroke_color(color);
}

static void fill_style(const kvg_color color)
{
    kvg_set_stroke(&(kvg_stroke){ .width = 0.0f });
    kvg_set_fill(kvg_fill_non_zero);
    kvg_set_fill_color(color);
}

// a closed polygon, n points
static void polygon(const float * const xy, const int n)
{
    kvg_begin_path();
    kvg_move_to(xy[0], xy[1]);
    for (int i = 1; i < n; i++) kvg_line_to(xy[2 * i], xy[2 * i + 1]);
    kvg_close();
    kvg_end_path();
}

static void circle(const float x, const float y, const float r)
{
    const float k = 0.5522847f * r;
    kvg_begin_path();
    kvg_move_to(x + r, y);
    kvg_cubic_to(x + r, y + k, x + k, y + r, x, y + r);
    kvg_cubic_to(x - k, y + r, x - r, y + k, x - r, y);
    kvg_cubic_to(x - r, y - k, x - k, y - r, x, y - r);
    kvg_cubic_to(x + k, y - r, x + r, y - k, x + r, y);
    kvg_close();
    kvg_end_path();
}

static void regular(const float r, const int sides, const float turn)
{
    float xy[2 * 12];
    for (int i = 0; i < sides; i++)
    {
        const float a = turn + TAU * (float)i / (float)sides;
        xy[2 * i] = cosf(a) * r, xy[2 * i + 1] = sinf(a) * r;
    }
    polygon(xy, sides);
}

static void star(const float r0, const float r1, const int points)
{
    float xy[2 * 16];
    for (int i = 0; i < 2 * points; i++)
    {
        const float a = PI * (float)i / (float)points, r = i & 1 ? r1 : r0;
        xy[2 * i] = cosf(a) * r, xy[2 * i + 1] = sinf(a) * r;
    }
    polygon(xy, 2 * points);
}

// the ship's outline, pointing along +x
static void ship_shape(void)
{
    static const float xy[] = { 19.0f, 0.0f, -6.0f, -13.0f, -11.0f, -10.0f, -4.0f, 0.0f, -11.0f, 10.0f, -6.0f, 13.0f };
    polygon(xy, 6);
}

// the grid, straight (the warp bends it): fainter lines, and every fourth
// brighter
static void draw_grid_lines(const float px)
{
    for (int major = 0; major < 2; major++)
    {
        kvg_begin_path();
        for (int i = 0; i < GRID_W; i++)
        {
            if ((i % 4 == 0) != major) continue;
            kvg_move_to((float)i * GRID_STEP, 0.0f);
            kvg_line_to((float)i * GRID_STEP, GAME_ARENA_H);
        }
        for (int j = 0; j < GRID_H; j++)
        {
            if ((j % 4 == 0) != major) continue;
            kvg_move_to(0.0f, (float)j * GRID_STEP);
            kvg_line_to(GAME_ARENA_W, (float)j * GRID_STEP);
        }
        kvg_set_fill(kvg_fill_none);
        kvg_set_stroke(&(kvg_stroke){ .width = (major ? 1.5f : 1.1f) * px, .start_cap = kvg_cap_butt, .end_cap = kvg_cap_butt });
        kvg_set_stroke_color(major ? rgba(0.3f, 0.42f, 0.9f, 0.7f) : rgba(0.2f, 0.28f, 0.66f, 0.5f));
        kvg_end_path();
    }
}

// the grid, in a layer the warp filters, its ripples and sinks in pixels
static void draw_grid(game * const g, const view v, const float px)
{
    if (g->warp == NULL && !g->warp_failed)
    {
        kvg_effect_error error;
        if (kvg_create_effect(warp_source, &g->warp, &error) != kvg_ok)
        {
            fprintf(stderr, "neon: the grid's warp: %d:%d: %s (the grid stays straight)\n", error.line, error.column, error.message);
            g->warp = NULL;
            g->warp_failed = 1;
        }
    }
    if (g->warp != NULL)
    {
        // the counts and the band, the ripples, then the first two sinks
        float p[4 + 4 * (MAX_WAVES + MAX_LENSES)] = { 0.0f };
        for (int i = 0; i < g->waves_n; i++)
        {
            const wave * const w = &g->waves[i];
            const float k = 1.0f - w->t / w->span;
            float * const u = &p[4 + 4 * i];
            u[0] = v.x + w->x * v.scale, u[1] = v.y + w->y * v.scale;
            u[2] = w->speed * w->t * v.scale, u[3] = w->amp * k * k * v.scale;
        }
        int lens_n = 0;
        // the ship's gravity: always there, a little pull breathing with the clock
        if (g->alive)
        {
            const float breath = 1.0f + 0.08f * sinf(g->clock * 2.2f);
            float * const u = &p[4 + 4 * MAX_WAVES];
            u[0] = v.x + g->x * v.scale, u[1] = v.y + g->y * v.scale, u[2] = 95.0f * v.scale * breath, u[3] = 0.22f;
            lens_n++;
        }
        for (int i = 0; i < g->enemies_n && lens_n < MAX_LENSES; i++)
        {
            const enemy * const e = &g->enemies[i];
            if (e->kind != kind_sink || e->warmup > 0.0f) continue;
            const float pulse = 1.0f + 0.15f * sinf(g->clock * 5.0f + (float)i);
            float * const u = &p[4 + 4 * (MAX_WAVES + lens_n++)];
            u[0] = v.x + e->x * v.scale, u[1] = v.y + e->y * v.scale, u[2] = 150.0f * v.scale * pulse, u[3] = 0.32f;
        }
        p[0] = (float)g->waves_n, p[1] = (float)lens_n, p[2] = 26.0f * v.scale;
        kvg_push_layer();
        kvg_set_layer_filter(&(kvg_filter){
            .kind = kvg_filter_effect, .amount = 64.0f * v.scale, .effect = g->warp, .params = p, .params_n = (kvg_u32)(sizeof(p) / sizeof(*p))
        });
    }
    kvg_push_scope();
    kvg_translate(v.x, v.y);
    kvg_scale_uniform(v.scale);
    // the grid's shader (lines as paths where shaders don't run: the CPU)
    if (g->grid == NULL && !g->grid_failed && kvg_get_backend() != kvg_backend_cpu)
    {
        kvg_effect_error error;
        if (kvg_create_coverage_shader(grid_source, &g->grid, &error) != kvg_ok)
        {
            fprintf(stderr, "neon: the grid's shader: %d:%d: %s (lines instead)\n", error.line, error.column, error.message);
            g->grid = NULL;
            g->grid_failed = 1;
        }
    }
    if (g->shock == NULL && !g->shock_failed && kvg_get_backend() != kvg_backend_cpu)
    {
        kvg_effect_error error;
        if (kvg_create_coverage_shader(shock_source, &g->shock, &error) != kvg_ok)
        {
            fprintf(stderr, "neon: the rings' shader: %d:%d: %s (stroked instead)\n", error.line, error.column, error.message);
            g->shock = NULL;
            g->shock_failed = 1;
        }
    }
    if (g->grid != NULL)
    {
        // the minor lines, then the major: each its color, lit up around
        // the ship (a gradient out from it) while it lives
        static const struct { float every, width; float base[4], lit[4]; } kinds[2] = {
            { 1.0f, 1.1f, { 0.2f, 0.28f, 0.66f, 0.5f }, { 0.5f, 0.9f, 1.0f, 1.0f } },
            { 4.0f, 1.5f, { 0.3f, 0.42f, 0.9f, 0.7f }, { 0.8f, 1.0f, 1.0f, 1.0f } },
        };
        for (int k = 0; k < 2; k++)
        {
            const float lines[8] = { GRID_STEP, kinds[k].every, kinds[k].width, 0.0f, GAME_ARENA_W, GAME_ARENA_H, 0.0f, 0.0f };
            const float * const b = kinds[k].base;
            const float * const l = kinds[k].lit;
            kvg_set_stroke(&(kvg_stroke){ .width = 0.0f });
            kvg_set_fill(kvg_fill_non_zero);
            if (g->alive)
            {
                kvg_color_stop stops[3] = {
                    { 0.0f, rgba(l[0], l[1], l[2], l[3]) },
                    { 0.35f, rgba(0.5f * (l[0] + b[0]), 0.5f * (l[1] + b[1]), 0.5f * (l[2] + b[2]), 0.5f * (l[3] + b[3])) },
                    { 1.0f, rgba(b[0], b[1], b[2], b[3]) },
                };
                kvg_set_fill_radial_gradient(&(kvg_radial_gradient){
                    .stops = { .len = 3, .stops = stops },
                    .start_center = { g->x, g->y }, .start_radius = 0.0f,
                    .end_center = { g->x, g->y }, .end_radius = 380.0f,
                });
            }
            else kvg_set_fill_color(rgba(b[0], b[1], b[2], b[3]));
            // (room for the edges' lines' outer halves)
            kvg_draw_coverage(&(kvg_coverage){
                .shader = g->grid, .x = -4.0f * px, .y = -4.0f * px, .width = GAME_ARENA_W + 8.0f * px, .height = GAME_ARENA_H + 8.0f * px,
                .params = lines, .params_n = 8u,
            });
        }
    }
    else draw_grid_lines(px);
    kvg_pop_scope();
    if (g->warp != NULL) kvg_pop_layer();
}

static void draw_enemy(const game * const g, const enemy * const e)
{
    const color3 c = kind_colors[e->kind];
    kvg_push_scope();
    kvg_translate(e->x, e->y);
    if (e->warmup > 0.0f)
    {
        // arriving: its outline growing in, blinking
        const float u = 1.0f - e->warmup / SPAWN_WARMUP;
        kvg_scale_uniform(0.3f + 0.7f * u);
        kvg_set_object_opacity(0.35f + 0.5f * (sinf(e->t * 30.0f) > 0.0f));
    }
    kvg_rotate(e->angle);
    const kvg_color line = e->flash > 0.0f ? rgba(1.0f, 1.0f, 1.0f, 1.0f) : tint(c, 1.0f);
    switch (e->kind)
    {
    case kind_drone:
    {
        static const float xy[] = { 15.0f, 0.0f, 0.0f, -9.0f, -11.0f, 0.0f, 0.0f, 9.0f };
        fill_style(tint(c, 0.18f));
        polygon(xy, 4);
        stroke_style(2.4f, line);
        polygon(xy, 4);
        kvg_begin_path();
        kvg_move_to(-11.0f, 0.0f);
        kvg_line_to(15.0f, 0.0f);
        kvg_end_path();
    } break;
    case kind_dart:
    {
        static const float outer[] = { 16.0f, 0.0f, -11.0f, -10.0f, -5.0f, 0.0f, -11.0f, 10.0f };
        fill_style(tint(c, 0.2f));
        polygon(outer, 4);
        stroke_style(2.4f, line);
        polygon(outer, 4);
    } break;
    case kind_weaver:
        fill_style(tint(c, 0.15f));
        star(16.0f, 5.5f, 4);
        stroke_style(2.2f, line);
        star(16.0f, 5.5f, 4);
        kvg_rotate(PI / 4.0f);
        stroke_style(1.4f, tint(c, 0.7f));
        star(8.0f, 3.0f, 4);
        break;
    case kind_splitter:
    case kind_mini:
    {
        const float r = e->kind == kind_mini ? 9.0f : 18.0f;
        fill_style(tint(c, 0.16f));
        regular(r, 6, 0.0f);
        stroke_style(e->kind == kind_mini ? 1.8f : 2.4f, line);
        regular(r, 6, 0.0f);
        if (e->kind == kind_splitter)
        {
            stroke_style(1.4f, tint(c, 0.6f));
            regular(r * 0.5f, 6, PI / 6.0f);
            // its hits left: arcs
            for (int i = 0; i < e->hp; i++)
            {
                kvg_begin_path();
                const float a = TAU * (float)i / 3.0f;
                kvg_move_to(cosf(a) * r * 0.78f, sinf(a) * r * 0.78f);
                kvg_line_to(cosf(a + 0.6f) * r * 0.78f, sinf(a + 0.6f) * r * 0.78f);
                kvg_end_path();
            }
        }
    } break;
    case kind_sink:
    {
        const float pulse = 1.0f + 0.08f * sinf(e->t * 6.0f);
        fill_style(tint(c, 0.12f));
        circle(0.0f, 0.0f, e->r * pulse);
        stroke_style(3.0f, line);
        circle(0.0f, 0.0f, e->r * pulse);
        // spiral arms, turning
        stroke_style(1.6f, tint(c, 0.75f));
        for (int arm = 0; arm < 3; arm++)
        {
            kvg_begin_path();
            for (int s = 0; s <= 12; s++)
            {
                const float u = (float)s / 12.0f;
                const float a = TAU * (float)arm / 3.0f + u * 2.4f;
                const float r = e->r * pulse * (0.15f + 0.8f * u);
                if (s == 0) kvg_move_to(cosf(a) * r, sinf(a) * r);
                else kvg_line_to(cosf(a) * r, sinf(a) * r);
            }
            kvg_end_path();
        }
        // its health: a ring round it
        const float health = (float)e->hp / (float)kind_hp[kind_sink];
        stroke_style(2.0f, tint(c, 0.5f));
        kvg_begin_path();
        kvg_move_to(e->r + 8.0f, 0.0f);
        for (int s = 1; s <= 32; s++)
        {
            const float a = TAU * health * (float)s / 32.0f;
            kvg_line_to(cosf(a) * (e->r + 8.0f), sinf(a) * (e->r + 8.0f));
        }
        kvg_end_path();
    } break;
    default: break;
    }
    kvg_pop_scope();
}

// the world: everything that glows (drawn twice: its glow, then sharp)
static void draw_world(const game * const g, const float px)
{
    // the arena's edge
    const float hue = 0.5f + 0.5f * sinf(g->clock * 0.4f);
    stroke_style(3.0f * px, rgba(0.3f + 0.3f * hue, 0.6f, 1.0f, 0.9f));
    kvg_begin_path();
    kvg_move_to(0.0f, 0.0f);
    kvg_line_to(GAME_ARENA_W, 0.0f);
    kvg_line_to(GAME_ARENA_W, GAME_ARENA_H);
    kvg_line_to(0.0f, GAME_ARENA_H);
    kvg_close();
    kvg_end_path();

    // rings
    for (int i = 0; i < g->rings_n; i++)
    {
        const ring * const r = &g->rings[i];
        const float u = r->t / r->span;
        const float radius = r->r0 + (r->r1 - r->r0) * (1.0f - (1.0f - u) * (1.0f - u));
        const float width = r->width * (1.0f - 0.5f * u);
        const kvg_color c = tint(r->color, 0.9f * (1.0f - u));
        if (g->shock != NULL)
        {
            // (its wake a third of the way in, at most 120 across)
            const float params[5] = { r->x, r->y, radius, width, fminf(0.35f * radius, 120.0f) };
            const float reach = radius + width;
            fill_style(c);
            kvg_draw_coverage(&(kvg_coverage){
                .shader = g->shock, .x = r->x - reach, .y = r->y - reach, .width = 2.0f * reach, .height = 2.0f * reach,
                .params = params, .params_n = 5u,
            });
        }
        else
        {
            stroke_style(width, c);
            circle(r->x, r->y, radius);
        }
    }

    // shards
    for (int i = 0; i < g->shards_n; i++)
    {
        const shard * const s = &g->shards[i];
        // (blinking out at the end)
        if (s->life < 2.0f && sinf(s->life * 25.0f) < 0.0f) continue;
        kvg_push_scope();
        kvg_translate(s->x, s->y);
        kvg_rotate(g->clock * 3.0f + (float)i);
        stroke_style(1.8f, tint(palette[color_shard], 1.0f));
        static const float xy[] = { 6.0f, 0.0f, 0.0f, -4.0f, -6.0f, 0.0f, 0.0f, 4.0f };
        polygon(xy, 4);
        kvg_pop_scope();
    }

    // sparks: one path a color, a line along each one's motion
    for (int c = 0; c < color_n; c++)
    {
        int any = 0;
        for (int i = 0; i < g->particles_n; i++)
        {
            const particle * const p = &g->particles[i];
            if (p->color != c) continue;
            if (!any)
            {
                stroke_style(2.0f, tint(palette[c], 1.0f));
                kvg_begin_path();
                any = 1;
            }
            // (a streak as long as its speed, shrinking as it fades; at
            // least a dot)
            const float k = 0.035f * fminf(1.0f, p->life / p->span * 1.5f);
            float lx = p->vx * k, ly = p->vy * k;
            if (lx * lx + ly * ly < 2.0f) lx = 1.5f, ly = 0.0f;
            kvg_move_to(p->x, p->y);
            kvg_line_to(p->x - lx, p->y - ly);
        }
        if (any) kvg_end_path();
    }

    // enemies
    for (int i = 0; i < g->enemies_n; i++) draw_enemy(g, &g->enemies[i]);

    // shots
    if (g->bullets_n > 0)
    {
        stroke_style(3.0f, tint(palette[color_shot], 1.0f));
        kvg_begin_path();
        for (int i = 0; i < g->bullets_n; i++)
        {
            const bullet * const b = &g->bullets[i];
            kvg_move_to(b->x, b->y);
            kvg_line_to(b->x - b->vx * 0.018f, b->y - b->vy * 0.018f);
        }
        kvg_end_path();
    }

    // the ship (blinking while it can't be hit)
    if (g->alive && (g->state == state_playing || g->state == state_paused) && (g->invulnerable <= 0.0f || sinf(g->invulnerable * 28.0f) > -0.3f))
    {
        kvg_push_scope();
        kvg_translate(g->x, g->y);
        kvg_rotate(g->angle);
        fill_style(tint(palette[color_ship], 0.25f));
        ship_shape();
        stroke_style(2.6f, rgba(0.85f, 0.97f, 1.0f, 1.0f));
        ship_shape();
        kvg_pop_scope();
    }
}

// text set in the game's font, laid out now (a slot of the frame's)
static void say(game * const g, const float size, const float x, const float y, const kvg_anchor anchor, const kvg_color color, const char * const format, ...)
{
    if (g->texts_n >= MAX_TEXTS) return;
    char s[160];
    va_list args;
    va_start(args, format);
    vsnprintf(s, sizeof(s), format, args);
    va_end(args);
    scripz_text ** const text = &g->texts[g->texts_n++];
    if (*text == NULL && scripz_text_init_alloc(text, 4096, &mems_system_allocator) != scripz_ok)
    {
        *text = NULL;
        return;
    }
    scripz_api * const sz = kvg_get_text_builder();
    scripz_begin(sz, *text);
    scripz_set_family(sz, game_font_family());
    scripz_set_size(sz, size);
    scripz_write(sz, s);
    if (scripz_end(sz) != scripz_ok || scripz_text_flow(*text, 0.0f) != scripz_ok) return;
    kvg_set_stroke(&(kvg_stroke){ .width = 0.0f });
    kvg_set_fill(kvg_fill_non_zero);
    kvg_set_fill_color(color);
    kvg_draw_text(*text, x, y, anchor, scripz_align_left);
}

// a number with thousands' commas
static const char * grouped(long long n, char * const out)
{
    char digits[32];
    snprintf(digits, sizeof(digits), "%lld", n < 0 ? -n : n);
    const int len = (int)strlen(digits);
    int o = 0;
    if (n < 0) out[o++] = '-';
    for (int i = 0; i < len; i++)
    {
        out[o++] = digits[i];
        if ((len - i - 1) % 3 == 0 && i != len - 1) out[o++] = ',';
    }
    out[o] = '\0';
    return out;
}

static void draw_hud(game * const g, const float width, const float height)
{
    const float s = height / 900.0f;
    char a[48], b[48];
    const float y = 0.03f * height;
    if (g->state != state_title)
    {
        say(g, 26.0f * s, 24.0f * s, y, kvg_anchor_center_left, rgba(0.85f, 0.95f, 1.0f, 1.0f), "%s", grouped(g->score, a));
        say(g, 20.0f * s, 24.0f * s + 230.0f * s, y, kvg_anchor_center_left, tint(palette[color_shard], 1.0f), "x%d", g->multiplier);
        say(g, 14.0f * s, 0.5f * width, y, kvg_anchor_center, rgba(0.5f, 0.6f, 0.8f, 1.0f), "BEST %s", grouped(g->best > g->score ? g->best : g->score, b));
        // lives as ships, bombs as rings
        for (int i = 0; i < g->lives; i++)
        {
            kvg_push_scope();
            kvg_translate(width - (30.0f + 34.0f * (float)i) * s, y);
            kvg_scale_uniform(0.8f * s);
            kvg_rotate(-0.5f * PI);
            stroke_style(2.4f, rgba(0.85f, 0.97f, 1.0f, 1.0f));
            ship_shape();
            kvg_pop_scope();
        }
        for (int i = 0; i < g->bombs; i++)
        {
            stroke_style(2.2f * s, rgba(1.0f, 0.9f, 0.5f, 1.0f));
            circle(width - (30.0f + 34.0f * (float)i) * s - 150.0f * s, y, 9.0f * s);
        }
    }
    const float cx = 0.5f * width, cy = 0.5f * height;
    if (g->state == state_title)
    {
        say(g, 96.0f * s, cx, cy - 90.0f * s, kvg_anchor_center, rgba(0.6f, 0.95f, 1.0f, 1.0f), "LUMEN SWARM");
        if (fmodf(g->clock, 1.2f) < 0.8f)
        {
            say(g, 24.0f * s, cx, cy + 20.0f * s, kvg_anchor_center, rgba(1.0f, 0.95f, 0.6f, 1.0f), "click, press a key, or Start");
        }
        say(g, 16.0f * s, cx, cy + 90.0f * s, kvg_anchor_center, rgba(0.55f, 0.65f, 0.85f, 1.0f), "move WASD   aim mouse   fire click   bomb space   pause esc");
        say(g, 16.0f * s, cx, cy + 118.0f * s, kvg_anchor_center, rgba(0.55f, 0.65f, 0.85f, 1.0f), "gamepad: sticks move and aim (and fire), bumpers bomb, start pauses");
        if (g->best > 0) say(g, 18.0f * s, cx, cy + 170.0f * s, kvg_anchor_center, rgba(0.7f, 1.0f, 0.4f, 1.0f), "best %s", grouped(g->best, a));
    }
    else if (g->state == state_over)
    {
        say(g, 72.0f * s, cx, cy - 60.0f * s, kvg_anchor_center, rgba(1.0f, 0.4f, 0.5f, 1.0f), "GAME OVER");
        say(g, 30.0f * s, cx, cy + 10.0f * s, kvg_anchor_center, rgba(0.85f, 0.95f, 1.0f, 1.0f), "%s", grouped(g->score, a));
        if (g->state_t > 0.6f && fmodf(g->clock, 1.2f) < 0.8f)
        {
            say(g, 20.0f * s, cx, cy + 70.0f * s, kvg_anchor_center, rgba(1.0f, 0.95f, 0.6f, 1.0f), "click, press R, or Start to play again");
        }
    }
    else if (g->state == state_paused)
    {
        say(g, 56.0f * s, cx, cy, kvg_anchor_center, rgba(0.85f, 0.95f, 1.0f, 1.0f), "PAUSED");
    }
}

void game_draw(game * const g, const float width, const float height)
{
    g->texts_n = 0;
    const view v = view_of(g, width, height);
    // (a pixel's width, in world units)
    const float px = 1.0f / v.scale;

    // the night behind, darker at the edges
    kvg_color_stop night[2] = { { 0.0f, rgba(0.03f, 0.04f, 0.09f, 1.0f) }, { 1.0f, rgba(0.0f, 0.0f, 0.02f, 1.0f) } };
    kvg_set_stroke(&(kvg_stroke){ .width = 0.0f });
    kvg_set_fill(kvg_fill_non_zero);
    kvg_set_fill_radial_gradient(&(kvg_radial_gradient){
        .stops = { .len = 2, .stops = night },
        .start_center = { 0.5f * width, 0.5f * height }, .start_radius = 0.0f,
        .end_center = { 0.5f * width, 0.5f * height }, .end_radius = 0.75f * fmaxf(width, height),
    });
    kvg_draw_rect(0.0f, 0.0f, width, height);

    draw_grid(g, v, px);
    // the glow: the world blurred, screened over (then it, sharp)
    kvg_push_layer();
    kvg_set_layer_filter(&(kvg_filter){ .kind = kvg_filter_blur, .amount = 7.0f * v.scale });
    kvg_set_layer_mix(kvg_mix_screen);
    kvg_push_scope();
    kvg_translate(v.x, v.y);
    kvg_scale_uniform(v.scale);
    draw_world(g, px);
    kvg_pop_scope();
    kvg_pop_layer();
    kvg_push_scope();
    kvg_translate(v.x, v.y);
    kvg_scale_uniform(v.scale);
    draw_world(g, px);
    kvg_pop_scope();

    // dimmed under the title, game over and the pause
    if (g->state != state_playing)
    {
        kvg_set_stroke(&(kvg_stroke){ .width = 0.0f });
        kvg_set_fill(kvg_fill_non_zero);
        kvg_set_fill_color(rgba(0.0f, 0.0f, 0.02f, g->state == state_paused ? 0.45f : 0.35f));
        kvg_draw_rect(0.0f, 0.0f, width, height);
    }
    draw_hud(g, width, height);
}
