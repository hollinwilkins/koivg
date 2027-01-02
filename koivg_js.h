// koivg_js.h: koivg's drawing API in JavaScript (QuickJS, quickjs-ng's).
//
// A native module (kvgjs_module: "koivg", say) of koivg's scopes, layers,
// transforms, paths, fills and strokes (colors and gradients), rects,
// blurs (rounded rects and shadows) and rect clips:
//
//     import * as kvg from "koivg";
//     kvg.setFillColor(kvg.hex(0xe6783c));
//     kvg.beginPath(); kvg.moveTo(10, 10); kvg.lineTo(90, 40); kvg.endPath();
//
// Calls draw at once (in a koivg frame), or, while a recording is set
// (kvgjs_record), are recorded into it: drawn later by kvgjs_replay, as
// often as wanted. Two recordings equal (kvgjs_recording_equal) draw the
// same. A replay ends what it left open (scopes, layers, clips, a path).
//
// Colors are arrays, [r, g, b, a] (koivg's: linear, a 1 if left out):
// kvg.srgba(r, g, b, a) and kvg.hex(0xrrggbb, a) make them from sRGB's
// (decoded, unless kvgjs_set_srgb says koivg works in sRGB's values).
// Gradients' stops are [[offset, color], ...] (at most KVGJS_MAX_STOPS).
// Angles are radians. The module's functions, as koivg's:
//
//     pushScope() popScope() pushLayer() popLayer() setLayerOpacity(o)
//     setObjectOpacity(o) translate(x, y) scale(x, y = x) rotate(radians)
//     setFill(FILL_NONE | FILL_NON_ZERO | FILL_EVEN_ODD) setFillColor(color)
//     setFillLinearGradient(x0, y0, x1, y1, stops, { extend, interpolation })
//     setFillRadialGradient(x0, y0, r0, x1, y1, r1, stops, { extend, interpolation })
//     setFillSweepGradient(cx, cy, startAngle, endAngle, stops, { extend, interpolation })
//     setStroke(width | { width, join, miterLimit, startCap, endCap, dashes, dashOffset })
//     setStrokeColor(color) setStrokeLinearGradient(...) setStrokeRadialGradient(...)
//     setStrokeSweepGradient(...)
//     setFillFreeformGradient(spec) setStrokeFreeformGradient(spec): spec
//       { mode (FREEFORM_SMOOTH | FREEFORM_SHEPARD), interpolation, power,
//       points: [{ at: [x, y], color, spread }], paths: [{ guide, along
//       (ALONG_FRACTION | ALONG_DISTANCE), colors: [[at, color], ...],
//       spreads: [[at, spread], ...] }] } (koivg's kvg_freeform_gradient)
//     beginGuidePath() endGuidePath() (a guide path: path commands between;
//       endGuidePath gives its handle, a freeform path's guide: in a
//       recording, the recording's own, good wherever it's replayed; -1 an
//       empty one's)
//     beginPath() endPath() moveTo(x, y) lineTo(x, y) quadTo(x1, y1, x, y)
//     cubicTo(x1, y1, x2, y2, x, y) arcTo(x, y, rx, ry, rotation, large, sweep)
//     svgPath(d) (SVG path data as path commands: kvg_svg_path's)
//     close() drawRectangle(w, h) drawSquare(w) drawEllipse(rx, ry)
//     drawCircle(r) (at the pen, in a path) drawRect(x, y, w, h)
//     drawBlur(x, y, w, h, radius = 0 | [4 radii], stddev = 0.5, { invert })
//     clipRect(x, y, w, h) popClip()
//     setHitId(id) (the scope's draws' hit id: 1 to 65535, 0 none)
//     setHitOnly(bool) (the scope's draws hit tested, not drawn)
//
// and constants: FILL_*, JOIN_BEVEL/MITER/ROUND, CAP_BUTT/SQUARE/ROUND,
// EXTEND_PAD/REPEAT/REFLECT, INTERPOLATION_LINEAR/SRGB/OKLAB/OKLCH.
//
// Use: kvgjs_init in a context (before its modules load), kvgjs_module in
// its module loader for the name chosen, kvgjs_deinit before the context
// is freed. Define KOIVG_JS_IMPLEMENTATION in one file (after koivg.h).

#ifndef KOIVG_JS_H
#define KOIVG_JS_H

#include <stddef.h>
#include "koivg.h"
#include "quickjs.h"

#ifndef KVGJS_MAX_STOPS
#   define KVGJS_MAX_STOPS 32
#endif
// a stroke's dashes ([on, off, ...] lengths) at most
#ifndef KVGJS_MAX_DASHES
#   define KVGJS_MAX_DASHES 16
#endif
// a freeform gradient's points and paths at most, and a recording's guide paths
#ifndef KVGJS_MAX_FREEFORM_POINTS
#   define KVGJS_MAX_FREEFORM_POINTS 1024
#endif
#ifndef KVGJS_MAX_FREEFORM_PATHS
#   define KVGJS_MAX_FREEFORM_PATHS 64
#endif
#ifndef KVGJS_MAX_GUIDES
#   define KVGJS_MAX_GUIDES 256
#endif
// svgPath's data at most (bytes)
#ifndef KVGJS_MAX_SVG_PATH
#   define KVGJS_MAX_SVG_PATH 65536
#endif

typedef struct kvgjs kvgjs;

// calls recorded: koivg's ops, as floats
typedef struct kvgjs_recording
{
    float * ops;
    size_t n, cap;
} kvgjs_recording;

kvgjs * kvgjs_init(JSContext * ctx);
void kvgjs_deinit(kvgjs * kvg);
// the module (for a module loader: JS_SetModuleLoaderFunc's)
JSModuleDef * kvgjs_module(JSContext * ctx, const char * name);
// calls recorded into recording (emptied first) from now on; NULL: drawn
// at once again
void kvgjs_record(kvgjs * kvg, kvgjs_recording * recording);
// whether calls with no recording set draw at once (the default), or throw
// (a host drawing only what it recorded: kuijs's painters)
void kvgjs_set_direct(kvgjs * kvg, int direct);
// whether koivg works in sRGB's values (srgba and hex's colors as given),
// not linear light (the default: they're decoded)
void kvgjs_set_srgb(kvgjs * kvg, int srgb);
kvg_result kvgjs_replay(const kvgjs_recording * recording);
// replayed with its hit ids (1 to 65535) as base << 16 | id (base 0: as
// they are), to tell its draws from others' in koivg's hits
kvg_result kvgjs_replay_hits(const kvgjs_recording * recording, kvg_u32 base);
// whether it gives any draw a hit id (worth hit testing)
int kvgjs_recording_hits(const kvgjs_recording * recording);
int kvgjs_recording_equal(const kvgjs_recording * a, const kvgjs_recording * b);
void kvgjs_recording_free(kvgjs_recording * recording);

