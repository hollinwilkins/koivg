#include <stdio.h>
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
#define ROPEZ_IMPLEMENTATION
#define ROPEZ_ENGINE
#define KUIEDIT_IMPLEMENTATION

#include "koivg.h"
#include "layz.h"
#include "kui.h"
#include "kuijs.h"
#include "ropez.h"
#include "kuiedit.h"

// kuiedit's document headless: a page importing a component from beside
// it, selected from the canvas and from the code

static kui * ui;
static kuiedit_doc * doc;
static char dir[256];
static char page_path[300];

static const char page_src[] =
    "import { mount } from 'kui';\n"
    "import { Card } from './card.jsx';\n"
    "function Page() {\n"
    "  const items = ['a', 'b'];\n"
    "  return (\n"
    "    <box id='page'>\n"
    "      {items.map((t) => <Card key={t} title={t}><text id={'in-' + t}>in</text></Card>)}\n"
    "      <text id='end'>end</text>\n"
    "    </box>\n"
    "  );\n"
    "}\n"
    "mount(<Page />);\n";

static const char card_src[] =
    "export function Card({ title, children }) {\n"
    "  return <box id={'card-' + title}><text id={'t-' + title}>{title}</text>{children}</box>;\n"
    "}\n";

static void write_file(const char * const path, const char * const text)
{
    FILE * const f = fopen(path, "wb");
    TEST_ASSERT_NOT_NULL(f);
    fputs(text, f);
    fclose(f);
}

void setUp(void)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_init(&ui, NULL));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(ui, "box { flex-direction: column; } text { width: 100px; height: 20px; }"));
    snprintf(dir, sizeof(dir), "/tmp/kuiedit_tests_XXXXXX");
    TEST_ASSERT_NOT_NULL(mkdtemp(dir));
    char card_path[300];
    snprintf(card_path, sizeof(card_path), "%s/card.jsx", dir);
    snprintf(page_path, sizeof(page_path), "%s/page.jsx", dir);
    write_file(card_path, card_src);
    write_file(page_path, page_src);
    const kuiedit_doc_options o = { .name = page_path, .text = page_src, .len = strlen(page_src), .ui = ui };
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_init(&doc, &o));
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(kuiedit_ok, kuiedit_doc_run(doc), kuiedit_doc_error(doc));
    TEST_ASSERT_EQUAL_STRING(page_src, kuiedit_doc_source(doc));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_frame(doc));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 1.0f / 60.0f, 400.0f, 300.0f));
}

void tearDown(void)
{
    kuiedit_doc_deinit(doc);
    kui_deinit(ui);
    char path[300];
    snprintf(path, sizeof(path), "%s/card.jsx", dir);
    remove(path);
    remove(page_path);
    rmdir(dir);
}

// the selected node's text
static const char * selected_text(void)
{
    static char buf[512];
    size_t s, e;
    if (!kuiedit_selection_range(doc, &s, &e)) return NULL;
    snprintf(buf, sizeof(buf), "%.*s", (int)(e - s), page_src + s);
    return buf;
}

static layz_point center_of(const char * const id)
{
    const kui_el el = kui_find(ui, id);
    TEST_ASSERT_NOT_EQUAL_UINT32_MESSAGE(0u, el, id);
    const layz_bounds b = kui_bounds(ui, el);
    TEST_ASSERT_TRUE_MESSAGE(b.max.y > b.min.y && b.max.x > b.min.x, id);
    return (layz_point){ (b.min.x + b.max.x) / 2, (b.min.y + b.max.y) / 2 };
}

static int same_bounds(const layz_bounds a, const layz_bounds b)
{
    return a.min.x == b.min.x && a.min.y == b.min.y && a.max.x == b.max.x && a.max.y == b.max.y;
}

static int inside(const layz_bounds b, const layz_point p)
{
    return p.x >= b.min.x && p.x <= b.max.x && p.y >= b.min.y && p.y <= b.max.y;
}

static void test_select_on_canvas(void)
{
    // the page's own element
    layz_point p = center_of("end");
    TEST_ASSERT_TRUE(kuiedit_select_at(doc, p.x, p.y));
    TEST_ASSERT_EQUAL_STRING("<text id='end'>end</text>", selected_text());
    layz_bounds b[4];
    TEST_ASSERT_EQUAL_UINT64(1, kuiedit_selection_bounds(doc, b, 4));
    TEST_ASSERT_TRUE(same_bounds(kui_bounds(ui, kui_find(ui, "end")), b[0]));

    // what Card drew (card.jsx): its call site here, the map's second item
    p = center_of("t-b");
    TEST_ASSERT_TRUE(kuiedit_select_at(doc, p.x, p.y));
    TEST_ASSERT_EQUAL_STRING("<Card key={t} title={t}><text id={'in-' + t}>in</text></Card>", selected_text());
    TEST_ASSERT_EQUAL_UINT32(1, kuiedit_selected(doc).index);
    // (both items; b first, around the point)
    TEST_ASSERT_EQUAL_UINT64(2, kuiedit_selection_bounds(doc, b, 4));
    TEST_ASSERT_TRUE(inside(b[0], p));
    TEST_ASSERT_FALSE(inside(b[1], p));
    TEST_ASSERT_TRUE(inside(b[1], center_of("t-a")));

    // children the page passed Card: the page's, though Card drew them
    p = center_of("in-a");
    TEST_ASSERT_TRUE(kuiedit_select_at(doc, p.x, p.y));
    TEST_ASSERT_EQUAL_STRING("<text id={'in-' + t}>in</text>", selected_text());
    TEST_ASSERT_EQUAL_UINT32(0, kuiedit_selected(doc).index);

    // nothing from the file there
    TEST_ASSERT_FALSE(kuiedit_select_at(doc, 399, 299));
    TEST_ASSERT_EQUAL_UINT32(KUIJS_NO_NODE, kuiedit_selected(doc).node);
    TEST_ASSERT_NULL(selected_text());
}

