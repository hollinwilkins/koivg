#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

#include "unity.h"
#include "unity_internals.h"

#define MEMS_IMPLEMENTATION
#include "hw_mems.h"
#define KUILAYOUT_IMPLEMENTATION
#include "kuilayout.h"

// a counting allocator (every allocation given back?), failing from its
// nth allocation on when fail_at is set
typedef struct counting
{
    long live, made, fail_at;
} counting;

static void * counting_alloc(void * const context, const mems_size alignment, const mems_size size)
{
    counting * const c = (counting *)context;
    if (c->fail_at > 0 && c->made + 1 >= c->fail_at) return NULL;
    c->made++, c->live++;
    return mems_system_alloc(alignment, size);
}

static void * counting_realloc(void * const context, void * const buffer, const mems_size alignment, const mems_size size)
{
    counting * const c = (counting *)context;
    if (c->fail_at > 0 && c->made + 1 >= c->fail_at) return NULL;
    c->made++;
    if (buffer == NULL) c->live++;
    return mems_system_realloc(buffer, alignment, size);
}

static void counting_free(void * const context, void * const buffer)
{
    counting * const c = (counting *)context;
    if (buffer != NULL) c->live--;
    mems_system_free(buffer);
}

static const mems_allocator_vtable counting_vtable = { counting_alloc, counting_realloc, counting_free };

static counting counts;
static mems_allocator allocator;
static kuilayout_doc * doc;

// hud.kui.jsx as the editor writes it
static const char * const hud =
    "// hud.kui.jsx: the game's HUD\n"
    "// (written by the koivg layout editor)\n"
    "\n"
    "import { layout, props, events, slots, variants, hosts, breakpoints } from \"kui/layout\";\n"
    "import { Bar } from \"./bars.kui.jsx\";\n"
    "\n"
    "// a hotbar's slot\n"
    "export const Slot = layout({\n"
    "  props: props({ item: \"string\", picked: \"bool\" }, { item: \"Sword\", picked: false }),\n"
    "  events: events({ press: [] }),\n"
    "  variants: variants({ picked: \"picked\" }),\n"
    "  css: `\n"
    "    .slot { width: 44px; height: 44px; border-radius: 6px; background: #2c3a52; }\n"
    "    .slot:hover { background: #34445f; }\n"
    "  `,\n"
    "  render: ({ item, picked }) => (\n"
    "    <box class=\"slot\" onClick=\"press\">\n"
    "      <text style={{ fontSize: 11 }}>{item}</text>\n"
    "    </box>\n"
    "  ),\n"
    "});\n"
    "\n"
    "export const Hud = layout({\n"
    "  props: props({ items: \"list<string>\", picked: \"number\", log: \"list<string>\", open: \"bool\", size: \"enum<small|large>\" }, "
    "{ items: [\"Sword\", \"Bow\"], picked: 0, log: [\"Entered the old mill.\"], open: false }),\n"
    "  events: events({ pick: [\"number\"], toggleBag: [] }),\n"
    "  slots: slots([\"map\"]),\n"
    "  hosts: hosts([\"player\"]),\n"
    "  breakpoints: breakpoints({ compact: \"width < 600\", wide: \"window.width >= 1200\" }),\n"
    "  render: ({ items, picked, log, open, size }) => (\n"
    "    <box class=\"hud\">\n"
    "      {/* the status panel */}\n"
    "      <box class=\"panel status\">\n"
    "        <text>Wren, level {player.level}</text>\n"
    "        <Bar label=\"Health\" value={player.health} color=\"#e0524a\" />\n"
    "        <box class=\"fill\" style={{ width: percent(player.stamina), opacity: 0.85 }} />\n"
    "      </box>\n"
    "      <box class=\"panel minimap\">\n"
    "        <slot name=\"map\" />\n"
    "      </box>\n"
    "      <box class=\"panel hotbar\">\n"
    "        <Slot each={items} key=\"index\" item={item} picked={eq(index, picked)} onPress={pick(index)} />\n"
    "      </box>\n"
    "      <button class=\"bag\" disabled onClick={set(player.bag, not(open))}>{format(player.coins, \"{0} gold\")}</button>\n"
    "      <box class=\"panel inventory\" if={open}>\n"
    "        <text>Inventory</text>\n"
    "        {\" spaced \"}\n"
    "      </box>\n"
    "    </box>\n"
    "  ),\n"
    "});\n";

