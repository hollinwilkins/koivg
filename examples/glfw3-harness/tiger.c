// The SVG scenes: an SVG of filled and stroked paths (the Ghostscript tiger,
// or any like it given with --svg; and Paris 30k) loaded once into commands
// and drawn each frame. Both default to tests/assets/svg's copies. Understands: <path> d (M L H V C S Q T A Z,
// relative too), fill and stroke (#rgb, #rrggbb, none), stroke-width,
// fill-opacity and opacity (a fill's alpha), and transform="matrix(...)" on
// paths and <g>s (baked into the points; arcs keep their radii). <g>s pass
// on fill and transform. Its size is --svg-size's, else the viewBox's, else
// its points' bounds.

#include "scenes.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { tiger_move, tiger_line, tiger_cubic, tiger_quad, tiger_arc, tiger_close };

typedef struct tiger_path
{
    kvg_size first, len; // its ops
    kvg_bool fill, stroke;
    kvg_color fill_color, stroke_color;
    float stroke_width;
} tiger_path;

typedef struct tiger_op
{
    int op;
    float v[7];
} tiger_op;

typedef struct svg_doc
{
    const char * file;
    tiger_op * ops;
    kvg_size ops_n, ops_cap;
    tiger_path * paths;
    kvg_size paths_n, paths_cap;
    float size;
    float x0, y0;     // the drawing's top left
    float size_given; // --svg-size (Paris: its own), else 0
    int state;        // 0 unloaded, 1 loaded, -1 failed
    kvg_cache_state * winds; // its fills as wind shapes (cached, kept)
} svg_doc;

static svg_doc tiger_doc = { .file = "tests/assets/svg/Ghostscript_Tiger.svg", .size = 200.0f };
// (no viewBox: its size is its own)
static svg_doc paris_doc = { .file = "tests/assets/svg/paris-30k.svg", .size = 200.0f, .size_given = 1096.25f };

void harness_set_svg(const char * const path)
{
    tiger_doc.file = path;
}

void harness_set_svg_size(const float size)
{
    tiger_doc.size_given = size;
}

static tiger_op * tiger_add(svg_doc * const d, const int op)
{
    if (d->ops_n == d->ops_cap)
    {
        d->ops_cap = d->ops_cap ? d->ops_cap * 2 : 1024;
        d->ops = realloc(d->ops, d->ops_cap * sizeof(tiger_op));
    }
    tiger_op * const o = &d->ops[d->ops_n++];
    memset(o, 0, sizeof(*o));
    o->op = op;
    return o;
}

// an attribute's value in the tag [tag, end), or NULL
static const char * tiger_attr(const char * const tag, const char * const end, const char * const name, size_t * const len)
{
    const size_t n = strlen(name);
    for (const char * p = tag; p + n + 2 < end; p++)
    {
        if ((p == tag || isspace((unsigned char)p[-1])) && strncmp(p, name, n) == 0 && p[n] == '=' && p[n + 1] == '"')
        {
            const char * const v = p + n + 2;
            const char * const q = memchr(v, '"', (size_t)(end - v));
            if (q == NULL) return NULL;
            *len = (size_t)(q - v);
            return v;
        }
    }
    return NULL;
}

static int tiger_hex(const char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 0;
}

// #rgb or #rrggbb (sRGB), else none
static kvg_bool tiger_color(const char * const v, const size_t len, kvg_color * const color)
{
    if (v == NULL || len < 4 || v[0] != '#') return kvg_false;
    int r, g, b;
    if (len == 4)
    {
        r = tiger_hex(v[1]) * 17;
        g = tiger_hex(v[2]) * 17;
        b = tiger_hex(v[3]) * 17;
    }
    else
    {
        r = tiger_hex(v[1]) * 16 + tiger_hex(v[2]);
        g = tiger_hex(v[3]) * 16 + tiger_hex(v[4]);
        b = tiger_hex(v[5]) * 16 + tiger_hex(v[6]);
    }
    *color = kvg_color_srgba8((kvg_u8)r, (kvg_u8)g, (kvg_u8)b, 255);
    return kvg_true;
}