static void test_select_in_code(void)
{
    // inside the end text's tag and its text: the element
    const size_t end = (size_t)(strstr(page_src, "<text id='end'") - page_src);
    TEST_ASSERT_TRUE(kuiedit_select_offset(doc, end + 3));
    TEST_ASSERT_EQUAL_STRING("<text id='end'>end</text>", selected_text());
    layz_bounds b[4];
    TEST_ASSERT_EQUAL_UINT64(1, kuiedit_selection_bounds(doc, b, 4));
    TEST_ASSERT_TRUE(same_bounds(kui_bounds(ui, kui_find(ui, "end")), b[0]));
    // the innermost: in the text passed to Card, its first repeat
    const size_t in = (size_t)(strstr(page_src, ">in<") - page_src);
    TEST_ASSERT_TRUE(kuiedit_select_offset(doc, in + 1));
    TEST_ASSERT_EQUAL_STRING("<text id={'in-' + t}>in</text>", selected_text());
    TEST_ASSERT_EQUAL_UINT32(0, kuiedit_selected(doc).index);
    TEST_ASSERT_EQUAL_UINT64(2, kuiedit_selection_bounds(doc, b, 4));
    TEST_ASSERT_TRUE(same_bounds(kui_bounds(ui, kui_find(ui, "in-a")), b[0]));
    // the box around the map, between its children
    const size_t gap = (size_t)(strstr(page_src, "\n      <text id='end'") - page_src);
    TEST_ASSERT_TRUE(kuiedit_select_offset(doc, gap));
    TEST_ASSERT_EQUAL_UINT32(0, strncmp(selected_text(), "<box id='page'>", 15));
    // outside any JSX
    TEST_ASSERT_FALSE(kuiedit_select_offset(doc, 3));
    TEST_ASSERT_NULL(selected_text());
    // the canvas and the code agree: selecting there, then here
    const layz_point p = center_of("t-a");
    TEST_ASSERT_TRUE(kuiedit_select_at(doc, p.x, p.y));
    size_t s, e;
    TEST_ASSERT_TRUE(kuiedit_selection_range(doc, &s, &e));
    TEST_ASSERT_TRUE(kuiedit_select_offset(doc, s));
    TEST_ASSERT_EQUAL_STRING("<Card key={t} title={t}><text id={'in-' + t}>in</text></Card>", selected_text());
    TEST_ASSERT_EQUAL_UINT32(0, kuiedit_selected(doc).index);
}

static void frame(void)
{
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_frame(doc));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(ui, NULL, 1.0f / 60.0f, 400.0f, 300.0f));
}

static const char * text_of(const char * const id)
{
    const kui__element * const e = kui__get(ui, kui_find(ui, id));
    return e != NULL ? e->text : NULL;
}

// the file changed in another editor: taken in, run again, the selection on
// its node
static void test_external_change(void)
{
    TEST_ASSERT_EQUAL_STRING(page_path, kuiedit_doc_file(doc, 0));
    TEST_ASSERT_NOT_NULL(strstr(kuiedit_doc_file(doc, 1), "card.jsx"));
    TEST_ASSERT_NULL(kuiedit_doc_file(doc, 2));
    const size_t end = (size_t)(strstr(page_src, "<text id='end'") - page_src);
    TEST_ASSERT_TRUE(kuiedit_select_offset(doc, end));
    // a line before it, and its text changed
    static char changed[sizeof(page_src) + 64];
    const char * const box = strstr(page_src, "    <box id='page'>\n");
    snprintf(changed, sizeof(changed), "%.*s    <box id='page'>\n      <text id='new'>new</text>\n%s",
        (int)(box - page_src), page_src, box + strlen("    <box id='page'>\n"));
    char * const e = strstr(changed, ">end<");
    memcpy(e, ">END<", 5);
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_set_text(doc, changed, strlen(changed)));
    TEST_ASSERT_EQUAL_STRING(changed, kuiedit_doc_source(doc));
    frame();
    TEST_ASSERT_EQUAL_STRING("END", text_of("end"));
    TEST_ASSERT_EQUAL_STRING("new", text_of("new"));
    size_t s, t;
    TEST_ASSERT_TRUE(kuiedit_selection_range(doc, &s, &t));
    TEST_ASSERT_EQUAL_INT(0, strncmp(changed + s, "<text id='end'>END</text>", t - s));
    layz_bounds b[2];
    TEST_ASSERT_EQUAL_UINT64(1, kuiedit_selection_bounds(doc, b, 2));
    // the same text: nothing
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_set_text(doc, changed, strlen(changed)));
    // text that doesn't parse: the error, the last run still there
    static const char broken[] = "import { mount } from 'kui';\nmount(<box></text>);\n";
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_set_text(doc, broken, strlen(broken)));
    TEST_ASSERT_NOT_NULL(kuiedit_doc_error(doc));
    TEST_ASSERT_NULL(kuiedit_doc_syntax(doc));
    frame();
    TEST_ASSERT_EQUAL_STRING("END", text_of("end"));
    // fixed: run again
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_set_text(doc, page_src, strlen(page_src)));
    TEST_ASSERT_NULL(kuiedit_doc_error(doc));
    frame();
    TEST_ASSERT_EQUAL_STRING("end", text_of("end"));
    TEST_ASSERT_EQUAL_UINT32(0u, kui_find(ui, "new"));
    // an import changed on disk: run again, it read again
    char card_path[300];
    snprintf(card_path, sizeof(card_path), "%s/card.jsx", dir);
    write_file(card_path,
        "export function Card({ title, children }) {\n"
        "  return <box id={'card-' + title}><text id={'t-' + title}>{title + '!'}</text>{children}</box>;\n"
        "}\n");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_reload(doc));
    frame();
    TEST_ASSERT_EQUAL_STRING("a!", text_of("t-a"));
}