#endif // KOIVG_JS_H

#ifdef KOIVG_JS_IMPLEMENTATION
#ifndef KOIVG_JS_IMPLEMENTED
#define KOIVG_JS_IMPLEMENTED

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum
{
    kvgjs__push_scope, kvgjs__pop_scope, kvgjs__push_layer, kvgjs__pop_layer, kvgjs__layer_opacity,
    kvgjs__object_opacity, kvgjs__translate, kvgjs__scale, kvgjs__rotate,
    kvgjs__fill, kvgjs__fill_color, kvgjs__fill_linear, kvgjs__fill_radial,
    kvgjs__stroke, kvgjs__stroke_color, kvgjs__stroke_linear, kvgjs__stroke_radial,
    kvgjs__begin_path, kvgjs__end_path, kvgjs__move_to, kvgjs__line_to, kvgjs__quad_to, kvgjs__cubic_to,
    kvgjs__arc_to, kvgjs__close, kvgjs__rectangle, kvgjs__square, kvgjs__ellipse, kvgjs__circle,
    kvgjs__rect, kvgjs__blur, kvgjs__clip_rect, kvgjs__pop_clip, kvgjs__hit_id, kvgjs__hit_only,
    kvgjs__fill_sweep, kvgjs__stroke_sweep,
    kvgjs__fill_freeform, kvgjs__stroke_freeform, kvgjs__begin_guide, kvgjs__end_guide, kvgjs__svg_path,
    // (not ops: helpers)
    kvgjs__srgba, kvgjs__hex,
};

// each function: its name, op, and arguments (numbers; -1: its own)
static const struct kvgjs__fn { const char * name; int op, args; } kvgjs__fns[] = {
    { "pushScope", kvgjs__push_scope, 0 }, { "popScope", kvgjs__pop_scope, 0 },
    { "pushLayer", kvgjs__push_layer, 0 }, { "popLayer", kvgjs__pop_layer, 0 },
    { "setLayerOpacity", kvgjs__layer_opacity, 1 }, { "setObjectOpacity", kvgjs__object_opacity, 1 },
    { "translate", kvgjs__translate, 2 }, { "scale", kvgjs__scale, -1 }, { "rotate", kvgjs__rotate, 1 },
    { "setFill", kvgjs__fill, 1 }, { "setFillColor", kvgjs__fill_color, -1 },
    { "setFillLinearGradient", kvgjs__fill_linear, -1 }, { "setFillRadialGradient", kvgjs__fill_radial, -1 },
    { "setStroke", kvgjs__stroke, -1 }, { "setStrokeColor", kvgjs__stroke_color, -1 },
    { "setStrokeLinearGradient", kvgjs__stroke_linear, -1 }, { "setStrokeRadialGradient", kvgjs__stroke_radial, -1 },
    { "setFillSweepGradient", kvgjs__fill_sweep, -1 }, { "setStrokeSweepGradient", kvgjs__stroke_sweep, -1 },
    { "setFillFreeformGradient", kvgjs__fill_freeform, -1 }, { "setStrokeFreeformGradient", kvgjs__stroke_freeform, -1 },
    { "beginGuidePath", kvgjs__begin_guide, 0 }, { "endGuidePath", kvgjs__end_guide, 0 },
    { "beginPath", kvgjs__begin_path, 0 }, { "endPath", kvgjs__end_path, 0 }, { "svgPath", kvgjs__svg_path, -1 },
    { "moveTo", kvgjs__move_to, 2 }, { "lineTo", kvgjs__line_to, 2 }, { "quadTo", kvgjs__quad_to, 4 },
    { "cubicTo", kvgjs__cubic_to, 6 }, { "arcTo", kvgjs__arc_to, 7 }, { "close", kvgjs__close, 0 },
    { "drawRectangle", kvgjs__rectangle, 2 }, { "drawSquare", kvgjs__square, 1 },
    { "drawEllipse", kvgjs__ellipse, 2 }, { "drawCircle", kvgjs__circle, 1 },
    { "drawRect", kvgjs__rect, 4 }, { "drawBlur", kvgjs__blur, -1 },
    { "clipRect", kvgjs__clip_rect, 4 }, { "popClip", kvgjs__pop_clip, 0 },
    { "setHitId", kvgjs__hit_id, 1 }, { "setHitOnly", kvgjs__hit_only, 1 },
    { "srgba", kvgjs__srgba, -1 }, { "hex", kvgjs__hex, -1 },
};
#define KVGJS__FNS (sizeof(kvgjs__fns) / sizeof(kvgjs__fns[0]))

static const struct { const char * name; int value; } kvgjs__constants[] = {
    { "FILL_NONE", kvg_fill_none }, { "FILL_NON_ZERO", kvg_fill_non_zero }, { "FILL_EVEN_ODD", kvg_fill_even_odd },
    { "JOIN_BEVEL", kvg_join_bevel }, { "JOIN_MITER", kvg_join_miter }, { "JOIN_ROUND", kvg_join_round },
    { "CAP_BUTT", kvg_cap_butt }, { "CAP_SQUARE", kvg_cap_square }, { "CAP_ROUND", kvg_cap_round },
    { "EXTEND_PAD", kvg_extend_pad }, { "EXTEND_REPEAT", kvg_extend_repeat }, { "EXTEND_REFLECT", kvg_extend_reflect },
    { "INTERPOLATION_LINEAR", kvg_interpolation_linear }, { "INTERPOLATION_SRGB", kvg_interpolation_srgb },
    { "INTERPOLATION_OKLAB", kvg_interpolation_oklab }, { "INTERPOLATION_OKLCH", kvg_interpolation_oklch },
    { "FREEFORM_SMOOTH", kvg_freeform_smooth }, { "FREEFORM_SHEPARD", kvg_freeform_shepard },
    { "ALONG_FRACTION", kvg_stroke_along_fraction }, { "ALONG_DISTANCE", kvg_stroke_along_distance },
};
#define KVGJS__CONSTANTS (sizeof(kvgjs__constants) / sizeof(kvgjs__constants[0]))

struct kvgjs
{
    JSContext * ctx;
    JSValue holder;
    kvgjs_recording * recording;
    int indirect, srgb;
    // (a call's ops, before they're recorded or drawn)
    kvgjs_recording call;
    // (guide paths ended in the recording: the next one's handle)
    int guides;
};

static JSClassID kvgjs__class;
#define KVGJS__GLOBAL "__koivg_js"

