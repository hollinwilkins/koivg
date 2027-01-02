#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "unity.h"
#include "unity_internals.h"

#ifndef KOIVG_IMPLEMENTATION
#   define KOIVG_IMPLEMENTATION
#endif
#define MEMS_IMPLEMENTATION
#ifndef HWDS_IMPLEMENTATION
#   define HWDS_IMPLEMENTATION
#endif
#define HWRP_IMPLEMENTATION
#define WINDZ_IMPLEMENTATION
#define SCRIPZ_IMPLEMENTATION
#define KB_TEXT_SHAPE_IMPLEMENTATION
#define HWOTF_IMPLEMENTATION
#define HWOTF_WRITER
#define LAYZ_IMPLEMENTATION
#define KUI_IMPLEMENTATION
#define ANIMZ_IMPLEMENTATION

#include "koivg.h"
#include "layz.h"
#include "kui.h"
#define KUILAYOUT_IMPLEMENTATION
#include "kuilayout.h"

// kui without a koivg api: elements without text (styles, layout, input)

static kui * ui;

void setUp(void)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_init(&ui, NULL));
}

static kvg_api * shaping;
static void stop_shaping(kvg_api * api);

void tearDown(void)
{
    if (shaping != NULL) stop_shaping(shaping);
    kui_deinit(ui);
    ui = NULL;
}

static kui_el add(const kui_el parent, const char * const tag, const char * const classes)
{
    const kui_el el = kui_create(ui, tag);
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, el);
    if (classes != NULL) TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_attr(ui, el, "class", classes));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_append(ui, parent, el));
    return el;
}

static const kui__style * style_of(const kui_el el)
{
    return &kui__get(ui, el)->style;
}

static float width_of(const kui_el el)
{
    const layz_bounds b = kui_bounds(ui, el);
    return b.max.x - b.min.x;
}

static void update(const layz_input * const input)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, input, 1.0f / 60.0f, 400.0f, 300.0f));
}

// (a node's transform part, or one all 0 when it has none)
static const layz_transform * tf_of(const layz_node * const n)
{
    static const layz_transform none;
    return n->transform != NULL ? n->transform : &none;
}

// (an element's box from its parent's top left)
static void check_in(const kui_el parent, const kui_el el, const float x, const float y, const float w, const float h)
{
    const layz_bounds p = kui_bounds(ui, parent), b = kui_bounds(ui, el);
    TEST_ASSERT_EQUAL_FLOAT(x, b.min.x - p.min.x);
    TEST_ASSERT_EQUAL_FLOAT(y, b.min.y - p.min.y);
    TEST_ASSERT_EQUAL_FLOAT(w, b.max.x - b.min.x);
    TEST_ASSERT_EQUAL_FLOAT(h, b.max.y - b.min.y);
}

// display: -kui-anchor: each child by its rect (-kui-anchor-min and -max,
// -kui-pivot: fractions or percents; -kui-offset-min and -max: pixels; one
// value both axes'; each also without -kui-, and display: anchor), in the
// content box; none: its top left, its own size;
// its own size by its padding (fit); a rect in a flex parent: nothing
static void test_anchor_layout(void)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui,
        ".panel { display: -kui-anchor; width: 200px; height: 100px; padding: 10px; }"
        ".fill { -kui-anchor-max: 1 1; -kui-offset-min: 5px 5px; -kui-offset-max: -5px -5px; }"
        ".corner { -kui-anchor-min: 100% 0; -kui-anchor-max: 100% 0; -kui-pivot: 1 0; -kui-offset-min: -4px 6px; width: 30px; height: 20px; }"
        ".middle { anchor-min: 50%; anchor-max: 50%; pivot: 0.5; width: 40px; height: 10px; }"
        ".bar { -kui-anchor-min: 0 1; -kui-anchor-max: 1 1; -kui-pivot: 0 1; height: 8px; }"
        ".plain { width: 12px; height: 12px; }"
        ".small { display: anchor; padding: 3px; }"
        ".row { width: 100px; height: 20px; }"));
    const kui_el panel = add(kui_root(ui), "box", "panel");
    const kui_el fill = add(panel, "box", "fill");
    const kui_el corner = add(panel, "box", "corner");
    const kui_el middle = add(panel, "box", "middle");
    const kui_el bar = add(panel, "box", "bar");
    const kui_el plain = add(panel, "box", "plain");
    const kui_el small = add(kui_root(ui), "box", "small");
    const kui_el inside = add(small, "box", "fill");
    const kui_el row = add(kui_root(ui), "box", "row");
    const kui_el flexed = add(row, "box", "corner");
    update(NULL);
    TEST_ASSERT_EQUAL_UINT32(layz_layout_anchor, kui__get(ui, panel)->node.mode);
    check_in(panel, fill, 15, 15, 170, 70);
    check_in(panel, corner, 156, 16, 30, 20);
    check_in(panel, middle, 80, 45, 40, 10);
    check_in(panel, bar, 10, 82, 180, 8);
    check_in(panel, plain, 10, 10, 12, 12);
    // (fit: its padding alone; its child stretched over its 0 by 0, less
    // its offsets: nothing, at its offset_min)
    check_in(small, small, 0, 0, 6, 6);
    check_in(small, inside, 8, 8, 0, 0);
    // (in a row: flexed, its rect not read)
    check_in(row, flexed, 0, 0, 30, 20);
    TEST_ASSERT_EQUAL_UINT32(layz_layout_flex, kui__get(ui, row)->node.mode);
    // the panel a column (its children not restyled): flexed, their rects
    // kept for when it's an anchor parent again
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_style(ui, panel, "display: flex; flex-direction: column"));
    update(NULL);
    TEST_ASSERT_EQUAL_UINT32(layz_layout_flex, kui__get(ui, panel)->node.mode);
    check_in(panel, fill, 10, 10, 0, 0);
    check_in(panel, corner, 10, 10, 30, 20);
    check_in(panel, middle, 10, 30, 40, 10);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_style(ui, panel, ""));
    update(NULL);
    check_in(panel, corner, 156, 16, 30, 20);
}

static void test_layout_properties(void)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui,
        ".bar { flex-direction: row; padding: 10px 20px; gap: 5px; height: 50px; }"
        ".a { width: 30px; height: grow; }"
        ".b { width: grow; }"
        ".c { width: 50%; }"));
    const kui_el bar = add(kui_root(ui), "box", "bar");
    const kui_el a = add(bar, "box", "a"), b = add(bar, "box", "b");
    kui_set_style(ui, bar, "width: 200px");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(200.0f, width_of(bar));
    TEST_ASSERT_EQUAL_FLOAT(30.0f, width_of(a));
    // 200 - 40 padding - 30 - 5 gap
    TEST_ASSERT_EQUAL_FLOAT(125.0f, width_of(b));
    TEST_ASSERT_EQUAL_FLOAT(30.0f, kui_bounds(ui, a).max.y - kui_bounds(ui, a).min.y);
    TEST_ASSERT_EQUAL_FLOAT(20.0f, kui_bounds(ui, a).min.x);
    TEST_ASSERT_EQUAL_FLOAT(10.0f, kui_bounds(ui, a).min.y);

    const kui_el c = add(bar, "box", "c");
    kui_set_style(ui, b, "display: none");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(80.0f, width_of(c));
}

static void test_cascade(void)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui,
        "box { background: red; } "
        ".x { background: #00ff00; } "
        "box { background: blue; } "
        "#only { color: #fff; } "
        ".x.y { border: 2px #000; }"));
    const kui_el el = add(kui_root(ui), "box", "x");
    update(NULL);
    // a class beats a later tag
    TEST_ASSERT_EQUAL_FLOAT(1.0f, style_of(el)->background.c[1]);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, style_of(el)->border_width);

    kui_add_class(ui, el, "y");
    kui_set_id(ui, el, "only");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(2.0f, style_of(el)->border_width);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, style_of(el)->color.c[0]);
    TEST_ASSERT_EQUAL_UINT32(el, kui_find(ui, "only"));

    // inline last
    kui_set_style(ui, el, "background: rgba(0, 0, 255, 0.5)");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, style_of(el)->background.c[2]);
    TEST_ASSERT_EQUAL_FLOAT(0.5f, style_of(el)->background.c[3]);

    kui_remove_class(ui, el, "x");
    kui_set_style(ui, el, NULL);
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, style_of(el)->background.c[2]);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, style_of(el)->background.c[3]);
}

// scrollbar-color inherited, as CSS's is: a scroller's its ancestor's where it sets none, its own over it
static void test_scrollbar_color_inherits(void)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui, ".outer { scrollbar-color: #ff0000; } .own { scrollbar-color: #0000ff; }"));
    const kui_el outer = add(kui_root(ui), "box", "outer");
    const kui_el mid = add(outer, "box", NULL);
    const kui_el inner = add(mid, "box", NULL);
    const kui_el own = add(mid, "box", "own");
    const kui_el none = add(kui_root(ui), "box", NULL);
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, style_of(inner)->scrollbar_color.c[0]);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, style_of(inner)->scrollbar_color.c[3]);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, style_of(own)->scrollbar_color.c[0]);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, style_of(own)->scrollbar_color.c[2]);
    // (none set above it: the default, dark)
    TEST_ASSERT_EQUAL_FLOAT(0.35f, style_of(none)->scrollbar_color.c[3]);
}

// CSS's color(): sRGB's and Display P3's, encoded or linear, past [0, 1] kept (P3's as sRGB's primaries)
static void test_color_function(void)
{
    const kui_el el = add(kui_root(ui), "box", NULL);
    kui_set_style(ui, el, "background: color(srgb-linear 2 0.5 0.25 / 0.75)");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(2.0f, style_of(el)->background.c[0]);
    TEST_ASSERT_EQUAL_FLOAT(0.5f, style_of(el)->background.c[1]);
    TEST_ASSERT_EQUAL_FLOAT(0.25f, style_of(el)->background.c[2]);
    TEST_ASSERT_EQUAL_FLOAT(0.75f, style_of(el)->background.c[3]);
    kui_set_style(ui, el, "background: color(srgb 100% 0 0.2)");
    update(NULL);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, kvg_color_srgba(1, 0, 0.2f, 1).c[2], style_of(el)->background.c[2]);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, style_of(el)->background.c[3]);
    // (P3's red: past sRGB's, its green and blue below 0)
    kui_set_style(ui, el, "background: color(display-p3-linear 1 0 0)");
    update(NULL);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 1.2249402f, style_of(el)->background.c[0]);
    TEST_ASSERT_TRUE(style_of(el)->background.c[1] < 0 && style_of(el)->background.c[2] < 0);
    kui_set_style(ui, el, "background: color(display-p3 1 1 1)");
    update(NULL);
    for (int i = 0; i < 3; i++) TEST_ASSERT_FLOAT_WITHIN(1e-5f, 1.0f, style_of(el)->background.c[i]);
}

static void test_selectors_and_inheritance(void)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui,
        ".panel { color: #ff0000; font-size: 20px; opacity: 0.5; } "
        ".panel > .item { background: white; } "
        ".panel .deep, .other { border-radius: 4px; }"));
    const kui_el panel = add(kui_root(ui), "box", "panel");
    const kui_el item = add(panel, "box", "item");
    const kui_el inner = add(item, "box", "item deep");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, style_of(item)->background.c[3]);
    // not a child of .panel
    TEST_ASSERT_EQUAL_FLOAT(0.0f, style_of(inner)->background.c[3]);
    TEST_ASSERT_EQUAL_FLOAT(4.0f, style_of(inner)->radii[2]);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, style_of(inner)->color.c[0]);
    TEST_ASSERT_EQUAL_FLOAT(20.0f, style_of(inner)->font_size);
    // its own 1, with its parents' as it's drawn
    TEST_ASSERT_EQUAL_FLOAT(1.0f, style_of(inner)->opacity);
    TEST_ASSERT_EQUAL_FLOAT(0.5f, kui__get(ui, inner)->alpha);

    // moved out: restyled
    kui_remove(ui, inner);
    kui_append(ui, kui_root(ui), inner);
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, style_of(inner)->radii[2]);
    TEST_ASSERT_EQUAL_FLOAT(16.0f, style_of(inner)->font_size);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, kui__get(ui, inner)->alpha);
}

static void test_vars_and_c_rules(void)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui, ":root { --accent: #0000ff; --pad: 7px; } .v { background: var(--accent); padding: var(--pad); }"));
    const kui_decl decls[] = {
        { kui_prop_width, KUI_PX(64) },
        { kui_prop_border_color, KUI_VAR("accent") },
        { kui_prop_border_width, KUI_PX(1) },
    };
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rule(ui, ".v", decls, 3));
    const kui_el el = add(kui_root(ui), "box", "v");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, style_of(el)->background.c[2]);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, style_of(el)->border_color.c[2]);
    TEST_ASSERT_EQUAL_FLOAT(7.0f, kui__get(ui, el)->node.padding.left);
    TEST_ASSERT_EQUAL_FLOAT(64.0f, width_of(el));

    // a variable changed: everything restyled
    kui_add_rules(ui, ":root { --accent: #ff0000; }");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, style_of(el)->background.c[0]);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, style_of(el)->background.c[2]);
}

static void test_absolute(void)
{
    kui_add_rules(ui, ".box { width: 100px; height: 100px; } .pin { position: absolute; right: 10px; bottom: 5px; width: 20px; height: 20px; z-index: 2; }");
    const kui_el box = add(kui_root(ui), "box", "box");
    add(box, "box", "box");
    const kui_el pin = add(box, "box", "pin");
    update(NULL);
    const layz_bounds b = kui_bounds(ui, pin);
    TEST_ASSERT_EQUAL_FLOAT(70.0f, b.min.x);
    TEST_ASSERT_EQUAL_FLOAT(75.0f, b.min.y);
    TEST_ASSERT_EQUAL_INT(2, kui__get(ui, pin)->node.floating->order);
}

// an element's optional parts taken from kui's pools only as it needs them
// (and its node pointed at them), kept as its style changes, given back as
// it's destroyed: the next to need one gets it
static void test_part_pools(void)
{
    const kui_el plain = add(kui_root(ui), "box", NULL);
    const kui_el parts = add(kui_root(ui), "box", NULL);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_style(ui, parts, "display: grid; anchor-min: 0.5; grid-column: 2; transform: rotate(10deg); "
        "position: absolute; z-index: 3; overflow-y: scroll; height: 20px"));
    update(NULL);
    const kui__element * const p = kui__get(ui, plain), * const e = kui__get(ui, parts);
    TEST_ASSERT_NULL(p->cell);
    TEST_ASSERT_NULL(p->rect);
    TEST_ASSERT_NULL(p->transform);
    TEST_ASSERT_NULL(p->floating);
    TEST_ASSERT_NULL(p->bar);
    TEST_ASSERT_NULL(p->grid);
    TEST_ASSERT_NULL(p->node.cell);
    TEST_ASSERT_NULL(p->node.rect);
    TEST_ASSERT_NULL(p->node.transform);
    TEST_ASSERT_NULL(p->node.floating);
    TEST_ASSERT_TRUE(e->node.cell == e->cell && e->cell != NULL && e->cell->column == 2);
    TEST_ASSERT_TRUE(e->node.rect == e->rect && e->rect != NULL && e->rect->anchor_min.x == 0.5f);
    TEST_ASSERT_TRUE(e->node.transform == e->transform && e->transform != NULL && e->transform->transformed);
    TEST_ASSERT_TRUE(e->node.floating == e->floating && e->floating != NULL && e->floating->order == 3);
    TEST_ASSERT_TRUE(e->bar != NULL && e->bar->node.parent == &e->node && e->bar->floating.order == 3);
    TEST_ASSERT_TRUE(e->node.grid == &e->grid->g);
    // (its style gone: its node off them, its parts kept)
    const layz_cell * const cell = e->cell;
    const layz_rect * const rect = e->rect;
    const layz_transform * const transform = e->transform;
    const layz_float * const floating = e->floating;
    const kui__bar * const bar = e->bar;
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_style(ui, parts, ""));
    update(NULL);
    TEST_ASSERT_TRUE(e->cell == cell && e->rect == rect && e->transform == transform && e->floating == floating && e->bar == bar);
    TEST_ASSERT_NULL(e->node.transform);
    TEST_ASSERT_NULL(e->node.floating);
    TEST_ASSERT_NULL(e->node.grid);
    TEST_ASSERT_EQUAL_INT(0, e->cell->column);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, e->rect->anchor_min.x);
    // destroyed: the next one's its parts
    kui_destroy(ui, parts);
    const kui_el again = add(kui_root(ui), "box", NULL);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_style(ui, again, "anchor-min: 1; grid-row: 1; perspective: 300px; position: fixed"));
    update(NULL);
    const kui__element * const a = kui__get(ui, again);
    TEST_ASSERT_TRUE(a->cell == cell && a->rect == rect && a->transform == transform && a->floating == floating);
    TEST_ASSERT_EQUAL_INT(0, a->cell->column);
    TEST_ASSERT_EQUAL_INT(1, a->cell->row);
    TEST_ASSERT_EQUAL_FLOAT(300.0f, a->transform->perspective);
    TEST_ASSERT_FALSE(a->transform->transformed);
    TEST_ASSERT_TRUE(a->node.transform == a->transform);
    // (many of each: past a chunk's)
    kui_el many[300];
    for (int i = 0; i < 300; i++)
    {
        many[i] = add(kui_root(ui), "box", NULL);
        TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_style(ui, many[i], "anchor-min: 0.25; grid-column: 1; transform: scale(2); position: absolute"));
    }
    update(NULL);
    for (int i = 0; i < 300; i++)
    {
        const kui__element * const m = kui__get(ui, many[i]);
        TEST_ASSERT_TRUE(m->rect != NULL && m->rect->anchor_min.x == 0.25f && m->cell != NULL && m->cell->column == 1);
        TEST_ASSERT_TRUE(m->transform != NULL && m->transform->matrix[0] == 2.0f && m->floating != NULL);
        for (int k = 0; k < i; k += 37) TEST_ASSERT_TRUE(kui__get(ui, many[k])->transform != m->transform);
    }
    TEST_ASSERT_TRUE(ui->part_chunks.len > 4u);
}

typedef struct clicks
{
    int clicks;
    kui_el last;
} clicks;

static void on_event(kui * const u, const kui_el el, const layz_event * const event, void * const userdata)
{
    (void)u;
    clicks * const c = (clicks *)userdata;
    if (event->kind == layz_event_click)
    {
        c->clicks++;
        c->last = el;
    }
}

static void test_button_states_and_clicks(void)
{
    kui_add_rules(ui, "button { width: 100px; height: 40px; } button:hover { border-width: 3px; } button:active { border-width: 5px; }");
    const kui_el button = add(kui_root(ui), "button", NULL);
    clicks c = {0};
    kui_listen(ui, button, on_event, &c);
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, style_of(button)->border_width);

    layz_input in = { .mouse = { 50.0f, 20.0f } };
    update(&in);
    TEST_ASSERT_EQUAL_FLOAT(3.0f, style_of(button)->border_width);
    in.buttons = layz_button_left;
    update(&in);
    TEST_ASSERT_EQUAL_FLOAT(5.0f, style_of(button)->border_width);
    in.buttons = 0;
    update(&in);
    TEST_ASSERT_EQUAL_INT(1, c.clicks);
    TEST_ASSERT_EQUAL_UINT32(button, c.last);
    TEST_ASSERT_EQUAL_FLOAT(3.0f, style_of(button)->border_width);

    // Tab to it, Enter clicks
    const layz_key keys[] = { { .key = LAYZ_KEY_TAB }, { .key = 257u } };
    in.keys = keys;
    in.keys_n = 2;
    update(&in);
    TEST_ASSERT_TRUE((kui__get(ui, button)->state & KUI__FOCUS) != 0u);
    TEST_ASSERT_EQUAL_INT(2, c.clicks);

    // disabled: no clicks
    in.keys_n = 0;
    kui_set_disabled(ui, button, kvg_true);
    in.buttons = layz_button_left;
    update(&in);
    in.buttons = 0;
    update(&in);
    TEST_ASSERT_EQUAL_INT(2, c.clicks);
    TEST_ASSERT_EQUAL_FLOAT(0.5f, style_of(button)->opacity);
}

static void test_scroll(void)
{
    kui_add_rules(ui, "scroll { height: 100px; width: 100px; flex-direction: column; } .row { height: 40px; width: grow; }");
    const kui_el list = add(kui_root(ui), "scroll", NULL);
    kui_el rows[5];
    for (int i = 0; i < 5; i++) rows[i] = add(list, "box", "row");
    update(NULL);
    layz_input in = { .mouse = { 50.0f, 50.0f }, .wheel = { 0.0f, -30.0f } };
    update(&in);
    TEST_ASSERT_EQUAL_FLOAT(-30.0f, kui_bounds(ui, rows[0]).min.y);
    in.wheel.y = -500.0f;
    update(&in);
    // 200 tall, 100 seen
    TEST_ASSERT_EQUAL_FLOAT(-100.0f, kui_bounds(ui, rows[0]).min.y);
}

static void test_handles(void)
{
    const kui_el parent = add(kui_root(ui), "box", NULL);
    const kui_el child = add(parent, "box", NULL);
    TEST_ASSERT_EQUAL_UINT32(parent, kui_parent(ui, child));
    TEST_ASSERT_EQUAL_UINT32(child, kui_first_child(ui, parent));
    // no cycles, no second parent
    TEST_ASSERT_EQUAL_UINT32(kui_error, kui_append(ui, child, parent));
    TEST_ASSERT_EQUAL_UINT32(kui_error, kui_append(ui, kui_root(ui), child));
    const kui_el first = kui_create(ui, "box");
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_insert_before(ui, child, first));
    TEST_ASSERT_EQUAL_UINT32(first, kui_first_child(ui, parent));
    TEST_ASSERT_EQUAL_UINT32(child, kui_next_sibling(ui, first));

    kui_destroy(ui, parent);
    TEST_ASSERT_EQUAL_UINT32(0u, kui_parent(ui, child));
    TEST_ASSERT_EQUAL_UINT32(kui_error, kui_set_id(ui, child, "x"));
    TEST_ASSERT_EQUAL_UINT32(kui_error, kui_set_id(ui, first, "x"));
    // a slot used again: the old handle still refused
    const kui_el again = kui_create(ui, "box");
    TEST_ASSERT_NOT_EQUAL_UINT32(child, again);
    TEST_ASSERT_NOT_EQUAL_UINT32(parent, again);
    TEST_ASSERT_NULL(kui__get(ui, parent));
    update(NULL);
}

static void test_radii(void)
{
    kui_add_rules(ui, ".a { border-radius: 1px 2px; } .b { border-radius: 1px 2px 3px; border-bottom-left-radius: 9px; } .c { border-radius: 1px 2px 3px 4px; }");
    const kui_el a = add(kui_root(ui), "box", "a"), b = add(kui_root(ui), "box", "b"), c = add(kui_root(ui), "box", "c");
    update(NULL);
    const float ea[4] = { 1, 2, 1, 2 }, eb[4] = { 1, 2, 3, 9 }, ec[4] = { 1, 2, 3, 4 };
    TEST_ASSERT_EQUAL_FLOAT_ARRAY(ea, style_of(a)->radii, 4);
    TEST_ASSERT_EQUAL_FLOAT_ARRAY(eb, style_of(b)->radii, 4);
    TEST_ASSERT_EQUAL_FLOAT_ARRAY(ec, style_of(c)->radii, 4);
}

static void test_parse_errors(void)
{
    TEST_ASSERT_EQUAL_UINT32(kui_error, kui_add_rules(ui, ".a { color: red; "));
    TEST_ASSERT_EQUAL_UINT32(kui_error, kui_add_rules(ui, ":nope { color: red; }"));
    // unknown properties and bad values skipped
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui, "/* c */ .a { colour: red; width: 1zz; height: 5px }"));
    const kui_el el = add(kui_root(ui), "box", "a");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(5.0f, kui_bounds(ui, el).max.y - kui_bounds(ui, el).min.y);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, width_of(el));
}

/* ---- immediate ---- */

static const char * const fruit[] = { "apple", "banana", "cherry", "date" };

// a list of the fruit in order (keyed by name, or unkeyed)
static void build_list(const int * const order, const int n, const kvg_bool keyed, kui_el * const out)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_begin(ui, 0));
    kui_open(ui, "box", "list", "list");
    // (ids, not text: these tests have no koivg api to shape it)
    for (int i = 0; i < n; i++)
    {
        out[i] = kui_leaf(ui, "box", keyed ? fruit[order[i]] : NULL, "item");
        kui_id(ui, fruit[order[i]]);
    }
    kui_close(ui);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_end(ui));
}

static kui_el child_at(const kui_el parent, int i)
{
    kui_el c = kui_first_child(ui, parent);
    while (i-- > 0 && c != 0u) c = kui_next_sibling(ui, c);
    return c;
}

static void test_immediate_keeps_elements(void)
{
    const int order[] = { 0, 1, 2, 3 };
    kui_el first[4], again[4];
    build_list(order, 4, kvg_true, first);
    const kui_el list = kui_parent(ui, first[0]);
    update(NULL);
    build_list(order, 4, kvg_true, again);
    TEST_ASSERT_EQUAL_UINT32_ARRAY(first, again, 4);
    TEST_ASSERT_EQUAL_UINT32(list, kui_parent(ui, again[0]));
    // unchanged: nothing to restyle
    for (int i = 0; i < 4; i++) TEST_ASSERT_FALSE(kui__get(ui, again[i])->dirty);
    TEST_ASSERT_FALSE(kui__get(ui, list)->dirty);
}

