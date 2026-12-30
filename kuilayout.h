// Copyright (C) 2026 Hollin Wilkins
// SPDX-License-Identifier: Zlib

#ifndef KUILAYOUT_H
#define KUILAYOUT_H

/*

kuilayout.h v0.1.0 - kui's layout files (.kui.jsx): parsed, written, edited
by Hollin Wilkins

SECURITY
    This library provides NO SECURITY GUARANTEES whatsoever.

WHAT DOES THIS LIBRARY DO?
    A layout file holds components built in the layout editor: each a tree
    of kui's elements and its interface (props, events, slots, variants, the
    host bindings it reads, breakpoints), with its own CSS. It's JSX, a
    subset the editor reads and writes: kuilayout_parse reads one into a
    document (an error where it's out of the subset), kuilayout_write writes
    it back in one fixed style (so a file the editor wrote reads back the
    same, byte for byte, and an edit's diff is that edit's). A document is
    edited by operations (kuilayout_set_attr, kuilayout_move, ...), each kept
    in its log: kuilayout_undo and kuilayout_redo, a group of them as one
    (kuilayout_begin, kuilayout_end). kuilayout_check finds what doesn't
    hold (a tag that's no kui element or component, a binding to no prop).

THE FORMAT
    // hud.kui.jsx (a comment above it all kept; comments above a component
    // too)
    import { layout, props, events, slots } from "kui/layout";
    import { Bar } from "./bars.kui.jsx";

    export const Slot = layout({
      props: props({ item: "string", picked: "bool" }, { item: "Sword", picked: false }),
      events: events({ press: [] }),
      variants: variants({ picked: "picked" }),
      css: `
        .slot { width: 44px; }
      `,
      render: ({ item, picked }) => (
        <box class="slot" onClick="press">
          <text style={{ fontSize: 11 }}>{item}</text>
        </box>
      ),
    });

    Parts (each optional but render, written in this order): props (its
    types, then its samples), events (each its arguments' types), slots,
    variants (each by the prop it's chosen by), hosts (the useHost bindings
    it reads), breakpoints (each its condition), css (a template, no ${}),
    render (its props destructured: written as all of them, in order; one
    JSX element). In render: elements (no fragments), text, {expressions}
    and {comments}; attributes a string, a bare name (true) or
    {expression}. An expression: a string, number, true, false, null, a
    path (player.health, item.name), a call (eq(index, picked), pick(index)),
    an object ({ fontSize: 11 }) or an array. kui/layout's import is the
    document's own (written from the parts it uses).

    Bindings: a path's first name a prop, a host (hosts: its field,
    player.health), or in a repeat (each={list}) item, index or last (the
    last item: a bool). Conversions: percent(x) (x * 100 "%"), px(x),
    format(x, "{0} gold" or "{0:0.0} HP"), not(x), eq(a, b), choose(c, a,
    b), data.x (the app's data: kuijs's useData). Breakpoints measure the
    box a component's placed in (its parent's, as CSS's container queries;
    window.width the window's). A component's css is scoped to it: its
    rules apply to its root (which has the class kl-Name) and what's inside
    it; :root's, html's and @-rules are global. Special attributes: each
    (repeated per item; key="field" keys them
    by an item's field, else by index), if (shown when it's truthy), key,
    class (a string), style (an object: numbers in px but unitless
    properties'), slot (a use's child filling a slot). Handlers (on...): an
    event's name (raised with what it's raised with), event(args), or
    set(host.field, value); a component's events are on + its name
    (onPress for press). A kui element's events raise its values: onDrag's
    dx, dy; onMouseDown's and onMouseUp's where in it (x, y: 0 to 1 across
    and down; the runtime's); an input's, a textarea's or a select's
    onChange and onSubmit its value (value: controlled, kept until it's
    edited).

    Types (props, events): string, number, bool, color, image, list<T>,
    enum<a|b|c>, or a component's name (its props).

COMPILING & LINKING
    In one C file:
        #define KUILAYOUT_IMPLEMENTATION
        #include "kuilayout.h"
    hw_mems.h must be on the include path (its implementation in one file,
    MEMS_IMPLEMENTATION). KUILAYOUT_STATIC makes every function static.

MEMORY
    A document is made and freed with a mems_allocator
    (kuilayout_doc_init_alloc, kuilayout_doc_deinit_alloc), and all it keeps
    comes from it. Text it gives (kuilayout_write) is freed with
    kuilayout_free_text. An operation that can't get memory returns
    kuilayout_alloc and changes nothing.

*/

#include "hw_mems.h"
#include <stddef.h>

#ifndef KUILAYOUT_EXPORT
#   ifdef KUILAYOUT_STATIC
#       define KUILAYOUT_EXPORT static
#   else
#       ifdef __cplusplus
#           define KUILAYOUT_EXPORT extern "C"
#       else
#           define KUILAYOUT_EXPORT extern
#       endif
#   endif
#endif

typedef unsigned kuilayout_result;
#define kuilayout_ok 0u
#define kuilayout_error 1u
#define kuilayout_alloc 2u

// no node: a node's id is never it
#define KUILAYOUT_NONE 0u

// a value: a literal, an object or array of them, or a binding (a path, a call)
typedef enum kuilayout_kind_enum
{
    kuilayout_none = 0,
    kuilayout_null,
    kuilayout_bool,
    kuilayout_number,
    kuilayout_string,
    kuilayout_array,
    kuilayout_object,
    // text: the path ("player.health")
    kuilayout_ref,
    // text: the function's name, items: its arguments
    kuilayout_call,
} kuilayout_kind_enum;
typedef unsigned kuilayout_kind;

typedef struct kuilayout_value
{
    kuilayout_kind kind;
    int boolean;
    double number;
    // a string's text, a ref's path, a call's name
    char * text;
    // an array's items, an object's values, a call's arguments
    struct kuilayout_value * items;
    // an object's keys (as items)
    char ** keys;
    unsigned n;
    // where it was read (1-based; 0: made by an edit)
    unsigned line, column;
} kuilayout_value;

typedef enum kuilayout_node_kind_enum
{
    kuilayout_element = 1,
    // text: its text (as JSX's whitespace rules leave it)
    kuilayout_text,
    // value: {expression}
    kuilayout_expr,
    // text: {/* its text */}
    kuilayout_comment,
} kuilayout_node_kind_enum;

typedef struct kuilayout_attr
{
    char * name;
    kuilayout_value value;
} kuilayout_attr;

typedef struct kuilayout_node
{
    unsigned kind;
    // an element's: its tag (a kui element, slot, or a component's name),
    // attributes in order, children (ids)
    char * tag;
    kuilayout_attr * attrs;
    unsigned attrs_n, attrs_cap;
    unsigned * children;
    unsigned children_n, children_cap;
    // its parent (KUILAYOUT_NONE: a component's root, or out of any tree)
    unsigned parent;
    char * text;
    kuilayout_value value;
    unsigned line, column;
} kuilayout_node;

// a component's parts (its interface, and its CSS), as values
typedef enum kuilayout_part_enum
{
    // { name: { type: "string", sample: value } } (sample: kuilayout_none
    // without one)
    kuilayout_props = 0,
    // { name: ["number", ...] }
    kuilayout_events,
    // ["map", ...]
    kuilayout_slots,
    // { name: "prop" }
    kuilayout_variants,
    // ["player", ...]
    kuilayout_hosts,
    // { name: "condition" }
    kuilayout_breakpoints,
    // its CSS's text (a string)
    kuilayout_css,
    kuilayout_parts_n,
} kuilayout_part_enum;
typedef unsigned kuilayout_part;

typedef struct kuilayout_component
{
    char * name;
    // the // lines above it (NULL: none)
    char * comment;
    // each kuilayout_none when it hasn't it
    kuilayout_value parts[kuilayout_parts_n];
    unsigned root;
    unsigned line, column;
    // (its css's edits: a preview made again when they change)
    unsigned css_version;
} kuilayout_component;

typedef struct kuilayout_import
{
    char ** names;
    unsigned n;
    char * from;
} kuilayout_import;

typedef struct kuilayout__op kuilayout__op;

typedef struct kuilayout_doc
{
    mems_allocator allocator;
    // the // lines above it all (NULL: none)
    char * header;
    // its imports (kui/layout's aside)
    kuilayout_import * imports;
    unsigned imports_n;
    kuilayout_component ** components;
    unsigned components_n, components_cap;
    // its nodes, by id - 1 (made by edits too; kept till it's freed)
    kuilayout_node * nodes;
    unsigned nodes_n, nodes_cap;
    // its edits: done (the first ops_done), undone after them
    kuilayout__op * ops;
    unsigned ops_n, ops_cap, ops_done;
    // groups: the one being made (kuilayout_begin's depth), the next's
    unsigned group_depth, group, next_group;
    // edits, undos and redos made (kuilayout_changes)
    unsigned changes;
} kuilayout_doc;

// what's wrong, and where (1-based)
typedef struct kuilayout_problem
{
    unsigned line, column;
    char message[160];
} kuilayout_problem;

KUILAYOUT_EXPORT kuilayout_result kuilayout_doc_init_alloc(kuilayout_doc ** doc, const mems_allocator * allocator);
KUILAYOUT_EXPORT void kuilayout_doc_deinit_alloc(kuilayout_doc * doc, const mems_allocator * allocator);

// a file's text into doc (empty: what it had is gone, its log too); an
// error: *problem's (doc empty)
KUILAYOUT_EXPORT kuilayout_result kuilayout_parse(kuilayout_doc * doc, const char * text, size_t len, kuilayout_problem * problem);
// doc as the file's text (NUL-terminated; *len its bytes), freed with
// kuilayout_free_text
KUILAYOUT_EXPORT kuilayout_result kuilayout_write(const kuilayout_doc * doc, char ** text, size_t * len);
KUILAYOUT_EXPORT void kuilayout_free_text(const kuilayout_doc * doc, char * text);
// doc as plain JSX (kuijs's: a way out of the layout editor): each
// component a function component (its props, its events as on... props,
// its slots from its children's slot props, its hosts by useHost, its
// variants as classes, its repeats as maps, its conditions as ternaries,
// its conversions as JS, its breakpoints as kui's size classes
// (sizeClasses)), its css by addRules, scoped as the runtime scopes it (its
// user's scope its root's: __scope); freed with kuilayout_free_text
KUILAYOUT_EXPORT kuilayout_result kuilayout_export_jsx(const kuilayout_doc * doc, char ** text, size_t * len);
// what doesn't hold in doc: up to max problems into problems; how many
// there are
KUILAYOUT_EXPORT unsigned kuilayout_check(const kuilayout_doc * doc, kuilayout_problem * problems, unsigned max);
// the same, and its host bindings' fields (player.health) asked of has:
// 1 a field of the host's, 0 none (a problem), -1 the host's fields
// unknown (not checked): an engine's types (Unity's C# fields)
typedef int (*kuilayout_has_field)(void * userdata, const char * host, const char * field);
KUILAYOUT_EXPORT unsigned kuilayout_check_fields(const kuilayout_doc * doc, kuilayout_has_field has, void * userdata,
    kuilayout_problem * problems, unsigned max);

// a node by its id (NULL: none)
KUILAYOUT_EXPORT const kuilayout_node * kuilayout_node_of(const kuilayout_doc * doc, unsigned id);
// a component by its name (its index; -1: none)
KUILAYOUT_EXPORT int kuilayout_find_component(const kuilayout_doc * doc, const char * name);
// an attribute's value (NULL: none)
KUILAYOUT_EXPORT const kuilayout_value * kuilayout_attr_of(const kuilayout_doc * doc, unsigned node, const char * name);

// values (made with doc's allocator; a value given to an edit is copied)
KUILAYOUT_EXPORT kuilayout_value kuilayout_string_value(const char * text);
KUILAYOUT_EXPORT kuilayout_value kuilayout_number_value(double number);
KUILAYOUT_EXPORT kuilayout_value kuilayout_bool_value(int b);
// an expression's text into *out ("eq(index, picked)", "{ fontSize: 11 }")
KUILAYOUT_EXPORT kuilayout_result kuilayout_parse_value(kuilayout_doc * doc, const char * text, kuilayout_value * out, kuilayout_problem * problem);
KUILAYOUT_EXPORT void kuilayout_value_free(kuilayout_doc * doc, kuilayout_value * value);
// a value as it's written ("eq(index, picked)"; none: ""), freed with
// kuilayout_free_text
KUILAYOUT_EXPORT kuilayout_result kuilayout_value_text(const kuilayout_doc * doc, const kuilayout_value * value, char ** text);
// a component's props' samples, as an object (those without none)
KUILAYOUT_EXPORT kuilayout_result kuilayout_samples(const kuilayout_doc * doc, unsigned component, kuilayout_value * out);
KUILAYOUT_EXPORT int kuilayout_value_equal(const kuilayout_value * a, const kuilayout_value * b);

// nodes made out of any tree (for kuilayout_insert): their ids (NONE: no memory)
KUILAYOUT_EXPORT unsigned kuilayout_new_element(kuilayout_doc * doc, const char * tag);
KUILAYOUT_EXPORT unsigned kuilayout_new_text(kuilayout_doc * doc, const char * text);
KUILAYOUT_EXPORT unsigned kuilayout_new_expr(kuilayout_doc * doc, const kuilayout_value * value);

// edits (each one step of the log, or of its group)
KUILAYOUT_EXPORT void kuilayout_begin(kuilayout_doc * doc);
KUILAYOUT_EXPORT void kuilayout_end(kuilayout_doc * doc);
// an element's attribute set (NULL: removed); a new one goes last
KUILAYOUT_EXPORT kuilayout_result kuilayout_set_attr(kuilayout_doc * doc, unsigned node, const char * name, const kuilayout_value * value);
// a text's or comment's text, or an expression's value
KUILAYOUT_EXPORT kuilayout_result kuilayout_set_text(kuilayout_doc * doc, unsigned node, const char * text);
KUILAYOUT_EXPORT kuilayout_result kuilayout_set_expr(kuilayout_doc * doc, unsigned node, const kuilayout_value * value);
// a node out of any tree into parent's children at index (past them: last)
KUILAYOUT_EXPORT kuilayout_result kuilayout_insert(kuilayout_doc * doc, unsigned parent, unsigned index, unsigned node);
// out of its tree (kept: an undo puts it back)
KUILAYOUT_EXPORT kuilayout_result kuilayout_remove(kuilayout_doc * doc, unsigned node);
// into parent's children at index (as the children are without it)
KUILAYOUT_EXPORT kuilayout_result kuilayout_move(kuilayout_doc * doc, unsigned node, unsigned parent, unsigned index);
// a component's part (NULL or kuilayout_none: it hasn't it)
KUILAYOUT_EXPORT kuilayout_result kuilayout_set_part(kuilayout_doc * doc, unsigned component, kuilayout_part part, const kuilayout_value * value);
// a component made at index (its root an empty box), removed, renamed
KUILAYOUT_EXPORT kuilayout_result kuilayout_add_component(kuilayout_doc * doc, unsigned index, const char * name);
KUILAYOUT_EXPORT kuilayout_result kuilayout_remove_component(kuilayout_doc * doc, unsigned index);
KUILAYOUT_EXPORT kuilayout_result kuilayout_rename_component(kuilayout_doc * doc, unsigned index, const char * name);
// a name imported from a file (from's import made when it hasn't one), or
// no longer
KUILAYOUT_EXPORT kuilayout_result kuilayout_add_import(kuilayout_doc * doc, const char * name, const char * from);
KUILAYOUT_EXPORT kuilayout_result kuilayout_remove_import(kuilayout_doc * doc, const char * name);

KUILAYOUT_EXPORT int kuilayout_can_undo(const kuilayout_doc * doc);
KUILAYOUT_EXPORT int kuilayout_can_redo(const kuilayout_doc * doc);
// a number that changes with each edit, undo and redo (an attribute set
// again in the same group as the edit before it changes the document but
// not the log: a drag's edits are one step)
KUILAYOUT_EXPORT unsigned kuilayout_changes(const kuilayout_doc * doc);
// the last group of edits undone, or the next redone
KUILAYOUT_EXPORT kuilayout_result kuilayout_undo(kuilayout_doc * doc);
KUILAYOUT_EXPORT kuilayout_result kuilayout_redo(kuilayout_doc * doc);

#endif // KUILAYOUT_H

#ifdef KUILAYOUT_IMPLEMENTATION
#ifndef KUILAYOUT_IMPLEMENTED
#define KUILAYOUT_IMPLEMENTED

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- memory ---- */

static void * kuilayout__alloc(const kuilayout_doc * const doc, const size_t size)
{
    return mems_allocator_alloc(&doc->allocator, MEMS_ALIGN_DEFAULT, size > 0u ? size : 1u);
}

static void kuilayout__free(const kuilayout_doc * const doc, void * const p)
{
    if (p != NULL) mems_allocator_free(&doc->allocator, p);
}

// (*items grown to hold n, each size bytes)
static int kuilayout__grow(const kuilayout_doc * const doc, void ** const items, unsigned * const cap, const unsigned n, const size_t size)
{
    if (n <= *cap) return 1;
    unsigned next = *cap > 0u ? *cap : 4u;
    while (next < n) next *= 2u;
    void * const grown = mems_allocator_realloc(&doc->allocator, *items, MEMS_ALIGN_DEFAULT, (size_t)next * size);
    if (grown == NULL) return 0;
    *items = grown;
    *cap = next;
    return 1;
}

static char * kuilayout__strndup(const kuilayout_doc * const doc, const char * const s, const size_t n)
{
    char * const out = (char *)kuilayout__alloc(doc, n + 1u);
    if (out == NULL) return NULL;
    memcpy(out, s, n);
    out[n] = '\0';
    return out;
}

static char * kuilayout__strdup(const kuilayout_doc * const doc, const char * const s)
{
    return s != NULL ? kuilayout__strndup(doc, s, strlen(s)) : NULL;
}

/* ---- values ---- */

KUILAYOUT_EXPORT kuilayout_value kuilayout_string_value(const char * const text)
{
    kuilayout_value v;
    memset(&v, 0, sizeof(v));
    v.kind = kuilayout_string;
    v.text = (char *)text;
    return v;
}

KUILAYOUT_EXPORT kuilayout_value kuilayout_number_value(const double number)
{
    kuilayout_value v;
    memset(&v, 0, sizeof(v));
    v.kind = kuilayout_number;
    v.number = number;
    return v;
}

KUILAYOUT_EXPORT kuilayout_value kuilayout_bool_value(const int b)
{
    kuilayout_value v;
    memset(&v, 0, sizeof(v));
    v.kind = kuilayout_bool;
    v.boolean = b != 0;
    return v;
}

KUILAYOUT_EXPORT void kuilayout_value_free(kuilayout_doc * const doc, kuilayout_value * const value)
{
    if (value == NULL) return;
    for (unsigned i = 0; i < value->n; i++)
    {
        if (value->items != NULL) kuilayout_value_free(doc, &value->items[i]);
        if (value->keys != NULL) kuilayout__free(doc, value->keys[i]);
    }
    kuilayout__free(doc, value->items);
    kuilayout__free(doc, value->keys);
    kuilayout__free(doc, value->text);
    memset(value, 0, sizeof(*value));
}

// (a deep copy; 0: no memory, *out none)
static int kuilayout__copy(const kuilayout_doc * const doc, const kuilayout_value * const v, kuilayout_value * const out)
{
    memset(out, 0, sizeof(*out));
    if (v == NULL) return 1;
    *out = *v;
    out->text = NULL, out->items = NULL, out->keys = NULL, out->n = 0;
    if (v->text != NULL && (out->text = kuilayout__strdup(doc, v->text)) == NULL) goto fail;
    if (v->n > 0u && v->items != NULL)
    {
        out->items = (kuilayout_value *)kuilayout__alloc(doc, sizeof(kuilayout_value) * v->n);
        if (out->items == NULL) goto fail;
        memset(out->items, 0, sizeof(kuilayout_value) * v->n);
        if (v->keys != NULL)
        {
            out->keys = (char **)kuilayout__alloc(doc, sizeof(char *) * v->n);
            if (out->keys == NULL) goto fail;
            memset(out->keys, 0, sizeof(char *) * v->n);
        }
        out->n = v->n;
        for (unsigned i = 0; i < v->n; i++)
        {
            if (!kuilayout__copy(doc, &v->items[i], &out->items[i])) goto fail;
            if (v->keys != NULL && (out->keys[i] = kuilayout__strdup(doc, v->keys[i])) == NULL) goto fail;
        }
    }
    return 1;
fail:
    kuilayout_value_free((kuilayout_doc *)doc, out);
    return 0;
}

KUILAYOUT_EXPORT int kuilayout_value_equal(const kuilayout_value * const a, const kuilayout_value * const b)
{
    const kuilayout_kind ka = a != NULL ? a->kind : kuilayout_none, kb = b != NULL ? b->kind : kuilayout_none;
    if (ka != kb) return 0;
    if (ka == kuilayout_none || ka == kuilayout_null) return 1;
    if (ka == kuilayout_bool) return (a->boolean != 0) == (b->boolean != 0);
    if (ka == kuilayout_number) return a->number == b->number;
    if ((a->text == NULL) != (b->text == NULL) || (a->text != NULL && strcmp(a->text, b->text) != 0)) return 0;
    if (a->n != b->n) return 0;
    for (unsigned i = 0; i < a->n; i++)
    {
        if (!kuilayout_value_equal(&a->items[i], &b->items[i])) return 0;
        if ((a->keys == NULL) != (b->keys == NULL)) return 0;
        if (a->keys != NULL && strcmp(a->keys[i], b->keys[i]) != 0) return 0;
    }
    return 1;
}

// (an object's value by key, or NULL)
static const kuilayout_value * kuilayout__member(const kuilayout_value * const v, const char * const key)
{
    if (v == NULL || v->kind != kuilayout_object) return NULL;
    for (unsigned i = 0; i < v->n; i++) if (strcmp(v->keys[i], key) == 0) return &v->items[i];
    return NULL;
}

// (an item appended to an array, object (key) or call: it's moved in)
static int kuilayout__push(const kuilayout_doc * const doc, kuilayout_value * const v, char * const key, kuilayout_value * const item)
{
    kuilayout_value * const items = (kuilayout_value *)mems_allocator_realloc(&doc->allocator, v->items, MEMS_ALIGN_DEFAULT,
        sizeof(kuilayout_value) * (v->n + 1u));
    if (items == NULL) return 0;
    v->items = items;
    if (v->kind == kuilayout_object)
    {
        char ** const keys = (char **)mems_allocator_realloc(&doc->allocator, v->keys, MEMS_ALIGN_DEFAULT, sizeof(char *) * (v->n + 1u));
        if (keys == NULL) return 0;
        v->keys = keys;
        v->keys[v->n] = key;
    }
    v->items[v->n++] = *item;
    memset(item, 0, sizeof(*item));
    return 1;
}

/* ---- nodes ---- */

