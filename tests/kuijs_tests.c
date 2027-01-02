#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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
#define ANIMZ_IMPLEMENTATION
#define KUIJS_IMPLEMENTATION

#include "koivg.h"
#include "layz.h"
#include "kui.h"
#include "kuijs.h"

// kuijs headless (no koivg api: text isn't shaped): the JSX transform, the
// runtime's components and hooks on kui, and the ffi module

static kui * ui;
static kuijs * js;
static char printed[4096];

static void print(void * const userdata, const char * const text, const int is_error)
{
    (void)userdata;
    strncat(printed, is_error ? "!" : "", sizeof(printed) - strlen(printed) - 1);
    strncat(printed, text, sizeof(printed) - strlen(printed) - 1);
    strncat(printed, "\n", sizeof(printed) - strlen(printed) - 1);
}

void setUp(void)
{
    printed[0] = '\0';
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_init(&ui, NULL));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui, "button { width: 60px; height: 20px; } box { flex-direction: column; }"));
    const kuijs_options options = { .print = print };
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_init(&js, ui, &options));
}

void tearDown(void)
{
    kuijs_deinit(js);
    kui_deinit(ui);
}

/* ---- the JSX transform ---- */

static void check_jsx(const char * const jsx, const char * const expected)
{
    char * error = NULL;
    char * const out = kuijs_jsx(jsx, strlen(jsx), "t.jsx", &error);
    TEST_ASSERT_NOT_NULL_MESSAGE(out, error);
    TEST_ASSERT_EQUAL_STRING(expected, out);
    free(out);
}

static void test_jsx_transform(void)
{
    check_jsx("const a = <box />;", "const a = __jsx(\"box\", null);");
    check_jsx("<Row key={1} label=\"x\" on />", "__jsx(Row, {\"key\": (1), \"label\": \"x\", \"on\": true})");
    check_jsx("<text>Hi {name}!</text>", "__jsx(\"text\", null, \"Hi \", name, \"!\")");
    check_jsx("<><a.B/>{/* c */}</>", "__jsx(__jsxFragment, null, __jsx(a.B, null))");
    check_jsx("<box {...p} data-x='1'>&amp;&#65;</box>", "__jsx(\"box\", {...(p), \"data-x\": \"1\"}, \"&\\u{41}\")");
    // (not JSX: less than, a regex, strings and templates)
    check_jsx("a < b; /<x>/g; '<x>'; `<x> ${<y/>}`", "a < b; /<x>/g; '<x>'; `<x> ${__jsx(\"y\", null)}`");
    check_jsx("return <text>\n  a\n  b\n</text>;", "return __jsx(\"text\", null, \n\n\"a b\")\n;");
    check_jsx("f(x => <i>{x}</i>)", "f(x => __jsx(\"i\", null, x))");

    char * error = NULL;
    TEST_ASSERT_NULL(kuijs_jsx("<a><b></a>", 10, "bad.jsx", &error));
    TEST_ASSERT_NOT_NULL(error);
    TEST_ASSERT_EQUAL_STRING("bad.jsx:1:7: mismatched closing tag", error);
    free(error);
}

/* ---- the syntax tree ---- */

// a node's text
static const char * node_text(const kuijs_syntax * const t, const unsigned i)
{
    static char buf[256];
    const unsigned n = t->nodes[i].end - t->nodes[i].start;
    snprintf(buf, sizeof(buf), "%.*s", (int)n, t->source + t->nodes[i].start);
    return buf;
}

static const char * node_name(const kuijs_syntax * const t, const unsigned i)
{
    static char buf[64];
    const kuijs_node * const n = &t->nodes[i];
    snprintf(buf, sizeof(buf), "%.*s", (int)(n->name_end - n->name_start), t->source + n->name_start);
    return buf;
}

// children inside their parents, in order, linked both ways; tags and
// attributes' parts inside their nodes
static void check_tree(const kuijs_syntax * const t)
{
    TEST_ASSERT_TRUE(t->n > 0);
    TEST_ASSERT_EQUAL_UINT32(0, t->nodes[0].start);
    TEST_ASSERT_EQUAL_UINT32(t->len, t->nodes[0].end);
    for (unsigned i = 0; i < t->n; i++)
    {
        const kuijs_node * const n = &t->nodes[i];
        TEST_ASSERT_TRUE(n->start <= n->end);
        unsigned at = n->start, last = KUIJS_NO_NODE;
        for (unsigned c = n->first_child; c != KUIJS_NO_NODE; c = t->nodes[c].next)
        {
            TEST_ASSERT_EQUAL_UINT32(i, t->nodes[c].parent);
            TEST_ASSERT_TRUE(t->nodes[c].start >= at && t->nodes[c].end <= n->end);
            at = t->nodes[c].end;
            last = c;
        }
        TEST_ASSERT_EQUAL_UINT32(last, n->last_child);
        if (n->kind == kuijs_node_element || n->kind == kuijs_node_fragment)
        {
            TEST_ASSERT_EQUAL_CHAR('<', t->source[n->start]);
            TEST_ASSERT_TRUE(n->start < n->name_start && n->name_end < n->open_end && n->open_end <= n->close_start && n->close_start <= n->end);
            TEST_ASSERT_EQUAL_CHAR('>', t->source[n->open_end - 1u]);
            TEST_ASSERT_EQUAL_CHAR('>', t->source[n->end - 1u]);
        }
        if (n->kind == kuijs_node_attribute)
        {
            TEST_ASSERT_TRUE(n->start == n->name_start && n->name_end <= n->eq && n->eq <= n->value_start && n->value_start <= n->end);
            if (n->value_start != n->name_end) TEST_ASSERT_EQUAL_CHAR('=', t->source[n->eq]);
        }
        if (n->kind == kuijs_node_expression || n->kind == kuijs_node_spread)
        {
            TEST_ASSERT_EQUAL_CHAR('{', t->source[n->start]);
            TEST_ASSERT_EQUAL_CHAR('}', t->source[n->end - 1u]);
            TEST_ASSERT_EQUAL_UINT32(kuijs_node_code, t->nodes[n->first_child].kind);
        }
    }
}

static void test_syntax_tree(void)
{
    const char * const src = "const a = <Row a=\"x\" b={1 + <i/>} c {...p}>hi {x}{/* c */}<b/></Row>;";
    kuijs_syntax t;
    char * error = NULL;
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_parse(src, strlen(src), "t.jsx", &t, &error));
    check_tree(&t);
    const kuijs_node * const nodes = t.nodes;
    const unsigned row = nodes[0].first_child;
    TEST_ASSERT_EQUAL_UINT32(kuijs_node_element, nodes[row].kind);
    TEST_ASSERT_EQUAL_STRING("Row", node_name(&t, row));
    TEST_ASSERT_EQUAL_UINT32(KUIJS_NO_NODE, nodes[row].next);
    // attributes, then children, in order
    static const unsigned kinds[] = { kuijs_node_attribute, kuijs_node_attribute, kuijs_node_attribute, kuijs_node_spread,
        kuijs_node_text, kuijs_node_expression, kuijs_node_expression, kuijs_node_element };
    static const char * const texts[] = { "a=\"x\"", "b={1 + <i/>}", "c", "{...p}", "hi ", "{x}", "{/* c */}", "<b/>" };
    unsigned c = nodes[row].first_child;
    for (int k = 0; k < 8; k++, c = nodes[c].next)
    {
        TEST_ASSERT_EQUAL_UINT32(kinds[k], nodes[c].kind);
        TEST_ASSERT_EQUAL_STRING(texts[k], node_text(&t, c));
        if (k == 1)
        {
            // b's value: code, with the JSX in it its child
            const unsigned code = nodes[c].first_child;
            TEST_ASSERT_EQUAL_STRING("1 + <i/>", node_text(&t, code));
            TEST_ASSERT_EQUAL_STRING("<i/>", node_text(&t, nodes[code].first_child));
            TEST_ASSERT_TRUE(nodes[nodes[code].first_child].flags & kuijs_node_self_closing);
        }
        if (k == 2) TEST_ASSERT_EQUAL_UINT32(nodes[c].name_end, nodes[c].value_start);
        if (k == 6) TEST_ASSERT_TRUE(nodes[c].flags & kuijs_node_empty);
    }
    TEST_ASSERT_EQUAL_UINT32(KUIJS_NO_NODE, c);
    TEST_ASSERT_EQUAL_STRING_LEN("</Row>", src + nodes[row].close_start, nodes[row].end - nodes[row].close_start);
    TEST_ASSERT_EQUAL_UINT32(6, nodes[row].end - nodes[row].close_start);
    kuijs_syntax_free(&t);

    // a fragment, and an error (the tree freed all the same)
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_parse("<>a</>", 6, "t.jsx", &t, NULL));
    TEST_ASSERT_EQUAL_UINT32(kuijs_node_fragment, t.nodes[t.nodes[0].first_child].kind);
    kuijs_syntax_free(&t);
    TEST_ASSERT_EQUAL_UINT32(kuijs_error, kuijs_parse("<a><b></a>", 10, "bad.jsx", &t, &error));
    TEST_ASSERT_EQUAL_STRING("bad.jsx:1:7: mismatched closing tag", error);
    free(error);
    kuijs_syntax_free(&t);
}

// every app's file parsed (a sound tree) and transformed
static void test_syntax_apps(void)
{
    static const char * const files[] = { "examples/apps/chart.jsx", "examples/apps/gallery.jsx", "examples/apps/invoice.jsx",
        "examples/apps/kanban.jsx", "examples/apps/sample.jsx", "examples/apps/settings.jsx", "examples/apps/team.jsx", "examples/apps/team-card.jsx",
        "examples/glfw3-harness/kui_demo.jsx", "examples/glfw3-harness/kui_form.jsx", "integrations/raylib/example/app.jsx" };
    for (size_t i = 0; i < sizeof(files) / sizeof(files[0]); i++)
    {
        FILE * const f = fopen(files[i], "rb");
        TEST_ASSERT_NOT_NULL_MESSAGE(f, files[i]);
        fseek(f, 0, SEEK_END);
        const long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        char * const src = (char *)malloc((size_t)n + 1u);
        TEST_ASSERT_EQUAL_UINT64((size_t)n, fread(src, 1, (size_t)n, f));
        src[n] = 0;
        fclose(f);
        kuijs_syntax t;
        char * error = NULL;
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(kuijs_ok, kuijs_parse(src, (size_t)n, files[i], &t, &error), error);
        check_tree(&t);
        char * const out = kuijs_syntax_js(&t);
        TEST_ASSERT_NOT_NULL_MESSAGE(out, files[i]);
        free(out);
        kuijs_syntax_free(&t);
        free(src);
    }
}

/* ---- the runtime ---- */

static void frame(const layz_input * const input)
{
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(kuijs_ok, kuijs_frame(js), kuijs_last_error(js));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, input, 1.0f / 60.0f, 400.0f, 300.0f));
}

static void load(const char * const source)
{
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(kuijs_ok, kuijs_load_source(js, "app.jsx", source), kuijs_last_error(js));
}

static const char * text_of(const char * const id)
{
    const kui__element * const e = kui__get(ui, kui_find(ui, id));
    return e != NULL ? e->text : NULL;
}

// a click on an element (id): pressed, released, a frame for its handler
// (as it renders, with the update's click) and one to see what it did
static void click(const char * const id)
{
    const layz_bounds b = kui_bounds(ui, kui_find(ui, id));
    TEST_ASSERT_TRUE_MESSAGE(b.max.x > b.min.x, id);
    layz_input in = { .mouse = { 0.5f * (b.min.x + b.max.x), 0.5f * (b.min.y + b.max.y) } };
    frame(&in);
    in.buttons = layz_button_left;
    frame(&in);
    in.buttons = 0;
    frame(&in);
    frame(&in);
    frame(&in);
}

// the files a script loaded: its own, then its imports' (a host watches them)
static void test_files(void)
{
    kuijs_deinit(js);
    const kuijs_options options = { .print = print };
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_init(&js, ui, &options));
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_load(js, "examples/apps/team.jsx"));
    TEST_ASSERT_EQUAL_STRING("examples/apps/team.jsx", kuijs_file(js, 0));
    TEST_ASSERT_NOT_NULL(kuijs_file(js, 1));
    TEST_ASSERT_NOT_NULL(strstr(kuijs_file(js, 1), "team-card.jsx"));
    TEST_ASSERT_NULL(kuijs_file(js, 2));
}

static void test_counter(void)
{
    load(
        "import { useState, mount } from 'kui';\n"
        "function Counter({ start }) {\n"
        "  const [n, setN] = useState(start);\n"
        "  return (\n"
        "    <box id='root'>\n"
        "      <text id='label'>Count: {n}</text>\n"
        "      <button id='add' onClick={() => setN(n + 1)}>Add</button>\n"
        "      <button id='reset' onClick={(e) => setN(e.clicks > 1 ? 100 : 0)}>Reset</button>\n"
        "      {n > 2 && <text id='big'>big</text>}\n"
        "    </box>\n"
        "  );\n"
        "}\n"
        "mount(<Counter start={1} />);\n");
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("Count: 1", text_of("label"));
    TEST_ASSERT_EQUAL_UINT32(0u, kui_find(ui, "big"));
    click("add");
    TEST_ASSERT_EQUAL_STRING("Count: 2", text_of("label"));
    click("add");
    TEST_ASSERT_EQUAL_STRING("Count: 3", text_of("label"));
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, kui_find(ui, "big"));
    // (the same elements all along)
    const kui_el label = kui_find(ui, "label");
    click("reset");
    TEST_ASSERT_EQUAL_STRING("Count: 0", text_of("label"));
    TEST_ASSERT_EQUAL_UINT32(label, kui_find(ui, "label"));
    TEST_ASSERT_EQUAL_UINT32(0u, kui_find(ui, "big"));
}