static void test_immediate_reorders_and_removes(void)
{
    const int order[] = { 0, 1, 2, 3 };
    const int shuffled[] = { 3, 1, 0 };
    kui_el first[4], again[3];
    build_list(order, 4, kvg_true, first);
    build_list(shuffled, 3, kvg_true, again);
    TEST_ASSERT_EQUAL_UINT32(first[3], again[0]);
    TEST_ASSERT_EQUAL_UINT32(first[1], again[1]);
    TEST_ASSERT_EQUAL_UINT32(first[0], again[2]);
    const kui_el list = kui_parent(ui, again[0]);
    for (int i = 0; i < 3; i++) TEST_ASSERT_EQUAL_UINT32(again[i], child_at(list, i));
    TEST_ASSERT_EQUAL_UINT32(0u, child_at(list, 3));
    // cherry's gone
    TEST_ASSERT_NULL(kui__get(ui, first[2]));
}

static void test_immediate_unkeyed_by_place(void)
{
    const int order[] = { 0, 1, 2 };
    const int fewer[] = { 2, 0 };
    kui_el first[3], again[2];
    build_list(order, 3, kvg_false, first);
    build_list(fewer, 2, kvg_false, again);
    // by place: the first two kept (their text changed), the last gone
    TEST_ASSERT_EQUAL_UINT32(first[0], again[0]);
    TEST_ASSERT_EQUAL_UINT32(first[1], again[1]);
    TEST_ASSERT_EQUAL_UINT32(again[0], kui_find(ui, "cherry"));
    TEST_ASSERT_NULL(kui__get(ui, first[2]));
}

static void test_immediate_index_and_tags(void)
{
    kui_el a[3], b[3];
    for (int frame = 0; frame < 2; frame++)
    {
        kui_begin(ui, 0);
        for (int i = 0; i < 3; i++)
        {
            // indices from the end the second time: the same elements, reversed
            const int id = frame == 0 ? i : 2 - i;
            kui_index(ui, (kvg_u32)id);
            (frame == 0 ? a : b)[i] = kui_leaf(ui, "box", "row", NULL);
        }
        kui_end(ui);
    }
    TEST_ASSERT_EQUAL_UINT32(a[2], b[0]);
    TEST_ASSERT_EQUAL_UINT32(a[0], b[2]);

    // a key's tag changed: a new element
    kui_begin(ui, 0);
    const kui_el box = kui_leaf(ui, "box", "x", NULL);
    kui_end(ui);
    kui_begin(ui, 0);
    const kui_el text = kui_leaf(ui, "text", "x", NULL);
    kui_end(ui);
    TEST_ASSERT_NOT_EQUAL_UINT32(box, text);
    TEST_ASSERT_NULL(kui__get(ui, box));
}

static void test_immediate_mixes_with_retained(void)
{
    const kui_el kept = add(kui_root(ui), "box", "retained");
    kui_begin(ui, 0);
    const kui_el made = kui_leaf(ui, "box", "made", NULL);
    kui_end(ui);
    kui_begin(ui, 0);
    kui_end(ui);
    TEST_ASSERT_NULL(kui__get(ui, made));
    TEST_ASSERT_NOT_NULL(kui__get(ui, kept));
    // and into a retained element
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_begin(ui, kept));
    const kui_el inside = kui_leaf(ui, "box", NULL, NULL);
    kui_end(ui);
    TEST_ASSERT_EQUAL_UINT32(kept, kui_parent(ui, inside));
    // unbalanced: an error, all closed
    kui_begin(ui, 0);
    kui_open(ui, "box", NULL, NULL);
    TEST_ASSERT_EQUAL_UINT32(kui_error, kui_end(ui));
    update(NULL);
}

static void test_immediate_button_and_decorators(void)
{
    kui_add_rules(ui, "button { width: 100px; height: 40px; } .big { height: 60px; }");
    layz_input in = { .mouse = { 50.0f, 20.0f } };
    int clicks = 0;
    kui_el el = 0;
    for (int frame = 0; frame < 4; frame++)
    {
        kui_begin(ui, 0);
        if (kui_button(ui, "ok", NULL, NULL)) clicks++;
        el = kui_last(ui);
        kui_style(ui, "width: 120px");
        kui_end(ui);
        in.buttons = frame == 1 ? layz_button_left : 0u;
        update(&in);
        if (frame == 0) TEST_ASSERT_TRUE(kui_hovered(ui, el));
        if (frame == 1) TEST_ASSERT_TRUE(kui_active(ui, el));
    }
    // pressed in frame 1's update, released in frame 2's: read in frame 3's build
    TEST_ASSERT_EQUAL_INT(1, clicks);
    TEST_ASSERT_EQUAL_FLOAT(120.0f, width_of(el));
    TEST_ASSERT_FALSE(kui_clicked(ui, el));

    // a double click: a click, then one of 2 (a second on from the last)
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, &in, 1.0f, 400.0f, 300.0f));
    int last = 0;
    for (int frame = 0; frame < 6; frame++)
    {
        kui_begin(ui, 0);
        const int c = kui_button(ui, "ok", NULL, NULL);
        if (c > 0) last = c;
        kui_end(ui);
        in.buttons = frame == 0 || frame == 2 ? layz_button_left : 0u;
        update(&in);
    }
    TEST_ASSERT_EQUAL_INT(2, last);

    // disabled: no clicks
    for (int frame = 0; frame < 3; frame++)
    {
        kui_begin(ui, 0);
        if (kui_button(ui, "ok", "big", NULL)) clicks++;
        kui_disabled(ui, kvg_true);
        kui_end(ui);
        in.buttons = frame == 1 ? layz_button_left : 0u;
        update(&in);
    }
    TEST_ASSERT_EQUAL_INT(1, clicks);
    TEST_ASSERT_EQUAL_FLOAT(60.0f, kui_bounds(ui, el).max.y - kui_bounds(ui, el).min.y);
    TEST_ASSERT_TRUE((kui_happened(ui, el) & (1u << layz_event_enter | 1u << layz_event_leave | 1u << layz_event_click)) == 0u);
}

static void test_positions(void)
{
    kui_add_rules(ui,
        ".box { width: 100px; height: 100px; }"
        ".below { position: absolute; top: calc(100% + 8px); right: 0; width: 30px; height: 10px; }"
        ".middle { position: absolute; left: 50%; top: 50%; translate: -50% -50%; width: 20px; height: 20px; }"
        ".corner { position: fixed; right: 5px; bottom: 5px; width: 10px; height: 10px; }");
    const kui_el box = add(kui_root(ui), "box", "box");
    kui_set_style(ui, box, "padding: 7px");
    const kui_el below = add(box, "box", "below"), middle = add(box, "box", "middle"), corner = add(box, "box", "corner");
    update(NULL);
    // under the box, at its right
    TEST_ASSERT_EQUAL_FLOAT(70.0f, kui_bounds(ui, below).min.x);
    TEST_ASSERT_EQUAL_FLOAT(108.0f, kui_bounds(ui, below).min.y);
    TEST_ASSERT_EQUAL_FLOAT(40.0f, kui_bounds(ui, middle).min.x);
    TEST_ASSERT_EQUAL_FLOAT(40.0f, kui_bounds(ui, middle).min.y);
    // the area's corner (400 by 300)
    TEST_ASSERT_EQUAL_FLOAT(385.0f, kui_bounds(ui, corner).min.x);
    TEST_ASSERT_EQUAL_FLOAT(285.0f, kui_bounds(ui, corner).min.y);
}

static void test_transitions(void)
{
    kui_add_rules(ui,
        ".t { background: #000000; opacity: 1; transition: background 1s linear, opacity 100ms; }"
        ".t.on { background: #ffffff; opacity: 0; }");
    const kui_el el = add(kui_root(ui), "box", "t");
    // styled the first time: shown at once
    update(NULL);
    TEST_ASSERT_EQUAL_UINT32(0u, kui_animating(ui));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, kui__get(ui, el)->shown.background.c[0]);

    kui_add_class(ui, el, "on");
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 0.25f, 400.0f, 300.0f));
    TEST_ASSERT_EQUAL_UINT32(1u, kui_animating(ui));
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.25f, kui__get(ui, el)->shown.background.c[0]);
    // opacity's done (100 ms)
    TEST_ASSERT_EQUAL_FLOAT(0.0f, kui__get(ui, el)->alpha);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 0.25f, 400.0f, 300.0f));
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.5f, kui__get(ui, el)->shown.background.c[0]);

    // turned back halfway: from where it's shown
    kui_remove_class(ui, el, "on");
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 0.5f, 400.0f, 300.0f));
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.25f, kui__get(ui, el)->shown.background.c[0]);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 1.0f, 400.0f, 300.0f));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, kui__get(ui, el)->shown.background.c[0]);
    TEST_ASSERT_EQUAL_UINT32(0u, kui_animating(ui));
    // a duration alone: everything, here from a var
    kui_add_rules(ui, ":root { --speed: 2s; } .u { transition: var(--speed); }");
    const kui_el u = add(kui_root(ui), "box", "u");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(2.0f, style_of(u)->transition[kui__group_radius]);
}

static void test_drag(void)
{
    kui_add_rules(ui, ".knob { width: 40px; height: 40px; } .knob:active { border-width: 2px; }");
    kui_el knob = 0;
    layz_point moved = { 0, 0 };
    float total = 0.0f;
    const float xs[] = { 20, 20, 40, 70, 70, 70 };
    const layz_button bs[] = { 0, layz_button_left, layz_button_left, layz_button_left, 0, 0 };
    for (int frame = 0; frame < 6; frame++)
    {
        kui_begin(ui, 0);
        knob = kui_leaf(ui, "box", "knob", "knob");
        kui_draggable(ui, kvg_true);
        if (kui_dragged(ui, knob, &moved)) total += moved.x;
        kui_end(ui);
        const layz_input in = { .mouse = { xs[frame], 20.0f }, .buttons = bs[frame] };
        update(&in);
        if (frame == 3) TEST_ASSERT_EQUAL_FLOAT(2.0f, style_of(knob)->border_width);
    }
    TEST_ASSERT_EQUAL_FLOAT(50.0f, total);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, style_of(knob)->border_width);
}

static void step(const float dt)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, dt, 400.0f, 300.0f));
}

static float height_of(const kui_el el)
{
    const layz_bounds b = kui_bounds(ui, el);
    return b.max.y - b.min.y;
}

static void test_size_transitions(void)
{
    kui_add_rules(ui,
        ".w { width: 100px; height: 10px; transition: width 1s linear; }"
        ".w.big { width: 200px; }"
        ".w.fit { width: auto; }");
    const kui_el el = add(kui_root(ui), "box", "w");
    step(0.0f);
    TEST_ASSERT_EQUAL_FLOAT(100.0f, width_of(el));
    kui_add_class(ui, el, "big");
    step(0.5f);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 150.0f, width_of(el));
    step(0.5f);
    TEST_ASSERT_EQUAL_FLOAT(200.0f, width_of(el));
    // to auto: no tween between kinds (as CSS)
    kui_add_class(ui, el, "fit");
    step(0.1f);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, width_of(el));
    TEST_ASSERT_EQUAL_UINT32(0u, kui_animating(ui));
}

static void test_layout_transitions(void)
{
    kui_add_rules(ui,
        ":root { flex-direction: column; }"
        ".acc { width: 100px; flex-direction: column; overflow: hidden; transition: layout 1s linear; }"
        ".body { width: 100px; height: 100px; }"
        ".below { width: 100px; height: 20px; }");
    const kui_el acc = add(kui_root(ui), "box", "acc");
    const kui_el body = add(acc, "box", "body");
    const kui_el below = add(kui_root(ui), "box", "below");
    step(0.0f);
    TEST_ASSERT_EQUAL_FLOAT(100.0f, height_of(acc));

    // closed (auto, from its content): it eases shut, what's below following
    kui_set_style(ui, body, "display: none");
    step(0.5f);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 50.0f, height_of(acc));
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 50.0f, kui_bounds(ui, below).min.y);
    TEST_ASSERT_EQUAL_UINT32(1u, kui_animating(ui));
    step(0.5f);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, height_of(acc));
    TEST_ASSERT_EQUAL_UINT32(0u, kui_animating(ui));

    // opened: its content clipped to it as it grows
    kui_set_style(ui, body, NULL);
    step(0.25f);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 25.0f, height_of(acc));
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 25.0f, kui__get(ui, body)->drawn_visible.max.y);

    // the area resized: no transition
    step(1.0f);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 0.1f, 300.0f, 300.0f));
    TEST_ASSERT_EQUAL_UINT32(0u, kui_animating(ui));
}

static void test_layout_moves(void)
{
    kui_add_rules(ui,
        ":root { flex-direction: column; }"
        ".item { width: 100px; height: 40px; transition: layout 1s linear; }"
        ".dot { width: 4px; height: 4px; }");
    const kui_el a = add(kui_root(ui), "box", "item"), b = add(kui_root(ui), "box", "item");
    const kui_el dot = add(b, "box", "dot");
    step(0.0f);
    // b moved above a: laid out there at once, drawn sliding there
    kui_remove(ui, b);
    kui_insert_before(ui, a, b);
    step(0.5f);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, kui_bounds(ui, b).min.y);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 20.0f, kui__get(ui, b)->drawn.min.y);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 20.0f, kui__get(ui, a)->drawn.min.y);
    // its child with it
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 20.0f, kui__get(ui, dot)->drawn.min.y);
    step(0.5f);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, kui__get(ui, b)->drawn.min.y);
    TEST_ASSERT_EQUAL_FLOAT(40.0f, kui__get(ui, a)->drawn.min.y);
}

static void test_layout_collapse(void)
{
    kui_add_rules(ui,
        ".wrap { width: 100px; overflow: hidden; transition: layout 1s linear; }"
        ".wrap.closed { height: 0px; }"
        ".body { width: 100px; height: 80px; }");
    const kui_el wrap = add(kui_root(ui), "box", "wrap");
    const kui_el body = add(wrap, "box", "body");
    step(0.0f);
    TEST_ASSERT_EQUAL_FLOAT(80.0f, height_of(wrap));
    // shut: its content stays, seen less as it eases to 0
    kui_add_class(ui, wrap, "closed");
    step(0.25f);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 60.0f, height_of(wrap));
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 60.0f, kui__get(ui, body)->drawn_visible.max.y);
    step(0.75f);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, height_of(wrap));
    TEST_ASSERT_FALSE(kui__get(ui, body)->drawn_visible.max.y > kui__get(ui, body)->drawn_visible.min.y);
    // open again, from 0
    kui_remove_class(ui, wrap, "closed");
    step(0.5f);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 40.0f, height_of(wrap));
}

static void test_eases_and_animz(void)
{
    kui_add_rules(ui,
        ".e { transition: background 1s ease-in-out, opacity 1s back-out, border-width 1s; }"
        ".l { transition: layout 2s bounce-in-out; }");
    const kui_el e = add(kui_root(ui), "box", "e"), l = add(kui_root(ui), "box", "l");
    step(0.0f);
    TEST_ASSERT_EQUAL_UINT16(animz_builtin_ease_cubic_inout, style_of(e)->ease[kui__group_background]);
    TEST_ASSERT_EQUAL_UINT16(animz_builtin_ease_back_out, style_of(e)->ease[kui__group_opacity]);
    TEST_ASSERT_EQUAL_UINT16(animz_builtin_ease_cubic_out, style_of(e)->ease[kui__group_border_width]);
    TEST_ASSERT_EQUAL_UINT16(animz_builtin_ease_bounce_inout, style_of(l)->ease[kui__group_layout]);
    TEST_ASSERT_EQUAL_FLOAT(2.0f, style_of(l)->transition[kui__group_layout]);

    // the app's own tween on kui's clock
    float value = 0.0f;
    animz_u64 id;
    TEST_ASSERT_EQUAL(animz_ok, animz_run_tween(kui_animz(ui), &(animz_tween){
        .values = (float[8]){ 0, 0, 0, 0, 100, 0, 0, 0 }, .pool_id = ui->pool, .duration = 1000, .tag = (animz_u64)(mems_ptr)&value,
    }, &id));
    step(0.25f);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 25.0f, value);
}

static void test_destroyed_mid_transition(void)
{
    kui_add_rules(ui, ".t { background: #000; transition: background 1s linear; } .t.on { background: #fff; }");
    kui_el el = add(kui_root(ui), "box", "t");
    step(0.0f);
    kui_add_class(ui, el, "on");
    step(0.25f);
    TEST_ASSERT_EQUAL_UINT32(1u, kui_animating(ui));
    // its slot used again: the old tween gone, not writing into it
    kui_destroy(ui, el);
    const kui_el again = add(kui_root(ui), "box", NULL);
    step(0.25f);
    TEST_ASSERT_EQUAL_UINT32(0u, kui_animating(ui));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, kui__get(ui, again)->anim_value[kui__group_background][0]);
}

typedef struct counter_state
{
    int count;
} counter_state;

// a component: its state, and an element keyed in it
static kui_el counter(const kvg_u64 key, kvg_bool * const fresh)
{
    counter_state * const st = kui_component_begin(ui, "counter", key, sizeof(counter_state), fresh);
    TEST_ASSERT_NOT_NULL(st);
    st->count++;
    const kui_el el = kui_leaf(ui, "box", "label", NULL);
    kui_component_end(ui);
    return el;
}

static void test_components(void)
{
    kvg_bool fresh;
    kui_el a, b, a2, b2;
    kui_begin(ui, 0);
    a = counter(1, &fresh);
    TEST_ASSERT_TRUE(fresh);
    b = counter(2, &fresh);
    TEST_ASSERT_TRUE(fresh);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_end(ui));
    // (the same key "label" in each: their own elements)
    TEST_ASSERT_NOT_EQUAL_UINT32(a, b);

    kui_begin(ui, 0);
    a2 = counter(1, &fresh);
    TEST_ASSERT_FALSE(fresh);
    b2 = counter(2, &fresh);
    TEST_ASSERT_FALSE(fresh);
    kui_end(ui);
    TEST_ASSERT_EQUAL_UINT32(a, a2);
    TEST_ASSERT_EQUAL_UINT32(b, b2);

    // b not made: its state gone, made fresh when it's back
    kui_begin(ui, 0);
    counter(1, &fresh);
    kui_end(ui);
    kui_begin(ui, 0);
    counter(1, &fresh);
    TEST_ASSERT_FALSE(fresh);
    counter(2, &fresh);
    TEST_ASSERT_TRUE(fresh);
    kui_end(ui);

    // the same name and key twice: two instances
    kui_begin(ui, 0);
    counter(7, &fresh);
    TEST_ASSERT_TRUE(fresh);
    counter(7, &fresh);
    TEST_ASSERT_TRUE(fresh);
    kui_end(ui);

    // unbalanced: an error
    kui_begin(ui, 0);
    kui_component_begin(ui, "open", 0, 4, &fresh);
    TEST_ASSERT_EQUAL_UINT32(kui_error, kui_end(ui));
}

// a card: a component of two elements, one with a child and a component
// of its own (a counter)
static void card(const kvg_u64 key, const kvg_bool keep, kvg_bool * const kept)
{
    kvg_bool fresh;
    kui_component_begin(ui, "card", key, 4, &fresh);
    *kept = keep && kui_component_keep(ui);
    if (!*kept)
    {
        kui_open(ui, "box", "frame", NULL);
        kui_style(ui, "width: 100px; height: 40px");
        counter(9, &fresh);
        kui_close(ui);
        kui_leaf(ui, "box", "foot", NULL);
    }
    kui_component_end(ui);
}

// a component's elements kept, not made again: in place, after what's new
// before them, its components' state kept; not after an event in them
static void test_component_keep(void)
{
    kvg_bool kept;
    kui_begin(ui, 0);
    card(1, kvg_true, &kept);
    TEST_ASSERT_FALSE(kept);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_end(ui));
    const kui__element * const root = ui->root;
    const kui__element * const frame = root->first;
    const kui__element * const foot = frame->next;
    const kui__element * const label = frame->first;
    TEST_ASSERT_NOT_NULL(label);
    update(NULL);

    kui_begin(ui, 0);
    card(1, kvg_true, &kept);
    TEST_ASSERT_TRUE(kept);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_end(ui));
    TEST_ASSERT_EQUAL_PTR(frame, root->first);
    TEST_ASSERT_EQUAL_PTR(foot, frame->next);
    TEST_ASSERT_EQUAL_PTR(label, frame->first);
    TEST_ASSERT_TRUE(frame->alive && foot->alive && label->alive);

    // (something new before it: kept after it, in order)
    kui_begin(ui, 0);
    kui_leaf(ui, "box", "new", NULL);
    card(1, kvg_true, &kept);
    TEST_ASSERT_TRUE(kept);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_end(ui));
    TEST_ASSERT_EQUAL_PTR(frame, root->first->next);
    TEST_ASSERT_EQUAL_PTR(foot, frame->next);
    TEST_ASSERT_NULL(foot->next);
    update(NULL);

    // (made again: its counter's state as it was, not begun in the two
    // builds that kept it, not freed: begun a second time, not fresh)
    kui_begin(ui, 0);
    kui_leaf(ui, "box", "new", NULL);
    card(1, kvg_false, &kept);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_end(ui));
    const kui__instance * c = NULL;
    for (kvg_u32 i = 0; i < ui->instances_n; i++)
        if (ui->instances[i].parent != 0u) c = &ui->instances[i];
    TEST_ASSERT_NOT_NULL(c);
    TEST_ASSERT_EQUAL_INT(2, ((const counter_state *)c->state)->count);
    update(NULL);

    // (a press in it: made again)
    const layz_bounds b = kui_bounds(ui, kui__handle(ui, root->first->next));
    layz_input in = { .mouse = { 0.5f * (b.min.x + b.max.x), 0.5f * (b.min.y + b.max.y) }, .buttons = layz_button_left };
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, &in, 0.0f, 400.0f, 300.0f));
    kui_begin(ui, 0);
    kui_leaf(ui, "box", "new", NULL);
    card(1, kvg_true, &kept);
    TEST_ASSERT_FALSE(kept);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_end(ui));
}

static void test_fmt_and_headless_text(void)
{
    kui_begin(ui, 0);
    const char * const a = kui_fmt(ui, "n=%d %s", 42, "x");
    TEST_ASSERT_EQUAL_STRING("n=42 x", a);
    // (many: none moved)
    const char * strings[200];
    for (int i = 0; i < 200; i++) strings[i] = kui_fmt(ui, "%0100d", i);
    TEST_ASSERT_EQUAL_STRING("n=42 x", a);
    for (int i = 0; i < 200; i++) TEST_ASSERT_EQUAL_INT(i, atoi(strings[i]));
    const kui_el t = kui_text(ui, "t", NULL, a);
    kui_end(ui);
    // no koivg api: text kept, not shaped, and the update fine
    update(NULL);
    TEST_ASSERT_EQUAL_STRING("n=42 x", kui__get(ui, t)->text);
    TEST_ASSERT_NULL(kui__get(ui, t)->shaped);
}

/* ---- inputs ---- */

static layz_key key_of(const kvg_u32 key, const kvg_u32 mods) { return (layz_key){ .key = key, .mods = mods, .action = layz_key_press }; }
static layz_key char_of(const kvg_u32 c) { return (layz_key){ .codepoint = c, .action = layz_key_press }; }

static void type_keys(const layz_key * const keys, const kvg_u32 n)
{
    const layz_input in = { .mouse = { -10.0f, -10.0f }, .keys = keys, .keys_n = n };
    update(&in);
}

static void type_text(const char * const text)
{
    layz_key keys[64];
    kvg_u32 n = 0;
    for (const char * c = text; *c != '\0'; c++) keys[n++] = char_of((kvg_u8)*c);
    type_keys(keys, n);
}

static kui_el make_input(void)
{
    const kui_el el = add(kui_root(ui), "input", NULL);
    update(NULL);
    kui_focus(ui, el);
    update(NULL);
    TEST_ASSERT_TRUE(kui_focused(ui, el));
    return el;
}

static void test_input_typing(void)
{
    const kui_el el = make_input();
    type_text("hello");
    TEST_ASSERT_EQUAL_STRING("hello", kui_get_value(ui, el));
    TEST_ASSERT_TRUE(kui_changed(ui, el));
    kvg_u32 anchor, caret;
    kui_selection(ui, el, &anchor, &caret);
    TEST_ASSERT_EQUAL_UINT32(5u, caret);
    update(NULL);
    TEST_ASSERT_FALSE(kui_changed(ui, el));

    // two lefts, a backspace: hel|lo, he|lo
    const layz_key moves[] = { key_of(KUI_KEY_LEFT, 0), key_of(KUI_KEY_LEFT, 0), key_of(KUI_KEY_BACKSPACE, 0) };
    type_keys(moves, 3);
    TEST_ASSERT_EQUAL_STRING("helo", kui_get_value(ui, el));
    // shift+home selects to the start; typing replaces it
    const layz_key select[] = { key_of(KUI_KEY_HOME, KUI_MOD_SHIFT), char_of('X') };
    type_keys(select, 2);
    TEST_ASSERT_EQUAL_STRING("Xlo", kui_get_value(ui, el));
    kui_selection(ui, el, &anchor, &caret);
    TEST_ASSERT_EQUAL_UINT32(1u, caret);
    TEST_ASSERT_EQUAL_UINT32(1u, anchor);
    // select all, copy, to the end, paste (super: command on a Mac)
    const layz_key clip[] = { key_of(KUI_KEY_A, KUI_MOD_SUPER), key_of(KUI_KEY_C, KUI_MOD_SUPER), key_of(KUI_KEY_END, 0),
        key_of(KUI_KEY_V, KUI_MOD_CONTROL) };
    type_keys(clip, 4);
    TEST_ASSERT_EQUAL_STRING("XloXlo", kui_get_value(ui, el));
    // a word back (alt+left), a word deleted forward (alt+delete)
    type_text(" two words");
    const layz_key words[] = { key_of(KUI_KEY_LEFT, KUI_MOD_ALT), key_of(KUI_KEY_DELETE, KUI_MOD_ALT) };
    type_keys(words, 2);
    TEST_ASSERT_EQUAL_STRING("XloXlo two ", kui_get_value(ui, el));
    const layz_key back[] = { key_of(KUI_KEY_BACKSPACE, KUI_MOD_CONTROL) };
    type_keys(back, 1);
    TEST_ASSERT_EQUAL_STRING("XloXlo ", kui_get_value(ui, el));
    // cut, and Enter
    const layz_key cut[] = { key_of(KUI_KEY_HOME, KUI_MOD_SHIFT), key_of(KUI_KEY_X, KUI_MOD_SUPER), key_of(KUI_KEY_ENTER, 0) };
    type_keys(cut, 3);
    TEST_ASSERT_EQUAL_STRING("", kui_get_value(ui, el));
    TEST_ASSERT_TRUE(kui_submitted(ui, el));
    TEST_ASSERT_EQUAL_STRING("XloXlo ", ui->clipboard);
    // utf-8: codepoints, not bytes
    const layz_key accents[] = { char_of(0xe9), char_of(0x4e2d), key_of(KUI_KEY_BACKSPACE, 0) };
    type_keys(accents, 3);
    TEST_ASSERT_EQUAL_STRING("\xc3\xa9", kui_get_value(ui, el));
}