void setUp(void)
{
    memset(&counts, 0, sizeof(counts));
    allocator = (mems_allocator){ .context = &counts, .vtable = &counting_vtable };
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_doc_init_alloc(&doc, &allocator));
}

void tearDown(void)
{
    kuilayout_doc_deinit_alloc(doc, &allocator);
    // (all it took, given back)
    TEST_ASSERT_EQUAL_INT64(0, counts.live);
}

// the document written as text (owned by the test: freed by free_text)
static char * written(void)
{
    char * text = NULL;
    size_t len = 0;
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_write(doc, &text, &len));
    TEST_ASSERT_EQUAL_size_t(strlen(text), len);
    return text;
}

static void parse(const char * const text)
{
    kuilayout_problem p = { 0 };
    const kuilayout_result r = kuilayout_parse(doc, text, strlen(text), &p);
    if (r != kuilayout_ok) printf("%u:%u: %s\n", p.line, p.column, p.message);
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, r);
}

static void assert_writes(const char * const expected)
{
    char * const text = written();
    TEST_ASSERT_EQUAL_STRING(expected, text);
    kuilayout_free_text(doc, text);
}

// a problem: its message has want, at line:column
static void assert_fails(const char * const text, const unsigned line, const char * const want)
{
    kuilayout_problem p = { 0 };
    TEST_ASSERT_EQUAL_UINT32(kuilayout_error, kuilayout_parse(doc, text, strlen(text), &p));
    if (strstr(p.message, want) == NULL || (line > 0u && p.line != line)) printf("%u:%u: %s\n", p.line, p.column, p.message);
    TEST_ASSERT_NOT_NULL(strstr(p.message, want));
    if (line > 0u) TEST_ASSERT_EQUAL_UINT(line, p.line);
    TEST_ASSERT_EQUAL_UINT(0, doc->components_n);
}

// the component's root, its nth child's nth child (-1 ends)
static unsigned node_at(const char * const component, ...)
{
    const int c = kuilayout_find_component(doc, component);
    TEST_ASSERT_TRUE(c >= 0);
    unsigned id = doc->components[c]->root;
    va_list args;
    va_start(args, component);
    for (int i; (i = va_arg(args, int)) >= 0;)
    {
        const kuilayout_node * const n = kuilayout_node_of(doc, id);
        TEST_ASSERT_TRUE((unsigned)i < n->children_n);
        id = n->children[i];
    }
    va_end(args);
    return id;
}

// the editor's file read and written back the same, byte for byte; its
// model as written
static void test_round_trip(void)
{
    parse(hud);
    assert_writes(hud);
    TEST_ASSERT_EQUAL_STRING("// hud.kui.jsx: the game's HUD\n// (written by the koivg layout editor)", doc->header);
    TEST_ASSERT_EQUAL_UINT(2, doc->components_n);
    TEST_ASSERT_EQUAL_STRING("// a hotbar's slot", doc->components[0]->comment);
    TEST_ASSERT_NULL(doc->components[1]->comment);
    TEST_ASSERT_EQUAL_UINT(1, doc->imports_n);
    TEST_ASSERT_EQUAL_STRING("./bars.kui.jsx", doc->imports[0].from);
    // its parts
    const kuilayout_component * const s = doc->components[0];
    const kuilayout_value * const props = &s->parts[kuilayout_props];
    TEST_ASSERT_EQUAL_UINT(kuilayout_object, props->kind);
    TEST_ASSERT_EQUAL_UINT(2, props->n);
    TEST_ASSERT_EQUAL_STRING("item", props->keys[0]);
    TEST_ASSERT_EQUAL_STRING("string", props->items[0].items[0].text);
    TEST_ASSERT_EQUAL_STRING("Sword", props->items[0].items[1].text);
    TEST_ASSERT_EQUAL_UINT(kuilayout_none, s->parts[kuilayout_slots].kind);
    TEST_ASSERT_NOT_NULL(strstr(s->parts[kuilayout_css].text, ".slot:hover"));
    // its tree: text, an expression, a style object, a call, a comment
    const unsigned text = node_at("Slot", 0, -1);
    TEST_ASSERT_EQUAL_STRING("text", kuilayout_node_of(doc, text)->tag);
    TEST_ASSERT_TRUE(kuilayout_attr_of(doc, text, "style")->items[0].number == 11.0);
    TEST_ASSERT_EQUAL_UINT(kuilayout_expr, kuilayout_node_of(doc, node_at("Slot", 0, 0, -1))->kind);
    TEST_ASSERT_EQUAL_UINT(kuilayout_comment, kuilayout_node_of(doc, node_at("Hud", 0, -1))->kind);
    TEST_ASSERT_EQUAL_STRING("the status panel", kuilayout_node_of(doc, node_at("Hud", 0, -1))->text);
    const unsigned wren = node_at("Hud", 1, 0, 0, -1);
    TEST_ASSERT_EQUAL_STRING("Wren, level ", kuilayout_node_of(doc, wren)->text);
    const kuilayout_value * const picked = kuilayout_attr_of(doc, node_at("Hud", 3, 0, -1), "picked");
    TEST_ASSERT_EQUAL_UINT(kuilayout_call, picked->kind);
    TEST_ASSERT_EQUAL_STRING("eq", picked->text);
    TEST_ASSERT_EQUAL_STRING("index", picked->items[0].text);
    TEST_ASSERT_TRUE(kuilayout_attr_of(doc, node_at("Hud", 4, -1), "disabled")->boolean);
    // (a string child: a text)
    TEST_ASSERT_EQUAL_STRING(" spaced ", kuilayout_node_of(doc, node_at("Hud", 5, 1, -1))->text);
    kuilayout_problem problems[4];
    const unsigned found = kuilayout_check(doc, problems, 4);
    for (unsigned i = 0; i < found && i < 4; i++) printf("  %u:%u %s\n", problems[i].line, problems[i].column, problems[i].message);
    TEST_ASSERT_EQUAL_UINT(0, found);
}