static int kvgjs__push(kvgjs_recording * const r, const float v)
{
    if (r->n == r->cap)
    {
        const size_t cap = r->cap > 0 ? 2 * r->cap : 64;
        float * const ops = (float *)realloc(r->ops, cap * sizeof(float));
        if (ops == NULL) return 0;
        r->ops = ops;
        r->cap = cap;
    }
    r->ops[r->n++] = v;
    return 1;
}

kvgjs * kvgjs_init(JSContext * const ctx)
{
    if (ctx == NULL) return NULL;
    JSRuntime * const rt = JS_GetRuntime(ctx);
    if (kvgjs__class == 0) JS_NewClassID(rt, &kvgjs__class);
    if (!JS_IsRegisteredClass(rt, kvgjs__class))
    {
        const JSClassDef def = { .class_name = "koivg" };
        if (JS_NewClass(rt, kvgjs__class, &def) < 0) return NULL;
    }
    kvgjs * const kvg = (kvgjs *)calloc(1, sizeof(kvgjs));
    if (kvg == NULL) return NULL;
    kvg->ctx = ctx;
    kvg->holder = JS_NewObjectClass(ctx, (int)kvgjs__class);
    if (JS_IsException(kvg->holder))
    {
        free(kvg);
        return NULL;
    }
    JS_SetOpaque(kvg->holder, kvg);
    JSValue global = JS_GetGlobalObject(ctx);
    JS_DefinePropertyValueStr(ctx, global, KVGJS__GLOBAL, JS_DupValue(ctx, kvg->holder), 0);
    JS_FreeValue(ctx, global);
    return kvg;
}

void kvgjs_deinit(kvgjs * const kvg)
{
    if (kvg == NULL) return;
    JS_SetOpaque(kvg->holder, NULL);
    JS_FreeValue(kvg->ctx, kvg->holder);
    kvgjs_recording_free(&kvg->call);
    free(kvg);
}

void kvgjs_record(kvgjs * const kvg, kvgjs_recording * const recording)
{
    if (kvg == NULL) return;
    if (recording != NULL) recording->n = 0;
    kvg->recording = recording;
    kvg->guides = 0;
}

void kvgjs_set_srgb(kvgjs * const kvg, const int srgb)
{
    if (kvg != NULL) kvg->srgb = srgb;
}

void kvgjs_set_direct(kvgjs * const kvg, const int direct)
{
    if (kvg != NULL) kvg->indirect = !direct;
}

int kvgjs_recording_equal(const kvgjs_recording * const a, const kvgjs_recording * const b)
{
    if (a == NULL || b == NULL) return a == b;
    return a->n == b->n && (a->n == 0 || memcmp(a->ops, b->ops, a->n * sizeof(float)) == 0);
}

void kvgjs_recording_free(kvgjs_recording * const recording)
{
    if (recording == NULL) return;
    free(recording->ops);
    recording->ops = NULL;
    recording->n = recording->cap = 0;
}

/* ---- arguments into ops ---- */

static int kvgjs__number(JSContext * const ctx, JSValueConst v, float * const out)
{
    double d = 0.0;
    if (JS_IsUndefined(v) || JS_ToFloat64(ctx, &d, v) < 0) return 0;
    *out = (float)d;
    return 1;
}

static float kvgjs__number_or(JSContext * const ctx, JSValueConst v, const float fallback)
{
    float f = fallback;
    if (!JS_IsUndefined(v) && !JS_IsNull(v) && !kvgjs__number(ctx, v, &f)) return fallback;
    return f;
}

// a property's number (fallback: absent)
static float kvgjs__field(JSContext * const ctx, JSValueConst o, const char * const name, const float fallback)
{
    if (!JS_IsObject(o)) return fallback;
    JSValue v = JS_GetPropertyStr(ctx, o, name);
    const float f = kvgjs__number_or(ctx, v, fallback);
    JS_FreeValue(ctx, v);
    return f;
}

// a color: [r, g, b, a?]
static int kvgjs__color(JSContext * const ctx, JSValueConst v, float * const rgba)
{
    if (!JS_IsArray(v)) return 0;
    rgba[3] = 1.0f;
    for (uint32_t i = 0; i < 4; i++)
    {
        JSValue c = JS_GetPropertyUint32(ctx, v, i);
        const int ok = i == 3 && JS_IsUndefined(c) ? 1 : kvgjs__number(ctx, c, &rgba[i]);
        JS_FreeValue(ctx, c);
        if (!ok) return 0;
    }
    return 1;
}

static JSValue kvgjs__color_value(JSContext * const ctx, const kvg_color c)
{
    JSValue a = JS_NewArray(ctx);
    for (uint32_t i = 0; i < 4; i++) JS_SetPropertyUint32(ctx, a, i, JS_NewFloat64(ctx, c.c[i]));
    return a;
}

// a gradient op's numbers before its stops (0: not a gradient's)
static int kvgjs__gradient_head(const int op)
{
    return op == kvgjs__fill_radial || op == kvgjs__stroke_radial ? 6 :
        op == kvgjs__fill_linear || op == kvgjs__stroke_linear || op == kvgjs__fill_sweep || op == kvgjs__stroke_sweep ? 4 : 0;
}

// a gradient's stops and options: extend interpolation n (offset r g b a)*n
static int kvgjs__stops(JSContext * const ctx, kvgjs_recording * const r, JSValueConst stops, JSValueConst options)
{
    int64_t n = 0;
    if (!JS_IsArray(stops) || JS_GetLength(ctx, stops, &n) < 0 || n < 1 || n > KVGJS_MAX_STOPS) return 0;
    int ok = kvgjs__push(r, kvgjs__field(ctx, options, "extend", (float)kvg_extend_pad));
    ok = ok && kvgjs__push(r, kvgjs__field(ctx, options, "interpolation", (float)kvg_interpolation_linear));
    ok = ok && kvgjs__push(r, (float)n);
    for (int64_t i = 0; i < n && ok; i++)
    {
        JSValue s = JS_GetPropertyUint32(ctx, stops, (uint32_t)i);
        JSValue offset = JS_GetPropertyUint32(ctx, s, 0), color = JS_GetPropertyUint32(ctx, s, 1);
        float f[5];
        ok = JS_IsArray(s) && kvgjs__number(ctx, offset, &f[0]) && kvgjs__color(ctx, color, &f[1]);
        for (int k = 0; k < 5 && ok; k++) ok = kvgjs__push(r, f[k]);
        JS_FreeValue(ctx, offset);
        JS_FreeValue(ctx, color);
        JS_FreeValue(ctx, s);
    }
    return ok;
}