// undo and redo (Command or Control: Z, Shift+Z, Y): typing grouped a word
// and its spaces at a time, deletions together, a paste and a newline groups
// of their own, typing after a second's pause a new group; an edit after an
// undo drops what redo had; a value set (not typed) drops the history
static void test_input_undo(void)
{
    const kui_el el = make_input();
    const layz_key undo[] = { key_of(KUI_KEY_Z, KUI_MOD_SUPER) };
    const layz_key redo[] = { key_of(KUI_KEY_Z, KUI_MOD_SUPER | KUI_MOD_SHIFT) };
    const layz_key redo_y[] = { key_of(KUI_KEY_Y, KUI_MOD_CONTROL) };
    kvg_u32 anchor, caret;
    type_text("one two");
    type_keys(undo, 1);
    TEST_ASSERT_EQUAL_STRING("one ", kui_get_value(ui, el));
    TEST_ASSERT_TRUE(kui_changed(ui, el));
    kui_selection(ui, el, &anchor, &caret);
    TEST_ASSERT_EQUAL_UINT32(4u, caret);
    type_keys(undo, 1);
    TEST_ASSERT_EQUAL_STRING("", kui_get_value(ui, el));
    type_keys(undo, 1);
    TEST_ASSERT_EQUAL_STRING("", kui_get_value(ui, el));
    TEST_ASSERT_FALSE(kui_changed(ui, el));
    type_keys(redo, 1);
    TEST_ASSERT_EQUAL_STRING("one ", kui_get_value(ui, el));
    type_keys(redo_y, 1);
    TEST_ASSERT_EQUAL_STRING("one two", kui_get_value(ui, el));
    kui_selection(ui, el, &anchor, &caret);
    TEST_ASSERT_EQUAL_UINT32(7u, caret);
    type_keys(redo, 1);
    TEST_ASSERT_EQUAL_STRING("one two", kui_get_value(ui, el));

    // three backspaces, undone together
    const layz_key backs[] = { key_of(KUI_KEY_BACKSPACE, 0), key_of(KUI_KEY_BACKSPACE, 0), key_of(KUI_KEY_BACKSPACE, 0) };
    type_keys(backs, 3);
    TEST_ASSERT_EQUAL_STRING("one ", kui_get_value(ui, el));
    type_keys(undo, 1);
    TEST_ASSERT_EQUAL_STRING("one two", kui_get_value(ui, el));
    // a paste, undone alone
    const layz_key paste[] = { key_of(KUI_KEY_A, KUI_MOD_SUPER), key_of(KUI_KEY_C, KUI_MOD_SUPER), key_of(KUI_KEY_END, 0),
        key_of(KUI_KEY_V, KUI_MOD_SUPER) };
    type_keys(paste, 4);
    TEST_ASSERT_EQUAL_STRING("one twoone two", kui_get_value(ui, el));
    type_keys(undo, 1);
    TEST_ASSERT_EQUAL_STRING("one two", kui_get_value(ui, el));
    kui_selection(ui, el, &anchor, &caret);
    TEST_ASSERT_EQUAL_UINT32(7u, caret);
    // a pause: a new group
    type_text("x");
    for (int i = 0; i < 61; i++) update(NULL);
    type_text("y");
    type_keys(undo, 1);
    TEST_ASSERT_EQUAL_STRING("one twox", kui_get_value(ui, el));
    // an edit after an undo: nothing to redo
    type_text("z");
    type_keys(redo, 1);
    TEST_ASSERT_EQUAL_STRING("one twoxz", kui_get_value(ui, el));
    type_keys(undo, 1);
    TEST_ASSERT_EQUAL_STRING("one twox", kui_get_value(ui, el));
    // a value set: no history
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_value(ui, el, "fresh"));
    update(NULL);
    type_keys(undo, 1);
    TEST_ASSERT_EQUAL_STRING("fresh", kui_get_value(ui, el));
    TEST_ASSERT_NULL(kui__get(ui, el)->history);
}

// a koivg api on the CPU with IBM Plex Mono (text shaped), and after it
static kvg_api * start_shaping(void)
{
    const kvg_options options = {
        .max_dimensions = { .x = 64, .y = 64 },
        .backend = kvg_backend_cpu,
        .fonts_options = { .capacity = (kvg_size)4 * 1024 * 1024 },
    };
    kvg_api * api = NULL;
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_api_init_alloc(&api, &options, &mems_system_allocator));
    kvg_set_api(api);
    FILE * const f = fopen("tests/assets/fonts/IBM_Plex_Mono/IBMPlexMono-Regular.ttf", "rb");
    TEST_ASSERT_NOT_NULL(f);
    fseek(f, 0, SEEK_END);
    const long len = ftell(f);
    fseek(f, 0, SEEK_SET);
    void * const ttf = malloc((size_t)len);
    TEST_ASSERT_EQUAL_size_t((size_t)len, fread(ttf, 1, (size_t)len, f));
    fclose(f);
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_add_font(ttf, (kvg_size)len));
    free(ttf);
    kvg_set_default_font_family("IBM Plex Mono");
    shaping = api;
    return api;
}

// (tearDown's too, a test failed before it)
static void stop_shaping(kvg_api * const api)
{
    kui_deinit(ui);
    ui = NULL;
    kui_init(&ui, NULL);
    kvg_set_api(NULL);
    kvg_api_deinit_alloc(api, &mems_system_allocator);
    shaping = NULL;
}

// @font-face's files: a tiny BMFont in memory (its .fnt and a white page,
// encoded here), the rest from disk
static unsigned char tiny_png[4096];
static kvg_size tiny_png_n;
static const char tiny_fnt[] =
    "info face=\"Tiny\" size=8\ncommon lineHeight=8 base=6 scaleW=16 scaleH=8 pages=1 packed=0\n"
    "page id=0 file=\"tiny_0.png\"\nchars count=2\n"
    "char id=65 x=0 y=0 width=3 height=4 xoffset=0 yoffset=2 xadvance=4 page=0 chnl=15\n"
    "char id=32 x=0 y=0 width=0 height=0 xoffset=0 yoffset=0 xadvance=3 page=0 chnl=15\n";

static void * test_load_file(void * const user, const char * const path, kvg_size * const len)
{
    (void)user;
    const void * mem = NULL;
    kvg_size n = 0;
    if (strcmp(path, "fonts/tiny.fnt") == 0) mem = tiny_fnt, n = sizeof(tiny_fnt) - 1;
    if (strcmp(path, "fonts/tiny_0.png") == 0) mem = tiny_png, n = tiny_png_n;
    if (mem != NULL)
    {
        void * const copy = malloc(n);
        memcpy(copy, mem, n);
        *len = n;
        return copy;
    }
    FILE * const f = fopen(path, "rb");
    if (f == NULL) return NULL;
    fseek(f, 0, SEEK_END);
    *len = (kvg_size)ftell(f);
    fseek(f, 0, SEEK_SET);
    void * const data = malloc(*len);
    if (fread(data, 1, *len, f) != *len) { free(data); fclose(f); return NULL; }
    fclose(f);
    return data;
}

static void test_free_file(void * const user, void * const data)
{
    (void)user;
    free(data);
}

// the first run of a text's shaping
static const scripz_run * first_run(const kui_el el)
{
    const kui__element * const e = kui__get(ui, el);
    TEST_ASSERT_NOT_NULL(e->shaped);
    return scripz_text_get_run(e->shaped, 0);
}

// @font-face (OpenType, a glyph sheet, BMFont), image-rendering: pixelated
// (inherited, off again with auto) and -kui-pixel-unit: text on its pixel
// grid at the multiple its font-size picks
static void test_pixel_fonts(void)
{
    kvg_api * const api = start_shaping();
    // (the BMFont's page: white, its coverage in alpha)
    {
        static hwotf_u8 rgba[16 * 8 * 4];
        for (int i = 0; i < 16 * 8; i++) rgba[4 * i] = rgba[4 * i + 1] = rgba[4 * i + 2] = 255, rgba[4 * i + 3] = (hwotf_u8)(i % 16 < 3 && i / 16 < 4 ? 200 : 0);
        hwotf__w w = { .d = tiny_png, .cap = sizeof(tiny_png) };
        hwotf__write_png(&w, rgba, 16, 0, 0, 16, 8);
        tiny_png_n = w.n;
    }
    kui_deinit(ui);
    kui_options options = { .load_file = test_load_file, .free_file = test_free_file };
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_init(&ui, &options));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui,
        "@font-face { font-family: \"MxPlus IBM BIOS\"; src: url(\"tests/assets/fonts/mxplus-ibm-bios/MxPlus_IBM_BIOS.ttf\"); }\n"
        "@font-face { font-family: 5by7; src: url(tests/assets/fonts/5by7/5by7.ttf); }\n"
        "@font-face { font-family: \"UI Sheet\"; src: url(tests/assets/texture-ui/UI.png); -kui-glyph-grid: 10px 13px;\n"
        "  glyph-origin: 770px 2px; -kui-glyph-baseline: 9px; -kui-glyph-columns: 25; -kui-glyph-codes: U+1D-7E, U+A0-AC, U+AE-FF; }\n"
        "@font-face { font-family: Tiny; src: url(fonts/tiny.fnt); }\n"
        "@media (max-width: 10px) { .never { color: red; } }\n"
        ".root { image-rendering: pixelated; }\n"
        ".mx { font-family: \"MxPlus IBM BIOS\"; font-size: 17px; }\n"
        ".mx3 { font-family: \"MxPlus IBM BIOS\"; font-size: 24px; }\n"
        ".sheet { font-family: \"UI Sheet\"; font-size: 26px; }\n"
        ".tiny { font-family: Tiny; font-size: 24px; }\n"
        ".dots { font-family: \"5by7\"; font-size: 40px; }\n"
        ".dots-unit { font-family: \"5by7\"; font-size: 40px; -kui-pixel-unit: 50; }\n"
        ".smooth { image-rendering: auto; font-family: \"MxPlus IBM BIOS\"; font-size: 17px; }\n"));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_load_fonts(ui));
    const char * const classes[7] = { "mx", "mx3", "sheet", "tiny", "dots", "dots-unit", "smooth" };
    kui_el texts[7];
    for (int frame = 0; frame < 2; frame++)
    {
        kui_begin(ui, 0);
        kui_open(ui, "box", "root", "root");
        for (int i = 0; i < 7; i++) texts[i] = kui_text(ui, classes[i], classes[i], "AA A");
        kui_close(ui);
        kui_end(ui);
        update(NULL);
    }
    // the multiple each size holds: MxPlus 8 px (17: 2x), the sheet 13
    // (26: 2x), Tiny 8 (24: 3x), 5by7 10 (40: 4x; at a unit of 50, 20: 2x)
    const scripz_u32 scales[6] = { 2, 3, 2, 3, 4, 2 };
    for (int i = 0; i < 6; i++)
    {
        const scripz_run * const run = first_run(texts[i]);
        TEST_ASSERT_TRUE_MESSAGE((run->flags & scripz_run_flag_pixel_grid) != 0u, classes[i]);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(scales[i], run->pixel_scale, classes[i]);
    }
    TEST_ASSERT_EQUAL_UINT32(0u, first_run(texts[6])->flags & scripz_run_flag_pixel_grid);
    // the sheet's text measured by its glyphs' ink (bitmaps: no outlines),
    // its last A's too: A A, a space, A (5 wide on 6 advances), 2x
    TEST_ASSERT_EQUAL_FLOAT(46.0f, kui_bounds(ui, texts[2]).max.x - kui_bounds(ui, texts[2]).min.x);
    // the sheet's two tones: a color font; Tiny's one: coverage (tinted)
    hwotf_font * otf;
    hwotf_strike strike;
    TEST_ASSERT_EQUAL(scripz_ok, scripz_fonts_get_font_otf(api->fonts, first_run(texts[2])->font_id, &otf));
    TEST_ASSERT_EQUAL(hwotf_ok, hwotf_get_strike(otf, 0, &strike));
    TEST_ASSERT_EQUAL(hwotf_strike_color, strike.kind);
    TEST_ASSERT_EQUAL(scripz_ok, scripz_fonts_get_font_otf(api->fonts, first_run(texts[3])->font_id, &otf));
    TEST_ASSERT_EQUAL(hwotf_ok, hwotf_get_strike(otf, 0, &strike));
    TEST_ASSERT_EQUAL(hwotf_strike_gray, strike.kind);
    // a face that isn't there: the first failure told
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui, "@font-face { font-family: Gone; src: url(nowhere.ttf); }"));
    TEST_ASSERT_EQUAL_UINT32(kui_error, kui_load_fonts(ui));
    stop_shaping(api);
}

// sprites: a set registered (its image koivg's), <sprite> sized by its
// sprite and animated on kui's clock (a repeat stops on its last frame),
// <bar> by its track, border-image and background-image drawn; a pixel
// root's scale, offset and input
static void test_sprites(void)
{
    kvg_api * const api = start_shaping();
    kvg_u32 image;
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_create_image(64, 64, &image));
    static kvg_u8 pixels[64 * 64 * 4];
    for (int i = 0; i < 64 * 64 * 4; i++) pixels[i] = (kvg_u8)(i * 7);
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_upload_image(image, kvg_pixel_format_rgba8_srgb, pixels));
    spritez_set * set;
    const spritez_set_options so = { .max_images = 1, .max_sprites = 16, .max_frames = 8, .max_animations = 4, .names_capacity = 512 };
    TEST_ASSERT_EQUAL(spritez_ok, spritez_set_init_alloc(&set, &so, &mems_system_allocator));
    TEST_ASSERT_EQUAL(spritez_ok, spritez_add_image(set, "ui", 64, 64, NULL));
    spritez_u32 ring[3];
    TEST_ASSERT_EQUAL(spritez_ok, spritez_add_sprite(set, &(spritez_sprite_desc){ .name = "slot", .rect = { 0, 0, 16, 14 } }, NULL));
    TEST_ASSERT_EQUAL(spritez_ok, spritez_add_sprite(set, &(spritez_sprite_desc){ .name = "panel", .rect = { 16, 0, 24, 24 }, .slice_l = 8, .slice_t = 8, .slice_r = 8, .slice_b = 8 }, NULL));
    TEST_ASSERT_EQUAL(spritez_ok, spritez_add_sprite(set, &(spritez_sprite_desc){ .name = "track", .rect = { 0, 30, 20, 6 }, .slice_l = 2, .slice_t = 2, .slice_r = 2, .slice_b = 2 }, NULL));
    TEST_ASSERT_EQUAL(spritez_ok, spritez_add_sprite(set, &(spritez_sprite_desc){ .name = "fill", .rect = { 0, 40, 16, 2 } }, NULL));
    for (int i = 0; i < 3; i++)
    {
        char name[8];
        snprintf(name, sizeof(name), "ring%d", i);
        TEST_ASSERT_EQUAL(spritez_ok, spritez_add_sprite(set, &(spritez_sprite_desc){ .name = name, .rect = { (spritez_u16)(i * 10), 50, 9, 10 } }, &ring[i]));
    }
    const spritez_frame frames[3] = { { ring[0], 100, 0 }, { ring[1], 100, 0 }, { ring[2], 100, 0 } };
    TEST_ASSERT_EQUAL(spritez_ok, spritez_add_animation(set, "turn", frames, 3, spritez_forward, 0, NULL));
    TEST_ASSERT_EQUAL(spritez_ok, spritez_add_animation(set, "once", frames, 3, spritez_forward, 1, NULL));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_sprites(ui, "ui", set, &image));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui,
        ".panel { border-image: sprite(ui, panel) fill round; width: 100px; height: 50px; }\n"
        ".tiles { background-image: sprite(ui, slot); width: 40px; height: 30px; }\n"
        ".once { background-image: sprite(ui, slot); background-repeat: no-repeat; width: 40px; height: 30px; }\n"));
    const kui_el panel = add(kui_root(ui), "box", "panel");
    const kui_el tiles = add(kui_root(ui), "box", "tiles");
    add(kui_root(ui), "box", "once");
    const kui_el slot = add(kui_root(ui), "sprite", NULL);
    kui_set_attr(ui, slot, "set", "ui");
    kui_set_attr(ui, slot, "name", "slot");
    const kui_el turn = add(kui_root(ui), "sprite", NULL);
    kui_set_attr(ui, turn, "set", "ui");
    kui_set_attr(ui, turn, "animation", "turn");
    const kui_el once = add(kui_root(ui), "sprite", NULL);
    kui_set_attr(ui, once, "set", "ui");
    kui_set_attr(ui, once, "animation", "once");
    const kui_el bar = add(kui_root(ui), "bar", NULL);
    kui_set_attr(ui, bar, "track", "sprite(ui, track)");
    kui_set_attr(ui, bar, "fill", "sprite(ui, fill)");
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_attr(ui, bar, "value", "0.5"));
    TEST_ASSERT_EQUAL_FLOAT(0.5f, kui__get(ui, bar)->bar_value);
    update(NULL);
    // natural sizes: the sprite's, the ring's, the track's
    TEST_ASSERT_EQUAL_FLOAT(16.0f, kui_bounds(ui, slot).max.x - kui_bounds(ui, slot).min.x);
    TEST_ASSERT_EQUAL_FLOAT(14.0f, kui_bounds(ui, slot).max.y - kui_bounds(ui, slot).min.y);
    TEST_ASSERT_EQUAL_FLOAT(9.0f, kui_bounds(ui, turn).max.x - kui_bounds(ui, turn).min.x);
    TEST_ASSERT_EQUAL_FLOAT(20.0f, kui_bounds(ui, bar).max.x - kui_bounds(ui, bar).min.x);
    TEST_ASSERT_EQUAL_FLOAT(50.0f, kui_bounds(ui, panel).max.y - kui_bounds(ui, panel).min.y);
    (void)tiles;
    // not playing: its first frame, nothing to animate
    kvg_u32 now = SPRITEZ_NONE;
    TEST_ASSERT_NOT_NULL(kui__sprite_now(ui, kui__get(ui, turn), &now, NULL));
    TEST_ASSERT_EQUAL_UINT32(ring[0], now);
    TEST_ASSERT_EQUAL_UINT32(0u, kui_animating(ui));
    // playing: a frame each 100 ms, around again; animating; the hash moves
    kui_set_attr(ui, turn, "playing", "true");
    kui_set_attr(ui, once, "playing", "true");
    const kvg_u64 h0 = kui_draw_hash(ui);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 0.15f, 400.0f, 300.0f));
    kui__sprite_now(ui, kui__get(ui, turn), &now, NULL);
    TEST_ASSERT_EQUAL_UINT32(ring[1], now);
    TEST_ASSERT_TRUE(kui_animating(ui) > 0u);
    TEST_ASSERT_NOT_EQUAL(h0, kui_draw_hash(ui));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 0.2f, 400.0f, 300.0f));
    kui__sprite_now(ui, kui__get(ui, turn), &now, NULL);
    TEST_ASSERT_EQUAL_UINT32(ring[0], now);
    // the repeat of 1: done on its last frame, still
    kui__sprite_now(ui, kui__get(ui, once), &now, NULL);
    TEST_ASSERT_EQUAL_UINT32(ring[2], now);
    // twice as fast
    kui_set_attr(ui, turn, "speed", "2");
    kui_set_attr(ui, turn, "animation", "once");
    kui_set_attr(ui, turn, "animation", "turn");
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 0.06f, 400.0f, 300.0f));
    kui__sprite_now(ui, kui__get(ui, turn), &now, NULL);
    TEST_ASSERT_EQUAL_UINT32(ring[1], now);
    // drawn (koivg's CPU api): no errors
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_begin_frame());
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_draw(ui));
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_get_api()->last_error);
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_end_frame());
    stop_shaping(api);
    spritez_set_deinit_alloc(set, &mems_system_allocator);
}

// -kui-snap: pixel (the root's): boxes on whole device pixels, at the scale
// the last kui_draw drew at (none before; none with snap: none)
static void test_snap(void)
{
    kvg_api * const api = start_shaping();
    kui_add_rules(ui, ".snapped { position: absolute; left: 10.3px; top: 7.7px; width: 20.4px; height: 10.1px; }");
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_style(ui, kui_root(ui), "-kui-snap: pixel"));
    const kui_el box = add(kui_root(ui), "box", "snapped");
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 0.0f, 400.0f, 300.0f));
    layz_bounds b = kui_bounds(ui, box);
    TEST_ASSERT_EQUAL_FLOAT(10.3f, b.min.x);
    // drawn at 2x: its edges on half units, the nearest
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_begin_frame());
    kvg_push_scope();
    kvg_scale(2.0f, 2.0f);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_draw(ui));
    kvg_pop_scope();
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_end_frame());
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 0.0f, 400.0f, 300.0f));
    b = kui_bounds(ui, box);
    TEST_ASSERT_EQUAL_FLOAT(10.5f, b.min.x);
    TEST_ASSERT_EQUAL_FLOAT(7.5f, b.min.y);
    TEST_ASSERT_EQUAL_FLOAT(30.5f, b.max.x);
    TEST_ASSERT_EQUAL_FLOAT(18.0f, b.max.y);
    // (snap: none, as written without -kui-: as laid out)
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_style(ui, kui_root(ui), "snap: none"));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 0.0f, 400.0f, 300.0f));
    TEST_ASSERT_EQUAL_FLOAT(10.3f, kui_bounds(ui, box).min.x);
    stop_shaping(api);
}

static void test_pixel_root(void)
{
    kui_deinit(ui);
    const kui_options options = { .base_width = 320.0f, .base_height = 200.0f };
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_init(&ui, &options));
    kui_add_rules(ui, "button { position: absolute; left: 10px; top: 10px; width: 40px; height: 20px; }");
    const kui_el button = add(kui_root(ui), "button", NULL);
    clicks c = {0};
    kui_listen(ui, button, on_event, &c);
    // 1280 x 820: 4x (820 / 200 is 4.1), 10 left over above and below
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 0.0f, 1280.0f, 820.0f));
    float x, y, k;
    kui_view(ui, &x, &y, &k);
    TEST_ASSERT_EQUAL_FLOAT(4.0f, k);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, x);
    TEST_ASSERT_EQUAL_FLOAT(10.0f, y);
    // laid out at its base size; pixelated throughout
    TEST_ASSERT_EQUAL_FLOAT(320.0f, kui_bounds(ui, kui_root(ui)).max.x);
    TEST_ASSERT_TRUE(style_of(button)->pixelated);
    // a click where it's drawn (10 + 4 * 5, 10 + 4 * 15): on it
    layz_input in = { .mouse = { 4.0f * 15.0f, 10.0f + 4.0f * 15.0f } };
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, &in, 0.0f, 1280.0f, 820.0f));
    in.buttons = layz_button_left;
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, &in, 0.0f, 1280.0f, 820.0f));
    in.buttons = 0;
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, &in, 0.0f, 1280.0f, 820.0f));
    TEST_ASSERT_EQUAL_INT(1, c.clicks);
    // where it'd be unscaled: not on it
    in.mouse = (layz_point){ 20.0f, 20.0f };
    for (int i = 0; i < 3; i++)
    {
        in.buttons = i == 1 ? layz_button_left : 0u;
        TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, &in, 0.0f, 1280.0f, 820.0f));
    }
    TEST_ASSERT_EQUAL_INT(1, c.clicks);
    // smaller than its base: 1x
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 0.0f, 200.0f, 100.0f));
    kui_view(ui, &x, &y, &k);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, k);
}