// written another way (spaces, quotes, order of a line's parts, numbers,
// JSX's text across lines): written the editor's way, and that read back
// the same
static void test_canonical(void)
{
    parse(
        "import {layout,props} from 'kui/layout'\n"
        "export const Card = layout({ props: props({ title: 'string', n: \"number\" }, { n: 1.50 }),\n"
        "render: ({title}) => <box   class='card' gap={ 4.0 }><text>\n"
        "    Hello,\n"
        "    world  {title}  !\n"
        "  </text><text>{'a'}{\"b\"}</text><text>{\"x<y\"}</text></box>, })");
    assert_writes(
        "import { layout, props } from \"kui/layout\";\n"
        "\n"
        "export const Card = layout({\n"
        "  props: props({ title: \"string\", n: \"number\" }, { n: 1.5 }),\n"
        "  render: ({ title, n }) => (\n"
        "    <box class=\"card\" gap={4}>\n"
        "      <text>Hello, world  {title}  !</text>\n"
        "      <text>{\"a\"}{\"b\"}</text>\n"
        "      <text>{\"x<y\"}</text>\n"
        "    </box>\n"
        "  ),\n"
        "});\n");
    char * const once = written();
    parse(once);
    assert_writes(once);
    kuilayout_free_text(doc, once);
}

// numbers written as few digits as read back the same; strings escaped;
// attributes' strings with quotes written as {"..."}
static void test_values(void)
{
    kuilayout_value v;
    kuilayout_problem p;
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_parse_value(doc, "{ a: 0.1, b: -2.5e3, \"c-d\": [1, true, null], e: f(g.h, \"i\\n\\u00e9\") }", &v, &p));
    TEST_ASSERT_EQUAL_UINT(kuilayout_object, v.kind);
    TEST_ASSERT_TRUE(v.items[1].number == -2500.0);
    TEST_ASSERT_EQUAL_STRING("i\n\xc3\xa9", v.items[3].items[1].text);
    kuilayout_add_component(doc, 0, "A");
    const unsigned root = doc->components[0]->root;
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_set_attr(doc, root, "style", &v));
    const kuilayout_value q = kuilayout_string_value("say \"hi\"");
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_set_attr(doc, root, "title", &q));
    const kuilayout_value third = kuilayout_number_value(1.0 / 3.0);
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_set_attr(doc, root, "grow", &third));
    kuilayout_value_free(doc, &v);
    assert_writes(
        "import { layout } from \"kui/layout\";\n"
        "\n"
        "export const A = layout({\n"
        "  render: () => (\n"
        "    <box style={{ a: 0.1, b: -2500, \"c-d\": [1, true, null], e: f(g.h, \"i\\n\xc3\xa9\") }} title={\"say \\\"hi\\\"\"} grow={0.3333333333333333} />\n"
        "  ),\n"
        "});\n");
    char * const once = written();
    parse(once);
    assert_writes(once);
    kuilayout_free_text(doc, once);
    // (not one expression, or not the subset's)
    TEST_ASSERT_EQUAL_UINT32(kuilayout_error, kuilayout_parse_value(doc, "a + b", &v, &p));
    TEST_ASSERT_EQUAL_UINT32(kuilayout_error, kuilayout_parse_value(doc, "a.b(c)", &v, &p));
    TEST_ASSERT_EQUAL_UINT32(kuilayout_error, kuilayout_parse_value(doc, "-x", &v, &p));
}