// a freeform gradient's spec: mode interpolation power recorded points_n
// paths_n (x y r g b a spread)*points_n, then each path: guide along
// colors_n spreads_n (at r g b a)*colors_n (at spread)*spreads_n (recorded:
// its guides the recording's own handles)
static int kvgjs__freeform(JSContext * const ctx, kvgjs_recording * const r, JSValueConst spec, const int recorded)
{
    if (!JS_IsObject(spec)) return 0;
    JSValue points = JS_GetPropertyStr(ctx, spec, "points"), paths = JS_GetPropertyStr(ctx, spec, "paths");
    int64_t pn = 0, qn = 0;
    int ok = (JS_IsUndefined(points) || (JS_IsArray(points) && JS_GetLength(ctx, points, &pn) >= 0)) &&
        (JS_IsUndefined(paths) || (JS_IsArray(paths) && JS_GetLength(ctx, paths, &qn) >= 0)) &&
        pn + qn > 0 && pn <= KVGJS_MAX_FREEFORM_POINTS && qn <= KVGJS_MAX_FREEFORM_PATHS;
    ok = ok && kvgjs__push(r, kvgjs__field(ctx, spec, "mode", (float)kvg_freeform_smooth)) &&
        kvgjs__push(r, kvgjs__field(ctx, spec, "interpolation", (float)kvg_interpolation_linear)) &&
        kvgjs__push(r, kvgjs__field(ctx, spec, "power", 0.0f)) && kvgjs__push(r, recorded ? 1.0f : 0.0f) &&
        kvgjs__push(r, (float)pn) && kvgjs__push(r, (float)qn);
    for (int64_t i = 0; i < pn && ok; i++)
    {
        JSValue p = JS_GetPropertyUint32(ctx, points, (uint32_t)i);
        JSValue at = JS_GetPropertyStr(ctx, p, "at"), color = JS_GetPropertyStr(ctx, p, "color");
        JSValue x = JS_GetPropertyUint32(ctx, at, 0), y = JS_GetPropertyUint32(ctx, at, 1);
        float f[7];
        ok = JS_IsObject(p) && kvgjs__number(ctx, x, &f[0]) && kvgjs__number(ctx, y, &f[1]) && kvgjs__color(ctx, color, &f[2]);
        f[6] = kvgjs__field(ctx, p, "spread", 0.0f);
        for (int k = 0; k < 7 && ok; k++) ok = kvgjs__push(r, f[k]);
        JS_FreeValue(ctx, x), JS_FreeValue(ctx, y), JS_FreeValue(ctx, at), JS_FreeValue(ctx, color), JS_FreeValue(ctx, p);
    }
    for (int64_t i = 0; i < qn && ok; i++)
    {
        JSValue q = JS_GetPropertyUint32(ctx, paths, (uint32_t)i);
        JSValue colors = JS_GetPropertyStr(ctx, q, "colors"), spreads = JS_GetPropertyStr(ctx, q, "spreads");
        int64_t cn = 0, sn = 0;
        ok = JS_IsObject(q) && JS_IsArray(colors) && JS_GetLength(ctx, colors, &cn) >= 0 && cn >= 1 && cn <= KVGJS_MAX_STOPS &&
            (JS_IsUndefined(spreads) || (JS_IsArray(spreads) && JS_GetLength(ctx, spreads, &sn) >= 0 && sn <= KVGJS_MAX_STOPS));
        ok = ok && kvgjs__push(r, kvgjs__field(ctx, q, "guide", -1.0f)) && kvgjs__push(r, kvgjs__field(ctx, q, "along", (float)kvg_stroke_along_fraction)) &&
            kvgjs__push(r, (float)cn) && kvgjs__push(r, (float)sn);
        for (int64_t k = 0; k < cn && ok; k++)
        {
            JSValue c = JS_GetPropertyUint32(ctx, colors, (uint32_t)k);
            JSValue at = JS_GetPropertyUint32(ctx, c, 0), color = JS_GetPropertyUint32(ctx, c, 1);
            float f[5];
            ok = JS_IsArray(c) && kvgjs__number(ctx, at, &f[0]) && kvgjs__color(ctx, color, &f[1]);
            for (int m = 0; m < 5 && ok; m++) ok = kvgjs__push(r, f[m]);
            JS_FreeValue(ctx, at), JS_FreeValue(ctx, color), JS_FreeValue(ctx, c);
        }
        for (int64_t k = 0; k < sn && ok; k++)
        {
            JSValue c = JS_GetPropertyUint32(ctx, spreads, (uint32_t)k);
            JSValue at = JS_GetPropertyUint32(ctx, c, 0), w = JS_GetPropertyUint32(ctx, c, 1);
            float f[2];
            ok = JS_IsArray(c) && kvgjs__number(ctx, at, &f[0]) && kvgjs__number(ctx, w, &f[1]) && kvgjs__push(r, f[0]) && kvgjs__push(r, f[1]);
            JS_FreeValue(ctx, at), JS_FreeValue(ctx, w), JS_FreeValue(ctx, c);
        }
        JS_FreeValue(ctx, colors), JS_FreeValue(ctx, spreads), JS_FreeValue(ctx, q);
    }
    JS_FreeValue(ctx, points);
    JS_FreeValue(ctx, paths);
    return ok;
}

