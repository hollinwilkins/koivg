// layz.h's demo: a UI laid out by layz (hw's layout library) and drawn with
// koivg, its text by scripz. A header with buttons and a menu, a scroll list
// with a scrollbar (rows focusable: Tab, Shift+Tab, Enter), a wrapping
// paragraph and a slider, and a status line saying what happened. In a
// window it takes the mouse, the wheel and keys (harness_now); headless,
// it's its first frame.

#include "scenes.h"

#define LAYZ_IMPLEMENTATION
#include "layz.h"

#include <stdio.h>
#include <stdlib.h>

typedef enum demo_kind
{
    demo_box = 0,
    demo_button,
    demo_row,
    demo_list,
    demo_bar,
    demo_knob,
} demo_kind;

// a widget: its layz node first (handlers get the node, and it's the widget)
typedef struct demo_widget
{
    layz_node node;
    demo_kind kind;
    kvg_color fill;
    kvg_bool shadow;
    // a label's
    scripz_text * text;
    kvg_color text_color;
    // its unwrapped width (label_width's)
    float natural;
    // what it's doing (from its events)
    kvg_bool hovered, pressed, focused, selected;
    void (*clicked)(struct demo_widget * w, const layz_event * e);
} demo_widget;

#define DEMO_WIDGETS 160
static demo_widget widgets[DEMO_WIDGETS];
static int widgets_n;
static layz_api * input;
static demo_widget * root;
static demo_widget * list;
static demo_widget * menu_button;
static demo_widget * menu;
static demo_widget * track;
static demo_widget * knob;
static demo_widget * status;
static demo_widget * value_label;
static float slider = 0.35f;
static int rows_n;
static char status_text[160] = "Hover, click, scroll (wheel or scrollbar), drag the slider, Tab through the rows";
static kvg_bool status_changed = kvg_true;

static kvg_color rgba(const float r, const float g, const float b, const float a)
{
    return (kvg_color){ .c = { r, g, b, a } };
}

static void say(const char * const s)
{
    snprintf(status_text, sizeof(status_text), "%s", s);
    status_changed = kvg_true;
}

// a label's text (size px, Open Sans) built again
static kvg_bool set_text(demo_widget * const w, const float size, const char * const s)
{
    if (w->text == KVG_NULL && scripz_text_init_alloc(&w->text, 64 * 1024, &mems_system_allocator) != scripz_ok) return kvg_false;
    scripz_text_reset(w->text);
    scripz_api * const sz = kvg_get_text_builder();
    scripz_begin(sz, w->text);
    scripz_set_family(sz, "Open Sans");
    scripz_set_size(sz, size);
    scripz_write(sz, s);
    return scripz_end(sz) == scripz_ok;
}

// a label: its longest word and unwrapped width, and its height wrapped
static void label_width(const layz_node * const n, void * const userdata, float * const min, float * const width)
{
    (void)userdata;
    scripz_text * const text = ((const demo_widget *)n)->text;
    float h;
    scripz_text_flow(text, 1.0f);
    scripz_text_measure(text, min, &h);
    scripz_text_flow(text, 1.0e6f);
    scripz_text_measure(text, width, &h);
    ((demo_widget *)n)->natural = *width;
}

static float label_height(const layz_node * const n, void * const userdata, const float width)
{
    (void)userdata;
    scripz_text * const text = ((const demo_widget *)n)->text;
    float w, h;
    // (at its natural width, unwrapped: scripz wraps a hair before it)
    scripz_text_flow(text, width >= ((const demo_widget *)n)->natural ? 1.0e6f : width);
    scripz_text_measure(text, &w, &h);
    return h;
}

static void handle(layz_node * node, void * userdata, const layz_event * event);

static const layz_node_vtable box_kind = { .kind = 1, .handle_event = handle };
static const layz_node_vtable label_kind = { .kind = 2, .measure_width = label_width, .measure_height = label_height, .handle_event = handle };

static demo_widget * widget(const demo_kind kind, const kvg_color fill)
{
    if (widgets_n >= DEMO_WIDGETS) return KVG_NULL;
    demo_widget * const w = &widgets[widgets_n];
    layz_node_init(&w->node, &box_kind);
    w->node.id = (layz_u32)++widgets_n;
    w->kind = kind;
    w->fill = fill;
    return w;
}