static void test_hooks_and_lists(void)
{
    load(
        "import { useState, useRef, useEffect, useMemo, createContext, useContext, mount, bounds } from 'kui';\n"
        "const Theme = createContext('light');\n"
        "globalThis.log = [];\n"
        "function Item({ name, onPick }) {\n"
        "  const theme = useContext(Theme);\n"
        "  useEffect(() => { log.push('+' + name); return () => log.push('-' + name); }, []);\n"
        "  return <button id={name} class={{ item: true, [theme]: true }} onClick={() => onPick(name)}>{name}</button>;\n"
        "}\n"
        "function List() {\n"
        "  const [items, setItems] = useState(['a', 'b', 'c']);\n"
        "  const [picked, setPicked] = useState('');\n"
        "  const box = useRef(null);\n"
        "  const count = useMemo(() => items.length, [items]);\n"
        "  return (\n"
        "    <Theme.Provider value='dark'>\n"
        "      <box id='list' ref={box} style={{ paddingTop: 2 }}>\n"
        "        {items.map((name) => <Item key={name} name={name} onPick={(n) => { setPicked(n); setItems(items.filter((i) => i !== n)); }} />)}\n"
        "        <text id='info'>{count} {picked} {box.current !== null ? Math.round(bounds(box.current).width) : -1}</text>\n"
        "      </box>\n"
        "    </Theme.Provider>\n"
        "  );\n"
        "}\n"
        "mount(<List />);\n");
    frame(NULL);
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("3  60", text_of("info"));
    TEST_ASSERT_TRUE(kui_has_class(ui, kui_find(ui, "b"), "dark"));
    TEST_ASSERT_TRUE(kui_has_class(ui, kui_find(ui, "b"), "item"));
    const kui_el c = kui_find(ui, "c");
    click("b");
    TEST_ASSERT_EQUAL_STRING("2 b 60", text_of("info"));
    TEST_ASSERT_EQUAL_UINT32(0u, kui_find(ui, "b"));
    // keyed: c is the same element, moved up
    TEST_ASSERT_EQUAL_UINT32(c, kui_find(ui, "c"));
    // b's effect cleaned up when it went
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_load_source(js, "check.js", "if (log.join(',') !== '+a,+b,+c,-b') throw new Error(log.join(','));"));
}

static void test_errors(void)
{
    // a syntax error: where, in the .jsx
    TEST_ASSERT_EQUAL_UINT32(kuijs_error, kuijs_load_source(js, "broken.jsx", "const a = 1;\nconst b = <box></text>;\n"));
    TEST_ASSERT_NOT_NULL(strstr(kuijs_last_error(js), "broken.jsx:2:16"));
    // an exception as it renders: kui's build closed, the next frame fine
    load(
        "import { useState, mount } from 'kui';\n"
        "globalThis.boom = true;\n"
        "function App() { if (globalThis.boom) throw new Error('boom'); return <text id='ok'>ok</text>; }\n"
        "mount(<App />);\n");
    TEST_ASSERT_EQUAL_UINT32(kuijs_error, kuijs_frame(js));
    TEST_ASSERT_NOT_NULL(strstr(kuijs_last_error(js), "boom"));
    TEST_ASSERT_NOT_NULL(strstr(printed, "!Error: boom"));
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_load_source(js, "fix.js", "globalThis.boom = false;"));
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("ok", text_of("ok"));
}

static void test_reload(void)
{
    load(
        "import { mount } from 'kui';\n"
        "console.log('loaded');\n"
        "mount(<text id='t'>one</text>);\n");
    frame(NULL);
    const kui_el t = kui_find(ui, "t");
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_reload(js));
    frame(NULL);
    // a new context, the same element
    TEST_ASSERT_EQUAL_UINT32(t, kui_find(ui, "t"));
    TEST_ASSERT_EQUAL_STRING("loaded\nloaded\n", printed);
}

static void test_input(void)
{
    load(
        "import { useState, mount } from 'kui';\n"
        "function Form() {\n"
        "  const [name, setName] = useState('kui');\n"
        "  const [sent, setSent] = useState('');\n"
        "  return (\n"
        "    <box>\n"
        "      <input id='name' value={name} placeholder='Name' autoFocus\n"
        "        onChange={(e) => setName(e.value.toUpperCase())} onSubmit={(e) => setSent(e.value)} />\n"
        "      <text id='echo'>{name}|{sent}</text>\n"
        "    </box>\n"
        "  );\n"
        "}\n"
        "mount(<Form />);\n");
    frame(NULL);
    frame(NULL);
    const kui_el el = kui_find(ui, "name");
    TEST_ASSERT_TRUE(kui_focused(ui, el));
    TEST_ASSERT_EQUAL_STRING("kui", kui_get_value(ui, el));
    // typed at the end: onChange's state the value from then on
    layz_key keys[] = { { .key = KUI_KEY_END, .action = layz_key_press }, { .codepoint = 'j', .action = layz_key_press },
        { .codepoint = 's', .action = layz_key_press } };
    const layz_input in = { .mouse = { -10.0f, -10.0f }, .keys = keys, .keys_n = 3 };
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(kuijs_ok, kuijs_frame(js), kuijs_last_error(js));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, &in, 1.0f / 60.0f, 400.0f, 300.0f));
    TEST_ASSERT_EQUAL_STRING("kuijs", kui_get_value(ui, el));
    frame(NULL);
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("KUIJS", kui_get_value(ui, el));
    TEST_ASSERT_EQUAL_STRING("KUIJS|", text_of("echo"));
    layz_key enter[] = { { .key = KUI_KEY_ENTER, .action = layz_key_press } };
    const layz_input in2 = { .mouse = { -10.0f, -10.0f }, .keys = enter, .keys_n = 1 };
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_frame(js));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, &in2, 1.0f / 60.0f, 400.0f, 300.0f));
    frame(NULL);
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("KUIJS|KUIJS", text_of("echo"));
}

static void test_select(void)
{
    load(
        "import { useState, mount } from 'kui';\n"
        "function Picker() {\n"
        "  const [fruit, setFruit] = useState('b');\n"
        "  return (\n"
        "    <box>\n"
        "      <select id='fruit' value={fruit} autoFocus onChange={(e) => setFruit(e.value)}>\n"
        "        {['a', 'b', 'c'].map((v) => <option key={v} value={v}>Fruit {v}</option>)}\n"
        "      </select>\n"
        "      <text id='echo'>{fruit}</text>\n"
        "    </box>\n"
        "  );\n"
        "}\n"
        "mount(<Picker />);\n");
    frame(NULL);
    frame(NULL);
    const kui_el el = kui_find(ui, "fruit");
    TEST_ASSERT_TRUE(kui_focused(ui, el));
    TEST_ASSERT_EQUAL_STRING("b", kui_get_value(ui, el));
    TEST_ASSERT_EQUAL_STRING("Fruit a", kui__get(ui, kui_first_child(ui, el))->text);
    layz_key down[] = { { .key = KUI_KEY_DOWN, .action = layz_key_press } };
    const layz_input in = { .mouse = { -10.0f, -10.0f }, .keys = down, .keys_n = 1 };
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(kuijs_ok, kuijs_frame(js), kuijs_last_error(js));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, &in, 1.0f / 60.0f, 400.0f, 300.0f));
    frame(NULL);
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("c", kui_get_value(ui, el));
    TEST_ASSERT_EQUAL_STRING("c", text_of("echo"));
}

static void test_canvas(void)
{
    load(
        "import { useState, mount } from 'kui';\n"
        "function Chart() {\n"
        "  const [n, setN] = useState(1);\n"
        "  return <box><canvas id='c' paint='gauge' data={{ value: n }} onClick={() => setN(n + 1)} />"
        "<canvas id='d' data='raw' /></box>;\n"
        "}\n"
        "mount(<Chart />);\n");
    frame(NULL);
    frame(NULL);
    const kui_el c = kui_find(ui, "c");
    TEST_ASSERT_EQUAL_STRING("{\"value\":1}", kui_get_data(ui, c));
    TEST_ASSERT_EQUAL_UINT32(kui__atom(ui, "gauge"), kui__get(ui, c)->paint_name);
    const kui_el d = kui_find(ui, "d");
    TEST_ASSERT_EQUAL_STRING("raw", kui_get_data(ui, d));
    TEST_ASSERT_EQUAL_UINT32(0u, kui__get(ui, d)->paint_name);
}

typedef struct paint_state
{
    float value;
} paint_state;

static const kuijs_field paint_fields[] = { KUIJS_FIELD(paint_state, value, KUIJS_FLOAT) };

static const kuijs__canvas * canvas_of(const char * const id)
{
    return kuijs__canvas_of(js, kui_find(ui, id));
}

// a script's value as text (its global scope's)
static kuijs_result eval_js(const char * const expr, char * const out, const size_t cap)
{
    JSContext * const ctx = kuijs_context(js);
    JSValue v = JS_Eval(ctx, expr, strlen(expr), "<test>", JS_EVAL_TYPE_GLOBAL);
    if (JS_IsException(v))
    {
        JSValue e = JS_GetException(ctx);
        const char * const m = JS_ToCString(ctx, e);
        snprintf(out, cap, "!%s", m != NULL ? m : "?");
        JS_FreeCString(ctx, m);
        JS_FreeValue(ctx, e);
        return kuijs_error;
    }
    const char * const t = JS_ToCString(ctx, v);
    snprintf(out, cap, "%s", t != NULL ? t : "");
    JS_FreeCString(ctx, t);
    JS_FreeValue(ctx, v);
    return kuijs_ok;
}

// components whose render can't have changed kept, not run: by props (by
// value, inline closures too), state, hosts' fields, context, events
// state set by an effect (after the frame's render): the component renders
// again at the next frame, kept or not
static void test_effect_state(void)
{
    paint_state state = { 1.0f };
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_bind(js, "paint", &state, paint_fields, 1));
    load(
        "import { useState, useEffect, useHost, mount } from 'kui';\n"
        "function Inner() {\n"
        "  const v = useHost('paint').value;\n"
        "  const [s, setS] = useState(0);\n"
        "  useEffect(() => { if (v > 1) setS(v); }, [v]);\n"
        "  return <text id='inner'>{String(s)}</text>;\n"
        "}\n"
        "function Outer() { return <box><Inner /></box>; }\n"
        "mount(<Outer />);\n");
    frame(NULL);
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("0", text_of("inner"));
    state.value = 2.0f;
    frame(NULL);
    frame(NULL);
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("2", text_of("inner"));
}

// focus(el), blur(el), focused(el): HTML's element.focus() and blur()
static void test_focus(void)
{
    paint_state state = { 1.0f };
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_bind(js, "paint", &state, paint_fields, 1));
    load(
        "import { useRef, useEffect, useHost, focus, blur, focused, mount } from 'kui';\n"
        "function App() {\n"
        "  const v = useHost('paint').value;\n"
        "  const ref = useRef(null);\n"
        "  useEffect(() => { if (v === 2) focus(ref.current); else if (v === 3) blur(ref.current); }, [v]);\n"
        "  return <box><input id='field' ref={ref} /><text id='has'>{focused(ref.current) ? 'yes' : 'no'}</text></box>;\n"
        "}\n"
        "mount(<App />);\n");
    frame(NULL);
    frame(NULL);
    TEST_ASSERT_FALSE(kui_focused(ui, kui_find(ui, "field")));
    state.value = 2.0f;
    frame(NULL);
    frame(NULL);
    frame(NULL);
    TEST_ASSERT_TRUE(kui_focused(ui, kui_find(ui, "field")));
    TEST_ASSERT_EQUAL_STRING("yes", text_of("has"));
    state.value = 3.0f;
    frame(NULL);
    frame(NULL);
    frame(NULL);
    TEST_ASSERT_FALSE(kui_focused(ui, kui_find(ui, "field")));
    TEST_ASSERT_EQUAL_STRING("no", text_of("has"));
}