static int write_file_cb(void * const userdata, const char * const name, const char * const text, const size_t len)
{
    (void)userdata;
    FILE * const f = fopen(name, "wb");
    if (f == NULL) return 1;
    fwrite(text, 1, len, f);
    fclose(f);
    return 0;
}

// a call site's component: its file; then that file edited while the page
// runs (its edits written, the page run again with them)
static void test_component(void)
{
    const layz_point p = center_of("t-b");
    TEST_ASSERT_TRUE(kuiedit_select_at(doc, p.x, p.y));
    char file[300];
    size_t offset = 0;
    TEST_ASSERT_TRUE(kuiedit_component(doc, file, sizeof(file), &offset, NULL));
    TEST_ASSERT_NOT_NULL(strstr(file, "card.jsx"));
    TEST_ASSERT_EQUAL_INT(0, strncmp(card_src + offset, "<box id={'card-'", 16));
    // not a component's call site
    TEST_ASSERT_TRUE(kuiedit_select_offset(doc, (size_t)(strstr(page_src, "<text id='end'") - page_src)));
    TEST_ASSERT_FALSE(kuiedit_component(doc, file, sizeof(file), &offset, NULL));

    // card.jsx edited, page.jsx run
    kui * u;
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_init(&u, NULL));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(u, "box { flex-direction: column; } text { width: 100px; height: 20px; }"));
    kuiedit_doc * card;
    const kuiedit_doc_options o = { .name = file, .text = card_src, .len = strlen(card_src), .ui = u, .entry = page_path, .write = write_file_cb };
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_init(&card, &o));
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(kuiedit_ok, kuiedit_doc_run(card), kuiedit_doc_error(card));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_frame(card));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(u, NULL, 0.0f, 400.0f, 300.0f));
    // its elements selected on the canvas; the page's not
    TEST_ASSERT_TRUE(kuiedit_select_offset(card, offset));
    const layz_bounds b = kui_bounds(u, kui_find(u, "t-a"));
    TEST_ASSERT_TRUE(kuiedit_select_at(card, (b.min.x + b.max.x) / 2, (b.min.y + b.max.y) / 2));
    size_t s, e;
    TEST_ASSERT_TRUE(kuiedit_selection_range(card, &s, &e));
    TEST_ASSERT_EQUAL_INT(0, strncmp(card_src + s, "<text id={'t-'", 14));
    const layz_bounds end = kui_bounds(u, kui_find(u, "end"));
    TEST_ASSERT_FALSE(kuiedit_select_at(card, (end.min.x + end.max.x) / 2, (end.min.y + end.max.y) / 2));
    // an edit: written, the page run again with it
    TEST_ASSERT_TRUE(kuiedit_select_at(card, (b.min.x + b.max.x) / 2, (b.min.y + b.max.y) / 2));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_set_attribute(card, "id", kuiedit_value_code, "'u-' + title"));
    TEST_ASSERT_NULL(kuiedit_doc_error(card));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_frame(card));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(u, NULL, 0.0f, 400.0f, 300.0f));
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, kui_find(u, "u-a"));
    TEST_ASSERT_EQUAL_UINT32(0u, kui_find(u, "t-a"));
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, kui_find(u, "end"));
    kuiedit_doc_deinit(card);
    kui_deinit(u);
}

// a file that doesn't parse: the error, and no tree (nothing selected)
static void test_broken(void)
{
    kui * u;
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_init(&u, NULL));
    kuiedit_doc * d;
    const char * const src = "const a = <box></text>;\n";
    const kuiedit_doc_options o = { .name = "broken.jsx", .text = src, .len = strlen(src), .ui = u };
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_init(&d, &o));
    TEST_ASSERT_NULL(kuiedit_doc_syntax(d));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_error, kuiedit_doc_run(d));
    TEST_ASSERT_NOT_NULL(strstr(kuiedit_doc_error(d), "broken.jsx:1:16"));
    TEST_ASSERT_FALSE(kuiedit_select_offset(d, 12));
    TEST_ASSERT_EQUAL_UINT64(strlen(src), ropez_len(kuiedit_doc_text(d)));
    kuiedit_doc_deinit(d);
    kui_deinit(u);
}

/* ---- edits ---- */