// a scale root: designed at 1920 x 1080, laid out over its scale (the
// whole area: no bars), drawn at it, input mapped back; by width (the
// default), height, between (log2), expand and shrink; from the root's
// scale-root too, a pixel root first
static void test_scale_root(void)
{
    kui_deinit(ui);
    kui_options options = { .scale_width = 1920.0f, .scale_height = 1080.0f };
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_init(&ui, &options));
    kui_add_rules(ui, "button { position: absolute; left: 100px; top: 100px; width: 200px; height: 100px; }");
    const kui_el button = add(kui_root(ui), "button", NULL);
    clicks c = {0};
    kui_listen(ui, button, on_event, &c);
    // 960 x 1080: by its width, 0.5; laid out at 1920 x 2160
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 0.0f, 960.0f, 1080.0f));
    float x, y, k;
    kui_view(ui, &x, &y, &k);
    TEST_ASSERT_EQUAL_FLOAT(0.5f, k);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, x);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, y);
    TEST_ASSERT_EQUAL_FLOAT(1920.0f, kui_bounds(ui, kui_root(ui)).max.x);
    TEST_ASSERT_EQUAL_FLOAT(2160.0f, kui_bounds(ui, kui_root(ui)).max.y);
    TEST_ASSERT_FALSE(style_of(button)->pixelated);
    // a click where it's drawn (its middle, 200 150, at 0.5): on it
    layz_input in = { .mouse = { 100.0f, 75.0f } };
    for (int i = 0; i < 3; i++)
    {
        in.buttons = i == 1 ? layz_button_left : 0u;
        TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, &in, 0.0f, 960.0f, 1080.0f));
    }
    TEST_ASSERT_EQUAL_INT(1, c.clicks);
    // where it'd be unscaled (250 150): not on it
    in.mouse = (layz_point){ 250.0f, 150.0f };
    for (int i = 0; i < 3; i++)
    {
        in.buttons = i == 1 ? layz_button_left : 0u;
        TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, &in, 0.0f, 960.0f, 1080.0f));
    }
    TEST_ASSERT_EQUAL_INT(1, c.clicks);
    // by height, between, expand, shrink
    const struct { float match; kvg_u32 mode; float w, h, k; } cases[] = {
        { 1.0f, kui_scale_match, 960.0f, 1080.0f, 1.0f },
        { 0.5f, kui_scale_match, 3840.0f, 540.0f, 1.0f },
        { 0.5f, kui_scale_match, 3840.0f, 2160.0f, 2.0f },
        { 0.25f, kui_scale_match, 3840.0f, 135.0f, 1.0f },
        { 0.0f, kui_scale_expand, 960.0f, 1080.0f, 0.5f },
        { 0.0f, kui_scale_shrink, 960.0f, 1080.0f, 1.0f },
        { 0.0f, kui_scale_expand, 3840.0f, 1080.0f, 1.0f },
        { 0.0f, kui_scale_shrink, 3840.0f, 1080.0f, 2.0f },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
    {
        kui_deinit(ui);
        options.scale_match = cases[i].match, options.scale_mode = cases[i].mode;
        TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_init(&ui, &options));
        TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 0.0f, cases[i].w, cases[i].h));
        kui_view(ui, NULL, NULL, &k);
        TEST_ASSERT_FLOAT_WITHIN(1e-4f, cases[i].k, k);
        TEST_ASSERT_FLOAT_WITHIN(1e-2f, cases[i].w / cases[i].k, kui_bounds(ui, kui_root(ui)).max.x);
    }
    // the root's scale-root, its mode by keyword
    kui_deinit(ui);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_init(&ui, NULL));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_style(ui, kui_root(ui), "scale-root: 1000px 500px expand"));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 0.0f, 3000.0f, 1000.0f));
    kui_view(ui, NULL, NULL, &k);
    TEST_ASSERT_EQUAL_FLOAT(2.0f, k);
    TEST_ASSERT_EQUAL_FLOAT(1500.0f, kui_bounds(ui, kui_root(ui)).max.x);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_style(ui, kui_root(ui), "-kui-scale-root: 1000px 500px 1"));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 0.0f, 3000.0f, 1000.0f));
    kui_view(ui, NULL, NULL, &k);
    TEST_ASSERT_EQUAL_FLOAT(2.0f, k);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_style(ui, kui_root(ui), "scale-root: 1000px 500px"));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 0.0f, 3000.0f, 1000.0f));
    kui_view(ui, NULL, NULL, &k);
    TEST_ASSERT_EQUAL_FLOAT(3.0f, k);
    // (unreadable: none)
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_style(ui, kui_root(ui), "scale-root: 1000px wide"));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 0.0f, 3000.0f, 1000.0f));
    kui_view(ui, NULL, NULL, &k);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, k);
    TEST_ASSERT_EQUAL_FLOAT(3000.0f, kui_bounds(ui, kui_root(ui)).max.x);
    // a pixel root first
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_style(ui, kui_root(ui), "scale-root: 1000px 500px; pixel-root: 320px 200px"));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 0.0f, 3000.0f, 1000.0f));
    kui_view(ui, &x, &y, &k);
    TEST_ASSERT_EQUAL_FLOAT(5.0f, k);
    TEST_ASSERT_EQUAL_FLOAT(320.0f, kui_bounds(ui, kui_root(ui)).max.x);
}

// @sprites: UI.png's pieces named in CSS (rects, CSS-order insets, a fill,
// a pivot, an animation), loaded and registered; refusals told
// a sprite's src: "set/sprite" both, "set" its set (its sprite kept), ""
// neither set
// pointer-events: none: hits pass through to what's under it (a HUD's
// full-screen box: the root's, the game's), its children inheriting it
// unless they're auto again
static void test_pointer_events(void)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui,
        ".hud { width: 400px; height: 300px; pointer-events: none; }"
        ".pane { width: 100px; height: 100px; }"
        ".go { width: 50px; height: 50px; pointer-events: auto; }"));
    const kui_el hud = add(kui_root(ui), "box", "hud");
    const kui_el pane = add(hud, "box", "pane");
    const kui_el go = add(pane, "box", "go");
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 1.0f / 60.0f, 400.0f, 300.0f));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 1.0f / 60.0f, 400.0f, 300.0f));
    // (past everything: the root's; on the pane (none, inherited): the
    // root's; on its button (auto): the button's)
    TEST_ASSERT_EQUAL_UINT32(kui_root(ui), kui_hit(ui, 300.0f, 200.0f));
    TEST_ASSERT_EQUAL_UINT32(kui_root(ui), kui_hit(ui, 80.0f, 80.0f));
    TEST_ASSERT_EQUAL_UINT32(go, kui_hit(ui, 20.0f, 20.0f));
    // auto again: the hud's own
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui, ".hud.on { pointer-events: auto; }"));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_attr(ui, hud, "class", "hud on"));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 1.0f / 60.0f, 400.0f, 300.0f));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 1.0f / 60.0f, 400.0f, 300.0f));
    TEST_ASSERT_EQUAL_UINT32(hud, kui_hit(ui, 300.0f, 200.0f));
    TEST_ASSERT_EQUAL_UINT32(pane, kui_hit(ui, 80.0f, 80.0f));
}

static void test_sprite_src(void)
{
    const kui_el el = add(kui_root(ui), "sprite", NULL);
    const kui__element * const e = kui__get(ui, el);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_attr(ui, el, "src", "art.ui/window"));
    TEST_ASSERT_EQUAL_STRING("art.ui", kui__atom_string(ui, e->sprite_set));
    TEST_ASSERT_EQUAL_STRING("window", kui__atom_string(ui, e->sprite_name));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_attr(ui, el, "src", "@42"));
    TEST_ASSERT_EQUAL_STRING("@42", kui__atom_string(ui, e->sprite_set));
    TEST_ASSERT_EQUAL_STRING("window", kui__atom_string(ui, e->sprite_name));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_attr(ui, el, "src", ""));
    TEST_ASSERT_EQUAL_UINT32(0u, e->sprite_set);
}

static void test_sprite_sheets(void)
{
    kvg_api * const api = start_shaping();
    kui_deinit(ui);
    kui_options options = { .load_file = test_load_file, .free_file = test_free_file };
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_init(&ui, &options));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui,
        "@sprites ui {\n"
        "  src: url(tests/assets/texture-ui/UI.png);\n"
        "  window: 11 372 122 93 / 24 21 6 6 stretch;\n"
        "  even: 0 0 10 10 / 2;\n"
        "  pair: 0 0 10 10 / 1 3;\n"
        "  hero: 0 0 16 16 pivot 8 15;\n"
        "  ring1: 395 204 22 20; ring2: 418 204 22 20; ring3: 441 204 22 20;\n"
        "  turn: ring1 110, ring2 120, ring3 130 ping-pong repeat 2;\n"
        "}\n"
        ".a { color: red; }\n"));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_load_sprites(ui));
    const struct kui__sprites * const s = kui__sprites_of(ui, kui__atom(ui, "ui"));
    TEST_ASSERT_NOT_NULL(s);
    const spritez_set * const set = s->set;
    TEST_ASSERT_EQUAL_UINT16(1024, set->images[0].width);
    const spritez_sprite * const window = spritez_get_sprite(set, spritez_find_sprite(set, "window"));
    TEST_ASSERT_NOT_NULL(window);
    TEST_ASSERT_EQUAL_UINT16(372, window->rect.y);
    TEST_ASSERT_EQUAL_UINT16(24, window->slice_t);
    TEST_ASSERT_EQUAL_UINT16(21, window->slice_r);
    TEST_ASSERT_EQUAL_UINT16(6, window->slice_b);
    TEST_ASSERT_EQUAL_UINT16(6, window->slice_l);
    TEST_ASSERT_EQUAL_UINT8(spritez_fill_stretch, window->fill);
    const spritez_sprite * const even = spritez_get_sprite(set, spritez_find_sprite(set, "even"));
    TEST_ASSERT_EQUAL_UINT16(2, even->slice_l);
    TEST_ASSERT_EQUAL_UINT16(2, even->slice_b);
    const spritez_sprite * const pair = spritez_get_sprite(set, spritez_find_sprite(set, "pair"));
    TEST_ASSERT_EQUAL_UINT16(1, pair->slice_t);
    TEST_ASSERT_EQUAL_UINT16(3, pair->slice_r);
    TEST_ASSERT_EQUAL_UINT16(1, pair->slice_b);
    TEST_ASSERT_EQUAL_UINT16(3, pair->slice_l);
    TEST_ASSERT_EQUAL_INT16(15, spritez_get_sprite(set, spritez_find_sprite(set, "hero"))->pivot_y);
    const spritez_u32 turn = spritez_find_animation(set, "turn");
    const spritez_animation * const anim = spritez_get_animation(set, turn);
    TEST_ASSERT_NOT_NULL(anim);
    TEST_ASSERT_EQUAL_UINT32(3, anim->count);
    TEST_ASSERT_EQUAL(spritez_ping_pong, anim->direction);
    TEST_ASSERT_EQUAL_UINT16(2, anim->repeat);
    TEST_ASSERT_EQUAL_UINT16(120, spritez_get_frame(set, turn, 1)->duration);
    TEST_ASSERT_EQUAL_UINT32(spritez_find_sprite(set, "ring3"), spritez_get_frame(set, turn, 2)->sprite);
    // UI.json (an Aseprite export of UI.png's pieces) through @sprites: its
    // frames, its tag, its slice's insets on the window alone
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui, "@sprites sheet { src: url(tests/assets/texture-ui/UI.png); aseprite: url(tests/assets/texture-ui/UI.json); }"));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_load_sprites(ui));
    const spritez_set * const sheet = kui__sprites_of(ui, kui__atom(ui, "sheet"))->set;
    const spritez_sprite * const win = spritez_get_sprite(sheet, spritez_find_sprite(sheet, "window"));
    TEST_ASSERT_NOT_NULL(win);
    TEST_ASSERT_EQUAL_UINT16(24, win->slice_t);
    TEST_ASSERT_EQUAL_UINT16(21, win->slice_r);
    TEST_ASSERT_EQUAL_UINT16(6, win->slice_l);
    TEST_ASSERT_EQUAL_UINT16(6, win->slice_b);
    TEST_ASSERT_EQUAL_UINT16(0, spritez_get_sprite(sheet, spritez_find_sprite(sheet, "slot"))->slice_l);
    TEST_ASSERT_EQUAL_UINT16(293, spritez_get_sprite(sheet, spritez_find_sprite(sheet, "slot"))->rect.y);
    const spritez_u32 spin = spritez_find_animation(sheet, "turn");
    TEST_ASSERT_EQUAL_UINT32(6, spritez_get_animation(sheet, spin)->count);
    TEST_ASSERT_EQUAL_UINT16(110, spritez_get_frame(sheet, spin, 5)->duration);
    TEST_ASSERT_EQUAL_UINT32(spritez_find_sprite(sheet, "ring6"), spritez_get_frame(sheet, spin, 5)->sprite);
    // an app reloaded adds its rules again: the same sheet kept (its image
    // not loaded again), a changed one loaded again (its image the same);
    // the same face once
    const kvg_u32 sheet_image = ui->sheets[1].image;
    const kvg_size images = kvg_get_api()->atlas.allocations.len;
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui, "@sprites sheet { src: url(tests/assets/texture-ui/UI.png); aseprite: url(tests/assets/texture-ui/UI.json); }"));
    TEST_ASSERT_TRUE(ui->sheets[1].loaded);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui, "@sprites sheet { src: url(tests/assets/texture-ui/UI.png); aseprite: url(tests/assets/texture-ui/UI.json); extra: 0 0 4 4; }"));
    TEST_ASSERT_FALSE(ui->sheets[1].loaded);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_load_sprites(ui));
    TEST_ASSERT_EQUAL_UINT32(sheet_image, ui->sheets[1].image);
    TEST_ASSERT_EQUAL_size_t(images, kvg_get_api()->atlas.allocations.len);
    TEST_ASSERT_NOT_EQUAL(SPRITEZ_NONE, spritez_find_sprite(kui__sprites_of(ui, kui__atom(ui, "sheet"))->set, "extra"));
    const kvg_u32 faces = ui->faces_n;
    for (int i = 0; i < 2; i++) TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui, "@font-face { font-family: X; src: url(nowhere.ttf); }"));
    TEST_ASSERT_EQUAL_UINT32(faces + 1u, ui->faces_n);
    // a <sprite> of it, sized by its sprite
    const kui_el hero = add(kui_root(ui), "sprite", NULL);
    kui_set_attr(ui, hero, "set", "ui");
    kui_set_attr(ui, hero, "name", "hero");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(16.0f, kui_bounds(ui, hero).max.x - kui_bounds(ui, hero).min.x);
    // refused: no image, a frame of no sprite, a sprite's rect not numbers
    const char * const bad[3] = {
        "@sprites a { b: 0 0 1 1; }",
        "@sprites c { src: url(tests/assets/texture-ui/UI.png); d: nowhere 100; }",
        "@sprites e { src: url(tests/assets/texture-ui/UI.png); f: 0 0 x 1; }",
    };
    for (int i = 0; i < 3; i++)
    {
        TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui, bad[i]));
        TEST_ASSERT_EQUAL_UINT32(kui_error, kui_load_sprites(ui));
    }
    stop_shaping(api);
}

// shaped: carets move over graphemes and words as scripz breaks them
static void test_input_graphemes_and_words(void)
{
    kvg_api * const api = start_shaping();
    const kui_el el = make_input();
    // c a f e U+0301 _ a u - l a i t , _ d o n ' t (20 codepoints)
    const char * const text = "cafe\xcc\x81 au-lait, don't";
    kui_set_value(ui, el, text);
    update(NULL);
    // (an input's text shaped a paragraph at a time: one)
    TEST_ASSERT_EQUAL_UINT32(1u, kui__get(ui, el)->paras_n);
    TEST_ASSERT_NOT_NULL(kui__get(ui, el)->paras[0].shaped);
    kvg_u32 anchor, caret;
    // over e and its accent together
    kui_select(ui, el, 5u, 5u);
    const layz_key left[] = { key_of(KUI_KEY_LEFT, 0) };
    type_keys(left, 1);
    kui_selection(ui, el, &anchor, &caret);
    TEST_ASSERT_EQUAL_UINT32(3u, caret);
    const layz_key right[] = { key_of(KUI_KEY_RIGHT, 0) };
    type_keys(right, 1);
    kui_selection(ui, el, &anchor, &caret);
    TEST_ASSERT_EQUAL_UINT32(5u, caret);
    // words: don't is one; - and , are passed over
    const layz_key end[] = { key_of(KUI_KEY_END, 0), key_of(KUI_KEY_LEFT, KUI_MOD_ALT) };
    type_keys(end, 2);
    kui_selection(ui, el, &anchor, &caret);
    TEST_ASSERT_EQUAL_UINT32(15u, caret);
    const kvg_u32 lefts[] = { 9u, 6u, 0u };
    for (int i = 0; i < 3; i++)
    {
        const layz_key word_left[] = { key_of(KUI_KEY_LEFT, KUI_MOD_ALT) };
        type_keys(word_left, 1);
        kui_selection(ui, el, &anchor, &caret);
        TEST_ASSERT_EQUAL_UINT32(lefts[i], caret);
    }
    const kvg_u32 rights[] = { 5u, 8u, 13u, 20u };
    for (int i = 0; i < 4; i++)
    {
        const layz_key word_right[] = { key_of(KUI_KEY_RIGHT, KUI_MOD_ALT) };
        type_keys(word_right, 1);
        kui_selection(ui, el, &anchor, &caret);
        TEST_ASSERT_EQUAL_UINT32(rights[i], caret);
    }
    // typed, then moved, in one update: shaped again for the move
    kui_select(ui, el, 5u, 5u);
    const layz_key typed[] = { char_of('s'), key_of(KUI_KEY_LEFT, 0), key_of(KUI_KEY_LEFT, 0), key_of(KUI_KEY_BACKSPACE, 0) };
    type_keys(typed, 4);
    TEST_ASSERT_EQUAL_STRING("cae\xcc\x81s au-lait, don't", kui_get_value(ui, el));
    // a backspace takes the whole grapheme
    kui_select(ui, el, 4u, 4u);
    const layz_key back[] = { key_of(KUI_KEY_BACKSPACE, 0) };
    type_keys(back, 1);
    TEST_ASSERT_EQUAL_STRING("cas au-lait, don't", kui_get_value(ui, el));
    stop_shaping(api);
}

// rich text: a text of spans, each in its own style, shaped as one (spans
// not laid out); a span changed, the text shaped again
static void test_rich_text(void)
{
    kvg_api * const api = start_shaping();
    kui_add_rules(ui, ".red { color: #ff0000; } .big { font-size: 32px; }");
    kui_el text = 0, word = 0;
    for (int frame = 0; frame < 2; frame++)
    {
        kui_begin(ui, 0);
        text = kui_open(ui, "text", "t", NULL);
        kui_span(ui, NULL, NULL, NULL, "Hello ");
        word = kui_span(ui, "b", NULL, "red", "world");
        kui_open(ui, "i", NULL, NULL);
        kui_span(ui, NULL, NULL, "big", " big");
        kui_close(ui);
        kui_close(ui);
        kui_end(ui);
        update(NULL);
    }
    const kui__element * const e = kui__get(ui, text);
    TEST_ASSERT_NOT_NULL(e->shaped);
    TEST_ASSERT_EQUAL_PTR(&kui__text_kind, e->node.vtable);
    TEST_ASSERT_FALSE(kui__laid_out(ui, kui__get(ui, word)));
    TEST_ASSERT_TRUE(kui__get(ui, word)->style.font_weight > 600.0f);
    TEST_ASSERT_EQUAL_UINT32(1u, scripz_text_get_paragraphs_len(e->shaped));
    TEST_ASSERT_EQUAL_UINT32(15u, scripz_paragraph_get_codepoints_len(scripz_text_get_paragraph(e->shaped, 0)));
    // the red span a text style of its own; the others the text's color
    TEST_ASSERT_EQUAL_UINT32(1u, ui->text_styles_n);
    // the big span's line: taller than one at 16 px; as wide as its glyphs
    const layz_bounds b = kui_bounds(ui, text);
    TEST_ASSERT_TRUE(b.max.y - b.min.y > 30.0f);
    TEST_ASSERT_FLOAT_WITHIN(2.0f, 11.0f * 9.6f + 4.0f * 19.2f, b.max.x - b.min.x);
    // a span's text changed: shaped again
    kui_set_text(ui, word, "kui");
    update(NULL);
    TEST_ASSERT_EQUAL_UINT32(13u, scripz_paragraph_get_codepoints_len(scripz_text_get_paragraph(e->shaped, 0)));
    stop_shaping(api);
}

static kui_el make_textarea(void)
{
    const kui_el el = add(kui_root(ui), "textarea", NULL);
    update(NULL);
    kui_focus(ui, el);
    update(NULL);
    TEST_ASSERT_TRUE(kui_focused(ui, el));
    return el;
}

static kvg_u32 caret_of(const kui_el el)
{
    kvg_u32 anchor, caret;
    kui_selection(ui, el, &anchor, &caret);
    return caret;
}

// a textarea not shaped: lines at its newlines (8 px a codepoint)
static void test_textarea_lines(void)
{
    const kui_el el = make_textarea();
    const layz_key typed[] = { char_of('a'), char_of('b'), key_of(KUI_KEY_ENTER, 0), char_of('c'), char_of('d'), char_of('e') };
    type_keys(typed, 6);
    TEST_ASSERT_EQUAL_STRING("ab\ncde", kui_get_value(ui, el));
    TEST_ASSERT_FALSE(kui_submitted(ui, el));
    TEST_ASSERT_EQUAL_UINT32(6u, caret_of(el));
    // up: as far along (b's end, the line's); down again: back to where it was
    const layz_key up[] = { key_of(KUI_KEY_UP, 0) };
    type_keys(up, 1);
    TEST_ASSERT_EQUAL_UINT32(2u, caret_of(el));
    const layz_key down[] = { key_of(KUI_KEY_DOWN, 0) };
    type_keys(down, 1);
    TEST_ASSERT_EQUAL_UINT32(6u, caret_of(el));
    // the line's home and end; the text's with Control
    const layz_key home[] = { key_of(KUI_KEY_HOME, 0) };
    type_keys(home, 1);
    TEST_ASSERT_EQUAL_UINT32(3u, caret_of(el));
    const layz_key up_end[] = { key_of(KUI_KEY_UP, 0), key_of(KUI_KEY_END, 0) };
    type_keys(up_end, 2);
    TEST_ASSERT_EQUAL_UINT32(2u, caret_of(el));
    const layz_key all_end[] = { key_of(KUI_KEY_END, KUI_MOD_CONTROL) };
    type_keys(all_end, 1);
    TEST_ASSERT_EQUAL_UINT32(6u, caret_of(el));
    // up from the first line: its start
    const layz_key ups[] = { key_of(KUI_KEY_UP, 0), key_of(KUI_KEY_UP, 0) };
    type_keys(ups, 2);
    TEST_ASSERT_EQUAL_UINT32(0u, caret_of(el));
    // pasted: \r\n a newline, a tab a space
    ui->clipboard = kui__strndup(ui, "x\r\ny\tz", 7);
    const layz_key paste[] = { key_of(KUI_KEY_V, KUI_MOD_SUPER) };
    type_keys(paste, 1);
    TEST_ASSERT_EQUAL_STRING("x\ny zab\ncde", kui_get_value(ui, el));
    // Super+Enter submits, no newline
    const layz_key submit[] = { key_of(KUI_KEY_ENTER, KUI_MOD_SUPER) };
    type_keys(submit, 1);
    TEST_ASSERT_TRUE(kui_submitted(ui, el));
    TEST_ASSERT_EQUAL_STRING("x\ny zab\ncde", kui_get_value(ui, el));
    // three clicks: the paragraph (y zab)
    kui_select(ui, el, 5u, 5u);
    const kui__element * const e = kui__get(ui, el);
    const layz_bounds b = kui_bounds(ui, el);
    const float py = b.min.y + 6.0f + e->lines[1].top + 2.0f, px = b.min.x + 8.0f + 8.0f * 2.0f + 1.0f;
    for (int i = 0; i < 3; i++)
    {
        layz_input in = { .mouse = { px, py }, .buttons = layz_button_left };
        update(&in);
        in.buttons = 0;
        update(&in);
    }
    kvg_u32 anchor, caret;
    kui_selection(ui, el, &anchor, &caret);
    TEST_ASSERT_EQUAL_UINT32(2u, anchor);
    TEST_ASSERT_EQUAL_UINT32(7u, caret);
}

// a textarea shaped: wrapped at its width, Up and Down by its lines,
// scrolled to its caret, and by the wheel
// a textarea's undo: a newline a group of its own, between the words typed
static void test_textarea_undo(void)
{
    const kui_el el = make_textarea();
    const layz_key enter[] = { key_of(KUI_KEY_ENTER, 0) };
    const layz_key undo[] = { key_of(KUI_KEY_Z, KUI_MOD_CONTROL) };
    type_text("ab");
    type_keys(enter, 1);
    type_text("cd");
    TEST_ASSERT_EQUAL_STRING("ab\ncd", kui_get_value(ui, el));
    type_keys(undo, 1);
    TEST_ASSERT_EQUAL_STRING("ab\n", kui_get_value(ui, el));
    type_keys(undo, 1);
    TEST_ASSERT_EQUAL_STRING("ab", kui_get_value(ui, el));
    TEST_ASSERT_EQUAL_UINT32(2u, caret_of(el));
}