static void test_keeps(void)
{
    paint_state state = { 1.0f };
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_bind(js, "paint", &state, paint_fields, 1));
    load(
        "import { useState, useEffect, useHost, createContext, useContext, mount, renders } from 'kui';\n"
        "globalThis.runs = {};\n"
        "globalThis.log = [];\n"
        "const run = (name) => { runs[name] = (runs[name] || 0) + 1; };\n"
        "const Theme = createContext('light');\n"
        "function Row({ name, selected, onPick, style }) {\n"
        "  run(name);\n"
        "  const [n, setN] = useState(0);\n"
        "  useEffect(() => { log.push('+' + name); return () => log.push('-' + name); }, []);\n"
        "  return <button id={name} style={style} class={{ on: selected }} onClick={() => { setN(n + 1); onPick(name); }}>{name + n}</button>;\n"
        "}\n"
        "function Value() {\n"
        "  run('value');\n"
        "  return <text id='value'>{String(useHost('paint').value)}</text>;\n"
        "}\n"
        "function Themed() {\n"
        "  run('themed');\n"
        "  return <text id='theme'>{useContext(Theme)}</text>;\n"
        "}\n"
        "function Still() {\n"
        "  run('still');\n"
        "  return <box id='still'><text>still</text></box>;\n"
        "}\n"
        "function App() {\n"
        "  run('app');\n"
        "  const [picked, setPicked] = useState('');\n"
        "  return (\n"
        "    <Theme.Provider value={picked === 'c' ? 'dark' : 'light'}>\n"
        "      <box id='root'>\n"
        "        {['a', 'b', 'c'].map((name) => <Row key={name} name={name} selected={picked === name} style={{ width: 40, height: 20 }} onPick={(n) => setPicked(n)} />)}\n"
        "        <Value />\n"
        "        <Themed />\n"
        "        <Still />\n"
        "        <text id='picked'>{picked}</text>\n"
        "      </box>\n"
        "    </Theme.Provider>\n"
        "  );\n"
        "}\n"
        "mount(<App />);\n"
        "globalThis.counts = () => ['app', 'a', 'b', 'c', 'value', 'themed', 'still'].map((n) => runs[n] || 0).join(' ');\n"
        "globalThis.frameCounts = () => { const r = renders(); return r.rendered + ' ' + r.kept; };\n");
    char out[256];
    frame(NULL);
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, eval_js("counts()", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("1 1 1 1 1 1 1", out);
    const kui_el still = kui_find(ui, "still"), a = kui_find(ui, "a");
    // (nothing changed: the app kept whole, its elements as they were)
    frame(NULL);
    frame(NULL);
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, eval_js("counts() + ' | ' + frameCounts()", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("1 1 1 1 1 1 1 | 0 1", out);
    TEST_ASSERT_EQUAL_UINT32(still, kui_find(ui, "still"));
    TEST_ASSERT_EQUAL_UINT32(a, kui_find(ui, "a"));
    TEST_ASSERT_EQUAL_STRING("1", text_of("value"));
    // (a host's field: its reader and those it's in run; the rest, their
    // props the same (inline closures and styles too), kept)
    state.value = 2.0f;
    frame(NULL);
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, eval_js("counts() + ' | ' + frameCounts()", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("2 1 1 1 2 1 1 | 2 5", out);
    TEST_ASSERT_EQUAL_STRING("2", text_of("value"));
    // (a click: what's in the way of its events runs (b and the app, in
    // the frames of its enter, its press, its click, then its state's set:
    // four), the rest kept)
    click("b");
    TEST_ASSERT_EQUAL_STRING("b", text_of("picked"));
    TEST_ASSERT_EQUAL_STRING("b1", text_of("b"));
    TEST_ASSERT_TRUE(kui_has_class(ui, kui_find(ui, "b"), "on"));
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, eval_js("counts()", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("6 1 5 1 2 1 1", out);
    // (context: its readers run as it changes; b runs for its leave, its
    // blur, and its selected prop; a never)
    click("c");
    TEST_ASSERT_EQUAL_STRING("dark", text_of("theme"));
    TEST_ASSERT_FALSE(kui_has_class(ui, kui_find(ui, "b"), "on"));
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, eval_js("counts()", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("10 1 8 5 2 2 1", out);
    // (kept components keep their state, and their effects stand)
    click("b");
    TEST_ASSERT_EQUAL_STRING("b2", text_of("b"));
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, eval_js("log.join(',')", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("+a,+b,+c", out);
    TEST_ASSERT_EQUAL_UINT32(still, kui_find(ui, "still"));
    TEST_ASSERT_EQUAL_UINT32(a, kui_find(ui, "a"));
}

static void test_js_painters(void)
{
    paint_state state = { 0.5f };
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_bind(js, "paint", &state, paint_fields, 1));
    load(
        "import { mount, defineTag, color, useHost } from 'kui';\n"
        "import * as kvg from 'koivg';\n"
        "try { kvg.beginPath(); console.log('drew'); } catch (e) { console.log('outside a painter: ' + e.message); }\n"
        "defineTag('dial', ({ kvg, width: w, height: h, props }) => {\n"
        "  kvg.setFillColor(color(props.color));\n"
        "  kvg.drawRect(0, 0, w * props.value, h);\n"
        "});\n"
        "function App() {\n"
        "  const s = useHost('paint');\n"
        "  return <box>\n"
        "    <canvas id='c' style={{ width: 50, height: 20, padding: 5 }} paint={({ kvg, width: w, height: h }) => {\n"
        "      kvg.pushScope(); kvg.setFillLinearGradient(0, 0, w, 0, [[0, kvg.hex(0xff0000)], [1, kvg.srgba(0, 0, 1)]]);\n"
        "      kvg.beginPath(); kvg.moveTo(0, 0); kvg.lineTo(w, h); kvg.arcTo(0, h, 4, 4, 0, false, true); kvg.close(); kvg.endPath();\n"
        "      kvg.drawBlur(0, 0, w, h, 4); kvg.clipRect(0, 0, w, h);\n"
        "    }} />\n"
        "    <dial id='d' value={s.value} color='#00ff00' style={{ width: 100, height: 10 }}><text id='in'>inside</text></dial>\n"
        "  </box>;\n"
        "}\n"
        "mount(<App />);\n");
    TEST_ASSERT_EQUAL_STRING("outside a painter: koivg: draw calls are made in a painter\n", printed);
    frame(NULL);
    frame(NULL);
    TEST_ASSERT_EQUAL_UINT32(2u, (kvg_u32)js->canvases_n);
    const kuijs__canvas * const d = canvas_of("d");
    TEST_ASSERT_NOT_NULL(d);
    // (the dial: its color, then its rect, half its width)
    TEST_ASSERT_EQUAL_size_t(5u + 5u, d->drawn.n);
    TEST_ASSERT_EQUAL_FLOAT(50.0f, d->drawn.ops[8]);
    TEST_ASSERT_EQUAL_FLOAT(10.0f, d->drawn.ops[9]);
    TEST_ASSERT_EQUAL_STRING("inside", text_of("in"));
    const kuijs__canvas * const c = canvas_of("c");
    TEST_ASSERT_TRUE(c != NULL && c->drawn.n > 30u);
    // (the same calls: the same hash; new ones: a new one)
    const kvg_u64 h = kui_draw_hash(ui);
    frame(NULL);
    TEST_ASSERT_TRUE(h == kui_draw_hash(ui));
    state.value = 0.25f;
    frame(NULL);
    TEST_ASSERT_TRUE(h != kui_draw_hash(ui));
    TEST_ASSERT_EQUAL_FLOAT(25.0f, canvas_of("d")->drawn.ops[8]);

    // drawn: replayed into koivg (what they left open ended)
    const kvg_options options = { .max_dimensions = { .x = 128, .y = 64 }, .backend = kvg_backend_cpu };
    kvg_api * api = NULL;
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_api_init_alloc(&api, &options, &mems_system_allocator));
    kvg_set_api(api);
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_begin_frame());
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_draw(ui));
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, api->last_error);
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_end_frame());
    kvg_set_api(NULL);
    kvg_api_deinit_alloc(api, &mems_system_allocator);

    // a canvas not rendered: kui's painter for it gone
    state.value = 0.0f;
    load("import { mount } from 'kui';\nmount(<box />);\n");
    frame(NULL);
    TEST_ASSERT_EQUAL_UINT32(0u, (kvg_u32)js->canvases_n);
}

// dashed strokes and sweep gradients: recorded (a stroke's dashes after
// its five numbers), replayed into koivg; the clock (useTime)
static void test_js_dashes_and_sweeps(void)
{
    load(
        "import { mount, useTime } from 'kui';\n"
        "function App() {\n"
        "  console.log(`t ${useTime().toFixed(4)}`);\n"
        "  return <canvas id='c' style={{ width: 64, height: 32 }} paint={({ kvg }) => {\n"
        "    kvg.setFill(kvg.FILL_NONE);\n"
        "    kvg.setStroke({ width: 4, dashes: [4, 4], dashOffset: 0 });\n"
        "    kvg.setStrokeColor([1, 0, 0, 1]);\n"
        "    kvg.beginPath(); kvg.moveTo(0, 10); kvg.lineTo(32, 10); kvg.endPath();\n"
        "    kvg.setHitId(3);\n"
        "    kvg.setStroke(0); kvg.setFill(kvg.FILL_NON_ZERO);\n"
        "    kvg.setFillSweepGradient(48, 24, 0, 2 * Math.PI, [[0, [1, 0, 0, 1]], [1, [0, 0, 1, 1]]]);\n"
        "    kvg.drawRect(32, 16, 32, 16);\n"
        "  }} />;\n"
        "}\n"
        "mount(<App />);\n");
    frame(NULL);
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("t 0.0000\nt 0.0167\n", printed);
    const kuijs__canvas * const c = canvas_of("c");
    TEST_ASSERT_NOT_NULL(c);
    // (setFill, then setStroke: width join miter caps offset, 2 dashes)
    TEST_ASSERT_EQUAL_FLOAT(4.0f, c->drawn.ops[3]);
    TEST_ASSERT_EQUAL_FLOAT(2.0f, c->drawn.ops[9]);
    TEST_ASSERT_EQUAL_FLOAT(4.0f, c->drawn.ops[10]);
    // (its ops walked past the dashes and the sweep: its hit id found)
    TEST_ASSERT_TRUE(kvgjs_recording_hits(&c->drawn));

    const kvg_options options = { .max_dimensions = { .x = 64, .y = 32 }, .backend = kvg_backend_cpu };
    kvg_api * api = NULL;
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_api_init_alloc(&api, &options, &mems_system_allocator));
    kvg_set_api(api);
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_begin_frame());
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_draw(ui));
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, api->last_error);
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_end_frame());
    kvg_pixels p;
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_get_target_pixels(&p));
    #define AT(x, y, k) p.data[(kvg_size)(y) * p.stride + (kvg_size)(x) * 4u + (k)]
    // a dash, then a gap
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 1.0f, AT(2, 10, 0));
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 0.0f, AT(6, 10, 0));
    // the sweep: red just past its start (to the center's right, below it),
    // bluer most of the way round (above it)
    TEST_ASSERT_TRUE(AT(62, 26, 0) > AT(62, 26, 2));
    TEST_ASSERT_TRUE(AT(60, 18, 2) > AT(60, 18, 0));
    #undef AT
    kvg_set_api(NULL);
    kvg_api_deinit_alloc(api, &mems_system_allocator);
}

// a freeform gradient from a painter: a guide path (its handle the
// recording's own: 0), its colors along it, a point's; drawn in two frames
// (each replay's guide its own)
static void test_js_freeform(void)
{
    load(
        "import { mount } from 'kui';\n"
        "function App() {\n"
        "  return <canvas id='c' style={{ width: 64, height: 32 }} paint={({ kvg }) => {\n"
        "    kvg.beginGuidePath(); kvg.svgPath('M4.5 16.5H60.5');\n"
        "    const guide = kvg.endGuidePath();\n"
        "    console.log(`guide ${guide}`);\n"
        "    kvg.setFill(kvg.FILL_NON_ZERO);\n"
        "    kvg.setFillFreeformGradient({ mode: kvg.FREEFORM_SHEPARD,\n"
        "      points: [{ at: [32.5, 2.5], color: [0, 1, 0, 1] }],\n"
        "      paths: [{ guide, along: kvg.ALONG_FRACTION, colors: [[0, [1, 0, 0, 1]], [1, [0, 0, 1, 1]]] }] });\n"
        "    kvg.drawRect(0, 0, 64, 32);\n"
        "  }} />;\n"
        "}\n"
        "mount(<App />);\n");
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("guide 0\n", printed);
    const kvg_options options = { .max_dimensions = { .x = 64, .y = 32 }, .backend = kvg_backend_cpu };
    kvg_api * api = NULL;
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_api_init_alloc(&api, &options, &mems_system_allocator));
    kvg_set_api(api);
    for (int f = 0; f < 2; f++)
    {
        TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_begin_frame());
        TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_draw(ui));
        TEST_ASSERT_EQUAL_UINT32(kvg_ok, api->last_error);
        TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_end_frame());
        kvg_pixels p;
        TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_get_target_pixels(&p));
        #define AT(x, y, k) p.data[(kvg_size)(y) * p.stride + (kvg_size)(x) * 4u + (k)]
        // (on the guide half way: half each; at the point: green)
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, 0.5f, AT(32, 16, 0));
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, 0.0f, AT(32, 16, 1));
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, 0.5f, AT(32, 16, 2));
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, 1.0f, AT(32, 2, 1));
        #undef AT
    }
    kvg_set_api(NULL);
    kvg_api_deinit_alloc(api, &mems_system_allocator);
}

// gradient backgrounds from JSX styles: linear (background's shorthand, its
// color none), radial (background-image over a color), freeform (a path's
// stops and a point)
static void test_js_gradient_backgrounds(void)
{
    load(
        "import { mount } from 'kui';\n"
        "function App() {\n"
        "  return <box style={{ flexDirection: 'column', width: 64, height: 96 }}>\n"
        "    <box style={{ width: 64, height: 32, background: 'linear-gradient(to right, #ff0000, #0000ff)' }} />\n"
        "    <box style={{ width: 64, height: 32, background: '#00ff00',\n"
        "      backgroundImage: 'radial-gradient(circle 8px at 16px 16px, #ff0000 100%, transparent 100%)' }} />\n"
        "    <box style={{ width: 64, height: 32,\n"
        "      background: 'freeform-gradient(shepard, #00ff00 50% 5%, path(\"M7 50L93 50\", #ff0000, #0000ff))' }} />\n"
        "  </box>;\n"
        "}\n"
        "mount(<App />);\n");
    frame(NULL);
    const kvg_options options = { .max_dimensions = { .x = 64, .y = 96 }, .backend = kvg_backend_cpu };
    kvg_api * api = NULL;
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_api_init_alloc(&api, &options, &mems_system_allocator));
    kvg_set_api(api);
    for (int f = 0; f < 2; f++)
    {
        TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_clear((kvg_color){ .c = { 0.0f, 0.0f, 0.0f, 1.0f } }));
        TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_begin_frame());
        TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_draw(ui));
        TEST_ASSERT_EQUAL_UINT32(kvg_ok, api->last_error);
        TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_end_frame());
        kvg_pixels p;
        TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_get_target_pixels(&p));
        #define AT(x, y, k) p.data[(kvg_size)(y) * p.stride + (kvg_size)(x) * 4u + (k)]
        // (left red, right blue, the middle as much of each)
        TEST_ASSERT_TRUE(AT(0, 16, 0) > 0.95f && AT(0, 16, 2) < 0.05f);
        TEST_ASSERT_TRUE(AT(63, 16, 2) > 0.95f && AT(63, 16, 0) < 0.05f);
        TEST_ASSERT_FLOAT_WITHIN(1e-2f, AT(31, 16, 0), AT(32, 16, 2));
        TEST_ASSERT_TRUE(AT(32, 16, 0) > 0.1f && AT(32, 16, 0) < 0.9f);
        // (the circle red, around it the color)
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, 1.0f, AT(16, 48, 0));
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, 0.0f, AT(16, 48, 1));
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, 1.0f, AT(40, 48, 1));
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, 0.0f, AT(40, 48, 0));
        // (the path's ends red and blue, the point green)
        TEST_ASSERT_TRUE(AT(5, 80, 0) > 0.9f && AT(5, 80, 2) < 0.1f);
        TEST_ASSERT_TRUE(AT(59, 80, 2) > 0.9f && AT(59, 80, 0) < 0.1f);
        TEST_ASSERT_TRUE(AT(32, 65, 1) > 0.9f);
        #undef AT
    }
    kvg_set_api(NULL);
    kvg_api_deinit_alloc(api, &mems_system_allocator);
}

