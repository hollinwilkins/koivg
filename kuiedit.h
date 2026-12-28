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

#endif // KUIEDIT_H

#ifdef KUIEDIT_IMPLEMENTATION
#ifndef KUIEDIT_IMPLEMENTATION_DONE
#define KUIEDIT_IMPLEMENTATION_DONE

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
    d->allocator = o->allocator != NULL ? o->allocator : &mems_system_allocator;
    d->selection.node = KUIJS_NO_NODE;
    d->name = kuiedit__strdup(o->name, strlen(o->name));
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
    free(d);
}

KUIEDIT_EXPORT kuiedit_result kuiedit_doc_run(kuiedit_doc * const d)
{
    if (!d->parsed) return kuiedit_error;
    // (a script that doesn't run is the document's error, not the editor's)
    const kuijs_result r = d->ran ? kuijs_reload_source(d->js, d->source) : kuijs_load_source(d->js, d->name, d->source);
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
    ropez_rope inserted = { NULL };
    if (ropez_from_utf8(d->pool, text + pre, len - pre - post, &inserted) != ropez_ok) return kuiedit_alloc;
    ropez_delta delta;
    ropez_delta_init(&delta, old_len, d->allocator);
    ropez_result rr = ropez_delta_replace(&delta, pre, old_len - post, inserted);
    ropez_release(d->pool, inserted);
    if (rr == ropez_ok) rr = ropez_engine_edit(&d->engine, ropez_engine_head_rev(&d->engine), &delta, ++d->next_group, 0);
    // (where the selected node starts, in the new text)
    const int had = d->parsed && d->selection.node < d->syntax.n;
    const size_t at = had ? ropez_delta_map(&delta, d->syntax.nodes[d->selection.node].start, ropez_bias_after) : 0;
    ropez_delta_deinit(d->pool, &delta);
    if (rr != ropez_ok) return rr == ropez_alloc ? kuiedit_alloc : kuiedit_error;
    const kuiedit_result r = kuiedit__parse(d);
    if (r != kuiedit_ok) return r;
    if (!d->parsed)
    {
        d->selection.node = KUIJS_NO_NODE;
        return kuiedit_ok;
    }
    if (had)
    {
        // (its node: the one starting there, else the one around it)
        unsigned node = KUIJS_NO_NODE;
        for (unsigned i = 0; i < d->syntax.n && node == KUIJS_NO_NODE; i++)
        {
            const kuijs_node * const n = &d->syntax.nodes[i];
            if ((n->kind == kuijs_node_element || n->kind == kuijs_node_fragment) && n->start == at) node = i;
        }
        d->selection.node = node != KUIJS_NO_NODE ? node : kuiedit__node_at(d, at);
    }
    kuiedit_doc_run(d);
    return kuiedit_ok;
}

KUIEDIT_EXPORT kuiedit_result kuiedit_doc_reload(kuiedit_doc * const d)
{
    return d != NULL ? kuiedit_doc_run(d) : kuiedit_error;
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

#endif // KUIEDIT_IMPLEMENTATION_DONE
#endif // KUIEDIT_IMPLEMENTATION
