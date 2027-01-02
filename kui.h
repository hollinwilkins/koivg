// Copyright (C) 2026 Hollin Wilkins
// SPDX-License-Identifier: Zlib

#ifndef KUI_H
#define KUI_H

/*

kui.h v0.1.0 - a UI library on koivg, layz.h and scripz
by Hollin Wilkins

SECURITY
    This library provides NO SECURITY GUARANTEES whatsoever.

WHAT DOES THIS LIBRARY DO?
    A retained tree of UI elements, like a small DOM: tags with behaviours
    (box, text, button, scroll, input, textarea, select, and sprite and bar
    for sprite sets: kui_add_sprites), ids, classes and
    state, styled by rules in a small CSS-like language (parsed, or built
    in C), laid out by layz.h, drawn with koivg, text by scripz. Input
    (layz_input) goes to the elements under it and their listeners. An
    immediate-mode API sits on it (here), and JSX components (kuijs.h).

COMPILING & LINKING
    In one C file, before including this file (with koivg's and hw's
    implementations, as koivg.h says):
        #define KUI_IMPLEMENTATION
        #define LAYZ_IMPLEMENTATION
        #define ANIMZ_IMPLEMENTATION
    kui uses an api of koivg's (kvg_get_api) for text and drawing. spritez.h's
    and ropez.h's implementations come with kui's (#define
    KUI_NO_SPRITEZ_IMPLEMENTATION, KUI_NO_ROPEZ_IMPLEMENTATION where they're
    compiled elsewhere; ropez.h with its engine, ROPEZ_ENGINE, kui defines
    it: an input's history).

USING IT
    kui * ui;
    kui_init(&ui, NULL);
    kui_add_rules(ui,
        ":root { --accent: #3b82f6; }"
        "button.primary { background: var(--accent); color: white; }"
        ".toolbar { gap: 8px; padding: 8px; }");
    kui_el bar = kui_create(ui, "box");
    kui_add_class(ui, bar, "toolbar");
    kui_append(ui, kui_root(ui), bar);
    kui_el save = kui_create(ui, "button");
    kui_set_text(ui, save, "Save");
    kui_add_class(ui, save, "primary");
    kui_listen(ui, save, on_save, app);
    kui_append(ui, bar, save);

    each frame, in a koivg frame:
        kui_update(ui, &input, dt, width, height);   // styles, layout, input
        kui_draw(ui);

    or immediately, the same tree made each frame (kept, matched by key):
        kui_begin(ui, 0);
        kui_open(ui, "box", "bar", "toolbar");
        if (kui_button(ui, "save", "primary", "Save")) save(app);
        kui_close(ui);
        kui_end(ui);
        kui_update(ui, &input, dt, width, height);
        kui_draw(ui);

STYLES
    Rules: selectors (a tag, .class, #id, :hover :active :focus :disabled
    :root :open (a select's) :checked (its option), joined by a space (descendant) or > (child), and lists with ,)
    and declarations. The cascade: specificity, then order (the default
    sheet first), then an element's inline style (kui_set_style).
    color, font-*, text-decoration and text-align inherit. var(--name)
    reads a variable of :root's (variables are global for now).

    Layout (layz.h's, flexbox-like):
        width, height, min-width, max-width, min-height, max-height:
            auto (fit) | grow | <px> | <percent>
        padding (1-4 values), padding-top/right/bottom/left
        gap (<both> | <row> <column>), row-gap, column-gap
        flex-wrap: nowrap | wrap (lines: a row's sized as it's laid out,
            each as tall as its tallest; a column's by its height, as wide
            as its lines when its height's known: px, a percent of one
            known, stretched across a row of one, or a max-height)
        align-content: its lines across it, as justify-content's
        flex-direction: row | column
        justify-content: flex-start | center | flex-end | space-between |
            space-around | space-evenly (start, end as flex-'s)
        align-items, align-self (auto, its parent's): flex-start | center |
            flex-end | stretch (align-items: fit children as tall as their
            row, or line) | baseline (in a row, or a grid's rows: first
            baselines lined up, a text's its first line's, a box's its first
            child's)
        flex-grow: <number> (a weight: it grows along its parent's flow,
            growing children the same size per unit; width: grow's is 1),
        flex-shrink: <number> (0: never smaller than its content asks),
        flex: none | auto | <grow> [<shrink>] [<basis>] | <basis> (a
            grow alone: a basis of 0), flex-basis: auto | <px> | <percent>
        order: <integer> (children laid out and drawn by it, then as they
            are)
        overflow, overflow-x, overflow-y: visible | hidden | scroll
        kui's own properties (-kui-...) are also written without -kui-:
            anchor-min, pivot, pixel-root and the rest; and @font-face's
            glyph-grid and the rest
        -kui-pixel-root: <w>px <h>px (the root's: kui_options.base_width
            and base_height's, a pixel root), -kui-scale-root: <w>px <h>px
            [<match> | expand | shrink] (the root's: kui_options'
            scale_width, scale_height, scale_match and scale_mode),
            -kui-snap: pixel | none (the root's: kui_options.snap's)
        display: flex | grid | -kui-anchor (or anchor) | none (-kui-anchor: each child
            by its rect, as Unity UGUI's RectTransform: -kui-anchor-min and
            -kui-anchor-max (fractions or percents of its content box: 0 0
            its top left, 1 1 its bottom right), -kui-pivot (of its own
            size), -kui-offset-min and -kui-offset-max (pixels from its
            anchors); one value both axes'. An axis whose anchors differ
            stretches between them (plus the offsets); else its own size,
            its pivot at its anchor moved by -kui-offset-min. Its own fit
            size its padding's: its children don't size it)
        grid (display: grid): grid-template-columns, grid-template-rows (a
            track list: <px> | <percent> | <n>fr | auto | minmax(<min>,
            <max>) | repeat(<n>, <tracks>) | repeat(auto-fill | auto-fit,
            <tracks>): as many as fit (by their fixed sizes, or minmax's
            mins: columns by its width, rows by its height), auto-fit's empty
            ones collapsed, at most 64), grid-auto-rows (a track: rows
            past the template's), gap (rows', columns'), justify-items,
            align-items (stretch, the default, | start | center | end);
            in it, grid-column, grid-row (<line> [/ <line>] | span <n> |
            <line> / span <n>, span <n> / <line>, lines from 1 (negative:
            from the end, -1 the last)), align-self, justify-self; the rest
            placed in order, a row at a time (grid-auto-flow: row | dense:
            each from the start); grid-template-areas ("a a b" "c . b"),
            grid-area (a name, or <row> / <column> / <row-end> /
            <column-end>); grid-auto-columns (columns past the
            template's); justify-content, align-content: its tracks in it
            (stretch, the default, grows auto tracks into the room left)
        position: static | absolute | fixed: top, left, right, bottom from
            its parent's (fixed: the area's) edges, in pixels or a percent
            of it (0, 50 or 100%: anchored at its start, middle or end;
            calc(100% + 8px) pixels past), translate (0, -50% or -100% of
            its own size, or pixels; translate: -50% -50% centers it)
        z-index, aspect-ratio: <number>
    Paint:
        background (a color, or a gradient: background-image's, the color
        then none), color, background-image (sprite(...), or a gradient
        over the background's color in the rounded box: CSS's
        linear-gradient([<angle> | to <side> [<side>]] [in <space>],
        <stops>) and radial-gradient([circle | ellipse] [closest-side |
        closest-corner | farthest-side | farthest-corner | <px or %>...]
        [at <position>] [in <space>], <stops>), their repeating- forms,
        stops <color> [<at> [<at>]] (px or %), spaces srgb (the default),
        srgb-linear, oklab, oklch; and koivg's freeform-gradient([smooth |
        shepard [<power>]] [in <space>], ...): points <color> <x> <y>
        [<spread>] (x and y in the box, px or %; spread px or a % of its
        shorter side) and paths path("<svg path data>", <color> [<at>],
        spread <length> [<at>], ...), the data's numbers percents of the
        box (x its width's, y its height's), at a % along or px (all px,
        then); colors may be var(--name)), border (<px> <color>),
        border-width, border-color, border-radius (1-4: top left, top right, bottom
        right, bottom left, as padding's), border-top-left-radius (and the
        other corners'), box-shadow (<x> <y> <blur> <color> |
        none), backdrop-filter (none, or filter functions, in order:
        CSS's blur(<px>), brightness, contrast, grayscale, invert, opacity,
        saturate, sepia (<n> | <percent>), hue-rotate(<angle>),
        drop-shadow(<x> <y> [<blur>] [<color>]); and koivg's, SVG's
        primitives: dilate(<px>), erode(<px>), color-matrix(<20 numbers>),
        luminance-to-alpha(), convolve(<1, 9 or 25 numbers, a square
        kernel> [divisor <n>] [bias <n>] [preserve-alpha]),
        diffuse-lighting(<light> [<color>]
        [scale <n>] [constant <n>]), specular-lighting (the same, and
        [shininess <n>]); a light: distant <azimuth> <elevation>, point
        <x> <y> <z>, or spot <x> <y> <z> <to-x> <to-y> <to-z> [focus <n>]
        [cone <angle>], x and y from the element's top left (px or
        percents), z above it: what's drawn behind the element, filtered in
        its rounded box, under its background, over what's behind it
        (what it leaves transparent shows that); a frame has koivg's
        max_filter_layers of them), filter (none, or backdrop-filter's
        functions: the element and what's in it drawn into a layer,
        filtered in the screen's pixels; a blur one of max_filter_layers),
        mix-blend-mode (normal | multiply | screen | overlay | darken |
        lighten | color-dodge | color-burn | hard-light | soft-light |
        difference | exclusion | hue | saturation | color | luminosity: that
        layer blended so over what's under it), opacity (multiplied into an element's and its children's
        colors), -webkit-text-stroke (<px> [<color>]; -webkit-text-stroke-width
        and -color; inherited: its text outlined, its color where unset,
        filled unless color is transparent), font-size, font-family, font-weight, font-style (normal |
        italic), text-decoration (none | underline | line-through),
        text-align (left | center | right), scrollbar-color (inherited), caret-color, selection-color
        (inputs' and texts' selections; inherited), placeholder-color (an
        input's), user-select (text | none | auto: its parent's; inherited;
        none in kui's sheet for buttons, selects and options), cursor (auto
        | default | text | pointer | move | grab | grabbing | not-allowed |
        crosshair | ew-resize | ns-resize | nwse-resize | nesw-resize;
        inherited: kui_get_cursor's), pointer-events (none: the pointer
        passes through it to what's under it, a game's HUD box over the
        screen; auto; inherited), -kui-tint or tint (a colour its sprites are
        multiplied by: background-image's, border-image's, a <sprite>'s, a
        <bar>'s; an engine's tinted image, UGUI's Image colour),
        background-size (auto, cover, contain, or a width and a height: px
        or percents; 100% 100% a sprite stretched over its box),
        -kui-fill or fill (<method> <amount> [<origin>] [counterclockwise]:
        its background, border and sprites drawn only where filled, UGUI's
        filled images: horizontal from left or right, vertical from bottom
        or top, radial90 from a corner (bottom-left ...), radial180 from an
        edge's middle, radial360 about its centre from an edge; amount 0
        to 1)
        transition: <what> <duration> [<ease>], ...: what (background,
            color, border, border-color, border-width, border-radius,
            box-shadow, opacity, width, height, all) eases from what's
            shown to its new value over the duration (0.2s, 150ms), as
            animz.h tweens (kui's animz_api, kui_animz). Eases: linear,
            ease (the default; cubic out), ease-in, ease-out, ease-in-out,
            and animz's: quad, cubic, quart, quint, sin, expo, circ, back,
            elastic or bounce, each -in, -out or -in-out (back-out).
            width and height as CSS's: between two lengths or two percents
            (else at once). kui_animating says whether any is still going.
            layout (kui's own; not in all): its laid-out size and place,
            however they changed (its content, its siblings, its styles),
            ease from where it's shown: sized mid-way (its content laid out
            in that), moved as it's drawn (its children with it); not when
            the area's size changes. Input finds it where it's laid out.
    Values: <n>px, <n>%, numbers, #rgb #rrggbb #rrggbbaa, rgb() rgba(),
    color(srgb | srgb-linear | display-p3 | display-p3-linear r g b [/ a]),
    a few color names, keywords, strings, var(--name).
*/

#include "koivg.h"
#include "layz.h"
#include "animz.h"
#include "spritez.h"
// (ropez's engine: an input's history)
#if defined(ROPEZ_H) && !defined(ROPEZ_ENGINE)
#   error "kui.h needs ropez.h's engine: define ROPEZ_ENGINE before ropez.h is included"
#endif
#ifndef ROPEZ_ENGINE
#   define ROPEZ_ENGINE
#endif
#include "ropez.h"
#ifndef KVG_NO_CRT
#   include <stdarg.h>
#   include <stdio.h>
#endif

#ifndef KUI_EXPORT
#   ifdef KUI_STATIC
#       define KUI_EXPORT static
#   else
#       ifdef __cplusplus
#           define KUI_EXPORT extern "C"
#       else
#           define KUI_EXPORT extern
#       endif
#   endif
#endif

typedef kvg_u32 kui_result;
#define kui_ok 0u
#define kui_error 1u
#define kui_alloc 2u

typedef struct kui kui;

// An element: its slot + 1 | its generation << 20 (0: none). A stale
// handle (its element destroyed) is refused.
typedef kvg_u32 kui_el;

// a listener: every input event on el (and those bubbling up from its
// children), as layz_event has them
typedef void kui_listener(kui * ui, kui_el el, const layz_event * event, void * userdata);

typedef struct kui_options
{
    // memory (NULL: the system's)
    const mems_allocator * allocator;
    // what koivg's colors are (kui_colors_*): CSS's colors as koivg is to
    // have them, and painters' (kuijs's)
    kvg_u32 colors;
    // the most elements at once (4096)
    kvg_u32 max_elements;
    // input's (layz_options: LAYZ_NULL fields their defaults)
    layz_options input;
    // animations' (animz_options: 0 fields their defaults; kui's animz_api,
    // kui_animz, made with them)
    animz_options animz;
    // the clipboard, for inputs' copy, cut and paste (NULL: kui's own, in
    // the app only): its text (NULL: empty), and set
    const char * (*get_clipboard)(void * userdata);
    void (*set_clipboard)(void * userdata, const char * text);
    void * clipboard_userdata;
    // files (@font-face's src: fonts, BMFont's .fnt and its pages, glyph
    // sheets): one's bytes (NULL: none) and their length, freed with
    // free_file when they're used (NULL: no files, no @font-face)
    void * (*load_file)(void * userdata, const char * path, kvg_size * len);
    void (*free_file)(void * userdata, void * data);
    void * file_userdata;
    // a pixel root (0: none): laid out at base_width by base_height (CSS
    // pixels its art's), drawn at the largest whole-number scale the area
    // holds, centred (the rest the host's), input mapped back;
    // image-rendering: pixelated throughout (kui_view: where it's drawn)
    float base_width, base_height;
    // a scale root (0: none; a pixel root comes first): designed at
    // scale_width by scale_height (CSS pixels), the whole area laid out at
    // its own size over a scale, drawn at it, input mapped back (kui_view):
    // kui_scale_match (the default) its width's ratio to scale_width, its
    // height's to scale_height, or between, by scale_match (0 width, 1
    // height; blended in log2, as Unity's CanvasScaler does);
    // kui_scale_expand the smaller ratio (all the design seen, more room
    // along the other side), kui_scale_shrink the larger (the design
    // filling the area, cut along the other)
    float scale_width, scale_height, scale_match;
    kvg_u32 scale_mode;
    // boxes laid out with their edges on whole device pixels (as the root's
    // -kui-snap: pixel): crisp, not smeared over two, at the scale kui_draw
    // last drew at (its kvg transform's); their rounded edges' antialiasing
    // half a device pixel, not half a unit
    kvg_bool snap;
    kvg_bool is_initialized;
} kui_options;

// kui_options.scale_mode (and -kui-scale-root's)
typedef enum kui_scale_mode_enum
{
    kui_scale_match = 0,
    kui_scale_expand = 1,
    kui_scale_shrink = 2,
} kui_scale_mode_enum;

// kui_options.colors:
// - linear (the default): koivg works in linear light, as it's made to
//   (blended, filtered and antialiased in it), its target encoded as it's
//   written: kvg_encode's sRGB, or an _SRGB format (UNORM_SRGB: the GPU
//   decodes and encodes as it blends). CSS's sRGB colors are decoded.
// - srgb: koivg works in sRGB's values, as browsers blend: CSS's colors
//   as written, its target written as is (kvg_encoding_linear, a UNORM
//   format)
typedef enum kui_colors_enum
{
    kui_colors_linear = 0,
    kui_colors_srgb = 1,
} kui_colors_enum;

// keys (layz_key.key, as GLFW's) and modifiers (layz_key.mods, as GLFW's)
// inputs and buttons know; text typed comes as a key with a codepoint
#define KUI_KEY_SPACE 32u
#define KUI_KEY_ESCAPE 256u
#define KUI_KEY_ENTER 257u
#define KUI_KEY_TAB 258u
#define KUI_KEY_BACKSPACE 259u
#define KUI_KEY_DELETE 261u
#define KUI_KEY_RIGHT 262u
#define KUI_KEY_LEFT 263u
#define KUI_KEY_DOWN 264u
#define KUI_KEY_UP 265u
#define KUI_KEY_HOME 268u
#define KUI_KEY_END 269u
#define KUI_KEY_A 65u
#define KUI_KEY_C 67u
#define KUI_KEY_V 86u
#define KUI_KEY_X 88u
#define KUI_KEY_Y 89u
#define KUI_KEY_Z 90u
#define KUI_MOD_SHIFT 1u
#define KUI_MOD_CONTROL 2u
#define KUI_MOD_ALT 4u
#define KUI_MOD_SUPER 8u

// shortcuts: how many times key was pressed (held: repeated) in the last
// update with exactly mods (KUI_MOD_*), the focus not in an input (an
// input's keys its own: its undo, its copy); an app's (Ctrl or Super with Z
// for its undo)
KUI_EXPORT kvg_u32 kui_pressed(const kui * ui, kvg_u32 key, kvg_u32 mods);

// the last update's keys pressed (and repeated), an input's too, each with
// the element the focus was in (0: none) and whether that was an input
typedef struct kui_key_event
{
    layz_key key;
    kui_el focus;
    kvg_bool typing;
} kui_key_event;
// those whose focus was el or in it (el 0: all of them): how many, the
// first cap of them in out (NULL: counted)
KUI_EXPORT kvg_u32 kui_keys_in(const kui * ui, kui_el el, kui_key_event * out, kvg_u32 cap);
// the modifiers held (KUI_MOD_*) as the last update's input had them
KUI_EXPORT kvg_u32 kui_mods(const kui * ui);

// which keys the last update's state takes (an engine's: the rest its own,
// its menus' Cmd+Q, Cmd+P): a text field focused (its typing, moves and
// edits), something focused (Tab, Enter, Space, arrows), text selected
// (its copy), the shortcuts asked for (kui_pressed's, as the last frame
// asked them). Its state copied (kui_get_keys), it's asked from any thread
// (kui_keys_take)
typedef struct kui_keys
{
    kvg_bool typing, focused, selected;
    kvg_u32 asked_n;
    layz_key asked[32];
} kui_keys;
KUI_EXPORT void kui_get_keys(const kui * ui, kui_keys * keys);
KUI_EXPORT kvg_bool kui_keys_take(const kui_keys * keys, kvg_u32 key, kvg_u32 mods);

// style properties (longhands; shorthands parse into them)
typedef enum kui_prop_enum
{
    kui_prop_width = 0, kui_prop_height, kui_prop_min_width, kui_prop_max_width, kui_prop_min_height, kui_prop_max_height,
    kui_prop_padding_top, kui_prop_padding_right, kui_prop_padding_bottom, kui_prop_padding_left, kui_prop_gap,
    kui_prop_flex_direction, kui_prop_justify_content, kui_prop_align_items, kui_prop_overflow_x, kui_prop_overflow_y,
    kui_prop_display, kui_prop_position, kui_prop_top, kui_prop_right, kui_prop_bottom, kui_prop_left, kui_prop_z_index,
    kui_prop_aspect_ratio,
    kui_prop_background, kui_prop_color, kui_prop_border_width, kui_prop_border_color,
    kui_prop_radius_top_left, kui_prop_radius_top_right, kui_prop_radius_bottom_right, kui_prop_radius_bottom_left,
    kui_prop_shadow_x, kui_prop_shadow_y, kui_prop_shadow_blur, kui_prop_shadow_color, kui_prop_opacity,
    kui_prop_font_size, kui_prop_font_family, kui_prop_font_weight, kui_prop_text_align, kui_prop_scrollbar_color,
    kui_prop_translate_x, kui_prop_translate_y, kui_prop_transition,
    kui_prop_caret_color, kui_prop_selection_color, kui_prop_placeholder_color,
    kui_prop_font_style, kui_prop_text_decoration,
    kui_prop_backdrop_filter,
    kui_prop_flex_grow, kui_prop_flex_shrink, kui_prop_align_self,
    kui_prop_flex_wrap, kui_prop_align_content, kui_prop_row_gap, kui_prop_column_gap,
    kui_prop_grid_template_columns, kui_prop_grid_template_rows, kui_prop_grid_auto_rows, kui_prop_grid_column, kui_prop_grid_row,
    kui_prop_justify_items,
    kui_prop_order, kui_prop_flex_basis, kui_prop_justify_self, kui_prop_grid_auto_flow, kui_prop_grid_auto_columns,
    kui_prop_grid_template_areas, kui_prop_grid_area,
    kui_prop_user_select, kui_prop_cursor,
    kui_prop_image_rendering, kui_prop_pixel_unit,
    kui_prop_background_image, kui_prop_background_repeat, kui_prop_border_image, kui_prop_pixel_root, kui_prop_scale_root,
    kui_prop_anchor_min, kui_prop_anchor_max, kui_prop_pivot, kui_prop_offset_min, kui_prop_offset_max,
    kui_prop_transform, kui_prop_transform_origin, kui_prop_perspective, kui_prop_perspective_origin, kui_prop_backface_visibility,
    kui_prop_pointer_events, kui_prop_tint, kui_prop_background_size, kui_prop_fill,
    kui_prop_filter, kui_prop_mix_blend_mode, kui_prop_text_stroke_width, kui_prop_text_stroke_color,
    kui_prop_snap,
    kui_prop_count,
} kui_prop_enum;
typedef kvg_u32 kui_prop;

typedef enum kui_unit_enum
{
    // not set (the property's initial value, or its parent's if it inherits)
    kui_unit_none = 0,
    kui_unit_px,
    kui_unit_percent,
    kui_unit_number,
    kui_unit_color,
    kui_unit_keyword,
    kui_unit_string,
    // var(--string)
    kui_unit_var,
} kui_unit_enum;
typedef kvg_u32 kui_unit;

typedef enum kui_keyword_enum
{
    kui_keyword_auto = 0, kui_keyword_grow, kui_keyword_row, kui_keyword_column,
    kui_keyword_start, kui_keyword_center, kui_keyword_end,
    kui_keyword_visible, kui_keyword_hidden, kui_keyword_scroll,
    kui_keyword_flex, kui_keyword_none, kui_keyword_static, kui_keyword_absolute,
    kui_keyword_left, kui_keyword_right, kui_keyword_fixed,
    kui_keyword_normal, kui_keyword_italic, kui_keyword_underline, kui_keyword_line_through,
    kui_keyword_space_between, kui_keyword_space_around, kui_keyword_space_evenly,
    kui_keyword_wrap, kui_keyword_nowrap, kui_keyword_grid, kui_keyword_stretch, kui_keyword_dense, kui_keyword_baseline,
    kui_keyword_text,
    kui_keyword_default, kui_keyword_pointer, kui_keyword_move, kui_keyword_grab, kui_keyword_grabbing, kui_keyword_not_allowed,
    kui_keyword_crosshair, kui_keyword_ew_resize, kui_keyword_ns_resize, kui_keyword_nwse_resize, kui_keyword_nesw_resize,
    kui_keyword_pixelated, kui_keyword_crisp_edges, kui_keyword_smooth,
    kui_keyword_repeat, kui_keyword_no_repeat, kui_keyword_kui_anchor,
    kui_keyword_pixel,
} kui_keyword_enum;
typedef kvg_u32 kui_keyword;

typedef struct kui_value
{
    kui_unit unit;
    float number;
    kvg_color color;
    kui_keyword keyword;
    // a string's (font-family, transition) or var's name (without --)
    const char * string;
    // a percent's pixels more (calc(100% + 8px))
    float offset;
} kui_value;

typedef struct kui_decl
{
    kui_prop prop;
    kui_value value;
} kui_decl;

#define KUI_PX(n) ((kui_value){ .unit = kui_unit_px, .number = (float)(n) })
#define KUI_PERCENT(n) ((kui_value){ .unit = kui_unit_percent, .number = (float)(n) })
#define KUI_NUMBER(n) ((kui_value){ .unit = kui_unit_number, .number = (float)(n) })
#define KUI_RGBA(r, g, b, a) ((kui_value){ .unit = kui_unit_color, .color = { .c = { (r), (g), (b), (a) } } })
#define KUI_KEYWORD(k) ((kui_value){ .unit = kui_unit_keyword, .keyword = (k) })
#define KUI_STRING(s) ((kui_value){ .unit = kui_unit_string, .string = (s) })
#define KUI_VAR(name) ((kui_value){ .unit = kui_unit_var, .string = (name) })

KUI_EXPORT void kui_options_init(kui_options * options);
KUI_EXPORT kui_result kui_init(kui ** ui, const kui_options * options);
KUI_EXPORT void kui_deinit(kui * ui);

// the tree: its root (a box filling the area), elements made by tag (box,
// text, button, scroll, input, textarea, select, option, span; any other
// name a box), put
// in, moved and taken out. A text of spans (span, b, strong, i, em, u, s;
// spans in spans too) is rich text: its spans' texts in their styles
// (color, font-*, text-decoration), one text laid out and wrapped. An
// input is a line of text the user edits: focused (a press, Tab,
// kui_focus), typed into (keys with codepoints), its caret moved (arrows
// over graphemes, by words with Alt or Control, Home, End),
// selected (Shift, the mouse, two and three clicks), copied, cut and pasted
// (Control or Super with C, X, V; the clipboard kui_options gives), Enter
// submitting it. A textarea is paragraphs of text wrapped at its width, as
// an input with Up and Down, Home and End its line's, Enter a newline (with
// Control or Super submitting), three clicks a paragraph, scrolled (the
// wheel, and to its caret). A select is a choice of its options (option
// elements: text, and a value, kui_set_value's, else their text): the
// one of its value (kui_set_value; else its first) shown in it, the user's
// choice (kui_changed) its value. Clicked, or Enter or Space when it's
// focused, it opens (:open): its options in its picker (an element of its
// own, styled as picker: select:open > picker shows it), under it (at
// least as wide), its option :checked. A click on one chooses it; Up and
// Down choose the one before or after; Escape, a press outside it, or the
// focus leaving close it. Its picker scrolls (max-height and overflow-y:
// scroll, as kui's default sheet's), to its option as it opens and as
// keys choose. It's as wide as its widest option, its arrow drawn in its
// right padding. Texts are selected by the mouse (user-select: text, not
// in an input nor a draggable): a press on what can be selected (not in a
// painter's element) at the text nearest it, dragged to the text nearest the pointer (across texts,
// in the tree's order), two clicks a word, three a line, any press ending
// it (with Shift, a press moves its focus there); with Control or Super, C
// copies it and A selects all the texts (the focus not in an input). A
// finger held (a long press) selects the word under it, and its drag then
// selects on (a finger's drag otherwise scrolls). Dragged past the edge of
// the scroller it began in, the selection scrolls it.
KUI_EXPORT kui_el kui_root(const kui * ui);
KUI_EXPORT kui_el kui_create(kui * ui, const char * tag);
// el and its children destroyed (out of the tree first)
KUI_EXPORT void kui_destroy(kui * ui, kui_el el);
KUI_EXPORT kui_result kui_append(kui * ui, kui_el parent, kui_el child);
KUI_EXPORT kui_result kui_insert_before(kui * ui, kui_el sibling, kui_el child);
KUI_EXPORT void kui_remove(kui * ui, kui_el el);
KUI_EXPORT kui_el kui_parent(const kui * ui, kui_el el);
KUI_EXPORT kui_el kui_first_child(const kui * ui, kui_el el);
KUI_EXPORT kui_el kui_next_sibling(const kui * ui, kui_el el);

// what an element is and has
KUI_EXPORT kui_result kui_set_id(kui * ui, kui_el el, const char * id);
KUI_EXPORT kui_result kui_add_class(kui * ui, kui_el el, const char * name);
// classes it has while a size holds (breakpoints, as CSS's container
// queries): spec "name: condition; ..." (NULL or "": none), each condition
// "width < 600", "height >= 300" (its parent's box: the one it's placed
// in) or "window.width > 1200" (the area it's laid out in), joined by
// "and" (<, <=, >, >=, ==). Worked out as it's laid out: one that changes
// is restyled and laid out again in the same kui_update (none a frame
// late). kui_has_class sees them; the immediate API's classes don't touch
// them.
KUI_EXPORT kui_result kui_set_size_classes(kui * ui, kui_el el, const char * spec);
KUI_EXPORT kui_result kui_remove_class(kui * ui, kui_el el, const char * name);
KUI_EXPORT kvg_bool kui_has_class(const kui * ui, kui_el el, const char * name);
KUI_EXPORT kui_result kui_set_text(kui * ui, kui_el el, const char * text);
// an input's or textarea's: its value (its text: kui_set_text sets it
// too), as the app sets it (its selection kept where it can be) and as it is
// now; a select's (its option's) or an option's; its placeholder; its
// selection (codepoints, from anchor to caret). A text's selection: the
// selection's set in it (kui_select), its part of it (kui_selection)
KUI_EXPORT kui_result kui_set_value(kui * ui, kui_el el, const char * value);
KUI_EXPORT const char * kui_get_value(const kui * ui, kui_el el);
KUI_EXPORT kui_result kui_set_placeholder(kui * ui, kui_el el, const char * text);
KUI_EXPORT kui_result kui_select(kui * ui, kui_el el, kvg_u32 anchor, kvg_u32 caret);
KUI_EXPORT void kui_selection(const kui * ui, kui_el el, kvg_u32 * anchor, kvg_u32 * caret);
// the text selected (in texts: see kui_root's), into out (cap bytes, with
// its terminator; NULL measures): its length
KUI_EXPORT kvg_size kui_selected_text(const kui * ui, char * out, kvg_size cap);
// whether the user changed an input's (or a select's) value, or pressed
// Enter in it, in the last update
KUI_EXPORT kvg_bool kui_changed(const kui * ui, kui_el el);
KUI_EXPORT kvg_bool kui_submitted(const kui * ui, kui_el el);
// the focus moved to el (0: none), at the next update
KUI_EXPORT void kui_focus(kui * ui, kui_el el);
KUI_EXPORT kui_result kui_set_disabled(kui * ui, kui_el el, kvg_bool disabled);
// dragged by the pointer (kui_dragged; :active while it is)
KUI_EXPORT kui_result kui_set_draggable(kui * ui, kui_el el, kvg_bool draggable);
// the wheel over it (or what's in it) its own, not its scrollers' (a number
// field's, stepped by it): kui_wheeled
KUI_EXPORT kui_result kui_set_wheel(kui * ui, kui_el el, kvg_bool wheel);
// its inline style ("width: 10px; color: red"), after its rules'
KUI_EXPORT kui_result kui_set_style(kui * ui, kui_el el, const char * declarations);
// by name: id, class (space separated, all of them), style, text, value,
// placeholder, disabled, draggable, paint (a painter's name), data
KUI_EXPORT kui_result kui_set_attr(kui * ui, kui_el el, const char * name, const char * value);
KUI_EXPORT kui_result kui_listen(kui * ui, kui_el el, kui_listener * listener, void * userdata);
// its layout (after kui_update): its box and what of it is visible
KUI_EXPORT layz_bounds kui_bounds(const kui * ui, kui_el el);

// A painter: the app's own koivg drawing on an element (a canvas, say; any
// element can have one), in its content box: the origin its top left,
// width by height, faded with it (clipped to its box where it clips:
// overflow hidden or scroll; else free to draw past it, as CSS's visible
// overflow: a clip costs, most in perspective, where it's a coverage
// clip; still in the clips of the elements above it), over its
// background and border, under its children. It's called in kui_draw, so
// it paints only when kui is drawn: kui_repaint (or new data) changes
// kui_draw_hash, for a host drawing only when that changes.
typedef void kui_painter(kui * ui, kui_el el, float width, float height, void * userdata);
KUI_EXPORT kui_result kui_set_painter(kui * ui, kui_el el, kui_painter * painter, void * userdata);
// a painter by name, for elements' paint attributes (kui_set_attr's, JSX's
// <canvas paint="name">): looked up as they're drawn (NULL: none)
KUI_EXPORT kui_result kui_add_painter(kui * ui, const char * name, kui_painter * painter, void * userdata);
KUI_EXPORT void kui_repaint(kui * ui, kui_el el);
// where its painter paints: its content box, as drawn (after kui_update;
// x and y in kui's space, as input's)
KUI_EXPORT void kui_paint_box(const kui * ui, kui_el el, float * x, float * y, float * width, float * height);
// its style as computed and shown (mid-transition), for a painter: colors
// as kui's rules have them (sRGB, unconverted), its opacity its own, and its
// state
typedef struct kui_computed
{
    kvg_color color, background, border_color;
    float border_width, radii[4], font_size, font_weight, opacity;
    const char * font_family;
    kvg_bool hover, active, focus, disabled;
} kui_computed;
KUI_EXPORT kvg_bool kui_get_computed(const kui * ui, kui_el el, kui_computed * computed);
// the pointer, as the last update's input had it (false: none yet)
KUI_EXPORT kvg_bool kui_pointer(const kui * ui, layz_point * point);
// called at the end of each kui_update, laid out, before it's drawn
// (kuijs's: its JS painters paint here, at their sizes); one at a time,
// NULL none
typedef void kui_laid_out(kui * ui, void * userdata);
KUI_EXPORT void kui_on_laid_out(kui * ui, kui_laid_out * laid_out, void * userdata);
// a CSS color, as kui's rules have it (in kui_options.colors's space)
KUI_EXPORT kvg_bool kui_parse_color(const kui * ui, const char * css, kvg_color * color);
// kui_options.colors
KUI_EXPORT kvg_u32 kui_colors(const kui * ui);
// the options it was made with (another kui made like it: a preview's)
KUI_EXPORT const kui_options * kui_get_options(const kui * ui);
// its data attribute (the painter's to read; NULL: none): a new one repaints it
KUI_EXPORT kui_result kui_set_data(kui * ui, kui_el el, const char * data);
KUI_EXPORT const char * kui_get_data(const kui * ui, kui_el el);
KUI_EXPORT kui_el kui_find(const kui * ui, const char * id);

// rules: parsed ("selector, selector { prop: value; ... } ..."), or one
// selector's declarations from C
KUI_EXPORT kui_result kui_add_rules(kui * ui, const char * css);
// rules added once (keyed: the same key again adds nothing): a layout
// component's css, as each of its builds asks for it
KUI_EXPORT kui_result kui_add_rules_once(kui * ui, kvg_u64 key, const char * css);
// @font-face rules' fonts loaded (kui_options.load_file) and added to
// koivg (its api current): OpenType as it is; BMFont (src a .fnt, its pages
// beside it) and grid sheets (src an image: -kui-glyph-grid: W H; and
// -kui-glyph-origin: X Y, -kui-glyph-baseline, -kui-glyph-columns,
// -kui-glyph-spacing, -kui-glyph-codes as a unicode-range) built as
// bitmap fonts of font-family's name, coverage where their ink is one
// color (tinted by the text's), else color (HWOTF_WRITER: else refused).
// kui_update loads those not loaded; the first failure, else kui_ok.
KUI_EXPORT kui_result kui_load_fonts(kui * ui);
// A sprite set (spritez.h's, kept while it's used) by name: CSS's sprite(name,
// sprite) and <sprite set=name>; images the koivg image of each of its
// images (copied)
KUI_EXPORT kui_result kui_add_sprites(kui * ui, const char * name, const spritez_set * set, const kvg_u32 * images);
// A sprite set of textures (an engine's: Unity's Sprite Atlases and sliced
// textures, drawn from its textures in place), as kui_add_sprites: body
// @sprites' sprite and animation declarations (rects in its images' texels
// from their top left; "image n" a sprite of the nth, else the first),
// textures its images (koi's or the CPU's, copied; the textures kept by the
// caller while the set's used: a texture's quality kvg_quality_nearest,
// drawn so whatever image-rendering says: Unity's Point filter), flip_y:
// their rows bottom up (Unity's)
KUI_EXPORT kui_result kui_add_texture_sprites(kui * ui, const char * name, const char * body, const kvg_texture * textures,
    kvg_u32 textures_n, kvg_bool flip_y);
// @sprites rules' sets loaded (kui_options.load_file) and registered (as
// kui_add_sprites; koivg's api current): src a PNG (a koivg image of it);
// aseprite an Aseprite export's sprites and tags; and sprites and
// animations, one a declaration:
//     name: x y w h [/ top right bottom left [tile|stretch|round]] [pivot x y]
//     name: sprite ms, sprite ms, ... [forward|reverse|ping-pong|ping-pong-reverse] [repeat n]
// kui_update loads those not loaded; the first failure, else kui_ok.
KUI_EXPORT kui_result kui_load_sprites(kui * ui);
// where the tree's drawn in the area (a pixel root's offset and scale; else
// 0, 0 and 1): a point of the area is (x + scale * px, y + scale * py)
KUI_EXPORT void kui_view(const kui * ui, float * x, float * y, float * scale);
KUI_EXPORT kui_result kui_add_rule(kui * ui, const char * selector, const kui_decl * decls, kvg_u32 decls_n);

// A frame: styles, layout in width by height, input (listeners called),
// then (in a koivg frame) drawn. Changes to the tree and styles show at the
// next update (an element destroyed or removed is gone at once).
KUI_EXPORT kui_result kui_update(kui * ui, const layz_input * input, float dt, float width, float height);
KUI_EXPORT kui_result kui_draw(kui * ui);
// what kui_draw would draw (after kui_update): a hash of it (the same: no
// need to draw again), and where (kui's elements' bounds, their shadows'
// too; the root's own only where it draws: a background, border or shadow)
KUI_EXPORT kvg_u64 kui_draw_hash(const kui * ui);
KUI_EXPORT layz_bounds kui_draw_bounds(const kui * ui);
// how many elements are mid-transition (frames still to draw if some are)
KUI_EXPORT kvg_u32 kui_animating(const kui * ui);
// its clock: the seconds its updates have stepped (kui_update's dt)
KUI_EXPORT double kui_get_clock(const kui * ui);
// the mouse pointer's shape over what's under it (after kui_update), for
// the host to show: its cursor style's (inherited), auto's text over an
// input or text that can be selected (and while a selection's dragged),
// else default
typedef enum kui_cursor_enum
{
    kui_cursor_default = 0, kui_cursor_text, kui_cursor_pointer, kui_cursor_move, kui_cursor_grab, kui_cursor_grabbing,
    kui_cursor_not_allowed, kui_cursor_crosshair, kui_cursor_ew_resize, kui_cursor_ns_resize, kui_cursor_nwse_resize,
    kui_cursor_nesw_resize,
} kui_cursor_enum;
typedef kvg_u32 kui_cursor;
KUI_EXPORT kui_cursor kui_get_cursor(const kui * ui);
// its CSS name (default, text, pointer, ...)
KUI_EXPORT const char * kui_cursor_name(kui_cursor cursor);
// kui's animations' api (animz.h): the app's own tweens and graphs, on
// kui's clock (kui_update ticks it)
KUI_EXPORT animz_api * kui_animz(kui * ui);
// its input's (layz_api: focus, options)
KUI_EXPORT layz_api * kui_input(kui * ui);

// The immediate API: a tree built again each frame, before kui_update,
// between kui_begin and kui_end, kept as the retained one. Each element
// made is last frame's under the same parent with the same key and tag
// (moved into place), or a new one; at its parent's close, the immediate
// children not made again are destroyed (retained ones are left).
// Keys: a string (unique among its siblings), with kui_index's number if
// one was given, or NULL: by its place among its unkeyed siblings.
// classes: all its classes (space separated; NULL none). Setting what's
// unchanged changes nothing: an unchanged frame restyles nothing.

// a build into parent's children (0: the root's)
KUI_EXPORT kui_result kui_begin(kui * ui, kui_el parent);
// every element closed (kui_error if some were left open)
KUI_EXPORT kui_result kui_end(kui * ui);
// an element with children (made between this and its kui_close)
KUI_EXPORT kui_el kui_open(kui * ui, const char * tag, const char * key, const char * classes);
KUI_EXPORT void kui_close(kui * ui);
// an element without
KUI_EXPORT kui_el kui_leaf(kui * ui, const char * tag, const char * key, const char * classes);
KUI_EXPORT kui_el kui_text(kui * ui, const char * key, const char * classes, const char * text);
// a span of text (tag: span, b, strong, i, em, u or s; NULL: span) in a
// text opened with kui_open: rich text, each span in its own style
KUI_EXPORT kui_el kui_span(kui * ui, const char * tag, const char * key, const char * classes, const char * text);
// a button: its clicks in the last update (0: none; 2: a double click, 3
// a triple; Enter or Space 1)
KUI_EXPORT int kui_button(kui * ui, const char * key, const char * classes, const char * label);
// an input of buffer's text (cap bytes): the user's edits in the last update
// copied into it (true), else it set from it
KUI_EXPORT kvg_bool kui_text_input(kui * ui, const char * key, const char * classes, char * buffer, kvg_size cap);
// a textarea of buffer's text, as kui_text_input
KUI_EXPORT kvg_bool kui_text_area(kui * ui, const char * key, const char * classes, char * buffer, kvg_size cap);
// a select of labels' options: the user's choice in the last update into
// chosen (an index; true), else it set from chosen
KUI_EXPORT kvg_bool kui_choose(kui * ui, const char * key, const char * classes, const char * const * labels, kvg_u32 labels_n, kvg_u32 * chosen);
// a canvas painted by painter (its size its style's)
KUI_EXPORT kui_el kui_canvas(kui * ui, const char * key, const char * classes, kui_painter * painter, void * userdata);
// the next element's key's number (a loop's index, a record's id)
KUI_EXPORT void kui_index(kui * ui, kvg_u32 index);
// on the element last made (or closed): its handle, inline style, id,
// whether it's disabled
KUI_EXPORT kui_el kui_last(const kui * ui);
KUI_EXPORT void kui_style(kui * ui, const char * declarations);
KUI_EXPORT void kui_id(kui * ui, const char * id);
KUI_EXPORT void kui_disabled(kui * ui, kvg_bool disabled);
KUI_EXPORT void kui_draggable(kui * ui, kvg_bool draggable);

// Components (kuix's, or the app's): state kept for an instance of name
// with key (0: none) under the element open, as long as it's made each
// build (freed at the end of one it isn't); fresh: just made (zeroed).
// Keys of the elements made inside it are its own (the same keys in
// another instance apart). Each begin its end.
KUI_EXPORT void * kui_component_begin(kui * ui, const char * name, kvg_u64 key, kvg_size state_size, kvg_bool * fresh);
KUI_EXPORT void kui_component_end(kui * ui);
// Right after its begin: the instance's elements as its last build made
// them kept whole (moved into place; the components inside them kept too),
// instead of made again, if nothing happened in them in the last update
// (an event, an edit) and they're as that build left them. False: made
// again as usual. A component whose output can't have changed (its props
// and state as they were: kuijs's) skips its build.
KUI_EXPORT kvg_bool kui_component_keep(kui * ui);
// a string formatted (printf's) into the build's memory: good until the
// next kui_begin (set text, styles and classes copy it)
KUI_EXPORT const char * kui_fmt(kui * ui, const char * format, ...);
// a string's 64-bit hash (keys)
KUI_EXPORT kvg_u64 kui_hash(const char * s);

// What happened to an element in the last update (any API's): its events
// (a mask of 1 << layz_event_kind; a button's Enter or Space a click),
// its clicks (or taps: 0 none, 2 a double click, 3 a triple), and its
// state now.
KUI_EXPORT kvg_u32 kui_happened(const kui * ui, kui_el el);
KUI_EXPORT int kui_clicked(const kui * ui, kui_el el);
// the element under a point (laid out at the last update; a scroller for
// its scrollbar; the root where nothing else is)
KUI_EXPORT kui_el kui_hit(const kui * ui, float x, float y);
KUI_EXPORT kvg_bool kui_hovered(const kui * ui, kui_el el);
KUI_EXPORT kvg_bool kui_active(const kui * ui, kui_el el);
KUI_EXPORT kvg_bool kui_focused(const kui * ui, kui_el el);
// whether it was dragged in the last update, and how far (delta, if not
// NULL)
KUI_EXPORT kvg_bool kui_dragged(const kui * ui, kui_el el, layz_point * delta);
// whether the wheel moved over it in the last update (kui_set_wheel's), and
// how far (delta, if not NULL: the host's wheel units, up positive)
KUI_EXPORT kvg_bool kui_wheeled(const kui * ui, kui_el el, layz_point * delta);
// its :hover and :active styles forced on (as if hovered or pressed; an
// editor's preview), with what input gives it
KUI_EXPORT void kui_force_state(kui * ui, kui_el el, kvg_bool hover, kvg_bool active);
// its box as laid out (after kui_update): its padding (left, top, right,
// bottom), its gaps (between its children along its flow, and between its
// lines: a grid's columns' and rows'), whether its flow's a row, whether
// it's a grid
KUI_EXPORT kvg_bool kui_box_model(const kui * ui, kui_el el, float padding[4], float gaps[2], kvg_bool * row, kvg_bool * grid);
// whether its parent lays it out by anchors (display: anchor), and its rect
// there (anchors, pivot, offsets: layz's; rect may be NULL)
KUI_EXPORT kvg_bool kui_anchored(const kui * ui, kui_el el, layz_rect * rect);
// a grid's tracks as laid out: their sizes (its columns', then its rows',
// up to cap), how many of each; 0: not a grid
KUI_EXPORT kvg_u32 kui_grid_tracks(const kui * ui, kui_el el, float * sizes, kvg_u32 cap, kvg_u32 * columns_n, kvg_u32 * rows_n);

#endif // KUI_H

#ifdef KUI_IMPLEMENTATION
#ifndef KUI_IMPLEMENTED
#define KUI_IMPLEMENTED

#ifndef KUI_NO_SPRITEZ_IMPLEMENTATION
#   define SPRITEZ_IMPLEMENTATION
#   include "spritez.h"
#endif
#ifndef KUI_NO_ROPEZ_IMPLEMENTATION
#   define ROPEZ_IMPLEMENTATION
#   include "ropez.h"
#endif

#define KUI__SLOT_BITS 20u
#define KUI__SLOT_MASK ((1u << KUI__SLOT_BITS) - 1u)
#define KUI__BAR_ID 0x80000000u
// (its parts' chunks' bytes, and how many it takes from its allocator at once)
#define KUI__PART_CHUNK 8192u
#define KUI__PART_CHUNKS_A_BLOCK 8u
#define KUI__MAX_COMPOUNDS 8
#define KUI__MAX_SELECTOR_CLASSES 4

// element state (the pseudo-classes)
#define KUI__HOVER (1u << 0)
#define KUI__ACTIVE (1u << 1)
#define KUI__FOCUS (1u << 2)
#define KUI__DISABLED (1u << 3)
#define KUI__ROOT (1u << 4)
// a select's menu shown; the option it has
#define KUI__OPEN (1u << 5)
#define KUI__CHECKED (1u << 6)

// a compound selector (tag, #id, .classes, :states), and how it's joined
// to the next one left (descendant or child)
typedef struct kui__compound
{
    kvg_u32 tag;
    kvg_u32 id;
    kvg_u32 classes[KUI__MAX_SELECTOR_CLASSES];
    kvg_u32 classes_n;
    kvg_u32 states;
    kvg_bool child;
} kui__compound;

typedef struct kui__rule
{
    // compounds right to left
    kui__compound compounds[KUI__MAX_COMPOUNDS];
    kvg_u32 compounds_n;
    kvg_u32 specificity;
    kvg_u32 order;
    kvg_u32 decls_at;
    kvg_u32 decls_n;
} kui__rule;

// a style worked out: what layz doesn't keep
// what transitions: groups of a style's values
enum
{
    kui__group_background = 0,
    kui__group_color,
    kui__group_border_color,
    kui__group_shadow_color,
    kui__group_border_width,
    kui__group_radius,
    kui__group_shadow,
    kui__group_opacity,
    // sizes (as CSS: between fixed values, or percents)
    kui__group_width,
    kui__group_height,
    // transform: its progress from the transform shown to its own (0 to 1)
    kui__group_transform,
    kui__groups,
    // its laid-out size and place, however they changed (not in all)
    kui__group_layout = kui__groups,
};

// A transform function as written: its kind, its arguments (lengths in
// pixels, or (pct's bits) percents of its box's size; angles in radians)
typedef struct kui__tf
{
    kvg_u8 fn, n;
    kvg_u16 pct;
    float a[16];
} kui__tf;

// a transform-origin's or perspective-origin's place: x and y, each a
// fraction of its size or (px) pixels; set: written
typedef struct kui__origin
{
    float v[2];
    kvg_bool px[2], set;
} kui__origin;

typedef struct kui__style
{
    kvg_color background, color, border_color, shadow_color, scrollbar_color;
    // an input's
    kvg_color caret_color, selection_color, placeholder_color;
    // its corners': top left, top right, bottom right, bottom left
    float radii[4];
    // its shadow's x, y and blur
    float shadow[3];
    // its backdrop filter's functions (as written; NULL: none); its own
    // filter's (it and what's in it drawn into a layer, filtered), and that
    // layer's blend mode (mix-blend-mode's: a kvg_mix)
    const char * backdrop, * filter;
    kvg_u32 mix;
    // -webkit-text-stroke (inherited): its text's outline's width (0: none)
    // and color (its color where unset)
    float text_stroke;
    kvg_color text_stroke_color;
    kvg_bool text_stroke_colored;
    // opacity: its own (its parents' multiplied in as it's drawn)
    float border_width, opacity, font_size, font_weight;
    // its width's and height's (layz_sizing's): value, min and max, and kind
    float size[2][3];
    kvg_u32 size_kind[2];
    // its transitions' durations (0: none; layout's last), and eases
    // (animz's)
    float transition[kui__groups + 1];
    animz_u16 ease[kui__groups + 1];
    // font-family (an atom's string, NULL: the default); italic, and
    // decorations (1 underline, 2 line-through)
    const char * font_family;
    kvg_bool italic;
    kvg_u32 decoration;
    kvg_u32 text_align;
    // user-select (inherited): its text selectable (0), or not (1: none);
    // cursor (inherited): a kui_cursor's + 1 (0: auto)
    kvg_u32 user_select;
    kvg_u32 cursor;
    // pointer-events (inherited): 1 none (the pointer passes through it to
    // what's under it: a HUD's full-screen box), 0 auto
    kvg_u32 pointer_events;
    // image-rendering: pixelated (or crisp-edges), inherited: pixel fonts on
    // their grid, images nearest; -kui-pixel-unit, inherited (0: found)
    kvg_bool pixelated;
    float pixel_unit;
    // -kui-snap: pixel (the root's alone counts: kui_options.snap's)
    kvg_bool snap;
    // transform (its text, an atom's: NULL none), and its transition's
    // progress (1: shown as it is)
    const char * transform;
    float transform_t;
    // background-image and border-image (their text: sprite(set, name) and
    // keywords; NULL none), background-repeat (repeat: true)
    const char * background_image;
    const char * border_image;
    kvg_bool background_repeat;
    // -kui-tint: its sprites' (background-image's, border-image's, a
    // <sprite>'s, a <bar>'s) colour multiplied by it (tinted: set)
    kvg_color tint;
    kvg_bool tinted;
    // background-size (its text: NULL auto) and -kui-fill (its text: NULL
    // none), read as it's drawn
    const char * background_size;
    const char * fill;
    // -kui-pixel-root (the root's): its base size (0: none);
    // -kui-scale-root (the root's): its design size (0: none), match and
    // mode
    float pixel_root[2];
    float scale_root[3];
    kvg_u32 scale_mode;
    kvg_bool hidden;
    kvg_bool scrolls;
    int order;
    // grid-area's (a name, or lines)
    const char * area;
} kui__style;

// an input's caret place: its x (in its text's space) and line; a line:
// its top and height, its end's x, and its first codepoint
typedef struct kui__caret
{
    float x;
    kvg_u32 line;
} kui__caret;

typedef struct kui__line
{
    float top, height, end;
    kvg_u32 first;
    // its first glyph's x (a text's line aligned; an input's 0)
    float start;
} kui__line;

// An input's paragraph: a line of its value (to a '\n', not it), shaped on
// its own (NULL: empty), its codepoints, and its wrapped lines and height as
// it was flowed
typedef struct kui__para
{
    scripz_text * shaped;
    scripz_size capacity;
    kvg_u32 codepoints, lines;
    float height;
} kui__para;

// (paragraphs' carets, lines, break flags and codepoints, placed: an
// input's, or the ones an edit placed again)
typedef struct kui__placed
{
    kui__caret * carets;
    kui__line * lines;
    scripz_break_flag * breaks;
    scripz_i32 * codepoints;
    kvg_u32 carets_n, carets_cap, lines_n, lines_cap, breaks_n, breaks_cap, codepoints_cap;
} kui__placed;

typedef struct kui__element
{
    layz_node node;
    // a <sprite>'s: its set, sprite and animation (atoms), speed, playing,
    // and when it started (kui's clock); a <bar>'s value, its track's and
    // fill's sprite(set, name)
    kvg_u32 sprite_set, sprite_name, sprite_anim;
    float sprite_speed;
    kvg_bool sprite_playing;
    double sprite_start;
    float bar_value;
    kvg_u32 bar_track, bar_fill;
    kvg_u32 generation;
    kvg_bool alive;
    kvg_u32 tag;
    kvg_u32 id;
    kvg_u32 * classes;
    kvg_u32 classes_n, classes_cap;
    // (kui_set_size_classes': its spec (interned), the classes holding)
    const char * size_spec;
    kvg_u32 size_on[8];
    kvg_u32 size_on_n;
    kvg_u32 state;
    // (kui_force_state's: states styled as if input gave them)
    kvg_u32 forced;
    struct kui__element * parent, * first, * last, * next, * prev;
    // its text, and scripz's of it (made again when it or its font changes)
    char * text;
    scripz_text * shaped;
    kvg_bool text_dirty;
    float natural;
    const char * shaped_family;
    float shaped_size, shaped_weight;
    kvg_bool shaped_italic, shaped_pixelated;
    kvg_u32 shaped_decoration;
    float shaped_pixel_unit;
    // its text shaped or flowed again (kui_draw_hash's)
    kvg_u32 shape_gen;
    kui_decl * inline_decls;
    kvg_u32 inline_n;
    kui__style style;
    // as it's drawn: its style mid-transition, and its opacity with its
    // parents'
    kui__style shown;
    float alpha;
    kvg_bool styled;
    // its transitions (layout's last): running (a mask), each an animz
    // tween writing its value here, done at its end (kui's clock, ms)
    kvg_u32 animating;
    float anim_value[kui__groups + 1][4];
    animz_u64 anim_id[kui__groups + 1];
    animz_u64 anim_end[kui__groups + 1];
    // its layout transition: its size and place in its parent (scroll
    // aside) laid out, shown, and from where; laid out before (else shown
    // where it's laid out)
    kvg_bool laid;
    float layout_target[4], layout_shown[4];
    // where it's drawn (layout's place, its and its parents' layout
    // transitions moving it), and what's seen of that (its parents' clips)
    layz_bounds drawn, drawn_visible, drawn_clip;
    // (backface-visibility: hidden: not drawn when it's seen from behind)
    kvg_bool backface_hidden;
    // its transform's functions (from its style's text), those it
    // transitions from (or, tf_from_set, the matrix it was shown at: a
    // transition cut short), and its origins as written
    kui__tf * tfs, * tf_from;
    kvg_u32 tfs_n, tfs_cap, tf_from_n, tf_from_cap;
    float tf_from_matrix[16];
    kvg_bool tf_from_set;
    kui__origin origin, perspective_origin;
    // its node's optional parts (layz's, from kui's pools: taken when it
    // first needs one, kept till it's destroyed; its node points at those it
    // needs): its grid cell (grid-column, grid-row, grid-area,
    // justify-self), its anchored rect (anchor-min and the rest), its
    // transform and perspective, its place out of the flow (position:
    // absolute or fixed), and a scroller's bar; its perspective and z-index
    // (its floating place's order, and its bar's) as written
    layz_cell * cell;
    layz_rect * rect;
    layz_transform * transform;
    layz_float * floating;
    struct kui__bar * bar;
    float perspective;
    int z;
    // an input's or textarea's: its selection (codepoints: anchor to
    // caret), its text scrolled, its placeholder (shaped, or " ": its line's
    // height), its caret's places (each codepoint's, then the end's) and
    // lines, the caret's blink, and the updates it was changed and
    // submitted in
    kvg_u32 caret, anchor;
    float scroll_x, scroll_y;
    char * placeholder;
    scripz_text * placeholder_shaped;
    scripz_size placeholder_capacity;
    kvg_bool placeholder_dirty;
    kui__caret * carets;
    kvg_u32 carets_n, carets_cap;
    kui__line * lines;
    kvg_u32 lines_n, lines_cap;
    kvg_bool carets_dirty;
    // (a textarea's text's flowed width, and the x Up and Down keep to; the
    // caret to be scrolled into view; its text's break flags and
    // codepoints, its paragraphs' together)
    float flow_width, goal_x;
    kvg_bool has_goal, reveal;
    scripz_break_flag * breaks;
    scripz_i32 * codepoints;
    kvg_u32 breaks_cap, codepoints_cap;
    // a text's: its spans' text (rich: what it's shaped from), the width
    // its text was last flowed at and its carets were placed at, and the
    // codepoints of it selected (kui_draw's, from the ui's selection)
    char * rich_text;
    float flowed, carets_flowed;
    // its text flowed at flowed since it was last shaped (a flow there again
    // changes nothing), and its widths measured since (min and natural)
    kvg_bool flow_valid, measured_valid;
    float measured_min, measured_width;
    kvg_u32 sel_lo, sel_hi;
    float blink;
    kvg_u32 changed_update, submitted_update;
    // its value's history (its first edit's on): undo and redo
    struct kui__history * history;
    // its paragraphs (its carets and lines placed from them; an edit shapes
    // only its own again), the edit since they were (paragraphs [edit_first,
    // + edit_old) became edit_new), and whether all are shaped again (its
    // font changed, its value set)
    kui__para * paras;
    kvg_u32 paras_n, paras_cap;
    kvg_u32 edit_first, edit_old, edit_new;
    kvg_bool edit_pending, reshape_all;
    // an option's value, a select's (its option's: NULL its first), and a
    // select's menu (its picker: its options laid out in it, out of its
    // children)
    char * value;
    struct kui__element * picker;
    // a grid's (display: grid): layz's, its tracks (parsed from their
    // texts) and its tracks' sizes
    struct kui__grid
    {
        layz_grid g;
        layz_track * columns, * rows;
        kvg_u32 columns_cap, rows_cap, sizes_cap;
        const char * columns_text, * rows_text, * auto_text, * areas_text;
        // grid-template-areas': each name's cells (columns and rows from 0,
        // ends past)
        struct kui__area { const char * name; int column, row, column_end, row_end; } * areas;
        kvg_u32 areas_n, areas_cap;
    } * grid;
    // its painter (its own, else its paint attribute's by name), its data,
    // and its paints asked for (kui_draw_hash's)
    kui_painter * painter;
    void * painter_userdata;
    kvg_u32 paint_name;
    char * data;
    kvg_u32 paint_gen;
    // dragged (by input), and how far in its last update
    kvg_bool draggable;
    layz_point dragged;
    // the wheel its own (kui_set_wheel), and how far it moved in its last update
    kvg_bool wheel;
    layz_point wheeled;
    kvg_bool dirty;
    kui_listener * listener;
    void * userdata;
    // scripz's buffer for its text
    scripz_size text_capacity;
    // its inline style's text (unchanged: not parsed again)
    char * style_text;
    // made by the immediate API: its key among its siblings, and the build
    // it was last opened in
    kvg_bool immediate;
    kvg_u64 key;
    kvg_u32 seen;
    // the events (1 << layz_event_kind) of the last update it had any in
    kvg_u32 happened;
    kvg_u32 happened_update;
    // the last update anything happened in it or under it (an event but a
    // scroll, an edit): what keeps a component from being kept
    kvg_u32 stirred_update;
    // and its most clicks (or taps) at once in it
    kvg_u32 clicks;
    // destroyed in an update (input's handlers): freed after it
    kvg_bool doomed;
    struct kui__element * doomed_next;
    // free list
    kvg_u32 next_free;
} kui__element;

// a scroller's scrollbar (pooled): its node (first: its node is it),
// floating at its scroller's right, and its scroller
typedef struct kui__bar
{
    layz_node node;
    layz_float floating;
    layz_scrollbar scrollbar;
    kui__element * of;
} kui__bar;

typedef struct kui__build
{
    kui__element * parent;
    // the child made last (the next goes after it), and how many unkeyed
    kui__element * last;
    kvg_u32 auto_n;
} kui__build;

typedef struct kui__instance
{
    kvg_u64 id;
    // the build's root it was made under, and the build it was last made in
    kui__element * root;
    kvg_u32 seen;
    void * state;
    // the component it was made in (0: none), the build it was last kept in
    // (or kept by one around it), and the elements it made in its parent in
    // its last build: first to last, n of them (keepable: as its begin and
    // end left them)
    kvg_u64 parent;
    kvg_u32 kept;
    kui_el first, last;
    kvg_u32 n;
    kvg_bool keepable;
} kui__instance;

// a component begun: its instance, the element made before it in its
// parent, and the build stack's depth it's in
typedef struct kui__comp
{
    kvg_u64 id;
    struct kui__element * before;
    kvg_u32 depth;
} kui__comp;

typedef struct kui__chunk
{
    struct kui__chunk * next;
    kvg_size size, used;
} kui__chunk;

// an @font-face's descriptors (font-family, src, -kui-glyph-grid, -origin,
// -baseline, -columns, -codes, -spacing), as text
struct kui__font_face { char * values[8]; };

struct kui
{
    mems_allocator allocator;
    kui_options options;
    // device pixels a unit where the last kui_draw drew (its kvg transform's
    // scale; 0: not drawn yet), what snapping (-kui-snap: pixel) rounds to
    float device_scale;
    // its elements' optional parts: a pool a type, each carving chunks
    // (KUI__PART_CHUNK bytes) taken from one list of them (out of
    // chunk_pool, from its allocator; given back at kui_deinit)
    mems_pool chunk_pool;
    mems_chunks part_chunks;
    mems_allocator part_allocator;
    mems_pool cells, rects, transforms, floats, bars, grids;
    kui__element * elements;
    kvg_u32 free_first;
    kui__element * root;
    // the last update's keys pressed (and repeated), the focus not in an
    // input: kui_pressed's
    layz_key pressed[16];
    kvg_u32 pressed_n;
    // the last update's keys, inputs' too, and where the focus was (kui_keys_in's);
    // the modifiers its input held
    kui_key_event keyed[32];
    kvg_u32 keyed_n, mods;
    // the shortcuts kui_pressed was asked for since the last update, and
    // through it (kui_get_keys')
    layz_key asking[32], asked[32];
    kvg_u32 asking_n, asked_n;
    // whether a size-class spec was ever set (the pass skipped until then)
    kvg_bool size_specs;
    // atoms: interned strings (index + 1), and their hash table
    char ** atoms;
    kvg_u32 atoms_n, atoms_cap;
    kvg_u32 * atom_table;
    kvg_u32 atom_table_cap;
    kui__rule * rules;
    // kui_add_rules_once's keys added
    kvg_u64 * rule_keys;
    kvg_u32 rule_keys_n, rule_keys_cap;
    kvg_u32 rules_n, rules_cap;
    kui_decl * decls;
    kvg_u32 decls_n, decls_cap;
    // :root's variables: name atom, value text
    kvg_u32 * var_names;
    char ** var_values;
    kvg_u32 vars_n, vars_cap;
    kvg_bool restyle_all;
    layz_api * input;
    kvg_bool updating;
    kui__element * doomed;
    kvg_u32 updates;
    // elements mid-transition (at the last update), and the last area
    kvg_u32 animating;
    float area[2];
    // its animations: animz's api (kui's), its pool of 4-float tweens, and
    // the clock (seconds; ms as animz had it)
    animz_api * animz;
    animz_u32 pool;
    double clock;
    animz_u64 clock_ms;
    // the immediate API's: builds so far, the elements open (a stack), the
    // next key's index, and the element last made
    kvg_u32 builds;
    struct kui__build * stack;
    kvg_u32 stack_n, stack_cap;
    kvg_u32 next_index;
    kvg_bool has_index;
    kui__element * last;
    // the build's root, and components': their instances (a table of them
    // by id), the keys' salt (the instance made inside), its stack
    kui__element * build_root;
    struct kui__instance * instances;
    kvg_u32 instances_n, instances_cap;
    kvg_u32 * instance_table;
    kvg_u32 instance_table_cap;
    kvg_u64 salt;
    // the unkeyed elements made so far in the component instance
    kvg_u64 salt_auto;
    kvg_u64 * salts;
    kvg_u32 salts_n, salts_cap;
    // the components begun and not ended
    kui__comp * comps;
    kvg_u32 comps_n, comps_cap;
    // kui_fmt's memory: chunks, reset each build
    struct kui__chunk * chunks;
    // scratch: matched rules
    kvg_u32 * matched;
    kvg_u32 matched_cap;
    // tags and keywords' atoms
    kvg_u32 tag_box, tag_text, tag_button, tag_scroll, tag_input, tag_textarea, tag_select, tag_option, tag_picker;
    // the select whose menu is open
    kui_el open_select;
    // painters by name
    struct kui__painter { kvg_u32 name; kui_painter * painter; void * userdata; } * painters;
    kvg_u32 painters_n, painters_cap;
    kui_laid_out * laid_out;
    void * laid_out_userdata;
    layz_point pointer;
    kvg_bool pointer_known;
    // spans' tags (span, b, strong, i, em, u, s)
    kvg_u32 tag_spans[7];
    // text styles of spans' colors (koivg's: the tags their text carries)
    struct kui__text_style { kvg_color color; kvg_u32 id; } * text_styles;
    kvg_u32 text_styles_n, text_styles_cap;
    // inputs': scripz's display iterator (caret places), kui's clipboard
    // (no app's), and a focus asked for (at the next update)
    scripz_display_iter * display_iter;
    char * clipboard;
    kui_el focus_request;
    kvg_bool focus_requested;
    // the text selected (user-select: text), from its anchor (a text, a
    // codepoint in it) to its focus, in the tree's order (none: 0), the
    // mouse's press having started it, and its drag selecting
    kui_el sel_anchor_el, sel_focus_el;
    kvg_u32 sel_anchor, sel_focus;
    kvg_bool sel_pressed, selecting;
    // (where its drag is: past its scroller's edge, scrolling it)
    layz_point sel_point;
    // (texts' sel_lo and sel_hi set by the last kui_draw)
    kvg_bool sel_marked;
    // @font-face rules, and how many are loaded
    struct kui__font_face * faces;
    kvg_u32 faces_n, faces_cap, faces_loaded;
    // sprite sets by name, and their images' koivg images
    // (textures: a set of an engine's textures, its set kui's own: owned)
    struct kui__sprites { kvg_u32 name; const spritez_set * set; kvg_u32 * images; kvg_texture * textures; void * owned; kvg_bool flip; } * sprite_sets;
    kvg_u32 sprite_sets_n, sprite_sets_cap;
    // @sprites rules: their names and bodies, the sets made of them (kui's),
    // and how many are loaded
    // (a sheet's image kept by its src: a sheet loaded again, as an app
    // reloaded adds its rules again, reuses it)
    struct kui__sheet { kvg_u32 name; char * body; spritez_set * set; char * src; kvg_u32 image; kvg_bool loaded; } * sheets;
    kvg_u32 sheets_n, sheets_cap;
    // inputs' histories' ropes (made at the first edit)
    ropez_pool * ropes;
    // (an edit's paragraphs placed)
    kui__placed placed;
    kvg_u32 tag_sprite, tag_meter;
    // a pixel root's place in the area: its offset and whole-number scale,
    // and its base size (0: none)
    // where it's drawn (kui_view): its offset and scale; a pixel root's base
    // size (view_w: clipped to it), or a scale root's (view_scaled)
    float view_x, view_y, view_scale, view_w, view_h;
    kvg_bool view_scaled;
};

static int kui__strncmp(const char * a, const char * b, kvg_size n)
{
    for (; n > 0u; n--, a++, b++)
    {
        if (*a != *b) return (int)(kvg_u8)*a - (int)(kvg_u8)*b;
        if (*a == '\0') return 0;
    }
    return 0;
}

static int kui__strcmp(const char * a, const char * b)
{
    while (*a != '\0' && *a == *b) a++, b++;
    return (int)(kvg_u8)*a - (int)(kvg_u8)*b;
}

static void * kui__alloc(kui * const ui, const kvg_size bytes)
{
    return mems_allocator_alloc(&ui->allocator, 16u, bytes);
}

static void kui__free(kui * const ui, void * const p)
{
    if (p != NULL) mems_allocator_free(&ui->allocator, p);
}

// a grown array (items of size, *cap at least n)
static kvg_bool kui__grow(kui * const ui, void ** const items, kvg_u32 * const cap, const kvg_u32 n, const kvg_size size)
{
    if (n <= *cap) return kvg_true;
    kvg_u32 next = *cap > 0u ? *cap : 8u;
    while (next < n) next *= 2u;
    void * const grown = kui__alloc(ui, (kvg_size)next * size);
    if (grown == NULL) return kvg_false;
    if (*items != NULL)
    {
        KVG_MEMCPY(grown, *items, (kvg_size)*cap * size);
        kui__free(ui, *items);
    }
    *items = grown;
    *cap = next;
    return kvg_true;
}

static char * kui__strndup(kui * const ui, const char * const s, const kvg_size n)
{
    char * const d = (char *)kui__alloc(ui, n + 1u);
    if (d == NULL) return NULL;
    KVG_MEMCPY(d, s, n);
    d[n] = '\0';
    return d;
}

static kvg_u32 kui__hash(const char * const s, const kvg_size n)
{
    kvg_u32 h = 2166136261u;
    for (kvg_size i = 0; i < n; i++) h = (h ^ (kvg_u8)s[i]) * 16777619u;
    return h;
}

// a string's atom (0: none, for an empty one; make: interned if new, else 0)
static kvg_u32 kui__atom_n(kui * const ui, const char * const s, const kvg_size n, const kvg_bool make)
{
    if (n == 0u) return 0u;
    const kvg_u32 h = kui__hash(s, n);
    if (ui->atom_table_cap > 0u)
    {
        for (kvg_u32 i = h & (ui->atom_table_cap - 1u);; i = (i + 1u) & (ui->atom_table_cap - 1u))
        {
            const kvg_u32 a = ui->atom_table[i];
            if (a == 0u) break;
            const char * const t = ui->atoms[a - 1u];
            if (kui__strncmp(t, s, n) == 0 && t[n] == '\0') return a;
        }
    }
    if (!make) return 0u;
    // room: the table at most half full
    if ((ui->atoms_n + 1u) * 2u > ui->atom_table_cap)
    {
        const kvg_u32 cap = ui->atom_table_cap > 0u ? ui->atom_table_cap * 2u : 64u;
        kvg_u32 * const table = (kvg_u32 *)kui__alloc(ui, cap * sizeof(kvg_u32));
        if (table == NULL) return 0u;
        KVG_MEMSET(table, 0, cap * sizeof(kvg_u32));
        for (kvg_u32 a = 1u; a <= ui->atoms_n; a++)
        {
            const char * const t = ui->atoms[a - 1u];
            kvg_u32 i = kui__hash(t, KVG_STRLEN(t)) & (cap - 1u);
            while (table[i] != 0u) i = (i + 1u) & (cap - 1u);
            table[i] = a;
        }
        kui__free(ui, ui->atom_table);
        ui->atom_table = table;
        ui->atom_table_cap = cap;
    }
    if (!kui__grow(ui, (void **)&ui->atoms, &ui->atoms_cap, ui->atoms_n + 1u, sizeof(char *))) return 0u;
    char * const copy = kui__strndup(ui, s, n);
    if (copy == NULL) return 0u;
    ui->atoms[ui->atoms_n++] = copy;
    kvg_u32 i = h & (ui->atom_table_cap - 1u);
    while (ui->atom_table[i] != 0u) i = (i + 1u) & (ui->atom_table_cap - 1u);
    ui->atom_table[i] = ui->atoms_n;
    return ui->atoms_n;
}

static kvg_u32 kui__atom(kui * const ui, const char * const s)
{
    return s != NULL ? kui__atom_n(ui, s, KVG_STRLEN(s), kvg_true) : 0u;
}

static const char * kui__atom_string(const kui * const ui, const kvg_u32 a)
{
    return a > 0u && a <= ui->atoms_n ? ui->atoms[a - 1u] : NULL;
}

static kui__element * kui__get(const kui * const ui, const kui_el el)
{
    const kvg_u32 slot = el & KUI__SLOT_MASK;
    if (el == 0u || slot > ui->options.max_elements) return NULL;
    kui__element * const e = &ui->elements[slot - 1u];
    return e->alive && !e->doomed && e->generation == (el >> KUI__SLOT_BITS) ? e : NULL;
}

static kui_el kui__handle(const kui * const ui, const kui__element * const e)
{
    return e != NULL ? ((kvg_u32)(e - ui->elements) + 1u) | e->generation << KUI__SLOT_BITS : 0u;
}

// an element and those below it restyled at the next update
static void kui__dirty(kui__element * const e)
{
    e->dirty = kvg_true;
}

static void kui__set_state(kui__element * const e, const kvg_u32 bit, const kvg_bool on)
{
    const kvg_u32 state = on ? e->state | bit : e->state & ~bit;
    if (state == e->state) return;
    e->state = state;
    kui__dirty(e);
}

/* ---- values ---- */

static kvg_bool kui__space(const char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

static const char * kui__skip(const char * s, const char * const end)
{
    for (;;)
    {
        while (s < end && kui__space(*s)) s++;
        if (s + 1 < end && s[0] == '/' && s[1] == '*')
        {
            s += 2;
            while (s + 1 < end && !(s[0] == '*' && s[1] == '/')) s++;
            s = s + 1 < end ? s + 2 : end;
            continue;
        }
        return s;
    }
}

static kvg_bool kui__word_is(const char * const s, const kvg_size n, const char * const word)
{
    return KVG_STRLEN(word) == n && kui__strncmp(s, word, n) == 0;
}

static int kui__hex(const char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static float kui__number(const char * s, const char * const end, const char ** const after)
{
    float sign = 1.0f, v = 0.0f, scale = 0.0f;
    if (s < end && (*s == '-' || *s == '+')) sign = *s++ == '-' ? -1.0f : 1.0f;
    const char * const start = s;
    for (; s < end && ((*s >= '0' && *s <= '9') || *s == '.'); s++)
    {
        if (*s == '.')
        {
            if (scale > 0.0f) break;
            scale = 1.0f;
            continue;
        }
        v = v * 10.0f + (float)(*s - '0');
        if (scale > 0.0f) scale *= 10.0f;
    }
    *after = s == start ? NULL : s;
    return sign * (scale > 0.0f ? v / scale : v);
}

// (colors are written sRGB, as in CSS; koivg's in kui_options.colors's space)
static kvg_color kui__srgb(const kui * const ui, const float r, const float g, const float b, const float a)
{
    if (ui->options.colors == kui_colors_srgb) return (kvg_color){ .c = { r, g, b, a } };
    return kvg_color_srgba(r, g, b, a);
}

// sRGB's encoding, a channel's, both ways (past [0, 1] mirrored and extended)
static float kui__decode(const float v)
{
    const float m = v < 0.0f ? -v : v, l = m <= 0.04045f ? m / 12.92f : KVG_POWF((m + 0.055f) / 1.055f, 2.4f);
    return v < 0.0f ? -l : l;
}

static float kui__encode(const float v)
{
    const float m = v < 0.0f ? -v : v, e = m <= 0.0031308f ? m * 12.92f : 1.055f * KVG_POWF(m, 1.0f / 2.4f) - 0.055f;
    return v < 0.0f ? -e : e;
}

// color(space r g b [/ a]): srgb, srgb-linear, display-p3, display-p3-linear
// (numbers or percents; P3's as sRGB's primaries, past [0, 1] where it's
// past sRGB's gamut: HDR targets show it)
static kvg_bool kui__color_fn(const kui * const ui, const char * s, const kvg_size n, kvg_color * const out)
{
    const char * p = s + 6;
    const char * const end = s + n;
    while (p < end && kui__space(*p)) p++;
    static const char * const spaces[] = { "srgb-linear", "srgb", "display-p3-linear", "display-p3" };
    static const kvg_size lens[] = { 11, 4, 17, 10 };
    int space = -1;
    for (int i = 0; i < 4 && space < 0; i++)
    {
        const kvg_size k = lens[i];
        if ((kvg_size)(end - p) > k && kui__strncmp(p, spaces[i], k) == 0 && (kui__space(p[k]) || p[k] == ')')) space = i, p += k;
    }
    if (space < 0) return kvg_false;
    float c[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    for (int i = 0; i < 4; i++)
    {
        while (p < end && kui__space(*p)) p++;
        if (i == 3)
        {
            if (p >= end || *p != '/') break;
            p++;
            while (p < end && kui__space(*p)) p++;
        }
        const char * after;
        c[i] = kui__number(p, end, &after);
        if (after == NULL) return kvg_false;
        p = after;
        if (p < end && *p == '%') c[i] /= 100.0f, p++;
    }
    while (p < end && kui__space(*p)) p++;
    if (p >= end || *p != ')') return kvg_false;
    // (linear light, then P3's primaries as sRGB's)
    if (space == 1 || space == 3) for (int i = 0; i < 3; i++) c[i] = kui__decode(c[i]);
    if (space >= 2)
    {
        const float r = c[0], g = c[1], b = c[2];
        c[0] = 1.2249401763f * r - 0.2249401763f * g;
        c[1] = -0.0420569547f * r + 1.0420569547f * g;
        c[2] = -0.0196375546f * r - 0.0786360456f * g + 1.0982736001f * b;
    }
    if (ui->options.colors == kui_colors_srgb) *out = (kvg_color){ .c = { kui__encode(c[0]), kui__encode(c[1]), kui__encode(c[2]), c[3] } };
    else *out = kvg_color_rgba(c[0], c[1], c[2], c[3]);
    return kvg_true;
}

// a color: #rgb, #rrggbb, #rrggbbaa, rgb(), rgba(), color(), or a name
static kvg_bool kui__color(const kui * const ui, const char * s, const kvg_size n, kvg_color * const out)
{
    if (n > 6u && kui__strncmp(s, "color(", 6) == 0) return kui__color_fn(ui, s, n, out);
    if (n > 1u && s[0] == '#')
    {
        int d[8];
        for (kvg_size i = 1; i < n; i++)
        {
            d[i - 1] = kui__hex(s[i]);
            if (d[i - 1] < 0 || i > 8) return kvg_false;
        }
        if (n == 4u || n == 5u)
        {
            *out = kui__srgb(ui, (float)d[0] / 15.0f, (float)d[1] / 15.0f, (float)d[2] / 15.0f, n == 5u ? (float)d[3] / 15.0f : 1.0f);
            return kvg_true;
        }
        if (n == 7u || n == 9u)
        {
            *out = kui__srgb(ui, (float)(d[0] * 16 + d[1]) / 255.0f, (float)(d[2] * 16 + d[3]) / 255.0f, (float)(d[4] * 16 + d[5]) / 255.0f,
                n == 9u ? (float)(d[6] * 16 + d[7]) / 255.0f : 1.0f);
            return kvg_true;
        }
        return kvg_false;
    }
    if (n > 5u && (kui__strncmp(s, "rgb(", 4) == 0 || kui__strncmp(s, "rgba(", 5) == 0))
    {
        const char * p = s + (s[3] == 'a' ? 5 : 4);
        const char * const end = s + n;
        float c[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
        for (int i = 0; i < 4; i++)
        {
            while (p < end && (kui__space(*p) || *p == ',')) p++;
            if (p >= end || *p == ')') break;
            const char * after;
            c[i] = kui__number(p, end, &after);
            if (after == NULL) return kvg_false;
            p = after;
        }
        *out = kui__srgb(ui, c[0] / 255.0f, c[1] / 255.0f, c[2] / 255.0f, c[3]);
        return kvg_true;
    }
    static const struct { const char * name; float r, g, b, a; } names[] = {
        { "transparent", 0, 0, 0, 0 }, { "black", 0, 0, 0, 1 }, { "white", 1, 1, 1, 1 }, { "red", 1, 0, 0, 1 },
        { "green", 0, 0.5f, 0, 1 }, { "blue", 0, 0, 1, 1 }, { "gray", 0.5f, 0.5f, 0.5f, 1 }, { "grey", 0.5f, 0.5f, 0.5f, 1 },
    };
    for (kvg_size i = 0; i < sizeof(names) / sizeof(names[0]); i++)
    {
        if (kui__word_is(s, n, names[i].name))
        {
            *out = kui__srgb(ui, names[i].r, names[i].g, names[i].b, names[i].a);
            return kvg_true;
        }
    }
    return kvg_false;
}

static kvg_bool kui__keyword(const char * const s, const kvg_size n, kui_keyword * const out)
{
    static const char * const words[] = {
        "auto", "grow", "row", "column", "flex-start", "center", "flex-end", "visible", "hidden", "scroll",
        "flex", "none", "static", "absolute", "left", "right", "fixed",
        "normal", "italic", "underline", "line-through",
        "space-between", "space-around", "space-evenly",
        "wrap", "nowrap", "grid", "stretch", "dense", "baseline",
        "text",
        "default", "pointer", "move", "grab", "grabbing", "not-allowed",
        "crosshair", "ew-resize", "ns-resize", "nwse-resize", "nesw-resize",
        "pixelated", "crisp-edges", "smooth",
        "repeat", "no-repeat", "-kui-anchor",
        "pixel",
    };
    // (CSS's start and end: flex-start's and flex-end's; anchor -kui-anchor's)
    if (kui__word_is(s, n, "start")) { *out = kui_keyword_start; return kvg_true; }
    if (kui__word_is(s, n, "anchor")) { *out = kui_keyword_kui_anchor; return kvg_true; }
    if (kui__word_is(s, n, "end")) { *out = kui_keyword_end; return kvg_true; }
    for (kui_keyword k = 0; k < sizeof(words) / sizeof(words[0]); k++)
    {
        if (kui__word_is(s, n, words[k]))
        {
            *out = k;
            return kvg_true;
        }
    }
    if (kui__word_is(s, n, "start")) { *out = kui_keyword_start; return kvg_true; }
    if (kui__word_is(s, n, "end")) { *out = kui_keyword_end; return kvg_true; }
    return kvg_false;
}

static kvg_bool kui__token(const char ** s, const char * end, const char ** start, kvg_size * n);

// one value (a token of s): a var, length, number, color, keyword or string
static kvg_bool kui__value(kui * const ui, const char * s, kvg_size n, kui_value * const out)
{
    while (n > 0u && kui__space(*s)) s++, n--;
    while (n > 0u && kui__space(s[n - 1u])) n--;
    *out = (kui_value){0};
    if (n == 0u) return kvg_false;
    if (n > 6u && kui__strncmp(s, "var(--", 6) == 0 && s[n - 1u] == ')')
    {
        out->unit = kui_unit_var;
        out->string = kui__atom_string(ui, kui__atom_n(ui, s + 6, n - 7u, kvg_true));
        return out->string != NULL;
    }
    if (kui__color(ui, s, n, &out->color))
    {
        out->unit = kui_unit_color;
        return kvg_true;
    }
    if (n > 6u && kui__strncmp(s, "calc(", 5) == 0 && s[n - 1u] == ')')
    {
        // a percent and pixels added (or taken away): calc(100% + 8px)
        const char * p = s + 5, * const end = s + n - 1u, * t;
        kvg_size tn;
        float sign = 1.0f;
        kvg_bool any = kvg_false;
        out->unit = kui_unit_px;
        while (kui__token(&p, end, &t, &tn))
        {
            if (tn == 1u && (t[0] == '+' || t[0] == '-'))
            {
                sign = t[0] == '-' ? -1.0f : 1.0f;
                continue;
            }
            kui_value term;
            if (!kui__value(ui, t, tn, &term)) return kvg_false;
            if (term.unit == kui_unit_percent)
            {
                if (out->unit == kui_unit_px) out->offset = out->number, out->number = 0.0f;
                out->unit = kui_unit_percent;
                out->number += sign * term.number;
            }
            else if (term.unit == kui_unit_px || term.unit == kui_unit_number)
            {
                if (out->unit == kui_unit_percent) out->offset += sign * term.number;
                else out->number += sign * term.number;
            }
            else return kvg_false;
            sign = 1.0f;
            any = kvg_true;
        }
        return any;
    }
    // (a number: a digit or a point first, after its sign; -kui-anchor a
    // keyword)
    const char d = n > 1u && (s[0] == '-' || s[0] == '+') ? s[1] : s[0];
    if ((d >= '0' && d <= '9') || d == '.')
    {
        const char * after;
        out->number = kui__number(s, s + n, &after);
        if (after == NULL) return kvg_false;
        const kvg_size rest = (kvg_size)(s + n - after);
        if (rest == 0u) out->unit = kui_unit_number;
        else if (kui__word_is(after, rest, "px")) out->unit = kui_unit_px;
        else if (kui__word_is(after, rest, "%")) out->unit = kui_unit_percent, out->number /= 100.0f;
        else return kvg_false;
        return kvg_true;
    }
    if (kui__keyword(s, n, &out->keyword))
    {
        out->unit = kui_unit_keyword;
        return kvg_true;
    }
    if (s[0] == '"' || s[0] == '\'')
    {
        if (n < 2u || s[n - 1u] != s[0]) return kvg_false;
        s++, n -= 2u;
    }
    out->unit = kui_unit_string;
    out->string = kui__atom_string(ui, kui__atom_n(ui, s, n, kvg_true));
    return out->string != NULL;
}

// the next space-separated token of [s, end) (a function's parentheses kept)
static kvg_bool kui__token(const char ** const s, const char * const end, const char ** const start, kvg_size * const n)
{
    const char * p = *s;
    while (p < end && kui__space(*p)) p++;
    if (p >= end) return kvg_false;
    *start = p;
    int depth = 0;
    for (; p < end && (depth > 0 || !kui__space(*p)); p++)
    {
        if (*p == '(') depth++;
        if (*p == ')') depth--;
    }
    *n = (kvg_size)(p - *start);
    *s = p;
    return kvg_true;
}

static const struct { const char * name; kui_prop prop; } kui__props[] = {
    { "width", kui_prop_width }, { "height", kui_prop_height }, { "min-width", kui_prop_min_width },
    { "max-width", kui_prop_max_width }, { "min-height", kui_prop_min_height }, { "max-height", kui_prop_max_height },
    { "padding-top", kui_prop_padding_top }, { "padding-right", kui_prop_padding_right },
    { "padding-bottom", kui_prop_padding_bottom }, { "padding-left", kui_prop_padding_left }, { "gap", kui_prop_gap },
    { "flex-direction", kui_prop_flex_direction }, { "justify-content", kui_prop_justify_content },
    { "align-items", kui_prop_align_items }, { "overflow-x", kui_prop_overflow_x }, { "overflow-y", kui_prop_overflow_y },
    { "display", kui_prop_display }, { "position", kui_prop_position }, { "top", kui_prop_top }, { "right", kui_prop_right },
    { "bottom", kui_prop_bottom }, { "left", kui_prop_left }, { "z-index", kui_prop_z_index },
    { "aspect-ratio", kui_prop_aspect_ratio }, { "background", kui_prop_background }, { "background-color", kui_prop_background },
    { "color", kui_prop_color }, { "border-width", kui_prop_border_width }, { "border-color", kui_prop_border_color },
    { "border-top-left-radius", kui_prop_radius_top_left }, { "border-top-right-radius", kui_prop_radius_top_right },
    { "border-bottom-right-radius", kui_prop_radius_bottom_right }, { "border-bottom-left-radius", kui_prop_radius_bottom_left }, { "opacity", kui_prop_opacity }, { "font-size", kui_prop_font_size },
    { "font-family", kui_prop_font_family }, { "font-weight", kui_prop_font_weight }, { "text-align", kui_prop_text_align },
    { "scrollbar-color", kui_prop_scrollbar_color }, { "caret-color", kui_prop_caret_color },
    { "selection-color", kui_prop_selection_color }, { "placeholder-color", kui_prop_placeholder_color },
    { "user-select", kui_prop_user_select }, { "cursor", kui_prop_cursor }, { "pointer-events", kui_prop_pointer_events },
    // pixel art: text on its pixel grid (and images sampled nearest), and
    // an outline pixel font's grid where it isn't found (font units)
    { "image-rendering", kui_prop_image_rendering }, { "-kui-pixel-unit", kui_prop_pixel_unit }, { "-kui-tint", kui_prop_tint },
    // the root's: its boxes snapped to device pixels
    { "-kui-snap", kui_prop_snap },
    { "perspective", kui_prop_perspective }, { "backface-visibility", kui_prop_backface_visibility },
    { "background-repeat", kui_prop_background_repeat },
    { "font-style", kui_prop_font_style }, { "text-decoration", kui_prop_text_decoration },
    { "-webkit-text-stroke-width", kui_prop_text_stroke_width }, { "-webkit-text-stroke-color", kui_prop_text_stroke_color },
    { "flex-grow", kui_prop_flex_grow }, { "flex-shrink", kui_prop_flex_shrink }, { "align-self", kui_prop_align_self },
    { "flex-wrap", kui_prop_flex_wrap }, { "align-content", kui_prop_align_content },
    { "row-gap", kui_prop_row_gap }, { "column-gap", kui_prop_column_gap }, { "justify-items", kui_prop_justify_items },
    { "order", kui_prop_order }, { "flex-basis", kui_prop_flex_basis }, { "justify-self", kui_prop_justify_self },
    // (parsed as a shorthand's are; here for var())
    { "transition", kui_prop_transition },
};

// a declaration's (name: value) longhands appended (shorthands expanded);
// unknown names and bad values skipped
// kui's own properties (and @font-face's descriptors), written with their
// -kui- prefix or without it: name without it made the prefixed one's
static const char * const kui__own_names[] = {
    "-kui-anchor-min", "-kui-anchor-max", "-kui-pivot", "-kui-offset-min", "-kui-offset-max", "-kui-pixel-root", "-kui-pixel-unit",
    "-kui-scale-root", "-kui-tint", "-kui-fill", "-kui-snap",
    "-kui-glyph-grid", "-kui-glyph-origin", "-kui-glyph-baseline", "-kui-glyph-columns", "-kui-glyph-codes", "-kui-glyph-spacing",
};

static void kui__own_name(const char ** const name, kvg_size * const name_n)
{
    for (kvg_size i = 0; i < sizeof(kui__own_names) / sizeof(kui__own_names[0]); i++)
    {
        if (!kui__word_is(*name, *name_n, kui__own_names[i] + 5)) continue;
        *name = kui__own_names[i];
        *name_n = KVG_STRLEN(kui__own_names[i]);
        return;
    }
}

// (background-image's gradients: see GRADIENT BACKGROUNDS)
typedef enum kui__gradient_kind_enum
{
    kui__gradient_none = 0,
    kui__gradient_linear,
    kui__gradient_radial,
    kui__gradient_freeform,
} kui__gradient_kind;

// a background-image's gradient function (repeating: its repeating- form)
static kui__gradient_kind kui__gradient_of(const char * s, const char * const end, kvg_bool * const repeating, const char ** const args)
{
    while (s < end && kui__space(*s)) s++;
    const kvg_bool rep = (kvg_size)(end - s) > 10u && kui__strncmp(s, "repeating-", 10) == 0;
    if (rep) s += 10;
    if (repeating != NULL) *repeating = rep;
    static const struct { const char * name; kui__gradient_kind kind; } fns[] = {
        { "linear-gradient(", kui__gradient_linear }, { "radial-gradient(", kui__gradient_radial }, { "freeform-gradient(", kui__gradient_freeform },
    };
    for (kvg_size i = 0; i < sizeof(fns) / sizeof(fns[0]); i++)
    {
        const kvg_size n = KVG_STRLEN(fns[i].name);
        if ((kvg_size)(end - s) < n || kui__strncmp(s, fns[i].name, n) != 0) continue;
        if (rep && fns[i].kind == kui__gradient_freeform) return kui__gradient_none;
        if (args != NULL) *args = s + n;
        return fns[i].kind;
    }
    return kui__gradient_none;
}

static kvg_bool kui__parse_decl(kui * const ui, const char * name, kvg_size name_n, const char * value, const kvg_size value_n,
    kui_decl ** const decls, kvg_u32 * const n, kvg_u32 * const cap)
{
    while (name_n > 0u && kui__space(name[name_n - 1u])) name_n--;
    kui__own_name(&name, &name_n);
    kui_decl add[4];
    kvg_u32 add_n = 0;
    const char * const end = value + value_n;
    if (name_n > 2u && name[0] == '-' && name[1] == '-')
    {
        // a variable (on :root): kept by its caller
        return kvg_true;
    }
    const kvg_bool radius = kui__word_is(name, name_n, "border-radius");
    if (radius || kui__word_is(name, name_n, "padding"))
    {
        kui_value v[4];
        kvg_u32 vn = 0;
        const char * p = value, * t;
        kvg_size tn;
        while (vn < 4u && kui__token(&p, end, &t, &tn)) if (kui__value(ui, t, tn, &v[vn])) vn++;
        if (vn == 0u) return kvg_true;
        const kui_value top = v[0], right = vn > 1u ? v[1] : v[0], bottom = vn > 2u ? v[2] : v[0], left = vn > 3u ? v[3] : right;
        // (corners as sides: top left, top right, bottom right, bottom left)
        add[0] = (kui_decl){ radius ? kui_prop_radius_top_left : kui_prop_padding_top, top };
        add[1] = (kui_decl){ radius ? kui_prop_radius_top_right : kui_prop_padding_right, right };
        add[2] = (kui_decl){ radius ? kui_prop_radius_bottom_right : kui_prop_padding_bottom, bottom };
        add[3] = (kui_decl){ radius ? kui_prop_radius_bottom_left : kui_prop_padding_left, left };
        add_n = 4;
    }
    else if (kui__word_is(name, name_n, "background") && kui__gradient_of(value, end, NULL, NULL) != kui__gradient_none)
    {
        // (a gradient: the image, the color none, as CSS's shorthand sets)
        const char * v = value;
        kvg_size vn = value_n;
        while (vn > 0u && kui__space(*v)) v++, vn--;
        while (vn > 0u && kui__space(v[vn - 1u])) vn--;
        add[add_n++] = (kui_decl){ kui_prop_background, (kui_value){ .unit = kui_unit_color, .color = { { 0.0f, 0.0f, 0.0f, 0.0f } } } };
        add[add_n++] = (kui_decl){ kui_prop_background_image, KUI_STRING(kui__atom_string(ui, kui__atom_n(ui, v, vn, kvg_true))) };
    }
    else if (kui__word_is(name, name_n, "transition"))
    {
        // kept as text (parsed as it's applied)
        const char * v = value;
        kvg_size vn = value_n;
        while (vn > 0u && kui__space(*v)) v++, vn--;
        while (vn > 0u && kui__space(v[vn - 1u])) vn--;
        kui_value var;
        if (vn > 6u && kui__strncmp(v, "var(--", 6) == 0 && kui__value(ui, v, vn, &var)) add[add_n++] = (kui_decl){ kui_prop_transition, var };
        else if (vn > 0u) add[add_n++] = (kui_decl){ kui_prop_transition, KUI_STRING(kui__atom_string(ui, kui__atom_n(ui, v, vn, kvg_true))) };
    }
    else if (kui__word_is(name, name_n, "translate"))
    {
        kui_value v[2];
        kvg_u32 vn = 0;
        const char * p = value, * t;
        kvg_size tn;
        while (vn < 2u && kui__token(&p, end, &t, &tn)) if (kui__value(ui, t, tn, &v[vn])) vn++;
        if (vn == 0u) return kvg_true;
        add[0] = (kui_decl){ kui_prop_translate_x, v[0] };
        add[1] = (kui_decl){ kui_prop_translate_y, vn > 1u ? v[1] : KUI_PX(0) };
        add_n = 2;
    }
    else if (kui__word_is(name, name_n, "gap"))
    {
        // gap: <both> | <row> <column>
        kui_value v[2];
        kvg_u32 vn = 0;
        const char * p = value, * t;
        kvg_size tn;
        while (vn < 2u && kui__token(&p, end, &t, &tn)) if (kui__value(ui, t, tn, &v[vn])) vn++;
        if (vn == 0u) return kvg_true;
        if (vn == 1u) add[add_n++] = (kui_decl){ kui_prop_gap, v[0] };
        else
        {
            add[add_n++] = (kui_decl){ kui_prop_row_gap, v[0] };
            add[add_n++] = (kui_decl){ kui_prop_column_gap, v[1] };
        }
    }
    else if (kui__word_is(name, name_n, "flex"))
    {
        // flex: none | auto | <grow> [<shrink>] [<basis>] | <basis> (as
        // CSS's: a grow alone has a basis of 0)
        kui_value v[3];
        kvg_u32 vn = 0;
        const char * p = value, * t;
        kvg_size tn;
        while (vn < 3u && kui__token(&p, end, &t, &tn)) if (kui__value(ui, t, tn, &v[vn])) vn++;
        if (vn == 0u) return kvg_true;
        const kui_value zero = { .unit = kui_unit_px, .number = 0.0f };
        const kui_value autos = { .unit = kui_unit_keyword, .keyword = kui_keyword_auto };
        if (v[0].unit == kui_unit_keyword && (v[0].keyword == kui_keyword_none || v[0].keyword == kui_keyword_auto))
        {
            const float g = v[0].keyword == kui_keyword_auto ? 1.0f : 0.0f;
            add[0] = (kui_decl){ kui_prop_flex_grow, KUI_NUMBER(g) };
            add[1] = (kui_decl){ kui_prop_flex_shrink, KUI_NUMBER(g) };
            add[2] = (kui_decl){ kui_prop_flex_basis, autos };
            add_n = 3;
        }
        else if (v[0].unit == kui_unit_number)
        {
            add[add_n++] = (kui_decl){ kui_prop_flex_grow, v[0] };
            kvg_u32 i = 1;
            if (vn > 1u && v[1].unit == kui_unit_number) add[add_n++] = (kui_decl){ kui_prop_flex_shrink, v[i++] };
            add[add_n++] = (kui_decl){ kui_prop_flex_basis, vn > i ? v[i] : zero };
        }
        else add[add_n++] = (kui_decl){ kui_prop_flex_basis, v[0] };
    }
    else if (kui__word_is(name, name_n, "overflow"))
    {
        kui_value v[2];
        kvg_u32 vn = 0;
        const char * p = value, * t;
        kvg_size tn;
        while (vn < 2u && kui__token(&p, end, &t, &tn)) if (kui__value(ui, t, tn, &v[vn])) vn++;
        if (vn == 0u) return kvg_true;
        add[0] = (kui_decl){ kui_prop_overflow_x, v[0] };
        add[1] = (kui_decl){ kui_prop_overflow_y, vn > 1u ? v[1] : v[0] };
        add_n = 2;
    }
    else if (kui__word_is(name, name_n, "border"))
    {
        const char * p = value, * t;
        kvg_size tn;
        while (kui__token(&p, end, &t, &tn) && add_n < 2u)
        {
            kui_value v;
            if (!kui__value(ui, t, tn, &v)) continue;
            if (v.unit == kui_unit_px || v.unit == kui_unit_number) add[add_n++] = (kui_decl){ kui_prop_border_width, v };
            else if (v.unit == kui_unit_color || v.unit == kui_unit_var) add[add_n++] = (kui_decl){ kui_prop_border_color, v };
        }
    }
    else if (kui__word_is(name, name_n, "grid-template-columns") || kui__word_is(name, name_n, "grid-template-rows") ||
        kui__word_is(name, name_n, "grid-auto-rows") || kui__word_is(name, name_n, "grid-column") || kui__word_is(name, name_n, "grid-row") ||
        kui__word_is(name, name_n, "grid-auto-flow") || kui__word_is(name, name_n, "grid-auto-columns") ||
        kui__word_is(name, name_n, "grid-template-areas") || kui__word_is(name, name_n, "grid-area"))
    {
        // (as written: read as the element's styled)
        const kui_prop prop = kui__word_is(name, name_n, "grid-template-columns") ? kui_prop_grid_template_columns :
            kui__word_is(name, name_n, "grid-template-rows") ? kui_prop_grid_template_rows :
            kui__word_is(name, name_n, "grid-auto-rows") ? kui_prop_grid_auto_rows :
            kui__word_is(name, name_n, "grid-column") ? kui_prop_grid_column :
            kui__word_is(name, name_n, "grid-auto-flow") ? kui_prop_grid_auto_flow :
            kui__word_is(name, name_n, "grid-auto-columns") ? kui_prop_grid_auto_columns :
            kui__word_is(name, name_n, "grid-template-areas") ? kui_prop_grid_template_areas :
            kui__word_is(name, name_n, "grid-area") ? kui_prop_grid_area : kui_prop_grid_row;
        const char * v = value;
        kvg_size vn = value_n;
        while (vn > 0u && kui__space(*v)) v++, vn--;
        while (vn > 0u && kui__space(v[vn - 1u])) vn--;
        kui_value var;
        if (vn > 6u && kui__strncmp(v, "var(--", 6) == 0 && kui__value(ui, v, vn, &var)) add[add_n++] = (kui_decl){ prop, var };
        else if (vn > 0u) add[add_n++] = (kui_decl){ prop, KUI_STRING(kui__atom_string(ui, kui__atom_n(ui, v, vn, kvg_true))) };
    }
    else if (kui__word_is(name, name_n, "transform") || kui__word_is(name, name_n, "transform-origin") ||
        kui__word_is(name, name_n, "perspective-origin"))
    {
        // (functions, or a place: read as it's laid out)
        const kui_prop prop = kui__word_is(name, name_n, "transform") ? kui_prop_transform :
            kui__word_is(name, name_n, "transform-origin") ? kui_prop_transform_origin : kui_prop_perspective_origin;
        const char * v = value;
        kvg_size vn = value_n;
        while (vn > 0u && kui__space(*v)) v++, vn--;
        while (vn > 0u && kui__space(v[vn - 1u])) vn--;
        if (kui__word_is(v, vn, "none")) add[add_n++] = (kui_decl){ prop, (kui_value){ .unit = kui_unit_keyword, .keyword = kui_keyword_none } };
        else if (vn > 0u) add[add_n++] = (kui_decl){ prop, KUI_STRING(kui__atom_string(ui, kui__atom_n(ui, v, vn, kvg_true))) };
    }
    else if (kui__word_is(name, name_n, "-kui-anchor-min") || kui__word_is(name, name_n, "-kui-anchor-max") ||
        kui__word_is(name, name_n, "-kui-pivot") || kui__word_is(name, name_n, "-kui-offset-min") ||
        kui__word_is(name, name_n, "-kui-offset-max"))
    {
        // (a child's rect in an anchor parent: one or two values, read as
        // it's laid out)
        const kui_prop prop = kui__word_is(name, name_n, "-kui-anchor-min") ? kui_prop_anchor_min :
            kui__word_is(name, name_n, "-kui-anchor-max") ? kui_prop_anchor_max : kui__word_is(name, name_n, "-kui-pivot") ? kui_prop_pivot :
            kui__word_is(name, name_n, "-kui-offset-min") ? kui_prop_offset_min : kui_prop_offset_max;
        const char * v = value;
        kvg_size vn = value_n;
        while (vn > 0u && kui__space(*v)) v++, vn--;
        while (vn > 0u && kui__space(v[vn - 1u])) vn--;
        if (vn > 0u) add[add_n++] = (kui_decl){ prop, KUI_STRING(kui__atom_string(ui, kui__atom_n(ui, v, vn, kvg_true))) };
    }
    else if (kui__word_is(name, name_n, "background-image") || kui__word_is(name, name_n, "border-image") ||
        kui__word_is(name, name_n, "-kui-pixel-root") || kui__word_is(name, name_n, "-kui-scale-root") ||
        kui__word_is(name, name_n, "background-size") || kui__word_is(name, name_n, "-kui-fill"))
    {
        // (sprite(set, name) and its keywords, a base or a design size, a
        // background's size, a fill: read as it's styled or drawn)
        const kui_prop prop = kui__word_is(name, name_n, "background-image") ? kui_prop_background_image :
            kui__word_is(name, name_n, "-kui-pixel-root") ? kui_prop_pixel_root : kui__word_is(name, name_n, "-kui-scale-root") ? kui_prop_scale_root :
            kui__word_is(name, name_n, "background-size") ? kui_prop_background_size : kui__word_is(name, name_n, "-kui-fill") ? kui_prop_fill :
            kui_prop_border_image;
        const char * v = value;
        kvg_size vn = value_n;
        while (vn > 0u && kui__space(*v)) v++, vn--;
        while (vn > 0u && kui__space(v[vn - 1u])) vn--;
        if (kui__word_is(v, vn, "none")) add[add_n++] = (kui_decl){ prop, (kui_value){ .unit = kui_unit_keyword, .keyword = kui_keyword_none } };
        else if (vn > 0u) add[add_n++] = (kui_decl){ prop, KUI_STRING(kui__atom_string(ui, kui__atom_n(ui, v, vn, kvg_true))) };
    }
    else if (kui__word_is(name, name_n, "filter") || kui__word_is(name, name_n, "mix-blend-mode"))
    {
        // (filter's functions and the blend mode's name read as it's
        // styled and drawn)
        const kui_prop prop = kui__word_is(name, name_n, "filter") ? kui_prop_filter : kui_prop_mix_blend_mode;
        const char * v = value;
        kvg_size vn = value_n;
        while (vn > 0u && kui__space(*v)) v++, vn--;
        while (vn > 0u && kui__space(v[vn - 1u])) vn--;
        kui_value var;
        if (kui__word_is(v, vn, "none") || kui__word_is(v, vn, "normal")) add[add_n++] = (kui_decl){ prop, (kui_value){ .unit = kui_unit_keyword, .keyword = kui_keyword_none } };
        else if (vn > 6u && kui__strncmp(v, "var(--", 6) == 0 && kui__value(ui, v, vn, &var)) add[add_n++] = (kui_decl){ prop, var };
        else if (vn > 0u) add[add_n++] = (kui_decl){ prop, KUI_STRING(kui__atom_string(ui, kui__atom_n(ui, v, vn, kvg_true))) };
    }
    else if (kui__word_is(name, name_n, "-webkit-text-stroke"))
    {
        // <px> [<color>]
        kui_value v[2];
        kvg_u32 vn = 0;
        const char * p = value, * t;
        kvg_size tn;
        while (vn < 2u && kui__token(&p, end, &t, &tn)) if (kui__value(ui, t, tn, &v[vn])) vn++;
        for (kvg_u32 i = 0; i < vn; i++)
        {
            if (v[i].unit == kui_unit_color) add[add_n++] = (kui_decl){ kui_prop_text_stroke_color, v[i] };
            else if (v[i].unit == kui_unit_px || v[i].unit == kui_unit_number) add[add_n++] = (kui_decl){ kui_prop_text_stroke_width, v[i] };
        }
    }
    else if (kui__word_is(name, name_n, "backdrop-filter"))
    {
        // (its functions read as it's drawn)
        const char * v = value;
        kvg_size vn = value_n;
        while (vn > 0u && kui__space(*v)) v++, vn--;
        while (vn > 0u && kui__space(v[vn - 1u])) vn--;
        kui_value var;
        if (kui__word_is(v, vn, "none")) add[add_n++] = (kui_decl){ kui_prop_backdrop_filter, (kui_value){ .unit = kui_unit_keyword, .keyword = kui_keyword_none } };
        else if (vn > 6u && kui__strncmp(v, "var(--", 6) == 0 && kui__value(ui, v, vn, &var)) add[add_n++] = (kui_decl){ kui_prop_backdrop_filter, var };
        else if (vn > 0u) add[add_n++] = (kui_decl){ kui_prop_backdrop_filter, KUI_STRING(kui__atom_string(ui, kui__atom_n(ui, v, vn, kvg_true))) };
    }
    else if (kui__word_is(name, name_n, "box-shadow"))
    {
        kui_value v[4];
        kvg_u32 vn = 0;
        const char * p = value, * t;
        kvg_size tn;
        while (vn < 4u && kui__token(&p, end, &t, &tn)) if (kui__value(ui, t, tn, &v[vn])) vn++;
        if (vn == 1u && v[0].unit == kui_unit_keyword && v[0].keyword == kui_keyword_none)
        {
            add[0] = (kui_decl){ kui_prop_shadow_color, KUI_RGBA(0, 0, 0, 0) };
            add_n = 1;
        }
        else if (vn == 4u)
        {
            add[0] = (kui_decl){ kui_prop_shadow_x, v[0] };
            add[1] = (kui_decl){ kui_prop_shadow_y, v[1] };
            add[2] = (kui_decl){ kui_prop_shadow_blur, v[2] };
            add[3] = (kui_decl){ kui_prop_shadow_color, v[3] };
            add_n = 4;
        }
    }
    else
    {
        for (kvg_size i = 0; i < sizeof(kui__props) / sizeof(kui__props[0]); i++)
        {
            if (!kui__word_is(name, name_n, kui__props[i].name)) continue;
            kui_value v;
            // (a font family may have spaces; ratios a slash)
            if (kui__props[i].prop == kui_prop_aspect_ratio)
            {
                const char * after;
                const char * p = value;
                while (p < end && kui__space(*p)) p++;
                const float w = kui__number(p, end, &after);
                if (after == NULL) break;
                float h = 1.0f;
                p = after;
                while (p < end && kui__space(*p)) p++;
                if (p < end && *p == '/')
                {
                    p++;
                    while (p < end && kui__space(*p)) p++;
                    h = kui__number(p, end, &after);
                    if (after == NULL || !(h > 0.0f)) break;
                }
                add[add_n++] = (kui_decl){ kui_prop_aspect_ratio, KUI_NUMBER(w / h) };
                break;
            }
            if (kui__value(ui, value, value_n, &v)) add[add_n++] = (kui_decl){ kui__props[i].prop, v };
            break;
        }
    }
    if (add_n == 0u) return kvg_true;
    if (!kui__grow(ui, (void **)decls, cap, *n + add_n, sizeof(kui_decl))) return kvg_false;
    for (kvg_u32 i = 0; i < add_n; i++) (*decls)[(*n)++] = add[i];
    return kvg_true;
}

// declarations "a: b; c: d" appended; :root's variables (vars) kept
static kvg_bool kui__parse_decls(kui * const ui, const char * s, const char * const end, kui_decl ** const decls, kvg_u32 * const n,
    kvg_u32 * const cap, const kvg_bool vars)
{
    while (s < end)
    {
        s = kui__skip(s, end);
        const char * const name = s;
        while (s < end && *s != ':' && *s != ';') s++;
        if (s >= end || *s == ';')
        {
            if (s < end) s++;
            continue;
        }
        const kvg_size name_n = (kvg_size)(s - name);
        s++;
        const char * const value = s;
        int depth = 0;
        while (s < end && (depth > 0 || *s != ';'))
        {
            if (*s == '(') depth++;
            if (*s == ')') depth--;
            s++;
        }
        const kvg_size value_n = (kvg_size)(s - value);
        if (s < end) s++;
        if (vars && name_n > 2u && name[0] == '-' && name[1] == '-')
        {
            kvg_size nn = name_n;
            while (nn > 0u && kui__space(name[nn - 1u])) nn--;
            const kvg_u32 a = kui__atom_n(ui, name + 2, nn - 2u, kvg_true);
            const char * v = value;
            kvg_size vn = value_n;
            while (vn > 0u && kui__space(*v)) v++, vn--;
            while (vn > 0u && kui__space(v[vn - 1u])) vn--;
            kvg_u32 i = 0;
            while (i < ui->vars_n && ui->var_names[i] != a) i++;
            kvg_u32 cap_names = ui->vars_cap, cap_values = ui->vars_cap;
            if (i == ui->vars_n)
            {
                if (!kui__grow(ui, (void **)&ui->var_names, &cap_names, ui->vars_n + 1u, sizeof(kvg_u32))) return kvg_false;
                if (!kui__grow(ui, (void **)&ui->var_values, &cap_values, ui->vars_n + 1u, sizeof(char *))) return kvg_false;
                ui->vars_cap = cap_names;
                ui->var_names[ui->vars_n] = a;
                ui->var_values[ui->vars_n++] = NULL;
            }
            kui__free(ui, ui->var_values[i]);
            ui->var_values[i] = kui__strndup(ui, v, vn);
            continue;
        }
        if (!kui__parse_decl(ui, name, name_n, value, value_n, decls, n, cap)) return kvg_false;
    }
    return kvg_true;
}

// a selector ("a.b:hover > .c d") into rule's compounds (right to left)
static kvg_bool kui__parse_selector(kui * const ui, const char * s, const char * const end, kui__rule * const rule)
{
    kui__compound parts[KUI__MAX_COMPOUNDS];
    kvg_u32 n = 0;
    kvg_bool child = kvg_false;
    kvg_u32 ids = 0, classes = 0, tags = 0;
    while (s < end)
    {
        s = kui__skip(s, end);
        if (s >= end) break;
        if (*s == '>')
        {
            child = kvg_true;
            s++;
            continue;
        }
        if (n == KUI__MAX_COMPOUNDS) return kvg_false;
        kui__compound * const c = &parts[n];
        *c = (kui__compound){0};
        c->child = child;
        child = kvg_false;
        while (s < end && !kui__space(*s) && *s != '>')
        {
            char kind = 0;
            if (*s == '.' || *s == '#' || *s == ':') kind = *s++;
            const char * const w = s;
            while (s < end && !kui__space(*s) && *s != '>' && *s != '.' && *s != '#' && *s != ':') s++;
            const kvg_size wn = (kvg_size)(s - w);
            if (wn == 0u) return kvg_false;
            if (kind == 0)
            {
                if (!(wn == 1u && w[0] == '*')) c->tag = kui__atom_n(ui, w, wn, kvg_true), tags++;
            }
            else if (kind == '#') c->id = kui__atom_n(ui, w, wn, kvg_true), ids++;
            else if (kind == '.')
            {
                if (c->classes_n == KUI__MAX_SELECTOR_CLASSES) return kvg_false;
                c->classes[c->classes_n++] = kui__atom_n(ui, w, wn, kvg_true);
                classes++;
            }
            else
            {
                kvg_u32 bit = 0;
                if (kui__word_is(w, wn, "hover")) bit = KUI__HOVER;
                else if (kui__word_is(w, wn, "active")) bit = KUI__ACTIVE;
                else if (kui__word_is(w, wn, "focus")) bit = KUI__FOCUS;
                else if (kui__word_is(w, wn, "disabled")) bit = KUI__DISABLED;
                else if (kui__word_is(w, wn, "root")) bit = KUI__ROOT;
                else if (kui__word_is(w, wn, "open")) bit = KUI__OPEN;
                else if (kui__word_is(w, wn, "checked")) bit = KUI__CHECKED;
                else return kvg_false;
                c->states |= bit;
                classes++;
            }
        }
        n++;
    }
    if (n == 0u) return kvg_false;
    // right to left: each compound's child flag says how it joins the one
    // left of it (stored on the right one)
    for (kvg_u32 i = 0; i < n; i++)
    {
        rule->compounds[i] = parts[n - 1u - i];
        rule->compounds[i].child = i + 1u < n ? parts[n - 1u - i].child : kvg_false;
    }
    rule->compounds_n = n;
    rule->specificity = ids * 10000u + classes * 100u + tags;
    return kvg_true;
}

static kvg_bool kui__is_root_selector(const kui__rule * const r)
{
    return r->compounds_n == 1u && r->compounds[0].states == KUI__ROOT && r->compounds[0].tag == 0u &&
        r->compounds[0].id == 0u && r->compounds[0].classes_n == 0u;
}

static kui_result kui__add_rule_decls(kui * const ui, const char * sel, const char * const sel_end, const kvg_u32 decls_at, const kvg_u32 decls_n)
{
    if (!kui__grow(ui, (void **)&ui->rules, &ui->rules_cap, ui->rules_n + 1u, sizeof(kui__rule))) return kui_alloc;
    kui__rule * const r = &ui->rules[ui->rules_n];
    *r = (kui__rule){0};
    if (!kui__parse_selector(ui, sel, sel_end, r)) return kui_error;
    r->order = ui->rules_n;
    r->decls_at = decls_at;
    r->decls_n = decls_n;
    ui->rules_n++;
    ui->restyle_all = kvg_true;
    return kui_ok;
}

/* ---- @font-face ---- */

// a face's descriptor's value: its text, quotes and url() off, trimmed
static char * kui__face_value(kui * const ui, const char * v, kvg_size n)
{
    while (n > 0u && kui__space(*v)) v++, n--;
    while (n > 0u && kui__space(v[n - 1u])) n--;
    if (n > 5u && kui__strncmp(v, "url(", 4) == 0 && v[n - 1u] == ')') v += 4, n -= 5u;
    while (n > 0u && kui__space(*v)) v++, n--;
    while (n > 0u && kui__space(v[n - 1u])) n--;
    if (n >= 2u && (v[0] == '"' || v[0] == '\'') && v[n - 1u] == v[0]) v++, n -= 2u;
    return kui__strndup(ui, v, n);
}

// an @font-face's body kept (its descriptors as text), to load once
// there's a koivg api (kui_load_fonts)
static kvg_bool kui__add_font_face(kui * const ui, const char * s, const char * const end)
{
    struct kui__font_face face = {0};
    while (s < end)
    {
        s = kui__skip(s, end);
        const char * const name = s;
        while (s < end && *s != ':' && *s != ';') s++;
        if (s >= end || *s == ';') { if (s < end) s++; continue; }
        kvg_size name_n = (kvg_size)(s - name);
        while (name_n > 0u && kui__space(name[name_n - 1u])) name_n--;
        const char * named = name;
        kui__own_name(&named, &name_n);
        const char * const value = ++s;
        int depth = 0;
        while (s < end && (depth > 0 || *s != ';')) { if (*s == '(') depth++; if (*s == ')') depth--; s++; }
        const kvg_size value_n = (kvg_size)(s - value);
        if (s < end) s++;
        static const char * const names[] = {
            "font-family", "src", "-kui-glyph-grid", "-kui-glyph-origin", "-kui-glyph-baseline",
            "-kui-glyph-columns", "-kui-glyph-codes", "-kui-glyph-spacing",
        };
        for (int i = 0; i < 8; i++)
        {
            if (!kui__word_is(named, name_n, names[i])) continue;
            kui__free(ui, face.values[i]);
            face.values[i] = kui__face_value(ui, value, value_n);
            if (face.values[i] == NULL) return kvg_false;
        }
    }
    // (one there already, the same: an app's rules added again as it reloads)
    for (kvg_u32 f = 0; f < ui->faces_n; f++)
    {
        kvg_bool same = kvg_true;
        for (int i = 0; i < 8 && same; i++)
        {
            const char * const a = ui->faces[f].values[i], * const b = face.values[i];
            same = (a == NULL && b == NULL) || (a != NULL && b != NULL && kui__strcmp(a, b) == 0);
        }
        if (!same) continue;
        for (int i = 0; i < 8; i++) kui__free(ui, face.values[i]);
        return kvg_true;
    }
    if (!kui__grow(ui, (void **)&ui->faces, &ui->faces_cap, ui->faces_n + 1u, sizeof(ui->faces[0])))
    {
        for (int i = 0; i < 8; i++) kui__free(ui, face.values[i]);
        return kvg_false;
    }
    ui->faces[ui->faces_n++] = face;
    return kvg_true;
}

// numbers in a descriptor ("10px 13px": 10, 13), up to n of them; how many
static int kui__face_numbers(const char * s, float * const out, const int n)
{
    int k = 0;
    while (s != NULL && *s != '\0' && k < n)
    {
        while (*s != '\0' && !(*s >= '0' && *s <= '9') && *s != '-' && *s != '.') s++;
        if (*s == '\0') break;
        float sign = 1.0f, v = 0.0f, scale = 0.0f;
        if (*s == '-') sign = -1.0f, s++;
        for (; (*s >= '0' && *s <= '9') || *s == '.'; s++)
        {
            if (*s == '.') { scale = 1.0f; continue; }
            v = v * 10.0f + (float)(*s - '0');
            if (scale > 0.0f) scale *= 10.0f;
        }
        out[k++] = sign * (scale > 0.0f ? v / scale : v);
        while (*s != '\0' && *s != ' ' && *s != ',' && *s != '\t') s++;
    }
    return k;
}

// a unicode-range ("U+1D-7E, U+A0-AC"): its code points into out (up to
// cap), how many
static kvg_u32 kui__face_codes(const char * s, kvg_u32 * const out, const kvg_u32 cap)
{
    kvg_u32 n = 0;
    while (s != NULL && *s != '\0')
    {
        while (*s != '\0' && *s != 'U' && *s != 'u') s++;
        if (*s == '\0' || s[1] != '+') break;
        s += 2;
        kvg_u32 lo = 0, hi;
        int digits = 0;
        for (; digits < 6; s++, digits++)
        {
            const char c = *s;
            const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (d < 0) break;
            lo = lo * 16u + (kvg_u32)d;
        }
        hi = lo;
        if (*s == '-')
        {
            s++, hi = 0;
            for (int k = 0; k < 6; s++, k++)
            {
                const char c = *s;
                const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
                if (d < 0) break;
                hi = hi * 16u + (kvg_u32)d;
            }
        }
        for (kvg_u32 c = lo; c <= hi && c <= 0x10FFFFu && n < cap; c++) out[n++] = c;
    }
    return n;
}

static kvg_bool kui__ends_with(const char * const s, const char * const tail)
{
    const kvg_size a = KVG_STRLEN(s), b = KVG_STRLEN(tail);
    if (a < b) return kvg_false;
    for (kvg_size i = 0; i < b; i++)
    {
        char c = s[a - b + i];
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if (c != tail[i]) return kvg_false;
    }
    return kvg_true;
}

#ifdef HWOTF_WRITER
// a page (straight RGBA8, its PNG decoded) as a font's: its coverage (alpha)
// when its inked pixels are one color (tinted by the text's), else its color
static kvg_bool kui__one_color(const hwotf_u8 * const rgba, const kvg_size pixels)
{
    kvg_bool seen = kvg_false;
    hwotf_u8 c[3] = { 0, 0, 0 };
    for (kvg_size i = 0; i < pixels; i++)
    {
        const hwotf_u8 * const p = rgba + 4u * i;
        if (p[3] == 0u) continue;
        if (!seen) c[0] = p[0], c[1] = p[1], c[2] = p[2], seen = kvg_true;
        else if (p[0] != c[0] || p[1] != c[1] || p[2] != c[2]) return kvg_false;
    }
    return kvg_true;
}

// a PNG loaded and decoded (straight RGBA8, in the ui's memory)
static kui_result kui__load_png(kui * const ui, const char * const path, hwotf_u8 ** const rgba, void ** const block, hwotf_u32 * const w, hwotf_u32 * const h)
{
    kvg_size len = 0;
    void * const data = ui->options.load_file(ui->options.file_userdata, path, &len);
    if (data == NULL) return kui_error;
    hwotf_size need = 0;
    hwotf_result r = hwotf_decode_png(data, len, NULL, 0, &need, rgba, w, h);
    void * buffer = r == hwotf_alloc ? kui__alloc(ui, need) : NULL;
    if (buffer != NULL) r = hwotf_decode_png(data, len, buffer, need, &need, rgba, w, h);
    if (ui->options.free_file != NULL) ui->options.free_file(ui->options.file_userdata, data);
    if (r != hwotf_ok) { kui__free(ui, buffer); return r == hwotf_alloc ? kui_alloc : kui_error; }
    *block = buffer;
    return kui_ok;
}

// a font built (hwotf_build_bitmap_font) and added to koivg
static kui_result kui__add_built(kui * const ui, const hwotf_bitmap_font_in * const in)
{
    hwotf_size size = 0;
    if (hwotf_build_bitmap_font(in, NULL, 0, &size) != hwotf_alloc) return kui_error;
    void * const font = kui__alloc(ui, size);
    if (font == NULL) return kui_alloc;
    const hwotf_result built = hwotf_build_bitmap_font(in, font, size, &size);
    const kvg_result added = built == hwotf_ok ? kvg_add_font(font, size) : kvg_error;
    kui__free(ui, font);
    return added == kvg_ok ? kui_ok : kui_error;
}
#endif

// a face loaded: OpenType as it is; BMFont (.fnt, its pages beside it) and
// grid sheets (an image and -kui-glyph-grid) built (HWOTF_WRITER)
static kui_result kui__load_face(kui * const ui, struct kui__font_face * const face)
{
    const char * const family = face->values[0], * const src = face->values[1];
    if (src == NULL || ui->options.load_file == NULL) return kui_error;
    const kvg_bool fnt = kui__ends_with(src, ".fnt"), grid = face->values[2] != NULL;
    if (!fnt && !grid)
    {
        kvg_size len = 0;
        void * const data = ui->options.load_file(ui->options.file_userdata, src, &len);
        if (data == NULL) return kui_error;
        // (its family the rule's, as CSS's: a font named otherwise in its
        // name table is found by the rule's name)
        const kvg_result added = family != NULL && family[0] != '\0' ? kvg_add_font_as(data, len, family) : kvg_add_font(data, len);
        if (ui->options.free_file != NULL) ui->options.free_file(ui->options.file_userdata, data);
        return added == kvg_ok ? kui_ok : kui_error;
    }
#ifdef HWOTF_WRITER
    kui_result result = kui_ok;
    if (grid)
    {
        hwotf_u8 * rgba;
        void * block = NULL;
        hwotf_u32 w, h;
        const kui_result loaded = kui__load_png(ui, src, &rgba, &block, &w, &h);
        if (loaded != kui_ok) return loaded;
        float cell[2] = { 0, 0 }, origin[2] = { 0, 0 }, baseline = 0, columns = 0, spacing = 1;
        kui__face_numbers(face->values[2], cell, 2);
        if (kui__face_numbers(face->values[3], origin, 2) < 2) origin[1] = 0;
        if (kui__face_numbers(face->values[4], &baseline, 1) < 1) baseline = cell[1];
        kui__face_numbers(face->values[5], &columns, 1);
        kui__face_numbers(face->values[7], &spacing, 1);
        kvg_u32 * const codes = (kvg_u32 *)kui__alloc(ui, 65536u * sizeof(kvg_u32));
        hwotf_bitmap_glyph_in * glyphs = NULL;
        const kvg_u32 n = codes != NULL ? kui__face_codes(face->values[6], codes, 65536u) : 0u;
        if (codes == NULL) result = kui_alloc;
        else if (n == 0u || !(cell[0] >= 1.0f) || !(cell[1] >= 1.0f)) result = kui_error;
        hwotf_grid_sheet sheet = {
            .pixels = rgba, .width = (hwotf_u16)w, .height = (hwotf_u16)h, .channels = 4,
            .x = (hwotf_u16)origin[0], .y = (hwotf_u16)origin[1], .cell_width = (hwotf_u16)cell[0], .cell_height = (hwotf_u16)cell[1],
            .columns = (hwotf_u16)columns, .baseline = (hwotf_u16)baseline, .codepoints = codes, .codepoint_count = n,
            .spacing = (hwotf_u8)spacing,
        };
        hwotf_u32 count = 0;
        if (result == kui_ok && hwotf_grid_sheet_glyphs(&sheet, NULL, 0, &count) != hwotf_alloc) result = kui_error;
        if (result == kui_ok && (glyphs = (hwotf_bitmap_glyph_in *)kui__alloc(ui, (kvg_size)count * sizeof(*glyphs))) == NULL) result = kui_alloc;
        if (result == kui_ok && hwotf_grid_sheet_glyphs(&sheet, glyphs, count, &count) != hwotf_ok) result = kui_error;
        if (result == kui_ok)
        {
            // (one color: a coverage font, tinted by the text's)
            const kvg_bool mono = kui__one_color(rgba, (kvg_size)w * h);
            if (mono) for (kvg_size i = 0; i < (kvg_size)w * h; i++) rgba[i] = rgba[4u * i + 3u];
            const hwotf_u8 * const pages[1] = { rgba };
            const hwotf_bitmap_font_in in = {
                .family = family, .line_height = sheet.cell_height, .base = sheet.baseline, .glyphs = glyphs, .glyph_count = count,
                .pages = pages, .page_count = 1, .page_width = (hwotf_u16)w, .page_height = (hwotf_u16)h, .page_channels = mono ? 1u : 4u,
            };
            result = kui__add_built(ui, &in);
        }
        kui__free(ui, glyphs);
        kui__free(ui, codes);
        kui__free(ui, block);
        return result;
    }
    // BMFont: its description, its pages (beside it) decoded
    kvg_size len = 0;
    void * const data = ui->options.load_file(ui->options.file_userdata, src, &len);
    if (data == NULL) return kui_error;
    hwotf_bitmap_font_in in;
    hwotf_size need = 0;
    void * arena = NULL;
    if (hwotf_parse_bmfont(data, len, &in, NULL, 0, &need) != hwotf_alloc || (arena = kui__alloc(ui, need)) == NULL ||
        hwotf_parse_bmfont(data, len, &in, arena, need, &need) != hwotf_ok || in.page_count == 0u || in.page_count > 16u) result = kui_error;
    hwotf_u8 * pages[16] = {0};
    void * blocks[16] = {0};
    kvg_bool mono = kvg_true;
    kvg_size dir = KVG_STRLEN(src);
    while (dir > 0u && src[dir - 1u] != '/') dir--;
    for (kvg_u32 i = 0; result == kui_ok && i < in.page_count; i++)
    {
        const kvg_size name_n = KVG_STRLEN(in.page_files[i]);
        char * const path = (char *)kui__alloc(ui, dir + name_n + 1u);
        if (path == NULL) { result = kui_alloc; break; }
        KVG_MEMCPY(path, src, dir);
        KVG_MEMCPY(path + dir, in.page_files[i], name_n + 1u);
        hwotf_u32 w, h;
        result = kui__load_png(ui, path, &pages[i], &blocks[i], &w, &h);
        kui__free(ui, path);
        if (result == kui_ok && (w != in.page_width || h != in.page_height)) result = kui_error;
        if (result == kui_ok) mono = mono && kui__one_color(pages[i], (kvg_size)w * h);
    }
    if (result == kui_ok)
    {
        if (mono)
        {
            for (kvg_u32 i = 0; i < in.page_count; i++)
            {
                for (kvg_size k = 0; k < (kvg_size)in.page_width * in.page_height; k++) pages[i][k] = pages[i][4u * k + 3u];
            }
        }
        in.family = family != NULL ? family : in.family;
        in.pages = (const hwotf_u8 * const *)pages;
        in.page_channels = mono ? 1u : 4u;
        result = kui__add_built(ui, &in);
    }
    for (int i = 0; i < 16; i++) kui__free(ui, blocks[i]);
    kui__free(ui, arena);
    if (ui->options.free_file != NULL) ui->options.free_file(ui->options.file_userdata, data);
    return result;
#else
    (void)family;
    return kui_error; // (BMFont and grid sheets: build with HWOTF_WRITER)
#endif
}

/* ---- @sprites ---- */

// a declaration's words in turn (split at spaces, commas and slashes, a
// slash a word of its own); false at its end
static kvg_bool kui__word(const char ** const s, const char * const end, const char ** const w, kvg_size * const n)
{
    const char * p = *s;
    while (p < end && (kui__space(*p) || *p == ',')) p++;
    if (p >= end) { *s = p; return kvg_false; }
    *w = p;
    if (*p == '/') p++;
    else while (p < end && !kui__space(*p) && *p != ',' && *p != '/') p++;
    *n = (kvg_size)(p - *w);
    *s = p;
    return kvg_true;
}

static kvg_bool kui__word_number(const char * const w, const kvg_size n, float * const out)
{
    float v = 0.0f, scale = 0.0f;
    kvg_size i = 0;
    const kvg_bool minus = n > 0u && w[0] == '-';
    if (minus) i++;
    if (i >= n) return kvg_false;
    for (; i < n; i++)
    {
        if (w[i] == '.' && scale == 0.0f) { scale = 1.0f; continue; }
        if (w[i] < '0' || w[i] > '9') return kvg_false;
        v = v * 10.0f + (float)(w[i] - '0');
        if (scale > 0.0f) scale *= 10.0f;
    }
    *out = (minus ? -1.0f : 1.0f) * (scale > 0.0f ? v / scale : v);
    return kvg_true;
}

// a file loaded (load_file): its bytes, NULL none
static void * kui__load(kui * const ui, const char * const path, kvg_size * const len)
{
    return ui->options.load_file != NULL ? ui->options.load_file(ui->options.file_userdata, path, len) : NULL;
}

static void kui__unload(kui * const ui, void * const data)
{
    if (ui->options.free_file != NULL && data != NULL) ui->options.free_file(ui->options.file_userdata, data);
}

// one @sprites body into a set: counted (set NULL) or added
static kui_result kui__sheet_decls(kui * const ui, const char * const body, spritez_set * const set, spritez_set_options * const count,
    char * const src, char * const aseprite)
{
    const char * s = body;
    const char * const end = body + KVG_STRLEN(body);
    char name[256];
    while (s < end)
    {
        while (s < end && (kui__space(*s) || *s == ';')) s++;
        if (s >= end) break;
        const char * const key = s;
        while (s < end && *s != ':' && *s != ';') s++;
        if (s >= end || *s != ':') return kui_error;
        kvg_size key_n = (kvg_size)(s - key);
        while (key_n > 0u && kui__space(key[key_n - 1u])) key_n--;
        const char * const value = ++s;
        int depth = 0;
        while (s < end && (depth > 0 || *s != ';')) { if (*s == '(') depth++; if (*s == ')') depth--; s++; }
        const char * const value_end = s;
        if (key_n == 0u || key_n >= sizeof(name)) return kui_error;
        KVG_MEMCPY(name, key, key_n);
        name[key_n] = '\0';
        if (kui__word_is(key, key_n, "src") || kui__word_is(key, key_n, "aseprite"))
        {
            char * const out = key[0] == 's' ? src : aseprite;
            char * const v = kui__face_value(ui, value, (kvg_size)(value_end - value));
            if (v == NULL) return kui_alloc;
            const kvg_size n = KVG_STRLEN(v);
            if (n >= 1024u) { kui__free(ui, v); return kui_error; }
            KVG_MEMCPY(out, v, n + 1u);
            kui__free(ui, v);
            continue;
        }
        const char * c = value;
        const char * w;
        kvg_size wn;
        float first;
        if (!kui__word(&c, value_end, &w, &wn)) return kui_error;
        if (kui__word_number(w, wn, &first))
        {
            // a sprite: x y w h [/ t r b l [fill]] [pivot x y]
            float r[4] = { first, 0, 0, 0 }, inset[4] = { 0, 0, 0, 0 }, pivot[2] = { 0, 0 }, image = 0.0f;
            for (int k = 1; k < 4; k++)
            {
                if (!kui__word(&c, value_end, &w, &wn) || !kui__word_number(w, wn, &r[k])) return kui_error;
            }
            spritez_u8 fill = spritez_fill_tile;
            while (kui__word(&c, value_end, &w, &wn))
            {
                if (wn == 1u && w[0] == '/')
                {
                    int k = 0;
                    const char * back = c;
                    while (k < 4 && kui__word(&c, value_end, &w, &wn) && kui__word_number(w, wn, &inset[k])) k++, back = c;
                    c = back;
                    if (k == 0) return kui_error;
                    // (CSS's: one for all, two for top and bottom, right and left, ...)
                    if (k == 1) inset[1] = inset[2] = inset[3] = inset[0];
                    if (k == 2) inset[2] = inset[0], inset[3] = inset[1];
                    if (k == 3) inset[3] = inset[1];
                }
                else if (kui__word_is(w, wn, "tile")) fill = spritez_fill_tile;
                else if (kui__word_is(w, wn, "stretch")) fill = spritez_fill_stretch;
                else if (kui__word_is(w, wn, "round")) fill = spritez_fill_round;
                else if (kui__word_is(w, wn, "image"))
                {
                    if (!kui__word(&c, value_end, &w, &wn) || !kui__word_number(w, wn, &image) || !(image >= 0.0f) ||
                        (set != NULL && image >= (float)set->images_n)) return kui_error;
                }
                else if (kui__word_is(w, wn, "pivot"))
                {
                    for (int k = 0; k < 2; k++)
                    {
                        if (!kui__word(&c, value_end, &w, &wn) || !kui__word_number(w, wn, &pivot[k])) return kui_error;
                    }
                }
                else return kui_error;
            }
            for (int k = 0; k < 4; k++) if (!(r[k] >= 0.0f && r[k] <= 65535.0f) || !(inset[k] >= 0.0f && inset[k] <= 65535.0f)) return kui_error;
            if (set == NULL) { count->max_sprites++, count->names_capacity += key_n + 1u; continue; }
            const spritez_result sr = spritez_add_sprite(set, &(spritez_sprite_desc){
                .name = name, .image = (spritez_u32)image, .rect = { (spritez_u16)r[0], (spritez_u16)r[1], (spritez_u16)r[2], (spritez_u16)r[3] },
                .pivot_x = (spritez_i16)pivot[0], .pivot_y = (spritez_i16)pivot[1],
                .slice_t = (spritez_u16)inset[0], .slice_r = (spritez_u16)inset[1], .slice_b = (spritez_u16)inset[2], .slice_l = (spritez_u16)inset[3],
                .fill = fill,
            }, NULL);
            if (sr != spritez_ok) return sr == spritez_alloc ? kui_alloc : kui_error;
            continue;
        }
        // an animation: sprite ms, ... [direction] [repeat n]
        spritez_frame frames[256];
        kvg_u32 frames_n = 0;
        spritez_direction direction = spritez_forward;
        float repeat = 0.0f;
        c = value;
        while (kui__word(&c, value_end, &w, &wn))
        {
            if (kui__word_is(w, wn, "forward")) { direction = spritez_forward; continue; }
            if (kui__word_is(w, wn, "reverse")) { direction = spritez_reverse; continue; }
            if (kui__word_is(w, wn, "ping-pong")) { direction = spritez_ping_pong; continue; }
            if (kui__word_is(w, wn, "ping-pong-reverse")) { direction = spritez_ping_pong_reverse; continue; }
            if (kui__word_is(w, wn, "repeat"))
            {
                if (!kui__word(&c, value_end, &w, &wn) || !kui__word_number(w, wn, &repeat) || !(repeat >= 0.0f && repeat <= 65535.0f)) return kui_error;
                continue;
            }
            char sprite[256];
            if (wn >= sizeof(sprite) || frames_n >= 256u) return kui_error;
            KVG_MEMCPY(sprite, w, wn);
            sprite[wn] = '\0';
            float ms;
            if (!kui__word(&c, value_end, &w, &wn) || !kui__word_number(w, wn, &ms) || !(ms >= 1.0f && ms <= 65535.0f)) return kui_error;
            frames[frames_n] = (spritez_frame){ .sprite = set != NULL ? spritez_find_sprite(set, sprite) : 0u, .duration = (spritez_u16)ms };
            if (set != NULL && frames[frames_n].sprite == SPRITEZ_NONE) return kui_error;
            frames_n++;
        }
        if (frames_n == 0u) return kui_error;
        if (set == NULL) { count->max_animations++, count->max_frames += frames_n, count->names_capacity += key_n + 1u; continue; }
        const spritez_result ar = spritez_add_animation(set, name, frames, frames_n, direction, (spritez_u16)repeat, NULL);
        if (ar != spritez_ok) return ar == spritez_alloc ? kui_alloc : kui_error;
    }
    return kui_ok;
}

// a sheet loaded: its image decoded into a koivg image, its set made (its
// Aseprite export's, then its own declarations'), registered
static kui_result kui__load_sheet(kui * const ui, struct kui__sheet * const sheet)
{
    static char src[1024], aseprite[1024];
    src[0] = aseprite[0] = '\0';
    spritez_set_options count = { .max_images = 1, .names_capacity = 64 };
    kui_result r = kui__sheet_decls(ui, sheet->body, NULL, &count, src, aseprite);
    if (r != kui_ok) return r;
    if (src[0] == '\0') return kui_error;
    // its image (its src's, kept: loaded again, the same one)
    kvg_u32 image = 0;
    hwotf_u32 w = 0, h = 0;
    if (sheet->src != NULL && kui__strcmp(sheet->src, src) == 0 && sheet->set != NULL)
    {
        const spritez_set * const old = (const spritez_set *)(void *)((char *)sheet->set + ((16u - ((kvg_size)sheet->set & 15u)) & 15u));
        image = sheet->image, w = old->images[0].width, h = old->images[0].height;
    }
    else
    {
        kvg_size len = 0;
        void * const png = kui__load(ui, src, &len);
        if (png == NULL) return kui_error;
        hwotf_size need = 0;
        hwotf_u8 * rgba = NULL;
        void * pixels = NULL;
        hwotf_result decoded = hwotf_decode_png(png, len, NULL, 0, &need, &rgba, &w, &h);
        if (decoded == hwotf_alloc && (pixels = kui__alloc(ui, need)) != NULL) decoded = hwotf_decode_png(png, len, pixels, need, &need, &rgba, &w, &h);
        kui__unload(ui, png);
        if (decoded != hwotf_ok || w > 65535u || h > 65535u) r = kui_error;
        else if (kvg_create_image(w, h, &image) != kvg_ok || kvg_upload_image(image, kvg_pixel_format_rgba8_srgb, rgba) != kvg_ok) r = kui_error;
        kui__free(ui, pixels);
        if (r != kui_ok) return r;
        char * const kept = kui__strndup(ui, src, KVG_STRLEN(src));
        if (kept == NULL) return kui_alloc;
        // (its last image, of another src: koivg's no more)
        if (sheet->src != NULL) (void)kvg_delete_images(1u, &sheet->image);
        kui__free(ui, sheet->src);
        sheet->src = kept, sheet->image = image;
    }
    // its Aseprite export (room for it: its frames, at most a frame a 64
    // bytes of it)
    void * json = NULL;
    kvg_size json_len = 0;
    if (aseprite[0] != '\0')
    {
        json = kui__load(ui, aseprite, &json_len);
        if (json == NULL) return kui_error;
        count.max_sprites += (kvg_u32)(json_len / 64u) + 1u;
        count.max_frames += (kvg_u32)(json_len / 64u) + 1u;
        count.max_animations += (kvg_u32)(json_len / 64u) + 1u;
        count.names_capacity += json_len;
        count.max_images++;
    }
    if (count.max_frames == 0u) count.max_frames = 1u;
    if (count.max_animations == 0u) count.max_animations = 1u;
    spritez_size bytes = 0;
    spritez_set * set = NULL;
    (void)spritez_set_init(&set, &count, 0, NULL, &bytes);
    void * const memory = kui__alloc(ui, bytes);
    if (memory == NULL || spritez_set_init(&set, &count, bytes, memory, &bytes) != spritez_ok)
    {
        kui__free(ui, memory);
        kui__unload(ui, json);
        return kui_alloc;
    }
    if (spritez_add_image(set, kui__atom_string(ui, sheet->name), (spritez_u16)w, (spritez_u16)h, NULL) != spritez_ok) r = kui_error;
    if (r == kui_ok && json != NULL)
    {
        // (its image: the sheet's, whatever its export names it)
        spritez_u32 named = 0;
        if (spritez_load_aseprite(set, (const char *)json, json_len, &named) != spritez_ok) r = kui_error;
    }
    kui__unload(ui, json);
    if (r == kui_ok) r = kui__sheet_decls(ui, sheet->body, set, &count, src, aseprite);
    // (every image of it the sheet's koivg image)
    kvg_u32 images[2] = { image, image };
    if (r == kui_ok) r = kui_add_sprites(ui, kui__atom_string(ui, sheet->name), set, images);
    if (r != kui_ok) { kui__free(ui, memory); return r; }
    kui__free(ui, sheet->set);
    sheet->set = (spritez_set *)memory;
    return kui_ok;
}

static kvg_bool kui__sheets_pending(const kui * const ui)
{
    for (kvg_u32 i = 0; i < ui->sheets_n; i++) if (!ui->sheets[i].loaded) return kvg_true;
    return kvg_false;
}

KUI_EXPORT kui_result kui_load_sprites(kui * const ui)
{
    if (ui == NULL) return kui_error;
    if (!kui__sheets_pending(ui)) return kui_ok;
    if (kvg_get_api() == NULL) return kui_error;
    kui_result result = kui_ok;
    for (kvg_u32 i = 0; i < ui->sheets_n; i++)
    {
        if (ui->sheets[i].loaded) continue;
        // (tried once: a failure isn't tried again each update)
        ui->sheets[i].loaded = kvg_true;
        const kui_result r = kui__load_sheet(ui, &ui->sheets[i]);
        if (r != kui_ok && result == kui_ok) result = r;
    }
    return result;
}

KUI_EXPORT kui_result kui_load_fonts(kui * const ui)
{
    if (ui == NULL) return kui_error;
    if (ui->faces_loaded >= ui->faces_n) return kui_ok;
    if (kvg_get_api() == NULL) return kui_error;
    kui_result result = kui_ok;
    for (; ui->faces_loaded < ui->faces_n; ui->faces_loaded++)
    {
        const kui_result r = kui__load_face(ui, &ui->faces[ui->faces_loaded]);
        if (r != kui_ok && result == kui_ok) result = r;
    }
    // (texts shaped before: in the fonts they're to have now)
    for (kvg_u32 i = 0; i < ui->options.max_elements; i++)
    {
        if (ui->elements[i].alive && ui->elements[i].text != NULL) ui->elements[i].text_dirty = kvg_true;
    }
    return result;
}

KUI_EXPORT kui_result kui_add_rules_once(kui * const ui, const kvg_u64 key, const char * const css)
{
    if (ui == NULL) return kui_error;
    for (kvg_u32 i = 0; i < ui->rule_keys_n; i++) if (ui->rule_keys[i] == key) return kui_ok;
    if (!kui__grow(ui, (void **)&ui->rule_keys, &ui->rule_keys_cap, ui->rule_keys_n + 1u, sizeof(kvg_u64))) return kui_alloc;
    const kui_result r = kui_add_rules(ui, css);
    if (r == kui_ok) ui->rule_keys[ui->rule_keys_n++] = key;
    return r;
}

KUI_EXPORT kui_result kui_add_rules(kui * const ui, const char * const css)
{
    if (ui == NULL || css == NULL) return kui_error;
    const char * s = css;
    const char * const end = css + KVG_STRLEN(css);
    kui_result result = kui_ok;
    while (s < end)
    {
        s = kui__skip(s, end);
        if (s >= end) break;
        if (*s == '@')
        {
            // an at-rule: @font-face kept; others (@media, ...) skipped whole
            const char * const at = s;
            while (s < end && *s != '{' && *s != ';') s++;
            if (s >= end) return kui_error;
            if (*s == ';') { s++; continue; }
            const char * const open = ++s;
            int depth = 1;
            while (s < end && depth > 0) { if (*s == '{') depth++; if (*s == '}') depth--; s++; }
            if (depth > 0) return kui_error;
            if (kui__strncmp(at, "@font-face", 10) == 0 && !kui__add_font_face(ui, open, s - 1)) return kui_alloc;
            if (kui__strncmp(at, "@sprites", 8) == 0 && kui__space(at[8]))
            {
                // (its name, and its body kept to load)
                const char * n = at + 8;
                while (kui__space(*n)) n++;
                const char * ne = n;
                while (ne < open - 1 && !kui__space(*ne)) ne++;
                const kvg_u32 name = kui__atom_n(ui, n, (kvg_size)(ne - n), kvg_true);
                char * const body = kui__strndup(ui, open, (kvg_size)(s - 1 - open));
                if (name == 0u || body == NULL) { kui__free(ui, body); return kui_alloc; }
                // (a sheet of its name: the same, kept; else its body new,
                // loaded again)
                kvg_u32 i = 0;
                while (i < ui->sheets_n && ui->sheets[i].name != name) i++;
                if (i < ui->sheets_n)
                {
                    if (kui__strcmp(ui->sheets[i].body, body) == 0) kui__free(ui, body);
                    else kui__free(ui, ui->sheets[i].body), ui->sheets[i].body = body, ui->sheets[i].loaded = kvg_false;
                    continue;
                }
                if (!kui__grow(ui, (void **)&ui->sheets, &ui->sheets_cap, ui->sheets_n + 1u, sizeof(*ui->sheets)))
                {
                    kui__free(ui, body);
                    return kui_alloc;
                }
                ui->sheets[ui->sheets_n++] = (struct kui__sheet){ .name = name, .body = body };
            }
            continue;
        }
        const char * const sel = s;
        while (s < end && *s != '{') s++;
        if (s >= end) return kui_error;
        const char * const sel_end = s++;
        const char * const body = s;
        while (s < end && *s != '}') s++;
        if (s >= end) return kui_error;
        const char * const body_end = s++;
        // :root's variables kept; every selector of the list the same decls
        kui__rule probe = {0};
        const kvg_bool root = kui__parse_selector(ui, sel, sel_end, &probe) && kui__is_root_selector(&probe);
        const kvg_u32 at = ui->decls_n;
        if (!kui__parse_decls(ui, body, body_end, &ui->decls, &ui->decls_n, &ui->decls_cap, root)) return kui_alloc;
        const char * part = sel;
        for (const char * p = sel; p <= sel_end; p++)
        {
            if (p < sel_end && *p != ',') continue;
            const kui_result r = kui__add_rule_decls(ui, part, p, at, ui->decls_n - at);
            if (r == kui_alloc) return r;
            if (r != kui_ok) result = r;
            part = p + 1;
        }
    }
    return result;
}

KUI_EXPORT kui_result kui_add_rule(kui * const ui, const char * const selector, const kui_decl * const decls, const kvg_u32 decls_n)
{
    if (ui == NULL || selector == NULL || (decls_n > 0u && decls == NULL)) return kui_error;
    if (!kui__grow(ui, (void **)&ui->decls, &ui->decls_cap, ui->decls_n + decls_n, sizeof(kui_decl))) return kui_alloc;
    const kvg_u32 at = ui->decls_n;
    for (kvg_u32 i = 0; i < decls_n; i++)
    {
        kui_decl d = decls[i];
        // (strings interned: the caller's may not last)
        if (d.value.string != NULL) d.value.string = kui__atom_string(ui, kui__atom(ui, d.value.string));
        ui->decls[ui->decls_n++] = d;
    }
    return kui__add_rule_decls(ui, selector, selector + KVG_STRLEN(selector), at, decls_n);
}

/* ---- the cascade ---- */

static kvg_bool kui__has_class_atom(const kui__element * const e, const kvg_u32 a)
{
    for (kvg_u32 i = 0; i < e->classes_n; i++) if (e->classes[i] == a) return kvg_true;
    for (kvg_u32 i = 0; i < e->size_on_n; i++) if (e->size_on[i] == a) return kvg_true;
    return kvg_false;
}

// (a size class's condition: "width < 600", "window.width >= 1200", terms
// joined by "and"; box its parent's size, area the area's)
static kvg_bool kui__size_holds(const char * c, const char * const end, const float box[2], const float area[2])
{
    kvg_bool holds = kvg_true;
    while (c < end)
    {
        while (c < end && kui__space(*c)) c++;
        if (c >= end) break;
        const float * size = box;
        if (end - c >= 7 && KVG_MEMCMP(c, "window.", 7) == 0) size = area, c += 7;
        float x;
        if (end - c >= 5 && KVG_MEMCMP(c, "width", 5) == 0) x = size[0], c += 5;
        else if (end - c >= 6 && KVG_MEMCMP(c, "height", 6) == 0) x = size[1], c += 6;
        else return kvg_false;
        while (c < end && kui__space(*c)) c++;
        char op[3] = { 0, 0, 0 };
        if (c < end && (*c == '<' || *c == '>' || *c == '=')) op[0] = *c++;
        if (c < end && *c == '=') op[1] = *c++;
        while (c < end && kui__space(*c)) c++;
        const char * after = NULL;
        const float n = kui__number(c, end, &after);
        if (after == NULL) return kvg_false;
        c = after;
        while (c < end && (*c == 'p' || *c == 'x')) c++;
        const kvg_bool ok = (op[0] == '<' && op[1] == 0) ? x < n : (op[0] == '<') ? x <= n : (op[0] == '>' && op[1] == 0) ? x > n :
            (op[0] == '>') ? x >= n : (op[0] == '=' && op[1] == '=') ? x == n : kvg_false;
        holds = holds && ok;
        while (c < end && kui__space(*c)) c++;
        if (end - c >= 3 && KVG_MEMCMP(c, "and", 3) == 0) c += 3;
        else if (c < end) return kvg_false;
    }
    return holds;
}

static kui__element * kui__next(kui__element * root, kui__element * e, kvg_bool descend);

// (its size classes worked out from its parent's box and the area as laid
// out: whether any changed (restyled))
static kvg_bool kui__size_classes(kui * const ui, const float area_w, const float area_h)
{
    kvg_bool changed = kvg_false;
    const float area[2] = { area_w, area_h };
    for (kui__element * e = ui->root; e != NULL; e = kui__next(ui->root, e, kvg_true))
    {
        if (e->size_spec == NULL) continue;
        float box[2] = { area_w, area_h };
        if (e->parent != NULL)
        {
            const layz_bounds b = e->parent->node.bounds;
            box[0] = b.max.x - b.min.x, box[1] = b.max.y - b.min.y;
        }
        kvg_u32 on[8], on_n = 0;
        for (const char * p = e->size_spec; *p != '\0' && on_n < 8u;)
        {
            const char * stop = p;
            while (*stop != '\0' && *stop != ';') stop++;
            const char * colon = p;
            while (colon < stop && *colon != ':') colon++;
            if (colon < stop)
            {
                const char * a = p, * z = colon;
                while (a < z && kui__space(*a)) a++;
                while (z > a && kui__space(z[-1])) z--;
                if (z > a && kui__size_holds(colon + 1, stop, box, area))
                {
                    const kvg_u32 atom = kui__atom_n(ui, a, (kvg_size)(z - a), kvg_true);
                    if (atom != 0u) on[on_n++] = atom;
                }
            }
            p = *stop == ';' ? stop + 1 : stop;
        }
        if (on_n == e->size_on_n && KVG_MEMCMP(on, e->size_on, sizeof(kvg_u32) * on_n) == 0) continue;
        KVG_MEMCPY(e->size_on, on, sizeof(kvg_u32) * on_n);
        e->size_on_n = on_n;
        kui__dirty(e);
        changed = kvg_true;
    }
    return changed;
}

static kvg_bool kui__compound_matches(const kui__compound * const c, const kui__element * const e)
{
    if (c->tag != 0u && c->tag != e->tag) return kvg_false;
    if (c->id != 0u && c->id != e->id) return kvg_false;
    if ((c->states & (e->state | e->forced)) != c->states) return kvg_false;
    for (kvg_u32 i = 0; i < c->classes_n; i++) if (!kui__has_class_atom(e, c->classes[i])) return kvg_false;
    return kvg_true;
}

// whether compounds [i, n) match from e up (backtracking over ancestors)
static kvg_bool kui__matches_from(const kui__rule * const r, const kvg_u32 i, const kui__element * const e)
{
    if (!kui__compound_matches(&r->compounds[i], e)) return kvg_false;
    if (i + 1u == r->compounds_n) return kvg_true;
    if (r->compounds[i].child) return e->parent != NULL && kui__matches_from(r, i + 1u, e->parent);
    for (const kui__element * a = e->parent; a != NULL; a = a->parent)
    {
        if (kui__matches_from(r, i + 1u, a)) return kvg_true;
    }
    return kvg_false;
}

// a var's value for a property (its text parsed as the property's)
static kvg_bool kui__resolve(kui * const ui, kui_prop prop, kui_value * const v)
{
    for (int depth = 0; v->unit == kui_unit_var && depth < 8; depth++)
    {
        const kvg_u32 a = kui__atom(ui, v->string);
        kvg_u32 i = 0;
        while (i < ui->vars_n && ui->var_names[i] != a) i++;
        if (i == ui->vars_n || ui->var_values[i] == NULL) return kvg_false;
        kui_decl * scratch = NULL;
        kvg_u32 n = 0, cap = 0;
        // (as the property's own declaration, so shorthands' parts too)
        const char * prop_name = NULL;
        for (kvg_size k = 0; k < sizeof(kui__props) / sizeof(kui__props[0]); k++) if (kui__props[k].prop == prop) { prop_name = kui__props[k].name; break; }
        if (prop_name == NULL) return kvg_false;
        if (!kui__parse_decl(ui, prop_name, KVG_STRLEN(prop_name), ui->var_values[i], KVG_STRLEN(ui->var_values[i]), &scratch, &n, &cap) || n == 0u)
        {
            kui__free(ui, scratch);
            return kvg_false;
        }
        *v = scratch[0].value;
        kui__free(ui, scratch);
    }
    return v->unit != kui_unit_var;
}

static float kui__px(const kui_value * const v, const float fallback)
{
    return v->unit == kui_unit_px || v->unit == kui_unit_number ? v->number : fallback;
}

static layz_sizing kui__sizing(const kui_value * const size, const kui_value * const min, const kui_value * const max)
{
    layz_sizing s = { .kind = layz_sizing_fit };
    if (size->unit == kui_unit_px || size->unit == kui_unit_number) s = (layz_sizing){ .kind = layz_sizing_fixed, .value = size->number };
    else if (size->unit == kui_unit_percent) s = (layz_sizing){ .kind = layz_sizing_percent, .value = size->number };
    else if (size->unit == kui_unit_keyword && size->keyword == kui_keyword_grow) s.kind = layz_sizing_grow;
    s.min = kui__px(min, 0.0f) > 0.0f ? kui__px(min, 0.0f) : 0.0f;
    s.max = kui__px(max, 0.0f) > 0.0f ? kui__px(max, 0.0f) : 0.0f;
    return s;
}

static layz_align kui__align(const kui_value * const v)
{
    if (v->unit != kui_unit_keyword) return layz_align_start;
    switch (v->keyword)
    {
        case kui_keyword_center: return layz_align_center;
        case kui_keyword_end: return layz_align_end;
        case kui_keyword_space_between: return layz_align_space_between;
        case kui_keyword_space_around: return layz_align_space_around;
        case kui_keyword_space_evenly: return layz_align_space_evenly;
        case kui_keyword_stretch: return layz_align_stretch;
        case kui_keyword_baseline: return layz_align_baseline;
        default: return layz_align_start;
    }
}

// along an axis, an absolute element's place: its start or end (start
// winning) from its parent's, a percent of its parent (0, 50 or 100%, the
// nearest of them, and calc's pixels) and pixels; translate (0, -50% or
// -100% of its own size, and pixels) moving it
static void kui__position_axis(const kui_value * const start, const kui_value * const end, const kui_value * const translate,
    kvg_u32 * const self, kvg_u32 * const target, float * const offset)
{
    const kvg_bool from_end = end->unit != kui_unit_none && start->unit == kui_unit_none;
    const kui_value * const v = from_end ? end : start;
    float f = 0.0f, px = 0.0f;
    if (v->unit == kui_unit_percent) f = v->number, px = v->offset;
    else px = kui__px(v, 0.0f);
    if (from_end) f = 1.0f - f, px = -px;
    float own = from_end ? 1.0f : 0.0f;
    if (translate->unit == kui_unit_percent) own -= translate->number, px += translate->offset;
    else px += kui__px(translate, 0.0f);
    *target = f < 0.25f ? 0u : f < 0.75f ? 1u : 2u;
    *self = own < 0.25f ? 0u : own < 0.75f ? 1u : 2u;
    *offset = px;
}

// a style's values of a group (n of them)
static float * kui__group(kui__style * const s, const kvg_u32 g, kvg_u32 * const n)
{
    *n = 4u;
    switch (g)
    {
        case kui__group_background: return s->background.c;
        case kui__group_color: return s->color.c;
        case kui__group_border_color: return s->border_color.c;
        case kui__group_shadow_color: return s->shadow_color.c;
        case kui__group_border_width: *n = 1u; return &s->border_width;
        case kui__group_radius: return s->radii;
        case kui__group_shadow: *n = 3u; return s->shadow;
        case kui__group_width: *n = 3u; return s->size[0];
        case kui__group_height: *n = 3u; return s->size[1];
        case kui__group_transform: *n = 1u; return &s->transform_t;
        default: *n = 1u; return &s->opacity;
    }
}

// an ease's name: CSS's (linear, ease, ease-in, ease-out, ease-in-out) or
// animz's (quad, cubic, quart, quint, sin, expo, circ, back, elastic,
// bounce, each -in, -out or -in-out)
static kvg_bool kui__ease(const char * const t, const kvg_size n, animz_u16 * const ease)
{
    static const struct { const char * name; animz_u16 ease; } css[] = {
        { "linear", animz_builtin_ease_linear }, { "ease", animz_builtin_ease_cubic_out },
        { "ease-in", animz_builtin_ease_cubic_in }, { "ease-out", animz_builtin_ease_cubic_out },
        { "ease-in-out", animz_builtin_ease_cubic_inout },
    };
    for (kvg_size i = 0; i < sizeof(css) / sizeof(css[0]); i++)
    {
        if (kui__word_is(t, n, css[i].name)) return *ease = css[i].ease, kvg_true;
    }
    static const char * const curves[] = { "quad", "cubic", "quart", "quint", "sin", "expo", "circ", "back", "elastic", "bounce" };
    static const char * const ends[] = { "-in", "-out", "-in-out" };
    for (kvg_size c = 0; c < sizeof(curves) / sizeof(curves[0]); c++)
    {
        const kvg_size cn = KVG_STRLEN(curves[c]);
        if (n <= cn || kui__strncmp(t, curves[c], cn) != 0) continue;
        for (kvg_size e = 0; e < 3; e++)
        {
            if (kui__word_is(t + cn, n - cn, ends[e])) return *ease = (animz_u16)(animz_builtin_ease_quad_in + 3u * c + e), kvg_true;
        }
    }
    return kvg_false;
}

// a transition's text ("background 0.2s, opacity 300ms linear", "all
// 0.15s back-out") into the style's durations and eases
static void kui__parse_transition(const char * p, kui__style * const s)
{
    for (kvg_u32 g = 0; g <= kui__groups; g++) s->transition[g] = 0.0f, s->ease[g] = animz_builtin_ease_cubic_out;
    if (p == NULL) return;
    const char * const end = p + KVG_STRLEN(p);
    while (p < end)
    {
        const char * item_end = p;
        while (item_end < end && *item_end != ',') item_end++;
        kvg_u32 groups = 0u;
        float duration = 0.0f;
        animz_u16 ease = animz_builtin_ease_cubic_out;
        const char * t;
        kvg_size tn;
        for (const char * q = p; kui__token(&q, item_end, &t, &tn);)
        {
            const char * after;
            const float number = (t[0] >= '0' && t[0] <= '9') || t[0] == '.' ? kui__number(t, t + tn, &after) : 0.0f;
            if ((t[0] >= '0' && t[0] <= '9') || t[0] == '.')
            {
                if (after != NULL && kui__word_is(after, (kvg_size)(t + tn - after), "s")) duration = number;
                else if (after != NULL && kui__word_is(after, (kvg_size)(t + tn - after), "ms")) duration = number * 0.001f;
            }
            else if (kui__ease(t, tn, &ease)) continue;
            else if (kui__word_is(t, tn, "all")) groups = (1u << kui__groups) - 1u;
            else if (kui__word_is(t, tn, "background") || kui__word_is(t, tn, "background-color")) groups |= 1u << kui__group_background;
            else if (kui__word_is(t, tn, "color")) groups |= 1u << kui__group_color;
            else if (kui__word_is(t, tn, "border-color")) groups |= 1u << kui__group_border_color;
            else if (kui__word_is(t, tn, "border-width")) groups |= 1u << kui__group_border_width;
            else if (kui__word_is(t, tn, "border")) groups |= 1u << kui__group_border_color | 1u << kui__group_border_width;
            else if (kui__word_is(t, tn, "border-radius")) groups |= 1u << kui__group_radius;
            else if (kui__word_is(t, tn, "box-shadow")) groups |= 1u << kui__group_shadow | 1u << kui__group_shadow_color;
            else if (kui__word_is(t, tn, "opacity")) groups |= 1u << kui__group_opacity;
            else if (kui__word_is(t, tn, "width")) groups |= 1u << kui__group_width;
            else if (kui__word_is(t, tn, "height")) groups |= 1u << kui__group_height;
            else if (kui__word_is(t, tn, "layout")) groups |= 1u << kui__group_layout;
            else if (kui__word_is(t, tn, "transform")) groups |= 1u << kui__group_transform;
        }
        // (a duration alone: everything)
        if (groups == 0u && duration > 0.0f) groups = (1u << kui__groups) - 1u;
        for (kvg_u32 g = 0; g <= kui__groups; g++)
        {
            if ((groups & 1u << g) == 0u) continue;
            s->transition[g] = duration;
            s->ease[g] = ease;
        }
        p = item_end + 1;
    }
}

// a transition (of group g) started: from where it's shown to its target,
// over duration (s), as far in as elapsed (ms); an animz tween writing its
// value into the element (the last one of g stopped)
static void kui__start(kui * const ui, kui__element * const e, const kvg_u32 g, const float * const from, const float * const to,
    const kvg_u32 n, const float duration, const animz_u16 ease, const animz_u64 elapsed)
{
    if ((e->animating & 1u << g) != 0u) animz_stop(ui->animz, e->anim_id[g]);
    e->animating &= ~(1u << g);
    const animz_u64 ms = (animz_u64)(duration * 1000.0f + 0.5f);
    if (ms == 0u) return;
    float values[8] = { 0 };
    for (kvg_u32 i = 0; i < n; i++) values[i] = from[i], values[4 + i] = to[i], e->anim_value[g][i] = from[i];
    animz_u64 id;
    const animz_tween tween = {
        .elapsed = elapsed < ms ? elapsed : ms, .duration = ms, .values = values,
        .tag = (animz_u64)(mems_ptr)e->anim_value[g], .pool_id = ui->pool, .ease = ease,
    };
    // (no room for it: shown at its target at once)
    if (animz_run_tween(ui->animz, &tween, &id) != animz_ok) return;
    e->anim_id[g] = id;
    e->anim_end[g] = ui->clock_ms + ms - tween.elapsed;
    e->animating |= 1u << g;
}

// an element's transitions stopped (destroyed, or hidden)
static void kui__stop_all(kui * const ui, kui__element * const e)
{
    for (kvg_u32 g = 0; g <= kui__groups; g++) if ((e->animating & 1u << g) != 0u) animz_stop(ui->animz, e->anim_id[g]);
    e->animating = 0u;
}

// an element's style worked out: what changed transitions (from what's
// shown) where it has a transition, else shows at once
static void kui__start_transitions(kui * const ui, kui__element * const e, kui__style * const old)
{
    for (kvg_u32 g = 0; g < kui__groups; g++)
    {
        kvg_u32 n;
        float * const was = kui__group(old, g, &n);
        float * const now = kui__group(&e->style, g, &n);
        float * const shown = kui__group(&e->shown, g, &n);
        kvg_bool changed = kvg_false;
        for (kvg_u32 i = 0; i < n; i++) changed = changed || was[i] != now[i];
        // (a transform: its text changed, from 0 (what was shown) to 1)
        if (g == kui__group_transform)
        {
            changed = old->transform != e->style.transform;
            if (changed && e->style.transition[g] > 0.0f && e->styled)
            {
                const float zero = 0.0f, one = 1.0f;
                kui__start(ui, e, g, &zero, &one, 1u, e->style.transition[g], e->style.ease[g], 0u);
            }
            else if (!(e->style.transition[g] > 0.0f) || !e->styled)
            {
                if ((e->animating & 1u << g) != 0u) animz_stop(ui->animz, e->anim_id[g]);
                e->animating &= ~(1u << g);
            }
            continue;
        }
        // (sizes: between values of one kind, fixed or percent, as CSS)
        const kvg_bool size = g == kui__group_width || g == kui__group_height;
        const kvg_u32 kind = size ? e->style.size_kind[g - kui__group_width] : 0u;
        const kvg_bool sizes_tween = !size || (old->size_kind[g - kui__group_width] == kind &&
            (kind == layz_sizing_fixed || kind == layz_sizing_percent));
        if (!(e->style.transition[g] > 0.0f) || !e->styled || !sizes_tween)
        {
            if ((e->animating & 1u << g) != 0u) animz_stop(ui->animz, e->anim_id[g]);
            e->animating &= ~(1u << g);
            continue;
        }
        if (changed) kui__start(ui, e, g, shown, now, n, e->style.transition[g], e->style.ease[g], 0u);
    }
}

static kui__element * kui__next(kui__element * root, kui__element * e, kvg_bool descend);

// what's shown: the style, its transitions' values where they're running;
// opacities with parents'; sizes into the nodes
static void kui__animate(kui * const ui)
{
    ui->animating = 0u;
    kui__element * const root = ui->root;
    for (kui__element * e = root; e != NULL;)
    {
        e->shown = e->style;
        for (kvg_u32 g = 0; g < kui__groups && e->animating != 0u; g++)
        {
            if ((e->animating & 1u << g) == 0u) continue;
            if (ui->clock_ms >= e->anim_end[g])
            {
                e->animating &= ~(1u << g);
                continue;
            }
            kvg_u32 n;
            float * const out = kui__group(&e->shown, g, &n);
            for (kvg_u32 i = 0; i < n; i++) out[i] = e->anim_value[g][i];
        }
        if ((e->animating & ((1u << kui__groups) - 1u)) != 0u) ui->animating++;
        e->alpha = e->shown.opacity * (e->parent != NULL ? e->parent->alpha : 1.0f);
        const kui__style * const z = &e->shown;
        e->node.width = (layz_sizing){ .kind = z->size_kind[0], .value = z->size[0][0], .min = z->size[0][1], .max = z->size[0][2] };
        e->node.height = (layz_sizing){ .kind = z->size_kind[1], .value = z->size[1][0], .min = z->size[1][1], .max = z->size[1][2] };
        if (e->parent != NULL && e->parent->picker == e)
        {
            // (a picker at least as wide as its select, as laid out last)
            const float w = e->parent->node.bounds.max.x - e->parent->node.bounds.min.x;
            if (w > e->node.width.min) e->node.width.min = w;
        }
        e = kui__next(root, e, kvg_true);
    }
}

// an element's style: its rules' declarations (specificity, then order),
// mix-blend-mode's name as koivg's mix (normal: unknown or NULL)
static kvg_u32 kui__mix_mode(const char * const name)
{
    static const char * const names[] = {
        "normal", "multiply", "screen", "overlay", "darken", "lighten", "color-dodge", "color-burn", "hard-light", "soft-light",
        "difference", "exclusion", "hue", "saturation", "color", "luminosity",
    };
    if (name == NULL) return kvg_mix_normal;
    for (kvg_u32 i = 0; i < sizeof(names) / sizeof(names[0]); i++) if (kui__word_is(name, KVG_STRLEN(name), names[i])) return i;
    return kvg_mix_normal;
}

// its inline ones, inherited where unset, into its layz node and style
// a grid's track: <px> | <number> | <percent> | <n>fr | auto | min-content |
// max-content | minmax(<min>, <max>) (min: px or auto; max: px, fr,
// percent or auto)
static kvg_bool kui__track(const char * s, kvg_size n, layz_track * const t)
{
    while (n > 0u && kui__space(*s)) s++, n--;
    while (n > 0u && kui__space(s[n - 1u])) n--;
    KVG_MEMSET(t, 0, sizeof(*t));
    if (n == 0u) return kvg_false;
    if (n > 8u && kui__strncmp(s, "minmax(", 7) == 0 && s[n - 1u] == ')')
    {
        const char * const in = s + 7;
        const kvg_size in_n = n - 8u;
        kvg_size comma = 0;
        while (comma < in_n && in[comma] != ',') comma++;
        if (comma == in_n) return kvg_false;
        layz_track lo, hi;
        if (!kui__track(in, comma, &lo) || !kui__track(in + comma + 1u, in_n - comma - 1u, &hi)) return kvg_false;
        *t = hi;
        if (hi.kind == layz_track_fixed) t->kind = layz_track_auto, t->max = hi.value;
        t->min = lo.kind == layz_track_fixed ? lo.value : 0.0f;
        return kvg_true;
    }
    if (kui__word_is(s, n, "auto") || kui__word_is(s, n, "min-content") || kui__word_is(s, n, "max-content"))
    {
        t->kind = layz_track_auto;
        return kvg_true;
    }
    const char * after = NULL;
    const float v = kui__number(s, s + n, &after);
    if (after == NULL || !(v >= 0.0f)) return kvg_false;
    const kvg_size unit = (kvg_size)(s + n - after);
    if (unit == 0u || kui__word_is(after, unit, "px")) t->kind = layz_track_fixed, t->value = v;
    else if (kui__word_is(after, unit, "%")) t->kind = layz_track_percent, t->value = v / 100.0f;
    else if (kui__word_is(after, unit, "fr")) t->kind = layz_track_fr, t->value = v;
    else return kvg_false;
    return kvg_true;
}

// a track list (tracks and repeat(<count>, <tracks>)) into *out (grown);
// one repeat(auto-fill | auto-fit, <tracks>), into g's (its columns', or
// rows' with rows; NULL: none taken)
static kvg_bool kui__tracks(kui * const ui, const char * s, const char * const end, layz_track ** const out, kvg_u32 * const n, kvg_u32 * const cap,
    layz_grid * const g, const kvg_bool rows)
{
    while (s < end)
    {
        while (s < end && kui__space(*s)) s++;
        if (s >= end) break;
        // a token: to a space outside parentheses
        const char * t = s;
        int depth = 0;
        while (t < end && (depth > 0 || !kui__space(*t)))
        {
            if (*t == '(') depth++;
            else if (*t == ')') depth--;
            t++;
        }
        const kvg_size tn = (kvg_size)(t - s);
        if (tn > 8u && kui__strncmp(s, "repeat(", 7) == 0 && s[tn - 1u] == ')')
        {
            const char * const in = s + 7, * const in_end = s + tn - 1u;
            const char * comma = in;
            while (comma < in_end && *comma != ',') comma++;
            const char * after = NULL;
            const char * c0 = in;
            while (c0 < comma && kui__space(*c0)) c0++;
            const char * c1 = comma;
            while (c1 > c0 && kui__space(c1[-1])) c1--;
            const kvg_bool fill = kui__word_is(c0, (kvg_size)(c1 - c0), "auto-fill"), fit = kui__word_is(c0, (kvg_size)(c1 - c0), "auto-fit");
            if (fill || fit)
            {
                // (its tracks once: layz repeats them as many times as fit)
                if (g == NULL || (rows ? g->row_repeat_n : g->repeat_n) > 0u || comma == in_end) return kvg_false;
                const kvg_u32 first = *n;
                if (!kui__tracks(ui, comma + 1, in_end, out, n, cap, NULL, kvg_false)) return kvg_false;
                if (rows) g->row_repeat_at = first, g->row_repeat_n = *n - first, g->row_repeat_fit = fit;
                else g->repeat_at = first, g->repeat_n = *n - first, g->repeat_fit = fit;
                s = t;
                continue;
            }
            const float count = kui__number(in, comma, &after);
            if (comma == in_end || after == NULL || !(count >= 1.0f) || count > 1000.0f) return kvg_false;
            const kvg_u32 first = *n;
            if (!kui__tracks(ui, comma + 1, in_end, out, n, cap, NULL, kvg_false)) return kvg_false;
            const kvg_u32 one = *n - first;
            for (kvg_u32 r = 1; r < (kvg_u32)count; r++)
            {
                if (!kui__grow(ui, (void **)out, cap, *n + one, sizeof(layz_track))) return kvg_false;
                for (kvg_u32 i = 0; i < one; i++) (*out)[(*n)++] = (*out)[first + i];
            }
        }
        else
        {
            layz_track track;
            if (!kui__track(s, tn, &track)) return kvg_false;
            if (!kui__grow(ui, (void **)out, cap, *n + 1u, sizeof(layz_track))) return kvg_false;
            (*out)[(*n)++] = track;
        }
        s = t;
    }
    return kvg_true;
}

static kvg_bool kui__angle(const char * s, kvg_size n, float * out);

// (4x4 matrices, column by column as CSS's: a times b into a)
static void kui__mat4_mul(float * const a, const float * const b)
{
    float r[16];
    for (int c = 0; c < 4; c++)
        for (int row = 0; row < 4; row++)
            r[c * 4 + row] = a[row] * b[c * 4] + a[4 + row] * b[c * 4 + 1] + a[8 + row] * b[c * 4 + 2] + a[12 + row] * b[c * 4 + 3];
    KVG_MEMCPY(a, r, sizeof(r));
}

static void kui__mat4_identity(float * const m)
{
    KVG_MEMSET(m, 0, 16u * sizeof(float));
    m[0] = m[5] = m[10] = m[15] = 1.0f;
}

// transform functions' kinds
enum
{
    kui__tf_translate, kui__tf_translate_x, kui__tf_translate_y, kui__tf_translate_z, kui__tf_translate_3d,
    kui__tf_scale, kui__tf_scale_x, kui__tf_scale_y, kui__tf_scale_z, kui__tf_scale_3d,
    kui__tf_rotate, kui__tf_rotate_x, kui__tf_rotate_y, kui__tf_rotate_3d,
    kui__tf_skew, kui__tf_skew_x, kui__tf_skew_y, kui__tf_matrix, kui__tf_matrix_3d, kui__tf_perspective,
};

// A transform's functions (CSS's) as written, into out (grown; its count
// in n): translate(x[, y]), translateX/Y/Z, translate3d, scale(x[, y]),
// scaleX/Y/Z, scale3d, rotate (rotateZ), rotateX/Y, rotate3d(x, y, z,
// angle), skew(x[, y]), skewX/Y, matrix(a..f), matrix3d(16),
// perspective(d); lengths pixels or (translate's x and y) percents of its
// box, angles deg, rad, grad or turn. kvg_false: none, or one it can't read
static kvg_bool kui__transform_list(kui * const ui, const char * s, kui__tf ** const out, kvg_u32 * const n, kvg_u32 * const cap)
{
    static const struct { const char * name; kvg_u8 fn, lo, hi; } fns[] = {
        { "translate", kui__tf_translate, 1, 2 }, { "translateX", kui__tf_translate_x, 1, 1 }, { "translateY", kui__tf_translate_y, 1, 1 },
        { "translateZ", kui__tf_translate_z, 1, 1 }, { "translate3d", kui__tf_translate_3d, 3, 3 },
        { "scale", kui__tf_scale, 1, 2 }, { "scaleX", kui__tf_scale_x, 1, 1 }, { "scaleY", kui__tf_scale_y, 1, 1 },
        { "scaleZ", kui__tf_scale_z, 1, 1 }, { "scale3d", kui__tf_scale_3d, 3, 3 },
        { "rotate", kui__tf_rotate, 1, 1 }, { "rotateZ", kui__tf_rotate, 1, 1 }, { "rotateX", kui__tf_rotate_x, 1, 1 },
        { "rotateY", kui__tf_rotate_y, 1, 1 }, { "rotate3d", kui__tf_rotate_3d, 4, 4 },
        { "skew", kui__tf_skew, 1, 2 }, { "skewX", kui__tf_skew_x, 1, 1 }, { "skewY", kui__tf_skew_y, 1, 1 },
        { "matrix", kui__tf_matrix, 6, 6 }, { "matrix3d", kui__tf_matrix_3d, 16, 16 }, { "perspective", kui__tf_perspective, 1, 1 },
    };
    *n = 0;
    for (;;)
    {
        while (*s != '\0' && (kui__space(*s) || *s == ',')) s++;
        if (*s == '\0') return *n > 0u;
        const char * const name = s;
        while (*s != '\0' && *s != '(') s++;
        if (*s != '(') return kvg_false;
        const kvg_size name_n = (kvg_size)(s - name);
        const char * const args = ++s;
        while (*s != '\0' && *s != ')') s++;
        if (*s != ')') return kvg_false;
        const char * const args_end = s++;
        kvg_size f = 0;
        while (f < sizeof(fns) / sizeof(fns[0]) && !kui__word_is(name, name_n, fns[f].name)) f++;
        if (f == sizeof(fns) / sizeof(fns[0])) return kvg_false;
        kui__tf tf;
        KVG_MEMSET(&tf, 0, sizeof(tf));
        tf.fn = fns[f].fn;
        for (const char * q = args; q < args_end;)
        {
            while (q < args_end && (kui__space(*q) || *q == ',')) q++;
            if (q >= args_end) break;
            if (tf.n >= 16u) return kvg_false;
            const char * const t = q;
            while (q < args_end && !kui__space(*q) && *q != ',') q++;
            const kvg_size tn = (kvg_size)(q - t);
            const char * after;
            float v = kui__number(t, t + tn, &after);
            if (after == NULL) return kvg_false;
            const kvg_size rest = (kvg_size)(t + tn - after);
            if (rest == 1u && *after == '%')
            {
                // (a translate's x or y: of its box)
                const kvg_bool lengthy = tf.fn == kui__tf_translate || tf.fn == kui__tf_translate_x || tf.fn == kui__tf_translate_y ||
                    (tf.fn == kui__tf_translate_3d && tf.n < 2u);
                if (!lengthy) return kvg_false;
                tf.pct |= (kvg_u16)(1u << tf.n);
            }
            else if (rest > 0u && !kui__word_is(after, rest, "px") && !kui__angle(t, tn, &v)) return kvg_false;
            tf.a[tf.n++] = v;
        }
        if (tf.n < fns[f].lo || tf.n > fns[f].hi) return kvg_false;
        if (!kui__grow(ui, (void **)out, cap, *n + 1u, sizeof(kui__tf))) return kvg_false;
        (*out)[(*n)++] = tf;
    }
}

// a transform function's matrix (column by column) in a box w by h (its
// percents': a translateY's of its height, a translate's second too; the
// rest of its width)
static void kui__tf_to_matrix(const kui__tf * const tf, const float w, const float h, float * const f)
{
    kui__mat4_identity(f);
    float a[16];
    for (kvg_u32 i = 0; i < 16u; i++)
    {
        const float of = tf->fn == kui__tf_translate_y || i == 1u ? h : w;
        a[i] = i < tf->n && (tf->pct & 1u << i) != 0u ? tf->a[i] * 0.01f * of : tf->a[i];
    }
    switch (tf->fn)
    {
        case kui__tf_translate: f[12] = a[0], f[13] = tf->n == 2u ? a[1] : 0.0f; break;
        case kui__tf_translate_x: f[12] = a[0]; break;
        case kui__tf_translate_y: f[13] = a[0]; break;
        case kui__tf_translate_z: f[14] = a[0]; break;
        case kui__tf_translate_3d: f[12] = a[0], f[13] = a[1], f[14] = a[2]; break;
        case kui__tf_scale: f[0] = a[0], f[5] = tf->n == 2u ? a[1] : a[0]; break;
        case kui__tf_scale_x: f[0] = a[0]; break;
        case kui__tf_scale_y: f[5] = a[0]; break;
        case kui__tf_scale_z: f[10] = a[0]; break;
        case kui__tf_scale_3d: f[0] = a[0], f[5] = a[1], f[10] = a[2]; break;
        case kui__tf_rotate: { const float c = cosf(a[0]), si = sinf(a[0]); f[0] = c, f[1] = si, f[4] = -si, f[5] = c; break; }
        case kui__tf_rotate_x: { const float c = cosf(a[0]), si = sinf(a[0]); f[5] = c, f[6] = si, f[9] = -si, f[10] = c; break; }
        case kui__tf_rotate_y: { const float c = cosf(a[0]), si = sinf(a[0]); f[0] = c, f[2] = -si, f[8] = si, f[10] = c; break; }
        case kui__tf_rotate_3d:
        {
            const float len = sqrtf(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
            if (!(len > 0.0f)) break;
            const float x = a[0] / len, y = a[1] / len, z = a[2] / len, c = cosf(a[3]), si = sinf(a[3]), t = 1.0f - c;
            f[0] = 1.0f + t * (x * x - 1.0f), f[1] = z * si + x * y * t, f[2] = -y * si + x * z * t;
            f[4] = -z * si + x * y * t, f[5] = 1.0f + t * (y * y - 1.0f), f[6] = x * si + y * z * t;
            f[8] = y * si + x * z * t, f[9] = -x * si + y * z * t, f[10] = 1.0f + t * (z * z - 1.0f);
            break;
        }
        case kui__tf_skew: f[4] = tanf(a[0]), f[1] = tf->n == 2u ? tanf(a[1]) : 0.0f; break;
        case kui__tf_skew_x: f[4] = tanf(a[0]); break;
        case kui__tf_skew_y: f[1] = tanf(a[0]); break;
        case kui__tf_matrix: f[0] = a[0], f[1] = a[1], f[4] = a[2], f[5] = a[3], f[12] = a[4], f[13] = a[5]; break;
        case kui__tf_matrix_3d: KVG_MEMCPY(f, a, sizeof(a)); break;
        default: if (a[0] > 0.0f) f[11] = -1.0f / a[0]; break;
    }
}

// a transform's functions applied left to right, into m
static void kui__tfs_matrix(const kui__tf * const tfs, const kvg_u32 n, const float w, const float h, float * const m)
{
    kui__mat4_identity(m);
    for (kvg_u32 i = 0; i < n; i++)
    {
        float f[16];
        kui__tf_to_matrix(&tfs[i], w, h, f);
        kui__mat4_mul(m, f);
    }
}

// (a transform function doing nothing, of tf's kind: for none, matched
// against a list)
static kui__tf kui__tf_identity(const kui__tf * const tf)
{
    kui__tf r;
    KVG_MEMSET(&r, 0, sizeof(r));
    r.fn = tf->fn, r.n = tf->n, r.pct = tf->pct;
    const kvg_bool scale = tf->fn >= kui__tf_scale && tf->fn <= kui__tf_scale_3d;
    for (kvg_u32 i = 0; i < tf->n; i++) r.a[i] = scale ? 1.0f : 0.0f;
    // (rotate3d's axis kept, its angle 0)
    if (tf->fn == kui__tf_rotate_3d) r.a[0] = tf->a[0], r.a[1] = tf->a[1], r.a[2] = tf->a[2];
    return r;
}

// A 4x4 (column by column) as CSS decomposes it: its translation, scale,
// skew (xy, xz, yz), perspective and rotation (a quaternion)
typedef struct kui__parts
{
    float translate[3], scale[3], skew[3], perspective[4], quat[4];
} kui__parts;

static kvg_bool kui__invert4(const float * const m, float * const out)
{
    float inv[16];
    inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
    inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
    inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
    const float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (!(det > 1e-12f || det < -1e-12f)) return kvg_false;
    for (int i = 0; i < 16; i++) out[i] = inv[i] / det;
    return kvg_true;
}

// (m[col][row] = m[col * 4 + row], as CSS's pseudo-code's matrix[i][j];
// kvg_false: it can't be)
static kvg_bool kui__decompose(const float * const in, kui__parts * const d)
{
    if (!(in[15] > 1e-12f || in[15] < -1e-12f)) return kvg_false;
    float m[16];
    for (int i = 0; i < 16; i++) m[i] = in[i] / in[15];
    float pm[16];
    KVG_MEMCPY(pm, m, sizeof(pm));
    pm[3] = pm[7] = pm[11] = 0.0f, pm[15] = 1.0f;
    float inv[16];
    if (!kui__invert4(pm, inv)) return kvg_false;
    if (m[3] != 0.0f || m[7] != 0.0f || m[11] != 0.0f)
    {
        // (rhs times the inverse's transpose)
        const float rhs[4] = { m[3], m[7], m[11], m[15] };
        for (int i = 0; i < 4; i++) d->perspective[i] = rhs[0] * inv[i * 4] + rhs[1] * inv[i * 4 + 1] + rhs[2] * inv[i * 4 + 2] + rhs[3] * inv[i * 4 + 3];
    }
    else d->perspective[0] = d->perspective[1] = d->perspective[2] = 0.0f, d->perspective[3] = 1.0f;
    d->translate[0] = m[12], d->translate[1] = m[13], d->translate[2] = m[14];
    float row[3][3];
    for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) row[i][j] = m[i * 4 + j];
    #define KUI__LEN(v) sqrtf((v)[0] * (v)[0] + (v)[1] * (v)[1] + (v)[2] * (v)[2])
    #define KUI__DOT(a, b) ((a)[0] * (b)[0] + (a)[1] * (b)[1] + (a)[2] * (b)[2])
    d->scale[0] = KUI__LEN(row[0]);
    if (!(d->scale[0] > 0.0f)) return kvg_false;
    for (int j = 0; j < 3; j++) row[0][j] /= d->scale[0];
    d->skew[0] = KUI__DOT(row[0], row[1]);
    for (int j = 0; j < 3; j++) row[1][j] -= d->skew[0] * row[0][j];
    d->scale[1] = KUI__LEN(row[1]);
    if (!(d->scale[1] > 0.0f)) return kvg_false;
    for (int j = 0; j < 3; j++) row[1][j] /= d->scale[1];
    d->skew[0] /= d->scale[1];
    d->skew[1] = KUI__DOT(row[0], row[2]);
    for (int j = 0; j < 3; j++) row[2][j] -= d->skew[1] * row[0][j];
    d->skew[2] = KUI__DOT(row[1], row[2]);
    for (int j = 0; j < 3; j++) row[2][j] -= d->skew[2] * row[1][j];
    d->scale[2] = KUI__LEN(row[2]);
    if (!(d->scale[2] > 0.0f)) return kvg_false;
    for (int j = 0; j < 3; j++) row[2][j] /= d->scale[2];
    d->skew[1] /= d->scale[2];
    d->skew[2] /= d->scale[2];
    // (a mirror: its scales and rows negated)
    const float cross[3] = { row[1][1] * row[2][2] - row[1][2] * row[2][1], row[1][2] * row[2][0] - row[1][0] * row[2][2],
        row[1][0] * row[2][1] - row[1][1] * row[2][0] };
    if (KUI__DOT(row[0], cross) < 0.0f)
    {
        for (int i = 0; i < 3; i++)
        {
            d->scale[i] = -d->scale[i];
            for (int j = 0; j < 3; j++) row[i][j] = -row[i][j];
        }
    }
    #undef KUI__LEN
    #undef KUI__DOT
    // its rotation's quaternion (Shepperd's: from its largest diagonal
    // term, steady at half turns, where CSS's signs are ambiguous); M(i, j)
    // row i, column j: row[j][i]
    #define KUI__M(i, j) row[j][i]
    #define KUI__POS(v) ((v) > 1e-12f ? (v) : 1e-12f)
    const float tr = KUI__M(0, 0) + KUI__M(1, 1) + KUI__M(2, 2);
    float * const q = d->quat;
    if (tr > 0.0f)
    {
        const float k = 2.0f * sqrtf(tr + 1.0f);
        q[3] = 0.25f * k, q[0] = (KUI__M(2, 1) - KUI__M(1, 2)) / k, q[1] = (KUI__M(0, 2) - KUI__M(2, 0)) / k, q[2] = (KUI__M(1, 0) - KUI__M(0, 1)) / k;
    }
    else if (KUI__M(0, 0) > KUI__M(1, 1) && KUI__M(0, 0) > KUI__M(2, 2))
    {
        const float k = 2.0f * sqrtf(KUI__POS(1.0f + KUI__M(0, 0) - KUI__M(1, 1) - KUI__M(2, 2)));
        q[3] = (KUI__M(2, 1) - KUI__M(1, 2)) / k, q[0] = 0.25f * k, q[1] = (KUI__M(0, 1) + KUI__M(1, 0)) / k, q[2] = (KUI__M(0, 2) + KUI__M(2, 0)) / k;
    }
    else if (KUI__M(1, 1) > KUI__M(2, 2))
    {
        const float k = 2.0f * sqrtf(KUI__POS(1.0f + KUI__M(1, 1) - KUI__M(0, 0) - KUI__M(2, 2)));
        q[3] = (KUI__M(0, 2) - KUI__M(2, 0)) / k, q[0] = (KUI__M(0, 1) + KUI__M(1, 0)) / k, q[1] = 0.25f * k, q[2] = (KUI__M(1, 2) + KUI__M(2, 1)) / k;
    }
    else
    {
        const float k = 2.0f * sqrtf(KUI__POS(1.0f + KUI__M(2, 2) - KUI__M(0, 0) - KUI__M(1, 1)));
        q[3] = (KUI__M(1, 0) - KUI__M(0, 1)) / k, q[0] = (KUI__M(0, 2) + KUI__M(2, 0)) / k, q[1] = (KUI__M(1, 2) + KUI__M(2, 1)) / k, q[2] = 0.25f * k;
    }
    #undef KUI__M
    #undef KUI__POS
    return kvg_true;
}

// (parts back into a 4x4, column by column: perspective, translation,
// rotation, skews, scale, as CSS's pseudo-code)
static void kui__recompose(const kui__parts * const d, float * const m)
{
    kui__mat4_identity(m);
    for (int i = 0; i < 4; i++) m[i * 4 + 3] = d->perspective[i];
    for (int i = 0; i < 4; i++) for (int j = 0; j < 3; j++) m[3 * 4 + i] += d->translate[j] * m[j * 4 + i];
    const float x = d->quat[0], y = d->quat[1], z = d->quat[2], w = d->quat[3];
    float r[16];
    kui__mat4_identity(r);
    r[0] = 1.0f - 2.0f * (y * y + z * z), r[1] = 2.0f * (x * y + z * w), r[2] = 2.0f * (x * z - y * w);
    r[4] = 2.0f * (x * y - z * w), r[5] = 1.0f - 2.0f * (x * x + z * z), r[6] = 2.0f * (y * z + x * w);
    r[8] = 2.0f * (x * z + y * w), r[9] = 2.0f * (y * z - x * w), r[10] = 1.0f - 2.0f * (x * x + y * y);
    kui__mat4_mul(m, r);
    float t[16];
    if (d->skew[2] != 0.0f) { kui__mat4_identity(t); t[9] = d->skew[2]; kui__mat4_mul(m, t); }
    if (d->skew[1] != 0.0f) { kui__mat4_identity(t); t[8] = d->skew[1]; kui__mat4_mul(m, t); }
    if (d->skew[0] != 0.0f) { kui__mat4_identity(t); t[4] = d->skew[0]; kui__mat4_mul(m, t); }
    for (int i = 0; i < 3; i++) for (int j = 0; j < 4; j++) m[i * 4 + j] *= d->scale[i];
}

// two 4x4s between (p: 0 a, 1 b), by their parts (the rotation's
// quaternions slerped); one not decomposable: a until halfway, then b
static void kui__matrix_between(const float * const a, const float * const b, const float p, float * const m)
{
    kui__parts x, y;
    if (!kui__decompose(a, &x) || !kui__decompose(b, &y))
    {
        KVG_MEMCPY(m, p < 0.5f ? a : b, 16u * sizeof(float));
        return;
    }
    kui__parts r;
    for (int i = 0; i < 3; i++)
    {
        r.translate[i] = x.translate[i] + (y.translate[i] - x.translate[i]) * p;
        r.scale[i] = x.scale[i] + (y.scale[i] - x.scale[i]) * p;
        r.skew[i] = x.skew[i] + (y.skew[i] - x.skew[i]) * p;
    }
    for (int i = 0; i < 4; i++) r.perspective[i] = x.perspective[i] + (y.perspective[i] - x.perspective[i]) * p;
    float dot = x.quat[0] * y.quat[0] + x.quat[1] * y.quat[1] + x.quat[2] * y.quat[2] + x.quat[3] * y.quat[3];
    dot = dot > 1.0f ? 1.0f : dot < -1.0f ? -1.0f : dot;
    if (dot > 0.99999f || dot < -0.99999f) for (int i = 0; i < 4; i++) r.quat[i] = x.quat[i];
    else
    {
        const float theta = acosf(dot), w = sinf(p * theta) / sqrtf(1.0f - dot * dot), c = cosf(p * theta) - dot * w;
        for (int i = 0; i < 4; i++) r.quat[i] = x.quat[i] * c + y.quat[i] * w;
    }
    kui__recompose(&r, m);
}

// A transform between two (p: 0 from, 1 to) in a box w by h: function by
// function when their lists match (the same functions, in order; none
// matching any as doing nothing), else by their matrices' parts
static void kui__tfs_between(const kui__tf * const from, const kvg_u32 from_n, const kui__tf * const to, const kvg_u32 to_n, const float p,
    const float w, const float h, float * const m)
{
    kvg_bool match = from_n == to_n || from_n == 0u || to_n == 0u;
    const kvg_u32 n = from_n > to_n ? from_n : to_n;
    for (kvg_u32 i = 0; i < n && match; i++)
    {
        const kui__tf * const t = i < from_n ? &from[i] : &to[i];
        match = t->fn != kui__tf_matrix && t->fn != kui__tf_matrix_3d && t->fn != kui__tf_perspective &&
            (i >= from_n || i >= to_n || (from[i].fn == to[i].fn && from[i].n == to[i].n && from[i].pct == to[i].pct));
    }
    if (match)
    {
        kui__mat4_identity(m);
        for (kvg_u32 i = 0; i < n; i++)
        {
            const kui__tf a = i < from_n ? from[i] : kui__tf_identity(&to[i]);
            const kui__tf b = i < to_n ? to[i] : kui__tf_identity(&from[i]);
            kui__tf c = a;
            for (kvg_u32 k = 0; k < c.n; k++) c.a[k] = a.a[k] + (b.a[k] - a.a[k]) * p;
            float f[16];
            kui__tf_to_matrix(&c, w, h, f);
            kui__mat4_mul(m, f);
        }
        return;
    }
    float a[16], b[16];
    kui__tfs_matrix(from, from_n, w, h, a);
    kui__tfs_matrix(to, to_n, w, h, b);
    kui__matrix_between(a, b, p, m);
}

// a place in a box (transform-origin's, perspective-origin's): keywords
// (left, center, right; top, center, bottom, in either order), percents or
// pixels (x, then y), one or two (one: the other center). kvg_false: none
// it can read
static kvg_bool kui__origin_parse(const char * s, kui__origin * const out)
{
    kui__origin o;
    KVG_MEMSET(&o, 0, sizeof(o));
    o.v[0] = o.v[1] = 0.5f, o.set = kvg_true;
    kvg_bool set[2] = { kvg_false, kvg_false };
    int n = 0;
    for (; n < 2; n++)
    {
        while (*s != '\0' && kui__space(*s)) s++;
        if (*s == '\0') break;
        const char * const t = s;
        while (*s != '\0' && !kui__space(*s)) s++;
        const kvg_size tn = (kvg_size)(s - t);
        if (kui__word_is(t, tn, "left") || kui__word_is(t, tn, "right")) o.v[0] = t[0] == 'l' ? 0.0f : 1.0f, set[0] = kvg_true;
        else if (kui__word_is(t, tn, "top") || kui__word_is(t, tn, "bottom")) o.v[1] = t[0] == 't' ? 0.0f : 1.0f, set[1] = kvg_true;
        else
        {
            float v = 0.5f;
            kvg_bool px = kvg_false;
            if (!kui__word_is(t, tn, "center"))
            {
                const char * after;
                v = kui__number(t, t + tn, &after);
                if (after == NULL) return kvg_false;
                const kvg_size rest = (kvg_size)(t + tn - after);
                if (rest == 1u && *after == '%') v /= 100.0f;
                else if (rest == 0u || kui__word_is(after, rest, "px")) px = kvg_true;
                else return kvg_false;
            }
            const int axis = set[0] ? 1 : 0;
            o.v[axis] = v, o.px[axis] = px, set[axis] = kvg_true;
        }
    }
    if (n == 0) return kvg_false;
    *out = o;
    return kvg_true;
}

// An element's transform as it's laid out (a translate's percents and its
// origins' pixels in its box), or between the one it transitions from and
// its own: into its node. Whether that changed
static kvg_bool kui__part_pools_init(kui * ui);
static void kui__part_pools_deinit(kui * ui);
static void * kui__part(mems_pool * pool, kvg_size size);

static kvg_bool kui__resolve_transform(kui__element * const e)
{
    layz_node * const n = &e->node;
    const float w = n->layz__.size[0], h = n->layz__.size[1];
    float m[16];
    kvg_bool on = e->tfs_n > 0u;
    if ((e->animating & 1u << kui__group_transform) != 0u)
    {
        const float p = e->shown.transform_t;
        if (e->tf_from_set)
        {
            float to[16];
            kui__tfs_matrix(e->tfs, e->tfs_n, w, h, to);
            kui__matrix_between(e->tf_from_matrix, to, p, m);
        }
        else kui__tfs_between(e->tf_from, e->tf_from_n, e->tfs, e->tfs_n, p, w, h, m);
        on = kvg_true;
    }
    else if (on) kui__tfs_matrix(e->tfs, e->tfs_n, w, h, m);
    const kui__origin * const os[2] = { &e->origin, &e->perspective_origin };
    layz_point at[2];
    for (int i = 0; i < 2; i++)
    {
        at[i].x = os[i]->px[0] ? (w > 0.0f ? os[i]->v[0] / w : 0.0f) : os[i]->v[0];
        at[i].y = os[i]->px[1] ? (h > 0.0f ? os[i]->v[1] / h : 0.0f) : os[i]->v[1];
    }
    layz_transform * const t = e->transform;
    if (t == NULL)
    {
        const kvg_bool changed = n->transform != NULL;
        n->transform = NULL;
        return changed;
    }
    // (its node pointed at its transform when it's needed: turned, a
    // perspective for its children)
    layz_transform * const part = on || t->perspective > 0.0f ? t : NULL;
    kvg_bool changed = part != n->transform || on != t->transformed || e->origin.set != t->origin_set ||
        e->perspective_origin.set != t->perspective_origin_set;
    if (on) changed = changed || KVG_MEMCMP(m, t->matrix, sizeof(m)) != 0;
    if (e->origin.set) changed = changed || at[0].x != t->origin.x || at[0].y != t->origin.y;
    if (e->perspective_origin.set) changed = changed || at[1].x != t->perspective_origin.x || at[1].y != t->perspective_origin.y;
    t->transformed = on;
    if (on) KVG_MEMCPY(t->matrix, m, sizeof(m));
    t->origin_set = e->origin.set, t->origin = at[0];
    t->perspective_origin_set = e->perspective_origin.set, t->perspective_origin = at[1];
    n->transform = part;
    return changed;
}

// one or two numbers (in s: space separated; a percent a fraction when
// fractions, as anchors and pivots are; else pixels), into xy: how many
static kvg_u32 kui__pair(const char * s, const kvg_bool fractions, float * const xy)
{
    kvg_u32 got = 0;
    const char * const end = s + KVG_STRLEN(s);
    while (got < 2u)
    {
        while (s < end && kui__space(*s)) s++;
        if (s >= end) break;
        const char * after;
        float n = kui__number(s, end, &after);
        if (after == NULL) return 0u;
        if (after < end && *after == '%') n = fractions ? n / 100.0f : n, after++;
        else if (end - after >= 2 && after[0] == 'p' && after[1] == 'x') after += 2;
        if (after < end && !kui__space(*after)) return 0u;
        xy[got++] = n;
        s = after;
    }
    return got;
}

// grid-column's or grid-row's: <line> [/ <line>] | span <n> [/ <line>] |
// <line> / span <n> (lines from 1, negative from the end: -1 the last;
// 0: none): its start and end lines, and span (0: 1)
static void kui__grid_lines(const char * const text, int * const start, int * const end_line, layz_u32 * const span)
{
    *start = *end_line = 0;
    *span = 0u;
    if (text == NULL) return;
    const char * const end = text + KVG_STRLEN(text);
    const char * slash = text;
    while (slash < end && *slash != '/') slash++;
    for (int i = 0; i < 2; i++)
    {
        const char * p = i == 0 ? text : slash + 1;
        const char * const e = i == 0 ? slash : end;
        if (p >= e) continue;
        while (p < e && kui__space(*p)) p++;
        kvg_bool spans = kvg_false;
        if (e - p > 4 && kui__strncmp(p, "span", 4) == 0) spans = kvg_true, p += 4;
        while (p < e && kui__space(*p)) p++;
        const char * after = NULL;
        const float v = kui__number(p, e, &after);
        if (after == NULL || v == 0.0f) continue;
        if (spans) { if (v >= 1.0f) *span = (layz_u32)v; }
        else if (i == 0) *start = (int)v;
        else *end_line = (int)v;
    }
}

// grid-template-areas' rows ("a a b" "c . b": names, . none) into g's
// areas (each name's cells' bounds); false: out of memory
static kvg_bool kui__areas(kui * const ui, struct kui__grid * const g, const char * const text)
{
    g->areas_n = 0;
    g->areas_text = text;
    int row = 0;
    for (const char * p = text; p != NULL && *p != '\0';)
    {
        while (*p != '\0' && *p != '"' && *p != '\'') p++;
        if (*p == '\0') break;
        const char quote = *p++;
        int column = 0;
        while (*p != '\0' && *p != quote)
        {
            while (*p != '\0' && *p != quote && kui__space(*p)) p++;
            const char * const w = p;
            while (*p != '\0' && *p != quote && !kui__space(*p)) p++;
            if (p == w) break;
            if (!(p - w == 1 && *w == '.'))
            {
                const char * const name = kui__atom_string(ui, kui__atom_n(ui, w, (kvg_size)(p - w), kvg_true));
                if (name == NULL) return kvg_false;
                kvg_u32 i = 0;
                while (i < g->areas_n && g->areas[i].name != name) i++;
                if (i == g->areas_n)
                {
                    if (!kui__grow(ui, (void **)&g->areas, &g->areas_cap, g->areas_n + 1u, sizeof(*g->areas))) return kvg_false;
                    g->areas[g->areas_n++] = (struct kui__area){ name, column, row, column + 1, row + 1 };
                }
                struct kui__area * const a = &g->areas[i];
                if (column < a->column) a->column = column;
                if (row < a->row) a->row = row;
                if (column + 1 > a->column_end) a->column_end = column + 1;
                if (row + 1 > a->row_end) a->row_end = row + 1;
            }
            column++;
        }
        if (*p == quote) p++;
        row++;
    }
    return kvg_true;
}

static kui_result kui__restyle(kui * const ui, kui__element * const e)
{
    kui_value v[kui_prop_count];
    KVG_MEMSET(v, 0, sizeof(v));
    kvg_u32 n = 0;
    for (kvg_u32 r = 0; r < ui->rules_n; r++)
    {
        if (!kui__matches_from(&ui->rules[r], 0u, e)) continue;
        if (!kui__grow(ui, (void **)&ui->matched, &ui->matched_cap, n + 1u, sizeof(kvg_u32))) return kui_alloc;
        // in order: specificity, then order (an insertion sort: few match)
        kvg_u32 at = n++;
        while (at > 0u)
        {
            const kui__rule * const a = &ui->rules[ui->matched[at - 1u]], * const b = &ui->rules[r];
            if (a->specificity < b->specificity || (a->specificity == b->specificity && a->order < b->order)) break;
            ui->matched[at] = ui->matched[at - 1u];
            at--;
        }
        ui->matched[at] = r;
    }
    for (kvg_u32 m = 0; m < n; m++)
    {
        const kui__rule * const r = &ui->rules[ui->matched[m]];
        for (kvg_u32 d = 0; d < r->decls_n; d++) v[ui->decls[r->decls_at + d].prop] = ui->decls[r->decls_at + d].value;
    }
    for (kvg_u32 d = 0; d < e->inline_n; d++) v[e->inline_decls[d].prop] = e->inline_decls[d].value;
    for (kui_prop p = 0; p < kui_prop_count; p++)
    {
        if (v[p].unit == kui_unit_var && !kui__resolve(ui, p, &v[p])) v[p].unit = kui_unit_none;
    }

    kui__style * const s = &e->style;
    kui__style old = *s;

    // layout: into the node (its sizes as they're shown: kui__animate's)
    layz_node * const node = &e->node;
    const layz_sizing sizes[2] = {
        kui__sizing(&v[kui_prop_width], &v[kui_prop_min_width], &v[kui_prop_max_width]),
        kui__sizing(&v[kui_prop_height], &v[kui_prop_min_height], &v[kui_prop_max_height]),
    };
    for (int a = 0; a < 2; a++)
    {
        s->size_kind[a] = sizes[a].kind;
        s->size[a][0] = sizes[a].value;
        s->size[a][1] = sizes[a].min;
        s->size[a][2] = sizes[a].max;
    }
    node->width = sizes[0];
    node->height = sizes[1];
    node->padding = (layz_padding){ kui__px(&v[kui_prop_padding_left], 0), kui__px(&v[kui_prop_padding_top], 0),
        kui__px(&v[kui_prop_padding_right], 0), kui__px(&v[kui_prop_padding_bottom], 0) };
    node->direction = v[kui_prop_flex_direction].unit == kui_unit_keyword && v[kui_prop_flex_direction].keyword == kui_keyword_column ?
        (layz_direction)layz_direction_column : (layz_direction)layz_direction_row;
    // gaps: row-gap between rows (a column's children, a row's lines),
    // column-gap between columns; gap both
    {
        const float both = kui__px(&v[kui_prop_gap], 0);
        const float rows = v[kui_prop_row_gap].unit != kui_unit_none ? kui__px(&v[kui_prop_row_gap], 0) : both;
        const float columns = v[kui_prop_column_gap].unit != kui_unit_none ? kui__px(&v[kui_prop_column_gap], 0) : both;
        const kvg_bool row = node->direction == layz_direction_row;
        const kvg_bool is_grid = v[kui_prop_display].unit == kui_unit_keyword && v[kui_prop_display].keyword == kui_keyword_grid;
        node->gap = row || is_grid ? columns : rows;
        node->line_gap = row || is_grid ? rows : columns;
    }
    node->wrap = v[kui_prop_flex_wrap].unit == kui_unit_keyword && v[kui_prop_flex_wrap].keyword == kui_keyword_wrap;
    node->align_lines = kui__align(&v[kui_prop_align_content]);
    // a grid: its tracks (parsed when their texts change); in it, its
    // children's places (grid-column, grid-row)
    const kvg_bool grid = v[kui_prop_display].unit == kui_unit_keyword && v[kui_prop_display].keyword == kui_keyword_grid;
    node->grid = NULL;
    if (grid)
    {
        if (e->grid == NULL)
        {
            e->grid = (struct kui__grid *)kui__part(&ui->grids, sizeof(*e->grid));
            if (e->grid == NULL) return kui_alloc;
        }
        struct kui__grid * const g = e->grid;
        const char * const columns = v[kui_prop_grid_template_columns].unit == kui_unit_string ? v[kui_prop_grid_template_columns].string : NULL;
        const char * const rows = v[kui_prop_grid_template_rows].unit == kui_unit_string ? v[kui_prop_grid_template_rows].string : NULL;
        const char * const auto_rows = v[kui_prop_grid_auto_rows].unit == kui_unit_string ? v[kui_prop_grid_auto_rows].string : NULL;
        if (columns != g->columns_text || g->g.columns == NULL)
        {
            kvg_u32 cn = 0;
            g->g.repeat_at = g->g.repeat_n = 0u, g->g.repeat_fit = kvg_false;
            // (auto repeats: as many as 64)
            g->g.repeat_max = 64u;
            if (columns != NULL && !kui__tracks(ui, columns, columns + KVG_STRLEN(columns), &g->columns, &cn, &g->columns_cap, &g->g, kvg_false))
            {
                cn = 0;
                g->g.repeat_at = g->g.repeat_n = 0u;
            }
            g->g.columns = g->columns, g->g.columns_n = cn;
            g->columns_text = columns;
        }
        if (rows != g->rows_text)
        {
            kvg_u32 rn = 0;
            g->g.row_repeat_at = g->g.row_repeat_n = 0u, g->g.row_repeat_fit = kvg_false;
            g->g.row_repeat_max = 64u;
            if (rows != NULL && !kui__tracks(ui, rows, rows + KVG_STRLEN(rows), &g->rows, &rn, &g->rows_cap, &g->g, kvg_true))
            {
                rn = 0;
                g->g.row_repeat_at = g->g.row_repeat_n = 0u;
            }
            g->g.rows = g->rows, g->g.rows_n = rn;
            g->rows_text = rows;
        }
        g->g.auto_row.kind = layz_track_auto, g->g.auto_row.value = g->g.auto_row.min = g->g.auto_row.max = 0.0f;
        if (auto_rows != NULL && !kui__track(auto_rows, KVG_STRLEN(auto_rows), &g->g.auto_row)) g->g.auto_row.kind = layz_track_auto;
        g->auto_text = auto_rows;
        const char * const areas = v[kui_prop_grid_template_areas].unit == kui_unit_string ? v[kui_prop_grid_template_areas].string : NULL;
        if (areas != g->areas_text && !kui__areas(ui, g, areas)) return kui_alloc;
        const char * const auto_columns = v[kui_prop_grid_auto_columns].unit == kui_unit_string ? v[kui_prop_grid_auto_columns].string : NULL;
        g->g.auto_column = g->g.auto_row;
        g->g.auto_column.kind = layz_track_auto, g->g.auto_column.value = g->g.auto_column.min = g->g.auto_column.max = 0.0f;
        if (auto_columns != NULL && !kui__track(auto_columns, KVG_STRLEN(auto_columns), &g->g.auto_column)) g->g.auto_column.kind = layz_track_auto;
        // grid-auto-flow: row [dense] | dense (columns: rows')
        const char * const flow = v[kui_prop_grid_auto_flow].unit == kui_unit_string ? v[kui_prop_grid_auto_flow].string : NULL;
        g->g.dense = kvg_false;
        for (const char * f = flow; f != NULL && *f != '\0'; f++) if (kui__strncmp(f, "dense", 5) == 0) g->g.dense = kvg_true;
        // its tracks in its content: justify-content (columns), align-content
        // (rows); stretch (the default) grows auto tracks into the room left
        const kui_value * const jc = &v[kui_prop_justify_content], * const ac = &v[kui_prop_align_content];
        g->g.align_columns = jc->unit == kui_unit_keyword ? kui__align(jc) : (layz_align)layz_align_stretch;
        g->g.align_rows = ac->unit == kui_unit_keyword ? kui__align(ac) : (layz_align)layz_align_stretch;
        node->grid = &g->g;
    }
    // (display: -kui-anchor: its children each by its rect)
    node->mode = grid ? (layz_layout_mode)layz_layout_grid :
        v[kui_prop_display].unit == kui_unit_keyword && v[kui_prop_display].keyword == kui_keyword_kui_anchor ?
        (layz_layout_mode)layz_layout_anchor : (layz_layout_mode)layz_layout_flex;
    // its rect, in an anchor parent: -kui-anchor-min, -kui-anchor-max,
    // -kui-pivot (fractions or percents), -kui-offset-min, -kui-offset-max
    // (pixels); one value both axes'; none: 0 (its parent's top left, its
    // own size)
    {
        const kui_prop props[5] = { kui_prop_anchor_min, kui_prop_anchor_max, kui_prop_pivot, kui_prop_offset_min, kui_prop_offset_max };
        kvg_bool need = kvg_false;
        for (int i = 0; i < 5; i++) need = need || v[props[i]].unit == kui_unit_string;
        if (need && e->rect == NULL && (e->rect = (layz_rect *)kui__part(&ui->rects, sizeof(layz_rect))) == NULL) return kui_alloc;
        layz_rect * const r = e->rect;
        layz_point * const points[5] = { &r->anchor_min, &r->anchor_max, &r->pivot, &r->offset_min, &r->offset_max };
        for (int i = 0; r != NULL && i < 5; i++)
        {
            float xy[2] = { 0.0f, 0.0f };
            const kvg_u32 got = v[props[i]].unit == kui_unit_string ? kui__pair(v[props[i]].string, i < 3, xy) : 0u;
            if (got == 1u) xy[1] = xy[0];
            *points[i] = (layz_point){ xy[0], xy[1] };
        }
    }
    // transform (drawing and input, not layout), about transform-origin;
    // perspective (its children's) from perspective-origin
    // (its functions read when its text changes, the last kept: a
    // transition's from; resolved as it's laid out, kui__resolve_transform)
    {
        const char * const text = v[kui_prop_transform].unit == kui_unit_string ? v[kui_prop_transform].string : NULL;
        if (text != e->style.transform || (text != NULL && e->tfs_n == 0u))
        {
            kui__tf * const t = e->tf_from;
            const kvg_u32 cap = e->tf_from_cap;
            e->tf_from = e->tfs, e->tf_from_n = e->tfs_n, e->tf_from_cap = e->tfs_cap;
            e->tfs = t, e->tfs_cap = cap, e->tfs_n = 0;
            // (one cut short: from the matrix it's shown at)
            e->tf_from_set = (e->animating & 1u << kui__group_transform) != 0u;
            if (e->tf_from_set && e->transform != NULL) KVG_MEMCPY(e->tf_from_matrix, e->transform->matrix, sizeof(e->tf_from_matrix));
            else if (e->tf_from_set)
            {
                KVG_MEMSET(e->tf_from_matrix, 0, sizeof(e->tf_from_matrix));
                e->tf_from_matrix[0] = e->tf_from_matrix[5] = e->tf_from_matrix[10] = e->tf_from_matrix[15] = 1.0f;
            }
            if (text != NULL && !kui__transform_list(ui, text, &e->tfs, &e->tfs_n, &e->tfs_cap)) e->tfs_n = 0;
        }
        e->style.transform = e->tfs_n > 0u ? text : NULL;
        e->style.transform_t = 1.0f;
    }
    if (v[kui_prop_transform_origin].unit != kui_unit_string || !kui__origin_parse(v[kui_prop_transform_origin].string, &e->origin))
        e->origin.set = kvg_false;
    e->perspective = v[kui_prop_perspective].unit == kui_unit_px || v[kui_prop_perspective].unit == kui_unit_number ?
        (v[kui_prop_perspective].number > 0.0f ? v[kui_prop_perspective].number : 0.0f) : 0.0f;
    // (its transform part once it's turned, from one, or has a perspective)
    if (e->transform == NULL && (e->tfs_n > 0u || e->tf_from_n > 0u || e->perspective > 0.0f) &&
        (e->transform = (layz_transform *)kui__part(&ui->transforms, sizeof(layz_transform))) == NULL) return kui_alloc;
    if (e->transform != NULL) e->transform->perspective = e->perspective;
    if (v[kui_prop_perspective_origin].unit != kui_unit_string || !kui__origin_parse(v[kui_prop_perspective_origin].string, &e->perspective_origin))
        e->perspective_origin.set = kvg_false;
    e->backface_hidden = v[kui_prop_backface_visibility].unit == kui_unit_keyword && v[kui_prop_backface_visibility].keyword == kui_keyword_hidden;
    // its cell (grid-column, grid-row, grid-area, justify-self: in a grid's
    // cells), once one's written
    const kui_value * const self = &v[kui_prop_justify_self];
    if (e->cell == NULL && (v[kui_prop_grid_column].unit == kui_unit_string || v[kui_prop_grid_row].unit == kui_unit_string ||
        v[kui_prop_grid_area].unit == kui_unit_string || (self->unit == kui_unit_keyword && self->keyword != kui_keyword_auto)) &&
        (e->cell = (layz_cell *)kui__part(&ui->cells, sizeof(layz_cell))) == NULL) return kui_alloc;
    if (e->cell != NULL)
    {
        kui__grid_lines(v[kui_prop_grid_column].unit == kui_unit_string ? v[kui_prop_grid_column].string : NULL,
            &e->cell->column, &e->cell->column_end, &e->cell->column_span);
        kui__grid_lines(v[kui_prop_grid_row].unit == kui_unit_string ? v[kui_prop_grid_row].string : NULL,
            &e->cell->row, &e->cell->row_end, &e->cell->row_span);
        const layz_align a = kui__align(self);
        e->cell->justify_self = self->unit != kui_unit_keyword || self->keyword == kui_keyword_auto || a > layz_align_end ?
            (layz_self)layz_self_auto : (layz_self)(a + 1u);
    }
    // (its cell and rect: read only in a grid and an anchor parent)
    node->cell = e->cell;
    node->rect = e->rect;
    // order (among its siblings: kept in its style), flex-basis (auto: its
    // width's or height's)
    {
        e->style.order = v[kui_prop_order].unit == kui_unit_number ? (int)v[kui_prop_order].number : 0;
        e->style.area = v[kui_prop_grid_area].unit == kui_unit_string ? v[kui_prop_grid_area].string : NULL;
        const kui_value * const b = &v[kui_prop_flex_basis];
        node->basis = (layz_sizing){ 0 };
        if (b->unit == kui_unit_px) node->basis = (layz_sizing){ .kind = layz_sizing_fixed, .value = b->number > 0.0f ? b->number : 0.0f };
        else if (b->unit == kui_unit_percent) node->basis = (layz_sizing){ .kind = layz_sizing_percent, .value = b->number > 0.0f ? b->number : 0.0f };
    }
    // justify-content along the flow, align-items across it
    const layz_align justify = kui__align(&v[kui_prop_justify_content]), align = kui__align(&v[kui_prop_align_items]);
    node->align_x = node->direction == layz_direction_row ? justify : align;
    node->align_y = node->direction == layz_direction_row ? align : justify;
    // (a grid's: its cells' children, justify-items and align-items,
    // stretched unless they say)
    if (v[kui_prop_display].unit == kui_unit_keyword && v[kui_prop_display].keyword == kui_keyword_grid)
    {
        node->align_x = v[kui_prop_justify_items].unit == kui_unit_keyword ? kui__align(&v[kui_prop_justify_items]) : (layz_align)layz_align_stretch;
        node->align_y = v[kui_prop_align_items].unit == kui_unit_keyword ? align : (layz_align)layz_align_stretch;
    }
    const kvg_bool sx = v[kui_prop_overflow_x].unit == kui_unit_keyword && v[kui_prop_overflow_x].keyword == kui_keyword_scroll;
    const kvg_bool sy = v[kui_prop_overflow_y].unit == kui_unit_keyword && v[kui_prop_overflow_y].keyword == kui_keyword_scroll;
    const kvg_bool hx = sx || (v[kui_prop_overflow_x].unit == kui_unit_keyword && v[kui_prop_overflow_x].keyword == kui_keyword_hidden);
    const kvg_bool hy = sy || (v[kui_prop_overflow_y].unit == kui_unit_keyword && v[kui_prop_overflow_y].keyword == kui_keyword_hidden);
    node->clip = (hx ? layz_clip_x : 0u) | (hy ? layz_clip_y : 0u);
    // (hidden only cuts off, its children fitting it, as CSS's; a scroller's
    // children keep their size, to scroll)
    node->clip_fits = !sx && !sy;
    // flex-grow (a weight: grows along its parent's flow), flex-shrink (0:
    // never below what it asks for), align-self (its own, across it)
    node->grow = v[kui_prop_flex_grow].unit == kui_unit_number && v[kui_prop_flex_grow].number > 0.0f ? v[kui_prop_flex_grow].number : 0.0f;
    node->no_shrink = v[kui_prop_flex_shrink].unit == kui_unit_number && v[kui_prop_flex_shrink].number == 0.0f;
    {
        const kui_value * const self = &v[kui_prop_align_self];
        const layz_align a = kui__align(self);
        node->align_self = self->unit != kui_unit_keyword || self->keyword == kui_keyword_auto ? (layz_self)layz_self_auto :
            a == layz_align_baseline ? (layz_self)layz_self_baseline : a > layz_align_end ? (layz_self)layz_self_auto : (layz_self)(a + 1u);
    }
    node->aspect = v[kui_prop_aspect_ratio].unit == kui_unit_number && v[kui_prop_aspect_ratio].number > 0.0f ? v[kui_prop_aspect_ratio].number : 0.0f;
    e->z = (int)kui__px(&v[kui_prop_z_index], 0);
    node->floating = NULL;
    const kvg_bool absolute = v[kui_prop_position].unit == kui_unit_keyword && v[kui_prop_position].keyword == kui_keyword_absolute;
    const kvg_bool fixed = v[kui_prop_position].unit == kui_unit_keyword && v[kui_prop_position].keyword == kui_keyword_fixed;
    if (absolute || fixed)
    {
        // anchored to its parent's (fixed: the root's) points, layz's way
        kvg_u32 self_x, self_y, target_x, target_y;
        if (e->floating == NULL && (e->floating = (layz_float *)kui__part(&ui->floats, sizeof(layz_float))) == NULL) return kui_alloc;
        layz_float * const f = e->floating;
        f->order = e->z;
        kui__position_axis(&v[kui_prop_left], &v[kui_prop_right], &v[kui_prop_translate_x], &self_x, &target_x, &f->offset.x);
        kui__position_axis(&v[kui_prop_top], &v[kui_prop_bottom], &v[kui_prop_translate_y], &self_y, &target_y, &f->offset.y);
        f->kind = fixed ? (layz_floating)layz_floating_root : (layz_floating)layz_floating_parent;
        f->anchor = self_x + 3u * self_y;
        f->target_anchor = target_x + 3u * target_y;
        node->floating = f;
    }

    // paint, inherited where it does
    const kui__style * const up = e->parent != NULL ? &e->parent->style : NULL;
    const kvg_color clear = { .c = { 0, 0, 0, 0 } };
    s->background = v[kui_prop_background].unit == kui_unit_color ? v[kui_prop_background].color : clear;
    s->color = v[kui_prop_color].unit == kui_unit_color ? v[kui_prop_color].color : up != NULL ? up->color : (kvg_color){ .c = { 0, 0, 0, 1 } };
    s->border_width = kui__px(&v[kui_prop_border_width], 0);
    s->border_color = v[kui_prop_border_color].unit == kui_unit_color ? v[kui_prop_border_color].color : clear;
    for (int i = 0; i < 4; i++) s->radii[i] = kui__px(&v[kui_prop_radius_top_left + i], 0);
    s->shadow[0] = kui__px(&v[kui_prop_shadow_x], 0);
    s->shadow[1] = kui__px(&v[kui_prop_shadow_y], 0);
    s->shadow[2] = kui__px(&v[kui_prop_shadow_blur], 0);
    s->shadow_color = v[kui_prop_shadow_color].unit == kui_unit_color ? v[kui_prop_shadow_color].color : clear;
    s->backdrop = v[kui_prop_backdrop_filter].unit == kui_unit_string ? v[kui_prop_backdrop_filter].string : NULL;
    s->filter = v[kui_prop_filter].unit == kui_unit_string ? v[kui_prop_filter].string : NULL;
    s->mix = kui__mix_mode(v[kui_prop_mix_blend_mode].unit == kui_unit_string ? v[kui_prop_mix_blend_mode].string : NULL);
    s->text_stroke = v[kui_prop_text_stroke_width].unit != kui_unit_none ? kui__px(&v[kui_prop_text_stroke_width], 0) : up != NULL ? up->text_stroke : 0.0f;
    s->text_stroke_colored = v[kui_prop_text_stroke_color].unit == kui_unit_color || (up != NULL && up->text_stroke_colored);
    s->text_stroke_color = v[kui_prop_text_stroke_color].unit == kui_unit_color ? v[kui_prop_text_stroke_color].color :
        up != NULL ? up->text_stroke_color : clear;
    s->opacity = v[kui_prop_opacity].unit == kui_unit_number ? v[kui_prop_opacity].number : 1.0f;
    kui__parse_transition(v[kui_prop_transition].unit == kui_unit_string ? v[kui_prop_transition].string : NULL, s);
    s->font_size = v[kui_prop_font_size].unit != kui_unit_none ? kui__px(&v[kui_prop_font_size], 16) : up != NULL ? up->font_size : 16.0f;
    s->font_family = v[kui_prop_font_family].unit == kui_unit_string ? v[kui_prop_font_family].string : up != NULL ? up->font_family : NULL;
    s->font_weight = v[kui_prop_font_weight].unit == kui_unit_number ? v[kui_prop_font_weight].number : up != NULL ? up->font_weight : 400.0f;
    const kui_value * const fs = &v[kui_prop_font_style];
    s->italic = fs->unit == kui_unit_keyword ? fs->keyword == kui_keyword_italic : up != NULL ? up->italic : kvg_false;
    // (text-decoration carried into what's inside, as CSS's propagates)
    const kui_value * const td = &v[kui_prop_text_decoration];
    s->decoration = td->unit == kui_unit_keyword ?
        (td->keyword == kui_keyword_underline ? 1u : td->keyword == kui_keyword_line_through ? 2u : 0u) : up != NULL ? up->decoration : 0u;
    s->text_align = v[kui_prop_text_align].unit == kui_unit_keyword ?
        (v[kui_prop_text_align].keyword == kui_keyword_center ? 1u : v[kui_prop_text_align].keyword == kui_keyword_right ? 2u : 0u) :
        up != NULL ? up->text_align : 0u;
    // (inherited, as CSS's is)
    s->scrollbar_color = v[kui_prop_scrollbar_color].unit == kui_unit_color ? v[kui_prop_scrollbar_color].color :
        up != NULL ? up->scrollbar_color : (kvg_color){ .c = { 0, 0, 0, 0.35f } };
    s->caret_color = v[kui_prop_caret_color].unit == kui_unit_color ? v[kui_prop_caret_color].color : s->color;
    s->selection_color = v[kui_prop_selection_color].unit == kui_unit_color ? v[kui_prop_selection_color].color :
        up != NULL ? up->selection_color : kui__srgb(ui, 0.23f, 0.51f, 0.96f, 0.3f);
    const kui_value * const us = &v[kui_prop_user_select];
    s->user_select = us->unit == kui_unit_keyword && (us->keyword == kui_keyword_none || us->keyword == kui_keyword_text) ?
        (us->keyword == kui_keyword_none ? 1u : 0u) : up != NULL ? up->user_select : 0u;
    s->pixel_root[0] = s->pixel_root[1] = 0.0f;
    if (v[kui_prop_pixel_root].unit == kui_unit_string)
    {
        // ("320px 200px": its two numbers)
        int k = 0;
        for (const char * c = v[kui_prop_pixel_root].string; *c != '\0' && k < 2;)
        {
            while (*c != '\0' && (*c < '0' || *c > '9')) c++;
            float n = 0.0f;
            kvg_bool any = kvg_false;
            for (; *c >= '0' && *c <= '9'; c++) n = n * 10.0f + (float)(*c - '0'), any = kvg_true;
            while (*c != '\0' && *c != ' ' && *c != '\t') c++;
            if (any) s->pixel_root[k++] = n;
        }
        if (k < 2) s->pixel_root[0] = s->pixel_root[1] = 0.0f;
    }
    s->scale_root[0] = s->scale_root[1] = s->scale_root[2] = 0.0f;
    s->scale_mode = kui_scale_match;
    if (v[kui_prop_scale_root].unit == kui_unit_string)
    {
        // ("1920px 1080px", then a match (0 to 1), expand or shrink)
        const char * c = v[kui_prop_scale_root].string;
        const char * const end = c + KVG_STRLEN(c);
        int k = 0;
        kvg_bool good = kvg_true;
        while (good)
        {
            while (c < end && kui__space(*c)) c++;
            if (c >= end) break;
            const char * word = c;
            while (c < end && !kui__space(*c)) c++;
            const kvg_size n = (kvg_size)(c - word);
            if (k == 2 && kui__word_is(word, n, "expand")) s->scale_mode = kui_scale_expand, k++;
            else if (k == 2 && kui__word_is(word, n, "shrink")) s->scale_mode = kui_scale_shrink, k++;
            else if (k < 3)
            {
                const char * after;
                const float f = kui__number(word, c, &after);
                if (after == NULL || (after != c && !(k < 2 && c - after == 2 && after[0] == 'p' && after[1] == 'x'))) good = kvg_false;
                else s->scale_root[k] = k == 2 ? (f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f) : f, k++;
            }
            else good = kvg_false;
        }
        if (!good || k < 2 || !(s->scale_root[0] > 0.0f && s->scale_root[1] > 0.0f))
            s->scale_root[0] = s->scale_root[1] = s->scale_root[2] = 0.0f, s->scale_mode = kui_scale_match;
    }
    const kui_value * const ir = &v[kui_prop_image_rendering];
    s->pixelated = ir->unit == kui_unit_keyword ? (ir->keyword == kui_keyword_pixelated || ir->keyword == kui_keyword_crisp_edges) :
        up != NULL ? up->pixelated : (ui->options.base_width > 0.0f && ui->options.base_height > 0.0f) || s->pixel_root[0] > 0.0f;
    s->snap = v[kui_prop_snap].unit == kui_unit_keyword && v[kui_prop_snap].keyword == kui_keyword_pixel;
    s->background_image = v[kui_prop_background_image].unit == kui_unit_string ? v[kui_prop_background_image].string : NULL;
    s->border_image = v[kui_prop_border_image].unit == kui_unit_string ? v[kui_prop_border_image].string : NULL;
    s->background_size = v[kui_prop_background_size].unit == kui_unit_string ? v[kui_prop_background_size].string : NULL;
    s->fill = v[kui_prop_fill].unit == kui_unit_string ? v[kui_prop_fill].string : NULL;
    s->tinted = v[kui_prop_tint].unit == kui_unit_color;
    s->tint = s->tinted ? v[kui_prop_tint].color : (kvg_color){ .c = { 1.0f, 1.0f, 1.0f, 1.0f } };
    s->background_repeat = !(v[kui_prop_background_repeat].unit == kui_unit_keyword && v[kui_prop_background_repeat].keyword == kui_keyword_no_repeat);
    s->pixel_unit = v[kui_prop_pixel_unit].unit == kui_unit_number ? v[kui_prop_pixel_unit].number : up != NULL ? up->pixel_unit : 0.0f;
    const kui_value * const pe = &v[kui_prop_pointer_events];
    s->pointer_events = pe->unit == kui_unit_keyword && (pe->keyword == kui_keyword_none || pe->keyword == kui_keyword_auto) ?
        (pe->keyword == kui_keyword_none ? 1u : 0u) : up != NULL ? up->pointer_events : 0u;
    node->pass_through = s->pointer_events != 0u;
    const kui_value * const cu = &v[kui_prop_cursor];
    s->cursor = cu->unit != kui_unit_keyword ? (up != NULL ? up->cursor : 0u) : cu->keyword == kui_keyword_auto ? 0u :
        cu->keyword == kui_keyword_text ? 1u + kui_cursor_text :
        cu->keyword >= kui_keyword_default && cu->keyword <= kui_keyword_nesw_resize ?
            1u + (cu->keyword == kui_keyword_default ? kui_cursor_default : kui_cursor_pointer + (cu->keyword - kui_keyword_pointer)) :
        up != NULL ? up->cursor : 0u;
    s->placeholder_color = v[kui_prop_placeholder_color].unit == kui_unit_color ? v[kui_prop_placeholder_color].color :
        (kvg_color){ .c = { s->color.c[0], s->color.c[1], s->color.c[2], s->color.c[3] * 0.45f } };
    s->hidden = v[kui_prop_display].unit == kui_unit_keyword && v[kui_prop_display].keyword == kui_keyword_none;
    s->scrolls = sx || sy;
    // (an input's shaped as paragraphs: all again)
    if (e->text != NULL && ((e->shaped == NULL && e->paras_n == 0u) || e->shaped_family != s->font_family || e->shaped_size != s->font_size ||
        e->shaped_weight != s->font_weight || e->shaped_italic != s->italic || e->shaped_decoration != s->decoration ||
        e->shaped_pixelated != s->pixelated || e->shaped_pixel_unit != s->pixel_unit)) e->text_dirty = e->reshape_all = kvg_true;
    kui__start_transitions(ui, e, &old);
    e->styled = kvg_true;
    return kui_ok;
}

/* ---- elements ---- */

KUI_EXPORT void kui_options_init(kui_options * const options)
{
    if (options->is_initialized) return;
    if (options->max_elements == 0u) options->max_elements = 4096u;
    if (options->max_elements > KUI__SLOT_MASK) options->max_elements = KUI__SLOT_MASK;
    layz_options_init(&options->input);
    animz_options_init(&options->animz);
    options->is_initialized = kvg_true;
}

static const char kui__default_sheet[] =
    ":root { width: grow; height: grow; color: #111827; font-size: 16px; }"
    "button { padding: 8px 14px; background: #e5e7eb; border-radius: 6px; }"
    "button:hover { background: #d1d5db; }"
    "button:active { background: #9ca3af; }"
    "button:focus { border: 2px #3b82f6; }"
    "button:disabled { opacity: 0.5; }"
    "scroll { overflow: scroll; }"
    "input { width: 200px; padding: 6px 8px; background: #ffffff; border: 1px #9ca3af; border-radius: 4px; }"
    "input:focus { border: 2px #3b82f6; }"
    "textarea { width: 300px; height: 120px; padding: 6px 8px; background: #ffffff; border: 1px #9ca3af; border-radius: 4px; }"
    "textarea:focus { border: 2px #3b82f6; }"
    "b, strong { font-weight: 700; } i, em { font-style: italic; } u { text-decoration: underline; } s { text-decoration: line-through; }"
    "input:disabled { opacity: 0.5; }"
    "select { padding: 6px 28px 6px 10px; background: #ffffff; border: 1px #9ca3af; border-radius: 4px; }"
    "select:focus { border: 2px #3b82f6; }"
    "select:disabled { opacity: 0.5; }"
    "picker { display: none; position: absolute; top: calc(100% + 4px); left: 0; z-index: 1000;"
    " flex-direction: column; padding: 4px; background: #ffffff; border: 1px #9ca3af; border-radius: 6px;"
    " box-shadow: 0px 4px 12px rgba(0, 0, 0, 0.2); max-height: 300px; overflow-y: scroll; }"
    "select:open > picker { display: flex; }"
    "option { width: grow; padding: 4px 8px; border-radius: 4px; }"
    "option:hover { background: #e5e7eb; }"
    "option:checked { background: #dbeafe; }"
    "option:disabled { opacity: 0.5; }"
    "button, select, option, picker { user-select: none; }";

static kui__element * kui__new(kui * const ui, const kvg_u32 tag);
static void kui__free_instances(kui * ui, kvg_bool all);
static kvg_u32 kui__utf8_count(const char * s);

// 4 floats from (state's first 4) to (its last 4), at each t
static void kui__lerp4(const animz_size len, const float * const t, const void * const state, void * const output)
{
    const float * const s = (const float *)state;
    float * const o = (float *)output;
    for (animz_size i = 0; i < len; i++)
    {
        for (int k = 0; k < 4; k++) o[4u * i + k] = s[8u * i + k] + (s[8u * i + 4u + k] - s[8u * i + k]) * t[i];
    }
}

KUI_EXPORT kui_result kui_init(kui ** const out, const kui_options * const options)
{
    if (out == NULL) return kui_error;
    kui_options o;
    if (options != NULL) o = *options;
    else KVG_MEMSET(&o, 0, sizeof(o));
    o.is_initialized = kvg_false;
    kui_options_init(&o);
    mems_allocator allocator;
#ifndef KVG_NO_CRT
    allocator = o.allocator != NULL ? *o.allocator : mems_system_allocator;
#else
    if (o.allocator == NULL) return kui_error;
    allocator = *o.allocator;
#endif
    kui * const ui = (kui *)mems_allocator_alloc(&allocator, 16u, sizeof(kui));
    if (ui == NULL) return kui_alloc;
    KVG_MEMSET(ui, 0, sizeof(*ui));
    ui->allocator = allocator;
    ui->options = o;
    ui->elements = (kui__element *)kui__alloc(ui, (kvg_size)o.max_elements * sizeof(kui__element));
    layz_size size = 0;
    layz_api_init(NULL, &o.input, 0, NULL, &size);
    void * const input = kui__alloc(ui, size);
    if (ui->elements == NULL || input == NULL || layz_api_init(&ui->input, &o.input, size, input, &size) != layz_ok)
    {
        kui_deinit(ui);
        return kui_alloc;
    }
    KVG_MEMSET(ui->elements, 0, (kvg_size)o.max_elements * sizeof(kui__element));
    for (kvg_u32 i = 0; i < o.max_elements; i++) ui->elements[i].next_free = i + 1u < o.max_elements ? i + 2u : 0u;
    ui->free_first = 1u;
    if (!kui__part_pools_init(ui))
    {
        kui_deinit(ui);
        return kui_alloc;
    }
    if (animz_api_init_alloc(&ui->animz, &o.animz, &ui->allocator) != animz_ok ||
        animz_register_tween(ui->animz, &(animz_tween_pool_options){
            .sample = kui__lerp4,
            .input_size = sizeof(float[8]), .input_align = MEMS_ALIGNOF(float[8]),
            .state_size = sizeof(float[8]), .state_align = MEMS_ALIGNOF(float[8]),
            .output_size = sizeof(float[4]), .output_align = MEMS_ALIGNOF(float[4]),
        }, &ui->pool) != animz_ok)
    {
        kui_deinit(ui);
        return kui_alloc;
    }
    ui->tag_box = kui__atom(ui, "box");
    ui->tag_text = kui__atom(ui, "text");
    ui->tag_button = kui__atom(ui, "button");
    ui->tag_scroll = kui__atom(ui, "scroll");
    ui->tag_input = kui__atom(ui, "input");
    ui->tag_textarea = kui__atom(ui, "textarea");
    ui->tag_select = kui__atom(ui, "select");
    ui->tag_option = kui__atom(ui, "option");
    ui->tag_picker = kui__atom(ui, "picker");
    ui->tag_sprite = kui__atom(ui, "sprite");
    ui->tag_meter = kui__atom(ui, "bar");
    ui->view_scale = 1.0f;
    static const char * const spans[] = { "span", "b", "strong", "i", "em", "u", "s" };
    for (int i = 0; i < 7; i++) ui->tag_spans[i] = kui__atom(ui, spans[i]);
    ui->root = kui__new(ui, ui->tag_box);
    if (ui->root == NULL || kui_add_rules(ui, kui__default_sheet) != kui_ok)
    {
        kui_deinit(ui);
        return kui_alloc;
    }
    ui->root->state |= KUI__ROOT;
    *out = ui;
    return kui_ok;
}

static void kui__history_free(kui * ui, kui__element * e);
static void kui__paras_free(kui * ui, kui__element * e);

// (a part pool's chunks: one of the list's, taken from chunk_pool; given
// back all at once, at kui_deinit)
static void * kui__part_chunk_alloc(void * const context, const mems_size alignment, const mems_size size)
{
    kui * const ui = (kui *)context;
    if (alignment > 16u || size > KUI__PART_CHUNK) return NULL;
    return mems_chunks_append_pool(&ui->part_chunks, &ui->chunk_pool);
}

static void * kui__part_chunk_realloc(void * const context, void * const buffer, const mems_size alignment, const mems_size size)
{
    (void)context, (void)buffer, (void)alignment, (void)size;
    return NULL;
}

static void kui__part_chunk_free(void * const context, void * const buffer) { (void)context, (void)buffer; }

static const mems_allocator_vtable kui__part_chunk_vtable = {
    .alloc = kui__part_chunk_alloc, .realloc = kui__part_chunk_realloc, .free = kui__part_chunk_free,
};

// (a type's pool: as many of it a chunk as fit; returns how many chunks
// max_elements of it take)
static mems_size kui__part_pool(kui * const ui, mems_pool * const pool, const mems_size align, const mems_size size)
{
    const mems_size a = align > MEMS_ALIGNOF(mems_pool_item) ? align : MEMS_ALIGNOF(mems_pool_item);
    const mems_size item = MEMS_ALIGN_FORWARD((size > sizeof(mems_pool_item) ? size : sizeof(mems_pool_item)), a);
    const mems_size items = (KUI__PART_CHUNK - MEMS_ALIGN_FORWARD(sizeof(mems_pool_chunk), a)) / item;
    mems_pool_init(pool, &ui->part_allocator, align, size, items);
    KVG_ASSERT(mems_pool_required_chunk_size(align, size, items) <= KUI__PART_CHUNK);
    return ((mems_size)ui->options.max_elements + items - 1u) / items;
}

// its parts' pools, and room in the list for the chunks of as many of each
// as it has elements (every element every part: the list never fills)
static kvg_bool kui__part_pools_init(kui * const ui)
{
    ui->part_allocator = (mems_allocator){ .context = ui, .vtable = &kui__part_chunk_vtable };
    mems_pool_init(&ui->chunk_pool, &ui->allocator, 16u, KUI__PART_CHUNK, KUI__PART_CHUNKS_A_BLOCK);
    mems_size chunks = 0;
    chunks += kui__part_pool(ui, &ui->cells, MEMS_ALIGNOF(layz_cell), sizeof(layz_cell));
    chunks += kui__part_pool(ui, &ui->rects, MEMS_ALIGNOF(layz_rect), sizeof(layz_rect));
    chunks += kui__part_pool(ui, &ui->transforms, MEMS_ALIGNOF(layz_transform), sizeof(layz_transform));
    chunks += kui__part_pool(ui, &ui->floats, MEMS_ALIGNOF(layz_float), sizeof(layz_float));
    chunks += kui__part_pool(ui, &ui->bars, MEMS_ALIGNOF(kui__bar), sizeof(kui__bar));
    chunks += kui__part_pool(ui, &ui->grids, MEMS_ALIGNOF(struct kui__grid), sizeof(struct kui__grid));
    return mems_chunks_init_alloc(&ui->part_chunks, chunks, ui->chunk_pool.size, &ui->allocator);
}

static void kui__part_pools_deinit(kui * const ui)
{
    if (ui->part_chunks.chunks == NULL) return;
    while (mems_chunks_pop_pool(&ui->part_chunks, &ui->chunk_pool)) {}
    mems_pool_deinit(&ui->chunk_pool);
    mems_chunks_deinit_alloc(&ui->part_chunks, &ui->allocator);
    ui->part_chunks.chunks = NULL;
}

// one of a pool's parts, cleared (NULL: out of memory)
static void * kui__part(mems_pool * const pool, const kvg_size size)
{
    void * const part = mems_pool_alloc(pool);
    if (part != NULL) KVG_MEMSET(part, 0, size);
    return part;
}

static void kui__release(kui * const ui, kui__element * const e)
{
    if (ui->animz != NULL) kui__stop_all(ui, e);
    kui__free(ui, e->classes);
    kui__free(ui, e->text);
    kui__history_free(ui, e);
    kui__paras_free(ui, e);
    kui__free(ui, e->tfs);
    kui__free(ui, e->tf_from);
    kui__free(ui, e->inline_decls);
    kui__free(ui, e->style_text);
    kui__free(ui, e->placeholder);
    kui__free(ui, e->value);
    kui__free(ui, e->data);
    if (e->grid != NULL)
    {
        kui__free(ui, e->grid->columns);
        kui__free(ui, e->grid->rows);
        kui__free(ui, e->grid->g.sizes);
        kui__free(ui, e->grid->areas);
        mems_pool_free(&ui->grids, e->grid);
    }
    mems_pool_free(&ui->cells, e->cell);
    mems_pool_free(&ui->rects, e->rect);
    mems_pool_free(&ui->transforms, e->transform);
    mems_pool_free(&ui->floats, e->floating);
    mems_pool_free(&ui->bars, e->bar);
    e->grid = NULL, e->cell = NULL, e->rect = NULL, e->transform = NULL, e->floating = NULL, e->bar = NULL;
    kui__free(ui, e->carets);
    kui__free(ui, e->lines);
    kui__free(ui, e->breaks);
    kui__free(ui, e->codepoints);
    kui__free(ui, e->rich_text);
    if (e->placeholder_shaped != NULL) scripz_text_deinit_alloc(e->placeholder_shaped, &ui->allocator);
    if (e->shaped != NULL) scripz_text_deinit_alloc(e->shaped, &ui->allocator);
}

KUI_EXPORT void kui_deinit(kui * const ui)
{
    if (ui == NULL) return;
    if (ui->elements != NULL)
    {
        for (kvg_u32 i = 0; i < ui->options.max_elements; i++) if (ui->elements[i].alive) kui__release(ui, &ui->elements[i]);
        kui__free(ui, ui->elements);
    }
    kui__part_pools_deinit(ui);
    // (its text styles: koivg's, while its api is current)
    for (kvg_u32 i = 0; i < ui->text_styles_n; i++) if (kvg_get_api() != NULL) kvg_delete_text_style(ui->text_styles[i].id);
    kui__free(ui, ui->text_styles);
    for (kvg_u32 i = 0; i < ui->faces_n; i++) for (int k = 0; k < 8; k++) kui__free(ui, ui->faces[i].values[k]);
    kui__free(ui, ui->faces);
    for (kvg_u32 i = 0; i < ui->sprite_sets_n; i++)
    {
        kui__free(ui, ui->sprite_sets[i].images);
        kui__free(ui, ui->sprite_sets[i].textures);
        kui__free(ui, ui->sprite_sets[i].owned);
    }
    kui__free(ui, ui->sprite_sets);
    // (its @sprites' images, as its text styles: koivg's, while its api is current)
    for (kvg_u32 i = 0; i < ui->sheets_n; i++) if (ui->sheets[i].src != NULL && kvg_get_api() != NULL) (void)kvg_delete_images(1u, &ui->sheets[i].image);
    for (kvg_u32 i = 0; i < ui->sheets_n; i++) kui__free(ui, ui->sheets[i].body), kui__free(ui, ui->sheets[i].set), kui__free(ui, ui->sheets[i].src);
    kui__free(ui, ui->sheets);
    kui__free(ui, ui->painters);
    for (kvg_u32 i = 0; i < ui->atoms_n; i++) kui__free(ui, ui->atoms[i]);
    for (kvg_u32 i = 0; i < ui->vars_n; i++) kui__free(ui, ui->var_values[i]);
    kui__free(ui, ui->atoms);
    kui__free(ui, ui->atom_table);
    kui__free(ui, ui->rules);
    kui__free(ui, ui->rule_keys);
    kui__free(ui, ui->decls);
    kui__free(ui, ui->var_names);
    kui__free(ui, ui->var_values);
    kui__free(ui, ui->matched);
    kui__free(ui, ui->stack);
    kui__free(ui, ui->input);
    kui__free_instances(ui, kvg_true);
    kui__free(ui, ui->instance_table);
    kui__free(ui, ui->salts);
    kui__free(ui, ui->comps);
    for (struct kui__chunk * c = ui->chunks; c != NULL;)
    {
        struct kui__chunk * const next = c->next;
        kui__free(ui, c);
        c = next;
    }
    if (ui->animz != NULL) animz_api_deinit_alloc(ui->animz, &ui->allocator);
    if (ui->display_iter != NULL) scripz_display_iter_deinit_alloc(ui->display_iter, &ui->allocator);
    kui__free(ui, ui->clipboard);
    if (ui->ropes != NULL) ropez_pool_deinit_alloc(ui->ropes, &ui->allocator);
    kui__free(ui, ui->placed.carets);
    kui__free(ui, ui->placed.lines);
    kui__free(ui, ui->placed.breaks);
    kui__free(ui, ui->placed.codepoints);
    mems_allocator allocator = ui->allocator;
    mems_allocator_free(&allocator, ui);
}

static void kui__handle_event(layz_node * node, void * userdata, const layz_event * event);
static void kui__text_width(const layz_node * node, void * userdata, float * min, float * width);
static float kui__text_height(const layz_node * node, void * userdata, float width);
static const layz_node_vtable kui__box_kind = { .kind = 1, .handle_event = kui__handle_event };
static float kui__text_baseline(const layz_node * node, void * userdata, float width);
static const layz_node_vtable kui__text_kind = {
    .kind = 2, .measure_width = kui__text_width, .measure_height = kui__text_height, .handle_event = kui__handle_event,
    .measure_baseline = kui__text_baseline,
};
static void kui__input_width(const layz_node * node, void * userdata, float * min, float * width);
static float kui__input_height(const layz_node * node, void * userdata, float width);
static const layz_node_vtable kui__input_kind = { .kind = 4, .measure_width = kui__input_width, .measure_height = kui__input_height, .handle_event = kui__handle_event };
static const layz_node_vtable kui__bar_kind = { .kind = 3, .handle_event = kui__handle_event };
static void kui__select_width(const layz_node * node, void * userdata, float * min, float * width);
static float kui__select_height(const layz_node * node, void * userdata, float width);
static const layz_node_vtable kui__select_kind = { .kind = 5, .measure_width = kui__select_width, .measure_height = kui__select_height, .handle_event = kui__handle_event };
static void kui__sprite_width(const layz_node * node, void * userdata, float * min, float * width);
static float kui__sprite_height(const layz_node * node, void * userdata, float width);
static const layz_node_vtable kui__sprite_kind = { .kind = 6, .measure_width = kui__sprite_width, .measure_height = kui__sprite_height, .handle_event = kui__handle_event };

static kui__element * kui__new(kui * const ui, const kvg_u32 tag)
{
    if (ui->free_first == 0u) return NULL;
    kui__element * const e = &ui->elements[ui->free_first - 1u];
    ui->free_first = e->next_free;
    const kvg_u32 generation = ((e->generation + 1u) & 0x7ffu) == 0u ? 1u : (e->generation + 1u) & 0x7ffu;
    KVG_MEMSET(e, 0, sizeof(*e));
    e->generation = generation;
    e->alive = kvg_true;
    e->tag = tag;
    e->dirty = kvg_true;
    layz_node_init(&e->node, &kui__box_kind);
    e->node.id = kui__handle(ui, e);
    return e;
}

KUI_EXPORT kui_el kui_root(const kui * const ui)
{
    return ui != NULL ? kui__handle(ui, ui->root) : 0u;
}

KUI_EXPORT kui_el kui_create(kui * const ui, const char * const tag)
{
    if (ui == NULL) return 0u;
    kui__element * const e = kui__new(ui, kui__atom(ui, tag != NULL ? tag : "box"));
    return kui__handle(ui, e);
}

static void kui__unlink(kui__element * const e)
{
    kui__element * const p = e->parent;
    if (p == NULL) return;
    if (e->prev != NULL) e->prev->next = e->next;
    else p->first = e->next;
    if (e->next != NULL) e->next->prev = e->prev;
    else p->last = e->prev;
    e->parent = e->next = e->prev = NULL;
    kui__dirty(e);
}

KUI_EXPORT void kui_remove(kui * const ui, const kui_el el)
{
    kui__element * const e = kui__get(ui, el);
    if (e == NULL || e == ui->root) return;
    kui__unlink(e);
    if (!ui->updating) layz_remove(&e->node);
}

static void kui__destroy(kui * const ui, kui__element * const e)
{
    kui__unlink(e);
    // (out of layz's tree too: drawn without it till the next update)
    layz_remove(&e->node);
    while (e->first != NULL) kui__destroy(ui, e->first);
    if (e->picker != NULL)
    {
        // (its picker isn't among its children)
        kui__element * const picker = e->picker;
        e->picker = NULL;
        picker->parent = NULL;
        kui__destroy(ui, picker);
    }
    kui__release(ui, e);
    const kvg_u32 generation = e->generation;
    const kvg_u32 slot = (kvg_u32)(e - ui->elements) + 1u;
    KVG_MEMSET(e, 0, sizeof(*e));
    e->generation = generation;
    e->next_free = ui->free_first;
    ui->free_first = slot;
}

KUI_EXPORT void kui_destroy(kui * const ui, const kui_el el)
{
    kui__element * const e = kui__get(ui, el);
    if (e == NULL || e == ui->root) return;
    if (!ui->updating)
    {
        kui__destroy(ui, e);
        return;
    }
    // (layz's tree is being walked: out of kui's now, freed after)
    kui__unlink(e);
    e->doomed = kvg_true;
    e->doomed_next = ui->doomed;
    ui->doomed = e;
}

// whether child can go in parent: alive, out of any tree, not its own ancestor
static kvg_bool kui__can_adopt(const kui * const ui, const kui__element * const parent, const kui__element * const child)
{
    if (parent == NULL || child == NULL || child == ui->root || child->parent != NULL) return kvg_false;
    for (const kui__element * a = parent; a != NULL; a = a->parent) if (a == child) return kvg_false;
    return kvg_true;
}

KUI_EXPORT kui_result kui_append(kui * const ui, const kui_el parent_el, const kui_el child_el)
{
    kui__element * const parent = kui__get(ui, parent_el), * const child = kui__get(ui, child_el);
    if (!kui__can_adopt(ui, parent, child)) return kui_error;
    child->parent = parent;
    child->prev = parent->last;
    if (parent->last != NULL) parent->last->next = child;
    else parent->first = child;
    parent->last = child;
    kui__dirty(child);
    return kui_ok;
}

KUI_EXPORT kui_result kui_insert_before(kui * const ui, const kui_el sibling_el, const kui_el child_el)
{
    kui__element * const sibling = kui__get(ui, sibling_el), * const child = kui__get(ui, child_el);
    if (sibling == NULL || !kui__can_adopt(ui, sibling->parent, child)) return kui_error;
    kui__element * const parent = sibling->parent;
    child->parent = parent;
    child->next = sibling;
    child->prev = sibling->prev;
    if (sibling->prev != NULL) sibling->prev->next = child;
    else parent->first = child;
    sibling->prev = child;
    kui__dirty(child);
    return kui_ok;
}

KUI_EXPORT kui_el kui_parent(const kui * const ui, const kui_el el)
{
    const kui__element * const e = kui__get(ui, el);
    return e != NULL ? kui__handle(ui, e->parent) : 0u;
}

KUI_EXPORT kui_el kui_first_child(const kui * const ui, const kui_el el)
{
    const kui__element * const e = kui__get(ui, el);
    return e != NULL ? kui__handle(ui, e->first) : 0u;
}

KUI_EXPORT kui_el kui_next_sibling(const kui * const ui, const kui_el el)
{
    const kui__element * const e = kui__get(ui, el);
    return e != NULL ? kui__handle(ui, e->next) : 0u;
}

KUI_EXPORT kui_result kui_set_id(kui * const ui, const kui_el el, const char * const id)
{
    kui__element * const e = kui__get(ui, el);
    if (e == NULL) return kui_error;
    const kvg_u32 a = id != NULL ? kui__atom(ui, id) : 0u;
    if (a == e->id) return kui_ok;
    e->id = a;
    kui__dirty(e);
    return kui_ok;
}

KUI_EXPORT kui_el kui_find(const kui * const ui, const char * const id)
{
    if (ui == NULL || id == NULL) return 0u;
    const kvg_u32 a = kui__atom_n((kui *)ui, id, KVG_STRLEN(id), kvg_false);
    if (a == 0u) return 0u;
    for (kvg_u32 i = 0; i < ui->options.max_elements; i++)
    {
        if (ui->elements[i].alive && ui->elements[i].id == a) return kui__handle(ui, &ui->elements[i]);
    }
    return 0u;
}

KUI_EXPORT kui_result kui_add_class(kui * const ui, const kui_el el, const char * const name)
{
    kui__element * const e = kui__get(ui, el);
    if (e == NULL || name == NULL) return kui_error;
    const kvg_u32 a = kui__atom(ui, name);
    if (a == 0u) return kui_error;
    if (kui__has_class_atom(e, a)) return kui_ok;
    if (!kui__grow(ui, (void **)&e->classes, &e->classes_cap, e->classes_n + 1u, sizeof(kvg_u32))) return kui_alloc;
    e->classes[e->classes_n++] = a;
    kui__dirty(e);
    return kui_ok;
}

KUI_EXPORT kui_result kui_remove_class(kui * const ui, const kui_el el, const char * const name)
{
    kui__element * const e = kui__get(ui, el);
    if (e == NULL || name == NULL) return kui_error;
    const kvg_u32 a = kui__atom_n(ui, name, KVG_STRLEN(name), kvg_false);
    for (kvg_u32 i = 0; i < e->classes_n; i++)
    {
        if (e->classes[i] != a) continue;
        e->classes[i] = e->classes[--e->classes_n];
        kui__dirty(e);
        break;
    }
    return kui_ok;
}

KUI_EXPORT kui_result kui_set_size_classes(kui * const ui, const kui_el el, const char * const spec)
{
    kui__element * const e = kui__get(ui, el);
    if (e == NULL) return kui_error;
    const char * const s = spec != NULL && spec[0] != '\0' ? kui__atom_string(ui, kui__atom(ui, spec)) : NULL;
    if (spec != NULL && spec[0] != '\0' && s == NULL) return kui_alloc;
    if (s == e->size_spec) return kui_ok;
    e->size_spec = s;
    if (s != NULL) ui->size_specs = kvg_true;
    if (s == NULL && e->size_on_n > 0u)
    {
        e->size_on_n = 0;
        kui__dirty(e);
    }
    return kui_ok;
}

KUI_EXPORT kvg_bool kui_has_class(const kui * const ui, const kui_el el, const char * const name)
{
    const kui__element * const e = kui__get(ui, el);
    return e != NULL && name != NULL && kui__has_class_atom(e, kui__atom_n((kui *)ui, name, KVG_STRLEN(name), kvg_false));
}

KUI_EXPORT kui_result kui_set_text(kui * const ui, const kui_el el, const char * const text)
{
    kui__element * const e = kui__get(ui, el);
    if (e == NULL) return kui_error;
    if (text != NULL && e->text != NULL && kui__strcmp(text, e->text) == 0) return kui_ok;
    // (an input's value set (not edited): its history gone, as a page's)
    kui__history_free(ui, e);
    kui__free(ui, e->text);
    e->text = text != NULL ? kui__strndup(ui, text, KVG_STRLEN(text)) : NULL;
    if (text != NULL && e->text == NULL) return kui_alloc;
    e->text_dirty = kvg_true;
    e->carets_dirty = kvg_true;
    e->reshape_all = kvg_true;
    // (an input's selection kept, where it can be)
    const kvg_u32 n = kui__utf8_count(e->text);
    if (e->caret > n) e->caret = n;
    if (e->anchor > n) e->anchor = n;
    kui__dirty(e);
    return kui_ok;
}

// an option's value (its text if it has none)
static const char * kui__option_value(const kui__element * const o)
{
    return o->value != NULL ? o->value : o->text != NULL ? o->text : "";
}

// a select's option: the one of its value, else its first
static kui__element * kui__chosen(const kui * const ui, const kui__element * const select)
{
    kui__element * first = NULL;
    for (kui__element * c = select->first; c != NULL; c = c->next)
    {
        if (c->tag != ui->tag_option) continue;
        if (select->value != NULL && kui__strcmp(kui__option_value(c), select->value) == 0) return c;
        if (first == NULL) first = c;
    }
    return first;
}

KUI_EXPORT kui_result kui_set_value(kui * const ui, const kui_el el, const char * const value)
{
    kui__element * const e = kui__get(ui, el);
    if (e == NULL) return kui_error;
    if (e->tag != ui->tag_select && e->tag != ui->tag_option) return kui_set_text(ui, el, value != NULL ? value : "");
    if (value == NULL ? e->value == NULL : e->value != NULL && kui__strcmp(value, e->value) == 0) return kui_ok;
    kui__free(ui, e->value);
    e->value = value != NULL ? kui__strndup(ui, value, KVG_STRLEN(value)) : NULL;
    // (a select's options checked again; an option's select's)
    kui__dirty(e);
    if (e->tag == ui->tag_option && e->parent != NULL) kui__dirty(e->parent);
    return value != NULL && e->value == NULL ? kui_alloc : kui_ok;
}

KUI_EXPORT const char * kui_get_value(const kui * const ui, const kui_el el)
{
    const kui__element * const e = kui__get(ui, el);
    if (e == NULL) return "";
    if (e->tag == ui->tag_option) return kui__option_value(e);
    if (e->tag == ui->tag_select)
    {
        const kui__element * const c = kui__chosen(ui, e);
        return c != NULL ? kui__option_value(c) : "";
    }
    return e->text != NULL ? e->text : "";
}

KUI_EXPORT kui_result kui_set_placeholder(kui * const ui, const kui_el el, const char * const text)
{
    kui__element * const e = kui__get(ui, el);
    if (e == NULL) return kui_error;
    if (text == NULL ? e->placeholder == NULL : e->placeholder != NULL && kui__strcmp(text, e->placeholder) == 0) return kui_ok;
    kui__free(ui, e->placeholder);
    e->placeholder = text != NULL ? kui__strndup(ui, text, KVG_STRLEN(text)) : NULL;
    e->placeholder_dirty = kvg_true;
    kui__dirty(e);
    return text != NULL && e->placeholder == NULL ? kui_alloc : kui_ok;
}

static kvg_bool kui__editable(const kui * ui, const kui__element * e);
static const char * kui__plain(const kui * ui, const kui__element * e);
static kvg_bool kui__selectable_text(const kui * ui, const kui__element * e);
static kvg_bool kui__sel_range(const kui * ui, kui__element ** from, kvg_u32 * from_at, kui__element ** to, kvg_u32 * to_at);
static kvg_size kui__selected(const kui * ui, char * out, kvg_size cap);

KUI_EXPORT kui_result kui_select(kui * const ui, const kui_el el, const kvg_u32 anchor, const kvg_u32 caret)
{
    kui__element * const e = kui__get(ui, el);
    if (e == NULL) return kui_error;
    if (!kui__editable(ui, e))
    {
        ui->sel_anchor_el = ui->sel_focus_el = el;
        ui->sel_anchor = anchor;
        ui->sel_focus = caret;
        ui->selecting = kvg_false;
        return kui_ok;
    }
    const kvg_u32 n = kui__utf8_count(e->text);
    e->anchor = anchor < n ? anchor : n;
    e->caret = caret < n ? caret : n;
    e->blink = 0.0f;
    e->reveal = kvg_true;
    e->has_goal = kvg_false;
    return kui_ok;
}

KUI_EXPORT void kui_selection(const kui * const ui, const kui_el el, kvg_u32 * const anchor, kvg_u32 * const caret)
{
    const kui__element * const e = kui__get(ui, el);
    kvg_u32 a = e != NULL ? e->anchor : 0u, c = e != NULL ? e->caret : 0u;
    if (e != NULL && !kui__editable(ui, e))
    {
        // (a text's part of the selection, in its order)
        kui__element * from = NULL, * to = NULL;
        kvg_u32 from_at = 0, to_at = 0;
        a = c = 0u;
        if (kui__sel_range(ui, &from, &from_at, &to, &to_at) && kui__selectable_text(ui, e))
        {
            kvg_bool in = kvg_false;
            for (kui__element * i = ui->root; i != NULL; i = kui__next(ui->root, i, kvg_true))
            {
                if (i == from) in = kvg_true;
                if (i == e && in)
                {
                    a = e == from ? from_at : 0u;
                    c = e == to ? to_at : kui__utf8_count(kui__plain(ui, e));
                }
                if (i == to || i == e) break;
            }
        }
    }
    if (anchor != NULL) *anchor = a;
    if (caret != NULL) *caret = c;
}

KUI_EXPORT kvg_size kui_selected_text(const kui * const ui, char * const out, const kvg_size cap)
{
    if (ui == NULL) return 0u;
    return kui__selected(ui, out, cap);
}

KUI_EXPORT kvg_bool kui_changed(const kui * const ui, const kui_el el)
{
    const kui__element * const e = kui__get(ui, el);
    return e != NULL && e->changed_update == ui->updates && ui->updates != 0u;
}

KUI_EXPORT kvg_bool kui_submitted(const kui * const ui, const kui_el el)
{
    const kui__element * const e = kui__get(ui, el);
    return e != NULL && e->submitted_update == ui->updates && ui->updates != 0u;
}

KUI_EXPORT void kui_focus(kui * const ui, const kui_el el)
{
    if (ui == NULL) return;
    ui->focus_request = el;
    ui->focus_requested = kvg_true;
}

KUI_EXPORT kui_result kui_set_disabled(kui * const ui, const kui_el el, const kvg_bool disabled)
{
    kui__element * const e = kui__get(ui, el);
    if (e == NULL) return kui_error;
    kui__set_state(e, KUI__DISABLED, disabled);
    return kui_ok;
}

KUI_EXPORT kui_result kui_set_draggable(kui * const ui, const kui_el el, const kvg_bool draggable)
{
    kui__element * const e = kui__get(ui, el);
    if (e == NULL) return kui_error;
    e->draggable = draggable;
    return kui_ok;
}

KUI_EXPORT kui_result kui_set_wheel(kui * const ui, const kui_el el, const kvg_bool wheel)
{
    kui__element * const e = kui__get(ui, el);
    if (e == NULL) return kui_error;
    e->wheel = wheel;
    return kui_ok;
}

KUI_EXPORT kui_result kui_set_style(kui * const ui, const kui_el el, const char * const declarations)
{
    kui__element * const e = kui__get(ui, el);
    if (e == NULL) return kui_error;
    if (declarations != NULL && *declarations == '\0') return kui_set_style(ui, el, NULL);
    if (declarations == NULL ? e->style_text == NULL : e->style_text != NULL && kui__strcmp(declarations, e->style_text) == 0) return kui_ok;
    e->inline_n = 0;
    kvg_u32 cap = 0;
    kui__free(ui, e->inline_decls);
    kui__free(ui, e->style_text);
    e->inline_decls = NULL;
    e->style_text = NULL;
    kui__dirty(e);
    if (declarations == NULL) return kui_ok;
    e->style_text = kui__strndup(ui, declarations, KVG_STRLEN(declarations));
    if (e->style_text == NULL) return kui_alloc;
    return kui__parse_decls(ui, declarations, declarations + KVG_STRLEN(declarations), &e->inline_decls, &e->inline_n, &cap, kvg_false) ? kui_ok : kui_alloc;
}

KUI_EXPORT kui_result kui_set_attr(kui * const ui, const kui_el el, const char * const name, const char * const value)
{
    kui__element * const e = kui__get(ui, el);
    if (e == NULL || name == NULL) return kui_error;
    // (a sprite's and a bar's own: before the rest, a bar's value its own)
    if (e->tag == ui->tag_sprite || e->tag == ui->tag_meter)
    {
        // (src: "set/sprite", or "set" (its sprite kept): a sprite by both)
        if (e->tag == ui->tag_sprite && kui__strcmp(name, "src") == 0)
        {
            const char * const slash = value != NULL ? strchr(value, '/') : NULL;
            const kvg_size n = value == NULL ? 0u : slash != NULL ? (kvg_size)(slash - value) : KVG_STRLEN(value);
            char * const set = n > 0u ? kui__strndup(ui, value, n) : NULL;
            if (n > 0u && set == NULL) return kui_alloc;
            const kvg_u32 sa = set != NULL ? kui__atom(ui, set) : 0u;
            const kvg_u32 na = slash != NULL && slash[1] != '\0' ? kui__atom(ui, slash + 1) : e->sprite_name;
            kui__free(ui, set);
            if (sa != e->sprite_set || na != e->sprite_name)
            {
                // (a name that's an animation: played from now)
                if (na != e->sprite_name) e->sprite_start = ui->clock;
                e->sprite_set = sa, e->sprite_name = na, kui__dirty(e);
            }
            return kui_ok;
        }
        const kvg_u32 a = value != NULL && *value != '\0' ? kui__atom(ui, value) : 0u;
        kvg_u32 * slot = NULL;
        if (kui__strcmp(name, "set") == 0) slot = &e->sprite_set;
        else if (kui__strcmp(name, "name") == 0) slot = &e->sprite_name;
        else if (kui__strcmp(name, "track") == 0) slot = &e->bar_track;
        else if (kui__strcmp(name, "fill") == 0) slot = &e->bar_fill;
        else if (kui__strcmp(name, "animation") == 0) slot = &e->sprite_anim;
        if (slot != NULL)
        {
            if (*slot != a)
            {
                *slot = a;
                // (an animation from its start; a name, which may be one)
                if (slot == &e->sprite_anim || slot == &e->sprite_name) e->sprite_start = ui->clock;
                kui__dirty(e);
            }
            return kui_ok;
        }
        if (kui__strcmp(name, "speed") == 0 || (e->tag == ui->tag_meter && kui__strcmp(name, "value") == 0))
        {
            float f = 0.0f, scale = 0.0f, sign = 1.0f;
            for (const char * c = value != NULL ? value : ""; *c != '\0'; c++)
            {
                if (*c == '-') sign = -1.0f;
                else if (*c == '.') scale = 1.0f;
                else if (*c >= '0' && *c <= '9') { f = f * 10.0f + (float)(*c - '0'); if (scale > 0.0f) scale *= 10.0f; }
            }
            f = sign * (scale > 0.0f ? f / scale : f);
            if (name[0] == 's') e->sprite_speed = f > 0.0f ? f : 1.0f;
            else e->bar_value = f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
            return kui_ok;
        }
        if (kui__strcmp(name, "playing") == 0)
        {
            const kvg_bool on = value != NULL && kui__strcmp(value, "false") != 0;
            if (on && !e->sprite_playing) e->sprite_start = ui->clock;
            e->sprite_playing = on;
            return kui_ok;
        }
    }
    if (kui__strcmp(name, "id") == 0) return kui_set_id(ui, el, value);
    if (kui__strcmp(name, "style") == 0) return kui_set_style(ui, el, value);
    if (kui__strcmp(name, "text") == 0) return kui_set_text(ui, el, value);
    if (kui__strcmp(name, "value") == 0) return kui_set_value(ui, el, value);
    if (kui__strcmp(name, "placeholder") == 0) return kui_set_placeholder(ui, el, value);
    if (kui__strcmp(name, "disabled") == 0) return kui_set_disabled(ui, el, value != NULL && kui__strcmp(value, "false") != 0);
    if (kui__strcmp(name, "draggable") == 0) return kui_set_draggable(ui, el, value != NULL && kui__strcmp(value, "false") != 0);
    if (kui__strcmp(name, "data") == 0) return kui_set_data(ui, el, value);
    if (kui__strcmp(name, "paint") == 0)
    {
        const kvg_u32 a = value != NULL && *value != '\0' ? kui__atom(ui, value) : 0u;
        if (value != NULL && *value != '\0' && a == 0u) return kui_alloc;
        if (a != e->paint_name) e->paint_name = a, e->paint_gen++;
        return kui_ok;
    }
    if (kui__strcmp(name, "class") == 0)
    {
        // the same classes (in any order): nothing to do
        kvg_u32 same = 0;
        kvg_bool unchanged = kvg_true;
        for (const char * s = value; unchanged && s != NULL && *s != '\0';)
        {
            while (*s != '\0' && kui__space(*s)) s++;
            const char * const w = s;
            while (*s != '\0' && !kui__space(*s)) s++;
            if (s == w) break;
            const kvg_u32 a = kui__atom_n(ui, w, (kvg_size)(s - w), kvg_false);
            unchanged = a != 0u && kui__has_class_atom(e, a);
            same++;
        }
        if (unchanged && same == e->classes_n) return kui_ok;
        e->classes_n = 0;
        kui__dirty(e);
        for (const char * s = value; s != NULL && *s != '\0';)
        {
            while (*s != '\0' && kui__space(*s)) s++;
            const char * const w = s;
            while (*s != '\0' && !kui__space(*s)) s++;
            if (s == w) break;
            const kvg_u32 a = kui__atom_n(ui, w, (kvg_size)(s - w), kvg_true);
            if (a == 0u || kui__has_class_atom(e, a)) continue;
            if (!kui__grow(ui, (void **)&e->classes, &e->classes_cap, e->classes_n + 1u, sizeof(kvg_u32))) return kui_alloc;
            e->classes[e->classes_n++] = a;
        }
        return kui_ok;
    }
    return kui_error;
}

KUI_EXPORT kui_result kui_set_painter(kui * const ui, const kui_el el, kui_painter * const painter, void * const userdata)
{
    kui__element * const e = kui__get(ui, el);
    if (e == NULL) return kui_error;
    if (e->painter != painter || e->painter_userdata != userdata) e->paint_gen++;
    e->painter = painter;
    e->painter_userdata = userdata;
    return kui_ok;
}

KUI_EXPORT kui_result kui_add_painter(kui * const ui, const char * const name, kui_painter * const painter, void * const userdata)
{
    if (ui == NULL || name == NULL) return kui_error;
    const kvg_u32 a = kui__atom(ui, name);
    if (a == 0u) return kui_alloc;
    kvg_u32 i = 0;
    while (i < ui->painters_n && ui->painters[i].name != a) i++;
    if (i == ui->painters_n)
    {
        if (!kui__grow(ui, (void **)&ui->painters, &ui->painters_cap, ui->painters_n + 1u, sizeof(*ui->painters))) return kui_alloc;
        ui->painters_n++;
    }
    ui->painters[i] = (struct kui__painter){ a, painter, userdata };
    // (the elements painted by it painted again)
    for (kvg_u32 j = 0; j < ui->options.max_elements; j++) if (ui->elements[j].alive && ui->elements[j].paint_name == a) ui->elements[j].paint_gen++;
    return kui_ok;
}

KUI_EXPORT void kui_repaint(kui * const ui, const kui_el el)
{
    kui__element * const e = kui__get(ui, el);
    if (e != NULL) e->paint_gen++;
}

KUI_EXPORT kui_result kui_set_data(kui * const ui, const kui_el el, const char * const data)
{
    kui__element * const e = kui__get(ui, el);
    if (e == NULL) return kui_error;
    if (data == NULL ? e->data == NULL : e->data != NULL && kui__strcmp(data, e->data) == 0) return kui_ok;
    char * const copy = data != NULL ? kui__strndup(ui, data, KVG_STRLEN(data)) : NULL;
    if (data != NULL && copy == NULL) return kui_alloc;
    kui__free(ui, e->data);
    e->data = copy;
    e->paint_gen++;
    return kui_ok;
}

KUI_EXPORT const char * kui_get_data(const kui * const ui, const kui_el el)
{
    const kui__element * const e = kui__get(ui, el);
    return e != NULL ? e->data : NULL;
}

// its painter's box: its content box, as drawn
static void kui__paint_box(const kui__element * const e, float * const x, float * const y, float * const w, float * const h)
{
    const layz_node * const n = &e->node;
    const layz_bounds b = e->drawn;
    *x = b.min.x + n->padding.left, *y = b.min.y + n->padding.top;
    *w = b.max.x - n->padding.right - *x, *h = b.max.y - n->padding.bottom - *y;
    if (!(*w > 0.0f)) *w = 0.0f;
    if (!(*h > 0.0f)) *h = 0.0f;
}

KUI_EXPORT void kui_paint_box(const kui * const ui, const kui_el el, float * const x, float * const y, float * const width, float * const height)
{
    const kui__element * const e = kui__get(ui, el);
    float bx = 0.0f, by = 0.0f, w = 0.0f, h = 0.0f;
    if (e != NULL) kui__paint_box(e, &bx, &by, &w, &h);
    if (x != NULL) *x = bx;
    if (y != NULL) *y = by;
    if (width != NULL) *width = w;
    if (height != NULL) *height = h;
}

KUI_EXPORT kvg_bool kui_get_computed(const kui * const ui, const kui_el el, kui_computed * const computed)
{
    const kui__element * const e = kui__get(ui, el);
    if (e == NULL || computed == NULL) return kvg_false;
    const kui__style * const s = &e->shown;
    *computed = (kui_computed){
        .color = s->color, .background = s->background, .border_color = s->border_color, .border_width = s->border_width,
        .radii = { s->radii[0], s->radii[1], s->radii[2], s->radii[3] }, .font_size = s->font_size, .font_weight = s->font_weight,
        .opacity = s->opacity, .font_family = s->font_family,
        .hover = (e->state & KUI__HOVER) != 0u, .active = (e->state & KUI__ACTIVE) != 0u,
        .focus = (e->state & KUI__FOCUS) != 0u, .disabled = (e->state & KUI__DISABLED) != 0u,
    };
    return kvg_true;
}

KUI_EXPORT kvg_bool kui_pointer(const kui * const ui, layz_point * const point)
{
    if (ui == NULL || !ui->pointer_known) return kvg_false;
    if (point != NULL) *point = ui->pointer;
    return kvg_true;
}

KUI_EXPORT void kui_on_laid_out(kui * const ui, kui_laid_out * const laid_out, void * const userdata)
{
    if (ui == NULL) return;
    ui->laid_out = laid_out;
    ui->laid_out_userdata = userdata;
}

KUI_EXPORT kvg_u32 kui_colors(const kui * const ui)
{
    return ui != NULL ? ui->options.colors : kui_colors_linear;
}

KUI_EXPORT kvg_bool kui_parse_color(const kui * const ui, const char * const css, kvg_color * const color)
{
    if (ui == NULL || css == NULL || color == NULL) return kvg_false;
    const char * s = css;
    while (kui__space(*s)) s++;
    kvg_size n = KVG_STRLEN(s);
    while (n > 0u && kui__space(s[n - 1u])) n--;
    return kui__color(ui, s, n, color);
}

// its painter: its own, else its paint attribute's
static const struct kui__painter * kui__painter_of(const kui * const ui, const kui__element * const e, struct kui__painter * const own)
{
    if (e->painter != NULL)
    {
        *own = (struct kui__painter){ 0u, e->painter, e->painter_userdata };
        return own;
    }
    if (e->paint_name == 0u) return NULL;
    for (kvg_u32 i = 0; i < ui->painters_n; i++) if (ui->painters[i].name == e->paint_name && ui->painters[i].painter != NULL) return &ui->painters[i];
    return NULL;
}

KUI_EXPORT kui_result kui_listen(kui * const ui, const kui_el el, kui_listener * const listener, void * const userdata)
{
    kui__element * const e = kui__get(ui, el);
    if (e == NULL) return kui_error;
    e->listener = listener;
    e->userdata = userdata;
    return kui_ok;
}

KUI_EXPORT layz_bounds kui_bounds(const kui * const ui, const kui_el el)
{
    const kui__element * const e = kui__get(ui, el);
    layz_bounds none = { { 0, 0 }, { 0, 0 } };
    return e != NULL ? e->node.bounds : none;
}

KUI_EXPORT layz_api * kui_input(kui * const ui)
{
    return ui != NULL ? ui->input : NULL;
}

/* ---- components ---- */

// the instances' table made again (ids to index + 1)
static kvg_bool kui__index_instances(kui * const ui)
{
    kvg_u32 cap = ui->instance_table_cap > 0u ? ui->instance_table_cap : 64u;
    while (cap < ui->instances_n * 2u + 2u) cap *= 2u;
    if (cap != ui->instance_table_cap)
    {
        kvg_u32 * const table = (kvg_u32 *)kui__alloc(ui, cap * sizeof(kvg_u32));
        if (table == NULL) return kvg_false;
        kui__free(ui, ui->instance_table);
        ui->instance_table = table;
        ui->instance_table_cap = cap;
    }
    KVG_MEMSET(ui->instance_table, 0, cap * sizeof(kvg_u32));
    for (kvg_u32 i = 0; i < ui->instances_n; i++)
    {
        kvg_u32 h = (kvg_u32)(ui->instances[i].id ^ ui->instances[i].id >> 32) & (cap - 1u);
        while (ui->instance_table[h] != 0u) h = (h + 1u) & (cap - 1u);
        ui->instance_table[h] = i + 1u;
    }
    return kvg_true;
}

static kui__instance * kui__find_instance(const kui * const ui, const kvg_u64 id)
{
    if (ui->instance_table_cap == 0u) return NULL;
    for (kvg_u32 h = (kvg_u32)(id ^ id >> 32) & (ui->instance_table_cap - 1u);; h = (h + 1u) & (ui->instance_table_cap - 1u))
    {
        const kvg_u32 i = ui->instance_table[h];
        if (i == 0u) return NULL;
        if (ui->instances[i - 1u].id == id) return &ui->instances[i - 1u];
    }
}

// instances freed: all, or the build root's not made in this build
static void kui__free_instances(kui * const ui, const kvg_bool all)
{
    // (those in kept ones, not begun as they weren't made again: kept too,
    // as made in this build)
    for (kvg_u32 i = 0; !all && i < ui->instances_n; i++)
    {
        kui__instance * const c = &ui->instances[i];
        if (c->root != ui->build_root || c->seen == ui->builds) continue;
        for (const kui__instance * p = kui__find_instance(ui, c->parent); p != NULL; p = kui__find_instance(ui, p->parent))
        {
            if (p->kept == ui->builds)
            {
                c->seen = ui->builds;
                c->kept = ui->builds;
                break;
            }
            if (p->seen == ui->builds) break;
        }
    }
    kvg_u32 kept = 0;
    for (kvg_u32 i = 0; i < ui->instances_n; i++)
    {
        kui__instance * const c = &ui->instances[i];
        if (all || (c->root == ui->build_root && c->seen != ui->builds))
        {
            kui__free(ui, c->state);
            continue;
        }
        ui->instances[kept++] = *c;
    }
    const kvg_bool changed = kept != ui->instances_n;
    ui->instances_n = kept;
    if (all)
    {
        kui__free(ui, ui->instances);
        ui->instances = NULL;
        ui->instances_cap = 0u;
    }
    else if (changed) kui__index_instances(ui);
}

KUI_EXPORT kvg_u64 kui_hash(const char * s)
{
    kvg_u64 h = 14695981039346656037ull;
    for (; s != NULL && *s != '\0'; s++) h = (h ^ (kvg_u8)*s) * 1099511628211ull;
    return h;
}

KUI_EXPORT void * kui_component_begin(kui * const ui, const char * const name, const kvg_u64 key, const kvg_size state_size, kvg_bool * const fresh)
{
    if (fresh != NULL) *fresh = kvg_false;
    if (ui == NULL || ui->stack_n == 0u) return NULL;
    // who it is: its name, key, the element it's in and the component around
    // it; the same again in this build: the next of them
    const kui__element * const parent = ui->stack[ui->stack_n - 1u].parent;
    kvg_u64 id = kui_hash(name) ^ key * 0x9e3779b97f4a7c15ull ^ (kvg_u64)kui__handle(ui, parent) * 0xc2b2ae3d27d4eb4full ^
        ui->salt * 0x165667b19e3779f9ull;
    kui__instance * c;
    while ((c = kui__find_instance(ui, id)) != NULL && c->seen == ui->builds) id = id * 0x2545f4914f6cdd1dull + 1u;
    if (c == NULL)
    {
        if (!kui__grow(ui, (void **)&ui->instances, &ui->instances_cap, ui->instances_n + 1u, sizeof(kui__instance))) return NULL;
        void * const state = kui__alloc(ui, state_size > 0u ? state_size : 1u);
        if (state == NULL) return NULL;
        KVG_MEMSET(state, 0, state_size > 0u ? state_size : 1u);
        ui->instances[ui->instances_n++] = (kui__instance){ .id = id, .root = ui->build_root, .seen = ui->builds, .state = state };
        if (!kui__index_instances(ui)) return NULL;
        c = kui__find_instance(ui, id);
        if (fresh != NULL) *fresh = kvg_true;
    }
    c->seen = ui->builds;
    c->parent = ui->salt;
    if (!kui__grow(ui, (void **)&ui->comps, &ui->comps_cap, ui->comps_n + 1u, sizeof(kui__comp))) return NULL;
    ui->comps[ui->comps_n++] = (kui__comp){ id, ui->stack[ui->stack_n - 1u].last, ui->stack_n };
    if (!kui__grow(ui, (void **)&ui->salts, &ui->salts_cap, ui->salts_n + 2u, sizeof(kvg_u64))) return NULL;
    ui->salts[ui->salts_n++] = ui->salt;
    ui->salts[ui->salts_n++] = ui->salt_auto;
    ui->salt = id;
    ui->salt_auto = 0u;
    return c->state;
}

KUI_EXPORT void kui_component_end(kui * const ui)
{
    if (ui == NULL || ui->salts_n < 2u) return;
    ui->salt_auto = ui->salts[--ui->salts_n];
    ui->salt = ui->salts[--ui->salts_n];
    // (the elements it made in its parent, for a build that keeps them)
    if (ui->comps_n == 0u) return;
    const kui__comp m = ui->comps[--ui->comps_n];
    kui__instance * const c = kui__find_instance(ui, m.id);
    if (c == NULL || c->kept == ui->builds) return;
    c->keepable = m.depth == ui->stack_n;
    c->first = c->last = 0u;
    c->n = 0u;
    if (!c->keepable) return;
    const kui__build * const b = &ui->stack[ui->stack_n - 1u];
    if (b->last == m.before) return;
    kui__element * const first = m.before != NULL ? m.before->next : b->parent->first;
    kvg_u32 n = 0u;
    for (const kui__element * e = first; e != NULL; e = e->next)
    {
        n++;
        if (e == b->last) break;
    }
    c->first = kui__handle(ui, first);
    c->last = kui__handle(ui, b->last);
    c->n = n;
}

static void kui__insert_after(kui__element * parent, kui__element * prev, kui__element * child);

KUI_EXPORT kvg_bool kui_component_keep(kui * const ui)
{
    if (ui == NULL || ui->comps_n == 0u) return kvg_false;
    const kui__comp * const m = &ui->comps[ui->comps_n - 1u];
    kui__instance * const c = kui__find_instance(ui, m->id);
    if (c == NULL || !c->keepable || m->depth != ui->stack_n) return kvg_false;
    kui__build * const b = &ui->stack[ui->stack_n - 1u];
    // (nothing made since its begin: its elements as they were, untouched
    // this build, nothing happened in them)
    if (b->last != m->before) return kvg_false;
    kui__element * const first = c->n > 0u ? kui__get(ui, c->first) : NULL;
    if (c->n > 0u)
    {
        if (first == NULL) return kvg_false;
        kvg_u32 n = 0u;
        const kui__element * e = first;
        for (; e != NULL && n < c->n; e = e->next, n++)
        {
            if (e->parent != b->parent || !e->immediate || e->seen == ui->builds) return kvg_false;
            if (ui->updates != 0u && e->stirred_update == ui->updates) return kvg_false;
            if (n + 1u == c->n && kui__handle(ui, e) != c->last) return kvg_false;
        }
        if (n != c->n) return kvg_false;
        // (moved into place after what's made before it, in their order)
        kui__element * prev = b->last;
        kui__element * e2 = first;
        for (kvg_u32 i = 0; i < c->n; i++)
        {
            kui__element * const next = e2->next;
            kui__element * const at = prev != NULL ? prev->next : b->parent->first;
            if (e2 != at)
            {
                kui__unlink(e2);
                kui__insert_after(b->parent, prev, e2);
            }
            e2->seen = ui->builds;
            prev = e2;
            e2 = next;
        }
        b->last = prev;
        ui->last = prev;
    }
    c->kept = ui->builds;
    return kvg_true;
}

#ifndef KVG_NO_CRT
KUI_EXPORT const char * kui_fmt(kui * const ui, const char * const format, ...)
{
    if (ui == NULL || format == NULL) return "";
    va_list args;
    va_start(args, format);
    const int n = vsnprintf(NULL, 0, format, args);
    va_end(args);
    if (n < 0) return "";
    // (a chunk with room, else a new one)
    kui__chunk * c = ui->chunks;
    while (c != NULL && c->size - c->used < (kvg_size)n + 1u) c = c->next;
    if (c == NULL)
    {
        const kvg_size size = (kvg_size)n + 1u > 4096u ? (kvg_size)n + 1u : 4096u;
        c = (kui__chunk *)kui__alloc(ui, sizeof(kui__chunk) + size);
        if (c == NULL) return "";
        c->size = size;
        c->used = 0u;
        c->next = ui->chunks;
        ui->chunks = c;
    }
    char * const out = (char *)(c + 1) + c->used;
    va_start(args, format);
    vsnprintf(out, (size_t)n + 1u, format, args);
    va_end(args);
    c->used += (kvg_size)n + 1u;
    return out;
}
#endif

/* ---- immediate ---- */

// something happened in e this update: it and those above it stirred
static void kui__stir(kui * const ui, kui__element * e)
{
    for (; e != NULL && e->stirred_update != ui->updates; e = e->parent) e->stirred_update = ui->updates;
}

static kvg_u64 kui__key_hash(const char * s)
{
    kvg_u64 h = 14695981039346656037ull;
    for (; *s != '\0'; s++) h = (h ^ (kvg_u8)*s) * 1099511628211ull;
    return h;
}

static void kui__insert_after(kui__element * const parent, kui__element * const prev, kui__element * const child)
{
    kui__element * const next = prev != NULL ? prev->next : parent->first;
    child->parent = parent;
    child->prev = prev;
    child->next = next;
    if (prev != NULL) prev->next = child;
    else parent->first = child;
    if (next != NULL) next->prev = child;
    else parent->last = child;
    kui__dirty(child);
}

static kui_result kui__push(kui * const ui, kui__element * const parent)
{
    if (!kui__grow(ui, (void **)&ui->stack, &ui->stack_cap, ui->stack_n + 1u, sizeof(kui__build))) return kui_alloc;
    ui->stack[ui->stack_n++] = (kui__build){ parent, NULL, 0u };
    return kui_ok;
}

// the destroyed: its parent's immediate children not made in this build
static void kui__pop(kui * const ui)
{
    const kui__build b = ui->stack[--ui->stack_n];
    for (kui__element * c = b.parent->first; c != NULL;)
    {
        kui__element * const next = c->next;
        if (c->immediate && c->seen != ui->builds) kui__destroy(ui, c);
        c = next;
    }
    ui->last = b.parent;
}

// the element of tag and key in its place: last build's, or new
static kui__element * kui__place(kui * const ui, const char * const tag, const char * const key, const char * const classes)
{
    if (ui == NULL || ui->stack_n == 0u) return NULL;
    kui__build * const b = &ui->stack[ui->stack_n - 1u];
    const kvg_u32 tag_atom = kui__atom(ui, tag != NULL ? tag : "box");
    // (keyed, indexed and unkeyed keys apart by their top bits)
    kvg_u64 k;
    // (keyed and indexed ones a component's own: its salt mixed in)
    const kvg_u64 salt = ui->salt * 0xd6e8feb86659fd93ull;
    if (key != NULL) k = (kui__key_hash(key) ^ (ui->has_index ? (kvg_u64)ui->next_index * 0x9e3779b97f4a7c15ull : 0u) ^ salt) | (1ull << 63);
    else if (ui->has_index) k = ((((kvg_u64)ui->next_index << 1) ^ salt) & ~(3ull << 62)) | (1ull << 62);
    // (unkeyed in a component: by their place in it, its own)
    else if (ui->salt != 0u) k = (((ui->salt_auto++ * 0x9e3779b97f4a7c15ull) ^ salt) | 1u) & ~(3ull << 62);
    else k = (kvg_u64)b->auto_n++ << 1;
    ui->has_index = kvg_false;

    kui__element * const at = b->last != NULL ? b->last->next : b->parent->first;
    kui__element * found = NULL;
    if (at != NULL && at->immediate && at->key == k && at->seen != ui->builds) found = at;
    for (kui__element * c = b->parent->first; found == NULL && c != NULL; c = c->next)
    {
        if (c->immediate && c->key == k && c->seen != ui->builds) found = c;
    }
    if (found != NULL && found->tag != tag_atom)
    {
        kui__destroy(ui, found);
        found = NULL;
    }
    if (found == NULL)
    {
        found = kui__new(ui, tag_atom);
        if (found == NULL) return NULL;
        found->immediate = kvg_true;
        found->key = k;
    }
    else if (found != at)
    {
        kui__unlink(found);
    }
    if (found->parent == NULL) kui__insert_after(b->parent, b->last, found);
    found->seen = ui->builds;
    b->last = found;
    ui->last = found;
    const kui_el el = kui__handle(ui, found);
    if (kui_set_attr(ui, el, "class", classes) != kui_ok) return NULL;
    return found;
}

KUI_EXPORT kui_result kui_begin(kui * const ui, const kui_el parent)
{
    if (ui == NULL || ui->updating || ui->stack_n > 0u) return kui_error;
    kui__element * const p = parent != 0u ? kui__get(ui, parent) : ui->root;
    if (p == NULL) return kui_error;
    ui->builds++;
    ui->has_index = kvg_false;
    ui->last = NULL;
    ui->build_root = p;
    ui->salt = 0u;
    ui->salt_auto = 0u;
    ui->salts_n = 0u;
    ui->comps_n = 0u;
    for (struct kui__chunk * c = ui->chunks; c != NULL; c = c->next) c->used = 0u;
    return kui__push(ui, p);
}

KUI_EXPORT kui_result kui_end(kui * const ui)
{
    if (ui == NULL || ui->stack_n == 0u) return kui_error;
    const kui_result r = ui->stack_n == 1u && ui->salts_n == 0u ? kui_ok : kui_error;
    while (ui->stack_n > 0u) kui__pop(ui);
    ui->last = NULL;
    ui->salt = 0u;
    ui->salts_n = 0u;
    ui->comps_n = 0u;
    // (components of this build's root not made in it: gone)
    kui__free_instances(ui, kvg_false);
    return r;
}

KUI_EXPORT kui_el kui_open(kui * const ui, const char * const tag, const char * const key, const char * const classes)
{
    kui__element * const e = kui__place(ui, tag, key, classes);
    if (e == NULL || kui__push(ui, e) != kui_ok) return 0u;
    return kui__handle(ui, e);
}

KUI_EXPORT void kui_close(kui * const ui)
{
    // (the build's own parent closes at kui_end)
    if (ui != NULL && ui->stack_n > 1u) kui__pop(ui);
}

KUI_EXPORT kui_el kui_leaf(kui * const ui, const char * const tag, const char * const key, const char * const classes)
{
    kui__element * const e = kui__place(ui, tag, key, classes);
    if (e == NULL) return 0u;
    // (anything it had from a build as a parent goes)
    for (kui__element * c = e->first; c != NULL;)
    {
        kui__element * const next = c->next;
        if (c->immediate) kui__destroy(ui, c);
        c = next;
    }
    return kui__handle(ui, e);
}

KUI_EXPORT kui_el kui_canvas(kui * const ui, const char * const key, const char * const classes, kui_painter * const painter, void * const userdata)
{
    const kui_el el = kui_leaf(ui, "canvas", key, classes);
    if (el != 0u) kui_set_painter(ui, el, painter, userdata);
    return el;
}

KUI_EXPORT kui_el kui_text(kui * const ui, const char * const key, const char * const classes, const char * const text)
{
    const kui_el el = kui_leaf(ui, "text", key, classes);
    if (el != 0u) kui_set_text(ui, el, text);
    return el;
}

KUI_EXPORT kui_el kui_span(kui * const ui, const char * const tag, const char * const key, const char * const classes, const char * const text)
{
    const kui_el el = kui_leaf(ui, tag != NULL ? tag : "span", key, classes);
    if (el != 0u) kui_set_text(ui, el, text);
    return el;
}

KUI_EXPORT int kui_button(kui * const ui, const char * const key, const char * const classes, const char * const label)
{
    const kui_el el = kui_leaf(ui, "button", key, classes);
    if (el == 0u) return 0;
    kui_set_text(ui, el, label);
    return kui_clicked(ui, el);
}

static kvg_bool kui__text_edit(kui * const ui, const char * const tag, const char * const key, const char * const classes, char * const buffer, const kvg_size cap)
{
    const kui_el el = kui_leaf(ui, tag, key, classes);
    if (el == 0u || buffer == NULL || cap == 0u) return kvg_false;
    if (kui_changed(ui, el))
    {
        // (the user's edit into buffer, cut off at a codepoint)
        const char * const v = kui_get_value(ui, el);
        kvg_size n = KVG_STRLEN(v);
        if (n > cap - 1u)
        {
            n = cap - 1u;
            while (n > 0u && ((kvg_u8)v[n] & 0xc0u) == 0x80u) n--;
        }
        KVG_MEMCPY(buffer, v, n);
        buffer[n] = '\0';
        return kvg_true;
    }
    kui_set_value(ui, el, buffer);
    return kvg_false;
}

KUI_EXPORT kvg_bool kui_text_input(kui * const ui, const char * const key, const char * const classes, char * const buffer, const kvg_size cap)
{
    return kui__text_edit(ui, "input", key, classes, buffer, cap);
}

KUI_EXPORT kvg_bool kui_text_area(kui * const ui, const char * const key, const char * const classes, char * const buffer, const kvg_size cap)
{
    return kui__text_edit(ui, "textarea", key, classes, buffer, cap);
}

KUI_EXPORT kvg_bool kui_choose(kui * const ui, const char * const key, const char * const classes, const char * const * const labels, const kvg_u32 labels_n, kvg_u32 * const chosen)
{
    const kui_el el = kui_open(ui, "select", key, classes);
    if (el == 0u) return kvg_false;
    for (kvg_u32 i = 0; i < labels_n; i++)
    {
        kui_index(ui, i);
        const kui_el o = kui_leaf(ui, "option", "option", NULL);
        if (o == 0u) continue;
        kui_set_text(ui, o, labels[i]);
        kui_set_value(ui, o, kui_fmt(ui, "%u", i));
    }
    kui_close(ui);
    if (chosen == NULL) return kvg_false;
    if (kui_changed(ui, el))
    {
        const char * v = kui_get_value(ui, el);
        kvg_u32 i = 0;
        for (; *v >= '0' && *v <= '9'; v++) i = 10u * i + (kvg_u32)(*v - '0');
        *chosen = i;
        return kvg_true;
    }
    kui_set_value(ui, el, kui_fmt(ui, "%u", *chosen));
    return kvg_false;
}

KUI_EXPORT void kui_index(kui * const ui, const kvg_u32 index)
{
    if (ui == NULL) return;
    ui->next_index = index;
    ui->has_index = kvg_true;
}

KUI_EXPORT kui_el kui_last(const kui * const ui)
{
    return ui != NULL ? kui__handle(ui, ui->last) : 0u;
}

KUI_EXPORT void kui_style(kui * const ui, const char * const declarations)
{
    if (ui != NULL && ui->last != NULL) kui_set_style(ui, kui__handle(ui, ui->last), declarations);
}

KUI_EXPORT void kui_id(kui * const ui, const char * const id)
{
    if (ui != NULL && ui->last != NULL) kui_set_id(ui, kui__handle(ui, ui->last), id);
}

KUI_EXPORT void kui_disabled(kui * const ui, const kvg_bool disabled)
{
    if (ui != NULL && ui->last != NULL) kui_set_disabled(ui, kui__handle(ui, ui->last), disabled);
}

KUI_EXPORT void kui_draggable(kui * const ui, const kvg_bool draggable)
{
    if (ui != NULL && ui->last != NULL) kui_set_draggable(ui, kui__handle(ui, ui->last), draggable);
}

KUI_EXPORT kvg_u32 kui_happened(const kui * const ui, const kui_el el)
{
    const kui__element * const e = kui__get(ui, el);
    return e != NULL && e->happened_update == ui->updates ? e->happened : 0u;
}

KUI_EXPORT int kui_clicked(const kui * const ui, const kui_el el)
{
    const kui__element * const e = kui__get(ui, el);
    return e != NULL && e->happened_update == ui->updates ? (int)e->clicks : 0;
}

static kvg_bool kui__state_is(const kui * const ui, const kui_el el, const kvg_u32 bit)
{
    const kui__element * const e = kui__get(ui, el);
    return e != NULL && (e->state & bit) != 0u;
}

static kui__element * kui__element_of(layz_node * node);

KUI_EXPORT kui_el kui_hit(const kui * const ui, const float x, const float y)
{
    if (ui == NULL || ui->root == NULL) return 0u;
    layz_node * const n = layz_hit(&ui->root->node, (layz_point){ x, y });
    return n != NULL ? kui__handle(ui, kui__element_of(n)) : kui__handle(ui, ui->root);
}

KUI_EXPORT kvg_bool kui_hovered(const kui * const ui, const kui_el el) { return kui__state_is(ui, el, KUI__HOVER); }

KUI_EXPORT void kui_force_state(kui * const ui, const kui_el el, const kvg_bool hover, const kvg_bool active)
{
    kui__element * const e = kui__get(ui, el);
    if (e == NULL) return;
    const kvg_u32 forced = (hover ? KUI__HOVER : 0u) | (active ? KUI__ACTIVE : 0u);
    if (forced == e->forced) return;
    e->forced = forced;
    kui__dirty(e);
}

KUI_EXPORT kvg_bool kui_box_model(const kui * const ui, const kui_el el, float padding[4], float gaps[2], kvg_bool * const row,
    kvg_bool * const grid)
{
    const kui__element * const e = kui__get(ui, el);
    if (e == NULL) return kvg_false;
    const layz_node * const n = &e->node;
    if (padding != NULL) padding[0] = n->padding.left, padding[1] = n->padding.top, padding[2] = n->padding.right, padding[3] = n->padding.bottom;
    if (gaps != NULL) gaps[0] = n->gap, gaps[1] = n->line_gap;
    if (row != NULL) *row = n->direction == layz_direction_row;
    if (grid != NULL) *grid = n->grid != NULL;
    return kvg_true;
}

KUI_EXPORT kvg_bool kui_anchored(const kui * const ui, const kui_el el, layz_rect * const rect)
{
    const kui__element * const e = kui__get(ui, el);
    if (e == NULL || e->parent == NULL || e->parent->node.mode != layz_layout_anchor) return kvg_false;
    if (rect != NULL)
    {
        if (e->rect != NULL) *rect = *e->rect;
        else KVG_MEMSET(rect, 0, sizeof(*rect));
    }
    return kvg_true;
}

KUI_EXPORT kvg_u32 kui_grid_tracks(const kui * const ui, const kui_el el, float * const sizes, const kvg_u32 cap, kvg_u32 * const columns_n,
    kvg_u32 * const rows_n)
{
    const kui__element * const e = kui__get(ui, el);
    if (columns_n != NULL) *columns_n = 0u;
    if (rows_n != NULL) *rows_n = 0u;
    if (e == NULL || e->node.grid == NULL || e->node.grid->sizes == NULL) return 0u;
    const layz_grid * const g = e->node.grid;
    const kvg_u32 n = g->columns_used + g->rows_used;
    for (kvg_u32 i = 0; i < n && i < cap; i++) sizes[i] = g->sizes[i].size;
    if (columns_n != NULL) *columns_n = g->columns_used;
    if (rows_n != NULL) *rows_n = g->rows_used;
    return n;
}
KUI_EXPORT kvg_bool kui_active(const kui * const ui, const kui_el el) { return kui__state_is(ui, el, KUI__ACTIVE); }
KUI_EXPORT kvg_bool kui_focused(const kui * const ui, const kui_el el) { return kui__state_is(ui, el, KUI__FOCUS); }

KUI_EXPORT kvg_bool kui_wheeled(const kui * const ui, const kui_el el, layz_point * const delta)
{
    const kvg_bool wheeled = (kui_happened(ui, el) & 1u << layz_event_scroll) != 0u && kui__get(ui, el)->wheel;
    if (delta != NULL) *delta = wheeled ? kui__get(ui, el)->wheeled : (layz_point){ 0.0f, 0.0f };
    return wheeled;
}

KUI_EXPORT kvg_bool kui_dragged(const kui * const ui, const kui_el el, layz_point * const delta)
{
    const kvg_bool dragged = (kui_happened(ui, el) & 1u << layz_event_drag) != 0u;
    if (delta != NULL) *delta = dragged ? kui__get(ui, el)->dragged : (layz_point){ 0.0f, 0.0f };
    return dragged;
}

/* ---- text ---- */

// an input or textarea; a textarea
static kvg_bool kui__editable(const kui * const ui, const kui__element * const e)
{
    return e->tag == ui->tag_input || e->tag == ui->tag_textarea;
}

static kvg_bool kui__multiline(const kui * const ui, const kui__element * const e)
{
    return e->tag == ui->tag_textarea;
}

// a span (span, b, strong, i, em, u, s): in a text, a part of its text
// in its own style
static kvg_bool kui__span(const kui * const ui, const kui__element * const e)
{
    for (int i = 0; i < 7; i++) if (e->tag == ui->tag_spans[i]) return kvg_true;
    return kvg_false;
}

// a text of spans (rich text: shaped from them)
static kvg_bool kui__rich(const kui * const ui, const kui__element * const e)
{
    if (e->tag != ui->tag_text) return kvg_false;
    for (const kui__element * c = e->first; c != NULL; c = c->next) if (kui__span(ui, c)) return kvg_true;
    return kvg_false;
}

static void kui__set_font(scripz_api * const sz, const kui__style * const s)
{
    if (s->font_family != NULL) scripz_set_family(sz, s->font_family);
    scripz_set_size(sz, s->font_size);
    scripz_set_weight(sz, (scripz_u32)s->font_weight);
    scripz_set_italic(sz, s->italic);
    scripz_set_underline(sz, (s->decoration & 1u) != 0u);
    scripz_set_strike(sz, (s->decoration & 2u) != 0u);
    scripz_set_pixel_grid(sz, s->pixelated);
    scripz_set_pixel_unit(sz, s->pixel_unit);
}

// a span's tag: its text's own color's (0: the text's, drawn as it's shown),
// else a koivg text style of its color (made once)
static kvg_u32 kui__color_tag(kui * const ui, const kui__element * const text, const kvg_color color)
{
    if (kvg_color_equal(color, text->style.color) || kvg_get_api() == NULL) return 0u;
    for (kvg_u32 i = 0; i < ui->text_styles_n; i++) if (kvg_color_equal(ui->text_styles[i].color, color)) return ui->text_styles[i].id;
    const kvg_paint paint = { .kind = kvg_paint_color, .data.color = color };
    const kvg_text_style style = { .text = { .fill = paint }, .underline = { .fill = paint }, .strike = { .fill = paint } };
    kvg_u32 id = 0;
    if (kvg_create_text_style(&style, &id) != kvg_ok) return 0u;
    if (!kui__grow(ui, (void **)&ui->text_styles, &ui->text_styles_cap, ui->text_styles_n + 1u, sizeof(ui->text_styles[0])))
    {
        kvg_delete_text_style(id);
        return 0u;
    }
    ui->text_styles[ui->text_styles_n].color = color;
    ui->text_styles[ui->text_styles_n++].id = id;
    return id;
}

// a text's spans (those in spans nested) written, each in a scope of its own
static void kui__write_spans(kui * const ui, scripz_api * const sz, const kui__element * const text, const kui__element * const parent)
{
    for (const kui__element * c = parent->first; c != NULL; c = c->next)
    {
        if (!kui__span(ui, c) || c->style.hidden) continue;
        scripz_push_scope(sz);
        kui__set_font(sz, &c->style);
        scripz_set_tag(sz, kui__color_tag(ui, text, c->style.color));
        if (c->text != NULL) scripz_write(sz, c->text);
        kui__write_spans(ui, sz, text, c);
        scripz_pop_scope(sz);
    }
}

// a span's text's bytes, its spans' with it
static kvg_size kui__spans_len(const kui * const ui, const kui__element * const parent)
{
    kvg_size n = 0;
    for (const kui__element * c = parent->first; c != NULL; c = c->next)
    {
        if (!kui__span(ui, c)) continue;
        n += (c->text != NULL ? KVG_STRLEN(c->text) : 0u) + kui__spans_len(ui, c);
    }
    return n;
}

// a text's spans' text, in the order they're written (those shown)
static char * kui__spans_copy(const kui * const ui, const kui__element * const parent, char * out)
{
    for (const kui__element * c = parent->first; c != NULL; c = c->next)
    {
        if (!kui__span(ui, c) || c->style.hidden) continue;
        const kvg_size n = c->text != NULL ? KVG_STRLEN(c->text) : 0u;
        KVG_MEMCPY(out, c->text, n);
        out = kui__spans_copy(ui, c, out + n);
    }
    return out;
}

// an element's text as its carets count it: an input's or a text's, a
// rich text's its spans'
static const char * kui__plain(const kui * const ui, const kui__element * const e)
{
    if (!kui__editable(ui, e) && kui__rich(ui, e)) return e->rich_text != NULL ? e->rich_text : "";
    return e->text != NULL ? e->text : "";
}

// a string shaped at e's font into *shaped (its capacity grown as needed);
// text NULL: e's spans (rich text)
static kui_result kui__shape_text(kui * const ui, const kui__element * const e, const char * const text, scripz_text ** const shaped,
    scripz_size * const capacity)
{
    scripz_api * const sz = kvg_get_text_builder();
    if (sz == NULL) return kui_ok;
    // (its text shaped again: its flow and measures gone)
    if (shaped == &e->shaped)
    {
        ((kui__element *)e)->flow_valid = kvg_false;
        ((kui__element *)e)->measured_valid = kvg_false;
    }
    for (;;)
    {
        if (*shaped == NULL)
        {
            if (*capacity == 0u) *capacity = 4096u + 64u * (scripz_size)(text != NULL ? KVG_STRLEN(text) : kui__spans_len(ui, e));
            if (scripz_text_init_alloc(shaped, *capacity, &ui->allocator) != scripz_ok) return kui_alloc;
        }
        scripz_text_reset(*shaped);
        scripz_begin(sz, *shaped);
        kui__set_font(sz, &e->style);
        if (text != NULL) scripz_write(sz, text);
        else kui__write_spans(ui, sz, e, e);
        if (scripz_end(sz) == scripz_ok) return kui_ok;
        // (too long for its buffer: a bigger one)
        scripz_text_deinit_alloc(*shaped, &ui->allocator);
        *shaped = NULL;
        if (*capacity >= (1u << 26)) return kui_alloc;
        *capacity *= 2u;
    }
}

// an element's text (or its placeholder) flowed at width; out of room (its
// lines need more than its shaping did: a wrapped textarea's), shaped again
// in twice as much, and flowed again
static void kui__flow(kui * const ui, kui__element * const e, const kvg_bool placeholder, const float width)
{
    scripz_text ** const shaped = placeholder ? &e->placeholder_shaped : &e->shaped;
    scripz_size * const capacity = placeholder ? &e->placeholder_capacity : &e->text_capacity;
    // (flowed there already: as it is; layout measures every update)
    if (!placeholder && e->flow_valid && e->flowed == width && *shaped != NULL) return;
    e->shape_gen++;
    if (!placeholder) e->flowed = width;
    for (int tries = 0; *shaped != NULL && tries < 12; tries++)
    {
        // (any failure: out of room, as it's reported or not)
        const scripz_result flowed = scripz_text_flow(*shaped, width);
        if (flowed == scripz_ok && !placeholder) e->flow_valid = kvg_true;
        if (flowed == scripz_ok || *capacity >= (1u << 26)) return;
        scripz_text_deinit_alloc(*shaped, &ui->allocator);
        *shaped = NULL;
        *capacity *= 2u;
        const char * const text = placeholder ? (e->placeholder != NULL && e->placeholder[0] != '\0' ? e->placeholder : " ") :
            kui__rich(ui, e) ? NULL : e->text;
        if (!placeholder) e->carets_dirty = kvg_true;
        if (kui__shape_text(ui, e, text, shaped, capacity) != kui_ok) return;
    }
}

static kui_result kui__input_shape(kui * ui, kui__element * e);

// an element's text shaped at its style's font (scripz, through koivg's);
// an input's on one line, and its placeholder (or " ", for its height)
static kui_result kui__shape(kui * const ui, kui__element * const e)
{
    const kvg_bool input = kui__editable(ui, e);
    // (a textarea's wrapped at its width, as it was laid out)
    const float flow = kui__multiline(ui, e) && e->flow_width > 0.0f ? e->flow_width : 1.0e6f;
    if (input && (e->placeholder_dirty || e->placeholder_shaped == NULL) && kvg_get_text_builder() != NULL)
    {
        const kui_result r = kui__shape_text(ui, e, e->placeholder != NULL && e->placeholder[0] != '\0' ? e->placeholder : " ",
            &e->placeholder_shaped, &e->placeholder_capacity);
        if (r != kui_ok) return r;
        kui__flow(ui, e, kvg_true, flow);
        e->placeholder_dirty = kvg_false;
    }
    // (an input's as paragraphs)
    if (input && kvg_get_text_builder() != NULL) return e->text_dirty || e->carets_dirty || e->paras_n == 0u ? kui__input_shape(ui, e) : kui_ok;
    const kvg_bool rich = !input && kui__rich(ui, e);
    if (!e->text_dirty || (e->text == NULL && !rich)) return kui_ok;
    if (rich)
    {
        // (its spans' text, for its carets and what's copied of it)
        char * const plain = (char *)kui__alloc(ui, kui__spans_len(ui, e) + 1u);
        if (plain == NULL) return kui_alloc;
        *kui__spans_copy(ui, e, plain) = '\0';
        kui__free(ui, e->rich_text);
        e->rich_text = plain;
    }
    // (no koivg api: not shaped, nor measured; kui's logic without drawing)
    if (kvg_get_text_builder() == NULL)
    {
        e->carets_dirty = kvg_true;
        return kui_ok;
    }
    const kui_result r = kui__shape_text(ui, e, rich ? NULL : e->text, &e->shaped, &e->text_capacity);
    if (r != kui_ok) return r;
    if (input) kui__flow(ui, e, kvg_false, flow);
    e->shaped_family = e->style.font_family;
    e->shaped_italic = e->style.italic;
    e->shaped_decoration = e->style.decoration;
    e->shaped_pixelated = e->style.pixelated;
    e->shaped_pixel_unit = e->style.pixel_unit;
    e->shaped_size = e->style.font_size;
    e->shaped_weight = e->style.font_weight;
    e->text_dirty = kvg_false;
    e->carets_dirty = kvg_true;
    e->shape_gen++;
    return kui_ok;
}

static void kui__text_width(const layz_node * const n, void * const userdata, float * const min, float * const width)
{
    kui * const ui = (kui *)userdata;
    kui__element * const e = (kui__element *)n;
    float h;
    *min = *width = 0.0f;
    // (measured since it was shaped: as it was)
    if (e->measured_valid && e->shaped != NULL)
    {
        *min = e->measured_min, *width = e->measured_width;
        e->natural = *width;
        return;
    }
    kui__flow(ui, e, kvg_false, 1.0f);
    if (e->shaped != NULL) scripz_text_measure(e->shaped, min, &h);
    kui__flow(ui, e, kvg_false, 1.0e6f);
    if (e->shaped != NULL) scripz_text_measure(e->shaped, width, &h);
    e->natural = *width;
    e->measured_min = *min, e->measured_width = *width;
    e->measured_valid = e->shaped != NULL && e->flow_valid;
}

static float kui__text_height(const layz_node * const n, void * const userdata, const float width)
{
    kui * const ui = (kui *)userdata;
    kui__element * const e = (kui__element *)n;
    float w = 0.0f, h = 0.0f;
    // (at its natural width, unwrapped: scripz wraps a hair before it; lines
    // centered or to the right are aligned in its width, so flowed in it)
    const float room = e->natural + 1.0f > width ? e->natural + 1.0f : width;
    kui__flow(ui, e, kvg_false, width < e->natural ? width : e->style.text_align != 0u ? room : 1.0e6f);
    if (e->shaped != NULL) scripz_text_measure(e->shaped, &w, &h);
    return h;
}

// its first line's baseline (flowed as its height was measured)
static float kui__text_baseline(const layz_node * const n, void * const userdata, const float width)
{
    (void)userdata, (void)width;
    const kui__element * const e = (const kui__element *)n;
    const scripz_segment * const line = e->shaped != NULL ? scripz_text_get_line(e->shaped, 0) : NULL;
    if (line != NULL) return line->y;
    float w = 0.0f, h = 0.0f;
    if (e->shaped != NULL) scripz_text_measure(e->shaped, &w, &h);
    return h;
}

// a select: its widest option's text, as tall as its option's
/* ---- sprites ---- */

KUI_EXPORT kui_result kui_add_sprites(kui * const ui, const char * const name, const spritez_set * const set, const kvg_u32 * const images)
{
    if (ui == NULL || name == NULL || set == NULL || (images == NULL && set->images_n > 0u)) return kui_error;
    const kvg_u32 a = kui__atom(ui, name);
    if (a == 0u) return kui_alloc;
    kvg_u32 i = 0;
    while (i < ui->sprite_sets_n && ui->sprite_sets[i].name != a) i++;
    if (i == ui->sprite_sets_n)
    {
        if (!kui__grow(ui, (void **)&ui->sprite_sets, &ui->sprite_sets_cap, ui->sprite_sets_n + 1u, sizeof(*ui->sprite_sets))) return kui_alloc;
        ui->sprite_sets[ui->sprite_sets_n++] = (struct kui__sprites){ a, NULL, NULL, NULL, NULL, kvg_false };
    }
    kvg_u32 * const copy = set->images_n > 0u ? (kvg_u32 *)kui__alloc(ui, set->images_n * sizeof(kvg_u32)) : NULL;
    if (set->images_n > 0u && copy == NULL) return kui_alloc;
    for (kvg_u32 k = 0; k < set->images_n; k++) copy[k] = images[k];
    kui__free(ui, ui->sprite_sets[i].images);
    kui__free(ui, ui->sprite_sets[i].textures);
    kui__free(ui, ui->sprite_sets[i].owned);
    ui->sprite_sets[i].set = set;
    ui->sprite_sets[i].images = copy;
    ui->sprite_sets[i].textures = NULL, ui->sprite_sets[i].owned = NULL, ui->sprite_sets[i].flip = kvg_false;
    // (what's drawn from it: drawn again)
    for (kvg_u32 j = 0; j < ui->options.max_elements; j++) if (ui->elements[j].alive) ui->elements[j].dirty = kvg_true;
    return kui_ok;
}

KUI_EXPORT kui_result kui_add_texture_sprites(kui * const ui, const char * const name, const char * const body, const kvg_texture * const textures,
    const kvg_u32 textures_n, const kvg_bool flip_y)
{
    if (ui == NULL || name == NULL || body == NULL || textures == NULL || textures_n == 0u) return kui_error;
    static char src[1024], aseprite[1024];
    spritez_set_options count = { .max_images = textures_n, .names_capacity = 64u + 16u * textures_n };
    kui_result r = kui__sheet_decls(ui, body, NULL, &count, src, aseprite);
    if (r != kui_ok) return r;
    if (count.max_sprites == 0u) count.max_sprites = 1u;
    if (count.max_frames == 0u) count.max_frames = 1u;
    if (count.max_animations == 0u) count.max_animations = 1u;
    spritez_size bytes = 0;
    spritez_set * set = NULL;
    (void)spritez_set_init(&set, &count, 0, NULL, &bytes);
    void * const memory = kui__alloc(ui, bytes);
    kvg_texture * const copy = (kvg_texture *)kui__alloc(ui, textures_n * sizeof(kvg_texture));
    if (memory == NULL || copy == NULL || spritez_set_init(&set, &count, bytes, memory, &bytes) != spritez_ok)
    {
        kui__free(ui, memory), kui__free(ui, copy);
        return kui_alloc;
    }
    // its images: the textures' sizes
    for (kvg_u32 i = 0; i < textures_n && r == kui_ok; i++)
    {
        copy[i] = textures[i];
        copy[i].transform = NULL, copy[i].rect = NULL, copy[i].tint = NULL;
        // (its own quality: nearest, else as kui draws it)
        if (copy[i].quality != kvg_quality_nearest) copy[i].quality = kvg_quality_medium;
        kvg_u32 w = 0, h = 0;
        if (textures[i].cpu != NULL) w = textures[i].cpu->width, h = textures[i].cpu->height;
        else if (textures[i].texture != NULL)
        {
            const koi_texture_desc d = koi_texture_get_desc(textures[i].texture);
            w = d.width, h = d.height;
        }
        // (named by its index)
        char image[12];
        kvg_u32 at = sizeof(image) - 1u, v = i;
        image[at] = '\0';
        do image[--at] = (char)('0' + v % 10u), v /= 10u; while (v > 0u && at > 0u);
        if (w == 0u || h == 0u || w > 65535u || h > 65535u || spritez_add_image(set, image + at, (spritez_u16)w, (spritez_u16)h, NULL) != spritez_ok) r = kui_error;
    }
    if (r == kui_ok) r = kui__sheet_decls(ui, body, set, &count, src, aseprite);
    kvg_u32 * const none = (kvg_u32 *)kui__alloc(ui, textures_n * sizeof(kvg_u32));
    if (r == kui_ok && none == NULL) r = kui_alloc;
    if (r == kui_ok)
    {
        for (kvg_u32 i = 0; i < textures_n; i++) none[i] = 0u;
        r = kui_add_sprites(ui, name, set, none);
    }
    kui__free(ui, none);
    if (r != kui_ok)
    {
        kui__free(ui, memory), kui__free(ui, copy);
        return r;
    }
    // (kui_add_sprites made it a set of images: textures now, kui's own)
    const kvg_u32 a = kui__atom(ui, name);
    for (kvg_u32 i = 0; i < ui->sprite_sets_n; i++)
    {
        if (ui->sprite_sets[i].name != a) continue;
        ui->sprite_sets[i].textures = copy, ui->sprite_sets[i].owned = memory, ui->sprite_sets[i].flip = flip_y;
    }
    return kui_ok;
}

KUI_EXPORT const kui_options * kui_get_options(const kui * const ui)
{
    return ui != NULL ? &ui->options : NULL;
}

KUI_EXPORT void kui_view(const kui * const ui, float * const x, float * const y, float * const scale)
{
    if (x != NULL) *x = ui != NULL ? ui->view_x : 0.0f;
    if (y != NULL) *y = ui != NULL ? ui->view_y : 0.0f;
    if (scale != NULL) *scale = ui != NULL ? ui->view_scale : 1.0f;
}

static const struct kui__sprites * kui__sprites_of(const kui * const ui, const kvg_u32 name)
{
    for (kvg_u32 i = 0; i < ui->sprite_sets_n; i++) if (ui->sprite_sets[i].name == name) return &ui->sprite_sets[i];
    return NULL;
}

// a sprite by its set's name and its own: its set (and *sprite), NULL none
static const struct kui__sprites * kui__find_sprite(const kui * const ui, const kvg_u32 set, const char * const name, kvg_u32 * const sprite)
{
    const struct kui__sprites * const s = set != 0u && name != NULL ? kui__sprites_of(ui, set) : NULL;
    if (s == NULL) return NULL;
    *sprite = spritez_find_sprite(s->set, name);
    return *sprite != SPRITEZ_NONE ? s : NULL;
}

// sprite(set, name) and the words after it ("fill", "tile", ...): its set
// (and *sprite), NULL none; *words where they start
static const struct kui__sprites * kui__sprite_ref(kui * const ui, const char * const css, kvg_u32 * const sprite, const char ** const words)
{
    if (css == NULL) return NULL;
    const char * s = css;
    while (kui__space(*s)) s++;
    if (kui__strncmp(s, "sprite(", 7) != 0) return NULL;
    s += 7;
    while (kui__space(*s)) s++;
    const char * const set = s;
    while (*s != '\0' && *s != ',' && *s != ')' && !kui__space(*s)) s++;
    const kvg_size set_n = (kvg_size)(s - set);
    while (kui__space(*s) || *s == ',') s++;
    const char * const name = s;
    while (*s != '\0' && *s != ')') s++;
    kvg_size name_n = (kvg_size)(s - name);
    while (name_n > 0u && kui__space(name[name_n - 1u])) name_n--;
    if (*s == ')') s++;
    if (words != NULL) *words = s;
    char buffer[256];
    if (name_n == 0u || name_n >= sizeof(buffer)) return NULL;
    KVG_MEMCPY(buffer, name, name_n);
    buffer[name_n] = '\0';
    return kui__find_sprite(ui, kui__atom_n(ui, set, set_n, kvg_false), buffer, sprite);
}

// a <sprite>'s sprite now: its name's, or its animation's frame at kui's
// clock (playing: from its start, at its speed; else its first)
static const struct kui__sprites * kui__sprite_now(const kui * const ui, const kui__element * const e, kvg_u32 * const sprite, kvg_bool * const moving)
{
    if (moving != NULL) *moving = kvg_false;
    const struct kui__sprites * const s = e->sprite_set != 0u ? kui__sprites_of(ui, e->sprite_set) : NULL;
    if (s == NULL) return NULL;
    // (its name no sprite of the set's but an animation: that animation,
    // played from when it was named: src="walker/walk", an engine's clip)
    kvg_u32 anim_name = e->sprite_anim;
    if (anim_name == 0u && e->sprite_name != 0u && spritez_find_sprite(s->set, kui__atom_string(ui, e->sprite_name)) == SPRITEZ_NONE &&
        spritez_find_animation(s->set, kui__atom_string(ui, e->sprite_name)) != SPRITEZ_NONE) anim_name = e->sprite_name;
    if (anim_name != 0u)
    {
        const kvg_u32 a = spritez_find_animation(s->set, kui__atom_string(ui, anim_name));
        const spritez_animation * const anim = spritez_get_animation(s->set, a);
        if (anim == NULL) return NULL;
        const kvg_u32 duration = spritez_animation_duration(s->set, a);
        kvg_u32 ms = 0;
        if (e->sprite_playing && duration > 0u)
        {
            const double speed = e->sprite_speed > 0.0f ? e->sprite_speed : 1.0f;
            const double t = (ui->clock - e->sprite_start) * 1000.0 * speed;
            const double total = anim->repeat > 0u ? (double)duration * anim->repeat : -1.0;
            if (total >= 0.0 && t >= total) ms = duration - 1u;
            else
            {
                ms = (kvg_u32)((t > 0.0 ? t : 0.0) - (double)duration * (double)(kvg_u64)((t > 0.0 ? t : 0.0) / (double)duration));
                if (moving != NULL) *moving = kvg_true;
            }
        }
        const spritez_frame * const f = spritez_get_frame(s->set, a, spritez_frame_at(s->set, a, ms));
        if (f == NULL) return NULL;
        *sprite = f->sprite;
        return s;
    }
    return e->sprite_name != 0u ? kui__find_sprite(ui, e->sprite_set, kui__atom_string(ui, e->sprite_name), sprite) : NULL;
}

// a <sprite>'s and a <bar>'s natural size: its sprite's (a bar's track's)
static void kui__sprite_size(kui * const ui, const kui__element * const e, float * const w, float * const h)
{
    kvg_u32 sprite = SPRITEZ_NONE;
    const struct kui__sprites * const s = e->tag == ui->tag_meter ?
        kui__sprite_ref(ui, e->bar_track != 0u ? kui__atom_string(ui, e->bar_track) : NULL, &sprite, NULL) : kui__sprite_now(ui, e, &sprite, NULL);
    const spritez_sprite * const sp = s != NULL ? spritez_get_sprite(s->set, sprite) : NULL;
    *w = sp != NULL ? (float)sp->width : 0.0f;
    *h = sp != NULL ? (float)sp->height : 0.0f;
}

static void kui__sprite_width(const layz_node * const n, void * const userdata, float * const min, float * const width)
{
    float h;
    kui__sprite_size((kui *)userdata, (const kui__element *)n, width, &h);
    *min = *width;
}

static float kui__sprite_height(const layz_node * const n, void * const userdata, const float width)
{
    float w, h;
    (void)width;
    kui__sprite_size((kui *)userdata, (const kui__element *)n, &w, &h);
    return h;
}

// spritez's pieces drawn from a set's image (nearest where it's pixelated)
static void kui__draw_pieces(const struct kui__sprites * const s, const spritez_piece * const pieces, const spritez_size n, const kvg_bool pixelated, const float o,
    const kvg_tint * const tint)
{
    kvg_image_piece kp[64];
    const kvg_quality q = pixelated ? kvg_quality_nearest : kvg_quality_medium;
    kvg_push_scope();
    if (o < 1.0f) kvg_set_object_opacity(o);
    for (spritez_size i = 0; i < n;)
    {
        const kvg_u32 image = pieces[i].image;
        spritez_size k = 0;
        while (i < n && k < 64u && pieces[i].image == image)
        {
            kp[k++] = (kvg_image_piece){ pieces[i].sx, pieces[i].sy, pieces[i].sw, pieces[i].sh, pieces[i].dx, pieces[i].dy, pieces[i].dw, pieces[i].dh };
            i++;
        }
        if (image < s->set->images_n && s->textures != NULL)
            kvg_draw_texture_pieces(&s->textures[image], kp, k, s->textures[image].quality == kvg_quality_nearest ? kvg_quality_nearest : q, tint, s->flip);
        else if (image < s->set->images_n) kvg_draw_image_pieces(s->images[image], kp, k, q, tint);
    }
    kvg_pop_scope();
}

// a sprite's nine-slice into a box, by fill (0xff: its own), its centre or not
static void kui__draw_slices(const struct kui__sprites * const s, const kvg_u32 sprite, const layz_bounds b, const kvg_u32 fill,
    const kvg_bool center, const kvg_bool pixelated, const float o, const kvg_tint * const tint)
{
    const spritez_sprite * const sp = spritez_get_sprite(s->set, sprite);
    if (sp == NULL) return;
    spritez_piece pieces[512];
    const spritez_fill f = fill == 0xffu ? (spritez_fill)sp->fill : (spritez_fill)fill;
    spritez_size n = spritez_nine_slice_with(s->set, sprite, b.min.x, b.min.y, b.max.x - b.min.x, b.max.y - b.min.y, f, center, pieces, 512);
    if (n > 512u) n = 512u;
    kui__draw_pieces(s, pieces, n, pixelated, o, tint);
}

// background-size: auto (the sprite's), cover, contain, or a width and a
// height (px or a percent of the box; one: the height by the sprite's
// aspect)
static void kui__background_size(const char * const text, const float w, const float h, const float sw, const float sh,
    float * const tw, float * const th)
{
    *tw = sw, *th = sh;
    if (text == NULL || !(sw > 0.0f) || !(sh > 0.0f)) return;
    const char * p = text;
    const char * const end = text + KVG_STRLEN(text);
    while (p < end && kui__space(*p)) p++;
    if (kui__strncmp(p, "cover", 5) == 0 || kui__strncmp(p, "contain", 7) == 0)
    {
        const float kx = w / sw, ky = h / sh;
        const float k = p[2] == 'v' ? (kx > ky ? kx : ky) : (kx < ky ? kx : ky);
        *tw = sw * k, *th = sh * k;
        return;
    }
    float v[2] = { -1.0f, -1.0f };
    for (int i = 0; i < 2 && p < end; i++)
    {
        while (p < end && kui__space(*p)) p++;
        if (kui__strncmp(p, "auto", 4) == 0) { p += 4; continue; }
        const char * after = NULL;
        const float x = kui__number(p, end, &after);
        if (after == NULL) break;
        p = after;
        if (p < end && *p == '%') v[i] = x * 0.01f * (i == 0 ? w : h), p++;
        else
        {
            v[i] = x;
            if (p + 1 < end && p[0] == 'p' && p[1] == 'x') p += 2;
        }
    }
    if (v[0] >= 0.0f && v[1] >= 0.0f) *tw = v[0], *th = v[1];
    else if (v[0] >= 0.0f) *tw = v[0], *th = v[0] * sh / sw;
    else if (v[1] >= 0.0f) *th = v[1], *tw = v[1] * sw / sh;
}

// -kui-fill: <method> <amount> [<origin>] [counterclockwise], UGUI's filled
// image: its drawing clipped to the part filled (horizontal: from the left
// or right; vertical: from the bottom or top; radial90 from a corner,
// radial180 from an edge's middle, radial360 from its centre, starting
// toward its origin, clockwise or not). 0: nothing drawn (false); 1 or
// none: no clip (false, *clip false); else a clip pushed (true)
static kvg_bool kui__fill_clip(const char * const text, const layz_bounds b, kvg_bool * const draw)
{
    *draw = kvg_true;
    if (text == NULL) return kvg_false;
    const char * p = text;
    const char * const end = text + KVG_STRLEN(text);
    const char * words[4];
    kvg_size lens[4];
    int n = 0;
    while (p < end && n < 4)
    {
        while (p < end && kui__space(*p)) p++;
        if (p >= end) break;
        words[n] = p;
        while (p < end && !kui__space(*p)) p++;
        lens[n] = (kvg_size)(p - words[n]);
        n++;
    }
    if (n < 2) return kvg_false;
    const char * after = NULL;
    float amount = kui__number(words[1], words[1] + lens[1], &after);
    if (after == NULL || amount >= 1.0f) return kvg_false;
    if (!(amount > 0.0f)) { *draw = kvg_false; return kvg_false; }
    kvg_bool ccw = kvg_false;
    const char * origin = NULL;
    kvg_size origin_n = 0;
    for (int i = 2; i < n; i++)
    {
        if (kui__word_is(words[i], lens[i], "counterclockwise") || kui__word_is(words[i], lens[i], "ccw")) ccw = kvg_true;
        else origin = words[i], origin_n = lens[i];
    }
    #define KUI__ORIGIN(w) (origin != NULL && kui__word_is(origin, origin_n, w))
    const float x = b.min.x, y = b.min.y, w = b.max.x - b.min.x, h = b.max.y - b.min.y;
    const char * const m = words[0];
    const kvg_size mn = lens[0];
    if (kui__word_is(m, mn, "horizontal"))
    {
        kvg_clip_rect(KUI__ORIGIN("right") ? x + w * (1.0f - amount) : x, y, w * amount, h);
        return kvg_true;
    }
    if (kui__word_is(m, mn, "vertical"))
    {
        kvg_clip_rect(x, KUI__ORIGIN("top") ? y : y + h * (1.0f - amount), w, h * amount);
        return kvg_true;
    }
    // (radial: a pie from its centre, its directions in degrees, y down:
    // 0 right, 90 down; clockwise increasing; its angles UGUI's, each
    // quarter's square to its box: 45 its corner)
    float cx = x + 0.5f * w, cy = y + 0.5f * h, start, range, sx = 0.5f * w, sy = 0.5f * h;
    if (kui__word_is(m, mn, "radial90"))
    {
        // (from a corner: its inward direction, the quarter about it)
        const kvg_bool top = KUI__ORIGIN("top-left") || KUI__ORIGIN("top-right"), right = KUI__ORIGIN("top-right") || KUI__ORIGIN("bottom-right");
        cx = right ? x + w : x, cy = top ? y : y + h, sx = w, sy = h;
        const float in = right ? (top ? 135.0f : 225.0f) : (top ? 45.0f : 315.0f);
        range = 90.0f, start = ccw ? in + 45.0f : in - 45.0f;
    }
    else if (kui__word_is(m, mn, "radial180"))
    {
        // (from an edge's middle: the half inward of it)
        float in = 270.0f;
        sy = h;
        if (KUI__ORIGIN("top")) cy = y, in = 90.0f;
        else if (KUI__ORIGIN("left")) cx = x, in = 0.0f, sx = w, sy = 0.5f * h;
        else if (KUI__ORIGIN("right")) cx = x + w, in = 180.0f, sx = w, sy = 0.5f * h;
        else cy = y + h;
        range = 180.0f, start = ccw ? in + 90.0f : in - 90.0f;
    }
    else if (kui__word_is(m, mn, "radial360"))
    {
        range = 360.0f;
        start = KUI__ORIGIN("right") ? 0.0f : KUI__ORIGIN("top") ? 270.0f : KUI__ORIGIN("left") ? 180.0f : 90.0f;
    }
    else return kvg_false;
    #undef KUI__ORIGIN
    // (its arc far outside the box: the chords between its points outside it too)
    const float r = 4.0f, sweep = (ccw ? -range : range) * amount;
    const int steps = 2 + (int)((sweep < 0.0f ? -sweep : sweep) / 10.0f);
    kvg_begin_clip();
    kvg_move_to(cx, cy);
    for (int i = 0; i <= steps; i++)
    {
        const float a = (start + sweep * (float)i / (float)steps) * 0.017453292f;
        // (its direction's tangent as UGUI's: at most 1 a quarter's side)
        const float c = KVG_COSF(a), sn = KVG_SINF(a);
        kvg_line_to(cx + r * sx * c, cy + r * sy * sn);
    }
    kvg_close();
    kvg_end_clip();
    return kvg_true;
}

// its background-image (a sprite: tiled from its top left, or once) and
// border-image (a sprite's nine-slice: its fill keyword's, tile, stretch or
// round)
static void kui__draw_sprite_style(kui * const ui, const kui__element * const e, const layz_bounds b, const float o)
{
    const kui__style * const s = &e->shown;
    kvg_u32 sprite = SPRITEZ_NONE;
    const char * words = NULL;
    const kvg_tint tinted = { kvg_tint_multiply, s->tint };
    const kvg_tint * const tint = s->tinted ? &tinted : NULL;
    const struct kui__sprites * set = kui__sprite_ref(ui, s->background_image, &sprite, &words);
    if (set != NULL)
    {
        const spritez_sprite * const sp = spritez_get_sprite(set->set, sprite);
        const float w = b.max.x - b.min.x, h = b.max.y - b.min.y;
        if (sp != NULL && w > 0.0f && h > 0.0f)
        {
            spritez_piece pieces[512];
            spritez_size n = 0;
            const float sw = (float)sp->rect.w, sh = (float)sp->rect.h;
            // (each tile's size: background-size's, else the sprite's)
            float tw = sw, th = sh;
            kui__background_size(s->background_size, w, h, sw, sh, &tw, &th);
            if (tw > 0.0f && th > 0.0f)
                for (float y = 0.0f; y < h && n < 512u; y += th)
                {
                    for (float x = 0.0f; x < w && n < 512u; x += tw)
                    {
                        // (a tile cut at the box's edge: as much of the sprite)
                        const float pw = w - x < tw ? w - x : tw, ph = h - y < th ? h - y : th;
                        pieces[n++] = (spritez_piece){ sp->image, sp->rect.x, sp->rect.y, pw * sw / tw, ph * sh / th, b.min.x + x, b.min.y + y, pw, ph };
                        if (!s->background_repeat) break;
                    }
                    if (!s->background_repeat) break;
                }
            kui__draw_pieces(set, pieces, n, s->pixelated, o, tint);
        }
    }
    set = kui__sprite_ref(ui, s->border_image, &sprite, &words);
    if (set != NULL)
    {
        kvg_u32 fill = 0xffu;
        kvg_bool center = kvg_false;
        for (const char * w = words; w != NULL && *w != '\0';)
        {
            while (kui__space(*w)) w++;
            const char * const word = w;
            while (*w != '\0' && !kui__space(*w)) w++;
            const kvg_size n = (kvg_size)(w - word);
            if (kui__word_is(word, n, "fill")) center = kvg_true;
            else if (kui__word_is(word, n, "tile") || kui__word_is(word, n, "repeat")) fill = spritez_fill_tile;
            else if (kui__word_is(word, n, "stretch")) fill = spritez_fill_stretch;
            else if (kui__word_is(word, n, "round")) fill = spritez_fill_round;
        }
        kui__draw_slices(set, sprite, b, fill, center, s->pixelated, o, tint);
    }
}

// a <sprite>: its sprite now, in its content box; a <bar>: its track's
// nine-slice in its box, its fill's in its content box cut at its value
// (a whole pixel)
static void kui__draw_sprite(kui * const ui, const kui__element * const e, const float o)
{
    float x, y, w, h;
    kui__paint_box(e, &x, &y, &w, &h);
    const kvg_bool pixelated = e->shown.pixelated;
    const kvg_tint tinted = { kvg_tint_multiply, e->shown.tint };
    const kvg_tint * const tint = e->shown.tinted ? &tinted : NULL;
    kvg_u32 sprite = SPRITEZ_NONE;
    if (e->tag == ui->tag_sprite)
    {
        const struct kui__sprites * const s = kui__sprite_now(ui, e, &sprite, NULL);
        const spritez_sprite * const sp = s != NULL ? spritez_get_sprite(s->set, sprite) : NULL;
        if (sp == NULL || !(w > 0.0f) || !(h > 0.0f)) return;
        // (its full size in the box: its trimmed art where it sits in it)
        const float kx = w / (float)sp->width, ky = h / (float)sp->height;
        const spritez_piece piece = {
            sp->image, sp->rect.x, sp->rect.y, sp->rect.w, sp->rect.h,
            x + kx * (float)sp->offset_x, y + ky * (float)sp->offset_y, kx * (float)sp->rect.w, ky * (float)sp->rect.h,
        };
        kui__draw_pieces(s, &piece, 1u, pixelated, o, tint);
        return;
    }
    const struct kui__sprites * const track = kui__sprite_ref(ui, e->bar_track != 0u ? kui__atom_string(ui, e->bar_track) : NULL, &sprite, NULL);
    if (track != NULL) kui__draw_slices(track, sprite, e->drawn, 0xffu, kvg_true, pixelated, o, tint);
    const struct kui__sprites * const fill = kui__sprite_ref(ui, e->bar_fill != 0u ? kui__atom_string(ui, e->bar_fill) : NULL, &sprite, NULL);
    const spritez_sprite * const sp = fill != NULL ? spritez_get_sprite(fill->set, sprite) : NULL;
    if (sp == NULL || !(w > 0.0f) || !(h > 0.0f)) return;
    const float cut = (float)(kvg_u32)(e->bar_value * w + 0.5f);
    if (!(cut > 0.0f)) return;
    if (sp->slice_l + sp->slice_r > 0u)
    {
        kui__draw_slices(fill, sprite, (layz_bounds){ { x, y }, { x + cut, y + h } }, spritez_fill_stretch, kvg_true, pixelated, o, tint);
        return;
    }
    // (no insets: its left part, as much of it as its value's)
    const float src = (float)(kvg_u32)(e->bar_value * (float)sp->rect.w + 0.5f);
    if (!(src > 0.0f)) return;
    const spritez_piece piece = { sp->image, sp->rect.x, sp->rect.y, src, sp->rect.h, x, y, cut, h };
    kui__draw_pieces(fill, &piece, 1u, pixelated, o, tint);
}

static void kui__select_width(const layz_node * const n, void * const userdata, float * const min, float * const width)
{
    kui * const ui = (kui *)userdata;
    const kui__element * const e = (const kui__element *)n;
    *min = *width = 0.0f;
    for (kui__element * c = e->first; c != NULL; c = c->next)
    {
        if (c->tag != ui->tag_option || c->shaped == NULL || c->style.hidden) continue;
        float m, w;
        kui__text_width(&c->node, ui, &m, &w);
        if (w > *width) *width = w;
    }
    *min = *width;
}

static float kui__select_height(const layz_node * const n, void * const userdata, const float width)
{
    kui * const ui = (kui *)userdata;
    kui__element * const c = kui__chosen(ui, (const kui__element *)n);
    (void)width;
    if (c == NULL || c->shaped == NULL) return 0.0f;
    float w = 0.0f, h = 0.0f;
    kui__flow(ui, c, kvg_false, 1.0e6f);
    scripz_text_measure(c->shaped, &w, &h);
    return h;
}

/* ---- inputs ---- */

static kvg_u32 kui__utf8_count(const char * s)
{
    kvg_u32 n = 0;
    for (; s != NULL && *s != '\0'; s++) if (((kvg_u8)*s & 0xc0u) != 0x80u) n++;
    return n;
}

// the byte a codepoint (index) starts at
static kvg_size kui__utf8_offset(const char * const s, const kvg_u32 index)
{
    kvg_size b = 0;
    kvg_u32 n = 0;
    if (s == NULL) return 0;
    for (; s[b] != '\0'; b++)
    {
        if (((kvg_u8)s[b] & 0xc0u) == 0x80u) continue;
        if (n++ == index) return b;
    }
    return b;
}

static kvg_size kui__utf8_encode(const kvg_u32 c, char * const out)
{
    if (c < 0x80u) return out[0] = (char)c, 1u;
    if (c < 0x800u) return out[0] = (char)(0xc0u | c >> 6), out[1] = (char)(0x80u | (c & 0x3fu)), 2u;
    if (c < 0x10000u) return out[0] = (char)(0xe0u | c >> 12), out[1] = (char)(0x80u | (c >> 6 & 0x3fu)), out[2] = (char)(0x80u | (c & 0x3fu)), 3u;
    out[0] = (char)(0xf0u | c >> 18);
    out[1] = (char)(0x80u | (c >> 12 & 0x3fu));
    out[2] = (char)(0x80u | (c >> 6 & 0x3fu));
    out[3] = (char)(0x80u | (c & 0x3fu));
    return 4u;
}

// an input's line's height: its placeholder's (or " "'s), else its font's
static float kui__input_line(const kui__element * const e)
{
    float w = 0.0f, h = 0.0f;
    if (e->placeholder_shaped != NULL) scripz_text_measure(e->placeholder_shaped, &w, &h);
    // (a textarea's placeholder can wrap: its first line's)
    if (e->placeholder_shaped != NULL)
    {
        const scripz_segment * const line = scripz_text_get_line(e->placeholder_shaped, 0);
        if (line != NULL && line->over + line->under > 0.0f) h = line->over + line->under;
    }
    return h > 0.0f ? h : e->style.font_size * 1.25f;
}

/* ---- an input's paragraphs ---- */

// (a paragraph's text shaped (none: NULL) and flowed at width; out of room,
// in twice as much)
static kui_result kui__para_shape(kui * const ui, const kui__element * const e, kui__para * const p, const char * const text,
    const kvg_size len, const float width)
{
    p->codepoints = 0;
    for (kvg_size i = 0; i < len; i++) p->codepoints += ((kvg_u8)text[i] & 0xc0u) != 0x80u;
    scripz_api * const sz = kvg_get_text_builder();
    if (len == 0u || sz == NULL)
    {
        if (p->shaped != NULL) scripz_text_deinit_alloc(p->shaped, &ui->allocator);
        p->shaped = NULL;
        return kui_ok;
    }
    for (;;)
    {
        if (p->shaped == NULL)
        {
            if (p->capacity < 1024u + 96u * len) p->capacity = 1024u + 96u * len;
            if (scripz_text_init_alloc(&p->shaped, p->capacity, &ui->allocator) != scripz_ok) return kui_alloc;
        }
        scripz_text_reset(p->shaped);
        scripz_begin(sz, p->shaped);
        kui__set_font(sz, &e->style);
        scripz_write_n(sz, text, len);
        if (scripz_end(sz) == scripz_ok && scripz_text_flow(p->shaped, width) == scripz_ok) return kui_ok;
        scripz_text_deinit_alloc(p->shaped, &ui->allocator);
        p->shaped = NULL;
        if (p->capacity >= (1u << 26)) return kui_alloc;
        p->capacity *= 2u;
    }
}

// (the end of the paragraph starting at text: its '\n', or the value's end)
static const char * kui__para_end(const char * const text)
{
    const char * c = text;
    while (*c != '\0' && *c != '\n') c++;
    return c;
}

// (its paragraphs flowed at width, as they're shaped: each's lines and
// height; one out of room shaped again)
static kui_result kui__paras_flow(kui * const ui, kui__element * const e, const float width)
{
    const float line_h = kui__input_line(e);
    const char * t = e->text != NULL ? e->text : "";
    for (kvg_u32 i = 0; i < e->paras_n; i++)
    {
        kui__para * const p = &e->paras[i];
        const char * const end = kui__para_end(t);
        if (p->shaped != NULL && scripz_text_flow(p->shaped, width) != scripz_ok)
        {
            const kui_result r = kui__para_shape(ui, e, p, t, (kvg_size)(end - t), width);
            if (r != kui_ok) return r;
        }
        float w = 0.0f, h = 0.0f;
        if (p->shaped != NULL) scripz_text_measure(p->shaped, &w, &h);
        p->height = h > 0.0f ? h : line_h;
        t = *end == '\n' ? end + 1 : end;
    }
    e->flowed = width;
    return kui_ok;
}

static kvg_bool kui__placed_grow(kui * const ui, kui__placed * const o, const kvg_u32 carets, const kvg_u32 lines, const kvg_u32 breaks)
{
    return kui__grow(ui, (void **)&o->carets, &o->carets_cap, o->carets_n + carets, sizeof(kui__caret)) &&
        kui__grow(ui, (void **)&o->lines, &o->lines_cap, o->lines_n + lines, sizeof(kui__line)) &&
        kui__grow(ui, (void **)&o->breaks, &o->breaks_cap, o->breaks_n + breaks, sizeof(scripz_break_flag)) &&
        kui__grow(ui, (void **)&o->codepoints, &o->codepoints_cap, o->breaks_n + breaks, sizeof(scripz_i32));
}

// a paragraph placed after o's: its carets (its codepoints' and its end's:
// its '\n', or the value's end), its lines (from top, its codepoints' from
// cp), and its break flags and codepoints (its '\n''s after them, newline);
// p's lines counted. Its codepoints without glyphs: those between glyphs
// shared out between them, those after its line's last at its end
static kvg_bool kui__para_place(kui * const ui, const kui__element * const e, kui__para * const p, const kvg_bool newline,
    const kvg_u32 cp, const float top, kui__placed * const o)
{
    const kvg_u32 n = p->codepoints, line0 = o->lines_n, at0 = o->carets_n;
    const float line_h = kui__input_line(e);
    if (!kui__placed_grow(ui, o, n + 1u, 1u, n + 1u)) return kvg_false;
    kui__caret * cs = o->carets + at0;
    if (p->shaped == NULL || n == 0u)
    {
        o->lines[o->lines_n++] = (kui__line){ top, line_h, 0.0f, cp, 0.0f };
        for (kvg_u32 i = 0; i <= n; i++) cs[i] = (kui__caret){ 0.0f, line0 };
    }
    else
    {
        if (ui->display_iter == NULL && scripz_display_iter_init_alloc(&ui->display_iter, &ui->allocator) != scripz_ok) return kvg_false;
        for (kvg_u32 i = 0; i <= n; i++) cs[i] = (kui__caret){ -1.0e30f, line0 };
        kvg_u32 base = 0;
        if (scripz_display_iter_begin(ui->display_iter, p->shaped, scripz_align_start) == scripz_ok)
        {
            scripz_display d;
            while (scripz_display_iter_next(ui->display_iter, &d))
            {
                if (d.kind == scripz_display_kind_line)
                {
                    const scripz_segment * const seg = scripz_text_get_line(p->shaped, d.data.line.id);
                    const scripz_paragraph * const q = scripz_text_get_paragraph(p->shaped, d.data.line.paragraph_id);
                    if (!kui__grow(ui, (void **)&o->lines, &o->lines_cap, o->lines_n + 1u, sizeof(kui__line))) return kvg_false;
                    const float over = seg != NULL ? seg->over : line_h, under = seg != NULL ? seg->under : 0.0f;
                    base = q != NULL ? q->cluster : 0u;
                    o->lines[o->lines_n++] = (kui__line){ top + d.data.line.y - over, over + under, 0.0f, base | 0x80000000u, 0.0f };
                    continue;
                }
                if (d.kind != scripz_display_kind_glyph || o->lines_n == line0) continue;
                const scripz_display_glyph g = d.data.glyph;
                const kvg_u32 at = base + g.cluster, line = o->lines_n - 1u;
                kui__line * const l = &o->lines[line];
                if (at < n && (cs[at].x < -1.0e29f || g.x < cs[at].x)) cs[at] = (kui__caret){ g.x, line };
                if (at < n && ((l->first & 0x80000000u) != 0u || at < l->first)) l->first = at;
                l->end = l->end > g.x + g.advance_x ? l->end : g.x + g.advance_x;
            }
        }
        if (o->lines_n == line0) o->lines[o->lines_n++] = (kui__line){ top, line_h, 0.0f, 0u, 0.0f };
        for (kvg_u32 l = line0; l < o->lines_n; l++) o->lines[l].first &= 0x7fffffffu;
        kvg_u32 line = line0;
        for (kvg_u32 i = 0; i < n; i++)
        {
            while (line + 1u < o->lines_n && o->lines[line + 1u].first <= i) line++;
            if (cs[i].x > -1.0e29f) continue;
            kvg_u32 j = i;
            while (j < n && cs[j].x < -1.0e29f) j++;
            const kvg_bool between = j < n && cs[j].line == line;
            const float a = i > 0u && cs[i - 1u].line == line ? cs[i - 1u].x : 0.0f;
            const float b = between ? cs[j].x : o->lines[line].end;
            for (kvg_u32 k = i; k < j; k++)
            {
                kvg_u32 kl = line;
                while (kl + 1u < o->lines_n && o->lines[kl + 1u].first <= k) kl++;
                cs[k] = (kui__caret){ between && kl == line ? a + (b - a) * (float)(k - i + 1u) / (float)(j - i + 1u) : o->lines[kl].end, kl };
            }
            i = j - 1u;
        }
        cs[n] = (kui__caret){ o->lines[o->lines_n - 1u].end, o->lines_n - 1u };
        for (kvg_u32 l = line0; l < o->lines_n; l++) o->lines[l].first += cp;
    }
    o->carets_n += n + 1u;
    p->lines = o->lines_n - line0;
    // (its break flags: its paragraph's, as scripz found them; none (not
    // shaped): each codepoint a grapheme, a word's start)
    scripz_break_flag * const flags = o->breaks + o->breaks_n;
    scripz_i32 * const cps = o->codepoints + o->breaks_n;
    kvg_u32 got = 0;
    const scripz_size ps = p->shaped != NULL ? scripz_text_get_paragraphs_len(p->shaped) : 0u;
    for (scripz_size i = 0; i < ps && got < n; i++)
    {
        const scripz_paragraph * const q = scripz_text_get_paragraph(p->shaped, i);
        kvg_u32 len = q != NULL ? (kvg_u32)scripz_paragraph_get_codepoints_len(q) : 0u;
        if (len > n - got) len = n - got;
        KVG_MEMCPY(flags + got, scripz_paragraph_get_breaks(q), len * sizeof(scripz_break_flag));
        KVG_MEMCPY(cps + got, scripz_paragraph_get_codepoints(q), len * sizeof(scripz_i32));
        got += len;
    }
    for (; got < n; got++) flags[got] = (scripz_break_flag)(scripz_break_flag_grapheme_break | scripz_break_flag_word_break), cps[got] = 0;
    if (newline)
    {
        flags[n] = (scripz_break_flag)(scripz_break_flag_grapheme_break | scripz_break_flag_word_break | scripz_break_flag_hard_break |
            scripz_break_flag_is_whitespace);
        cps[n] = '\n';
    }
    o->breaks_n += n + (newline ? 1u : 0u);
    return kvg_true;
}

// (an edit's paragraphs merged with the one before it, not yet shaped:
// paragraphs [first, + old) became [first, + now))
static void kui__input_edited(kui__element * const e, const kvg_u32 first, const kvg_u32 old, const kvg_u32 now)
{
    if (old == 0u && now == 0u) return;
    if (!e->edit_pending)
    {
        e->edit_first = first, e->edit_old = old, e->edit_new = now;
        e->edit_pending = kvg_true;
        return;
    }
    // (both as one: what the two touched, and the paragraphs between)
    const kvg_u32 a1 = e->edit_first, b1 = a1 + e->edit_new, a2 = first, b2 = first + old;
    const kvg_u32 a = a1 < a2 ? a1 : a2, b = b1 > b2 ? b1 : b2, u = b - a;
    e->edit_old = u + e->edit_old - e->edit_new;
    e->edit_new = u + now - old;
    e->edit_first = a;
}

// An input's paragraphs shaped and placed, its carets, lines and break
// flags from them: all of them (its value set, its font changed, its width),
// else those an edit changed (shaped again, placed, and put in place of
// theirs, those after them moved), else placed again (flowed again)
static kui_result kui__input_shape(kui * const ui, kui__element * const e)
{
    const float width = kui__multiline(ui, e) && e->flow_width > 0.0f ? e->flow_width : 1.0e6f;
    const char * const text = e->text != NULL ? e->text : "";
    kui__placed * const o = &ui->placed;
    o->carets_n = o->lines_n = o->breaks_n = 0;
    const kvg_bool all = e->reshape_all || e->paras_n == 0u || (e->text_dirty && !e->edit_pending) || e->flowed != width;
    if (all || e->edit_pending)
    {
        kvg_u32 first = 0, old = e->paras_n, now = 0;
        const char * t = text;
        if (all)
        {
            for (const char * c = text; *c != '\0'; c++) now += *c == '\n';
            now++;
        }
        else
        {
            first = e->edit_first, old = e->edit_old, now = e->edit_new;
            for (kvg_u32 i = 0; i < first; i++) t = kui__para_end(t) + 1;
        }
        // (the paragraphs it replaces: their room (their shaped text's
        // buffers kept for the new ones), the new ones' after it)
        if (now > old && !kui__grow(ui, (void **)&e->paras, &e->paras_cap, e->paras_n + now - old, sizeof(kui__para))) return kui_alloc;
        for (kvg_u32 i = now; i < old; i++)
            if (e->paras[first + i].shaped != NULL) scripz_text_deinit_alloc(e->paras[first + i].shaped, &ui->allocator);
        // (what they took: codepoints, carets (theirs, and their '\n''s or
        // the end), lines, height)
        kvg_u32 old_carets = 0, old_lines = 0;
        float old_h = 0.0f;
        for (kvg_u32 i = first; i < first + old; i++) old_carets += e->paras[i].codepoints + 1u, old_lines += e->paras[i].lines, old_h += e->paras[i].height;
        const kvg_bool last = first + old == e->paras_n;
        KVG_MEMMOVE(e->paras + first + now, e->paras + first + old, (e->paras_n - first - old) * sizeof(kui__para));
        for (kvg_u32 i = old; i < now; i++) KVG_MEMSET(&e->paras[first + i], 0, sizeof(kui__para));
        e->paras_n = e->paras_n + now - old;
        const float line_h = kui__input_line(e);
        kvg_u32 cp = 0, line = 0;
        float top = 0.0f;
        for (kvg_u32 i = 0; i < first; i++) cp += e->paras[i].codepoints + 1u, line += e->paras[i].lines, top += e->paras[i].height;
        const kvg_u32 cp0 = cp, line0 = line;
        float new_h = 0.0f;
        for (kvg_u32 i = first; i < first + now; i++)
        {
            kui__para * const p = &e->paras[i];
            const char * const end = kui__para_end(t);
            const kui_result r = kui__para_shape(ui, e, p, t, (kvg_size)(end - t), width);
            if (r != kui_ok) return r;
            float w = 0.0f, h = 0.0f;
            if (p->shaped != NULL) scripz_text_measure(p->shaped, &w, &h);
            p->height = h > 0.0f ? h : line_h;
            if (!kui__para_place(ui, e, p, i + 1u < e->paras_n, cp, top, o)) return kui_alloc;
            cp += p->codepoints + 1u, top += p->height, new_h += p->height;
            t = *end == '\n' ? end + 1 : end;
        }
        if (all)
        {
            // (its arrays o's: swapped)
            const kui__placed mine = { e->carets, e->lines, e->breaks, e->codepoints, 0, e->carets_cap, 0, e->lines_cap, 0, e->breaks_cap, e->codepoints_cap };
            e->carets = o->carets, e->carets_n = o->carets_n, e->carets_cap = o->carets_cap;
            e->lines = o->lines, e->lines_n = o->lines_n, e->lines_cap = o->lines_cap;
            e->breaks = o->breaks, e->breaks_cap = o->breaks_cap;
            e->codepoints = o->codepoints, e->codepoints_cap = o->codepoints_cap;
            *o = mine;
        }
        else
        {
            // (theirs replaced: those after moved by the lines, codepoints and
            // height it changed by)
            const kvg_u32 old_breaks = old_carets - (last ? 1u : 0u);
            const kvg_u32 carets_n = e->carets_n - old_carets + o->carets_n, lines_n = e->lines_n - old_lines + o->lines_n;
            const kvg_u32 breaks_n = e->carets_n - 1u - old_breaks + o->breaks_n;
            if (!kui__grow(ui, (void **)&e->carets, &e->carets_cap, carets_n, sizeof(kui__caret)) ||
                !kui__grow(ui, (void **)&e->lines, &e->lines_cap, lines_n, sizeof(kui__line)) ||
                !kui__grow(ui, (void **)&e->breaks, &e->breaks_cap, breaks_n + 1u, sizeof(scripz_break_flag)) ||
                !kui__grow(ui, (void **)&e->codepoints, &e->codepoints_cap, breaks_n + 1u, sizeof(scripz_i32))) return kui_alloc;
            const kvg_u32 tail_carets = e->carets_n - cp0 - old_carets, tail_lines = e->lines_n - line0 - old_lines;
            const kvg_u32 tail_breaks = e->carets_n - 1u - cp0 - old_breaks;
            KVG_MEMMOVE(e->carets + cp0 + o->carets_n, e->carets + cp0 + old_carets, tail_carets * sizeof(kui__caret));
            KVG_MEMMOVE(e->lines + line0 + o->lines_n, e->lines + line0 + old_lines, tail_lines * sizeof(kui__line));
            KVG_MEMMOVE(e->breaks + cp0 + o->breaks_n, e->breaks + cp0 + old_breaks, tail_breaks * sizeof(scripz_break_flag));
            KVG_MEMMOVE(e->codepoints + cp0 + o->breaks_n, e->codepoints + cp0 + old_breaks, tail_breaks * sizeof(scripz_i32));
            KVG_MEMCPY(e->carets + cp0, o->carets, o->carets_n * sizeof(kui__caret));
            KVG_MEMCPY(e->lines + line0, o->lines, o->lines_n * sizeof(kui__line));
            KVG_MEMCPY(e->breaks + cp0, o->breaks, o->breaks_n * sizeof(scripz_break_flag));
            KVG_MEMCPY(e->codepoints + cp0, o->codepoints, o->breaks_n * sizeof(scripz_i32));
            const kvg_u32 dl = o->lines_n - old_lines, dc = o->carets_n - old_carets;
            const float dh = new_h - old_h;
            for (kvg_u32 i = cp0; i < cp0 + o->carets_n; i++) e->carets[i].line += line0;
            for (kvg_u32 i = cp0 + o->carets_n; i < carets_n; i++) e->carets[i].line += dl;
            for (kvg_u32 i = line0 + o->lines_n; i < lines_n; i++) e->lines[i].top += dh, e->lines[i].first += dc;
            e->carets_n = carets_n, e->lines_n = lines_n;
        }
        e->flowed = width;
    }
    else
    {
        // (placed again, as they're shaped and flowed)
        kvg_u32 cp = 0;
        float top = 0.0f;
        for (kvg_u32 i = 0; i < e->paras_n; i++)
        {
            if (!kui__para_place(ui, e, &e->paras[i], i + 1u < e->paras_n, cp, top, o)) return kui_alloc;
            cp += e->paras[i].codepoints + 1u, top += e->paras[i].height;
        }
        const kui__placed mine = { e->carets, e->lines, e->breaks, e->codepoints, 0, e->carets_cap, 0, e->lines_cap, 0, e->breaks_cap, e->codepoints_cap };
        e->carets = o->carets, e->carets_n = o->carets_n, e->carets_cap = o->carets_cap;
        e->lines = o->lines, e->lines_n = o->lines_n, e->lines_cap = o->lines_cap;
        e->breaks = o->breaks, e->breaks_cap = o->breaks_cap;
        e->codepoints = o->codepoints, e->codepoints_cap = o->codepoints_cap;
        *o = mine;
    }
    e->text_dirty = e->carets_dirty = e->edit_pending = e->reshape_all = kvg_false;
    e->carets_flowed = e->flowed;
    e->shape_gen++;
    e->shaped_family = e->style.font_family;
    e->shaped_italic = e->style.italic;
    e->shaped_decoration = e->style.decoration;
    e->shaped_pixelated = e->style.pixelated;
    e->shaped_pixel_unit = e->style.pixel_unit;
    e->shaped_size = e->style.font_size;
    e->shaped_weight = e->style.font_weight;
    return kui_ok;
}

static void kui__paras_free(kui * const ui, kui__element * const e)
{
    for (kvg_u32 i = 0; i < e->paras_n; i++) if (e->paras[i].shaped != NULL) scripz_text_deinit_alloc(e->paras[i].shaped, &ui->allocator);
    kui__free(ui, e->paras);
    e->paras = NULL;
    e->paras_n = e->paras_cap = 0;
}

// (its width the style's: its content doesn't widen it)
static void kui__input_width(const layz_node * const n, void * const userdata, float * const min, float * const width)
{
    (void)n, (void)userdata;
    *min = 0.0f;
    *width = 0.0f;
}

// a line; a textarea's text wrapped at width (a line at least)
static float kui__input_height(const layz_node * const n, void * const userdata, const float width)
{
    kui * const ui = (kui *)userdata;
    kui__element * const e = (kui__element *)n;
    const float line = kui__input_line(e);
    if (!kui__multiline(ui, e) || !(width > 0.0f)) return line;
    // (its paragraphs' heights at width)
    if (e->paras_n > 0u)
    {
        const float was = e->flowed;
        if (width != was) kui__paras_flow(ui, e, width);
        float h = 0.0f;
        for (kvg_u32 i = 0; i < e->paras_n; i++) h += e->paras[i].height;
        if (width != was) kui__paras_flow(ui, e, was);
        return h > line ? h : line;
    }
    if (e->shaped == NULL) return line;
    float w = 0.0f, h = 0.0f;
    kui__flow(ui, e, kvg_false, width);
    if (e->shaped != NULL) scripz_text_measure(e->shaped, &w, &h);
    kui__flow(ui, e, kvg_false, e->flow_width > 0.0f ? e->flow_width : 1.0e6f);
    // (its last line's newline: a line after it)
    const kvg_size len = KVG_STRLEN(e->text);
    if (len > 0u && e->text[len - 1u] == '\n') h += line;
    return h > line ? h : line;
}

// an input's caret places (each codepoint's left, then its end: x and
// line) and its lines (a textarea's wrapped, and at its newlines), from its
// shaped glyphs (a ligature's codepoints shared out over it; those without
// glyphs, as newlines, at their line's end), else (not shaped) half its font
// size each; shaped again first if its text changed in this update. A
// text's the same (its lines as it was flowed, aligned), for its selection
static const kui__caret * kui__carets(kui * const ui, kui__element * const e)
{
    const kvg_bool input = kui__editable(ui, e);
    // (an input's: its paragraphs')
    if (input && kvg_get_text_builder() != NULL)
    {
        if ((e->text_dirty || e->carets_dirty || e->paras_n == 0u) && kui__input_shape(ui, e) != kui_ok) return NULL;
        return e->carets;
    }
    if (e->text_dirty && (e->text != NULL || kui__rich(ui, e)) && kui__shape(ui, e) != kui_ok) return NULL;
    const char * const text = kui__plain(ui, e);
    const kvg_u32 n = kui__utf8_count(text);
    if (!e->carets_dirty && e->carets != NULL && e->carets_n == n + 1u && (input || e->carets_flowed == e->flowed)) return e->carets;
    if (!kui__grow(ui, (void **)&e->carets, &e->carets_cap, n + 1u, sizeof(kui__caret))) return NULL;
    e->carets_n = n + 1u;
    e->carets_dirty = kvg_false;
    e->carets_flowed = e->flowed;
    e->lines_n = 0;
    kui__caret * const cs = e->carets;
    const kvg_bool multiline = !input || kui__multiline(ui, e);
    const float line_h = kui__input_line(e);
    // (an input's text as typed: its whitespace kept)
    const scripz_align align = input ? scripz_align_start : e->style.text_align == 0u ? scripz_align_left :
        e->style.text_align == 1u ? scripz_align_center : scripz_align_right;
    if (e->shaped == NULL || n == 0u)
    {
        kvg_u32 line = 0;
        float x = 0.0f;
        if (!kui__grow(ui, (void **)&e->lines, &e->lines_cap, 1u, sizeof(kui__line))) return NULL;
        e->lines[e->lines_n++] = (kui__line){ 0.0f, line_h, 0.0f, 0u };
        kvg_u32 i = 0;
        for (const char * c = text;; c++)
        {
            if (*c != '\0' && ((kvg_u8)*c & 0xc0u) == 0x80u) continue;
            cs[i] = (kui__caret){ x, line };
            e->lines[line].end = x;
            if (*c == '\0') break;
            if (*c == '\n' && multiline)
            {
                if (!kui__grow(ui, (void **)&e->lines, &e->lines_cap, e->lines_n + 1u, sizeof(kui__line))) return NULL;
                line = e->lines_n;
                e->lines[e->lines_n++] = (kui__line){ (float)line * line_h, line_h, 0.0f, i + 1u };
                x = 0.0f;
            }
            else x += e->style.font_size * 0.5f;
            i++;
        }
        return cs;
    }
    if (ui->display_iter == NULL && scripz_display_iter_init_alloc(&ui->display_iter, &ui->allocator) != scripz_ok) return NULL;
    for (kvg_u32 i = 0; i <= n; i++) cs[i] = (kui__caret){ -1.0e30f, 0u };
    if (scripz_display_iter_begin(ui->display_iter, e->shaped, align) == scripz_ok)
    {
        scripz_display d;
        kvg_u32 base = 0;
        while (scripz_display_iter_next(ui->display_iter, &d))
        {
            if (d.kind == scripz_display_kind_line)
            {
                const scripz_segment * const seg = scripz_text_get_line(e->shaped, d.data.line.id);
                const scripz_paragraph * const p = scripz_text_get_paragraph(e->shaped, d.data.line.paragraph_id);
                if (!kui__grow(ui, (void **)&e->lines, &e->lines_cap, e->lines_n + 1u, sizeof(kui__line))) return NULL;
                const float over = seg != NULL ? seg->over : line_h, under = seg != NULL ? seg->under : 0.0f;
                base = p != NULL ? p->cluster : 0u;
                // (its first codepoint: its first glyph's, else its paragraph's)
                e->lines[e->lines_n++] = (kui__line){ d.data.line.y - over, over + under, 0.0f, base | 0x80000000u, 1.0e30f };
                continue;
            }
            if (d.kind != scripz_display_kind_glyph || e->lines_n == 0u) continue;
            const scripz_display_glyph g = d.data.glyph;
            const kvg_u32 at = base + g.cluster, line = e->lines_n - 1u;
            kui__line * const l = &e->lines[line];
            if (at < n && (cs[at].x < -1.0e29f || g.x < cs[at].x)) cs[at] = (kui__caret){ g.x, line };
            if (at < n && ((l->first & 0x80000000u) != 0u || at < l->first)) l->first = at;
            l->end = l->end > g.x + g.advance_x ? l->end : g.x + g.advance_x;
            l->start = l->start < g.x ? l->start : g.x;
        }
    }
    if (e->lines_n == 0u)
    {
        if (!kui__grow(ui, (void **)&e->lines, &e->lines_cap, 1u, sizeof(kui__line))) return NULL;
        e->lines[e->lines_n++] = (kui__line){ 0.0f, line_h, 0.0f, 0u };
    }
    for (kvg_u32 l = 0; l < e->lines_n; l++)
    {
        e->lines[l].first &= 0x7fffffffu;
        // (a line without glyphs: at its end; an input's from 0)
        if (input || e->lines[l].start > e->lines[l].end) e->lines[l].start = input ? 0.0f : e->lines[l].end;
    }
    // codepoints without glyphs: those between glyphs shared out between
    // them; those after its line's last (a newline, spaces) at its end
    kvg_u32 line = 0;
    for (kvg_u32 i = 0; i < n; i++)
    {
        while (line + 1u < e->lines_n && e->lines[line + 1u].first <= i) line++;
        if (cs[i].x > -1.0e29f) continue;
        kvg_u32 j = i;
        while (j < n && cs[j].x < -1.0e29f) j++;
        const kvg_bool between = j < n && cs[j].line == line;
        const float a = i > 0u && cs[i - 1u].line == line ? cs[i - 1u].x : e->lines[line].start;
        const float b = between ? cs[j].x : e->lines[line].end;
        for (kvg_u32 k = i; k < j; k++)
        {
            kvg_u32 kl = line;
            while (kl + 1u < e->lines_n && e->lines[kl + 1u].first <= k) kl++;
            cs[k] = (kui__caret){ between && kl == line ? a + (b - a) * (float)(k - i + 1u) / (float)(j - i + 1u) : e->lines[kl].end, kl };
        }
        i = j - 1u;
    }
    // its end: after its last line's, or (a textarea's ending in a newline)
    // on a line of its own
    const kui__line * const last = &e->lines[e->lines_n - 1u];
    if (multiline && text[KVG_STRLEN(text) - 1u] == '\n')
    {
        if (!kui__grow(ui, (void **)&e->lines, &e->lines_cap, e->lines_n + 1u, sizeof(kui__line))) return NULL;
        const kui__line * const above = &e->lines[e->lines_n - 1u];
        e->lines[e->lines_n] = (kui__line){ above->top + above->height, above->height, 0.0f, n };
        cs[n] = (kui__caret){ 0.0f, e->lines_n++ };
    }
    else cs[n] = (kui__caret){ last->end, e->lines_n - 1u };
    if (cs[0].x < e->lines[0].start && cs[0].line == 0u) cs[0].x = e->lines[0].start;
    return cs;
}

// an input's text's codepoints and their break flags (scripz's, its
// paragraphs' together: where graphemes and words start), shaped again if
// it changed in this update; no flags when it isn't shaped (no koivg api):
// codepoints are graphemes
typedef struct kui__breaks
{
    const scripz_break_flag * flags;
    const scripz_i32 * codepoints;
    kvg_u32 n;
} kui__breaks;

static kui__breaks kui__input_breaks(kui * const ui, kui__element * const e)
{
    // (an input's: its paragraphs', as they're placed)
    if (kui__editable(ui, e) && kvg_get_text_builder() != NULL)
    {
        if (kui__carets(ui, e) == NULL) return (kui__breaks){ KVG_NULL, KVG_NULL, kui__utf8_count(kui__plain(ui, e)) };
        return (kui__breaks){ e->breaks, e->codepoints, e->carets_n - 1u };
    }
    if (e->text_dirty && kui__shape(ui, e) != kui_ok) return (kui__breaks){ KVG_NULL, KVG_NULL, kui__utf8_count(kui__plain(ui, e)) };
    kui__breaks b = { KVG_NULL, KVG_NULL, kui__utf8_count(kui__plain(ui, e)) };
    if (b.n == 0u) return b;
    if (e->shaped == KVG_NULL || e->text_dirty) return b;
    if (!kui__grow(ui, (void **)&e->breaks, &e->breaks_cap, b.n, sizeof(scripz_break_flag))) return b;
    if (!kui__grow(ui, (void **)&e->codepoints, &e->codepoints_cap, b.n, sizeof(scripz_i32))) return b;
    kvg_u32 at = 0;
    const scripz_size paragraphs = scripz_text_get_paragraphs_len(e->shaped);
    for (scripz_size i = 0; i < paragraphs; i++)
    {
        const scripz_paragraph * const p = scripz_text_get_paragraph(e->shaped, i);
        const kvg_u32 len = p != KVG_NULL ? (kvg_u32)scripz_paragraph_get_codepoints_len(p) : 0u;
        if (at + len > b.n) return b;
        KVG_MEMCPY(e->breaks + at, scripz_paragraph_get_breaks(p), len * sizeof(scripz_break_flag));
        KVG_MEMCPY(e->codepoints + at, scripz_paragraph_get_codepoints(p), len * sizeof(scripz_i32));
        at += len;
    }
    if (at != b.n) return b;
    b.flags = e->breaks;
    b.codepoints = e->codepoints;
    return b;
}

static kvg_bool kui__grapheme_edge(const kui__breaks * const b, const kvg_u32 i)
{
    return i == 0u || i >= b->n || b->flags == KVG_NULL || (b->flags[i] & scripz_break_flag_grapheme_break) != 0u;
}

// the next grapheme edge from at, backwards (dir < 0) or forwards
static kvg_u32 kui__grapheme_step(const kui__breaks * const b, const kvg_u32 at, const int dir)
{
    kvg_u32 i = at;
    if (dir < 0)
    {
        if (i == 0u) return 0u;
        for (i--; !kui__grapheme_edge(b, i); i--) {}
        return i;
    }
    if (i >= b->n) return b->n;
    for (i++; !kui__grapheme_edge(b, i); i++) {}
    return i;
}

// an input's content box (laid out): its left, top, width and height
static void kui__input_box(const kui__element * const e, float * const x, float * const y, float * const w, float * const h)
{
    const layz_node * const n = &e->node;
    *x = n->bounds.min.x + n->padding.left;
    *y = n->bounds.min.y + n->padding.top;
    *w = n->bounds.max.x - n->bounds.min.x - n->padding.left - n->padding.right;
    *h = n->bounds.max.y - n->bounds.min.y - n->padding.top - n->padding.bottom;
}

// where its text's top left is (laid out, scrolled): an input's line
// centred in it, a textarea's text from its top
static void kui__input_origin(const kui * const ui, const kui__element * const e, const layz_bounds b, float * const x, float * const y)
{
    const layz_node * const n = &e->node;
    const float top = b.min.y + n->padding.top, h = b.max.y - b.min.y - n->padding.top - n->padding.bottom;
    *x = b.min.x + n->padding.left - e->scroll_x;
    *y = kui__multiline(ui, e) ? top - e->scroll_y : top + 0.5f * (h - kui__input_line(e));
}

// the caret place on line nearest x (at a grapheme's edge)
static kvg_u32 kui__line_hit(const kui__element * const e, const kui__breaks * const b, const kvg_u32 line, const float x)
{
    const kui__caret * const cs = e->carets;
    kvg_u32 best = KVG_U32_MAX, last = KVG_U32_MAX;
    for (kvg_u32 i = e->lines[line].first; i < e->carets_n && cs[i].line <= line; i++)
    {
        if (cs[i].line != line || !kui__grapheme_edge(b, i)) continue;
        if (last == KVG_U32_MAX || x >= 0.5f * (cs[last].x + cs[i].x)) best = i;
        last = i;
    }
    return best != KVG_U32_MAX ? best : e->lines[line].first;
}

// the caret place nearest a point (laid out)
static kvg_u32 kui__input_hit(kui * const ui, kui__element * const e, const float x, const float y)
{
    const kui__breaks b = kui__input_breaks(ui, e);
    if (kui__carets(ui, e) == NULL) return 0u;
    float ox, oy;
    kui__input_origin(ui, e, e->node.bounds, &ox, &oy);
    const float ly = y - oy;
    kvg_u32 line = 0;
    while (line + 1u < e->lines_n && ly >= e->lines[line].top + e->lines[line].height) line++;
    return kui__line_hit(e, &b, line, x - ox);
}

static kvg_bool kui__word_char(const char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || (kvg_u8)c >= 0x80u;
}

static kvg_bool kui__word_start(const kui__breaks * const b, const kvg_u32 i)
{
    return i == 0u || i >= b->n || (b->flags[i] & scripz_break_flag_word_break) != 0u;
}

// a word segment (from its start, or inside it) that's a word: not spaces
// nor punctuation
static kvg_bool kui__word_segment(const kui__breaks * const b, const kvg_u32 i)
{
    if ((b->flags[i] & scripz_break_flag_is_whitespace) != 0u) return kvg_false;
    const scripz_i32 c = b->codepoints[i];
    return c >= 0x80 || kui__word_char((char)c);
}

// the word boundary from at, backwards (dir < 0) or forwards: past spaces
// and punctuation, then a word (scripz's word segments; else letters,
// digits and _)
static kvg_u32 kui__word_edge(const char * const s, const kui__breaks * const b, const kvg_u32 at, const int dir)
{
    const kvg_u32 n = b->n;
    kvg_u32 i = at;
    if (b->flags != KVG_NULL)
    {
        for (;;)
        {
            if (dir < 0 ? i == 0u : i >= n) return i;
            kvg_u32 j = dir < 0 ? i - 1u : i + 1u;
            if (dir < 0) while (!kui__word_start(b, j)) j--;
            else while (!kui__word_start(b, j)) j++;
            if (kui__word_segment(b, dir < 0 ? j : i)) return j;
            i = j;
        }
    }
    // (spaces first, then the word)
    if (dir < 0)
    {
        while (i > 0u && !kui__word_char(s[kui__utf8_offset(s, i - 1u)])) i--;
        while (i > 0u && kui__word_char(s[kui__utf8_offset(s, i - 1u)])) i--;
    }
    else
    {
        while (i < n && !kui__word_char(s[kui__utf8_offset(s, i)])) i++;
        while (i < n && kui__word_char(s[kui__utf8_offset(s, i)])) i++;
    }
    return i;
}

// An input's history: ropez's engine over its value (from its first edit),
// its undo groups done (oldest first) and undone (those dropped, undone and
// then edited past, first: undone for good; then redo's, newest last), and
// the group the next edit can join: its kind (typed, deleted), where it
// ended (a byte), whether it typed a space last, and when
typedef struct kui__history
{
    ropez_engine engine;
    kvg_u32 * done, * undone;
    kvg_u32 done_n, done_cap, undone_n, undone_cap, dropped_n;
    kvg_u32 next, open, kind;
    kvg_size at;
    kvg_bool space;
    double time;
} kui__history;

// an edit's kind, for its undo group: typed, or a codepoint (a word)
// deleted, joining the group of the edit before it of its kind (typing: a
// word and the spaces after it a group), where it ended and within a second;
// others (a paste, a cut, a newline, a selection replaced) groups of their own
#define KUI__EDIT_OWN 0u
#define KUI__EDIT_TYPE 1u
#define KUI__EDIT_DELETE 2u

static void kui__history_free(kui * const ui, kui__element * const e)
{
    kui__history * const h = e->history;
    if (h == NULL) return;
    ropez_engine_deinit(&h->engine);
    kui__free(ui, h->done);
    kui__free(ui, h->undone);
    kui__free(ui, h);
    e->history = NULL;
}

// (its history, made from its value at its first edit)
static kui__history * kui__history_of(kui * const ui, kui__element * const e)
{
    if (e->history != NULL) return e->history;
    if (ui->ropes == NULL && ropez_pool_init_alloc(&ui->ropes, &ui->allocator) != ropez_ok) return NULL;
    kui__history * const h = (kui__history *)kui__alloc(ui, sizeof(kui__history));
    if (h == NULL) return NULL;
    KVG_MEMSET(h, 0, sizeof(kui__history));
    const char * const text = e->text != NULL ? e->text : "";
    ropez_rope r = { NULL };
    if (ropez_from_utf8(ui->ropes, text, KVG_STRLEN(text), &r) != ropez_ok ||
        ropez_engine_init(&h->engine, ui->ropes, &ui->allocator, r) != ropez_ok)
    {
        ropez_release(ui->ropes, r);
        kui__free(ui, h);
        return NULL;
    }
    ropez_release(ui->ropes, r);
    // (group 0: its value as it was)
    h->next = 1u;
    e->history = h;
    return h;
}

// (its value: its history's head, flattened)
static kvg_bool kui__history_text(kui * const ui, kui__element * const e)
{
    const ropez_rope head = ropez_engine_head(&e->history->engine);
    const ropez_size n = ropez_len(head);
    char * const s = (char *)kui__alloc(ui, n + 1u);
    if (s == NULL) return kvg_false;
    ropez_copy(head, 0, n, s);
    s[n] = '\0';
    kui__free(ui, e->text);
    e->text = s;
    return kvg_true;
}

// (its value changed by the user, in this update: shaped again, its caret
// shown and scrolled to)
static void kui__input_changed(kui * const ui, kui__element * const e)
{
    e->text_dirty = kvg_true;
    e->carets_dirty = kvg_true;
    e->changed_update = ui->updates;
    kui__stir(ui, e);
    e->blink = 0.0f;
    e->reveal = kvg_true;
    e->has_goal = kvg_false;
    kui__dirty(e);
}

// codepoints [from, to) of an input's value replaced by text (an input's
// newlines and tabs spaces, a textarea's tabs; returns dropped), an edit of
// kind in its history; the caret after it
static void kui__input_replace(kui * const ui, kui__element * const e, kvg_u32 from, kvg_u32 to, const char * const text, const kvg_u32 kind)
{
    const char * const old = e->text != NULL ? e->text : "";
    const kvg_bool multiline = kui__multiline(ui, e);
    if (from > to)
    {
        const kvg_u32 t = from;
        from = to;
        to = t;
    }
    const kvg_size a = kui__utf8_offset(old, from), b = kui__utf8_offset(old, to);
    const kvg_size add = text != NULL ? KVG_STRLEN(text) : 0u;
    char * const ins = (char *)kui__alloc(ui, add + 1u);
    if (ins == NULL) return;
    kvg_size added = 0;
    for (kvg_size i = 0; i < add; i++)
    {
        const char c = text[i];
        if (multiline && c == '\r') continue;
        ins[added++] = c == '\t' || (!multiline && (c == '\n' || c == '\r')) ? ' ' : c;
    }
    ins[added] = '\0';
    kui__history * const h = a == b && added == 0u ? NULL : kui__history_of(ui, e);
    ropez_rope r = { NULL };
    ropez_delta d;
    ropez_delta_init(&d, KVG_STRLEN(old), &ui->allocator);
    kvg_bool ok = h != NULL && ropez_from_utf8(ui->ropes, ins, added, &r) == ropez_ok && ropez_delta_replace(&d, a, b, r) == ropez_ok;
    if (ok)
    {
        // (its group: the last one's, joined, or a new one; undone groups
        // redo could bring back dropped)
        const kvg_bool space = added > 0u && (ins[0] == ' ' || ins[0] == '\n');
        const kvg_bool joins = kind != KUI__EDIT_OWN && h->open != 0u && h->kind == kind && ui->clock - h->time < 1.0 &&
            (kind == KUI__EDIT_TYPE ? a == h->at && (space || !h->space) : b == h->at || a == h->at);
        h->dropped_n = h->undone_n;
        if (!joins)
        {
            ok = kui__grow(ui, (void **)&h->done, &h->done_cap, h->done_n + 1u, sizeof(kvg_u32));
            if (ok) h->open = h->next++, h->done[h->done_n++] = h->open;
        }
        const ropez_rope before = ropez_retain(ropez_engine_head(&h->engine));
        if (ok) ok = ropez_engine_edit(&h->engine, ropez_engine_head_rev(&h->engine), &d, h->open, 0u) == ropez_ok;
        if (ok)
        {
            // (the paragraphs it changed: shaped again)
            ropez_size first = 0, old_lines = 0, new_lines = 0;
            ropez_delta_lines(&d, before, ropez_engine_head(&h->engine), &first, &old_lines, &new_lines);
            kui__input_edited(e, (kvg_u32)first, (kvg_u32)old_lines, (kvg_u32)new_lines);
            h->kind = kind;
            h->at = kind == KUI__EDIT_TYPE ? a + added : a;
            h->space = space;
            h->time = ui->clock;
            if (kind == KUI__EDIT_OWN) h->open = 0u;
            ok = kui__history_text(ui, e);
        }
        ropez_release(ui->ropes, before);
    }
    ropez_release(ui->ropes, r);
    ropez_delta_deinit(ui->ropes, &d);
    if (ok)
    {
        e->caret = e->anchor = from + kui__utf8_count(ins);
        kui__input_changed(ui, e);
    }
    kui__free(ui, ins);
}

// an input's last edit (a group of them) undone, or its last undone redone;
// the caret where it changed
static void kui__input_undo(kui * const ui, kui__element * const e, const kvg_bool redo)
{
    kui__history * const h = e->history;
    if (h == NULL || (redo ? h->undone_n == h->dropped_n : h->done_n == 0u)) return;
    if (!redo && !kui__grow(ui, (void **)&h->undone, &h->undone_cap, h->undone_n + 1u, sizeof(kvg_u32))) return;
    if (redo && !kui__grow(ui, (void **)&h->done, &h->done_cap, h->done_n + 1u, sizeof(kvg_u32))) return;
    const ropez_rev before = ropez_engine_head_rev(&h->engine);
    const ropez_rope old = ropez_retain(ropez_engine_head(&h->engine));
    if (redo) h->done[h->done_n++] = h->undone[--h->undone_n];
    else h->undone[h->undone_n++] = h->done[--h->done_n];
    if (ropez_engine_undo(&h->engine, h->undone, h->undone_n) != ropez_ok)
    {
        if (redo) h->undone[h->undone_n++] = h->done[--h->done_n];
        else h->done[h->done_n++] = h->undone[--h->undone_n];
        ropez_release(ui->ropes, old);
        return;
    }
    h->open = 0u;
    // (where: the end of the last text it put back, or where it took text out)
    kvg_size at = 0, pos = 0, copied = 0;
    ropez_delta d;
    if (ropez_engine_delta_since(&h->engine, before, &d) == ropez_ok)
    {
        for (ropez_size i = 0; i < d.n; i++)
        {
            const ropez_delta_el * const el = &d.els[i];
            if (el->is_insert)
            {
                pos += ropez_len(el->insert);
                at = pos;
                continue;
            }
            if (el->start > copied) at = pos;
            pos += el->end - el->start;
            copied = el->end;
        }
        if (copied < d.base_len) at = pos;
        ropez_size first = 0, old_lines = 0, new_lines = 0;
        ropez_delta_lines(&d, old, ropez_engine_head(&h->engine), &first, &old_lines, &new_lines);
        kui__input_edited(e, (kvg_u32)first, (kvg_u32)old_lines, (kvg_u32)new_lines);
    }
    else e->reshape_all = kvg_true;
    ropez_release(ui->ropes, old);
    ropez_delta_deinit(ui->ropes, &d);
    if (!kui__history_text(ui, e)) return;
    e->caret = e->anchor = (kvg_u32)ropez_convert(ropez_engine_head(&h->engine), at, ropez_metric_bytes, ropez_metric_codepoints);
    kui__input_changed(ui, e);
}

static const char * kui__clipboard(kui * const ui)
{
    if (ui->options.get_clipboard != NULL) return ui->options.get_clipboard(ui->options.clipboard_userdata);
    return ui->clipboard;
}

static void kui__set_clipboard(kui * const ui, const char * const text, const kvg_size n)
{
    char * const copy = kui__strndup(ui, text, n);
    if (copy == NULL) return;
    if (ui->options.set_clipboard != NULL)
    {
        ui->options.set_clipboard(ui->options.clipboard_userdata, copy);
        kui__free(ui, copy);
        return;
    }
    kui__free(ui, ui->clipboard);
    ui->clipboard = copy;
}

// a textarea's: the end of line (its last caret place on it, before a
// newline or a wrap's space)
static kvg_u32 kui__line_end(const kui__element * const e, const kvg_u32 line)
{
    kvg_u32 end = e->lines[line].first;
    for (kvg_u32 i = end; i < e->carets_n && e->carets[i].line <= line; i++) if (e->carets[i].line == line) end = i;
    return end;
}

// an input's event: the caret placed (press, drag), words and all (an
// input) or a paragraph (a textarea) selected (two clicks, three), a
// textarea scrolled, and keys: text typed, deleted, moved over (Up and Down
// and lines' Home and End in a textarea), copied, cut and pasted, and Enter
// (in a textarea a newline; with Control or Super, submitting)
static void kui__input_event(kui * const ui, kui__element * const e, const layz_event * const event)
{
    const kvg_u32 n = kui__utf8_count(e->text);
    const kvg_bool multiline = kui__multiline(ui, e);
    if (e->caret > n) e->caret = n;
    if (e->anchor > n) e->anchor = n;
    switch (event->kind)
    {
        case layz_event_press:
            e->caret = e->anchor = kui__input_hit(ui, e, event->position.x, event->position.y);
            e->blink = 0.0f;
            e->has_goal = kvg_false;
            e->reveal = kvg_true;
            return;
        case layz_event_drag:
            e->caret = kui__input_hit(ui, e, event->position.x, event->position.y);
            e->blink = 0.0f;
            e->reveal = kvg_true;
            return;
        case layz_event_scroll:
            // (layz's scroll: content moved up is negative, as its scrollers')
            if (multiline) e->scroll_y -= event->delta.y;
            return;
        case layz_event_click:
        case layz_event_tap:
            if (event->clicks >= 3u)
            {
                // (a textarea's: the paragraph under it)
                const char * const s = e->text != NULL ? e->text : "";
                kvg_u32 a = e->caret < e->anchor ? e->caret : e->anchor, c = a;
                if (multiline)
                {
                    while (a > 0u && s[kui__utf8_offset(s, a - 1u)] != '\n') a--;
                    while (c < n && s[kui__utf8_offset(s, c)] != '\n') c++;
                }
                e->anchor = multiline ? a : 0u;
                e->caret = multiline ? c : n;
            }
            else if (event->clicks == 2u && e->text != NULL)
            {
                const kui__breaks b = kui__input_breaks(ui, e);
                if (b.flags != KVG_NULL && n > 0u)
                {
                    // (the word segment under it: a word, its spaces or punctuation)
                    kvg_u32 a = e->caret < n ? e->caret : n - 1u, c = a + 1u;
                    while (!kui__word_start(&b, a)) a--;
                    while (!kui__word_start(&b, c)) c++;
                    e->anchor = a;
                    e->caret = c;
                }
                else
                {
                    e->anchor = kui__word_edge(e->text, &b, e->caret < n ? e->caret + 1u : n, -1);
                    e->caret = kui__word_edge(e->text, &b, e->anchor, 1);
                }
            }
            return;
        case layz_event_key: break;
        default: return;
    }
    if (event->action == layz_key_release) return;
    const kvg_u32 mods = event->mods;
    const kvg_bool shift = (mods & KUI_MOD_SHIFT) != 0u;
    const kvg_bool word = (mods & (KUI_MOD_ALT | KUI_MOD_CONTROL)) != 0u;
    const kvg_bool command = (mods & (KUI_MOD_CONTROL | KUI_MOD_SUPER)) != 0u;
    const kvg_bool selected = e->caret != e->anchor;
    const kvg_u32 lo = e->caret < e->anchor ? e->caret : e->anchor, hi = e->caret < e->anchor ? e->anchor : e->caret;
    const char * const text = e->text != NULL ? e->text : "";
    e->blink = 0.0f;
    e->reveal = kvg_true;
    if (event->codepoint >= 32u && event->codepoint != 127u && !command)
    {
        char utf8[5] = { 0 };
        utf8[kui__utf8_encode(event->codepoint, utf8)] = '\0';
        kui__input_replace(ui, e, lo, hi, utf8, selected ? KUI__EDIT_OWN : KUI__EDIT_TYPE);
        return;
    }
    kvg_u32 to = e->caret;
    const kvg_bool vertical = event->key == KUI_KEY_UP || event->key == KUI_KEY_DOWN;
    if (!vertical) e->has_goal = kvg_false;
    const kvg_bool moves = event->key == KUI_KEY_BACKSPACE || event->key == KUI_KEY_DELETE || event->key == KUI_KEY_LEFT ||
        event->key == KUI_KEY_RIGHT || vertical || event->key == KUI_KEY_HOME || event->key == KUI_KEY_END;
    const kui__breaks b = moves ? kui__input_breaks(ui, e) : (kui__breaks){ KVG_NULL, KVG_NULL, n };
    const kui__caret * const cs = multiline && moves ? kui__carets(ui, e) : NULL;
    switch (event->key)
    {
        case KUI_KEY_BACKSPACE:
            if (selected) kui__input_replace(ui, e, lo, hi, NULL, KUI__EDIT_OWN);
            else if (e->caret > 0u) kui__input_replace(ui, e, word ? kui__word_edge(text, &b, e->caret, -1) : kui__grapheme_step(&b, e->caret, -1), e->caret, NULL, KUI__EDIT_DELETE);
            return;
        case KUI_KEY_DELETE:
            if (selected) kui__input_replace(ui, e, lo, hi, NULL, KUI__EDIT_OWN);
            else if (e->caret < n) kui__input_replace(ui, e, e->caret, word ? kui__word_edge(text, &b, e->caret, 1) : kui__grapheme_step(&b, e->caret, 1), NULL, KUI__EDIT_DELETE);
            return;
        case KUI_KEY_LEFT:
            to = selected && !shift ? lo : word ? kui__word_edge(text, &b, e->caret, -1) : kui__grapheme_step(&b, e->caret, -1);
            break;
        case KUI_KEY_RIGHT:
            to = selected && !shift ? hi : word ? kui__word_edge(text, &b, e->caret, 1) : kui__grapheme_step(&b, e->caret, 1);
            break;
        case KUI_KEY_UP:
        case KUI_KEY_DOWN:
        {
            if (cs == NULL) return;
            // (to the line above or below, at the x it started from)
            const kvg_u32 line = cs[e->caret].line;
            const float goal = e->has_goal ? e->goal_x : cs[e->caret].x;
            if (event->key == KUI_KEY_UP) to = line == 0u ? 0u : kui__line_hit(e, &b, line - 1u, goal);
            else to = line + 1u >= e->lines_n ? n : kui__line_hit(e, &b, line + 1u, goal);
            e->goal_x = goal;
            e->has_goal = kvg_true;
            break;
        }
        case KUI_KEY_HOME: to = cs != NULL && !command ? e->lines[cs[e->caret].line].first : 0u; break;
        case KUI_KEY_END: to = cs != NULL && !command ? kui__line_end(e, cs[e->caret].line) : n; break;
        case KUI_KEY_ENTER:
            if (multiline && !command) kui__input_replace(ui, e, lo, hi, "\n", KUI__EDIT_OWN);
            else e->submitted_update = ui->updates, kui__stir(ui, e);
            return;
        case KUI_KEY_A:
            if (!command) return;
            e->anchor = 0u;
            e->caret = n;
            return;
        case KUI_KEY_C:
        case KUI_KEY_X:
            if (!command || !selected) return;
            kui__set_clipboard(ui, text + kui__utf8_offset(text, lo), kui__utf8_offset(text, hi) - kui__utf8_offset(text, lo));
            if (event->key == KUI_KEY_X) kui__input_replace(ui, e, lo, hi, NULL, KUI__EDIT_OWN);
            return;
        case KUI_KEY_V:
        {
            if (!command) return;
            const char * const paste = kui__clipboard(ui);
            if (paste != NULL && paste[0] != '\0') kui__input_replace(ui, e, lo, hi, paste, KUI__EDIT_OWN);
            return;
        }
        // (Command or Control: Z undoes, with Shift redoes; Y redoes)
        case KUI_KEY_Z:
        case KUI_KEY_Y:
            if (command) kui__input_undo(ui, e, event->key == KUI_KEY_Y || shift);
            return;
        default: return;
    }
    e->caret = to;
    if (!shift) e->anchor = to;
}

// an input's text scrolled: (when it moved or changed) to keep its caret in
// view, an input's sideways, a textarea's down; in its text's bounds
static void kui__input_scroll(kui * const ui, kui__element * const e)
{
    const kui__caret * const cs = kui__carets(ui, e);
    if (cs == NULL) return;
    float bx, by, bw, bh;
    kui__input_box(e, &bx, &by, &bw, &bh);
    const kvg_u32 caret = e->caret < e->carets_n ? e->caret : e->carets_n - 1u;
    if (kui__multiline(ui, e))
    {
        const kui__line * const l = &e->lines[cs[caret].line];
        const kui__line * const last = &e->lines[e->lines_n - 1u];
        if (e->reveal && l->top - e->scroll_y < 0.0f) e->scroll_y = l->top;
        if (e->reveal && l->top + l->height - e->scroll_y > bh) e->scroll_y = l->top + l->height - bh;
        const float most = last->top + last->height - bh > 0.0f ? last->top + last->height - bh : 0.0f;
        e->scroll_y = e->scroll_y < 0.0f ? 0.0f : e->scroll_y > most ? most : e->scroll_y;
        e->scroll_x = 0.0f;
    }
    else
    {
        const float c = cs[caret].x, end = cs[e->carets_n - 1u].x, room = bw - 2.0f;
        if (c - e->scroll_x < 0.0f) e->scroll_x = c;
        if (c - e->scroll_x > room) e->scroll_x = c - room;
        const float most = end - room > 0.0f ? end - room : 0.0f;
        e->scroll_x = e->scroll_x < 0.0f ? 0.0f : e->scroll_x > most ? most : e->scroll_x;
    }
    e->reveal = kvg_false;
}

/* ---- a frame ---- */

static kui__element * kui__element_of(layz_node * const node)
{
    if (node->vtable == &kui__bar_kind) return ((kui__bar *)(void *)node)->of;
    return (kui__element *)node;
}

// a select's menu opened or closed (one open at once)
static void kui__open_select(kui * const ui, kui__element * const e, const kvg_bool open)
{
    const kui_el h = kui__handle(ui, e);
    if (open)
    {
        kui__element * const other = kui__get(ui, ui->open_select);
        if (other != NULL && other != e) kui__set_state(other, KUI__OPEN, kvg_false);
        ui->open_select = h;
        e->reveal = kvg_true;
    }
    else if (ui->open_select == h) ui->open_select = 0u;
    kui__set_state(e, KUI__OPEN, open);
}

// the user's choice of a select's option (a change, if it is one)
static void kui__choose_option(kui * const ui, kui__element * const e, const kui__element * const o)
{
    if (o == NULL || (o->state & KUI__DISABLED) != 0u || o == kui__chosen(ui, e)) return;
    const char * const v = kui__option_value(o);
    char * const copy = kui__strndup(ui, v, KVG_STRLEN(v));
    if (copy == NULL) return;
    kui__free(ui, e->value);
    e->value = copy;
    e->changed_update = ui->updates;
    kui__stir(ui, e);
    e->reveal = kvg_true;
    kui__dirty(e);
}

// a select's: a click on it opens or closes it, on an option chooses it;
// Enter or Space opens or closes it, Escape closes it, Up and Down choose
// the option before or after; it closes as it loses the focus
static void kui__select_event(kui * const ui, kui__element * const e, const layz_event * const event)
{
    switch (event->kind)
    {
        case layz_event_click:
        case layz_event_tap:
        {
            kui__element * c = event->target != NULL ? kui__element_of(event->target) : NULL;
            while (c != NULL && c != e && c->parent != e) c = c->parent;
            if (c == e) kui__open_select(ui, e, (e->state & KUI__OPEN) == 0u);
            else if (c != NULL && c != e->picker && c->tag == ui->tag_option && (c->state & KUI__DISABLED) == 0u)
            {
                kui__choose_option(ui, e, c);
                kui__open_select(ui, e, kvg_false);
            }
            break;
        }
        case layz_event_key:
        {
            if (event->action == layz_key_release) break;
            if (event->key == KUI_KEY_ENTER || event->key == KUI_KEY_SPACE) kui__open_select(ui, e, (e->state & KUI__OPEN) == 0u);
            else if (event->key == KUI_KEY_ESCAPE) kui__open_select(ui, e, kvg_false);
            else if (event->key == KUI_KEY_UP || event->key == KUI_KEY_DOWN)
            {
                const kvg_bool down = event->key == KUI_KEY_DOWN;
                const kui__element * const at = kui__chosen(ui, e);
                const kui__element * c = at == NULL ? (down ? e->first : NULL) : down ? at->next : at->prev;
                while (c != NULL && (c->tag != ui->tag_option || (c->state & KUI__DISABLED) != 0u)) c = down ? c->next : c->prev;
                kui__choose_option(ui, e, c);
            }
            break;
        }
        case layz_event_blur: kui__open_select(ui, e, kvg_false); break;
        default: break;
    }
}

// a press outside the open select's menu closes it
static void kui__close_outside(kui * const ui, layz_node * const target)
{
    kui__element * const open = kui__get(ui, ui->open_select);
    if (open == NULL)
    {
        ui->open_select = 0u;
        return;
    }
    for (const kui__element * a = target != NULL ? kui__element_of(target) : NULL; a != NULL; a = a->parent) if (a == open) return;
    kui__open_select(ui, open, kvg_false);
}

// Selection: texts' codepoints, from one text to another in the tree's
// order. What can be selected: user-select: text (the default; buttons',
// selects' and options' none), not in an input nor a draggable
static kvg_bool kui__laid_out(const kui * ui, const kui__element * e);

static kvg_bool kui__selectable(const kui * const ui, const kui__element * const e)
{
    if (e->style.user_select != 0u) return kvg_false;
    for (const kui__element * a = e; a != NULL; a = a->parent) if (a->draggable || kui__editable(ui, a)) return kvg_false;
    return kvg_true;
}

static kvg_bool kui__selectable_text(const kui * const ui, const kui__element * const e)
{
    return e->node.vtable == &kui__text_kind && kui__laid_out(ui, e) && kui__selectable(ui, e);
}

// the selectable text nearest a point (laid out, what's seen of it): over
// it, else the nearest in y, then x (beside a line of texts, the one
// beside it)
static kui__element * kui__text_near(kui * const ui, const float x, const float y)
{
    kui__element * best = NULL;
    float best_dy = 0.0f, best_dx = 0.0f;
    layz_iter it;
    layz_iter_init(&it, &ui->root->node);
    for (layz_node * n; (n = layz_iter_next(&it)) != NULL;)
    {
        if (n->vtable != &kui__text_kind) continue;
        kui__element * const e = kui__element_of(n);
        const layz_bounds v = n->visible;
        if (!(v.max.x > v.min.x) || !(v.max.y > v.min.y) || !kui__selectable(ui, e)) continue;
        float dy = y < v.min.y ? v.min.y - y : y > v.max.y ? y - v.max.y : 0.0f;
        float dx = x < v.min.x ? v.min.x - x : x > v.max.x ? x - v.max.x : 0.0f;
        // (under a transform: on it where its box is, in its layout space)
        layz_point at;
        if (layz_world(n, NULL) && layz_to_local(n, (layz_point){ x, y }, &at))
        {
            const layz_bounds b = n->bounds;
            const float ly = at.y < b.min.y ? b.min.y - at.y : at.y > b.max.y ? at.y - b.max.y : 0.0f;
            const float lx = at.x < b.min.x ? b.min.x - at.x : at.x > b.max.x ? at.x - b.max.x : 0.0f;
            if (lx == 0.0f && ly == 0.0f) dx = dy = 0.0f;
        }
        if (best != NULL && (dy > best_dy || (dy == best_dy && dx >= best_dx))) continue;
        best = e;
        best_dy = dy;
        best_dx = dx;
    }
    return best;
}

// the caret place in a text nearest a point (laid out): above its first
// line its start, below its last its end
static kvg_u32 kui__text_hit(kui * const ui, kui__element * const e, const float x, const float y)
{
    const kui__breaks b = kui__input_breaks(ui, e);
    if (kui__carets(ui, e) == NULL) return 0u;
    const layz_node * const n = &e->node;
    // (under a transform: the point in its layout space)
    layz_point at = { x, y };
    if (layz_world(n, NULL) && !layz_to_local(n, at, &at)) at = (layz_point){ x, y };
    const float ly = at.y - n->bounds.min.y - n->padding.top;
    const kui__line * const last = &e->lines[e->lines_n - 1u];
    if (ly < e->lines[0].top) return 0u;
    if (ly >= last->top + last->height) return e->carets_n - 1u;
    kvg_u32 line = 0;
    while (line + 1u < e->lines_n && ly >= e->lines[line].top + e->lines[line].height) line++;
    return kui__line_hit(e, &b, line, at.x - n->bounds.min.x - n->padding.left);
}

// the selection in the tree's order: from (a codepoint in a text) to; false
// when there's none (nothing between them, or an end not a selectable text)
static kvg_bool kui__sel_range(const kui * const ui, kui__element ** const from, kvg_u32 * const from_at, kui__element ** const to,
    kvg_u32 * const to_at)
{
    kui__element * const a = kui__get(ui, ui->sel_anchor_el), * const f = kui__get(ui, ui->sel_focus_el);
    if (a == NULL || f == NULL || !kui__selectable_text(ui, a) || !kui__selectable_text(ui, f)) return kvg_false;
    const kvg_u32 an = kui__utf8_count(kui__plain(ui, a)), fn = kui__utf8_count(kui__plain(ui, f));
    const kvg_u32 aa = ui->sel_anchor < an ? ui->sel_anchor : an, fa = ui->sel_focus < fn ? ui->sel_focus : fn;
    kvg_bool forward = aa <= fa;
    if (a != f)
    {
        kui__element * e = ui->root;
        while (e != NULL && e != a && e != f) e = kui__next(ui->root, e, kvg_true);
        forward = e == a;
    }
    else if (aa == fa) return kvg_false;
    *from = forward ? a : f;
    *from_at = forward ? aa : fa;
    *to = forward ? f : a;
    *to_at = forward ? fa : aa;
    return kvg_true;
}

// each text's part of the selection (sel_lo to sel_hi), for kui_draw
static void kui__mark_selection(kui * const ui)
{
    kui__element * from = NULL, * to = NULL;
    kvg_u32 from_at = 0, to_at = 0;
    const kvg_bool any = kui__sel_range(ui, &from, &from_at, &to, &to_at);
    if (!any && !ui->sel_marked) return;
    ui->sel_marked = any;
    kvg_bool in = kvg_false;
    for (kui__element * e = ui->root; e != NULL; e = kui__next(ui->root, e, kvg_true))
    {
        e->sel_lo = e->sel_hi = 0u;
        if (e == from) in = kvg_true;
        if (in && kui__selectable_text(ui, e))
        {
            e->sel_lo = e == from ? from_at : 0u;
            e->sel_hi = e == to ? to_at : kui__utf8_count(kui__plain(ui, e));
        }
        if (e == to) in = kvg_false;
    }
}

// a text's word (its word segment: a word, its spaces or punctuation) or
// line (between its newlines) at a codepoint, selected
static void kui__select_around(kui * const ui, kui__element * const t, const kvg_u32 at, const kvg_bool line)
{
    const char * const s = kui__plain(ui, t);
    const kvg_u32 n = kui__utf8_count(s);
    kvg_u32 a = at < n ? at : n, c = a;
    if (line)
    {
        while (a > 0u && s[kui__utf8_offset(s, a - 1u)] != '\n') a--;
        while (c < n && s[kui__utf8_offset(s, c)] != '\n') c++;
    }
    else if (n > 0u)
    {
        const kui__breaks b = kui__input_breaks(ui, t);
        if (b.flags != KVG_NULL)
        {
            a = a < n ? a : n - 1u;
            c = a + 1u;
            while (!kui__word_start(&b, a)) a--;
            while (!kui__word_start(&b, c)) c++;
        }
        else
        {
            a = kui__word_edge(s, &b, a < n ? a + 1u : n, -1);
            c = kui__word_edge(s, &b, a, 1);
        }
    }
    ui->sel_anchor_el = ui->sel_focus_el = kui__handle(ui, t);
    ui->sel_anchor = a;
    ui->sel_focus = c;
}

// the selection's focus at the text nearest a point
static void kui__select_to(kui * const ui, const layz_point p)
{
    kui__element * const t = kui__text_near(ui, p.x, p.y);
    if (t == NULL) return;
    ui->sel_focus_el = kui__handle(ui, t);
    ui->sel_focus = kui__text_hit(ui, t, p.x, p.y);
}

// a selection dragged past the edge of the scroller its anchor's in: it
// scrolled toward the pointer (faster the further past), as long as it
// can; whether it did
static kvg_bool kui__autoscroll(kui * const ui, const float dt)
{
    const kui__element * const a = kui__get(ui, ui->sel_anchor_el);
    if (a == NULL || !(dt > 0.0f)) return kvg_false;
    for (kui__element * s = a->parent; s != NULL; s = s->parent)
    {
        if (!s->style.scrolls || !kui__laid_out(ui, s)) continue;
        const layz_bounds v = s->node.visible;
        const layz_point p = ui->sel_point;
        const float dx = p.x < v.min.x ? p.x - v.min.x : p.x > v.max.x ? p.x - v.max.x : 0.0f;
        const float dy = p.y < v.min.y ? p.y - v.min.y : p.y > v.max.y ? p.y - v.max.y : 0.0f;
        if (dx == 0.0f && dy == 0.0f) return kvg_false;
        // (content moved up as the pointer's below: scroll negative)
        const layz_point before = s->node.scroll;
        s->node.scroll.x -= 12.0f * dx * dt;
        s->node.scroll.y -= 12.0f * dy * dt;
        layz_clamp_scroll(&s->node);
        return s->node.scroll.x != before.x || s->node.scroll.y != before.y;
    }
    return kvg_false;
}

// the root's events (the mouse's presses and drags under all else, and a
// finger's held): any press ending the selection, the mouse's on what can
// be selected (not in a painter's element) starting one at the text
// nearest (with Shift, moving its focus there), a finger held there
// selecting the word under it; their drags moving its focus to the text
// nearest the pointer; two clicks a word, three a line
static void kui__selection_event(kui * const ui, const layz_event * const event)
{
    switch (event->kind)
    {
        case layz_event_press:
        case layz_event_long_press:
        {
            const kvg_bool mouse = event->finger == LAYZ_MOUSE, held = event->kind == layz_event_long_press;
            const kvg_bool extend = mouse && (event->mods & KUI_MOD_SHIFT) != 0u && kui__get(ui, ui->sel_anchor_el) != NULL;
            if (!held && !extend)
            {
                ui->sel_anchor_el = ui->sel_focus_el = 0u;
                ui->sel_pressed = ui->selecting = kvg_false;
            }
            kui__element * const target = event->target != NULL ? kui__element_of(event->target) : NULL;
            if ((!mouse && !held) || target == NULL || !kui__selectable(ui, target)) return;
            // (a painter's element its app's: a chart's drag not a selection)
            for (const kui__element * a = target; a != NULL; a = a->parent) if (a->painter != NULL || a->paint_name != 0u) return;
            kui__element * const t = kui__text_near(ui, event->position.x, event->position.y);
            if (t == NULL) return;
            const kvg_u32 at = kui__text_hit(ui, t, event->position.x, event->position.y);
            ui->sel_point = event->position;
            ui->selecting = kvg_true;
            // (a finger held: the word under it, its drag from there)
            if (held) kui__select_around(ui, t, at, kvg_false);
            else
            {
                if (!extend)
                {
                    ui->sel_anchor_el = kui__handle(ui, t);
                    ui->sel_anchor = at;
                }
                ui->sel_focus_el = kui__handle(ui, t);
                ui->sel_focus = at;
                ui->sel_pressed = kvg_true;
            }
            return;
        }
        case layz_event_drag:
        {
            if (!ui->selecting) return;
            ui->sel_point = event->position;
            kui__select_to(ui, event->position);
            if (event->phase == layz_phase_end) ui->selecting = kvg_false;
            return;
        }
        case layz_event_release:
            ui->selecting = kvg_false;
            return;
        case layz_event_click:
        {
            kui__element * const t = kui__get(ui, ui->sel_anchor_el);
            if (!ui->sel_pressed || event->clicks < 2u || t == NULL) return;
            kui__select_around(ui, t, ui->sel_anchor, event->clicks >= 3u);
            return;
        }
        default: return;
    }
}

// the selected text into out (cap bytes with its terminator; NULL to
// measure): its texts' parts, a newline between them
static kvg_size kui__selected(const kui * const ui, char * const out, const kvg_size cap)
{
    kui__element * from = NULL, * to = NULL;
    kvg_u32 from_at = 0, to_at = 0;
    kvg_size len = 0;
    if (kui__sel_range(ui, &from, &from_at, &to, &to_at))
    {
        kvg_bool first = kvg_true;
        for (kui__element * e = from; e != NULL; e = kui__next(ui->root, e, kvg_true))
        {
            if (kui__selectable_text(ui, e))
            {
                const char * const s = kui__plain(ui, e);
                const kvg_size a = kui__utf8_offset(s, e == from ? from_at : 0u);
                const kvg_size b = e == to ? kui__utf8_offset(s, to_at) : KVG_STRLEN(s);
                if (!first)
                {
                    if (out != NULL && len + 1u < cap) out[len] = '\n';
                    len++;
                }
                first = kvg_false;
                for (kvg_size i = a; i < b; i++, len++) if (out != NULL && len + 1u < cap) out[len] = s[i];
            }
            if (e == to) break;
        }
    }
    if (out != NULL && cap > 0u) out[len < cap ? len : cap - 1u] = '\0';
    return len;
}

// the element with the focus (NULL: none)
static kui__element * kui__focused(const kui * const ui)
{
    for (kui__element * e = ui->root; e != NULL; e = kui__next(ui->root, e, kvg_true))
        if ((e->state & KUI__FOCUS) != 0u) return e;
    return NULL;
}

// whether the focus is in an input (its keys its own)
static kvg_bool kui__input_focused(const kui * const ui)
{
    for (kui__element * e = ui->root; e != NULL; e = kui__next(ui->root, e, kvg_true))
    {
        if ((e->state & KUI__FOCUS) != 0u) return kui__editable(ui, e);
    }
    return kvg_false;
}

// Control or Super with C (the selection copied) and A (all the texts
// selected), the focus not in an input
static void kui__select_keys(kui * const ui, const layz_input * const input)
{
    for (kvg_u32 k = 0; k < input->keys_n; k++)
    {
        const layz_key * const key = &input->keys[k];
        if (key->action == layz_key_release || (key->mods & (KUI_MOD_CONTROL | KUI_MOD_SUPER)) == 0u) continue;
        if ((key->key != KUI_KEY_C && key->key != KUI_KEY_A) || kui__input_focused(ui)) continue;
        if (key->key == KUI_KEY_C)
        {
            const kvg_size n = kui__selected(ui, NULL, 0u);
            char * const text = n > 0u ? (char *)kui__alloc(ui, n + 1u) : NULL;
            if (text == NULL) continue;
            kui__selected(ui, text, n + 1u);
            kui__set_clipboard(ui, text, n);
            kui__free(ui, text);
            continue;
        }
        kui__element * first = NULL, * last = NULL;
        for (kui__element * e = ui->root; e != NULL; e = kui__next(ui->root, e, kvg_true))
        {
            if (!kui__selectable_text(ui, e)) continue;
            if (first == NULL) first = e;
            last = e;
        }
        if (first == NULL) continue;
        ui->sel_anchor_el = kui__handle(ui, first);
        ui->sel_focus_el = kui__handle(ui, last);
        ui->sel_anchor = 0u;
        ui->sel_focus = kui__utf8_count(kui__plain(ui, last));
    }
}

static void kui__handle_event(layz_node * const node, void * const userdata, const layz_event * const event)
{
    kui * const ui = (kui *)userdata;
    kui__element * const e = kui__element_of(node);
    if (node->vtable == &kui__bar_kind)
    {
        // a scrollbar's thumb or page: its scroller's scroll
        if (event->kind != layz_event_scroll) return;
    }
    switch (event->kind)
    {
        case layz_event_enter: kui__set_state(e, KUI__HOVER, kvg_true); break;
        case layz_event_leave: kui__set_state(e, KUI__HOVER, kvg_false); break;
        case layz_event_press: kui__set_state(e, KUI__ACTIVE, kvg_true); break;
        case layz_event_release:
        case layz_event_cancel: kui__set_state(e, KUI__ACTIVE, kvg_false); break;
        case layz_event_focus: kui__set_state(e, KUI__FOCUS, kvg_true); break;
        case layz_event_blur: kui__set_state(e, KUI__FOCUS, kvg_false); break;
        case layz_event_drag: kui__set_state(e, KUI__ACTIVE, event->phase != layz_phase_end); break;
        case layz_event_scroll:
            // (the wheel its own: counted, not scrolled)
            if (e->wheel) break;
            e->node.scroll.x += event->delta.x;
            e->node.scroll.y += event->delta.y;
            layz_clamp_scroll(&e->node);
            break;
        default: break;
    }
    if ((e->state & KUI__DISABLED) != 0u && event->kind != layz_event_enter && event->kind != layz_event_leave) return;
    if (kui__editable(ui, e) && node->vtable == &kui__input_kind) kui__input_event(ui, e, event);
    if (node->vtable == &kui__select_kind) kui__select_event(ui, e, event);
    if (e == ui->root && (event->kind == layz_event_press || event->kind == layz_event_tap)) kui__close_outside(ui, event->target);
    if (e == ui->root) kui__selection_event(ui, event);
    // a button: Enter or Space a click
    const kvg_bool key_click = event->kind == layz_event_key && e->tag == ui->tag_button && event->action == layz_key_press &&
        (event->key == 257u || event->key == 32u || event->key == 13u);
    if (e->happened_update != ui->updates)
    {
        e->happened = 0;
        e->clicks = 0;
        e->dragged = (layz_point){ 0.0f, 0.0f };
        e->wheeled = (layz_point){ 0.0f, 0.0f };
        e->happened_update = ui->updates;
    }
    e->happened |= 1u << (key_click ? (kvg_u32)layz_event_click : event->kind);
    if (event->kind != layz_event_scroll || e->wheel) kui__stir(ui, e);
    if (event->kind == layz_event_scroll && e->wheel)
    {
        e->wheeled.x += event->delta.x;
        e->wheeled.y += event->delta.y;
    }
    if (event->kind == layz_event_drag)
    {
        e->dragged.x += event->delta.x;
        e->dragged.y += event->delta.y;
    }
    if (key_click) e->clicks = e->clicks > 1u ? e->clicks : 1u;
    else if (event->kind == layz_event_click || event->kind == layz_event_tap) e->clicks = event->clicks > e->clicks ? event->clicks : e->clicks;
    if (e->listener == NULL) return;
    if (key_click)
    {
        layz_event click = *event;
        click.kind = layz_event_click;
        click.clicks = 1u;
        e->listener(ui, kui__handle(ui, e), &click, e->userdata);
        return;
    }
    e->listener(ui, kui__handle(ui, e), event, e->userdata);
}

// a rich text's spans restyled where they changed (not laid out: no layz
// node of their own); whether any changed (its text to be shaped again)
static kui_result kui__prepare_spans(kui * const ui, kui__element * const parent, const kvg_bool restyle, kvg_bool * const changed)
{
    for (kui__element * c = parent->first; c != NULL; c = c->next)
    {
        const kvg_bool again = restyle || c->dirty;
        if (again)
        {
            const kui_result r = kui__restyle(ui, c);
            if (r != kui_ok) return r;
            *changed = kvg_true;
        }
        if (c->text_dirty) *changed = kvg_true;
        c->text_dirty = kvg_false;
        c->dirty = kvg_false;
        c->node.parent = c->node.next = c->node.prev = c->node.first_child = c->node.last_child = NULL;
        const kui_result r = kui__prepare_spans(ui, c, again, changed);
        if (r != kui_ok) return r;
    }
    return kui_ok;
}

// layz's tree made again from kui's (hidden elements left out; scrollers
// their bars); styles worked out where they changed
static kui_result kui__attach_bar(kui * const ui, kui__element * const e)
{
    // a scroller's scrollbar: floating at its right, its last child
    layz_node * const node = &e->node;
    if (e->bar == NULL)
    {
        if ((e->bar = (kui__bar *)kui__part(&ui->bars, sizeof(kui__bar))) == NULL) return kui_alloc;
        layz_node_init(&e->bar->node, &kui__bar_kind);
        e->bar->node.id = node->id | KUI__BAR_ID;
        e->bar->of = e;
    }
    layz_node * const bar = &e->bar->node;
    bar->width = (layz_sizing){ .kind = layz_sizing_fixed, .value = 8.0f };
    bar->height = (layz_sizing){ .kind = layz_sizing_percent, .value = 1.0f };
    // (painted with its scroller's layer: floating ones are painted by order)
    e->bar->floating = (layz_float){ .kind = layz_floating_parent, .anchor = layz_anchor_top_right, .target_anchor = layz_anchor_top_right,
        .order = e->z };
    e->bar->scrollbar = (layz_scrollbar){ .of = node, .axis = layz_direction_column, .thumb_min = 24.0f };
    bar->floating = &e->bar->floating;
    bar->scrollbar = &e->bar->scrollbar;
    bar->first_child = bar->last_child = NULL;
    bar->parent = node;
    bar->next = NULL;
    bar->prev = node->last_child;
    if (node->last_child != NULL) node->last_child->next = bar;
    else node->first_child = bar;
    node->last_child = bar;
    return kui_ok;
}

static kui_result kui__prepare(kui * const ui)
{
    kui__element * const root = ui->root;
    kui__element * e = root;
    kvg_bool restyle_below = ui->restyle_all;
    ui->restyle_all = kvg_false;
    // (pre-order: a node's children linked as it's reached)
    root->node.parent = root->node.next = root->node.prev = NULL;
    while (e != NULL)
    {
        const kvg_bool restyle = restyle_below || e->dirty || (e->parent != NULL && e->parent->dirty);
        if (restyle)
        {
            const kui_result r = kui__restyle(ui, e);
            if (r != kui_ok) return r;
        }
        // (a text of spans: they're its text)
        const kvg_bool rich = kui__rich(ui, e);
        if (rich)
        {
            kvg_bool changed = restyle || e->shaped == NULL;
            const kui_result r = kui__prepare_spans(ui, e, restyle, &changed);
            if (r != kui_ok) return r;
            if (changed) e->text_dirty = kvg_true;
        }
        if (e->text != NULL || rich)
        {
            const kui_result r = kui__shape(ui, e);
            if (r != kui_ok) return r;
        }
        layz_node * const node = &e->node;
        const kvg_bool input = kui__editable(ui, e);
        if (input && e->text == NULL)
        {
            const kui_result r = kui__shape(ui, e);
            if (r != kui_ok) return r;
        }
        const kvg_bool select = e->tag == ui->tag_select;
        node->vtable = input ? &kui__input_kind : select ? &kui__select_kind :
            e->tag == ui->tag_sprite || e->tag == ui->tag_meter ? &kui__sprite_kind :
            (e->text != NULL || rich) && e->shaped != NULL ? &kui__text_kind : &kui__box_kind;
        node->events = layz_events_hover | layz_events_click | layz_events_tap;
        if (e->tag == ui->tag_button || select) node->events |= layz_events_focus | layz_events_key;
        if (input) node->events |= layz_events_focus | layz_events_key | layz_events_drag;
        if (kui__multiline(ui, e)) node->events |= layz_events_scroll;
        if (e->style.scrolls) node->events |= layz_events_scroll;
        if (e->draggable) node->events |= layz_events_drag;
        // (the wheel its own: all of it taken, none past it)
        if (e->wheel) node->events |= layz_events_scroll | layz_events_scroll_stop;
        // (the root: the mouse's drags under all else, and a finger's held
        // first, select text)
        if (e == root) node->events |= layz_events_drag_held;
        node->first_child = node->last_child = NULL;
        // (a select's children in its picker, its option checked)
        layz_node * into = node;
        kui__element * const picker = select ? e->picker != NULL ? e->picker : (e->picker = kui__new(ui, ui->tag_picker)) : NULL;
        if (select)
        {
            if (picker == NULL) return kui_alloc;
            picker->parent = e;
            if (restyle || picker->dirty)
            {
                const kui_result r = kui__restyle(ui, picker);
                if (r != kui_ok) return r;
            }
            picker->dirty = kvg_false;
            picker->node.vtable = &kui__box_kind;
            picker->node.events = layz_events_hover | layz_events_click | layz_events_tap;
            picker->node.first_child = picker->node.last_child = NULL;
            const kui__element * const chosen = kui__chosen(ui, e);
            for (kui__element * c = e->first; c != NULL; c = c->next) kui__set_state(c, KUI__CHECKED, c == chosen);
            into = &picker->node;
        }
        for (kui__element * c = rich ? NULL : e->first; c != NULL; c = c->next)
        {
            if (c->dirty || restyle) c->dirty = kvg_true;
            if (select && picker->style.hidden)
            {
                // (a shut select's options: not laid out)
                c->node.parent = c->node.next = c->node.prev = NULL;
                continue;
            }
            if (c->style.hidden && !c->dirty) continue;
            c->node.parent = into;
            c->node.next = NULL;
            c->node.prev = into->last_child;
            if (into->last_child != NULL) into->last_child->next = &c->node;
            else into->first_child = &c->node;
            into->last_child = &c->node;
        }
        if (select && !picker->style.hidden)
        {
            picker->node.parent = node;
            picker->node.next = picker->node.prev = NULL;
            node->first_child = node->last_child = &picker->node;
        }
        else if (select) picker->node.parent = picker->node.next = picker->node.prev = NULL;
        if (select && !picker->style.hidden && picker->style.scrolls)
        {
            picker->node.events |= layz_events_scroll;
            const kui_result r = kui__attach_bar(ui, picker);
            if (r != kui_ok) return r;
        }
        if (e->style.scrolls)
        {
            const kui_result r = kui__attach_bar(ui, e);
            if (r != kui_ok) return r;
        }
        e->dirty = kvg_false;
        (void)restyle;
        // next: the first child, else a next sibling up the tree
        if (e->first != NULL && !rich) { e = e->first; continue; }
        while (e != NULL && e != root && e->next == NULL) e = e->parent;
        e = e != NULL && e != root ? e->next : NULL;
    }
    // hidden elements restyled (they may show) but left out: unlink them
    for (kui__element * p = root; p != NULL;)
    {
        for (layz_node * c = (p->picker != NULL ? &p->picker->node : &p->node)->first_child; c != NULL;)
        {
            layz_node * const next = c->next;
            if (c->vtable != &kui__bar_kind && kui__element_of(c)->style.hidden) layz_remove(c);
            c = next;
        }
        if (p->first != NULL) { p = p->first; continue; }
        while (p != NULL && p != root && p->next == NULL) p = p->parent;
        p = p != NULL && p != root ? p->next : NULL;
    }
    // children in order (order's; else as they are), then grids' sizes:
    // room for their columns and as many rows as their children could take
    for (kui__element * p = root; p != NULL; p = kui__next(root, p, kvg_true))
    {
        layz_node * const parent = p->picker != NULL ? &p->picker->node : &p->node;
        kvg_bool ordered = kvg_false;
        for (layz_node * c = parent->first_child; c != NULL && !ordered; c = c->next)
        {
            ordered = c->vtable != &kui__bar_kind && kui__element_of(c)->style.order != 0;
        }
        if (ordered)
        {
            // (an insertion sort: stable; scrollbars last)
            #define KUI__ORDER(c) ((c)->vtable == &kui__bar_kind ? 0x7fffffff : kui__element_of(c)->style.order)
            for (layz_node * c = parent->first_child; c != NULL;)
            {
                layz_node * const next = c->next;
                layz_node * before = c->prev;
                while (before != NULL && KUI__ORDER(before) > KUI__ORDER(c)) before = before->prev;
                if (before != c->prev)
                {
                    layz_remove(c);
                    if (before == NULL) layz_prepend_child(parent, c);
                    else layz_insert_after(before, c);
                }
                c = next;
            }
            #undef KUI__ORDER
        }
        if (p->grid == NULL || p->node.grid == NULL) continue;
        layz_grid * const g = &p->grid->g;
        // (grid-area: a name's cells, or row-start / column-start / row-end
        // / column-end)
        for (layz_node * c = p->node.first_child; c != NULL; c = c->next)
        {
            if (c->vtable == &kui__bar_kind) continue;
            const char * const area = kui__element_of(c)->style.area;
            if (area == NULL || c->cell == NULL) continue;
            const char * slash = area;
            while (*slash != '\0' && *slash != '/') slash++;
            if (*slash == '/')
            {
                int lines[4] = { 0, 0, 0, 0 };
                const char * q = area;
                for (int i = 0; i < 4 && *q != '\0'; i++)
                {
                    const char * e = q;
                    while (*e != '\0' && *e != '/') e++;
                    while (q < e && kui__space(*q)) q++;
                    const char * after = NULL;
                    const float v = kui__number(q, e, &after);
                    if (after != NULL) lines[i] = (int)v;
                    q = *e == '/' ? e + 1 : e;
                }
                c->cell->row = lines[0], c->cell->column = lines[1], c->cell->row_end = lines[2], c->cell->column_end = lines[3];
                continue;
            }
            for (kvg_u32 i = 0; i < p->grid->areas_n; i++)
            {
                const struct kui__area * const a = &p->grid->areas[i];
                if (a->name != area && kui__strcmp(a->name, area) != 0) continue;
                c->cell->column = a->column + 1, c->cell->column_end = a->column_end + 1;
                c->cell->row = a->row + 1, c->cell->row_end = a->row_end + 1;
                break;
            }
        }
        kvg_u32 need = (g->columns_n > 0u ? g->columns_n : 1u) + g->rows_n + 1u + g->repeat_n * (g->repeat_max > 0u ? g->repeat_max : 1u) +
            g->row_repeat_n * (g->row_repeat_max > 0u ? g->row_repeat_max : 1u);
        for (const layz_node * c = p->node.first_child; c != NULL; c = c->next)
        {
            static const layz_cell none = { 0, 0, 0, 0, 0, 0, 0 };
            const layz_cell * const k = c->cell != NULL ? c->cell : &none;
            need += (k->row_span > 1u ? k->row_span : 1u) + (k->column_span > 1u ? k->column_span : 1u);
            need += (kvg_u32)(k->row > 0 ? k->row : 0) + (kvg_u32)(k->row_end > 0 ? k->row_end : 0);
            need += (kvg_u32)(k->column > 0 ? k->column : 0) + (kvg_u32)(k->column_end > 0 ? k->column_end : 0);
        }
        if (!kui__grow(ui, (void **)&g->sizes, &p->grid->sizes_cap, need, sizeof(layz_track_size))) return kui_alloc;
        g->sizes_cap = p->grid->sizes_cap;
    }
    return kui_ok;
}

static float kui__maxf(const float a, const float b) { return a > b ? a : b; }
static float kui__minf(const float a, const float b) { return a < b ? a : b; }

// the element e's laid out in: its parent (a select's children: its picker)
static kui__element * kui__laid_parent(const kui__element * const e)
{
    kui__element * const p = e->parent;
    return p != NULL && p->picker != NULL && p->picker != e ? p->picker : p;
}

// the next element after e (pre-order), its children too if descend
static kui__element * kui__next(kui__element * const root, kui__element * e, const kvg_bool descend)
{
    // (a select's picker first: its options inside it, as they're laid out)
    if (descend && e->picker != NULL) return e->picker;
    if (descend && e->parent != NULL && e->parent->picker == e && e->parent->first != NULL) return e->parent->first;
    if (descend && e->first != NULL) return e->first;
    while (e != NULL && e != root && e->next == NULL) e = e->parent;
    return e != NULL && e != root ? e->next : NULL;
}

// whether e is in layz's tree (not display: none, nor below one)
static kvg_bool kui__laid_out(const kui * const ui, const kui__element * const e)
{
    return e == ui->root || e->node.parent != NULL;
}

// Layout transitions: each element's size and place in its parent (its
// scroll aside) as laid out; those that changed (not with the area) ease
// there from where they're shown. Sizes mid-way pinned (fixed): whether
// any was, to lay out again.
static kvg_bool kui__animate_layout(kui * const ui, const animz_u64 dt, const kvg_bool resized)
{
    const kvg_u32 bit = 1u << kui__group_layout;
    // the targets, and transitions started (as far in as this update's dt)
    kvg_bool started = kvg_false;
    for (kui__element * e = ui->root; e != NULL;)
    {
        if (!kui__laid_out(ui, e))
        {
            // (hidden: shown where it's laid out when it's back)
            for (kui__element * c = e; c != NULL; c = kui__next(e, c, kvg_true))
            {
                if ((c->animating & bit) != 0u) animz_stop(ui->animz, c->anim_id[kui__group_layout]);
                c->animating &= ~bit;
                c->laid = kvg_false;
            }
            e = kui__next(ui->root, e, kvg_false);
            continue;
        }
        const layz_bounds b = e->node.bounds;
        const kui__element * const p = kui__laid_parent(e);
        const float target[4] = {
            p != NULL ? b.min.x - p->node.bounds.min.x - p->node.scroll.x : b.min.x,
            p != NULL ? b.min.y - p->node.bounds.min.y - p->node.scroll.y : b.min.y,
            b.max.x - b.min.x, b.max.y - b.min.y,
        };
        const float duration = e->style.transition[kui__group_layout];
        kvg_bool changed = kvg_false;
        for (int i = 0; i < 4; i++) changed = changed || target[i] != e->layout_target[i];
        if (duration > 0.0f && e->laid && !resized)
        {
            if (changed)
            {
                kui__start(ui, e, kui__group_layout, e->layout_shown, target, 4u, duration, e->style.ease[kui__group_layout], dt);
                started = kvg_true;
            }
        }
        else if ((e->animating & bit) != 0u)
        {
            animz_stop(ui->animz, e->anim_id[kui__group_layout]);
            e->animating &= ~bit;
        }
        for (int i = 0; i < 4; i++) e->layout_target[i] = target[i];
        e->laid = kvg_true;
        e = kui__next(ui->root, e, kvg_true);
    }
    // (those started sampled where they are)
    if (started) animz_tick(ui->animz, 0u);

    // what's shown: sizes mid-way pinned
    kvg_bool pinned = kvg_false;
    for (kui__element * e = ui->root; e != NULL;)
    {
        if (!kui__laid_out(ui, e))
        {
            e = kui__next(ui->root, e, kvg_false);
            continue;
        }
        if ((e->animating & bit) != 0u && ui->clock_ms >= e->anim_end[kui__group_layout]) e->animating &= ~bit;
        if ((e->animating & bit) == 0u)
        {
            for (int i = 0; i < 4; i++) e->layout_shown[i] = e->layout_target[i];
        }
        else
        {
            for (int i = 0; i < 4; i++) e->layout_shown[i] = e->anim_value[kui__group_layout][i];
            if ((e->animating & ((1u << kui__groups) - 1u)) == 0u) ui->animating++;
            if (e->layout_shown[2] != e->layout_target[2] || e->layout_shown[3] != e->layout_target[3])
            {
                e->node.width = (layz_sizing){ .kind = layz_sizing_fixed, .value = e->layout_shown[2] };
                e->node.height = (layz_sizing){ .kind = layz_sizing_fixed, .value = e->layout_shown[3] };
                pinned = kvg_true;
            }
        }
        e = kui__next(ui->root, e, kvg_true);
    }
    return pinned;
}

// open selects' menus scrolled to show their options (as they opened, or
// were chosen by keys); whether any scrolled
static kvg_bool kui__reveal_options(kui * const ui)
{
    kvg_bool scrolled = kvg_false;
    for (kui__element * e = ui->root; e != NULL; e = kui__next(ui->root, e, kvg_true))
    {
        if (e->picker == NULL || !e->reveal) continue;
        kui__element * const picker = e->picker;
        const kui__element * const c = kui__chosen(ui, e);
        if (!kui__laid_out(ui, picker) || c == NULL || !kui__laid_out(ui, c)) continue;
        e->reveal = kvg_false;
        layz_node * const n = &picker->node;
        const float above = c->node.bounds.min.y - (n->bounds.min.y + n->padding.top);
        const float below = c->node.bounds.max.y - (n->bounds.max.y - n->padding.bottom);
        const float was = n->scroll.y;
        if (above < 0.0f) n->scroll.y -= above;
        else if (below > 0.0f) n->scroll.y -= below;
        layz_clamp_scroll(n);
        scrolled = scrolled || n->scroll.y != was;
    }
    return scrolled;
}

// where each element's drawn: its parent's drawn place (scrolled) and its
// place in it as shown, and what its parents' clips (as drawn) let be seen
static void kui__place_drawn(kui * const ui)
{
    const layz_bounds all = { { -1e30f, -1e30f }, { 1e30f, 1e30f } };
    for (kui__element * e = ui->root; e != NULL;)
    {
        if (!kui__laid_out(ui, e))
        {
            e = kui__next(ui->root, e, kvg_false);
            continue;
        }
        const layz_bounds b = e->node.bounds;
        const kui__element * const p = kui__laid_parent(e);
        layz_point at = b.min;
        layz_bounds clip = all;
        if (p != NULL)
        {
            const kvg_bool moving = (e->animating & 1u << kui__group_layout) != 0u;
            const float x = moving ? e->layout_shown[0] : b.min.x - p->node.bounds.min.x - p->node.scroll.x;
            const float y = moving ? e->layout_shown[1] : b.min.y - p->node.bounds.min.y - p->node.scroll.y;
            at = (layz_point){ p->drawn.min.x + p->node.scroll.x + x, p->drawn.min.y + p->node.scroll.y + y };
            // (floating ones escape their parents' clips, unless kept in)
            if (e->node.floating == NULL || e->node.floating->kind == layz_floating_none || e->node.floating->clipped)
            {
                // its parent's clip: what's seen of its parent, cut to it where it clips
                clip = p == ui->root ? all : p->drawn_clip;
                if ((p->node.clip & layz_clip_x) != 0u) clip.min.x = kui__maxf(clip.min.x, p->drawn.min.x), clip.max.x = kui__minf(clip.max.x, p->drawn.max.x);
                if ((p->node.clip & layz_clip_y) != 0u) clip.min.y = kui__maxf(clip.min.y, p->drawn.min.y), clip.max.y = kui__minf(clip.max.y, p->drawn.max.y);
            }
        }
        e->drawn_clip = clip;
        e->drawn = (layz_bounds){ at, { at.x + (b.max.x - b.min.x), at.y + (b.max.y - b.min.y) } };
        e->drawn_visible = (layz_bounds){
            { kui__maxf(e->drawn.min.x, clip.min.x), kui__maxf(e->drawn.min.y, clip.min.y) },
            { kui__minf(e->drawn.max.x, clip.max.x), kui__minf(e->drawn.max.y, clip.max.y) },
        };
        e = kui__next(ui->root, e, kvg_true);
    }
}

// a scale root's scale: by its mode, for an area of width by height
static float kui__scale_of(const float width, const float height, const float sw, const float sh, const float match, const kvg_u32 mode)
{
    const float rx = width / sw, ry = height / sh;
    if (mode == kui_scale_expand) return rx < ry ? rx : ry;
    if (mode == kui_scale_shrink) return rx > ry ? rx : ry;
    // (log2-blended, 2^lerp(log2 rx, log2 ry): halfway between twice and
    // half is 1)
    if (match <= 0.0f) return rx;
    if (match >= 1.0f) return ry;
    return KVG_POWF(rx, 1.0f - match) * KVG_POWF(ry, match);
}

// a pixel root's place (kui_options', else its root's -kui-pixel-root):
// its whole-number scale, its offset centring it, the size it's laid out
// at; else a scale root's (kui_options', else its root's
// -kui-scale-root): the area laid out at its size over its scale
static void kui__view(kui * const ui, const float width, const float height, float * const lw, float * const lh)
{
    float bw = ui->options.base_width, bh = ui->options.base_height;
    if (!(bw > 0.0f && bh > 0.0f) && ui->root != NULL) bw = ui->root->style.pixel_root[0], bh = ui->root->style.pixel_root[1];
    ui->view_x = ui->view_y = 0.0f, ui->view_scale = 1.0f, ui->view_w = 0.0f, ui->view_h = 0.0f;
    ui->view_scaled = kvg_false;
    *lw = width, *lh = height;
    if (!(bw > 0.0f && bh > 0.0f))
    {
        const kui_options * const o = &ui->options;
        const kui__style * const rs = ui->root != NULL ? &ui->root->style : NULL;
        const kvg_bool own = o->scale_width > 0.0f && o->scale_height > 0.0f;
        if (!own && (rs == NULL || !(rs->scale_root[0] > 0.0f && rs->scale_root[1] > 0.0f))) return;
        if (!(width > 0.0f && height > 0.0f)) return;
        const float k = own ? kui__scale_of(width, height, o->scale_width, o->scale_height, o->scale_match, o->scale_mode) :
            kui__scale_of(width, height, rs->scale_root[0], rs->scale_root[1], rs->scale_root[2], rs->scale_mode);
        if (!(k > 0.0f)) return;
        ui->view_scale = k, ui->view_scaled = kvg_true;
        *lw = width / k, *lh = height / k;
        return;
    }
    float k = (float)(kvg_u32)(width / bw < height / bh ? width / bw : height / bh);
    if (k < 1.0f) k = 1.0f;
    ui->view_scale = k;
    ui->view_x = (float)(kvg_i32)((width - bw * k) * 0.5f), ui->view_y = (float)(kvg_i32)((height - bh * k) * 0.5f);
    ui->view_w = bw, ui->view_h = bh;
    *lw = bw, *lh = bh;
}

// (snapping, -kui-snap: pixel's (the root's) or kui_options.snap's: device
// pixels a unit as the tree's drawn (a pixel or scale root's scale in it);
// 0: not snapping, or not drawn yet)
static float kui__snap_scale(const kui * const ui)
{
    const kvg_bool on = ui->options.snap || (ui->root != NULL && ui->root->style.snap);
    if (!on || !(ui->device_scale > 0.0f)) return 0.0f;
    return ui->device_scale * (ui->view_scale > 0.0f ? ui->view_scale : 1.0f);
}

// (boxes on whole device pixels, snapping)
static void kui__snap(kui * const ui)
{
    const float s = kui__snap_scale(ui);
    if (s > 0.0f) layz_snap(&ui->root->node, s);
}

KUI_EXPORT kui_result kui_update(kui * const ui, const layz_input * const input, const float dt, const float width, const float height)
{
    if (ui == NULL || ui->stack_n > 0u) return kui_error;
    ui->updates++;
    ui->pressed_n = 0u;
    ui->keyed_n = 0u;
    // (the last frame's asked shortcuts: kui_get_keys')
    KVG_MEMCPY(ui->asked, ui->asking, sizeof(layz_key) * ui->asking_n);
    ui->asked_n = ui->asking_n;
    ui->asking_n = 0u;
    const float step = dt > 0.0f ? dt : 0.0f;
    const kvg_bool resized = width != ui->area[0] || height != ui->area[1];
    ui->area[0] = width;
    ui->area[1] = height;
    // (a pixel root: laid out at its base size, at the largest whole-number
    // scale the area holds, centred; input mapped back to it)
    float lw = width, lh = height;
    layz_input mapped;
    const layz_input * in = input;
    kui__view(ui, width, height, &lw, &lh);
    if (input != NULL && (ui->view_w > 0.0f || ui->view_scaled))
    {
        const float k = ui->view_scale;
        mapped = *input;
        mapped.mouse = (layz_point){ (input->mouse.x - ui->view_x) / k, (input->mouse.y - ui->view_y) / k };
        mapped.wheel = (layz_point){ input->wheel.x / k, input->wheel.y / k };
        in = &mapped;
    }
    // (@font-face's fonts not loaded yet: their failures kui_load_fonts's to tell)
    if (ui->faces_loaded < ui->faces_n && kvg_get_api() != NULL) (void)kui_load_fonts(ui);
    if (kvg_get_api() != NULL && kui__sheets_pending(ui)) (void)kui_load_sprites(ui);
    {
        kui_result r = kui__prepare(ui);
        if (r != kui_ok) return r;
        // (its root's -kui-pixel-root, as it's styled now)
        kui__view(ui, width, height, &lw, &lh);
        if (ui->focus_requested)
        {
            // (kui_focus's: the tree laid out first, to find it in)
            kui__animate(ui);
            if (layz_layout(&ui->root->node, lw, lh, ui) != layz_ok) return kui_error;
            ui->updating = kvg_true;
            layz_focus(ui->input, &ui->root->node, ui->focus_request, ui);
            ui->updating = kvg_false;
            ui->focus_requested = kvg_false;
            r = kui__prepare(ui);
            if (r != kui_ok) return r;
        }
        if (in != NULL)
        {
            ui->pointer = in->mouse;
            ui->pointer_known = kvg_true;
            // (laid out as shown, for input; then again after it)
            kui__animate(ui);
            if (layz_layout(&ui->root->node, lw, lh, ui) != layz_ok) return kui_error;
            kui__snap(ui);
            ui->updating = kvg_true;
            kui__select_keys(ui, in);
            const kvg_bool typing = in->keys_n > 0u && kui__input_focused(ui);
            for (kvg_u32 k = 0; k < in->keys_n && !typing && ui->pressed_n < 16u; k++)
                if (in->keys[k].action != layz_key_release) ui->pressed[ui->pressed_n++] = in->keys[k];
            ui->mods = in->mods;
            kui__element * const focus = in->keys_n > 0u ? kui__focused(ui) : NULL;
            for (kvg_u32 k = 0; k < in->keys_n && ui->keyed_n < 32u; k++)
                if (in->keys[k].action != layz_key_release)
                    ui->keyed[ui->keyed_n++] = (kui_key_event){ .key = in->keys[k], .focus = focus != NULL ? kui__handle(ui, focus) : 0u, .typing = typing };
            const layz_result lr = layz_update(ui->input, &ui->root->node, in, dt, ui);
            ui->updating = kvg_false;
            while (ui->doomed != NULL)
            {
                kui__element * const d = ui->doomed;
                ui->doomed = d->doomed_next;
                kui__destroy(ui, d);
            }
            if (lr != layz_ok) return kui_error;
            // what input changed (state, scroll, the tree): styled again
            r = kui__prepare(ui);
            if (r != kui_ok) return r;
        }
    }
    // animz on (its ms a running sum's, not to drift), laid out as shown
    // (where layout transitions are mid-way, again, their sizes pinned),
    // then where it's all drawn
    ui->clock += step;
    const animz_u64 now = (animz_u64)(ui->clock * 1000.0 + 0.5);
    const animz_u64 tick = now - ui->clock_ms;
    ui->clock_ms = now;
    animz_tick(ui->animz, tick);
    kui__animate(ui);
    // (inputs: the focused one's caret blinking)
    for (kui__element * e = ui->root; e != NULL; e = kui__next(ui->root, e, kvg_true))
    {
        if (!kui__editable(ui, e) || (e->state & KUI__FOCUS) == 0u) continue;
        e->blink += step;
        ui->animating++;
    }
    // (<sprite>s playing: frames to come)
    for (kui__element * e = ui->root; e != NULL; e = kui__next(ui->root, e, kvg_true))
    {
        if (e->tag != ui->tag_sprite || !e->sprite_playing) continue;
        kvg_u32 sprite;
        kvg_bool moving = kvg_false;
        kui__sprite_now(ui, e, &sprite, &moving);
        if (moving) ui->animating++;
    }
    const kvg_bool autoscrolled = ui->selecting && kui__autoscroll(ui, step);
    if (autoscrolled) ui->animating++;
    if (layz_layout(&ui->root->node, lw, lh, ui) != layz_ok) return kui_error;
    if (kui__animate_layout(ui, tick, resized) && layz_layout(&ui->root->node, lw, lh, ui) != layz_ok) return kui_error;
    if (kui__reveal_options(ui) && layz_layout(&ui->root->node, lw, lh, ui) != layz_ok) return kui_error;
    // (size classes from the boxes as laid out: those that changed styled
    // and laid out again, now (a few rounds at most: one that changes the
    // box it's measured by is held where the last round left it))
    for (int round = 0; round < 3 && ui->size_specs && kui__size_classes(ui, lw, lh); round++)
    {
        const kui_result r = kui__prepare(ui);
        if (r != kui_ok) return r;
        if (layz_layout(&ui->root->node, lw, lh, ui) != layz_ok) return kui_error;
    }
    kui__snap(ui);
    // (transforms in their boxes as laid out, and transitions' as they
    // are: worlds placed again where they changed)
    {
        kvg_bool moved = kvg_false;
        for (kui__element * e = ui->root; e != NULL; e = kui__next(ui->root, e, kvg_true))
        {
            if (e->transform != NULL || e->node.transform != NULL) moved = kui__resolve_transform(e) || moved;
        }
        if (moved && layz_place_transforms(&ui->root->node, lw, lh) != layz_ok) return kui_error;
    }
    kui__place_drawn(ui);
    // (inputs' text scrolled to their carets)
    for (kui__element * e = ui->root; e != NULL; e = kui__next(ui->root, e, kvg_true))
    {
        if (!kui__editable(ui, e) || !kui__laid_out(ui, e)) continue;
        // (a textarea's text wrapped at its width)
        const layz_node * const n = &e->node;
        const float w = n->bounds.max.x - n->bounds.min.x - n->padding.left - n->padding.right;
        if (kui__multiline(ui, e) && w > 0.0f && w != e->flow_width)
        {
            e->flow_width = w;
            if (e->paras_n > 0u) kui__paras_flow(ui, e, w);
            kui__flow(ui, e, kvg_false, w);
            kui__flow(ui, e, kvg_true, w);
            e->carets_dirty = kvg_true;
        }
        kui__input_scroll(ui, e);
    }
    // (scrolled under the pointer: the selection to it as it's laid out)
    if (autoscrolled) kui__select_to(ui, ui->sel_point);
    if (ui->laid_out != NULL) ui->laid_out(ui, ui->laid_out_userdata);
    return kui_ok;
}

KUI_EXPORT const char * kui_cursor_name(const kui_cursor cursor)
{
    static const char * const names[] = {
        "default", "text", "pointer", "move", "grab", "grabbing", "not-allowed", "crosshair",
        "ew-resize", "ns-resize", "nwse-resize", "nesw-resize",
    };
    return cursor < sizeof(names) / sizeof(names[0]) ? names[cursor] : "default";
}

KUI_EXPORT kvg_u32 kui_keys_in(const kui * const ui, const kui_el el, kui_key_event * const out, const kvg_u32 cap)
{
    if (ui == NULL) return 0u;
    const kui__element * const in = el != 0u ? kui__get(ui, el) : NULL;
    if (el != 0u && in == NULL) return 0u;
    kvg_u32 n = 0u;
    for (kvg_u32 k = 0; k < ui->keyed_n; k++)
    {
        const kui_key_event * const ev = &ui->keyed[k];
        if (in != NULL)
        {
            const kui__element * f = ev->focus != 0u ? kui__get(ui, ev->focus) : NULL;
            while (f != NULL && f != in) f = f->parent;
            if (f == NULL) continue;
        }
        if (out != NULL && n < cap) out[n] = *ev;
        n++;
    }
    return n;
}

KUI_EXPORT kvg_u32 kui_mods(const kui * const ui)
{
    return ui != NULL ? ui->mods : 0u;
}

KUI_EXPORT kvg_u32 kui_pressed(const kui * const ui, const kvg_u32 key, const kvg_u32 mods)
{
    kvg_u32 n = 0;
    const kvg_u32 all = KUI_MOD_SHIFT | KUI_MOD_CONTROL | KUI_MOD_ALT | KUI_MOD_SUPER;
    // (asked for: a key its app takes)
    if (ui != NULL)
    {
        kui * const u = (kui *)ui;
        kvg_bool known = kvg_false;
        for (kvg_u32 k = 0; k < u->asking_n && !known; k++) known = u->asking[k].key == key && u->asking[k].mods == (mods & all);
        if (!known && u->asking_n < 32u) u->asking[u->asking_n++] = (layz_key){ .key = key, .mods = mods & all };
    }
    for (kvg_u32 k = 0; ui != NULL && k < ui->pressed_n; k++) n += ui->pressed[k].key == key && (ui->pressed[k].mods & all) == (mods & all);
    return n;
}

KUI_EXPORT void kui_get_keys(const kui * const ui, kui_keys * const keys)
{
    if (keys == NULL) return;
    KVG_MEMSET(keys, 0, sizeof(*keys));
    if (ui == NULL) return;
    keys->typing = kui__input_focused(ui);
    keys->focused = ui->input != NULL && layz_focused(ui->input) != 0u;
    keys->selected = ui->sel_anchor_el != 0u;
    keys->asked_n = ui->asked_n;
    KVG_MEMCPY(keys->asked, ui->asked, sizeof(layz_key) * ui->asked_n);
}

KUI_EXPORT kvg_bool kui_keys_take(const kui_keys * const keys, const kvg_u32 key, const kvg_u32 mods)
{
    if (keys == NULL) return kvg_false;
    const kvg_u32 all = KUI_MOD_SHIFT | KUI_MOD_CONTROL | KUI_MOD_ALT | KUI_MOD_SUPER;
    const kvg_bool command = (mods & (KUI_MOD_CONTROL | KUI_MOD_SUPER)) != 0u;
    const kvg_bool moves = key == KUI_KEY_LEFT || key == KUI_KEY_RIGHT || key == KUI_KEY_UP || key == KUI_KEY_DOWN || key == KUI_KEY_HOME ||
        key == KUI_KEY_END || key == KUI_KEY_BACKSPACE || key == KUI_KEY_DELETE;
    // (a text field's: its typing and moves; with Cmd or Ctrl its edits
    // and moves by words and lines, not the rest: the engine's menus)
    if (keys->typing)
    {
        if (!command) return kvg_true;
        return moves || key == KUI_KEY_A || key == KUI_KEY_C || key == KUI_KEY_X || key == KUI_KEY_V || key == KUI_KEY_Z || key == KUI_KEY_Y;
    }
    if (keys->selected && command && (key == KUI_KEY_C || key == KUI_KEY_A)) return kvg_true;
    // (focus moved, a focused element pressed)
    if (!command && key == KUI_KEY_TAB) return kvg_true;
    if (keys->focused && !command && (key == KUI_KEY_ENTER || key == KUI_KEY_SPACE || moves)) return kvg_true;
    for (kvg_u32 k = 0; k < keys->asked_n; k++)
        if (keys->asked[k].key == key && keys->asked[k].mods == (mods & all)) return kvg_true;
    return kvg_false;
}

KUI_EXPORT kui_cursor kui_get_cursor(const kui * const ui)
{
    if (ui == NULL) return kui_cursor_default;
    if (ui->selecting) return kui_cursor_text;
    if (!ui->pointer_known) return kui_cursor_default;
    layz_node * const n = layz_hit(&ui->root->node, ui->pointer);
    if (n == NULL || n->vtable == &kui__bar_kind) return kui_cursor_default;
    const kui__element * const e = kui__element_of(n);
    if (e->style.cursor != 0u) return e->style.cursor - 1u;
    if (kui__editable(ui, e)) return (e->state & KUI__DISABLED) != 0u ? kui_cursor_default : kui_cursor_text;
    if (n->vtable != &kui__text_kind || !kui__selectable(ui, e)) return kui_cursor_default;
    for (const kui__element * a = e; a != NULL; a = a->parent) if (a->painter != NULL || a->paint_name != 0u) return kui_cursor_default;
    return kui_cursor_text;
}

KUI_EXPORT double kui_get_clock(const kui * const ui)
{
    return ui != NULL ? ui->clock : 0.0;
}

KUI_EXPORT kvg_u32 kui_animating(const kui * const ui)
{
    return ui != NULL ? ui->animating : 0u;
}

KUI_EXPORT animz_api * kui_animz(kui * const ui)
{
    return ui != NULL ? ui->animz : NULL;
}

static kvg_color kui__faded(kvg_color c, const float opacity)
{
    c.c[3] *= opacity;
    return c;
}

// a sharp edge: a blur this narrow is an antialiased rounded rect (half a
// unit; snapping, half a device pixel)
#define KUI__EDGE 0.5f
static float kui__snap_scale(const kui * ui);
static float kui__edge(const kui * const ui)
{
    const float s = kui__snap_scale(ui);
    return s > 1.0f ? KUI__EDGE / s : KUI__EDGE;
}

static kvg_bounds kui__kvg_bounds(const layz_bounds b, const float inset)
{
    return (kvg_bounds){ { b.min.x + inset, b.min.y + inset }, { b.max.x - inset, b.max.y - inset } };
}

// a rounded rect as a path's subpath (its corners' radii top left, top
// right, bottom right, bottom left, made to fit as CSS's), clockwise or
// (reverse: a hole under nonzero) not
static void kui__rounded_path(const layz_bounds b, const float * const radii, const kvg_bool reverse)
{
    const float x0 = b.min.x, y0 = b.min.y, x1 = b.max.x, y1 = b.max.y, w = x1 - x0, h = y1 - y0;
    float r[4], f = 1.0f;
    for (int i = 0; i < 4; i++) r[i] = radii[i] > 0.0f ? radii[i] : 0.0f;
    if (r[0] + r[1] > w) f = kui__minf(f, w / (r[0] + r[1]));
    if (r[3] + r[2] > w) f = kui__minf(f, w / (r[3] + r[2]));
    if (r[0] + r[3] > h) f = kui__minf(f, h / (r[0] + r[3]));
    if (r[1] + r[2] > h) f = kui__minf(f, h / (r[1] + r[2]));
    for (int i = 0; i < 4; i++) r[i] *= f;
    // (its corners' points, clockwise from the top edge's start: p0 to p1
    // the top edge, p1 to p2 the top right's arc, ...; p7 to p0 the top
    // left's)
    const float px[8] = { x0 + r[0], x1 - r[1], x1, x1, x1 - r[2], x0 + r[3], x0, x0 };
    const float py[8] = { y0, y0, y0 + r[1], y1 - r[2], y1, y1, y1 - r[3], y0 + r[0] };
    // (each arc's radius, the arc from p(2i+1) to p(2i+2))
    const float rr[4] = { r[1], r[2], r[3], r[0] };
    kvg_move_to(px[0], py[0]);
    if (!reverse)
        for (int i = 0; i < 4; i++)
        {
            const int n = (2 * i + 2) % 8;
            kvg_line_to(px[2 * i + 1], py[2 * i + 1]);
            kvg_arc_to(px[n], py[n], rr[i], rr[i], 0.0f, kvg_false, kvg_true);
        }
    else
        for (int i = 3; i >= 0; i--)
        {
            // (from p(2i+2) back along its arc to p(2i+1), then its edge back)
            const int n = (2 * i + 2) % 8;
            if (i < 3) kvg_line_to(px[n], py[n]);
            kvg_arc_to(px[2 * i + 1], py[2 * i + 1], rr[i], rr[i], 0.0f, kvg_false, kvg_false);
        }
    kvg_close();
}

// the rounded box drawn with the fill as it's set
static void kui__rounded_shape(const layz_bounds b, const float * const r, const float edge)
{
    // (square: an exact rect; a blur's edge, half covered, would let what's
    // behind show through its last pixels)
    if (!(r[0] > 0.0f) && !(r[1] > 0.0f) && !(r[2] > 0.0f) && !(r[3] > 0.0f))
    {
        kvg_draw_rect(b.min.x, b.min.y, b.max.x - b.min.x, b.max.y - b.min.y);
        return;
    }
    // (in perspective: a path, mapped per pixel; a blur's drawn by the
    // projection's affine part at its center, its corners off)
    kvg_projection p;
    if (kvg_get_projection(&p))
    {
        kvg_begin_path();
        kui__rounded_path(b, r, kvg_false);
        kvg_end_path();
        return;
    }
    kvg_draw_blur(&(kvg_blur){ .rect = kui__kvg_bounds(b, 0.0f), .radii = { r[0], r[1], r[2], r[3] }, .stddev = edge });
}

static void kui__fill_rounded(const layz_bounds b, const float * const r, const kvg_color c, const float edge)
{
    if (!(c.c[3] > 0.0f) || !(b.max.x > b.min.x) || !(b.max.y > b.min.y)) return;
    kvg_set_fill_color(c);
    kui__rounded_shape(b, r, edge);
}

/************** GRADIENT BACKGROUNDS ****************/

// background-image's gradients: linear-gradient(), radial-gradient(), their
// repeating- forms (CSS's), and freeform-gradient() (koivg's freeform
// paint), drawn over the background's color in the rounded box (the box's
// size; background-size and -repeat are a sprite's)
#define KUI__GRADIENT_STOPS 32u
#define KUI__FREEFORM_POINTS 64u
#define KUI__FREEFORM_PATHS 16u
#define KUI__FREEFORM_STOPS 16u


// the next piece of a list, split at sep at its top level (not in parens
// or quotes), trimmed; false past the end (or at a closing paren)
static kvg_bool kui__gradient_next(const char ** const s, const char * const end, const char sep, const char ** const out, kvg_size * const out_n)
{
    const char * p = *s;
    while (p < end && (kui__space(*p) || (sep != ' ' && *p == sep))) p++;
    if (p >= end || *p == ')') return kvg_false;
    const char * const start = p;
    int depth = 0;
    char quote = 0;
    for (; p < end; p++)
    {
        if (quote != 0) { if (*p == quote) quote = 0; continue; }
        if (*p == '"' || *p == '\'') quote = *p;
        else if (*p == '(') depth++;
        else if (*p == ')') { if (depth == 0) break; depth--; }
        else if (depth == 0 && (sep == ' ' ? kui__space(*p) : *p == sep)) break;
    }
    kvg_size n = (kvg_size)(p - start);
    while (n > 0u && kui__space(start[n - 1u])) n--;
    *out = start;
    *out_n = n;
    *s = p;
    return n > 0u;
}

// a gradient's color: a color's text, or var(--name)'s (its value's text)
static kvg_bool kui__gradient_color(kui * const ui, const char * s, kvg_size n, kvg_color * const out)
{
    if (n > 7u && kui__strncmp(s, "var(--", 6) == 0 && s[n - 1u] == ')')
    {
        const kvg_u32 a = kui__atom_n(ui, s + 6, n - 7u, kvg_true);
        kvg_u32 i = 0;
        while (i < ui->vars_n && ui->var_names[i] != a) i++;
        if (i == ui->vars_n || ui->var_values[i] == NULL) return kvg_false;
        s = ui->var_values[i];
        n = KVG_STRLEN(s);
        while (n > 0u && kui__space(*s)) s++, n--;
        while (n > 0u && kui__space(s[n - 1u])) n--;
    }
    return kui__color(ui, s, n, out);
}

// a length: px (or a bare 0), or % of ref; percent: whether it was one
static kvg_bool kui__gradient_length(const char * const s, const kvg_size n, const float ref, float * const out, kvg_bool * const percent)
{
    const char * after;
    const float v = kui__number(s, s + n, &after);
    if (after == NULL) return kvg_false;
    const kvg_size rest = (kvg_size)(s + n - after);
    if (percent != NULL) *percent = rest == 1u && *after == '%';
    if (rest == 1u && *after == '%') *out = v * 0.01f * ref;
    else if (kui__word_is(after, rest, "px") || (rest == 0u && v == 0.0f)) *out = v;
    else return kvg_false;
    return kvg_true;
}

// in <space>: its interpolation (CSS's default sRGB; kui's colors already
// sRGB's numbers, linear on them is)
static kvg_interpolation kui__gradient_space(const kui * const ui, const char * const s, const kvg_size n)
{
    const kvg_bool srgb_numbers = ui->options.colors == kui_colors_srgb;
    if (kui__word_is(s, n, "oklab")) return kvg_interpolation_oklab;
    if (kui__word_is(s, n, "oklch")) return kvg_interpolation_oklch;
    if (kui__word_is(s, n, "srgb-linear")) return kvg_interpolation_linear;
    return srgb_numbers ? kvg_interpolation_linear : kvg_interpolation_srgb;
}

typedef struct kui__gradient_stop
{
    kvg_color color;
    float at;
    kvg_bool set;
} kui__gradient_stop;

// color stops (<color> [<at> [<at>]], at px along length or %), CSS's
// missing positions filled: the first 0, the last 1, between them evenly,
// none before an earlier one
static kvg_u32 kui__gradient_stops(kui * const ui, const char * s, const char * const end, const float length, const float o, kui__gradient_stop * const out)
{
    kvg_u32 n = 0;
    const char * a;
    kvg_size an;
    while (n < KUI__GRADIENT_STOPS && kui__gradient_next(&s, end, ',', &a, &an))
    {
        const char * w = a, * word;
        kvg_size wn;
        if (!kui__gradient_next(&w, a + an, ' ', &word, &wn)) continue;
        kvg_color c;
        // (a lone position, a color hint: passed over)
        if (!kui__gradient_color(ui, word, wn, &c)) continue;
        c.c[3] *= o;
        out[n] = (kui__gradient_stop){ c, 0.0f, kvg_false };
        for (int k = 0; k < 2 && kui__gradient_next(&w, a + an, ' ', &word, &wn); k++)
        {
            float at;
            if (!kui__gradient_length(word, wn, length, &at, NULL)) break;
            if (k == 1 && n + 1u < KUI__GRADIENT_STOPS) out[n + 1u] = out[n], n++;
            out[n].at = length > 0.0f ? at / length : 0.0f;
            out[n].set = kvg_true;
        }
        n++;
    }
    if (n == 0u) return 0u;
    if (!out[0].set) out[0].at = 0.0f, out[0].set = kvg_true;
    if (!out[n - 1u].set) out[n - 1u].at = 1.0f, out[n - 1u].set = kvg_true;
    float most = out[0].at;
    for (kvg_u32 i = 1; i < n; i++)
    {
        if (out[i].set) out[i].at = kui__maxf(out[i].at, most), most = out[i].at;
    }
    for (kvg_u32 i = 1; i < n; i++)
    {
        if (out[i].set) continue;
        kvg_u32 j = i;
        while (!out[j].set) j++;
        const float a0 = out[i - 1u].at, a1 = out[j].at;
        for (kvg_u32 k = i; k < j; k++) out[k].at = a0 + (a1 - a0) * (float)(k - i + 1u) / (float)(j - i + 1u), out[k].set = kvg_true;
        i = j;
    }
    return n;
}

// a stop's color at t (before the first its, past the last its; between
// two, mixed straight)
static kvg_color kui__gradient_color_at(const kui__gradient_stop * const in, const kvg_u32 n, const float * const t, const float x)
{
    if (x <= t[0]) return in[0].color;
    for (kvg_u32 i = 1; i < n; i++)
    {
        if (x > t[i]) continue;
        const float f = t[i] > t[i - 1u] ? (x - t[i - 1u]) / (t[i] - t[i - 1u]) : 1.0f;
        kvg_color c;
        for (int k = 0; k < 4; k++) c.c[k] = in[i - 1u].color.c[k] + (in[i].color.c[k] - in[i - 1u].color.c[k]) * f;
        return c;
    }
    return in[n - 1u].color;
}

// stops as koivg's, 0 to 1 (those past either end cut there), repeating's
// remapped to their first to last (its period: from and to, the fractions
// of the line they're at; a radial's not before its center); out has
// room for four more than n
static kvg_u32 kui__gradient_kvg_stops(const kui__gradient_stop * const in, const kvg_u32 n, const kvg_bool repeating, const kvg_bool radial,
    kvg_color_stop * const out, float * const from, float * const to)
{
    *from = 0.0f;
    *to = 1.0f;
    if (repeating && in[n - 1u].at > in[0].at) *from = in[0].at, *to = in[n - 1u].at;
    const float span = *to - *from;
    float t[KUI__GRADIENT_STOPS];
    for (kvg_u32 i = 0; i < n; i++) t[i] = span > 0.0f ? (in[i].at - *from) / span : 0.0f;
    // (a repeating one's stops all at one place: its last color)
    if (repeating && !(span > 0.0f))
    {
        out[0] = (kvg_color_stop){ 0.0f, in[n - 1u].color };
        out[1] = (kvg_color_stop){ 1.0f, in[n - 1u].color };
        return 2u;
    }
    // (those at an end kept: a hard edge there, the last's color padding)
    kvg_u32 m = 0;
    kvg_bool first = kvg_true;
    for (kvg_u32 i = 0; i < n; i++)
    {
        if (!(t[i] >= 0.0f && t[i] <= 1.0f)) continue;
        if (first && t[i] > 0.0f) out[m++] = (kvg_color_stop){ 0.0f, kui__gradient_color_at(in, n, t, 0.0f) };
        first = kvg_false;
        out[m++] = (kvg_color_stop){ t[i], in[i].color };
    }
    if (m == 0u) out[m++] = (kvg_color_stop){ 0.0f, kui__gradient_color_at(in, n, t, 0.0f) };
    if (out[m - 1u].offset < 1.0f || m == 1u) out[m++] = (kvg_color_stop){ 1.0f, kui__gradient_color_at(in, n, t, 1.0f) };
    // (a hard edge at an end, not repeating: the line a little longer there,
    // what's past it the pair's second color, koivg's ramp ending on it)
    const kvg_bool lead = !repeating && !radial && out[1].offset == 0.0f, tail = !repeating && out[m - 2u].offset == 1.0f;
    if (lead || tail)
    {
        const float d = 1.0f / 1024.0f, lo = lead ? -d : 0.0f, hi = tail ? 1.0f + d : 1.0f;
        for (kvg_u32 i = 0; i < m; i++) out[i].offset = (out[i].offset - lo) / (hi - lo);
        if (lead)
        {
            for (kvg_u32 i = m; i > 0u; i--) out[i] = out[i - 1u];
            out[0].offset = 0.0f;
            m++;
        }
        if (tail) out[m] = (kvg_color_stop){ 1.0f, out[m - 1u].color }, m++;
        const float span_all = *to - *from;
        *to = *from + hi * span_all;
        *from = *from + lo * span_all;
    }
    return m;
}

// a position (at's: keywords or lengths, x then y; center unset)
static void kui__gradient_position(const char * s, const char * const end, const layz_bounds b, kvg_point * const at)
{
    const float w = b.max.x - b.min.x, h = b.max.y - b.min.y;
    kvg_bool x_set = kvg_false, y_set = kvg_false;
    at->x = b.min.x + 0.5f * w;
    at->y = b.min.y + 0.5f * h;
    const char * word;
    kvg_size wn;
    while (kui__gradient_next(&s, end, ' ', &word, &wn))
    {
        float v;
        if (kui__word_is(word, wn, "left")) at->x = b.min.x, x_set = kvg_true;
        else if (kui__word_is(word, wn, "right")) at->x = b.max.x, x_set = kvg_true;
        else if (kui__word_is(word, wn, "top")) at->y = b.min.y, y_set = kvg_true;
        else if (kui__word_is(word, wn, "bottom")) at->y = b.max.y, y_set = kvg_true;
        else if (kui__word_is(word, wn, "center")) { if (!x_set) x_set = kvg_true; else y_set = kvg_true; }
        else if (!x_set && kui__gradient_length(word, wn, w, &v, NULL)) at->x = b.min.x + v, x_set = kvg_true;
        else if (kui__gradient_length(word, wn, h, &v, NULL)) at->y = b.min.y + v, y_set = kvg_true;
    }
}

// the first argument: a stop's (a color first) or the gradient's own
static kvg_bool kui__gradient_is_stop(kui * const ui, const char * const a, const kvg_size an)
{
    const char * w = a, * word;
    kvg_size wn;
    kvg_color c;
    return kui__gradient_next(&w, a + an, ' ', &word, &wn) && kui__gradient_color(ui, word, wn, &c);
}

// linear-gradient([<angle> | to <side> [<side>]] [in <space>], stops):
// its line through the box's center, as long as the box is across it
static kvg_bool kui__linear_gradient(kui * const ui, const char * s, const char * const end, const layz_bounds b, const float o, const kvg_bool repeating)
{
    const float w = b.max.x - b.min.x, h = b.max.y - b.min.y;
    float dx = 0.0f, dy = 1.0f;
    kvg_interpolation space = kui__gradient_space(ui, NULL, 0u);
    const char * p = s, * a;
    kvg_size an;
    if (kui__gradient_next(&p, end, ',', &a, &an) && !kui__gradient_is_stop(ui, a, an))
    {
        s = p;
        const char * q = a, * word;
        kvg_size wn;
        float sx = 0.0f, sy = 0.0f;
        kvg_bool to = kvg_false;
        while (kui__gradient_next(&q, a + an, ' ', &word, &wn))
        {
            float angle;
            if (kui__word_is(word, wn, "to")) to = kvg_true;
            else if (kui__word_is(word, wn, "in") && kui__gradient_next(&q, a + an, ' ', &word, &wn)) space = kui__gradient_space(ui, word, wn);
            else if (to && kui__word_is(word, wn, "left")) sx = -1.0f;
            else if (to && kui__word_is(word, wn, "right")) sx = 1.0f;
            else if (to && kui__word_is(word, wn, "top")) sy = -1.0f;
            else if (to && kui__word_is(word, wn, "bottom")) sy = 1.0f;
            else if (kui__angle(word, wn, &angle)) dx = sinf(angle), dy = -cosf(angle);
        }
        if (sx != 0.0f && sy != 0.0f)
        {
            // (a corner: perpendicular to the diagonal between the others)
            const float len = sqrtf(w * w + h * h);
            if (len > 0.0f) dx = sx * h / len, dy = sy * w / len;
        }
        else if (sx != 0.0f || sy != 0.0f) dx = sx, dy = sy;
    }
    const float length = fabsf(w * dx) + fabsf(h * dy);
    kui__gradient_stop raw[KUI__GRADIENT_STOPS];
    const kvg_u32 n = kui__gradient_stops(ui, s, end, length, o, raw);
    if (n == 0u) return kvg_false;
    kvg_color_stop stops[KUI__GRADIENT_STOPS + 4u];
    float from, to;
    const kvg_u32 stops_n = kui__gradient_kvg_stops(raw, n, repeating, kvg_false, stops, &from, &to);
    const float cx = b.min.x + 0.5f * w, cy = b.min.y + 0.5f * h;
    const kvg_point p0 = { cx - dx * length * (0.5f - from), cy - dy * length * (0.5f - from) };
    const kvg_point p1 = { cx - dx * length * (0.5f - to), cy - dy * length * (0.5f - to) };
    return kvg_set_fill_linear_gradient(&(kvg_linear_gradient){
        .extend = repeating ? kvg_extend_repeat : kvg_extend_pad,
        .stops = { .len = stops_n, .stops = stops, .interpolation = space },
        .line = { p0, p1 },
    }) == kvg_ok;
}

// radial-gradient([circle | ellipse] [<size>] [at <position>] [in
// <space>], stops): size a keyword (closest-side, closest-corner,
// farthest-side, farthest-corner: the default) or lengths (a circle's
// one, an ellipse's two); an ellipse a unit circle scaled
static kvg_bool kui__radial_gradient(kui * const ui, const char * s, const char * const end, const layz_bounds b, const float o, const kvg_bool repeating)
{
    const float w = b.max.x - b.min.x, h = b.max.y - b.min.y;
    kvg_interpolation space = kui__gradient_space(ui, NULL, 0u);
    kvg_point c = { b.min.x + 0.5f * w, b.min.y + 0.5f * h };
    kvg_bool circle = kvg_false, sized = kvg_false;
    int size = 3;
    float lengths[2];
    int lengths_n = 0;
    const char * p = s, * a;
    kvg_size an;
    if (kui__gradient_next(&p, end, ',', &a, &an) && !kui__gradient_is_stop(ui, a, an))
    {
        s = p;
        const char * q = a, * word;
        kvg_size wn;
        while (kui__gradient_next(&q, a + an, ' ', &word, &wn))
        {
            static const char * const sizes[] = { "closest-side", "closest-corner", "farthest-side", "farthest-corner" };
            float v;
            if (kui__word_is(word, wn, "circle")) circle = kvg_true;
            else if (kui__word_is(word, wn, "ellipse")) circle = kvg_false;
            else if (kui__word_is(word, wn, "in") && kui__gradient_next(&q, a + an, ' ', &word, &wn)) space = kui__gradient_space(ui, word, wn);
            else if (kui__word_is(word, wn, "at"))
            {
                // (its position: the words up to in, or the end)
                const char * const from = q;
                const char * stop = q;
                const char * t;
                kvg_size tn;
                while (kui__gradient_next(&stop, a + an, ' ', &t, &tn) && !kui__word_is(t, tn, "in")) q = stop;
                kui__gradient_position(from, q, b, &c);
            }
            else if (lengths_n < 2 && kui__gradient_length(word, wn, lengths_n == 0 ? w : h, &v, NULL)) lengths[lengths_n++] = v, sized = kvg_true;
            else for (int k = 0; k < 4; k++) if (kui__word_is(word, wn, sizes[k])) size = k;
        }
        if (lengths_n == 1) circle = kvg_true;
    }
    // (the distances to the sides, nearest and farthest)
    const float near_x = kui__minf(fabsf(c.x - b.min.x), fabsf(b.max.x - c.x)), far_x = kui__maxf(fabsf(c.x - b.min.x), fabsf(b.max.x - c.x));
    const float near_y = kui__minf(fabsf(c.y - b.min.y), fabsf(b.max.y - c.y)), far_y = kui__maxf(fabsf(c.y - b.min.y), fabsf(b.max.y - c.y));
    float rx, ry;
    if (sized) rx = lengths[0], ry = lengths_n > 1 ? lengths[1] : lengths[0];
    else if (circle)
    {
        rx = size == 0 ? kui__minf(near_x, near_y) : size == 1 ? sqrtf(near_x * near_x + near_y * near_y) :
            size == 2 ? kui__maxf(far_x, far_y) : sqrtf(far_x * far_x + far_y * far_y);
        ry = rx;
    }
    else
    {
        // (a corner's: the side's ellipse, its aspect kept, through it)
        rx = size < 2 ? near_x : far_x;
        ry = size < 2 ? near_y : far_y;
        if (size == 1 || size == 3) rx *= 1.41421356f, ry *= 1.41421356f;
    }
    if (!(rx > 0.0f) || !(ry > 0.0f)) return kvg_false;
    kui__gradient_stop raw[KUI__GRADIENT_STOPS];
    const kvg_u32 n = kui__gradient_stops(ui, s, end, rx, o, raw);
    if (n == 0u) return kvg_false;
    kvg_color_stop stops[KUI__GRADIENT_STOPS + 4u];
    float from, to;
    const kvg_u32 stops_n = kui__gradient_kvg_stops(raw, n, repeating, kvg_true, stops, &from, &to);
    const kvg_transform t = { { rx, 0.0f, 0.0f, ry, c.x, c.y } };
    return kvg_set_fill_radial_gradient(&(kvg_radial_gradient){
        .transform = &t,
        .extend = repeating ? kvg_extend_repeat : kvg_extend_pad,
        .stops = { .len = stops_n, .stops = stops, .interpolation = space },
        .start_center = { 0.0f, 0.0f }, .start_radius = from,
        .end_center = { 0.0f, 0.0f }, .end_radius = to,
    }) == kvg_ok;
}

// a path(...) argument: its data (quoted; numbers the box's percents, x of
// its width, y of its height) as a guide, then color stops (<color> [<at>])
// and spreads (spread <length> [<at>]), at a % of its length or px along
// it (any px: all need one); missing ats spread from 0 to 100%
static kvg_bool kui__freeform_path(kui * const ui, const char * s, const char * const end, const layz_bounds b, const float o,
    kvg_freeform_path * const path, kvg_freeform_stop * const colors, kvg_freeform_spread * const spreads)
{
    const float w = b.max.x - b.min.x, h = b.max.y - b.min.y, side = kui__minf(w, h);
    const char * a;
    kvg_size an;
    if (!kui__gradient_next(&s, end, ',', &a, &an) || an < 2u || (a[0] != '"' && a[0] != '\'') || a[an - 1u] != a[0]) return kvg_false;
    const char * const data = a + 1;
    const kvg_size data_n = an - 2u;
    kvg_u32 colors_n = 0, spreads_n = 0;
    kvg_bool distance = kvg_false, missing = kvg_false;
    while (kui__gradient_next(&s, end, ',', &a, &an))
    {
        const char * q = a, * word;
        kvg_size wn;
        if (!kui__gradient_next(&q, a + an, ' ', &word, &wn)) continue;
        float at = -1.0f, v;
        kvg_bool percent;
        if (kui__word_is(word, wn, "spread"))
        {
            if (spreads_n == KUI__FREEFORM_STOPS || !kui__gradient_next(&q, a + an, ' ', &word, &wn) || !kui__gradient_length(word, wn, side, &v, NULL)) continue;
            if (kui__gradient_next(&q, a + an, ' ', &word, &wn) && kui__gradient_length(word, wn, 1.0f, &at, &percent)) distance |= !percent;
            else at = -1.0f, missing = kvg_true;
            spreads[spreads_n++] = (kvg_freeform_spread){ at, v };
            continue;
        }
        kvg_color c;
        if (colors_n == KUI__FREEFORM_STOPS || !kui__gradient_color(ui, word, wn, &c)) continue;
        c.c[3] *= o;
        if (kui__gradient_next(&q, a + an, ' ', &word, &wn) && kui__gradient_length(word, wn, 1.0f, &at, &percent)) distance |= !percent;
        else at = -1.0f, missing = kvg_true;
        colors[colors_n++] = (kvg_freeform_stop){ at, c };
    }
    if (colors_n == 0u || (distance && missing)) return kvg_false;
    // (missing ones evenly, first to last, as CSS's)
    for (kvg_u32 i = 0; i < colors_n; i++) if (colors[i].at < 0.0f) colors[i].at = colors_n > 1u ? (float)i / (float)(colors_n - 1u) : 0.0f;
    for (kvg_u32 i = 0; i < spreads_n; i++) if (spreads[i].at < 0.0f) spreads[i].at = spreads_n > 1u ? (float)i / (float)(spreads_n - 1u) : 0.0f;
    const kvg_transform t = { { w * 0.01f, 0.0f, 0.0f, h * 0.01f, b.min.x, b.min.y } };
    if (kvg_begin_guide_path() != kvg_ok) return kvg_false;
    // (malformed data: what's before it, as SVG draws it)
    kvg_svg_path(data, data_n, &t);
    kvg_guide guide;
    if (kvg_end_guide_path(&guide) != kvg_ok || guide.index == 0xffffffffu) return kvg_false;
    *path = (kvg_freeform_path){
        .guide = guide, .along = distance ? kvg_stroke_along_distance : kvg_stroke_along_fraction,
        .colors = colors, .colors_n = colors_n, .spreads = spreads, .spreads_n = spreads_n,
    };
    return kvg_true;
}

// freeform-gradient([smooth | shepard [<power>]] [in <space>], points and
// paths): a point <color> <x> <y> [<spread>] (x and y lengths in the box,
// spread px or a % of its shorter side), a path path("<data>", stops)
static kvg_bool kui__freeform_gradient(kui * const ui, const char * s, const char * const end, const layz_bounds b, const float o)
{
    const float w = b.max.x - b.min.x, h = b.max.y - b.min.y, side = kui__minf(w, h);
    kvg_freeform_mode mode = kvg_freeform_smooth;
    float power = 0.0f;
    kvg_interpolation space = kui__gradient_space(ui, NULL, 0u);
    kvg_freeform_point points[KUI__FREEFORM_POINTS];
    kvg_freeform_path paths[KUI__FREEFORM_PATHS];
    kvg_freeform_stop colors[KUI__FREEFORM_PATHS][KUI__FREEFORM_STOPS];
    kvg_freeform_spread spreads[KUI__FREEFORM_PATHS][KUI__FREEFORM_STOPS];
    kvg_u32 points_n = 0, paths_n = 0;
    const char * a;
    kvg_size an;
    for (kvg_bool first = kvg_true; kui__gradient_next(&s, end, ',', &a, &an); first = kvg_false)
    {
        if (an > 5u && kui__strncmp(a, "path(", 5) == 0)
        {
            if (paths_n < KUI__FREEFORM_PATHS && kui__freeform_path(ui, a + 5, a + an, b, o, &paths[paths_n], colors[paths_n], spreads[paths_n])) paths_n++;
            continue;
        }
        const char * q = a, * word;
        kvg_size wn;
        if (!kui__gradient_next(&q, a + an, ' ', &word, &wn)) continue;
        kvg_color c;
        if (kui__gradient_color(ui, word, wn, &c))
        {
            float x, y, spread = 0.0f;
            if (points_n == KUI__FREEFORM_POINTS) continue;
            if (!kui__gradient_next(&q, a + an, ' ', &word, &wn) || !kui__gradient_length(word, wn, w, &x, NULL)) continue;
            if (!kui__gradient_next(&q, a + an, ' ', &word, &wn) || !kui__gradient_length(word, wn, h, &y, NULL)) continue;
            if (kui__gradient_next(&q, a + an, ' ', &word, &wn)) kui__gradient_length(word, wn, side, &spread, NULL);
            c.c[3] *= o;
            points[points_n++] = (kvg_freeform_point){ { b.min.x + x, b.min.y + y }, c, spread };
            continue;
        }
        if (!first) continue;
        // (its own: the mode, Shepard's power, the space)
        do
        {
            const char * after;
            if (kui__word_is(word, wn, "smooth")) mode = kvg_freeform_smooth;
            else if (kui__word_is(word, wn, "shepard")) mode = kvg_freeform_shepard;
            else if (kui__word_is(word, wn, "in") && kui__gradient_next(&q, a + an, ' ', &word, &wn)) space = kui__gradient_space(ui, word, wn);
            else
            {
                const float v = kui__number(word, word + wn, &after);
                if (after == word + wn && v > 0.0f) power = v;
            }
        } while (kui__gradient_next(&q, a + an, ' ', &word, &wn));
    }
    if (points_n + paths_n == 0u) return kvg_false;
    return kvg_set_fill_freeform_gradient(&(kvg_freeform_gradient){
        .mode = mode, .interpolation = space, .power = power,
        .points = points, .points_n = points_n, .paths = paths, .paths_n = paths_n,
    }) == kvg_ok;
}

// its background-image's gradient as the fill, over its rounded box (false:
// it isn't one, or it's one that can't be drawn)
static kvg_bool kui__draw_gradient(kui * const ui, const char * const css, const layz_bounds b, const float * const r, const float o)
{
    if (css == NULL || !(b.max.x > b.min.x) || !(b.max.y > b.min.y) || !(o > 0.0f)) return kvg_false;
    const char * const end = css + KVG_STRLEN(css);
    kvg_bool repeating;
    const char * args;
    const kui__gradient_kind kind = kui__gradient_of(css, end, &repeating, &args);
    kvg_bool set = kvg_false;
    if (kind == kui__gradient_linear) set = kui__linear_gradient(ui, args, end, b, o, repeating);
    else if (kind == kui__gradient_radial) set = kui__radial_gradient(ui, args, end, b, o, repeating);
    else if (kind == kui__gradient_freeform) set = kui__freeform_gradient(ui, args, end, b, o);
    if (set) kui__rounded_shape(b, r, kui__edge(ui));
    return set;
}

// a shaped text that can be drawn (not in error: one whose flow failed
// would put koivg's api in error)
static kvg_bool kui__drawable(const scripz_text * const text)
{
    float w, h;
    return text != NULL && scripz_text_measure(text, &w, &h) == scripz_ok;
}

// a text's part of the selection: a rect on each of its lines (a line
// selected past its end: its newline shown)
static void kui__draw_selection(kui * const ui, kui__element * const e, const layz_bounds b, const float o)
{
    const kui__caret * const cs = kui__carets(ui, e);
    if (cs == NULL || e->sel_hi >= e->carets_n) return;
    const float tx = b.min.x + e->node.padding.left, ty = b.min.y + e->node.padding.top;
    const kvg_u32 lo = e->sel_lo, hi = e->sel_hi;
    kvg_set_fill_color(kui__faded(e->shown.selection_color, o));
    for (kvg_u32 l = cs[lo].line; l <= cs[hi].line; l++)
    {
        const kui__line * const line = &e->lines[l];
        const float x0 = l == cs[lo].line ? cs[lo].x : line->start;
        const float x1 = l == cs[hi].line ? cs[hi].x : line->end + 0.3f * e->style.font_size;
        if (x1 > x0) kvg_draw_rect(tx + x0, ty + line->top, x1 - x0, line->height);
    }
}

// an input's: its selection (a rect on each of its lines), its text (or
// placeholder) scrolled, its caret
static void kui__draw_input(kui * const ui, kui__element * const e, const layz_bounds b, const float o)
{
    const layz_node * const n = &e->node;
    const kui__style * const s = &e->shown;
    const float x = b.min.x + n->padding.left, y = b.min.y + n->padding.top;
    const float w = b.max.x - b.min.x - n->padding.left - n->padding.right, h = b.max.y - b.min.y - n->padding.top - n->padding.bottom;
    if (!(w > 0.0f) || !(h > 0.0f)) return;
    float tx, ty;
    kui__input_origin(ui, e, b, &tx, &ty);
    const kvg_bool focused = (e->state & KUI__FOCUS) != 0u;
    kvg_clip_rect(x, y, w, h);
    const kui__caret * const cs = kui__carets(ui, e);
    if (cs != NULL && focused && e->caret != e->anchor)
    {
        const kvg_u32 lo = e->caret < e->anchor ? e->caret : e->anchor, hi = e->caret < e->anchor ? e->anchor : e->caret;
        if (hi < e->carets_n)
        {
            kvg_set_fill_color(kui__faded(s->selection_color, o));
            for (kvg_u32 l = cs[lo].line; l <= cs[hi].line; l++)
            {
                const kui__line * const line = &e->lines[l];
                // (a line selected past its end: its newline shown)
                const float x0 = l == cs[lo].line ? cs[lo].x : 0.0f;
                const float x1 = l == cs[hi].line ? cs[hi].x : line->end + 0.3f * e->style.font_size;
                if (x1 > x0) kvg_draw_rect(tx + x0, ty + line->top, x1 - x0, line->height);
            }
        }
    }
    if (e->text != NULL && e->text[0] != '\0' && e->paras_n > 0u)
    {
        // (its paragraphs in view)
        kvg_set_fill_color(kui__faded(s->color, o));
        float top = ty;
        for (kvg_u32 i = 0; i < e->paras_n && top < y + h; i++)
        {
            const kui__para * const p = &e->paras[i];
            if (top + p->height > y && kui__drawable(p->shaped)) kvg_draw_text(p->shaped, tx, top, kvg_anchor_top_left, scripz_align_start);
            top += p->height;
        }
    }
    else if (e->placeholder != NULL && kui__drawable(e->placeholder_shaped))
    {
        kvg_set_fill_color(kui__faded(s->placeholder_color, o));
        kvg_draw_text(e->placeholder_shaped, x, ty + e->scroll_y * (kui__multiline(ui, e) ? 1.0f : 0.0f), kvg_anchor_top_left, scripz_align_start);
    }
    // (the caret: on for half of each second, from the last edit or move)
    if (cs != NULL && focused && e->caret < e->carets_n && e->blink - (float)(int)e->blink < 0.5f)
    {
        const kui__line * const line = &e->lines[cs[e->caret].line];
        kvg_set_fill_color(kui__faded(s->caret_color, o));
        kvg_draw_rect(tx + cs[e->caret].x - 0.75f, ty + line->top, 1.5f, line->height);
    }
    kvg_pop_clip();
}

// an angle (deg, rad, grad, turn; 0 bare) in radians
static kvg_bool kui__angle(const char * const s, const kvg_size n, float * const out)
{
    const char * after;
    const float x = kui__number(s, s + n, &after);
    if (after == NULL) return kvg_false;
    const kvg_size rest = (kvg_size)(s + n - after);
    const float pi = 3.14159265f;
    if (kui__word_is(after, rest, "deg") || (rest == 0u && x == 0.0f)) *out = x * pi / 180.0f;
    else if (kui__word_is(after, rest, "rad")) *out = x;
    else if (kui__word_is(after, rest, "grad")) *out = x * pi / 200.0f;
    else if (kui__word_is(after, rest, "turn")) *out = x * 2.0f * pi;
    else return kvg_false;
    return kvg_true;
}

// what kui__filters' filters point to: kernels and matrices, lights
typedef struct kui__filter_data
{
    float numbers[KVG_MAX_FILTERS][KVG_MAX_KERNEL * KVG_MAX_KERNEL];
    kvg_convolution convolutions[KVG_MAX_FILTERS];
    kvg_lighting lights[KVG_MAX_FILTERS];
} kui__filter_data;

#define KUI__MAX_FILTER_ARGS 32u

// A filter list, in order (at most KVG_MAX_FILTERS; functions it can't
// read left out, and those that change nothing): CSS's blur(<px>),
// brightness, contrast, grayscale, invert, opacity, saturate, sepia (<n> or
// <percent>), hue-rotate(<angle>), drop-shadow(<x> <y> [<blur>] [<color>]);
// and kui's, koivg's (SVG's primitives): dilate(<px>), erode(<px>),
// color-matrix(<20 numbers>), luminance-to-alpha(), convolve(<1, 9 or 25
// numbers: a square kernel> [divisor <n>] [bias <n>] [preserve-alpha]),
// diffuse-lighting and
// specular-lighting(<light> [<color>] [scale <n>] [constant <n>]
// [shininess <n>]), the light: distant <azimuth> <elevation> (angles),
// point <x> <y> <z>, or spot <x> <y> <z> <to-x> <to-y> <to-z> [focus <n>]
// [cone <angle>]; x and y from box's top left (px, or percents of it), z
// above it (px). data holds what they point to.
static kvg_size kui__filters(kui * const ui, const char * const text, const kvg_color color, const layz_bounds box,
    kvg_filter * const out, kui__filter_data * const data)
{
    static const struct { const char * name; kvg_filter_kind kind; float amount; } fns[] = {
        { "blur", kvg_filter_blur, 0 }, { "brightness", kvg_filter_brightness, 1 }, { "contrast", kvg_filter_contrast, 1 },
        { "grayscale", kvg_filter_grayscale, 1 }, { "invert", kvg_filter_invert, 1 }, { "opacity", kvg_filter_opacity, 1 },
        { "saturate", kvg_filter_saturate, 1 }, { "sepia", kvg_filter_sepia, 1 }, { "hue-rotate", kvg_filter_hue_rotate, 0 },
        { "drop-shadow", kvg_filter_drop_shadow, 0 }, { "dilate", kvg_filter_dilate, 0 }, { "erode", kvg_filter_erode, 0 },
        { "color-matrix", kvg_filter_color_matrix, 0 }, { "luminance-to-alpha", kvg_filter_luminance_to_alpha, 0 },
        { "convolve", kvg_filter_convolve, 0 }, { "diffuse-lighting", kvg_filter_diffuse_lighting, 0 },
        { "specular-lighting", kvg_filter_specular_lighting, 0 },
    };
    if (text == NULL) return 0;
    kvg_size n = 0;
    const char * p = text, * const end = text + KVG_STRLEN(text), * t;
    kvg_size tn;
    while (n < KVG_MAX_FILTERS && kui__token(&p, end, &t, &tn))
    {
        const char * open = t;
        while (open < t + tn && *open != '(') open++;
        if (open == t + tn || t[tn - 1u] != ')') continue;
        kvg_size f = 0;
        while (f < sizeof(fns) / sizeof(fns[0]) && !kui__word_is(t, (kvg_size)(open - t), fns[f].name)) f++;
        if (f == sizeof(fns) / sizeof(fns[0])) continue;
        // its arguments: tokens, and their values (if they're values)
        const char * arg[KUI__MAX_FILTER_ARGS];
        kvg_size arg_n[KUI__MAX_FILTER_ARGS];
        kui_value v[KUI__MAX_FILTER_ARGS];
        kvg_u32 args = 0;
        kvg_bool ok = kvg_true;
        for (const char * q = open + 1; kui__token(&q, t + tn - 1u, &arg[args], &arg_n[args]);)
        {
            if (args == KUI__MAX_FILTER_ARGS) { ok = kvg_false; break; }
            if (!kui__value(ui, arg[args], arg_n[args], &v[args])) v[args] = (kui_value){0};
            args++;
        }
        #define KUI__NUMBER(i) (v[i].unit == kui_unit_number || v[i].unit == kui_unit_px)
        kvg_filter filter = { .kind = fns[f].kind, .amount = fns[f].amount };
        const kvg_filter_kind k = filter.kind;
        kvg_bool none = kvg_false;
        if (k == kvg_filter_drop_shadow)
        {
            // (CSS's blur radius is twice the stddev)
            float lengths[3] = { 0, 0, 0 };
            kvg_u32 lengths_n = 0;
            filter.color = color;
            for (kvg_u32 i = 0; i < args && ok; i++)
            {
                if (v[i].unit == kui_unit_color) filter.color = v[i].color;
                else if (KUI__NUMBER(i) && lengths_n < 3u) lengths[lengths_n++] = v[i].number;
                else ok = kvg_false;
            }
            ok = ok && lengths_n >= 2u;
            filter.offset = (kvg_point){ lengths[0], lengths[1] };
            filter.amount = lengths[2] * 0.5f;
        }
        else if (k == kvg_filter_hue_rotate)
        {
            ok = args <= 1u && (args == 0u || kui__angle(arg[0], arg_n[0], &filter.amount));
            none = filter.amount == 0.0f;
        }
        else if (k == kvg_filter_color_matrix)
        {
            ok = args == 20u;
            for (kvg_u32 i = 0; i < args && ok; i++) ok = v[i].unit == kui_unit_number, data->numbers[n][i] = v[i].number;
            filter.matrix = data->numbers[n];
        }
        else if (k == kvg_filter_luminance_to_alpha) ok = args == 0u;
        else if (k == kvg_filter_convolve)
        {
            kvg_convolution * const c = &data->convolutions[n];
            *c = (kvg_convolution){ .kernel = data->numbers[n] };
            kvg_u32 taps = 0;
            for (kvg_u32 i = 0; i < args && ok; i++)
            {
                if (kui__word_is(arg[i], arg_n[i], "preserve-alpha")) c->preserve_alpha = kvg_true;
                else if (i + 1u < args && v[i + 1u].unit == kui_unit_number && kui__word_is(arg[i], arg_n[i], "divisor")) c->divisor = v[++i].number;
                else if (i + 1u < args && v[i + 1u].unit == kui_unit_number && kui__word_is(arg[i], arg_n[i], "bias")) c->bias = v[++i].number;
                else if (v[i].unit == kui_unit_number && taps < KVG_MAX_KERNEL * KVG_MAX_KERNEL) data->numbers[n][taps++] = v[i].number;
                else ok = kvg_false;
            }
            c->width = c->height = taps == 1u ? 1u : taps == 9u ? 3u : taps == 25u ? 5u : 0u;
            ok = ok && c->width != 0u;
            filter.convolution = c;
        }
        else if (k == kvg_filter_diffuse_lighting || k == kvg_filter_specular_lighting)
        {
            kvg_lighting * const l = &data->lights[n];
            *l = (kvg_lighting){ .color = { .c = { 1, 1, 1, 1 } }, .surface_scale = 1, .constant = 1, .specular_exponent = 1, .spot_exponent = 1 };
            const float w = box.max.x - box.min.x, h = box.max.y - box.min.y;
            kvg_u32 i = 1;
            // (a place: x and y in the box, z above it)
            #define KUI__AT(j, axis) (v[j].unit == kui_unit_percent ? (axis == 0 ? box.min.x + v[j].number * w : box.min.y + v[j].number * h) : \
                (axis == 0 ? box.min.x : axis == 1 ? box.min.y : 0.0f) + v[j].number)
            #define KUI__PLACE(j) ((v[j].unit == kui_unit_percent) || KUI__NUMBER(j))
            if (args >= 3u && kui__word_is(arg[0], arg_n[0], "distant"))
            {
                l->light = kvg_light_distant;
                ok = kui__angle(arg[1], arg_n[1], &l->azimuth) && kui__angle(arg[2], arg_n[2], &l->elevation);
                i = 3;
            }
            else if (args >= 4u && kui__word_is(arg[0], arg_n[0], "point"))
            {
                l->light = kvg_light_point;
                ok = KUI__PLACE(1) && KUI__PLACE(2) && KUI__NUMBER(3);
                l->x = KUI__AT(1, 0), l->y = KUI__AT(2, 1), l->z = v[3].number;
                i = 4;
            }
            else if (args >= 7u && kui__word_is(arg[0], arg_n[0], "spot"))
            {
                l->light = kvg_light_spot;
                ok = KUI__PLACE(1) && KUI__PLACE(2) && KUI__NUMBER(3) && KUI__PLACE(4) && KUI__PLACE(5) && KUI__NUMBER(6);
                l->x = KUI__AT(1, 0), l->y = KUI__AT(2, 1), l->z = v[3].number;
                l->to_x = KUI__AT(4, 0), l->to_y = KUI__AT(5, 1), l->to_z = v[6].number;
                i = 7;
            }
            else ok = kvg_false;
            #undef KUI__AT
            #undef KUI__PLACE
            for (; i < args && ok; i++)
            {
                if (v[i].unit == kui_unit_color) { l->color = v[i].color; continue; }
                if (i + 1u >= args) { ok = kvg_false; break; }
                const char * const name = arg[i];
                const kvg_size name_n = arg_n[i];
                i++;
                if (kui__word_is(name, name_n, "cone")) ok = kui__angle(arg[i], arg_n[i], &l->cone);
                else if (!KUI__NUMBER(i)) ok = kvg_false;
                else if (kui__word_is(name, name_n, "scale")) l->surface_scale = v[i].number;
                else if (kui__word_is(name, name_n, "constant")) l->constant = v[i].number;
                else if (kui__word_is(name, name_n, "shininess")) l->specular_exponent = v[i].number;
                else if (kui__word_is(name, name_n, "focus")) l->spot_exponent = v[i].number;
                else ok = kvg_false;
            }
            filter.lighting = l;
        }
        else
        {
            // one amount: a length (blur, dilate, erode), else a number or percent
            const kvg_bool length = k == kvg_filter_blur || k == kvg_filter_dilate || k == kvg_filter_erode;
            ok = args <= 1u && (args == 0u ||
                ((v[0].unit == kui_unit_number || v[0].unit == (length ? kui_unit_px : kui_unit_percent)) && v[0].number >= 0.0f));
            if (args == 1u) filter.amount = v[0].number;
            const float unchanged = k == kvg_filter_grayscale || k == kvg_filter_invert || k == kvg_filter_sepia ? 0.0f : fns[f].amount;
            none = filter.amount == unchanged;
        }
        #undef KUI__NUMBER
        if (ok && !none) out[n++] = filter;
    }
    return n;
}

static void kui__draw_element(kui * const ui, const kui__element * const e)
{
    const layz_node * const n = &e->node;
    // (under a transform: its box, its clips pushed in their own spaces;
    // its visible the screen's, for culling: layz's, through its world,
    // as kui's own is its layout's, wrong where a transform moves it in a
    // clip of an element above it)
    const kvg_bool world = layz_world(n, NULL);
    const layz_bounds seen = world ? n->visible : e->drawn_visible, b = e->drawn, v = world ? b : seen;
    const kui__style * const s = &e->shown;
    const float o = e->alpha;
    if (!(seen.max.x > seen.min.x) || !(seen.max.y > seen.min.y) || !(o > 0.0f)) return;
    if (s->shadow_color.c[3] > 0.0f)
    {
        kvg_set_fill_color(kui__faded(s->shadow_color, o));
        kvg_draw_blur(&(kvg_blur){
            .rect = { { b.min.x + s->shadow[0], b.min.y + s->shadow[1] }, { b.max.x + s->shadow[0], b.max.y + s->shadow[1] } },
            .radii = { s->radii[0], s->radii[1], s->radii[2], s->radii[3] }, .stddev = s->shadow[2] > 0.0f ? s->shadow[2] * 0.5f : kui__edge(ui),
        });
    }
    const kvg_bool clipped = v.min.x > b.min.x || v.min.y > b.min.y || v.max.x < b.max.x || v.max.y < b.max.y;
    if (clipped) kvg_clip_rect(v.min.x, v.min.y, v.max.x - v.min.x, v.max.y - v.min.y);
    // its backdrop filtered, in its rounded box (faded with it)
    kvg_filter filters[KVG_MAX_FILTERS];
    kui__filter_data filter_data;
    const kvg_size filters_n = kui__filters(ui, s->backdrop, s->color, b, filters, &filter_data);
    if (filters_n > 0u)
    {
        kvg_clip_blur(&(kvg_blur){ .rect = kui__kvg_bounds(b, 0.0f), .radii = { s->radii[0], s->radii[1], s->radii[2], s->radii[3] }, .stddev = kui__edge(ui) });
        kvg_set_layer_backdrop_filters(filters, filters_n);
        if (o < 1.0f) kvg_set_layer_opacity(o);
        kvg_pop_clip();
    }
    // (-kui-fill: its drawing clipped to the part filled)
    kvg_bool drawn = kvg_true;
    const kvg_bool fill_clip = kui__fill_clip(s->fill, b, &drawn);
    if (drawn) kui__fill_rounded(b, s->radii, kui__faded(s->background, o), kui__edge(ui));
    // (a gradient background-image: over its color)
    const kvg_bool gradient = drawn && kui__draw_gradient(ui, s->background_image, b, s->radii, o);
    if (drawn && s->border_width > 0.0f && s->border_color.c[3] > 0.0f)
    {
        // a ring: its edge to the border's inside
        const float w = s->border_width;
        kvg_blur ring = {
            .rect = kui__kvg_bounds(b, 0.0f), .stddev = kui__edge(ui), .border = kvg_true, .inner_rect = kui__kvg_bounds(b, w),
        };
        for (int i = 0; i < 4; i++)
        {
            ring.radii[i] = s->radii[i];
            ring.inner_radii[i] = s->radii[i] > w ? s->radii[i] - w : 0.0f;
        }
        kvg_set_fill_color(kui__faded(s->border_color, o));
        // (in perspective: a path, its inside a hole; as kui__fill_rounded's)
        kvg_projection projected;
        if (kvg_get_projection(&projected))
        {
            const layz_bounds inner = { { b.min.x + w, b.min.y + w }, { b.max.x - w, b.max.y - w } };
            kvg_begin_path();
            kui__rounded_path(b, ring.radii, kvg_false);
            if (inner.max.x > inner.min.x && inner.max.y > inner.min.y) kui__rounded_path(inner, ring.inner_radii, kvg_true);
            kvg_end_path();
        }
        else kvg_draw_blur(&ring);
    }
    if (drawn && ((s->background_image != NULL && !gradient) || s->border_image != NULL)) kui__draw_sprite_style(ui, e, b, o);
    if (drawn && n->vtable == &kui__sprite_kind) kui__draw_sprite(ui, e, o);
    if (fill_clip) kvg_pop_clip();
    struct kui__painter own;
    const struct kui__painter * const painter = kui__painter_of(ui, e, &own);
    if (painter != NULL)
    {
        float x, y, w, h;
        kui__paint_box(e, &x, &y, &w, &h);
        // (clipped to its box where it clips; else as it is: in its
        // parents' clips, and its own visible's where that's cut)
        const kvg_bool own = (n->clip & (layz_clip_x | layz_clip_y)) != 0u;
        if (own) kvg_clip_rect(kui__maxf(b.min.x, v.min.x), kui__maxf(b.min.y, v.min.y),
            kui__minf(b.max.x, v.max.x) - kui__maxf(b.min.x, v.min.x), kui__minf(b.max.y, v.max.y) - kui__maxf(b.min.y, v.min.y));
        kvg_push_scope();
        kvg_translate(x, y);
        if (o < 1.0f) kvg_set_object_opacity(o);
        painter->painter(ui, kui__handle(ui, e), w, h, painter->userdata);
        kvg_pop_scope();
        if (own) kvg_pop_clip();
    }
    if (n->vtable == &kui__input_kind) kui__draw_input(ui, (kui__element *)e, b, o);
    if (n->vtable == &kui__select_kind)
    {
        // its option's text, and an arrow in its right padding (up while open)
        kvg_set_fill_color(kui__faded(s->color, o));
        const kui__element * const c = kui__chosen(ui, e);
        if (c != NULL && kui__drawable(c->shaped))
        {
            kvg_draw_text(c->shaped, b.min.x + n->padding.left, b.min.y + n->padding.top, kvg_anchor_top_left, scripz_align_left);
        }
        const float half = 0.25f * s->font_size, tall = 0.15f * s->font_size;
        const float cx = b.max.x - 0.5f * n->padding.right, cy = 0.5f * (b.min.y + b.max.y);
        const float flip = (e->state & KUI__OPEN) != 0u ? -1.0f : 1.0f;
        if (n->padding.right >= 2.0f * half)
        {
            kvg_begin_path();
            kvg_move_to(cx - half, cy - flip * tall);
            kvg_line_to(cx + half, cy - flip * tall);
            kvg_line_to(cx, cy + flip * tall);
            kvg_close();
            kvg_end_path();
        }
    }
    if (n->vtable == &kui__text_kind && kui__drawable(e->shaped))
    {
        if (e->sel_hi > e->sel_lo) kui__draw_selection(ui, (kui__element *)e, b, o);
        kvg_set_fill_color(kui__faded(s->color, o));
        // (its lines aligned by scripz, in the width it was flowed in)
        const scripz_align align = s->text_align == 1u ? scripz_align_center : s->text_align == 2u ? scripz_align_right : scripz_align_left;
        // (rich: its spans' styles faded with it, by the scope's opacity)
        const kvg_bool rich = kui__rich(ui, e);
        if (rich)
        {
            kvg_push_scope();
            kvg_set_object_opacity(o);
            kvg_set_fill_color(s->color);
        }
        // (-webkit-text-stroke: outlined, filled unless its color's clear)
        const kvg_bool stroked = s->text_stroke > 0.0f;
        if (stroked)
        {
            kvg_push_scope();
            if (!(s->color.c[3] > 0.0f)) kvg_set_fill(kvg_fill_none);
            kvg_set_stroke(&(kvg_stroke){ .width = s->text_stroke });
            kvg_set_stroke_color(kui__faded(s->text_stroke_colored ? s->text_stroke_color : s->color, o));
        }
        kvg_draw_text(e->shaped, b.min.x + n->padding.left, b.min.y + n->padding.top, kvg_anchor_top_left, align);
        if (stroked) kvg_pop_scope();
        if (rich) kvg_pop_scope();
    }
    if (clipped) kvg_pop_clip();
}

static void kui__draw_bar(const kui__element * const e, const float edge)
{
    const layz_node * const bar = &e->bar->node;
    const layz_node * const n = &e->node;
    if (!(layz_scroll_min(n).y < 0.0f)) return;
    // (moved as its scroller's drawn)
    const float dx = e->drawn.min.x - n->bounds.min.x, dy = e->drawn.min.y - n->bounds.min.y;
    const layz_bounds thumb = layz_scrollbar_thumb(bar);
    const layz_bounds v = bar->visible;
    if (!(v.max.y > v.min.y)) return;
    const layz_bounds inset = { { thumb.min.x + dx + 2.0f, thumb.min.y + dy + 2.0f }, { thumb.max.x + dx - 2.0f, thumb.max.y + dy - 2.0f } };
    const float r[4] = { 3.0f, 3.0f, 3.0f, 3.0f };
    kui__fill_rounded(inset, r, kui__faded(e->shown.scrollbar_color, e->alpha), edge);
}

static kvg_u64 kui__mix(kvg_u64 h, const void * const p, const kvg_size n)
{
    const unsigned char * const b = (const unsigned char *)p;
    for (kvg_size i = 0; i < n; i++) h = (h ^ b[i]) * 0x100000001b3ull;
    return h;
}
#define KUI__MIX(h, v) ((h) = kui__mix((h), &(v), sizeof(v)))

KUI_EXPORT kvg_u64 kui_draw_hash(const kui * const ui)
{
    if (ui == NULL) return 0u;
    kvg_u64 h = 0xcbf29ce484222325ull;
    layz_iter it;
    layz_iter_init(&it, &ui->root->node);
    for (layz_node * n; (n = layz_iter_next(&it)) != NULL;)
    {
        const kui__element * const e = kui__element_of(n);
        const kui__style * const s = &e->shown;
        const kvg_bool bar = n->vtable == &kui__bar_kind;
        KUI__MIX(h, e);
        KUI__MIX(h, bar);
        if (bar)
        {
            const layz_bounds thumb = layz_scrollbar_thumb(n);
            KUI__MIX(h, thumb);
            KUI__MIX(h, n->visible);
            KUI__MIX(h, e->shown.scrollbar_color);
            continue;
        }
        KUI__MIX(h, e->drawn);
        KUI__MIX(h, e->drawn_visible);
        KUI__MIX(h, e->alpha);
        KUI__MIX(h, s->background);
        KUI__MIX(h, s->color);
        KUI__MIX(h, s->border_color);
        KUI__MIX(h, s->border_width);
        KUI__MIX(h, s->radii);
        KUI__MIX(h, s->shadow);
        KUI__MIX(h, s->shadow_color);
        KUI__MIX(h, s->filter);
        KUI__MIX(h, s->mix);
        KUI__MIX(h, s->text_stroke);
        KUI__MIX(h, s->text_stroke_color);
        KUI__MIX(h, s->text_align);
        KUI__MIX(h, n->padding);
        KUI__MIX(h, n->vtable);
        KUI__MIX(h, e->shaped);
        KUI__MIX(h, e->shape_gen);
        // (its world's values: it points at a transform's)
        if (n->layz__.world != NULL) h = kui__mix(h, n->layz__.world, 9u * sizeof(float));
        KUI__MIX(h, n->layz__.flags);
        KUI__MIX(h, s->background_image);
        KUI__MIX(h, s->border_image);
        KUI__MIX(h, s->tinted);
        KUI__MIX(h, s->background_size);
        KUI__MIX(h, s->fill);
        KUI__MIX(h, s->tint);
        if (n->vtable == &kui__sprite_kind)
        {
            kvg_u32 sprite = SPRITEZ_NONE;
            kui__sprite_now(ui, e, &sprite, NULL);
            KUI__MIX(h, sprite);
            KUI__MIX(h, e->bar_value);
            KUI__MIX(h, e->bar_track);
            KUI__MIX(h, e->bar_fill);
        }
        if (n->vtable == &kui__text_kind)
        {
            KUI__MIX(h, s->selection_color);
            KUI__MIX(h, s->user_select);
        }
        {
            struct kui__painter own;
            const struct kui__painter * const painter = kui__painter_of(ui, e, &own);
            const struct kui__painter none = { 0u, NULL, NULL };
            const struct kui__painter p = painter != NULL ? *painter : none;
            KUI__MIX(h, p.painter);
            KUI__MIX(h, p.userdata);
            KUI__MIX(h, e->paint_gen);
        }
        if (n->vtable == &kui__select_kind)
        {
            // (its option's text, and its arrow's way)
            const kui__element * const c = kui__chosen(ui, e);
            const kvg_u32 open = e->state & KUI__OPEN;
            KUI__MIX(h, c);
            KUI__MIX(h, open);
            if (c != NULL) KUI__MIX(h, c->shape_gen);
        }
        if (n->vtable == &kui__input_kind)
        {
            // (its caret and selection, scrolled, its caret's blink)
            const kvg_bool focused = (e->state & KUI__FOCUS) != 0u;
            const kvg_bool on = focused && e->blink - (float)(int)e->blink < 0.5f;
            KUI__MIX(h, focused);
            KUI__MIX(h, on);
            KUI__MIX(h, e->caret);
            KUI__MIX(h, e->anchor);
            KUI__MIX(h, e->scroll_x);
            KUI__MIX(h, e->scroll_y);
            KUI__MIX(h, e->placeholder_shaped);
            KUI__MIX(h, s->caret_color);
            KUI__MIX(h, s->selection_color);
            KUI__MIX(h, s->placeholder_color);
        }
    }
    KUI__MIX(h, ui->sel_anchor_el);
    KUI__MIX(h, ui->sel_focus_el);
    KUI__MIX(h, ui->sel_anchor);
    KUI__MIX(h, ui->sel_focus);
    return h;
}

KUI_EXPORT layz_bounds kui_draw_bounds(const kui * const ui)
{
    layz_bounds b = { { 1e30f, 1e30f }, { -1e30f, -1e30f } };
    if (ui == NULL) return (layz_bounds){ { 0, 0 }, { 0, 0 } };
    layz_iter it;
    layz_iter_init(&it, &ui->root->node);
    for (layz_node * n; (n = layz_iter_next(&it)) != NULL;)
    {
        const kui__element * const e = kui__element_of(n);
        const kui__style * const s = &e->shown;
        if (n->vtable == &kui__bar_kind) continue;
        const kvg_bool root = e == ui->root;
        if (root && !(s->background.c[3] > 0.0f) && s->background_image == NULL && !(s->border_width > 0.0f) && !(s->shadow_color.c[3] > 0.0f)) continue;
        layz_bounds v = e->drawn_visible;
        if (!(v.max.x > v.min.x) || !(v.max.y > v.min.y)) continue;
        // (its shadow: offset, and its blur's reach)
        if (s->shadow_color.c[3] > 0.0f)
        {
            const float reach = 1.5f * s->shadow[2] + 1.0f;
            v.min.x = kui__minf(v.min.x, e->drawn.min.x + s->shadow[0] - reach);
            v.min.y = kui__minf(v.min.y, e->drawn.min.y + s->shadow[1] - reach);
            v.max.x = kui__maxf(v.max.x, e->drawn.max.x + s->shadow[0] + reach);
            v.max.y = kui__maxf(v.max.y, e->drawn.max.y + s->shadow[1] + reach);
        }
        b.min.x = kui__minf(b.min.x, v.min.x);
        b.min.y = kui__minf(b.min.y, v.min.y);
        b.max.x = kui__maxf(b.max.x, v.max.x);
        b.max.y = kui__maxf(b.max.y, v.max.y);
    }
    if (!(b.max.x > b.min.x)) return (layz_bounds){ { 0, 0 }, { 0, 0 } };
    return b;
}

// (a node's world, after base (the scope's transform kui_draw began
// under): an affine one a transform; else a projection, the plane's)
static void kui__set_world(const layz_node * const n, const kvg_transform * const base)
{
    float h[9];
    layz_world(n, h);
    const float * const c = base->c;
    const float b[9] = { c[0], c[2], c[4], c[1], c[3], c[5], 0.0f, 0.0f, 1.0f };
    float f[9];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) f[i * 3 + j] = b[i * 3] * h[j] + b[i * 3 + 1] * h[3 + j] + b[i * 3 + 2] * h[6 + j];
    if (f[6] > -1e-7f && f[6] < 1e-7f && f[7] > -1e-7f && f[7] < 1e-7f && (f[8] > 1e-7f || f[8] < -1e-7f))
    {
        const kvg_transform t = { { f[0] / f[8], f[3] / f[8], f[1] / f[8], f[4] / f[8], f[2] / f[8], f[5] / f[8] } };
        kvg_set_projection(NULL);
        kvg_set_transform(&t);
        return;
    }
    const kvg_transform identity = KVG_IDENTITY;
    kvg_projection p;
    for (int i = 0; i < 9; i++) p.h[i] = f[i];
    p.depth[0] = p.depth[1] = p.depth[2] = 0.0f;
    kvg_set_transform(&identity);
    kvg_set_projection(&p);
}

// An element under a transform: in a scope of its own, the clips above it
// pushed each in its own space, then it in its world (backface-visibility:
// hidden, its or an element's above it, and that seen from behind by its 3D
// transforms (layz_backface; a mirror isn't): not drawn, as what's in it
// is drawn into it)
static void kui__draw_transformed(kui * const ui, const kui__element * const e, const kvg_transform * const base)
{
    const layz_node * const n = &e->node;
    // (it, or an element it's drawn into (flat), seen from behind)
    for (const kui__element * up = e; up != NULL; up = up->parent) if (up->backface_hidden && layz_backface(&up->node)) return;
    const layz_node * clips[32];
    int clips_n = 0;
    for (const layz_node * a = n->parent; a != NULL && clips_n < 32; a = a->parent)
    {
        if ((a->clip & (layz_clip_x | layz_clip_y)) != 0u) clips[clips_n++] = a;
        if (a->floating != NULL && a->floating->kind != layz_floating_none && !a->floating->clipped) break;
    }
    kvg_push_scope();
    for (int i = clips_n - 1; i >= 0; i--)
    {
        const layz_node * const a = clips[i];
        kui__set_world(a, base);
        const float big = 1.0e6f;
        const kvg_bool cx = (a->clip & layz_clip_x) != 0u, cy = (a->clip & layz_clip_y) != 0u;
        const float x = cx ? a->bounds.min.x : -big, y = cy ? a->bounds.min.y : -big;
        kvg_clip_rect(x, y, cx ? a->bounds.max.x - a->bounds.min.x : 2.0f * big, cy ? a->bounds.max.y - a->bounds.min.y : 2.0f * big);
    }
    kui__set_world(n, base);
    if (n->vtable == &kui__bar_kind) kui__draw_bar(e, kui__edge(ui));
    else kui__draw_element(ui, e);
    for (int i = 0; i < clips_n; i++) kvg_pop_clip();
    kvg_pop_scope();
}

// (its groups nested at most)
#define KUI__DRAW_GROUPS 16

// whether n is a, or in it
static kvg_bool kui__within(const layz_node * n, const layz_node * const a)
{
    for (; n != NULL; n = n->parent) if (n == a) return kvg_true;
    return kvg_false;
}

// An element with a filter or a blend mode (seen, and not faded out): a
// layer begun for it and what's in it, filtered (its filter's functions,
// in the screen's pixels) and blended (mix-blend-mode) as it ends
static kvg_bool kui__push_group(kui * const ui, const kui__element * const e)
{
    const kui__style * const s = &e->shown;
    if (s->filter == NULL && s->mix == kvg_mix_normal) return kvg_false;
    if (!(e->alpha > 0.0f)) return kvg_false;
    kvg_filter filters[KVG_MAX_FILTERS];
    kui__filter_data filter_data;
    const kvg_size filters_n = kui__filters(ui, s->filter, s->color, e->drawn, filters, &filter_data);
    if (filters_n == 0u && s->mix == kvg_mix_normal) return kvg_false;
    if (kvg_push_layer() != kvg_ok) return kvg_false;
    if (filters_n > 0u) kvg_set_layer_filters(filters, filters_n);
    if (s->mix != kvg_mix_normal) kvg_set_layer_mix((kvg_mix)s->mix);
    return kvg_true;
}

KUI_EXPORT kui_result kui_draw(kui * const ui)
{
    if (ui == NULL) return kui_error;
    kui__mark_selection(ui);
    // (the scale it's drawn at: device pixels a unit, what snapping rounds to)
    {
        kvg_transform t;
        if (kvg_get_transform(&t) == kvg_ok) ui->device_scale = sqrtf(fabsf(t.c[0] * t.c[3] - t.c[1] * t.c[2]));
    }
    kvg_push_scope();
    // (a pixel root: at its place and scale, inside its base size; a scale
    // root: at its scale)
    const kvg_bool pixel_root = ui->view_w > 0.0f && ui->view_h > 0.0f;
    if (pixel_root)
    {
        kvg_translate(ui->view_x, ui->view_y);
        kvg_scale(ui->view_scale, ui->view_scale);
        kvg_clip_rect(0.0f, 0.0f, ui->view_w, ui->view_h);
    }
    else if (ui->view_scaled) kvg_scale(ui->view_scale, ui->view_scale);
    // (the transform it began under, and the pixel root's: transformed
    // elements' worlds after it)
    kvg_transform base;
    kvg_get_transform(&base);
    // (elements with a filter or a blend mode: a layer each, open while
    // what's in them is drawn, ended as the walk leaves them)
    const layz_node * groups[KUI__DRAW_GROUPS];
    int groups_n = 0;
    layz_iter it;
    layz_iter_init(&it, &ui->root->node);
    for (layz_node * n; (n = layz_iter_next(&it)) != NULL;)
    {
        const kui__element * const e = kui__element_of(n);
        while (groups_n > 0 && !kui__within(n, groups[groups_n - 1])) kvg_pop_layer(), groups_n--;
        if (n->vtable != &kui__bar_kind && groups_n < KUI__DRAW_GROUPS && kui__push_group(ui, e)) groups[groups_n++] = n;
        if (layz_world(n, NULL)) kui__draw_transformed(ui, e, &base);
        else if (n->vtable == &kui__bar_kind) kui__draw_bar(e, kui__edge(ui));
        else kui__draw_element(ui, e);
    }
    while (groups_n > 0) kvg_pop_layer(), groups_n--;
    if (pixel_root) kvg_pop_clip();
    kvg_pop_scope();
    return kui_ok;
}

#endif // KUI_IMPLEMENTED
#endif // KUI_IMPLEMENTATION

#ifndef KUI_LICENSE
#define KUI_LICENSE

/*
Zlib License

Copyright (c) 2026 Hollin Wilkins

This software is provided 'as-is', without any express or implied
warranty. In no event will the authors be held liable for any damages
arising from the use of this software.

Permission is granted to anyone to use this software for any purpose,
including commercial applications, and to alter it and redistribute it
freely, subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not
   claim that you wrote the original software. If you use this software
   in a product, an acknowledgment in the product documentation would be
   appreciated but is not required.
2. Altered source versions must be plainly marked as such, and must not be
   misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.
*/

#endif // KUI_LICENSE