static void test_js_hits(void)
{
    const kvg_options options = { .max_dimensions = { .x = 128, .y = 64 }, .backend = kvg_backend_cpu };
    kvg_api * api = NULL;
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_api_init_alloc(&api, &options, &mems_system_allocator));
    kvg_set_api(api);
    load(
        "import { mount, defineTag, useState, useEffect } from 'kui';\n"
        "defineTag('pads', ({ kvg, width, height, style, event, hit }) => {\n"
        "  if (event !== null) console.log(`event ${event.type} ${event.x} ${event.y} hover ${style.hover}`);\n"
        "  if (hit !== null) console.log(`painted with hit ${hit.id}`);\n"
        "  kvg.setHitId(1); kvg.drawRect(0, 0, width / 2, height);\n"
        "  kvg.setFillColor([0.2, 0.4, 0.6, 1]);\n"
        "  kvg.setHitId(2); kvg.drawRect(width / 2, 0, width / 2, height);\n"
        "}, { onHit: (hit, props) => console.log(`tag hit ${hit.id} ${hit.event.type} ${props.name} ${hit.color.map((v) => Math.round(v * 255))}`\n"
        "  + ` ${hit.hits[0].color[2] === hit.color[2]}`) });\n"
        "function App() {\n"
        "  const [last, setLast] = useState(0);\n"
        "  useEffect(() => { if (last !== 0) console.log(`state ${last}`); }, [last]);\n"
        "  return <box>\n"
        "    <pads name='p' style={{ width: 100, height: 20 }} onHit={(hit) => setLast(hit.id)} />\n"

        "  </box>;\n"
        "}\n"
        "mount(<App />);\n");
    frame(NULL);
    frame(NULL);
    const layz_input over = { .mouse = { 75.0f, 10.0f } };
    for (int i = 0; i < 3; i++)
    {
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(kuijs_ok, kuijs_frame(js), kuijs_last_error(js));
        TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, &over, 1.0f / 60.0f, 400.0f, 300.0f));
        TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_begin_frame());
        TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_draw(ui));
        TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_end_frame());
    }
    // (its event: the enter over the move; its hit (the move's: its paint's
    // color), handled once, painted with until the next)
    TEST_ASSERT_EQUAL_STRING("event enter 75 10 hover true\ntag hit 2 move p 51,102,153,255 true\npainted with hit 2\nstate 2\npainted with hit 2\n", printed);
    kvg_set_api(NULL);
    kvg_api_deinit_alloc(api, &mems_system_allocator);
}

// the pointer still over a canvas whose draws change under it: hit again
// as it's drawn, given (as a move's) only when what's under it changed
static void test_js_hover_stands(void)
{
    const kvg_options options = { .max_dimensions = { .x = 128, .y = 64 }, .backend = kvg_backend_cpu };
    kvg_api * api = NULL;
    TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_api_init_alloc(&api, &options, &mems_system_allocator));
    kvg_set_api(api);
    paint_state state = { 0.0f };
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_bind(js, "paint", &state, paint_fields, 1));
    load(
        "import { mount, defineTag, useHost } from 'kui';\n"
        "defineTag('pads', ({ kvg, width, height, props }) => {\n"
        "  const [a, b] = props.swapped ? [2, 1] : [1, 2];\n"
        "  kvg.setHitId(a); kvg.drawRect(0, 0, width / 2, height);\n"
        "  kvg.setHitId(b); kvg.drawRect(width / 2, 0, width / 2, height);\n"
        "}, { onHit: (hit) => console.log(`hit ${hit.id} ${hit.event.type}`) });\n"
        "function App() {\n"
        "  const s = useHost('paint');\n"
        "  return <pads swapped={s.value > 0} style={{ width: 100, height: 20 }} />;\n"
        "}\n"
        "mount(<App />);\n");
    const layz_input over = { .mouse = { 75.0f, 10.0f } };
    for (int i = 0; i < 8; i++)
    {
        // (swapped, the pointer still, after its first hit)
        if (i == 4) state.value = 1.0f;
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(kuijs_ok, kuijs_frame(js), kuijs_last_error(js));
        TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, &over, 1.0f / 60.0f, 400.0f, 300.0f));
        TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_begin_frame());
        TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_draw(ui));
        TEST_ASSERT_EQUAL_UINT32(kvg_ok, kvg_end_frame());
    }
    // (the move's hit; the same under a still pointer, not given again; the
    // swap's, once)
    TEST_ASSERT_EQUAL_STRING("hit 2 move\nhit 1 move\n", printed);
    kvg_set_api(NULL);
    kvg_api_deinit_alloc(api, &mems_system_allocator);
}

// an app by its name: name.jsx, and name.json beside it when there's one
static void test_find_app(void)
{
    char dir[] = "/tmp/kuijs-find-XXXXXX";
    TEST_ASSERT_NOT_NULL(mkdtemp(dir));
    char chart[256], chart_jsx[256], chart_json[256], bare[256], bare_jsx[256], other[256];
    snprintf(chart, sizeof(chart), "%s/chart", dir);
    snprintf(chart_jsx, sizeof(chart_jsx), "%s/chart.jsx", dir);
    snprintf(chart_json, sizeof(chart_json), "%s/chart.json", dir);
    snprintf(bare, sizeof(bare), "%s/bare", dir);
    snprintf(bare_jsx, sizeof(bare_jsx), "%s/bare.jsx", dir);
    snprintf(other, sizeof(other), "%s/other.json", dir);
    const char * const made[] = { chart_jsx, chart_json, bare_jsx };
    for (int i = 0; i < 3; i++) { FILE * const f = fopen(made[i], "wb"); TEST_ASSERT_NOT_NULL(f); fclose(f); }
    char app_buf[256], data_buf[256];
    const char * app, * data;
    // its name, its .jsx or its .json: the .jsx, the .json its data
    const char * const names[] = { chart, chart_jsx, chart_json };
    for (int i = 0; i < 3; i++)
    {
        data = NULL;
        kuijs_find_app(names[i], &app, &data, app_buf, data_buf, sizeof(app_buf));
        TEST_ASSERT_EQUAL_STRING(chart_jsx, app);
        TEST_ASSERT_EQUAL_STRING(chart_json, data);
    }
    // no .json beside it: no data; data given: kept
    data = NULL;
    kuijs_find_app(bare, &app, &data, app_buf, data_buf, sizeof(app_buf));
    TEST_ASSERT_EQUAL_STRING(bare_jsx, app);
    TEST_ASSERT_NULL(data);
    data = other;
    kuijs_find_app(chart, &app, &data, app_buf, data_buf, sizeof(app_buf));
    TEST_ASSERT_EQUAL_STRING(chart_jsx, app);
    TEST_ASSERT_EQUAL_STRING(other, data);
    // too long for the buffers: as given
    data = NULL;
    kuijs_find_app(chart_json, &app, &data, app_buf, data_buf, 4);
    TEST_ASSERT_EQUAL_STRING(chart_json, app);
    for (int i = 0; i < 3; i++) remove(made[i]);
    rmdir(dir);
}

static void test_data(void)
{
    const char * const json = "{\"title\": \"one\", \"n\": 2}";
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_set_data(js, json, strlen(json)));
    load(
        "import { mount, useData } from 'kui';\n"
        "function App() { const d = useData(); return <text id='t'>{d === null ? 'none' : `${d.title} ${d.n}`}</text>; }\n"
        "mount(<App />);\n");
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("one 2", text_of("t"));
    const char * const two = "{\"title\": \"two\", \"n\": 3}";
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_set_data(js, two, strlen(two)));
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("two 3", text_of("t"));
    // kept across a reload; bad JSON: an error, the data as it was
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_reload(js));
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("two 3", text_of("t"));
    TEST_ASSERT_EQUAL_UINT32(kuijs_error, kuijs_set_data(js, "{nope", 5));
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("two 3", text_of("t"));
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_set_data(js, NULL, 0));
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("none", text_of("t"));
}

static void test_unitless_styles(void)
{
    load(
        "import { mount } from 'kui';\n"
        "mount(<box id='row' style={{ width: 90, flexDirection: 'row' }}><box id='a' style={{ flex: 1 }} /><box id='b' style={{ flex: 2, opacity: 0.5, order: -1 }} /></box>);\n");
    frame(NULL);
    frame(NULL);
    const kui_el a = kui_find(ui, "a"), b = kui_find(ui, "b");
    TEST_ASSERT_EQUAL_FLOAT(30.0f, kui_bounds(ui, a).max.x - kui_bounds(ui, a).min.x);
    TEST_ASSERT_EQUAL_FLOAT(60.0f, kui_bounds(ui, b).max.x - kui_bounds(ui, b).min.x);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, kui_bounds(ui, b).min.x);
    TEST_ASSERT_EQUAL_FLOAT(0.5f, kui__get(ui, b)->style.opacity);
}

typedef struct host_scene
{
    float spin;
    char label[8];
    int on;
    unsigned char count;
} host_scene;

static const kuijs_field host_scene_fields[] = {
    KUIJS_FIELD(host_scene, spin, KUIJS_FLOAT),
    KUIJS_FIELD(host_scene, label, KUIJS_STRING),
    KUIJS_FIELD(host_scene, on, KUIJS_BOOL),
    KUIJS_FIELD(host_scene, count, KUIJS_UINT),
};

static void test_host_state(void)
{
    host_scene scene = { 1.5f, "ab", 1, 254 };
    host_scene alt = { 9.0f, "alt", 0, 0 };
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_bind(js, "scene", &scene, host_scene_fields, 4));
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_bind(js, "alt", &alt, host_scene_fields, 4));
    load(
        "import { useHost, useEffect, mount, HostContext } from 'kui';\n"
        "function Show() {\n"
        "  const s = useHost('scene');\n"
        "  return <text id='show'>{s.spin}|{s.label}|{s.on ? 'on' : 'off'}|{s.count}</text>;\n"
        "}\n"
        "function Bump() {\n"
        "  const s = useHost('scene');\n"
        "  useEffect(() => {\n"
        "    s.set({ spin: s.spin + 1 });\n"
        "    s.set((now) => ({ label: now.label + '!', count: now.count + 1 }));\n"
        "    s.set((now) => ({ spin: now.spin * 2 }));\n"
        "  });\n"
        "  return <text id='seen'>{s.spin}</text>;\n"
        "}\n"
        "function Other() {\n"
        "  return <text id='other'>{useHost('scene').label}</text>;\n"
        "}\n"
        "mount(\n"
        "  <box>\n"
        "    <Show />\n"
        "    <Bump />\n"
        "    <HostContext.Provider value={{ scene: 'alt' }}><Other /></HostContext.Provider>\n"
        "  </box>\n"
        ");\n");
    frame(NULL);
    // read as the frame began; set at its end (sets after sets see them)
    TEST_ASSERT_EQUAL_STRING("1.5|ab|on|254", text_of("show"));
    TEST_ASSERT_EQUAL_STRING("alt", text_of("other"));
    TEST_ASSERT_EQUAL_FLOAT(5.0f, scene.spin);
    TEST_ASSERT_EQUAL_STRING("ab!", scene.label);
    TEST_ASSERT_EQUAL_UINT8(255, scene.count);
    TEST_ASSERT_TRUE(kuijs_changed(js, "scene", "spin"));
    TEST_ASSERT_TRUE(kuijs_changed(js, "scene", NULL));
    TEST_ASSERT_FALSE(kuijs_changed(js, "scene", "on"));
    TEST_ASSERT_FALSE(kuijs_changed(js, "alt", NULL));
    // the host's own writes, before a frame
    scene.on = 0;
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("5|ab!|off|255", text_of("show"));
    TEST_ASSERT_FALSE(kuijs_changed(js, "scene", "on"));
    // strings cut to fit (with their NUL); integers wrap as C's
    for (int i = 0; i < 6; i++) frame(NULL);
    TEST_ASSERT_EQUAL_STRING("ab!!!!!", scene.label);
    TEST_ASSERT_EQUAL_UINT8(6, scene.count);
    // kept across a reload; bound again with fewer fields
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_reload(js));
    frame(NULL);
    TEST_ASSERT_NOT_NULL(strstr(text_of("show"), "|ab!!!!!|off|"));
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_bind(js, "alt", &alt, host_scene_fields, 2));
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("alt", text_of("other"));
    // an unbound name: an error
    load("import { useHost, mount } from 'kui';\nfunction A() { return <text>{useHost('nope').x}</text>; }\nmount(<A />);\n");
    TEST_ASSERT_EQUAL_UINT32(kuijs_error, kuijs_frame(js));
    TEST_ASSERT_NOT_NULL(strstr(kuijs_last_error(js), "nope"));
}

// layout files (.kui.jsx) imported: their components rendered by
// kuilayout.h's runtime, with this app's props, its host's fields (read and
// set), events to its handlers, a slot filled by its children, a layout
// importing another; the files watched; a layout's error with its place
static void write_text(const char * const path, const char * const text)
{
    FILE * const f = fopen(path, "wb");
    TEST_ASSERT_NOT_NULL(f);
    fputs(text, f);
    fclose(f);
}

static void test_layouts(void)
{
    char dir[] = "/tmp/kuilayout-XXXXXX";
    TEST_ASSERT_NOT_NULL(mkdtemp(dir));
    char panel[256], badge[256], app[2048];
    snprintf(panel, sizeof(panel), "%s/panel.kui.jsx", dir);
    snprintf(badge, sizeof(badge), "%s/badge.kui.jsx", dir);
    write_text(panel,
        "import { layout, props, events, slots, hosts } from \"kui/layout\";\n"
        "import { Badge } from \"./badge.kui.jsx\";\n"
        "\n"
        "export const Panel = layout({\n"
        "  props: props({ title: \"string\", items: \"list<string>\" }),\n"
        "  events: events({ pick: [\"number\"] }),\n"
        "  slots: slots([\"footer\"]),\n"
        "  hosts: hosts([\"scene\"]),\n"
        "  render: ({ title, items }) => (\n"
        "    <box id=\"panel\">\n"
        "      <text id=\"title\">{title}</text>\n"
        "      <text id=\"spin\">{format(scene.spin, \"{0:0.0}\")}</text>\n"
        "      <text id=\"motto\">{data.motto}</text>\n"
        "      <button each={items} id={item} onClick={pick(index)}>{item}</button>\n"
        "      <Badge label={scene.label} />\n"
        "      <button id=\"bump\" onClick={set(scene.on, true)}>bump</button>\n"
        "      <slot name=\"footer\" />\n"
        "    </box>\n"
        "  ),\n"
        "});\n");
    write_text(badge,
        "import { layout, props } from \"kui/layout\";\n"
        "\n"
        "export const Badge = layout({\n"
        "  props: props({ label: \"string\" }),\n"
        "  render: ({ label }) => (\n"
        "    <text id=\"badge\">{label}</text>\n"
        "  ),\n"
        "});\n");
    host_scene scene = { 1.5f, "ab", 0, 0 };
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_bind(js, "scene", &scene, host_scene_fields, 4));
    snprintf(app, sizeof(app),
        "import { useState, mount } from 'kui';\n"
        "import { Panel } from '%s';\n"
        "function App() {\n"
        "  const [picked, setPicked] = useState(-1);\n"
        "  return <Panel title={'Picked ' + picked} items={['x', 'y']} onPick={(i) => setPicked(i)}>\n"
        "    <text slot='footer' id='footer'>end</text>\n"
        "  </Panel>;\n"
        "}\n"
        "mount(<App />);\n", panel);
    const char json[] = "{ \"motto\": \"Onward\" }";
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_set_data(js, json, strlen(json)));
    load(app);
    frame(NULL);
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("Picked -1", text_of("title"));
    // (data.x: the app's data's)
    TEST_ASSERT_EQUAL_STRING("Onward", text_of("motto"));
    TEST_ASSERT_EQUAL_STRING("1.5", text_of("spin"));
    TEST_ASSERT_EQUAL_STRING("ab", text_of("badge"));
    TEST_ASSERT_EQUAL_STRING("y", text_of("y"));
    TEST_ASSERT_EQUAL_STRING("end", text_of("footer"));
    // the layout's event: the app's handler; set: the host's field
    click("y");
    TEST_ASSERT_EQUAL_STRING("Picked 1", text_of("title"));
    click("bump");
    TEST_ASSERT_EQUAL_INT(1, scene.on);
    // its files: the app's, the layouts'
    int found = 0;
    for (unsigned i = 0; kuijs_file(js, i) != NULL; i++)
        if (strcmp(kuijs_file(js, i), panel) == 0 || strcmp(kuijs_file(js, i), badge) == 0) found++;
    TEST_ASSERT_EQUAL_INT(2, found);
    // changed and loaded again
    write_text(badge,
        "import { layout, props } from \"kui/layout\";\n"
        "\n"
        "export const Badge = layout({\n"
        "  props: props({ label: \"string\" }),\n"
        "  render: ({ label }) => (\n"
        "    <text id=\"badge\">{format(label, \"[{0}]\")}</text>\n"
        "  ),\n"
        "});\n");
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_reload(js));
    frame(NULL);
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("[ab]", text_of("badge"));
    // an error in a layout: where it is
    write_text(panel, "import { layout } from \"kui/layout\";\nexport const Panel = layout({ render: () => (<><box /></>) });\n");
    TEST_ASSERT_EQUAL_UINT32(kuijs_error, kuijs_reload(js));
    TEST_ASSERT_NOT_NULL(strstr(kuijs_last_error(js), "panel.kui.jsx:2:"));
    TEST_ASSERT_NOT_NULL(strstr(kuijs_last_error(js), "no fragments"));
    unlink(panel);
    unlink(badge);
    rmdir(dir);
}

