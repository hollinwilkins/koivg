// Copyright (C) 2026 Hollin Wilkins
// SPDX-License-Identifier: Zlib

#ifndef KUIEDIT_H
#define KUIEDIT_H

/*

kuiedit.h v0.1.0 - a WYSIWYG editor for kuijs components, as a library
by Hollin Wilkins

WHAT DOES THIS LIBRARY DO?
    Edits a .jsx component on a canvas, with its file the source of truth:
    the document's text is a rope (ropez.h, its history the engine's), parsed
    into kuijs's lossless syntax tree, and run in a kuijs of its own with
    sources on, so every element on the canvas knows the JSX node that made
    it. Selection goes both ways: a point on the canvas selects that node
    (an element an imported component drew selects its call site here, whose
    props are what's edited), and a place in the code selects the element
    around it.

    It's a library: the host gives it a kui for the canvas (and draws it),
    and places the parts it wants. The document model needs no UI.

    Edits are splices on the file: attributes, style properties and text set;
    elements inserted, wrapped, unwrapped, removed, moved and dragged (each
    indented as its neighbours, the rest of the file as written), undone and
    done again. A component's call site leads to its own file, edited while
    the page using it runs (an entry). Conditions in JSX can be forced either
    way in the editor's run, to design what they show.

    The file stays the source of truth, and other editors can change it: a
    host watching the files (kuiedit_doc_file lists them) gives the
    document's new text to kuiedit_doc_set_text (one edit in its history;
    the selection follows its node), or runs it again when a file it imports
    changed (kuiedit_doc_reload).

COMPILING & LINKING
    After kui's and kuijs's (and with hw_mems.h, hw_ds.h and ropez.h's
    implementations somewhere, ropez.h's with ROPEZ_ENGINE):
        #define KUIEDIT_IMPLEMENTATION
        #include "kuiedit.h"

*/

#include "kui.h"
#include "kuijs.h"

#if defined(ROPEZ_H) && !defined(ROPEZ_ENGINE)
#   error "kuiedit.h needs ropez.h's engine: define ROPEZ_ENGINE before ropez.h's first include"
#endif
#ifndef ROPEZ_ENGINE
#   define ROPEZ_ENGINE
#endif
#include "ropez.h"

#ifndef KUIEDIT_EXPORT
#   ifdef KUIEDIT_STATIC
#       define KUIEDIT_EXPORT static
#   else
#       ifdef __cplusplus
#           define KUIEDIT_EXPORT extern "C"
#       else
#           define KUIEDIT_EXPORT extern
#       endif
#   endif
#endif

typedef unsigned kuiedit_result;
#define kuiedit_ok 0u
#define kuiedit_error 1u
#define kuiedit_alloc 2u

typedef struct kuiedit_doc kuiedit_doc;

typedef struct kuiedit_doc_options
{
    // its file's name (errors, imports beside it, sources)
    const char * name;
    // its text (UTF-8)
    const char * text;
    size_t len;
    // the canvas: a kui the document renders into (the host's, made for it,
    // with its rules and fonts; the host updates and draws it)
    kui * ui;
    // where its text's ropes and lists come from (NULL: grown from the
    // system's allocator)
    ropez_pool * pool;
    const mems_allocator * allocator;
    // its kuijs's (sources are turned on)
    kuijs_options js;
    // the editor's edits written to its file (its whole text; non-zero: it
    // failed). NULL: the host writes it (kuiedit_doc_source).
    int (*write)(void * userdata, const char * name, const char * text, size_t len);
    void * write_userdata;
    // the file whose script runs (NULL: its own): a component's file edited
    // while the page using it runs (read from its file each run: the
    // document's text written before, by write)
    const char * entry;
} kuiedit_doc_options;

// a document, parsed (its kuijs made, the script not run yet: the host can
// set it up first, its data or its functions)
KUIEDIT_EXPORT kuiedit_result kuiedit_doc_init(kuiedit_doc ** doc, const kuiedit_doc_options * options);
KUIEDIT_EXPORT void kuiedit_doc_deinit(kuiedit_doc * doc);
// its script run (kuiedit_error: it didn't parse or run; why:
// kuiedit_doc_error)
KUIEDIT_EXPORT kuiedit_result kuiedit_doc_run(kuiedit_doc * doc);

// its text (borrowed), and that text parsed (NULL: it doesn't parse; why:
// kuiedit_doc_error)
KUIEDIT_EXPORT ropez_rope kuiedit_doc_text(const kuiedit_doc * doc);
// its text as one string (what's parsed; valid until it changes)
KUIEDIT_EXPORT const char * kuiedit_doc_source(const kuiedit_doc * doc);
KUIEDIT_EXPORT const kuijs_syntax * kuiedit_doc_syntax(const kuiedit_doc * doc);
KUIEDIT_EXPORT const char * kuiedit_doc_error(const kuiedit_doc * doc);
// the kuijs it runs in
KUIEDIT_EXPORT kuijs * kuiedit_doc_js(const kuiedit_doc * doc);
// the page it runs (NULL: itself)
KUIEDIT_EXPORT const char * kuiedit_doc_entry(const kuiedit_doc * doc);
// its text's revision: another each time it changes (an edit, an undo, a
// change taken in)
KUIEDIT_EXPORT uint64_t kuiedit_doc_revision(const kuiedit_doc * doc);
// the files its run read, for a host to watch: its own first, then the .jsx
// it imports (NULL past the last)
KUIEDIT_EXPORT const char * kuiedit_doc_file(const kuiedit_doc * doc, unsigned i);

// its text replaced (the file changed outside, in another editor): the
// change one edit in its history, the text parsed and run again (hooks'
// state starts again), the selection on its node where that's still there.
// Text that doesn't parse leaves the last run on the canvas (its error:
// kuiedit_doc_error). The same text: nothing happens.
KUIEDIT_EXPORT kuiedit_result kuiedit_doc_set_text(kuiedit_doc * doc, const char * text, size_t len);
// run again, its text as it is (a file it imports changed)
KUIEDIT_EXPORT kuiedit_result kuiedit_doc_reload(kuiedit_doc * doc);

// a frame of it (kuijs_frame: the host then updates and draws the canvas's
// kui)
KUIEDIT_EXPORT kuiedit_result kuiedit_doc_frame(kuiedit_doc * doc);

/* ---- selection ---- */

// a node of the document's file, and which of what it made on the canvas
// (the component instance whose code made it, and its repeat: a map's item)
typedef struct kuiedit_selection
{
    // KUIJS_NO_NODE: nothing
    unsigned node;
    unsigned owner;
    unsigned index;
} kuiedit_selection;

KUIEDIT_EXPORT kuiedit_selection kuiedit_selected(const kuiedit_doc * doc);
KUIEDIT_EXPORT void kuiedit_select(kuiedit_doc * doc, kuiedit_selection selection);
// what's at a point on the canvas (as of its last update; 0: nothing there
// from the file, and nothing selected)
KUIEDIT_EXPORT int kuiedit_select_at(kuiedit_doc * doc, float x, float y);
// the element (or fragment) around a byte of the text, its first repeat on
// the canvas (0: none)
KUIEDIT_EXPORT int kuiedit_select_offset(kuiedit_doc * doc, size_t offset);
// the selected node's bytes in the text (0: nothing selected)
KUIEDIT_EXPORT int kuiedit_selection_range(const kuiedit_doc * doc, size_t * start, size_t * end);
// where the selected node is on the canvas: the selected repeat first, then
// the others (a map's other items); up to cap into out, all counted
KUIEDIT_EXPORT size_t kuiedit_selection_bounds(const kuiedit_doc * doc, layz_bounds * out, size_t cap);

/* ---- edits ---- */

// Edits of the selected node, as the canvas and an inspector make them: each
// changes only the bytes it must (the rest of the file as it was, its
// formatting kept), is one step of undo, and is written (the options'
// write). Text the editor can't change safely (a value that's code where a
// literal is asked for, an element inside code, not a JSX child) is refused
// with kuiedit_error, nothing changed.

// what a value is: bare (an attribute with none: true), a string, a number,
// true or false, or code (anything else, edited as code)
typedef enum kuiedit_value_enum
{
    kuiedit_value_bare = 0,
    kuiedit_value_string = 1,
    kuiedit_value_number = 2,
    kuiedit_value_bool = 3,
    kuiedit_value_code = 4,
} kuiedit_value_enum;
typedef unsigned kuiedit_value;

// an attribute or style property: its name, and its value's text (a
// string's without its quotes, as written; code's as written), into the
// document's source (valid until it changes)
typedef struct kuiedit_prop
{
    const char * name;
    size_t name_len;
    const char * value;
    size_t value_len;
    kuiedit_value kind;
} kuiedit_prop;

// where the selected component call site's component is: its file (up to
// cap bytes, 0-ended), the byte offset there of the element it makes, and
// the selected repeat's instance (that element's owner, for selecting it
// there; NULL: not wanted); 0: not a component, or not run
KUIEDIT_EXPORT int kuiedit_component(const kuiedit_doc * doc, char * file, size_t cap, size_t * offset, unsigned * instance);

// the selected element's attributes (its props, for a component's call
// site; spreads left out): up to cap into out, all counted
KUIEDIT_EXPORT size_t kuiedit_attributes(const kuiedit_doc * doc, kuiedit_prop * out, size_t cap);
// its style object's properties ({{ name: value, ... }}; up to cap, all
// counted), and whether it's one the editor can change (no style, or an
// object written out: else *editable 0)
KUIEDIT_EXPORT size_t kuiedit_styles(const kuiedit_doc * doc, kuiedit_prop * out, size_t cap, int * editable);
// its text, when it's only text (as written, trimmed; 0: it's more, or
// none's selected)
KUIEDIT_EXPORT int kuiedit_element_text(const kuiedit_doc * doc, const char ** text, size_t * len);

// an attribute set (value: NULL removes it): a string written "text" (or
// {"text"} when it needs escapes), a number, true or false, or code, as {it}
KUIEDIT_EXPORT kuiedit_result kuiedit_set_attribute(kuiedit_doc * doc, const char * name, kuiedit_value kind, const char * value);
// a style property set (value: NULL removes it): a string written "text",
// the rest as given; the style object made when there's none
KUIEDIT_EXPORT kuiedit_result kuiedit_set_style(kuiedit_doc * doc, const char * name, kuiedit_value kind, const char * value);
// its text set (an element with only text, or none)
KUIEDIT_EXPORT kuiedit_result kuiedit_set_element_text(kuiedit_doc * doc, const char * text);
// removed (with its line, when it's alone on it); nothing's selected after
KUIEDIT_EXPORT kuiedit_result kuiedit_remove(kuiedit_doc * doc);
// moved before the sibling before it (direction < 0) or after the one after
// it (> 0), whitespace between them kept
KUIEDIT_EXPORT kuiedit_result kuiedit_move(kuiedit_doc * doc, int direction);