// what's out of the subset: where, and why; the document left empty
static void test_errors(void)
{
    static const char head[] = "import { layout } from \"kui/layout\";\n";
    char text[1024];
#define FAILS(body, line, want) snprintf(text, sizeof(text), "%s%s", head, body), assert_fails(text, line, want)
    FAILS("export const A = layout({ render: () => (<><box /></>) });", 2, "no fragments");
    FAILS("export const A = layout({ render: () => (<box>{a + b}</box>) });", 2, "'}' expected");
    FAILS("export const A = layout({ render: () => (<box>{f()()}</box>) });", 2, "'}' expected");
    FAILS("export const A = layout({ size: 1, render: () => (<box />) });", 2, "isn't a component's part");
    FAILS("export const A = layout({ css: ``, props: props({}), render: () => (<box />) });", 2, "out of order");
    FAILS("export const A = layout({ render: () => (<box />), css: `` });", 2, "after render");
    FAILS("export const A = layout({ css: `a { b: ${c} }`, render: () => (<box />) });", 2, "no ${}");
    FAILS("export const A = layout({ props: props({ a: \"thing\" }), render: () => (<box />) });", 2, "isn't as it's written");
    FAILS("export const A = layout({ props: props({ a: \"string\" }, { b: 1 }), render: () => (<box />) });", 2, "no such prop");
    FAILS("export const A = layout({ render: ({ b }) => (<box />) });", 2, "'b' isn't a prop");
    FAILS("export const A = layout({ render: () => (<box></text>) });", 2, "</box> expected");
    FAILS("export const A = layout({ render: () => (<box>a > b</box>) });", 2, "write it as");
    FAILS("export const A = layout({ render: () => (<box a=\"1\" a=\"2\" />) });", 2, "'a' twice");
    FAILS("export const A = layout({ props: props({}) });", 2, "has no render");
    FAILS("export const a = layout({ render: () => (<box />) });", 2, "starts with a capital");
    FAILS("export const A = layout({ render: () => (<box />) });\nexport const A = layout({ render: () => (<box />) });", 3, "'A' twice");
    FAILS("export const A = layout({ render: () => (<box />), // lost\n });", 2, "would be lost");
    FAILS("/* block */\nexport const A = layout({ render: () => (<box />) });", 0, "only // comments");
    FAILS("const x = 1;", 2, "expected");
    FAILS("export const A = layout({ render: () => (<box>", 2, "</box> expected");
#undef FAILS
}