static const char edit_src[] =
    "import { mount } from 'kui';\n"
    "function App() {\n"
    "  return (\n"
    "    <box id='root' style={{ padding: 8, color: \"red\" }}>\n"
    "      <text id='a'>first</text>\n"
    "      <text id='b' size={12}>second</text>\n"
    "      <text id='c'/>\n"
    "      {[1, 2].map((i) => <text key={i} id={'m' + i}>{i}</text>)}\n"
    "    </box>\n"
    "  );\n"
    "}\n"
    "mount(<App />);\n";

static char written[4096];
static int writes;

static int write_text(void * const userdata, const char * const name, const char * const text, const size_t len)
{
    (void)userdata, (void)name;
    TEST_ASSERT_TRUE(len < sizeof(written));
    memcpy(written, text, len);
    written[len] = 0;
    writes++;
    return 0;
}

// the edit doc: its own kui, run
static kuiedit_doc * edit_doc(kui ** const u)
{
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_init(u, NULL));
    kuiedit_doc * d;
    const kuiedit_doc_options o = { .name = "edit.jsx", .text = edit_src, .len = strlen(edit_src), .ui = *u, .write = write_text };
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_init(&d, &o));
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(kuiedit_ok, kuiedit_doc_run(d), kuiedit_doc_error(d));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_frame(d));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(*u, NULL, 0.0f, 400.0f, 300.0f));
    writes = 0;
    return d;
}

static void select_text(kuiedit_doc * const d, const char * const at)
{
    const char * const p = strstr(kuiedit_doc_source(d), at);
    TEST_ASSERT_NOT_NULL_MESSAGE(p, at);
    TEST_ASSERT_TRUE(kuiedit_select_offset(d, (size_t)(p - kuiedit_doc_source(d))));
}

static void has(kuiedit_doc * const d, const char * const text)
{
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(kuiedit_doc_source(d), text), kuiedit_doc_source(d));
    TEST_ASSERT_EQUAL_STRING(kuiedit_doc_source(d), written);
}

static const char * el_text(kui * const u, const char * const id)
{
    const kui__element * const e = kui__get(u, kui_find(u, id));
    return e != NULL ? e->text : NULL;
}

static void step(kuiedit_doc * const d, kui * const u)
{
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_frame(d));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_update(u, NULL, 0.0f, 400.0f, 300.0f));
}

static void test_edit_attributes(void)
{
    kui * u;
    kuiedit_doc * const d = edit_doc(&u);
    select_text(d, "<text id='b'");
    kuiedit_prop p[8];
    TEST_ASSERT_EQUAL_UINT64(2, kuiedit_attributes(d, p, 8));
    TEST_ASSERT_EQUAL_INT(0, strncmp(p[0].name, "id", p[0].name_len));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_value_string, p[0].kind);
    TEST_ASSERT_EQUAL_INT(0, strncmp(p[0].value, "b", p[0].value_len));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_value_number, p[1].kind);
    TEST_ASSERT_EQUAL_INT(0, strncmp(p[1].value, "12", p[1].value_len));
    // changed, added, as a string needing escapes, removed
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_set_attribute(d, "size", kuiedit_value_number, "14"));
    has(d, "      <text id='b' size={14}>second</text>\n");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_set_attribute(d, "title", kuiedit_value_string, "hello"));
    has(d, "      <text id='b' size={14} title=\"hello\">second</text>\n");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_set_attribute(d, "title", kuiedit_value_string, "say \"hi\""));
    has(d, "title={\"say \\\"hi\\\"\"}>");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_set_attribute(d, "size", kuiedit_value_bare, NULL));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_set_attribute(d, "title", kuiedit_value_bare, NULL));
    has(d, "      <text id='b'>second</text>\n");
    TEST_ASSERT_EQUAL_INT(5, writes);
    // (the selection kept all along)
    size_t s, e;
    TEST_ASSERT_TRUE(kuiedit_selection_range(d, &s, &e));
    TEST_ASSERT_EQUAL_INT(0, strncmp(kuiedit_doc_source(d) + s, "<text id='b'>", 13));
    // refused: a bad name, a fragment's (none), an element inside code
    TEST_ASSERT_EQUAL_UINT32(kuiedit_error, kuiedit_set_attribute(d, "a b", kuiedit_value_number, "1"));
    select_text(d, "<text key={i}");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_error, kuiedit_remove(d));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_error, kuiedit_move(d, -1));
    // (its attributes can change: the template's)
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_set_attribute(d, "size", kuiedit_value_number, "9"));
    has(d, "<text key={i} id={'m' + i} size={9}>{i}</text>");
    kuiedit_doc_deinit(d);
    kui_deinit(u);
}