// an edit's paragraphs shaped and placed again, the others' moved: the
// same carets, lines and break flags as all of them placed afresh, after
// each of many edits (typing, newlines, deletions, pastes of lines, undo
// and redo) in a wrapped textarea
static void test_textarea_edits_placed(void)
{
    kvg_api * const api = start_shaping();
    const kui_el el = make_textarea();
    kui_set_style(ui, el, "width: 120px; height: 80px");
    kui_set_value(ui, el, "first line here\nsecond\n\nfourth line that wraps around the width\nlast");
    update(NULL);
    kui__element * const e = kui__get(ui, el);
    kui__caret carets[2048];
    kui__line lines[512];
    scripz_break_flag breaks[2048];
    kvg_u32 seed = 12345u;
    for (int step = 0; step < 300; step++)
    {
        seed = seed * 1664525u + 1013904223u;
        const kvg_u32 r = seed >> 8;
        const kvg_u32 n = e->carets_n > 0u ? e->carets_n - 1u : 0u;
        if (n > 1500u) kui_set_value(ui, el, "reset\nagain"), update(NULL);
        kui_select(ui, el, r % (n + 1u), (r / 7u) % 4u == 0u ? (r / 13u) % (n + 1u) : r % (n + 1u));
        const char * const pastes[] = { "a\nb\nc", "\n", "\n\n", "xyz", "longer words to wrap the line" };
        switch (r % 9u)
        {
            case 0: case 1: type_text("wo rd"); break;
            case 2: { const layz_key k[] = { key_of(KUI_KEY_ENTER, 0) }; type_keys(k, 1); break; }
            case 3: { const layz_key k[] = { key_of(KUI_KEY_BACKSPACE, 0), key_of(KUI_KEY_BACKSPACE, 0) }; type_keys(k, 2); break; }
            case 4: { const layz_key k[] = { key_of(KUI_KEY_DELETE, 0) }; type_keys(k, 1); break; }
            case 5:
            {
                kui__free(ui, ui->clipboard);
                const char * const t = pastes[(r / 3u) % 5u];
                ui->clipboard = kui__strndup(ui, t, strlen(t));
                const layz_key k[] = { key_of(KUI_KEY_V, KUI_MOD_CONTROL) };
                type_keys(k, 1);
                break;
            }
            case 6: { const layz_key k[] = { key_of(KUI_KEY_Z, KUI_MOD_CONTROL) }; type_keys(k, 1); break; }
            case 7: { const layz_key k[] = { key_of(KUI_KEY_Z, KUI_MOD_CONTROL | KUI_MOD_SHIFT) }; type_keys(k, 1); break; }
            default: { const layz_key k[] = { key_of(KUI_KEY_BACKSPACE, KUI_MOD_ALT) }; type_keys(k, 1); break; }
        }
        TEST_ASSERT_NOT_NULL(kui__carets(ui, e));
        const kvg_u32 cn = e->carets_n, ln = e->lines_n;
        TEST_ASSERT_TRUE(cn <= 2048u && ln <= 512u);
        TEST_ASSERT_EQUAL_UINT32(kui__utf8_count(e->text) + 1u, cn);
        memcpy(carets, e->carets, cn * sizeof(kui__caret));
        memcpy(lines, e->lines, ln * sizeof(kui__line));
        memcpy(breaks, e->breaks, (cn - 1u) * sizeof(scripz_break_flag));
        e->reshape_all = e->text_dirty = kvg_true;
        TEST_ASSERT_NOT_NULL(kui__carets(ui, e));
        TEST_ASSERT_EQUAL_UINT32(cn, e->carets_n);
        TEST_ASSERT_EQUAL_UINT32(ln, e->lines_n);
        for (kvg_u32 i = 0; i < cn; i++)
        {
            TEST_ASSERT_EQUAL_UINT32(e->carets[i].line, carets[i].line);
            TEST_ASSERT_EQUAL_FLOAT(e->carets[i].x, carets[i].x);
        }
        for (kvg_u32 i = 0; i < ln; i++)
        {
            TEST_ASSERT_EQUAL_UINT32(e->lines[i].first, lines[i].first);
            TEST_ASSERT_FLOAT_WITHIN(0.001f, e->lines[i].top, lines[i].top);
            TEST_ASSERT_EQUAL_FLOAT(e->lines[i].height, lines[i].height);
            TEST_ASSERT_EQUAL_FLOAT(e->lines[i].end, lines[i].end);
        }
        TEST_ASSERT_EQUAL_MEMORY(e->breaks, breaks, (cn - 1u) * sizeof(scripz_break_flag));
    }
    TEST_ASSERT_TRUE(e->paras_n > 3u);
    stop_shaping(api);
}

#include <time.h>

// (a keystroke's time in a textarea of lines lines, typed in its middle and
// drawn: the least of 3 rounds of 10)
static double keystroke_ms(const kui_el el, const int lines)
{
    const size_t n = (size_t)lines * 61u;
    char * const text = (char *)malloc(n + 1u);
    for (size_t i = 0; i < n; i++) text[i] = i % 61u == 60u ? '\n' : i % 7u == 6u ? ' ' : (char)('a' + i % 26u);
    text[n] = '\0';
    kui_set_value(ui, el, text);
    free(text);
    update(NULL);
    kui_select(ui, el, (kvg_u32)(n / 2u), (kvg_u32)(n / 2u));
    update(NULL);
    double best = 1.0e9;
    for (int round = 0; round < 3; round++)
    {
        struct timespec t0, t1;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        for (int k = 0; k < 10; k++)
        {
            type_text("x");
            TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_begin_frame());
            TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_draw(ui));
            TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_end_frame());
        }
        clock_gettime(CLOCK_MONOTONIC, &t1);
        const double ms = ((double)(t1.tv_sec - t0.tv_sec) * 1e3 + (double)(t1.tv_nsec - t0.tv_nsec) / 1e6) / 10.0;
        if (ms < best) best = ms;
    }
    return best;
}

// typing in a long textarea costs about what it does in a short one: an
// edit shapes its own paragraph again, and only those in view are drawn
// (6400 lines under 10 times 100's, for a busy machine; shaping it all
// again was some 60 times)
static void test_textarea_typing_flat(void)
{
    kvg_api * const api = start_shaping();
    const kui_el el = make_textarea();
    kui_set_style(ui, el, "width: 300px; height: 200px");
    const double small = keystroke_ms(el, 100), large = keystroke_ms(el, 6400);
    TEST_ASSERT_TRUE_MESSAGE(large < 10.0 * small, "a keystroke in 6400 lines costs 10 times one in 100");
    stop_shaping(api);
}

static void test_textarea_wrapped(void)
{
    kvg_api * const api = start_shaping();
    const kui_el el = make_textarea();
    // (100 px: 84 inside, eight of Plex Mono's 9.6 px at 16 px)
    kui_set_style(ui, el, "width: 100px; height: 60px");
    kui_set_value(ui, el, "aaaa bbbb cccc dddd eeee ffff");
    update(NULL);
    const kui__element * const e = kui__get(ui, el);
    TEST_ASSERT_EQUAL_UINT32(6u, e->lines_n);
    TEST_ASSERT_EQUAL_UINT32(5u, e->lines[1].first);
    kui_select(ui, el, 2u, 2u);
    const layz_key down[] = { key_of(KUI_KEY_DOWN, 0) };
    type_keys(down, 1);
    TEST_ASSERT_EQUAL_UINT32(7u, caret_of(el));
    // the end: scrolled down to it (six lines of 20.8, 48 px shown)
    const layz_key end[] = { key_of(KUI_KEY_END, KUI_MOD_CONTROL) };
    type_keys(end, 1);
    update(NULL);
    const float most = e->lines[5].top + e->lines[5].height - 48.0f;
    TEST_ASSERT_FLOAT_WITHIN(0.01f, most, e->scroll_y);
    // the wheel up (positive, as GLFW's): scrolled up, the caret left where it is
    const layz_bounds b = kui_bounds(ui, el);
    layz_input in = { .mouse = { b.min.x + 20.0f, b.min.y + 20.0f }, .wheel = { 0.0f, 30.0f } };
    update(&in);
    in.wheel.y = 0.0f;
    update(&in);
    TEST_ASSERT_TRUE(e->scroll_y < most);
    TEST_ASSERT_EQUAL_UINT32(29u, caret_of(el));
    // a newline at its end: the caret on a line of its own
    const layz_key enter[] = { key_of(KUI_KEY_ENTER, 0) };
    type_keys(enter, 1);
    update(NULL);
    TEST_ASSERT_EQUAL_UINT32(7u, e->lines_n);
    TEST_ASSERT_EQUAL_UINT32(6u, e->carets[30].line);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, e->carets[30].x);
    stop_shaping(api);
}

// a narrow textarea of long text: its lines need more room than its
// shaping did (its text shaped again in more), its carets and drawing fine
static void test_textarea_long(void)
{
    kvg_api * const api = start_shaping();
    const kui_el el = make_textarea();
    kui_set_style(ui, el, "width: 60px; height: 80px");
    char text[1601];
    for (int i = 0; i < 1600; i++) text[i] = i % 7 == 6 ? (i % 49 == 48 ? '\n' : ' ') : (char)('a' + i % 26);
    text[1600] = '\0';
    // (grown a little at a time, as typed: its buffer just as big as its
    // shaping needs)
    for (int n = 4; n <= 1600; n += 4)
    {
        const char c = text[n];
        text[n] = '\0';
        kui_set_value(ui, el, text);
        text[n] = c;
        update(NULL);
    }
    const kui__element * const e = kui__get(ui, el);
    TEST_ASSERT_TRUE(e->lines_n > 200u);
    const layz_key end[] = { key_of(KUI_KEY_END, KUI_MOD_CONTROL), key_of(KUI_KEY_UP, 0) };
    type_keys(end, 2);
    TEST_ASSERT_EQUAL_UINT32(e->lines_n - 2u, e->carets[caret_of(el)].line);
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_begin_frame());
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_draw(ui));
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, api->last_error);
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_end_frame());
    stop_shaping(api);
}

static void test_input_mouse_and_scroll(void)
{
    const kui_el el = make_input();
    type_text("abcdefgh");
    // (not shaped: 8 px a codepoint; its content from 8, 6)
    const layz_bounds b = kui_bounds(ui, el);
    layz_input in = { .mouse = { b.min.x + 8.0f + 8.0f * 3.0f + 1.0f, b.min.y + 10.0f } };
    update(&in);
    in.buttons = layz_button_left;
    update(&in);
    kvg_u32 anchor, caret;
    kui_selection(ui, el, &anchor, &caret);
    TEST_ASSERT_EQUAL_UINT32(3u, caret);
    // dragged to 6: selected from 3
    in.mouse.x += 8.0f * 3.0f + 10.0f;
    update(&in);
    in.mouse.x -= 10.0f;
    update(&in);
    kui_selection(ui, el, &anchor, &caret);
    TEST_ASSERT_EQUAL_UINT32(3u, anchor);
    TEST_ASSERT_EQUAL_UINT32(6u, caret);
    in.buttons = 0;
    update(&in);

    // long (over the selection): scrolled to the caret (184 of content)
    type_text("0123456789012345678901234567890123456789");
    kui_selection(ui, el, &anchor, &caret);
    TEST_ASSERT_EQUAL_UINT32(43u, caret);
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 8.0f * 43.0f - (184.0f - 2.0f), kui__get(ui, el)->scroll_x);
    const layz_key home[] = { key_of(KUI_KEY_HOME, 0) };
    type_keys(home, 1);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, kui__get(ui, el)->scroll_x);
}

static void test_input_value_and_immediate(void)
{
    // the app's value: kept until the user edits it, then theirs
    char name[8] = "abc";
    kui_el el = 0;
    for (int frame = 0; frame < 3; frame++)
    {
        kui_begin(ui, 0);
        TEST_ASSERT_FALSE(kui_text_input(ui, "name", NULL, name, sizeof(name)));
        el = kui_last(ui);
        kui_end(ui);
        if (frame == 0) kui_focus(ui, el);
        update(NULL);
    }
    TEST_ASSERT_EQUAL_STRING("abc", kui_get_value(ui, el));
    const layz_key end[] = { key_of(KUI_KEY_END, 0) };
    type_keys(end, 1);
    type_text("defgh");
    kui_begin(ui, 0);
    TEST_ASSERT_TRUE(kui_text_input(ui, "name", NULL, name, sizeof(name)));
    kui_end(ui);
    // (cut to its buffer)
    TEST_ASSERT_EQUAL_STRING("abcdefg", name);
    // the app's change: its caret kept where it can be
    kui_select(ui, el, 2, 7);
    kui_set_value(ui, el, "xy");
    kvg_u32 anchor, caret;
    kui_selection(ui, el, &anchor, &caret);
    TEST_ASSERT_EQUAL_UINT32(2u, anchor);
    TEST_ASSERT_EQUAL_UINT32(2u, caret);
    // disabled: no typing
    kui_set_disabled(ui, el, kvg_true);
    update(NULL);
    type_text("zz");
    TEST_ASSERT_EQUAL_STRING("xy", kui_get_value(ui, el));
}

/* ---- selects ---- */

static void click_at(const float x, const float y)
{
    layz_input in = { .mouse = { x, y } };
    update(&in);
    in.buttons = layz_button_left;
    update(&in);
    in.buttons = 0;
    update(&in);
}

// transform: its functions into a matrix (column by column), applied left
// to right; transform-origin and perspective-origin's keywords and
// percents; none, and one it can't read, nothing; a turned element hit
// where it's turned to; drawn (turned, and turned in 3D) without errors
static void test_transforms(void)
{
    kvg_api * const api = start_shaping();
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui,
        ".stage { width: 200px; height: 200px; padding: 30px; perspective: 500px; perspective-origin: right; }"
        ".turned { width: 40px; height: 20px; transform: rotate(90deg); transform-origin: 50% 50%; }"
        ".moved { transform: translateX(10px) scale(2); transform-origin: left top; }"
        ".flipped { width: 30px; height: 30px; transform: rotateY(180deg); backface-visibility: hidden; transform-origin: bottom; }"
        ".tilted { width: 60px; height: 40px; transform: rotateX(30deg) translate3d(1px, 2px, 3px); }"
        ".plain { transform: none; } .wrong { transform: spin(3deg); }"));
    const kui_el stage = add(kui_root(ui), "box", "stage");
    const kui_el turned = add(stage, "box", "turned");
    const kui_el moved = add(stage, "box", "moved");
    const kui_el flipped = add(stage, "box", "flipped");
    const kui_el tilted = add(stage, "box", "tilted");
    const kui_el plain = add(stage, "box", "plain");
    const kui_el wrong = add(stage, "box", "wrong");
    update(NULL);
    const layz_node * const t = &kui__get(ui, turned)->node;
    TEST_ASSERT_TRUE(tf_of(t)->transformed);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.0f, tf_of(t)->matrix[0]);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 1.0f, tf_of(t)->matrix[1]);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, -1.0f, tf_of(t)->matrix[4]);
    TEST_ASSERT_TRUE(tf_of(t)->origin_set);
    TEST_ASSERT_EQUAL_FLOAT(0.5f, tf_of(t)->origin.x);
    const layz_node * const m = &kui__get(ui, moved)->node;
    TEST_ASSERT_EQUAL_FLOAT(2.0f, tf_of(m)->matrix[0]);
    TEST_ASSERT_EQUAL_FLOAT(2.0f, tf_of(m)->matrix[5]);
    TEST_ASSERT_EQUAL_FLOAT(10.0f, tf_of(m)->matrix[12]);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, tf_of(m)->origin.x);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, tf_of(m)->origin.y);
    const layz_node * const f = &kui__get(ui, flipped)->node;
    TEST_ASSERT_EQUAL_FLOAT(0.5f, tf_of(f)->origin.x);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, tf_of(f)->origin.y);
    TEST_ASSERT_TRUE(kui__get(ui, flipped)->backface_hidden);
    float h[9];
    TEST_ASSERT_TRUE(layz_world(f, h));
    TEST_ASSERT_TRUE(h[0] * (h[4] * h[8] - h[5] * h[7]) - h[1] * (h[3] * h[8] - h[5] * h[6]) + h[2] * (h[3] * h[7] - h[4] * h[6]) < 0.0f);
    const layz_node * const ti = &kui__get(ui, tilted)->node;
    TEST_ASSERT_EQUAL_FLOAT(1.0f, tf_of(ti)->matrix[12]);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 2.0f * cosf(0.5235988f) - 3.0f * sinf(0.5235988f), tf_of(ti)->matrix[13]);
    const layz_node * const st = &kui__get(ui, stage)->node;
    TEST_ASSERT_EQUAL_FLOAT(500.0f, tf_of(st)->perspective);
    TEST_ASSERT_TRUE(tf_of(st)->perspective_origin_set);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, tf_of(st)->perspective_origin.x);
    TEST_ASSERT_EQUAL_FLOAT(0.5f, tf_of(st)->perspective_origin.y);
    TEST_ASSERT_FALSE(tf_of(&kui__get(ui, plain)->node)->transformed);
    TEST_ASSERT_FALSE(tf_of(&kui__get(ui, wrong)->node)->transformed);
    // (turned about its center: a point above its laid-out box is on it)
    const layz_bounds b = kui_bounds(ui, turned);
    const float cx = 0.5f * (b.min.x + b.max.x), cy = 0.5f * (b.min.y + b.max.y);
    click_at(cx, cy - 15.0f);
    TEST_ASSERT_TRUE(kui_clicked(ui, turned));
    click_at(cx - 15.0f, cy);
    TEST_ASSERT_FALSE(kui_clicked(ui, turned));
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_begin_frame());
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_draw(ui));
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, api->last_error);
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_end_frame());
    stop_shaping(api);
}

// (updates for seconds of kui's clock, a 60th each)
static void run_for(const float seconds)
{
    for (int i = 0; i < (int)(seconds * 60.0f + 0.5f); i++) update(NULL);
}

// transform transitions: function by function (rotate to rotate(90deg)
// halfway, and a whole turn: half a turn halfway, not none), by their
// matrices' parts (scale(2) to rotate(90deg): 1.5 and 45 degrees), cut
// short (from where it's shown); a matrix's parts and back; a translate's
// percents and an origin's pixels in its box (again as it changes); a
// mirror's not seen from behind
static void test_transform_transitions(void)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui,
        ".t { width: 40px; height: 20px; transition: transform 1s linear; }"
        ".quarter { transform: rotate(90deg); } .turn { transform: rotate(360deg); } .none { transform: rotate(0deg); }"
        ".big { transform: scale(2); } .moved { transform: translateX(100px); }"
        ".pct { transform: translate(50%, -100%); transform-origin: 10px 5px; }"
        ".mirror { transform: scaleX(-1); backface-visibility: hidden; }"));
    const kui_el a = add(kui_root(ui), "box", "t");
    const layz_node * const n = &kui__get(ui, a)->node;
    update(NULL);
    TEST_ASSERT_FALSE(tf_of(n)->transformed);
    kui_set_attr(ui, a, "class", "t quarter");
    run_for(0.5f);
    TEST_ASSERT_FLOAT_WITHIN(0.03f, cosf(0.785398f), tf_of(n)->matrix[0]);
    TEST_ASSERT_FLOAT_WITHIN(0.03f, sinf(0.785398f), tf_of(n)->matrix[1]);
    run_for(0.6f);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.0f, tf_of(n)->matrix[0]);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 1.0f, tf_of(n)->matrix[1]);
    // a whole turn: half a turn halfway
    kui_set_attr(ui, a, "class", "t none");
    run_for(1.1f);
    kui_set_attr(ui, a, "class", "t turn");
    run_for(0.5f);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, -1.0f, tf_of(n)->matrix[0]);
    run_for(0.6f);
    // by parts: scale(2) to rotate(90deg), halfway 1.5 at 45 degrees
    kui_set_attr(ui, a, "class", "t big");
    run_for(1.1f);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 2.0f, tf_of(n)->matrix[0]);
    kui_set_attr(ui, a, "class", "t quarter");
    run_for(0.5f);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 1.5f * cosf(0.785398f), tf_of(n)->matrix[0]);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 1.5f * sinf(0.785398f), tf_of(n)->matrix[1]);
    // cut short: from where it was
    float was[16];
    memcpy(was, n->transform, sizeof(was));
    kui_set_attr(ui, a, "class", "t moved");
    update(NULL);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, was[0], tf_of(n)->matrix[0]);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, was[1], tf_of(n)->matrix[1]);
    TEST_ASSERT_FLOAT_WITHIN(2.0f, 0.0f, tf_of(n)->matrix[12]);
    run_for(1.1f);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 1.0f, tf_of(n)->matrix[0]);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 100.0f, tf_of(n)->matrix[12]);

    // percents of its box, an origin's pixels: again as it changes
    kui_set_attr(ui, a, "class", "t pct");
    kui_set_style(ui, a, "transition: none");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(20.0f, tf_of(n)->matrix[12]);
    TEST_ASSERT_EQUAL_FLOAT(-20.0f, tf_of(n)->matrix[13]);
    TEST_ASSERT_EQUAL_FLOAT(0.25f, tf_of(n)->origin.x);
    TEST_ASSERT_EQUAL_FLOAT(0.25f, tf_of(n)->origin.y);
    kui_set_style(ui, a, "transition: none; width: 80px");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(40.0f, tf_of(n)->matrix[12]);
    TEST_ASSERT_EQUAL_FLOAT(0.125f, tf_of(n)->origin.x);
    // (a mirror isn't seen from behind)
    kui_set_attr(ui, a, "class", "t mirror");
    update(NULL);
    TEST_ASSERT_TRUE(tf_of(n)->transformed);
    TEST_ASSERT_FALSE(layz_backface(n));

    // a matrix's parts and back (turned in 3D, skewed, scaled, mirrored,
    // in perspective)
    const char * const texts[] = { "rotate3d(1, 2, 3, 50deg) translate3d(5px, 6px, 7px)", "skew(20deg, 10deg) scale(1.5, 0.5)",
        "scaleX(-2) rotate(30deg)", "perspective(400px) rotateY(40deg) translateZ(20px)" };
    for (int i = 0; i < 4; i++)
    {
        kui__tf * tfs = NULL;
        kvg_u32 tn = 0, cap = 0;
        TEST_ASSERT_TRUE(kui__transform_list(ui, texts[i], &tfs, &tn, &cap));
        float m[16], back[16];
        kui__tfs_matrix(tfs, tn, 40.0f, 20.0f, m);
        kui__parts parts;
        TEST_ASSERT_TRUE(kui__decompose(m, &parts));
        kui__recompose(&parts, back);
        // (the same up to its scale: homogeneous, normalized to m[15] 1)
        for (int k = 0; k < 16; k++) TEST_ASSERT_FLOAT_WITHIN(1e-3f, m[k] / m[15], back[k]);
        kui__free(ui, tfs);
    }
}

// a turned text's caret places: through its turn (half round: its left
// end on the right)
static void test_transformed_text_hit(void)
{
    kvg_api * const api = start_shaping();
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui, ".flip { transform: rotate(180deg); }"));
    const kui_el t = kui_create(ui, "text");
    kui_set_text(ui, t, "abcdef");
    kui_set_attr(ui, t, "class", "flip");
    kui_append(ui, kui_root(ui), t);
    update(NULL);
    kui__element * const e = kui__get(ui, t);
    const layz_bounds b = e->node.bounds;
    const float mid = 0.5f * (b.min.y + b.max.y);
    TEST_ASSERT_EQUAL_UINT32(6u, kui__text_hit(ui, e, b.min.x + 1.0f, mid));
    TEST_ASSERT_EQUAL_UINT32(0u, kui__text_hit(ui, e, b.max.x - 1.0f, mid));
    stop_shaping(api);
}

static kui_el option_of(const kui_el select, const char * const text, const char * const value)
{
    const kui_el o = add(select, "option", NULL);
    kui_set_text(ui, o, text);
    if (value != NULL) TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_value(ui, o, value));
    return o;
}

static void test_select(void)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui, "select { width: 100px; height: 20px; } option { height: 20px; }"));
    const kui_el select = add(kui_root(ui), "select", NULL);
    const kui_el a = option_of(select, "Apple", "a");
    const kui_el b = option_of(select, "Banana", NULL);
    const kui_el c = option_of(select, "Cherry", "c");
    update(NULL);
    // its first option, the menu shut
    TEST_ASSERT_EQUAL_STRING("a", kui_get_value(ui, select));
    TEST_ASSERT_TRUE((kui__get(ui, a)->state & KUI__CHECKED) != 0u);
    TEST_ASSERT_NOT_NULL(kui__get(ui, select)->picker);
    TEST_ASSERT_NULL(kui__get(ui, a)->node.parent);
    TEST_ASSERT_EQUAL_UINT32(a, kui_first_child(ui, select));

    // a click opens it: its options laid out under it
    click_at(50.0f, 10.0f);
    TEST_ASSERT_TRUE((kui__get(ui, select)->state & KUI__OPEN) != 0u);
    TEST_ASSERT_TRUE(kui_focused(ui, select));
    const layz_bounds sb = kui_bounds(ui, select), cb = kui_bounds(ui, c);
    TEST_ASSERT_TRUE(cb.min.y > sb.max.y);
    TEST_ASSERT_TRUE(cb.max.x - cb.min.x >= 100.0f - 10.0f);
    TEST_ASSERT_EQUAL_UINT32(c, kui_hit(ui, 0.5f * (cb.min.x + cb.max.x), 0.5f * (cb.min.y + cb.max.y)));

    // one clicked: chosen (a change), closed
    click_at(0.5f * (cb.min.x + cb.max.x), 0.5f * (cb.min.y + cb.max.y));
    TEST_ASSERT_TRUE(kui_changed(ui, select));
    TEST_ASSERT_EQUAL_STRING("c", kui_get_value(ui, select));
    TEST_ASSERT_TRUE((kui__get(ui, select)->state & KUI__OPEN) == 0u);
    update(NULL);
    TEST_ASSERT_FALSE(kui_changed(ui, select));
    TEST_ASSERT_TRUE((kui__get(ui, c)->state & KUI__CHECKED) != 0u);
    TEST_ASSERT_TRUE((kui__get(ui, a)->state & KUI__CHECKED) == 0u);

    // keys: Up (past a disabled one), Enter opens, Escape closes
    kui_set_disabled(ui, b, kvg_true);
    const layz_key up = key_of(KUI_KEY_UP, 0);
    type_keys(&up, 1);
    TEST_ASSERT_TRUE(kui_changed(ui, select));
    TEST_ASSERT_EQUAL_STRING("a", kui_get_value(ui, select));
    type_keys(&up, 1);
    TEST_ASSERT_FALSE(kui_changed(ui, select));
    const layz_key enter = key_of(KUI_KEY_ENTER, 0), escape = key_of(KUI_KEY_ESCAPE, 0);
    type_keys(&enter, 1);
    TEST_ASSERT_TRUE((kui__get(ui, select)->state & KUI__OPEN) != 0u);
    type_keys(&escape, 1);
    TEST_ASSERT_TRUE((kui__get(ui, select)->state & KUI__OPEN) == 0u);

    // a press outside closes it, unchanged
    click_at(50.0f, 10.0f);
    TEST_ASSERT_TRUE((kui__get(ui, select)->state & KUI__OPEN) != 0u);
    click_at(300.0f, 250.0f);
    TEST_ASSERT_TRUE((kui__get(ui, select)->state & KUI__OPEN) == 0u);
    TEST_ASSERT_FALSE(kui_changed(ui, select));
    TEST_ASSERT_EQUAL_STRING("a", kui_get_value(ui, select));

    // the app's value (an option's text when it has no value)
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_value(ui, select, "Banana"));
    update(NULL);
    TEST_ASSERT_EQUAL_STRING("Banana", kui_get_value(ui, select));
    TEST_ASSERT_TRUE((kui__get(ui, b)->state & KUI__CHECKED) != 0u);
    TEST_ASSERT_FALSE(kui_changed(ui, select));

    // destroyed with its picker
    const kvg_u32 picker = kui__handle(ui, kui__get(ui, select)->picker);
    kui_destroy(ui, select);
    TEST_ASSERT_NULL(kui__get(ui, picker));
    update(NULL);
}