// a layout edited from JS (the layout editor's natives): its tree, an
// attribute set (an expression; a bad one's error), undone, a part, its
// problems, its text, saved; a preview built (its nodes' elements)
static void test_layout_editing(void)
{
    char dir[] = "/tmp/kuilayout-edit-XXXXXX";
    TEST_ASSERT_NOT_NULL(mkdtemp(dir));
    char file[256], out[256], app[4096];
    snprintf(file, sizeof(file), "%s/card.kui.jsx", dir);
    snprintf(out, sizeof(out), "%s/saved.kui.jsx", dir);
    write_text(file,
        "import { layout, props } from \"kui/layout\";\n"
        "\n"
        "export const Card = layout({\n"
        "  props: props({ title: \"string\" }, { title: \"Hello\" }),\n"
        "  render: ({ title }) => (\n"
        "    <box class=\"card\">\n"
        "      <text id=\"t\">{title}</text>\n"
        "    </box>\n"
        "  ),\n"
        "});\n");
    snprintf(app, sizeof(app),
        "import { mount } from 'kui';\n"
        "import * as N from 'kui:native';\n"
        "const doc = N.editOpen('%s');\n"
        "const r = [];\n"
        "const tree = N.editTree(doc, 'Card');\n"
        "r.push(N.editComponents(doc).join(','), tree.tag, tree.attrs[0].slice(0, 2).join('='), tree.children[0].children[0].text);\n"
        "N.editSetAttr(doc, tree.id, 'gap', '8');\n"
        "N.editSetAttr(doc, tree.id, 'style', '{ padding: 4 }');\n"
        "r.push(N.editTree(doc, 'Card').attrs.map((a) => a.slice(0, 2).join('=')).join(' '));\n"
        "try { N.editSetAttr(doc, tree.id, 'gap', 'a +'); } catch (e) { r.push('bad:' + e.message); }\n"
        "N.editHistory(doc, 'undo');\n"
        "r.push(N.editTree(doc, 'Card').attrs.length, N.editHistory(doc, 'canRedo'));\n"
        "const id = N.editInsert(doc, tree.id, 1, 'element', 'Nope');\n"
        "r.push(N.editCheck(doc).length, N.editCheck(doc)[0].message);\n"
        "N.editRemove(doc, id);\n"
        "N.editSetPart(doc, 0, 'css', '.card { gap: 2px; }');\n"
        "r.push(N.editPart(doc, 0, 'css'), N.editPart(doc, 0, 'props'));\n"
        "try { N.editSetPart(doc, 0, 'slots', '[1]'); } catch (e) { r.push('part:' + e.message); }\n"
        "r.push(JSON.stringify(N.editValue('{ a: [1, \\\"b\\\", true], c: -2.5 }')));\n"
        "try { N.editValue('a +'); } catch (e) { r.push('value:' + e.message); }\n"
        "N.editSave(doc, '%s');\n"
        "N.preview(0, doc, 'Card', tree.id);\n"
        "mount(<text id='r'>{r.join('|')}</text>);\n", file, out);
    load(app);
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING(
        "Card|box|class=\"card\"|title|class=\"card\" gap=8 style={ padding: 4 }|bad:1:3: one expression expected|2|true|1|<Nope>: no such component (in this file or imported)|.card { gap: 2px; }|"
        "{ title: { type: \"string\", sample: \"Hello\" } }|part:slots isn't as the format has it|"
        "{\"a\":[1,\"b\",true],\"c\":-2.5}|value:1:3: one expression expected", text_of("r"));
    // saved as written: the edits in, read back the same
    FILE * const f = fopen(out, "rb");
    TEST_ASSERT_NOT_NULL(f);
    char saved[1024] = { 0 };
    TEST_ASSERT_TRUE(fread(saved, 1, sizeof(saved) - 1, f) > 0);
    fclose(f);
    TEST_ASSERT_NOT_NULL(strstr(saved, "<box class=\"card\" gap={8}>"));
    TEST_ASSERT_NOT_NULL(strstr(saved, "css: `.card { gap: 2px; }`"));
    TEST_ASSERT_NULL(strstr(saved, "style="));
    // its preview built: its root and text, in its own kui
    TEST_ASSERT_NOT_NULL(js->previews);
    TEST_ASSERT_EQUAL_UINT(2, js->previews[0].built_n);
    TEST_ASSERT_EQUAL_UINT32(0u, kui_find(ui, "t"));
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, kui_find(js->previews[0].ui, "t"));
    unlink(file);
    unlink(out);
    rmdir(dir);
}

// clicks bubble: the innermost element's handler first, then those it's
// in; stopPropagation() keeps it from the ones it's in (a sibling's own
// click not stopped by it)
static void test_stop_propagation(void)
{
    load(
        "import { mount } from 'kui';\n"
        "globalThis.log = [];\n"
        "function App() {\n"
        "  return (\n"
        "    <box id='outer' style={{ width: 200, height: 100 }} onClick={(e) => log.push('outer:' + (e.currentTarget === e.target))}\n"
        "      onMouseDown={() => log.push('down:outer')}>\n"
        "      <box id='row' style={{ width: 200, height: 40 }} onClick={() => log.push('row')} onMouseDown={() => log.push('down:row')}>\n"
        "        <box id='icon' style={{ width: 20, height: 20 }} onClick={(e) => { log.push('icon'); e.stopPropagation(); }} />\n"
        "        <box id='name' style={{ width: 60, height: 20 }} onClick={() => log.push('name')} />\n"
        "      </box>\n"
        "    </box>\n"
        "  );\n"
        "}\n"
        "mount(<App />);\n");
    frame(NULL);
    frame(NULL);
    char out[256];
    click("name");
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, eval_js("log.join(',')", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("down:row,down:outer,name,row,outer:true", out);
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, eval_js("log.length = 0, ''", out, sizeof(out)));
    click("icon");
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, eval_js("log.join(',')", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("down:row,down:outer,icon", out);
}

// keys: onKeyDown on the focused input and on the box it's in (an input's
// keys its own too; each key the input's, then the box's), keys() all of
// them, modifiers() those held
static void test_key_events(void)
{
    load(
        "import { mount, keys, modifiers } from 'kui';\n"
        "globalThis.log = [];\n"
        "function App() {\n"
        "  for (const k of keys()) log.push('all:' + k.key + (k.typing ? '*' : ''));\n"
        "  const m = modifiers();\n"
        "  return (\n"
        "    <box onKeyDown={(e) => log.push('box:' + e.key + (e.alt ? '+alt' : '') + (e.repeat ? '+rep' : ''))}>\n"
        "      <input id='in' autoFocus onKeyDown={(e) => log.push('in:' + e.key + ':' + e.text)} />\n"
        "      <text id='m'>{(m.shift ? 'S' : '') + (m.alt ? 'A' : '') + (m.mod ? 'M' : '')}</text>\n"
        "    </box>\n"
        "  );\n"
        "}\n"
        "mount(<App />);\n");
    frame(NULL);
    frame(NULL);
    TEST_ASSERT_TRUE(kui_focused(ui, kui_find(ui, "in")));
    layz_key ks[] = { { .key = KUI_KEY_UP, .mods = KUI_MOD_ALT, .action = layz_key_press },
        { .key = KUI_KEY_A, .codepoint = 'a', .action = layz_key_press },
        { .key = KUI_KEY_DOWN, .action = layz_key_repeat }, { .key = KUI_KEY_DOWN, .action = layz_key_release } };
    const layz_input in = { .mouse = { -10.0f, -10.0f }, .keys = ks, .keys_n = 4, .mods = KUI_MOD_SHIFT | KUI_MOD_ALT };
    frame(&in);
    frame(NULL);
    char out[256];
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, eval_js("log.join(',')", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("all:up*,all:a*,all:down*,in:up:,box:up+alt,in:a:a,box:a,in:down:,box:down+rep", out);
    TEST_ASSERT_EQUAL_STRING("SA", text_of("m"));
    const layz_input none = { .mouse = { -10.0f, -10.0f }, .mods = KUI_MOD_SUPER };
    frame(&none);
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("M", text_of("m"));
}

// the wheel: over a box with onWheel (or what's in it), its own (the
// scroller it's in left where it is); elsewhere in the scroller, scrolled
static void test_wheel(void)
{
    load(
        "import { mount } from 'kui';\n"
        "globalThis.log = [];\n"
        "function App() {\n"
        "  return (\n"
        "    <scroll id='s' style={{ height: 100, width: 200, overflowY: 'scroll' }}>\n"
        "      <box id='w' style={{ width: 200, height: 30 }} onWheel={(e) => log.push(e.dy)}><text>field</text></box>\n"
        "      <box style={{ width: 200, height: 400 }} />\n"
        "    </scroll>\n"
        "  );\n"
        "}\n"
        "mount(<App />);\n");
    frame(NULL);
    frame(NULL);
    const layz_input over = { .mouse = { 20.0f, 10.0f }, .wheel = { 0.0f, -10.0f } };
    frame(&over);
    frame(NULL);
    char out[128];
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, eval_js("log.join(',')", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("-10", out);
    const kui__element * sc = kui__get(ui, kui_find(ui, "s"));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, sc->node.scroll.y);
    const layz_input below = { .mouse = { 20.0f, 60.0f }, .wheel = { 0.0f, -10.0f } };
    frame(&below);
    frame(NULL);
    sc = kui__get(ui, kui_find(ui, "s"));
    TEST_ASSERT_TRUE(sc->node.scroll.y < 0.0f);
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, eval_js("log.join(',')", out, sizeof(out)));
    TEST_ASSERT_EQUAL_STRING("-10", out);
}

// shortcuts: pressed("mod+z") (Ctrl or Cmd), with Shift another, "escape"
// by name; seen in the render after the update that had them
static void test_pressed_shortcuts(void)
{
    load(
        "import { mount, pressed } from 'kui';\n"
        "globalThis.log = [];\n"
        "function App() {\n"
        "  if (pressed('mod+z')) log.push('undo');\n"
        "  if (pressed('shift+mod+z')) log.push('redo');\n"
        "  if (pressed('escape')) log.push('esc');\n"
        "  return <text id='r'>{log.join(',')}</text>;\n"
        "}\n"
        "mount(<App />);\n");
    frame(NULL);
    const layz_key keys[][1] = {
        { { .key = KUI_KEY_Z, .mods = KUI_MOD_SUPER, .action = layz_key_press } },
        { { .key = KUI_KEY_Z, .mods = KUI_MOD_CONTROL, .action = layz_key_press } },
        { { .key = KUI_KEY_Z, .mods = KUI_MOD_SUPER | KUI_MOD_SHIFT, .action = layz_key_press } },
        { { .key = KUI_KEY_ESCAPE, .action = layz_key_press } },
    };
    for (int i = 0; i < 4; i++)
    {
        const layz_input in = { .mouse = { -10.0f, -10.0f }, .keys = keys[i], .keys_n = 1 };
        frame(&in);
    }
    frame(NULL);
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("undo,undo,redo,esc", text_of("r"));
}

// JSON hosts (an engine's objects): read by useHost and by a layout's
// bindings, lists and objects too; sets at the frame's end, taken as JSON;
// the program's merge over a value pushed again; events emitted, and a
// layout's unhandled ones through onEvent; kept across a reload
static void test_json_hosts(void)
{
    char dir[] = "/tmp/kuijs-json-XXXXXX";
    TEST_ASSERT_NOT_NULL(mkdtemp(dir));
    char file[256], app[2048];
    snprintf(file, sizeof(file), "%s/card.kui.jsx", dir);
    write_text(file,
        "import { layout, props, events, hosts } from \"kui/layout\";\n"
        "\n"
        "export const Card = layout({\n"
        "  props: props({ title: \"string\" }, { title: \"T\" }),\n"
        "  events: events({ heal: [\"number\"] }),\n"
        "  hosts: hosts([\"player\"]),\n"
        "  render: ({ title }) => (\n"
        "    <box>\n"
        "      <text id=\"name\">{player.name}</text>\n"
        "      <button id=\"heal\" style={{ width: 40, height: 20 }} onClick={heal(5)}>Heal</button>\n"
        "      <button id=\"rename\" style={{ width: 40, height: 20 }} onClick={set(player.name, \"Ash\")}>R</button>\n"
        "    </box>\n"
        "  ),\n"
        "});\n");
    snprintf(app, sizeof(app),
        "import { mount, useHost, emit } from 'kui';\n"
        "import { Card } from '%s';\n"
        "function App() {\n"
        "  const p = useHost('player');\n"
        "  return (\n"
        "    <box>\n"
        "      <text id='items'>{p.items.join(',')}|{p.stats.hp}|{Object.keys(p).join(',')}</text>\n"
        "      <button id='bump' style={{ width: 40, height: 20 }} onClick={() => { p.set({ level: p.level + 1 }); emit('bumped', p.level, 'x'); }}>B</button>\n"
        "      <Card title='t' onEvent={(name, args) => emit('card:' + name, ...args)} />\n"
        "    </box>\n"
        "  );\n"
        "}\n"
        "mount(<App />);\n", file);
    static const char player[] = "{\"name\": \"Wren\", \"level\": 3, \"items\": [\"Sword\", \"Bow\"], \"stats\": {\"hp\": 7}}";
    // (pushed before the app's loaded)
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_host_json(js, "player", player, sizeof(player) - 1u));
    load(app);
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("Sword,Bow|7|name,level,items,stats", text_of("items"));
    TEST_ASSERT_EQUAL_STRING("Wren", text_of("name"));
    TEST_ASSERT_NULL(kuijs_host_sets(js, "player"));
    TEST_ASSERT_NULL(kuijs_take_events(js));

    click("bump");
    char * sets = kuijs_host_sets(js, "player");
    TEST_ASSERT_EQUAL_STRING("{\"level\":4}", sets);
    free(sets);
    // (taken: gone)
    TEST_ASSERT_NULL(kuijs_host_sets(js, "player"));
    char * events = kuijs_take_events(js);
    TEST_ASSERT_EQUAL_STRING("[[\"bumped\",[3,\"x\"]]]", events);
    free(events);

    // a layout's set and its event (none handled: onEvent's)
    click("rename");
    sets = kuijs_host_sets(js, "player");
    TEST_ASSERT_EQUAL_STRING("{\"name\":\"Ash\"}", sets);
    free(sets);
    TEST_ASSERT_EQUAL_STRING("Ash", text_of("name"));
    click("heal");
    events = kuijs_take_events(js);
    TEST_ASSERT_EQUAL_STRING("[[\"card:heal\",[5]]]", events);
    free(events);

    // pushed again from before the program took the set in: merged over
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_host_json(js, "player", player, sizeof(player) - 1u));
    static const char unseen[] = "{\"name\": \"Ash\"}";
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_host_merge(js, "player", unseen, sizeof(unseen) - 1u));
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("Ash", text_of("name"));
    TEST_ASSERT_EQUAL_UINT32(kuijs_error, kuijs_host_json(js, "player", "{oops", 5u));

    // reloaded: the last pushed
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_reload(js));
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("Wren", text_of("name"));
    TEST_ASSERT_EQUAL_STRING("Sword,Bow|7|name,level,items,stats", text_of("items"));
    unlink(file);
    rmdir(dir);
}