static demo_widget * label(const float size, const char * const s, const kvg_color color)
{
    demo_widget * const w = widget(demo_box, rgba(0, 0, 0, 0));
    if (w == KVG_NULL || !set_text(w, size, s)) return KVG_NULL;
    w->node.vtable = &label_kind;
    w->text_color = color;
    return w;
}

static layz_sizing grow(void) { return (layz_sizing){ .kind = layz_sizing_grow }; }
static layz_sizing fixed(const float v) { return (layz_sizing){ .kind = layz_sizing_fixed, .value = v }; }

static void add(demo_widget * const parent, demo_widget * const child)
{
    if (parent != KVG_NULL && child != KVG_NULL) layz_append_child(&parent->node, &child->node);
}

// a button: a padded box with a label, clicked on a click
static demo_widget * button(const char * const s, const kvg_color fill, void (*clicked)(demo_widget *, const layz_event *))
{
    demo_widget * const b = widget(demo_button, fill);
    if (b == KVG_NULL) return KVG_NULL;
    b->node.padding = (layz_padding){ 16, 10, 16, 10 };
    b->node.events = layz_events_click | layz_events_hover | layz_events_tap;
    b->clicked = clicked;
    add(b, label(20.0f, s, rgba(1, 1, 1, 1)));
    return b;
}

static void clicked_add(demo_widget * const w, const layz_event * const e);
static void clicked_menu(demo_widget * const w, const layz_event * const e);
static void clicked_item(demo_widget * const w, const layz_event * const e);
static void clicked_row(demo_widget * const w, const layz_event * const e);

static demo_widget * row(void)
{
    char s[96];
    static const char * const words[] = { "inbox", "report", "draft", "meeting", "invoice", "travel", "notes", "budget", "design", "review" };
    snprintf(s, sizeof(s), "Row %d: %s and %s", rows_n + 1, words[rows_n % 10], words[(rows_n * 7 + 3) % 10]);
    demo_widget * const r = widget(demo_row, (rows_n & 1) ? rgba(0.95f, 0.96f, 0.98f, 1) : rgba(1, 1, 1, 1));
    if (r == KVG_NULL) return KVG_NULL;
    r->node.width = grow();
    r->node.padding = (layz_padding){ 12, 8, 12, 8 };
    r->node.events = layz_events_click | layz_events_hover | layz_events_focus | layz_events_key | layz_events_tap;
    r->clicked = clicked_row;
    add(r, label(18.0f, s, rgba(0.15f, 0.17f, 0.2f, 1)));
    rows_n++;
    return r;
}