// the next number of path data at *p (separators skipped); 0 at its end
static int tiger_number(const char ** const p, const char * const end, float * const out)
{
    const char * s = *p;
    while (s < end && (isspace((unsigned char)*s) || *s == ',')) s++;
    if (s >= end) return 0;
    const char * q = s;
    if (*q == '-' || *q == '+') q++;
    int digits = 0, dot = 0;
    while (q < end && (isdigit((unsigned char)*q) || (*q == '.' && !dot)))
    {
        if (*q == '.') dot = 1;
        else digits = 1;
        q++;
    }
    if (!digits) return 0;
    if (q < end && (*q == 'e' || *q == 'E'))
    {
        const char * e = q + 1;
        if (e < end && (*e == '-' || *e == '+')) e++;
        if (e < end && isdigit((unsigned char)*e))
        {
            while (e < end && isdigit((unsigned char)*e)) e++;
            q = e;
        }
    }
    char buf[64];
    const size_t n = (size_t)(q - s) < sizeof(buf) - 1 ? (size_t)(q - s) : sizeof(buf) - 1;
    memcpy(buf, s, n);
    buf[n] = 0;
    *out = strtof(buf, NULL);
    *p = q;
    return 1;
}

// an arc flag: one digit, separators optional
static int tiger_flag(const char ** const p, const char * const end, float * const out)
{
    const char * s = *p;
    while (s < end && (isspace((unsigned char)*s) || *s == ',')) s++;
    if (s >= end || (*s != '0' && *s != '1')) return 0;
    *out = (float)(*s - '0');
    *p = s + 1;
    return 1;
}

static void tiger_parse_d(svg_doc * const d, const char * p, const char * const end)
{
    float cx = 0, cy = 0, sx = 0, sy = 0; // the pen, the subpath's start
    float lx = 0, ly = 0;                 // the last control point
    char cmd = 0, last = 0;
    for (;;)
    {
        while (p < end && (isspace((unsigned char)*p) || *p == ',')) p++;
        if (p >= end) break;
        if (isalpha((unsigned char)*p)) cmd = *p++;
        else if (cmd == 'M') cmd = 'L';
        else if (cmd == 'm') cmd = 'l';
        const int rel = islower((unsigned char)cmd);
        const float ox = rel ? cx : 0, oy = rel ? cy : 0;
        float v[7];
        switch (toupper((unsigned char)cmd))
        {
            case 'M':
            {
                if (!tiger_number(&p, end, &v[0]) || !tiger_number(&p, end, &v[1])) return;
                cx = sx = v[0] + ox;
                cy = sy = v[1] + oy;
                tiger_op * const o = tiger_add(d, tiger_move);
                o->v[0] = cx, o->v[1] = cy;
            } break;
            case 'L': case 'H': case 'V':
            {
                const char c = (char)toupper((unsigned char)cmd);
                if (!tiger_number(&p, end, &v[0])) return;
                if (c == 'L' && !tiger_number(&p, end, &v[1])) return;
                if (c == 'L') { cx = v[0] + ox; cy = v[1] + oy; }
                else if (c == 'H') cx = v[0] + ox;
                else cy = v[0] + oy;
                tiger_op * const o = tiger_add(d, tiger_line);
                o->v[0] = cx, o->v[1] = cy;
            } break;
            case 'C': case 'S':
            {
                const kvg_bool smooth = toupper((unsigned char)cmd) == 'S';
                float x1, y1;
                if (smooth)
                {
                    const kvg_bool after = toupper((unsigned char)last) == 'C' || toupper((unsigned char)last) == 'S';
                    x1 = after ? 2 * cx - lx : cx;
                    y1 = after ? 2 * cy - ly : cy;
                }
                else
                {
                    if (!tiger_number(&p, end, &v[0]) || !tiger_number(&p, end, &v[1])) return;
                    x1 = v[0] + ox, y1 = v[1] + oy;
                }
                for (int i = 2; i < 6; i++) if (!tiger_number(&p, end, &v[i])) return;
                tiger_op * const o = tiger_add(d, tiger_cubic);
                o->v[0] = x1, o->v[1] = y1;
                o->v[2] = lx = v[2] + ox, o->v[3] = ly = v[3] + oy;
                o->v[4] = cx = v[4] + ox, o->v[5] = cy = v[5] + oy;
            } break;
            case 'Q': case 'T':
            {
                const kvg_bool smooth = toupper((unsigned char)cmd) == 'T';
                float x1, y1;
                if (smooth)
                {
                    const kvg_bool after = toupper((unsigned char)last) == 'Q' || toupper((unsigned char)last) == 'T';
                    x1 = after ? 2 * cx - lx : cx;
                    y1 = after ? 2 * cy - ly : cy;
                }
                else
                {
                    if (!tiger_number(&p, end, &v[0]) || !tiger_number(&p, end, &v[1])) return;
                    x1 = v[0] + ox, y1 = v[1] + oy;
                }
                if (!tiger_number(&p, end, &v[2]) || !tiger_number(&p, end, &v[3])) return;
                tiger_op * const o = tiger_add(d, tiger_quad);
                o->v[0] = lx = x1, o->v[1] = ly = y1;
                o->v[2] = cx = v[2] + ox, o->v[3] = cy = v[3] + oy;
            } break;
            case 'A':
            {
                if (!tiger_number(&p, end, &v[0]) || !tiger_number(&p, end, &v[1]) || !tiger_number(&p, end, &v[2]) ||
                    !tiger_flag(&p, end, &v[3]) || !tiger_flag(&p, end, &v[4]) ||
                    !tiger_number(&p, end, &v[5]) || !tiger_number(&p, end, &v[6])) return;
                tiger_op * const o = tiger_add(d, tiger_arc);
                o->v[0] = v[0], o->v[1] = v[1], o->v[2] = v[2] * 3.14159265f / 180.0f;
                o->v[3] = v[3], o->v[4] = v[4];
                o->v[5] = cx = v[5] + ox, o->v[6] = cy = v[6] + oy;
            } break;
            case 'Z':
            {
                tiger_add(d, tiger_close);
                cx = sx, cy = sy;
            } break;
            default: return;
        }
        last = cmd;
    }
}