static void test_select_scrolls(void)
{
    // a menu taller than its max-height scrolls: to its option as it opens
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui, "select { width: 100px; height: 20px; } option { height: 20px; } picker { max-height: 100px; padding: 0; }"));
    const kui_el select = add(kui_root(ui), "select", NULL);
    kui_el options[20];
    for (int i = 0; i < 20; i++)
    {
        char v[8];
        snprintf(v, sizeof(v), "%d", i);
        options[i] = option_of(select, v, NULL);
    }
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_value(ui, select, "15"));
    update(NULL);
    click_at(50.0f, 10.0f);
    const kui__element * const picker = kui__get(ui, select)->picker;
    TEST_ASSERT_TRUE((kui__get(ui, select)->state & KUI__OPEN) != 0u);
    const layz_bounds pb = kui_bounds(ui, kui__handle(ui, picker));
    TEST_ASSERT_EQUAL_FLOAT(100.0f, pb.max.y - pb.min.y);
    TEST_ASSERT_TRUE(picker->node.scroll.y < 0.0f);
    // its scrollbar
    TEST_ASSERT_TRUE(picker->bar != NULL && picker->bar->node.parent == &picker->node);
    TEST_ASSERT_TRUE(layz_scroll_min(&picker->node).y < 0.0f);
    TEST_ASSERT_TRUE(picker->bar->node.visible.max.y > picker->bar->node.visible.min.y);
    const layz_bounds ob = kui_bounds(ui, options[15]);
    TEST_ASSERT_TRUE(ob.min.y >= pb.min.y && ob.max.y <= pb.max.y);
    // Down past the bottom: scrolled along
    const layz_key down = key_of(KUI_KEY_DOWN, 0);
    for (int i = 0; i < 4; i++) type_keys(&down, 1);
    TEST_ASSERT_EQUAL_STRING("19", kui_get_value(ui, select));
    const layz_bounds last = kui_bounds(ui, options[19]);
    TEST_ASSERT_TRUE(last.max.y <= pb.max.y + 0.5f);
    // the wheel scrolls it (inside the menu)
    const float was = picker->node.scroll.y;
    layz_input in = { .mouse = { 50.0f, 0.5f * (pb.min.y + pb.max.y) }, .wheel = { 0.0f, 60.0f } };
    update(&in);
    update(&in);
    TEST_ASSERT_TRUE(picker->node.scroll.y > was);
    TEST_ASSERT_TRUE((kui__get(ui, select)->state & KUI__OPEN) != 0u);
}

static void test_select_immediate(void)
{
    static const char * const labels[] = { "One", "Two", "Three" };
    kvg_u32 chosen = 1;
    for (int frame = 0; frame < 2; frame++)
    {
        kui_begin(ui, 0);
        TEST_ASSERT_FALSE(kui_choose(ui, "pick", NULL, labels, 3, &chosen));
        kui_end(ui);
        update(NULL);
    }
    const kui_el select = kui_first_child(ui, kui_root(ui));
    TEST_ASSERT_EQUAL_STRING("1", kui_get_value(ui, select));
    kui_focus(ui, select);
    update(NULL);
    const layz_key down = key_of(KUI_KEY_DOWN, 0);
    type_keys(&down, 1);
    kui_begin(ui, 0);
    TEST_ASSERT_TRUE(kui_choose(ui, "pick", NULL, labels, 3, &chosen));
    kui_end(ui);
    TEST_ASSERT_EQUAL_UINT32(2u, chosen);
}

static void test_backdrop_filter(void)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui,
        ".a { color: #ff0000; backdrop-filter: blur(8px) hue-rotate(90deg) saturate(150%) grayscale() brightness(1) drop-shadow(2px 3px 4px rgba(0, 0, 0, 0.5)) sepia(0) nope(3); }"
        ".b { backdrop-filter: blur(4px); }"
        ".b.off { backdrop-filter: none; }"));
    const kui_el a = add(kui_root(ui), "box", "a");
    const kui_el b = add(kui_root(ui), "box", "b");
    update(NULL);
    kvg_filter f[KVG_MAX_FILTERS];
    kui__filter_data data;
    const layz_bounds box = { { 100, 50 }, { 300, 150 } };
    TEST_ASSERT_EQUAL_UINT32(5u, kui__filters(ui, style_of(a)->backdrop, style_of(a)->color, box, f, &data));
    TEST_ASSERT_EQUAL_UINT32(kvg_filter_blur, f[0].kind);
    TEST_ASSERT_EQUAL_FLOAT(8.0f, f[0].amount);
    TEST_ASSERT_EQUAL_UINT32(kvg_filter_hue_rotate, f[1].kind);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 1.5707963f, f[1].amount);
    TEST_ASSERT_EQUAL_UINT32(kvg_filter_saturate, f[2].kind);
    TEST_ASSERT_EQUAL_FLOAT(1.5f, f[2].amount);
    TEST_ASSERT_EQUAL_UINT32(kvg_filter_grayscale, f[3].kind);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, f[3].amount);
    TEST_ASSERT_EQUAL_UINT32(kvg_filter_drop_shadow, f[4].kind);
    TEST_ASSERT_EQUAL_FLOAT(2.0f, f[4].offset.x);
    TEST_ASSERT_EQUAL_FLOAT(3.0f, f[4].offset.y);
    TEST_ASSERT_EQUAL_FLOAT(2.0f, f[4].amount);
    TEST_ASSERT_EQUAL_FLOAT(0.5f, f[4].color.c[3]);
    TEST_ASSERT_EQUAL_UINT32(1u, kui__filters(ui, style_of(b)->backdrop, style_of(b)->color, box, f, &data));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_attr(ui, b, "class", "b off"));
    update(NULL);
    TEST_ASSERT_NULL(style_of(b)->backdrop);

    // koivg's own: SVG's primitives
    const char * const svg = "dilate(3px) erode(0) convolve(0 -1 0 -1 5 -1 0 -1 0 bias 0.5 divisor 2 preserve-alpha) convolve(1 2) "
        "color-matrix(0 1 0 0 0  0 0 1 0 0  1 0 0 0 0  0 0 0 1 0) luminance-to-alpha() "
        "diffuse-lighting(spot 50% 20px 100 50% 100% 0 focus 4 cone 30deg rgba(255, 200, 100, 1) scale 2) "
        "specular-lighting(distant 90deg 45deg shininess 20) diffuse-lighting(point 10px 10px) bogus(1)";
    TEST_ASSERT_EQUAL_UINT32(6u, kui__filters(ui, svg, (kvg_color){0}, box, f, &data));
    TEST_ASSERT_EQUAL_UINT32(kvg_filter_dilate, f[0].kind);
    TEST_ASSERT_EQUAL_FLOAT(3.0f, f[0].amount);
    TEST_ASSERT_EQUAL_UINT32(kvg_filter_convolve, f[1].kind);
    TEST_ASSERT_EQUAL_UINT32(3u, f[1].convolution->width);
    TEST_ASSERT_TRUE(f[1].convolution->preserve_alpha);
    TEST_ASSERT_EQUAL_FLOAT(5.0f, f[1].convolution->kernel[4]);
    TEST_ASSERT_EQUAL_FLOAT(0.5f, f[1].convolution->bias);
    TEST_ASSERT_EQUAL_FLOAT(2.0f, f[1].convolution->divisor);
    TEST_ASSERT_EQUAL_UINT32(kvg_filter_color_matrix, f[2].kind);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, f[2].matrix[1]);
    TEST_ASSERT_EQUAL_UINT32(kvg_filter_luminance_to_alpha, f[3].kind);
    TEST_ASSERT_EQUAL_UINT32(kvg_filter_diffuse_lighting, f[4].kind);
    const kvg_lighting * const spot = f[4].lighting;
    TEST_ASSERT_EQUAL_UINT32(kvg_light_spot, spot->light);
    TEST_ASSERT_EQUAL_FLOAT(200.0f, spot->x);
    TEST_ASSERT_EQUAL_FLOAT(70.0f, spot->y);
    TEST_ASSERT_EQUAL_FLOAT(100.0f, spot->z);
    TEST_ASSERT_EQUAL_FLOAT(150.0f, spot->to_y);
    TEST_ASSERT_EQUAL_FLOAT(4.0f, spot->spot_exponent);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.5235988f, spot->cone);
    TEST_ASSERT_EQUAL_FLOAT(2.0f, spot->surface_scale);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, kvg_color_srgba(1.0f, 200.0f / 255.0f, 100.0f / 255.0f, 1.0f).c[1], spot->color.c[1]);
    TEST_ASSERT_EQUAL_UINT32(kvg_filter_specular_lighting, f[5].kind);
    TEST_ASSERT_EQUAL_UINT32(kvg_light_distant, f[5].lighting->light);
    TEST_ASSERT_EQUAL_FLOAT(20.0f, f[5].lighting->specular_exponent);
    TEST_ASSERT_TRUE(f[4].lighting != f[5].lighting);
}

static struct { int calls; kui_el el; float w, h; void * userdata; } painted;

static void paint_rect(kui * const at, const kui_el el, const float w, const float h, void * const userdata)
{
    (void)at;
    painted.calls++;
    painted.el = el, painted.w = w, painted.h = h, painted.userdata = userdata;
    kvg_set_fill_color((kvg_color){ .c = { 1, 0, 0, 1 } });
    kvg_draw_rect(0, 0, w, h);
}

static void draw_frame(kvg_api * const api)
{
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_begin_frame());
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_draw(ui));
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, api->last_error);
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_end_frame());
}

// a channel of the CPU target's pixel (x, y)
static float pixel_at(const int x, const int y, const int c)
{
    kvg_pixels p;
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_get_target_pixels(&p));
    return p.data[(kvg_size)y * p.stride + (kvg_size)x * 4u + (kvg_size)c];
}

// filter and mix-blend-mode: the element and what's in it in a layer,
// filtered (a blur reaching past its box) and blended (multiply: red over
// green, black)
static void test_filter_and_blend(void)
{
    kvg_api * const api = start_shaping();
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui,
        ".ground { position: absolute; left: 0px; top: 0px; width: 64px; height: 64px; background: #00ff00; }"
        ".blurred { position: absolute; left: 4px; top: 4px; width: 20px; height: 20px; filter: blur(3px); }"
        ".inner { width: 20px; height: 20px; background: #ff0000; }"
        ".multiplied { position: absolute; left: 36px; top: 36px; width: 20px; height: 20px; background: #ff0000; mix-blend-mode: multiply; }"
        ".multiplied.off { mix-blend-mode: normal; }"
        ".blurred.off { filter: none; }"));
    const kui_el ground = add(kui_root(ui), "box", "ground");
    const kui_el blurred = add(ground, "box", "blurred");
    add(blurred, "box", "inner");
    const kui_el m = add(ground, "box", "multiplied");
    update(NULL);
    TEST_ASSERT_EQUAL_STRING("blur(3px)", style_of(blurred)->filter);
    TEST_ASSERT_EQUAL_UINT32(kvg_mix_multiply, style_of(m)->mix);
    TEST_ASSERT_EQUAL_UINT32(kvg_mix_normal, style_of(ground)->mix);
    draw_frame(api);
    // (its child's red, blurred past its box's edge at x 24)
    TEST_ASSERT_TRUE(pixel_at(26, 14, 0) > 0.05f);
    TEST_ASSERT_TRUE(pixel_at(14, 14, 0) > 0.5f);
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 0.0f, pixel_at(46, 46, 0));
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 0.0f, pixel_at(46, 46, 1));

    // off: drawn as they are
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_attr(ui, blurred, "class", "blurred off"));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_attr(ui, m, "class", "multiplied off"));
    update(NULL);
    TEST_ASSERT_NULL(style_of(blurred)->filter);
    TEST_ASSERT_EQUAL_UINT32(kvg_mix_normal, style_of(m)->mix);
    draw_frame(api);
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 0.0f, pixel_at(26, 14, 0));
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 1.0f, pixel_at(46, 46, 0));
    stop_shaping(api);
}

// -webkit-text-stroke: inherited, its color the text's where it's unset
static void test_text_stroke(void)
{
    kvg_api * const api = start_shaping();
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui,
        ".outlined { -webkit-text-stroke: 2px #0000ff; color: transparent; }"
        ".plain { -webkit-text-stroke-width: 1.5px; color: #ff0000; }"));
    const kui_el box = add(kui_root(ui), "box", "outlined");
    const kui_el t = add(box, "text", NULL);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_text(ui, t, "Hi"));
    const kui_el u = add(kui_root(ui), "text", "plain");
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_text(ui, u, "Hi"));
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(2.0f, style_of(t)->text_stroke);
    TEST_ASSERT_TRUE(style_of(t)->text_stroke_colored);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, style_of(t)->text_stroke_color.c[2]);
    TEST_ASSERT_EQUAL_FLOAT(1.5f, style_of(u)->text_stroke);
    TEST_ASSERT_FALSE(style_of(u)->text_stroke_colored);
    // (drawn without an error: outlined alone, and outlined and filled)
    draw_frame(api);
    stop_shaping(api);
}

static void paint_past(kui * const at, const kui_el el, const float w, const float h, void * const userdata)
{
    (void)at, (void)el, (void)userdata;
    kvg_set_fill_color((kvg_color){ .c = { 1, 0, 0, 1 } });
    kvg_draw_rect(-8.0f, -8.0f, w + 16.0f, h + 16.0f);
}

// a painter drawing past its box: as it is, unless its element clips
static void test_painter_overflow(void)
{
    kvg_api * const api = start_shaping();
    const kui_el c = add(kui_root(ui), "canvas", NULL);
    kui_set_style(ui, c, "position: absolute; left: 16px; top: 16px; width: 16px; height: 16px");
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_painter(ui, c, paint_past, NULL));
    update(NULL);
    draw_frame(api);
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 1.0f, pixel_at(12, 20, 0));
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 1.0f, pixel_at(20, 20, 0));
    kui_set_style(ui, c, "position: absolute; left: 16px; top: 16px; width: 16px; height: 16px; overflow: hidden");
    update(NULL);
    // (the last frame's cleared away)
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_clear((kvg_color){ .c = { 0, 0, 0, 0 } }));
    draw_frame(api);
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 0.0f, pixel_at(12, 20, 0));
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 1.0f, pixel_at(20, 20, 0));
    stop_shaping(api);
}

// an element a transform moves into its parent's clip (from where it's laid
// out, outside it): drawn where it's moved to
static void test_transformed_in_clip(void)
{
    kvg_api * const api = start_shaping();
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui,
        ".clip { position: absolute; left: 0px; top: 0px; width: 64px; height: 32px; overflow: hidden; flex-direction: column; }"
        ".spacer { width: 64px; height: 40px; flex-shrink: 0; }"
        ".moved { width: 64px; height: 20px; flex-shrink: 0; background: #ff0000; transform: translateY(-36px); }"));
    const kui_el clip = add(kui_root(ui), "box", "clip");
    add(clip, "box", "spacer");
    add(clip, "box", "moved");
    update(NULL);
    draw_frame(api);
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 1.0f, pixel_at(8, 10, 0));
    // (and where it's laid out, past the clip: nothing)
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 0.0f, pixel_at(8, 44, 0));
    stop_shaping(api);
}

// kui's clock: its updates' steps
static void test_clock(void)
{
    const double c0 = kui_get_clock(ui);
    update(NULL);
    update(NULL);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 2.0f / 60.0f, (float)(kui_get_clock(ui) - c0));
}

static void test_painter(void)
{
    kvg_api * const api = start_shaping();
    int mine = 0;
    const kui_el c = add(kui_root(ui), "canvas", NULL);
    kui_set_style(ui, c, "width: 120px; height: 80px; padding: 10px");
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_painter(ui, c, paint_rect, &mine));
    update(NULL);
    KVG_MEMSET(&painted, 0, sizeof(painted));
    draw_frame(api);
    TEST_ASSERT_EQUAL_INT(1, painted.calls);
    TEST_ASSERT_EQUAL_UINT32(c, painted.el);
    TEST_ASSERT_EQUAL_FLOAT(100.0f, painted.w);
    TEST_ASSERT_EQUAL_FLOAT(60.0f, painted.h);
    TEST_ASSERT_EQUAL_PTR(&mine, painted.userdata);

    // repainted, or new data: a new hash; the same data: the same
    kvg_u64 h = kui_draw_hash(ui);
    kui_repaint(ui, c);
    TEST_ASSERT_TRUE(h != kui_draw_hash(ui));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_attr(ui, c, "data", "42"));
    TEST_ASSERT_EQUAL_STRING("42", kui_get_data(ui, c));
    h = kui_draw_hash(ui);
    kui_set_data(ui, c, "42");
    TEST_ASSERT_TRUE(h == kui_draw_hash(ui));
    kui_set_data(ui, c, NULL);
    TEST_ASSERT_NULL(kui_get_data(ui, c));
    TEST_ASSERT_TRUE(h != kui_draw_hash(ui));

    // by name: drawn once it's added
    const kui_el d = add(kui_root(ui), "canvas", NULL);
    kui_set_style(ui, d, "width: 50px; height: 40px");
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_attr(ui, d, "paint", "gauge"));
    update(NULL);
    KVG_MEMSET(&painted, 0, sizeof(painted));
    draw_frame(api);
    TEST_ASSERT_EQUAL_INT(1, painted.calls);
    h = kui_draw_hash(ui);
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_painter(ui, "gauge", paint_rect, NULL));
    TEST_ASSERT_TRUE(h != kui_draw_hash(ui));
    KVG_MEMSET(&painted, 0, sizeof(painted));
    draw_frame(api);
    TEST_ASSERT_EQUAL_INT(2, painted.calls);
    TEST_ASSERT_EQUAL_UINT32(d, painted.el);
    TEST_ASSERT_EQUAL_FLOAT(50.0f, painted.w);
    kui_destroy(ui, c);
    kui_destroy(ui, d);

    // immediate: the same element each frame, its hash unchanged
    for (int frame = 0; frame < 2; frame++)
    {
        kui_begin(ui, 0);
        const kui_el e = kui_canvas(ui, "chart", NULL, paint_rect, &mine);
        kui_style(ui, "width: 30px; height: 20px");
        TEST_ASSERT_TRUE(e != 0u);
        kui_end(ui);
        update(NULL);
        if (frame == 0) h = kui_draw_hash(ui);
    }
    TEST_ASSERT_TRUE(h == kui_draw_hash(ui));
    KVG_MEMSET(&painted, 0, sizeof(painted));
    draw_frame(api);
    TEST_ASSERT_EQUAL_INT(1, painted.calls);
    TEST_ASSERT_EQUAL_FLOAT(30.0f, painted.w);
    stop_shaping(api);
}

static void test_color_spaces(void)
{
    // (linear, the default: CSS's sRGB decoded; srgb: as written)
    kvg_color c;
    TEST_ASSERT_EQUAL_UINT32(kui_colors_linear, kui_colors(ui));
    TEST_ASSERT_TRUE(kui_parse_color(ui, " #808080 ", &c));
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, kvg_color_srgba(128.0f / 255.0f, 0, 0, 1).c[0], c.c[0]);
    TEST_ASSERT_FALSE(kui_parse_color(ui, "nope", &c));
    const kui_el a = add(kui_root(ui), "box", NULL);
    kui_set_style(ui, a, "background: rgba(255, 128, 0, 0.5)");
    update(NULL);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, kvg_color_srgba(0, 128.0f / 255.0f, 0, 1).c[1], style_of(a)->background.c[1]);
    TEST_ASSERT_EQUAL_FLOAT(0.5f, style_of(a)->background.c[3]);
    kui_deinit(ui);
    kui_options options = { .colors = kui_colors_srgb };
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_init(&ui, &options));
    TEST_ASSERT_TRUE(kui_parse_color(ui, "#808080", &c));
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 128.0f / 255.0f, c.c[0]);
}

static void test_flex(void)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui,
        ".row { width: 200px; height: 40px; }"
        ".a { flex-grow: 1; height: 10px; } .b { flex: 2; height: 10px; } .c { width: 20px; height: 10px; flex-shrink: 0; }"
        ".spread { justify-content: space-between; align-items: center; } .low { align-self: end; }"));
    const kui_el row = add(kui_root(ui), "box", "row");
    const kui_el a = add(row, "box", "a");
    const kui_el b = add(row, "box", "b");
    const kui_el c = add(row, "box", "c");
    update(NULL);
    // 180 left: a 60, b 120 (the same per unit)
    TEST_ASSERT_EQUAL_FLOAT(60.0f, width_of(a));
    TEST_ASSERT_EQUAL_FLOAT(120.0f, width_of(b));
    TEST_ASSERT_EQUAL_FLOAT(20.0f, width_of(c));
    TEST_ASSERT_TRUE(kui__get(ui, c)->node.no_shrink);
    // spread (none growing), centered across, but one at the end
    kui_set_attr(ui, a, "class", "c");
    kui_set_attr(ui, b, "class", "c low");
    kui_set_attr(ui, row, "class", "row spread");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, kui_bounds(ui, a).min.x);
    TEST_ASSERT_EQUAL_FLOAT(90.0f, kui_bounds(ui, b).min.x);
    TEST_ASSERT_EQUAL_FLOAT(180.0f, kui_bounds(ui, c).min.x);
    TEST_ASSERT_EQUAL_FLOAT(15.0f, kui_bounds(ui, a).min.y);
    TEST_ASSERT_EQUAL_FLOAT(30.0f, kui_bounds(ui, b).min.y);
    kui_set_style(ui, row, "justify-content: space-evenly; align-items: start");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(35.0f, kui_bounds(ui, a).min.x);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, kui_bounds(ui, a).min.y);
    kui_set_style(ui, b, "flex: none; align-self: auto");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, kui_bounds(ui, b).min.y);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, kui__get(ui, b)->node.grow);
}

static void test_flex_wrap(void)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui,
        ".tags { width: 100px; flex-wrap: wrap; gap: 6px 10px; } .tag { width: 40px; height: 10px; }"));
    const kui_el tags = add(kui_root(ui), "box", "tags");
    kui_el t[3];
    for (int i = 0; i < 3; i++) t[i] = add(tags, "box", "tag");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(50.0f, kui_bounds(ui, t[1]).min.x);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, kui_bounds(ui, t[2]).min.x);
    TEST_ASSERT_EQUAL_FLOAT(16.0f, kui_bounds(ui, t[2]).min.y);
    TEST_ASSERT_EQUAL_FLOAT(26.0f, kui_bounds(ui, tags).max.y - kui_bounds(ui, tags).min.y);
    kui_set_style(ui, tags, "height: 60px; align-content: flex-end; row-gap: 0");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(40.0f, kui_bounds(ui, t[0]).min.y);
    TEST_ASSERT_EQUAL_FLOAT(50.0f, kui_bounds(ui, t[2]).min.y);
    kui_set_style(ui, tags, "flex-wrap: nowrap");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, kui_bounds(ui, t[2]).min.y);
}