// a layout's input: its value a host's (controlled), an edit its onChange
// raised with the value, Enter its onSubmit; a select's too
static void test_layout_input(void)
{
    char dir[] = "/tmp/kuijs-input-XXXXXX";
    TEST_ASSERT_NOT_NULL(mkdtemp(dir));
    char file[256], app[2048];
    snprintf(file, sizeof(file), "%s/form.kui.jsx", dir);
    write_text(file,
        "import { layout, events, hosts } from \"kui/layout\";\n"
        "\n"
        "export const Form = layout({\n"
        "  events: events({ rename: [\"string\"], sent: [\"string\"] }),\n"
        "  hosts: hosts([\"player\"]),\n"
        "  render: () => (\n"
        "    <box>\n"
        "      <input id=\"name\" value={player.name} onChange=\"rename\" onSubmit=\"sent\" style={{ width: 80, height: 20 }} />\n"
        "    </box>\n"
        "  ),\n"
        "});\n");
    snprintf(app, sizeof(app),
        "import { mount, emit } from 'kui';\n"
        "import { Form } from '%s';\n"
        "mount(<Form onEvent={(name, args) => emit(name, ...args)} />);\n", file);
    static const char player[] = "{\"name\": \"Wren\"}";
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_host_json(js, "player", player, sizeof(player) - 1u));
    load(app);
    frame(NULL);
    const kui_el el = kui_find(ui, "name");
    TEST_ASSERT_EQUAL_STRING("Wren", kui_get_value(ui, el));
    TEST_ASSERT_NULL(kuijs_take_events(js));
    click("name");
    TEST_ASSERT_TRUE(kui_focused(ui, el));
    layz_key keys[] = { { .key = KUI_KEY_END, .action = layz_key_press }, { .codepoint = 'a', .action = layz_key_press } };
    const layz_input in = { .mouse = { -10.0f, -10.0f }, .keys = keys, .keys_n = 2 };
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(kuijs_ok, kuijs_frame(js), kuijs_last_error(js));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, &in, 1.0f / 60.0f, 400.0f, 300.0f));
    frame(NULL);
    char * events = kuijs_take_events(js);
    TEST_ASSERT_EQUAL_STRING("[[\"rename\",[\"Wrena\"]]]", events);
    free(events);
    // (the host's value given: kept)
    static const char renamed[] = "{\"name\": \"Wrena\"}";
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_host_json(js, "player", renamed, sizeof(renamed) - 1u));
    frame(NULL);
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("Wrena", kui_get_value(ui, el));
    layz_key enter[] = { { .key = KUI_KEY_ENTER, .action = layz_key_press } };
    const layz_input in2 = { .mouse = { -10.0f, -10.0f }, .keys = enter, .keys_n = 1 };
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_frame(js));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, &in2, 1.0f / 60.0f, 400.0f, 300.0f));
    frame(NULL);
    events = kuijs_take_events(js);
    TEST_ASSERT_EQUAL_STRING("[[\"sent\",[\"Wrena\"]]]", events);
    free(events);
    unlink(file);
    rmdir(dir);
}

// a layout's press: where in its element (0 to 1 across and down)
static void test_layout_press_at(void)
{
    char dir[] = "/tmp/kuijs-press-XXXXXX";
    TEST_ASSERT_NOT_NULL(mkdtemp(dir));
    char file[256], app[2048];
    snprintf(file, sizeof(file), "%s/track.kui.jsx", dir);
    write_text(file,
        "import { layout, events } from \"kui/layout\";\n"
        "\n"
        "export const Track = layout({\n"
        "  events: events({ press: [\"number\", \"number\"] }),\n"
        "  render: () => (\n"
        "    <box>\n"
        "      <box id=\"track\" onMouseDown=\"press\" style={{ width: 100, height: 20 }} />\n"
        "    </box>\n"
        "  ),\n"
        "});\n");
    snprintf(app, sizeof(app),
        "import { mount, emit } from 'kui';\n"
        "import { Track } from '%s';\n"
        "mount(<Track onEvent={(name, args) => emit(name, ...args)} />);\n", file);
    load(app);
    frame(NULL);
    click("track");
    char * const events = kuijs_take_events(js);
    TEST_ASSERT_EQUAL_STRING("[[\"press\",[0.5,0.5]]]", events);
    free(events);
    unlink(file);
    rmdir(dir);
}

// a drag with nothing picked: the nearest box at or above where it began
// (a panel's, begun on its text or a use in it), or what's placed by
// anchors itself (a button), never the component's root
static void test_layout_drag_nearest_box(void)
{
    char dir[] = "/tmp/kuilayout-box-XXXXXX";
    TEST_ASSERT_NOT_NULL(mkdtemp(dir));
    char file[256], app[4096];
    snprintf(file, sizeof(file), "%s/hud.kui.jsx", dir);
    write_text(file,
        "import { layout } from \"kui/layout\";\n"
        "\n"
        "export const Chip = layout({\n"
        "  render: () => (\n"
        "    <box style={{ width: 20, height: 20 }} onClick=\"press\">\n"
        "      <text>x</text>\n"
        "    </box>\n"
        "  ),\n"
        "});\n"
        "\n"
        "export const Hud = layout({\n"
        "  css: `.hud { display: anchor; width: 400px; height: 300px; } .p { offset-min: 10px 10px; width: 100px; height: 80px; gap: 4px; }"
        " .b { offset-min: 300px 200px; width: 60px; height: 30px; }`,\n"
        "  render: () => (\n"
        "    <box class=\"hud\">\n"
        "      <box class=\"p\" id=\"p\">\n"
        "        <text style={{ width: 40, height: 20 }}>Hi</text>\n"
        "        <Chip each={[1, 2]} />\n"
        "      </box>\n"
        "      <button class=\"b\">Go</button>\n"
        "    </box>\n"
        "  ),\n"
        "});\n");
    snprintf(app, sizeof(app),
        "import { mount } from 'kui';\n"
        "import * as N from 'kui:native';\n"
        "const doc = N.editOpen('%s');\n"
        "globalThis.log = [];\n"
        "function App() {\n"
        "  N.preview(0, doc, 'Hud', 0);\n"
        "  const drag = N.previewDrag(0);\n"
        "  const kids = N.editTree(doc, 'Hud').children;\n"
        "  const name = (id) => id === kids[0].id ? 'p' : id === kids[1].id ? 'b' : String(id);\n"
        "  if (drag && drag.phase === 'start') log.push(drag.handle + ':' + name(drag.node));\n"
        "  return <box><canvas id='pv' paint='kuilayout-preview' data='0' draggable style={{ width: 400, height: 300 }} /><text id='r'>{log.join(',')}</text></box>;\n"
        "}\n"
        "mount(<App />);\n", file);
    load(app);
    frame(NULL);
    kuijs__preview * const p = &js->previews[0];
    p->el = kui_find(ui, "pv");
    p->w = 400.0f, p->h = 300.0f;
    frame(NULL);
    frame(NULL);
    float bx, by, bw, bh;
    kui_paint_box(ui, p->el, &bx, &by, &bw, &bh);
    // (on the text, on the chip (a use), on the button)
    const float at[][2] = { { 20.0f, 20.0f }, { 60.0f, 20.0f }, { 320.0f, 210.0f } };
    for (int k = 0; k < 3; k++)
    {
        layz_input in = { .mouse = { bx + at[k][0], by + at[k][1] } };
        frame(&in);
        in.buttons = layz_button_left;
        frame(&in);
        for (int i = 1; i <= 4; i++)
        {
            in.mouse.x += 5.0f;
            frame(&in);
        }
        in.buttons = 0;
        for (int i = 0; i < 3; i++) frame(&in);
    }
    TEST_ASSERT_EQUAL_STRING("anchor:p,anchor:p,anchor:b", text_of("r"));
    unlink(file);
    rmdir(dir);
}

// a component's use in a preview: its root's element its use's (picked and
// boxed as one, its insides its use's)
static void test_layout_preview_use(void)
{
    char dir[] = "/tmp/kuilayout-use-XXXXXX";
    TEST_ASSERT_NOT_NULL(mkdtemp(dir));
    char file[256], app[4096];
    snprintf(file, sizeof(file), "%s/use.kui.jsx", dir);
    write_text(file,
        "import { layout } from \"kui/layout\";\n"
        "\n"
        "export const Inner = layout({\n"
        "  render: () => (\n"
        "    <box style={{ width: 60, height: 30, padding: 5 }}>\n"
        "      <box id=\"deep\" style={{ width: 10, height: 10 }} />\n"
        "    </box>\n"
        "  ),\n"
        "});\n"
        "\n"
        "export const Outer = layout({\n"
        "  render: () => (\n"
        "    <box style={{ padding: 20 }}>\n"
        "      <Inner />\n"
        "    </box>\n"
        "  ),\n"
        "});\n");
    snprintf(app, sizeof(app),
        "import { mount } from 'kui';\n"
        "import * as N from 'kui:native';\n"
        "const doc = N.editOpen('%s');\n"
        "function App() {\n"
        "  N.preview(0, doc, 'Outer', 0);\n"
        "  const use = N.editTree(doc, 'Outer').children[0].id;\n"
        "  globalThis.box = () => JSON.stringify(N.previewBox(0, use));\n"
        "  return <canvas id='pv' paint='kuilayout-preview' data='0' style={{ width: 400, height: 300 }} />;\n"
        "}\n"
        "mount(<App />);\n", file);
    load(app);
    frame(NULL);
    frame(NULL);
    JSValue box = JS_Eval(js->ctx, "box()", 5, "<test>", JS_EVAL_TYPE_GLOBAL);
    const char * const text = JS_ToCString(js->ctx, box);
    TEST_ASSERT_EQUAL_STRING("{\"x\":20,\"y\":20,\"width\":60,\"height\":30}", text);
    JS_FreeCString(js->ctx, text);
    JS_FreeValue(js->ctx, box);
    // (an element inside it: its use's node)
    kuijs__preview * const p = &js->previews[0];
    const kui_el deep = kui_find(p->ui, "deep");
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, deep);
    TEST_ASSERT_EQUAL_UINT32(kuijs__preview_node(p, kui_parent(p->ui, deep)), kuijs__preview_node(p, deep));
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, kuijs__preview_node(p, deep));
    unlink(file);
    rmdir(dir);
}