static void test_edit_styles(void)
{
    kui * u;
    kuiedit_doc * const d = edit_doc(&u);
    select_text(d, "<box id='root'");
    kuiedit_prop p[8];
    int editable = 0;
    TEST_ASSERT_EQUAL_UINT64(2, kuiedit_styles(d, p, 8, &editable));
    TEST_ASSERT_TRUE(editable);
    TEST_ASSERT_EQUAL_INT(0, strncmp(p[1].name, "color", p[1].name_len));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_value_string, p[1].kind);
    TEST_ASSERT_EQUAL_INT(0, strncmp(p[1].value, "red", p[1].value_len));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_set_style(d, "color", kuiedit_value_string, "blue"));
    has(d, "style={{ padding: 8, color: \"blue\" }}");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_set_style(d, "margin", kuiedit_value_number, "4"));
    has(d, "style={{ padding: 8, color: \"blue\", margin: 4 }}");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_set_style(d, "padding", kuiedit_value_bare, NULL));
    has(d, "style={{ color: \"blue\", margin: 4 }}");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_set_style(d, "margin", kuiedit_value_bare, NULL));
    has(d, "style={{ color: \"blue\" }}");
    // the last gone: the style with it
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_set_style(d, "color", kuiedit_value_bare, NULL));
    has(d, "    <box id='root'>\n");
    // none: made
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_set_style(d, "fontSize", kuiedit_value_number, "20"));
    has(d, "    <box id='root' style={{ fontSize: 20 }}>\n");
    // a style that's code: read only
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_set_attribute(d, "style", kuiedit_value_code, "s"));
    TEST_ASSERT_EQUAL_UINT64(0, kuiedit_styles(d, p, 8, &editable));
    TEST_ASSERT_FALSE(editable);
    TEST_ASSERT_EQUAL_UINT32(kuiedit_error, kuiedit_set_style(d, "color", kuiedit_value_string, "red"));
    kuiedit_doc_deinit(d);
    kui_deinit(u);
}

// a multi-line style object: added the way its lines are, its trailing comma kept
static void test_edit_style_lines(void)
{
    kui * u;
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_init(&u, NULL));
    static const char src[] =
        "import { mount } from 'kui';\n"
        "mount(\n"
        "  <box\n"
        "    id='x'\n"
        "    style={{\n"
        "      padding: 8,\n"
        "      'flex-grow': 1,\n"
        "    }}\n"
        "  />\n"
        ");\n";
    kuiedit_doc * d;
    const kuiedit_doc_options o = { .name = "lines.jsx", .text = src, .len = strlen(src), .ui = u, .write = write_text };
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_init(&d, &o));
    select_text(d, "<box");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_set_style(d, "margin", kuiedit_value_number, "2"));
    has(d, "      'flex-grow': 1,\n      margin: 2,\n    }}");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_set_style(d, "flex-grow", kuiedit_value_number, "2"));
    has(d, "      'flex-grow': 2,\n");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_set_attribute(d, "title", kuiedit_value_string, "t"));
    has(d, "    }}\n    title=\"t\"\n  />");
    kuiedit_doc_deinit(d);
    kui_deinit(u);
}

static void test_edit_text_remove_move(void)
{
    kui * u;
    kuiedit_doc * const d = edit_doc(&u);
    select_text(d, "<text id='a'");
    const char * t;
    size_t n;
    TEST_ASSERT_TRUE(kuiedit_element_text(d, &t, &n));
    TEST_ASSERT_EQUAL_INT(0, strncmp(t, "first", n));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_set_element_text(d, "one & <two> {3}"));
    has(d, "<text id='a'>one &amp; &lt;two&gt; &lbrace;3&rbrace;</text>");
    step(d, u);
    TEST_ASSERT_EQUAL_STRING("one & <two> {3}", el_text(u, "a"));
    // self-closing: opened up
    select_text(d, "<text id='c'");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_set_element_text(d, "new"));
    has(d, "      <text id='c'>new</text>\n");
    // not only text: refused
    select_text(d, "<box id='root'");
    TEST_ASSERT_FALSE(kuiedit_element_text(d, &t, &n));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_error, kuiedit_set_element_text(d, "x"));
    // moved up past a, then down twice (past a, then c)
    select_text(d, "<text id='b'");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_move(d, -1));
    has(d, "      <text id='b' size={12}>second</text>\n      <text id='a'>");
    size_t s, e;
    TEST_ASSERT_TRUE(kuiedit_selection_range(d, &s, &e));
    TEST_ASSERT_EQUAL_INT(0, strncmp(kuiedit_doc_source(d) + s, "<text id='b'", 12));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_error, kuiedit_move(d, -1));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_move(d, 1));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_move(d, 1));
    has(d, "      <text id='c'>new</text>\n      <text id='b' size={12}>second</text>\n      {[1, 2]");
    TEST_ASSERT_TRUE(kuiedit_selection_range(d, &s, &e));
    TEST_ASSERT_EQUAL_INT(0, strncmp(kuiedit_doc_source(d) + s, "<text id='b'", 12));
    // past the map's expression
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_move(d, 1));
    has(d, "</text>)}\n      <text id='b' size={12}>second</text>\n    </box>");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_error, kuiedit_move(d, 1));
    // removed with its line
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_remove(d));
    TEST_ASSERT_NULL(strstr(kuiedit_doc_source(d), "id='b'"));
    has(d, "</text>)}\n    </box>");
    TEST_ASSERT_EQUAL_UINT32(KUIJS_NO_NODE, kuiedit_selected(d).node);
    step(d, u);
    TEST_ASSERT_EQUAL_UINT32(0u, kui_find(u, "b"));
    kuiedit_doc_deinit(d);
    kui_deinit(u);
}