// where kuiedit_insert puts an element: before the selection, inside it (its
// last child), or after it
enum
{
    kuiedit_before = -1,
    kuiedit_inside = 0,
    kuiedit_after = 1,
};

// jsx (an element's text) put before, inside or after the selection,
// indented like what's around it, and selected (before and after: the
// selection a JSX child)
KUIEDIT_EXPORT kuiedit_result kuiedit_insert(kuiedit_doc * doc, const char * jsx, int where);
// the selection put inside a new <tag> (indented a level more), which is
// selected
KUIEDIT_EXPORT kuiedit_result kuiedit_wrap(kuiedit_doc * doc, const char * tag);
// the selection replaced by its children (a level less indented; its
// attributes gone), the first selected
KUIEDIT_EXPORT kuiedit_result kuiedit_unwrap(kuiedit_doc * doc);

/* ---- conditions ---- */

// A JSX child shown on a condition ({cond && <X/>}, {cond ? <X/> : <Y/>}),
// forced either way in the editor's run (to design what it shows when it
// isn't): the file's left as it is.
typedef struct kuiedit_condition
{
    // its expression node, and its condition's text (into the source)
    unsigned node;
    const char * text;
    size_t len;
    // what it was in the last frame (-1: not run; 2: both, as a map's items
    // had it), and what it's forced to (-1: not)
    int value;
    int forced;
} kuiedit_condition;

// the document's conditions, in order: up to cap into out, all counted
KUIEDIT_EXPORT size_t kuiedit_conditions(const kuiedit_doc * doc, kuiedit_condition * out, size_t cap);
// one forced true (1) or false (0), or not (-1); kept through edits while
// its condition's there
KUIEDIT_EXPORT kuiedit_result kuiedit_force_condition(kuiedit_doc * doc, unsigned node, int value);

/* ---- dragging ---- */

// where a drag of the selection would drop it: into an element of the file
// (parent), before one of its children (before; KUIJS_NO_NODE: at its end),
// and a line to show it at
typedef struct kuiedit_drop
{
    unsigned parent;
    unsigned before;
    layz_bounds line;
    // the parent's place on the canvas (its repeat under the pointer)
    layz_bounds into;
} kuiedit_drop;

// the drop for a point on the canvas: into the nearest element of the file
// there that holds others (not a text's own, nor the selection or inside
// it), between its children by the pointer along their axis (a row's or a
// column's, as they're laid out); 0: none (the selection not a JSX child)
KUIEDIT_EXPORT int kuiedit_drop_at(const kuiedit_doc * doc, float x, float y, kuiedit_drop * drop);
// the selection moved there (out of its place, with its line where it's
// alone on it; in, indented as its new neighbours), selected
KUIEDIT_EXPORT kuiedit_result kuiedit_move_to(kuiedit_doc * doc, const kuiedit_drop * drop);

// the editor's own edits undone and done again (edits taken in from outside
// are the other editor's to undo)
KUIEDIT_EXPORT int kuiedit_can_undo(const kuiedit_doc * doc);
KUIEDIT_EXPORT int kuiedit_can_redo(const kuiedit_doc * doc);
KUIEDIT_EXPORT kuiedit_result kuiedit_undo(kuiedit_doc * doc);
KUIEDIT_EXPORT kuiedit_result kuiedit_redo(kuiedit_doc * doc);

#endif // KUIEDIT_H

#ifdef KUIEDIT_IMPLEMENTATION
#ifndef KUIEDIT_IMPLEMENTATION_DONE
#define KUIEDIT_IMPLEMENTATION_DONE

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct kuiedit_doc
{
    char * name;
    kui * ui;
    kuijs * js;
    ropez_pool * pool;
    // (the pool's when it made it)
    ropez_pool * own_pool;
    const mems_allocator * allocator;
    ropez_engine engine;
    // the text as one string (the tree's source), its tree, and why not
    char * source;
    size_t source_len;
    kuijs_syntax syntax;
    int parsed;
    char * error;
    kuiedit_selection selection;
    // whether its script has run (a reload then runs it again), and the next
    // undo group (text set from outside: one each)
    int ran;
    unsigned next_group;
    int (*write)(void * userdata, const char * name, const char * text, size_t len);
    void * write_userdata;
    char * entry;
    // conditions forced: where each's condition starts, and its value
    struct kuiedit__forced { size_t at; int value; } * forced;
    size_t forced_n, forced_cap;
    // the editor's own edits' undo groups: done (in order), undone (undo's
    // stack), and every group undone (the engine's set: redo's, and those a
    // new edit left behind)
    unsigned * done, * redo, * undone;
    size_t done_n, done_cap, redo_n, redo_cap, undone_n, undone_cap;
};

static char * kuiedit__strdup(const char * const s, const size_t n)
{
    char * const c = (char *)malloc(n + 1u);
    if (c == NULL) return NULL;
    memcpy(c, s, n);
    c[n] = '\0';
    return c;
}

// the text parsed again (after it changed)
static kuiedit_result kuiedit__parse(kuiedit_doc * const d)
{
    const ropez_rope text = ropez_engine_head(&d->engine);
    const size_t n = ropez_len(text);
    char * const s = (char *)malloc(n + 1u);
    if (s == NULL) return kuiedit_alloc;
    ropez_copy(text, 0, n, s);
    s[n] = '\0';
    kuijs_syntax_free(&d->syntax);
    free(d->source);
    free(d->error);
    d->error = NULL;
    d->source = s;
    d->source_len = n;
    d->parsed = kuijs_parse(s, n, d->name, &d->syntax, &d->error) == kuijs_ok;
    return kuiedit_ok;
}

KUIEDIT_EXPORT kuiedit_result kuiedit_doc_init(kuiedit_doc ** const out, const kuiedit_doc_options * const o)
{
    if (out == NULL || o == NULL || o->ui == NULL || o->name == NULL || (o->text == NULL && o->len > 0)) return kuiedit_error;
    *out = NULL;
    kuiedit_doc * const d = (kuiedit_doc *)calloc(1, sizeof(kuiedit_doc));
    if (d == NULL) return kuiedit_alloc;
    d->ui = o->ui;
    d->write = o->write;
    d->write_userdata = o->write_userdata;
    d->allocator = o->allocator != NULL ? o->allocator : &mems_system_allocator;
    d->selection.node = KUIJS_NO_NODE;
    d->name = kuiedit__strdup(o->name, strlen(o->name));
    if (o->entry != NULL) d->entry = kuiedit__strdup(o->entry, strlen(o->entry));
    kuiedit_result r = d->name != NULL ? kuiedit_ok : kuiedit_alloc;
    d->pool = o->pool;
    if (r == kuiedit_ok && d->pool == NULL)
    {
        if (ropez_pool_init_alloc(&d->own_pool, d->allocator) != ropez_ok) r = kuiedit_alloc;
        d->pool = d->own_pool;
    }
    ropez_rope text = { NULL };
    if (r == kuiedit_ok && ropez_from_utf8(d->pool, o->text != NULL ? o->text : "", o->len, &text) != ropez_ok) r = kuiedit_alloc;
    if (r == kuiedit_ok && ropez_engine_init(&d->engine, d->pool, d->allocator, text) != ropez_ok) r = kuiedit_alloc;
    if (d->pool != NULL) ropez_release(d->pool, text);
    if (r == kuiedit_ok) r = kuiedit__parse(d);
    if (r == kuiedit_ok)
    {
        kuijs_options js = o->js;
        js.sources = 1;
        if (kuijs_init(&d->js, d->ui, &js) != kuijs_ok) r = kuiedit_error;
    }
    if (r != kuiedit_ok)
    {
        kuiedit_doc_deinit(d);
        return r;
    }
    *out = d;
    return kuiedit_ok;
}

KUIEDIT_EXPORT void kuiedit_doc_deinit(kuiedit_doc * const d)
{
    if (d == NULL) return;
    if (d->js != NULL) kuijs_deinit(d->js);
    if (d->engine.allocator != NULL) ropez_engine_deinit(&d->engine);
    if (d->own_pool != NULL) ropez_pool_deinit_alloc(d->own_pool, d->allocator);
    kuijs_syntax_free(&d->syntax);
    free(d->source);
    free(d->error);
    free(d->name);
    free(d->entry);
    free(d->forced);
    free(d->done);
    free(d->redo);
    free(d->undone);
    free(d);
}

KUIEDIT_EXPORT kuiedit_result kuiedit_doc_run(kuiedit_doc * const d)
{
    if (!d->parsed) return kuiedit_error;
    // (a script that doesn't run is the document's error, not the editor's)
    // (its entry's script, from its file; else its own text)
    const kuijs_result r = d->entry != NULL ? (d->ran ? kuijs_reload(d->js) : kuijs_load(d->js, d->entry))
        : d->ran ? kuijs_reload_source(d->js, d->source) : kuijs_load_source(d->js, d->name, d->source);
    d->ran = 1;
    if (r == kuijs_ok) return kuiedit_ok;
    const char * const e = kuijs_last_error(d->js);
    free(d->error);
    d->error = kuiedit__strdup(e != NULL ? e : "error", strlen(e != NULL ? e : "error"));
    return kuiedit_error;
}

KUIEDIT_EXPORT ropez_rope kuiedit_doc_text(const kuiedit_doc * const d) { return ropez_engine_head(&d->engine); }
KUIEDIT_EXPORT const char * kuiedit_doc_source(const kuiedit_doc * const d) { return d->source; }
KUIEDIT_EXPORT const kuijs_syntax * kuiedit_doc_syntax(const kuiedit_doc * const d) { return d->parsed ? &d->syntax : NULL; }
KUIEDIT_EXPORT const char * kuiedit_doc_error(const kuiedit_doc * const d) { return d->error; }
KUIEDIT_EXPORT kuijs * kuiedit_doc_js(const kuiedit_doc * const d) { return d->js; }
KUIEDIT_EXPORT const char * kuiedit_doc_entry(const kuiedit_doc * const d) { return d->entry; }
KUIEDIT_EXPORT uint64_t kuiedit_doc_revision(const kuiedit_doc * const d) { return ropez_engine_head_rev(&d->engine); }

KUIEDIT_EXPORT const char * kuiedit_doc_file(const kuiedit_doc * const d, const unsigned i)
{
    if (i == 0) return d->name;
    // (the rest: kuijs's sources but its own)
    unsigned k = 0;
    for (unsigned f = 0;; f++)
    {
        const char * const name = kuijs_source_file(d->js, f);
        if (name == NULL) return NULL;
        if (strcmp(name, d->name) != 0 && ++k == i) return name;
    }
}