static void tiger_identity(float * const m)
{
    m[0] = 1.0f, m[1] = 0.0f, m[2] = 0.0f, m[3] = 1.0f, m[4] = 0.0f, m[5] = 0.0f;
}

static kvg_bool tiger_is_identity(const float * const m)
{
    return m[0] == 1.0f && m[1] == 0.0f && m[2] == 0.0f && m[3] == 1.0f && m[4] == 0.0f && m[5] == 0.0f;
}

// m = m * matrix(...) (the attribute's other transform kinds are ignored)
static void tiger_transform(float * const m, const char * const v, const size_t len)
{
    const char * const end = v + len;
    const char * p = v;
    while (p < end && isspace((unsigned char)*p)) p++;
    if ((size_t)(end - p) < 7 || strncmp(p, "matrix(", 7) != 0)
    {
        fprintf(stderr, "glfw3-harness: svg transform \"%.*s\" ignored (only matrix)\n", (int)len, v);
        return;
    }
    p += 7;
    float t[6];
    for (int i = 0; i < 6; i++) if (!tiger_number(&p, end, &t[i])) return;
    const float r[6] = {
        m[0] * t[0] + m[2] * t[1], m[1] * t[0] + m[3] * t[1],
        m[0] * t[2] + m[2] * t[3], m[1] * t[2] + m[3] * t[3],
        m[0] * t[4] + m[2] * t[5] + m[4], m[1] * t[4] + m[3] * t[5] + m[5],
    };
    memcpy(m, r, sizeof(r));
}

static void tiger_point(const float * const m, float * const x, float * const y)
{
    const float px = *x, py = *y;
    *x = m[0] * px + m[2] * py + m[4];
    *y = m[1] * px + m[3] * py + m[5];
}

// a path's ops through m (exact for lines and curves; arcs keep their radii)
static void tiger_bake(svg_doc * const d, const float * const m, const kvg_size first, const kvg_size n)
{
    for (kvg_size i = first; i < first + n; i++)
    {
        tiger_op * const o = &d->ops[i];
        switch (o->op)
        {
            case tiger_move: case tiger_line: tiger_point(m, &o->v[0], &o->v[1]); break;
            case tiger_quad: tiger_point(m, &o->v[0], &o->v[1]); tiger_point(m, &o->v[2], &o->v[3]); break;
            case tiger_cubic: for (int k = 0; k < 6; k += 2) tiger_point(m, &o->v[k], &o->v[k + 1]); break;
            case tiger_arc: tiger_point(m, &o->v[5], &o->v[6]); break;
            default: break;
        }
    }
}