static void test_undo_redo(void)
{
    kui * u;
    kuiedit_doc * const d = edit_doc(&u);
    TEST_ASSERT_FALSE(kuiedit_can_undo(d));
    select_text(d, "<text id='a'");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_set_element_text(d, "1"));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_set_attribute(d, "size", kuiedit_value_number, "3"));
    select_text(d, "<text id='c'");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_remove(d));
    char after[4096];
    strcpy(after, kuiedit_doc_source(d));
    // undone back to the start, written each time
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_undo(d));
    has(d, "      <text id='c'/>\n");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_undo(d));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_undo(d));
    TEST_ASSERT_EQUAL_STRING(edit_src, kuiedit_doc_source(d));
    TEST_ASSERT_EQUAL_STRING(edit_src, written);
    TEST_ASSERT_FALSE(kuiedit_can_undo(d));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_error, kuiedit_undo(d));
    step(d, u);
    TEST_ASSERT_EQUAL_STRING("first", el_text(u, "a"));
    // done again, all of it
    while (kuiedit_can_redo(d)) TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_redo(d));
    TEST_ASSERT_EQUAL_STRING(after, kuiedit_doc_source(d));
    // undone once, then a new edit: nothing to do again
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_undo(d));
    select_text(d, "<text id='b'");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_set_element_text(d, "2"));
    TEST_ASSERT_FALSE(kuiedit_can_redo(d));
    has(d, "<text id='a' size={3}>1</text>");
    has(d, "<text id='b' size={12}>2</text>");
    has(d, "      <text id='c'/>\n");
    // an outside change between: undo still takes the editor's own back
    char outside[4096];
    strcpy(outside, kuiedit_doc_source(d));
    char * const x = strstr(outside, "mount(<App />);");
    memcpy(x, "mount(<App/>); ", 15);
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_set_text(d, outside, strlen(outside)));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_undo(d));
    has(d, "<text id='b' size={12}>second</text>");
    has(d, "mount(<App/>); ");
    kuiedit_doc_deinit(d);
    kui_deinit(u);
}

static void selected_is(kuiedit_doc * const d, const char * const prefix)
{
    size_t s, e;
    TEST_ASSERT_TRUE_MESSAGE(kuiedit_selection_range(d, &s, &e), prefix);
    TEST_ASSERT_EQUAL_INT_MESSAGE(0, strncmp(kuiedit_doc_source(d) + s, prefix, strlen(prefix)), kuiedit_doc_source(d) + s);
}

static void test_insert_wrap_unwrap(void)
{
    kui * u;
    kuiedit_doc * const d = edit_doc(&u);
    // before and after, on lines of their own; inside, before the closing tag
    select_text(d, "<text id='a'");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_insert(d, "<text id='x'>x</text>", kuiedit_before));
    has(d, "\n      <text id='x'>x</text>\n      <text id='a'>first</text>\n");
    selected_is(d, "<text id='x'>");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_insert(d, "<text id='y'/>", kuiedit_after));
    has(d, "      <text id='x'>x</text>\n      <text id='y'/>\n      <text id='a'>");
    selected_is(d, "<text id='y'/>");
    select_text(d, "<box id='root'");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_insert(d, "<text id='z'/>", kuiedit_inside));
    has(d, "</text>)}\n      <text id='z'/>\n    </box>");
    step(d, u);
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, kui_find(u, "z"));
    // inside one with none: opened up, a step in
    select_text(d, "<text id='c'/>");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_insert(d, "<b>in</b>", kuiedit_inside));
    has(d, "      <text id='c'>\n        <b>in</b>\n      </text>\n");
    selected_is(d, "<b>in</b>");
    // several lines: indented with it
    select_text(d, "<text id='z'/>");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_insert(d, "<box>\n  <text/>\n</box>", kuiedit_after));
    has(d, "      <text id='z'/>\n      <box>\n        <text/>\n      </box>\n    </box>");
    // undone, all of it
    while (kuiedit_can_undo(d)) TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_undo(d));
    TEST_ASSERT_EQUAL_STRING(edit_src, kuiedit_doc_source(d));

    // wrapped a step in, then unwrapped: as it was
    select_text(d, "<text id='b'");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_wrap(d, "row"));
    has(d, "      <row>\n        <text id='b' size={12}>second</text>\n      </row>\n");
    selected_is(d, "<row>");
    step(d, u);
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, kui_find(u, "b"));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_unwrap(d));
    TEST_ASSERT_EQUAL_STRING(edit_src, kuiedit_doc_source(d));
    selected_is(d, "<text id='b'");
    // the root, in code: wrapped (its lines a step in), not unwrapped
    select_text(d, "<box id='root'");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_wrap(d, "box"));
    has(d, "  return (\n    <box>\n      <box id='root' style={{ padding: 8, color: \"red\" }}>\n        <text id='a'>first</text>\n");
    has(d, "        {[1, 2]");
    has(d, "\n      </box>\n    </box>\n  );");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_error, kuiedit_unwrap(d));
    step(d, u);
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, kui_find(u, "root"));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_undo(d));
    TEST_ASSERT_EQUAL_STRING(edit_src, kuiedit_doc_source(d));
    // inline: inline
    select_text(d, "<text id='a'");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_insert(d, "<b>!</b>", kuiedit_inside));
    has(d, "<text id='a'>first<b>!</b></text>");
    // refused: a bad tag, before or after an element in code
    TEST_ASSERT_EQUAL_UINT32(kuiedit_error, kuiedit_wrap(d, "a b"));
    select_text(d, "<text key={i}");
    TEST_ASSERT_EQUAL_UINT32(kuiedit_error, kuiedit_insert(d, "<x/>", kuiedit_before));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_wrap(d, "box"));
    has(d, "<box><text key={i} id={'m' + i}>{i}</text></box>");
    kuiedit_doc_deinit(d);
    kui_deinit(u);
}