static kvg_bool build(void)
{
    if (!harness_open_sans()) return kvg_false;
    const kvg_color panel = rgba(1, 1, 1, 1);
    root = widget(demo_box, rgba(0.92f, 0.93f, 0.95f, 1));
    root->node.width = root->node.height = grow();
    root->node.direction = layz_direction_column;
    root->node.padding = (layz_padding){ 24, 24, 24, 24 };
    root->node.gap = 16;

    // the header: a title, then its buttons at the right
    demo_widget * const header = widget(demo_box, panel);
    header->node.width = grow();
    header->node.padding = (layz_padding){ 16, 12, 16, 12 };
    header->node.gap = 12;
    header->node.align_y = layz_align_center;
    add(root, header);
    add(header, label(30.0f, "layz demo", rgba(0.1f, 0.12f, 0.16f, 1)));
    demo_widget * const spacer = widget(demo_box, rgba(0, 0, 0, 0));
    spacer->node.width = grow();
    add(header, spacer);
    add(header, button("Add row", rgba(0.2f, 0.45f, 0.85f, 1), clicked_add));
    menu_button = button("Menu", rgba(0.35f, 0.38f, 0.45f, 1), clicked_menu);
    add(header, menu_button);

    // the menu: floating under its button (shown when it's in the tree)
    menu = widget(demo_box, panel);
    menu->shadow = kvg_true;
    menu->node.direction = layz_direction_column;
    menu->node.padding = (layz_padding){ 6, 6, 6, 6 };
    menu->node.gap = 4;
    // (its floating part: kept here, as layz's parts are its user's)
    static layz_float menu_floating;
    menu_floating = (layz_float){ .kind = layz_floating_parent, .anchor = layz_anchor_top_right, .target_anchor = layz_anchor_bottom_right,
        .offset = { 0, 8 }, .order = 1 };
    menu->node.floating = &menu_floating;
    // (the menu stops clicks: its items' don't reach its button)
    menu->node.events = layz_events_click_stop;
    static const char * const items[] = { "Open", "Duplicate", "Delete" };
    for (int i = 0; i < 3; i++)
    {
        demo_widget * const item = button(items[i], rgba(0.25f, 0.28f, 0.34f, 1), clicked_item);
        if (item == KVG_NULL) return kvg_false;
        item->node.width = grow();
        add(menu, item);
    }

    // the body: the list and its scrollbar, and a panel of text and a slider
    demo_widget * const body = widget(demo_box, rgba(0, 0, 0, 0));
    body->node.width = body->node.height = grow();
    body->node.gap = 16;
    add(root, body);
    demo_widget * const list_box = widget(demo_box, panel);
    list_box->node.width = fixed(420);
    list_box->node.height = grow();
    list_box->node.padding = (layz_padding){ 4, 4, 4, 4 };
    list_box->node.gap = 4;
    add(body, list_box);
    list = widget(demo_list, rgba(0, 0, 0, 0));
    list->node.width = list->node.height = grow();
    list->node.direction = layz_direction_column;
    list->node.clip = layz_clip_y;
    list->node.gap = 2;
    list->node.events = layz_events_scroll;
    add(list_box, list);
    for (int i = 0; i < 24; i++) add(list, row());
    demo_widget * const bar = widget(demo_bar, rgba(0.9f, 0.91f, 0.93f, 1));
    bar->node.width = fixed(12);
    bar->node.height = grow();
    static layz_scrollbar list_scrollbar;
    list_scrollbar = (layz_scrollbar){ .of = &list->node, .axis = layz_direction_column, .thumb_min = 32 };
    bar->node.scrollbar = &list_scrollbar;
    add(list_box, bar);

    demo_widget * const side = widget(demo_box, panel);
    side->node.width = side->node.height = grow();
    side->node.direction = layz_direction_column;
    side->node.padding = (layz_padding){ 24, 24, 24, 24 };
    side->node.gap = 20;
    add(body, side);
    demo_widget * const heading = label(24.0f, "Layout, then input", rgba(0.1f, 0.12f, 0.16f, 1));
    add(side, heading);
    demo_widget * const paragraph = label(18.0f,
        "layz lays out a tree the app owns: fit, grow, fixed and percent sizes, padding, gaps and alignment, "
        "text measured by the app and wrapped at its width (this paragraph), clips and scrolling, and floating "
        "nodes such as the menu above. Input bubbles from the node under the pointer up through its parents: "
        "clicks, hover, the wheel, drags, taps and pinches, with momentum, focus and keys.",
        rgba(0.25f, 0.27f, 0.32f, 1));
    paragraph->node.width = grow();
    add(side, paragraph);

    // the slider: a track, its knob floating along it by the value
    track = widget(demo_box, rgba(0.86f, 0.88f, 0.92f, 1));
    track->node.width = grow();
    track->node.height = fixed(12);
    add(side, track);
    knob = widget(demo_knob, rgba(0.2f, 0.45f, 0.85f, 1));
    knob->node.width = knob->node.height = fixed(32);
    static layz_float knob_floating;
    knob_floating = (layz_float){ .kind = layz_floating_parent, .anchor = layz_anchor_left, .target_anchor = layz_anchor_left };
    knob->node.floating = &knob_floating;
    knob->node.events = layz_events_drag | layz_events_hover;
    add(track, knob);
    value_label = label(18.0f, "Value: 35%", rgba(0.25f, 0.27f, 0.32f, 1));
    add(side, value_label);

    status = label(18.0f, status_text, rgba(0.3f, 0.32f, 0.36f, 1));
    status->node.width = grow();
    add(root, status);

    layz_size size = 0;
    layz_api_init(NULL, NULL, 0, NULL, &size);
    void * const memory = malloc(size);
    return memory != NULL && layz_api_init(&input, NULL, size, memory, &size) == layz_ok;
}

