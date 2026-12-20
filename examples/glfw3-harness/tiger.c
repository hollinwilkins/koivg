// The tiger scenes: an SVG of filled and stroked paths (the Ghostscript
// tiger, given with --svg) loaded once into commands and drawn each frame.
// Understands what the tiger uses: <path> d (M L H V C S Q T A Z, relative
// too), fill and stroke (#rgb, #rrggbb, none) and stroke-width; paths
// without a fill aren't filled (the tiger's group says fill="none").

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

static const char * tiger_file;
static tiger_op * tiger_ops;
static kvg_size tiger_ops_n, tiger_ops_cap;
static tiger_path * tiger_paths;
static kvg_size tiger_paths_n, tiger_paths_cap;
static float tiger_size = 200.0f;
static int tiger_state; // 0 unloaded, 1 loaded, -1 failed

void harness_set_svg(const char * const path)
{
    tiger_file = path;
}

static tiger_op * tiger_add(const int op)
{
    if (tiger_ops_n == tiger_ops_cap)
    {
        tiger_ops_cap = tiger_ops_cap ? tiger_ops_cap * 2 : 1024;
        tiger_ops = realloc(tiger_ops, tiger_ops_cap * sizeof(tiger_op));
    }
    tiger_op * const o = &tiger_ops[tiger_ops_n++];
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

static void tiger_parse_d(const char * p, const char * const end)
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
                tiger_op * const o = tiger_add(tiger_move);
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
                tiger_op * const o = tiger_add(tiger_line);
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
                tiger_op * const o = tiger_add(tiger_cubic);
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
                tiger_op * const o = tiger_add(tiger_quad);
                o->v[0] = lx = x1, o->v[1] = ly = y1;
                o->v[2] = cx = v[2] + ox, o->v[3] = cy = v[3] + oy;
            } break;
            case 'A':
            {
                if (!tiger_number(&p, end, &v[0]) || !tiger_number(&p, end, &v[1]) || !tiger_number(&p, end, &v[2]) ||
                    !tiger_flag(&p, end, &v[3]) || !tiger_flag(&p, end, &v[4]) ||
                    !tiger_number(&p, end, &v[5]) || !tiger_number(&p, end, &v[6])) return;
                tiger_op * const o = tiger_add(tiger_arc);
                o->v[0] = v[0], o->v[1] = v[1], o->v[2] = v[2] * 3.14159265f / 180.0f;
                o->v[3] = v[3], o->v[4] = v[4];
                o->v[5] = cx = v[5] + ox, o->v[6] = cy = v[6] + oy;
            } break;
            case 'Z':
            {
                tiger_add(tiger_close);
                cx = sx, cy = sy;
            } break;
            default: return;
        }
        last = cmd;
    }
}