// the selection through others' edits: its node kept, by its tag where its
// start's gone
static void test_selection_kept(void)
{
    kui * u;
    kuiedit_doc * const d = edit_doc(&u);
    select_text(d, "<text id='b'");
    // the line before it gone, and its own retyped from its start
    char next[4096];
    strcpy(next, edit_src);
    char * const a = strstr(next, "      <text id='a'>first</text>\n");
    memmove(a, a + strlen("      <text id='a'>first</text>\n"), strlen(a) - strlen("      <text id='a'>first</text>\n") + 1u);
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_set_text(d, next, strlen(next)));
    selected_is(d, "<text id='b'");
    // its tag changed: still it
    char * const t = strstr(next, "<text id='b' size={12}>second</text>");
    memcpy(t, "<span", 5);
    memcpy(strstr(t, "</text>"), "</span>", 7);
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_set_text(d, next, strlen(next)));
    selected_is(d, "<span id='b'");
    // wrapped from outside, on its line: still it
    char wrapped[4096];
    const char * const sp = strstr(next, "<span id='b'");
    snprintf(wrapped, sizeof(wrapped), "%.*s<row>%.*s</row>%s", (int)(sp - next), next,
        (int)strlen("<span id='b' size={12}>second</span>"), sp, sp + strlen("<span id='b' size={12}>second</span>"));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_set_text(d, wrapped, strlen(wrapped)));
    selected_is(d, "<span id='b'");
    kuiedit_doc_deinit(d);
    kui_deinit(u);
}

// conditions forced: shown, the other branch, kept through an edit; a
// map's items' mixed
static void test_conditions(void)
{
    kui * u;
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_init(&u, NULL));
    static const char src[] =
        "import { mount } from 'kui';\n"
        "function App() {\n"
        "  const flag = false;\n"
        "  return (\n"
        "    <box id='root'>\n"
        "      {flag && <text id='opt'>opt</text>}\n"
        "      {flag ? <text id='yes'>y</text> : <text id='no'>n</text>}\n"
        "      {[1, 2].map((i) => <box key={i}>{i === 1 && <text id='one'>1</text>}</box>)}\n"
        "    </box>\n"
        "  );\n"
        "}\n"
        "mount(<App />);\n";
    kuiedit_doc * d;
    const kuiedit_doc_options o = { .name = "cond.jsx", .text = src, .len = strlen(src), .ui = u };
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_init(&d, &o));
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(kuiedit_ok, kuiedit_doc_run(d), kuiedit_doc_error(d));
    step(d, u);
    kuiedit_condition c[8];
    TEST_ASSERT_EQUAL_UINT64(3, kuiedit_conditions(d, c, 8));
    TEST_ASSERT_EQUAL_INT(0, strncmp(c[0].text, "flag", c[0].len));
    TEST_ASSERT_EQUAL_INT(0, c[0].value);
    TEST_ASSERT_EQUAL_INT(-1, c[0].forced);
    TEST_ASSERT_EQUAL_INT(0, strncmp(c[2].text, "i === 1", c[2].len));
    TEST_ASSERT_EQUAL_INT(2, c[2].value);
    TEST_ASSERT_EQUAL_UINT32(0u, kui_find(u, "opt"));
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, kui_find(u, "no"));
    // forced: shown, the other branch
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_force_condition(d, c[0].node, 1));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_force_condition(d, c[1].node, 1));
    step(d, u);
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, kui_find(u, "opt"));
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, kui_find(u, "yes"));
    TEST_ASSERT_EQUAL_UINT32(0u, kui_find(u, "no"));
    TEST_ASSERT_EQUAL_UINT64(3, kuiedit_conditions(d, c, 8));
    TEST_ASSERT_EQUAL_INT(1, c[0].forced);
    // (its value still its own)
    TEST_ASSERT_EQUAL_INT(0, c[0].value);
    // kept through an edit before them
    char changed[1024];
    snprintf(changed, sizeof(changed), "// a comment\n%s", src);
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_set_text(d, changed, strlen(changed)));
    step(d, u);
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, kui_find(u, "opt"));
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, kui_find(u, "yes"));
    // not forced
    TEST_ASSERT_EQUAL_UINT64(3, kuiedit_conditions(d, c, 8));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_force_condition(d, c[0].node, -1));
    step(d, u);
    TEST_ASSERT_EQUAL_UINT32(0u, kui_find(u, "opt"));
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, kui_find(u, "yes"));
    // not a condition
    TEST_ASSERT_EQUAL_UINT32(kuiedit_error, kuiedit_force_condition(d, 0, 1));
    kuiedit_doc_deinit(d);
    kui_deinit(u);
}

static void has_text(kuiedit_doc * const d, const char * const text)
{
    TEST_ASSERT_NOT_NULL_MESSAGE(strstr(kuiedit_doc_source(d), text), kuiedit_doc_source(d));
}

