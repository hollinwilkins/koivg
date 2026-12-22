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
#define LAYZ_IMPLEMENTATION
#define KUI_IMPLEMENTATION

#include "koivg.h"
#include "layz.h"
#include "kui.h"

// kui without a koivg api: elements without text (styles, layout, input)

static kui * ui;

void setUp(void)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_init(&ui, NULL));
}

void tearDown(void)
{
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
    TEST_ASSERT_EQUAL_FLOAT(0.5f, style_of(inner)->opacity);

    // moved out: restyled
    kui_remove(ui, inner);
    kui_append(ui, kui_root(ui), inner);
    update(NULL);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, style_of(inner)->radii[2]);
    TEST_ASSERT_EQUAL_FLOAT(16.0f, style_of(inner)->font_size);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, style_of(inner)->opacity);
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
    TEST_ASSERT_EQUAL_INT(2, kui__get(ui, pin)->node.order);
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

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_layout_properties);
    RUN_TEST(test_cascade);
    RUN_TEST(test_selectors_and_inheritance);
    RUN_TEST(test_vars_and_c_rules);
    RUN_TEST(test_absolute);
    RUN_TEST(test_button_states_and_clicks);
    RUN_TEST(test_scroll);
    RUN_TEST(test_handles);
    RUN_TEST(test_radii);
    RUN_TEST(test_parse_errors);
    return UNITY_END();
}
