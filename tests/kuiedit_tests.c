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

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_select_on_canvas);
    RUN_TEST(test_select_in_code);
    RUN_TEST(test_external_change);
    RUN_TEST(test_broken);
    return UNITY_END();
}