static void clicked_add(demo_widget * const w, const layz_event * const e)
{
    (void)w, (void)e;
    if (widgets_n + 2 >= DEMO_WIDGETS)
    {
        say("No room for more rows");
        return;
    }
    demo_widget * const r = row();
    add(list, r);
    char s[96];
    snprintf(s, sizeof(s), "Added row %d", rows_n);
    say(s);
}

static void clicked_menu(demo_widget * const w, const layz_event * const e)
{
    (void)w, (void)e;
    if (menu->node.parent != LAYZ_NULL) layz_remove(&menu->node);
    else add(menu_button, menu);
    say(menu->node.parent != LAYZ_NULL ? "Opened the menu" : "Closed the menu");
}

static void clicked_item(demo_widget * const w, const layz_event * const e)
{
    (void)e;
    char s[96];
    float width, height;
    scripz_text_measure(((demo_widget *)w->node.first_child)->text, &width, &height);
    snprintf(s, sizeof(s), "Chose a menu item (%.0f px wide)", width);
    layz_remove(&menu->node);
    say(s);
}

static void clicked_row(demo_widget * const w, const layz_event * const e)
{
    for (layz_node * n = list->node.first_child; n != LAYZ_NULL; n = n->next) ((demo_widget *)n)->selected = kvg_false;
    w->selected = kvg_true;
    char s[96];
    snprintf(s, sizeof(s), "Selected row %u%s", (unsigned)(w - widgets), e != NULL && e->clicks > 1 ? " (a double click)" : "");
    say(s);
}

static void handle(layz_node * const node, void * const userdata, const layz_event * const event)
{
    (void)userdata;
    demo_widget * const w = (demo_widget *)node;
    switch (event->kind)
    {
        case layz_event_enter: w->hovered = kvg_true; break;
        case layz_event_leave: w->hovered = kvg_false; break;
        case layz_event_press: w->pressed = kvg_true; break;
        case layz_event_release:
        case layz_event_cancel: w->pressed = kvg_false; break;
        case layz_event_click:
        case layz_event_tap:
            if (w->clicked != NULL) w->clicked(w, event);
            break;
        case layz_event_focus: w->focused = kvg_true; break;
        case layz_event_blur: w->focused = kvg_false; break;
        case layz_event_key:
            // Enter or Space on a focused row selects it
            if ((event->key == 257u || event->key == 32u) && event->action == layz_key_press && w->clicked != NULL) w->clicked(w, NULL);
            break;
        case layz_event_scroll:
            node->scroll.x += event->delta.x;
            node->scroll.y += event->delta.y;
            layz_clamp_scroll(node);
            break;
        case layz_event_drag:
        {
            const float room = (track->node.bounds.max.x - track->node.bounds.min.x) - (knob->node.bounds.max.x - knob->node.bounds.min.x);
            if (room > 0.0f) slider += event->delta.x / room;
            slider = slider < 0.0f ? 0.0f : slider > 1.0f ? 1.0f : slider;
            w->pressed = event->phase != layz_phase_end;
            char s[32];
            snprintf(s, sizeof(s), "Value: %d%%", (int)(slider * 100.0f + 0.5f));
            set_text(value_label, 18.0f, s);
        } break;
        default: break;
    }
}

// a widget's fill as its state shows it
static kvg_color shade(const demo_widget * const w)
{
    kvg_color c = w->fill;
    if (w->selected) c = rgba(0.82f, 0.88f, 0.98f, 1);
    const float k = w->pressed ? 0.8f : w->hovered && w->kind != demo_box ? 0.92f : 1.0f;
    if (w->kind == demo_row && w->hovered && !w->selected) c = rgba(0.9f, 0.93f, 0.98f, 1);
    else for (int i = 0; i < 3; i++) c.c[i] *= k;
    return c;
}

