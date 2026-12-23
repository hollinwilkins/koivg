// kui.h's demos: layz_demo's UI built with kui's elements and a style sheet,
// once with the retained API (kui-demo) and once with the immediate one
// (kui-immediate; the same picture). A header with buttons and a menu, a
// scroll list (rows focusable: Tab, Shift+Tab, Enter), a side panel of
// wrapping text and a slider (its knob dragged), and a status line.

#include "scenes.h"

#define KUI_IMPLEMENTATION
#define ANIMZ_IMPLEMENTATION
#include "kui.h"

#include <stdio.h>

const char kui_demo_sheet[] =
    ":root {"
    "  --accent: #2f6fd9; --ink: #1a1f29; --muted: #4a5160; --panel: #ffffff;"
    "  background: #ebedf2; color: var(--ink); font-family: 'Open Sans'; font-size: 18px;"
    "  flex-direction: column; padding: 24px; gap: 16px;"
    "}"
    ".panel { background: var(--panel); border-radius: 10px; box-shadow: 0px 2px 8px rgba(0, 0, 0, 0.12); }"
    ".header { width: grow; padding: 12px 16px; gap: 12px; align-items: center; }"
    ".title { font-size: 30px; }"
    ".spacer { width: grow; }"
    "button { color: white; font-size: 20px; padding: 10px 16px; background: #59606f; border-radius: 8px; transition: background 0.15s; }"
    "button:hover { background: #4b515e; }"
    "button:active { background: #3a3f49; }"
    "button.primary { background: var(--accent); }"
    "button.primary:hover { background: #2861c0; }"
    "button.primary:active { background: #1f4f9e; }"
    ".menu { position: absolute; right: 16px; top: calc(100% + 8px); z-index: 1; flex-direction: column; padding: 6px; gap: 4px;"
    "  box-shadow: 0px 6px 20px rgba(0, 0, 0, 0.25); }"
    ".menu button { width: grow; background: #3f4552; }"
    ".menu.closed { display: none; }"
    ".body { width: grow; height: grow; gap: 16px; }"
    ".list-panel { width: 420px; height: grow; padding: 4px; }"
    "scroll { width: grow; height: grow; flex-direction: column; gap: 2px; padding-right: 10px; scrollbar-color: rgba(80, 90, 110, 0.6); }"
    "button.row { width: grow; padding: 8px 12px; font-size: 18px; color: var(--ink); background: white; border-radius: 6px; }"
    "button.row.odd { background: #f2f4f8; }"
    "button.row:hover { background: #e6ecf8; }"
    "button.row.selected { background: #d1e0fa; }"
    "button:focus { border: 2px var(--accent); }"
    ".side { width: grow; height: grow; flex-direction: column; padding: 24px; gap: 20px; }"
    ".heading { font-size: 24px; }"
    ".paragraph { width: grow; color: var(--muted); }"
    ".track { width: grow; height: 12px; background: #dbe0ea; border-radius: 6px; }"
    ".knob { position: absolute; top: 50%; translate: 0 -50%; width: 32px; height: 32px; border-radius: 16px;"
    "  background: var(--accent); box-shadow: 0px 2px 6px rgba(0, 0, 0, 0.25); transition: background 0.15s; }"
    ".knob:hover { background: #2861c0; }"
    ".knob:active { background: #1f4f9e; }"
    ".value { color: var(--muted); }"
    ".details { width: grow; flex-direction: column; }"
    // (its content kept, clipped to it as it eases open and shut)
    ".details-wrap { width: grow; overflow: hidden; transition: layout 0.25s; }"
    ".details-wrap.closed { height: 0px; }"
    ".details-body { width: grow; padding-top: 12px; color: var(--muted); }"
    ".status { width: grow; color: #4d525c; }";

static const char details[] =
    "This section's height eases open and shut: transition: layout animates an element's size and place however "
    "they changed (here, by its content coming and going), and what's around it follows. width and height "
    "transitions are CSS's: between two lengths, or two percents.";

// the slider's knob at value (0 to 1) along its track (as last laid out):
// whether it moved
static kvg_bool place_knob(kui * const u, const kui_el track, const kui_el knob, const float value)
{
    const layz_bounds t = kui_bounds(u, track), k = kui_bounds(u, knob);
    const float room = (t.max.x - t.min.x) - (k.max.x - k.min.x);
    const float left = room > 0.0f ? value * room : 0.0f;
    char style[48];
    snprintf(style, sizeof(style), "left: %.1fpx", left);
    kui_set_style(u, knob, style);
    const float d = (k.min.x - t.min.x) - left;
    return d > 0.05f || d < -0.05f;
}