KUILAYOUT_EXPORT const kuilayout_node * kuilayout_node_of(const kuilayout_doc * const doc, const unsigned id)
{
    return doc != NULL && id != KUILAYOUT_NONE && id <= doc->nodes_n ? &doc->nodes[id - 1u] : NULL;
}

static kuilayout_node * kuilayout__node(const kuilayout_doc * const doc, const unsigned id)
{
    return (kuilayout_node *)kuilayout_node_of(doc, id);
}

static unsigned kuilayout__new_node(kuilayout_doc * const doc, const unsigned kind)
{
    if (!kuilayout__grow(doc, (void **)&doc->nodes, &doc->nodes_cap, doc->nodes_n + 1u, sizeof(kuilayout_node))) return KUILAYOUT_NONE;
    kuilayout_node * const n = &doc->nodes[doc->nodes_n++];
    memset(n, 0, sizeof(*n));
    n->kind = kind;
    return doc->nodes_n;
}

static void kuilayout__node_free(kuilayout_doc * const doc, kuilayout_node * const n)
{
    kuilayout__free(doc, n->tag);
    for (unsigned i = 0; i < n->attrs_n; i++)
    {
        kuilayout__free(doc, n->attrs[i].name);
        kuilayout_value_free(doc, &n->attrs[i].value);
    }
    kuilayout__free(doc, n->attrs);
    kuilayout__free(doc, n->children);
    kuilayout__free(doc, n->text);
    kuilayout_value_free(doc, &n->value);
    memset(n, 0, sizeof(*n));
}

KUILAYOUT_EXPORT unsigned kuilayout_new_element(kuilayout_doc * const doc, const char * const tag)
{
    if (doc == NULL || tag == NULL) return KUILAYOUT_NONE;
    char * const t = kuilayout__strdup(doc, tag);
    if (t == NULL) return KUILAYOUT_NONE;
    const unsigned id = kuilayout__new_node(doc, kuilayout_element);
    if (id == KUILAYOUT_NONE) { kuilayout__free(doc, t); return KUILAYOUT_NONE; }
    doc->nodes[id - 1u].tag = t;
    return id;
}

KUILAYOUT_EXPORT unsigned kuilayout_new_text(kuilayout_doc * const doc, const char * const text)
{
    if (doc == NULL || text == NULL) return KUILAYOUT_NONE;
    char * const t = kuilayout__strdup(doc, text);
    if (t == NULL) return KUILAYOUT_NONE;
    const unsigned id = kuilayout__new_node(doc, kuilayout_text);
    if (id == KUILAYOUT_NONE) { kuilayout__free(doc, t); return KUILAYOUT_NONE; }
    doc->nodes[id - 1u].text = t;
    return id;
}

KUILAYOUT_EXPORT unsigned kuilayout_new_expr(kuilayout_doc * const doc, const kuilayout_value * const value)
{
    if (doc == NULL || value == NULL) return KUILAYOUT_NONE;
    kuilayout_value v;
    if (!kuilayout__copy(doc, value, &v)) return KUILAYOUT_NONE;
    const unsigned id = kuilayout__new_node(doc, kuilayout_expr);
    if (id == KUILAYOUT_NONE) { kuilayout_value_free(doc, &v); return KUILAYOUT_NONE; }
    doc->nodes[id - 1u].value = v;
    return id;
}

KUILAYOUT_EXPORT const kuilayout_value * kuilayout_attr_of(const kuilayout_doc * const doc, const unsigned node, const char * const name)
{
    const kuilayout_node * const n = kuilayout_node_of(doc, node);
    if (n == NULL || n->kind != kuilayout_element) return NULL;
    for (unsigned i = 0; i < n->attrs_n; i++) if (strcmp(n->attrs[i].name, name) == 0) return &n->attrs[i].value;
    return NULL;
}

// (child put in parent's children at index; 0: no memory)
static int kuilayout__link(kuilayout_doc * const doc, const unsigned parent, unsigned index, const unsigned child)
{
    kuilayout_node * const p = kuilayout__node(doc, parent);
    if (!kuilayout__grow(doc, (void **)&p->children, &p->children_cap, p->children_n + 1u, sizeof(unsigned))) return 0;
    if (index > p->children_n) index = p->children_n;
    memmove(&p->children[index + 1u], &p->children[index], sizeof(unsigned) * (p->children_n - index));
    p->children[index] = child;
    p->children_n++;
    kuilayout__node(doc, child)->parent = parent;
    return 1;
}

// (child out of its parent's children: where it was)
static unsigned kuilayout__unlink(kuilayout_doc * const doc, const unsigned child)
{
    kuilayout_node * const c = kuilayout__node(doc, child);
    kuilayout_node * const p = kuilayout__node(doc, c->parent);
    unsigned index = 0;
    if (p != NULL)
    {
        while (index < p->children_n && p->children[index] != child) index++;
        if (index < p->children_n)
        {
            memmove(&p->children[index], &p->children[index + 1u], sizeof(unsigned) * (p->children_n - index - 1u));
            p->children_n--;
        }
    }
    c->parent = KUILAYOUT_NONE;
    return index;
}

/* ---- components ---- */

KUILAYOUT_EXPORT int kuilayout_find_component(const kuilayout_doc * const doc, const char * const name)
{
    if (doc == NULL || name == NULL) return -1;
    for (unsigned i = 0; i < doc->components_n; i++) if (strcmp(doc->components[i]->name, name) == 0) return (int)i;
    return -1;
}

static void kuilayout__component_free(kuilayout_doc * const doc, kuilayout_component * const c)
{
    if (c == NULL) return;
    kuilayout__free(doc, c->name);
    kuilayout__free(doc, c->comment);
    for (unsigned p = 0; p < kuilayout_parts_n; p++) kuilayout_value_free(doc, &c->parts[p]);
    kuilayout__free(doc, c);
}

static void kuilayout__imports_free(kuilayout_doc * const doc, kuilayout_import * const imports, const unsigned n)
{
    for (unsigned i = 0; i < n; i++)
    {
        for (unsigned k = 0; k < imports[i].n; k++) kuilayout__free(doc, imports[i].names[k]);
        kuilayout__free(doc, imports[i].names);
        kuilayout__free(doc, imports[i].from);
    }
    kuilayout__free(doc, imports);
}

/* ---- the log ---- */

typedef enum kuilayout__op_kind_enum
{
    kuilayout__op_attr = 1,
    kuilayout__op_text,
    kuilayout__op_expr,
    // node from (parent, index) to (to_parent, to_index); NONE: out of a tree
    kuilayout__op_move,
    kuilayout__op_part,
    // component at index: added (out: its, kept while it's undone)
    kuilayout__op_add_component,
    kuilayout__op_remove_component,
    kuilayout__op_rename,
    kuilayout__op_imports,
} kuilayout__op_kind_enum;

struct kuilayout__op
{
    unsigned kind, group;
    unsigned node, parent, index, to_parent, to_index;
    // an attribute's name; a text's or a name's before and after
    char * name;
    char * before_text, * after_text;
    // an attribute's (had: it was there; its index), a value's, a part's
    int had_before, had_after;
    unsigned attr_index;
    kuilayout_value before, after;
    // a component added or removed (owned while it's out of the document)
    kuilayout_component * component;
    // imports before and after
    kuilayout_import * imports_before, * imports_after;
    unsigned imports_before_n, imports_after_n;
};

static void kuilayout__op_free(kuilayout_doc * const doc, kuilayout__op * const op, const int done)
{
    kuilayout__free(doc, op->name);
    kuilayout__free(doc, op->before_text);
    kuilayout__free(doc, op->after_text);
    kuilayout_value_free(doc, &op->before);
    kuilayout_value_free(doc, &op->after);
    // (a component out of the document: its add undone, or its removal done)
    const int out = (op->kind == kuilayout__op_add_component && !done) || (op->kind == kuilayout__op_remove_component && done);
    if (out) kuilayout__component_free(doc, op->component);
    kuilayout__imports_free(doc, op->imports_before, op->imports_before_n);
    kuilayout__imports_free(doc, op->imports_after, op->imports_after_n);
    memset(op, 0, sizeof(*op));
}

KUILAYOUT_EXPORT void kuilayout_begin(kuilayout_doc * const doc)
{
    if (doc == NULL) return;
    if (doc->group_depth++ == 0u) doc->group = ++doc->next_group;
}

KUILAYOUT_EXPORT void kuilayout_end(kuilayout_doc * const doc)
{
    if (doc != NULL && doc->group_depth > 0u) doc->group_depth--;
}

// (room for an op, the undone ones dropped; its group set)
static kuilayout__op * kuilayout__op_new(kuilayout_doc * const doc, const unsigned kind)
{
    for (unsigned i = doc->ops_done; i < doc->ops_n; i++) kuilayout__op_free(doc, &doc->ops[i], 0);
    doc->ops_n = doc->ops_done;
    if (!kuilayout__grow(doc, (void **)&doc->ops, &doc->ops_cap, doc->ops_n + 1u, sizeof(kuilayout__op))) return NULL;
    kuilayout__op * const op = &doc->ops[doc->ops_n];
    memset(op, 0, sizeof(*op));
    op->kind = kind;
    op->group = doc->group_depth > 0u ? doc->group : ++doc->next_group;
    return op;
}

// (the op made last kept: done)
static void kuilayout__op_push(kuilayout_doc * const doc)
{
    doc->ops_n++;
    doc->ops_done = doc->ops_n;
    doc->changes++;
}

// (an op applied forward or back; never fails: what it needs is kept in it)
static void kuilayout__op_apply(kuilayout_doc * const doc, kuilayout__op * const op, const int forward)
{
    switch (op->kind)
    {
        case kuilayout__op_attr:
        {
            kuilayout_node * const n = kuilayout__node(doc, op->node);
            const int had = forward ? op->had_after : op->had_before;
            const kuilayout_value * const v = forward ? &op->after : &op->before;
            unsigned i = 0;
            while (i < n->attrs_n && strcmp(n->attrs[i].name, op->name) != 0) i++;
            if (i < n->attrs_n)
            {
                // (swapped: the value kept in the op is the one it had)
                kuilayout_value * const keep = forward ? &op->before : &op->after;
                if (had)
                {
                    kuilayout_value t = n->attrs[i].value;
                    n->attrs[i].value = *(kuilayout_value *)v;
                    memset((kuilayout_value *)v, 0, sizeof(*v));
                    *keep = t;
                }
                else
                {
                    *keep = n->attrs[i].value;
                    // (its name kept, for when it's put back)
                    op->after_text = n->attrs[i].name;
                    memmove(&n->attrs[i], &n->attrs[i + 1u], sizeof(kuilayout_attr) * (n->attrs_n - i - 1u));
                    n->attrs_n--;
                }
            }
            else if (had)
            {
                // (its room made when the op was: attrs_cap holds it)
                const unsigned at = !forward && op->attr_index <= n->attrs_n ? op->attr_index : n->attrs_n;
                memmove(&n->attrs[at + 1u], &n->attrs[at], sizeof(kuilayout_attr) * (n->attrs_n - at));
                n->attrs[at].name = op->after_text;
                op->after_text = NULL;
                n->attrs[at].value = *(kuilayout_value *)v;
                memset((kuilayout_value *)v, 0, sizeof(*v));
                n->attrs_n++;
            }
            break;
        }
        case kuilayout__op_text:
        {
            // (the text it hasn't kept in the op: swapped either way)
            kuilayout_node * const n = kuilayout__node(doc, op->node);
            char * const t = n->text;
            n->text = op->after_text;
            op->after_text = t;
            break;
        }
        case kuilayout__op_expr:
        {
            kuilayout_node * const n = kuilayout__node(doc, op->node);
            const kuilayout_value t = n->value;
            n->value = op->after;
            op->after = t;
            break;
        }
        case kuilayout__op_move:
        {
            (void)kuilayout__unlink(doc, op->node);
            const unsigned p = forward ? op->to_parent : op->parent, at = forward ? op->to_index : op->index;
            // (room made when the op was)
            if (p != KUILAYOUT_NONE) (void)kuilayout__link(doc, p, at, op->node);
            break;
        }
        case kuilayout__op_part:
        {
            kuilayout_component * const c = doc->components[op->index];
            const kuilayout_value t = c->parts[op->attr_index];
            c->parts[op->attr_index] = op->after;
            op->after = t;
            if (op->attr_index == kuilayout_css) c->css_version++;
            break;
        }
        case kuilayout__op_add_component:
        case kuilayout__op_remove_component:
        {
            const int add = (op->kind == kuilayout__op_add_component) == (forward != 0);
            if (add)
            {
                memmove(&doc->components[op->index + 1u], &doc->components[op->index],
                    sizeof(kuilayout_component *) * (doc->components_n - op->index));
                doc->components[op->index] = op->component;
                doc->components_n++;
            }
            else
            {
                memmove(&doc->components[op->index], &doc->components[op->index + 1u],
                    sizeof(kuilayout_component *) * (doc->components_n - op->index - 1u));
                doc->components_n--;
            }
            break;
        }
        case kuilayout__op_rename:
        {
            kuilayout_component * const c = doc->components[op->index];
            char * const t = c->name;
            c->name = op->after_text;
            op->after_text = t;
            break;
        }
        case kuilayout__op_imports:
        {
            kuilayout_import * const t = doc->imports;
            const unsigned tn = doc->imports_n;
            doc->imports = op->imports_after, doc->imports_n = op->imports_after_n;
            op->imports_after = t, op->imports_after_n = tn;
            break;
        }
    }
}

KUILAYOUT_EXPORT int kuilayout_can_undo(const kuilayout_doc * const doc)
{
    return doc != NULL && doc->ops_done > 0u;
}

KUILAYOUT_EXPORT int kuilayout_can_redo(const kuilayout_doc * const doc)
{
    return doc != NULL && doc->ops_done < doc->ops_n;
}

KUILAYOUT_EXPORT kuilayout_result kuilayout_undo(kuilayout_doc * const doc)
{
    if (!kuilayout_can_undo(doc)) return kuilayout_error;
    const unsigned group = doc->ops[doc->ops_done - 1u].group;
    while (doc->ops_done > 0u && doc->ops[doc->ops_done - 1u].group == group)
    {
        kuilayout__op_apply(doc, &doc->ops[doc->ops_done - 1u], 0);
        doc->ops_done--;
    }
    doc->changes++;
    return kuilayout_ok;
}

KUILAYOUT_EXPORT kuilayout_result kuilayout_redo(kuilayout_doc * const doc)
{
    if (!kuilayout_can_redo(doc)) return kuilayout_error;
    const unsigned group = doc->ops[doc->ops_done].group;
    while (doc->ops_done < doc->ops_n && doc->ops[doc->ops_done].group == group)
    {
        kuilayout__op_apply(doc, &doc->ops[doc->ops_done], 1);
        doc->ops_done++;
    }
    doc->changes++;
    return kuilayout_ok;
}

KUILAYOUT_EXPORT unsigned kuilayout_changes(const kuilayout_doc * const doc)
{
    return doc != NULL ? doc->changes : 0u;
}

/* ---- edits ---- */

static int kuilayout__is_element(const kuilayout_doc * const doc, const unsigned id)
{
    const kuilayout_node * const n = kuilayout_node_of(doc, id);
    return n != NULL && n->kind == kuilayout_element;
}

// (whether id is a component's root)
static int kuilayout__is_root(const kuilayout_doc * const doc, const unsigned id)
{
    for (unsigned i = 0; i < doc->components_n; i++) if (doc->components[i]->root == id) return 1;
    return 0;
}

// (whether a is b or inside it)
static int kuilayout__within(const kuilayout_doc * const doc, unsigned a, const unsigned b)
{
    while (a != KUILAYOUT_NONE)
    {
        if (a == b) return 1;
        a = kuilayout_node_of(doc, a)->parent;
    }
    return 0;
}

KUILAYOUT_EXPORT kuilayout_result kuilayout_set_attr(kuilayout_doc * const doc, const unsigned node, const char * const name,
    const kuilayout_value * const value)
{
    if (!kuilayout__is_element(doc, node) || name == NULL || name[0] == '\0') return kuilayout_error;
    const kuilayout_value * const was = kuilayout_attr_of(doc, node, name);
    const int has = value != NULL && value->kind != kuilayout_none;
    if (was == NULL && !has) return kuilayout_ok;
    if (was != NULL && has && kuilayout_value_equal(was, value)) return kuilayout_ok;
    // (set again right after its last edit, in the same open group: that
    // edit's value replaced, its before kept (a drag's edits one step))
    if (was != NULL && has && doc->group_depth > 0u && doc->ops_n > 0u && doc->ops_done == doc->ops_n)
    {
        const kuilayout__op * const last = &doc->ops[doc->ops_n - 1u];
        if (last->kind == kuilayout__op_attr && last->group == doc->group && last->node == node && last->had_after &&
            strcmp(last->name, name) == 0)
        {
            kuilayout_value v;
            if (!kuilayout__copy(doc, value, &v)) return kuilayout_alloc;
            kuilayout_value_free(doc, (kuilayout_value *)was);
            *(kuilayout_value *)was = v;
            doc->changes++;
            return kuilayout_ok;
        }
    }
    kuilayout_node * const n = kuilayout__node(doc, node);
    // (room for one more, so applying it never fails)
    if (!kuilayout__grow(doc, (void **)&n->attrs, &n->attrs_cap, n->attrs_n + 1u, sizeof(kuilayout_attr))) return kuilayout_alloc;
    kuilayout__op * const op = kuilayout__op_new(doc, kuilayout__op_attr);
    if (op == NULL) return kuilayout_alloc;
    op->node = node;
    op->had_before = was != NULL;
    op->had_after = has;
    for (unsigned i = 0; i < n->attrs_n; i++) if (strcmp(n->attrs[i].name, name) == 0) op->attr_index = i;
    if ((op->name = kuilayout__strdup(doc, name)) == NULL || (was == NULL && (op->after_text = kuilayout__strdup(doc, name)) == NULL) ||
        (has && !kuilayout__copy(doc, value, &op->after)))
    {
        kuilayout__op_free(doc, op, 1);
        return kuilayout_alloc;
    }
    kuilayout__op_apply(doc, op, 1);
    kuilayout__op_push(doc);
    return kuilayout_ok;
}

KUILAYOUT_EXPORT kuilayout_result kuilayout_set_text(kuilayout_doc * const doc, const unsigned node, const char * const text)
{
    const kuilayout_node * const n = kuilayout_node_of(doc, node);
    if (n == NULL || (n->kind != kuilayout_text && n->kind != kuilayout_comment) || text == NULL) return kuilayout_error;
    if (strcmp(n->text, text) == 0) return kuilayout_ok;
    kuilayout__op * const op = kuilayout__op_new(doc, kuilayout__op_text);
    if (op == NULL) return kuilayout_alloc;
    op->node = node;
    if ((op->after_text = kuilayout__strdup(doc, text)) == NULL) return kuilayout_alloc;
    kuilayout__op_apply(doc, op, 1);
    kuilayout__op_push(doc);
    return kuilayout_ok;
}

KUILAYOUT_EXPORT kuilayout_result kuilayout_set_expr(kuilayout_doc * const doc, const unsigned node, const kuilayout_value * const value)
{
    const kuilayout_node * const n = kuilayout_node_of(doc, node);
    if (n == NULL || n->kind != kuilayout_expr || value == NULL || value->kind == kuilayout_none) return kuilayout_error;
    if (kuilayout_value_equal(&n->value, value)) return kuilayout_ok;
    kuilayout__op * const op = kuilayout__op_new(doc, kuilayout__op_expr);
    if (op == NULL) return kuilayout_alloc;
    op->node = node;
    if (!kuilayout__copy(doc, value, &op->after)) return kuilayout_alloc;
    kuilayout__op_apply(doc, op, 1);
    kuilayout__op_push(doc);
    return kuilayout_ok;
}

static kuilayout_result kuilayout__move(kuilayout_doc * const doc, const unsigned node, const unsigned parent, unsigned index)
{
    kuilayout_node * const n = kuilayout__node(doc, node);
    kuilayout_node * const p = kuilayout__node(doc, parent);
    if (parent != KUILAYOUT_NONE)
    {
        if (!kuilayout__grow(doc, (void **)&p->children, &p->children_cap, p->children_n + 1u, sizeof(unsigned))) return kuilayout_alloc;
        const unsigned without = p->children_n - (n->parent == parent ? 1u : 0u);
        if (index > without) index = without;
    }
    kuilayout__op * const op = kuilayout__op_new(doc, kuilayout__op_move);
    if (op == NULL) return kuilayout_alloc;
    op->node = node;
    op->parent = n->parent;
    if (n->parent != KUILAYOUT_NONE)
    {
        const kuilayout_node * const from = kuilayout_node_of(doc, n->parent);
        while (op->index < from->children_n && from->children[op->index] != node) op->index++;
    }
    op->to_parent = parent;
    op->to_index = index;
    kuilayout__op_apply(doc, op, 1);
    kuilayout__op_push(doc);
    return kuilayout_ok;
}

KUILAYOUT_EXPORT kuilayout_result kuilayout_insert(kuilayout_doc * const doc, const unsigned parent, const unsigned index, const unsigned node)
{
    const kuilayout_node * const n = kuilayout_node_of(doc, node);
    if (!kuilayout__is_element(doc, parent) || n == NULL || n->parent != KUILAYOUT_NONE || kuilayout__is_root(doc, node) ||
        kuilayout__within(doc, parent, node)) return kuilayout_error;
    return kuilayout__move(doc, node, parent, index);
}

KUILAYOUT_EXPORT kuilayout_result kuilayout_remove(kuilayout_doc * const doc, const unsigned node)
{
    const kuilayout_node * const n = kuilayout_node_of(doc, node);
    if (n == NULL || n->parent == KUILAYOUT_NONE) return kuilayout_error;
    return kuilayout__move(doc, node, KUILAYOUT_NONE, 0u);
}

KUILAYOUT_EXPORT kuilayout_result kuilayout_move(kuilayout_doc * const doc, const unsigned node, const unsigned parent, const unsigned index)
{
    const kuilayout_node * const n = kuilayout_node_of(doc, node);
    if (n == NULL || n->parent == KUILAYOUT_NONE || !kuilayout__is_element(doc, parent) || kuilayout__within(doc, parent, node))
        return kuilayout_error;
    return kuilayout__move(doc, node, parent, index);
}

static int kuilayout__part_ok(const kuilayout_part part, const kuilayout_value * const v);

KUILAYOUT_EXPORT kuilayout_result kuilayout_set_part(kuilayout_doc * const doc, const unsigned component, const kuilayout_part part,
    const kuilayout_value * const value)
{
    if (doc == NULL || component >= doc->components_n || part >= kuilayout_parts_n) return kuilayout_error;
    const int has = value != NULL && value->kind != kuilayout_none;
    if (has && !kuilayout__part_ok(part, value)) return kuilayout_error;
    kuilayout_component * const c = doc->components[component];
    if (kuilayout_value_equal(&c->parts[part], has ? value : NULL)) return kuilayout_ok;
    kuilayout__op * const op = kuilayout__op_new(doc, kuilayout__op_part);
    if (op == NULL) return kuilayout_alloc;
    op->index = component;
    op->attr_index = part;
    if (has && !kuilayout__copy(doc, value, &op->after)) return kuilayout_alloc;
    kuilayout__op_apply(doc, op, 1);
    kuilayout__op_push(doc);
    return kuilayout_ok;
}