// dragging: in a row past its last, before one by its left half, into an
// empty box (opened up), where it is (nothing), never into itself
static void test_drag(void)
{
    kui * u;
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_init(&u, NULL));
    TEST_ASSERT_EQUAL_UINT32(kui_ok, kui_add_rules(u, "box { flex-direction: column; } text { width: 60px; height: 20px; }"));
    static const char src[] =
        "import { mount } from 'kui';\n"
        "function App() {\n"
        "  return (\n"
        "    <box id='root'>\n"
        "      <box id='row' style={{ flexDirection: \"row\" }}>\n"
        "        <text id='a'>a</text>\n"
        "        <text id='b'>b</text>\n"
        "        <text id='c'>c</text>\n"
        "      </box>\n"
        "      <box id='other' style={{ height: 40, width: 200 }}/>\n"
        "    </box>\n"
        "  );\n"
        "}\n"
        "mount(<App />);\n";
    kuiedit_doc * d;
    const kuiedit_doc_options o = { .name = "drag.jsx", .text = src, .len = strlen(src), .ui = u };
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_doc_init(&d, &o));
    TEST_ASSERT_EQUAL_UINT32_MESSAGE(kuiedit_ok, kuiedit_doc_run(d), kuiedit_doc_error(d));
    step(d, u);
    layz_bounds c = kui_bounds(u, kui_find(u, "c"));
    // a past c: the row's end
    select_text(d, "<text id='a'");
    kuiedit_drop drop;
    TEST_ASSERT_TRUE(kuiedit_drop_at(d, c.max.x - 2, (c.min.y + c.max.y) / 2, &drop));
    TEST_ASSERT_EQUAL_INT(0, strncmp(src + d->syntax.nodes[drop.parent].start, "<box id='row'", 13));
    TEST_ASSERT_EQUAL_UINT32(KUIJS_NO_NODE, drop.before);
    TEST_ASSERT_TRUE(drop.line.min.x >= c.max.x - 0.5f);
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_move_to(d, &drop));
    has_text(d, "        <text id='b'>b</text>\n        <text id='c'>c</text>\n        <text id='a'>a</text>\n      </box>");
    selected_is(d, "<text id='a'");
    step(d, u);
    // a back before c, by c's left half
    c = kui_bounds(u, kui_find(u, "c"));
    TEST_ASSERT_TRUE(kuiedit_drop_at(d, c.min.x + 2, (c.min.y + c.max.y) / 2, &drop));
    TEST_ASSERT_EQUAL_INT(0, strncmp(kuiedit_doc_source(d) + d->syntax.nodes[drop.before].start, "<text id='c'", 12));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_move_to(d, &drop));
    has_text(d, "        <text id='b'>b</text>\n        <text id='a'>a</text>\n        <text id='c'>c</text>\n");
    step(d, u);
    // where it is: nothing
    const layz_bounds a = kui_bounds(u, kui_find(u, "a"));
    TEST_ASSERT_TRUE(kuiedit_drop_at(d, a.min.x + 2, (a.min.y + a.max.y) / 2, &drop));
    const uint64_t rev = kuiedit_doc_revision(d);
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_move_to(d, &drop));
    TEST_ASSERT_EQUAL_UINT64(rev, kuiedit_doc_revision(d));
    // into the empty box: opened up, a step in
    const layz_bounds other = kui_bounds(u, kui_find(u, "other"));
    TEST_ASSERT_TRUE(kuiedit_drop_at(d, (other.min.x + other.max.x) / 2, (other.min.y + other.max.y) / 2, &drop));
    TEST_ASSERT_EQUAL_INT(0, strncmp(kuiedit_doc_source(d) + d->syntax.nodes[drop.parent].start, "<box id='other'", 15));
    TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_move_to(d, &drop));
    has_text(d, "        <text id='b'>b</text>\n        <text id='c'>c</text>\n      </box>\n      <box id='other' style={{ height: 40, width: 200 }}>\n        <text id='a'>a</text>\n      </box>\n");
    step(d, u);
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, kui_find(u, "a"));
    // the row: not into itself (its children are inside it)
    select_text(d, "<box id='row'");
    const layz_bounds b = kui_bounds(u, kui_find(u, "b"));
    TEST_ASSERT_TRUE(kuiedit_drop_at(d, b.min.x + 2, (b.min.y + b.max.y) / 2, &drop));
    TEST_ASSERT_EQUAL_INT(0, strncmp(kuiedit_doc_source(d) + d->syntax.nodes[drop.parent].start, "<box id='root'", 14));
    // undone: as it was
    while (kuiedit_can_undo(d)) TEST_ASSERT_EQUAL_UINT32(kuiedit_ok, kuiedit_undo(d));
    TEST_ASSERT_EQUAL_STRING(src, kuiedit_doc_source(d));
    kuiedit_doc_deinit(d);
    kui_deinit(u);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_select_on_canvas);
    RUN_TEST(test_select_in_code);
    RUN_TEST(test_external_change);
    RUN_TEST(test_component);
    RUN_TEST(test_broken);
    RUN_TEST(test_edit_attributes);
    RUN_TEST(test_edit_styles);
    RUN_TEST(test_edit_style_lines);
    RUN_TEST(test_edit_text_remove_move);
    RUN_TEST(test_undo_redo);
    RUN_TEST(test_insert_wrap_unwrap);
    RUN_TEST(test_selection_kept);
    RUN_TEST(test_conditions);
    RUN_TEST(test_drag);
    return UNITY_END();
}