static int tiger_load(void)
{
    if (tiger_state != 0) return tiger_state > 0;
    tiger_state = -1;
    if (tiger_file == NULL)
    {
        fprintf(stderr, "glfw3-harness: the tiger scenes need --svg FILE (the Ghostscript tiger)\n");
        return 0;
    }
    FILE * const f = fopen(tiger_file, "rb");
    if (f == NULL) return 0;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char * const text = malloc((size_t)n + 1);
    if (fread(text, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(text); return 0; }
    fclose(f);
    text[n] = 0;

    size_t len;
    const char * const svg = strstr(text, "<svg");
    if (svg != NULL)
    {
        const char * const svg_end = strchr(svg, '>');
        const char * const vb = svg_end ? tiger_attr(svg, svg_end, "viewBox", &len) : NULL;
        float x, y, w, h;
        if (vb != NULL && sscanf(vb, "%f %f %f %f", &x, &y, &w, &h) == 4) tiger_size = fmaxf(w, h);
    }
    for (const char * p = strstr(text, "<path"); p != NULL; p = strstr(p + 5, "<path"))
    {
        const char * const end = strchr(p, '>');
        if (end == NULL) break;
        if (tiger_paths_n == tiger_paths_cap)
        {
            tiger_paths_cap = tiger_paths_cap ? tiger_paths_cap * 2 : 256;
            tiger_paths = realloc(tiger_paths, tiger_paths_cap * sizeof(tiger_path));
        }
        tiger_path * const path = &tiger_paths[tiger_paths_n++];
        memset(path, 0, sizeof(*path));
        const char * v = tiger_attr(p, end, "fill", &len);
        path->fill = tiger_color(v, len, &path->fill_color);
        v = tiger_attr(p, end, "stroke", &len);
        path->stroke = tiger_color(v, len, &path->stroke_color);
        v = tiger_attr(p, end, "stroke-width", &len);
        path->stroke_width = v != NULL ? strtof(v, NULL) : 1.0f;
        path->first = tiger_ops_n;
        v = tiger_attr(p, end, "d", &len);
        if (v != NULL) tiger_parse_d(v, v + len);
        path->len = tiger_ops_n - path->first;
    }
    free(text);
    tiger_state = tiger_paths_n > 0 ? 1 : -1;
    return tiger_state > 0;
}

static void tiger_commands(const tiger_path * const path)
{
    for (kvg_size i = path->first; i < path->first + path->len; i++)
    {
        const tiger_op * const o = &tiger_ops[i];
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

// fills as wind shapes (cached, kept), else as paths
static kvg_cache_state * tiger_winds;

// the tiger with its top left at (x, y), size pixels across
static void tiger_draw(const float x, const float y, const float size, const float angle, const kvg_bool winds)
{
    kvg_push_scope();
    kvg_translate(x + size * 0.5f, y + size * 0.5f);
    kvg_rotate(angle);
    kvg_scale_uniform(size / tiger_size);
    kvg_translate(-tiger_size * 0.5f, -tiger_size * 0.5f);
    for (kvg_size i = 0; i < tiger_paths_n; i++)
    {
        const tiger_path * const path = &tiger_paths[i];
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
            if (kvg_cache_fill(kvg_cache_wind, 1.0f, &tiger_winds[i]))
            {
                tiger_commands(path);
                kvg_end_path();
            }
            kvg_draw_cache(&(kvg_cache){ .state = &tiger_winds[i] });
            if (!path->stroke) continue;
            kvg_set_fill(kvg_fill_none);
            kvg_set_stroke(&stroke);
        }
        kvg_begin_path();
        tiger_commands(path);
        kvg_end_path();
    }
    kvg_pop_scope();
}

// one tiger filling the target
static void scene_tiger(const float t)
{
    (void)t;
    if (!tiger_load()) return;
    tiger_draw(0.0f, 0.0f, HARNESS_SIZE, 0.0f, kvg_false);
}

// sixteen tigers, turning
static void scene_tigers(const float t)
{
    if (!tiger_load()) return;
    for (int i = 0; i < 16; i++)
    {
        const float size = HARNESS_SIZE / 4.0f;
        tiger_draw((float)(i % 4) * size, (float)(i / 4) * size, size, t * 0.5f + (float)i * 0.3f, kvg_false);
    }
}

// one tiger inside a layer at almost full opacity: all of it coarse
static void scene_tiger_layer(const float t)
{
    (void)t;
    if (!tiger_load()) return;
    kvg_push_layer();
    kvg_set_layer_opacity(0.99f);
    tiger_draw(0.0f, 0.0f, HARNESS_SIZE, 0.0f, kvg_false);
    kvg_pop_layer();
}

// one tiger, its fills wind shapes (built once, then drawn from the bundle)
static void scene_tiger_winds(const float t)
{
    (void)t;
    if (!tiger_load()) return;
    if (tiger_winds == NULL) tiger_winds = calloc(tiger_paths_n, sizeof(kvg_cache_state));
    tiger_draw(0.0f, 0.0f, HARNESS_SIZE, 0.0f, kvg_true);
}

const harness_scene harness_tiger_scenes[] = {
    { "tiger", "the Ghostscript tiger (--svg), filling the target", scene_tiger },
    { "tigers", "sixteen tigers, turning", scene_tigers },
    { "tiger-layer", "the tiger in a layer (all of it coarse)", scene_tiger_layer },
    { "tiger-winds", "the tiger's fills as cached wind shapes", scene_tiger_winds },
};
const int harness_tiger_scenes_n = (int)(sizeof(harness_tiger_scenes) / sizeof(harness_tiger_scenes[0]));
