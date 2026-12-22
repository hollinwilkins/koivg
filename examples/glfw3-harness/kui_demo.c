// kui.h's demo: layz_demo's UI built with kui's elements and a style sheet.
// A header with buttons and a menu, a scroll list (rows focusable: Tab,
// Shift+Tab, Enter), a side panel of wrapping text, and a status line.

#include "scenes.h"

#define KUI_IMPLEMENTATION
#include "kui.h"

#include <stdio.h>

static const char sheet[] =
    ":root {"
    "  --accent: #2f6fd9; --ink: #1a1f29; --muted: #4a5160; --panel: #ffffff;"
    "  background: #ebedf2; color: var(--ink); font-family: 'Open Sans'; font-size: 18px;"
    "  flex-direction: column; padding: 24px; gap: 16px;"
    "}"
    ".panel { background: var(--panel); border-radius: 10px; box-shadow: 0px 2px 8px rgba(0, 0, 0, 0.12); }"
    ".header { width: grow; padding: 12px 16px; gap: 12px; align-items: center; }"
    ".title { font-size: 30px; }"
    ".spacer { width: grow; }"
    "button { color: white; font-size: 20px; padding: 10px 16px; background: #59606f; border-radius: 8px; }"
    "button:hover { background: #4b515e; }"
    "button:active { background: #3a3f49; }"
    "button.primary { background: var(--accent); }"
    "button.primary:hover { background: #2861c0; }"
    "button.primary:active { background: #1f4f9e; }"
    ".menu { position: absolute; right: 16px; top: 64px; z-index: 1; flex-direction: column; padding: 6px; gap: 4px;"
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
    ".status { width: grow; color: #4d525c; }";

static kui * ui;
static kui_el list, menu, status;
static kui_el rows[200];
static int rows_n;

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
    static const char * const words[] = { "inbox", "report", "draft", "meeting", "invoice", "travel", "notes", "budget", "design", "review" };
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

static kui_el add(const kui_el parent, const char * const tag, const char * const classes, const char * const text)
{
    const kui_el el = kui_create(ui, tag);
    if (classes != NULL) kui_set_attr(ui, el, "class", classes);
    if (text != NULL) kui_set_text(ui, el, text);
    kui_append(ui, parent, el);
    return el;
}

static kvg_bool build(void)
{
    if (!harness_open_sans() || kui_init(&ui, NULL) != kui_ok) return kvg_false;
    if (kui_add_rules(ui, sheet) != kui_ok) return kvg_false;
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
    add(side, "text", "paragraph",
        "kui keeps a tree of elements, like a small DOM: tags, ids, classes and state (hover, active, focus, disabled), "
        "styled by a CSS-like sheet with specificity, inheritance and variables. layz lays it out (this paragraph wraps "
        "at its width) and takes the input; koivg draws it, the rounded corners, borders and shadows as blurs.");

    status = add(root, "text", "status", "Hover, click, scroll the list, Tab through the buttons and rows");
    return kvg_true;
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
    const int keys_n = harness_now.keys_n < 32 ? harness_now.keys_n : 32;
    for (int i = 0; i < keys_n; i++)
    {
        const harness_key * const k = &harness_now.keys[i];
        keys[i] = (layz_key){ k->key, (k->mods & 1u) != 0u ? LAYZ_MOD_SHIFT : 0u, k->action, k->codepoint };
    }
    const layz_input in = {
        .mouse = { harness_now.mouse_x, harness_now.mouse_y },
        .buttons = harness_now.buttons,
        .wheel = { harness_now.wheel_x, harness_now.wheel_y },
        .keys = keys,
        .keys_n = (layz_u32)keys_n,
    };
    const float size = (float)HARNESS_SIZE;
    kui_update(ui, &in, dt > 0.0f ? dt : 0.0f, size, size);
    kui_draw(ui);
}