// (the innermost element or fragment holding offset, KUIJS_NO_NODE: none;
// one starting at it first)
static unsigned kuiedit__node_at(const kuiedit_doc * const d, const size_t offset)
{
    unsigned best = KUIJS_NO_NODE;
    for (unsigned i = 0; i < d->syntax.n; i++)
    {
        const kuijs_node * const n = &d->syntax.nodes[i];
        if (n->kind != kuijs_node_element && n->kind != kuijs_node_fragment) continue;
        if (offset < n->start || offset >= n->end) continue;
        if (best == KUIJS_NO_NODE || n->end - n->start < d->syntax.nodes[best].end - d->syntax.nodes[best].start) best = i;
    }
    return best;
}

KUIEDIT_EXPORT kuiedit_result kuiedit_doc_frame(kuiedit_doc * const d)
{
    return kuijs_frame(d->js) == kuijs_ok ? kuiedit_ok : kuiedit_error;
}

/* ---- selection ---- */

// the document's file's number among its kuijs's sources (KUIJS_NO_NODE:
// not compiled yet)
static unsigned kuiedit__file(const kuiedit_doc * const d)
{
    for (unsigned i = 0;; i++)
    {
        const char * const name = kuijs_source_file(d->js, i);
        if (name == NULL) return KUIJS_NO_NODE;
        if (strcmp(name, d->name) == 0) return i;
    }
}

KUIEDIT_EXPORT kuiedit_selection kuiedit_selected(const kuiedit_doc * const d) { return d->selection; }
KUIEDIT_EXPORT void kuiedit_select(kuiedit_doc * const d, const kuiedit_selection selection) { d->selection = selection; }

KUIEDIT_EXPORT int kuiedit_select_at(kuiedit_doc * const d, const float x, const float y)
{
    const unsigned file = kuiedit__file(d);
    d->selection = (kuiedit_selection){ KUIJS_NO_NODE, 0, 0 };
    if (file == KUIJS_NO_NODE) return 0;
    // the nearest element with a source (text made from strings has none),
    // then out through component instances to a call site in this file
    for (kui_el el = kui_hit(d->ui, x, y); el != 0u; el = kui_parent(d->ui, el))
    {
        kuijs_source s;
        if (!kuijs_source_of(d->js, el, &s)) continue;
        while (s.file != file)
        {
            if (!kuijs_instance_source(d->js, s.owner, &s)) return 0;
        }
        d->selection = (kuiedit_selection){ s.node, s.owner, s.index };
        return 1;
    }
    return 0;
}

KUIEDIT_EXPORT int kuiedit_select_offset(kuiedit_doc * const d, const size_t offset)
{
    d->selection = (kuiedit_selection){ KUIJS_NO_NODE, 0, 0 };
    if (!d->parsed) return 0;
    const unsigned best = kuiedit__node_at(d, offset);
    if (best == KUIJS_NO_NODE) return 0;
    d->selection.node = best;
    const unsigned file = kuiedit__file(d);
    kuijs_made first;
    if (file != KUIJS_NO_NODE && kuijs_sources_find(d->js, file, best, &first, 1) > 0)
    {
        d->selection.owner = first.source.owner;
        d->selection.index = first.source.index;
    }
    return 1;
}

KUIEDIT_EXPORT int kuiedit_selection_range(const kuiedit_doc * const d, size_t * const start, size_t * const end)
{
    if (!d->parsed || d->selection.node >= d->syntax.n) return 0;
    *start = d->syntax.nodes[d->selection.node].start;
    *end = d->syntax.nodes[d->selection.node].end;
    return 1;
}

static void kuiedit__union(layz_bounds * const a, const layz_bounds b, const int first)
{
    if (first)
    {
        *a = b;
        return;
    }
    if (b.min.x < a->min.x) a->min.x = b.min.x;
    if (b.min.y < a->min.y) a->min.y = b.min.y;
    if (b.max.x > a->max.x) a->max.x = b.max.x;
    if (b.max.y > a->max.y) a->max.y = b.max.y;
}

// where something a node made is: an element's bounds, or what an instance's
// code made, together
static layz_bounds kuiedit__made_bounds(const kuiedit_doc * const d, const kuijs_made * const m)
{
    if (m->el != 0u) return kui_bounds(d->ui, m->el);
    layz_bounds b = { { 0, 0 }, { 0, 0 } };
    const size_t n = kuijs_owned(d->js, m->instance, NULL, 0);
    kui_el * const els = (kui_el *)malloc((n + 1u) * sizeof(kui_el));
    if (els == NULL) return b;
    kuijs_owned(d->js, m->instance, els, n);
    for (size_t i = 0; i < n; i++) kuiedit__union(&b, kui_bounds(d->ui, els[i]), i == 0);
    free(els);
    return b;
}

KUIEDIT_EXPORT size_t kuiedit_selection_bounds(const kuiedit_doc * const d, layz_bounds * const out, const size_t cap)
{
    const unsigned file = kuiedit__file(d);
    if (file == KUIJS_NO_NODE || d->selection.node == KUIJS_NO_NODE) return 0;
    const size_t n = kuijs_sources_find(d->js, file, d->selection.node, NULL, 0);
    kuijs_made * const made = (kuijs_made *)malloc((n + 1u) * sizeof(kuijs_made));
    if (made == NULL) return 0;
    kuijs_sources_find(d->js, file, d->selection.node, made, n);
    // (the selected one first)
    for (size_t i = 0; i < n; i++)
    {
        if (made[i].source.owner == d->selection.owner && made[i].source.index == d->selection.index)
        {
            const kuijs_made t = made[0];
            made[0] = made[i];
            made[i] = t;
            break;
        }
    }
    for (size_t i = 0; i < n && i < cap; i++) out[i] = kuiedit__made_bounds(d, &made[i]);
    free(made);
    return n;
}

/* ---- changes ---- */

// (a document's text changed by its engine since old: the selection's node
// found again (where select tells, else its start mapped), the text parsed,
// run and written when it's the editor's own)
enum
{
    kuiedit__keep = 0,
    kuiedit__at = 1,
    kuiedit__none = 2,
};

static unsigned kuiedit__file(const kuiedit_doc * d);

// (the forced conditions given to its run again, by where they are now;
// those gone dropped)
static void kuiedit__force_again(kuiedit_doc * const d)
{
    const unsigned file = kuiedit__file(d);
    kuijs_unforce_conditions(d->js);
    size_t kept = 0;
    for (size_t i = 0; i < d->forced_n; i++)
    {
        unsigned node = KUIJS_NO_NODE, s, e;
        for (unsigned k = 0; d->parsed && k < d->syntax.n && node == KUIJS_NO_NODE; k++)
        {
            if (kuijs_syntax_condition(&d->syntax, k, &s, &e) && s == d->forced[i].at) node = k;
        }
        if (node == KUIJS_NO_NODE) continue;
        if (file != KUIJS_NO_NODE) kuijs_force_condition(d->js, file, node, d->forced[i].value);
        d->forced[kept++] = d->forced[i];
    }
    d->forced_n = kept;
}

static kuiedit_result kuiedit__changed(kuiedit_doc * const d, const ropez_rev old, const int select, const size_t select_at, const int write)
{
    const int had = select != kuiedit__none && d->parsed && d->selection.node < d->syntax.n;
    size_t at = select_at, at_end = select_at;
    // (its tag, to find it by after: where its text went, the same tag)
    char tag[64] = "";
    if (had && select == kuiedit__keep)
    {
        const kuijs_node * const n = &d->syntax.nodes[d->selection.node];
        snprintf(tag, sizeof(tag), "%.*s", (int)(n->name_end - n->name_start), d->source + n->name_start);
        ropez_delta delta;
        if (ropez_engine_delta_since(&d->engine, old, &delta) == ropez_ok)
        {
            at = ropez_delta_map(&delta, n->start, ropez_bias_after);
            at_end = ropez_delta_map(&delta, n->end, ropez_bias_before);
        }
        else at = at_end = 0;
        ropez_delta_deinit(d->pool, &delta);
    }
    // (conditions forced: where theirs went)
    if (d->forced_n > 0)
    {
        ropez_delta delta;
        const int mapped = ropez_engine_delta_since(&d->engine, old, &delta) == ropez_ok;
        for (size_t i = 0; i < d->forced_n; i++) d->forced[i].at = mapped ? ropez_delta_map(&delta, d->forced[i].at, ropez_bias_after) : (size_t)-1;
        ropez_delta_deinit(d->pool, &delta);
    }
    const kuiedit_result r = kuiedit__parse(d);
    if (r != kuiedit_ok) return r;
    kuiedit__force_again(d);
    if (!d->parsed || !had) d->selection.node = KUIJS_NO_NODE;
    else
    {
        // (its node: one with its tag most over where its text went (one
        // starting there first), else the one starting there, else the one
        // around it)
        unsigned node = KUIJS_NO_NODE, best = KUIJS_NO_NODE;
        size_t best_overlap = 0;
        const size_t tag_n = strlen(tag);
        for (unsigned i = 0; i < d->syntax.n; i++)
        {
            const kuijs_node * const n = &d->syntax.nodes[i];
            if (n->kind != kuijs_node_element && n->kind != kuijs_node_fragment) continue;
            if (n->start == at && node == KUIJS_NO_NODE) node = i;
            if (select == kuiedit__keep && n->name_end - n->name_start == tag_n && strncmp(d->source + n->name_start, tag, tag_n) == 0)
            {
                const size_t lo = n->start > at ? n->start : at, hi = n->end < at_end ? n->end : at_end;
                const size_t overlap = hi > lo ? hi - lo + (n->start == at ? 1u : 0u) : 0u;
                if (overlap > best_overlap) best = i, best_overlap = overlap;
            }
        }
        d->selection.node = best != KUIJS_NO_NODE ? best : node != KUIJS_NO_NODE ? node : kuiedit__node_at(d, at);
    }
    // (written before it runs: an entry reads it from its file)
    const int failed = write && d->write != NULL && d->write(d->write_userdata, d->name, d->source, d->source_len) != 0;
    if (d->parsed) kuiedit_doc_run(d);
    return failed ? kuiedit_error : kuiedit_ok;
}

// (bytes [start, end) of the source replaced by text)
typedef struct kuiedit__splice
{
    size_t start;
    size_t end;
    const char * text;
    size_t len;
} kuiedit__splice;