// edits: each undone and redone; the file as it was after them all undone
static void test_edits(void)
{
    parse(hud);
    char * const before = written();
    const int hud_at = kuilayout_find_component(doc, "Hud");
    const unsigned status = node_at("Hud", 1, -1), hotbar = node_at("Hud", 3, -1), wren = node_at("Hud", 1, 0, 0, -1);
    // an attribute changed, added, removed
    const kuilayout_value gap = kuilayout_number_value(8);
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_set_attr(doc, status, "gap", &gap));
    const kuilayout_value cls = kuilayout_string_value("panel status wide");
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_set_attr(doc, status, "class", &cls));
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_set_attr(doc, node_at("Hud", 4, -1), "disabled", NULL));
    // text changed
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_set_text(doc, wren, "Ash, level "));
    // a new element in, a group of edits (one undo)
    kuilayout_begin(doc);
    const unsigned badge = kuilayout_new_element(doc, "box");
    const unsigned label = kuilayout_new_text(doc, "New");
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_insert(doc, badge, 0, label));
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_insert(doc, status, 1, badge));
    kuilayout_end(doc);
    // moved, removed
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_move(doc, hotbar, status, 0));
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_remove(doc, node_at("Hud", 0, -1)));
    // a part, a component added, renamed, an import
    kuilayout_value slots;
    kuilayout_problem p;
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_parse_value(doc, "[\"map\", \"chat\"]", &slots, &p));
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_set_part(doc, (unsigned)hud_at, kuilayout_slots, &slots));
    kuilayout_value_free(doc, &slots);
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_add_component(doc, 2, "Badge"));
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_rename_component(doc, 0, "HotbarSlot"));
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_add_import(doc, "Icon", "./icons.kui.jsx"));
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_remove_import(doc, "Bar"));
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_set_part(doc, 0, kuilayout_css, NULL));
    char * const after = written();
    TEST_ASSERT_NOT_NULL(strstr(after, "<box class=\"panel status wide\" gap={8}>\n        <box class=\"panel hotbar\">"));
    TEST_ASSERT_NOT_NULL(strstr(after, "<box>New</box>"));
    TEST_ASSERT_NOT_NULL(strstr(after, "<text>Ash, level {player.level}</text>"));
    TEST_ASSERT_NOT_NULL(strstr(after, "<button class=\"bag\" onClick="));
    TEST_ASSERT_NULL(strstr(after, "the status panel"));
    TEST_ASSERT_NOT_NULL(strstr(after, "slots: slots([\"map\", \"chat\"])"));
    TEST_ASSERT_NOT_NULL(strstr(after, "export const Badge = layout({\n  render: () => (\n    <box />\n  ),\n});\n"));
    TEST_ASSERT_NOT_NULL(strstr(after, "export const HotbarSlot"));
    TEST_ASSERT_NOT_NULL(strstr(after, "import { Icon } from \"./icons.kui.jsx\";\n"));
    TEST_ASSERT_NULL(strstr(after, "Bar }"));
    TEST_ASSERT_NULL(strstr(after, "css:"));
    // all undone: as it was; all redone: as it was after them
    unsigned undos = 0;
    while (kuilayout_can_undo(doc)) TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_undo(doc)), undos++;
    TEST_ASSERT_EQUAL_UINT(13, undos);
    assert_writes(before);
    while (kuilayout_can_redo(doc)) TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_redo(doc));
    assert_writes(after);
    // half undone, then another edit: the rest can't be redone
    for (int i = 0; i < 7; i++) kuilayout_undo(doc);
    TEST_ASSERT_TRUE(kuilayout_can_redo(doc));
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_set_attr(doc, status, "gap", NULL));
    TEST_ASSERT_FALSE(kuilayout_can_redo(doc));
    // refused: a node into itself, a root removed, names taken or wrong
    TEST_ASSERT_EQUAL_UINT32(kuilayout_error, kuilayout_move(doc, status, wren, 0));
    TEST_ASSERT_EQUAL_UINT32(kuilayout_error, kuilayout_move(doc, status, node_at("Hud", 1, 0, -1), 0));
    TEST_ASSERT_EQUAL_UINT32(kuilayout_error, kuilayout_remove(doc, doc->components[1]->root));
    TEST_ASSERT_EQUAL_UINT32(kuilayout_error, kuilayout_add_component(doc, 0, "Hud"));
    TEST_ASSERT_EQUAL_UINT32(kuilayout_error, kuilayout_add_component(doc, 0, "lower"));
    TEST_ASSERT_EQUAL_UINT32(kuilayout_error, kuilayout_set_part(doc, 1, kuilayout_slots, &cls));
    // (nothing changed: no step)
    const unsigned steps = doc->ops_n;
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_set_attr(doc, status, "class", &cls));
    TEST_ASSERT_EQUAL_UINT(steps, doc->ops_n);
    kuilayout_free_text(doc, before);
    kuilayout_free_text(doc, after);
}

// a drag's edits: the same attribute set again and again in a group, one
// step (its value replaced, what it was before kept); outside one, each a step
static void test_drag_edits(void)
{
    parse(hud);
    char * const before = written();
    const unsigned status = node_at("Hud", 1, -1);
    const unsigned changes = kuilayout_changes(doc);
    kuilayout_begin(doc);
    for (int i = 1; i <= 5; i++)
    {
        const kuilayout_value gap = kuilayout_number_value(i);
        TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_set_attr(doc, status, "gap", &gap));
    }
    kuilayout_end(doc);
    TEST_ASSERT_EQUAL_UINT(1, doc->ops_n);
    TEST_ASSERT_EQUAL_UINT(changes + 5u, kuilayout_changes(doc));
    TEST_ASSERT_TRUE(kuilayout_attr_of(doc, status, "gap")->number == 5.0);
    char * const after = written();
    TEST_ASSERT_NOT_NULL(strstr(after, "gap={5}"));
    // (undone: as it was, gap gone; redone: the last value)
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_undo(doc));
    TEST_ASSERT_FALSE(kuilayout_can_undo(doc));
    assert_writes(before);
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_redo(doc));
    assert_writes(after);
    // (a group after it: its own step, the value it had kept)
    kuilayout_begin(doc);
    const kuilayout_value seven = kuilayout_number_value(7), nine = kuilayout_number_value(9);
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_set_attr(doc, status, "gap", &seven));
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_set_attr(doc, status, "gap", &nine));
    kuilayout_end(doc);
    TEST_ASSERT_EQUAL_UINT(2, doc->ops_n);
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_undo(doc));
    assert_writes(after);
    // (outside a group: each a step)
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_set_attr(doc, status, "gap", &seven));
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_set_attr(doc, status, "gap", &nine));
    TEST_ASSERT_EQUAL_UINT(3, doc->ops_n);
    kuilayout_free_text(doc, before);
    kuilayout_free_text(doc, after);
}