// value moved by a drag of dx along the track
static float slide(kui * const u, const kui_el track, const kui_el knob, const float value, const float dx)
{
    const layz_bounds t = kui_bounds(u, track), k = kui_bounds(u, knob);
    const float room = (t.max.x - t.min.x) - (k.max.x - k.min.x);
    const float v = room > 0.0f ? value + dx / room : value;
    return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

static kui * ui;
static kui_el list, menu, status, track, knob, value_label;
static float slider = 0.35f;
static kui_el details_toggle, details_wrap;
static kvg_bool details_open;
static kui_el rows[200];
static int rows_n;
static const char * const words[] = { "inbox", "report", "draft", "meeting", "invoice", "travel", "notes", "budget", "design", "review" };

static void say(const char * const s)
{
    kui_set_text(ui, status, s);
}

static void clicked_row(kui * const u, const kui_el el, const layz_event * const e, void * const userdata)
{
    (void)userdata;
    if (e->kind != layz_event_click && e->kind != layz_event_tap) return;
    for (int i = 0; i < rows_n; i++) kui_remove_class(u, rows[i], "selected");
    kui_add_class(u, el, "selected");
    char s[96];
    snprintf(s, sizeof(s), "Selected row %d%s", (int)(intptr_t)userdata, e->clicks > 1 ? " (a double click)" : "");
    say(s);
}

static void add_row(void)
{
    if (rows_n >= (int)(sizeof(rows) / sizeof(rows[0]))) return;
    char s[96];
    snprintf(s, sizeof(s), "Row %d: %s and %s", rows_n + 1, words[rows_n % 10], words[(rows_n * 7 + 3) % 10]);
    const kui_el r = kui_create(ui, "button");
    kui_set_attr(ui, r, "class", (rows_n & 1) ? "row odd" : "row");
    kui_set_text(ui, r, s);
    kui_listen(ui, r, clicked_row, (void *)(intptr_t)(rows_n + 1));
    kui_append(ui, list, r);
    rows[rows_n++] = r;
}

static void clicked_add(kui * const u, const kui_el el, const layz_event * const e, void * const userdata)
{
    (void)u, (void)el, (void)userdata;
    if (e->kind != layz_event_click && e->kind != layz_event_tap) return;
    add_row();
    char s[64];
    snprintf(s, sizeof(s), "Added row %d", rows_n);
    say(s);
}

static void clicked_menu(kui * const u, const kui_el el, const layz_event * const e, void * const userdata)
{
    (void)el, (void)userdata;
    if (e->kind != layz_event_click && e->kind != layz_event_tap) return;
    const kvg_bool closed = kui_has_class(u, menu, "closed");
    if (closed) kui_remove_class(u, menu, "closed");
    else kui_add_class(u, menu, "closed");
    say(closed ? "Opened the menu" : "Closed the menu");
}

static void clicked_item(kui * const u, const kui_el el, const layz_event * const e, void * const userdata)
{
    (void)el;
    if (e->kind != layz_event_click && e->kind != layz_event_tap) return;
    kui_add_class(u, menu, "closed");
    char s[64];
    snprintf(s, sizeof(s), "Chose %s", (const char *)userdata);
    say(s);
}

static void clicked_details(kui * const u, const kui_el el, const layz_event * const e, void * const userdata)
{
    (void)userdata;
    if (e->kind != layz_event_click && e->kind != layz_event_tap) return;
    details_open = !details_open;
    kui_set_attr(u, details_wrap, "class", details_open ? "details-wrap" : "details-wrap closed");
    kui_set_text(u, el, details_open ? "Hide details" : "Show details");
}

static void dragged_knob(kui * const u, const kui_el el, const layz_event * const e, void * const userdata)
{
    (void)el, (void)userdata;
    if (e->kind != layz_event_drag) return;
    slider = slide(u, track, knob, slider, e->delta.x);
    char s[32];
    snprintf(s, sizeof(s), "Value: %d%%", (int)(slider * 100.0f + 0.5f));
    kui_set_text(u, value_label, s);
}

static kui_el add(const kui_el parent, const char * const tag, const char * const classes, const char * const text)
{
    const kui_el el = kui_create(ui, tag);
    if (classes != NULL) kui_set_attr(ui, el, "class", classes);
    if (text != NULL) kui_set_text(ui, el, text);
    kui_append(ui, parent, el);
    return el;
}

static const char paragraph[] =
    "kui keeps a tree of elements, like a small DOM: tags, ids, classes and state (hover, active, focus, disabled), "
    "styled by a CSS-like sheet with specificity, inheritance and variables. layz lays it out (this paragraph wraps "
    "at its width) and takes the input; koivg draws it, the rounded corners, borders and shadows as blurs.";

static kvg_bool build(void)
{
    if (!harness_open_sans() || kui_init(&ui, NULL) != kui_ok) return kvg_false;
    if (kui_add_rules(ui, kui_demo_sheet) != kui_ok) return kvg_false;
    const kui_el root = kui_root(ui);

    const kui_el header = add(root, "box", "panel header", NULL);
    add(header, "text", "title", "kui demo");
    add(header, "box", "spacer", NULL);
    kui_listen(ui, add(header, "button", "primary", "Add row"), clicked_add, NULL);
    kui_listen(ui, add(header, "button", NULL, "Menu"), clicked_menu, NULL);
    menu = add(header, "box", "panel menu closed", NULL);
    static const char * const items[] = { "Open", "Duplicate", "Delete" };
    for (int i = 0; i < 3; i++) kui_listen(ui, add(menu, "button", NULL, items[i]), clicked_item, (void *)items[i]);

    const kui_el body = add(root, "box", "body", NULL);
    const kui_el list_panel = add(body, "box", "panel list-panel", NULL);
    list = add(list_panel, "scroll", NULL, NULL);
    for (int i = 0; i < 24; i++) add_row();

    const kui_el side = add(body, "box", "panel side", NULL);
    add(side, "text", "heading", "Styles, then layout");
    add(side, "text", "paragraph", paragraph);
    track = add(side, "box", "track", NULL);
    knob = add(track, "box", "knob", NULL);
    kui_set_draggable(ui, knob, kvg_true);
    kui_listen(ui, knob, dragged_knob, NULL);
    value_label = add(side, "text", "value", "Value: 35%");
    const kui_el details_box = add(side, "box", "details", NULL);
    details_toggle = add(details_box, "button", NULL, "Show details");
    kui_listen(ui, details_toggle, clicked_details, NULL);
    details_wrap = add(details_box, "box", "details-wrap closed", NULL);
    add(details_wrap, "text", "details-body", details);

    status = add(root, "text", "status", "Hover, click, scroll the list, Tab through the buttons and rows");
    return kvg_true;
}

// the harness's input as layz's (its keys into keys)
static layz_input input_of(layz_key * const keys)
{
    const int keys_n = harness_now.keys_n < 32 ? harness_now.keys_n : 32;
    for (int i = 0; i < keys_n; i++)
    {
        const harness_key * const k = &harness_now.keys[i];
        keys[i] = (layz_key){ k->key, k->mods, k->action, k->codepoint };
    }
    return (layz_input){
        .mouse = { harness_now.mouse_x, harness_now.mouse_y },
        .buttons = harness_now.buttons,
        .wheel = { harness_now.wheel_x, harness_now.wheel_y },
        .keys = keys,
        .keys_n = (layz_u32)keys_n,
        .mods = harness_now.mods,
    };
}

void scene_kui_demo(const float t)
{
    static kvg_bool built;
    static float last;
    if (!built)
    {
        if (!build()) return;
        built = kvg_true;
        last = t;
    }
    const float dt = t - last;
    last = t;
    layz_key keys[32];
    const layz_input in = input_of(keys);
    const float size = (float)HARNESS_SIZE;
    kui_update(ui, &in, dt > 0.0f ? dt : 0.0f, size, size);
    // (the knob placed by its track's width: laid out again if it moved)
    if (place_knob(ui, track, knob, slider)) kui_update(ui, NULL, 0.0f, size, size);
    kui_draw(ui);
    harness_cursor = kui_cursor_name(kui_get_cursor(ui));
}

/* ---- the immediate demo: the app's state, and the UI made from it each frame ---- */

static kui * im;
static int im_rows_n = 24;
static int im_selected;
static kvg_bool im_menu_open;
static kvg_bool im_details_open;
static float im_slider = 0.35f;
static kui_el im_track, im_knob;
static char im_status[96] = "Hover, click, scroll the list, Tab through the buttons and rows";

static void im_build(void)
{
    kui_begin(im, 0);

    kui_open(im, "box", "header", "panel header");
    kui_text(im, NULL, "title", "kui demo");
    kui_leaf(im, "box", NULL, "spacer");
    if (kui_button(im, "add", "primary", "Add row") && im_rows_n < 200)
    {
        im_rows_n++;
        snprintf(im_status, sizeof(im_status), "Added row %d", im_rows_n);
    }
    if (kui_button(im, "menu", NULL, "Menu"))
    {
        im_menu_open = !im_menu_open;
        snprintf(im_status, sizeof(im_status), "%s the menu", im_menu_open ? "Opened" : "Closed");
    }
    if (im_menu_open)
    {
        kui_open(im, "box", "menu-panel", "panel menu");
        static const char * const items[] = { "Open", "Duplicate", "Delete" };
        for (int i = 0; i < 3; i++)
        {
            if (!kui_button(im, items[i], NULL, items[i])) continue;
            im_menu_open = kvg_false;
            snprintf(im_status, sizeof(im_status), "Chose %s", items[i]);
        }
        kui_close(im);
    }
    kui_close(im);

    kui_open(im, "box", "body", "body");
    kui_open(im, "box", "list-panel", "panel list-panel");
    kui_open(im, "scroll", "list", NULL);
    for (int i = 0; i < im_rows_n; i++)
    {
        char label[96];
        snprintf(label, sizeof(label), "Row %d: %s and %s", i + 1, words[i % 10], words[(i * 7 + 3) % 10]);
        const kvg_bool selected = i + 1 == im_selected;
        const char * const classes = (i & 1) ? (selected ? "row odd selected" : "row odd") : (selected ? "row selected" : "row");
        kui_index(im, (kvg_u32)i);
        const int clicks = kui_button(im, "row", classes, label);
        if (clicks == 0) continue;
        im_selected = i + 1;
        snprintf(im_status, sizeof(im_status), "Selected row %d%s", im_selected, clicks > 1 ? " (a double click)" : "");
    }
    kui_close(im);
    kui_close(im);
    kui_open(im, "box", "side", "panel side");
    kui_text(im, NULL, "heading", "Styles, then layout");
    kui_text(im, NULL, "paragraph", paragraph);
    im_track = kui_open(im, "box", "track", "track");
    im_knob = kui_leaf(im, "box", "knob", "knob");
    kui_draggable(im, kvg_true);
    layz_point moved;
    if (kui_dragged(im, im_knob, &moved)) im_slider = slide(im, im_track, im_knob, im_slider, moved.x);
    char style[48];
    const layz_bounds t = kui_bounds(im, im_track), k = kui_bounds(im, im_knob);
    const float room = (t.max.x - t.min.x) - (k.max.x - k.min.x);
    snprintf(style, sizeof(style), "left: %.1fpx", room > 0.0f ? im_slider * room : 0.0f);
    kui_style(im, style);
    kui_close(im);
    char value[32];
    snprintf(value, sizeof(value), "Value: %d%%", (int)(im_slider * 100.0f + 0.5f));
    kui_text(im, "value", "value", value);
    kui_open(im, "box", "details", "details");
    if (kui_button(im, "toggle", NULL, im_details_open ? "Hide details" : "Show details"))
    {
        im_details_open = !im_details_open;
        kui_set_text(im, kui_last(im), im_details_open ? "Hide details" : "Show details");
    }
    kui_open(im, "box", "wrap", im_details_open ? "details-wrap" : "details-wrap closed");
    kui_text(im, "body", "details-body", details);
    kui_close(im);
    kui_close(im);
    kui_close(im);
    kui_close(im);

    kui_text(im, "status", "status", im_status);
    kui_end(im);
}

void scene_kui_immediate(const float t)
{
    static float last;
    if (im == NULL)
    {
        if (!harness_open_sans() || kui_init(&im, NULL) != kui_ok || kui_add_rules(im, kui_demo_sheet) != kui_ok) return;
        last = t;
    }
    const float dt = t - last;
    last = t;
    im_build();
    layz_key keys[32];
    const layz_input in = input_of(keys);
    const float size = (float)HARNESS_SIZE;
    kui_update(im, &in, dt > 0.0f ? dt : 0.0f, size, size);
    if (place_knob(im, im_track, im_knob, im_slider)) kui_update(im, NULL, 0.0f, size, size);
    kui_draw(im);
    harness_cursor = kui_cursor_name(kui_get_cursor(im));
}