// splices (in order, apart) as one edit of the head, in group
static kuiedit_result kuiedit__splice_all(kuiedit_doc * const d, const kuiedit__splice * const s, const size_t n, const unsigned group)
{
    ropez_delta delta;
    ropez_delta_init(&delta, d->source_len, d->allocator);
    ropez_result r = ropez_ok;
    size_t at = 0;
    for (size_t i = 0; i < n && r == ropez_ok; i++)
    {
        r = ropez_delta_copy(&delta, at, s[i].start);
        ropez_rope text = { NULL };
        if (r == ropez_ok && s[i].len > 0) r = ropez_from_utf8(d->pool, s[i].text, s[i].len, &text);
        if (r == ropez_ok) r = ropez_delta_insert(&delta, text);
        ropez_release(d->pool, text);
        at = s[i].end;
    }
    if (r == ropez_ok) r = ropez_delta_copy(&delta, at, d->source_len);
    if (r == ropez_ok) r = ropez_engine_edit(&d->engine, ropez_engine_head_rev(&d->engine), &delta, group, 0);
    ropez_delta_deinit(d->pool, &delta);
    return r == ropez_ok ? kuiedit_ok : r == ropez_alloc ? kuiedit_alloc : kuiedit_error;
}

KUIEDIT_EXPORT kuiedit_result kuiedit_doc_set_text(kuiedit_doc * const d, const char * const text, const size_t len)
{
    if (d == NULL || (text == NULL && len > 0)) return kuiedit_error;
    const char * const old = d->source;
    const size_t old_len = d->source_len;
    // the change: what's between the common start and end
    size_t pre = 0, post = 0;
    while (pre < old_len && pre < len && old[pre] == text[pre]) pre++;
    if (pre == old_len && pre == len) return kuiedit_ok;
    while (post < old_len - pre && post < len - pre && old[old_len - 1u - post] == text[len - 1u - post]) post++;
    const ropez_rev rev = ropez_engine_head_rev(&d->engine);
    const kuiedit__splice s = { pre, old_len - post, text + pre, len - pre - post };
    const kuiedit_result r = kuiedit__splice_all(d, &s, 1, ++d->next_group);
    return r != kuiedit_ok ? r : kuiedit__changed(d, rev, kuiedit__keep, 0, 0);
}

KUIEDIT_EXPORT kuiedit_result kuiedit_doc_reload(kuiedit_doc * const d)
{
    return d != NULL ? kuiedit_doc_run(d) : kuiedit_error;
}

/* ---- edits ---- */

// (a string being made)
typedef struct kuiedit__str
{
    char * s;
    size_t n;
    size_t cap;
    int failed;
} kuiedit__str;

static void kuiedit__put(kuiedit__str * const b, const char * const s, const size_t n)
{
    if (b->failed) return;
    if (b->n + n + 1u > b->cap)
    {
        size_t cap = b->cap > 0 ? b->cap * 2u : 64u;
        while (cap < b->n + n + 1u) cap *= 2u;
        char * const grown = (char *)realloc(b->s, cap);
        if (grown == NULL)
        {
            b->failed = 1;
            return;
        }
        b->s = grown;
        b->cap = cap;
    }
    memcpy(b->s + b->n, s, n);
    b->n += n;
    b->s[b->n] = '\0';
}

static void kuiedit__puts(kuiedit__str * const b, const char * const s) { kuiedit__put(b, s, strlen(s)); }