// direct manipulation in a preview (the layout editor's): a drag from a
// node moving it where it's dropped (after the last of its siblings); a
// drag on the selection's resize handle (its width and height); driven by
// kui's input over the preview's element
static void test_layout_dragging(void)
{
    char dir[] = "/tmp/kuilayout-drag-XXXXXX";
    TEST_ASSERT_NOT_NULL(mkdtemp(dir));
    char file[256], app[4096];
    snprintf(file, sizeof(file), "%s/row.kui.jsx", dir);
    write_text(file,
        "import { layout } from \"kui/layout\";\n"
        "\n"
        "export const Row = layout({\n"
        "  css: `#b:hover { min-width: 90px; }`,\n"
        "  render: () => (\n"
        "    <box style={{ gap: 10, padding: 10 }}>\n"
        "      <box id=\"a\" style={{ width: 50, height: 20 }} />\n"
        "      <box id=\"b\" style={{ width: 50, height: 20 }} />\n"
        "      <box id=\"c\" style={{ width: 50, height: 20 }} />\n"
        "    </box>\n"
        "  ),\n"
        "});\n");
    snprintf(app, sizeof(app),
        "import { mount, useState, useRef } from 'kui';\n"
        "import * as N from 'kui:native';\n"
        "const doc = N.editOpen('%s');\n"
        "globalThis.log = [];\n"
        "function App() {\n"
        "  const [picked, setPicked] = useState(0);\n"
        "  const d = useRef(null);\n"
        "  N.preview(0, doc, 'Row', picked, undefined, undefined, globalThis.forced || '');\n"
        "  globalThis.model = (id) => JSON.stringify(N.previewBoxModel(0, id));\n"
        "  const drag = N.previewDrag(0);\n"
        "  if (drag) {\n"
        "    if (drag.phase === 'start') {\n"
        "      const node = drag.handle ? picked : drag.node;\n"
        "      d.current = { node, handle: drag.handle, box: N.previewBox(0, node) };\n"
        "      log.push('start:' + drag.handle);\n"
        "    } else if (drag.phase === 'end' && d.current) {\n"
        "      const c = d.current;\n"
        "      if (c.handle === 'size') N.editSetAttr(doc, c.node, 'style', '{ width: ' + Math.round(c.box.width + drag.x - drag.fromX) + ', height: ' + Math.round(c.box.height + drag.y - drag.fromY) + ' }');\n"
        "      else if (c.handle === '') { const drop = N.previewDrop(0, drag.x, drag.y, c.node, false); N.editMove(doc, c.node, drop.parent, drop.index); }\n"
        "      d.current = null;\n"
        "      log.push('end');\n"
        "    }\n"
        "  }\n"
        "  const ids = N.editTree(doc, 'Row').children.map((n) => n.attrs[0][1]).join('');\n"
        "  globalThis.select = (id) => setPicked(id);\n"
        "  globalThis.tree = () => N.editTree(doc, 'Row');\n"
        "  return <box><canvas id='pv' paint='kuilayout-preview' data='0' draggable style={{ width: 400, height: 300 }} /><text id='r'>{ids + '|' + log.join(',')}</text></box>;\n"
        "}\n"
        "mount(<App />);\n", file);
    load(app);
    frame(NULL);
    // (its element, as its painter would have it: painted at its size)
    kuijs__preview * const p = &js->previews[0];
    p->el = kui_find(ui, "pv");
    p->w = 400.0f, p->h = 300.0f;
    frame(NULL);
    frame(NULL);
    float bx, by, bw, bh;
    kui_paint_box(ui, p->el, &bx, &by, &bw, &bh);
    // a drag from a (its middle: 10 + 25) to past c (230 + 10): a last
    layz_input in = { .mouse = { bx + 35.0f, by + 20.0f } };
    frame(&in);
    in.buttons = layz_button_left;
    frame(&in);
    for (int i = 1; i <= 8; i++)
    {
        in.mouse.x = bx + 35.0f + 25.0f * (float)i;
        frame(&in);
        // (a pause, held: still the one drag)
        if (i == 4) for (int k = 0; k < 4; k++) frame(&in);
    }
    // (released: the drag's end seen a frame after the update that has it)
    in.buttons = 0;
    for (int i = 0; i < 3; i++) frame(&in);
    TEST_ASSERT_EQUAL_STRING("\"b\"\"c\"\"a\"|start:,end", text_of("r"));
    // the first (b now) picked; a drag from its handle (its bottom right:
    // 60, 30) 30 right and 10 down: 80 by 30
    JSValue tree = JS_Eval(js->ctx, "tree().children[0].id", 21, "<test>", JS_EVAL_TYPE_GLOBAL);
    int32_t b_id = 0;
    JS_ToInt32(js->ctx, &b_id, tree);
    JS_FreeValue(js->ctx, tree);
    char call[64];
    snprintf(call, sizeof(call), "select(%d)", b_id);
    JS_FreeValue(js->ctx, JS_Eval(js->ctx, call, strlen(call), "<test>", JS_EVAL_TYPE_GLOBAL));
    frame(NULL);
    frame(NULL);
    in = (layz_input){ .mouse = { bx + 60.0f, by + 30.0f } };
    frame(&in);
    in.buttons = layz_button_left;
    frame(&in);
    for (int i = 1; i <= 5; i++)
    {
        in.mouse.x = bx + 60.0f + 6.0f * (float)i, in.mouse.y = by + 30.0f + 2.0f * (float)i;
        frame(&in);
    }
    in.buttons = 0;
    for (int i = 0; i < 3; i++) frame(&in);
    TEST_ASSERT_NOT_NULL(strstr(text_of("r"), "start:size,end"));
    JSValue style = JS_Eval(js->ctx, "tree().children[0].attrs[1][1]", 30, "<test>", JS_EVAL_TYPE_GLOBAL);
    const char * const s = JS_ToCString(js->ctx, style);
    TEST_ASSERT_EQUAL_STRING("{ width: 80, height: 30 }", s);
    JS_FreeCString(js->ctx, s);
    JS_FreeValue(js->ctx, style);
    // its root picked: its box model (padding 10, gap 10, a row); a drag
    // on its left padding, and one between its first two children: what
    // they began on
    JSValue root = JS_Eval(js->ctx, "tree().id", 9, "<test>", JS_EVAL_TYPE_GLOBAL);
    int32_t root_id = 0;
    JS_ToInt32(js->ctx, &root_id, root);
    JS_FreeValue(js->ctx, root);
    snprintf(call, sizeof(call), "select(%d)", root_id);
    JS_FreeValue(js->ctx, JS_Eval(js->ctx, call, strlen(call), "<test>", JS_EVAL_TYPE_GLOBAL));
    frame(NULL);
    frame(NULL);
    snprintf(call, sizeof(call), "model(%d)", root_id);
    JSValue model = JS_Eval(js->ctx, call, strlen(call), "<test>", JS_EVAL_TYPE_GLOBAL);
    const char * const m = JS_ToCString(js->ctx, model);
    TEST_ASSERT_EQUAL_STRING("{\"padding\":[10,10,10,10],\"gaps\":[10,10],\"row\":true,\"grid\":false,\"columns\":[],\"rows\":[]}", m);
    JS_FreeCString(js->ctx, m);
    JS_FreeValue(js->ctx, model);
    const float starts[2][2] = { { 5.0f, 20.0f }, { 95.0f, 15.0f } };
    for (int d = 0; d < 2; d++)
    {
        in = (layz_input){ .mouse = { bx + starts[d][0], by + starts[d][1] } };
        frame(&in);
        in.buttons = layz_button_left;
        frame(&in);
        for (int i = 1; i <= 5; i++)
        {
            in.mouse.x += 3.0f;
            frame(&in);
        }
        in.buttons = 0;
        for (int i = 0; i < 3; i++) frame(&in);
    }
    TEST_ASSERT_NOT_NULL(strstr(text_of("r"), "start:padding-left,end,start:gap,end"));
    // a state forced on the selection: its :hover style (b, 80 wide, 90
    // hovered) in the preview's kui
    snprintf(call, sizeof(call), "select(%d)", b_id);
    JS_FreeValue(js->ctx, JS_Eval(js->ctx, call, strlen(call), "<test>", JS_EVAL_TYPE_GLOBAL));
    JS_FreeValue(js->ctx, JS_Eval(js->ctx, "globalThis.forced = 'hover'", 27, "<test>", JS_EVAL_TYPE_GLOBAL));
    for (int i = 0; i < 3; i++) frame(NULL);
    const layz_bounds hb = kui_bounds(js->previews[0].ui, kui_find(js->previews[0].ui, "b"));
    TEST_ASSERT_EQUAL_FLOAT(90.0f, hb.max.x - hb.min.x);
    JS_FreeValue(js->ctx, JS_Eval(js->ctx, "globalThis.forced = ''", 22, "<test>", JS_EVAL_TYPE_GLOBAL));
    for (int i = 0; i < 3; i++) frame(NULL);
    const layz_bounds nb = kui_bounds(js->previews[0].ui, kui_find(js->previews[0].ui, "b"));
    TEST_ASSERT_EQUAL_FLOAT(80.0f, nb.max.x - nb.min.x);
    unlink(file);
    rmdir(dir);
}

// a drag on a child of an anchor parent: moved by its offsets (its rect's,
// N.previewAnchor), not in the tree; applied as it's dragged (seen in its
// preview before it's let go), the drag one undo; begun on a child of it
// (p picked): p that's moved, not the child
static void test_layout_anchor_drag(void)
{
    char dir[] = "/tmp/kuilayout-anchor-XXXXXX";
    TEST_ASSERT_NOT_NULL(mkdtemp(dir));
    char file[256], app[4096];
    snprintf(file, sizeof(file), "%s/hud.kui.jsx", dir);
    write_text(file,
        "import { layout } from \"kui/layout\";\n"
        "\n"
        "export const Hud = layout({\n"
        "  css: `.hud { display: anchor; width: 400px; height: 300px; } .p { offset-min: 10px 10px; width: 50px; height: 40px; }`,\n"
        "  render: () => (\n"
        "    <box class=\"hud\">\n"
        "      <box class=\"p\" id=\"p\">\n"
        "        <box id=\"inner\" style={{ width: 30, height: 30 }} />\n"
        "      </box>\n"
        "    </box>\n"
        "  ),\n"
        "});\n");
    snprintf(app, sizeof(app),
        "import { mount, useRef } from 'kui';\n"
        "import * as N from 'kui:native';\n"
        "const doc = N.editOpen('%s');\n"
        "globalThis.log = [];\n"
        "function App() {\n"
        "  const d = useRef(null);\n"
        "  N.preview(0, doc, 'Hud', N.editTree(doc, 'Hud').children[0].id);\n"
        "  const drag = N.previewDrag(0);\n"
        "  if (drag && drag.phase === 'start') { d.current = { node: drag.node, anchor: N.previewAnchor(0, drag.node) }; log.push(drag.handle + ':' + JSON.stringify(d.current.anchor.offsetMin)); }\n"
        "  if (drag && drag.phase !== 'start' && d.current) {\n"
        "    const dx = drag.x - drag.fromX, dy = drag.y - drag.fromY, o = d.current.anchor.offsetMin;\n"
        "    if (!d.current.group) { N.editHistory(doc, 'begin'); d.current.group = true; }\n"
        "    N.editSetAttr(doc, d.current.node, 'style', '{ offsetMin: \"' + Math.round(o[0] + dx) + 'px ' + Math.round(o[1] + dy) + 'px\" }');\n"
        "    if (drag.phase === 'end') { N.editHistory(doc, 'end'); log.push('end'); }\n"
        "  }\n"
        "  globalThis.undoAll = () => { let n = 0; while (N.editHistory(doc, 'canUndo')) { N.editHistory(doc, 'undo'); n++; } return n; };\n"
        "  return <box><canvas id='pv' paint='kuilayout-preview' data='0' draggable style={{ width: 400, height: 300 }} /><text id='r'>{log.join(',')}</text></box>;\n"
        "}\n"
        "mount(<App />);\n", file);
    load(app);
    frame(NULL);
    kuijs__preview * const p = &js->previews[0];
    p->el = kui_find(ui, "pv");
    p->w = 400.0f, p->h = 300.0f;
    frame(NULL);
    frame(NULL);
    float bx, by, bw, bh;
    kui_paint_box(ui, p->el, &bx, &by, &bw, &bh);
    layz_input in = { .mouse = { bx + 30.0f, by + 30.0f } };
    frame(&in);
    in.buttons = layz_button_left;
    frame(&in);
    for (int i = 1; i <= 5; i++)
    {
        in.mouse.x += 4.0f, in.mouse.y += 1.0f;
        frame(&in);
    }
    // (held: its preview's p moved already)
    frame(&in);
    TEST_ASSERT_TRUE(kui_bounds(p->ui, kui_find(p->ui, "p")).min.x > 20.0f);
    in.buttons = 0;
    for (int i = 0; i < 3; i++) frame(&in);
    TEST_ASSERT_EQUAL_STRING("anchor:[10,10],end", text_of("r"));
    for (int i = 0; i < 2; i++) frame(NULL);
    // (its preview's p at its new offsets)
    const layz_bounds b = kui_bounds(p->ui, kui_find(p->ui, "p"));
    TEST_ASSERT_EQUAL_FLOAT(30.0f, b.min.x);
    TEST_ASSERT_EQUAL_FLOAT(15.0f, b.min.y);
    // (the drag one step: undone, back where it began)
    JSValue undos = JS_Eval(js->ctx, "undoAll()", 9, "<test>", JS_EVAL_TYPE_GLOBAL);
    int32_t n = -1;
    JS_ToInt32(js->ctx, &n, undos);
    JS_FreeValue(js->ctx, undos);
    TEST_ASSERT_EQUAL_INT(1, n);
    // (rendered again: the pointer moved, as an Undo's click would)
    in.mouse.x += 1.0f;
    for (int i = 0; i < 2; i++) frame(&in);
    TEST_ASSERT_EQUAL_FLOAT(10.0f, kui_bounds(p->ui, kui_find(p->ui, "p")).min.x);
    unlink(file);
    rmdir(dir);
}

static void test_textarea(void)
{
    load(
        "import { useState, mount } from 'kui';\n"
        "function Notes() {\n"
        "  const [text, setText] = useState('one');\n"
        "  const [sent, setSent] = useState('');\n"
        "  return (\n"
        "    <box>\n"
        "      <textarea id='notes' value={text} autoFocus onChange={(e) => setText(e.value)} onSubmit={(e) => setSent(e.value)} />\n"
        "      <text id='echo'>{text.split('\\n').length} lines|{sent}</text>\n"
        "    </box>\n"
        "  );\n"
        "}\n"
        "mount(<Notes />);\n");
    frame(NULL);
    frame(NULL);
    const kui_el el = kui_find(ui, "notes");
    TEST_ASSERT_TRUE(kui_focused(ui, el));
    // Enter a newline; Super+Enter submitting
    layz_key keys[] = { { .key = KUI_KEY_END, .action = layz_key_press }, { .key = KUI_KEY_ENTER, .action = layz_key_press },
        { .codepoint = 't', .action = layz_key_press }, { .key = KUI_KEY_ENTER, .mods = KUI_MOD_SUPER, .action = layz_key_press } };
    const layz_input in = { .mouse = { -10.0f, -10.0f }, .keys = keys, .keys_n = 4 };
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(kuijs_ok, kuijs_frame(js), kuijs_last_error(js));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, &in, 1.0f / 60.0f, 400.0f, 300.0f));
    TEST_ASSERT_EQUAL_STRING("one\nt", kui_get_value(ui, el));
    frame(NULL);
    frame(NULL);
    TEST_ASSERT_EQUAL_STRING("2 lines|one\nt", text_of("echo"));
}