// a removed component's edits undone after it's back
static void test_component_undo(void)
{
    parse(hud);
    char * const before = written();
    const unsigned slot_root = doc->components[0]->root;
    const kuilayout_value v = kuilayout_string_value("slot big");
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_set_attr(doc, slot_root, "class", &v));
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_remove_component(doc, 0));
    TEST_ASSERT_EQUAL_INT(-1, kuilayout_find_component(doc, "Slot"));
    kuilayout_undo(doc);
    kuilayout_undo(doc);
    assert_writes(before);
    kuilayout_free_text(doc, before);
    // (removed and left in the log: freed with it)
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_remove_component(doc, 1));
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_add_component(doc, 0, "Gone"));
    kuilayout_undo(doc);
}

// what doesn't hold: tags, bindings, handlers, slots, variants
static void test_check(void)
{
    parse(
        "import { layout, props, events, slots, variants, hosts } from \"kui/layout\";\n"
        "\n"
        "export const A = layout({\n"
        "  props: props({ items: \"list<string>\" }),\n"
        "  events: events({ go: [] }),\n"
        "  slots: slots([\"side\"]),\n"
        "  variants: variants({ on: \"missing\" }),\n"
        "  hosts: hosts([\"game\"]),\n"
        "  render: ({ items }) => (\n"
        "    <box>\n"
        "      <widget />\n"
        "      <Nope />\n"
        "      <text>{item}</text>\n"
        "      <text each={items}>{item} {index} {game.score} {game} {nothing}</text>\n"
        "      <button onClick=\"stop\" onPress={go()} onDrag={set(game.x, 1)} onFocus={set(other.x, 1)} onBlur />\n"
        "      <box style={{ width: percent(game.hp), height: sqrt(4) }} />\n"
        "      <slot name=\"main\" />\n"
        "    </box>\n"
        "  ),\n"
        "});\n");
    kuilayout_problem problems[16];
    const unsigned n = kuilayout_check(doc, problems, 16);
    static const char * const want[] = {
        "variant on: 'missing'", "<widget>: no such kui element", "<Nope>: no such component", "'item' outside a repeat",
        "a host's field, not the host", "'nothing' is no prop or host", "'stop' is no event", "set(host.field, value) expected",
        "'other' is no prop or host", "onBlur: an event's name", "'sqrt' is no conversion", "<slot>: its name",
    };
    for (unsigned i = 0; i < n && i < 16; i++) printf("  %u:%u %s\n", problems[i].line, problems[i].column, problems[i].message);
    TEST_ASSERT_EQUAL_UINT(sizeof(want) / sizeof(want[0]), n);
    for (unsigned i = 0; i < n; i++) TEST_ASSERT_NOT_NULL(strstr(problems[i].message, want[i]));
    TEST_ASSERT_EQUAL_UINT(13, problems[3].line);
}

// game's fields known (an engine's types): score and x; other hosts' not
static int game_fields(void * const user, const char * const host, const char * const field)
{
    (void)user;
    if (strcmp(host, "game") != 0) return -1;
    return strcmp(field, "score") == 0 || strcmp(field, "x") == 0 || strcmp(field, "stats") == 0;
}