static void test_grid(void)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui,
        ".g { display: grid; width: 170px; grid-template-columns: 50px repeat(2, 1fr); grid-auto-rows: 20px; gap: 4px 10px; }"
        ".wide { grid-column: span 2; } .placed { grid-column: 1; grid-row: 2 / span 2; }"
        ".lone { width: 10px; height: 10px; } .mm { grid-template-columns: minmax(30px, 1fr) 40px; }"));
    const kui_el g = add(kui_root(ui), "box", "g");
    kui_el c[5];
    c[0] = add(g, "box", NULL);
    c[1] = add(g, "box", "wide");
    c[2] = add(g, "box", "placed");
    c[3] = add(g, "box", "lone");
    c[4] = add(g, "box", NULL);
    update(NULL);
    // columns 50, 50, 50 (170 - 20 gaps: fr 50 each); rows 20
    const layz_bounds b0 = kui_bounds(ui, c[0]), b1 = kui_bounds(ui, c[1]), b2 = kui_bounds(ui, c[2]);
    TEST_ASSERT_EQUAL_FLOAT(50.0f, b0.max.x - b0.min.x);
    TEST_ASSERT_EQUAL_FLOAT(20.0f, b0.max.y - b0.min.y);
    TEST_ASSERT_EQUAL_FLOAT(60.0f, b1.min.x);
    TEST_ASSERT_EQUAL_FLOAT(110.0f, b1.max.x - b1.min.x);
    // placed: column 1, rows 2 and 3
    TEST_ASSERT_EQUAL_FLOAT(0.0f, b2.min.x);
    TEST_ASSERT_EQUAL_FLOAT(24.0f, b2.min.y);
    TEST_ASSERT_EQUAL_FLOAT(44.0f, b2.max.y - b2.min.y);
    // lone: its own size (not stretched), then the next cell
    const layz_bounds b3 = kui_bounds(ui, c[3]), b4 = kui_bounds(ui, c[4]);
    TEST_ASSERT_EQUAL_FLOAT(10.0f, b3.max.x - b3.min.x);
    TEST_ASSERT_EQUAL_FLOAT(60.0f, b3.min.x);
    TEST_ASSERT_EQUAL_FLOAT(24.0f, b3.min.y);
    TEST_ASSERT_EQUAL_FLOAT(120.0f, b4.min.x);
    // three rows: 68 tall
    TEST_ASSERT_EQUAL_FLOAT(68.0f, kui_bounds(ui, g).max.y - kui_bounds(ui, g).min.y);
    // centered in their cells
    kui_set_style(ui, g, "justify-items: center; align-items: center");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(80.0f, kui_bounds(ui, c[3]).min.x);
    TEST_ASSERT_EQUAL_FLOAT(29.0f, kui_bounds(ui, c[3]).min.y);
    // minmax: 1fr no narrower than 30
    kui_set_style(ui, g, "width: 60px");
    kui_set_attr(ui, g, "class", "g mm");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(30.0f, kui_bounds(ui, c[0]).max.x - kui_bounds(ui, c[0]).min.x);
}

static void test_align_stretch(void)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui, ".row { width: 100px; height: 40px; align-items: stretch; } .k { width: 10px; }"));
    const kui_el row = add(kui_root(ui), "box", "row");
    const kui_el a = add(row, "box", "k");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(40.0f, kui_bounds(ui, a).max.y - kui_bounds(ui, a).min.y);
}

static void test_layout_batch(void)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui,
        ".row { width: 100px; height: 10px; } .a { flex: 1; } .b { flex: 3; } .first { order: -1; }"
        ".pct { flex-basis: 30%; } .g { display: grid; width: 100px; grid-template-columns: 10px 20px; grid-auto-columns: 5px; justify-content: center; }"
        ".all { grid-column: 1 / -1; height: 5px; } .far { grid-column: 4; } .end { justify-self: end; width: 4px; }"
        ".d { grid-auto-flow: row dense; }"));
    // flex: n has a basis of 0: the room by weight, whatever their content
    const kui_el row = add(kui_root(ui), "box", "row");
    const kui_el a = add(row, "box", "a");
    const kui_el b = add(row, "box", "b");
    const kui_el c = add(row, "box", "first pct");
    update(NULL);
    // c first (order -1), 30 wide; a and b share 70
    TEST_ASSERT_EQUAL_FLOAT(0.0f, kui_bounds(ui, c).min.x);
    TEST_ASSERT_EQUAL_FLOAT(30.0f, kui_bounds(ui, c).max.x);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 17.5f, kui_bounds(ui, a).max.x - kui_bounds(ui, a).min.x);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 52.5f, kui_bounds(ui, b).max.x - kui_bounds(ui, b).min.x);
    TEST_ASSERT_EQUAL_FLOAT(30.0f, kui_bounds(ui, a).min.x);

    // a grid: 10 + 20, centered in 100 (with implicit column 3 (5) and 4 (5): 40 in all)
    const kui_el g = add(kui_root(ui), "box", "g");
    const kui_el all = add(g, "box", "all");
    const kui_el far = add(g, "box", "far");
    const kui_el end = add(g, "box", "end");
    update(NULL);
    const float x0 = kui_bounds(ui, g).min.x;
    TEST_ASSERT_EQUAL_FLOAT(x0 + 30.0f, kui_bounds(ui, all).min.x);
    TEST_ASSERT_EQUAL_FLOAT(30.0f, kui_bounds(ui, all).max.x - kui_bounds(ui, all).min.x);
    TEST_ASSERT_EQUAL_FLOAT(x0 + 65.0f, kui_bounds(ui, far).min.x);
    // end: auto-placed after far (row 2? far's in row 1's column 4): its cell's end
    TEST_ASSERT_EQUAL_FLOAT(4.0f, kui_bounds(ui, end).max.x - kui_bounds(ui, end).min.x);
    (void)end;
    kui_set_attr(ui, g, "class", "g d");
    update(NULL);
    TEST_ASSERT_TRUE(kui__get(ui, g)->grid->g.dense);
}

static void test_areas_and_baseline(void)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui,
        ".page { display: grid; width: 100px; grid-template-columns: 30px 1fr; grid-auto-rows: 10px;"
        "  grid-template-areas: \"head head\" \"side main\" \"side foot\"; }"
        ".head { grid-area: head; } .side { grid-area: side; } .main { grid-area: main; } .foot { grid-area: foot; }"
        ".at { grid-area: 1 / 2 / 2 / 3; }"));
    const kui_el page = add(kui_root(ui), "box", "page");
    // (in reverse: the areas place them)
    const kui_el foot = add(page, "box", "foot");
    const kui_el main = add(page, "box", "main");
    const kui_el side = add(page, "box", "side");
    const kui_el head = add(page, "box", "head");
    update(NULL);
    const layz_bounds h = kui_bounds(ui, head), sd = kui_bounds(ui, side), m = kui_bounds(ui, main), f = kui_bounds(ui, foot);
    TEST_ASSERT_EQUAL_FLOAT(100.0f, h.max.x - h.min.x);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, h.min.y);
    TEST_ASSERT_EQUAL_FLOAT(10.0f, sd.min.y);
    TEST_ASSERT_EQUAL_FLOAT(20.0f, sd.max.y - sd.min.y);
    TEST_ASSERT_EQUAL_FLOAT(30.0f, m.min.x);
    TEST_ASSERT_EQUAL_FLOAT(10.0f, m.min.y);
    TEST_ASSERT_EQUAL_FLOAT(20.0f, f.min.y);
    kui_set_attr(ui, head, "class", "at");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(30.0f, kui_bounds(ui, head).min.x);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, kui_bounds(ui, head).min.y);

    // baseline: texts of two sizes, their first baselines lined up
    kvg_api * const api = start_shaping();
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui,
        ".line { align-items: baseline; } .small { font-size: 10px; } .big { font-size: 30px; padding-top: 4px; }"));
    const kui_el line = add(kui_root(ui), "box", "line");
    const kui_el small = add(line, "text", "small");
    const kui_el big = add(line, "text", "big");
    kui_set_text(ui, small, "small");
    kui_set_text(ui, big, "Big");
    update(NULL);
    const kui__element * const se = kui__get(ui, small), * const be = kui__get(ui, big);
    const float sb = kui_bounds(ui, small).min.y + scripz_text_get_line(se->shaped, 0)->y;
    const float bb = kui_bounds(ui, big).min.y + 4.0f + scripz_text_get_line(be->shaped, 0)->y;
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, bb, sb);
    TEST_ASSERT_TRUE(kui_bounds(ui, small).min.y > 10.0f);
    stop_shaping(api);
}

static void test_auto_fill(void)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui,
        ".cards { display: grid; width: 230px; gap: 10px; grid-template-columns: repeat(auto-fill, minmax(50px, 1fr)); grid-auto-rows: 20px; }"
        ".fit { grid-template-columns: repeat(auto-fit, minmax(50px, 1fr)); }"
        ".tall { height: 100px; width: auto; display: flex; flex-direction: column; flex-wrap: wrap; } .k { width: 30px; height: 40px; }"));
    const kui_el cards = add(kui_root(ui), "box", "cards");
    kui_el c[5];
    for (int i = 0; i < 5; i++) c[i] = add(cards, "box", NULL);
    update(NULL);
    // 4 columns of 50 (and 3 gaps) in 230: 50 + 10/4 each
    const kui__element * const e = kui__get(ui, cards);
    TEST_ASSERT_EQUAL_UINT32(4u, e->grid->g.repeats);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 50.0f, kui_bounds(ui, c[0]).max.x - kui_bounds(ui, c[0]).min.x);
    TEST_ASSERT_EQUAL_FLOAT(30.0f, kui_bounds(ui, c[4]).min.y);
    // auto-fit, two cards: the empty columns collapse; two of 110
    for (int i = 2; i < 5; i++) kui_destroy(ui, c[i]);
    kui_set_attr(ui, cards, "class", "cards fit");
    update(NULL);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 110.0f, kui_bounds(ui, c[1]).max.x - kui_bounds(ui, c[1]).min.x);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 120.0f, kui_bounds(ui, c[1]).min.x - kui_bounds(ui, cards).min.x);

    // a wrapping column 100 tall: as wide as its lines (2 of 30, a gap 0)
    const kui_el tall = add(kui_root(ui), "box", "tall");
    for (int i = 0; i < 3; i++) add(tall, "box", "k");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(60.0f, kui_bounds(ui, tall).max.x - kui_bounds(ui, tall).min.x);
}

static void test_layout_finish(void)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui,
        ".rows { display: grid; width: 40px; height: 100px; row-gap: 5px; grid-template-rows: repeat(auto-fill, 20px); }"
        ".last { grid-row: -2 / -1; } .outer { height: 60px; } .half { height: 50%; flex-direction: column; flex-wrap: wrap; }"
        ".k { width: 10px; height: 20px; }"));
    const kui_el rows = add(kui_root(ui), "box", "rows");
    const kui_el last = add(rows, "box", "last");
    update(NULL);
    TEST_ASSERT_EQUAL_UINT32(4u, kui__get(ui, rows)->grid->g.row_repeats);
    TEST_ASSERT_EQUAL_FLOAT(75.0f, kui_bounds(ui, last).min.y - kui_bounds(ui, rows).min.y);
    // a wrapping column half a 60 tall box: 30, a line each; 3 wide
    const kui_el outer = add(kui_root(ui), "box", "outer");
    const kui_el half = add(outer, "box", "half");
    for (int i = 0; i < 3; i++) add(half, "box", "k");
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(30.0f, kui_bounds(ui, half).max.x - kui_bounds(ui, half).min.x);
}

/* ---- text selection ---- */

static void mouse(const float x, const float y, const layz_button buttons)
{
    const layz_input in = { .mouse = { x, y }, .buttons = buttons };
    update(&in);
}

// a press, a drag to another, a release
static void drag_mouse(const float x0, const float y0, const float x1, const float y1)
{
    mouse(x0, y0, 0);
    mouse(x0, y0, layz_button_left);
    mouse(0.5f * (x0 + x1), 0.5f * (y0 + y1), layz_button_left);
    mouse(x1, y1, layz_button_left);
    mouse(x1, y1, 0);
}

static void click_mouse(const float x, const float y, const int times)
{
    for (int i = 0; i < times; i++)
    {
        mouse(x, y, layz_button_left);
        mouse(x, y, 0);
    }
}

static const char * selected(void)
{
    static char text[256];
    const kvg_size n = kui_selected_text(ui, text, sizeof(text));
    TEST_ASSERT_TRUE(n < sizeof(text));
    return text;
}

// a codepoint's left in a text (monospace: as wide as each other)
static float x_at(const kui_el el, const kvg_u32 i)
{
    const kui__element * const e = kui__get(ui, el);
    return kui_bounds(ui, el).min.x + e->natural * (float)i / (float)kui__utf8_count(e->text);
}

static float mid_y(const kui_el el)
{
    const layz_bounds b = kui_bounds(ui, el);
    return 0.5f * (b.min.y + b.max.y);
}

// texts selected by the mouse, from one to another in the tree's order,
// copied; a press ends it; two clicks a word, three a line
static void test_text_selection(void)
{
    kvg_api * const api = start_shaping();
    kui_set_style(ui, kui_root(ui), "flex-direction: column; align-items: start");
    const kui_el a = add(kui_root(ui), "text", NULL), b = add(kui_root(ui), "text", NULL);
    kui_set_text(ui, a, "hello world");
    kui_set_text(ui, b, "second line");
    update(NULL);
    TEST_ASSERT_EQUAL_UINT32(0u, kui_selected_text(ui, NULL, 0));
    drag_mouse(x_at(a, 0) + 1.0f, mid_y(a), x_at(b, 6) + 1.0f, mid_y(b));
    TEST_ASSERT_EQUAL_STRING("hello world\nsecond", selected());
    kvg_u32 lo, hi;
    kui_selection(ui, a, &lo, &hi);
    TEST_ASSERT_EQUAL_UINT32(0u, lo);
    TEST_ASSERT_EQUAL_UINT32(11u, hi);
    kui_selection(ui, b, &lo, &hi);
    TEST_ASSERT_EQUAL_UINT32(0u, lo);
    TEST_ASSERT_EQUAL_UINT32(6u, hi);
    const layz_key copy[] = { key_of(KUI_KEY_C, KUI_MOD_SUPER) };
    type_keys(copy, 1);
    TEST_ASSERT_EQUAL_STRING("hello world\nsecond", ui->clipboard);
    // backwards: the same, in the tree's order
    drag_mouse(x_at(b, 6) + 1.0f, mid_y(b), x_at(a, 6) + 1.0f, mid_y(a));
    TEST_ASSERT_EQUAL_STRING("world\nsecond", selected());
    // past the texts' ends: to b's end
    drag_mouse(x_at(a, 6) + 1.0f, mid_y(a), 390.0f, 290.0f);
    TEST_ASSERT_EQUAL_STRING("world\nsecond line", selected());
    // a press: none
    click_mouse(x_at(a, 2), mid_y(a), 1);
    TEST_ASSERT_EQUAL_UINT32(0u, kui_selected_text(ui, NULL, 0));
    // a word, a line
    update(NULL);
    for (int i = 0; i < 30; i++) step(1.0f / 60.0f);
    click_mouse(x_at(a, 8), mid_y(a), 2);
    TEST_ASSERT_EQUAL_STRING("world", selected());
    for (int i = 0; i < 30; i++) step(1.0f / 60.0f);
    click_mouse(x_at(b, 2), mid_y(b), 3);
    TEST_ASSERT_EQUAL_STRING("second line", selected());
    // all of them (the focus in no input)
    const layz_key all[] = { key_of(KUI_KEY_A, KUI_MOD_CONTROL) };
    type_keys(all, 1);
    TEST_ASSERT_EQUAL_STRING("hello world\nsecond line", selected());
    // drawn: its rects (the hash changed by it)
    const kvg_u64 with = kui_draw_hash(ui);
    draw_frame(api);
    kui_select(ui, a, 0, 0);
    TEST_ASSERT_EQUAL_UINT32(0u, kui_selected_text(ui, NULL, 0));
    TEST_ASSERT_TRUE(with != kui_draw_hash(ui));
    draw_frame(api);
    // set by the app: a text's part
    kui_select(ui, b, 7, 2);
    TEST_ASSERT_EQUAL_STRING("cond ", selected());
    kui_selection(ui, b, &lo, &hi);
    TEST_ASSERT_EQUAL_UINT32(2u, lo);
    TEST_ASSERT_EQUAL_UINT32(7u, hi);
    stop_shaping(api);
}

// not selectable: a button's text (user-select: none in kui's sheet), a
// text of user-select: none (left out between others), a draggable's; a
// rich text's spans as one
static void test_text_selection_where(void)
{
    kvg_api * const api = start_shaping();
    kui_add_rules(ui, ".off { user-select: none; } .knob { width: 200px; height: 30px; }");
    kui_set_style(ui, kui_root(ui), "flex-direction: column; align-items: start");
    kui_el button = 0, a = 0, rich = 0, knob = 0;
    for (int frame = 0; frame < 2; frame++)
    {
        kui_begin(ui, 0);
        button = kui_open(ui, "button", "button", NULL);
        kui_text(ui, "label", NULL, "Press");
        kui_close(ui);
        a = kui_text(ui, "a", NULL, "first");
        kui_text(ui, "off", "off", "skipped");
        rich = kui_open(ui, "text", "rich", NULL);
        kui_span(ui, NULL, NULL, NULL, "Hello ");
        kui_span(ui, "b", NULL, NULL, "world");
        kui_close(ui);
        knob = kui_open(ui, "box", "knob", "knob");
        kui_draggable(ui, kvg_true);
        kui_text(ui, "grip", NULL, "drag me");
        kui_close(ui);
        kui_end(ui);
        update(NULL);
    }
    const layz_bounds bb = kui_bounds(ui, button);
    drag_mouse(bb.min.x + 4.0f, mid_y(button), x_at(a, 3), mid_y(a));
    TEST_ASSERT_EQUAL_UINT32(0u, kui_selected_text(ui, NULL, 0));
    const layz_bounds kb = kui_bounds(ui, knob);
    drag_mouse(kb.min.x + 4.0f, 0.5f * (kb.min.y + kb.max.y), x_at(a, 3), mid_y(a));
    TEST_ASSERT_EQUAL_UINT32(0u, kui_selected_text(ui, NULL, 0));
    TEST_ASSERT_TRUE((kui__get(ui, knob)->happened & 1u << layz_event_drag) != 0u);
    // a painter's element: the app's drag
    kui_el canvas = add(kui_root(ui), "canvas", NULL);
    kui_set_style(ui, canvas, "width: 100px; height: 40px");
    kui_set_attr(ui, canvas, "paint", "chart");
    update(NULL);
    const layz_bounds cb = kui_bounds(ui, canvas);
    drag_mouse(cb.min.x + 4.0f, cb.min.y + 4.0f, x_at(a, 3), mid_y(a));
    TEST_ASSERT_EQUAL_UINT32(0u, kui_selected_text(ui, NULL, 0));
    // from a, over the one of none, into the rich text
    const layz_bounds rb = kui_bounds(ui, rich);
    drag_mouse(x_at(a, 0) + 1.0f, mid_y(a), rb.max.x - 1.0f, mid_y(rich));
    TEST_ASSERT_EQUAL_STRING("first\nHello world", selected());
    const layz_key all[] = { key_of(KUI_KEY_A, KUI_MOD_SUPER) };
    type_keys(all, 1);
    TEST_ASSERT_EQUAL_STRING("first\nHello world", selected());
    draw_frame(api);
    stop_shaping(api);
}

// a centered text's carets where its glyphs are: from its line's start
static void test_text_selection_aligned(void)
{
    kvg_api * const api = start_shaping();
    kui_set_style(ui, kui_root(ui), "flex-direction: column; align-items: start");
    const kui_el el = add(kui_root(ui), "text", NULL);
    kui_set_style(ui, el, "width: 300px; text-align: center");
    kui_set_text(ui, el, "abcd");
    update(NULL);
    kui__element * const e = kui__get(ui, el);
    TEST_ASSERT_NOT_NULL(kui__carets(ui, e));
    const float start = 0.5f * (300.0f - e->natural);
    TEST_ASSERT_FLOAT_WITHIN(1.0f, start, e->carets[0].x);
    TEST_ASSERT_FLOAT_WITHIN(1.0f, start + 0.5f * e->natural, e->carets[2].x);
    // a press beside it: its start; after its middle, there
    drag_mouse(5.0f, mid_y(el), start + 0.5f * e->natural + 1.0f, mid_y(el));
    TEST_ASSERT_EQUAL_STRING("ab", selected());
    stop_shaping(api);
}

static void mouse_mods(const float x, const float y, const layz_button buttons, const kvg_u32 mods)
{
    const layz_input in = { .mouse = { x, y }, .buttons = buttons, .mods = mods };
    update(&in);
}

// a finger down at a point (none: lifted), dt on
static void finger(const float x, const float y, const kvg_bool down, const float dt)
{
    const layz_touch t = { .finger = 1u, .position = { x, y }, .down = kvg_true };
    const layz_input in = { .mouse = { -10.0f, -10.0f }, .touches = down ? &t : NULL, .touches_n = down ? 1u : 0u };
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, &in, dt, 400.0f, 300.0f));
}

// Shift: a press moving the selection's focus; a finger held: the word
// under it, its drag selecting on; a finger's drag otherwise scrolling,
// nothing selected
static void test_text_selection_extend_and_touch(void)
{
    kvg_api * const api = start_shaping();
    kui_set_style(ui, kui_root(ui), "flex-direction: column; align-items: start");
    const kui_el a = add(kui_root(ui), "text", NULL), b = add(kui_root(ui), "text", NULL);
    kui_set_text(ui, a, "hello world");
    kui_set_text(ui, b, "second line");
    update(NULL);
    click_mouse(x_at(a, 6) + 1.0f, mid_y(a), 1);
    for (int i = 0; i < 30; i++) step(1.0f / 60.0f);
    mouse_mods(x_at(b, 6) + 1.0f, mid_y(b), layz_button_left, KUI_MOD_SHIFT);
    mouse_mods(x_at(b, 6) + 1.0f, mid_y(b), 0, KUI_MOD_SHIFT);
    TEST_ASSERT_EQUAL_STRING("world\nsecond", selected());
    // (without Shift: a new one)
    for (int i = 0; i < 30; i++) step(1.0f / 60.0f);
    click_mouse(x_at(b, 2), mid_y(b), 1);
    TEST_ASSERT_EQUAL_UINT32(0u, kui_selected_text(ui, NULL, 0));

    // held: "world"; dragged into b
    finger(x_at(a, 8), mid_y(a), kvg_true, 1.0f / 60.0f);
    for (int i = 0; i < 40; i++) finger(x_at(a, 8), mid_y(a), kvg_true, 1.0f / 60.0f);
    TEST_ASSERT_EQUAL_STRING("world", selected());
    finger(x_at(a, 8), 0.5f * (mid_y(a) + mid_y(b)), kvg_true, 1.0f / 60.0f);
    finger(x_at(b, 6) + 1.0f, mid_y(b), kvg_true, 1.0f / 60.0f);
    finger(x_at(b, 6) + 1.0f, mid_y(b), kvg_false, 1.0f / 60.0f);
    TEST_ASSERT_EQUAL_STRING("world\nsecond", selected());
    // a tap ends it; a finger's quick drag selects nothing
    finger(x_at(a, 2), mid_y(a), kvg_true, 1.0f / 60.0f);
    finger(x_at(a, 2), mid_y(a), kvg_false, 1.0f / 60.0f);
    TEST_ASSERT_EQUAL_UINT32(0u, kui_selected_text(ui, NULL, 0));
    finger(x_at(a, 0) + 1.0f, mid_y(a), kvg_true, 1.0f / 60.0f);
    finger(x_at(a, 5), mid_y(b), kvg_true, 1.0f / 60.0f);
    finger(x_at(a, 5), mid_y(b), kvg_false, 1.0f / 60.0f);
    TEST_ASSERT_EQUAL_UINT32(0u, kui_selected_text(ui, NULL, 0));
    stop_shaping(api);
}