// no viewBox: the size and top left from the points' bounds
static void tiger_bounds(svg_doc * const d)
{
    float x0 = INFINITY, y0 = INFINITY, x1 = -INFINITY, y1 = -INFINITY;
    for (kvg_size i = 0; i < d->ops_n; i++)
    {
        const tiger_op * const o = &d->ops[i];
        const int points = o->op == tiger_cubic ? 3 : o->op == tiger_quad ? 2 : o->op == tiger_close ? 0 : 1;
        for (int k = 0; k < points; k++)
        {
            const float x = o->op == tiger_arc ? o->v[5] : o->v[2 * k];
            const float y = o->op == tiger_arc ? o->v[6] : o->v[2 * k + 1];
            x0 = fminf(x0, x), y0 = fminf(y0, y), x1 = fmaxf(x1, x), y1 = fmaxf(y1, y);
        }
    }
    if (x0 > x1) return;
    d->x0 = x0;
    d->y0 = y0;
    d->size = fmaxf(x1 - x0, y1 - y0);
}

static int tiger_load(svg_doc * const d)
{
    if (d->state != 0) return d->state > 0;
    d->state = -1;
    FILE * const f = fopen(d->file, "rb");
    if (f == NULL)
    {
        fprintf(stderr, "glfw3-harness: no %s (the tiger's: --svg FILE)\n", d->file);
        return 0;
    }
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char * const text = malloc((size_t)n + 1);
    if (fread(text, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(text); return 0; }
    fclose(f);
    text[n] = 0;

    size_t len;
    kvg_bool has_view_box = kvg_false;
    const char * const svg = strstr(text, "<svg");
    if (svg != NULL)
    {
        const char * const svg_end = strchr(svg, '>');
        const char * const vb = svg_end ? tiger_attr(svg, svg_end, "viewBox", &len) : NULL;
        float x, y, w, h;
        if (vb != NULL && sscanf(vb, "%f %f %f %f", &x, &y, &w, &h) == 4)
        {
            d->size = fmaxf(w, h);
            d->x0 = x;
            d->y0 = y;
            has_view_box = kvg_true;
        }
    }
    // <g>s: their fill and transform, inherited
    enum { depth_max = 32 };
    struct { kvg_bool fill; kvg_color color; float m[6]; } groups[depth_max];
    int depth = 0;
    groups[0].fill = kvg_true;
    groups[0].color = kvg_color_srgba8(0, 0, 0, 255);
    tiger_identity(groups[0].m);
    for (const char * p = strchr(text, '<'); p != NULL; p = strchr(p + 1, '<'))
    {
        const char * const end = strchr(p, '>');
        if (end == NULL) break;
        if (strncmp(p, "</g", 3) == 0)
        {
            if (depth > 0) depth--;
            continue;
        }
        const kvg_bool is_g = strncmp(p, "<g", 2) == 0 && (isspace((unsigned char)p[2]) || p[2] == '>');
        const kvg_bool is_path = strncmp(p, "<path", 5) == 0;
        if (!is_g && !is_path) continue;

        // this element's fill, alpha and transform
        kvg_bool fill = groups[depth].fill;
        kvg_color color = groups[depth].color;
        const char * v = tiger_attr(p, end, "fill", &len);
        if (v != NULL) fill = tiger_color(v, len, &color);
        float m[6];
        memcpy(m, groups[depth].m, sizeof(m));
        v = tiger_attr(p, end, "transform", &len);
        if (v != NULL) tiger_transform(m, v, len);

        if (is_g)
        {
            if (end[-1] == '/' || depth + 1 >= depth_max) continue;
            depth++;
            groups[depth].fill = fill;
            groups[depth].color = color;
            memcpy(groups[depth].m, m, sizeof(m));
            continue;
        }

        if (d->paths_n == d->paths_cap)
        {
            d->paths_cap = d->paths_cap ? d->paths_cap * 2 : 256;
            d->paths = realloc(d->paths, d->paths_cap * sizeof(tiger_path));
        }
        tiger_path * const path = &d->paths[d->paths_n++];
        memset(path, 0, sizeof(*path));
        float alpha = 1.0f;
        v = tiger_attr(p, end, "fill-opacity", &len);
        if (v != NULL) alpha *= strtof(v, NULL);
        v = tiger_attr(p, end, "opacity", &len);
        if (v != NULL) alpha *= strtof(v, NULL);
        color.c[3] *= alpha;
        path->fill = fill;
        path->fill_color = color;
        v = tiger_attr(p, end, "stroke", &len);
        path->stroke = tiger_color(v, len, &path->stroke_color);
        v = tiger_attr(p, end, "stroke-width", &len);
        path->stroke_width = v != NULL ? strtof(v, NULL) : 1.0f;
        path->first = d->ops_n;
        v = tiger_attr(p, end, "d", &len);
        if (v != NULL) tiger_parse_d(d, v, v + len);
        path->len = d->ops_n - path->first;
        if (!tiger_is_identity(m)) tiger_bake(d, m, path->first, path->len);
    }
    if (d->size_given > 0.0f)
    {
        d->size = d->size_given;
        d->x0 = d->y0 = 0.0f;
    }
    else if (!has_view_box) tiger_bounds(d);
    free(text);
    d->state = d->paths_n > 0 ? 1 : -1;
    return d->state > 0;
}

static void tiger_commands(const svg_doc * const d, const tiger_path * const path)
{
    for (kvg_size i = path->first; i < path->first + path->len; i++)
    {
        const tiger_op * const o = &d->ops[i];
        switch (o->op)
        {
            case tiger_move: kvg_move_to(o->v[0], o->v[1]); break;
            case tiger_line: kvg_line_to(o->v[0], o->v[1]); break;
            case tiger_cubic: kvg_cubic_to(o->v[0], o->v[1], o->v[2], o->v[3], o->v[4], o->v[5]); break;
            case tiger_quad: kvg_quad_to(o->v[0], o->v[1], o->v[2], o->v[3]); break;
            case tiger_arc: kvg_arc_to(o->v[5], o->v[6], o->v[0], o->v[1], o->v[2], o->v[3] != 0.0f, o->v[4] != 0.0f); break;
            case tiger_close: kvg_close(); break;
        }
    }
}

// the drawing with its top left at (x, y), size pixels across; fills as wind
// shapes (cached, kept), else as paths
static void tiger_draw(svg_doc * const d, const float x, const float y, const float size, const float angle, const kvg_bool winds)
{
    if (winds && d->winds == NULL) d->winds = calloc(d->paths_n, sizeof(kvg_cache_state));
    kvg_push_scope();
    kvg_translate(x + size * 0.5f, y + size * 0.5f);
    kvg_rotate(angle);
    kvg_scale_uniform(size / d->size);
    kvg_translate(-d->x0 - d->size * 0.5f, -d->y0 - d->size * 0.5f);
    for (kvg_size i = 0; i < d->paths_n; i++)
    {
        const tiger_path * const path = &d->paths[i];
        if (path->fill)
        {
            kvg_set_fill(kvg_fill_non_zero);
            kvg_set_fill_color(path->fill_color);
        }
        else kvg_set_fill(kvg_fill_none);
        const kvg_stroke stroke = {
            .width = path->stroke ? path->stroke_width : 0.0f,
            .join = kvg_join_miter,
            .miter_limit = 4.0f,
        };
        kvg_set_stroke(&stroke);
        if (path->stroke) kvg_set_stroke_color(path->stroke_color);
        if (winds && path->fill)
        {
            const kvg_stroke none = { .width = 0.0f };
            kvg_set_stroke(&none);
            if (kvg_cache_fill(kvg_cache_wind, 1.0f, &d->winds[i]))
            {
                tiger_commands(d, path);
                kvg_end_path();
            }
            kvg_draw_cache(&(kvg_cache){ .state = &d->winds[i] });
            if (!path->stroke) continue;
            kvg_set_fill(kvg_fill_none);
            kvg_set_stroke(&stroke);
        }
        kvg_begin_path();
        tiger_commands(d, path);
        kvg_end_path();
    }
    kvg_pop_scope();
}

// one tiger filling the target
static void scene_tiger(const float t)
{
    (void)t;
    if (!tiger_load(&tiger_doc)) return;
    tiger_draw(&tiger_doc, 0.0f, 0.0f, HARNESS_SIZE, 0.0f, kvg_false);
}

// the tiger turning about its centre (0.5 rad a second), filling the
// target: a frame's coverage never a last frame's (no cache keeps it)
static void scene_tiger_spin(const float t)
{
    if (!tiger_load(&tiger_doc)) return;
    tiger_draw(&tiger_doc, 0.0f, 0.0f, HARNESS_SIZE, t * 0.5f, kvg_false);
}

// the tiger recorded once as a scene (its viewBox from (0, 0) to (size, size)),
// appended for each of the sixteen
static kvg_scene * tiger_scene;

// sixteen tigers, turning
static void scene_tigers(const float t)
{
    if (!tiger_load(&tiger_doc)) return;
    const float d = tiger_doc.size;
    if (tiger_scene == KVG_NULL)
    {
        if (kvg_begin_scene() != kvg_ok) return;
        tiger_draw(&tiger_doc, 0.0f, 0.0f, d, 0.0f, kvg_false);
        if (kvg_end_scene_alloc(KVG_NULL, &mems_system_allocator, &tiger_scene) != kvg_ok) return;
    }
    const float size = HARNESS_SIZE / 4.0f;
    for (int i = 0; i < 16; i++)
    {
        kvg_push_scope();
        kvg_translate((float)(i % 4) * size + size * 0.5f, (float)(i / 4) * size + size * 0.5f);
        kvg_rotate(t * 0.5f + (float)i * 0.3f);
        kvg_scale_uniform(size / d);
        kvg_translate(-d * 0.5f, -d * 0.5f);
        kvg_draw_scene(tiger_scene);
        kvg_pop_scope();
    }
}

// one tiger inside a layer at almost full opacity: all of it coarse
static void scene_tiger_layer(const float t)
{
    (void)t;
    if (!tiger_load(&tiger_doc)) return;
    kvg_push_layer();
    kvg_set_layer_opacity(0.99f);
    tiger_draw(&tiger_doc, 0.0f, 0.0f, HARNESS_SIZE, 0.0f, kvg_false);
    kvg_pop_layer();
}

// one tiger, its fills wind shapes (built once, then drawn from the bundle)
static void scene_tiger_winds(const float t)
{
    (void)t;
    if (!tiger_load(&tiger_doc)) return;
    tiger_draw(&tiger_doc, 0.0f, 0.0f, HARNESS_SIZE, 0.0f, kvg_true);
}

// Paris 30k (a map: about 30k paths, many abutting), filling the target
static void scene_paris(const float t)
{
    (void)t;
    if (!tiger_load(&paris_doc)) return;
    tiger_draw(&paris_doc, 0.0f, 0.0f, HARNESS_SIZE, 0.0f, kvg_false);
}

// an SVG recorded once as a scene (in its own units), drawn filling the
// target each frame
static void svg_scene_draw(svg_doc * const doc, kvg_scene ** const scene)
{
    if (!tiger_load(doc)) return;
    if (*scene == KVG_NULL)
    {
        if (kvg_begin_scene() != kvg_ok) return;
        tiger_draw(doc, 0.0f, 0.0f, doc->size, 0.0f, kvg_false);
        if (kvg_end_scene_alloc(KVG_NULL, &mems_system_allocator, scene) != kvg_ok) return;
    }
    kvg_push_scope();
    kvg_scale_uniform(HARNESS_SIZE / doc->size);
    kvg_draw_scene(*scene);
    kvg_pop_scope();
}

static kvg_scene * tiger_once, * paris_once;

static void scene_tiger_scene(const float t)
{
    (void)t;
    svg_scene_draw(&tiger_doc, &tiger_once);
}

static void scene_paris_scene(const float t)
{
    (void)t;
    svg_scene_draw(&paris_doc, &paris_once);
}

const harness_scene harness_tiger_scenes[] = {
    { "tiger", "the Ghostscript tiger (--svg), filling the target", scene_tiger },
    { "tiger-spin", "the tiger turning about its centre, filling the target", scene_tiger_spin },
    { "tigers", "sixteen tigers, turning", scene_tigers },
    { "tiger-layer", "the tiger in a layer (all of it coarse)", scene_tiger_layer },
    { "tiger-winds", "the tiger's fills as cached wind shapes", scene_tiger_winds },
    { "paris", "Paris 30k, filling the target", scene_paris },
    { "tiger-scene", "the tiger recorded once as a scene, drawn filling the target", scene_tiger_scene },
    { "paris-scene", "Paris 30k recorded once as a scene, drawn filling the target", scene_paris_scene },
};
const int harness_tiger_scenes_n = (int)(sizeof(harness_tiger_scenes) / sizeof(harness_tiger_scenes[0]));