// host bindings' fields checked against an engine's types: a missing one
// (read, set, deep), none for a host whose fields aren't known
static void test_check_fields(void)
{
    parse(
        "import { layout, hosts } from \"kui/layout\";\n"
        "\n"
        "export const A = layout({\n"
        "  hosts: hosts([\"game\", \"world\"]),\n"
        "  render: () => (\n"
        "    <box>\n"
        "      <text>{game.score} {game.scor} {game.stats.hp} {game.stat.hp} {world.anything}</text>\n"
        "      <button onClick={set(game.y, 1)} onPress={set(game.x, 2)} />\n"
        "    </box>\n"
        "  ),\n"
        "});\n");
    kuilayout_problem problems[8];
    TEST_ASSERT_EQUAL_UINT(0, kuilayout_check(doc, problems, 8));
    const unsigned n = kuilayout_check_fields(doc, game_fields, NULL, problems, 8);
    for (unsigned i = 0; i < n && i < 8; i++) printf("  %u:%u %s\n", problems[i].line, problems[i].column, problems[i].message);
    TEST_ASSERT_EQUAL_UINT(3, n);
    TEST_ASSERT_EQUAL_STRING("'game.scor': game has no field scor", problems[0].message);
    TEST_ASSERT_EQUAL_STRING("'game.stat.hp': game has no field stat", problems[1].message);
    TEST_ASSERT_EQUAL_STRING("'game.y': game has no field y", problems[2].message);
    TEST_ASSERT_EQUAL_UINT(7, problems[0].line);
}

// out of memory at each allocation in turn: parse and write fail cleanly
// (all given back), or succeed as they would
static void test_out_of_memory(void)
{
    parse(hud);
    char * const want = written();
    kuilayout_free_text(doc, want);
    for (long at = 1; ; at++)
    {
        kuilayout_doc_deinit_alloc(doc, &allocator);
        if (counts.live != 0) printf("  failing at %ld: %ld live\n", at - 1, counts.live);
        TEST_ASSERT_EQUAL_INT64(0, counts.live);
        counts.made = 0, counts.fail_at = 0;
        TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_doc_init_alloc(&doc, &allocator));
        counts.fail_at = counts.made + at;
        kuilayout_problem p;
        const kuilayout_result r = kuilayout_parse(doc, hud, strlen(hud), &p);
        if (r == kuilayout_ok)
        {
            char * text = NULL;
            if (kuilayout_write(doc, &text, NULL) != kuilayout_ok) continue;
            TEST_ASSERT_EQUAL_STRING(hud, text);
            kuilayout_free_text(doc, text);
            break;
        }
        TEST_ASSERT_EQUAL_UINT32(kuilayout_alloc, r);
        TEST_ASSERT_EQUAL_UINT(0, doc->components_n);
    }
    counts.fail_at = 0;
}

// an edit out of memory at each of its allocations in turn: refused, the
// document as it was; then made
static void test_edits_out_of_memory(void)
{
    parse(hud);
    const unsigned status = node_at("Hud", 1, -1);
    kuilayout_value slots;
    kuilayout_problem p;
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_parse_value(doc, "[\"map\", \"chat\"]", &slots, &p));
    const kuilayout_value gap = kuilayout_number_value(8), title = kuilayout_string_value("Ash");
    for (int edit = 0; edit < 9; edit++)
    {
        char * const before = written();
        kuilayout_result r = kuilayout_alloc;
        for (long at = 1; r == kuilayout_alloc; at++)
        {
            counts.fail_at = counts.made + at;
            switch (edit)
            {
                case 0: r = kuilayout_set_attr(doc, status, "gap", &gap); break;
                case 1: r = kuilayout_set_attr(doc, status, "title", &title); break;
                case 2: r = kuilayout_set_text(doc, node_at("Hud", 5, 0, 0, -1), "Bag"); break;
                case 3: r = kuilayout_move(doc, node_at("Hud", 3, -1), status, 0); break;
                case 4: r = kuilayout_remove(doc, node_at("Hud", 0, -1)); break;
                case 5: r = kuilayout_set_part(doc, 1, kuilayout_slots, &slots); break;
                case 6: r = kuilayout_add_component(doc, 0, "Fresh"); break;
                case 7: r = kuilayout_rename_component(doc, 0, "Fresher"); break;
                case 8: r = kuilayout_add_import(doc, "Icon", "./icons.kui.jsx"); break;
            }
            counts.fail_at = 0;
            if (r == kuilayout_alloc) assert_writes(before);
        }
        TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, r);
        char * const after = written();
        TEST_ASSERT_TRUE(strcmp(before, after) != 0);
        // (undone: as it was)
        TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_undo(doc));
        assert_writes(before);
        TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_redo(doc));
        assert_writes(after);
        kuilayout_free_text(doc, before);
        kuilayout_free_text(doc, after);
    }
    kuilayout_value_free(doc, &slots);
}