// dragged below its scroller: it scrolls on (the mouse held still), the
// selection with it, to its last line
static void test_text_selection_autoscroll(void)
{
    kvg_api * const api = start_shaping();
    kui_set_style(ui, kui_root(ui), "flex-direction: column; align-items: start");
    const kui_el box = add(kui_root(ui), "scroll", NULL);
    kui_set_style(ui, box, "height: 60px; width: 200px; flex-direction: column");
    kui_el lines[12];
    char name[16];
    for (int i = 0; i < 12; i++)
    {
        lines[i] = add(box, "text", NULL);
        snprintf(name, sizeof(name), "line %02d", i);
        kui_set_text(ui, lines[i], name);
    }
    update(NULL);
    const layz_bounds v = kui_bounds(ui, box);
    TEST_ASSERT_TRUE(kui_bounds(ui, lines[11]).min.y > v.max.y);
    mouse(x_at(lines[0], 0) + 1.0f, mid_y(lines[0]), 0);
    mouse(x_at(lines[0], 0) + 1.0f, mid_y(lines[0]), layz_button_left);
    mouse(x_at(lines[0], 0) + 1.0f, v.max.y + 20.0f, layz_button_left);
    for (int i = 0; i < 120; i++) mouse(x_at(lines[0], 0) + 1.0f, v.max.y + 20.0f, layz_button_left);
    TEST_ASSERT_TRUE(kui__get(ui, box)->node.scroll.y < -100.0f);
    mouse(x_at(lines[0], 0) + 1.0f, v.max.y + 20.0f, 0);
    char text[256];
    kui_selected_text(ui, text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING_LEN("line 00\nline 01", text, 15);
    TEST_ASSERT_NOT_NULL(strstr(text, "line 11"));
    // let go: no more
    const float at = kui__get(ui, box)->node.scroll.y;
    step(0.5f);
    TEST_ASSERT_EQUAL_FLOAT(at, kui__get(ui, box)->node.scroll.y);
    stop_shaping(api);
}

// shortcuts (kui_pressed): the last update's keys with exactly their
// modifiers, none while an input has the focus (its own), again once a
// press elsewhere takes it away
static void test_pressed(void)
{
    const layz_key undo[] = { key_of(KUI_KEY_Z, KUI_MOD_SUPER), { .key = KUI_KEY_Z, .mods = KUI_MOD_SUPER, .action = layz_key_release } };
    update(NULL);
    type_keys(undo, 2);
    TEST_ASSERT_EQUAL_UINT32(1u, kui_pressed(ui, KUI_KEY_Z, KUI_MOD_SUPER));
    TEST_ASSERT_EQUAL_UINT32(0u, kui_pressed(ui, KUI_KEY_Z, KUI_MOD_SUPER | KUI_MOD_SHIFT));
    TEST_ASSERT_EQUAL_UINT32(0u, kui_pressed(ui, KUI_KEY_Z, KUI_MOD_CONTROL));
    update(NULL);
    TEST_ASSERT_EQUAL_UINT32(0u, kui_pressed(ui, KUI_KEY_Z, KUI_MOD_SUPER));
    // (an input's: its undo, not the app's)
    const kui_el el = make_input();
    type_text("one");
    type_keys(undo, 1);
    TEST_ASSERT_EQUAL_UINT32(0u, kui_pressed(ui, KUI_KEY_Z, KUI_MOD_SUPER));
    TEST_ASSERT_EQUAL_STRING("", kui_get_value(ui, el));
    // (a press outside it: the app's again)
    const layz_input down = { .mouse = { 390.0f, 290.0f }, .buttons = layz_button_left }, up = { .mouse = { 390.0f, 290.0f } };
    update(&down);
    update(&up);
    TEST_ASSERT_FALSE(kui_focused(ui, el));
    type_keys(undo, 1);
    TEST_ASSERT_EQUAL_UINT32(1u, kui_pressed(ui, KUI_KEY_Z, KUI_MOD_SUPER));
}

// the pointer's cursor: text over text and inputs, default over buttons,
// its cursor style's (inherited), text while selecting
static void test_cursor(void)
{
    kvg_api * const api = start_shaping();
    kui_set_style(ui, kui_root(ui), "flex-direction: column; align-items: start");
    const kui_el t = add(kui_root(ui), "text", NULL);
    kui_set_text(ui, t, "words");
    const kui_el button = add(kui_root(ui), "button", NULL);
    const kui_el label = add(button, "text", NULL);
    kui_set_text(ui, label, "Go");
    const kui_el input = add(kui_root(ui), "input", NULL);
    const kui_el link = add(kui_root(ui), "box", NULL);
    kui_set_style(ui, link, "cursor: pointer; padding: 4px");
    const kui_el inside = add(link, "text", NULL);
    kui_set_text(ui, inside, "link");
    update(NULL);
    TEST_ASSERT_EQUAL_UINT32(kui_cursor_default, kui_get_cursor(ui));
    const struct { kui_el el; kui_cursor cursor; } cases[] = {
        { t, kui_cursor_text }, { label, kui_cursor_default }, { input, kui_cursor_text }, { inside, kui_cursor_pointer }, { link, kui_cursor_pointer },
    };
    for (int i = 0; i < 5; i++)
    {
        const layz_bounds b = kui_bounds(ui, cases[i].el);
        mouse(b.min.x + 1.0f, mid_y(cases[i].el), 0);
        TEST_ASSERT_EQUAL_UINT32(cases[i].cursor, kui_get_cursor(ui));
    }
    mouse(390.0f, 290.0f, 0);
    TEST_ASSERT_EQUAL_UINT32(kui_cursor_default, kui_get_cursor(ui));
    // (dragging a selection out over nothing)
    mouse(x_at(t, 0) + 1.0f, mid_y(t), 0);
    mouse(x_at(t, 0) + 1.0f, mid_y(t), layz_button_left);
    mouse(390.0f, 290.0f, layz_button_left);
    TEST_ASSERT_EQUAL_UINT32(kui_cursor_text, kui_get_cursor(ui));
    mouse(390.0f, 290.0f, 0);
    TEST_ASSERT_EQUAL_UINT32(kui_cursor_default, kui_get_cursor(ui));
    kui_set_style(ui, t, "cursor: nesw-resize");
    mouse(x_at(t, 1), mid_y(t), 0);
    TEST_ASSERT_EQUAL_UINT32(kui_cursor_nesw_resize, kui_get_cursor(ui));
    stop_shaping(api);
}

// an element's box as laid out (kui_box_model), a grid's tracks
// (kui_grid_tracks), states forced on (kui_force_state: its :hover style)
static void test_box_model_and_forced_states(void)
{
    kui_add_rules(ui, ".g { display: grid; grid-template-columns: 50px 1fr; grid-template-rows: 20px 30px; gap: 4px 6px; padding: 3px 5px; width: 200px; }"
        " .h { width: 10px; height: 10px; } .h:hover { width: 40px; } .h:active { width: 60px; }");
    const kui_el g = add(kui_root(ui), "box", "g");
    for (int i = 0; i < 4; i++) add(g, "box", NULL);
    const kui_el h = add(kui_root(ui), "box", "h");
    update(NULL);
    float pad[4], gaps[2];
    kvg_bool row = kvg_false, grid = kvg_false;
    TEST_ASSERT_TRUE(kui_box_model(ui, g, pad, gaps, &row, &grid));
    TEST_ASSERT_TRUE(grid);
    TEST_ASSERT_EQUAL_FLOAT(5.0f, pad[0]);
    TEST_ASSERT_EQUAL_FLOAT(3.0f, pad[1]);
    float sizes[8];
    kvg_u32 cols = 0, rows = 0;
    TEST_ASSERT_EQUAL_UINT32(4u, kui_grid_tracks(ui, g, sizes, 8, &cols, &rows));
    TEST_ASSERT_EQUAL_UINT32(2u, cols);
    TEST_ASSERT_EQUAL_UINT32(2u, rows);
    TEST_ASSERT_EQUAL_FLOAT(50.0f, sizes[0]);
    // (200 less 10 of padding, 50 and a 6 gap: the fr's 134)
    TEST_ASSERT_EQUAL_FLOAT(200.0f - 10.0f - 50.0f - gaps[0], sizes[1]);
    TEST_ASSERT_EQUAL_FLOAT(20.0f, sizes[2]);
    TEST_ASSERT_EQUAL_FLOAT(30.0f, sizes[3]);
    TEST_ASSERT_EQUAL_UINT32(0u, kui_grid_tracks(ui, h, sizes, 8, &cols, &rows));
    kui_force_state(ui, h, kvg_true, kvg_false);
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(40.0f, width_of(h));
    kui_force_state(ui, h, kvg_true, kvg_true);
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(60.0f, width_of(h));
    kui_force_state(ui, h, kvg_false, kvg_false);
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(10.0f, width_of(h));
}

/* ---- layouts (kuilayout.h's runtime) ---- */

static const char * const layout_text =
    "import { layout, props, events, slots, variants, hosts, breakpoints } from \"kui/layout\";\n"
    "\n"
    "export const Item = layout({\n"
    "  props: props({ label: \"string\", on: \"bool\" }),\n"
    "  events: events({ press: [\"number\"] }),\n"
    "  variants: variants({ on: \"on\" }),\n"
    "  css: `.item { width: 40px; height: 10px; } .item.on { width: 60px; }`,\n"
    "  render: ({ label, on }) => (\n"
    "    <button class=\"item\" id={label} onClick={press(7)}>{label}</button>\n"
    "  ),\n"
    "});\n"
    "\n"
    "export const List = layout({\n"
    "  props: props({ items: \"list<string>\", picked: \"number\", open: \"bool\", size: \"enum<small|large>\" }),\n"
    "  events: events({ pick: [\"number\"], seven: [\"number\"] }),\n"
    "  slots: slots([\"extra\"]),\n"
    "  variants: variants({ size: \"size\" }),\n"
    "  hosts: hosts([\"game\"]),\n"
    "  breakpoints: breakpoints({ narrow: \"width < 300\", big: \"window.width >= 400\" }),\n"
    "  css: `.list { width: grow; flex-direction: column; }`,\n"
    "  render: ({ items, picked, open, size }) => (\n"
    "    <box class=\"list\" id=\"list\">\n"
    "      <Item each={items} label={item} on={eq(index, picked)} onPress={pick(index)} />\n"
    "      <text id=\"score\">{format(game.score, \"{0:0.0} pts\")}</text>\n"
    "      <box each={items} key=\"index\" id={format(index, \"row{0}\")} class={choose(last, \"last\", \"row\")} />\n"
    "      <box id=\"shown\" if={open} style={{ width: percent(game.hp), opacity: 0.5 }} />\n"
    "      <slot name=\"extra\" />\n"
    "      <Item label=\"seven\" onPress=\"seven\" />\n"
    "    </box>\n"
    "  ),\n"
    "});\n";

typedef struct layout_host
{
    char events[8][32];
    double args[8];
    int events_n;
} layout_host;

static int layout_host_read(void * const userdata, const char * const path, kuilayout_value * const out)
{
    (void)userdata;
    if (strcmp(path, "game.score") == 0) { *out = kuilayout_number_value(4.5); return 1; }
    if (strcmp(path, "game.hp") == 0) { *out = kuilayout_number_value(0.25); return 1; }
    return 0;
}

static void layout_event(void * const userdata, const char * const name, const kuilayout_value * const args, const unsigned n)
{
    layout_host * const h = (layout_host *)userdata;
    if (h->events_n >= 8) return;
    snprintf(h->events[h->events_n], sizeof(h->events[0]), "%s", name);
    h->args[h->events_n++] = n > 0u && args[0].kind == kuilayout_number ? args[0].number : -1.0;
}

static void layout_slot(void * const userdata, const char * const name)
{
    (void)userdata;
    if (strcmp(name, "extra") == 0) { kui_leaf(ui, "box", NULL, NULL); kui_id(ui, "extra"); }
}

static void build_layout(kuilayout_doc * const doc, const kuilayout_value * const props, layout_host * const host)
{
    const kuilayout_env env = { .userdata = host, .host = layout_host_read, .event = layout_event, .slot = layout_slot };
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_begin(ui, 0));
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_build(doc, ui, "List", NULL, props, &env));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_end(ui));
    update(NULL);
}

static void click_on(const char * const id)
{
    const layz_bounds b = kui_bounds(ui, kui_find(ui, id));
    click_at((b.min.x + b.max.x) * 0.5f, (b.min.y + b.max.y) * 0.5f);
}

// a layout's component built into kui: its props and host's fields read,
// repeats, conditions, variants and breakpoints as classes, its css added,
// slots filled by the host, events raised through a nested component's use
static void test_layout_runtime(void)
{
    kuilayout_doc * doc = NULL;
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_doc_init_alloc(&doc, &mems_system_allocator));
    kuilayout_problem problem;
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_parse(doc, layout_text, strlen(layout_text), &problem));
    TEST_ASSERT_EQUAL_UINT(0, kuilayout_check(doc, NULL, 0));
    kuilayout_value props;
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_parse_value(doc,
        "{ items: [\"a\", \"b\", \"c\"], picked: 1, open: false, size: \"large\" }", &props, &problem));
    layout_host host = { 0 };
    build_layout(doc, &props, &host);
    const kvg_u32 rules = ui->rules_n;
    build_layout(doc, &props, &host);
    // (its components' css added once, not each build)
    TEST_ASSERT_EQUAL_UINT32(rules, ui->rules_n);
    // repeated, the picked one on (its variant's class: wider)
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, kui_find(ui, "a"));
    TEST_ASSERT_TRUE(kui_has_class(ui, kui_find(ui, "b"), "on"));
    TEST_ASSERT_FALSE(kui_has_class(ui, kui_find(ui, "a"), "on"));
    TEST_ASSERT_EQUAL_FLOAT(60.0f, width_of(kui_find(ui, "b")));
    TEST_ASSERT_EQUAL_FLOAT(40.0f, width_of(kui_find(ui, "a")));
    TEST_ASSERT_EQUAL_STRING("b", kui__get(ui, kui_find(ui, "b"))->text);
    // a host's field, formatted
    TEST_ASSERT_EQUAL_STRING("4.5 pts", kui__get(ui, kui_find(ui, "score"))->text);
    // last in a repeat
    TEST_ASSERT_TRUE(kui_has_class(ui, kui_find(ui, "row0"), "row"));
    TEST_ASSERT_TRUE(kui_has_class(ui, kui_find(ui, "row2"), "last"));
    // its root: an enum variant, a breakpoint by the window (400 wide), not
    // one by its own box (400 wide too)
    const kui_el list = kui_find(ui, "list");
    TEST_ASSERT_TRUE(kui_has_class(ui, list, "size-large"));
    TEST_ASSERT_TRUE(kui_has_class(ui, list, "big"));
    TEST_ASSERT_FALSE(kui_has_class(ui, list, "narrow"));
    // not shown; the host's slot
    TEST_ASSERT_EQUAL_UINT32(0u, kui_find(ui, "shown"));
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, kui_find(ui, "extra"));
    // shown: its style's percent of a host's field
    kuilayout_value open = kuilayout_bool_value(1);
    kuilayout_value_free(doc, &props.items[2]);
    props.items[2] = open;
    build_layout(doc, &props, &host);
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, kui_find(ui, "shown"));
    TEST_ASSERT_EQUAL_FLOAT(100.0f, width_of(kui_find(ui, "shown")));
    TEST_ASSERT_EQUAL_FLOAT(0.5f, style_of(kui_find(ui, "shown"))->opacity);
    // a click on c: its press(7) raises List's pick(2) (its use's handler);
    // on seven: press(7) raises seven (by name, with its args)
    click_on("c");
    build_layout(doc, &props, &host);
    click_on("seven");
    build_layout(doc, &props, &host);
    TEST_ASSERT_EQUAL_INT(2, host.events_n);
    TEST_ASSERT_EQUAL_STRING("pick", host.events[0]);
    TEST_ASSERT_EQUAL_FLOAT(2.0f, (float)host.args[0]);
    TEST_ASSERT_EQUAL_STRING("seven", host.events[1]);
    TEST_ASSERT_EQUAL_FLOAT(7.0f, (float)host.args[1]);
    // the list shorter: the gone item's elements gone
    kuilayout_value_free(doc, &props.items[0]);
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_parse_value(doc, "[\"a\"]", &props.items[0], &problem));
    build_layout(doc, &props, &host);
    TEST_ASSERT_EQUAL_UINT32(0u, kui_find(ui, "b"));
    TEST_ASSERT_TRUE(kui_has_class(ui, kui_find(ui, "row0"), "last"));
    kuilayout_value_free(doc, &props);
    kuilayout_doc_deinit_alloc(doc, &mems_system_allocator);
}

// a layout's components' css scoped to each: the same class in two
// components styled by each one's own rules, their :hover too; :root's
// global
static void test_layout_scoped_css(void)
{
    static const char text[] =
        "import { layout } from \"kui/layout\";\n"
        "\n"
        "export const A = layout({\n"
        "  css: `.x { width: 10px; height: 5px; } .x:hover { width: 15px; }`,\n"
        "  render: () => (\n"
        "    <box class=\"x\" id=\"a\" />\n"
        "  ),\n"
        "});\n"
        "\n"
        "export const B = layout({\n"
        "  css: `:root { --w: 7px; } .x { width: 20px; height: 5px; } .y .x { width: 30px; }`,\n"
        "  render: () => (\n"
        "    <box class=\"y\" id=\"b\">\n"
        "      <box class=\"x\" id=\"bx\" />\n"
        "    </box>\n"
        "  ),\n"
        "});\n"
        "\n"
        "export const Both = layout({\n"
        "  css: `.x { min-height: 7px; }`,\n"
        "  render: () => (\n"
        "    <box style={{ flexDirection: \"column\" }}>\n"
        "      <A />\n"
        "      <B />\n"
        "      <box class=\"x\" id=\"outside\" />\n"
        "    </box>\n"
        "  ),\n"
        "});\n";
    kuilayout_doc * doc = NULL;
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_doc_init_alloc(&doc, &mems_system_allocator));
    kuilayout_problem problem;
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_parse(doc, text, strlen(text), &problem));
    for (int i = 0; i < 2; i++)
    {
        TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_begin(ui, 0));
        TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_build(doc, ui, "Both", NULL, NULL, NULL));
        TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_end(ui));
        update(NULL);
    }
    // (A's .x on its root; B's .y .x inside B; an element outside both: neither's)
    TEST_ASSERT_EQUAL_FLOAT(10.0f, width_of(kui_find(ui, "a")));
    TEST_ASSERT_EQUAL_FLOAT(30.0f, width_of(kui_find(ui, "bx")));
    TEST_ASSERT_TRUE(width_of(kui_find(ui, "outside")) != 10.0f && width_of(kui_find(ui, "outside")) != 20.0f);
    TEST_ASSERT_TRUE(kui_has_class(ui, kui_find(ui, "a"), "kl-A"));
    // (Both's .x: its own elements' and a child's root (a's: in Both's scope
    // too), not inside a child (bx keeps B's 5 high))
    TEST_ASSERT_EQUAL_FLOAT(7.0f, kui_bounds(ui, kui_find(ui, "a")).max.y - kui_bounds(ui, kui_find(ui, "a")).min.y);
    TEST_ASSERT_EQUAL_FLOAT(5.0f, kui_bounds(ui, kui_find(ui, "bx")).max.y - kui_bounds(ui, kui_find(ui, "bx")).min.y);
    TEST_ASSERT_EQUAL_FLOAT(7.0f, kui_bounds(ui, kui_find(ui, "outside")).max.y - kui_bounds(ui, kui_find(ui, "outside")).min.y);
    // (A's :hover scoped too)
    kui_force_state(ui, kui_find(ui, "a"), kvg_true, kvg_false);
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(15.0f, width_of(kui_find(ui, "a")));
    kuilayout_doc_deinit_alloc(doc, &mems_system_allocator);
}

// a use's class and style its component's root's (its own style first, the
// use's after it), unless the component has a prop of that name; a removed
// style gone from the element kept from the last build
static void test_layout_use_forwards(void)
{
    static const char text[] =
        "import { layout, props } from \"kui/layout\";\n"
        "\n"
        "export const Pill = layout({\n"
        "  render: () => (\n"
        "    <box id=\"pill\" style={{ width: 10, height: 5 }} />\n"
        "  ),\n"
        "});\n"
        "\n"
        "export const Own = layout({\n"
        "  props: props({ style: \"string\" }),\n"
        "  render: ({ style }) => (\n"
        "    <box id=\"own\" style={{ width: 10, height: 5 }} />\n"
        "  ),\n"
        "});\n"
        "\n"
        "export const Uses = layout({\n"
        "  css: `.tall { min-height: 9px; }`,\n"
        "  render: () => (\n"
        "    <box style={{ flexDirection: \"column\", alignItems: \"start\" }}>\n"
        "      <Pill class=\"tall\" style={{ width: 40 }} />\n"
        "      <Own class=\"tall\" style=\"width: 40px\" />\n"
        "    </box>\n"
        "  ),\n"
        "});\n";
    kuilayout_doc * doc = NULL;
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_doc_init_alloc(&doc, &mems_system_allocator));
    kuilayout_problem problem;
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_parse(doc, text, strlen(text), &problem));
    for (int i = 0; i < 2; i++)
    {
        TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_begin(ui, 0));
        TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_build(doc, ui, "Uses", NULL, NULL, NULL));
        TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_end(ui));
        update(NULL);
    }
    const kui_el pill = kui_find(ui, "pill"), own = kui_find(ui, "own");
    TEST_ASSERT_EQUAL_FLOAT(40.0f, width_of(pill));
    TEST_ASSERT_EQUAL_FLOAT(9.0f, kui_bounds(ui, pill).max.y - kui_bounds(ui, pill).min.y);
    TEST_ASSERT_TRUE(kui_has_class(ui, pill, "tall"));
    // (Own's style a prop: its root's own; its class still forwarded)
    TEST_ASSERT_EQUAL_FLOAT(10.0f, width_of(own));
    TEST_ASSERT_TRUE(kui_has_class(ui, own, "tall"));
    // (the use's style removed: the root's own again)
    const unsigned uses_root = doc->components[kuilayout_find_component(doc, "Uses")]->root;
    const unsigned use = kuilayout_node_of(doc, uses_root)->children[0];
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_set_attr(doc, use, "style", NULL));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_begin(ui, 0));
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_build(doc, ui, "Uses", NULL, NULL, NULL));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_end(ui));
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(10.0f, width_of(kui_find(ui, "pill")));
    kuilayout_doc_deinit_alloc(doc, &mems_system_allocator);
}

// size classes (kui_set_size_classes): worked out as it's laid out, and
// styled in the same update (the first one too); by its parent's box and
// the area; gone as the size goes
static void test_size_classes(void)
{
    kui_add_rules(ui, ".p { width: 400px; } .c { height: 10px; } .c.wide { height: 50px; } .c.big { width: 30px; }");
    const kui_el p = add(kui_root(ui), "box", "p");
    const kui_el c = add(p, "box", "c");
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_size_classes(ui, c, "wide: width >= 300; big: window.width > 350 and window.height > 100; tiny: width < 10"));
    update(NULL);
    TEST_ASSERT_TRUE(kui_has_class(ui, c, "wide"));
    TEST_ASSERT_TRUE(kui_has_class(ui, c, "big"));
    TEST_ASSERT_FALSE(kui_has_class(ui, c, "tiny"));
    TEST_ASSERT_EQUAL_FLOAT(50.0f, kui_bounds(ui, c).max.y - kui_bounds(ui, c).min.y);
    TEST_ASSERT_EQUAL_FLOAT(30.0f, width_of(c));
    // (its parent narrower: not wide, in the same update)
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_style(ui, p, "width: 200px"));
    update(NULL);
    TEST_ASSERT_FALSE(kui_has_class(ui, c, "wide"));
    TEST_ASSERT_EQUAL_FLOAT(10.0f, kui_bounds(ui, c).max.y - kui_bounds(ui, c).min.y);
    // (its spec gone: its classes too)
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_set_size_classes(ui, c, NULL));
    update(NULL);
    TEST_ASSERT_FALSE(kui_has_class(ui, c, "big"));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_layout_properties);
    RUN_TEST(test_anchor_layout);
    RUN_TEST(test_transforms);
    RUN_TEST(test_part_pools);
    RUN_TEST(test_layout_runtime);
    RUN_TEST(test_box_model_and_forced_states);
    RUN_TEST(test_layout_scoped_css);
    RUN_TEST(test_layout_use_forwards);
    RUN_TEST(test_size_classes);
    RUN_TEST(test_transform_transitions);
    RUN_TEST(test_transformed_text_hit);
    RUN_TEST(test_cascade);
    RUN_TEST(test_color_function);
    RUN_TEST(test_scrollbar_color_inherits);
    RUN_TEST(test_selectors_and_inheritance);
    RUN_TEST(test_vars_and_c_rules);
    RUN_TEST(test_absolute);
    RUN_TEST(test_button_states_and_clicks);
    RUN_TEST(test_scroll);
    RUN_TEST(test_handles);
    RUN_TEST(test_radii);
    RUN_TEST(test_parse_errors);
    RUN_TEST(test_immediate_keeps_elements);
    RUN_TEST(test_immediate_reorders_and_removes);
    RUN_TEST(test_immediate_unkeyed_by_place);
    RUN_TEST(test_immediate_index_and_tags);
    RUN_TEST(test_immediate_mixes_with_retained);
    RUN_TEST(test_immediate_button_and_decorators);
    RUN_TEST(test_positions);
    RUN_TEST(test_transitions);
    RUN_TEST(test_drag);
    RUN_TEST(test_size_transitions);
    RUN_TEST(test_layout_transitions);
    RUN_TEST(test_layout_moves);
    RUN_TEST(test_layout_collapse);
    RUN_TEST(test_eases_and_animz);
    RUN_TEST(test_destroyed_mid_transition);
    RUN_TEST(test_components);
    RUN_TEST(test_component_keep);
    RUN_TEST(test_fmt_and_headless_text);
    RUN_TEST(test_input_typing);
    RUN_TEST(test_input_undo);
    RUN_TEST(test_pressed);
    RUN_TEST(test_input_graphemes_and_words);
    RUN_TEST(test_rich_text);
    RUN_TEST(test_textarea_lines);
    RUN_TEST(test_textarea_edits_placed);
    RUN_TEST(test_textarea_typing_flat);
    RUN_TEST(test_textarea_undo);
    RUN_TEST(test_textarea_wrapped);
    RUN_TEST(test_textarea_long);
    RUN_TEST(test_input_mouse_and_scroll);
    RUN_TEST(test_input_value_and_immediate);
    RUN_TEST(test_backdrop_filter);
    RUN_TEST(test_select);
    RUN_TEST(test_select_immediate);
    RUN_TEST(test_select_scrolls);
    RUN_TEST(test_painter);
    RUN_TEST(test_filter_and_blend);
    RUN_TEST(test_text_stroke);
    RUN_TEST(test_painter_overflow);
    RUN_TEST(test_transformed_in_clip);
    RUN_TEST(test_clock);
    RUN_TEST(test_color_spaces);
    RUN_TEST(test_flex);
    RUN_TEST(test_flex_wrap);
    RUN_TEST(test_grid);
    RUN_TEST(test_align_stretch);
    RUN_TEST(test_layout_batch);
    RUN_TEST(test_areas_and_baseline);
    RUN_TEST(test_auto_fill);
    RUN_TEST(test_layout_finish);
    RUN_TEST(test_text_selection);
    RUN_TEST(test_text_selection_where);
    RUN_TEST(test_text_selection_aligned);
    RUN_TEST(test_text_selection_extend_and_touch);
    RUN_TEST(test_text_selection_autoscroll);
    RUN_TEST(test_cursor);
    RUN_TEST(test_pixel_fonts);
    RUN_TEST(test_sprites);
    RUN_TEST(test_snap);
    RUN_TEST(test_pixel_root);
    RUN_TEST(test_scale_root);
    RUN_TEST(test_pointer_events);
    RUN_TEST(test_sprite_src);
    RUN_TEST(test_sprite_sheets);
    return UNITY_END();
}