static int kuilayout__identifier(const char * const s)
{
    if (s == NULL || !((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || *s == '_' || *s == '$')) return 0;
    for (const char * c = s + 1; *c != '\0'; c++)
        if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '_' || *c == '$')) return 0;
    return 1;
}

// (a component's name: an identifier starting with a capital)
static int kuilayout__component_name(const char * const s)
{
    return kuilayout__identifier(s) && s[0] >= 'A' && s[0] <= 'Z';
}

KUILAYOUT_EXPORT kuilayout_result kuilayout_add_component(kuilayout_doc * const doc, unsigned index, const char * const name)
{
    if (doc == NULL || !kuilayout__component_name(name) || kuilayout_find_component(doc, name) >= 0) return kuilayout_error;
    if (index > doc->components_n) index = doc->components_n;
    if (!kuilayout__grow(doc, (void **)&doc->components, &doc->components_cap, doc->components_n + 1u, sizeof(kuilayout_component *)))
        return kuilayout_alloc;
    kuilayout_component * const c = (kuilayout_component *)kuilayout__alloc(doc, sizeof(kuilayout_component));
    if (c == NULL) return kuilayout_alloc;
    memset(c, 0, sizeof(*c));
    if ((c->name = kuilayout__strdup(doc, name)) == NULL || (c->root = kuilayout_new_element(doc, "box")) == KUILAYOUT_NONE)
    {
        kuilayout__component_free(doc, c);
        return kuilayout_alloc;
    }
    kuilayout__op * const op = kuilayout__op_new(doc, kuilayout__op_add_component);
    if (op == NULL)
    {
        kuilayout__component_free(doc, c);
        return kuilayout_alloc;
    }
    op->index = index;
    op->component = c;
    kuilayout__op_apply(doc, op, 1);
    kuilayout__op_push(doc);
    return kuilayout_ok;
}

KUILAYOUT_EXPORT kuilayout_result kuilayout_remove_component(kuilayout_doc * const doc, const unsigned index)
{
    if (doc == NULL || index >= doc->components_n) return kuilayout_error;
    kuilayout__op * const op = kuilayout__op_new(doc, kuilayout__op_remove_component);
    if (op == NULL) return kuilayout_alloc;
    op->index = index;
    op->component = doc->components[index];
    kuilayout__op_apply(doc, op, 1);
    kuilayout__op_push(doc);
    return kuilayout_ok;
}

KUILAYOUT_EXPORT kuilayout_result kuilayout_rename_component(kuilayout_doc * const doc, const unsigned index, const char * const name)
{
    if (doc == NULL || index >= doc->components_n || !kuilayout__component_name(name)) return kuilayout_error;
    const int other = kuilayout_find_component(doc, name);
    if (other == (int)index) return kuilayout_ok;
    if (other >= 0) return kuilayout_error;
    kuilayout__op * const op = kuilayout__op_new(doc, kuilayout__op_rename);
    if (op == NULL) return kuilayout_alloc;
    op->index = index;
    if ((op->after_text = kuilayout__strdup(doc, name)) == NULL) return kuilayout_alloc;
    kuilayout__op_apply(doc, op, 1);
    kuilayout__op_push(doc);
    return kuilayout_ok;
}

// (imports copied, name added to from's (made last) or taken out of all;
// an import left empty dropped)
static int kuilayout__imports_with(const kuilayout_doc * const doc, const char * const name, const char * const from,
    kuilayout_import ** const out, unsigned * const out_n)
{
    const unsigned cap = doc->imports_n + 1u;
    kuilayout_import * const im = (kuilayout_import *)kuilayout__alloc(doc, sizeof(kuilayout_import) * cap);
    if (im == NULL) return 0;
    memset(im, 0, sizeof(kuilayout_import) * cap);
    unsigned n = 0;
    int added = 0;
    for (unsigned i = 0; i < doc->imports_n; i++)
    {
        const kuilayout_import * const src = &doc->imports[i];
        kuilayout_import * const dst = &im[n];
        const int here = from != NULL && strcmp(src->from, from) == 0;
        dst->names = (char **)kuilayout__alloc(doc, sizeof(char *) * (src->n + 1u));
        if (dst->names == NULL || (dst->from = kuilayout__strdup(doc, src->from)) == NULL) goto fail;
        n++;
        for (unsigned k = 0; k < src->n; k++)
        {
            if (strcmp(src->names[k], name) == 0) continue;
            if ((dst->names[dst->n] = kuilayout__strdup(doc, src->names[k])) == NULL) goto fail;
            dst->n++;
        }
        if (here)
        {
            if ((dst->names[dst->n] = kuilayout__strdup(doc, name)) == NULL) goto fail;
            dst->n++;
            added = 1;
        }
        if (dst->n == 0u)
        {
            kuilayout__free(doc, dst->names), kuilayout__free(doc, dst->from);
            memset(dst, 0, sizeof(*dst));
            n--;
        }
    }
    if (from != NULL && !added)
    {
        kuilayout_import * const dst = &im[n];
        dst->names = (char **)kuilayout__alloc(doc, sizeof(char *));
        if (dst->names == NULL || (dst->from = kuilayout__strdup(doc, from)) == NULL) goto fail;
        n++;
        if ((dst->names[0] = kuilayout__strdup(doc, name)) == NULL) goto fail;
        dst->n = 1;
    }
    *out = im, *out_n = n;
    return 1;
fail:
    kuilayout__imports_free((kuilayout_doc *)doc, im, n + 1u <= cap ? n + 1u : cap);
    return 0;
}

static kuilayout_result kuilayout__set_imports(kuilayout_doc * const doc, const char * const name, const char * const from)
{
    kuilayout_import * im = NULL;
    unsigned n = 0;
    if (!kuilayout__imports_with(doc, name, from, &im, &n)) return kuilayout_alloc;
    kuilayout__op * const op = kuilayout__op_new(doc, kuilayout__op_imports);
    if (op == NULL)
    {
        kuilayout__imports_free(doc, im, n);
        return kuilayout_alloc;
    }
    op->imports_after = im, op->imports_after_n = n;
    kuilayout__op_apply(doc, op, 1);
    kuilayout__op_push(doc);
    return kuilayout_ok;
}

KUILAYOUT_EXPORT kuilayout_result kuilayout_add_import(kuilayout_doc * const doc, const char * const name, const char * const from)
{
    if (doc == NULL || !kuilayout__identifier(name) || from == NULL || from[0] == '\0' || strcmp(from, "kui/layout") == 0)
        return kuilayout_error;
    for (unsigned i = 0; i < doc->imports_n; i++)
        for (unsigned k = 0; k < doc->imports[i].n; k++)
            if (strcmp(doc->imports[i].names[k], name) == 0) return strcmp(doc->imports[i].from, from) == 0 ? kuilayout_ok : kuilayout_error;
    return kuilayout__set_imports(doc, name, from);
}

KUILAYOUT_EXPORT kuilayout_result kuilayout_remove_import(kuilayout_doc * const doc, const char * const name)
{
    if (doc == NULL || name == NULL) return kuilayout_error;
    for (unsigned i = 0; i < doc->imports_n; i++)
        for (unsigned k = 0; k < doc->imports[i].n; k++)
            if (strcmp(doc->imports[i].names[k], name) == 0) return kuilayout__set_imports(doc, name, NULL);
    return kuilayout_ok;
}

/* ---- the document ---- */

static void kuilayout__clear(kuilayout_doc * const doc)
{
    for (unsigned i = 0; i < doc->ops_n; i++) kuilayout__op_free(doc, &doc->ops[i], i < doc->ops_done);
    kuilayout__free(doc, doc->ops);
    for (unsigned i = 0; i < doc->components_n; i++) kuilayout__component_free(doc, doc->components[i]);
    kuilayout__free(doc, doc->components);
    for (unsigned i = 0; i < doc->nodes_n; i++) kuilayout__node_free(doc, &doc->nodes[i]);
    kuilayout__free(doc, doc->nodes);
    kuilayout__imports_free(doc, doc->imports, doc->imports_n);
    kuilayout__free(doc, doc->header);
    const mems_allocator allocator = doc->allocator;
    memset(doc, 0, sizeof(*doc));
    doc->allocator = allocator;
}

KUILAYOUT_EXPORT kuilayout_result kuilayout_doc_init_alloc(kuilayout_doc ** const out, const mems_allocator * const allocator)
{
    if (out == NULL || allocator == NULL) return kuilayout_error;
    *out = NULL;
    kuilayout_doc * const doc = (kuilayout_doc *)mems_allocator_alloc(allocator, MEMS_ALIGNOF(kuilayout_doc), sizeof(kuilayout_doc));
    if (doc == NULL) return kuilayout_alloc;
    memset(doc, 0, sizeof(*doc));
    doc->allocator = *allocator;
    *out = doc;
    return kuilayout_ok;
}

KUILAYOUT_EXPORT void kuilayout_doc_deinit_alloc(kuilayout_doc * const doc, const mems_allocator * const allocator)
{
    if (doc == NULL) return;
    kuilayout__clear(doc);
    mems_allocator_free(allocator != NULL ? allocator : &doc->allocator, doc);
}

KUILAYOUT_EXPORT void kuilayout_free_text(const kuilayout_doc * const doc, char * const text)
{
    if (doc != NULL) kuilayout__free(doc, text);
}

/* ---- reading ---- */

typedef struct kuilayout__reader
{
    kuilayout_doc * doc;
    const char * s, * end, * at;
    unsigned line, column;
    kuilayout_problem * problem;
    int failed, no_memory;
} kuilayout__reader;

static void kuilayout__fail(kuilayout__reader * const r, const char * const format, ...)
{
    if (r->failed) return;
    r->failed = 1;
    if (r->problem == NULL) return;
    r->problem->line = r->line, r->problem->column = r->column;
    va_list args;
    va_start(args, format);
    vsnprintf(r->problem->message, sizeof(r->problem->message), format, args);
    va_end(args);
}

static void kuilayout__oom(kuilayout__reader * const r)
{
    r->no_memory = 1;
    kuilayout__fail(r, "out of memory");
}

static int kuilayout__more(const kuilayout__reader * const r)
{
    return !r->failed && r->at < r->end;
}

static char kuilayout__peek_at(const kuilayout__reader * const r, const size_t k)
{
    return r->at + k < r->end ? r->at[k] : '\0';
}

static void kuilayout__step(kuilayout__reader * const r)
{
    if (r->at >= r->end) return;
    if (*r->at == '\n') r->line++, r->column = 1;
    else r->column++;
    r->at++;
}