static JSValue kvgjs__call(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv, int op, JSValueConst * data)
{
    (void)self;
    #define KVGJS__ARG(i) (argc > (i) ? argv[i] : JS_UNDEFINED)
    if (op == kvgjs__srgba || op == kvgjs__hex)
    {
        float c[4] = { 0, 0, 0, 1 };
        if (op == kvgjs__srgba)
        {
            for (int i = 0; i < 4; i++) c[i] = kvgjs__number_or(ctx, KVGJS__ARG(i), i == 3 ? 1.0f : 0.0f);
        }
        else
        {
            double hex = 0.0;
            if (JS_ToFloat64(ctx, &hex, KVGJS__ARG(0)) < 0) return JS_EXCEPTION;
            const uint32_t h = (uint32_t)hex;
            c[0] = (float)((h >> 16) & 0xffu) / 255.0f, c[1] = (float)((h >> 8) & 0xffu) / 255.0f, c[2] = (float)(h & 0xffu) / 255.0f;
            c[3] = kvgjs__number_or(ctx, KVGJS__ARG(1), 1.0f);
        }
        const kvgjs * const kvg = (const kvgjs *)JS_GetOpaque(data[0], kvgjs__class);
        if (kvg != NULL && kvg->srgb) return kvgjs__color_value(ctx, (kvg_color){ .c = { c[0], c[1], c[2], c[3] } });
        return kvgjs__color_value(ctx, kvg_color_srgba(c[0], c[1], c[2], c[3]));
    }
    kvgjs * const kvg = (kvgjs *)JS_GetOpaque(data[0], kvgjs__class);
    if (kvg == NULL) return JS_ThrowPlainError(ctx, "koivg: its context is gone");
    if (kvg->recording == NULL && kvg->indirect) return JS_ThrowPlainError(ctx, "koivg: draw calls are made in a painter");
    kvgjs_recording * const r = &kvg->call;
    r->n = 0;
    int ok = kvgjs__push(r, (float)op);
    int args = -1;
    for (size_t i = 0; i < KVGJS__FNS; i++) if (kvgjs__fns[i].op == op) args = kvgjs__fns[i].args;
    if (args >= 0)
    {
        for (int i = 0; i < args && ok; i++)
        {
            float f;
            JSValueConst v = KVGJS__ARG(i);
            // (arcTo's flags: booleans)
            if (JS_IsBool(v)) f = JS_ToBool(ctx, v) ? 1.0f : 0.0f;
            else if (!kvgjs__number(ctx, v, &f)) return JS_ThrowTypeError(ctx, "koivg: argument %d isn't a number", i + 1);
            ok = kvgjs__push(r, f);
        }
    }
    else if (op == kvgjs__scale)
    {
        float x;
        if (!kvgjs__number(ctx, KVGJS__ARG(0), &x)) return JS_ThrowTypeError(ctx, "koivg: scale(x, y = x)");
        ok = kvgjs__push(r, x) && kvgjs__push(r, kvgjs__number_or(ctx, KVGJS__ARG(1), x));
    }
    else if (op == kvgjs__fill_color || op == kvgjs__stroke_color)
    {
        float c[4];
        if (!kvgjs__color(ctx, KVGJS__ARG(0), c)) return JS_ThrowTypeError(ctx, "koivg: a color is [r, g, b, a]");
        for (int k = 0; k < 4 && ok; k++) ok = kvgjs__push(r, c[k]);
    }
    else if (kvgjs__gradient_head(op) > 0)
    {
        const int numbers = kvgjs__gradient_head(op);
        for (int i = 0; i < numbers && ok; i++)
        {
            float f;
            if (!kvgjs__number(ctx, KVGJS__ARG(i), &f)) return JS_ThrowTypeError(ctx, "koivg: a gradient's argument %d isn't a number", i + 1);
            ok = kvgjs__push(r, f);
        }
        if (ok && !kvgjs__stops(ctx, r, KVGJS__ARG(numbers), KVGJS__ARG(numbers + 1)))
        {
            return JS_ThrowTypeError(ctx, "koivg: stops are [[offset, color], ...] (1 to %d)", KVGJS_MAX_STOPS);
        }
    }
    else if (op == kvgjs__svg_path)
    {
        // (its bytes: how many, then each)
        size_t len = 0;
        const char * const d = JS_ToCStringLen(ctx, &len, KVGJS__ARG(0));
        if (d == NULL) return JS_EXCEPTION;
        if (len > KVGJS_MAX_SVG_PATH)
        {
            JS_FreeCString(ctx, d);
            return JS_ThrowRangeError(ctx, "koivg: svgPath's data is at most %d bytes", KVGJS_MAX_SVG_PATH);
        }
        ok = kvgjs__push(r, (float)len);
        for (size_t k = 0; k < len && ok; k++) ok = kvgjs__push(r, (float)(unsigned char)d[k]);
        JS_FreeCString(ctx, d);
    }
    else if (op == kvgjs__fill_freeform || op == kvgjs__stroke_freeform)
    {
        if (!kvgjs__freeform(ctx, r, KVGJS__ARG(0), kvg->recording != NULL))
        {
            return JS_ThrowTypeError(ctx, "koivg: a freeform gradient is { mode, interpolation, power, points: [{ at: [x, y], color, spread }], "
                "paths: [{ guide, along, colors: [[at, color], ...], spreads: [[at, spread], ...] }] } (points or paths)");
        }
    }
    else if (op == kvgjs__stroke)
    {
        // width | { width, join, miterLimit, startCap, endCap }
        JSValueConst o = KVGJS__ARG(0);
        const float width = JS_IsObject(o) ? kvgjs__field(ctx, o, "width", 1.0f) : kvgjs__number_or(ctx, o, 0.0f);
        ok = kvgjs__push(r, width) && kvgjs__push(r, kvgjs__field(ctx, o, "join", (float)kvg_join_miter))
            && kvgjs__push(r, kvgjs__field(ctx, o, "miterLimit", 4.0f))
            && kvgjs__push(r, kvgjs__field(ctx, o, "startCap", (float)kvg_cap_butt))
            && kvgjs__push(r, kvgjs__field(ctx, o, "endCap", (float)kvg_cap_butt))
            && kvgjs__push(r, kvgjs__field(ctx, o, "dashOffset", 0.0f));
        // (its dashes: how many, then their lengths)
        JSValue dashes = JS_IsObject(o) ? JS_GetPropertyStr(ctx, o, "dashes") : JS_UNDEFINED;
        int64_t dn = 0;
        if (JS_IsArray(dashes) && (JS_GetLength(ctx, dashes, &dn) < 0 || dn > KVGJS_MAX_DASHES))
        {
            JS_FreeValue(ctx, dashes);
            return JS_ThrowTypeError(ctx, "koivg: dashes are [on, off, ...] lengths (at most %d)", KVGJS_MAX_DASHES);
        }
        ok = ok && kvgjs__push(r, (float)dn);
        for (int64_t k = 0; k < dn && ok; k++)
        {
            JSValue d = JS_GetPropertyUint32(ctx, dashes, (uint32_t)k);
            float f;
            const int number = kvgjs__number(ctx, d, &f) && f >= 0.0f;
            JS_FreeValue(ctx, d);
            if (!number)
            {
                JS_FreeValue(ctx, dashes);
                return JS_ThrowTypeError(ctx, "koivg: a dash's length isn't a number");
            }
            ok = kvgjs__push(r, f);
        }
        JS_FreeValue(ctx, dashes);
    }
    else if (op == kvgjs__blur)
    {
        // x y w h radii[4] stddev invert
        for (int i = 0; i < 4 && ok; i++)
        {
            float f;
            if (!kvgjs__number(ctx, KVGJS__ARG(i), &f)) return JS_ThrowTypeError(ctx, "koivg: drawBlur(x, y, w, h, radius, stddev)");
            ok = kvgjs__push(r, f);
        }
        JSValueConst radius = KVGJS__ARG(4);
        for (uint32_t i = 0; i < 4 && ok; i++)
        {
            float f = 0.0f;
            if (JS_IsArray(radius))
            {
                JSValue v = JS_GetPropertyUint32(ctx, radius, i);
                f = kvgjs__number_or(ctx, v, 0.0f);
                JS_FreeValue(ctx, v);
            }
            else f = kvgjs__number_or(ctx, radius, 0.0f);
            ok = kvgjs__push(r, f);
        }
        ok = ok && kvgjs__push(r, kvgjs__number_or(ctx, KVGJS__ARG(5), 0.5f)) && kvgjs__push(r, kvgjs__field(ctx, KVGJS__ARG(6), "invert", 0.0f));
    }
    #undef KVGJS__ARG
    if (!ok) return JS_ThrowOutOfMemory(ctx);
    if (kvg->recording != NULL)
    {
        for (size_t i = 0; i < r->n; i++) if (!kvgjs__push(kvg->recording, r->ops[i])) return JS_ThrowOutOfMemory(ctx);
        // (a guide's handle: the recording's own, replays map it to theirs)
        if (op == kvgjs__end_guide) return kvg->guides < KVGJS_MAX_GUIDES ? JS_NewInt32(ctx, kvg->guides++) : JS_ThrowRangeError(ctx, "koivg: at most %d guide paths a recording", KVGJS_MAX_GUIDES);
        return JS_UNDEFINED;
    }
    // (a guide begun and ended at once, not by a replay of its own: a
    // replay ends what it leaves open)
    if (op == kvgjs__begin_guide) return JS_NewInt32(ctx, (int32_t)kvg_begin_guide_path());
    if (op == kvgjs__end_guide)
    {
        kvg_guide guide = { 0xffffffffu };
        const kvg_result result = kvg_end_guide_path(&guide);
        return result != kvg_ok ? JS_NewInt32(ctx, -(int32_t)result - 1) : JS_NewInt32(ctx, guide.index == 0xffffffffu ? -1 : (int32_t)guide.index);
    }
    return JS_NewInt32(ctx, (int32_t)kvgjs_replay(r));
}

