#include <stdlib.h>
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

/* ---- ffi ---- */

static int add(const int a, const int b) { return a + b; }
static double scale(const double v, const float k) { return v * (double)k; }
static const char * greet(const char * const name)
{
    static char out[64];
    snprintf(out, sizeof(out), "hi %s", name);
    return out;
}
static int apply(int (*f)(int), const int v) { return f(v) + 1; }
static int sum(const int n, ...)
{
    va_list a;
    va_start(a, n);
    int s = 0;
    for (int i = 0; i < n; i++) s += va_arg(a, int);
    va_end(a);
    return s;
}

// (found by name: exported from the test program)
int kuijs_test_triple(int v);
int kuijs_test_triple(int v) { return v * 3; }

static void test_ffi(void)
{
    kuijs_register(js, "add", (void *)add);
    kuijs_register(js, "scale", (void *)scale);
    kuijs_register(js, "greet", (void *)greet);
    kuijs_register(js, "apply", (void *)apply);
    kuijs_register(js, "sum", (void *)sum);
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(kuijs_ok, kuijs_load_source(js, "ffi.js",
        "import { CFunction, CCallback, malloc, free, read, write, readString, newString, sizeof } from 'ffi';\n"
        "const check = (a, b) => { if (a !== b) throw new Error(a + ' !== ' + b); };\n"
        "check(new CFunction('add', 2, 'int', 'int', 'int').invoke(2, 40), 42);\n"
        "check(new CFunction('scale', 2, 'double', 'double', 'float').invoke(1.5, 2), 3);\n"
        "check(new CFunction('greet', 1, 'string', 'string').invoke('kui'), 'hi kui');\n"
        "check(new CFunction('kuijs_test_triple', 1, 'int', 'int').invoke(5), 15);\n"
        "check(new CFunction('sum', 1, 'int', 'int', 'int', 'int', 'int').invoke(3, 1, 2, 3), 6);\n"
        "const cb = new CCallback((v) => v * 10, 1, 'int', 'int');\n"
        "check(new CFunction('apply', 2, 'int', 'pointer', 'int').invoke(cb.pointer, 4), 41);\n"
        "cb.free();\n"
        "const p = malloc(sizeof('double') * 2);\n"
        "write('double', p, 1.25); write('int32', p + 8, -7);\n"
        "check(read('double', p), 1.25); check(read('int32', p + 8), -7);\n"
        "free(p);\n"
        "const s = newString('owned'); check(readString(s), 'owned'); free(s);\n"
        "let threw = false; try { new CFunction('nope', 0, 'void'); } catch (e) { threw = true; } check(threw, true);\n"),
        kuijs_last_error(js));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_jsx_transform);
    RUN_TEST(test_counter);
    RUN_TEST(test_hooks_and_lists);
    RUN_TEST(test_errors);
    RUN_TEST(test_reload);
    RUN_TEST(test_input);
#ifndef KUIJS_NO_FFI
    RUN_TEST(test_ffi);
#endif
    return UNITY_END();
}