static int kuilayout__space(const char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

// (spaces skipped; comments too where allowed, else an error)
static void kuilayout__skip(kuilayout__reader * const r, const int comments)
{
    while (kuilayout__more(r))
    {
        const char c = *r->at;
        if (kuilayout__space(c)) kuilayout__step(r);
        else if (c == '/' && (kuilayout__peek_at(r, 1) == '/' || kuilayout__peek_at(r, 1) == '*'))
        {
            if (!comments)
            {
                kuilayout__fail(r, "a comment here would be lost (comments go above a component, or in JSX as {/* */})");
                return;
            }
            if (kuilayout__peek_at(r, 1) == '/') while (kuilayout__more(r) && *r->at != '\n') kuilayout__step(r);
            else
            {
                kuilayout__step(r), kuilayout__step(r);
                while (kuilayout__more(r) && !(*r->at == '*' && kuilayout__peek_at(r, 1) == '/')) kuilayout__step(r);
                kuilayout__step(r), kuilayout__step(r);
            }
        }
        else break;
    }
}

static int kuilayout__ident_start(const char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '$';
}

static int kuilayout__ident_char(const char c)
{
    return kuilayout__ident_start(c) || (c >= '0' && c <= '9');
}

// (an identifier read: its text, made; NULL: none there)
static char * kuilayout__ident(kuilayout__reader * const r)
{
    if (!kuilayout__more(r) || !kuilayout__ident_start(*r->at))
    {
        kuilayout__fail(r, "a name expected");
        return NULL;
    }
    const char * const start = r->at;
    while (kuilayout__more(r) && kuilayout__ident_char(*r->at)) kuilayout__step(r);
    char * const out = kuilayout__strndup(r->doc, start, (size_t)(r->at - start));
    if (out == NULL) kuilayout__oom(r);
    return out;
}

// (whether the word's next, not followed by a name's character: it's read)
static int kuilayout__word(kuilayout__reader * const r, const char * const word)
{
    const size_t n = strlen(word);
    if ((size_t)(r->end - r->at) < n || memcmp(r->at, word, n) != 0) return 0;
    if (r->at + n < r->end && kuilayout__ident_char(r->at[n])) return 0;
    for (size_t i = 0; i < n; i++) kuilayout__step(r);
    return 1;
}

static int kuilayout__punct(kuilayout__reader * const r, const char c)
{
    if (kuilayout__more(r) && *r->at == c)
    {
        kuilayout__step(r);
        return 1;
    }
    return 0;
}

static void kuilayout__expect(kuilayout__reader * const r, const char c, const int comments)
{
    kuilayout__skip(r, comments);
    if (!kuilayout__punct(r, c)) kuilayout__fail(r, "'%c' expected", c);
}

static void kuilayout__expect_word(kuilayout__reader * const r, const char * const word)
{
    kuilayout__skip(r, 0);
    if (!kuilayout__word(r, word)) kuilayout__fail(r, "'%s' expected", word);
}

// (a growing text)
typedef struct kuilayout__buf
{
    const kuilayout_doc * doc;
    char * s;
    size_t n, cap;
    int failed;
} kuilayout__buf;

static void kuilayout__put(kuilayout__buf * const b, const char * const s, const size_t n)
{
    if (b->failed) return;
    if (b->n + n + 1u > b->cap)
    {
        size_t next = b->cap > 0u ? b->cap : 256u;
        while (b->n + n + 1u > next) next *= 2u;
        char * const grown = (char *)mems_allocator_realloc(&b->doc->allocator, b->s, MEMS_ALIGN_DEFAULT, next);
        if (grown == NULL)
        {
            b->failed = 1;
            return;
        }
        b->s = grown, b->cap = next;
    }
    memcpy(b->s + b->n, s, n);
    b->n += n;
    b->s[b->n] = '\0';
}

static void kuilayout__puts(kuilayout__buf * const b, const char * const s)
{
    kuilayout__put(b, s, strlen(s));
}

static void kuilayout__putc(kuilayout__buf * const b, const char c)
{
    kuilayout__put(b, &c, 1u);
}

// (a UTF-8 encoded codepoint)
static void kuilayout__put_utf8(kuilayout__buf * const b, const unsigned cp)
{
    char u[4];
    size_t n;
    if (cp < 0x80u) u[0] = (char)cp, n = 1;
    else if (cp < 0x800u) u[0] = (char)(0xc0u | (cp >> 6)), u[1] = (char)(0x80u | (cp & 0x3fu)), n = 2;
    else if (cp < 0x10000u)
        u[0] = (char)(0xe0u | (cp >> 12)), u[1] = (char)(0x80u | ((cp >> 6) & 0x3fu)), u[2] = (char)(0x80u | (cp & 0x3fu)), n = 3;
    else
        u[0] = (char)(0xf0u | (cp >> 18)), u[1] = (char)(0x80u | ((cp >> 12) & 0x3fu)), u[2] = (char)(0x80u | ((cp >> 6) & 0x3fu)),
        u[3] = (char)(0x80u | (cp & 0x3fu)), n = 4;
    kuilayout__put(b, u, n);
}

static int kuilayout__hex(const char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

// (a JS string literal, '...' or "...": its text, made)
static char * kuilayout__string(kuilayout__reader * const r)
{
    const char q = kuilayout__more(r) ? *r->at : '\0';
    if (q != '"' && q != '\'')
    {
        kuilayout__fail(r, "a string expected");
        return NULL;
    }
    kuilayout__step(r);
    kuilayout__buf b = { .doc = r->doc };
    kuilayout__put(&b, "", 0);
    while (kuilayout__more(r) && *r->at != q)
    {
        char c = *r->at;
        if (c == '\n')
        {
            kuilayout__fail(r, "a string's end expected");
            break;
        }
        if (c != '\\')
        {
            kuilayout__putc(&b, c);
            kuilayout__step(r);
            continue;
        }
        kuilayout__step(r);
        c = kuilayout__more(r) ? *r->at : '\0';
        kuilayout__step(r);
        switch (c)
        {
            case 'n': kuilayout__putc(&b, '\n'); break;
            case 't': kuilayout__putc(&b, '\t'); break;
            case 'r': kuilayout__putc(&b, '\r'); break;
            case 'b': kuilayout__putc(&b, '\b'); break;
            case 'f': kuilayout__putc(&b, '\f'); break;
            case 'v': kuilayout__putc(&b, '\v'); break;
            case '0': kuilayout__putc(&b, '\0'); break;
            case 'u':
            {
                unsigned cp = 0;
                int k = 0;
                for (; k < 4; k++)
                {
                    const int h = kuilayout__hex(kuilayout__more(r) ? *r->at : '\0');
                    if (h < 0) break;
                    cp = cp * 16u + (unsigned)h;
                    kuilayout__step(r);
                }
                if (k < 4) kuilayout__fail(r, "a \\u escape's four hex digits expected");
                kuilayout__put_utf8(&b, cp);
                break;
            }
            default: kuilayout__putc(&b, c); break;
        }
    }
    if (!kuilayout__punct(r, q)) kuilayout__fail(r, "a string's end expected");
    if (b.failed) kuilayout__oom(r);
    if (r->failed)
    {
        kuilayout__free(r->doc, b.s);
        return NULL;
    }
    return b.s;
}

static void kuilayout__expr(kuilayout__reader * const r, kuilayout_value * const out);

// (an object literal's members, after its '{', to its '}')
static void kuilayout__object(kuilayout__reader * const r, kuilayout_value * const out)
{
    out->kind = kuilayout_object;
    for (;;)
    {
        kuilayout__skip(r, 0);
        if (!kuilayout__more(r) || kuilayout__punct(r, '}')) break;
        char * key = NULL;
        if (*r->at == '"' || *r->at == '\'') key = kuilayout__string(r);
        else key = kuilayout__ident(r);
        if (key == NULL) return;
        for (unsigned i = 0; i < out->n; i++) if (strcmp(out->keys[i], key) == 0) kuilayout__fail(r, "'%s' twice", key);
        kuilayout__expect(r, ':', 0);
        kuilayout_value v;
        memset(&v, 0, sizeof(v));
        kuilayout__expr(r, &v);
        if (r->failed || !kuilayout__push(r->doc, out, key, &v))
        {
            if (!r->failed) kuilayout__oom(r);
            kuilayout__free(r->doc, key);
            kuilayout_value_free(r->doc, &v);
            return;
        }
        kuilayout__skip(r, 0);
        if (kuilayout__punct(r, ',')) continue;
        kuilayout__expect(r, '}', 0);
        break;
    }
}

// (items to close, after the opener: an array's or a call's)
static void kuilayout__items(kuilayout__reader * const r, kuilayout_value * const out, const char close)
{
    for (;;)
    {
        kuilayout__skip(r, 0);
        if (!kuilayout__more(r) || kuilayout__punct(r, close)) break;
        kuilayout_value v;
        memset(&v, 0, sizeof(v));
        kuilayout__expr(r, &v);
        if (r->failed || !kuilayout__push(r->doc, out, NULL, &v))
        {
            if (!r->failed) kuilayout__oom(r);
            kuilayout_value_free(r->doc, &v);
            return;
        }
        kuilayout__skip(r, 0);
        if (kuilayout__punct(r, ',')) continue;
        kuilayout__expect(r, close, 0);
        break;
    }
}

static void kuilayout__expr(kuilayout__reader * const r, kuilayout_value * const out)
{
    memset(out, 0, sizeof(*out));
    kuilayout__skip(r, 0);
    out->line = r->line, out->column = r->column;
    if (!kuilayout__more(r))
    {
        kuilayout__fail(r, "an expression expected");
        return;
    }
    const char c = *r->at;
    if (c == '"' || c == '\'')
    {
        out->kind = kuilayout_string;
        out->text = kuilayout__string(r);
        return;
    }
    if (c == '-' || c == '.' || (c >= '0' && c <= '9'))
    {
        // (a number; a minus only before one)
        const char * const start = r->at;
        if (c == '-') kuilayout__step(r);
        const char * const digits = r->at;
        while (kuilayout__more(r) && ((*r->at >= '0' && *r->at <= '9') || *r->at == '.' || *r->at == 'e' || *r->at == 'E' ||
            ((*r->at == '+' || *r->at == '-') && (r->at[-1] == 'e' || r->at[-1] == 'E')))) kuilayout__step(r);
        char tmp[64];
        const size_t n = (size_t)(r->at - start);
        if (r->at == digits || n >= sizeof(tmp))
        {
            kuilayout__fail(r, "a number expected");
            return;
        }
        memcpy(tmp, start, n);
        tmp[n] = '\0';
        char * end = NULL;
        out->kind = kuilayout_number;
        out->number = strtod(tmp, &end);
        if (end != tmp + n) kuilayout__fail(r, "'%s' isn't a number", tmp);
        return;
    }
    if (c == '{')
    {
        kuilayout__step(r);
        kuilayout__object(r, out);
        return;
    }
    if (c == '[')
    {
        kuilayout__step(r);
        out->kind = kuilayout_array;
        kuilayout__items(r, out, ']');
        return;
    }
    if (!kuilayout__ident_start(c))
    {
        kuilayout__fail(r, "an expression expected (a string, number, name, call, object or array)");
        return;
    }
    if (kuilayout__word(r, "true")) { out->kind = kuilayout_bool, out->boolean = 1; return; }
    if (kuilayout__word(r, "false")) { out->kind = kuilayout_bool, out->boolean = 0; return; }
    if (kuilayout__word(r, "null")) { out->kind = kuilayout_null; return; }
    // a path, or a call
    kuilayout__buf b = { .doc = r->doc };
    for (;;)
    {
        char * const part = kuilayout__ident(r);
        if (part == NULL) break;
        kuilayout__puts(&b, part);
        kuilayout__free(r->doc, part);
        if (kuilayout__more(r) && *r->at == '.' && kuilayout__ident_start(kuilayout__peek_at(r, 1)))
        {
            kuilayout__step(r);
            kuilayout__putc(&b, '.');
            continue;
        }
        break;
    }
    if (b.failed) kuilayout__oom(r);
    out->text = b.s;
    if (r->failed) return;
    kuilayout__skip(r, 0);
    if (kuilayout__punct(r, '('))
    {
        if (strchr(out->text, '.') != NULL) kuilayout__fail(r, "a call is of a plain name ('%s')", out->text);
        out->kind = kuilayout_call;
        kuilayout__items(r, out, ')');
        return;
    }
    out->kind = kuilayout_ref;
}

KUILAYOUT_EXPORT kuilayout_result kuilayout_parse_value(kuilayout_doc * const doc, const char * const text, kuilayout_value * const out,
    kuilayout_problem * const problem)
{
    if (doc == NULL || text == NULL || out == NULL) return kuilayout_error;
    kuilayout__reader r = { .doc = doc, .s = text, .end = text + strlen(text), .at = text, .line = 1, .column = 1, .problem = problem };
    kuilayout__expr(&r, out);
    kuilayout__skip(&r, 0);
    if (!r.failed && r.at < r.end) kuilayout__fail(&r, "one expression expected");
    if (r.failed)
    {
        kuilayout_value_free(doc, out);
        return r.no_memory ? kuilayout_alloc : kuilayout_error;
    }
    return kuilayout_ok;
}

/* ---- reading JSX ---- */

// (JSX's text, as its whitespace rules leave it (React's): each line's
// tabs as spaces; leading spaces trimmed but the first line's, trailing but
// the last's; lines left empty dropped; the rest joined by a space. NULL:
// nothing left)
static char * kuilayout__jsx_text(kuilayout__reader * const r, const char * const s, const char * const end)
{
    // (its last line with more than spaces)
    int last_full = -1, lines = 0;
    for (const char * p = s; ; lines++)
    {
        const char * e = p;
        while (e < end && *e != '\n' && *e != '\r') e++;
        for (const char * q = p; q < e; q++) if (*q != ' ' && *q != '\t') { last_full = lines; break; }
        if (e >= end) break;
        p = e + (e[0] == '\r' && e + 1 < end && e[1] == '\n' ? 2 : 1);
    }
    kuilayout__buf b = { .doc = r->doc };
    int line = 0;
    for (const char * p = s; ; line++)
    {
        const char * e = p;
        while (e < end && *e != '\n' && *e != '\r') e++;
        const char * a = p, * z = e;
        if (line > 0) while (a < z && (*a == ' ' || *a == '\t')) a++;
        if (line < lines) while (z > a && (z[-1] == ' ' || z[-1] == '\t')) z--;
        if (z > a)
        {
            for (const char * q = a; q < z; q++) kuilayout__putc(&b, *q == '\t' ? ' ' : *q);
            if (line != last_full) kuilayout__putc(&b, ' ');
        }
        if (e >= end) break;
        p = e + (e[0] == '\r' && e + 1 < end && e[1] == '\n' ? 2 : 1);
    }
    if (b.failed)
    {
        kuilayout__free(r->doc, b.s);
        kuilayout__oom(r);
        return NULL;
    }
    return b.s;
}

static unsigned kuilayout__jsx_element(kuilayout__reader * const r);

// (a node made and added to parent's children)
static int kuilayout__child(kuilayout__reader * const r, const unsigned parent, const unsigned child)
{
    if (child == KUILAYOUT_NONE) return 0;
    if (!kuilayout__link(r->doc, parent, (unsigned)-1, child))
    {
        kuilayout__oom(r);
        return 0;
    }
    return 1;
}

// (an element's children, after its '>', to its closing tag)
static void kuilayout__jsx_children(kuilayout__reader * const r, const unsigned parent, const char * const tag)
{
    while (kuilayout__more(r))
    {
        const char c = *r->at;
        if (c == '<')
        {
            if (kuilayout__peek_at(r, 1) == '/')
            {
                kuilayout__step(r), kuilayout__step(r);
                kuilayout__skip(r, 0);
                const char * const name = r->at;
                while (kuilayout__more(r) && (kuilayout__ident_char(*r->at) || *r->at == '-' || *r->at == '.')) kuilayout__step(r);
                if ((size_t)(r->at - name) != strlen(tag) || memcmp(name, tag, strlen(tag)) != 0)
                    kuilayout__fail(r, "</%s> expected", tag);
                kuilayout__expect(r, '>', 0);
                return;
            }
            if (!kuilayout__child(r, parent, kuilayout__jsx_element(r))) return;
            continue;
        }
        if (c == '{')
        {
            const unsigned line = r->line, column = r->column;
            kuilayout__step(r);
            while (kuilayout__more(r) && kuilayout__space(*r->at)) kuilayout__step(r);
            if (kuilayout__more(r) && *r->at == '/' && kuilayout__peek_at(r, 1) == '*')
            {
                // {/* a comment */}
                kuilayout__step(r), kuilayout__step(r);
                const char * const start = r->at;
                while (kuilayout__more(r) && !(*r->at == '*' && kuilayout__peek_at(r, 1) == '/')) kuilayout__step(r);
                const char * const stop = r->at;
                kuilayout__step(r), kuilayout__step(r);
                kuilayout__expect(r, '}', 0);
                // (its text trimmed: written as {/* text */})
                const char * a = start, * z = stop;
                while (a < z && kuilayout__space(*a)) a++;
                while (z > a && kuilayout__space(z[-1])) z--;
                const unsigned id = kuilayout__new_node(r->doc, kuilayout_comment);
                if (id == KUILAYOUT_NONE || (kuilayout__node(r->doc, id)->text = kuilayout__strndup(r->doc, a, (size_t)(z - a))) == NULL)
                {
                    kuilayout__oom(r);
                    return;
                }
                kuilayout__node(r->doc, id)->line = line, kuilayout__node(r->doc, id)->column = column;
                if (!kuilayout__child(r, parent, id)) return;
                continue;
            }
            kuilayout_value v;
            kuilayout__expr(r, &v);
            kuilayout__expect(r, '}', 0);
            if (r->failed)
            {
                kuilayout_value_free(r->doc, &v);
                return;
            }
            // (a string's a text: {"text"})
            const int text = v.kind == kuilayout_string;
            const unsigned id = kuilayout__new_node(r->doc, text ? kuilayout_text : kuilayout_expr);
            if (id == KUILAYOUT_NONE)
            {
                kuilayout_value_free(r->doc, &v);
                kuilayout__oom(r);
                return;
            }
            kuilayout_node * const n = kuilayout__node(r->doc, id);
            n->line = line, n->column = column;
            if (text) n->text = v.text, v.text = NULL, kuilayout_value_free(r->doc, &v);
            else n->value = v;
            if (!kuilayout__child(r, parent, id)) return;
            continue;
        }
        if (c == '}' || c == '>')
        {
            kuilayout__fail(r, "'%c' in text: write it as {\"%c\"}", c, c);
            return;
        }
        // text, to the next '<' or '{'
        const unsigned line = r->line, column = r->column;
        const char * const start = r->at;
        while (kuilayout__more(r) && *r->at != '<' && *r->at != '{' && *r->at != '}' && *r->at != '>') kuilayout__step(r);
        char * const t = kuilayout__jsx_text(r, start, r->at);
        if (r->failed) return;
        if (t == NULL || t[0] == '\0')
        {
            kuilayout__free(r->doc, t);
            continue;
        }
        const unsigned id = kuilayout__new_node(r->doc, kuilayout_text);
        if (id == KUILAYOUT_NONE)
        {
            kuilayout__free(r->doc, t);
            kuilayout__oom(r);
            return;
        }
        kuilayout_node * const n = kuilayout__node(r->doc, id);
        n->text = t, n->line = line, n->column = column;
        if (!kuilayout__child(r, parent, id)) return;
    }
    kuilayout__fail(r, "</%s> expected", tag);
}

// (an element at '<': its node)
static unsigned kuilayout__jsx_element(kuilayout__reader * const r)
{
    const unsigned line = r->line, column = r->column;
    if (!kuilayout__punct(r, '<'))
    {
        kuilayout__fail(r, "an element expected");
        return KUILAYOUT_NONE;
    }
    kuilayout__skip(r, 0);
    if (kuilayout__more(r) && *r->at == '>')
    {
        kuilayout__fail(r, "no fragments (<>): one element");
        return KUILAYOUT_NONE;
    }
    char * const tag = kuilayout__ident(r);
    if (tag == NULL) return KUILAYOUT_NONE;
    const unsigned id = kuilayout__new_node(r->doc, kuilayout_element);
    if (id == KUILAYOUT_NONE)
    {
        kuilayout__free(r->doc, tag);
        kuilayout__oom(r);
        return KUILAYOUT_NONE;
    }
    {
        kuilayout_node * const n = kuilayout__node(r->doc, id);
        n->tag = tag, n->line = line, n->column = column;
    }
    for (;;)
    {
        kuilayout__skip(r, 0);
        if (!kuilayout__more(r)) break;
        if (*r->at == '/')
        {
            kuilayout__step(r);
            kuilayout__expect(r, '>', 0);
            return r->failed ? KUILAYOUT_NONE : id;
        }
        if (*r->at == '>')
        {
            kuilayout__step(r);
            kuilayout__jsx_children(r, id, tag);
            return r->failed ? KUILAYOUT_NONE : id;
        }
        // an attribute: name (with '-'), then ="...", ={...} or nothing
        if (!kuilayout__ident_start(*r->at))
        {
            kuilayout__fail(r, "an attribute expected");
            break;
        }
        const unsigned aline = r->line, acolumn = r->column;
        const char * const start = r->at;
        while (kuilayout__more(r) && (kuilayout__ident_char(*r->at) || *r->at == '-')) kuilayout__step(r);
        char * const name = kuilayout__strndup(r->doc, start, (size_t)(r->at - start));
        if (name == NULL)
        {
            kuilayout__oom(r);
            break;
        }
        if (kuilayout_attr_of(r->doc, id, name) != NULL) kuilayout__fail(r, "'%s' twice", name);
        kuilayout_value v;
        memset(&v, 0, sizeof(v));
        kuilayout__skip(r, 0);
        if (kuilayout__punct(r, '='))
        {
            kuilayout__skip(r, 0);
            if (kuilayout__more(r) && (*r->at == '"' || *r->at == '\''))
            {
                // (JSX's attribute strings have no escapes)
                const char q = *r->at;
                v.line = r->line, v.column = r->column;
                kuilayout__step(r);
                const char * const s = r->at;
                while (kuilayout__more(r) && *r->at != q) kuilayout__step(r);
                v.kind = kuilayout_string;
                if ((v.text = kuilayout__strndup(r->doc, s, (size_t)(r->at - s))) == NULL) kuilayout__oom(r);
                if (!kuilayout__punct(r, q)) kuilayout__fail(r, "a string's end expected");
            }
            else if (kuilayout__punct(r, '{'))
            {
                kuilayout__expr(r, &v);
                kuilayout__expect(r, '}', 0);
            }
            else kuilayout__fail(r, "a string or {expression} expected");
        }
        else v = kuilayout_bool_value(1), v.line = aline, v.column = acolumn;
        kuilayout_node * const n = kuilayout__node(r->doc, id);
        if (r->failed || !kuilayout__grow(r->doc, (void **)&n->attrs, &n->attrs_cap, n->attrs_n + 1u, sizeof(kuilayout_attr)))
        {
            if (!r->failed) kuilayout__oom(r);
            kuilayout__free(r->doc, name);
            kuilayout_value_free(r->doc, &v);
            break;
        }
        n->attrs[n->attrs_n].name = name;
        n->attrs[n->attrs_n].value = v;
        n->attrs_n++;
    }
    if (!r->failed) kuilayout__fail(r, "an element's end expected");
    return KUILAYOUT_NONE;
}

/* ---- reading the file ---- */

static const char * const kuilayout__part_names[kuilayout_parts_n] = {
    "props", "events", "slots", "variants", "hosts", "breakpoints", "css",
};

// (whether a type's one the format has: string, number, bool, color,
// image, list<T>, enum<a|b>, or a component's name)
static int kuilayout__type_ok(const char * const t)
{
    if (t == NULL) return 0;
    static const char * const plain[] = { "string", "number", "bool", "color", "image" };
    for (size_t i = 0; i < sizeof(plain) / sizeof(plain[0]); i++) if (strcmp(t, plain[i]) == 0) return 1;
    const size_t n = strlen(t);
    if (n > 6u && strncmp(t, "list<", 5) == 0 && t[n - 1u] == '>')
    {
        char inner[128];
        if (n - 6u >= sizeof(inner)) return 0;
        memcpy(inner, t + 5, n - 6u);
        inner[n - 6u] = '\0';
        return kuilayout__type_ok(inner);
    }
    if (n > 6u && strncmp(t, "enum<", 5) == 0 && t[n - 1u] == '>')
    {
        // (names between |)
        const char * p = t + 5;
        while (p < t + n - 1u)
        {
            const char * q = p;
            while (q < t + n - 1u && *q != '|') q++;
            if (q == p || !kuilayout__ident_start(*p)) return 0;
            for (const char * c = p; c < q; c++) if (!kuilayout__ident_char(*c)) return 0;
            p = q + (q < t + n - 1u ? 1 : 0);
            if (q < t + n - 1u && p >= t + n - 1u) return 0;
        }
        return 1;
    }
    return kuilayout__component_name(t);
}

static int kuilayout__strings(const kuilayout_value * const v)
{
    if (v->kind != kuilayout_array) return 0;
    for (unsigned i = 0; i < v->n; i++) if (v->items[i].kind != kuilayout_string || !kuilayout__identifier(v->items[i].text)) return 0;
    for (unsigned i = 0; i < v->n; i++) for (unsigned k = 0; k < i; k++) if (strcmp(v->items[i].text, v->items[k].text) == 0) return 0;
    return 1;
}

// (whether a part's value has its shape)
static int kuilayout__part_ok(const kuilayout_part part, const kuilayout_value * const v)
{
    switch (part)
    {
        case kuilayout_props:
            if (v->kind != kuilayout_object) return 0;
            for (unsigned i = 0; i < v->n; i++)
            {
                const kuilayout_value * const p = &v->items[i];
                const kuilayout_value * const type = kuilayout__member(p, "type");
                if (!kuilayout__identifier(v->keys[i]) || type == NULL || type->kind != kuilayout_string || !kuilayout__type_ok(type->text))
                    return 0;
            }
            return 1;
        case kuilayout_events:
            if (v->kind != kuilayout_object) return 0;
            for (unsigned i = 0; i < v->n; i++)
            {
                if (!kuilayout__identifier(v->keys[i]) || v->items[i].kind != kuilayout_array) return 0;
                for (unsigned k = 0; k < v->items[i].n; k++)
                    if (v->items[i].items[k].kind != kuilayout_string || !kuilayout__type_ok(v->items[i].items[k].text)) return 0;
            }
            return 1;
        case kuilayout_slots:
        case kuilayout_hosts:
            return kuilayout__strings(v);
        case kuilayout_variants:
        case kuilayout_breakpoints:
            if (v->kind != kuilayout_object) return 0;
            for (unsigned i = 0; i < v->n; i++)
                if (!kuilayout__identifier(v->keys[i]) || v->items[i].kind != kuilayout_string || v->items[i].text[0] == '\0') return 0;
            return 1;
        case kuilayout_css:
            return v->kind == kuilayout_string && strchr(v->text, '`') == NULL && strstr(v->text, "${") == NULL &&
                strchr(v->text, '\\') == NULL;
    }
    return 0;
}

// (a part's call: name(args), after the part's key and ':')
static void kuilayout__part(kuilayout__reader * const r, kuilayout_component * const c, const kuilayout_part part)
{
    kuilayout_value * const out = &c->parts[part];
    kuilayout__skip(r, 0);
    out->line = r->line, out->column = r->column;
    if (part == kuilayout_css)
    {
        // a template: its text as it is
        if (!kuilayout__punct(r, '`'))
        {
            kuilayout__fail(r, "css's template (`...`) expected");
            return;
        }
        const char * const s = r->at;
        while (kuilayout__more(r) && *r->at != '`')
        {
            if (*r->at == '\\' || (*r->at == '$' && kuilayout__peek_at(r, 1) == '{'))
            {
                kuilayout__fail(r, "css has no ${} or escapes");
                return;
            }
            kuilayout__step(r);
        }
        out->kind = kuilayout_string;
        if ((out->text = kuilayout__strndup(r->doc, s, (size_t)(r->at - s))) == NULL) kuilayout__oom(r);
        if (!kuilayout__punct(r, '`')) kuilayout__fail(r, "css's template's end expected");
        return;
    }
    kuilayout__expect_word(r, kuilayout__part_names[part]);
    kuilayout__expect(r, '(', 0);
    kuilayout_value args;
    memset(&args, 0, sizeof(args));
    args.kind = kuilayout_call;
    kuilayout__items(r, &args, ')');
    if (r->failed)
    {
        kuilayout_value_free(r->doc, &args);
        return;
    }
    if (part == kuilayout_props)
    {
        // props({ name: "type" }, { name: sample }): as { name: { type, sample } }
        const kuilayout_value * const types = args.n > 0u ? &args.items[0] : NULL;
        const kuilayout_value * const samples = args.n > 1u ? &args.items[1] : NULL;
        if (types == NULL || types->kind != kuilayout_object || args.n > 2u || (samples != NULL && samples->kind != kuilayout_object))
            kuilayout__fail(r, "props({ name: \"type\" }, { name: sample }) expected");
        else
        {
            out->kind = kuilayout_object;
            for (unsigned i = 0; i < types->n && !r->failed; i++)
            {
                kuilayout_value p;
                memset(&p, 0, sizeof(p));
                p.kind = kuilayout_object;
                kuilayout_value t;
                memset(&t, 0, sizeof(t));
                char * const k_type = kuilayout__strdup(r->doc, "type");
                char * const key = kuilayout__strdup(r->doc, types->keys[i]);
                if (k_type == NULL || key == NULL || !kuilayout__copy(r->doc, &types->items[i], &t) || !kuilayout__push(r->doc, &p, k_type, &t))
                {
                    kuilayout__free(r->doc, k_type), kuilayout__free(r->doc, key);
                    kuilayout_value_free(r->doc, &t);
                    kuilayout_value_free(r->doc, &p);
                    kuilayout__oom(r);
                    break;
                }
                const kuilayout_value * const sample = kuilayout__member(samples, types->keys[i]);
                if (sample != NULL)
                {
                    kuilayout_value s;
                    memset(&s, 0, sizeof(s));
                    char * const k_sample = kuilayout__strdup(r->doc, "sample");
                    if (k_sample == NULL || !kuilayout__copy(r->doc, sample, &s) || !kuilayout__push(r->doc, &p, k_sample, &s))
                    {
                        kuilayout__free(r->doc, k_sample), kuilayout__free(r->doc, key);
                        kuilayout_value_free(r->doc, &s);
                        kuilayout_value_free(r->doc, &p);
                        kuilayout__oom(r);
                        break;
                    }
                }
                if (!kuilayout__push(r->doc, out, key, &p))
                {
                    kuilayout__free(r->doc, key);
                    kuilayout_value_free(r->doc, &p);
                    kuilayout__oom(r);
                }
            }
            for (unsigned i = 0; samples != NULL && i < samples->n && !r->failed; i++)
                if (kuilayout__member(types, samples->keys[i]) == NULL) kuilayout__fail(r, "a sample for '%s', no such prop", samples->keys[i]);
        }
    }
    else if (args.n != 1u) kuilayout__fail(r, "%s(...) takes one value", kuilayout__part_names[part]);
    else
    {
        *out = args.items[0];
        memset(&args.items[0], 0, sizeof(args.items[0]));
    }
    kuilayout_value_free(r->doc, &args);
    if (!r->failed && !kuilayout__part_ok(part, out)) kuilayout__fail(r, "%s isn't as it's written (see kuilayout.h's format)", kuilayout__part_names[part]);
}

// (a component's render: ({ a, b }) => (<element>) or () => <element>)
static void kuilayout__render(kuilayout__reader * const r, kuilayout_component * const c)
{
    kuilayout__expect(r, '(', 0);
    kuilayout__skip(r, 0);
    if (kuilayout__punct(r, '{'))
    {
        for (;;)
        {
            kuilayout__skip(r, 0);
            if (!kuilayout__more(r) || kuilayout__punct(r, '}')) break;
            char * const name = kuilayout__ident(r);
            if (name == NULL) return;
            if (kuilayout__member(&c->parts[kuilayout_props], name) == NULL) kuilayout__fail(r, "'%s' isn't a prop", name);
            kuilayout__free(r->doc, name);
            kuilayout__skip(r, 0);
            if (kuilayout__punct(r, ',')) continue;
            kuilayout__expect(r, '}', 0);
            break;
        }
    }
    kuilayout__expect(r, ')', 0);
    kuilayout__skip(r, 0);
    if (!kuilayout__punct(r, '=') || !kuilayout__punct(r, '>')) kuilayout__fail(r, "'=>' expected");
    kuilayout__skip(r, 0);
    const int paren = kuilayout__punct(r, '(');
    kuilayout__skip(r, 0);
    if (r->failed) return;
    c->root = kuilayout__jsx_element(r);
    if (paren) kuilayout__expect(r, ')', 0);
}

// (the // lines just before here, from a start: their text, trimmed of the
// blank lines around them; NULL: none)
static char * kuilayout__comment_lines(kuilayout__reader * const r, const char * const s, const char * const end)
{
    const char * a = s, * z = end;
    while (a < z && kuilayout__space(*a)) a++;
    while (z > a && kuilayout__space(z[-1])) z--;
    if (a == z) return NULL;
    // (each line a // comment)
    for (const char * p = a; p < z;)
    {
        while (p < z && (*p == ' ' || *p == '\t')) p++;
        if (z - p < 2 || p[0] != '/' || p[1] != '/')
        {
            kuilayout__fail(r, "only // comments go above a component");
            return NULL;
        }
        while (p < z && *p != '\n') p++;
        while (p < z && kuilayout__space(*p)) p++;
    }
    // (each line's indentation dropped)
    kuilayout__buf b = { .doc = r->doc };
    for (const char * p = a; p < z;)
    {
        while (p < z && (*p == ' ' || *p == '\t')) p++;
        const char * e = p;
        while (e < z && *e != '\n' && *e != '\r') e++;
        const char * t = e;
        while (t > p && (t[-1] == ' ' || t[-1] == '\t')) t--;
        if (b.n > 0u) kuilayout__putc(&b, '\n');
        kuilayout__put(&b, p, (size_t)(t - p));
        p = e;
        while (p < z && kuilayout__space(*p)) p++;
    }
    if (b.failed) kuilayout__oom(r);
    return b.s;
}

static void kuilayout__import(kuilayout__reader * const r)
{
    kuilayout__expect(r, '{', 0);
    kuilayout_import im;
    memset(&im, 0, sizeof(im));
    unsigned cap = 0;
    for (;;)
    {
        kuilayout__skip(r, 0);
        if (!kuilayout__more(r) || kuilayout__punct(r, '}')) break;
        char * const name = kuilayout__ident(r);
        if (name == NULL) break;
        if (!kuilayout__grow(r->doc, (void **)&im.names, &cap, im.n + 1u, sizeof(char *)))
        {
            kuilayout__free(r->doc, name);
            kuilayout__oom(r);
            break;
        }
        im.names[im.n++] = name;
        kuilayout__skip(r, 0);
        if (kuilayout__punct(r, ',')) continue;
        kuilayout__expect(r, '}', 0);
        break;
    }
    kuilayout__expect_word(r, "from");
    kuilayout__skip(r, 0);
    if (!r->failed) im.from = kuilayout__string(r);
    kuilayout__skip(r, 0);
    (void)kuilayout__punct(r, ';');
    // (kui/layout's: the document's own, written from its parts)
    if (r->failed || strcmp(im.from, "kui/layout") == 0)
    {
        for (unsigned k = 0; k < im.n; k++) kuilayout__free(r->doc, im.names[k]);
        kuilayout__free(r->doc, im.names);
        kuilayout__free(r->doc, im.from);
        return;
    }
    kuilayout_doc * const doc = r->doc;
    kuilayout_import * const grown = (kuilayout_import *)mems_allocator_realloc(&doc->allocator, doc->imports, MEMS_ALIGN_DEFAULT,
        sizeof(kuilayout_import) * (doc->imports_n + 1u));
    if (grown == NULL)
    {
        for (unsigned k = 0; k < im.n; k++) kuilayout__free(doc, im.names[k]);
        kuilayout__free(doc, im.names);
        kuilayout__free(doc, im.from);
        kuilayout__oom(r);
        return;
    }
    doc->imports = grown;
    doc->imports[doc->imports_n++] = im;
}

static void kuilayout__component(kuilayout__reader * const r, char * const comment)
{
    kuilayout_doc * const doc = r->doc;
    kuilayout_component * const c = (kuilayout_component *)kuilayout__alloc(doc, sizeof(kuilayout_component));
    if (c == NULL || !kuilayout__grow(doc, (void **)&doc->components, &doc->components_cap, doc->components_n + 1u, sizeof(void *)))
    {
        kuilayout__free(doc, c);
        kuilayout__free(doc, comment);
        kuilayout__oom(r);
        return;
    }
    memset(c, 0, sizeof(*c));
    c->comment = comment;
    doc->components[doc->components_n++] = c;
    kuilayout__expect_word(r, "const");
    kuilayout__skip(r, 0);
    c->line = r->line, c->column = r->column;
    if (!r->failed) c->name = kuilayout__ident(r);
    if (r->failed) return;
    if (!kuilayout__component_name(c->name)) kuilayout__fail(r, "a component's name starts with a capital ('%s')", c->name);
    for (unsigned i = 0; i + 1u < doc->components_n; i++)
        if (strcmp(doc->components[i]->name, c->name) == 0) kuilayout__fail(r, "'%s' twice", c->name);
    kuilayout__expect(r, '=', 0);
    kuilayout__expect_word(r, "layout");
    kuilayout__expect(r, '(', 0);
    kuilayout__expect(r, '{', 0);
    int rendered = 0;
    int last = -1;
    for (;;)
    {
        kuilayout__skip(r, 0);
        if (!kuilayout__more(r) || kuilayout__punct(r, '}')) break;
        char * const key = kuilayout__ident(r);
        if (key == NULL) return;
        kuilayout__expect(r, ':', 0);
        int part = -1;
        for (unsigned p = 0; p < kuilayout_parts_n; p++) if (strcmp(key, kuilayout__part_names[p]) == 0) part = (int)p;
        if (strcmp(key, "render") == 0)
        {
            if (rendered) kuilayout__fail(r, "render twice");
            rendered = 1;
            kuilayout__render(r, c);
        }
        else if (part < 0) kuilayout__fail(r, "'%s' isn't a component's part (props, events, slots, variants, hosts, breakpoints, css, render)", key);
        else if (c->parts[part].kind != kuilayout_none) kuilayout__fail(r, "%s twice", key);
        else if (rendered) kuilayout__fail(r, "%s after render (render goes last)", key);
        else if (part < last) kuilayout__fail(r, "%s out of order (props, events, slots, variants, hosts, breakpoints, css, render)", key);
        else
        {
            kuilayout__part(r, c, (kuilayout_part)part);
            last = part;
        }
        kuilayout__free(doc, key);
        if (r->failed) return;
        kuilayout__skip(r, 0);
        if (kuilayout__punct(r, ',')) continue;
        kuilayout__expect(r, '}', 0);
        break;
    }
    kuilayout__expect(r, ')', 0);
    kuilayout__skip(r, 0);
    (void)kuilayout__punct(r, ';');
    if (!r->failed && !rendered) kuilayout__fail(r, "%s has no render", c->name);
}

KUILAYOUT_EXPORT kuilayout_result kuilayout_parse(kuilayout_doc * const doc, const char * const text, const size_t len,
    kuilayout_problem * const problem)
{
    if (doc == NULL || (text == NULL && len > 0u)) return kuilayout_error;
    kuilayout__clear(doc);
    kuilayout__reader r = { .doc = doc, .s = text, .end = text + len, .at = text, .line = 1, .column = 1, .problem = problem };
    // (comments above it all: the header, unless they're a first
    // component's, without a blank line between)
    const char * mark = r.at;
    int first = 1;
    for (;;)
    {
        kuilayout__skip(&r, 1);
        if (!kuilayout__more(&r)) break;
        const char * const here = r.at;
        if (first)
        {
            // (its header: the comments up to the first blank line, when what's
            // after isn't a component right below them)
            const char * split = NULL;
            for (const char * p = mark; p + 1 < here; p++)
                if (*p == '\n')
                {
                    const char * q = p + 1;
                    while (q < here && (*q == ' ' || *q == '\t' || *q == '\r')) q++;
                    if (q < here && *q == '\n') { split = q; break; }
                }
            const int component = (size_t)(r.end - here) >= 6u && memcmp(here, "export", 6) == 0;
            const char * const header_end = split != NULL ? split : component ? mark : here;
            doc->header = kuilayout__comment_lines(&r, mark, header_end);
            mark = header_end;
            first = 0;
        }
        if (kuilayout__word(&r, "import"))
        {
            if (mark < here)
            {
                char * const stray = kuilayout__comment_lines(&r, mark, here);
                if (stray != NULL) { kuilayout__free(doc, stray); kuilayout__fail(&r, "a comment here would be lost"); }
            }
            kuilayout__import(&r);
        }
        else if (kuilayout__word(&r, "export"))
        {
            char * const comment = mark < here ? kuilayout__comment_lines(&r, mark, here) : NULL;
            kuilayout__component(&r, comment);
        }
        else kuilayout__fail(&r, "an import or 'export const Name = layout({ ... })' expected");
        if (r.failed) break;
        mark = r.at;
    }
    if (!r.failed && first)
    {
        doc->header = kuilayout__comment_lines(&r, mark, r.end);
        mark = r.end;
    }
    if (!r.failed && mark < r.end)
    {
        char * const stray = kuilayout__comment_lines(&r, mark, r.end);
        if (stray != NULL) { kuilayout__free(doc, stray); kuilayout__fail(&r, "a comment at the end would be lost"); }
    }
    if (r.failed)
    {
        kuilayout__clear(doc);
        return r.no_memory ? kuilayout_alloc : kuilayout_error;
    }
    return kuilayout_ok;
}

/* ---- writing ---- */

// (a number as JS writes it: the fewest digits that read back the same)
static void kuilayout__put_number(kuilayout__buf * const b, const double v)
{
    char tmp[40];
    if (v != v || v - v != 0.0)
    {
        kuilayout__puts(b, "null");
        return;
    }
    if (v == (double)(long long)v && v > -1e15 && v < 1e15)
    {
        snprintf(tmp, sizeof(tmp), "%lld", (long long)v);
        kuilayout__puts(b, tmp);
        return;
    }
    for (int p = 1; p <= 17; p++)
    {
        snprintf(tmp, sizeof(tmp), "%.*g", p, v);
        if (strtod(tmp, NULL) == v) break;
    }
    kuilayout__puts(b, tmp);
}

static void kuilayout__put_string(kuilayout__buf * const b, const char * const s)
{
    kuilayout__putc(b, '"');
    for (const unsigned char * p = (const unsigned char *)s; *p != '\0'; p++)
    {
        switch (*p)
        {
            case '"': kuilayout__puts(b, "\\\""); break;
            case '\\': kuilayout__puts(b, "\\\\"); break;
            case '\n': kuilayout__puts(b, "\\n"); break;
            case '\t': kuilayout__puts(b, "\\t"); break;
            case '\r': kuilayout__puts(b, "\\r"); break;
            default:
                if (*p < 0x20u)
                {
                    char tmp[8];
                    snprintf(tmp, sizeof(tmp), "\\u%04x", *p);
                    kuilayout__puts(b, tmp);
                }
                else kuilayout__putc(b, (char)*p);
        }
    }
    kuilayout__putc(b, '"');
}

static void kuilayout__put_value(kuilayout__buf * const b, const kuilayout_value * const v)
{
    switch (v->kind)
    {
        case kuilayout_none:
        case kuilayout_null: kuilayout__puts(b, "null"); break;
        case kuilayout_bool: kuilayout__puts(b, v->boolean ? "true" : "false"); break;
        case kuilayout_number: kuilayout__put_number(b, v->number); break;
        case kuilayout_string: kuilayout__put_string(b, v->text); break;
        case kuilayout_ref: kuilayout__puts(b, v->text); break;
        case kuilayout_call:
        case kuilayout_array:
        {
            if (v->kind == kuilayout_call) kuilayout__puts(b, v->text);
            kuilayout__putc(b, v->kind == kuilayout_call ? '(' : '[');
            for (unsigned i = 0; i < v->n; i++)
            {
                if (i > 0u) kuilayout__puts(b, ", ");
                kuilayout__put_value(b, &v->items[i]);
            }
            kuilayout__putc(b, v->kind == kuilayout_call ? ')' : ']');
            break;
        }
        case kuilayout_object:
        {
            if (v->n == 0u)
            {
                kuilayout__puts(b, "{}");
                break;
            }
            kuilayout__puts(b, "{ ");
            for (unsigned i = 0; i < v->n; i++)
            {
                if (i > 0u) kuilayout__puts(b, ", ");
                if (kuilayout__identifier(v->keys[i])) kuilayout__puts(b, v->keys[i]);
                else kuilayout__put_string(b, v->keys[i]);
                kuilayout__puts(b, ": ");
                kuilayout__put_value(b, &v->items[i]);
            }
            kuilayout__puts(b, " }");
            break;
        }
    }
}

static void kuilayout__indent(kuilayout__buf * const b, const unsigned depth)
{
    for (unsigned i = 0; i < depth; i++) kuilayout__puts(b, "  ");
}

// (whether a text can be written as it is: as a child on its own line
// (block), or among others on one line)
static int kuilayout__raw_text(const char * const s, const int block)
{
    if (s[0] == '\0') return 0;
    for (const char * p = s; *p != '\0'; p++)
        if (*p == '{' || *p == '}' || *p == '<' || *p == '>' || *p == '\n' || *p == '\r' || *p == '\t') return 0;
    if (block && (s[0] == ' ' || s[strlen(s) - 1u] == ' ')) return 0;
    return 1;
}

static void kuilayout__put_node(kuilayout__buf * const b, const kuilayout_doc * const doc, const unsigned id, const unsigned depth);

// (a child: text, expression or comment, as it's written; prev and next:
// whether a text is beside it)
static void kuilayout__put_inline(kuilayout__buf * const b, const kuilayout_doc * const doc, const unsigned id, const int block,
    const int beside_text)
{
    const kuilayout_node * const n = kuilayout_node_of(doc, id);
    if (n->kind == kuilayout_text)
    {
        if (!beside_text && kuilayout__raw_text(n->text, block)) kuilayout__puts(b, n->text);
        else
        {
            kuilayout__putc(b, '{');
            kuilayout__put_string(b, n->text);
            kuilayout__putc(b, '}');
        }
    }
    else if (n->kind == kuilayout_expr)
    {
        kuilayout__putc(b, '{');
        kuilayout__put_value(b, &n->value);
        kuilayout__putc(b, '}');
    }
    else if (n->kind == kuilayout_comment)
    {
        kuilayout__puts(b, "{/* ");
        kuilayout__puts(b, n->text);
        kuilayout__puts(b, " */}");
    }
}

static void kuilayout__put_attr(kuilayout__buf * const b, const kuilayout_attr * const a)
{
    kuilayout__putc(b, ' ');
    kuilayout__puts(b, a->name);
    const kuilayout_value * const v = &a->value;
    if (v->kind == kuilayout_bool && v->boolean) return;
    kuilayout__putc(b, '=');
    if (v->kind == kuilayout_string && strpbrk(v->text, "\"\\\n\r\t") == NULL)
    {
        kuilayout__putc(b, '"');
        kuilayout__puts(b, v->text);
        kuilayout__putc(b, '"');
        return;
    }
    kuilayout__putc(b, '{');
    kuilayout__put_value(b, v);
    kuilayout__putc(b, '}');
}

static void kuilayout__put_node(kuilayout__buf * const b, const kuilayout_doc * const doc, const unsigned id, const unsigned depth)
{
    const kuilayout_node * const n = kuilayout_node_of(doc, id);
    kuilayout__putc(b, '<');
    kuilayout__puts(b, n->tag);
    for (unsigned i = 0; i < n->attrs_n; i++) kuilayout__put_attr(b, &n->attrs[i]);
    if (n->children_n == 0u)
    {
        kuilayout__puts(b, " />");
        return;
    }
    kuilayout__putc(b, '>');
    // (on one line when none's an element or a comment)
    int block = 0;
    for (unsigned i = 0; i < n->children_n; i++)
    {
        const unsigned k = kuilayout_node_of(doc, n->children[i])->kind;
        if (k == kuilayout_element || k == kuilayout_comment) block = 1;
    }
    for (unsigned i = 0; i < n->children_n; i++)
    {
        const kuilayout_node * const c = kuilayout_node_of(doc, n->children[i]);
        const int prev_text = i > 0u && kuilayout_node_of(doc, n->children[i - 1u])->kind == kuilayout_text;
        const int next_text = i + 1u < n->children_n && kuilayout_node_of(doc, n->children[i + 1u])->kind == kuilayout_text;
        if (block)
        {
            kuilayout__putc(b, '\n');
            kuilayout__indent(b, depth + 1u);
        }
        if (c->kind == kuilayout_element) kuilayout__put_node(b, doc, n->children[i], depth + 1u);
        else kuilayout__put_inline(b, doc, n->children[i], block, c->kind == kuilayout_text && (prev_text || next_text));
    }
    if (block)
    {
        kuilayout__putc(b, '\n');
        kuilayout__indent(b, depth);
    }
    kuilayout__puts(b, "</");
    kuilayout__puts(b, n->tag);
    kuilayout__putc(b, '>');
}

static void kuilayout__put_component(kuilayout__buf * const b, const kuilayout_doc * const doc, const kuilayout_component * const c)
{
    if (c->comment != NULL)
    {
        kuilayout__puts(b, c->comment);
        kuilayout__putc(b, '\n');
    }
    kuilayout__puts(b, "export const ");
    kuilayout__puts(b, c->name);
    kuilayout__puts(b, " = layout({\n");
    for (unsigned p = 0; p < kuilayout_parts_n; p++)
    {
        const kuilayout_value * const v = &c->parts[p];
        if (v->kind == kuilayout_none) continue;
        kuilayout__puts(b, "  ");
        kuilayout__puts(b, kuilayout__part_names[p]);
        kuilayout__puts(b, ": ");
        if (p == kuilayout_css)
        {
            kuilayout__putc(b, '`');
            kuilayout__puts(b, v->text);
            kuilayout__puts(b, "`,\n");
            continue;
        }
        kuilayout__puts(b, kuilayout__part_names[p]);
        kuilayout__putc(b, '(');
        if (p == kuilayout_props)
        {
            // ({ name: "type" }, { name: sample }): the samples' only where there are
            int samples = 0;
            kuilayout__puts(b, v->n > 0u ? "{ " : "{");
            for (unsigned i = 0; i < v->n; i++)
            {
                if (i > 0u) kuilayout__puts(b, ", ");
                kuilayout__puts(b, v->keys[i]);
                kuilayout__puts(b, ": ");
                kuilayout__put_value(b, kuilayout__member(&v->items[i], "type"));
                if (kuilayout__member(&v->items[i], "sample") != NULL) samples = 1;
            }
            kuilayout__puts(b, v->n > 0u ? " }" : "}");
            if (samples)
            {
                kuilayout__puts(b, ", { ");
                int any = 0;
                for (unsigned i = 0; i < v->n; i++)
                {
                    const kuilayout_value * const s = kuilayout__member(&v->items[i], "sample");
                    if (s == NULL) continue;
                    if (any) kuilayout__puts(b, ", ");
                    any = 1;
                    kuilayout__puts(b, v->keys[i]);
                    kuilayout__puts(b, ": ");
                    kuilayout__put_value(b, s);
                }
                kuilayout__puts(b, " }");
            }
        }
        else kuilayout__put_value(b, v);
        kuilayout__puts(b, "),\n");
    }
    // render: its props destructured, all of them
    kuilayout__puts(b, "  render: (");
    const kuilayout_value * const props = &c->parts[kuilayout_props];
    if (props->kind == kuilayout_object && props->n > 0u)
    {
        kuilayout__puts(b, "{ ");
        for (unsigned i = 0; i < props->n; i++)
        {
            if (i > 0u) kuilayout__puts(b, ", ");
            kuilayout__puts(b, props->keys[i]);
        }
        kuilayout__puts(b, " }");
    }
    kuilayout__puts(b, ") => (\n    ");
    kuilayout__put_node(b, doc, c->root, 2u);
    kuilayout__puts(b, "\n  ),\n});\n");
}

KUILAYOUT_EXPORT kuilayout_result kuilayout_write(const kuilayout_doc * const doc, char ** const text, size_t * const len)
{
    if (doc == NULL || text == NULL) return kuilayout_error;
    kuilayout__buf b = { .doc = doc };
    kuilayout__put(&b, "", 0);
    if (doc->header != NULL)
    {
        kuilayout__puts(&b, doc->header);
        kuilayout__puts(&b, "\n\n");
    }
    // kui/layout's import: layout, and the parts' helpers its components use
    if (doc->components_n > 0u)
    {
        kuilayout__puts(&b, "import { layout");
        for (unsigned p = 0; p < kuilayout_parts_n; p++)
        {
            if (p == kuilayout_css) continue;
            for (unsigned i = 0; i < doc->components_n; i++)
                if (doc->components[i]->parts[p].kind != kuilayout_none)
                {
                    kuilayout__puts(&b, ", ");
                    kuilayout__puts(&b, kuilayout__part_names[p]);
                    break;
                }
        }
        kuilayout__puts(&b, " } from \"kui/layout\";\n");
    }
    for (unsigned i = 0; i < doc->imports_n; i++)
    {
        kuilayout__puts(&b, "import { ");
        for (unsigned k = 0; k < doc->imports[i].n; k++)
        {
            if (k > 0u) kuilayout__puts(&b, ", ");
            kuilayout__puts(&b, doc->imports[i].names[k]);
        }
        kuilayout__puts(&b, " } from ");
        kuilayout__put_string(&b, doc->imports[i].from);
        kuilayout__puts(&b, ";\n");
    }
    for (unsigned i = 0; i < doc->components_n; i++)
    {
        kuilayout__putc(&b, '\n');
        kuilayout__put_component(&b, doc, doc->components[i]);
    }
    if (b.failed)
    {
        kuilayout__free(doc, b.s);
        return kuilayout_alloc;
    }
    *text = b.s;
    if (len != NULL) *len = b.n;
    return kuilayout_ok;
}

KUILAYOUT_EXPORT kuilayout_result kuilayout_value_text(const kuilayout_doc * const doc, const kuilayout_value * const value, char ** const text)
{
    if (doc == NULL || text == NULL) return kuilayout_error;
    kuilayout__buf b = { .doc = doc };
    kuilayout__put(&b, "", 0);
    if (value != NULL && value->kind != kuilayout_none) kuilayout__put_value(&b, value);
    if (b.failed)
    {
        kuilayout__free(doc, b.s);
        return kuilayout_alloc;
    }
    *text = b.s;
    return kuilayout_ok;
}

KUILAYOUT_EXPORT kuilayout_result kuilayout_samples(const kuilayout_doc * const doc, const unsigned component, kuilayout_value * const out)
{
    if (doc == NULL || out == NULL || component >= doc->components_n) return kuilayout_error;
    memset(out, 0, sizeof(*out));
    out->kind = kuilayout_object;
    const kuilayout_value * const props = &doc->components[component]->parts[kuilayout_props];
    for (unsigned i = 0; props->kind == kuilayout_object && i < props->n; i++)
    {
        const kuilayout_value * const sample = kuilayout__member(&props->items[i], "sample");
        if (sample == NULL) continue;
        kuilayout_value v;
        char * const key = kuilayout__strdup(doc, props->keys[i]);
        if (key == NULL || !kuilayout__copy(doc, sample, &v) || !kuilayout__push(doc, out, key, &v))
        {
            kuilayout__free(doc, key);
            kuilayout_value_free((kuilayout_doc *)doc, out);
            return kuilayout_alloc;
        }
    }
    return kuilayout_ok;
}

/* ---- a component's css, scoped ---- */

// (a component's css scoped to it, as Vue's scoped styles: each rule's
// selector's last compound (what it styles) the component's own elements'
// (.kl-Name, which each element it builds has; its root its user's too),
// before its pseudo-classes; :root's and html's left global, as @-rules
// are)
static void kuilayout__scoped_css(kuilayout__buf * const b, const char * const name, const char * css)
{
    while (*css != '\0')
    {
        // (spaces and comments as they are)
        if (kuilayout__space(*css)) { kuilayout__putc(b, *css++); continue; }
        if (css[0] == '/' && css[1] == '*')
        {
            const char * const end = strstr(css + 2, "*/");
            const size_t n = end != NULL ? (size_t)(end + 2 - css) : strlen(css);
            kuilayout__put(b, css, n);
            css += n;
            continue;
        }
        if (*css == '@')
        {
            // (an at-rule as it is: to its ; or its block's end)
            const char * p = css;
            int depth = 0;
            while (*p != '\0')
            {
                if (*p == '{') depth++;
                else if (*p == '}') { if (--depth <= 0) { p++; break; } }
                else if (*p == ';' && depth == 0) { p++; break; }
                p++;
            }
            kuilayout__put(b, css, (size_t)(p - css));
            css = p;
            continue;
        }
        const char * const open = strchr(css, '{');
        if (open == NULL) { kuilayout__puts(b, css); return; }
        // (its selectors, by commas outside parentheses)
        const char * sel = css;
        int first = 1;
        while (sel < open)
        {
            const char * end = sel;
            int depth = 0;
            while (end < open && (depth > 0 || *end != ','))
            {
                if (*end == '(') depth++;
                else if (*end == ')') depth--;
                end++;
            }
            const char * a = sel, * z = end;
            while (a < z && kuilayout__space(*a)) a++;
            while (z > a && kuilayout__space(z[-1])) z--;
            if (z > a)
            {
                if (!first) kuilayout__puts(b, ", ");
                first = 0;
                const size_t n = (size_t)(z - a);
                if ((n >= 5u && strncmp(a, ":root", 5) == 0) || (n >= 4u && strncmp(a, "html", 4) == 0)) kuilayout__put(b, a, n);
                else
                {
                    // (its last compound: after its last combinator; the
                    // class before that compound's first pseudo-class)
                    const char * last = a;
                    int brackets = 0;
                    for (const char * c = a; c < z; c++)
                    {
                        if (*c == '[') brackets++;
                        else if (*c == ']') brackets--;
                        else if (brackets == 0 && (kuilayout__space(*c) || *c == '>' || *c == '+' || *c == '~')) last = c + 1;
                    }
                    const char * at = last;
                    brackets = 0;
                    while (at < z && (brackets > 0 || *at != ':'))
                    {
                        if (*at == '[') brackets++;
                        else if (*at == ']') brackets--;
                        at++;
                    }
                    kuilayout__put(b, a, (size_t)(at - a));
                    kuilayout__puts(b, ".kl-");
                    kuilayout__puts(b, name);
                    kuilayout__put(b, at, (size_t)(z - at));
                }
            }
            sel = end < open ? end + 1 : end;
        }
        kuilayout__putc(b, ' ');
        const char * const close = strchr(open, '}');
        const size_t n = close != NULL ? (size_t)(close + 1 - open) : strlen(open);
        kuilayout__put(b, open, n);
        css = open + n;
    }
}

// (a component's breakpoints as kui's size classes' spec: "name: cond; ...")
static void kuilayout__size_spec(kuilayout__buf * const b, const kuilayout_component * const c)
{
    const kuilayout_value * const bps = &c->parts[kuilayout_breakpoints];
    for (unsigned i = 0; bps->kind == kuilayout_object && i < bps->n; i++)
    {
        if (i > 0u) kuilayout__puts(b, "; ");
        kuilayout__puts(b, bps->keys[i]);
        kuilayout__puts(b, ": ");
        kuilayout__puts(b, bps->items[i].text);
    }
}

/* ---- export: plain JSX ---- */

// (whether a use's attribute goes to the component's root: class and
// style, unless it has a prop of that name)
static int kuilayout__forwards(const kuilayout_component * const c, const char * const name)
{
    return kuilayout__member(&c->parts[kuilayout_props], name) == NULL;
}

typedef struct kuilayout__exporter
{
    const kuilayout_doc * doc;
    const kuilayout_component * component;
    kuilayout__buf * b;
    // (the next element a repeat's without a key of its own: keyed by index)
    int keyed;
} kuilayout__exporter;

static void kuilayout__js_value(kuilayout__exporter * x, const kuilayout_value * v);

// (an event's handler prop: onPress for press)
static void kuilayout__put_handler_name(kuilayout__buf * const b, const char * const event)
{
    kuilayout__puts(b, "on");
    kuilayout__putc(b, event[0] >= 'a' && event[0] <= 'z' ? (char)(event[0] - 'a' + 'A') : event[0]);
    kuilayout__puts(b, event + 1);
}

// (a binding or literal as JS: conversions written out)
static void kuilayout__js_value(kuilayout__exporter * const x, const kuilayout_value * const v)
{
    kuilayout__buf * const b = x->b;
    if (v->kind != kuilayout_call)
    {
        if (v->kind == kuilayout_array || v->kind == kuilayout_object)
        {
            kuilayout__putc(b, v->kind == kuilayout_array ? '[' : '{');
            if (v->kind == kuilayout_object && v->n > 0u) kuilayout__putc(b, ' ');
            for (unsigned i = 0; i < v->n; i++)
            {
                if (i > 0u) kuilayout__puts(b, ", ");
                if (v->keys != NULL)
                {
                    if (kuilayout__identifier(v->keys[i])) kuilayout__puts(b, v->keys[i]);
                    else kuilayout__put_string(b, v->keys[i]);
                    kuilayout__puts(b, ": ");
                }
                kuilayout__js_value(x, &v->items[i]);
            }
            if (v->kind == kuilayout_object && v->n > 0u) kuilayout__putc(b, ' ');
            kuilayout__putc(b, v->kind == kuilayout_array ? ']' : '}');
        }
        else kuilayout__put_value(b, v);
        return;
    }
    const char * const f = v->text;
    const kuilayout_value * const a = v->items;
    if ((strcmp(f, "percent") == 0 || strcmp(f, "px") == 0) && v->n >= 1u)
    {
        kuilayout__puts(b, "(");
        kuilayout__js_value(x, &a[0]);
        kuilayout__puts(b, strcmp(f, "percent") == 0 ? ") * 100 + \"%\"" : ") + \"px\"");
    }
    else if (strcmp(f, "format") == 0 && v->n >= 2u)
    {
        kuilayout__puts(b, "__format(");
        kuilayout__js_value(x, &a[0]);
        kuilayout__puts(b, ", ");
        kuilayout__js_value(x, &a[1]);
        kuilayout__puts(b, ")");
    }
    else if (strcmp(f, "not") == 0 && v->n >= 1u)
    {
        kuilayout__puts(b, "!(");
        kuilayout__js_value(x, &a[0]);
        kuilayout__puts(b, ")");
    }
    else if (strcmp(f, "eq") == 0 && v->n >= 2u)
    {
        kuilayout__puts(b, "(");
        kuilayout__js_value(x, &a[0]);
        kuilayout__puts(b, ") === (");
        kuilayout__js_value(x, &a[1]);
        kuilayout__puts(b, ")");
    }
    else if (strcmp(f, "choose") == 0 && v->n >= 3u)
    {
        kuilayout__puts(b, "(");
        kuilayout__js_value(x, &a[0]);
        kuilayout__puts(b, ") ? (");
        kuilayout__js_value(x, &a[1]);
        kuilayout__puts(b, ") : (");
        kuilayout__js_value(x, &a[2]);
        kuilayout__puts(b, ")");
    }
    else kuilayout__puts(b, "undefined");
}

// (a handler as a JS function: an event raised (its args; by name, on a
// component's use, what that's raised with; on a kui element, its event's
// values: onDrag's dx, dy, onChange's and onSubmit's value, else nothing),
// or a host's field set)
static void kuilayout__js_handler(kuilayout__exporter * const x, const char * const on, const kuilayout_value * const h, const int use)
{
    kuilayout__buf * const b = x->b;
    if (h->kind == kuilayout_string)
    {
        const char * args = use ? "(...args)" : "()";
        if (!use && strcmp(on, "onDrag") == 0) args = "(e.dx, e.dy)";
        else if (!use && (strcmp(on, "onChange") == 0 || strcmp(on, "onSubmit") == 0)) args = "(e.value)";
        kuilayout__puts(b, use ? "(...args) => " : args[1] == 'e' ? "(e) => " : "() => ");
        kuilayout__put_handler_name(b, h->text);
        kuilayout__puts(b, " && ");
        kuilayout__put_handler_name(b, h->text);
        kuilayout__puts(b, args);
        return;
    }
    if (h->kind != kuilayout_call)
    {
        kuilayout__puts(b, "undefined");
        return;
    }
    if (strcmp(h->text, "set") == 0 && h->n == 2u && h->items[0].kind == kuilayout_ref)
    {
        // set(player.bag, v): player.set({ bag: v })
        const char * const path = h->items[0].text;
        const char * const dot = strchr(path, '.');
        kuilayout__puts(b, "() => ");
        if (dot == NULL) { kuilayout__puts(b, "undefined"); return; }
        kuilayout__put(b, path, (size_t)(dot - path));
        kuilayout__puts(b, ".set({ ");
        kuilayout__puts(b, dot + 1);
        kuilayout__puts(b, ": ");
        kuilayout__js_value(x, &h->items[1]);
        kuilayout__puts(b, " })");
        return;
    }
    kuilayout__puts(b, "() => ");
    kuilayout__put_handler_name(b, h->text);
    kuilayout__puts(b, " && ");
    kuilayout__put_handler_name(b, h->text);
    kuilayout__puts(b, "(");
    for (unsigned i = 0; i < h->n; i++)
    {
        if (i > 0u) kuilayout__puts(b, ", ");
        kuilayout__js_value(x, &h->items[i]);
    }
    kuilayout__puts(b, ")");
}

static void kuilayout__js_node(kuilayout__exporter * x, unsigned id, unsigned depth, int root);

// (an element's opening tag's attributes, as JSX's)
static void kuilayout__js_class_extras(kuilayout__exporter * const x, const int root)
{
    kuilayout__buf * const b = x->b;
    const kuilayout_value * const variants = &x->component->parts[kuilayout_variants];
    kuilayout__puts(b, ", \"kl-");
    kuilayout__puts(b, x->component->name);
    kuilayout__putc(b, '"');
    if (!root) return;
    kuilayout__puts(b, ", __scope");
    if (kuilayout__forwards(x->component, "class")) kuilayout__puts(b, ", __class");
    for (unsigned k = 0; variants->kind == kuilayout_object && k < variants->n; k++)
    {
        kuilayout__puts(b, ", __variant(\"");
        kuilayout__puts(b, variants->keys[k]);
        kuilayout__puts(b, "\", ");
        kuilayout__puts(b, variants->items[k].text);
        kuilayout__puts(b, ")");
    }
}

static void kuilayout__js_attrs(kuilayout__exporter * const x, const kuilayout_node * const n, const int root)
{
    kuilayout__buf * const b = x->b;
    const int component = n->tag[0] >= 'A' && n->tag[0] <= 'Z';
    int has_class = 0, has_style = 0;
    for (unsigned i = 0; i < n->attrs_n; i++)
    {
        const kuilayout_attr * const a = &n->attrs[i];
        if (strcmp(a->name, "each") == 0 || strcmp(a->name, "if") == 0) continue;
        kuilayout__putc(b, ' ');
        kuilayout__puts(b, a->name);
        const int handler = a->name[0] == 'o' && a->name[1] == 'n' && a->name[2] >= 'A' && a->name[2] <= 'Z';
        if (strcmp(a->name, "class") == 0 && !component)
        {
            // (its component's scope with it; its root's its user's and its
            // variants' too)
            has_class = 1;
            kuilayout__puts(b, "={[");
            kuilayout__js_value(x, &a->value);
            kuilayout__js_class_extras(x, root);
            kuilayout__puts(b, "]}");
            continue;
        }
        if (strcmp(a->name, "style") == 0 && root && !component && kuilayout__forwards(x->component, "style"))
        {
            // (its use's style after its own)
            has_style = 1;
            kuilayout__puts(b, "={__styled(");
            kuilayout__js_value(x, &a->value);
            kuilayout__puts(b, ", __style)}");
            continue;
        }
        if (handler)
        {
            kuilayout__puts(b, "={");
            kuilayout__js_handler(x, a->name, &a->value, component);
            kuilayout__putc(b, '}');
            continue;
        }
        if (strcmp(a->name, "key") == 0 && kuilayout_attr_of(x->doc, (unsigned)(n - x->doc->nodes) + 1u, "each") != NULL &&
            a->value.kind == kuilayout_string)
        {
            // (a repeat's key: its index, or an item's field)
            if (strcmp(a->value.text, "index") == 0) kuilayout__puts(b, "={index}");
            else kuilayout__puts(b, "={item."), kuilayout__puts(b, a->value.text), kuilayout__putc(b, '}');
            continue;
        }
        if (a->value.kind == kuilayout_string && strpbrk(a->value.text, "\"\\\n\r\t") == NULL)
        {
            kuilayout__putc(b, '=');
            kuilayout__put_string(b, a->value.text);
            continue;
        }
        if (a->value.kind == kuilayout_bool && a->value.boolean) continue;
        kuilayout__puts(b, "={");
        kuilayout__js_value(x, &a->value);
        kuilayout__putc(b, '}');
    }
    if (component)
    {
        // (its root in this one's scope too)
        kuilayout__puts(b, " __scope=\"kl-");
        kuilayout__puts(b, x->component->name);
        kuilayout__putc(b, '"');
        return;
    }
    if (!has_class)
    {
        kuilayout__puts(b, " class={[null");
        kuilayout__js_class_extras(x, root);
        kuilayout__puts(b, "]}");
    }
    if (root && !has_style && kuilayout__forwards(x->component, "style")) kuilayout__puts(b, " style={__style}");
    const kuilayout_value * const bps = &x->component->parts[kuilayout_breakpoints];
    if (root && bps->kind == kuilayout_object && bps->n > 0u)
    {
        // (its breakpoints: kui's size classes)
        kuilayout__buf spec = { .doc = x->doc };
        kuilayout__put(&spec, "", 0);
        kuilayout__size_spec(&spec, x->component);
        kuilayout__puts(b, " sizeClasses=");
        if (!spec.failed) kuilayout__put_string(b, spec.s);
        kuilayout__free(x->doc, spec.s);
    }
}

// (an element itself, its repeat and condition aside)
static void kuilayout__js_element(kuilayout__exporter * const x, const unsigned id, const unsigned depth, const int root)
{
    kuilayout__buf * const b = x->b;
    const kuilayout_node * const n = kuilayout_node_of(x->doc, id);
    if (strcmp(n->tag, "slot") == 0)
    {
        const kuilayout_value * const name = kuilayout_attr_of(x->doc, id, "name");
        kuilayout__puts(b, "{__slot(children, ");
        kuilayout__put_string(b, name != NULL && name->kind == kuilayout_string ? name->text : "");
        kuilayout__puts(b, ")}");
        return;
    }
    kuilayout__putc(b, '<');
    kuilayout__puts(b, n->tag);
    if (x->keyed) kuilayout__puts(b, " key={index}");
    x->keyed = 0;
    kuilayout__js_attrs(x, n, root);
    if (n->children_n == 0u)
    {
        kuilayout__puts(b, " />");
        return;
    }
    kuilayout__putc(b, '>');
    int block = 0;
    for (unsigned i = 0; i < n->children_n; i++)
    {
        const unsigned k = kuilayout_node_of(x->doc, n->children[i])->kind;
        if (k == kuilayout_element || k == kuilayout_comment) block = 1;
    }
    for (unsigned i = 0; i < n->children_n; i++)
    {
        if (block)
        {
            kuilayout__putc(b, '\n');
            kuilayout__indent(b, depth + 1u);
        }
        kuilayout__js_node(x, n->children[i], depth + 1u, 0);
    }
    if (block)
    {
        kuilayout__putc(b, '\n');
        kuilayout__indent(b, depth);
    }
    kuilayout__puts(b, "</");
    kuilayout__puts(b, n->tag);
    kuilayout__putc(b, '>');
}

static void kuilayout__js_node(kuilayout__exporter * const x, const unsigned id, const unsigned depth, const int root)
{
    kuilayout__buf * const b = x->b;
    const kuilayout_node * const n = kuilayout_node_of(x->doc, id);
    switch (n->kind)
    {
        case kuilayout_text:
            if (kuilayout__raw_text(n->text, 0)) kuilayout__puts(b, n->text);
            else
            {
                kuilayout__putc(b, '{');
                kuilayout__put_string(b, n->text);
                kuilayout__putc(b, '}');
            }
            return;
        case kuilayout_expr:
            kuilayout__putc(b, '{');
            kuilayout__js_value(x, &n->value);
            kuilayout__putc(b, '}');
            return;
        case kuilayout_comment:
            kuilayout__puts(b, "{/* ");
            kuilayout__puts(b, n->text);
            kuilayout__puts(b, " */}");
            return;
    }
    const kuilayout_value * const each = kuilayout_attr_of(x->doc, id, "each");
    const kuilayout_value * const cond = kuilayout_attr_of(x->doc, id, "if");
    // (a root repeated or shown on a condition: as a child of nothing, it's
    // its own expression)
    const int wrap = (each != NULL || cond != NULL) && !root;
    if (wrap) kuilayout__putc(b, '{');
    if (each != NULL)
    {
        kuilayout__puts(b, "(");
        kuilayout__js_value(x, each);
        kuilayout__puts(b, " || []).map((item, index, all) => { const last = index === all.length - 1; return ");
        x->keyed = kuilayout_attr_of(x->doc, id, "key") == NULL;
    }
    if (cond != NULL)
    {
        kuilayout__puts(b, "(");
        kuilayout__js_value(x, cond);
        kuilayout__puts(b, ") ? ");
    }
    kuilayout__js_element(x, id, depth, root);
    if (cond != NULL) kuilayout__puts(b, " : null");
    if (each != NULL) kuilayout__puts(b, "; })");
    if (wrap) kuilayout__putc(b, '}');
}

KUILAYOUT_EXPORT kuilayout_result kuilayout_export_jsx(const kuilayout_doc * const doc, char ** const text, size_t * const len)
{
    if (doc == NULL || text == NULL) return kuilayout_error;
    kuilayout__buf b = { .doc = doc };
    kuilayout__put(&b, "", 0);
    kuilayout__puts(&b, "// Exported from a layout file by the koivg layout editor: plain JSX (kuijs's),\n"
        "// no longer the layout editor's.\n");
    if (doc->header != NULL)
    {
        kuilayout__puts(&b, doc->header);
        kuilayout__putc(&b, '\n');
    }
    int hosts = 0;
    for (unsigned i = 0; i < doc->components_n; i++) if (doc->components[i]->parts[kuilayout_hosts].kind != kuilayout_none) hosts = 1;
    kuilayout__puts(&b, hosts ? "import { addRules, useHost } from \"kui\";\n" : "import { addRules } from \"kui\";\n");
    for (unsigned i = 0; i < doc->imports_n; i++)
    {
        kuilayout__puts(&b, "import { ");
        for (unsigned k = 0; k < doc->imports[i].n; k++)
        {
            if (k > 0u) kuilayout__puts(&b, ", ");
            kuilayout__puts(&b, doc->imports[i].names[k]);
        }
        kuilayout__puts(&b, " } from ");
        // (a layout imported: its export beside it, name.jsx)
        const char * const from = doc->imports[i].from;
        const size_t n = strlen(from);
        if (n > 8u && strcmp(from + n - 8u, ".kui.jsx") == 0)
        {
            kuilayout__putc(&b, '"');
            kuilayout__put(&b, from, n - 8u);
            kuilayout__puts(&b, ".jsx\"");
        }
        else kuilayout__put_string(&b, from);
        kuilayout__puts(&b, ";\n");
    }
    kuilayout__puts(&b, "\n"
        "// (format(x, \"{0} gold\" or \"{0:0.0} HP\"), as the layout's)\n"
        "function __format(x, f) {\n"
        "  return String(f).replace(/\\{0(?::0\\.?(0*))?\\}/g, (m, d) => (d !== undefined && typeof x === \"number\" ? x.toFixed(d.length) : String(x)));\n"
        "}\n"
        "\n"
        "// (a variant's class: a bool's name, an enum's name-value)\n"
        "function __variant(name, v) {\n"
        "  return typeof v === \"string\" && v !== \"\" ? name + \"-\" + v : v ? name : null;\n"
        "}\n"
        "\n"
        "// (a root's style and its use's: objects merged, else the use's)\n"
        "function __styled(own, use) {\n"
        "  return use == null ? own : own != null && typeof own === \"object\" && typeof use === \"object\" ? { ...own, ...use } : use;\n"
        "}\n"
        "\n"
        "// (a slot's children: those with slot=\"name\")\n"
        "function __slot(children, name) {\n"
        "  const all = children === undefined ? [] : Array.isArray(children) ? children.flat(Infinity) : [children];\n"
        "  return all.filter((c) => c !== null && typeof c === \"object\" && c.props && c.props.slot === name);\n"
        "}\n");
    for (unsigned i = 0; i < doc->components_n; i++)
    {
        const kuilayout_component * const c = doc->components[i];
        if (c->parts[kuilayout_css].kind == kuilayout_string)
        {
            // (scoped as the runtime scopes it: to its root's kl- class)
            kuilayout__puts(&b, "\naddRules(`");
            kuilayout__scoped_css(&b, c->name, c->parts[kuilayout_css].text);
            kuilayout__puts(&b, "`);\n");
        }
    }
    for (unsigned i = 0; i < doc->components_n; i++)
    {
        const kuilayout_component * const c = doc->components[i];
        kuilayout__exporter x = { .doc = doc, .component = c, .b = &b };
        kuilayout__putc(&b, '\n');
        if (c->comment != NULL)
        {
            kuilayout__puts(&b, c->comment);
            kuilayout__putc(&b, '\n');
        }
        kuilayout__puts(&b, "export function ");
        kuilayout__puts(&b, c->name);
        kuilayout__puts(&b, "({ ");
        int first = 1;
        const kuilayout_value * const props = &c->parts[kuilayout_props];
        for (unsigned k = 0; props->kind == kuilayout_object && k < props->n; k++)
        {
            if (!first) kuilayout__puts(&b, ", ");
            first = 0;
            kuilayout__puts(&b, props->keys[k]);
        }
        const kuilayout_value * const events = &c->parts[kuilayout_events];
        for (unsigned k = 0; events->kind == kuilayout_object && k < events->n; k++)
        {
            if (!first) kuilayout__puts(&b, ", ");
            first = 0;
            kuilayout__put_handler_name(&b, events->keys[k]);
        }
        if (c->parts[kuilayout_slots].kind != kuilayout_none)
        {
            if (!first) kuilayout__puts(&b, ", ");
            first = 0;
            kuilayout__puts(&b, "children");
        }
        // (its user's scope: its root in its user's)
        if (!first) kuilayout__puts(&b, ", ");
        kuilayout__puts(&b, "__scope");
        // (its use's class and style: its root's too)
        if (kuilayout__forwards(c, "class")) kuilayout__puts(&b, ", class: __class");
        if (kuilayout__forwards(c, "style")) kuilayout__puts(&b, ", style: __style");
        kuilayout__puts(&b, " }) {\n");
        const kuilayout_value * const hs = &c->parts[kuilayout_hosts];
        for (unsigned k = 0; hs->kind == kuilayout_array && k < hs->n; k++)
        {
            kuilayout__puts(&b, "  const ");
            kuilayout__puts(&b, hs->items[k].text);
            kuilayout__puts(&b, " = useHost(");
            kuilayout__put_string(&b, hs->items[k].text);
            kuilayout__puts(&b, ");\n");
        }
        kuilayout__puts(&b, "  return (\n    ");
        kuilayout__js_node(&x, c->root, 2u, 1);
        kuilayout__puts(&b, "\n  );\n}\n");
    }
    if (b.failed)
    {
        kuilayout__free(doc, b.s);
        return kuilayout_alloc;
    }
    *text = b.s;
    if (len != NULL) *len = b.n;
    return kuilayout_ok;
}

/* ---- checking ---- */

typedef struct kuilayout__checker
{
    const kuilayout_doc * doc;
    const kuilayout_component * component;
    kuilayout_problem * problems;
    unsigned max, n;
    kuilayout_has_field has;
    void * userdata;
} kuilayout__checker;

static void kuilayout__problem(kuilayout__checker * const k, const unsigned line, const unsigned column, const char * const format, ...)
{
    if (k->n < k->max)
    {
        kuilayout_problem * const p = &k->problems[k->n];
        p->line = line, p->column = column;
        va_list args;
        va_start(args, format);
        vsnprintf(p->message, sizeof(p->message), format, args);
        va_end(args);
    }
    k->n++;
}

// (kui's elements, as kuijs knows them)
static int kuilayout__kui_tag(const char * const t)
{
    static const char * const tags[] = {
        "box", "text", "button", "scroll", "input", "textarea", "select", "option", "canvas", "image", "sprite", "bar",
        "span", "b", "strong", "i", "em", "u", "s", "slot",
    };
    for (size_t i = 0; i < sizeof(tags) / sizeof(tags[0]); i++) if (strcmp(t, tags[i]) == 0) return 1;
    return 0;
}

static int kuilayout__in_list(const kuilayout_value * const list, const char * const name, const size_t n)
{
    if (list == NULL || list->kind != kuilayout_array) return 0;
    for (unsigned i = 0; i < list->n; i++)
        if (strlen(list->items[i].text) == n && strncmp(list->items[i].text, name, n) == 0) return 1;
    return 0;
}

static int kuilayout__in_object(const kuilayout_value * const obj, const char * const name, const size_t n)
{
    if (obj == NULL || obj->kind != kuilayout_object) return 0;
    for (unsigned i = 0; i < obj->n; i++) if (strlen(obj->keys[i]) == n && strncmp(obj->keys[i], name, n) == 0) return 1;
    return 0;
}

// (whether a name's imported, or a component of the document)
static int kuilayout__known_component(const kuilayout_doc * const doc, const char * const name)
{
    if (kuilayout_find_component(doc, name) >= 0) return 1;
    for (unsigned i = 0; i < doc->imports_n; i++)
        for (unsigned k = 0; k < doc->imports[i].n; k++) if (strcmp(doc->imports[i].names[k], name) == 0) return 1;
    return 0;
}

// (a binding: a path's first name a prop, a host, item or index in a
// repeat, data; a call a conversion; in a handler, an event's or set)
static void kuilayout__check_value(kuilayout__checker * const k, const kuilayout_value * const v, const int repeat, const int handler)
{
    const kuilayout_component * const c = k->component;
    switch (v->kind)
    {
        case kuilayout_ref:
        {
            const char * const dot = strchr(v->text, '.');
            const size_t n = dot != NULL ? (size_t)(dot - v->text) : strlen(v->text);
            // (item, index and last: a repeat's inside one, else props as any)
            const int item = ((n == 4u && strncmp(v->text, "item", 4) == 0) || (n == 5u && strncmp(v->text, "index", 5) == 0) ||
                (n == 4u && strncmp(v->text, "last", 4) == 0)) &&
                (repeat || !kuilayout__in_object(&c->parts[kuilayout_props], v->text, n));
            if (item && !repeat) kuilayout__problem(k, v->line, v->column, "'%.*s' outside a repeat (each)", (int)n, v->text);
            else if (!item && !(n == 4u && strncmp(v->text, "data", 4) == 0) && !kuilayout__in_object(&c->parts[kuilayout_props], v->text, n) &&
                !kuilayout__in_list(&c->parts[kuilayout_hosts], v->text, n))
                kuilayout__problem(k, v->line, v->column, "'%.*s' is no prop or host of %s", (int)n, v->text, c->name);
            else if (!item && dot == NULL && kuilayout__in_list(&c->parts[kuilayout_hosts], v->text, n))
                kuilayout__problem(k, v->line, v->column, "a host's field, not the host ('%s.field')", v->text);
            else if (!item && dot != NULL && k->has != NULL && kuilayout__in_list(&c->parts[kuilayout_hosts], v->text, n))
            {
                // (its first field: player.stats.hp's stats)
                char host[64], field[64];
                const char * const end = dot + 1 + strcspn(dot + 1, ".[");
                snprintf(host, sizeof(host), "%.*s", (int)n, v->text);
                snprintf(field, sizeof(field), "%.*s", (int)(end - dot - 1), dot + 1);
                if (k->has(k->userdata, host, field) == 0)
                    kuilayout__problem(k, v->line, v->column, "'%s': %s has no field %s", v->text, host, field);
            }
            break;
        }
        case kuilayout_call:
        {
            static const char * const conversions[] = { "percent", "px", "format", "not", "eq", "choose" };
            int known = 0;
            for (size_t i = 0; i < sizeof(conversions) / sizeof(conversions[0]); i++) if (strcmp(v->text, conversions[i]) == 0) known = 1;
            const int event = kuilayout__in_object(&c->parts[kuilayout_events], v->text, strlen(v->text));
            if (handler && (event || strcmp(v->text, "set") == 0))
            {
                if (strcmp(v->text, "set") == 0 && (v->n != 2u || v->items[0].kind != kuilayout_ref ||
                    !kuilayout__in_list(&c->parts[kuilayout_hosts], v->items[0].text, (size_t)(strchr(v->items[0].text, '.') != NULL ?
                        strchr(v->items[0].text, '.') - v->items[0].text : (ptrdiff_t)strlen(v->items[0].text)))))
                    kuilayout__problem(k, v->line, v->column, "set(host.field, value) expected");
            }
            else if (!known) kuilayout__problem(k, v->line, v->column, "'%s' is no conversion (percent, px, format, not, eq, choose)%s", v->text,
                handler ? " or event" : "");
            for (unsigned i = 0; i < v->n; i++) kuilayout__check_value(k, &v->items[i], repeat, 0);
            break;
        }
        case kuilayout_array:
        case kuilayout_object:
            for (unsigned i = 0; i < v->n; i++) kuilayout__check_value(k, &v->items[i], repeat, 0);
            break;
        case kuilayout_string:
            // (a handler's string: an event's name)
            if (handler && !kuilayout__in_object(&c->parts[kuilayout_events], v->text, strlen(v->text)))
                kuilayout__problem(k, v->line, v->column, "'%s' is no event of %s", v->text, c->name);
            break;
    }
}

static void kuilayout__check_node(kuilayout__checker * const k, const unsigned id, int repeat)
{
    const kuilayout_node * const n = kuilayout_node_of(k->doc, id);
    if (n->kind == kuilayout_expr) kuilayout__check_value(k, &n->value, repeat, 0);
    if (n->kind != kuilayout_element) return;
    const int component = n->tag[0] >= 'A' && n->tag[0] <= 'Z';
    if (component && !kuilayout__known_component(k->doc, n->tag))
        kuilayout__problem(k, n->line, n->column, "<%s>: no such component (in this file or imported)", n->tag);
    else if (!component && !kuilayout__kui_tag(n->tag)) kuilayout__problem(k, n->line, n->column, "<%s>: no such kui element", n->tag);
    if (strcmp(n->tag, "slot") == 0)
    {
        const kuilayout_value * const name = kuilayout_attr_of(k->doc, id, "name");
        if (name == NULL || name->kind != kuilayout_string || !kuilayout__in_list(&k->component->parts[kuilayout_slots], name->text, strlen(name->text)))
            kuilayout__problem(k, n->line, n->column, "<slot>: its name isn't one of %s's slots", k->component->name);
    }
    const kuilayout_value * const each = kuilayout_attr_of(k->doc, id, "each");
    if (each != NULL)
    {
        if (each->kind != kuilayout_ref) kuilayout__problem(k, each->line, each->column, "each: a list prop or host field");
        else kuilayout__check_value(k, each, repeat, 0);
        repeat = 1;
    }
    for (unsigned i = 0; i < n->attrs_n; i++)
    {
        const kuilayout_attr * const a = &n->attrs[i];
        if (strcmp(a->name, "each") == 0) continue;
        const int handler = a->name[0] == 'o' && a->name[1] == 'n' && a->name[2] >= 'A' && a->name[2] <= 'Z';
        if (handler && a->value.kind != kuilayout_string && a->value.kind != kuilayout_call)
            kuilayout__problem(k, a->value.line, a->value.column, "%s: an event's name, an event(args), or set(host.field, value)", a->name);
        else if (strcmp(a->name, "class") == 0 || strcmp(a->name, "name") == 0 || strcmp(a->name, "key") == 0)
            continue;
        else kuilayout__check_value(k, &a->value, repeat, handler);
    }
    for (unsigned i = 0; i < n->children_n; i++) kuilayout__check_node(k, n->children[i], repeat);
}

KUILAYOUT_EXPORT unsigned kuilayout_check(const kuilayout_doc * const doc, kuilayout_problem * const problems, const unsigned max)
{
    return kuilayout_check_fields(doc, NULL, NULL, problems, max);
}

KUILAYOUT_EXPORT unsigned kuilayout_check_fields(const kuilayout_doc * const doc, const kuilayout_has_field has, void * const userdata,
    kuilayout_problem * const problems, const unsigned max)
{
    if (doc == NULL) return 0u;
    kuilayout__checker k = { .doc = doc, .problems = problems, .max = problems != NULL ? max : 0u, .has = has, .userdata = userdata };
    for (unsigned i = 0; i < doc->components_n; i++)
    {
        k.component = doc->components[i];
        const kuilayout_value * const variants = &k.component->parts[kuilayout_variants];
        for (unsigned v = 0; variants->kind == kuilayout_object && v < variants->n; v++)
            if (!kuilayout__in_object(&k.component->parts[kuilayout_props], variants->items[v].text, strlen(variants->items[v].text)))
                kuilayout__problem(&k, variants->line, variants->column, "variant %s: '%s' is no prop of %s", variants->keys[v],
                    variants->items[v].text, k.component->name);
        kuilayout__check_node(&k, k.component->root, 0);
    }
    return k.n;
}

#endif // KUILAYOUT_IMPLEMENTED
#endif // KUILAYOUT_IMPLEMENTATION

/* ---- the runtime (with kui.h included first) ---- */

#if defined(KUI_H) && !defined(KUILAYOUT_RUNTIME_H)
#define KUILAYOUT_RUNTIME_H

// What a component built needs from its host: each callback may be NULL.
typedef struct kuilayout_env
{
    void * userdata;
    // a host field's value ("player.health") into *out (borrowed: good
    // until the next call into env); 0: none
    int (*host)(void * userdata, const char * path, kuilayout_value * out);
    // set(host.field, value) in a handler
    void (*set)(void * userdata, const char * path, const kuilayout_value * value);
    // an event of the component built raised (its args)
    void (*event)(void * userdata, const char * name, const kuilayout_value * args, unsigned n);
    // a slot of the component built: its content made here (kui's
    // immediate API, into the element open)
    void (*slot)(void * userdata, const char * name);
    // a document another imports from (from as it's written: "./x.kui.jsx";
    // NULL: none)
    kuilayout_doc * (*import)(void * userdata, const kuilayout_doc * doc, const char * from);
    // each kui element built, and the node it's built from (in doc: a
    // component's of an import's its own document's); a component's root
    // also its use's (first: its use's, in the use's document)
    void (*built)(void * userdata, const kuilayout_doc * doc, unsigned node, kui_el el);
} kuilayout_env;

// component (by its name) built into kui's tree with kui's immediate API
// (between kui_begin and kui_end, into the element open), from props (an
// object of the props' values: missing ones none; NULL: none), keyed by key
// among its siblings (NULL: by its place). Its css is added to kui's rules
// the first time (and again when it's edited); its events polled as it's
// built (kui's last update's), and raised through env.
KUILAYOUT_EXPORT kuilayout_result kuilayout_build(kuilayout_doc * doc, kui * ui, const char * component, const char * key,
    const kuilayout_value * props, const kuilayout_env * env);

#endif // KUILAYOUT_RUNTIME_H

#if defined(KUILAYOUT_IMPLEMENTATION) && defined(KUI_H) && !defined(KUILAYOUT_RUNTIME_IMPLEMENTED)
#define KUILAYOUT_RUNTIME_IMPLEMENTED

// (where a binding's read: a component built's props, its repeat's item;
// its use's scope, for its events and its slots' children)
typedef struct kuilayout__scope
{
    kuilayout_doc * doc;
    const kuilayout_component * component;
    const kuilayout_value * props;
    const kuilayout_value * item;
    unsigned index;
    int repeat, last;
    const kuilayout_env * env;
    kui * ui;
    const struct kuilayout__scope * use;
    unsigned use_node;
} kuilayout__scope;

static void kuilayout__eval(const kuilayout__scope * s, const kuilayout_value * v, kuilayout_value * out);

// (a value's text: strings as they are, numbers as JS writes them)
static void kuilayout__put_text(kuilayout__buf * const b, const kuilayout_value * const v)
{
    switch (v->kind)
    {
        case kuilayout_string: kuilayout__puts(b, v->text); break;
        case kuilayout_number: kuilayout__put_number(b, v->number); break;
        case kuilayout_bool: kuilayout__puts(b, v->boolean ? "true" : "false"); break;
        default: break;
    }
}

static int kuilayout__truthy(const kuilayout_value * const v)
{
    switch (v->kind)
    {
        case kuilayout_bool: return v->boolean != 0;
        case kuilayout_number: return v->number != 0.0;
        case kuilayout_string: return v->text[0] != '\0';
        case kuilayout_array:
        case kuilayout_object: return 1;
        default: return 0;
    }
}

// (a path's rest (".a.b") into a value: its member, copied; none)
static void kuilayout__walk(const kuilayout_doc * const doc, const kuilayout_value * v, const char * rest, kuilayout_value * const out)
{
    char name[128];
    while (v != NULL && *rest == '.')
    {
        rest++;
        size_t n = 0;
        while (rest[n] != '\0' && rest[n] != '.') n++;
        if (n >= sizeof(name)) return;
        memcpy(name, rest, n);
        name[n] = '\0';
        rest += n;
        v = kuilayout__member(v, name);
    }
    if (v != NULL && !kuilayout__copy(doc, v, out)) memset(out, 0, sizeof(*out));
}

// (a ref: a repeat's item, index or last; a prop; a host's field)
static void kuilayout__ref(const kuilayout__scope * const s, const char * const path, kuilayout_value * const out)
{
    const char * const dot = strchr(path, '.');
    const size_t n = dot != NULL ? (size_t)(dot - path) : strlen(path);
    const char * const rest = path + n;
    if (s->repeat && n == 4u && strncmp(path, "item", 4) == 0) { kuilayout__walk(s->doc, s->item, rest, out); return; }
    if (s->repeat && n == 5u && strncmp(path, "index", 5) == 0) { *out = kuilayout_number_value((double)s->index); return; }
    if (s->repeat && n == 4u && strncmp(path, "last", 4) == 0) { *out = kuilayout_bool_value(s->last); return; }
    const kuilayout_value * const props = &s->component->parts[kuilayout_props];
    if (kuilayout__in_object(props, path, n))
    {
        char name[128];
        if (n >= sizeof(name)) return;
        memcpy(name, path, n);
        name[n] = '\0';
        kuilayout__walk(s->doc, kuilayout__member(s->props, name), rest, out);
        return;
    }
    // (a host's field, or the app's data's (data.x: its useData's))
    if ((kuilayout__in_list(&s->component->parts[kuilayout_hosts], path, n) || (n == 4u && strncmp(path, "data", 4) == 0)) &&
        s->env->host != NULL)
    {
        kuilayout_value borrowed;
        memset(&borrowed, 0, sizeof(borrowed));
        if (s->env->host(s->env->userdata, path, &borrowed) && !kuilayout__copy(s->doc, &borrowed, out)) memset(out, 0, sizeof(*out));
    }
}

// (a string made from a buffer's text into out)
static void kuilayout__text_value(const kuilayout_doc * const doc, kuilayout__buf * const b, kuilayout_value * const out)
{
    memset(out, 0, sizeof(*out));
    if (b->failed || b->s == NULL) { kuilayout__free(doc, b->s); return; }
    out->kind = kuilayout_string;
    out->text = b->s;
}

// (format(x, "... {0} ..." or "{0:0.00}"): x in place of each {0}, to a
// fixed count of decimals when it says)
static void kuilayout__format(const kuilayout_doc * const doc, const kuilayout_value * const x, const char * f, kuilayout_value * const out)
{
    kuilayout__buf b = { .doc = doc };
    kuilayout__put(&b, "", 0);
    while (*f != '\0')
    {
        if (f[0] == '{' && f[1] == '0' && (f[2] == '}' || f[2] == ':'))
        {
            const char * end = strchr(f, '}');
            if (end == NULL) break;
            int decimals = -1;
            if (f[2] == ':')
            {
                const char * point = memchr(f, '.', (size_t)(end - f));
                decimals = point != NULL ? (int)(end - point - 1) : 0;
            }
            if (decimals >= 0 && x->kind == kuilayout_number)
            {
                char tmp[64];
                snprintf(tmp, sizeof(tmp), "%.*f", decimals > 12 ? 12 : decimals, x->number);
                kuilayout__puts(&b, tmp);
            }
            else kuilayout__put_text(&b, x);
            f = end + 1;
            continue;
        }
        kuilayout__putc(&b, *f++);
    }
    kuilayout__text_value(doc, &b, out);
}

static void kuilayout__call(const kuilayout__scope * const s, const kuilayout_value * const v, kuilayout_value * const out)
{
    kuilayout_value a[3];
    memset(a, 0, sizeof(a));
    for (unsigned i = 0; i < v->n && i < 3u; i++) kuilayout__eval(s, &v->items[i], &a[i]);
    const char * const f = v->text;
    if (strcmp(f, "percent") == 0 || strcmp(f, "px") == 0)
    {
        kuilayout__buf b = { .doc = s->doc };
        kuilayout__put(&b, "", 0);
        const int percent = f[1] == 'e';
        if (a[0].kind == kuilayout_number) kuilayout__put_number(&b, percent ? a[0].number * 100.0 : a[0].number);
        else kuilayout__put(&b, "0", 1);
        kuilayout__puts(&b, percent ? "%" : "px");
        kuilayout__text_value(s->doc, &b, out);
    }
    else if (strcmp(f, "format") == 0) kuilayout__format(s->doc, &a[0], a[1].kind == kuilayout_string ? a[1].text : "{0}", out);
    else if (strcmp(f, "not") == 0) *out = kuilayout_bool_value(!kuilayout__truthy(&a[0]));
    else if (strcmp(f, "eq") == 0) *out = kuilayout_bool_value(kuilayout_value_equal(&a[0], &a[1]));
    else if (strcmp(f, "choose") == 0)
    {
        *out = kuilayout__truthy(&a[0]) ? a[1] : a[2];
        memset(kuilayout__truthy(&a[0]) ? &a[1] : &a[2], 0, sizeof(kuilayout_value));
    }
    for (unsigned i = 0; i < 3u; i++) kuilayout_value_free(s->doc, &a[i]);
}

// (a value's binding read: out made (none: nothing there))
static void kuilayout__eval(const kuilayout__scope * const s, const kuilayout_value * const v, kuilayout_value * const out)
{
    memset(out, 0, sizeof(*out));
    switch (v->kind)
    {
        case kuilayout_ref: kuilayout__ref(s, v->text, out); return;
        case kuilayout_call: kuilayout__call(s, v, out); return;
        case kuilayout_array:
        case kuilayout_object:
        {
            // (its items read)
            out->kind = v->kind;
            for (unsigned i = 0; i < v->n; i++)
            {
                kuilayout_value item;
                kuilayout__eval(s, &v->items[i], &item);
                char * const key = v->keys != NULL ? kuilayout__strdup(s->doc, v->keys[i]) : NULL;
                if ((v->keys != NULL && key == NULL) || !kuilayout__push(s->doc, out, key, &item))
                {
                    kuilayout__free(s->doc, key);
                    kuilayout_value_free(s->doc, &item);
                }
            }
            return;
        }
        default:
            if (!kuilayout__copy(s->doc, v, out)) memset(out, 0, sizeof(*out));
            return;
    }
}

// (a CSS property's: unitless, as kuijs's style objects have them)
static int kuilayout__unitless(const char * const name)
{
    static const char * const unitless[] = {
        "flex", "flexGrow", "flexShrink", "order", "opacity", "fontWeight", "zIndex", "aspectRatio", "gridColumn", "gridRow", "gridArea",
    };
    for (size_t i = 0; i < sizeof(unitless) / sizeof(unitless[0]); i++) if (strcmp(name, unitless[i]) == 0) return 1;
    return 0;
}

// (a style object as CSS's declarations: names kebab-cased, numbers px)
static void kuilayout__style(const kuilayout__scope * const s, const kuilayout_value * const style, kuilayout__buf * const b)
{
    kuilayout_value v;
    kuilayout__eval(s, style, &v);
    if (v.kind == kuilayout_string) kuilayout__puts(b, v.text);
    for (unsigned i = 0; v.kind == kuilayout_object && i < v.n; i++)
    {
        const kuilayout_value * const x = &v.items[i];
        if (x->kind != kuilayout_string && x->kind != kuilayout_number) continue;
        for (const char * c = v.keys[i]; *c != '\0'; c++)
        {
            if (*c >= 'A' && *c <= 'Z') kuilayout__putc(b, '-'), kuilayout__putc(b, (char)(*c - 'A' + 'a'));
            else kuilayout__putc(b, *c);
        }
        kuilayout__puts(b, ": ");
        kuilayout__put_text(b, x);
        if (x->kind == kuilayout_number && !kuilayout__unitless(v.keys[i])) kuilayout__puts(b, "px");
        kuilayout__puts(b, "; ");
    }
    kuilayout_value_free(s->doc, &v);
}

static void kuilayout__raise(const kuilayout__scope * s, const char * name, const kuilayout_value * args, unsigned n);

// (a handler: an event's name, event(args), or set(host.field, value))
static void kuilayout__handle(const kuilayout__scope * const s, const kuilayout_value * const h, const kuilayout_value * const args,
    const unsigned n)
{
    if (h->kind == kuilayout_string)
    {
        kuilayout__raise(s, h->text, args, n);
        return;
    }
    if (h->kind != kuilayout_call) return;
    if (strcmp(h->text, "set") == 0)
    {
        if (h->n != 2u || h->items[0].kind != kuilayout_ref || s->env->set == NULL) return;
        kuilayout_value v;
        kuilayout__eval(s, &h->items[1], &v);
        s->env->set(s->env->userdata, h->items[0].text, &v);
        kuilayout_value_free(s->doc, &v);
        return;
    }
    kuilayout_value got[8];
    const unsigned got_n = h->n < 8u ? h->n : 8u;
    for (unsigned i = 0; i < got_n; i++) kuilayout__eval(s, &h->items[i], &got[i]);
    kuilayout__raise(s, h->text, got, got_n);
    for (unsigned i = 0; i < got_n; i++) kuilayout_value_free(s->doc, &got[i]);
}

// (an event of the component s builds: its use's handler, or the host's)
static void kuilayout__raise(const kuilayout__scope * const s, const char * const name, const kuilayout_value * const args, const unsigned n)
{
    if (s->use == NULL)
    {
        if (s->env->event != NULL) s->env->event(s->env->userdata, name, args, n);
        return;
    }
    char handler[136];
    snprintf(handler, sizeof(handler), "on%c%s", name[0] >= 'a' && name[0] <= 'z' ? name[0] - 'a' + 'A' : name[0], name + 1);
    const kuilayout_value * const h = kuilayout_attr_of(s->use->doc, s->use_node, handler);
    if (h != NULL) kuilayout__handle(s->use, h, args, n);
}

static void kuilayout__build_node(const kuilayout__scope * s, unsigned id, int root);

// (a component's own instance: its root, last built, and its breakpoints)
typedef struct kuilayout__instance
{
    kui_el root;
} kuilayout__instance;

// (a use of a component: in this document, or one it imports)
static const kuilayout_component * kuilayout__resolve(const kuilayout__scope * const s, const char * const name, kuilayout_doc ** const doc)
{
    const int here = kuilayout_find_component(s->doc, name);
    if (here >= 0) { *doc = s->doc; return s->doc->components[here]; }
    if (s->env->import == NULL) return NULL;
    for (unsigned i = 0; i < s->doc->imports_n; i++)
        for (unsigned k = 0; k < s->doc->imports[i].n; k++)
            if (strcmp(s->doc->imports[i].names[k], name) == 0)
            {
                kuilayout_doc * const other = s->env->import(s->env->userdata, s->doc, s->doc->imports[i].from);
                const int at = kuilayout_find_component(other, name);
                if (at < 0) return NULL;
                *doc = other;
                return other->components[at];
            }
    return NULL;
}

// (a component built: its css added, an instance of its own, its root's
// classes its variants' and breakpoints')
static void kuilayout__build_component(kuilayout_doc * const doc, const kuilayout_component * const c, kui * const ui, const kvg_u64 key,
    const kuilayout_value * const props, const kuilayout_env * const env, const kuilayout__scope * const use, const unsigned use_node)
{
    // (its css scoped to it, once a kui: keyed by its text; an edited one's
    // added too)
    if (c->parts[kuilayout_css].kind == kuilayout_string)
    {
        const kvg_u64 rules_key = kui_hash(c->parts[kuilayout_css].text) ^ kui_hash(c->name) * 0x9e3779b97f4a7c15ull;
        kuilayout__buf css = { .doc = doc };
        kuilayout__put(&css, "", 0);
        kuilayout__scoped_css(&css, c->name, c->parts[kuilayout_css].text);
        if (!css.failed) (void)kui_add_rules_once(ui, rules_key, css.s);
        kuilayout__free(doc, css.s);
    }
    kvg_bool fresh = kvg_false;
    kuilayout__instance * const instance = (kuilayout__instance *)kui_component_begin(ui, c->name, key, sizeof(kuilayout__instance), &fresh);
    kuilayout__scope s = { .doc = doc, .component = c, .props = props, .env = env, .ui = ui, .use = use, .use_node = use_node };
    if (instance != NULL)
    {
        kuilayout__build_node(&s, c->root, 1);
        instance->root = kui_last(ui);
        kui_component_end(ui);
    }
}

// (its root's own classes: its variants' and breakpoints')
static void kuilayout__root_classes(const kuilayout__scope * const s, kuilayout__buf * const b)
{
    const kuilayout_component * const c = s->component;
    // (its user's scope too: its user's rules reach its root)
    if (s->use != NULL && s->use->component != NULL)
    {
        kuilayout__puts(b, " kl-");
        kuilayout__puts(b, s->use->component->name);
    }
    const kuilayout_value * const variants = &c->parts[kuilayout_variants];
    for (unsigned i = 0; variants->kind == kuilayout_object && i < variants->n; i++)
    {
        const kuilayout_value * const v = kuilayout__member(s->props, variants->items[i].text);
        if (v == NULL) continue;
        if (v->kind == kuilayout_string && v->text[0] != '\0')
        {
            // (an enum's: name-value)
            kuilayout__putc(b, ' '), kuilayout__puts(b, variants->keys[i]), kuilayout__putc(b, '-'), kuilayout__puts(b, v->text);
        }
        else if (kuilayout__truthy(v)) kuilayout__putc(b, ' '), kuilayout__puts(b, variants->keys[i]);
    }
}

// (whether an attribute's the runtime's own, not an element's or a prop)
static int kuilayout__special(const char * const name)
{
    return strcmp(name, "each") == 0 || strcmp(name, "if") == 0 || strcmp(name, "key") == 0 || strcmp(name, "slot") == 0;
}

static int kuilayout__handler(const char * const name)
{
    return name[0] == 'o' && name[1] == 'n' && name[2] >= 'A' && name[2] <= 'Z';
}

// (an attribute's value read as text into a buffer)
static void kuilayout__attr_text(const kuilayout__scope * const s, const kuilayout_value * const v, kuilayout__buf * const b)
{
    kuilayout_value x;
    kuilayout__eval(s, v, &x);
    kuilayout__put_text(b, &x);
    kuilayout_value_free(s->doc, &x);
}

// (a sprite's src: an object { set, sprite } (an engine's sprite as its
// data has it) as "set/sprite"; else its text)
static void kuilayout__sprite_src(const kuilayout__scope * const s, const kuilayout_value * const v, kuilayout__buf * const b)
{
    kuilayout_value x;
    kuilayout__eval(s, v, &x);
    const kuilayout_value * set = NULL, * sprite = NULL;
    for (unsigned i = 0; x.kind == kuilayout_object && i < x.n; i++)
    {
        if (strcmp(x.keys[i], "set") == 0) set = &x.items[i];
        if (strcmp(x.keys[i], "sprite") == 0) sprite = &x.items[i];
    }
    if (set != NULL)
    {
        kuilayout__put_text(b, set);
        if (sprite != NULL) kuilayout__puts(b, "/"), kuilayout__put_text(b, sprite);
    }
    else kuilayout__put_text(b, &x);
    kuilayout_value_free(s->doc, &x);
}

// (the text kids of a text-holding element, read and joined)
static void kuilayout__children_text(const kuilayout__scope * const s, const kuilayout_node * const n, kuilayout__buf * const b)
{
    for (unsigned i = 0; i < n->children_n; i++)
    {
        const kuilayout_node * const c = kuilayout_node_of(s->doc, n->children[i]);
        if (c->kind == kuilayout_text) kuilayout__puts(b, c->text);
        else if (c->kind == kuilayout_expr) kuilayout__attr_text(s, &c->value, b);
    }
}

// (an element's events, as kui's last update had them: its handlers called)
static void kuilayout__events(const kuilayout__scope * const s, const kuilayout_node * const n, const kui_el el)
{
    kvg_u32 happened = 0;
    int asked = 0;
    for (unsigned i = 0; i < n->attrs_n; i++)
    {
        const kuilayout_attr * const a = &n->attrs[i];
        if (!kuilayout__handler(a->name)) continue;
        if (strcmp(a->name, "onClick") == 0)
        {
            if (kui_clicked(s->ui, el) > 0) kuilayout__handle(s, &a->value, NULL, 0);
            continue;
        }
        if (strcmp(a->name, "onDrag") == 0)
        {
            layz_point d;
            if (kui_dragged(s->ui, el, &d))
            {
                const kuilayout_value args[2] = { kuilayout_number_value(d.x), kuilayout_number_value(d.y) };
                kuilayout__handle(s, &a->value, args, 2);
            }
            continue;
        }
        if (strcmp(a->name, "onChange") == 0 || strcmp(a->name, "onSubmit") == 0)
        {
            // (an input's, a textarea's, a select's: its value)
            if (a->name[2] == 'C' ? kui_changed(s->ui, el) : kui_submitted(s->ui, el))
            {
                const char * const value = kui_get_value(s->ui, el);
                const kuilayout_value args[1] = { kuilayout_string_value(value != NULL ? value : "") };
                kuilayout__handle(s, &a->value, args, 1);
            }
            continue;
        }
        static const struct { const char * name; unsigned kind; } kinds[] = {
            { "onMouseDown", layz_event_press }, { "onMouseUp", layz_event_release }, { "onMouseEnter", layz_event_enter },
            { "onMouseLeave", layz_event_leave }, { "onFocus", layz_event_focus }, { "onBlur", layz_event_blur },
        };
        for (size_t k = 0; k < sizeof(kinds) / sizeof(kinds[0]); k++)
        {
            if (strcmp(a->name, kinds[k].name) != 0) continue;
            if (!asked) happened = kui_happened(s->ui, el), asked = 1;
            if (!((happened >> kinds[k].kind) & 1u)) continue;
            // (a press's or a release's: where in it, 0 to 1 across and down)
            layz_point at;
            const layz_bounds b = kui_bounds(s->ui, el);
            if (k < 2u && kui_pointer(s->ui, &at) && b.max.x > b.min.x && b.max.y > b.min.y)
            {
                const kuilayout_value args[2] = {
                    kuilayout_number_value((at.x - b.min.x) / (b.max.x - b.min.x)), kuilayout_number_value((at.y - b.min.y) / (b.max.y - b.min.y)),
                };
                kuilayout__handle(s, &a->value, args, 2);
            }
            else kuilayout__handle(s, &a->value, NULL, 0);
        }
    }
}

// (kui's elements edited: their value)
static int kuilayout__edits(const char * const tag)
{
    return strcmp(tag, "input") == 0 || strcmp(tag, "textarea") == 0 || strcmp(tag, "select") == 0;
}

// (kui's elements that hold their text)
static int kuilayout__holds_text(const char * const tag)
{
    static const char * const tags[] = { "text", "button", "option", "span", "b", "strong", "i", "em", "u", "s" };
    for (size_t i = 0; i < sizeof(tags) / sizeof(tags[0]); i++) if (strcmp(tag, tags[i]) == 0) return 1;
    return 0;
}

static int kuilayout__span(const char * const tag)
{
    return kuilayout__holds_text(tag) && strcmp(tag, "text") != 0 && strcmp(tag, "button") != 0 && strcmp(tag, "option") != 0;
}

// (an element built: a kui element, a slot's content, or a component's use;
// key its key (NULL: its place), comp_key a use's instance key)
static void kuilayout__build_element(const kuilayout__scope * const s, const unsigned id, const int root, const char * const key,
    const kvg_u64 comp_key)
{
    const kuilayout_node * const n = kuilayout_node_of(s->doc, id);
    if (n->tag[0] >= 'A' && n->tag[0] <= 'Z')
    {
        kuilayout_doc * doc = NULL;
        const kuilayout_component * const c = kuilayout__resolve(s, n->tag, &doc);
        if (c == NULL) return;
        // its props: its attributes read here
        kuilayout_value props;
        memset(&props, 0, sizeof(props));
        props.kind = kuilayout_object;
        for (unsigned i = 0; i < n->attrs_n; i++)
        {
            const kuilayout_attr * const a = &n->attrs[i];
            if (kuilayout__special(a->name) || kuilayout__handler(a->name)) continue;
            kuilayout_value v;
            kuilayout__eval(s, &a->value, &v);
            char * const name = kuilayout__strdup(s->doc, a->name);
            if (name == NULL || !kuilayout__push(s->doc, &props, name, &v))
            {
                kuilayout__free(s->doc, name);
                kuilayout_value_free(s->doc, &v);
            }
        }
        kuilayout__build_component(doc, c, s->ui, comp_key, &props, s->env, s, id);
        kuilayout_value_free(s->doc, &props);
        return;
    }
    if (strcmp(n->tag, "slot") == 0)
    {
        const kuilayout_value * const name = kuilayout_attr_of(s->doc, id, "name");
        if (name == NULL || name->kind != kuilayout_string) return;
        if (s->use == NULL)
        {
            if (s->env->slot != NULL) s->env->slot(s->env->userdata, name->text);
            return;
        }
        // (its use's children for it, in its use's scope)
        const kuilayout_node * const use = kuilayout_node_of(s->use->doc, s->use_node);
        for (unsigned i = 0; i < use->children_n; i++)
        {
            const kuilayout_value * const at = kuilayout_attr_of(s->use->doc, use->children[i], "slot");
            if (at != NULL && at->kind == kuilayout_string && strcmp(at->text, name->text) == 0) kuilayout__build_node(s->use, use->children[i], 0);
        }
        return;
    }
    kuilayout__buf classes = { .doc = s->doc };
    kuilayout__put(&classes, "", 0);
    const kuilayout_value * const cls = kuilayout_attr_of(s->doc, id, "class");
    if (cls != NULL) kuilayout__attr_text(s, cls, &classes);
    // (its component's scope: each element it builds has it)
    kuilayout__puts(&classes, " kl-");
    kuilayout__puts(&classes, s->component->name);
    if (root) kuilayout__root_classes(s, &classes);
    // (a root: its use's class and style its too)
    const kuilayout_value * const use_class = root && s->use != NULL && kuilayout__forwards(s->component, "class") ?
        kuilayout_attr_of(s->use->doc, s->use_node, "class") : NULL;
    const kuilayout_value * const use_style = root && s->use != NULL && kuilayout__forwards(s->component, "style") ?
        kuilayout_attr_of(s->use->doc, s->use_node, "style") : NULL;
    if (use_class != NULL)
    {
        kuilayout__putc(&classes, ' ');
        kuilayout__attr_text(s->use, use_class, &classes);
    }
    const char * const class_text = classes.s != NULL && classes.s[0] == ' ' ? classes.s + 1 : classes.s;
    // its text, when it holds only text
    int elements = 0, texts = 0;
    for (unsigned i = 0; i < n->children_n; i++)
    {
        const unsigned k = kuilayout_node_of(s->doc, n->children[i])->kind;
        if (k == kuilayout_element) elements++;
        else if (k == kuilayout_text || k == kuilayout_expr) texts++;
    }
    const int holds = kuilayout__holds_text(n->tag);
    const int leaf_text = holds && elements == 0 && texts > 0;
    const int open = !leaf_text && elements + texts > 0;
    kui_el el;
    if (open) el = kui_open(s->ui, n->tag, key, class_text);
    else el = kui_leaf(s->ui, n->tag, key, class_text);
    kuilayout__free(s->doc, classes.s);
    if (root && s->use != NULL && s->env->built != NULL) s->env->built(s->env->userdata, s->use->doc, s->use_node, el);
    if (s->env->built != NULL) s->env->built(s->env->userdata, s->doc, id, el);
    // (its root: its breakpoints as kui's size classes, worked out as it's
    // laid out)
    if (root)
    {
        kuilayout__buf spec = { .doc = s->doc };
        kuilayout__put(&spec, "", 0);
        kuilayout__size_spec(&spec, s->component);
        if (!spec.failed) (void)kui_set_size_classes(s->ui, el, spec.s);
        kuilayout__free(s->doc, spec.s);
    }
    if (leaf_text)
    {
        kuilayout__buf text = { .doc = s->doc };
        kuilayout__put(&text, "", 0);
        kuilayout__children_text(s, n, &text);
        if (!text.failed) (void)kui_set_text(s->ui, el, text.s);
        kuilayout__free(s->doc, text.s);
    }
    // its attributes (kui's element kept from the last build: those it
    // hasn't now cleared after)
    int had_style = 0, had_id = 0, had_disabled = 0, had_draggable = 0, had_placeholder = 0;
    for (unsigned i = 0; i < n->attrs_n; i++)
    {
        const kuilayout_attr * const a = &n->attrs[i];
        if (kuilayout__special(a->name) || kuilayout__handler(a->name) || strcmp(a->name, "class") == 0) continue;
        had_style |= strcmp(a->name, "style") == 0, had_id |= strcmp(a->name, "id") == 0;
        had_disabled |= strcmp(a->name, "disabled") == 0, had_draggable |= strcmp(a->name, "draggable") == 0;
        had_placeholder |= strcmp(a->name, "placeholder") == 0;
        kuilayout__buf v = { .doc = s->doc };
        kuilayout__put(&v, "", 0);
        if (strcmp(a->name, "style") == 0)
        {
            kuilayout__style(s, &a->value, &v);
            if (use_style != NULL) kuilayout__puts(&v, "; "), kuilayout__style(s->use, use_style, &v);
        }
        else if (strcmp(a->name, "src") == 0) kuilayout__sprite_src(s, &a->value, &v);
        else kuilayout__attr_text(s, &a->value, &v);
        if (!v.failed)
        {
            if (strcmp(a->name, "style") == 0) kui_style(s->ui, v.s);
            else if (strcmp(a->name, "id") == 0) kui_id(s->ui, v.s);
            else if (strcmp(a->name, "disabled") == 0 || strcmp(a->name, "draggable") == 0)
            {
                kuilayout_value x;
                kuilayout__eval(s, &a->value, &x);
                if (a->name[0] == 'd' && a->name[1] == 'i') kui_disabled(s->ui, kuilayout__truthy(&x));
                else kui_draggable(s->ui, kuilayout__truthy(&x));
                kuilayout_value_free(s->doc, &x);
            }
            else if (strcmp(a->name, "placeholder") == 0) (void)kui_set_placeholder(s->ui, el, v.s);
            else if (strcmp(a->name, "value") == 0 && kuilayout__edits(n->tag))
            {
                // (controlled: kept until it's edited; the edit onChange's,
                // the value next given)
                if (!kui_changed(s->ui, el)) (void)kui_set_value(s->ui, el, v.s);
            }
            else (void)kui_set_attr(s->ui, el, a->name, v.s);
        }
        kuilayout__free(s->doc, v.s);
    }
    if (!had_style)
    {
        kuilayout__buf v = { .doc = s->doc };
        kuilayout__put(&v, "", 0);
        if (use_style != NULL) kuilayout__style(s->use, use_style, &v);
        (void)kui_set_style(s->ui, el, use_style != NULL && !v.failed ? v.s : NULL);
        kuilayout__free(s->doc, v.s);
    }
    if (!had_id) (void)kui_set_id(s->ui, el, NULL);
    if (!had_disabled) (void)kui_set_disabled(s->ui, el, kvg_false);
    if (!had_draggable) (void)kui_set_draggable(s->ui, el, kvg_false);
    if (!had_placeholder) (void)kui_set_placeholder(s->ui, el, NULL);
    kuilayout__events(s, n, el);
    if (!open) return;
    const int rich = holds && !leaf_text;
    for (unsigned i = 0; i < n->children_n; i++)
    {
        const kuilayout_node * const c = kuilayout_node_of(s->doc, n->children[i]);
        if (c->kind == kuilayout_text || c->kind == kuilayout_expr)
        {
            kuilayout__buf text = { .doc = s->doc };
            kuilayout__put(&text, "", 0);
            if (c->kind == kuilayout_text) kuilayout__puts(&text, c->text);
            else kuilayout__attr_text(s, &c->value, &text);
            if (!text.failed)
            {
                if (rich) (void)kui_span(s->ui, "span", NULL, NULL, text.s);
                else (void)kui_text(s->ui, NULL, NULL, text.s);
            }
            kuilayout__free(s->doc, text.s);
        }
        else if (c->kind == kuilayout_element && (!rich || kuilayout__span(c->tag) || (c->tag[0] >= 'A' && c->tag[0] <= 'Z') ||
            strcmp(c->tag, "slot") == 0)) kuilayout__build_node(s, n->children[i], 0);
    }
    kui_close(s->ui);
}

// (a node built: its condition, its repeat)
static void kuilayout__build_node(const kuilayout__scope * const s, const unsigned id, const int root)
{
    const kuilayout_node * const n = kuilayout_node_of(s->doc, id);
    if (n->kind == kuilayout_text || n->kind == kuilayout_expr)
    {
        kuilayout__buf text = { .doc = s->doc };
        kuilayout__put(&text, "", 0);
        if (n->kind == kuilayout_text) kuilayout__puts(&text, n->text);
        else kuilayout__attr_text(s, &n->value, &text);
        if (!text.failed) (void)kui_text(s->ui, NULL, NULL, text.s);
        kuilayout__free(s->doc, text.s);
        return;
    }
    if (n->kind != kuilayout_element) return;
    const kuilayout_value * const cond = kuilayout_attr_of(s->doc, id, "if");
    if (cond != NULL)
    {
        kuilayout_value v;
        kuilayout__eval(s, cond, &v);
        const int shown = kuilayout__truthy(&v);
        kuilayout_value_free(s->doc, &v);
        if (!shown) return;
    }
    const kuilayout_value * const key_attr = kuilayout_attr_of(s->doc, id, "key");
    const kuilayout_value * const each = kuilayout_attr_of(s->doc, id, "each");
    if (each == NULL)
    {
        kuilayout__buf key = { .doc = s->doc };
        if (key_attr != NULL) kuilayout__put(&key, "", 0), kuilayout__attr_text(s, key_attr, &key);
        kuilayout__build_element(s, id, root, key.s, key.s != NULL ? kui_hash(key.s) : 0u);
        kuilayout__free(s->doc, key.s);
        return;
    }
    kuilayout_value list;
    kuilayout__eval(s, each, &list);
    for (unsigned i = 0; list.kind == kuilayout_array && i < list.n; i++)
    {
        kuilayout__scope item = *s;
        item.item = &list.items[i];
        item.index = i;
        item.last = i + 1u == list.n;
        item.repeat = 1;
        // (keyed by an item's field when key names one; else by its index)
        kuilayout__buf key = { .doc = s->doc };
        if (key_attr != NULL && key_attr->kind == kuilayout_string && strcmp(key_attr->text, "index") != 0)
        {
            const kuilayout_value * const field = kuilayout__member(item.item, key_attr->text);
            if (field != NULL) kuilayout__put(&key, "", 0), kuilayout__put_text(&key, field);
        }
        kuilayout__build_element(&item, id, 0, key.s, key.s != NULL ? kui_hash(key.s) : (kvg_u64)i + 1u);
        kuilayout__free(s->doc, key.s);
    }
    kuilayout_value_free(s->doc, &list);
}

KUILAYOUT_EXPORT kuilayout_result kuilayout_build(kuilayout_doc * const doc, kui * const ui, const char * const component, const char * const key,
    const kuilayout_value * const props, const kuilayout_env * const env)
{
    static const kuilayout_env none = { 0 };
    const int at = kuilayout_find_component(doc, component);
    if (at < 0 || ui == NULL) return kuilayout_error;
    kuilayout__build_component(doc, doc->components[at], ui, key != NULL ? kui_hash(key) : 0u, props, env != NULL ? env : &none, NULL, 0);
    return kuilayout_ok;
}

#endif // KUILAYOUT_RUNTIME_IMPLEMENTED

/*
Zlib License

Copyright (c) 2026 Hollin Wilkins

This software is provided 'as-is', without any express or implied
warranty. In no event will the authors be held liable for any damages
arising from the use of this software.

Permission is granted to anyone to use this software for any purpose,
including commercial applications, and to alter it and redistribute it
freely, subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not
   claim that you wrote the original software. If you use this software
   in a product, an acknowledgment in the product documentation would be
   appreciated but is not required.
2. Altered source versions must be plainly marked as such, and must not be
   misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.
*/