/* ---- ops drawn ---- */

// (op's argument counts: -1 its own, read from its ops: kvgjs__args)
static int kvgjs__op_args(const int op)
{
    switch (op)
    {
    case kvgjs__scale: case kvgjs__translate: return 2;
    case kvgjs__fill_color: case kvgjs__stroke_color: return 4;
    case kvgjs__stroke: return -1;
    case kvgjs__fill_freeform: case kvgjs__stroke_freeform: case kvgjs__svg_path: return -1;
    case kvgjs__blur: return 10;
    default:
        if (kvgjs__gradient_head(op) > 0) return -1;
        for (size_t i = 0; i < KVGJS__FNS; i++) if (kvgjs__fns[i].op == op) return kvgjs__fns[i].args;
        return -2;
    }
}

// op's argument count at o[i] (its arguments' start) in n ops: -1 not one,
// or not all there
static long kvgjs__args(const int op, const float * const o, const size_t i, const size_t n)
{
    int args = kvgjs__op_args(op);
    if (args == -2) return -1;
    if (op == kvgjs__svg_path)
    {
        if (i + 1u > n) return -1;
        const size_t len = (size_t)o[i];
        return len <= KVGJS_MAX_SVG_PATH && i + 1u + len <= n ? (long)(1u + len) : -1;
    }
    if (op == kvgjs__fill_freeform || op == kvgjs__stroke_freeform)
    {
        // mode interpolation power recorded points_n paths_n points... paths...
        if (i + 6u > n) return -1;
        const size_t points = (size_t)o[i + 4u], paths = (size_t)o[i + 5u];
        if (points > KVGJS_MAX_FREEFORM_POINTS || paths > KVGJS_MAX_FREEFORM_PATHS) return -1;
        size_t at = i + 6u + 7u * points;
        for (size_t p = 0; p < paths; p++)
        {
            if (at + 4u > n) return -1;
            const size_t colors = (size_t)o[at + 2u], spreads = (size_t)o[at + 3u];
            if (colors < 1u || colors > KVGJS_MAX_STOPS || spreads > KVGJS_MAX_STOPS) return -1;
            at += 4u + 5u * colors + 2u * spreads;
        }
        if (at > n) return -1;
        return (long)(at - i);
    }
    if (op == kvgjs__stroke)
    {
        // width join miter start end offset n dashes...
        if (i + 7u > n) return -1;
        const size_t dashes = (size_t)o[i + 6u];
        if (dashes > KVGJS_MAX_DASHES) return -1;
        args = (int)(7u + dashes);
    }
    else if (args == -1)
    {
        const size_t head = (size_t)kvgjs__gradient_head(op);
        if (i + head + 3u > n) return -1;
        const size_t stops_n = (size_t)o[i + head + 2u];
        if (stops_n < 1u || stops_n > KVGJS_MAX_STOPS) return -1;
        args = (int)(head + 3u + 5u * stops_n);
    }
    if (i + (size_t)args > n) return -1;
    return args;
}

int kvgjs_recording_hits(const kvgjs_recording * const recording)
{
    if (recording == NULL) return 0;
    const float * const o = recording->ops;
    for (size_t i = 0; i < recording->n;)
    {
        const int op = (int)o[i++];
        const long args = kvgjs__args(op, o, i, recording->n);
        if (args < 0) return 0;
        if (op == kvgjs__hit_id && i < recording->n && o[i] >= 1.0f) return 1;
        i += (size_t)args;
    }
    return 0;
}

kvg_result kvgjs_replay(const kvgjs_recording * const recording)
{
    return kvgjs_replay_hits(recording, 0u);
}