// a document as plain JSX: function components (props, events as on...
// props, children for slots), hosts by useHost, variants as classes,
// repeats as maps, conditions as ternaries, conversions as JS, handlers as
// functions (an event by name on a use forwarding what it's raised with),
// a layout import as its export's, breakpoints as size classes, a use's
// class and style its root's
static void test_export(void)
{
    parse(
        "import { layout, props, events, slots, variants, hosts, breakpoints } from \"kui/layout\";\n"
        "import { Badge } from \"./badge.kui.jsx\";\n"
        "\n"
        "export const Card = layout({\n"
        "  props: props({ title: \"string\", items: \"list<string>\", size: \"enum<small|large>\" }),\n"
        "  events: events({ pick: [\"number\"] }),\n"
        "  slots: slots([\"footer\"]),\n"
        "  variants: variants({ size: \"size\" }),\n"
        "  hosts: hosts([\"player\"]),\n"
        "  breakpoints: breakpoints({ narrow: \"width < 300\" }),\n"
        "  css: `.card { gap: 4px; }`,\n"
        "  render: ({ title, items, size }) => (\n"
        "    <box class=\"card\" style={{ gap: 2 }}>\n"
        "      <text>{format(player.hp, \"{0:0.0} HP\")}</text>\n"
        "      <button each={items} key=\"id\" onClick={pick(index)} disabled={not(eq(index, 0))}>{item.name}</button>\n"
        "      <Badge if={player.on} label={title} onTap=\"pick\" />\n"
        "      <box style={{ width: percent(player.hp), height: px(4) }} onClick={set(player.on, false)} />\n"
        "      <slot name=\"footer\" />\n"
        "    </box>\n"
        "  ),\n"
        "});\n");
    char * text = NULL;
    TEST_ASSERT_EQUAL_UINT32(kuilayout_ok, kuilayout_export_jsx(doc, &text, NULL));
    static const char * const want[] = {
        "import { addRules, useHost } from \"kui\";",
        "import { Badge } from \"./badge.jsx\";",
        "export function Card({ title, items, size, onPick, children, __scope, class: __class, style: __style }) {",
        "const player = useHost(\"player\");",
        "<box class={[\"card\", \"kl-Card\", __scope, __class, __variant(\"size\", size)]} style={__styled({ gap: 2 }, __style)} sizeClasses=\"narrow: width < 300\">",
        "function __styled(own, use) {",
        "addRules(`.card.kl-Card { gap: 4px; }`);",
        "<text class={[null, \"kl-Card\"]}>",
        "{__format(player.hp, \"{0:0.0} HP\")}</text>",
        "{(items || []).map((item, index, all) => { const last = index === all.length - 1; return <button key={item.id} "
            "onClick={() => onPick && onPick(index)} disabled={!((index) === (0))} class={[null, \"kl-Card\"]}>{item.name}</button>; })}",
        "{(player.on) ? <Badge label={title} onTap={(...args) => onPick && onPick(...args)} __scope=\"kl-Card\" /> : null}",
        "style={{ width: (player.hp) * 100 + \"%\", height: (4) + \"px\" }} onClick={() => player.set({ on: false })} class={[null, \"kl-Card\"]}",
        "{__slot(children, \"footer\")}",
    };
    for (size_t i = 0; i < sizeof(want) / sizeof(want[0]); i++)
    {
        if (strstr(text, want[i]) == NULL) printf("%s\n---\n%s\n", text, want[i]);
        TEST_ASSERT_NOT_NULL(strstr(text, want[i]));
    }
    kuilayout_free_text(doc, text);
}

// an empty file, a header alone, a file of one import
static void test_small_files(void)
{
    parse("");
    assert_writes("");
    parse("// just a note\n");
    assert_writes("// just a note\n\n");
    parse("// just a note\n\n");
    assert_writes("// just a note\n\n");
    parse("import { X } from \"./x.kui.jsx\";\n");
    assert_writes("import { X } from \"./x.kui.jsx\";\n");
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_round_trip);
    RUN_TEST(test_canonical);
    RUN_TEST(test_values);
    RUN_TEST(test_errors);
    RUN_TEST(test_edits);
    RUN_TEST(test_drag_edits);
    RUN_TEST(test_component_undo);
    RUN_TEST(test_check);
    RUN_TEST(test_out_of_memory);
    RUN_TEST(test_edits_out_of_memory);
    RUN_TEST(test_export);
    RUN_TEST(test_check_fields);
    RUN_TEST(test_small_files);
    return UNITY_END();
}