// rich text: a text's bare text and its spans, each a span of kui's
static void test_rich_text(void)
{
    load(
        "import { useState, mount } from 'kui';\n"
        "function Note() {\n"
        "  const [n, setN] = useState(1);\n"
        "  return <text id='note'>Saw <b>{n}</b> of <span class='red'>them <i>today</i></span>!</text>;\n"
        "}\n"
        "mount(<Note />);\n");
    frame(NULL);
    const kui_el el = kui_find(ui, "note");
    const char * const tags[] = { "span", "b", "span", "span", "span" };
    const char * const texts[] = { "Saw ", "1", " of ", NULL, "!" };
    kui_el c = kui_first_child(ui, el);
    for (int i = 0; i < 5; i++, c = kui_next_sibling(ui, c))
    {
        TEST_ASSERT_NOT_EQUAL_UINT32(0u, c);
        TEST_ASSERT_EQUAL_UINT32(kui__atom(ui, tags[i]), kui__get(ui, c)->tag);
        if (texts[i] != NULL) TEST_ASSERT_EQUAL_STRING(texts[i], kui__get(ui, c)->text);
    }
    TEST_ASSERT_EQUAL_UINT32(0u, c);
    // (the red span: "them ", then the i)
    const kui_el red = kui_next_sibling(ui, kui_next_sibling(ui, kui_next_sibling(ui, kui_first_child(ui, el))));
    TEST_ASSERT_TRUE(kui_has_class(ui, red, "red"));
    const kui_el them = kui_first_child(ui, red);
    TEST_ASSERT_EQUAL_STRING("them ", kui__get(ui, them)->text);
    TEST_ASSERT_EQUAL_STRING("today", kui__get(ui, kui_next_sibling(ui, them))->text);
}

// runaway recursion a JS error (on the web too, with its small C stack)
static void test_stack_overflow(void)
{
    TEST_ASSERT_EQUAL_UINT32(kuijs_error, kuijs_load_source(js, "deep.js", "function f(n) { return f(n + 1) + 1; } f(0);\n"));
    TEST_ASSERT_NOT_NULL(strstr(kuijs_last_error(js), "stack"));
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_load_source(js, "after.js", "console.log('still here');\n"));
}

/* ---- ffi ---- */

#ifndef KUIJS_NO_FFI
static int add(const int a, const int b) { return a + b; }
static double scale(const double v, const float k) { return v * (double)k; }
static const char * greet(const char * const name)
{
    static char out[64];
    snprintf(out, sizeof(out), "hi %s", name);
    return out;
}
static int apply(int (*f)(int), const int v) { return f(v) + 1; }
static int64_t wide(const int64_t a, const float f, const unsigned char b, const _Bool c)
{
    return a * 2 + (int64_t)f + b + (c ? 1000 : 0);
}
#   ifndef KUIJS_FFI_ADAPTERS_ONLY
static int sum(const int n, ...)
{
    va_list a;
    va_start(a, n);
    int s = 0;
    for (int i = 0; i < n; i++) s += va_arg(a, int);
    va_end(a);
    return s;
}
static double dsum(const int n, ...)
{
    va_list a;
    va_start(a, n);
    double s = 0;
    for (int i = 0; i < n; i++) s += va_arg(a, double);
    va_end(a);
    return s;
}
static double apply_wide(double (*f)(double, int64_t), const double v) { return f(v, (int64_t)1 << 40); }
#   endif
static int counter;
static void bump(void) { counter++; }
static int count(void) { return counter; }
static void each(void (*f)(int), const int n)
{
    for (int i = 0; i < n; i++) f(i);
}

// (found by name: exported from the test program)
int kuijs_test_triple(int v);
int kuijs_test_triple(int v) { return v * 3; }

#   ifndef KUIJS_FFI_ADAPTERS_ONLY
// libffi's calls (natively), or JS's (on the web)
static void test_ffi(void)
{
    kuijs_register(js, "add", (void *)add);
    kuijs_register(js, "scale", (void *)scale);
    kuijs_register(js, "greet", (void *)greet);
    kuijs_register(js, "apply", (void *)apply);
    kuijs_register(js, "sum", (void *)sum);
    kuijs_register(js, "dsum", (void *)dsum);
    kuijs_register(js, "wide", (void *)wide);
    kuijs_register(js, "apply_wide", (void *)apply_wide);
    kuijs_register(js, "snprintf", (void *)snprintf);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(kuijs_ok, kuijs_load_source(js, "ffi.js",
        "import { CFunction, CCallback, malloc, free, read, write, readString, newString, sizeof } from 'ffi';\n"
        "const check = (a, b) => { if (a !== b) throw new Error(a + ' !== ' + b); };\n"
        "check(new CFunction('add', 2, 'int', 'int', 'int').invoke(2, 40), 42);\n"
        "check(new CFunction('scale', 2, 'double', 'double', 'float').invoke(1.5, 2), 3);\n"
        "check(new CFunction('greet', 1, 'string', 'string').invoke('kui'), 'hi kui');\n"
#ifndef __EMSCRIPTEN__
        "check(new CFunction('kuijs_test_triple', 1, 'int', 'int').invoke(5), 15);\n"
#endif
        "check(new CFunction('sum', 1, 'int', 'int', 'int', 'int', 'int').invoke(3, 1, 2, 3), 6);\n"
        "check(new CFunction('dsum', 1, 'double', 'int', 'double', 'double').invoke(2, 0.25, 0.5), 0.75);\n"
        "check(new CFunction('wide', 4, 'int64', 'int64', 'float', 'uint8', 'bool').invoke(2 ** 40, 2.5, 255, true), 2 ** 41 + 2 + 255 + 1000);\n"
        "const cb = new CCallback((v) => v * 10, 1, 'int', 'int');\n"
        "check(new CFunction('apply', 2, 'int', 'pointer', 'int').invoke(cb.pointer, 4), 41);\n"
        "cb.free();\n"
        "const wcb = new CCallback((d, i) => d + i, 2, 'double', 'double', 'int64');\n"
        "check(new CFunction('apply_wide', 2, 'double', 'pointer', 'double').invoke(wcb.pointer, 0.5), 2 ** 40 + 0.5);\n"
        "wcb.free();\n"
        "const buf = malloc(64);\n"
        "const printf = new CFunction('snprintf', 3, 'int', 'pointer', 'size_t', 'string', 'int', 'double', 'string', 'int64', 'float');\n"
        "printf.invoke(buf, 64, '%d %.2f %s %lld %.1f', -7, 1.5, 'x', 2 ** 40, 0.5);\n"
        "check(readString(buf), '-7 1.50 x 1099511627776 0.5');\n"
        "free(buf);\n"
        "const p = malloc(sizeof('double') * 2);\n"
        "write('double', p, 1.25); write('int32', p + 8, -7);\n"
        "check(read('double', p), 1.25); check(read('int32', p + 8), -7);\n"
        "free(p);\n"
        "const s = newString('owned'); check(readString(s), 'owned'); free(s);\n"
        "let threw = false; try { new CFunction('nope', 0, 'void'); } catch (e) { threw = true; } check(threw, true);\n"),
        kuijs_last_error(js));
}
#   endif

typedef int (*int_fn)(int);
typedef void (*void_fn)(int);
KUIJS_ADAPTER(add_adapter, int, int, int);
KUIJS_ADAPTER(scale_adapter, double, double, float);
KUIJS_ADAPTER(greet_adapter, const char *, const char *);
KUIJS_ADAPTER(wide_adapter, int64_t, int64_t, float, unsigned char, _Bool);
KUIJS_ADAPTER(apply_adapter, int, int_fn, int);
KUIJS_ADAPTER_VOID(each_adapter, void_fn, int);
KUIJS_ADAPTER_VOID0(bump_adapter);
KUIJS_ADAPTER0(count_adapter, int);
// (typedefs aren't known by name: these given the ffi module's)
static const kuijs_adapter apply_typed = { "int(pointer, int)", apply_adapter_call };
static const kuijs_adapter each_typed = { "void(pointer, int)", each_adapter_call };
KUIJS_CALLBACKS(int_callbacks, int, int);
KUIJS_CALLBACKS_VOID(void_callbacks, int);

static int taken(void)
{
    int n = 0;
    for (int i = 0; i < KUIJS_CALLBACKS_N; i++) n += int_callbacks.slots[i] != NULL;
    return n;
}
KUIJS_ADAPTER0(taken_adapter, int);

// typed adapters and callbacks: no libffi, no JS
static void test_ffi_typed(void)
{
    counter = 0;
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_register_typed(js, "add", (void *)add, &add_adapter));
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_register_typed(js, "greet", (void *)greet, &greet_adapter));
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_register_typed(js, "wide", (void *)wide, &wide_adapter));
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_register_typed(js, "apply", (void *)apply, &apply_typed));
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_register_typed(js, "each", (void *)each, &each_typed));
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_register_typed(js, "bump", (void *)bump, &bump_adapter));
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_register_typed(js, "count", (void *)count, &count_adapter));
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_register_typed(js, "taken", (void *)taken, &taken_adapter));
    // (by signature: any function of it)
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_register_adapter(js, &scale_adapter));
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_register(js, "scale", (void *)scale));
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_register_callbacks(js, &int_callbacks));
    TEST_ASSERT_EQUAL_UINT32(kuijs_ok, kuijs_register_callbacks(js, &void_callbacks));
    // (apply_adapter's own: int_fn isn't a type kuijs knows)
    TEST_ASSERT_EQUAL_UINT32(kuijs_error, kuijs_register_adapter(js, &apply_adapter));
    TEST_ASSERT_EQUAL_UINT32(kuijs_error, kuijs_register_adapter(js, &each_adapter));
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(kuijs_ok, kuijs_load_source(js, "typed.js",
        "import { CFunction, CCallback } from 'ffi';\n"
        "const check = (a, b) => { if (a !== b) throw new Error(a + ' !== ' + b); };\n"
        "check(new CFunction('add').invoke(2, 40), 42);\n"
        "check(new CFunction('add', 2, 'int32', 'int', 'int32').invoke(1, 2), 3);\n"
        "check(new CFunction('greet').invoke('kui'), 'hi kui');\n"
        "check(new CFunction('scale', 2, 'double', 'double', 'float').invoke(1.5, 2), 3);\n"
        "check(new CFunction('wide').invoke(2 ** 40, 2.5, 255, true), 2 ** 41 + 2 + 255 + 1000);\n"
        "new CFunction('bump').invoke(); new CFunction('bump').invoke();\n"
        "check(new CFunction('count').invoke(), 2);\n"
        "let threw = false; try { new CFunction('add', 2, 'double', 'int', 'int'); } catch (e) { threw = true; } check(threw, true);\n"
        "const taken = new CFunction('taken');\n"
        "const cb = new CCallback((v) => v * 10, 1, 'int', 'int');\n"
        "check(taken.invoke(), 1);\n"
        "check(new CFunction('apply').invoke(cb.pointer, 4), 41);\n"
        "cb.free();\n"
        "check(taken.invoke(), 0);\n"
        "let seen = [];\n"
        "const vcb = new CCallback((i) => { seen.push(i); }, 1, 'void', 'int');\n"
        "new CFunction('each').invoke(vcb.pointer, 3);\n"
        "check(seen.join(), '0,1,2');\n"
        "vcb.free();\n"
        "const all = [];\n"
        "for (let i = 0; i < 8; i++) all.push(new CCallback((v) => v + i, 1, 'int', 'int'));\n"
        "check(taken.invoke(), 8);\n"
        "check(new CFunction('apply').invoke(all[7].pointer, 1), 9);\n"
        // (the ninth: libffi's or the web's, else none)
        "let ninth = null; try { ninth = new CCallback((v) => v, 1, 'int', 'int'); } catch (e) {}\n"
#ifdef KUIJS_FFI_ADAPTERS_ONLY
        "check(ninth, null);\n"
        "threw = false; try { new CFunction('add', 2, 'int', 'int', 'int', 'int'); } catch (e) { threw = true; } check(threw, true);\n"
#else
        "check(new CFunction('apply').invoke(ninth.pointer, 1), 2);\n"
        "ninth.free();\n"
#endif
        "for (const c of all) c.free();\n"
        "check(taken.invoke(), 0);\n"),
        kuijs_last_error(js));
    TEST_ASSERT_EQUAL_INT(2, counter);
}
#endif

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_jsx_transform);
    RUN_TEST(test_syntax_tree);
    RUN_TEST(test_syntax_apps);
    RUN_TEST(test_counter);
    RUN_TEST(test_files);
    RUN_TEST(test_hooks_and_lists);
    RUN_TEST(test_keeps);
    RUN_TEST(test_effect_state);
    RUN_TEST(test_focus);
    RUN_TEST(test_key_events);
    RUN_TEST(test_stop_propagation);
    RUN_TEST(test_wheel);
    RUN_TEST(test_errors);
    RUN_TEST(test_reload);
    RUN_TEST(test_input);
    RUN_TEST(test_select);
    RUN_TEST(test_host_state);
    RUN_TEST(test_json_hosts);
    RUN_TEST(test_layout_input);
    RUN_TEST(test_layout_press_at);
    RUN_TEST(test_layouts);
    RUN_TEST(test_layout_editing);
    RUN_TEST(test_pressed_shortcuts);
    RUN_TEST(test_layout_preview_use);
    RUN_TEST(test_layout_drag_nearest_box);
    RUN_TEST(test_layout_dragging);
    RUN_TEST(test_layout_anchor_drag);
    RUN_TEST(test_textarea);
    RUN_TEST(test_rich_text);
    RUN_TEST(test_canvas);
    RUN_TEST(test_data);
    RUN_TEST(test_unitless_styles);
    RUN_TEST(test_js_painters);
    RUN_TEST(test_js_dashes_and_sweeps);
    RUN_TEST(test_js_hits);
    RUN_TEST(test_js_freeform);
    RUN_TEST(test_js_gradient_backgrounds);
    RUN_TEST(test_js_hover_stands);
    RUN_TEST(test_find_app);
    RUN_TEST(test_stack_overflow);
#ifndef KUIJS_NO_FFI
#   ifndef KUIJS_FFI_ADAPTERS_ONLY
    RUN_TEST(test_ffi);
#   endif
    RUN_TEST(test_ffi_typed);
#endif
    return UNITY_END();
}