kvg_result kvgjs_replay_hits(const kvgjs_recording * const recording, const kvg_u32 base)
{
    if (recording == NULL) return kvg_ok;
    const float * const o = recording->ops;
    const size_t n = recording->n;
    // (what it opened, ended after it)
    enum { kvgjs__scope, kvgjs__layer, kvgjs__clip };
    unsigned char open[256];
    size_t open_n = 0;
    int in_path = 0, in_guide = 0;
    kvg_result result = kvg_ok;
    kvg_color_stop stops[KVGJS_MAX_STOPS];
    // (its guide paths' handles, by the recording's own)
    kvg_u32 guides[KVGJS_MAX_GUIDES];
    size_t guides_n = 0;
    for (size_t i = 0; i < n;)
    {
        const int op = (int)o[i++];
        const long args = kvgjs__args(op, o, i, n);
        if (args < 0) return kvg_error;
        const float * const a = o + i;
        i += (size_t)args;
        kvg_result r = kvg_ok;
        switch (op)
        {
        case kvgjs__push_scope:
            if (open_n == sizeof(open)) return kvg_error;
            r = kvg_push_scope();
            if (r == kvg_ok) open[open_n++] = kvgjs__scope;
            break;
        case kvgjs__push_layer:
            if (open_n == sizeof(open)) return kvg_error;
            r = kvg_push_layer();
            if (r == kvg_ok) open[open_n++] = kvgjs__layer;
            break;
        case kvgjs__clip_rect:
            if (open_n == sizeof(open)) return kvg_error;
            r = kvg_clip_rect(a[0], a[1], a[2], a[3]);
            if (r == kvg_ok) open[open_n++] = kvgjs__clip;
            break;
        case kvgjs__pop_scope: case kvgjs__pop_layer: case kvgjs__pop_clip:
        {
            // (only what it opened, in order)
            const int kind = op == kvgjs__pop_scope ? kvgjs__scope : op == kvgjs__pop_layer ? kvgjs__layer : kvgjs__clip;
            if (open_n == 0 || open[open_n - 1] != kind) { r = kvg_error; break; }
            open_n--;
            r = kind == kvgjs__scope ? kvg_pop_scope() : kind == kvgjs__layer ? kvg_pop_layer() : kvg_pop_clip();
            break;
        }
        case kvgjs__layer_opacity: r = kvg_set_layer_opacity(a[0]); break;
        case kvgjs__object_opacity: r = kvg_set_object_opacity(a[0]); break;
        case kvgjs__translate: r = kvg_translate(a[0], a[1]); break;
        case kvgjs__scale: r = kvg_scale(a[0], a[1]); break;
        case kvgjs__rotate: r = kvg_rotate(a[0]); break;
        case kvgjs__fill: r = kvg_set_fill((kvg_fill_kind)a[0]); break;
        case kvgjs__fill_color: r = kvg_set_fill_color(kvg_color_rgba(a[0], a[1], a[2], a[3])); break;
        case kvgjs__stroke_color: r = kvg_set_stroke_color(kvg_color_rgba(a[0], a[1], a[2], a[3])); break;
        case kvgjs__stroke:
        {
            float dashes[KVGJS_MAX_DASHES];
            const kvg_size dashes_n = (kvg_size)a[6];
            for (kvg_size k = 0; k < dashes_n; k++) dashes[k] = a[7 + k];
            r = kvg_set_stroke(&(kvg_stroke){
                .width = a[0], .join = (kvg_join)a[1], .miter_limit = a[2], .start_cap = (kvg_cap)a[3], .end_cap = (kvg_cap)a[4],
                .dash_offset = a[5], .dashes_len = dashes_n, .dashes = dashes_n > 0u ? dashes : NULL,
            });
            break;
        }
        case kvgjs__fill_linear: case kvgjs__stroke_linear: case kvgjs__fill_radial: case kvgjs__stroke_radial:
        case kvgjs__fill_sweep: case kvgjs__stroke_sweep:
        {
            const int radial = op == kvgjs__fill_radial || op == kvgjs__stroke_radial;
            const int sweep = op == kvgjs__fill_sweep || op == kvgjs__stroke_sweep;
            const float * const s = a + kvgjs__gradient_head(op);
            const kvg_u32 stops_n = (kvg_u32)s[2];
            for (kvg_u32 k = 0; k < stops_n; k++)
            {
                const float * const t = s + 3 + 5u * k;
                stops[k] = (kvg_color_stop){ t[0], kvg_color_rgba(t[1], t[2], t[3], t[4]) };
            }
            const kvg_stops st = { .len = stops_n, .stops = stops, .interpolation = (kvg_interpolation)s[1] };
            const kvg_extend extend = (kvg_extend)s[0];
            const int fill = op == kvgjs__fill_linear || op == kvgjs__fill_radial || op == kvgjs__fill_sweep;
            if (sweep)
            {
                const kvg_sweep_gradient g = { .extend = extend, .stops = st, .center = { a[0], a[1] }, .start_angle = a[2], .end_angle = a[3] };
                r = fill ? kvg_set_fill_sweep_gradient(&g) : kvg_set_stroke_sweep_gradient(&g);
            }
            else if (radial)
            {
                const kvg_radial_gradient g = {
                    .extend = extend, .stops = st, .start_center = { a[0], a[1] }, .start_radius = a[2],
                    .end_center = { a[3], a[4] }, .end_radius = a[5],
                };
                r = fill ? kvg_set_fill_radial_gradient(&g) : kvg_set_stroke_radial_gradient(&g);
            }
            else
            {
                const kvg_linear_gradient g = { .extend = extend, .stops = st, .line = { { a[0], a[1] }, { a[2], a[3] } } };
                r = fill ? kvg_set_fill_linear_gradient(&g) : kvg_set_stroke_linear_gradient(&g);
            }
            break;
        }
        case kvgjs__begin_guide:
            if (in_path || in_guide) { r = kvg_error; break; }
            r = kvg_begin_guide_path();
            in_guide = r == kvg_ok;
            break;
        case kvgjs__end_guide:
        {
            kvg_guide guide = { 0xffffffffu };
            if (!in_guide || guides_n == KVGJS_MAX_GUIDES) { r = kvg_error; break; }
            in_guide = 0;
            r = kvg_end_guide_path(&guide);
            guides[guides_n++] = guide.index;
            break;
        }
        case kvgjs__fill_freeform: case kvgjs__stroke_freeform:
        {
            const kvg_u32 points_n = (kvg_u32)a[4], paths_n = (kvg_u32)a[5];
            kvg_freeform_point * const points = points_n > 0u ? (kvg_freeform_point *)malloc(points_n * sizeof(kvg_freeform_point)) : NULL;
            kvg_freeform_path * const paths = paths_n > 0u ? (kvg_freeform_path *)malloc(paths_n * sizeof(kvg_freeform_path)) : NULL;
            kvg_freeform_stop * const colors = paths_n > 0u ? (kvg_freeform_stop *)malloc(paths_n * KVGJS_MAX_STOPS * sizeof(kvg_freeform_stop)) : NULL;
            kvg_freeform_spread * const spreads = paths_n > 0u ? (kvg_freeform_spread *)malloc(paths_n * KVGJS_MAX_STOPS * sizeof(kvg_freeform_spread)) : NULL;
            if ((points_n > 0u && points == NULL) || (paths_n > 0u && (paths == NULL || colors == NULL || spreads == NULL)))
            {
                free(points), free(paths), free(colors), free(spreads);
                r = kvg_alloc;
                break;
            }
            const float * q = a + 6;
            for (kvg_u32 k = 0; k < points_n; k++, q += 7)
            {
                points[k] = (kvg_freeform_point){ { q[0], q[1] }, kvg_color_rgba(q[2], q[3], q[4], q[5]), q[6] };
            }
            for (kvg_u32 k = 0; k < paths_n && r == kvg_ok; k++)
            {
                // (a recording's guide: its own handle, this replay's)
                const float g = q[0];
                kvg_u32 guide = g >= 0.0f ? (kvg_u32)g : 0xffffffffu;
                if (a[3] != 0.0f) guide = guide < guides_n ? guides[guide] : 0xffffffffu;
                const kvg_u32 cn = (kvg_u32)q[2], sn = (kvg_u32)q[3];
                kvg_freeform_stop * const c = colors + k * KVGJS_MAX_STOPS;
                kvg_freeform_spread * const w = spreads + k * KVGJS_MAX_STOPS;
                for (kvg_u32 m = 0; m < cn; m++) c[m] = (kvg_freeform_stop){ q[4 + 5 * m], kvg_color_rgba(q[5 + 5 * m], q[6 + 5 * m], q[7 + 5 * m], q[8 + 5 * m]) };
                const float * const ws = q + 4 + 5 * cn;
                for (kvg_u32 m = 0; m < sn; m++) w[m] = (kvg_freeform_spread){ ws[2 * m], ws[2 * m + 1] };
                paths[k] = (kvg_freeform_path){ .guide = { guide }, .along = (kvg_stroke_along)q[1], .colors = c, .colors_n = cn, .spreads = w, .spreads_n = sn };
                if (guide == 0xffffffffu) r = kvg_error;
                q = ws + 2 * sn;
            }
            if (r == kvg_ok)
            {
                const kvg_freeform_gradient f = {
                    .mode = (kvg_freeform_mode)a[0], .interpolation = (kvg_interpolation)a[1], .power = a[2],
                    .points = points, .points_n = points_n, .paths = paths, .paths_n = paths_n,
                };
                r = op == kvgjs__fill_freeform ? kvg_set_fill_freeform_gradient(&f) : kvg_set_stroke_freeform_gradient(&f);
            }
            free(points), free(paths), free(colors), free(spreads);
            break;
        }
        case kvgjs__begin_path:
            if (in_path || in_guide) { r = kvg_error; break; }
            r = kvg_begin_path();
            in_path = r == kvg_ok;
            break;
        case kvgjs__end_path:
            if (!in_path) { r = kvg_error; break; }
            in_path = 0;
            r = kvg_end_path();
            break;
        case kvgjs__move_to: r = kvg_move_to(a[0], a[1]); break;
        case kvgjs__line_to: r = kvg_line_to(a[0], a[1]); break;
        case kvgjs__quad_to: r = kvg_quad_to(a[0], a[1], a[2], a[3]); break;
        case kvgjs__cubic_to: r = kvg_cubic_to(a[0], a[1], a[2], a[3], a[4], a[5]); break;
        case kvgjs__arc_to: r = kvg_arc_to(a[0], a[1], a[2], a[3], a[4], a[5] != 0.0f, a[6] != 0.0f); break;
        case kvgjs__close: r = kvg_close(); break;
        case kvgjs__svg_path:
        {
            const size_t len = (size_t)a[0];
            char * const d = (char *)malloc(len > 0u ? len : 1u);
            if (d == NULL) { r = kvg_alloc; break; }
            for (size_t k = 0; k < len; k++) d[k] = (char)(unsigned char)a[1u + k];
            r = kvg_svg_path(d, len, NULL);
            free(d);
            break;
        }
        case kvgjs__rectangle: r = kvg_draw_rectangle(a[0], a[1]); break;
        case kvgjs__square: r = kvg_draw_square(a[0]); break;
        case kvgjs__ellipse: r = kvg_draw_ellipse(a[0], a[1]); break;
        case kvgjs__circle: r = kvg_draw_circle(a[0]); break;
        case kvgjs__rect: r = kvg_draw_rect(a[0], a[1], a[2], a[3]); break;
        case kvgjs__blur:
            r = kvg_draw_blur(&(kvg_blur){
                .rect = { { a[0], a[1] }, { a[0] + a[2], a[1] + a[3] } }, .radii = { a[4], a[5], a[6], a[7] },
                .stddev = a[8], .invert = a[9] != 0.0f,
            });
            break;
        case kvgjs__hit_id:
        {
            const kvg_u32 id = a[0] >= 1.0f && a[0] <= 65535.0f ? (kvg_u32)a[0] : 0u;
            r = kvg_set_hit_id(id == 0u || base == 0u ? id : base << 16 | id);
            break;
        }
        case kvgjs__hit_only: r = kvg_set_hit_only(a[0] != 0.0f); break;
        default: r = kvg_error; break;
        }
        if (r != kvg_ok && result == kvg_ok) result = r;
    }
    if (in_path) kvg_end_path();
    if (in_guide)
    {
        kvg_guide left;
        kvg_end_guide_path(&left);
    }
    while (open_n > 0)
    {
        const int kind = open[--open_n];
        if (kind == kvgjs__scope) kvg_pop_scope();
        else if (kind == kvgjs__layer) kvg_pop_layer();
        else kvg_pop_clip();
    }
    return result;
}