static int kuiedit__space(const char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
static int kuiedit__ident(const char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '$' || c == '-' || c == ':'; }

// a JS string literal of text ("...", escaped)
static void kuiedit__js_string(kuiedit__str * const b, const char * s)
{
    kuiedit__put(b, "\"", 1);
    for (; *s != '\0'; s++)
    {
        if (*s == '"' || *s == '\\') kuiedit__put(b, "\\", 1);
        if (*s == '\n') kuiedit__puts(b, "\\n");
        else kuiedit__put(b, s, 1);
    }
    kuiedit__put(b, "\"", 1);
}

// what a value's code is (trimmed): a string, number or boolean literal, or
// code; *at, *n: a string's inside its quotes
static kuiedit_value kuiedit__classify(const char * const s, const size_t n, const char ** const at, size_t * const len)
{
    *at = s, *len = n;
    if (n >= 2 && (s[0] == '"' || s[0] == '\'') && s[n - 1u] == s[0])
    {
        for (size_t i = 1; i + 1u < n; i++)
        {
            if (s[i] == '\\') i++;
            else if (s[i] == s[0] || s[i] == '\n') return kuiedit_value_code;
        }
        *at = s + 1, *len = n - 2u;
        return kuiedit_value_string;
    }
    if ((n == 4 && strncmp(s, "true", 4) == 0) || (n == 5 && strncmp(s, "false", 5) == 0)) return kuiedit_value_bool;
    size_t i = 0;
    if (i < n && s[i] == '-') i++;
    const size_t digits = i;
    while (i < n && ((s[i] >= '0' && s[i] <= '9') || s[i] == '.')) i++;
    if (i > digits && i == n) return kuiedit_value_number;
    return kuiedit_value_code;
}

static void kuiedit__trim(const char * const src, size_t * const s, size_t * const e)
{
    while (*s < *e && kuiedit__space(src[*s])) (*s)++;
    while (*e > *s && kuiedit__space(src[*e - 1u])) (*e)--;
}

// the selected element (or fragment): its node, else NULL
static const kuijs_node * kuiedit__element(const kuiedit_doc * const d)
{
    if (!d->parsed || d->selection.node >= d->syntax.n) return NULL;
    const kuijs_node * const n = &d->syntax.nodes[d->selection.node];
    return n->kind == kuijs_node_element || n->kind == kuijs_node_fragment ? n : NULL;
}

// an attribute node as a prop
static kuiedit_prop kuiedit__attr_prop(const kuiedit_doc * const d, const kuijs_node * const a)
{
    const char * const src = d->source;
    kuiedit_prop p = { src + a->name_start, a->name_end - a->name_start, src + a->value_start, 0, kuiedit_value_bare };
    if (a->value_start == a->name_end) return p;
    const char v = src[a->value_start];
    if (v == '"' || v == '\'')
    {
        p.value = src + a->value_start + 1u;
        p.value_len = a->end - a->value_start - 2u;
        p.kind = kuiedit_value_string;
        return p;
    }
    if (v == '{')
    {
        size_t s = a->value_start + 1u, e = a->end - 1u;
        kuiedit__trim(src, &s, &e);
        p.kind = kuiedit__classify(src + s, e - s, &p.value, &p.value_len);
        return p;
    }
    // (an element as its value: code)
    p.value_len = a->end - a->value_start;
    p.kind = kuiedit_value_code;
    return p;
}

KUIEDIT_EXPORT size_t kuiedit_attributes(const kuiedit_doc * const d, kuiedit_prop * const out, const size_t cap)
{
    const kuijs_node * const n = kuiedit__element(d);
    if (n == NULL) return 0;
    size_t k = 0;
    for (unsigned c = n->first_child; c != KUIJS_NO_NODE; c = d->syntax.nodes[c].next)
    {
        const kuijs_node * const a = &d->syntax.nodes[c];
        if (a->kind == kuijs_node_spread) continue;
        if (a->kind != kuijs_node_attribute) break;
        if (k < cap) out[k] = kuiedit__attr_prop(d, a);
        k++;
    }
    return k;
}

static const kuijs_node * kuiedit__find_attr(const kuiedit_doc * const d, const kuijs_node * const n, const char * const name, const kuijs_node ** const before)
{
    const size_t len = strlen(name);
    *before = NULL;
    for (unsigned c = n->first_child; c != KUIJS_NO_NODE; c = d->syntax.nodes[c].next)
    {
        const kuijs_node * const a = &d->syntax.nodes[c];
        if (a->kind != kuijs_node_attribute && a->kind != kuijs_node_spread) break;
        if (a->kind == kuijs_node_attribute && a->name_end - a->name_start == len && strncmp(d->source + a->name_start, name, len) == 0) return a;
        *before = a;
    }
    return NULL;
}

// (whitespace before a prop or attribute at, to start another the same way:
// a newline and its indent, else a space)
static void kuiedit__sep(const kuiedit_doc * const d, const size_t at, kuiedit__str * const b)
{
    size_t s = at;
    while (s > 0 && kuiedit__space(d->source[s - 1u])) s--;
    if (memchr(d->source + s, '\n', at - s) != NULL)
    {
        const char * const nl = (const char *)memchr(d->source + s, '\n', at - s);
        kuiedit__put(b, nl, d->source + at - nl);
    }
    else kuiedit__put(b, " ", 1);
}

static kuiedit_result kuiedit__edit(kuiedit_doc * const d, const kuiedit__splice * const s, const size_t n, const int select, const size_t at)
{
    const ropez_rev rev = ropez_engine_head_rev(&d->engine);
    const unsigned group = ++d->next_group;
    const kuiedit_result r = kuiedit__splice_all(d, s, n, group);
    if (r != kuiedit_ok) return r;
    // (undo's: this, and nothing to do again)
    if (d->done_n == d->done_cap)
    {
        const size_t cap = d->done_cap > 0 ? d->done_cap * 2u : 32u;
        unsigned * const grown = (unsigned *)realloc(d->done, cap * sizeof(unsigned));
        if (grown != NULL) d->done = grown, d->done_cap = cap;
    }
    if (d->done_n < d->done_cap) d->done[d->done_n++] = group;
    d->redo_n = 0;
    return kuiedit__changed(d, rev, select, at, 1);
}

static void kuiedit__value(kuiedit__str * const b, const kuiedit_value kind, const char * const value, const int attribute)
{
    if (kind == kuiedit_value_string)
    {
        // (an attribute's plain string as "text"; else a JS string)
        if (attribute && strpbrk(value, "\"&\n") == NULL)
        {
            kuiedit__put(b, "\"", 1);
            kuiedit__puts(b, value);
            kuiedit__put(b, "\"", 1);
        }
        else
        {
            if (attribute) kuiedit__put(b, "{", 1);
            kuiedit__js_string(b, value);
            if (attribute) kuiedit__put(b, "}", 1);
        }
        return;
    }
    if (kind == kuiedit_value_bare && !attribute)
    {
        kuiedit__puts(b, "true");
        return;
    }
    if (attribute) kuiedit__put(b, "{", 1);
    kuiedit__puts(b, kind == kuiedit_value_bare ? "true" : value);
    if (attribute) kuiedit__put(b, "}", 1);
}

static int kuiedit__name_ok(const char * const name)
{
    if (name == NULL || name[0] == '\0') return 0;
    for (const char * c = name; *c != '\0'; c++) if (!kuiedit__ident(*c)) return 0;
    return 1;
}

KUIEDIT_EXPORT kuiedit_result kuiedit_set_attribute(kuiedit_doc * const d, const char * const name, const kuiedit_value kind, const char * const value)
{
    const kuijs_node * const n = kuiedit__element(d);
    if (n == NULL || n->kind != kuijs_node_element || !kuiedit__name_ok(name)) return kuiedit_error;
    const kuijs_node * before;
    const kuijs_node * const a = kuiedit__find_attr(d, n, name, &before);
    kuiedit__str b = { 0 };
    kuiedit__splice s;
    if (value == NULL)
    {
        if (a == NULL) return kuiedit_ok;
        s = (kuiedit__splice){ before != NULL ? before->end : n->name_end, a->end, "", 0 };
    }
    else if (a != NULL)
    {
        kuiedit__put(&b, "=", 1);
        kuiedit__value(&b, kind, value, 1);
        s = (kuiedit__splice){ a->value_start == a->name_end ? a->name_end : a->eq, a->end, NULL, 0 };
    }
    else
    {
        // (after the last attribute, the way it's set off)
        size_t at = n->name_end;
        for (unsigned c = n->first_child; c != KUIJS_NO_NODE; c = d->syntax.nodes[c].next)
        {
            const kuijs_node * const x = &d->syntax.nodes[c];
            if (x->kind != kuijs_node_attribute && x->kind != kuijs_node_spread) break;
            at = x->end;
            if (x->next == KUIJS_NO_NODE || (d->syntax.nodes[x->next].kind != kuijs_node_attribute && d->syntax.nodes[x->next].kind != kuijs_node_spread)) kuiedit__sep(d, x->start, &b);
        }
        if (b.n == 0) kuiedit__put(&b, " ", 1);
        kuiedit__puts(&b, name);
        kuiedit__put(&b, "=", 1);
        kuiedit__value(&b, kind, value, 1);
        s = (kuiedit__splice){ at, at, NULL, 0 };
    }
    if (b.failed) return free(b.s), kuiedit_alloc;
    s.text = b.s != NULL ? b.s : s.text;
    s.len = b.n;
    const kuiedit_result r = kuiedit__edit(d, &s, 1, kuiedit__keep, 0);
    free(b.s);
    return r;
}

/* ---- style objects ---- */

typedef struct kuiedit__objprop
{
    // its key (a name: inside its quotes), its value, and where it ends
    // with its comma (or its value's end, with none)
    size_t key_start, key_end, value_start, value_end, end;
    // code with no key: a spread, a shorthand
    int keyless;
} kuiedit__objprop;

// past a JS value from p (to a ',' or the closing '}' at its depth)
static size_t kuiedit__js_value(const char * const s, size_t p, const size_t end)
{
    int depth = 0;
    while (p < end)
    {
        const char c = s[p];
        if (c == '"' || c == '\'' || c == '`')
        {
            for (p++; p < end && s[p] != c; p++) if (s[p] == '\\') p++;
            p++;
            continue;
        }
        if (c == '/' && p + 1u < end && s[p + 1u] == '/')
        {
            while (p < end && s[p] != '\n') p++;
            continue;
        }
        if (c == '/' && p + 1u < end && s[p + 1u] == '*')
        {
            for (p += 2u; p + 1u < end && !(s[p] == '*' && s[p + 1u] == '/'); p++) { }
            p += 2u;
            continue;
        }
        if (c == '(' || c == '[' || c == '{') depth++;
        else if (c == ')' || c == ']' || c == '}')
        {
            if (depth == 0) return p;
            depth--;
        }
        else if (c == ',' && depth == 0) return p;
        p++;
    }
    return end;
}

// an object literal's properties, between [open, close] ('{' and '}'):
// count (-1: not one the editor reads)
static int kuiedit__object(const char * const s, const size_t open, const size_t close, kuiedit__objprop * const out, const int cap)
{
    int n = 0;
    size_t p = open + 1u;
    for (;;)
    {
        while (p < close && kuiedit__space(s[p])) p++;
        if (p >= close) return n;
        kuiedit__objprop o = { 0 };
        o.key_start = p;
        if (s[p] == '"' || s[p] == '\'')
        {
            const char q = s[p];
            o.key_start = ++p;
            while (p < close && s[p] != q) p++;
            o.key_end = p++;
        }
        else if (s[p] == '.' || s[p] == '[') o.keyless = 1;
        else
        {
            while (p < close && kuiedit__ident(s[p]) && s[p] != ':') p++;
            o.key_end = p;
            if (o.key_end == o.key_start) return -1;
        }
        size_t q = p;
        while (q < close && kuiedit__space(s[q])) q++;
        if (!o.keyless && q < close && s[q] == ':')
        {
            q++;
            while (q < close && kuiedit__space(s[q])) q++;
            o.value_start = q;
        }
        else
        {
            // (a shorthand or spread: all of it code)
            o.keyless = 1;
            o.value_start = o.key_start - (s[o.key_start - 1u] == '"' || s[o.key_start - 1u] == '\'' ? 1u : 0u);
        }
        size_t e = kuiedit__js_value(s, o.value_start, close);
        o.end = e;
        while (e > o.value_start && kuiedit__space(s[e - 1u])) e--;
        o.value_end = e;
        if (o.end < close && s[o.end] == ',') o.end++;
        if (n < cap) out[n] = o;
        n++;
        if (o.end >= close || s[o.end - 1u] != ',') return n;
        p = o.end;
    }
}

// the selected element's style object: its attribute, and its braces (0: none
// or not an object)
static int kuiedit__style(const kuiedit_doc * const d, const kuijs_node ** const attr, size_t * const open, size_t * const close)
{
    const kuijs_node * const n = kuiedit__element(d);
    if (n == NULL) return 0;
    const kuijs_node * before;
    *attr = kuiedit__find_attr(d, n, "style", &before);
    if (*attr == NULL || d->source[(*attr)->value_start] != '{') return 0;
    size_t s = (*attr)->value_start + 1u, e = (*attr)->end - 1u;
    kuiedit__trim(d->source, &s, &e);
    if (e - s < 2u || d->source[s] != '{' || d->source[e - 1u] != '}') return 0;
    // (the braces match: the object's the whole value; its values to its '}')
    size_t p = s + 1u;
    for (;;)
    {
        p = kuiedit__js_value(d->source, p, e);
        if (p < e && d->source[p] == ',') p++;
        else break;
    }
    if (p != e - 1u) return 0;
    *open = s, *close = e - 1u;
    return 1;
}

#define KUIEDIT__PROPS 256

KUIEDIT_EXPORT size_t kuiedit_styles(const kuiedit_doc * const d, kuiedit_prop * const out, const size_t cap, int * const editable)
{
    const kuijs_node * attr = NULL;
    size_t open, close;
    *editable = kuiedit__element(d) != NULL && kuiedit__element(d)->kind == kuijs_node_element;
    if (!kuiedit__style(d, &attr, &open, &close))
    {
        if (attr != NULL) *editable = 0;
        return 0;
    }
    kuiedit__objprop props[KUIEDIT__PROPS];
    const int n = kuiedit__object(d->source, open, close, props, KUIEDIT__PROPS);
    if (n < 0 || n > KUIEDIT__PROPS)
    {
        *editable = 0;
        return 0;
    }
    size_t k = 0;
    for (int i = 0; i < n; i++)
    {
        const kuiedit__objprop * const o = &props[i];
        kuiedit_prop p = { d->source + o->key_start, o->keyless ? 0 : o->key_end - o->key_start, NULL, 0, kuiedit_value_code };
        p.kind = kuiedit__classify(d->source + o->value_start, o->value_end - o->value_start, &p.value, &p.value_len);
        if (o->keyless) p.kind = kuiedit_value_code;
        if (k < cap) out[k] = p;
        k++;
    }
    return k;
}

KUIEDIT_EXPORT kuiedit_result kuiedit_set_style(kuiedit_doc * const d, const char * const name, const kuiedit_value kind, const char * const value)
{
    const kuijs_node * const n = kuiedit__element(d);
    if (n == NULL || n->kind != kuijs_node_element || !kuiedit__name_ok(name)) return kuiedit_error;
    const kuijs_node * attr = NULL;
    size_t open, close;
    kuiedit__str b = { 0 };
    if (!kuiedit__style(d, &attr, &open, &close))
    {
        if (attr != NULL) return kuiedit_error;
        if (value == NULL) return kuiedit_ok;
        // (a style object made)
        kuiedit__puts(&b, "{ ");
        kuiedit__puts(&b, name);
        kuiedit__puts(&b, ": ");
        kuiedit__value(&b, kind, value, 0);
        kuiedit__puts(&b, " }");
        const kuiedit_result r = b.failed ? kuiedit_alloc : kuiedit_set_attribute(d, "style", kuiedit_value_code, b.s);
        free(b.s);
        return r;
    }
    kuiedit__objprop props[KUIEDIT__PROPS];
    const int count = kuiedit__object(d->source, open, close, props, KUIEDIT__PROPS);
    if (count < 0 || count > KUIEDIT__PROPS) return kuiedit_error;
    const size_t len = strlen(name);
    int i = 0;
    while (i < count && (props[i].keyless || props[i].key_end - props[i].key_start != len || strncmp(d->source + props[i].key_start, name, len) != 0)) i++;
    kuiedit__splice s;
    if (value == NULL)
    {
        if (i == count) return kuiedit_ok;
        // (the last one gone: the style with it)
        if (count == 1) return kuiedit_set_attribute(d, "style", kuiedit_value_bare, NULL);
        const size_t key = props[i].key_start - (d->source[props[i].key_start - 1u] == '"' || d->source[props[i].key_start - 1u] == '\'' ? 1u : 0u);
        s = i > 0 ? (kuiedit__splice){ props[i - 1].value_end, props[i].value_end, "", 0 } : (kuiedit__splice){ key, props[1].key_start - (d->source[props[1].key_start - 1u] == '"' || d->source[props[1].key_start - 1u] == '\'' ? 1u : 0u), "", 0 };
        return kuiedit__edit(d, &s, 1, kuiedit__keep, 0);
    }
    if (i < count)
    {
        kuiedit__value(&b, kind, value, 0);
        s = (kuiedit__splice){ props[i].value_start, props[i].value_end, NULL, 0 };
    }
    else if (count == 0)
    {
        kuiedit__put(&b, " ", 1);
        kuiedit__puts(&b, name);
        kuiedit__puts(&b, ": ");
        kuiedit__value(&b, kind, value, 0);
        kuiedit__put(&b, " ", 1);
        s = (kuiedit__splice){ open + 1u, close, NULL, 0 };
    }
    else
    {
        // (after the last, set off as it is, a trailing comma kept)
        const kuiedit__objprop * const last = &props[count - 1];
        const int comma = d->source[last->end - 1u] == ',';
        if (!comma) kuiedit__put(&b, ",", 1);
        kuiedit__sep(d, last->key_start - (d->source[last->key_start - 1u] == '"' || d->source[last->key_start - 1u] == '\'' ? 1u : 0u), &b);
        kuiedit__puts(&b, name);
        kuiedit__puts(&b, ": ");
        kuiedit__value(&b, kind, value, 0);
        if (comma) kuiedit__put(&b, ",", 1);
        const size_t at = comma ? last->end : last->value_end;
        s = (kuiedit__splice){ at, at, NULL, 0 };
    }
    if (b.failed) return free(b.s), kuiedit_alloc;
    s.text = b.s, s.len = b.n;
    const kuiedit_result r = kuiedit__edit(d, &s, 1, kuiedit__keep, 0);
    free(b.s);
    return r;
}

/* ---- text, removing, moving ---- */

// (an element's children all text: their bytes, trimmed)
static int kuiedit__text_of(const kuiedit_doc * const d, const kuijs_node * const n, size_t * const s, size_t * const e)
{
    for (unsigned c = n->first_child; c != KUIJS_NO_NODE; c = d->syntax.nodes[c].next)
    {
        const unsigned k = d->syntax.nodes[c].kind;
        if (k != kuijs_node_attribute && k != kuijs_node_spread && k != kuijs_node_text) return 0;
    }
    *s = n->open_end, *e = n->close_start;
    kuiedit__trim(d->source, s, e);
    return 1;
}

KUIEDIT_EXPORT int kuiedit_element_text(const kuiedit_doc * const d, const char ** const text, size_t * const len)
{
    const kuijs_node * const n = kuiedit__element(d);
    size_t s, e;
    if (n == NULL || !kuiedit__text_of(d, n, &s, &e)) return 0;
    *text = d->source + s, *len = e - s;
    return 1;
}

KUIEDIT_EXPORT kuiedit_result kuiedit_set_element_text(kuiedit_doc * const d, const char * const text)
{
    const kuijs_node * const n = kuiedit__element(d);
    size_t s, e;
    if (n == NULL || text == NULL || !kuiedit__text_of(d, n, &s, &e)) return kuiedit_error;
    // (JSX text: its specials as entities)
    kuiedit__str b = { 0 };
    const int closing = (n->flags & kuijs_node_self_closing) != 0;
    if (closing) kuiedit__put(&b, ">", 1);
    for (const char * c = text; *c != '\0'; c++)
    {
        switch (*c)
        {
        case '&': kuiedit__puts(&b, "&amp;"); break;
        case '<': kuiedit__puts(&b, "&lt;"); break;
        case '>': kuiedit__puts(&b, "&gt;"); break;
        case '{': kuiedit__puts(&b, "&lbrace;"); break;
        case '}': kuiedit__puts(&b, "&rbrace;"); break;
        default: kuiedit__put(&b, c, 1);
        }
    }
    kuiedit__splice sp = { s, e, NULL, 0 };
    if (closing)
    {
        // (<x/> opened up: <x>text</x>)
        kuiedit__puts(&b, "</");
        kuiedit__put(&b, d->source + n->name_start, n->name_end - n->name_start);
        kuiedit__put(&b, ">", 1);
        size_t slash = n->open_end - 2u;
        while (slash > n->name_end && kuiedit__space(d->source[slash - 1u])) slash--;
        sp = (kuiedit__splice){ slash, n->open_end, NULL, 0 };
    }
    if (b.failed) return free(b.s), kuiedit_alloc;
    sp.text = b.s != NULL ? b.s : "", sp.len = b.n;
    const kuiedit_result r = kuiedit__edit(d, &sp, 1, kuiedit__keep, 0);
    free(b.s);
    return r;
}

// (the selected node's a JSX child: its parent an element or fragment)
static const kuijs_node * kuiedit__child(const kuiedit_doc * const d)
{
    const kuijs_node * const n = kuiedit__element(d);
    if (n == NULL || n->parent == KUIJS_NO_NODE) return NULL;
    const unsigned k = d->syntax.nodes[n->parent].kind;
    return k == kuijs_node_element || k == kuijs_node_fragment ? n : NULL;
}

static int kuiedit__blank(const kuiedit_doc * const d, const kuijs_node * const t)
{
    for (unsigned i = t->start; i < t->end; i++) if (!kuiedit__space(d->source[i])) return 0;
    return 1;
}

KUIEDIT_EXPORT kuiedit_result kuiedit_remove(kuiedit_doc * const d)
{
    const kuijs_node * const n = kuiedit__child(d);
    if (n == NULL) return kuiedit_error;
    const char * const src = d->source;
    size_t s = n->start, e = n->end;
    // (alone on its lines: the lines too)
    size_t ls = s, le = e;
    while (ls > 0 && (src[ls - 1u] == ' ' || src[ls - 1u] == '\t')) ls--;
    while (le < d->source_len && (src[le] == ' ' || src[le] == '\t' || src[le] == '\r')) le++;
    if ((ls == 0 || src[ls - 1u] == '\n') && le < d->source_len && src[le] == '\n') s = ls, e = le + 1u;
    const kuiedit__splice sp = { s, e, "", 0 };
    return kuiedit__edit(d, &sp, 1, kuiedit__none, 0);
}

KUIEDIT_EXPORT kuiedit_result kuiedit_move(kuiedit_doc * const d, const int direction)
{
    const kuijs_node * const n = kuiedit__child(d);
    if (n == NULL || direction == 0) return kuiedit_error;
    // (its neighbour: the nearest child not blank text)
    const kuijs_node * other = NULL;
    for (unsigned c = d->syntax.nodes[n->parent].first_child; c != KUIJS_NO_NODE; c = d->syntax.nodes[c].next)
    {
        const kuijs_node * const x = &d->syntax.nodes[c];
        if (x->kind == kuijs_node_attribute || x->kind == kuijs_node_spread || (x->kind == kuijs_node_text && kuiedit__blank(d, x))) continue;
        if (x == n)
        {
            if (direction < 0) break;
            other = NULL;
            for (unsigned k = x->next; k != KUIJS_NO_NODE; k = d->syntax.nodes[k].next)
            {
                const kuijs_node * const y = &d->syntax.nodes[k];
                if (y->kind == kuijs_node_text && kuiedit__blank(d, y)) continue;
                other = y;
                break;
            }
            break;
        }
        other = x;
    }
    if (other == NULL || other->kind == kuijs_node_text) return kuiedit_error;
    const kuijs_node * const a = direction < 0 ? other : n, * const b = direction < 0 ? n : other;
    // (their texts swapped; it starts where the first did, or as far in as
    // the other's longer)
    char * const ta = kuiedit__strdup(d->source + a->start, a->end - a->start);
    char * const tb = kuiedit__strdup(d->source + b->start, b->end - b->start);
    if (ta == NULL || tb == NULL) return free(ta), free(tb), kuiedit_alloc;
    const kuiedit__splice sp[2] = { { a->start, a->end, tb, b->end - b->start }, { b->start, b->end, ta, a->end - a->start } };
    const size_t at = direction < 0 ? a->start : b->start + (b->end - b->start) - (a->end - a->start);
    const kuiedit_result r = kuiedit__edit(d, sp, 2, kuiedit__at, at);
    free(ta);
    free(tb);
    return r;
}

/* ---- conditions ---- */

KUIEDIT_EXPORT size_t kuiedit_conditions(const kuiedit_doc * const d, kuiedit_condition * const out, const size_t cap)
{
    if (!d->parsed) return 0;
    const unsigned file = kuiedit__file(d);
    size_t n = 0;
    for (unsigned i = 0; i < d->syntax.n; i++)
    {
        unsigned s, e;
        if (!kuijs_syntax_condition(&d->syntax, i, &s, &e)) continue;
        if (n < cap)
        {
            int forced = -1;
            for (size_t k = 0; k < d->forced_n; k++) if (d->forced[k].at == s) forced = d->forced[k].value;
            out[n] = (kuiedit_condition){ i, d->source + s, e - s, file != KUIJS_NO_NODE ? kuijs_condition(d->js, file, i) : -1, forced };
        }
        n++;
    }
    return n;
}

KUIEDIT_EXPORT kuiedit_result kuiedit_force_condition(kuiedit_doc * const d, const unsigned node, const int value)
{
    unsigned s, e;
    if (!d->parsed || !kuijs_syntax_condition(&d->syntax, node, &s, &e)) return kuiedit_error;
    size_t i = 0;
    while (i < d->forced_n && d->forced[i].at != s) i++;
    if (value < 0)
    {
        if (i < d->forced_n) d->forced[i] = d->forced[--d->forced_n];
    }
    else
    {
        if (i == d->forced_n)
        {
            if (d->forced_n == d->forced_cap)
            {
                const size_t cap = d->forced_cap > 0 ? d->forced_cap * 2u : 8u;
                struct kuiedit__forced * const grown = (struct kuiedit__forced *)realloc(d->forced, cap * sizeof(*grown));
                if (grown == NULL) return kuiedit_alloc;
                d->forced = grown, d->forced_cap = cap;
            }
            d->forced_n++;
        }
        d->forced[i] = (struct kuiedit__forced){ s, value != 0 };
    }
    kuiedit__force_again(d);
    return kuiedit_ok;
}

/* ---- components ---- */

KUIEDIT_EXPORT int kuiedit_component(const kuiedit_doc * const d, char * const file, const size_t cap, size_t * const offset, unsigned * const instance_out)
{
    const kuijs_node * const n = kuiedit__element(d);
    const unsigned f = kuiedit__file(d);
    if (n == NULL || n->kind != kuijs_node_element || f == KUIJS_NO_NODE || cap == 0) return 0;
    // its instance: the selected repeat's, else the first
    const size_t count = kuijs_sources_find(d->js, f, d->selection.node, NULL, 0);
    kuijs_made * const made = (kuijs_made *)malloc((count + 1u) * sizeof(kuijs_made));
    if (made == NULL) return 0;
    kuijs_sources_find(d->js, f, d->selection.node, made, count);
    unsigned instance = 0;
    for (size_t i = 0; i < count; i++)
    {
        if (made[i].el != 0u) continue;
        if (instance == 0u || (made[i].source.owner == d->selection.owner && made[i].source.index == d->selection.index)) instance = made[i].instance;
    }
    free(made);
    if (instance == 0u) return 0;
    // what its code made, the outermost: its parent not made by it
    const size_t k = kuijs_owned(d->js, instance, NULL, 0);
    kui_el * const els = (kui_el *)malloc((k + 1u) * sizeof(kui_el));
    if (els == NULL) return 0;
    kuijs_owned(d->js, instance, els, k);
    kui_el root = 0u;
    for (size_t i = 0; i < k && root == 0u; i++)
    {
        const kui_el parent = kui_parent(d->ui, els[i]);
        int inside = 0;
        for (size_t j = 0; j < k && !inside; j++) inside = els[j] == parent;
        if (!inside) root = els[i];
    }
    free(els);
    kuijs_source s;
    if (root == 0u || !kuijs_source_of(d->js, root, &s)) return 0;
    if (instance_out != NULL) *instance_out = instance;
    const char * const name = kuijs_source_file(d->js, s.file);
    if (name == NULL || strlen(name) >= cap) return 0;
    memcpy(file, name, strlen(name) + 1u);
    // (its node's start: here, or in its file parsed)
    if (s.file == f)
    {
        *offset = d->syntax.nodes[s.node].start;
        return 1;
    }
    FILE * const fp = fopen(name, "rb");
    if (fp == NULL) return 0;
    fseek(fp, 0, SEEK_END);
    const long len = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    char * const text = len >= 0 ? (char *)malloc((size_t)len + 1u) : NULL;
    const int read = text != NULL && fread(text, 1, (size_t)len, fp) == (size_t)len;
    fclose(fp);
    kuijs_syntax tree;
    int found = 0;
    if (read && kuijs_parse(text, (size_t)len, name, &tree, NULL) == kuijs_ok && s.node < tree.n)
    {
        *offset = tree.nodes[s.node].start;
        found = 1;
    }
    if (read) kuijs_syntax_free(&tree);
    free(text);
    return found;
}

/* ---- inserting, wrapping, unwrapping ---- */

// (where a byte's line starts, and its whitespace there)
static size_t kuiedit__line_start(const char * const s, size_t at)
{
    while (at > 0 && s[at - 1u] != '\n') at--;
    return at;
}

// whether a node's alone on its lines: only blanks before it on its first
// line and after it on its last; its first line's indent
static int kuiedit__alone(const kuiedit_doc * const d, const size_t start, const size_t end, size_t * const ls, size_t * const indent_n)
{
    const char * const s = d->source;
    *ls = kuiedit__line_start(s, start);
    for (size_t i = *ls; i < start; i++) if (s[i] != ' ' && s[i] != '\t') return 0;
    *indent_n = start - *ls;
    size_t e = end;
    while (e < d->source_len && (s[e] == ' ' || s[e] == '\t' || s[e] == '\r')) e++;
    return e >= d->source_len || s[e] == '\n';
}

// (the file's indent step: a tab where its indents are tabs, else the
// difference between a parent's indent and its children's, else 2 spaces)
static void kuiedit__unit(const kuiedit_doc * const d, const kuijs_node * const n, kuiedit__str * const b)
{
    const char * const s = d->source;
    size_t ls, in;
    const int alone = kuiedit__alone(d, n->start, n->end, &ls, &in);
    if (alone && in > 0 && s[ls] == '\t')
    {
        kuiedit__put(b, "\t", 1);
        return;
    }
    for (unsigned c = n->first_child; c != KUIJS_NO_NODE && alone; c = d->syntax.nodes[c].next)
    {
        const kuijs_node * const x = &d->syntax.nodes[c];
        size_t cls, cin;
        if ((x->kind == kuijs_node_element || x->kind == kuijs_node_fragment) && kuiedit__alone(d, x->start, x->end, &cls, &cin) && cin > in)
        {
            kuiedit__put(b, s + cls + in, cin - in);
            return;
        }
    }
    kuiedit__puts(b, "  ");
}

// text with its lines after the first indented by indent
static void kuiedit__indented(kuiedit__str * const b, const char * const text, const size_t n, const char * const indent, const size_t indent_n)
{
    for (size_t i = 0; i < n; i++)
    {
        kuiedit__put(b, text + i, 1);
        if (text[i] == '\n' && i + 1u < n && text[i + 1u] != '\n') kuiedit__put(b, indent, indent_n);
    }
}

// (jsx put before, inside or after n: the splice (its text in b) and where
// it starts after)
static void kuiedit__insertion(const kuiedit_doc * const d, const kuijs_node * const n, const int where, const char * const jsx, const size_t jsx_n,
    kuiedit__str * const out, kuiedit__splice * const out_sp, size_t * const out_at)
{
    const char * const s = d->source;
    kuiedit__str b = { 0 };
    size_t ls, in, at, select_at;
    kuiedit__splice sp;
    const int alone = kuiedit__alone(d, n->start, n->end, &ls, &in);
    if (where != kuiedit_inside)
    {
        if (alone)
        {
            // (a line of its own, indented as it is)
            if (where < 0)
            {
                kuiedit__put(&b, s + ls, in);
                kuiedit__indented(&b, jsx, jsx_n, s + ls, in);
                kuiedit__put(&b, "\n", 1);
                at = ls, select_at = ls + in;
            }
            else
            {
                kuiedit__put(&b, "\n", 1);
                kuiedit__put(&b, s + ls, in);
                kuiedit__indented(&b, jsx, jsx_n, s + ls, in);
                at = n->end, select_at = n->end + 1u + in;
            }
        }
        else
        {
            kuiedit__put(&b, jsx, jsx_n);
            at = where < 0 ? n->start : n->end;
            select_at = at;
        }
        sp = (kuiedit__splice){ at, at, NULL, 0 };
    }
    else
    {
        // its children's indent: its own and a step, where it's on its lines
        kuiedit__str child = { 0 };
        if (alone)
        {
            kuiedit__put(&child, s + ls, in);
            kuiedit__unit(d, n, &child);
        }
        if (n->flags & kuijs_node_self_closing)
        {
            // (<x/> opened up around it)
            size_t slash = n->open_end - 2u;
            while (slash > n->name_end && kuiedit__space(s[slash - 1u])) slash--;
            kuiedit__put(&b, ">", 1);
            if (alone) kuiedit__put(&b, "\n", 1), kuiedit__put(&b, child.s, child.n);
            select_at = slash + b.n;
            kuiedit__indented(&b, jsx, jsx_n, child.s != NULL ? child.s : "", child.n);
            if (alone) kuiedit__put(&b, "\n", 1), kuiedit__put(&b, s + ls, in);
            kuiedit__puts(&b, "</");
            kuiedit__put(&b, s + n->name_start, n->name_end - n->name_start);
            kuiedit__put(&b, ">", 1);
            sp = (kuiedit__splice){ slash, n->open_end, NULL, 0 };
        }
        else
        {
            const size_t cls = kuiedit__line_start(s, n->close_start);
            int close_alone = alone && cls > n->open_end;
            for (size_t i = cls; i < n->close_start && close_alone; i++) if (s[i] != ' ' && s[i] != '\t') close_alone = 0;
            if (close_alone)
            {
                // (a line before its closing tag's)
                kuiedit__put(&b, child.s, child.n);
                kuiedit__indented(&b, jsx, jsx_n, child.s, child.n);
                kuiedit__put(&b, "\n", 1);
                at = cls, select_at = cls + child.n;
            }
            else
            {
                kuiedit__put(&b, jsx, jsx_n);
                at = n->close_start, select_at = at;
            }
            sp = (kuiedit__splice){ at, at, NULL, 0 };
        }
        free(child.s);
    }
    *out = b, *out_sp = sp, *out_at = select_at;
}

KUIEDIT_EXPORT kuiedit_result kuiedit_insert(kuiedit_doc * const d, const char * const jsx, const int where)
{
    const kuijs_node * const n = where == kuiedit_inside ? kuiedit__element(d) : kuiedit__child(d);
    if (n == NULL || jsx == NULL || jsx[0] == '\0') return kuiedit_error;
    kuiedit__str b;
    kuiedit__splice sp;
    size_t select_at;
    kuiedit__insertion(d, n, where, jsx, strlen(jsx), &b, &sp, &select_at);
    if (b.failed) return free(b.s), kuiedit_alloc;
    sp.text = b.s, sp.len = b.n;
    const kuiedit_result r = kuiedit__edit(d, &sp, 1, kuiedit__at, select_at);
    free(b.s);
    return r;
}

KUIEDIT_EXPORT kuiedit_result kuiedit_wrap(kuiedit_doc * const d, const char * const tag)
{
    const kuijs_node * const n = kuiedit__element(d);
    if (n == NULL || !kuiedit__name_ok(tag)) return kuiedit_error;
    const char * const s = d->source;
    size_t ls, in;
    kuiedit__str b = { 0 }, unit = { 0 };
    kuiedit__put(&b, "<", 1);
    kuiedit__puts(&b, tag);
    kuiedit__put(&b, ">", 1);
    if (kuiedit__alone(d, n->start, n->end, &ls, &in))
    {
        // (its lines a step in, between the new tags' lines)
        kuiedit__unit(d, d->syntax.nodes[n->parent].kind == kuijs_node_code ? n : &d->syntax.nodes[n->parent], &unit);
        kuiedit__put(&b, "\n", 1);
        kuiedit__put(&b, s + ls, in);
        kuiedit__put(&b, unit.s, unit.n);
        kuiedit__indented(&b, s + n->start, n->end - n->start, unit.s, unit.n);
        kuiedit__put(&b, "\n", 1);
        kuiedit__put(&b, s + ls, in);
    }
    else kuiedit__put(&b, s + n->start, n->end - n->start);
    kuiedit__puts(&b, "</");
    kuiedit__puts(&b, tag);
    kuiedit__put(&b, ">", 1);
    free(unit.s);
    if (b.failed) return free(b.s), kuiedit_alloc;
    const kuiedit__splice sp = { n->start, n->end, b.s, b.n };
    const kuiedit_result r = kuiedit__edit(d, &sp, 1, kuiedit__at, n->start);
    free(b.s);
    return r;
}

KUIEDIT_EXPORT kuiedit_result kuiedit_unwrap(kuiedit_doc * const d)
{
    const kuijs_node * const n = kuiedit__child(d);
    if (n == NULL) return kuiedit_error;
    const char * const s = d->source;
    if (n->flags & kuijs_node_self_closing) return kuiedit_remove(d);
    size_t ls, in;
    kuiedit__str b = { 0 }, unit = { 0 };
    size_t from = n->start, to = n->end, first = 0;
    size_t cs = n->open_end, ce = n->close_start;
    if (kuiedit__alone(d, n->start, n->end, &ls, &in) && memchr(s + cs, '\n', ce - cs) != NULL)
    {
        // (its children's lines, a step out, in place of its own)
        kuiedit__unit(d, n, &unit);
        while (cs < ce && s[cs] != '\n') cs++;
        if (cs < ce) cs++;
        ce = kuiedit__line_start(s, ce);
        from = ls, to = n->end;
        while (to < d->source_len && s[to] != '\n') to++;
        if (to < d->source_len) to++;
        for (size_t i = cs; i < ce;)
        {
            size_t le = i;
            while (le < ce && s[le] != '\n') le++;
            // (each line less its step, where it has it)
            size_t skip = 0;
            while (skip < unit.n && i + skip < le && s[i + skip] == unit.s[skip]) skip++;
            kuiedit__put(&b, s + i + skip, le - i - skip);
            if (le < ce) kuiedit__put(&b, "\n", 1);
            i = le + 1u;
        }
        if (b.n > 0 && b.s[b.n - 1u] != '\n') kuiedit__put(&b, "\n", 1);
    }
    else
    {
        size_t a = cs, e = ce;
        kuiedit__trim(s, &a, &e);
        kuiedit__put(&b, s + a, e - a);
    }
    free(unit.s);
    if (b.failed) return free(b.s), kuiedit_alloc;
    while (first < b.n && kuiedit__space(b.s[first])) first++;
    const kuiedit__splice sp = { from, to, b.s != NULL ? b.s : "", b.n };
    const int any = first < b.n;
    const kuiedit_result r = kuiedit__edit(d, &sp, 1, any ? kuiedit__at : kuiedit__none, from + first);
    free(b.s);
    return r;
}

/* ---- dragging ---- */

// (tags that hold text, not other elements: a drop goes to their parent)
static int kuiedit__holds_text(const char * const name, const size_t n)
{
    static const char * const tags[] = { "text", "button", "input", "textarea", "option", "select", "span", "b", "strong", "i", "em", "u", "s" };
    for (size_t i = 0; i < sizeof(tags) / sizeof(tags[0]); i++) if (strlen(tags[i]) == n && strncmp(tags[i], name, n) == 0) return 1;
    return 0;
}

// (a node inside another, or it)
static int kuiedit__within(const kuiedit_doc * const d, unsigned node, const unsigned in)
{
    for (; node != KUIJS_NO_NODE; node = d->syntax.nodes[node].parent) if (node == in) return 1;
    return 0;
}

// (the direct JSX child of parent holding node: an element or expression)
static unsigned kuiedit__child_of(const kuiedit_doc * const d, unsigned node, const unsigned parent)
{
    while (node != KUIJS_NO_NODE && d->syntax.nodes[node].parent != parent) node = d->syntax.nodes[node].parent;
    return node;
}

KUIEDIT_EXPORT int kuiedit_drop_at(const kuiedit_doc * const d, const float x, const float y, kuiedit_drop * const drop)
{
    const kuijs_node * const sel = kuiedit__child(d);
    const unsigned file = kuiedit__file(d);
    if (sel == NULL || file == KUIJS_NO_NODE) return 0;
    const unsigned dragged = d->selection.node;
    // the container: out from what's under the pointer, to an element of the
    // file that holds others and isn't the dragged one's
    kui_el box = 0u;
    kuijs_source bs;
    for (kui_el el = kui_hit(d->ui, x, y); el != 0u; el = kui_parent(d->ui, el))
    {
        kuijs_source s;
        if (!kuijs_source_of(d->js, el, &s) || s.file != file || s.node >= d->syntax.n) continue;
        const kuijs_node * const n = &d->syntax.nodes[s.node];
        if (n->kind != kuijs_node_element || kuiedit__within(d, s.node, dragged)) continue;
        if (kuiedit__holds_text(d->source + n->name_start, n->name_end - n->name_start)) continue;
        // (a component's call site: its children are its own business)
        if (d->source[n->name_start] >= 'A' && d->source[n->name_start] <= 'Z') continue;
        box = el, bs = s;
        break;
    }
    if (box == 0u) return 0;
    const layz_bounds into = kui_bounds(d->ui, box);
    // its children on the canvas, and their axis: a row where the first two
    // sit side by side
    kui_el kids[256];
    unsigned owners[256];
    size_t n = 0;
    for (kui_el c = kui_first_child(d->ui, box); c != 0u; c = kui_next_sibling(d->ui, c))
    {
        // (kui's children of box, in order, with a source in this file)
        kuijs_source s;
        if (n < 256 && kuijs_source_of(d->js, c, &s) && s.file == file && s.node < d->syntax.n)
        {
            const unsigned owner = kuiedit__child_of(d, s.node, bs.node);
            if (owner != KUIJS_NO_NODE) kids[n] = c, owners[n++] = owner;
        }
    }
    int row = 0;
    if (n >= 2)
    {
        const layz_bounds a = kui_bounds(d->ui, kids[0]), b = kui_bounds(d->ui, kids[1]);
        row = fabsf((a.min.x + a.max.x) - (b.min.x + b.max.x)) > fabsf((a.min.y + a.max.y) - (b.min.y + b.max.y));
    }
    // before the first whose middle is past the pointer
    drop->parent = bs.node;
    drop->before = KUIJS_NO_NODE;
    drop->into = into;
    size_t i = 0;
    for (; i < n; i++)
    {
        const layz_bounds b = kui_bounds(d->ui, kids[i]);
        if ((row ? x < (b.min.x + b.max.x) / 2 : y < (b.min.y + b.max.y) / 2)) break;
    }
    // (the line: at that child's leading edge, or past the last, or inside
    // an empty one's top)
    const float w = 2.0f;
    if (i < n)
    {
        drop->before = owners[i];
        const layz_bounds b = kui_bounds(d->ui, kids[i]);
        drop->line = row ? (layz_bounds){ { b.min.x - w, b.min.y }, { b.min.x, b.max.y } } : (layz_bounds){ { b.min.x, b.min.y - w }, { b.max.x, b.min.y } };
    }
    else if (n > 0)
    {
        const layz_bounds b = kui_bounds(d->ui, kids[n - 1]);
        drop->line = row ? (layz_bounds){ { b.max.x, b.min.y }, { b.max.x + w, b.max.y } } : (layz_bounds){ { b.min.x, b.max.y }, { b.max.x, b.max.y + w } };
    }
    else drop->line = (layz_bounds){ { into.min.x + 4.0f, into.min.y + 4.0f }, { into.max.x - 4.0f, into.min.y + 4.0f + w } };
    return 1;
}

KUIEDIT_EXPORT kuiedit_result kuiedit_move_to(kuiedit_doc * const d, const kuiedit_drop * const drop)
{
    const kuijs_node * const n = kuiedit__child(d);
    if (n == NULL || drop == NULL || drop->parent >= d->syntax.n) return kuiedit_error;
    const unsigned node = d->selection.node;
    if (kuiedit__within(d, drop->parent, node)) return kuiedit_error;
    // (where it is: before itself or the sibling after it, or at the end
    // when it's last: nothing to do)
    if (drop->parent == n->parent)
    {
        unsigned next = n->next;
        while (next != KUIJS_NO_NODE && d->syntax.nodes[next].kind == kuijs_node_text && kuiedit__blank(d, &d->syntax.nodes[next])) next = d->syntax.nodes[next].next;
        if (drop->before == node || drop->before == next) return kuiedit_ok;
    }
    const char * const s = d->source;
    // its text, its later lines less its indent
    size_t ls, in;
    const int alone = kuiedit__alone(d, n->start, n->end, &ls, &in);
    kuiedit__str text = { 0 };
    for (size_t i = n->start; i < n->end; i++)
    {
        kuiedit__put(&text, s + i, 1);
        if (s[i] == '\n' && alone)
        {
            size_t k = 0;
            while (k < in && i + 1u + k < n->end && (s[i + 1u + k] == ' ' || s[i + 1u + k] == '\t')) k++;
            i += k;
        }
    }
    // out: with its line, where it's alone on it
    size_t rs = n->start, re = n->end;
    {
        size_t le = re;
        while (le < d->source_len && (s[le] == ' ' || s[le] == '\t' || s[le] == '\r')) le++;
        if (alone && le < d->source_len && s[le] == '\n') rs = ls, re = le + 1u;
    }
    // in: before its new sibling, or inside its new parent at its end
    kuiedit__str b;
    kuiedit__splice in_sp;
    size_t at;
    const kuijs_node * const anchor = &d->syntax.nodes[drop->before != KUIJS_NO_NODE ? drop->before : drop->parent];
    kuiedit__insertion(d, anchor, drop->before != KUIJS_NO_NODE ? kuiedit_before : kuiedit_inside, text.s, text.n, &b, &in_sp, &at);
    free(text.s);
    if (b.failed || text.failed) return free(b.s), kuiedit_alloc;
    in_sp.text = b.s, in_sp.len = b.n;
    // (the two splices in order; where it starts after, less what's removed
    // before it)
    if (in_sp.start >= rs && in_sp.start < re) in_sp.start = in_sp.end = re;
    const kuiedit__splice out_sp = { rs, re, "", 0 };
    kuiedit__splice sp[2];
    if (in_sp.end <= rs) sp[0] = in_sp, sp[1] = out_sp;
    else
    {
        sp[0] = out_sp, sp[1] = in_sp;
        at -= re - rs;
    }
    const kuiedit_result r = kuiedit__edit(d, sp, 2, kuiedit__at, at);
    free(b.s);
    return r;
}

/* ---- undo ---- */

KUIEDIT_EXPORT int kuiedit_can_undo(const kuiedit_doc * const d) { return d->done_n > 0; }
KUIEDIT_EXPORT int kuiedit_can_redo(const kuiedit_doc * const d) { return d->redo_n > 0; }

// (the groups undone, set in the engine: the editor's own undone ones, and
// those dropped from redo by a new edit)
static kuiedit_result kuiedit__apply_undo(kuiedit_doc * const d)
{
    const ropez_rev rev = ropez_engine_head_rev(&d->engine);
    if (ropez_engine_undo(&d->engine, d->undone, d->undone_n) != ropez_ok) return kuiedit_alloc;
    return kuiedit__changed(d, rev, kuiedit__keep, 0, 1);
}

static int kuiedit__undone_add(kuiedit_doc * const d, const unsigned group)
{
    if (d->undone_n == d->undone_cap)
    {
        const size_t cap = d->undone_cap > 0 ? d->undone_cap * 2u : 32u;
        unsigned * const grown = (unsigned *)realloc(d->undone, cap * sizeof(unsigned));
        if (grown == NULL) return 0;
        d->undone = grown, d->undone_cap = cap;
    }
    d->undone[d->undone_n++] = group;
    return 1;
}

KUIEDIT_EXPORT kuiedit_result kuiedit_undo(kuiedit_doc * const d)
{
    if (d->done_n == 0) return kuiedit_error;
    if (d->redo_n == d->redo_cap)
    {
        const size_t cap = d->redo_cap > 0 ? d->redo_cap * 2u : 32u;
        unsigned * const grown = (unsigned *)realloc(d->redo, cap * sizeof(unsigned));
        if (grown == NULL) return kuiedit_alloc;
        d->redo = grown, d->redo_cap = cap;
    }
    const unsigned group = d->done[--d->done_n];
    if (!kuiedit__undone_add(d, group))
    {
        d->done_n++;
        return kuiedit_alloc;
    }
    d->redo[d->redo_n++] = group;
    return kuiedit__apply_undo(d);
}

KUIEDIT_EXPORT kuiedit_result kuiedit_redo(kuiedit_doc * const d)
{
    if (d->redo_n == 0) return kuiedit_error;
    const unsigned group = d->redo[--d->redo_n];
    for (size_t i = 0; i < d->undone_n; i++)
    {
        if (d->undone[i] == group)
        {
            d->undone[i] = d->undone[--d->undone_n];
            break;
        }
    }
    d->done[d->done_n++] = group;
    return kuiedit__apply_undo(d);
}

#endif // KUIEDIT_IMPLEMENTATION_DONE
#endif // KUIEDIT_IMPLEMENTATION