static void outline(const layz_bounds b, const float t)
{
    kvg_draw_rect(b.min.x, b.min.y, b.max.x - b.min.x, t);
    kvg_draw_rect(b.min.x, b.max.y - t, b.max.x - b.min.x, t);
    kvg_draw_rect(b.min.x, b.min.y, t, b.max.y - b.min.y);
    kvg_draw_rect(b.max.x - t, b.min.y, t, b.max.y - b.min.y);
}

static void draw(void)
{
    kvg_set_fill(kvg_fill_non_zero);
    layz_iter it;
    layz_iter_init(&it, &root->node);
    for (layz_node * n; (n = layz_iter_next(&it)) != NULL;)
    {
        const demo_widget * const w = (const demo_widget *)n;
        const layz_bounds b = n->bounds, v = n->visible;
        if (!(v.max.x > v.min.x) || !(v.max.y > v.min.y)) continue;
        if (w->shadow)
        {
            kvg_set_fill_color(rgba(0, 0, 0, 0.25f));
            kvg_draw_blur(&(kvg_blur){
                .rect = { { b.min.x, b.min.y + 6.0f }, { b.max.x, b.max.y + 6.0f } },
                .radii = { 8.0f, 8.0f, 8.0f, 8.0f }, .stddev = 10.0f,
            });
        }
        kvg_clip_rect(v.min.x, v.min.y, v.max.x - v.min.x, v.max.y - v.min.y);
        const kvg_color c = shade(w);
        if (c.c[3] > 0.0f)
        {
            kvg_set_fill_color(c);
            kvg_draw_rect(b.min.x, b.min.y, b.max.x - b.min.x, b.max.y - b.min.y);
        }
        if (w->kind == demo_bar)
        {
            const layz_bounds thumb = layz_scrollbar_thumb(n);
            kvg_set_fill_color(rgba(0.6f, 0.63f, 0.7f, 1));
            kvg_draw_rect(thumb.min.x + 2.0f, thumb.min.y, thumb.max.x - thumb.min.x - 4.0f, thumb.max.y - thumb.min.y);
        }
        if (w->focused)
        {
            kvg_set_fill_color(rgba(0.2f, 0.45f, 0.85f, 1));
            outline(b, 2.0f);
        }
        if (w->text != KVG_NULL)
        {
            kvg_set_fill_color(w->text_color);
            kvg_draw_text(w->text, b.min.x, b.min.y, kvg_anchor_top_left, scripz_align_left);
        }
        kvg_pop_clip();
    }
}

void scene_layz_demo(const float t)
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
    if (status_changed)
    {
        set_text(status, 18.0f, status_text);
        status_changed = kvg_false;
    }

    // laid out, the input applied to it, laid out again (scroll, menus and
    // rows changed) and drawn
    const float size = (float)HARNESS_SIZE;
    layz_layout(&root->node, size, size, NULL);
    knob->node.floating->offset.x = slider * ((track->node.bounds.max.x - track->node.bounds.min.x) - 32.0f);
    layz_key keys[32];
    for (int i = 0; i < harness_now.keys_n && i < 32; i++)
    {
        const harness_key * const k = &harness_now.keys[i];
        keys[i] = (layz_key){ k->key, k->mods, k->action, k->codepoint };
    }
    const layz_input in = {
        .mouse = { harness_now.mouse_x, harness_now.mouse_y },
        .buttons = harness_now.buttons,
        .wheel = { harness_now.wheel_x, harness_now.wheel_y },
        .keys = keys,
        .keys_n = (layz_u32)(harness_now.keys_n < 32 ? harness_now.keys_n : 32),
    };
    layz_update(input, &root->node, &in, dt > 0.0f ? dt : 0.0f, NULL);
    if (status_changed)
    {
        set_text(status, 18.0f, status_text);
        status_changed = kvg_false;
    }
    layz_layout(&root->node, size, size, NULL);
    knob->node.floating->offset.x = slider * ((track->node.bounds.max.x - track->node.bounds.min.x) - 32.0f);
    layz_layout(&root->node, size, size, NULL);
    draw();
}