/* ---- the module ---- */

static int kvgjs__module_init(JSContext * const ctx, JSModuleDef * const m)
{
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue holder = JS_GetPropertyStr(ctx, global, KVGJS__GLOBAL);
    JS_FreeValue(ctx, global);
    if (JS_GetOpaque(holder, kvgjs__class) == NULL)
    {
        JS_FreeValue(ctx, holder);
        JS_ThrowInternalError(ctx, "koivg: kvgjs_init wasn't called in this context");
        return -1;
    }
    for (size_t i = 0; i < KVGJS__FNS; i++)
    {
        const struct kvgjs__fn * const f = &kvgjs__fns[i];
        JSValue fn = JS_NewCFunctionData2(ctx, kvgjs__call, f->name, f->args > 0 ? f->args : 0, f->op, 1, (JSValueConst *)&holder);
        JS_SetModuleExport(ctx, m, f->name, fn);
    }
    for (size_t i = 0; i < KVGJS__CONSTANTS; i++) JS_SetModuleExport(ctx, m, kvgjs__constants[i].name, JS_NewInt32(ctx, kvgjs__constants[i].value));
    JS_FreeValue(ctx, holder);
    return 0;
}

JSModuleDef * kvgjs_module(JSContext * const ctx, const char * const name)
{
    JSModuleDef * const m = JS_NewCModule(ctx, name, kvgjs__module_init);
    if (m == NULL) return NULL;
    for (size_t i = 0; i < KVGJS__FNS; i++) JS_AddModuleExport(ctx, m, kvgjs__fns[i].name);
    for (size_t i = 0; i < KVGJS__CONSTANTS; i++) JS_AddModuleExport(ctx, m, kvgjs__constants[i].name);
    return m;
}

#endif // KOIVG_JS_IMPLEMENTED
#endif // KOIVG_JS_IMPLEMENTATION
