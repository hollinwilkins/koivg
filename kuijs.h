// Copyright (C) 2026 Hollin Wilkins
// SPDX-License-Identifier: Zlib

#ifndef KUIJS_H
#define KUIJS_H

/*

kuijs.h v0.1.0 - kui in JavaScript: JSX components, on QuickJS (quickjs-ng)
by Hollin Wilkins

SECURITY
    This library provides NO SECURITY GUARANTEES whatsoever. Scripts it runs
    can call any C function the app has (the ffi module).

WHAT DOES THIS LIBRARY DO?
    Runs a UI written as JSX components (React's shape: function components,
    hooks, props, keys, context) on kui.h, in quickjs-ng. .jsx files are
    turned into JS as they're loaded (a small JSX transform of its own; also
    kuijs_jsx, and tools/jsx2js for files), so a script can be changed and
    loaded again (kuijs_reload) while the app runs. Scripts call C through
    the ffi module (any C function by its signature: libffi, JS on the web,
    or typed adapters compiled in).

USING IT
    // app.jsx
    import { useState, mount } from "kui";
    function Counter({ start }) {
        const [n, setN] = useState(start);
        return (
            <box class="row">
                <text>Count: {n}</text>
                <button onClick={() => setN(n + 1)}>Add</button>
            </box>
        );
    }
    mount(<Counter start={1} />);

    // C
    kuijs * js;
    kuijs_init(&js, ui, NULL);
    kuijs_load(js, "app.jsx");
    each frame: kuijs_frame(js) (the build), then kui_update and kui_draw

THE MODULE "kui"
    h, Fragment: JSX's (the transform calls __jsx and __jsxFragment)
    mount(element): what renders each frame
    useState, useReducer, useRef, useMemo, useCallback, useEffect,
    createContext, useContext: React's
    useData(), useTime(), pressed("mod+z"): the host's data, kui's clock,
        a shortcut pressed in the last update
    keys(): the last update's keys pressed (and repeated), an input's too,
        as onKeyDown's events; modifiers(): those held now { shift, ctrl,
        alt, meta, mod (ctrl or meta) }
    renders(): this frame's components { rendered, kept }

KEPT COMPONENTS
    A component isn't run when its render can't have changed: its elements
    kept as kui has them (kui_component_keep). It's run when its props
    aren't as last frame's (compared by value: plain objects and arrays
    by their contents, JSX's among them; functions by their code and what
    they close over, so an inline handler over the same values is the
    same), when its state (or a component's inside it) was set, when a
    read in it gives what it didn't (a host's field, useData, useTime,
    bounds, animating, a ref's current, context from outside it, pressed
    ever), or when something happened in its elements in kui's last update
    (an event but a scroll, an edit). As React's, a render reads its
    inputs through these: one that reads what isn't tracked (a global it
    changes elsewhere) shows it at its next run. The layout editor's
    natives (edit..., preview...) are untracked: what calls them runs
    every frame. KUIJS_RENDER_ALL=1 runs every component every frame.
    bounds(el): an element's box { x, y, width, height } at the last update
    focus(el), blur(el), focused(el): the focus, as HTML's element.focus()
        and blur(): given to el (a ref's) at kui's next update, taken off it,
        whether it has it
    addRules(css), animating()
    useHost(name): the host's state bound as name (kuijs_bind): its fields
        as properties (the struct as the frame began), and set(changes),
        changes an object of fields or a function of what they are now
        (sets before it in the frame in), written at the frame's end.
        HostContext's Provider ({ name: "other" }) has what's inside it
        use another binding for name.

LAYOUT FILES
    A layout file (.kui.jsx, kuilayout.h's: the layout editor's) imported
    gives its components: import { Hud } from "./hud.kui.jsx". Each renders
    as any component, built by kuilayout.h's runtime: its props this one's,
    its hosts' fields read and set through useHost's bindings, its events
    to the on... handlers among its props (pick: onPick), its slots filled
    by its children with slot="name". A layout file's own imports are read
    beside it; all are watched (kuijs_file). Its errors are thrown where
    it's imported, with its file, line and column.

    Elements are kui's tags (box, text, button, scroll; any other a box) with
    key, class (or className: a string, an array, or { name: on }), style (a
    string, or an object: { marginTop: 4 } is "margin-top: 4px"), id,
    disabled, draggable, ref, autoFocus, and handlers: onClick ({ clicks }),
    onDrag ({ dx, dy }), onWheel ({ dx, dy }: the wheel over it, or over an
    element in it, in the host's units, up positive; it takes the wheel, its
    scrollers don't), onMouseDown, onMouseUp, onMouseEnter, onMouseLeave,
    onFocus, onBlur, onKeyDown ({ key, text, shift, ctrl, alt, meta, mod,
    typing }: a key pressed, or repeated, while the focus was in it or an
    element in it; key "up", "enter", "a", "1", "f5"...; typing: the focus
    in an input, which has its keys too). Handlers are called with what kui's
    last update had: onClick, onMouseDown, onMouseUp and onKeyDown after the
    frame renders, bubbling (the innermost element's first, then those it's
    in; e.stopPropagation() stops an event there, e.currentTarget its
    element); the rest as their element renders. A <text>, or a <button> of only text, holds its
    text; a <text> of elements too is rich text: its spans (<span>, <b>,
    <strong>, <i>, <em>, <u>, <s>; in each other too) and bare text, each
    in its own style. Other text is a text element of its own. <input> (one line of
    editable text; <textarea> paragraphs of it, wrapped): value (controlled: kept until the user edits it; their
    edit goes to onChange, and the value next given), or defaultValue,
    placeholder, onChange ({ value }), onSubmit ({ value }: Enter). <select>
    (a choice of its <option>s: their text, and value): value (controlled, as
    an input's: its option's), or defaultValue, onChange ({ value }).
    <sprite> (a sprite of a set kui has, @sprites's): set, name, or
    animation (playing, speed); <bar>: track and fill (sprite(set, name)),
    value (0 to 1).

THE MODULE "ffi" (after quickjs-ffi)
    new CFunction(name, nfixed, ret, ...args)     a C function: by a name
        kuijs_register gave, else the app's own symbols (dlsym); or
        new CFunction(handle, name, ...) from dlopen; or new
        CFunction(name) for one kuijs_register_typed gave. .invoke(...values)
    new CCallback(fn, nfixed, ret, ...args)       a JS function as a C one:
        .pointer, .free()
    dlopen(path, flags), dlsym(handle, name), dlclose(handle), dlerror()
    (not on the web)
    malloc(n), free(p), read(type, p), write(type, p, value),
    readString(p), newString(s) (malloc'd), sizeof(type)
    Types: void, bool, char, int8, uint8, int16, uint16, int32, uint32,
    int64, uint64, int, uint, long, ulong, size_t, float, double, pointer,
    string (char *: a JS string in, copied out), or C's names ("unsigned
    int", "const char *"). nfixed: the fixed arguments of a variadic
    function (all of them otherwise; the rest promoted, as C's). Pointers
    are numbers.

    Calls are made by a typed adapter of their signature if there's one
    (KUIJS_ADAPTER, KUIJS_CALLBACKS: compiled in, no libffi), else by
    libffi natively, or on the web (Emscripten) by JS: a C function called
    from its table, and CCallbacks added to it (link -sALLOW_TABLE_GROWTH).
    KUIJS_FFI_ADAPTERS_ONLY: typed adapters alone (WASI, or no libffi).

        KUIJS_ADAPTER(add_adapter, int, int, int);
        KUIJS_CALLBACKS(int_callbacks, int, int);
        kuijs_register_typed(js, "add", (void *)add, &add_adapter);
        kuijs_register_callbacks(js, &int_callbacks);
        // JS: new CFunction("add").invoke(1, 2); new CCallback(f, 1, "int", "int")

COMPILING & LINKING
    In one C file, after kui's (KUI_IMPLEMENTATION ...):
        #define KUIJS_IMPLEMENTATION
        #include "kuijs.h"
    Link quickjs-ng (dependencies/quickjs-ng: quickjs.c, dtoa.c, libregexp.c,
    libunicode.c) and libffi (-lffi; not on the web), or define
    KUIJS_FFI_ADAPTERS_ONLY or KUIJS_NO_FFI. KUIJS_JSX_ONLY:
    only the JSX transform (no QuickJS, no kui).
*/

#include <stddef.h>

#ifndef KUIJS_EXPORT
#   ifdef KUIJS_STATIC
#       define KUIJS_EXPORT static
#   else
#       ifdef __cplusplus
#           define KUIJS_EXPORT extern "C"
#       else
#           define KUIJS_EXPORT extern
#       endif
#   endif
#endif

typedef unsigned kuijs_result;
#define kuijs_ok 0u
#define kuijs_error 1u
#define kuijs_alloc 2u

// JSX to JS: source (len bytes) in, a malloc'd JS string out (NULL: an
// error, in error: "file:line:col: message", malloc'd). Lines are kept.
KUIJS_EXPORT char * kuijs_jsx(const char * source, size_t len, const char * file, char ** error);

/* ---- the syntax tree ---- */

// A .jsx file as a lossless tree: every node is a range of the source, its
// children ranges inside it in order. JSX is typed (elements, fragments,
// attributes, text, expressions); JavaScript is kept as its text (code
// nodes), the JSX inside it its children. The transform runs from it
// (kuijs_jsx parses, then kuijs_syntax_js).

#define KUIJS_NO_NODE 0xffffffffu

typedef enum kuijs_node_kind
{
    // JavaScript, as its text (node 0: the file)
    kuijs_node_code = 0,
    // <name ...>...</name> or <name .../>; a fragment: <>...</>
    kuijs_node_element = 1,
    kuijs_node_fragment = 2,
    // name, name="text", name={code} or name=<element/>
    kuijs_node_attribute = 3,
    // {...code}
    kuijs_node_spread = 4,
    // a child's text, as written (entities and all)
    kuijs_node_text = 5,
    // a child {code} (kuijs_node_empty: only comments, or nothing)
    kuijs_node_expression = 6,
} kuijs_node_kind;

typedef enum kuijs_node_flag
{
    kuijs_node_self_closing = 1u << 0,
    kuijs_node_empty = 1u << 1,
} kuijs_node_flag;

typedef struct kuijs_node
{
    unsigned kind;
    unsigned flags;
    // its bytes: [start, end)
    unsigned start;
    unsigned end;
    unsigned parent;
    unsigned first_child;
    unsigned last_child;
    unsigned next;
    // an element's tag or an attribute's name: [name_start, name_end)
    unsigned name_start;
    unsigned name_end;
    // an element's: just past its opening tag (its ">" or "/>"), and its
    // closing tag's "<" (end when self-closing)
    unsigned open_end;
    unsigned close_start;
    // an attribute's "=" and its value's first byte (name_end: no value);
    // its value is [value_start, end): "text", {code} (a code child) or an
    // element child
    unsigned eq;
    unsigned value_start;
} kuijs_node;

typedef struct kuijs_syntax
{
    // (borrowed: the source parsed)
    const char * source;
    size_t len;
    kuijs_node * nodes;
    unsigned n;
    unsigned cap;
} kuijs_syntax;

// source parsed into out (free it with kuijs_syntax_free, also after an
// error; error as kuijs_jsx's)
KUIJS_EXPORT kuijs_result kuijs_parse(const char * source, size_t len, const char * file, kuijs_syntax * out, char ** error);
KUIJS_EXPORT void kuijs_syntax_free(kuijs_syntax * tree);
// its JS (malloc'd): the transform
KUIJS_EXPORT char * kuijs_syntax_js(const kuijs_syntax * tree);

#ifndef KUIJS_JSX_ONLY

#include "kui.h"
#include "kuilayout.h"
#include "quickjs.h"
#include "koivg_js.h"

typedef struct kuijs kuijs;

typedef struct kuijs_options
{
    // the JS heap's limit in bytes (0: none)
    size_t memory_limit;
    // console.log's and errors' text (NULL: stdout and stderr)
    void (*print)(void * userdata, const char * text, int is_error);
    void * userdata;
    // files (scripts, layout files, their imports): one's bytes and their
    // length (NULL: none, then the disk's), freed with free_file (an
    // engine's assets; NULL: the disk's alone)
    void * (*read_file)(void * userdata, const char * path, size_t * len);
    void (*free_file)(void * userdata, void * bytes);
    // whether a file's a layout file whatever its name (an engine's
    // conversion: Unity's prefab as a layout, import from "./Hud.prefab");
    // NULL, or 0: by its name (.kui.jsx)
    int (*is_layout)(void * userdata, const char * path);
} kuijs_options;

KUIJS_EXPORT kuijs_result kuijs_init(kuijs ** js, kui * ui, const kuijs_options * options);
KUIJS_EXPORT void kuijs_deinit(kuijs * js);

// a script (.jsx or .js) run as a module, from a file (its imports from
// beside it), or from source (name: its file's, for errors and imports)
KUIJS_EXPORT kuijs_result kuijs_load(kuijs * js, const char * path);
KUIJS_EXPORT kuijs_result kuijs_load_source(kuijs * js, const char * name, const char * source);
// the script loaded again, in a new JS context (hooks' state starts again;
// kui's elements kept where they match)
KUIJS_EXPORT kuijs_result kuijs_reload(kuijs * js);
// the same with new source for it (its name kept: its imports still from
// beside it)
KUIJS_EXPORT kuijs_result kuijs_reload_source(kuijs * js, const char * source);

// a frame: the mounted element rendered into kui (kui_begin ... kui_end),
// effects and promises run; before kui_update
KUIJS_EXPORT kuijs_result kuijs_frame(kuijs * js);

// the files its script loaded, in the order they were (0: its own; its
// imports' after): a name, NULL past the last (a host watching them for
// changes)
KUIJS_EXPORT const char * kuijs_file(const kuijs * js, unsigned i);

// a C function or value the ffi module finds by name (before the app's
// symbols)
KUIJS_EXPORT kuijs_result kuijs_register(kuijs * js, const char * name, void * pointer);

// a signature's C call made with no libffi or JS (KUIJS_ADAPTER): fn called
// with args (each a pointer to its value), its result into ret
typedef struct kuijs_adapter
{
    // "double(int, const char *)": C's types (no typedefs) or the ffi module's
    const char * signature;
    void (*call)(void * fn, void * ret, void ** args);
} kuijs_adapter;

typedef void (*kuijs_fn)(void);

// C functions of a signature that call JS ones, for CCallback with no
// libffi or JS (KUIJS_CALLBACKS): n of them, each taken by one CCallback
typedef struct kuijs_callbacks
{
    const char * signature;
    int n;
    const kuijs_fn * functions;
    void ** slots;
} kuijs_callbacks;

// CFunctions of an adapter's signature call through it (before libffi, or
// JS on the web); a function registered with one needs no signature in JS
// (new CFunction(name))
KUIJS_EXPORT kuijs_result kuijs_register_adapter(kuijs * js, const kuijs_adapter * adapter);
KUIJS_EXPORT kuijs_result kuijs_register_typed(kuijs * js, const char * name, void * fn, const kuijs_adapter * adapter);
// CCallbacks of their signature take these first (static: they outlive js)
KUIJS_EXPORT kuijs_result kuijs_register_callbacks(kuijs * js, kuijs_callbacks * callbacks);
// (KUIJS_CALLBACKS's functions: the JS function in slot's call)
KUIJS_EXPORT void kuijs_callbacks_call(kuijs_callbacks * callbacks, int slot, void * ret, void ** args);

// KUIJS_ADAPTER(name, R, A...): a static kuijs_adapter name for R(A...),
// 1 to 8 arguments of C's types (typedef function pointers and arrays);
// KUIJS_ADAPTER_VOID(name, A...) for void R; ...0 for no arguments
#define KUIJS_ADAPTER(name, R, ...) \
    static void name##_call(void * fn, void * ret, void ** a) \
    { \
        *(R *)ret = ((R (*)(__VA_ARGS__))fn)(KUIJS__CAT(KUIJS__GET, KUIJS__NARGS(__VA_ARGS__))(__VA_ARGS__)); \
    } \
    static const kuijs_adapter name = { #R "(" #__VA_ARGS__ ")", name##_call }
#define KUIJS_ADAPTER_VOID(name, ...) \
    static void name##_call(void * fn, void * ret, void ** a) \
    { \
        (void)ret; \
        ((void (*)(__VA_ARGS__))fn)(KUIJS__CAT(KUIJS__GET, KUIJS__NARGS(__VA_ARGS__))(__VA_ARGS__)); \
    } \
    static const kuijs_adapter name = { "void(" #__VA_ARGS__ ")", name##_call }
#define KUIJS_ADAPTER0(name, R) \
    static void name##_call(void * fn, void * ret, void ** a) { (void)a; *(R *)ret = ((R (*)(void))fn)(); } \
    static const kuijs_adapter name = { #R "()", name##_call }
#define KUIJS_ADAPTER_VOID0(name) \
    static void name##_call(void * fn, void * ret, void ** a) { (void)ret, (void)a; ((void (*)(void))fn)(); } \
    static const kuijs_adapter name = { "void()", name##_call }

// KUIJS_CALLBACKS(name, R, A...): a static kuijs_callbacks name, of
// KUIJS_CALLBACKS_N functions R(A...); _VOID and 0 as KUIJS_ADAPTER's
#define KUIJS_CALLBACKS_N 8
#define KUIJS_CALLBACKS(name, R, ...) KUIJS__CALLBACKS(name, R, KUIJS__CB, R, __VA_ARGS__)
#define KUIJS_CALLBACKS_VOID(name, ...) KUIJS__CALLBACKS(name, void, KUIJS__CB_VOID, __VA_ARGS__)
#define KUIJS_CALLBACKS0(name, R) KUIJS__CALLBACKS(name, R, KUIJS__CB0, R)
#define KUIJS_CALLBACKS_VOID0(name) KUIJS__CALLBACKS(name, void, KUIJS__CB_VOID0, ~)

#define KUIJS__NARGS(...) KUIJS__NARGS_(__VA_ARGS__, 8, 7, 6, 5, 4, 3, 2, 1, 0)
#define KUIJS__NARGS_(_1, _2, _3, _4, _5, _6, _7, _8, n, ...) n
#define KUIJS__CAT(a, b) KUIJS__CAT_(a, b)
#define KUIJS__CAT_(a, b) a##b
#define KUIJS__GET1(A) *(A *)a[0]
#define KUIJS__GET2(A, B) KUIJS__GET1(A), *(B *)a[1]
#define KUIJS__GET3(A, B, C) KUIJS__GET2(A, B), *(C *)a[2]
#define KUIJS__GET4(A, B, C, D) KUIJS__GET3(A, B, C), *(D *)a[3]
#define KUIJS__GET5(A, B, C, D, E) KUIJS__GET4(A, B, C, D), *(E *)a[4]
#define KUIJS__GET6(A, B, C, D, E, F) KUIJS__GET5(A, B, C, D, E), *(F *)a[5]
#define KUIJS__GET7(A, B, C, D, E, F, G) KUIJS__GET6(A, B, C, D, E, F), *(G *)a[6]
#define KUIJS__GET8(A, B, C, D, E, F, G, H) KUIJS__GET7(A, B, C, D, E, F, G), *(H *)a[7]
#define KUIJS__PAR1(A) A a0
#define KUIJS__PAR2(A, B) KUIJS__PAR1(A), B a1
#define KUIJS__PAR3(A, B, C) KUIJS__PAR2(A, B), C a2
#define KUIJS__PAR4(A, B, C, D) KUIJS__PAR3(A, B, C), D a3
#define KUIJS__PAR5(A, B, C, D, E) KUIJS__PAR4(A, B, C, D), E a4
#define KUIJS__PAR6(A, B, C, D, E, F) KUIJS__PAR5(A, B, C, D, E), F a5
#define KUIJS__PAR7(A, B, C, D, E, F, G) KUIJS__PAR6(A, B, C, D, E, F), G a6
#define KUIJS__PAR8(A, B, C, D, E, F, G, H) KUIJS__PAR7(A, B, C, D, E, F, G), H a7
#define KUIJS__REF1(A) (void *)&a0
#define KUIJS__REF2(A, B) KUIJS__REF1(A), (void *)&a1
#define KUIJS__REF3(A, B, C) KUIJS__REF2(A, B), (void *)&a2
#define KUIJS__REF4(A, B, C, D) KUIJS__REF3(A, B, C), (void *)&a3
#define KUIJS__REF5(A, B, C, D, E) KUIJS__REF4(A, B, C, D), (void *)&a4
#define KUIJS__REF6(A, B, C, D, E, F) KUIJS__REF5(A, B, C, D, E), (void *)&a5
#define KUIJS__REF7(A, B, C, D, E, F, G) KUIJS__REF6(A, B, C, D, E, F), (void *)&a6
#define KUIJS__REF8(A, B, C, D, E, F, G, H) KUIJS__REF7(A, B, C, D, E, F, G), (void *)&a7
// a callback slot's function (returns: a word-wide buffer, read as R)
#define KUIJS__CB(name, k, R, ...) \
    static R name##_##k(KUIJS__CAT(KUIJS__PAR, KUIJS__NARGS(__VA_ARGS__))(__VA_ARGS__)) \
    { \
        void * a[] = { KUIJS__CAT(KUIJS__REF, KUIJS__NARGS(__VA_ARGS__))(__VA_ARGS__) }; \
        union { R r; long long w[2]; } out; \
        kuijs_callbacks_call(&name, k, &out, a); \
        return out.r; \
    }
#define KUIJS__CB_VOID(name, k, ...) \
    static void name##_##k(KUIJS__CAT(KUIJS__PAR, KUIJS__NARGS(__VA_ARGS__))(__VA_ARGS__)) \
    { \
        void * a[] = { KUIJS__CAT(KUIJS__REF, KUIJS__NARGS(__VA_ARGS__))(__VA_ARGS__) }; \
        long long out[2]; \
        kuijs_callbacks_call(&name, k, out, a); \
    }
#define KUIJS__CB0(name, k, R) \
    static R name##_##k(void) \
    { \
        union { R r; long long w[2]; } out; \
        kuijs_callbacks_call(&name, k, &out, NULL); \
        return out.r; \
    }
#define KUIJS__CB_VOID0(name, k, unused) \
    static void name##_##k(void) \
    { \
        long long out[2]; \
        kuijs_callbacks_call(&name, k, out, NULL); \
    }
#define KUIJS__CALLBACKS(name, R, CB, ...) \
    static kuijs_callbacks name; \
    CB(name, 0, __VA_ARGS__) CB(name, 1, __VA_ARGS__) CB(name, 2, __VA_ARGS__) CB(name, 3, __VA_ARGS__) \
    CB(name, 4, __VA_ARGS__) CB(name, 5, __VA_ARGS__) CB(name, 6, __VA_ARGS__) CB(name, 7, __VA_ARGS__) \
    static const kuijs_fn name##_functions[KUIJS_CALLBACKS_N] = { \
        (kuijs_fn)name##_0, (kuijs_fn)name##_1, (kuijs_fn)name##_2, (kuijs_fn)name##_3, \
        (kuijs_fn)name##_4, (kuijs_fn)name##_5, (kuijs_fn)name##_6, (kuijs_fn)name##_7 }; \
    static void * name##_slots[KUIJS_CALLBACKS_N]; \
    static kuijs_callbacks name = { KUIJS__CB_SIG(CB, R, __VA_ARGS__), KUIJS_CALLBACKS_N, name##_functions, name##_slots }
// (its signature: R's, then the arguments after it, as written)
#define KUIJS__CB_SIG(CB, R, ...) KUIJS__CAT(KUIJS__SIG_, CB)(R, __VA_ARGS__)
#define KUIJS__SIG_KUIJS__CB(R, R2, ...) #R "(" #__VA_ARGS__ ")"
#define KUIJS__SIG_KUIJS__CB_VOID(R, ...) "void(" #__VA_ARGS__ ")"
#define KUIJS__SIG_KUIJS__CB0(R, R2) #R "()"
#define KUIJS__SIG_KUIJS__CB_VOID0(R, unused) "void()"

// The host's state: a C struct of the app's, bound by name, that
// components read with useHost(name) (each field a property) and change
// with its set({ field: value }) or set((now) => ({ ... })). Reads are the
// struct as kuijs_frame found it; sets wait till the frame's end (after its
// render, effects and promises), then are written into it. So: the host
// writes it before kuijs_frame, and reads it (and kuijs_changed) after.
typedef unsigned kuijs_type;
#define KUIJS_BOOL 0u
// integers (1, 2, 4 or 8 bytes): signed, unsigned
#define KUIJS_INT 1u
#define KUIJS_UINT 2u
// float or double
#define KUIJS_FLOAT 3u
// a char array: UTF-8, NUL-terminated (a longer string cut to fit)
#define KUIJS_STRING 4u

typedef struct kuijs_field
{
    const char * name;
    kuijs_type type;
    size_t offset, size;
} kuijs_field;

// a field of struct T: its member, as JS's property of the same name
#define KUIJS_FIELD(T, member, type) { #member, (type), offsetof(T, member), sizeof(((T *)0)->member) }

// state (its fields: at most 64; their names kept, not copied) as name;
// bound again: the new one (kept across kuijs_reload)
KUIJS_EXPORT kuijs_result kuijs_bind(kuijs * js, const char * name, void * state, const kuijs_field * fields, size_t fields_n);
// whether the last kuijs_frame changed name's field (NULL: any of them)
KUIJS_EXPORT int kuijs_changed(const kuijs * js, const char * name, const char * field);

// data for the app (JSON's text, len bytes): its useData()'s, parsed (kept
// across kuijs_reload; NULL: none). A JSON error: kuijs_error (the data as
// it was), its text kuijs_last_error's.
KUIJS_EXPORT kuijs_result kuijs_set_data(kuijs * js, const char * json, size_t len);

// A host of JSON (an engine's object, its fields by the engine's own rules:
// Unity's JsonUtility, say): useHost(name) reads its value's fields, and its
// set changes them at the frame's end, as a bound host's. The program
// pushes it whole when it changes (kept across kuijs_reload).
// kuijs_host_merge: fields (a JSON object's) over its value (sets the
// program hasn't taken in yet, over a value pushed before it had).
KUIJS_EXPORT kuijs_result kuijs_host_json(kuijs * js, const char * name, const char * json, size_t len);
KUIJS_EXPORT kuijs_result kuijs_host_merge(kuijs * js, const char * name, const char * json, size_t len);
// what frames set of a JSON host's fields since it was last asked: a JSON
// object of them (malloc's: free it), NULL none
KUIJS_EXPORT char * kuijs_host_sets(kuijs * js, const char * name);
// the events the app emitted (emit(name, ...args), "kui"'s) since it was
// last asked: JSON, [[name, [args...]], ...] (malloc's), NULL none
KUIJS_EXPORT char * kuijs_take_events(kuijs * js);

// an app by its name (a runner's argument, as kuiapp's: chart, chart.jsx or chart.json):
// *app name, or name.jsx when name's neither a .jsx nor a file (name.json:
// its data, too); *data, unless given (not NULL), its name's .json beside
// it when there's one. What's made goes in app_buf and data_buf (cap bytes
// each); names too long are left as given.
KUIJS_EXPORT void kuijs_find_app(const char * name, const char ** app, const char ** data, char * app_buf, char * data_buf, size_t cap);

// the last error's text (a script's exception with its stack)
KUIJS_EXPORT const char * kuijs_last_error(const kuijs * js);
// its JS context (more modules of the app's own)
KUIJS_EXPORT JSContext * kuijs_context(kuijs * js);

#endif // KUIJS_JSX_ONLY
#endif // KUIJS_H

#ifdef KUIJS_IMPLEMENTATION
#ifndef KUIJS_IMPLEMENTED
#define KUIJS_IMPLEMENTED

// (layout files' (.kui.jsx): kuilayout.h's, here unless the app has it)
#if !defined(KUIJS_JSX_ONLY) && !defined(KUIJS_NO_KUILAYOUT_IMPLEMENTATION)
#   define KUILAYOUT_IMPLEMENTATION
#   include "kuilayout.h"
#endif

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- the JSX transform ---- */

typedef struct kuijs__jsx
{
    const char * src;
    const char * file;
    char * out;
    size_t n, cap;
    // newlines skipped in JSX: put out at the next place one can go
    int newlines;
    char * error;
    // (the tree parsed into, or emitted from)
    kuijs_syntax * tree;
} kuijs__jsx;

static void kuijs__put(kuijs__jsx * const x, const char * const s, const size_t n)
{
    if (x->n + n + 1 > x->cap)
    {
        size_t cap = x->cap > 0 ? x->cap : 1024;
        while (x->n + n + 1 > cap) cap *= 2;
        char * const grown = (char *)realloc(x->out, cap);
        if (grown == NULL) abort();
        x->out = grown;
        x->cap = cap;
    }
    memcpy(x->out + x->n, s, n);
    x->n += n;
    x->out[x->n] = '\0';
}

static void kuijs__puts(kuijs__jsx * const x, const char * const s) { kuijs__put(x, s, strlen(s)); }

static void kuijs__flush_newlines(kuijs__jsx * const x)
{
    for (; x->newlines > 0; x->newlines--) kuijs__put(x, "\n", 1);
}

static const char * kuijs__fail(kuijs__jsx * const x, const char * const at, const char * const message)
{
    if (x->error != NULL) return NULL;
    int line = 1, col = 1;
    for (const char * p = x->src; p < at && *p != '\0'; p++)
    {
        if (*p == '\n') line++, col = 1;
        else col++;
    }
    const size_t n = strlen(x->file) + strlen(message) + 32;
    x->error = (char *)malloc(n);
    if (x->error != NULL) snprintf(x->error, n, "%s:%d:%d: %s", x->file, line, col, message);
    return NULL;
}

static int kuijs__ident_start(const char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '$' || (unsigned char)c >= 0x80; }
static int kuijs__ident(const char c) { return kuijs__ident_start(c) || (c >= '0' && c <= '9'); }
static int kuijs__space(const char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }

// a string's text as a JS string literal ("..."), JSX's entities decoded
static void kuijs__literal(kuijs__jsx * const x, const char * s, const size_t n, const int entities)
{
    kuijs__put(x, "\"", 1);
    const char * const end = s + n;
    while (s < end)
    {
        const char c = *s;
        if (entities && c == '&')
        {
            static const struct { const char * name; const char * text; } named[] = {
                { "amp;", "&" }, { "lt;", "<" }, { "gt;", ">" }, { "quot;", "\\\"" }, { "apos;", "'" }, { "nbsp;", "\xc2\xa0" },
                { "lbrace;", "{" }, { "rbrace;", "}" },
            };
            int done = 0;
            for (size_t i = 0; i < sizeof(named) / sizeof(named[0]) && !done; i++)
            {
                const size_t k = strlen(named[i].name);
                if ((size_t)(end - s) > k && strncmp(s + 1, named[i].name, k) == 0)
                {
                    kuijs__puts(x, named[i].text);
                    s += 1 + k;
                    done = 1;
                }
            }
            if (!done && s + 2 < end && s[1] == '#')
            {
                // &#NN; and &#xHH;: as \u{...}
                const char * q = s + 2;
                const int hex = *q == 'x' || *q == 'X';
                if (hex) q++;
                unsigned long code = strtoul(q, (char **)&q, hex ? 16 : 10);
                if (q < end && *q == ';')
                {
                    char u[24];
                    snprintf(u, sizeof(u), "\\u{%lx}", code);
                    kuijs__puts(x, u);
                    s = q + 1;
                    done = 1;
                }
            }
            if (done) continue;
        }
        if (c == '"' || c == '\\') kuijs__put(x, "\\", 1);
        if (c == '\n') kuijs__puts(x, "\\n");
        else if (c == '\r') { }
        else if (c == '\t') kuijs__puts(x, "\\t");
        else kuijs__put(x, &c, 1);
        s++;
    }
    kuijs__put(x, "\"", 1);
}

// JSX text: its lines trimmed, lines of only space dropped, the rest
// joined with a space (React's); 1 if there was any
static int kuijs__text(kuijs__jsx * const x, const char * const s, const char * const e, const int first_arg)
{
    char * text = NULL;
    size_t n = 0, cap = 0;
    const char * line = s;
    int any = 0;
    // (newlines before its first words go before it, the rest after)
    int before = 0, after = 0;
    while (line <= e)
    {
        const char * le = line;
        while (le < e && *le != '\n') le++;
        const char * a = line, * z = le;
        if (line != s) while (a < z && kuijs__space(*a)) a++;
        if (le != e) while (z > a && kuijs__space(z[-1])) z--;
        if (z > a)
        {
            const size_t add = (size_t)(z - a) + 1;
            if (n + add + 1 > cap)
            {
                cap = (n + add + 1) * 2;
                char * const grown = (char *)realloc(text, cap);
                if (grown == NULL) abort();
                text = grown;
            }
            if (any) text[n++] = ' ';
            memcpy(text + n, a, (size_t)(z - a));
            n += (size_t)(z - a);
            any = 1;
            before += after;
            after = 0;
        }
        if (le < e)
        {
            if (any) after++;
            else before++;
        }
        line = le + 1;
    }
    if (any)
    {
        if (!first_arg) kuijs__puts(x, ", ");
        x->newlines += before;
        kuijs__flush_newlines(x);
        kuijs__literal(x, text, n, 1);
        x->newlines += after;
    }
    else x->newlines += before + after;
    free(text);
    return any;
}

/* ---- the syntax tree: parsing ---- */

static unsigned kuijs__node_add(kuijs__jsx * const x, const unsigned kind, const char * const start, const unsigned parent)
{
    kuijs_syntax * const t = x->tree;
    if (t->n == t->cap)
    {
        const unsigned cap = t->cap > 0 ? t->cap * 2u : 64u;
        kuijs_node * const grown = (kuijs_node *)realloc(t->nodes, cap * sizeof(kuijs_node));
        if (grown == NULL) abort();
        t->nodes = grown;
        t->cap = cap;
    }
    const unsigned i = t->n++;
    const unsigned at = (unsigned)(start - x->src);
    t->nodes[i] = (kuijs_node){ kind, 0, at, at, parent, KUIJS_NO_NODE, KUIJS_NO_NODE, KUIJS_NO_NODE, at, at, at, at, at, at };
    if (parent != KUIJS_NO_NODE)
    {
        kuijs_node * const p = &t->nodes[parent];
        if (p->last_child == KUIJS_NO_NODE) p->first_child = i;
        else t->nodes[p->last_child].next = i;
        p->last_child = i;
    }
    return i;
}

static unsigned kuijs__at(const kuijs__jsx * const x, const char * const p) { return (unsigned)(p - x->src); }

static const char * kuijs__space_past(const char * p, const char * const end)
{
    while (p < end && kuijs__space(*p)) p++;
    return p;
}

static const char * kuijs__parse_js(kuijs__jsx * x, const char * p, const char * end, char closer, unsigned code);

// an element (or fragment) at '<', a child of parent
static const char * kuijs__parse_element(kuijs__jsx * const x, const char * p, const char * const end, const unsigned parent)
{
    const char * const start = p;
    const unsigned node = kuijs__node_add(x, kuijs_node_element, start, parent);
    p = kuijs__space_past(p + 1, end);
    const char * const name = p;
    while (p < end && (kuijs__ident(*p) || *p == '.' || *p == ':' || *p == '-')) p++;
    const size_t name_n = (size_t)(p - name);
#define KUIJS__N (x->tree->nodes[node])
    KUIJS__N.name_start = kuijs__at(x, name);
    KUIJS__N.name_end = kuijs__at(x, p);
    if (name_n == 0) KUIJS__N.kind = kuijs_node_fragment;

    for (;;)
    {
        p = kuijs__space_past(p, end);
        if (p >= end) return kuijs__fail(x, start, "unclosed element");
        if (*p == '>' || (*p == '/' && p + 1 < end && p[1] == '>')) break;
        if (*p == '{')
        {
            const unsigned spread = kuijs__node_add(x, kuijs_node_spread, p, node);
            p = kuijs__space_past(p + 1, end);
            if (end - p < 3 || strncmp(p, "...", 3) != 0) return kuijs__fail(x, p, "expected {...spread}");
            const unsigned code = kuijs__node_add(x, kuijs_node_code, p + 3, spread);
            p = kuijs__parse_js(x, p + 3, end, '}', code);
            if (p == NULL) return NULL;
            x->tree->nodes[code].end = kuijs__at(x, p);
            p++;
            x->tree->nodes[spread].end = kuijs__at(x, p);
            continue;
        }
        const char * const an = p;
        while (p < end && (kuijs__ident(*p) || *p == '-' || *p == ':')) p++;
        if (p == an) return kuijs__fail(x, p, "expected an attribute");
        const unsigned attr = kuijs__node_add(x, kuijs_node_attribute, an, node);
#define KUIJS__A (x->tree->nodes[attr])
        KUIJS__A.name_start = kuijs__at(x, an);
        KUIJS__A.name_end = KUIJS__A.eq = KUIJS__A.value_start = KUIJS__A.end = kuijs__at(x, p);
        const char * q = kuijs__space_past(p, end);
        if (q < end && *q == '=')
        {
            KUIJS__A.eq = kuijs__at(x, q);
            q = kuijs__space_past(q + 1, end);
            KUIJS__A.value_start = kuijs__at(x, q);
            if (q < end && (*q == '"' || *q == '\''))
            {
                const char c = *q;
                const char * const v = ++q;
                while (q < end && *q != c) q++;
                if (q >= end) return kuijs__fail(x, v, "unterminated attribute");
                q++;
            }
            else if (q < end && *q == '{')
            {
                const unsigned code = kuijs__node_add(x, kuijs_node_code, q + 1, attr);
                q = kuijs__parse_js(x, q + 1, end, '}', code);
                if (q == NULL) return NULL;
                x->tree->nodes[code].end = kuijs__at(x, q);
                q++;
            }
            else if (q < end && *q == '<')
            {
                q = kuijs__parse_element(x, q, end, attr);
                if (q == NULL) return NULL;
            }
            else return kuijs__fail(x, q, "expected an attribute's value");
            KUIJS__A.end = kuijs__at(x, q);
            p = q;
        }
#undef KUIJS__A
    }
    if (*p == '/')
    {
        KUIJS__N.flags |= kuijs_node_self_closing;
        KUIJS__N.open_end = KUIJS__N.close_start = KUIJS__N.end = kuijs__at(x, p + 2);
        return p + 2;
    }
    p++;
    KUIJS__N.open_end = kuijs__at(x, p);

    for (;;)
    {
        const char * t = p;
        while (t < end && *t != '<' && *t != '{') t++;
        if (t >= end) return kuijs__fail(x, start, "unclosed element");
        if (t > p)
        {
            const unsigned text = kuijs__node_add(x, kuijs_node_text, p, node);
            x->tree->nodes[text].end = kuijs__at(x, t);
        }
        p = t;
        if (*p == '{')
        {
            const unsigned expr = kuijs__node_add(x, kuijs_node_expression, p, node);
            const unsigned code = kuijs__node_add(x, kuijs_node_code, p + 1, expr);
            // (only comments, or nothing?)
            const char * q = p + 1;
            for (;;)
            {
                q = kuijs__space_past(q, end);
                if (q + 1 < end && q[0] == '/' && q[1] == '*')
                {
                    const char * const c = strstr(q + 2, "*/");
                    if (c == NULL || c >= end) return kuijs__fail(x, q, "unclosed comment");
                    q = c + 2;
                    continue;
                }
                break;
            }
            if (q < end && *q == '}') x->tree->nodes[expr].flags |= kuijs_node_empty;
            else
            {
                q = kuijs__parse_js(x, p + 1, end, '}', code);
                if (q == NULL) return NULL;
            }
            x->tree->nodes[code].end = kuijs__at(x, q);
            p = q + 1;
            x->tree->nodes[expr].end = kuijs__at(x, p);
            continue;
        }
        if (p + 1 < end && p[1] == '/')
        {
            const char * q = kuijs__space_past(p + 2, end);
            const char * const cn = q;
            while (q < end && (kuijs__ident(*q) || *q == '.' || *q == ':' || *q == '-')) q++;
            if ((size_t)(q - cn) != name_n || strncmp(cn, name, name_n) != 0) return kuijs__fail(x, p, "mismatched closing tag");
            q = kuijs__space_past(q, end);
            if (q >= end || *q != '>') return kuijs__fail(x, q, "expected '>'");
            KUIJS__N.close_start = kuijs__at(x, p);
            KUIJS__N.end = kuijs__at(x, q + 1);
            return q + 1;
        }
        p = kuijs__parse_element(x, p, end, node);
        if (p == NULL) return NULL;
    }
#undef KUIJS__N
}

static int kuijs__word(const char * const s, const size_t n, const char * const w) { return strlen(w) == n && strncmp(s, w, n) == 0; }

// JS scanned to closer at depth 0 (or end), the JSX in it made code's
// children: where it stopped (at closer)
static const char * kuijs__parse_js(kuijs__jsx * const x, const char * p, const char * const end, const char closer, const unsigned code)
{
    // whether an expression can start here (so '<' is JSX, '/' a regex)
    int expr = 1;
    int depth = 0;
    while (p < end)
    {
        const char c = *p;
        if (kuijs__space(c))
        {
            p++;
            continue;
        }
        if (c == '/' && p + 1 < end && p[1] == '/')
        {
            while (p < end && *p != '\n') p++;
            continue;
        }
        if (c == '/' && p + 1 < end && p[1] == '*')
        {
            const char * const q = strstr(p + 2, "*/");
            if (q == NULL || q + 2 > end) return kuijs__fail(x, p, "unclosed comment");
            p = q + 2;
            continue;
        }
        if (c == '"' || c == '\'')
        {
            const char * q = p + 1;
            while (q < end && *q != c)
            {
                if (*q == '\\') q++;
                if (*q == '\n') return kuijs__fail(x, p, "unterminated string");
                q++;
            }
            if (q >= end) return kuijs__fail(x, p, "unterminated string");
            p = q + 1;
            expr = 0;
            continue;
        }
        if (c == '`')
        {
            // a template: its ${ } JS, perhaps with JSX
            p++;
            while (p < end && *p != '`')
            {
                if (*p == '\\' && p + 1 < end)
                {
                    p += 2;
                    continue;
                }
                if (*p == '$' && p + 1 < end && p[1] == '{')
                {
                    p = kuijs__parse_js(x, p + 2, end, '}', code);
                    if (p == NULL) return NULL;
                    p++;
                    continue;
                }
                p++;
            }
            if (p >= end) return kuijs__fail(x, p, "unterminated template");
            p++;
            expr = 0;
            continue;
        }
        if (kuijs__ident_start(c))
        {
            const char * q = p;
            while (q < end && kuijs__ident(*q)) q++;
            const size_t n = (size_t)(q - p);
            static const char * const keywords[] = { "return", "typeof", "case", "do", "else", "in", "of", "instanceof", "new", "delete", "void",
                "throw", "yield", "await", "default", "extends" };
            expr = 0;
            for (size_t i = 0; i < sizeof(keywords) / sizeof(keywords[0]); i++) if (kuijs__word(p, n, keywords[i])) expr = 1;
            p = q;
            continue;
        }
        if (c >= '0' && c <= '9')
        {
            while (p < end && (kuijs__ident(*p) || *p == '.')) p++;
            expr = 0;
            continue;
        }
        if (c == '<' && expr && p + 1 < end && (kuijs__ident_start(p[1]) || p[1] == '>'))
        {
            p = kuijs__parse_element(x, p, end, code);
            if (p == NULL) return NULL;
            expr = 0;
            continue;
        }
        if (c == '/' && expr)
        {
            // a regex: to its '/' (not in [...]), then its flags
            const char * q = p + 1;
            int klass = 0;
            while (q < end && (*q != '/' || klass))
            {
                if (*q == '\\') q++;
                else if (*q == '[') klass = 1;
                else if (*q == ']') klass = 0;
                else if (*q == '\n') return kuijs__fail(x, p, "unterminated regex");
                q++;
            }
            if (q >= end) return kuijs__fail(x, p, "unterminated regex");
            q++;
            while (q < end && kuijs__ident(*q)) q++;
            p = q;
            expr = 0;
            continue;
        }
        if (c == closer && depth == 0) return p;
        if (c == '(' || c == '[' || c == '{') depth++;
        if (c == ')' || c == ']' || c == '}')
        {
            if (depth == 0) return kuijs__fail(x, p, "unbalanced brackets");
            depth--;
        }
        expr = !(c == ')' || c == ']' || c == '}');
        p++;
    }
    if (closer != '\0') return kuijs__fail(x, p, "unclosed expression");
    return p;
}

KUIJS_EXPORT kuijs_result kuijs_parse(const char * const source, const size_t len, const char * const file, kuijs_syntax * const out, char ** const error)
{
    if (error != NULL) *error = NULL;
    *out = (kuijs_syntax){ source, len, NULL, 0, 0 };
    kuijs__jsx x = { source, file != NULL ? file : "<source>", NULL, 0, 0, 0, NULL, out };
    const unsigned root = kuijs__node_add(&x, kuijs_node_code, source, KUIJS_NO_NODE);
    out->nodes[root].end = (unsigned)len;
    const char * const end = kuijs__parse_js(&x, source, source + len, '\0', root);
    if (end == NULL || x.error != NULL)
    {
        if (error != NULL) *error = x.error;
        else free(x.error);
        return kuijs_error;
    }
    return kuijs_ok;
}

KUIJS_EXPORT void kuijs_syntax_free(kuijs_syntax * const tree)
{
    free(tree->nodes);
    tree->nodes = NULL;
    tree->n = tree->cap = 0;
}

/* ---- the syntax tree: the transform and printing ---- */

static void kuijs__newlines_in(kuijs__jsx * const x, unsigned from, const unsigned to)
{
    for (; from < to; from++) if (x->src[from] == '\n') x->newlines++;
}

static void kuijs__emit(kuijs__jsx * x, unsigned node);

// code: its text, its JSX turned to calls
static void kuijs__emit_code(kuijs__jsx * const x, const unsigned node)
{
    const kuijs_node * const nodes = x->tree->nodes;
    unsigned at = nodes[node].start;
    for (unsigned c = nodes[node].first_child; c != KUIJS_NO_NODE; c = nodes[c].next)
    {
        kuijs__put(x, x->src + at, nodes[c].start - at);
        kuijs__emit(x, c);
        at = nodes[c].end;
    }
    kuijs__put(x, x->src + at, nodes[node].end - at);
}

// an element: __jsx(type, props, ...children), newlines skipped in its tags
// put out at the next place one can go (as lines are kept)
static void kuijs__emit(kuijs__jsx * const x, const unsigned node)
{
    const kuijs_node * const nodes = x->tree->nodes;
    const kuijs_node * const n = &nodes[node];
    const char * const src = x->src;
    kuijs__newlines_in(x, n->start + 1u, n->name_start);
    const char * const name = src + n->name_start;
    const size_t name_n = n->name_end - n->name_start;
    kuijs__puts(x, "__jsx(");
    if (name_n == 0) kuijs__puts(x, "__jsxFragment");
    else if ((name[0] >= 'a' && name[0] <= 'z') && memchr(name, '.', name_n) == NULL) kuijs__literal(x, name, name_n, 0);
    else kuijs__put(x, name, name_n);

    int props = 0;
    unsigned at = n->name_end;
    unsigned c = n->first_child;
    for (; c != KUIJS_NO_NODE && (nodes[c].kind == kuijs_node_attribute || nodes[c].kind == kuijs_node_spread); c = nodes[c].next)
    {
        const kuijs_node * const a = &nodes[c];
        kuijs__newlines_in(x, at, a->start);
        kuijs__puts(x, props == 0 ? ", {" : ", ");
        kuijs__flush_newlines(x);
        props++;
        at = a->end;
        if (a->kind == kuijs_node_spread)
        {
            kuijs__newlines_in(x, a->start + 1u, nodes[a->first_child].start - 3u);
            kuijs__puts(x, "...(");
            kuijs__emit_code(x, a->first_child);
            kuijs__puts(x, ")");
            continue;
        }
        kuijs__literal(x, src + a->name_start, a->name_end - a->name_start, 0);
        kuijs__puts(x, ": ");
        if (a->value_start == a->name_end)
        {
            kuijs__puts(x, "true");
            continue;
        }
        kuijs__newlines_in(x, a->name_end, a->value_start);
        const char v = src[a->value_start];
        if (v == '"' || v == '\'') kuijs__literal(x, src + a->value_start + 1, a->end - a->value_start - 2u, 1);
        else if (v == '{')
        {
            kuijs__puts(x, "(");
            kuijs__emit_code(x, a->first_child);
            kuijs__puts(x, ")");
        }
        else kuijs__emit(x, a->first_child);
    }
    const int self_closing = (n->flags & kuijs_node_self_closing) != 0;
    kuijs__newlines_in(x, at, n->open_end - (self_closing ? 2u : 1u));
    if (props > 0) kuijs__puts(x, "}");
    else kuijs__puts(x, ", null");
    if (self_closing)
    {
        kuijs__puts(x, ")");
        kuijs__flush_newlines(x);
        return;
    }
    for (; c != KUIJS_NO_NODE; c = nodes[c].next)
    {
        const kuijs_node * const k = &nodes[c];
        if (k->kind == kuijs_node_text) kuijs__text(x, src + k->start, src + k->end, 0);
        else if (k->kind == kuijs_node_expression)
        {
            if (k->flags & kuijs_node_empty) kuijs__newlines_in(x, k->start, k->end);
            else
            {
                kuijs__puts(x, ", ");
                kuijs__flush_newlines(x);
                kuijs__emit_code(x, k->first_child);
            }
        }
        else
        {
            kuijs__puts(x, ", ");
            kuijs__flush_newlines(x);
            kuijs__emit(x, c);
        }
    }
    kuijs__newlines_in(x, n->close_start, n->end);
    kuijs__puts(x, ")");
    kuijs__flush_newlines(x);
}

KUIJS_EXPORT char * kuijs_syntax_js(const kuijs_syntax * const tree)
{
    kuijs__jsx x = { tree->source, "<source>", NULL, 0, 0, 0, NULL, (kuijs_syntax *)tree };
    kuijs__put(&x, "", 0);
    kuijs__emit_code(&x, 0);
    return x.out;
}

KUIJS_EXPORT char * kuijs_jsx(const char * const source, const size_t len, const char * const file, char ** const error)
{
    kuijs_syntax tree;
    char * out = NULL;
    if (kuijs_parse(source, len, file, &tree, error) == kuijs_ok) out = kuijs_syntax_js(&tree);
    kuijs_syntax_free(&tree);
    return out;
}

#ifndef KUIJS_JSX_ONLY

// (koivg's JS module: koivg_js.h's, here unless it's elsewhere)
#ifndef KOIVG_JS_IMPLEMENTED
#   define KOIVG_JS_IMPLEMENTATION
#   include "koivg_js.h"
#endif

// the ffi module's calls: typed adapters, then libffi (natively) or JS (on
// the web); KUIJS_FFI_ADAPTERS_ONLY: typed adapters alone
#ifndef KUIJS_NO_FFI
#   if defined(KUIJS_FFI_ADAPTERS_ONLY)
#   elif defined(__EMSCRIPTEN__)
#       define KUIJS__FFI_WASM 1
#   else
#       define KUIJS__FFI_LIBFFI 1
#   endif
#endif
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
#   define KUIJS__DL 1
#   include <dlfcn.h>
#endif
#ifdef KUIJS__FFI_LIBFFI
#   ifdef __APPLE__
#       include <ffi/ffi.h>
#   else
#       include <ffi.h>
#   endif
#endif
#ifdef __EMSCRIPTEN__
#   include <emscripten.h>
#   include <emscripten/stack.h>
#endif

// the runtime's JS: the module "kui" (tools/kuijs/runtime.js)
// ---- runtime.js (made by tools/kuijs/embed.py: edit runtime.js) ----
static const char kuijs__runtime_js[] =
    "// kuijs's runtime: React's shape on kui's immediate API. Embedded in\n"
    "// kuijs.h (tools/kuijs/embed.py) as the module \"kui\"; \"kui:native\" is C's.\n"
    "//\n"
    "// Each frame the mounted element renders again, top to bottom, into kui:\n"
    "// elements (kui's tags) are made or matched by kui (by place among their\n"
    "// siblings, or key), components run with their hooks, and handlers see\n"
    "// what kui's last update had (a click, a drag) as they render. A component\n"
    "// whose render can't have changed isn't run: its elements kept as kui has\n"
    "// them (kui_component_keep). That's one whose props are as last frame's\n"
    "// (compared by value: objects and arrays by their contents, functions by\n"
    "// their code and what they close over), whose state (and its components'\n"
    "// inside it) wasn't set, whose reads (hosts' fields, data, time, keys,\n"
    "// bounds, context) give what they gave, and in whose elements nothing\n"
    "// happened in kui's last update.\n"
    "import * as N from \"kui:native\";\n"
    "import * as koivg from \"koivg\";\n"
    "\n"
    "export const Fragment = Symbol(\"kui.Fragment\");\n"
    "\n"
    "export function h(type, props, ...children) {\n"
    "  return { type, props: props === null || props === undefined ? {} : props, children };\n"
    "}\n"
    "\n"
    "// (the JSX transform's names for them)\n"
    "globalThis.__jsx = h;\n"
    "globalThis.__jsxFragment = Fragment;\n"
    "\n"
    "/* ---- hooks ---- */\n"
    "\n"
    "// instances by kui's id for them: { hooks, type, props (its last render's\n"
    "// or keep's), parent (its component's id; 0 none), stale (its state, or a\n"
    "// component's inside it, set since it rendered), rec (its last render's\n"
    "// record) }; those rendered (or kept) this frame\n"
    "const instances = new Map();\n"
    "let seen = new Set();\n"
    "let current = null;\n"
    "// the component whose output's rendering (its children's parent: a state\n"
    "// set in one renders it again, and the components it's in)\n"
    "let owner = 0;\n"
    "let effects = [];\n"
    "const contexts = new Map();\n"
    "\n"
    "// A render's record, for a frame that keeps it: its components' records\n"
    "// (kids), painters ([el, entry, ...]), reads ([read, value, ...]: read\n"
    "// again to compare), context reads ([context, index in its providers,\n"
    "// value, ...]), the context providers' depths as it began (base), and\n"
    "// whether it called what isn't tracked (the layout editor's natives:\n"
    "// rendered every frame)\n"
    "let rec = null;\n"
    "function record() {\n"
    "  return { kids: [], paints: [], reads: [], contexts: [], base: null, untracked: false };\n"
    "}\n"
    "\n"
    "// a value read for what renders (a host's field, the data, the time): its\n"
    "// record's, to read again\n"
    "function track(read) {\n"
    "  const v = read();\n"
    "  if (rec !== null) rec.reads.push(read, v);\n"
    "  return v;\n"
    "}\n"
    "\n"
    "// an event's count read (0: none): any but none as if changed, the same\n"
    "// count twice not the same event\n"
    "function trackEvent(read) {\n"
    "  const v = read();\n"
    "  if (rec !== null) rec.reads.push(() => (read() === 0 ? 0 : Symbol()), v === 0 ? 0 : Symbol());\n"
    "  return v;\n"
    "}\n"
    "\n"
    "// (its state set: it and the components it's in render again)\n"
    "function stale(id) {\n"
    "  for (let i = instances.get(id); i !== undefined && !i.stale; i = instances.get(i.parent)) i.stale = true;\n"
    "}\n"
    "\n"
    "// this frame's components: rendered, kept\n"
    "let rendered = 0, keptN = 0;\n"
    "// (KUIJS_RENDER_ALL: none kept)\n"
    "const keeping = N.keeping();\n"
    "\n"
    "function slot() {\n"
    "  if (current === null) throw new Error(\"hooks are called in a component, as it renders\");\n"
    "  const hooks = current.hooks;\n"
    "  const i = current.index++;\n"
    "  if (i >= hooks.length) hooks.push({ owner: current.id });\n"
    "  return hooks[i];\n"
    "}\n"
    "\n"
    "export function useState(initial) {\n"
    "  const s = slot();\n"
    "  if (!(\"value\" in s)) {\n"
    "    s.value = typeof initial === \"function\" ? initial() : initial;\n"
    "    s.set = (next) => {\n"
    "      const v = typeof next === \"function\" ? next(s.value) : next;\n"
    "      if (Object.is(v, s.value)) return;\n"
    "      s.value = v;\n"
    "      stale(s.owner);\n"
    "    };\n"
    "  }\n"
    "  return [s.value, s.set];\n"
    "}\n"
    "\n"
    "export function useReducer(reducer, initial) {\n"
    "  const s = slot();\n"
    "  if (!(\"value\" in s)) {\n"
    "    s.value = initial;\n"
    "    s.dispatch = (action) => {\n"
    "      const v = s.reducer(s.value, action);\n"
    "      if (Object.is(v, s.value)) return;\n"
    "      s.value = v;\n"
    "      stale(s.owner);\n"
    "    };\n"
    "  }\n"
    "  s.reducer = reducer;\n"
    "  return [s.value, s.dispatch];\n"
    "}\n"
    "\n"
    "// (its current read as it renders: what renders again when it changes)\n"
    "export function useRef(initial) {\n"
    "  const s = slot();\n"
    "  if (!(\"ref\" in s)) {\n"
    "    let value = initial === undefined ? null : initial;\n"
    "    const read = () => value;\n"
    "    s.ref = Object.defineProperty({}, \"current\", {\n"
    "      get: () => track(read),\n"
    "      set: (v) => {\n"
    "        value = v;\n"
    "      },\n"
    "    });\n"
    "  }\n"
    "  return s.ref;\n"
    "}\n"
    "\n"
    "function changed(a, b) {\n"
    "  if (a === undefined || b === undefined || a.length !== b.length) return true;\n"
    "  for (let i = 0; i < a.length; i++) if (!Object.is(a[i], b[i])) return true;\n"
    "  return false;\n"
    "}\n"
    "\n"
    "export function useMemo(make, deps) {\n"
    "  const s = slot();\n"
    "  if (!(\"value\" in s) || changed(s.deps, deps)) {\n"
    "    s.value = make();\n"
    "    s.deps = deps;\n"
    "  }\n"
    "  return s.value;\n"
    "}\n"
    "\n"
    "export function useCallback(fn, deps) {\n"
    "  return useMemo(() => fn, deps);\n"
    "}\n"
    "\n"
    "// run after the frame's render; its cleanup before it runs again, and when\n"
    "// its component is gone\n"
    "export function useEffect(effect, deps) {\n"
    "  const s = slot();\n"
    "  if (!(\"deps\" in s) || changed(s.deps, deps)) {\n"
    "    s.deps = deps;\n"
    "    effects.push(s);\n"
    "    s.effect = effect;\n"
    "  }\n"
    "}\n"
    "\n"
    "export function createContext(value) {\n"
    "  const context = { value };\n"
    "  context.Provider = function Provider(props) {\n"
    "    return props.children;\n"
    "  };\n"
    "  context.Provider.context = context;\n"
    "  return context;\n"
    "}\n"
    "\n"
    "export function useContext(context) {\n"
    "  const stack = contexts.get(context);\n"
    "  const n = stack !== undefined ? stack.length : 0;\n"
    "  const value = n > 0 ? stack[n - 1] : context.value;\n"
    "  if (rec !== null) rec.contexts.push(context, n - 1, value);\n"
    "  return value;\n"
    "}\n"
    "\n"
    "// the context providers' depths now\n"
    "const NO_DEPTHS = new Map();\n"
    "function depths() {\n"
    "  if (contexts.size === 0) return NO_DEPTHS;\n"
    "  const m = new Map();\n"
    "  for (const [c, stack] of contexts) m.set(c, stack.length);\n"
    "  return m;\n"
    "}\n"
    "\n"
    "/* ---- what can't have changed ---- */\n"
    "\n"
    "// (how deep props are compared: past it, unequal)\n"
    "const DEPTH = 48;\n"
    "\n"
    "// a and b the same as props go: by value for plain objects and arrays (JSX\n"
    "// elements among them), functions by their code and captures\n"
    "function same(a, b, d) {\n"
    "  if (Object.is(a, b)) return true;\n"
    "  if (typeof a !== typeof b || a === null || b === null || d <= 0) return false;\n"
    "  if (typeof a === \"function\") {\n"
    "    const r = N.sameClosure(a, b);\n"
    "    if (r === true || r === false) return r;\n"
    "    for (let i = 0; i < r.length; i += 2) if (!same(r[i], r[i + 1], d - 1)) return false;\n"
    "    return true;\n"
    "  }\n"
    "  if (typeof a !== \"object\") return false;\n"
    "  if (Array.isArray(a)) {\n"
    "    if (!Array.isArray(b) || a.length !== b.length) return false;\n"
    "    for (let i = 0; i < a.length; i++) if (!same(a[i], b[i], d - 1)) return false;\n"
    "    return true;\n"
    "  }\n"
    "  const pa = Object.getPrototypeOf(a);\n"
    "  if ((pa !== Object.prototype && pa !== null) || Object.getPrototypeOf(b) !== pa) return false;\n"
    "  let n = 0;\n"
    "  for (const k in a) {\n"
    "    if (!(k in b) || !same(a[k], b[k], d - 1)) return false;\n"
    "    n++;\n"
    "  }\n"
    "  for (const k in b) n--;\n"
    "  return n === 0;\n"
    "}\n"
    "\n"
    "// an instance's last render as this one would be: its props the same, its\n"
    "// subtree's reads reading the same, its contexts (those given from\n"
    "// outside it) the same\n"
    "function unchanged(instance, props) {\n"
    "  if (!same(instance.props, props, DEPTH)) return false;\n"
    "  const base = instance.rec.base;\n"
    "  const todo = [instance.rec];\n"
    "  while (todo.length > 0) {\n"
    "    const r = todo.pop();\n"
    "    if (r.untracked) return false;\n"
    "    const reads = r.reads;\n"
    "    for (let i = 0; i < reads.length; i += 2) if (!same(reads[i](), reads[i + 1], DEPTH)) return false;\n"
    "    const cs = r.contexts;\n"
    "    for (let i = 0; i < cs.length; i += 3) {\n"
    "      const context = cs[i], at = cs[i + 1];\n"
    "      const stack = contexts.get(context);\n"
    "      const n = stack !== undefined ? stack.length : 0;\n"
    "      if (n !== (base.get(context) || 0)) return false;\n"
    "      if (at >= 0 && at < n && !same(stack[at], cs[i + 2], DEPTH)) return false;\n"
    "    }\n"
    "    for (const k of r.kids) todo.push(k);\n"
    "  }\n"
    "  return true;\n"
    "}\n"
    "\n"
    "// a kept instance's: its components seen, its painters painting\n"
    "function keep(r) {\n"
    "  const todo = [r];\n"
    "  while (todo.length > 0) {\n"
    "    const k = todo.pop();\n"
    "    for (let i = 0; i < k.paints.length; i += 2) {\n"
    "      N.paintKeep(k.paints[i]);\n"
    "      paints.set(k.paints[i], k.paints[i + 1]);\n"
    "    }\n"
    "    for (const kid of k.kids) {\n"
    "      seen.add(kid.id);\n"
    "      todo.push(kid);\n"
    "    }\n"
    "  }\n"
    "}\n"
    "\n"
    "/* ---- rendering ---- */\n"
    "\n"
    "// an element's or component's key for kui (strings and numbers)\n"
    "function keyOf(props) {\n"
    "  const key = props.key;\n"
    "  if (key === undefined || key === null) return null;\n"
    "  return key;\n"
    "}\n"
    "\n"
    "function kebab(name) {\n"
    "  return name.replace(/[A-Z]/g, (c) => \"-\" + c.toLowerCase());\n"
    "}\n"
    "\n"
    "// (numbers that aren't lengths: as they are, not px)\n"
    "const UNITLESS = new Set([\"flex\", \"flexGrow\", \"flexShrink\", \"order\", \"opacity\", \"fontWeight\", \"zIndex\", \"aspectRatio\",\n"
    "  \"gridColumn\", \"gridRow\", \"gridArea\"]);\n"
    "\n"
    "function styleText(style) {\n"
    "  if (typeof style === \"string\") return style;\n"
    "  let text = \"\";\n"
    "  for (const name in style) {\n"
    "    const value = style[name];\n"
    "    if (value === undefined || value === null || value === false) continue;\n"
    "    text += kebab(name) + \": \" + (typeof value === \"number\" && !UNITLESS.has(name) ? value + \"px\" : value) + \"; \";\n"
    "  }\n"
    "  return text;\n"
    "}\n"
    "\n"
    "function classText(cls) {\n"
    "  if (cls === undefined || cls === null || cls === false) return null;\n"
    "  if (Array.isArray(cls)) return cls.filter((c) => c).join(\" \");\n"
    "  if (typeof cls === \"object\") return Object.keys(cls).filter((c) => cls[c]).join(\" \");\n"
    "  return String(cls);\n"
    "}\n"
    "\n"
    "function isText(child) {\n"
    "  return typeof child === \"string\" || typeof child === \"number\";\n"
    "}\n"
    "\n"
    "function flatten(children, out) {\n"
    "  for (const child of children) {\n"
    "    if (Array.isArray(child)) flatten(child, out);\n"
    "    else if (child !== null && child !== undefined && child !== false && child !== true) out.push(child);\n"
    "  }\n"
    "  return out;\n"
    "}\n"
    "\n"
    "// events kui's last update had: kui's (layz's) event kinds' bits\n"
    "const PRESS = 1 << 0, RELEASE = 1 << 1, ENTER = 1 << 4, LEAVE = 1 << 5, FOCUS = 1 << 11, BLUR = 1 << 12;\n"
    "\n"
    "// bubbling events (clicks, presses, releases, keys) this frame: { kind,\n"
    "// handler, ev, span }, called after it renders, innermost first, as the\n"
    "// DOM's bubble; outside a frame, at once. span: its element's place in\n"
    "// the frame's order, start and its last descendant's (end)\n"
    "let bubbling = null, order = 0;\n"
    "function bubble(kind, handler, ev, span) {\n"
    "  if (bubbling !== null) bubbling.push({ kind, handler, ev, span });\n"
    "  else {\n"
    "    ev.stopPropagation = () => {};\n"
    "    handler(ev);\n"
    "  }\n"
    "}\n"
    "// each event in turn (presses, releases, clicks, then keys as they came),\n"
    "// each to its elements innermost first; one stopped not called on the\n"
    "// elements it's in\n"
    "const RANK = { mousedown: 0, mouseup: 1, click: 2 };\n"
    "function dispatch(q) {\n"
    "  const rank = new Map();\n"
    "  for (const d of q) if (!rank.has(d.kind)) rank.set(d.kind, RANK[d.kind] !== undefined ? RANK[d.kind] : 3 + rank.size);\n"
    "  const at = q.map((d, i) => i).sort((i, j) => rank.get(q[i].kind) - rank.get(q[j].kind) || q[j].span.start - q[i].span.start || i - j);\n"
    "  const stops = new Map();\n"
    "  for (const i of at) {\n"
    "    const d = q[i];\n"
    "    const s = stops.get(d.kind);\n"
    "    if (s !== undefined && s.some((at) => at > d.span.start && at <= d.span.end)) continue;\n"
    "    d.ev.stopPropagation = () => {\n"
    "      if (!stops.has(d.kind)) stops.set(d.kind, []);\n"
    "      stops.get(d.kind).push(d.span.start);\n"
    "    };\n"
    "    d.handler(d.ev);\n"
    "  }\n"
    "}\n"
    "\n"
    "function events(el, props, span) {\n"
    "  if (props.onClick !== undefined) {\n"
    "    const clicks = N.clicked(el);\n"
    "    if (clicks > 0) bubble(\"click\", props.onClick, { type: \"click\", target: el, currentTarget: el, clicks }, span);\n"
    "  }\n"
    "  if (props.onDrag !== undefined) {\n"
    "    const d = N.dragged(el);\n"
    "    if (d !== null) props.onDrag({ type: \"drag\", target: el, dx: d[0], dy: d[1] });\n"
    "  }\n"
    "  if (props.onWheel !== undefined) {\n"
    "    const w = N.wheeled(el);\n"
    "    if (w !== null) props.onWheel({ type: \"wheel\", target: el, dx: w[0], dy: w[1] });\n"
    "  }\n"
    "  // (keys: the focused element's, and those it's in)\n"
    "  if (props.onKeyDown !== undefined) for (const k of N.keys(el)) bubble(\"key:\" + k.join(\",\"), props.onKeyDown, keyEvent(k, el), span);\n"
    "  const happened = N.happened(el);\n"
    "  if (happened === 0) return;\n"
    "  const fire = (bit, name, type) => {\n"
    "    if ((happened & bit) !== 0 && props[name] !== undefined) props[name]({ type, target: el });\n"
    "  };\n"
    "  const up = (bit, name, type) => {\n"
    "    if ((happened & bit) !== 0 && props[name] !== undefined) bubble(type, props[name], { type, target: el, currentTarget: el }, span);\n"
    "  };\n"
    "  up(PRESS, \"onMouseDown\", \"mousedown\");\n"
    "  up(RELEASE, \"onMouseUp\", \"mouseup\");\n"
    "  fire(ENTER, \"onMouseEnter\", \"mouseenter\");\n"
    "  fire(LEAVE, \"onMouseLeave\", \"mouseleave\");\n"
    "  fire(FOCUS, \"onFocus\", \"focus\");\n"
    "  fire(BLUR, \"onBlur\", \"blur\");\n"
    "}\n"
    "\n"
    "// inputs given their default value, and focused (autoFocus), already\n"
    "const started = new Set();\n"
    "\n"
    "// an input's or textarea's value (controlled: the app's, unless the user\n"
    "// just edited it) and events: changed, submitted (Enter; a textarea's with\n"
    "// Control or Super)\n"
    "function input(el, props) {\n"
    "  const fresh = !started.has(el);\n"
    "  if (fresh) started.add(el);\n"
    "  const changed = N.changed(el);\n"
    "  if (props.value !== undefined && props.value !== null) {\n"
    "    if (!changed) N.setValue(el, String(props.value));\n"
    "  } else if (fresh && props.defaultValue !== undefined) N.setValue(el, String(props.defaultValue));\n"
    "  if (props.placeholder !== undefined) N.setPlaceholder(el, String(props.placeholder));\n"
    "  if (fresh && props.autoFocus) N.focus(el);\n"
    "  if (changed && props.onChange !== undefined) props.onChange({ type: \"change\", target: el, value: N.getValue(el) });\n"
    "  if (N.submitted(el) && props.onSubmit !== undefined) props.onSubmit({ type: \"submit\", target: el, value: N.getValue(el) });\n"
    "}\n"
    "\n"
    "// <sprite>'s and <bar>'s attributes (kui_set_attr's)\n"
    "const SPRITE_ATTRS = [\"set\", \"name\", \"animation\", \"speed\", \"playing\", \"track\", \"fill\", \"value\"];\n"
    "\n"
    "// a sprite's src: \"set/sprite\", \"set\", or { set, sprite } (an engine's\n"
    "// sprite as its data has it), as kui's \"set/sprite\"\n"
    "function spriteSrc(src) {\n"
    "  if (src !== null && typeof src === \"object\") return src.sprite != null ? `${src.set}/${src.sprite}` : String(src.set);\n"
    "  return String(src);\n"
    "}\n"
    "\n"
    "// spans: parts of a text's text in their own styles (rich text)\n"
    "const SPANS = new Set([\"span\", \"b\", \"strong\", \"i\", \"em\", \"u\", \"s\"]);\n"
    "\n"
    "function element(node) {\n"
    "  const { type, props } = node;\n"
    "  const children = flatten(node.children.length > 0 ? node.children : props.children !== undefined ? [props.children] : [], []);\n"
    "  const key = keyOf(props);\n"
    "  const classes = classText(props.class !== undefined ? props.class : props.className);\n"
    "  // text (buttons and spans of text) a leaf with its text; else children\n"
    "  // inside: a text's (or span's) text in spans of their own\n"
    "  const holds = type === \"text\" || type === \"button\" || type === \"option\" || SPANS.has(type);\n"
    "  const text = holds && children.length > 0 && children.every(isText);\n"
    "  const rich = !text && children.length > 0 && (type === \"text\" || SPANS.has(type));\n"
    "  let el;\n"
    "  if (text) {\n"
    "    el = N.leaf(type, key, classes);\n"
    "    N.setText(el, children.join(\"\"));\n"
    "  } else el = children.length > 0 ? N.open(type, key, classes) : N.leaf(type, key, classes);\n"
    "  if (props.style !== undefined) N.setStyle(el, styleText(props.style));\n"
    "  if (props.id !== undefined) N.setId(el, String(props.id));\n"
    "  // (a painter: JS's, a tag's or its paint prop's; else C's by name, and\n"
    "  // data for it: a string, else as JSON)\n"
    "  const tag = tags.get(type);\n"
    "  const paint = tag !== undefined ? tag.paint : props.paint;\n"
    "  if (typeof paint === \"function\") {\n"
    "    N.setJsPaint(el);\n"
    "    const entry = { paint, props, onHit: tag !== undefined ? tag.onHit : undefined };\n"
    "    paints.set(el, entry);\n"
    "    if (rec !== null) rec.paints.push(el, entry);\n"
    "  } else if (props.paint !== undefined || type === \"canvas\") N.setPaint(el, props.paint != null ? String(props.paint) : \"\");\n"
    "  if (props.data !== undefined || type === \"canvas\") {\n"
    "    const d = props.data;\n"
    "    N.setData(el, d == null ? null : typeof d === \"string\" ? d : JSON.stringify(d));\n"
    "  }\n"
    "  // (a sprite's and a bar's attributes: kui's)\n"
    "  if (type === \"sprite\" || type === \"bar\") {\n"
    "    for (const a of SPRITE_ATTRS) if (props[a] !== undefined && props[a] !== null) N.setAttr(el, a, String(props[a]));\n"
    "    if (type === \"sprite\" && props.src !== undefined && props.src !== null) N.setAttr(el, \"src\", spriteSrc(props.src));\n"
    "  }\n"
    "  // (breakpoints: kui's size classes, \"name: width < 600; ...\")\n"
    "  if (props.sizeClasses !== undefined) N.setSizeClasses(el, props.sizeClasses == null ? \"\" : String(props.sizeClasses));\n"
    "  if (props.disabled !== undefined) N.setDisabled(el, !!props.disabled);\n"
    "  if (props.draggable !== undefined || props.onDrag !== undefined) N.setDraggable(el, props.draggable !== undefined ? !!props.draggable : true);\n"
    "  // (onWheel: the wheel over it its own, not its scrollers')\n"
    "  if (props.onWheel !== undefined) N.setWheel(el, true);\n"
    "  else if (tag !== undefined && tag.draggable) N.setDraggable(el, true);\n"
    "  if (type === \"input\" || type === \"textarea\" || type === \"select\") input(el, props);\n"
    "  else if (type === \"option\" && props.value !== undefined) N.setValue(el, String(props.value));\n"
    "  else if (props.autoFocus && !started.has(el)) {\n"
    "    started.add(el);\n"
    "    N.focus(el);\n"
    "  }\n"
    "  if (props.ref !== undefined && props.ref !== null) {\n"
    "    if (typeof props.ref === \"function\") props.ref(el);\n"
    "    else props.ref.current = el;\n"
    "  }\n"
    "  const span = { start: order++, end: 0 };\n"
    "  events(el, props, span);\n"
    "  if (!text && children.length > 0) {\n"
    "    for (const child of children) {\n"
    "      if (rich && isText(child)) N.setText(N.leaf(\"span\", null, null), String(child));\n"
    "      else render(child);\n"
    "    }\n"
    "    N.close();\n"
    "  }\n"
    "  span.end = order - 1;\n"
    "}\n"
    "\n"
    "function component(node) {\n"
    "  const { type, props } = node;\n"
    "  const all = node.children.length > 0 ? { ...props, children: node.children.length === 1 ? node.children[0] : node.children } : props;\n"
    "  // a context's provider: its value for what's rendered inside it\n"
    "  const context = type.context;\n"
    "  if (context !== undefined) {\n"
    "    let stack = contexts.get(context);\n"
    "    if (stack === undefined) contexts.set(context, (stack = []));\n"
    "    stack.push(all.value);\n"
    "    try {\n"
    "      render(all.children);\n"
    "    } finally {\n"
    "      stack.pop();\n"
    "    }\n"
    "    return;\n"
    "  }\n"
    "  const id = N.componentBegin(type.name || \"component\", keyOf(props));\n"
    "  let instance = instances.get(id);\n"
    "  if (instance === undefined) instances.set(id, (instance = { hooks: [], type, props: null, parent: 0, stale: false, rec: null }));\n"
    "  seen.add(id);\n"
    "  instance.parent = owner;\n"
    "  const outer = current, outerRec = rec, outerOwner = owner;\n"
    "  try {\n"
    "    // (its render as it was: its elements kept)\n"
    "    if (keeping && instance.rec !== null && !instance.stale && instance.type === type && unchanged(instance, all) && N.componentKeep()) {\n"
    "      keep(instance.rec);\n"
    "      instance.props = all;\n"
    "      if (outerRec !== null) outerRec.kids.push(instance.rec);\n"
    "      keptN++;\n"
    "      return;\n"
    "    }\n"
    "    rendered++;\n"
    "    instance.type = type;\n"
    "    instance.stale = false;\n"
    "    instance.rec = null;\n"
    "    const r = record();\n"
    "    r.id = id;\n"
    "    r.base = depths();\n"
    "    rec = r;\n"
    "    current = { hooks: instance.hooks, index: 0, id };\n"
    "    const calls = N.untracked();\n"
    "    const out = type(all);\n"
    "    current = outer;\n"
    "    r.untracked = N.untracked() !== calls;\n"
    "    owner = id;\n"
    "    render(out);\n"
    "    instance.rec = r;\n"
    "    instance.props = all;\n"
    "    if (outerRec !== null) outerRec.kids.push(r);\n"
    "  } finally {\n"
    "    current = outer;\n"
    "    rec = outerRec;\n"
    "    owner = outerOwner;\n"
    "    N.componentEnd();\n"
    "  }\n"
    "}\n"
    "\n"
    "export function render(node) {\n"
    "  if (node === null || node === undefined || node === false || node === true) return;\n"
    "  if (Array.isArray(node)) {\n"
    "    for (const child of node) render(child);\n"
    "    return;\n"
    "  }\n"
    "  if (isText(node)) {\n"
    "    N.text(null, null, String(node));\n"
    "    return;\n"
    "  }\n"
    "  if (node.type === Fragment) {\n"
    "    render(node.children);\n"
    "    return;\n"
    "  }\n"
    "  if (typeof node.type === \"function\") component(node);\n"
    "  else if (typeof node.type === \"string\") element(node);\n"
    "  else throw new Error(\"not an element: \" + String(node.type));\n"
    "}\n"
    "\n"
    "/* ---- the frame ---- */\n"
    "\n"
    "let root = null;\n"
    "\n"
    "// what renders each frame (kuijs_frame)\n"
    "export function mount(node) {\n"
    "  root = node;\n"
    "}\n"
    "\n"
    "function cleanup(instance) {\n"
    "  for (const s of instance.hooks) {\n"
    "    if (typeof s.cleanup === \"function\") {\n"
    "      try {\n"
    "        s.cleanup();\n"
    "      } catch (e) {\n"
    "        console.error(e);\n"
    "      }\n"
    "    }\n"
    "  }\n"
    "}\n"
    "\n"
    "globalThis.__kuiFrame = function frame() {\n"
    "  paints = new Map();\n"
    "  if (root === null) return;\n"
    "  seen = new Set();\n"
    "  effects = [];\n"
    "  rendered = 0;\n"
    "  keptN = 0;\n"
    "  N.begin();\n"
    "  const q = (bubbling = []);\n"
    "  order = 0;\n"
    "  try {\n"
    "    render(root);\n"
    "  } finally {\n"
    "    N.end();\n"
    "    current = null;\n"
    "    contexts.clear();\n"
    "    bubbling = null;\n"
    "  }\n"
    "  dispatch(q);\n"
    "  // gone: their effects cleaned up\n"
    "  for (const [id, instance] of instances) {\n"
    "    if (!seen.has(id)) {\n"
    "      cleanup(instance);\n"
    "      instances.delete(id);\n"
    "    }\n"
    "  }\n"
    "  for (const s of effects) {\n"
    "    if (typeof s.cleanup === \"function\") s.cleanup();\n"
    "    const out = s.effect();\n"
    "    s.cleanup = typeof out === \"function\" ? out : undefined;\n"
    "  }\n"
    "};\n"
    "\n"
    "/* ---- the host's state ---- */\n"
    "\n"
    "// names to use other bindings for, inside its Provider: { scene: \"scene2\" }\n"
    "export const HostContext = createContext({});\n"
    "\n"
    "// each binding's view (by name), and its sets this frame (by its index)\n"
    "const hosts = new Map();\n"
    "const pending = new Map();\n"
    "\n"
    "function hostOf(name) {\n"
    "  let view = hosts.get(name);\n"
    "  if (view !== undefined) return view;\n"
    "  const index = N.hostIndex(name);\n"
    "  if (index < 0) {\n"
    "    if (jsonHosts[name] !== undefined) return jsonHostOf(name);\n"
    "    throw new Error(`no host state named \"${name}\" (kuijs_bind, kuijs_host_json)`);\n"
    "  }\n"
    "  const fields = N.hostFields(index);\n"
    "  view = {};\n"
    "  fields.forEach((field, i) => {\n"
    "    const read = () => N.hostRead(index, i);\n"
    "    Object.defineProperty(view, field, { get: () => track(read), enumerable: true });\n"
    "  });\n"
    "  Object.defineProperty(view, \"set\", {\n"
    "    value(changes) {\n"
    "      let sets = pending.get(index);\n"
    "      if (sets === undefined) pending.set(index, (sets = new Map()));\n"
    "      if (typeof changes === \"function\") {\n"
    "        const now = {};\n"
    "        fields.forEach((field, i) => {\n"
    "          now[field] = sets.has(i) ? sets.get(i) : N.hostRead(index, i);\n"
    "        });\n"
    "        changes = changes(now);\n"
    "      }\n"
    "      for (const field in changes) {\n"
    "        const i = fields.indexOf(field);\n"
    "        if (i < 0) throw new Error(`host state \"${name}\" has no field \"${field}\"`);\n"
    "        sets.set(i, changes[field]);\n"
    "      }\n"
    "    },\n"
    "  });\n"
    "  hosts.set(name, Object.freeze(view));\n"
    "  return view;\n"
    "}\n"
    "\n"
    "// JSON hosts (kuijs_host_json: an engine's objects): their values by name,\n"
    "// their sets this frame, and the sets the program takes (kuijs_host_sets)\n"
    "// (the tables may be the program's already: pushed before the app ran)\n"
    "const jsonHosts = (globalThis.__kuiJsonHosts || (globalThis.__kuiJsonHosts = {}));\n"
    "const jsonPending = new Map();\n"
    "const jsonSets = (globalThis.__kuiJsonSets || (globalThis.__kuiJsonSets = {}));\n"
    "\n"
    "// a JSON host's view: its value's fields as they are now (it's replaced\n"
    "// whole as the program pushes it), and set as any host's\n"
    "function jsonHostOf(name) {\n"
    "  const value = () => {\n"
    "    const v = jsonHosts[name];\n"
    "    return v !== null && typeof v === \"object\" ? v : {};\n"
    "  };\n"
    "  const set = (changes) => {\n"
    "    let sets = jsonPending.get(name);\n"
    "    if (sets === undefined) jsonPending.set(name, (sets = {}));\n"
    "    if (typeof changes === \"function\") changes = changes({ ...value(), ...sets });\n"
    "    Object.assign(sets, changes);\n"
    "  };\n"
    "  const view = new Proxy({}, {\n"
    "    get: (_, k) => (k === \"set\" ? set : track(() => value()[k])),\n"
    "    has: (_, k) => k === \"set\" || k in value(),\n"
    "    ownKeys: () => Object.keys(value()),\n"
    "    getOwnPropertyDescriptor: (_, k) =>\n"
    "      typeof k === \"string\" && k in value() ? { value: value()[k], enumerable: true, configurable: true, writable: false } : undefined,\n"
    "    set: () => false,\n"
    "  });\n"
    "  hosts.set(name, view);\n"
    "  return view;\n"
    "}\n"
    "\n"
    "// the host's state bound as name (kuijs_bind): read as the frame began; set\n"
    "// at its end\n"
    "export function useHost(name) {\n"
    "  const names = useContext(HostContext);\n"
    "  return hostOf(names[name] !== undefined ? names[name] : name);\n"
    "}\n"
    "\n"
    "// a layout file's (.kui.jsx) component: built by kuilayout.h's runtime as\n"
    "// it renders; its host bindings this one's (useHost), its events its\n"
    "// props' on... handlers, its slots its children with slot=\"name\"\n"
    "export function __layout(doc, name) {\n"
    "  const f = function (props) {\n"
    "    const names = useContext(HostContext);\n"
    "    const host = (n) => hostOf(names[n] !== undefined ? names[n] : n);\n"
    "    const field = (path, f) => {\n"
    "      const dot = path.indexOf(\".\");\n"
    "      return f(host(path.slice(0, dot)), path.slice(dot + 1));\n"
    "    };\n"
    "    const data = useData();\n"
    "    N.layout(doc, name, props, {\n"
    "      // (data.x: the app's data's (useData); else a host's field)\n"
    "      host: (path) => (path.startsWith(\"data.\") ? path.slice(5).split(\".\").reduce((v, k) => (v == null ? undefined : v[k]), data) : field(path, (h, k) => h[k])),\n"
    "      set: (path, value) => field(path, (h, k) => h.set({ [k]: value })),\n"
    "      event: (event, args) => {\n"
    "        const handler = props[\"on\" + event[0].toUpperCase() + event.slice(1)];\n"
    "        if (typeof handler === \"function\") handler(...args);\n"
    "        // (onEvent: every event its handler has none for, as (name, args))\n"
    "        else if (typeof props.onEvent === \"function\") props.onEvent(event, args);\n"
    "      },\n"
    "      slot: (slot) => {\n"
    "        const children = flatten([props.children], []);\n"
    "        for (const c of children) if (c !== null && typeof c === \"object\" && c.props && c.props.slot === slot) render(c);\n"
    "      },\n"
    "    });\n"
    "    return null;\n"
    "  };\n"
    "  Object.defineProperty(f, \"name\", { value: name });\n"
    "  return f;\n"
    "}\n"
    "\n"
    "globalThis.__kuiHostFlush = function flush() {\n"
    "  const sets = [...pending];\n"
    "  pending.clear();\n"
    "  for (const [index, fields] of sets) {\n"
    "    for (const [i, value] of fields) N.hostWrite(index, i, value);\n"
    "  }\n"
    "  // (a JSON host's into its value, and kept for the program)\n"
    "  for (const [name, fields] of jsonPending) {\n"
    "    const v = jsonHosts[name];\n"
    "    if (v !== null && typeof v === \"object\") Object.assign(v, fields);\n"
    "    jsonSets[name] = Object.assign(jsonSets[name] || {}, fields);\n"
    "  }\n"
    "  jsonPending.clear();\n"
    "};\n"
    "\n"
    "// (kuijs_host_merge: fields over a JSON host's value)\n"
    "globalThis.__kuiJsonMerge = function merge(name, fields) {\n"
    "  const v = jsonHosts[name];\n"
    "  if (v !== null && typeof v === \"object\" && fields !== null && typeof fields === \"object\") Object.assign(v, fields);\n"
    "};\n"
    "\n"
    "// events for the program (emit), as kuijs_take_events gives them\n"
    "const emitted = (globalThis.__kuiEmitted || (globalThis.__kuiEmitted = []));\n"
    "\n"
    "// an event for the program (an engine's: kuijs_take_events), its arguments JSON's\n"
    "export function emit(name, ...args) {\n"
    "  emitted.push([String(name), args]);\n"
    "}\n"
    "\n"
    "// (a binding bound again: its view made again)\n"
    "globalThis.__kuiHostForget = function forget(name) {\n"
    "  hosts.delete(name);\n"
    "};\n"
    "\n"
    "/* ---- kui's own ---- */\n"
    "\n"
    "// an element's box (from the last update): { x, y, width, height }\n"
    "/* ---- painters: koivg's calls (the module \"koivg\") ---- */\n"
    "\n"
    "// canvases this frame painted, by element: { paint, props, onHit (its\n"
    "// tag's) }; tags (defineTag's); each canvas's latest hit\n"
    "let paints = new Map();\n"
    "const tags = new Map();\n"
    "const lastHits = new Map();\n"
    "\n"
    "// A tag of its own: an element (a box: children, styles by its name, as\n"
    "// \"dial { width: 80px }\"), painted by paint({ kvg, width, height, props,\n"
    "// style, event, events, hit }), as a canvas's paint prop is:\n"
    "// - kvg: the module \"koivg\", in its content box (width by height)\n"
    "// - props: its props\n"
    "// - event: the pointer's on it this frame (null none), in its box: { type,\n"
    "//   x, y, dx, dy, button, clicks }, type a layz event's or \"move\"; events:\n"
    "//   all of them\n"
    "// - hit: its latest hit test's (null none)\n"
    "// - style: its style as computed and shown (mid-transition): color,\n"
    "//   background, borderColor (as kui's colors: [r, g, b, a]), borderWidth,\n"
    "//   borderRadius, fontSize, fontWeight, fontFamily, opacity, hover, active,\n"
    "//   focus, disabled\n"
    "// It runs each frame after layout; it's drawn again only when its calls\n"
    "// change. Draws given hit ids (kvg.setHitId(1 to 65535); setHitOnly for\n"
    "// unseen ones) are hit tested at events' points as it's drawn: a hit\n"
    "// ({ id: the top one's, null none; color: its paint's there, [r, g, b, a]\n"
    "// as drawn (alpha straight), null none; hits: [{ id, distance, color }];\n"
    "// event }) goes\n"
    "// to onHit(hit, props) (options'), then its onHit prop, once, and is its\n"
    "// hit prop until the next (or the pointer leaving). Hits come an update\n"
    "// after the event (on koivg's GPU backends, another later). Options'\n"
    "// draggable: its elements dragged (drag events), unless their draggable\n"
    "// prop says not.\n"
    "export function defineTag(name, paint, options) {\n"
    "  if (typeof name !== \"string\" || typeof paint !== \"function\") throw new TypeError(\"defineTag(name, ({ kvg, width, height, props, style, event, hit }) => ...)\");\n"
    "  const o = options !== undefined ? options : {};\n"
    "  tags.set(name, { paint, onHit: o.onHit, draggable: !!o.draggable });\n"
    "}\n"
    "\n"
    "// a CSS color as kui's rules read it ([r, g, b, a]: sRGB, as kui gives\n"
    "// koivg its colors)\n"
    "export function color(css) {\n"
    "  const c = N.color(String(css));\n"
    "  if (c === null) throw new TypeError(`not a color: ${css}`);\n"
    "  return c;\n"
    "}\n"
    "\n"
    "// (kui laid out: each canvas's hits handled, then its calls recorded, at\n"
    "// its size, with its events)\n"
    "globalThis.__kuiPaint = function paint() {\n"
    "  let error = null;\n"
    "  for (const el of lastHits.keys()) if (!paints.has(el)) lastHits.delete(el);\n"
    "  for (const [el, { paint, props, onHit }] of paints) {\n"
    "    try {\n"
    "      for (const hit of N.paintHits(el)) {\n"
    "        lastHits.set(el, hit.id !== null ? hit : null);\n"
    "        if (hit.id === null) continue;\n"
    "        if (onHit !== undefined) onHit(hit, props);\n"
    "        if (typeof props.onHit === \"function\") props.onHit(hit);\n"
    "      }\n"
    "    } catch (e) {\n"
    "      if (error === null) error = e;\n"
    "    }\n"
    "    const [w, h] = N.paintSize(el);\n"
    "    const style = N.paintStyle(el);\n"
    "    const events = N.paintEvents(el);\n"
    "    if (events.some((e) => e.type === \"leave\")) lastHits.delete(el);\n"
    "    // (its event: the last that isn't a move, else the last)\n"
    "    let event = null;\n"
    "    for (const e of events) if (event === null || e.type !== \"move\" || event.type === \"move\") event = e;\n"
    "    if (!N.paintBegin(el)) continue;\n"
    "    try {\n"
    "      paint({ kvg: koivg, width: w, height: h, props, style, event, events, hit: lastHits.get(el) ?? null });\n"
    "    } catch (e) {\n"
    "      if (error === null) error = e;\n"
    "    } finally {\n"
    "      N.paintEnd(el);\n"
    "    }\n"
    "  }\n"
    "  if (error !== null) throw error;\n"
    "};\n"
    "\n"
    "// the host's data (kuijs_set_data's JSON, parsed; null: none): read as it\n"
    "// renders, so new data shows at the next frame\n"
    "const readData = () => (globalThis.__kuiData === undefined ? null : globalThis.__kuiData);\n"
    "export function useData() {\n"
    "  return track(readData);\n"
    "}\n"
    "\n"
    "// kui's clock: the seconds its updates have stepped (the host's frames'\n"
    "// times), for what moves with time (an app renders each frame)\n"
    "export function useTime() {\n"
    "  return track(N.time);\n"
    "}\n"
    "\n"
    "// a shortcut pressed in the last update (\"mod+z\", \"shift+mod+z\", \"ctrl+y\",\n"
    "// \"escape\"): mod is Ctrl or Cmd (either), the focus not in an input (its\n"
    "// keys its own); how many times\n"
    "const KEYS = { space: 32, escape: 256, enter: 257, tab: 258, backspace: 259, delete: 261, right: 262, left: 263, down: 264,\n"
    "  up: 265, home: 268, end: 269 };\n"
    "const MODS = { shift: 1, ctrl: 2, control: 2, alt: 4, option: 4, cmd: 8, super: 8, meta: 8 };\n"
    "export function pressed(spec) {\n"
    "  return trackEvent(() => pressedNow(spec));\n"
    "}\n"
    "function pressedNow(spec) {\n"
    "  let mods = 0, mod = false, key = 0;\n"
    "  for (const part of String(spec).toLowerCase().split(\"+\")) {\n"
    "    if (part === \"mod\") mod = true;\n"
    "    else if (MODS[part] !== undefined) mods |= MODS[part];\n"
    "    else key = KEYS[part] !== undefined ? KEYS[part] : part.toUpperCase().charCodeAt(0);\n"
    "  }\n"
    "  return mod ? N.pressed(key, mods | 2) + N.pressed(key, mods | 8) : N.pressed(key, mods);\n"
    "}\n"
    "\n"
    "// a key's name: KEYS', a letter's or a digit's (lower case), f1 to f25,\n"
    "// kp0 to kp9 and kpenter, else its character (GLFW's codes are ASCII's)\n"
    "const NAMES = { 260: \"insert\", 266: \"pageup\", 267: \"pagedown\", 335: \"kpenter\" };\n"
    "for (const [name, code] of Object.entries(KEYS)) NAMES[code] = name;\n"
    "function keyName(code) {\n"
    "  if (NAMES[code] !== undefined) return NAMES[code];\n"
    "  if (code >= 290 && code <= 314) return \"f\" + (code - 289);\n"
    "  if (code >= 320 && code <= 329) return \"kp\" + (code - 320);\n"
    "  return code > 32 && code < 127 ? String.fromCharCode(code).toLowerCase() : \"key\" + code;\n"
    "}\n"
    "// a key as events give it ([key, mods, codepoint, typing, repeat], N.keys')\n"
    "function keyEvent(k, target) {\n"
    "  const m = k[1];\n"
    "  return { type: \"keydown\", target, key: keyName(k[0]), code: k[0], text: k[2] >= 32 ? String.fromCodePoint(k[2]) : \"\",\n"
    "    shift: (m & 1) !== 0, ctrl: (m & 2) !== 0, alt: (m & 4) !== 0, meta: (m & 8) !== 0, mod: (m & 10) !== 0,\n"
    "    typing: k[3], repeat: k[4] };\n"
    "}\n"
    "export function keys() {\n"
    "  return trackEvent(() => N.keys(0).length) === 0 ? [] : N.keys(0).map((k) => keyEvent(k, null));\n"
    "}\n"
    "const modsOf = (m) => ({ shift: (m & 1) !== 0, ctrl: (m & 2) !== 0, alt: (m & 4) !== 0, meta: (m & 8) !== 0, mod: (m & 10) !== 0 });\n"
    "export function modifiers() {\n"
    "  return modsOf(track(() => N.mods()));\n"
    "}\n"
    "\n"
    "export function bounds(el) {\n"
    "  return track(() => N.bounds(el));\n"
    "}\n"
    "\n"
    "// the focus, as HTML's element.focus() and blur(): el (a ref's) given it at\n"
    "// kui's next update (its keys, its :focus), or taken off it if it has it;\n"
    "// focused: whether it has it (as the last update left it)\n"
    "export function focus(el) {\n"
    "  if (el !== null && el !== undefined) N.focus(el);\n"
    "}\n"
    "export function blur(el) {\n"
    "  if (el === null || el === undefined || N.focused(el)) N.focus(0);\n"
    "}\n"
    "export function focused(el) {\n"
    "  return el !== null && el !== undefined && track(() => N.focused(el));\n"
    "}\n"
    "// style rules (kui's CSS-like text)\n"
    "export const addRules = N.addRules;\n"
    "// elements mid-transition\n"
    "export function animating() {\n"
    "  return track(N.animating);\n"
    "}\n"
    "\n"
    "// this frame's components: run, and kept (not run: their render as it was)\n"
    "export function renders() {\n"
    "  return { rendered, kept: keptN };\n"
    "}\n"
    "\n";
// ---- end of runtime.js ----

/* ---- C's types (the ffi module's, and typed adapters' signatures) ---- */

typedef enum kuijs__ctype
{
    kuijs__c_void, kuijs__c_bool, kuijs__c_i8, kuijs__c_u8, kuijs__c_i16, kuijs__c_u16, kuijs__c_i32, kuijs__c_u32,
    kuijs__c_i64, kuijs__c_u64, kuijs__c_long, kuijs__c_ulong, kuijs__c_size, kuijs__c_float, kuijs__c_double,
    kuijs__c_pointer, kuijs__c_string,
} kuijs__ctype;

// the ffi module's names, then C's
static const struct
{
    const char * name;
    kuijs__ctype type;
} kuijs__ctypes[] = {
    { "void", kuijs__c_void }, { "bool", kuijs__c_bool }, { "char", kuijs__c_i8 }, { "int8", kuijs__c_i8 }, { "uint8", kuijs__c_u8 },
    { "int16", kuijs__c_i16 }, { "uint16", kuijs__c_u16 }, { "int32", kuijs__c_i32 }, { "uint32", kuijs__c_u32 }, { "int", kuijs__c_i32 },
    { "uint", kuijs__c_u32 }, { "int64", kuijs__c_i64 }, { "uint64", kuijs__c_u64 }, { "long", kuijs__c_long }, { "ulong", kuijs__c_ulong },
    { "size_t", kuijs__c_size }, { "float", kuijs__c_float }, { "double", kuijs__c_double }, { "pointer", kuijs__c_pointer },
    { "string", kuijs__c_string },
    { "_Bool", kuijs__c_bool }, { "signed char", kuijs__c_i8 }, { "unsigned char", kuijs__c_u8 }, { "short", kuijs__c_i16 },
    { "short int", kuijs__c_i16 }, { "unsigned short", kuijs__c_u16 }, { "unsigned short int", kuijs__c_u16 }, { "signed", kuijs__c_i32 },
    { "signed int", kuijs__c_i32 }, { "unsigned", kuijs__c_u32 }, { "unsigned int", kuijs__c_u32 }, { "long int", kuijs__c_long },
    { "unsigned long", kuijs__c_ulong }, { "unsigned long int", kuijs__c_ulong }, { "long long", kuijs__c_i64 },
    { "long long int", kuijs__c_i64 }, { "unsigned long long", kuijs__c_u64 }, { "unsigned long long int", kuijs__c_u64 },
    { "int8_t", kuijs__c_i8 }, { "uint8_t", kuijs__c_u8 }, { "int16_t", kuijs__c_i16 }, { "uint16_t", kuijs__c_u16 },
    { "int32_t", kuijs__c_i32 }, { "uint32_t", kuijs__c_u32 }, { "int64_t", kuijs__c_i64 }, { "uint64_t", kuijs__c_u64 },
    { "uintptr_t", kuijs__c_size },
};

#ifndef KUIJS_NO_FFI
static size_t kuijs__ctype_size(const kuijs__ctype t)
{
    switch (t)
    {
        case kuijs__c_void: return 0;
        case kuijs__c_bool: return sizeof(_Bool);
        case kuijs__c_i8: case kuijs__c_u8: return 1;
        case kuijs__c_i16: case kuijs__c_u16: return 2;
        case kuijs__c_i32: case kuijs__c_u32: case kuijs__c_float: return 4;
        case kuijs__c_i64: case kuijs__c_u64: case kuijs__c_double: return 8;
        case kuijs__c_long: case kuijs__c_ulong: return sizeof(long);
        case kuijs__c_size: return sizeof(size_t);
        default: return sizeof(void *);
    }
}

// what a type is to a call (signatures match by it): its size, and kind
static int kuijs__ctype_class(const kuijs__ctype t)
{
    if (t == kuijs__c_float || t == kuijs__c_double) return -(int)kuijs__ctype_size(t);
    if (t == kuijs__c_pointer || t == kuijs__c_string) return 1000;
    return (int)kuijs__ctype_size(t);
}
#endif

// a type by its name (n bytes): the ffi module's, or C's ("const char *",
// "unsigned int"; a pointer to char a string); -1 unknown
static int kuijs__ctype_named(const char * const s, const size_t n, kuijs__ctype * const out)
{
    char words[64];
    size_t w = 0;
    int stars = 0;
    for (size_t i = 0; i < n;)
    {
        if (s[i] == '*') stars++;
        if (s[i] == '*' || s[i] == ' ' || s[i] == '\t' || s[i] == '\n')
        {
            i++;
            continue;
        }
        size_t j = i;
        while (j < n && s[j] != '*' && s[j] != ' ' && s[j] != '\t' && s[j] != '\n') j++;
        const size_t len = j - i;
        if (!(len == 5 && memcmp(s + i, "const", 5) == 0) && !(len == 8 && memcmp(s + i, "volatile", 8) == 0))
        {
            if (w + len + 2 > sizeof(words)) return -1;
            if (w > 0) words[w++] = ' ';
            memcpy(words + w, s + i, len);
            w += len;
        }
        i = j;
    }
    words[w] = '\0';
    if (stars > 0)
    {
        *out = stars == 1 && strcmp(words, "char") == 0 ? kuijs__c_string : kuijs__c_pointer;
        return 0;
    }
    for (size_t i = 0; i < sizeof(kuijs__ctypes) / sizeof(kuijs__ctypes[0]); i++)
    {
        if (strcmp(words, kuijs__ctypes[i].name) != 0) continue;
        *out = kuijs__ctypes[i].type;
        return 0;
    }
    return -1;
}

#define KUIJS__MAX_TYPED 16

// a C signature parsed ("R(A, B)"), and what has it (an adapter, callbacks)
typedef struct kuijs__typed
{
    const void * what;
    kuijs__ctype ret;
    kuijs__ctype args[KUIJS__MAX_TYPED];
    int nargs;
} kuijs__typed;

static int kuijs__parse_signature(const char * const s, kuijs__typed * const t)
{
    const char * const open = s != NULL ? strchr(s, '(') : NULL;
    const char * const close = s != NULL ? strrchr(s, ')') : NULL;
    if (open == NULL || close == NULL || close < open) return -1;
    if (kuijs__ctype_named(s, (size_t)(open - s), &t->ret) < 0) return -1;
    t->nargs = 0;
    const char * a = open + 1;
    while (a < close && (*a == ' ' || *a == '\t')) a++;
    // "()": none
    if (a == close) return 0;
    for (;;)
    {
        const char * e = a;
        while (e < close && *e != ',') e++;
        kuijs__ctype c;
        if (kuijs__ctype_named(a, (size_t)(e - a), &c) < 0) return -1;
        if (c == kuijs__c_void)
        {
            // "(void)": none
            if (t->nargs > 0 || e != close) return -1;
            return 0;
        }
        if (t->nargs == KUIJS__MAX_TYPED) return -1;
        t->args[t->nargs++] = c;
        if (e == close) return 0;
        a = e + 1;
    }
}

typedef struct kuijs__symbol
{
    char * name;
    void * pointer;
    // its signature's adapter (kuijs_register_typed)
    const kuijs_adapter * adapter;
} kuijs__symbol;

struct kuijs
{
    kui * ui;
    kuijs_options options;
    JSRuntime * rt;
    JSContext * ctx;
    // what kuijs_reload loads again: a file, or a name and its source
    char * entry;
    char * entry_source;
    char * error;
    kuijs__symbol * symbols;
    size_t symbols_n, symbols_cap;
    // typed adapters and callbacks, by signature (kuijs_register_adapter,
    // kuijs_register_callbacks)
    kuijs__typed * adapters, * callbacks;
    size_t adapters_n, adapters_cap, callbacks_n, callbacks_cap;
    // components' ids (kui keeps one in each instance's state)
    unsigned ids;
    // the layout editor's calls (edit... and preview...: what kuijs's renders
    // don't track): a component that made one renders every frame
    unsigned untracked;
    JSClassID function_class, callback_class;
    // the host's state (kuijs_bind)
    struct kuijs__binding * bindings;
    size_t bindings_n, bindings_cap;
    // koivg's module, and canvases JS paints: their recordings (drawn,
    // and the next), and the frame each was last rendered in
    // the app's data (kuijs_set_data's JSON)
    char * data;
    size_t data_len;
    // JSON hosts' last values pushed (kuijs_host_json), for a reload
    struct kuijs__json_host { char * name, * json; size_t len; } * json_hosts;
    size_t json_hosts_n, json_hosts_cap;
    kvgjs * kvg;
    struct kuijs__canvas * canvases;
    size_t canvases_n, canvases_cap;
    unsigned frames;
    // koivg's hit probes out (at events' points, as canvases were drawn),
    // their next id, and canvases' next hit id base
    struct kuijs__probe { kvg_hit_probe probe; kui_el el; struct kuijs__event { int kind; float x, y, dx, dy; int button, clicks; } event; unsigned age; } probes[KVG_MAX_HIT_PROBES];
    size_t probes_n;
    kvg_u32 probe_ids, hit_bases;
    // the files loaded (kuijs_file), by their number
    char ** files;
    unsigned files_n, files_cap;
    // layout files (.kui.jsx) read: their documents (until it stops)
    struct kuijs__layout { char * file; kuilayout_doc * doc; } * layouts;
    size_t layouts_n, layouts_cap;
    // layouts' previews (the layout editor's: N.preview)
    struct kuijs__preview * previews;
};

typedef struct kuijs__event kuijs__event;

// a standing probe's event: the pointer over a canvas, probed each time
// it's drawn (its hit given as a move's, only when it changes)
#define KUIJS__HOVER (-2)

// a canvas JS paints: its recordings; its draws' hit ids' base; the
// pointer's events on it since it was painted, those it was painted with
// (to be probed as it's drawn), and their hits (for onHit); the pointer
// over it, last pass (and where, in its content box); the ids of its last
// hit given (hover_known: one was, since the pointer came over it)
typedef struct kuijs__canvas
{
    kui_el el;
    kvgjs_recording drawn, next;
    unsigned frame;
    kvg_u32 hit_base;
    kuijs__event * events, * probing;
    size_t events_n, events_cap, probing_n, probing_cap;
    struct kuijs__hit { kuijs__event event; kvg_u32 id; kvg_u32 ids[KVG_MAX_HITS]; float distances[KVG_MAX_HITS]; kvg_color colors[KVG_MAX_HITS]; kvg_u32 n; } * hits;
    size_t hits_n, hits_cap;
    kvg_bool hovered;
    layz_point pointer, hover_at;
    kvg_bool hover_known;
    kvg_u32 hover_n;
    kvg_u32 hover_ids[KVG_MAX_HITS];
} kuijs__canvas;

static int kuijs__grow(void ** const items, size_t * const cap, const size_t n, const size_t size)
{
    if (n <= *cap) return 1;
    size_t c = *cap > 0 ? *cap : 4;
    while (c < n) c *= 2;
    void * const grown = realloc(*items, c * size);
    if (grown == NULL) return 0;
    *items = grown;
    *cap = c;
    return 1;
}

typedef struct kuijs__binding
{
    char * name;
    unsigned char * state;
    kuijs_field * fields;
    size_t fields_n;
    // its fields the last frame changed (a bit each)
    unsigned long long changed;
} kuijs__binding;

static char * kuijs__strdup(const char * const s)
{
    if (s == NULL) return NULL;
    const size_t n = strlen(s);
    char * const d = (char *)malloc(n + 1);
    if (d != NULL) memcpy(d, s, n + 1);
    return d;
}

static char * kuijs__read_disk(const char * const path, size_t * const len)
{
    FILE * const f = fopen(path, "rb");
    if (f == NULL) return NULL;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char * const s = n >= 0 ? (char *)malloc((size_t)n + 1) : NULL;
    if (s == NULL || fread(s, 1, (size_t)n, f) != (size_t)n)
    {
        free(s);
        fclose(f);
        return NULL;
    }
    s[n] = '\0';
    fclose(f);
    if (len != NULL) *len = (size_t)n;
    return s;
}

// a file's text (0-ended; malloc's): the program's read_file's, else the disk's
static char * kuijs__read(const kuijs * const js, const char * const path, size_t * const len)
{
    if (js != NULL && js->options.read_file != NULL)
    {
        size_t n = 0;
        void * const bytes = js->options.read_file(js->options.userdata, path, &n);
        if (bytes != NULL)
        {
            char * const s = (char *)malloc(n + 1);
            if (s != NULL) memcpy(s, bytes, n), s[n] = '\0';
            if (js->options.free_file != NULL) js->options.free_file(js->options.userdata, bytes);
            if (s != NULL && len != NULL) *len = n;
            return s;
        }
    }
    return kuijs__read_disk(path, len);
}

static void kuijs__print(kuijs * const js, const char * const text, const int is_error)
{
    if (js->options.print != NULL) js->options.print(js->options.userdata, text, is_error);
    else fprintf(is_error ? stderr : stdout, "%s\n", text);
}

static kuijs * kuijs__of(JSContext * const ctx) { return (kuijs *)JS_GetContextOpaque(ctx); }

// the pending exception kept (its message and stack) and printed
static void kuijs__exception(kuijs * const js)
{
    JSContext * const ctx = js->ctx;
    JSValue e = JS_GetException(ctx);
    const char * const msg = JS_ToCString(ctx, e);
    const char * stack = NULL;
    JSValue s = JS_UNDEFINED;
    if (JS_IsObject(e))
    {
        s = JS_GetPropertyStr(ctx, e, "stack");
        if (JS_IsString(s)) stack = JS_ToCString(ctx, s);
    }
    free(js->error);
    const size_t n = strlen(msg != NULL ? msg : "error") + (stack != NULL ? strlen(stack) : 0) + 2;
    js->error = (char *)malloc(n);
    if (js->error != NULL) snprintf(js->error, n, "%s\n%s", msg != NULL ? msg : "error", stack != NULL ? stack : "");
    kuijs__print(js, js->error != NULL ? js->error : "error", 1);
    if (stack != NULL) JS_FreeCString(ctx, stack);
    if (msg != NULL) JS_FreeCString(ctx, msg);
    JS_FreeValue(ctx, s);
    JS_FreeValue(ctx, e);
}

/* ---- kui:native ---- */

static kui_el kuijs__el(JSContext * const ctx, JSValueConst v)
{
    uint32_t el = 0;
    JS_ToUint32(ctx, &el, v);
    return (kui_el)el;
}

// a key (null: by place; a number, or a string hashed) set for the next
// element: its key's string, or NULL
static const char * kuijs__key(JSContext * const ctx, kui * const ui, JSValueConst v)
{
    if (JS_IsNull(v) || JS_IsUndefined(v)) return NULL;
    if (JS_IsNumber(v))
    {
        double d = 0;
        JS_ToFloat64(ctx, &d, v);
        kui_index(ui, (kvg_u32)(int64_t)d);
        return "k";
    }
    const char * const s = JS_ToCString(ctx, v);
    kui_index(ui, (kvg_u32)kui_hash(s != NULL ? s : ""));
    if (s != NULL) JS_FreeCString(ctx, s);
    return "k";
}

// a string argument (NULL for null or undefined): freed with kuijs__unstr
static const char * kuijs__str(JSContext * const ctx, JSValueConst v)
{
    if (JS_IsNull(v) || JS_IsUndefined(v)) return NULL;
    return JS_ToCString(ctx, v);
}

static void kuijs__unstr(JSContext * const ctx, const char * const s)
{
    if (s != NULL) JS_FreeCString(ctx, s);
}

#define KUIJS__ARG(i) (argc > (i) ? argv[i] : JS_UNDEFINED)

static JSValue kuijs__n_begin(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self, (void)argc, (void)argv;
    if (kui_begin(kuijs__of(ctx)->ui, 0) != kui_ok) return JS_ThrowInternalError(ctx, "kui_begin failed (a build open, or an update running)");
    return JS_UNDEFINED;
}

static JSValue kuijs__n_end(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self, (void)argc, (void)argv;
    kui_end(kuijs__of(ctx)->ui);
    return JS_UNDEFINED;
}

static JSValue kuijs__n_make(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv, int open)
{
    (void)self;
    kui * const ui = kuijs__of(ctx)->ui;
    const char * const tag = kuijs__str(ctx, KUIJS__ARG(0));
    const char * const key = kuijs__key(ctx, ui, KUIJS__ARG(1));
    const char * const cls = kuijs__str(ctx, KUIJS__ARG(2));
    const kui_el el = open ? kui_open(ui, tag, key, cls) : kui_leaf(ui, tag, key, cls);
    kuijs__unstr(ctx, tag);
    kuijs__unstr(ctx, cls);
    if (el == 0u) return JS_ThrowInternalError(ctx, "kui: no room for another element");
    return JS_NewUint32(ctx, el);
}

static JSValue kuijs__n_open(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv) { return kuijs__n_make(ctx, self, argc, argv, 1); }
static JSValue kuijs__n_leaf(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv) { return kuijs__n_make(ctx, self, argc, argv, 0); }

static JSValue kuijs__n_close(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self, (void)argc, (void)argv;
    kui_close(kuijs__of(ctx)->ui);
    return JS_UNDEFINED;
}

static JSValue kuijs__n_text(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    kui * const ui = kuijs__of(ctx)->ui;
    const char * const key = kuijs__key(ctx, ui, KUIJS__ARG(0));
    const char * const cls = kuijs__str(ctx, KUIJS__ARG(1));
    const char * const text = kuijs__str(ctx, KUIJS__ARG(2));
    const kui_el el = kui_text(ui, key, cls, text);
    kuijs__unstr(ctx, cls);
    kuijs__unstr(ctx, text);
    return JS_NewUint32(ctx, el);
}

// an element's string setter (text, style, id)
static JSValue kuijs__n_set_string(JSContext * ctx, int argc, JSValueConst * argv, kui_result (*set)(kui *, kui_el, const char *))
{
    kui * const ui = kuijs__of(ctx)->ui;
    const char * const s = kuijs__str(ctx, KUIJS__ARG(1));
    set(ui, kuijs__el(ctx, KUIJS__ARG(0)), s);
    kuijs__unstr(ctx, s);
    return JS_UNDEFINED;
}

static JSValue kuijs__n_set_text(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv) { (void)self; return kuijs__n_set_string(ctx, argc, argv, kui_set_text); }
static JSValue kuijs__n_set_style(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv) { (void)self; return kuijs__n_set_string(ctx, argc, argv, kui_set_style); }
static JSValue kuijs__n_set_id(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv) { (void)self; return kuijs__n_set_string(ctx, argc, argv, kui_set_id); }
static JSValue kuijs__n_set_value(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv) { (void)self; return kuijs__n_set_string(ctx, argc, argv, kui_set_value); }
static JSValue kuijs__n_set_placeholder(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv) { (void)self; return kuijs__n_set_string(ctx, argc, argv, kui_set_placeholder); }

// an element's attribute by name (kui_set_attr: a sprite's, a bar's)
static JSValue kuijs__n_set_attr(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    const char * const name = kuijs__str(ctx, KUIJS__ARG(1));
    const char * const value = kuijs__str(ctx, KUIJS__ARG(2));
    if (name != NULL) kui_set_attr(kuijs__of(ctx)->ui, kuijs__el(ctx, KUIJS__ARG(0)), name, value);
    kuijs__unstr(ctx, name);
    kuijs__unstr(ctx, value);
    return JS_UNDEFINED;
}

// (a painter by name: JS's gone)
static kui_result kuijs__set_paint(kui * const ui, const kui_el el, const char * const name)
{
    kui_set_painter(ui, el, NULL, NULL);
    return kui_set_attr(ui, el, "paint", name);
}

static kuijs__canvas * kuijs__canvas_of(kuijs * const js, const kui_el el)
{
    for (size_t i = 0; i < js->canvases_n; i++) if (js->canvases[i].el == el) return &js->canvases[i];
    return NULL;
}

// a canvas JS paints: its recording drawn, its hit ids its own; the points
// of the events it was painted with probed (as the target's pixels, through
// the transform it's drawn with)
static void kuijs__js_paint(kui * ui, kui_el el, float width, float height, void * userdata)
{
    (void)ui, (void)width, (void)height;
    kuijs * const js = (kuijs *)userdata;
    kuijs__canvas * const c = kuijs__canvas_of(js, el);
    if (c == NULL) return;
    kvgjs_replay_hits(&c->drawn, c->hit_base);
    // (the pointer over it, and nothing probed where it is: probed there
    // too, as what's under it may have changed)
    const kvg_bool hover = c->hovered && c->probing_n == 0 && kvgjs_recording_hits(&c->drawn);
    kvg_transform t;
    if ((c->probing_n == 0 && !hover) || kvg_get_transform(&t) != kvg_ok) return;
    if (hover && kuijs__grow((void **)&c->probing, &c->probing_cap, 1, sizeof(kuijs__event)))
    {
        c->probing[c->probing_n++] = (kuijs__event){ KUIJS__HOVER, c->hover_at.x, c->hover_at.y, 0.0f, 0.0f, 0, 0 };
    }
    // (the latest, as many as fit)
    const size_t room = KVG_MAX_HIT_PROBES - js->probes_n;
    for (size_t i = c->probing_n > room ? c->probing_n - room : 0; i < c->probing_n; i++)
    {
        struct kuijs__probe * const p = &js->probes[js->probes_n++];
        float x = c->probing[i].x, y = c->probing[i].y;
        kvg_transform_apply_xy(&t, &x, &y);
        js->probe_ids = js->probe_ids + 1u == 0u ? 1u : js->probe_ids + 1u;
        *p = (struct kuijs__probe){ .probe = { .id = js->probe_ids, .point = { x, y }, .slop = 1.0f }, .el = el, .event = c->probing[i] };
    }
    c->probing_n = 0;
    kvg_hit_probe probes[KVG_MAX_HIT_PROBES];
    for (size_t i = 0; i < js->probes_n; i++) probes[i] = js->probes[i].probe;
    kvg_set_hit_probes(probes, js->probes_n);
}

// the pointer's events on a canvas (or its children), in its content box's
// space, for its painter
static void kuijs__canvas_listen(kui * ui, kui_el el, const layz_event * event, void * userdata)
{
    kuijs__canvas * const c = kuijs__canvas_of((kuijs *)userdata, el);
    switch (event->kind)
    {
    case layz_event_press: case layz_event_release: case layz_event_click: case layz_event_tap: case layz_event_long_press:
    case layz_event_drag: case layz_event_scroll: case layz_event_enter: case layz_event_leave: case layz_event_cancel:
        break;
    default:
        return;
    }
    if (c == NULL || !kuijs__grow((void **)&c->events, &c->events_cap, c->events_n + 1, sizeof(kuijs__event))) return;
    float x, y;
    kui_paint_box(ui, el, &x, &y, NULL, NULL);
    c->events[c->events_n++] = (kuijs__event){
        (int)event->kind, event->position.x - x, event->position.y - y, event->delta.x, event->delta.y, (int)event->button, (int)event->clicks,
    };
}

static JSValue kuijs__n_set_js_paint(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    kuijs * const js = kuijs__of(ctx);
    const kui_el el = kuijs__el(ctx, KUIJS__ARG(0));
    kuijs__canvas * c = kuijs__canvas_of(js, el);
    if (c == NULL)
    {
        if (js->canvases_n == js->canvases_cap)
        {
            const size_t cap = js->canvases_cap > 0 ? 2 * js->canvases_cap : 8;
            kuijs__canvas * const grown = (kuijs__canvas *)realloc(js->canvases, cap * sizeof(kuijs__canvas));
            if (grown == NULL) return JS_ThrowOutOfMemory(ctx);
            js->canvases = grown;
            js->canvases_cap = cap;
        }
        c = &js->canvases[js->canvases_n++];
        memset(c, 0, sizeof(*c));
        c->el = el;
        // (a base no other canvas has)
        for (;;)
        {
            js->hit_bases = js->hit_bases % 65535u + 1u;
            size_t i = 0;
            while (i + 1 < js->canvases_n && js->canvases[i].hit_base != js->hit_bases) i++;
            if (i + 1 >= js->canvases_n) break;
        }
        c->hit_base = js->hit_bases;
    }
    c->frame = js->frames;
    kui_set_attr(js->ui, el, "paint", NULL);
    kui_set_painter(js->ui, el, kuijs__js_paint, js);
    kui_listen(js->ui, el, kuijs__canvas_listen, js);
    return JS_UNDEFINED;
}

// a kept component's canvas: painted this frame, as its render had it
static JSValue kuijs__n_paint_keep(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs * const js = kuijs__of(ctx);
    kuijs__canvas * const c = kuijs__canvas_of(js, kuijs__el(ctx, KUIJS__ARG(0)));
    if (c == NULL) return kuijs__n_set_js_paint(ctx, self, argc, argv);
    c->frame = js->frames;
    return JS_UNDEFINED;
}

static JSValue kuijs__n_paint_size(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    float w, h;
    kui_paint_box(kuijs__of(ctx)->ui, kuijs__el(ctx, KUIJS__ARG(0)), NULL, NULL, &w, &h);
    JSValue a = JS_NewArray(ctx);
    JS_SetPropertyUint32(ctx, a, 0, JS_NewFloat64(ctx, w));
    JS_SetPropertyUint32(ctx, a, 1, JS_NewFloat64(ctx, h));
    return a;
}

// koivg's calls recorded for a canvas, from paintBegin to paintEnd: drawn
// again (kui_repaint) only if they changed
static JSValue kuijs__n_paint_begin(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    kuijs * const js = kuijs__of(ctx);
    kuijs__canvas * const c = kuijs__canvas_of(js, kuijs__el(ctx, KUIJS__ARG(0)));
    kvgjs_record(js->kvg, c != NULL ? &c->next : NULL);
    return JS_NewBool(ctx, c != NULL);
}

// (its events probed, if it has draws to hit: drawn again for it)
static JSValue kuijs__n_paint_end(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    kuijs * const js = kuijs__of(ctx);
    kvgjs_record(js->kvg, NULL);
    kuijs__canvas * const c = kuijs__canvas_of(js, kuijs__el(ctx, KUIJS__ARG(0)));
    if (c == NULL) return JS_UNDEFINED;
    if (!kvgjs_recording_equal(&c->drawn, &c->next))
    {
        const kvgjs_recording t = c->drawn;
        c->drawn = c->next;
        c->next = t;
        kui_repaint(js->ui, c->el);
    }
    // (events to probe, and draws to hit: drawn, to be hit tested)
    if (c->probing_n > 0 && kvgjs_recording_hits(&c->drawn)) kui_repaint(js->ui, c->el);
    else c->probing_n = 0;
    return JS_UNDEFINED;
}

static const char * const kuijs__event_names[] = {
    "press", "release", "click", "scroll", "enter", "leave", "tap", "longpress", "cancel", "drag",
};

static JSValue kuijs__event_value(JSContext * const ctx, const kuijs__event * const e)
{
    JSValue o = JS_NewObject(ctx);
    const size_t names = sizeof(kuijs__event_names) / sizeof(kuijs__event_names[0]);
    JS_SetPropertyStr(ctx, o, "type", JS_NewString(ctx, e->kind >= 0 && (size_t)e->kind < names ? kuijs__event_names[e->kind] : "move"));
    JS_SetPropertyStr(ctx, o, "x", JS_NewFloat64(ctx, e->x));
    JS_SetPropertyStr(ctx, o, "y", JS_NewFloat64(ctx, e->y));
    JS_SetPropertyStr(ctx, o, "dx", JS_NewFloat64(ctx, e->dx));
    JS_SetPropertyStr(ctx, o, "dy", JS_NewFloat64(ctx, e->dy));
    JS_SetPropertyStr(ctx, o, "button", JS_NewInt32(ctx, e->button));
    JS_SetPropertyStr(ctx, o, "clicks", JS_NewInt32(ctx, e->clicks));
    return o;
}

// a canvas's events since it was painted (taken: probed as it's drawn;
// scrolls, enters and leaves aren't)
static JSValue kuijs__n_paint_events(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    kuijs__canvas * const c = kuijs__canvas_of(kuijs__of(ctx), kuijs__el(ctx, KUIJS__ARG(0)));
    JSValue a = JS_NewArray(ctx);
    if (c == NULL) return a;
    c->probing_n = 0;
    for (size_t i = 0; i < c->events_n; i++)
    {
        const kuijs__event * const e = &c->events[i];
        JS_SetPropertyUint32(ctx, a, (uint32_t)i, kuijs__event_value(ctx, e));
        const int pointed = e->kind != layz_event_scroll && e->kind != layz_event_enter && e->kind != layz_event_leave;
        if (pointed && kuijs__grow((void **)&c->probing, &c->probing_cap, c->probing_n + 1, sizeof(kuijs__event))) c->probing[c->probing_n++] = *e;
    }
    c->events_n = 0;
    return a;
}

static JSValue kuijs__color_array(JSContext * ctx, kvg_color c);

// a canvas's hits found (taken): { event, id (its top hit's, null none),
// color (its paint's there), hits: [{ id, distance, color }] }
static JSValue kuijs__n_paint_hits(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    kuijs__canvas * const c = kuijs__canvas_of(kuijs__of(ctx), kuijs__el(ctx, KUIJS__ARG(0)));
    JSValue a = JS_NewArray(ctx);
    if (c == NULL) return a;
    for (size_t i = 0; i < c->hits_n; i++)
    {
        const struct kuijs__hit * const h = &c->hits[i];
        JSValue o = JS_NewObject(ctx);
        JS_SetPropertyStr(ctx, o, "event", kuijs__event_value(ctx, &h->event));
        JS_SetPropertyStr(ctx, o, "id", h->n > 0 ? JS_NewUint32(ctx, h->ids[0]) : JS_NULL);
        JS_SetPropertyStr(ctx, o, "color", h->n > 0 ? kuijs__color_array(ctx, h->colors[0]) : JS_NULL);
        JSValue hits = JS_NewArray(ctx);
        for (kvg_u32 k = 0; k < h->n; k++)
        {
            JSValue one = JS_NewObject(ctx);
            JS_SetPropertyStr(ctx, one, "id", JS_NewUint32(ctx, h->ids[k]));
            JS_SetPropertyStr(ctx, one, "distance", JS_NewFloat64(ctx, h->distances[k]));
            JS_SetPropertyStr(ctx, one, "color", kuijs__color_array(ctx, h->colors[k]));
            JS_SetPropertyUint32(ctx, hits, k, one);
        }
        JS_SetPropertyStr(ctx, o, "hits", hits);
        JS_SetPropertyUint32(ctx, a, (uint32_t)i, o);
    }
    c->hits_n = 0;
    return a;
}

// its style, computed (kui_get_computed's)
static JSValue kuijs__color_array(JSContext * const ctx, const kvg_color c)
{
    JSValue a = JS_NewArray(ctx);
    for (uint32_t i = 0; i < 4; i++) JS_SetPropertyUint32(ctx, a, i, JS_NewFloat64(ctx, c.c[i]));
    return a;
}

static JSValue kuijs__n_paint_style(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    kui_computed s;
    if (!kui_get_computed(kuijs__of(ctx)->ui, kuijs__el(ctx, KUIJS__ARG(0)), &s)) return JS_NULL;
    JSValue o = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, o, "color", kuijs__color_array(ctx, s.color));
    JS_SetPropertyStr(ctx, o, "background", kuijs__color_array(ctx, s.background));
    JS_SetPropertyStr(ctx, o, "borderColor", kuijs__color_array(ctx, s.border_color));
    JS_SetPropertyStr(ctx, o, "borderWidth", JS_NewFloat64(ctx, s.border_width));
    JSValue radii = JS_NewArray(ctx);
    for (uint32_t i = 0; i < 4; i++) JS_SetPropertyUint32(ctx, radii, i, JS_NewFloat64(ctx, s.radii[i]));
    JS_SetPropertyStr(ctx, o, "borderRadius", radii);
    JS_SetPropertyStr(ctx, o, "fontSize", JS_NewFloat64(ctx, s.font_size));
    JS_SetPropertyStr(ctx, o, "fontWeight", JS_NewFloat64(ctx, s.font_weight));
    JS_SetPropertyStr(ctx, o, "fontFamily", s.font_family != NULL ? JS_NewString(ctx, s.font_family) : JS_NULL);
    JS_SetPropertyStr(ctx, o, "opacity", JS_NewFloat64(ctx, s.opacity));
    JS_SetPropertyStr(ctx, o, "hover", JS_NewBool(ctx, s.hover));
    JS_SetPropertyStr(ctx, o, "active", JS_NewBool(ctx, s.active));
    JS_SetPropertyStr(ctx, o, "focus", JS_NewBool(ctx, s.focus));
    JS_SetPropertyStr(ctx, o, "disabled", JS_NewBool(ctx, s.disabled));
    return o;
}

// a CSS color, as koivg's module's ([r, g, b, a], linear; null: not one)
static JSValue kuijs__n_time(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self, (void)argc, (void)argv;
    return JS_NewFloat64(ctx, kui_get_clock(kuijs__of(ctx)->ui));
}

static JSValue kuijs__n_color(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    const char * const s = kuijs__str(ctx, KUIJS__ARG(0));
    kvg_color c;
    const kvg_bool ok = kui_parse_color(kuijs__of(ctx)->ui, s, &c);
    kuijs__unstr(ctx, s);
    if (!ok) return JS_NULL;
    JSValue a = JS_NewArray(ctx);
    for (uint32_t i = 0; i < 4; i++) JS_SetPropertyUint32(ctx, a, i, JS_NewFloat64(ctx, c.c[i]));
    return a;
}
static JSValue kuijs__n_set_paint(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv) { (void)self; return kuijs__n_set_string(ctx, argc, argv, kuijs__set_paint); }
static JSValue kuijs__n_set_data(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv) { (void)self; return kuijs__n_set_string(ctx, argc, argv, kui_set_data); }

static JSValue kuijs__n_get_value(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    return JS_NewString(ctx, kui_get_value(kuijs__of(ctx)->ui, kuijs__el(ctx, KUIJS__ARG(0))));
}

static JSValue kuijs__n_changed(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    return JS_NewBool(ctx, kui_changed(kuijs__of(ctx)->ui, kuijs__el(ctx, KUIJS__ARG(0))));
}

static JSValue kuijs__n_submitted(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    return JS_NewBool(ctx, kui_submitted(kuijs__of(ctx)->ui, kuijs__el(ctx, KUIJS__ARG(0))));
}

static JSValue kuijs__n_focus(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    kui_focus(kuijs__of(ctx)->ui, kuijs__el(ctx, KUIJS__ARG(0)));
    return JS_UNDEFINED;
}

static JSValue kuijs__n_focused(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    return JS_NewBool(ctx, kui_focused(kuijs__of(ctx)->ui, kuijs__el(ctx, KUIJS__ARG(0))));
}

static JSValue kuijs__n_set_disabled(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    kui_set_disabled(kuijs__of(ctx)->ui, kuijs__el(ctx, KUIJS__ARG(0)), JS_ToBool(ctx, KUIJS__ARG(1)) ? kvg_true : kvg_false);
    return JS_UNDEFINED;
}

static JSValue kuijs__n_set_wheel(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    kui_set_wheel(kuijs__of(ctx)->ui, kuijs__el(ctx, KUIJS__ARG(0)), JS_ToBool(ctx, KUIJS__ARG(1)) ? kvg_true : kvg_false);
    return JS_UNDEFINED;
}

// N.wheeled(el): kui_wheeled's [dx, dy], or null
static JSValue kuijs__n_wheeled(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    layz_point d;
    if (!kui_wheeled(kuijs__of(ctx)->ui, kuijs__el(ctx, KUIJS__ARG(0)), &d)) return JS_NULL;
    JSValue a = JS_NewArray(ctx);
    JS_SetPropertyUint32(ctx, a, 0, JS_NewFloat64(ctx, d.x));
    JS_SetPropertyUint32(ctx, a, 1, JS_NewFloat64(ctx, d.y));
    return a;
}

static JSValue kuijs__n_set_draggable(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    kui_set_draggable(kuijs__of(ctx)->ui, kuijs__el(ctx, KUIJS__ARG(0)), JS_ToBool(ctx, KUIJS__ARG(1)) ? kvg_true : kvg_false);
    return JS_UNDEFINED;
}

// N.setSizeClasses(el, spec): kui_set_size_classes
static JSValue kuijs__n_set_size_classes(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    const char * const spec = kuijs__str(ctx, KUIJS__ARG(1));
    (void)kui_set_size_classes(kuijs__of(ctx)->ui, kuijs__el(ctx, KUIJS__ARG(0)), spec);
    kuijs__unstr(ctx, spec);
    return JS_UNDEFINED;
}

static JSValue kuijs__n_clicked(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    return JS_NewInt32(ctx, kui_clicked(kuijs__of(ctx)->ui, kuijs__el(ctx, KUIJS__ARG(0))));
}

static JSValue kuijs__n_happened(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    return JS_NewUint32(ctx, kui_happened(kuijs__of(ctx)->ui, kuijs__el(ctx, KUIJS__ARG(0))));
}

// N.pressed(key, mods): kui_pressed's
static JSValue kuijs__n_pressed(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    uint32_t key = 0, mods = 0;
    JS_ToUint32(ctx, &key, KUIJS__ARG(0));
    JS_ToUint32(ctx, &mods, KUIJS__ARG(1));
    return JS_NewUint32(ctx, kui_pressed(kuijs__of(ctx)->ui, key, mods));
}

// N.keys(el): kui_keys_in's ([key, mods, codepoint, typing, repeat] each;
// el 0: all)
static JSValue kuijs__n_keys(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    kui * const ui = kuijs__of(ctx)->ui;
    kui_key_event got[32];
    const kvg_u32 n = kui_keys_in(ui, kuijs__el(ctx, KUIJS__ARG(0)), got, 32u);
    JSValue a = JS_NewArray(ctx);
    for (kvg_u32 i = 0; i < n && i < 32u; i++)
    {
        JSValue k = JS_NewArray(ctx);
        JS_SetPropertyUint32(ctx, k, 0, JS_NewUint32(ctx, got[i].key.key));
        JS_SetPropertyUint32(ctx, k, 1, JS_NewUint32(ctx, got[i].key.mods));
        JS_SetPropertyUint32(ctx, k, 2, JS_NewUint32(ctx, got[i].key.codepoint));
        JS_SetPropertyUint32(ctx, k, 3, JS_NewBool(ctx, got[i].typing));
        JS_SetPropertyUint32(ctx, k, 4, JS_NewBool(ctx, got[i].key.action == layz_key_repeat));
        JS_SetPropertyUint32(ctx, a, i, k);
    }
    return a;
}

// N.mods(): kui_mods'
static JSValue kuijs__n_mods(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self, (void)argc, (void)argv;
    return JS_NewUint32(ctx, kui_mods(kuijs__of(ctx)->ui));
}

static JSValue kuijs__n_dragged(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    layz_point d;
    if (!kui_dragged(kuijs__of(ctx)->ui, kuijs__el(ctx, KUIJS__ARG(0)), &d)) return JS_NULL;
    JSValue a = JS_NewArray(ctx);
    JS_SetPropertyUint32(ctx, a, 0, JS_NewFloat64(ctx, d.x));
    JS_SetPropertyUint32(ctx, a, 1, JS_NewFloat64(ctx, d.y));
    return a;
}

static JSValue kuijs__n_bounds(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    const layz_bounds b = kui_bounds(kuijs__of(ctx)->ui, kuijs__el(ctx, KUIJS__ARG(0)));
    JSValue o = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, o, "x", JS_NewFloat64(ctx, b.min.x));
    JS_SetPropertyStr(ctx, o, "y", JS_NewFloat64(ctx, b.min.y));
    JS_SetPropertyStr(ctx, o, "width", JS_NewFloat64(ctx, b.max.x - b.min.x));
    JS_SetPropertyStr(ctx, o, "height", JS_NewFloat64(ctx, b.max.y - b.min.y));
    return o;
}

// a component's instance: kui's (its state the id the runtime keeps its
// hooks by)
static JSValue kuijs__n_component_begin(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    kuijs * const js = kuijs__of(ctx);
    const char * const name = kuijs__str(ctx, KUIJS__ARG(0));
    kvg_u64 key = 0;
    JSValueConst k = KUIJS__ARG(1);
    if (JS_IsNumber(k))
    {
        double d = 0;
        JS_ToFloat64(ctx, &d, k);
        key = (kvg_u64)(int64_t)d * 0x9e3779b97f4a7c15ull + 1u;
    }
    else if (JS_IsString(k))
    {
        const char * const s = JS_ToCString(ctx, k);
        key = kui_hash(s);
        kuijs__unstr(ctx, s);
    }
    kvg_bool fresh = kvg_false;
    unsigned * const id = (unsigned *)kui_component_begin(js->ui, name != NULL ? name : "component", key, sizeof(unsigned), &fresh);
    kuijs__unstr(ctx, name);
    if (id == NULL) return JS_ThrowInternalError(ctx, "kui: no room for a component");
    if (fresh) *id = ++js->ids;
    return JS_NewUint32(ctx, *id);
}

/* ---- files ---- */

// a file loaded: its number (its name kept, once)
static unsigned kuijs__file_id(kuijs * const js, const char * const name)
{
    for (unsigned i = 0; i < js->files_n; i++) if (strcmp(js->files[i], name) == 0) return i;
    if (js->files_n == js->files_cap)
    {
        const unsigned cap = js->files_cap > 0 ? js->files_cap * 2u : 8u;
        char ** const files = (char **)realloc(js->files, cap * sizeof(char *));
        if (files == NULL) abort();
        js->files = files;
        js->files_cap = cap;
    }
    const size_t n = strlen(name) + 1u;
    char * const copy = (char *)malloc(n);
    if (copy == NULL) abort();
    memcpy(copy, name, n);
    js->files[js->files_n] = copy;
    return js->files_n++;
}

KUIJS_EXPORT const char * kuijs_file(const kuijs * const js, const unsigned i)
{
    return js != NULL && i < js->files_n ? js->files[i] : NULL;
}


static JSValue kuijs__n_component_end(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self, (void)argc, (void)argv;
    kui_component_end(kuijs__of(ctx)->ui);
    return JS_UNDEFINED;
}

// whether components are kept (kui_component_keep) when their render
// can't have changed: KUIJS_RENDER_ALL=1 in the environment renders every
// one every frame (to compare, or to find a render that reads what kuijs
// doesn't track)
static JSValue kuijs__n_keeping(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self, (void)argc, (void)argv;
#ifndef KVG_NO_CRT
    const char * const all = getenv("KUIJS_RENDER_ALL");
    if (all != NULL && all[0] != '\0' && all[0] != '0') return JS_FALSE;
#endif
    return JS_TRUE;
}

// the layout editor's calls so far (kuijs's untracked)
static JSValue kuijs__n_untracked(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self, (void)argc, (void)argv;
    return JS_NewUint32(ctx, kuijs__of(ctx)->untracked);
}

// the component begun's elements kept as last built (kui_component_keep)
static JSValue kuijs__n_component_keep(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self, (void)argc, (void)argv;
    return JS_NewBool(ctx, kui_component_keep(kuijs__of(ctx)->ui));
}

#ifdef KUIJS_CLOSURES
// (tools/kuijs/quickjs_kuijs.c's, built with quickjs.c)
JSValue kuijs_closures_compare(JSContext * ctx, JSValueConst a, JSValueConst b);
#endif

// two functions as renders go: true the same, false not, or their captures
// that differ ([a's, b's, ...]); without KUIJS_CLOSURES only the same one
// is the same
static JSValue kuijs__n_same_closure(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
#ifdef KUIJS_CLOSURES
    return kuijs_closures_compare(ctx, KUIJS__ARG(0), KUIJS__ARG(1));
#else
    return JS_NewBool(ctx, JS_IsStrictEqual(ctx, KUIJS__ARG(0), KUIJS__ARG(1)));
#endif
}

static JSValue kuijs__n_add_rules(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    const char * const css = kuijs__str(ctx, KUIJS__ARG(0));
    const kui_result r = kui_add_rules(kuijs__of(ctx)->ui, css);
    kuijs__unstr(ctx, css);
    return JS_NewBool(ctx, r == kui_ok);
}

static JSValue kuijs__n_animating(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self, (void)argc, (void)argv;
    return JS_NewUint32(ctx, kui_animating(kuijs__of(ctx)->ui));
}

/* ---- the host's state ---- */

static kuijs__binding * kuijs__binding_at(kuijs * const js, JSContext * const ctx, JSValueConst v)
{
    int32_t i = -1;
    JS_ToInt32(ctx, &i, v);
    return i >= 0 && (size_t)i < js->bindings_n ? &js->bindings[i] : NULL;
}

static JSValue kuijs__n_host_index(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    kuijs * const js = kuijs__of(ctx);
    const char * const name = kuijs__str(ctx, KUIJS__ARG(0));
    int index = -1;
    for (size_t i = 0; name != NULL && i < js->bindings_n; i++) if (strcmp(js->bindings[i].name, name) == 0) index = (int)i;
    kuijs__unstr(ctx, name);
    return JS_NewInt32(ctx, index);
}

static JSValue kuijs__n_host_fields(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    const kuijs__binding * const b = kuijs__binding_at(kuijs__of(ctx), ctx, KUIJS__ARG(0));
    JSValue out = JS_NewArray(ctx);
    for (size_t i = 0; b != NULL && i < b->fields_n; i++) JS_SetPropertyUint32(ctx, out, (uint32_t)i, JS_NewString(ctx, b->fields[i].name));
    return out;
}

static JSValue kuijs__n_host_read(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    const kuijs__binding * const b = kuijs__binding_at(kuijs__of(ctx), ctx, KUIJS__ARG(0));
    int32_t i = -1;
    JS_ToInt32(ctx, &i, KUIJS__ARG(1));
    if (b == NULL || i < 0 || (size_t)i >= b->fields_n) return JS_UNDEFINED;
    const kuijs_field * const f = &b->fields[i];
    const unsigned char * const p = b->state + f->offset;
    switch (f->type)
    {
        case KUIJS_BOOL:
        {
            int on = 0;
            for (size_t k = 0; k < f->size; k++) on = on || p[k] != 0;
            return JS_NewBool(ctx, on);
        }
        case KUIJS_INT:
        {
            int64_t v = 0;
            if (f->size == 1) v = *(const int8_t *)p;
            else if (f->size == 2) { int16_t x; memcpy(&x, p, 2); v = x; }
            else if (f->size == 4) { int32_t x; memcpy(&x, p, 4); v = x; }
            else if (f->size == 8) memcpy(&v, p, 8);
            return JS_NewFloat64(ctx, (double)v);
        }
        case KUIJS_UINT:
        {
            uint64_t v = 0;
            if (f->size == 1) v = *p;
            else if (f->size == 2) { uint16_t x; memcpy(&x, p, 2); v = x; }
            else if (f->size == 4) { uint32_t x; memcpy(&x, p, 4); v = x; }
            else if (f->size == 8) memcpy(&v, p, 8);
            return JS_NewFloat64(ctx, (double)v);
        }
        case KUIJS_FLOAT:
        {
            if (f->size == 4) { float x; memcpy(&x, p, 4); return JS_NewFloat64(ctx, x); }
            double x = 0.0;
            if (f->size == 8) memcpy(&x, p, 8);
            return JS_NewFloat64(ctx, x);
        }
        case KUIJS_STRING:
        {
            size_t n = 0;
            while (n < f->size && p[n] != 0) n++;
            return JS_NewStringLen(ctx, (const char *)p, n);
        }
        default: return JS_UNDEFINED;
    }
}

static JSValue kuijs__n_host_write(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    kuijs__binding * const b = kuijs__binding_at(kuijs__of(ctx), ctx, KUIJS__ARG(0));
    int32_t i = -1;
    JS_ToInt32(ctx, &i, KUIJS__ARG(1));
    if (b == NULL || i < 0 || (size_t)i >= b->fields_n) return JS_ThrowRangeError(ctx, "kuijs: no such host field");
    const kuijs_field * const f = &b->fields[i];
    JSValueConst v = KUIJS__ARG(2);
    unsigned char next[64];
    unsigned char * const p = b->state + f->offset;
    if (f->type == KUIJS_STRING)
    {
        if (f->size == 0) return JS_UNDEFINED;
        size_t n = 0;
        const char * const s = JS_ToCStringLen(ctx, &n, v);
        if (s == NULL) return JS_EXCEPTION;
        // (cut at a codepoint, to fit with its NUL)
        if (n > f->size - 1u)
        {
            n = f->size - 1u;
            while (n > 0 && ((unsigned char)s[n] & 0xc0u) == 0x80u) n--;
        }
        const int same = strncmp((const char *)p, s, f->size) == 0;
        if (!same)
        {
            memcpy(p, s, n);
            memset(p + n, 0, f->size - n);
            b->changed |= 1ull << i;
        }
        JS_FreeCString(ctx, s);
        return JS_UNDEFINED;
    }
    if (f->size > sizeof(next)) return JS_ThrowRangeError(ctx, "kuijs: a host field too big");
    double d = 0.0;
    if (f->type == KUIJS_BOOL) d = JS_ToBool(ctx, v) ? 1.0 : 0.0;
    else if (JS_ToFloat64(ctx, &d, v) != 0) return JS_EXCEPTION;
    memset(next, 0, sizeof(next));
    if (f->type == KUIJS_FLOAT)
    {
        if (f->size == 4) { const float x = (float)d; memcpy(next, &x, 4); }
        else if (f->size == 8) memcpy(next, &d, 8);
    }
    else if (f->type == KUIJS_BOOL) next[0] = d != 0.0 ? 1u : 0u;
    else
    {
        // (integers: truncated; out of range wraps, as C's casts)
        const int64_t s = d != d ? 0 : d >= 9.2e18 ? INT64_MAX : d <= -9.2e18 ? INT64_MIN : (int64_t)d;
        const uint64_t u = f->type == KUIJS_UINT && d >= 9.2e18 ? (uint64_t)d : (uint64_t)s;
        if (f->size == 1) { const uint8_t x = (uint8_t)u; memcpy(next, &x, 1); }
        else if (f->size == 2) { const uint16_t x = (uint16_t)u; memcpy(next, &x, 2); }
        else if (f->size == 4) { const uint32_t x = (uint32_t)u; memcpy(next, &x, 4); }
        else if (f->size == 8) memcpy(next, &u, 8);
    }
    if (memcmp(p, next, f->size) != 0)
    {
        memcpy(p, next, f->size);
        b->changed |= 1ull << i;
    }
    return JS_UNDEFINED;
}

/* ---- layout files (.kui.jsx: kuilayout.h) ---- */

// (a string in a document's memory)
static char * kuijs__layout_strdup(const kuilayout_doc * const doc, const char * const s, const size_t n)
{
    char * const out = (char *)mems_allocator_alloc(&doc->allocator, 1u, n + 1u);
    if (out == NULL) return NULL;
    memcpy(out, s, n);
    out[n] = '\0';
    return out;
}

// (a JS value as a layout's value, in doc's memory: functions and
// undefined none)
static void kuijs__to_layout(JSContext * const ctx, JSValueConst v, const kuilayout_doc * const doc, kuilayout_value * const out,
    const int depth)
{
    memset(out, 0, sizeof(*out));
    if (depth > 32 || JS_IsUndefined(v) || JS_IsFunction(ctx, v)) return;
    if (JS_IsNull(v)) { out->kind = kuilayout_null; return; }
    if (JS_IsBool(v)) { *out = kuilayout_bool_value(JS_ToBool(ctx, v)); return; }
    if (JS_IsNumber(v))
    {
        double d = 0.0;
        JS_ToFloat64(ctx, &d, v);
        *out = kuilayout_number_value(d);
        return;
    }
    if (JS_IsString(v))
    {
        size_t n = 0;
        const char * const s = JS_ToCStringLen(ctx, &n, v);
        if (s == NULL) return;
        out->text = kuijs__layout_strdup(doc, s, n);
        JS_FreeCString(ctx, s);
        if (out->text != NULL) out->kind = kuilayout_string;
        return;
    }
    if (!JS_IsObject(v)) return;
    const int array = JS_IsArray(v);
    uint32_t n = 0, names_n = 0;
    JSPropertyEnum * names = NULL;
    if (array)
    {
        int64_t len = 0;
        if (JS_GetLength(ctx, v, &len) < 0) { JS_FreeValue(ctx, JS_GetException(ctx)); return; }
        n = (uint32_t)(len > 0 ? len : 0);
    }
    else if (JS_GetOwnPropertyNames(ctx, &names, &names_n, v, JS_GPN_STRING_MASK | JS_GPN_ENUM_ONLY) < 0)
    {
        JS_FreeValue(ctx, JS_GetException(ctx));
        return;
    }
    else n = names_n;
    out->kind = array ? kuilayout_array : kuilayout_object;
    if (n > 0u)
    {
        out->items = (kuilayout_value *)mems_allocator_alloc(&doc->allocator, MEMS_ALIGN_DEFAULT, sizeof(kuilayout_value) * n);
        if (!array) out->keys = (char **)mems_allocator_alloc(&doc->allocator, MEMS_ALIGN_DEFAULT, sizeof(char *) * n);
    }
    if (n > 0u && (out->items == NULL || (!array && out->keys == NULL)))
    {
        n = 0;
        out->kind = kuilayout_none;
    }
    for (uint32_t i = 0; i < n; i++)
    {
        JSValue item;
        if (array) item = JS_GetPropertyUint32(ctx, v, i);
        else
        {
            const char * const key = JS_AtomToCString(ctx, names[i].atom);
            out->keys[out->n] = key != NULL ? kuijs__layout_strdup(doc, key, strlen(key)) : NULL;
            if (key != NULL) JS_FreeCString(ctx, key);
            item = JS_GetProperty(ctx, v, names[i].atom);
        }
        kuijs__to_layout(ctx, item, doc, &out->items[out->n], depth + 1);
        JS_FreeValue(ctx, item);
        // (an object's functions and children left out)
        if (!array && (out->keys[out->n] == NULL || out->items[out->n].kind == kuilayout_none || strcmp(out->keys[out->n], "children") == 0))
        {
            kuilayout_value_free((kuilayout_doc *)doc, &out->items[out->n]);
            if (out->keys[out->n] != NULL) mems_allocator_free(&doc->allocator, out->keys[out->n]);
            continue;
        }
        out->n++;
    }
    if (names != NULL) JS_FreePropertyEnum(ctx, names, names_n);
}

// (a layout's value as JS's)
static JSValue kuijs__from_layout(JSContext * const ctx, const kuilayout_value * const v)
{
    switch (v->kind)
    {
        case kuilayout_null: return JS_NULL;
        case kuilayout_bool: return JS_NewBool(ctx, v->boolean != 0);
        case kuilayout_number: return JS_NewFloat64(ctx, v->number);
        case kuilayout_string: return JS_NewString(ctx, v->text);
        case kuilayout_array:
        {
            JSValue a = JS_NewArray(ctx);
            for (unsigned i = 0; i < v->n; i++) JS_SetPropertyUint32(ctx, a, i, kuijs__from_layout(ctx, &v->items[i]));
            return a;
        }
        case kuilayout_object:
        {
            JSValue o = JS_NewObject(ctx);
            for (unsigned i = 0; i < v->n; i++) JS_SetPropertyStr(ctx, o, v->keys[i], kuijs__from_layout(ctx, &v->items[i]));
            return o;
        }
        default: return JS_UNDEFINED;
    }
}

// (a layout file's document by its path: read and parsed, again when again
// is set (the module loaded again); its index, or -1 with an error thrown)
static int kuijs__layout_load(kuijs * const js, JSContext * const ctx, const char * const file, const int again, const int watch)
{
    size_t at = 0;
    while (at < js->layouts_n && strcmp(js->layouts[at].file, file) != 0) at++;
    if (at < js->layouts_n && !again) return (int)at;
    size_t len = 0;
    char * const text = kuijs__read(js, file, &len);
    if (text == NULL)
    {
        JS_ThrowReferenceError(ctx, "can't load layout '%s'", file);
        return -1;
    }
    if (watch) (void)kuijs__file_id(js, file);
    kuilayout_doc * doc = NULL;
    kuilayout_problem problem;
    memset(&problem, 0, sizeof(problem));
    kuilayout_result r = kuilayout_doc_init_alloc(&doc, &mems_system_allocator);
    if (r == kuilayout_ok) r = kuilayout_parse(doc, text, len, &problem);
    free(text);
    if (r != kuilayout_ok)
    {
        kuilayout_doc_deinit_alloc(doc, &mems_system_allocator);
        if (r == kuilayout_alloc) JS_ThrowOutOfMemory(ctx);
        else JS_ThrowSyntaxError(ctx, "%s:%u:%u: %s", file, problem.line, problem.column, problem.message);
        return -1;
    }
    if (at < js->layouts_n)
    {
        kuilayout_doc_deinit_alloc(js->layouts[at].doc, &mems_system_allocator);
        js->layouts[at].doc = doc;
        return (int)at;
    }
    char * const name = strdup(file);
    if (js->layouts_n == js->layouts_cap)
    {
        const size_t cap = js->layouts_cap > 0u ? js->layouts_cap * 2u : 4u;
        struct kuijs__layout * const grown = (struct kuijs__layout *)realloc(js->layouts, cap * sizeof(*grown));
        if (grown != NULL) js->layouts = grown, js->layouts_cap = cap;
    }
    if (name == NULL || js->layouts_n == js->layouts_cap)
    {
        free(name);
        kuilayout_doc_deinit_alloc(doc, &mems_system_allocator);
        JS_ThrowOutOfMemory(ctx);
        return -1;
    }
    js->layouts[js->layouts_n].file = name;
    js->layouts[js->layouts_n].doc = doc;
    return (int)js->layouts_n++;
}

// (a layout file as a module: each component an export, __layout's)
static JSModuleDef * kuijs__layout_module(JSContext * const ctx, const char * const name)
{
    kuijs * const js = kuijs__of(ctx);
    const int at = kuijs__layout_load(js, ctx, name, 1, 1);
    if (at < 0) return NULL;
    const kuilayout_doc * const doc = js->layouts[at].doc;
    size_t cap = 64u;
    for (unsigned i = 0; i < doc->components_n; i++) cap += 2u * strlen(doc->components[i]->name) + 64u;
    char * const source = (char *)malloc(cap);
    if (source == NULL)
    {
        JS_ThrowOutOfMemory(ctx);
        return NULL;
    }
    size_t n = (size_t)snprintf(source, cap, "import { __layout } from \"kui\";\n");
    for (unsigned i = 0; i < doc->components_n; i++)
        n += (size_t)snprintf(source + n, cap - n, "export const %s = __layout(%d, \"%s\");\n", doc->components[i]->name, at,
            doc->components[i]->name);
    JSValue v = JS_Eval(ctx, source, n, name, JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY);
    free(source);
    if (JS_IsException(v)) return NULL;
    JSModuleDef * const m = (JSModuleDef *)JS_VALUE_GET_PTR(v);
    JS_FreeValue(ctx, v);
    return m;
}

// (N.layout's env: the JS object's callbacks, the first exception thrown
// in one (none called after it), a host's value read last)
typedef struct kuijs__layout_env
{
    JSContext * ctx;
    JSValueConst env;
    kuijs * js;
    kuilayout_doc * doc;
    int failed;
    JSValue error;
    kuilayout_value scratch;
} kuijs__layout_env;

static JSValue kuijs__layout_call(kuijs__layout_env * const e, const char * const fn, const int argc, JSValueConst * const argv)
{
    if (e->failed) return JS_UNDEFINED;
    JSValue f = JS_GetPropertyStr(e->ctx, e->env, fn);
    JSValue r = JS_Call(e->ctx, f, e->env, argc, argv);
    JS_FreeValue(e->ctx, f);
    if (JS_IsException(r))
    {
        e->failed = 1;
        e->error = JS_GetException(e->ctx);
        return JS_UNDEFINED;
    }
    return r;
}

static int kuijs__layout_host(void * const userdata, const char * const path, kuilayout_value * const out)
{
    kuijs__layout_env * const e = (kuijs__layout_env *)userdata;
    JSValue arg = JS_NewString(e->ctx, path);
    JSValue r = kuijs__layout_call(e, "host", 1, &arg);
    JS_FreeValue(e->ctx, arg);
    kuilayout_value_free(e->doc, &e->scratch);
    kuijs__to_layout(e->ctx, r, e->doc, &e->scratch, 0);
    JS_FreeValue(e->ctx, r);
    *out = e->scratch;
    return e->scratch.kind != kuilayout_none;
}

static void kuijs__layout_set(void * const userdata, const char * const path, const kuilayout_value * const value)
{
    kuijs__layout_env * const e = (kuijs__layout_env *)userdata;
    JSValue args[2] = { JS_NewString(e->ctx, path), kuijs__from_layout(e->ctx, value) };
    JS_FreeValue(e->ctx, kuijs__layout_call(e, "set", 2, args));
    JS_FreeValue(e->ctx, args[0]);
    JS_FreeValue(e->ctx, args[1]);
}

static void kuijs__layout_event(void * const userdata, const char * const name, const kuilayout_value * const values, const unsigned n)
{
    kuijs__layout_env * const e = (kuijs__layout_env *)userdata;
    JSValue args[2] = { JS_NewString(e->ctx, name), JS_NewArray(e->ctx) };
    for (unsigned i = 0; i < n; i++) JS_SetPropertyUint32(e->ctx, args[1], i, kuijs__from_layout(e->ctx, &values[i]));
    JS_FreeValue(e->ctx, kuijs__layout_call(e, "event", 2, args));
    JS_FreeValue(e->ctx, args[0]);
    JS_FreeValue(e->ctx, args[1]);
}

static void kuijs__layout_slot(void * const userdata, const char * const name)
{
    kuijs__layout_env * const e = (kuijs__layout_env *)userdata;
    JSValue arg = JS_NewString(e->ctx, name);
    JS_FreeValue(e->ctx, kuijs__layout_call(e, "slot", 1, &arg));
    JS_FreeValue(e->ctx, arg);
}

// (a document a layout imports from: its path beside the importer's)
static kuilayout_doc * kuijs__layout_import(void * const userdata, const kuilayout_doc * const doc, const char * const from)
{
    kuijs__layout_env * const e = (kuijs__layout_env *)userdata;
    if (e->failed) return NULL;
    const char * file = NULL;
    for (size_t i = 0; i < e->js->layouts_n; i++) if (e->js->layouts[i].doc == doc) file = e->js->layouts[i].file;
    if (file == NULL) return NULL;
    char path[1024];
    const char * const slash = strrchr(file, '/');
    const size_t dir = slash != NULL ? (size_t)(slash - file) + 1u : 0u;
    const char * rel = from;
    while (rel[0] == '.' && rel[1] == '/') rel += 2;
    if (from[0] == '/') snprintf(path, sizeof(path), "%s", from);
    else snprintf(path, sizeof(path), "%.*s%s", (int)dir, file, rel);
    const int at = kuijs__layout_load(e->js, e->ctx, path, 0, 1);
    if (at < 0)
    {
        e->failed = 1;
        e->error = JS_GetException(e->ctx);
        return NULL;
    }
    return e->js->layouts[at].doc;
}

// N.layout(doc, name, props, env): a layout's component built here
static JSValue kuijs__n_layout(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    kuijs * const js = kuijs__of(ctx);
    int32_t at = -1;
    if (argc < 4 || JS_ToInt32(ctx, &at, argv[0]) < 0 || at < 0 || (size_t)at >= js->layouts_n) return JS_ThrowRangeError(ctx, "no such layout");
    const char * const name = JS_ToCString(ctx, argv[1]);
    if (name == NULL) return JS_EXCEPTION;
    kuijs__layout_env e = { .ctx = ctx, .env = argv[3], .js = js, .doc = js->layouts[at].doc };
    kuilayout_value props;
    kuijs__to_layout(ctx, argv[2], e.doc, &props, 0);
    const kuilayout_env env = {
        .userdata = &e, .host = kuijs__layout_host, .set = kuijs__layout_set, .event = kuijs__layout_event,
        .slot = kuijs__layout_slot, .import = kuijs__layout_import,
    };
    const kuilayout_result r = kuilayout_build(e.doc, js->ui, name, NULL, &props, &env);
    kuilayout_value_free(e.doc, &props);
    kuilayout_value_free(e.doc, &e.scratch);
    if (e.failed)
    {
        JS_FreeCString(ctx, name);
        return JS_Throw(ctx, e.error);
    }
    if (r != kuilayout_ok)
    {
        JSValue thrown = JS_ThrowReferenceError(ctx, "no component '%s' in its layout file", name);
        JS_FreeCString(ctx, name);
        return thrown;
    }
    JS_FreeCString(ctx, name);
    return JS_UNDEFINED;
}

/* ---- editing layouts (the layout editor's: tools/layout-editor) ---- */

// (a layout's document by index: NULL, an error thrown)
static kuilayout_doc * kuijs__edit_doc(JSContext * const ctx, JSValueConst v)
{
    kuijs * const js = kuijs__of(ctx);
    int32_t at = -1;
    if (JS_ToInt32(ctx, &at, v) < 0 || at < 0 || (size_t)at >= js->layouts_n)
    {
        JS_ThrowRangeError(ctx, "no such layout");
        return NULL;
    }
    return js->layouts[at].doc;
}

static unsigned kuijs__edit_u32(JSContext * const ctx, JSValueConst v)
{
    uint32_t u = 0;
    JS_ToUint32(ctx, &u, v);
    return u;
}

// (a result as JS's: true, or an error thrown)
static JSValue kuijs__edit_result(JSContext * const ctx, const kuilayout_result r, const char * const what)
{
    if (r == kuilayout_ok) return JS_TRUE;
    if (r == kuilayout_alloc) return JS_ThrowOutOfMemory(ctx);
    return JS_ThrowTypeError(ctx, "%s: refused", what);
}

// (an expression's text as a value: an error thrown with its place)
static int kuijs__edit_value(JSContext * const ctx, kuilayout_doc * const doc, JSValueConst text, kuilayout_value * const out)
{
    const char * const s = JS_ToCString(ctx, text);
    if (s == NULL) return 0;
    kuilayout_problem p;
    memset(&p, 0, sizeof(p));
    const kuilayout_result r = kuilayout_parse_value(doc, s, out, &p);
    JS_FreeCString(ctx, s);
    if (r == kuilayout_ok) return 1;
    if (r == kuilayout_alloc) JS_ThrowOutOfMemory(ctx);
    else JS_ThrowSyntaxError(ctx, "%u:%u: %s", p.line, p.column, p.message);
    return 0;
}

// (a value's text, as JS's string)
static JSValue kuijs__edit_value_text(JSContext * const ctx, const kuilayout_doc * const doc, const kuilayout_value * const v)
{
    char * text = NULL;
    if (kuilayout_value_text(doc, v, &text) != kuilayout_ok) return JS_ThrowOutOfMemory(ctx);
    JSValue s = JS_NewString(ctx, text);
    kuilayout_free_text(doc, text);
    return s;
}

// N.editOpen(path): a layout file opened to edit (not watched: saving it
// isn't the app changing): its index
static JSValue kuijs__n_edit_open(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    const char * const path = JS_ToCString(ctx, KUIJS__ARG(0));
    if (path == NULL) return JS_EXCEPTION;
    const int at = kuijs__layout_load(kuijs__of(ctx), ctx, path, 1, 0);
    JS_FreeCString(ctx, path);
    return at < 0 ? JS_EXCEPTION : JS_NewInt32(ctx, at);
}

// N.editComponents(doc): its components' names
static JSValue kuijs__n_edit_components(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    const kuilayout_doc * const doc = kuijs__edit_doc(ctx, KUIJS__ARG(0));
    if (doc == NULL) return JS_EXCEPTION;
    JSValue a = JS_NewArray(ctx);
    for (unsigned i = 0; i < doc->components_n; i++) JS_SetPropertyUint32(ctx, a, i, JS_NewString(ctx, doc->components[i]->name));
    return a;
}

static JSValue kuijs__edit_node(JSContext * const ctx, const kuilayout_doc * const doc, const unsigned id)
{
    static const char * const kinds[] = { "", "element", "text", "expr", "comment" };
    const kuilayout_node * const n = kuilayout_node_of(doc, id);
    JSValue o = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, o, "id", JS_NewUint32(ctx, id));
    JS_SetPropertyStr(ctx, o, "kind", JS_NewString(ctx, kinds[n->kind <= 4u ? n->kind : 0]));
    if (n->tag != NULL) JS_SetPropertyStr(ctx, o, "tag", JS_NewString(ctx, n->tag));
    if (n->text != NULL) JS_SetPropertyStr(ctx, o, "text", JS_NewString(ctx, n->text));
    if (n->kind == kuilayout_expr) JS_SetPropertyStr(ctx, o, "text", kuijs__edit_value_text(ctx, doc, &n->value));
    JSValue attrs = JS_NewArray(ctx);
    for (unsigned i = 0; i < n->attrs_n; i++)
    {
        JSValue pair = JS_NewArray(ctx);
        JS_SetPropertyUint32(ctx, pair, 0, JS_NewString(ctx, n->attrs[i].name));
        JS_SetPropertyUint32(ctx, pair, 1, kuijs__edit_value_text(ctx, doc, &n->attrs[i].value));
        static const char * const kinds[] = { "none", "null", "bool", "number", "string", "array", "object", "ref", "call" };
        const kuilayout_kind k = n->attrs[i].value.kind;
        JS_SetPropertyUint32(ctx, pair, 2, JS_NewString(ctx, k <= kuilayout_call ? kinds[k] : "none"));
        // (its value, as JS's: literals' and objects' (an object's members' texts too))
        JS_SetPropertyUint32(ctx, pair, 3, kuijs__from_layout(ctx, &n->attrs[i].value));
        // (an object's members: [key, expression, kind])
        const kuilayout_value * const v = &n->attrs[i].value;
        if (v->kind == kuilayout_object)
        {
            JSValue members = JS_NewArray(ctx);
            for (unsigned m = 0; m < v->n; m++)
            {
                JSValue member = JS_NewArray(ctx);
                JS_SetPropertyUint32(ctx, member, 0, JS_NewString(ctx, v->keys[m]));
                JS_SetPropertyUint32(ctx, member, 1, kuijs__edit_value_text(ctx, doc, &v->items[m]));
                JS_SetPropertyUint32(ctx, member, 2, JS_NewString(ctx, v->items[m].kind <= kuilayout_call ? kinds[v->items[m].kind] : "none"));
                JS_SetPropertyUint32(ctx, members, m, member);
            }
            JS_SetPropertyUint32(ctx, pair, 4, members);
        }
        JS_SetPropertyUint32(ctx, attrs, i, pair);
    }
    JS_SetPropertyStr(ctx, o, "attrs", attrs);
    JSValue children = JS_NewArray(ctx);
    for (unsigned i = 0; i < n->children_n; i++) JS_SetPropertyUint32(ctx, children, i, kuijs__edit_node(ctx, doc, n->children[i]));
    JS_SetPropertyStr(ctx, o, "children", children);
    return o;
}

// N.editTree(doc, component): its tree ({ id, kind, tag, text, attrs:
// [[name, expression]], children })
static JSValue kuijs__n_edit_tree(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    const kuilayout_doc * const doc = kuijs__edit_doc(ctx, KUIJS__ARG(0));
    if (doc == NULL) return JS_EXCEPTION;
    const char * const name = JS_ToCString(ctx, KUIJS__ARG(1));
    const int at = name != NULL ? kuilayout_find_component(doc, name) : -1;
    if (name != NULL) JS_FreeCString(ctx, name);
    return at < 0 ? JS_NULL : kuijs__edit_node(ctx, doc, doc->components[at]->root);
}

// N.editSetAttr(doc, node, name, expression or null)
static JSValue kuijs__n_edit_set_attr(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    kuilayout_doc * const doc = kuijs__edit_doc(ctx, KUIJS__ARG(0));
    if (doc == NULL) return JS_EXCEPTION;
    const char * const name = JS_ToCString(ctx, KUIJS__ARG(2));
    if (name == NULL) return JS_EXCEPTION;
    kuilayout_value v;
    memset(&v, 0, sizeof(v));
    if (!JS_IsNull(KUIJS__ARG(3)) && !JS_IsUndefined(KUIJS__ARG(3)) && !kuijs__edit_value(ctx, doc, KUIJS__ARG(3), &v))
    {
        JS_FreeCString(ctx, name);
        return JS_EXCEPTION;
    }
    const kuilayout_result r = kuilayout_set_attr(doc, kuijs__edit_u32(ctx, KUIJS__ARG(1)), name, v.kind != kuilayout_none ? &v : NULL);
    kuilayout_value_free(doc, &v);
    JS_FreeCString(ctx, name);
    return kuijs__edit_result(ctx, r, "setAttr");
}

// N.editSetText(doc, node, text): a text's (or a comment's) text; an
// expression's, its expression's
static JSValue kuijs__n_edit_set_text(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    kuilayout_doc * const doc = kuijs__edit_doc(ctx, KUIJS__ARG(0));
    if (doc == NULL) return JS_EXCEPTION;
    const unsigned node = kuijs__edit_u32(ctx, KUIJS__ARG(1));
    const kuilayout_node * const n = kuilayout_node_of(doc, node);
    if (n == NULL) return JS_ThrowRangeError(ctx, "no such node");
    if (n->kind == kuilayout_expr)
    {
        kuilayout_value v;
        if (!kuijs__edit_value(ctx, doc, KUIJS__ARG(2), &v)) return JS_EXCEPTION;
        const kuilayout_result r = kuilayout_set_expr(doc, node, &v);
        kuilayout_value_free(doc, &v);
        return kuijs__edit_result(ctx, r, "setText");
    }
    const char * const text = JS_ToCString(ctx, KUIJS__ARG(2));
    if (text == NULL) return JS_EXCEPTION;
    const kuilayout_result r = kuilayout_set_text(doc, node, text);
    JS_FreeCString(ctx, text);
    return kuijs__edit_result(ctx, r, "setText");
}

// N.editInsert(doc, parent, index, kind, what): an element (what its tag),
// a text (its text) or an expression made and put in: its id
static JSValue kuijs__n_edit_insert(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    kuilayout_doc * const doc = kuijs__edit_doc(ctx, KUIJS__ARG(0));
    if (doc == NULL) return JS_EXCEPTION;
    const char * const kind = JS_ToCString(ctx, KUIJS__ARG(3));
    if (kind == NULL) return JS_EXCEPTION;
    unsigned id = KUILAYOUT_NONE;
    if (strcmp(kind, "expr") == 0)
    {
        kuilayout_value v;
        if (kuijs__edit_value(ctx, doc, KUIJS__ARG(4), &v))
        {
            id = kuilayout_new_expr(doc, &v);
            kuilayout_value_free(doc, &v);
        }
        else
        {
            JS_FreeCString(ctx, kind);
            return JS_EXCEPTION;
        }
    }
    else
    {
        const char * const what = JS_ToCString(ctx, KUIJS__ARG(4));
        if (what != NULL) id = strcmp(kind, "text") == 0 ? kuilayout_new_text(doc, what) : kuilayout_new_element(doc, what);
        if (what != NULL) JS_FreeCString(ctx, what);
    }
    JS_FreeCString(ctx, kind);
    if (id == KUILAYOUT_NONE) return JS_ThrowOutOfMemory(ctx);
    const kuilayout_result r = kuilayout_insert(doc, kuijs__edit_u32(ctx, KUIJS__ARG(1)), kuijs__edit_u32(ctx, KUIJS__ARG(2)), id);
    if (r != kuilayout_ok) return kuijs__edit_result(ctx, r, "insert");
    return JS_NewUint32(ctx, id);
}

// N.editRemove(doc, node), N.editMove(doc, node, parent, index)
static JSValue kuijs__n_edit_remove(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    kuilayout_doc * const doc = kuijs__edit_doc(ctx, KUIJS__ARG(0));
    if (doc == NULL) return JS_EXCEPTION;
    return kuijs__edit_result(ctx, kuilayout_remove(doc, kuijs__edit_u32(ctx, KUIJS__ARG(1))), "remove");
}

static JSValue kuijs__n_edit_move(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    kuilayout_doc * const doc = kuijs__edit_doc(ctx, KUIJS__ARG(0));
    if (doc == NULL) return JS_EXCEPTION;
    return kuijs__edit_result(ctx, kuilayout_move(doc, kuijs__edit_u32(ctx, KUIJS__ARG(1)), kuijs__edit_u32(ctx, KUIJS__ARG(2)),
        kuijs__edit_u32(ctx, KUIJS__ARG(3))), "move");
}

// (a part by its name: props, events, slots, variants, hosts,
// breakpoints, css; -1: none)
static int kuijs__edit_part(JSContext * const ctx, JSValueConst v)
{
    static const char * const parts[] = { "props", "events", "slots", "variants", "hosts", "breakpoints", "css" };
    const char * const s = JS_ToCString(ctx, v);
    int at = -1;
    for (int i = 0; s != NULL && i < 7; i++) if (strcmp(s, parts[i]) == 0) at = i;
    if (s != NULL) JS_FreeCString(ctx, s);
    return at;
}

// N.editPart(doc, component, part): its value's text (css: its css; none: "")
static JSValue kuijs__n_edit_get_part(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    const kuilayout_doc * const doc = kuijs__edit_doc(ctx, KUIJS__ARG(0));
    if (doc == NULL) return JS_EXCEPTION;
    const unsigned c = kuijs__edit_u32(ctx, KUIJS__ARG(1));
    const int part = kuijs__edit_part(ctx, KUIJS__ARG(2));
    if (c >= doc->components_n || part < 0) return JS_ThrowRangeError(ctx, "no such part");
    const kuilayout_value * const v = &doc->components[c]->parts[part];
    if (part == kuilayout_css) return JS_NewString(ctx, v->kind == kuilayout_string ? v->text : "");
    return kuijs__edit_value_text(ctx, doc, v);
}

// N.editSetPart(doc, component, part, text): its value's text (css: its
// css; "": none)
static JSValue kuijs__n_edit_set_part(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    kuilayout_doc * const doc = kuijs__edit_doc(ctx, KUIJS__ARG(0));
    if (doc == NULL) return JS_EXCEPTION;
    const unsigned c = kuijs__edit_u32(ctx, KUIJS__ARG(1));
    const int part = kuijs__edit_part(ctx, KUIJS__ARG(2));
    if (c >= doc->components_n || part < 0) return JS_ThrowRangeError(ctx, "no such part");
    const char * const text = JS_ToCString(ctx, KUIJS__ARG(3));
    if (text == NULL) return JS_EXCEPTION;
    kuilayout_value v;
    memset(&v, 0, sizeof(v));
    int ok = 1;
    const char * t = text;
    while (*t == ' ' || *t == '\n' || *t == '\t') t++;
    if (part == kuilayout_css && *t != '\0') v = kuilayout_string_value(text);
    else if (*t != '\0') ok = kuijs__edit_value(ctx, doc, KUIJS__ARG(3), &v);
    kuilayout_result r = kuilayout_error;
    if (ok) r = kuilayout_set_part(doc, c, (kuilayout_part)part, &v);
    if (part != kuilayout_css) kuilayout_value_free(doc, &v);
    JS_FreeCString(ctx, text);
    if (!ok) return JS_EXCEPTION;
    static const char * const names[] = { "props", "events", "slots", "variants", "hosts", "breakpoints", "css" };
    if (r == kuilayout_error) return JS_ThrowTypeError(ctx, "%s isn't as the format has it", names[part]);
    return kuijs__edit_result(ctx, r, "setPart");
}

// N.editComponent(doc, op, index or name, name): "add" (at index), "remove",
// "rename"
static JSValue kuijs__n_edit_component(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    kuilayout_doc * const doc = kuijs__edit_doc(ctx, KUIJS__ARG(0));
    if (doc == NULL) return JS_EXCEPTION;
    const char * const op = JS_ToCString(ctx, KUIJS__ARG(1));
    const char * const name = JS_ToCString(ctx, KUIJS__ARG(3));
    const unsigned index = kuijs__edit_u32(ctx, KUIJS__ARG(2));
    kuilayout_result r = kuilayout_error;
    if (op != NULL && strcmp(op, "add") == 0 && name != NULL) r = kuilayout_add_component(doc, index, name);
    else if (op != NULL && strcmp(op, "remove") == 0) r = kuilayout_remove_component(doc, index);
    else if (op != NULL && strcmp(op, "rename") == 0 && name != NULL) r = kuilayout_rename_component(doc, index, name);
    if (op != NULL) JS_FreeCString(ctx, op);
    if (name != NULL) JS_FreeCString(ctx, name);
    return kuijs__edit_result(ctx, r, "component");
}

// N.editHistory(doc, op): "undo", "redo", "begin", "end"; "canUndo",
// "canRedo" (bools); "steps" (a number that changes with each edit)
static JSValue kuijs__n_edit_history(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    kuilayout_doc * const doc = kuijs__edit_doc(ctx, KUIJS__ARG(0));
    if (doc == NULL) return JS_EXCEPTION;
    const char * const op = JS_ToCString(ctx, KUIJS__ARG(1));
    if (op == NULL) return JS_EXCEPTION;
    JSValue out = JS_UNDEFINED;
    if (strcmp(op, "undo") == 0) out = JS_NewBool(ctx, kuilayout_undo(doc) == kuilayout_ok);
    else if (strcmp(op, "redo") == 0) out = JS_NewBool(ctx, kuilayout_redo(doc) == kuilayout_ok);
    else if (strcmp(op, "begin") == 0) kuilayout_begin(doc);
    else if (strcmp(op, "end") == 0) kuilayout_end(doc);
    else if (strcmp(op, "canUndo") == 0) out = JS_NewBool(ctx, kuilayout_can_undo(doc));
    else if (strcmp(op, "canRedo") == 0) out = JS_NewBool(ctx, kuilayout_can_redo(doc));
    else if (strcmp(op, "steps") == 0) out = JS_NewFloat64(ctx, (double)kuilayout_changes(doc));
    JS_FreeCString(ctx, op);
    return out;
}

// N.editCheck(doc): its problems ([{ line, column, message }])
static JSValue kuijs__n_edit_check(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    const kuilayout_doc * const doc = kuijs__edit_doc(ctx, KUIJS__ARG(0));
    if (doc == NULL) return JS_EXCEPTION;
    kuilayout_problem problems[64];
    const unsigned n = kuilayout_check(doc, problems, 64);
    JSValue a = JS_NewArray(ctx);
    for (unsigned i = 0; i < n && i < 64u; i++)
    {
        JSValue o = JS_NewObject(ctx);
        JS_SetPropertyStr(ctx, o, "line", JS_NewUint32(ctx, problems[i].line));
        JS_SetPropertyStr(ctx, o, "column", JS_NewUint32(ctx, problems[i].column));
        JS_SetPropertyStr(ctx, o, "message", JS_NewString(ctx, problems[i].message));
        JS_SetPropertyUint32(ctx, a, i, o);
    }
    return a;
}

// N.editValue(text): an expression of the layout format's as JS's value
// (bindings undefined; an error thrown with its place)
static JSValue kuijs__n_edit_value(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    kuijs * const js = kuijs__of(ctx);
    // (a document to read it with: any, else one made for it)
    kuilayout_doc * doc = js->layouts_n > 0u ? js->layouts[0].doc : NULL;
    kuilayout_doc * own = NULL;
    if (doc == NULL)
    {
        if (kuilayout_doc_init_alloc(&own, &mems_system_allocator) != kuilayout_ok) return JS_ThrowOutOfMemory(ctx);
        doc = own;
    }
    kuilayout_value v;
    JSValue out = JS_EXCEPTION;
    if (kuijs__edit_value(ctx, doc, KUIJS__ARG(0), &v))
    {
        out = kuijs__from_layout(ctx, &v);
        kuilayout_value_free(doc, &v);
    }
    if (own != NULL) kuilayout_doc_deinit_alloc(own, &mems_system_allocator);
    return out;
}

// N.editExport(doc): it as plain JSX (kuilayout_export_jsx)
static JSValue kuijs__n_edit_export(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    const kuilayout_doc * const doc = kuijs__edit_doc(ctx, KUIJS__ARG(0));
    if (doc == NULL) return JS_EXCEPTION;
    char * text = NULL;
    size_t len = 0;
    if (kuilayout_export_jsx(doc, &text, &len) != kuilayout_ok) return JS_ThrowOutOfMemory(ctx);
    JSValue s = JS_NewStringLen(ctx, text, len);
    kuilayout_free_text(doc, text);
    return s;
}

// N.editText(doc): its file's text; N.editSave(doc, path): written there
static JSValue kuijs__n_edit_text(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    const kuilayout_doc * const doc = kuijs__edit_doc(ctx, KUIJS__ARG(0));
    if (doc == NULL) return JS_EXCEPTION;
    char * text = NULL;
    size_t len = 0;
    if (kuilayout_write(doc, &text, &len) != kuilayout_ok) return JS_ThrowOutOfMemory(ctx);
    JSValue s = JS_NewStringLen(ctx, text, len);
    kuilayout_free_text(doc, text);
    return s;
}

static JSValue kuijs__n_edit_save(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    const kuilayout_doc * const doc = kuijs__edit_doc(ctx, KUIJS__ARG(0));
    if (doc == NULL) return JS_EXCEPTION;
    const char * const path = JS_ToCString(ctx, KUIJS__ARG(1));
    if (path == NULL) return JS_EXCEPTION;
    char * text = NULL;
    size_t len = 0;
    int ok = kuilayout_write(doc, &text, &len) == kuilayout_ok;
    FILE * const f = ok ? fopen(path, "wb") : NULL;
    ok = f != NULL && fwrite(text, 1, len, f) == len;
    if (f != NULL) ok = fclose(f) == 0 && ok;
    kuilayout_free_text(doc, text);
    JSValue r = ok ? JS_TRUE : JS_ThrowInternalError(ctx, "can't write '%s'", path);
    JS_FreeCString(ctx, path);
    return r;
}

// N.editPartValue(doc, component, part): its value as JS's (bindings
// undefined; none: null)
static JSValue kuijs__n_edit_part_value(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    const kuilayout_doc * const doc = kuijs__edit_doc(ctx, KUIJS__ARG(0));
    if (doc == NULL) return JS_EXCEPTION;
    const unsigned c = kuijs__edit_u32(ctx, KUIJS__ARG(1));
    const int part = kuijs__edit_part(ctx, KUIJS__ARG(2));
    if (c >= doc->components_n || part < 0) return JS_ThrowRangeError(ctx, "no such part");
    const kuilayout_value * const v = &doc->components[c]->parts[part];
    return v->kind == kuilayout_none ? JS_NULL : kuijs__from_layout(ctx, v);
}

// N.editSamples(doc, component): its props' samples ({ name: value })
static JSValue kuijs__n_edit_samples(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    const kuilayout_doc * const doc = kuijs__edit_doc(ctx, KUIJS__ARG(0));
    if (doc == NULL) return JS_EXCEPTION;
    kuilayout_value v;
    if (kuilayout_samples(doc, kuijs__edit_u32(ctx, KUIJS__ARG(1)), &v) != kuilayout_ok) return JS_NewObject(ctx);
    JSValue o = kuijs__from_layout(ctx, &v);
    kuilayout_value_free((kuilayout_doc *)doc, &v);
    return o;
}

// N.editReadFile(path): a file's text (null: none); N.editWriteFile(path,
// text): written (the editor's files beside its layout: name.host.json)
static JSValue kuijs__n_edit_read_file(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    const char * const path = JS_ToCString(ctx, KUIJS__ARG(0));
    if (path == NULL) return JS_EXCEPTION;
    size_t len = 0;
    char * const text = kuijs__read(kuijs__of(ctx), path, &len);
    JS_FreeCString(ctx, path);
    if (text == NULL) return JS_NULL;
    JSValue s = JS_NewStringLen(ctx, text, len);
    free(text);
    return s;
}

static JSValue kuijs__n_edit_write_file(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    const char * const path = JS_ToCString(ctx, KUIJS__ARG(0));
    size_t len = 0;
    const char * const text = JS_ToCStringLen(ctx, &len, KUIJS__ARG(1));
    int ok = 0;
    if (path != NULL && text != NULL)
    {
        FILE * const f = fopen(path, "wb");
        ok = f != NULL && fwrite(text, 1, len, f) == len;
        if (f != NULL) ok = fclose(f) == 0 && ok;
    }
    JSValue r = ok ? JS_TRUE : JS_ThrowInternalError(ctx, "can't write '%s'", path != NULL ? path : "");
    if (path != NULL) JS_FreeCString(ctx, path);
    if (text != NULL) JS_FreeCString(ctx, text);
    return r;
}

/* ---- previews: a layout's component in a kui of its own, drawn in an
   element of the app's (paint="kuilayout-preview", data its number) ---- */

#define KUIJS__PREVIEWS 32

typedef struct kuijs__preview
{
    kui * ui;
    // the element of the app's it's drawn in (its painter's, last), its
    // size there, what it draws last
    kui_el el;
    float w, h;
    kvg_u64 hash;
    // its document and component, the node selected (its elements outlined)
    int doc;
    unsigned selected;
    // its elements built, and their nodes (in its document: imports' none)
    struct { kui_el el; unsigned node; } * built;
    size_t built_n, built_cap;
    unsigned frame;
    // what its kui's rules came from (its document, component, its css's
    // edits): another, a kui made again (rules can't be taken out of one)
    kvg_u64 rules;
    // a drag in it: going on, from where (its layout's space), on the
    // selection's resize handle; where a drop would go (a line drawn; w or
    // h 0: none)
    // (handle: what it began on: "size" (the selection's corner),
    // "padding-left" (and top, right, bottom: its padding's bands), "gap"
    // (between its children), "column:i" or "row:i" (a grid's track's far
    // edge), "" (anything else: a move))
    int dragging;
    char handle[24];
    // (what it moves: the selection, begun inside it; 0: what's under where
    // it began)
    kui_el grabbed;
    float drag_x, drag_y;
    // (where it was last pressed: a drag begins there)
    float last_x, last_y;
    // its component's root (what's dropped outside all else goes into)
    unsigned root;
    float drop[4];
} kuijs__preview;

// (a preview's build: N.layout's env (its imports read beside it), the
// preview, its document)
typedef struct kuijs__preview_env
{
    kuijs__layout_env base;
    kuijs__preview * p;
    const kuilayout_doc * doc;
    kuilayout_value hosts;
    // the previewed component's root (another component's nodes, of this
    // document or not, aren't its: their elements its use's)
    unsigned root;
} kuijs__preview_env;

static void kuijs__preview_built(void * const userdata, const kuilayout_doc * const doc, const unsigned node, const kui_el el)
{
    kuijs__preview_env * const e = (kuijs__preview_env *)userdata;
    kuijs__preview * const p = e->p;
    // (an import's elements, or another component's: none of its nodes)
    if (doc != e->doc) return;
    unsigned top = node;
    while (kuilayout_node_of(doc, top)->parent != KUILAYOUT_NONE) top = kuilayout_node_of(doc, top)->parent;
    if (top != e->root) return;
    if (p->built_n == p->built_cap)
    {
        const size_t cap = p->built_cap > 0u ? p->built_cap * 2u : 64u;
        void * const grown = realloc(p->built, cap * sizeof(*p->built));
        if (grown == NULL) return;
        p->built = grown;
        p->built_cap = cap;
    }
    p->built[p->built_n].el = el;
    p->built[p->built_n].node = node;
    p->built_n++;
}

static kuijs__preview * kuijs__preview_of(kuijs * const js, const int32_t id)
{
    if (id < 0 || id >= KUIJS__PREVIEWS) return NULL;
    if (js->previews == NULL) js->previews = (kuijs__preview *)calloc(KUIJS__PREVIEWS, sizeof(kuijs__preview));
    return js->previews != NULL ? &js->previews[id] : NULL;
}

// (its painter: its kui drawn in the element's content box (laid out at
// its size), the selected node's elements outlined)
static void kuijs__preview_paint(kui * const ui, const kui_el el, const float width, const float height, void * const userdata)
{
    kuijs * const js = (kuijs *)userdata;
    const char * const data = kui_get_data(ui, el);
    kuijs__preview * const p = data != NULL ? kuijs__preview_of(js, atoi(data)) : NULL;
    if (p == NULL || p->ui == NULL) return;
    p->el = el;
    if (width != p->w || height != p->h)
    {
        p->w = width, p->h = height;
        (void)kui_update(p->ui, NULL, 0.0f, width, height);
    }
    (void)kui_draw(p->ui);
    float vx, vy, k;
    kui_view(p->ui, &vx, &vy, &k);
    (void)kvg_set_fill_color((kvg_color){ .c = { 0.23f, 0.51f, 0.96f, 1.0f } });
    for (size_t i = 0; p->selected != 0u && i < p->built_n; i++)
    {
        if (p->built[i].node != p->selected) continue;
        const layz_bounds b = kui_bounds(p->ui, p->built[i].el);
        const float x0 = vx + k * b.min.x, y0 = vy + k * b.min.y, x1 = vx + k * b.max.x, y1 = vy + k * b.max.y, t = 2.0f;
        (void)kvg_draw_rect(x0 - t, y0 - t, x1 - x0 + 2.0f * t, t);
        (void)kvg_draw_rect(x0 - t, y1, x1 - x0 + 2.0f * t, t);
        (void)kvg_draw_rect(x0 - t, y0, t, y1 - y0);
        (void)kvg_draw_rect(x1, y0, t, y1 - y0);
        // (its resize handle: its bottom right corner)
        (void)kvg_draw_rect(x1 - 4.0f, y1 - 4.0f, 8.0f, 8.0f);
    }
    // (its first element's padding (green), gaps between its children
    // (purple), a grid's tracks' edges (purple lines))
    kui_el sel = 0u;
    for (size_t i = 0; p->selected != 0u && i < p->built_n && sel == 0u; i++) if (p->built[i].node == p->selected) sel = p->built[i].el;
    float pad[4], gaps[2];
    kvg_bool row = kvg_true, grid = kvg_false;
    if (sel != 0u && kui_box_model(p->ui, sel, pad, gaps, &row, &grid))
    {
        const layz_bounds b = kui_bounds(p->ui, sel);
        const float x0 = vx + k * b.min.x, y0 = vy + k * b.min.y, x1 = vx + k * b.max.x, y1 = vy + k * b.max.y;
        (void)kvg_set_fill_color((kvg_color){ .c = { 0.20f, 0.75f, 0.35f, 0.25f } });
        if (pad[0] > 0.0f) (void)kvg_draw_rect(x0, y0, k * pad[0], y1 - y0);
        if (pad[2] > 0.0f) (void)kvg_draw_rect(x1 - k * pad[2], y0, k * pad[2], y1 - y0);
        if (pad[1] > 0.0f) (void)kvg_draw_rect(x0 + k * pad[0], y0, x1 - x0 - k * (pad[0] + pad[2]), k * pad[1]);
        if (pad[3] > 0.0f) (void)kvg_draw_rect(x0 + k * pad[0], y1 - k * pad[3], x1 - x0 - k * (pad[0] + pad[2]), k * pad[3]);
        (void)kvg_set_fill_color((kvg_color){ .c = { 0.55f, 0.35f, 0.95f, 0.30f } });
        if (grid)
        {
            float sizes[64];
            kvg_u32 cols = 0, rows = 0;
            const kvg_u32 n = kui_grid_tracks(p->ui, sel, sizes, 64, &cols, &rows);
            float at = b.min.x + pad[0];
            for (kvg_u32 c = 0; c < cols && c < n; c++)
            {
                at += sizes[c];
                (void)kvg_draw_rect(vx + k * at - 1.0f, y0 + k * pad[1], 2.0f, y1 - y0 - k * (pad[1] + pad[3]));
                at += gaps[0];
            }
            at = b.min.y + pad[1];
            for (kvg_u32 r = 0; r < rows && cols + r < n; r++)
            {
                at += sizes[cols + r];
                (void)kvg_draw_rect(x0 + k * pad[0], vy + k * at - 1.0f, x1 - x0 - k * (pad[0] + pad[2]), 2.0f);
                at += gaps[1];
            }
        }
        else if (gaps[0] > 0.0f)
        {
            kui_el prev = 0u;
            for (kui_el c = kui_first_child(p->ui, sel); c != 0u; c = kui_next_sibling(p->ui, c))
            {
                if (prev != 0u)
                {
                    const layz_bounds a = kui_bounds(p->ui, prev), d = kui_bounds(p->ui, c);
                    if (row && d.min.x > a.max.x) (void)kvg_draw_rect(vx + k * a.max.x, vy + k * (a.min.y < d.min.y ? a.min.y : d.min.y), k * (d.min.x - a.max.x),
                        k * ((a.max.y > d.max.y ? a.max.y : d.max.y) - (a.min.y < d.min.y ? a.min.y : d.min.y)));
                    else if (!row && d.min.y > a.max.y) (void)kvg_draw_rect(vx + k * (a.min.x < d.min.x ? a.min.x : d.min.x), vy + k * a.max.y,
                        k * ((a.max.x > d.max.x ? a.max.x : d.max.x) - (a.min.x < d.min.x ? a.min.x : d.min.x)), k * (d.min.y - a.max.y));
                }
                prev = c;
            }
        }
    }
    if (p->drop[2] > 0.0f || p->drop[3] > 0.0f)
    {
        (void)kvg_set_fill_color((kvg_color){ .c = { 0.96f, 0.45f, 0.10f, 1.0f } });
        (void)kvg_draw_rect(vx + k * p->drop[0], vy + k * p->drop[1], k * p->drop[2] > 2.0f ? k * p->drop[2] : 2.0f, k * p->drop[3] > 2.0f ? k * p->drop[3] : 2.0f);
    }
}

// (a point in a preview's layout space: the app's pointer, through its
// element's box and its view)
static int kuijs__preview_point(kuijs * const js, kuijs__preview * const p, float * const x, float * const y)
{
    layz_point at;
    if (p->el == 0u || !kui_pointer(js->ui, &at)) return 0;
    float bx, by, bw, bh, vx, vy, k;
    kui_paint_box(js->ui, p->el, &bx, &by, &bw, &bh);
    kui_view(p->ui, &vx, &vy, &k);
    *x = (at.x - bx - vx) / k, *y = (at.y - by - vy) / k;
    return 1;
}

// (the node an element's built from, or the nearest above it's; 0: none)
static unsigned kuijs__preview_node(const kuijs__preview * const p, kui_el el)
{
    for (; el != 0u; el = kui_parent(p->ui, el))
        for (size_t i = 0; i < p->built_n; i++) if (p->built[i].el == el) return p->built[i].node;
    return 0u;
}

// (a node's first element's box in its layout's space; 0: none built)
static int kuijs__preview_box(const kuijs__preview * const p, const unsigned node, layz_bounds * const b)
{
    for (size_t i = 0; i < p->built_n; i++)
        if (p->built[i].node == node)
        {
            *b = kui_bounds(p->ui, p->built[i].el);
            return 1;
        }
    return 0;
}

// (the selection's first element)
static kui_el kuijs__preview_selected(const kuijs__preview * const p)
{
    for (size_t i = 0; p->selected != 0u && i < p->built_n; i++) if (p->built[i].node == p->selected) return p->built[i].el;
    return 0u;
}

// (what a drag began on, from where it was pressed: see handle)
static void kuijs__preview_classify(kuijs__preview * const p, const kuilayout_doc * const doc, const float k)
{
    p->handle[0] = '\0';
    p->grabbed = 0u;
    const kui_el sel = kuijs__preview_selected(p);
    float pad[4], gaps[2];
    kvg_bool row = kvg_true, grid = kvg_false;
    const float x = p->drag_x, y = p->drag_y, near = 6.0f / k;
    if (sel == 0u || !kui_box_model(p->ui, sel, pad, gaps, &row, &grid)) goto other;
    const layz_bounds b = kui_bounds(p->ui, sel);
    if (x >= b.max.x - near && x <= b.max.x + near && y >= b.max.y - near && y <= b.max.y + near) { snprintf(p->handle, sizeof(p->handle), "size"); return; }
    if (x < b.min.x || x > b.max.x || y < b.min.y || y > b.max.y) goto other;
    // (inside it, on no handle: it's what moves, not what's inside it; not
    // its component's root, which moves nowhere)
    if (p->selected != p->root) p->grabbed = sel;
    if (grid)
    {
        float sizes[64];
        kvg_u32 cols = 0, rows = 0;
        const kvg_u32 n = kui_grid_tracks(p->ui, sel, sizes, 64, &cols, &rows);
        float at = b.min.x + pad[0];
        for (kvg_u32 c = 0; c < cols && c < n; c++)
        {
            at += sizes[c];
            if (x >= at - near && x <= at + near) { snprintf(p->handle, sizeof(p->handle), "column:%u", c); return; }
            at += gaps[0];
        }
        at = b.min.y + pad[1];
        for (kvg_u32 r = 0; r < rows && cols + r < n; r++)
        {
            at += sizes[cols + r];
            if (y >= at - near && y <= at + near) { snprintf(p->handle, sizeof(p->handle), "row:%u", r); return; }
            at += gaps[1];
        }
    }
    if (x < b.min.x + pad[0]) { snprintf(p->handle, sizeof(p->handle), "padding-left"); return; }
    if (x > b.max.x - pad[2]) { snprintf(p->handle, sizeof(p->handle), "padding-right"); return; }
    if (y < b.min.y + pad[1]) { snprintf(p->handle, sizeof(p->handle), "padding-top"); return; }
    if (y > b.max.y - pad[3]) { snprintf(p->handle, sizeof(p->handle), "padding-bottom"); return; }
    // (between two of its children, along its flow)
    if (!grid && gaps[0] > 0.0f)
    {
        kui_el prev = 0u;
        for (kui_el c = kui_first_child(p->ui, sel); c != 0u; c = kui_next_sibling(p->ui, c))
        {
            if (prev != 0u)
            {
                const layz_bounds a = kui_bounds(p->ui, prev), d = kui_bounds(p->ui, c);
                if ((row && x >= a.max.x && x <= d.min.x) || (!row && y >= a.max.y && y <= d.min.y)) { snprintf(p->handle, sizeof(p->handle), "gap"); return; }
            }
            prev = c;
        }
    }
other:
    // (what moves: the selection, begun inside it; else the nearest box at
    // or above where it began, or what's placed by anchors (a button in an
    // anchor parent), not the component's root; else what's under it. In
    // an anchor parent, moved by its offsets)
    {
        kui_el first = 0u;
        for (kui_el el = p->grabbed != 0u ? p->grabbed : kui_hit(p->ui, x, y); el != 0u; el = kui_parent(p->ui, el))
        {
            unsigned node = 0u;
            for (size_t i = 0; i < p->built_n && node == 0u; i++) if (p->built[i].el == el) node = p->built[i].node;
            if (node == 0u) continue;
            if (first == 0u) first = el;
            const kuilayout_node * const n = doc != NULL ? kuilayout_node_of(doc, node) : NULL;
            const int anchored = kui_anchored(p->ui, el, NULL);
            if (p->grabbed == 0u && node != p->root && !anchored && (n == NULL || strcmp(n->tag, "box") != 0)) continue;
            if (p->grabbed == 0u && node == p->root) break;
            if (anchored) snprintf(p->handle, sizeof(p->handle), "anchor");
            p->grabbed = el;
            return;
        }
        // (no box above it but the root: what's under it)
        if (first != 0u && kui_anchored(p->ui, first, NULL)) snprintf(p->handle, sizeof(p->handle), "anchor");
        p->grabbed = first;
    }
}

// N.previewBoxModel(id, node): its first element's box model ({ padding:
// [left, top, right, bottom], gaps: [flow, lines], row, grid, columns:
// [sizes], rows: [sizes] }; null: not built)
static JSValue kuijs__n_preview_box_model(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    kuijs * const js = kuijs__of(ctx);
    int32_t id = -1;
    JS_ToInt32(ctx, &id, KUIJS__ARG(0));
    kuijs__preview * const p = kuijs__preview_of(js, id);
    const unsigned node = kuijs__edit_u32(ctx, KUIJS__ARG(1));
    kui_el el = 0u;
    for (size_t i = 0; p != NULL && p->ui != NULL && i < p->built_n && el == 0u; i++) if (p->built[i].node == node) el = p->built[i].el;
    float pad[4], gaps[2];
    kvg_bool row = kvg_true, grid = kvg_false;
    if (el == 0u || !kui_box_model(p->ui, el, pad, gaps, &row, &grid)) return JS_NULL;
    JSValue o = JS_NewObject(ctx);
    JSValue pa = JS_NewArray(ctx), ga = JS_NewArray(ctx), ca = JS_NewArray(ctx), ra = JS_NewArray(ctx);
    for (int i = 0; i < 4; i++) JS_SetPropertyUint32(ctx, pa, (uint32_t)i, JS_NewFloat64(ctx, pad[i]));
    for (int i = 0; i < 2; i++) JS_SetPropertyUint32(ctx, ga, (uint32_t)i, JS_NewFloat64(ctx, gaps[i]));
    float sizes[64];
    kvg_u32 cols = 0, rows = 0;
    const kvg_u32 n = kui_grid_tracks(p->ui, el, sizes, 64, &cols, &rows);
    for (kvg_u32 c = 0; c < cols && c < n; c++) JS_SetPropertyUint32(ctx, ca, c, JS_NewFloat64(ctx, sizes[c]));
    for (kvg_u32 r = 0; r < rows && cols + r < n; r++) JS_SetPropertyUint32(ctx, ra, r, JS_NewFloat64(ctx, sizes[cols + r]));
    JS_SetPropertyStr(ctx, o, "padding", pa);
    JS_SetPropertyStr(ctx, o, "gaps", ga);
    JS_SetPropertyStr(ctx, o, "row", JS_NewBool(ctx, row));
    JS_SetPropertyStr(ctx, o, "grid", JS_NewBool(ctx, grid));
    JS_SetPropertyStr(ctx, o, "columns", ca);
    JS_SetPropertyStr(ctx, o, "rows", ra);
    return o;
}

// N.previewAnchor(id, node): its first element's rect in an anchor parent
// ({ anchorMin, anchorMax, pivot, offsetMin, offsetMax: [x, y] each };
// null: not in one)
static JSValue kuijs__n_preview_anchor(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    kuijs * const js = kuijs__of(ctx);
    int32_t id = -1;
    JS_ToInt32(ctx, &id, KUIJS__ARG(0));
    kuijs__preview * const p = kuijs__preview_of(js, id);
    const unsigned node = kuijs__edit_u32(ctx, KUIJS__ARG(1));
    kui_el el = 0u;
    for (size_t i = 0; p != NULL && p->ui != NULL && i < p->built_n && el == 0u; i++) if (p->built[i].node == node) el = p->built[i].el;
    layz_rect r;
    if (el == 0u || !kui_anchored(p->ui, el, &r)) return JS_NULL;
    JSValue o = JS_NewObject(ctx);
    const struct { const char * name; layz_point v; } parts[] = {
        { "anchorMin", r.anchor_min }, { "anchorMax", r.anchor_max }, { "pivot", r.pivot }, { "offsetMin", r.offset_min }, { "offsetMax", r.offset_max },
    };
    for (size_t i = 0; i < sizeof(parts) / sizeof(parts[0]); i++)
    {
        JSValue a = JS_NewArray(ctx);
        JS_SetPropertyUint32(ctx, a, 0, JS_NewFloat64(ctx, parts[i].v.x));
        JS_SetPropertyUint32(ctx, a, 1, JS_NewFloat64(ctx, parts[i].v.y));
        JS_SetPropertyStr(ctx, o, parts[i].name, a);
    }
    return o;
}

// N.editDownload(name, text): the text given the page's viewer as a file
// to save (the web: a download); false where there's no page (native)
static JSValue kuijs__n_edit_download(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
#ifdef __EMSCRIPTEN__
    const char * const name = JS_ToCString(ctx, KUIJS__ARG(0));
    const char * const text = JS_ToCString(ctx, KUIJS__ARG(1));
    if (name != NULL && text != NULL)
    {
        EM_ASM({
            const blob = new Blob([UTF8ToString($1)], { type: "text/plain" });
            const a = document.createElement("a");
            a.href = URL.createObjectURL(blob);
            a.download = UTF8ToString($0);
            document.body.appendChild(a);
            a.click();
            setTimeout(() => { URL.revokeObjectURL(a.href); a.remove(); }, 1000);
        }, name, text);
    }
    if (name != NULL) JS_FreeCString(ctx, name);
    if (text != NULL) JS_FreeCString(ctx, text);
    return JS_NewBool(ctx, name != NULL && text != NULL);
#else
    (void)argc, (void)argv;
    return JS_FALSE;
#endif
}

// N.previewDrag(id): its drag this update: null, or { phase: "start",
// "move" or "end", x, y (its layout's space, now), fromX, fromY, node (the
// node under where it began; an anchor drag's, the anchored one it moves),
// handle (what it began on: see kuijs__preview's) }
static JSValue kuijs__n_preview_drag(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    kuijs * const js = kuijs__of(ctx);
    int32_t id = -1;
    JS_ToInt32(ctx, &id, KUIJS__ARG(0));
    kuijs__preview * const p = kuijs__preview_of(js, id);
    if (p == NULL || p->ui == NULL || p->el == 0u) return JS_NULL;
    const kvg_bool dragged = kui_dragged(js->ui, p->el, NULL);
    float x = 0.0f, y = 0.0f;
    if (!kuijs__preview_point(js, p, &x, &y)) return JS_NULL;
    const char * phase = NULL;
    if (dragged && !p->dragging)
    {
        // (begun where it was pressed)
        float vx, vy, k;
        kui_view(p->ui, &vx, &vy, &k);
        p->dragging = 1;
        p->drag_x = p->last_x, p->drag_y = p->last_y;
        kuijs__preview_classify(p, p->doc >= 0 && (size_t)p->doc < js->layouts_n ? js->layouts[p->doc].doc : NULL, k);
        phase = "start";
    }
    // (going on while it's held: a pause isn't its end)
    else if (p->dragging && (dragged || kui_active(js->ui, p->el))) phase = "move";
    else if (p->dragging)
    {
        p->dragging = 0;
        p->drop[2] = p->drop[3] = 0.0f;
        phase = "end";
    }
    // (where it was pressed: a drag's start)
    if (!dragged && (kui_happened(js->ui, p->el) & (1u << layz_event_press)) != 0u) p->last_x = x, p->last_y = y;
    if (phase == NULL) return JS_NULL;
    JSValue o = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, o, "phase", JS_NewString(ctx, phase));
    JS_SetPropertyStr(ctx, o, "x", JS_NewFloat64(ctx, x));
    JS_SetPropertyStr(ctx, o, "y", JS_NewFloat64(ctx, y));
    JS_SetPropertyStr(ctx, o, "fromX", JS_NewFloat64(ctx, p->drag_x));
    JS_SetPropertyStr(ctx, o, "fromY", JS_NewFloat64(ctx, p->drag_y));
    // (what it moves: the selection, begun inside it; else what's under
    // where it began, picked or not)
    JS_SetPropertyStr(ctx, o, "node", JS_NewUint32(ctx, kuijs__preview_node(p, p->grabbed != 0u ? p->grabbed : kui_hit(p->ui, p->drag_x, p->drag_y))));
    JS_SetPropertyStr(ctx, o, "handle", JS_NewString(ctx, p->handle));
    return o;
}

// N.previewBox(id, node): its box ({ x, y, width, height }, its layout's
// space; null: not built)
static JSValue kuijs__n_preview_box(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    kuijs * const js = kuijs__of(ctx);
    int32_t id = -1;
    JS_ToInt32(ctx, &id, KUIJS__ARG(0));
    kuijs__preview * const p = kuijs__preview_of(js, id);
    layz_bounds b;
    if (p == NULL || p->ui == NULL || !kuijs__preview_box(p, kuijs__edit_u32(ctx, KUIJS__ARG(1)), &b)) return JS_NULL;
    JSValue o = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, o, "x", JS_NewFloat64(ctx, b.min.x));
    JS_SetPropertyStr(ctx, o, "y", JS_NewFloat64(ctx, b.min.y));
    JS_SetPropertyStr(ctx, o, "width", JS_NewFloat64(ctx, b.max.x - b.min.x));
    JS_SetPropertyStr(ctx, o, "height", JS_NewFloat64(ctx, b.max.y - b.min.y));
    return o;
}

// N.previewDrop(id, x, y, dragged, show): where dragged would go dropped
// at x, y ({ parent, index }; null: nowhere): into the element under it
// that holds others (between its children by the point along how they're
// laid out), else beside the one under it; never into dragged itself. show:
// its line drawn there
static JSValue kuijs__n_preview_drop(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    kuijs * const js = kuijs__of(ctx);
    int32_t id = -1;
    JS_ToInt32(ctx, &id, KUIJS__ARG(0));
    kuijs__preview * const p = kuijs__preview_of(js, id);
    double fx = 0.0, fy = 0.0;
    JS_ToFloat64(ctx, &fx, KUIJS__ARG(1));
    JS_ToFloat64(ctx, &fy, KUIJS__ARG(2));
    const unsigned dragged = kuijs__edit_u32(ctx, KUIJS__ARG(3));
    const int show = JS_ToBool(ctx, KUIJS__ARG(4));
    if (p == NULL || p->ui == NULL || p->doc < 0 || (size_t)p->doc >= js->layouts_n) return JS_NULL;
    const kuilayout_doc * const doc = js->layouts[p->doc].doc;
    const float x = (float)fx, y = (float)fy;
    // (the node under it, out of dragged and what's inside it)
    unsigned node = kuijs__preview_node(p, kui_hit(p->ui, x, y));
    if (node == 0u) node = p->root;
    for (unsigned a = node; a != KUILAYOUT_NONE; a = kuilayout_node_of(doc, a)->parent) if (a == dragged) node = kuilayout_node_of(doc, dragged)->parent;
    const kuilayout_node * n = kuilayout_node_of(doc, node);
    if (n == NULL || n->kind != kuilayout_element) return JS_NULL;
    // (into it when it's a kui element that holds others; else beside it)
    unsigned parent = node, index = n->children_n;
    const int holder = !(n->tag[0] >= 'A' && n->tag[0] <= 'Z') && strcmp(n->tag, "text") != 0 && strcmp(n->tag, "button") != 0;
    if (!holder)
    {
        parent = n->parent;
        if (parent == KUILAYOUT_NONE) return JS_NULL;
    }
    const kuilayout_node * const pn = kuilayout_node_of(doc, parent);
    // (its children's boxes: laid out across (x) or down (y), by their spread)
    float lo = 1e30f, hi = -1e30f, lo_y = 1e30f, hi_y = -1e30f;
    for (unsigned i = 0; i < pn->children_n; i++)
    {
        layz_bounds b;
        if (pn->children[i] == dragged || !kuijs__preview_box(p, pn->children[i], &b)) continue;
        lo = b.min.x < lo ? b.min.x : lo, hi = b.min.x > hi ? b.min.x : hi;
        lo_y = b.min.y < lo_y ? b.min.y : lo_y, hi_y = b.min.y > hi_y ? b.min.y : hi_y;
    }
    const int across = hi - lo > hi_y - lo_y;
    index = 0;
    layz_bounds line = { { 0, 0 }, { 0, 0 } };
    int any = 0;
    for (unsigned i = 0; i < pn->children_n; i++)
    {
        layz_bounds b;
        if (pn->children[i] == dragged) continue;
        if (!kuijs__preview_box(p, pn->children[i], &b)) { index++; continue; }
        const float mid = across ? 0.5f * (b.min.x + b.max.x) : 0.5f * (b.min.y + b.max.y);
        if ((across ? x : y) < mid)
        {
            line = across ? (layz_bounds){ { b.min.x - 1.0f, b.min.y }, { b.min.x + 1.0f, b.max.y } }
                          : (layz_bounds){ { b.min.x, b.min.y - 1.0f }, { b.max.x, b.min.y + 1.0f } };
            any = 1;
            break;
        }
        line = across ? (layz_bounds){ { b.max.x - 1.0f, b.min.y }, { b.max.x + 1.0f, b.max.y } }
                      : (layz_bounds){ { b.min.x, b.max.y - 1.0f }, { b.max.x, b.max.y + 1.0f } };
        any = 1;
        index++;
    }
    if (!any)
    {
        layz_bounds b;
        if (kuijs__preview_box(p, parent, &b)) line = (layz_bounds){ { b.min.x, b.min.y }, { b.max.x, b.min.y + 2.0f } };
    }
    // (its index among them all, dragged too: as kuilayout_move's is without it)
    if (show) p->drop[0] = line.min.x, p->drop[1] = line.min.y, p->drop[2] = line.max.x - line.min.x, p->drop[3] = line.max.y - line.min.y;
    if (kui_draw_hash(p->ui) != 0u && p->el != 0u) kui_repaint(js->ui, p->el);
    JSValue o = JS_NewObject(ctx);
    JS_SetPropertyStr(ctx, o, "parent", JS_NewUint32(ctx, parent));
    JS_SetPropertyStr(ctx, o, "index", JS_NewUint32(ctx, index));
    return o;
}

// (a preview's host: a field's value from its hosts' object, by path)
static int kuijs__preview_host(void * const userdata, const char * const path, kuilayout_value * const out)
{
    const kuijs__preview_env * const e = (const kuijs__preview_env *)userdata;
    const kuilayout_value * v = &e->hosts;
    const char * p = path;
    while (v != NULL && *p != '\0')
    {
        const char * const dot = strchr(p, '.');
        const size_t n = dot != NULL ? (size_t)(dot - p) : strlen(p);
        const kuilayout_value * next = NULL;
        for (unsigned i = 0; v->kind == kuilayout_object && i < v->n; i++)
            if (strlen(v->keys[i]) == n && strncmp(v->keys[i], p, n) == 0) next = &v->items[i];
        v = next;
        p += n + (dot != NULL ? 1u : 0u);
    }
    if (v == NULL || v->kind == kuilayout_none) return 0;
    *out = *v;
    return 1;
}

// N.preview(id, doc, component, selected, props, hosts, state): preview
// id's kui built from the component (props: an object of its props;
// undefined: its samples; hosts: { binding: { field: value } }, its host's;
// state: "hover" or "active" forced on the selection's elements) and laid
// out at its element's size, the pointer over its element its input (live
// :hover and :active)
static JSValue kuijs__n_preview(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    kuijs * const js = kuijs__of(ctx);
    int32_t id = -1, at = -1;
    JS_ToInt32(ctx, &id, KUIJS__ARG(0));
    kuijs__preview * const p = kuijs__preview_of(js, id);
    kuilayout_doc * const doc = kuijs__edit_doc(ctx, KUIJS__ARG(1));
    if (p == NULL || doc == NULL) return p == NULL ? JS_ThrowRangeError(ctx, "no such preview") : JS_EXCEPTION;
    JS_ToInt32(ctx, &at, KUIJS__ARG(1));
    const char * const name = JS_ToCString(ctx, KUIJS__ARG(2));
    if (name == NULL) return JS_EXCEPTION;
    const int c = kuilayout_find_component(doc, name);
    kvg_u64 rules = kui_hash(name) ^ (kvg_u64)(uintptr_t)doc * 0x9e3779b97f4a7c15ull;
    for (unsigned i = 0; i < doc->components_n; i++) rules = rules * 31u + doc->components[i]->css_version + (kvg_u64)(uintptr_t)doc->components[i];
    if (p->ui != NULL && rules != p->rules)
    {
        kui_deinit(p->ui);
        p->ui = NULL;
        p->hash = 0;
    }
    p->rules = rules;
    if (p->ui == NULL && kui_init(&p->ui, kui_get_options(js->ui)) != kui_ok)
    {
        JS_FreeCString(ctx, name);
        return JS_ThrowOutOfMemory(ctx);
    }
    // (its text not selected by the editor's drags over it)
    if (p->hash == 0u) (void)kui_add_rules_once(p->ui, 0x6b756970726576ull, ":root { user-select: none; }");
    p->doc = at;
    p->root = c >= 0 ? doc->components[c]->root : KUILAYOUT_NONE;
    p->selected = kuijs__edit_u32(ctx, KUIJS__ARG(3));
    p->built_n = 0;
    kuijs__preview_env e = { .base = { .ctx = ctx, .env = JS_UNDEFINED, .js = js, .doc = doc }, .p = p, .doc = doc,
        .root = c >= 0 ? doc->components[c]->root : KUILAYOUT_NONE };
    const kuilayout_env env = { .userdata = &e, .host = kuijs__preview_host, .import = kuijs__layout_import, .built = kuijs__preview_built };
    kuilayout_value samples;
    memset(&samples, 0, sizeof(samples));
    if (argc > 4 && JS_IsObject(argv[4])) kuijs__to_layout(ctx, argv[4], doc, &samples, 0);
    else if (c >= 0) (void)kuilayout_samples(doc, (unsigned)c, &samples);
    if (argc > 5 && JS_IsObject(argv[5])) kuijs__to_layout(ctx, argv[5], doc, &e.hosts, 0);
    (void)kui_begin(p->ui, 0);
    if (c >= 0) (void)kuilayout_build(doc, p->ui, name, NULL, &samples, &env);
    (void)kui_end(p->ui);
    kuilayout_value_free(doc, &samples);
    kuilayout_value_free(doc, &e.hosts);
    JS_FreeCString(ctx, name);
    // (its selection's state forced)
    const char * const state = argc > 6 && JS_IsString(argv[6]) ? JS_ToCString(ctx, argv[6]) : NULL;
    const kvg_bool hover = state != NULL && strcmp(state, "hover") == 0, active = state != NULL && strcmp(state, "active") == 0;
    if (state != NULL) JS_FreeCString(ctx, state);
    for (size_t i = 0; i < p->built_n; i++)
        kui_force_state(p->ui, p->built[i].el, p->built[i].node == p->selected && hover, p->built[i].node == p->selected && active);
    // (the app's pointer over its element: its input, in its area's space)
    layz_input in;
    memset(&in, 0, sizeof(in));
    in.mouse = (layz_point){ -1e6f, -1e6f };
    layz_point pointer;
    if (p->el != 0u && kui_hovered(js->ui, p->el) && kui_pointer(js->ui, &pointer))
    {
        float bx, by, bw, bh;
        kui_paint_box(js->ui, p->el, &bx, &by, &bw, &bh);
        in.mouse = (layz_point){ pointer.x - bx, pointer.y - by };
        if (kui_active(js->ui, p->el)) in.buttons = layz_button_left;
    }
    (void)kui_update(p->ui, &in, 1.0f / 60.0f, p->w, p->h);
    const kvg_u64 hash = kui_draw_hash(p->ui) ^ (kvg_u64)p->selected * 0x9e3779b97f4a7c15ull;
    if (hash != p->hash && p->el != 0u) kui_repaint(js->ui, p->el);
    p->hash = hash;
    if (e.base.failed) return JS_Throw(ctx, e.base.error);
    return JS_UNDEFINED;
}

// N.previewClicked(id): the node clicked in preview id in the last update
// (its own element's, or the nearest above it that's this document's; 0:
// none)
static JSValue kuijs__n_preview_clicked(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs__of(ctx)->untracked++;
    (void)self;
    kuijs * const js = kuijs__of(ctx);
    int32_t id = -1;
    JS_ToInt32(ctx, &id, KUIJS__ARG(0));
    kuijs__preview * const p = kuijs__preview_of(js, id);
    // (a drag's release isn't a click: it's the drag's)
    if (p == NULL || p->ui == NULL || p->el == 0u || p->dragging || kui_clicked(js->ui, p->el) <= 0) return JS_NewUint32(ctx, 0);
    layz_point at;
    if (!kui_pointer(js->ui, &at)) return JS_NewUint32(ctx, 0);
    float x, y, w, h, vx, vy, k;
    kui_paint_box(js->ui, p->el, &x, &y, &w, &h);
    kui_view(p->ui, &vx, &vy, &k);
    for (kui_el el = kui_hit(p->ui, (at.x - x - vx) / k, (at.y - y - vy) / k); el != 0u; el = kui_parent(p->ui, el))
        for (size_t i = 0; i < p->built_n; i++) if (p->built[i].el == el) return JS_NewUint32(ctx, p->built[i].node);
    return JS_NewUint32(ctx, 0);
}

static void kuijs__previews_free(kuijs * const js)
{
    for (int i = 0; js->previews != NULL && i < KUIJS__PREVIEWS; i++)
    {
        if (js->previews[i].ui != NULL) kui_deinit(js->previews[i].ui);
        free(js->previews[i].built);
    }
    free(js->previews);
    js->previews = NULL;
}

static const JSCFunctionListEntry kuijs__native[] = {
    JS_CFUNC_DEF("begin", 0, kuijs__n_begin),
    JS_CFUNC_DEF("end", 0, kuijs__n_end),
    JS_CFUNC_DEF("open", 3, kuijs__n_open),
    JS_CFUNC_DEF("leaf", 3, kuijs__n_leaf),
    JS_CFUNC_DEF("close", 0, kuijs__n_close),
    JS_CFUNC_DEF("text", 3, kuijs__n_text),
    JS_CFUNC_DEF("setText", 2, kuijs__n_set_text),
    JS_CFUNC_DEF("setStyle", 2, kuijs__n_set_style),
    JS_CFUNC_DEF("setId", 2, kuijs__n_set_id),
    JS_CFUNC_DEF("setValue", 2, kuijs__n_set_value),
    JS_CFUNC_DEF("getValue", 1, kuijs__n_get_value),
    JS_CFUNC_DEF("setPlaceholder", 2, kuijs__n_set_placeholder),
    JS_CFUNC_DEF("setAttr", 3, kuijs__n_set_attr),
    JS_CFUNC_DEF("setPaint", 2, kuijs__n_set_paint),
    JS_CFUNC_DEF("setJsPaint", 1, kuijs__n_set_js_paint),
    JS_CFUNC_DEF("paintKeep", 1, kuijs__n_paint_keep),
    JS_CFUNC_DEF("paintSize", 1, kuijs__n_paint_size),
    JS_CFUNC_DEF("paintBegin", 1, kuijs__n_paint_begin),
    JS_CFUNC_DEF("paintEnd", 1, kuijs__n_paint_end),
    JS_CFUNC_DEF("paintEvents", 1, kuijs__n_paint_events),
    JS_CFUNC_DEF("paintHits", 1, kuijs__n_paint_hits),
    JS_CFUNC_DEF("paintStyle", 1, kuijs__n_paint_style),
    JS_CFUNC_DEF("color", 1, kuijs__n_color),
    JS_CFUNC_DEF("time", 0, kuijs__n_time),
    JS_CFUNC_DEF("setData", 2, kuijs__n_set_data),
    JS_CFUNC_DEF("changed", 1, kuijs__n_changed),
    JS_CFUNC_DEF("submitted", 1, kuijs__n_submitted),
    JS_CFUNC_DEF("focus", 1, kuijs__n_focus),
    JS_CFUNC_DEF("focused", 1, kuijs__n_focused),
    JS_CFUNC_DEF("setDisabled", 2, kuijs__n_set_disabled),
    JS_CFUNC_DEF("setDraggable", 2, kuijs__n_set_draggable),
    JS_CFUNC_DEF("setWheel", 2, kuijs__n_set_wheel),
    JS_CFUNC_DEF("wheeled", 1, kuijs__n_wheeled),
    JS_CFUNC_DEF("setSizeClasses", 2, kuijs__n_set_size_classes),
    JS_CFUNC_DEF("clicked", 1, kuijs__n_clicked),
    JS_CFUNC_DEF("happened", 1, kuijs__n_happened),
    JS_CFUNC_DEF("pressed", 2, kuijs__n_pressed),
    JS_CFUNC_DEF("keys", 1, kuijs__n_keys),
    JS_CFUNC_DEF("mods", 0, kuijs__n_mods),
    JS_CFUNC_DEF("dragged", 1, kuijs__n_dragged),
    JS_CFUNC_DEF("bounds", 1, kuijs__n_bounds),
    JS_CFUNC_DEF("componentBegin", 2, kuijs__n_component_begin),
    JS_CFUNC_DEF("componentEnd", 0, kuijs__n_component_end),
    JS_CFUNC_DEF("componentKeep", 0, kuijs__n_component_keep),
    JS_CFUNC_DEF("untracked", 0, kuijs__n_untracked),
    JS_CFUNC_DEF("keeping", 0, kuijs__n_keeping),
    JS_CFUNC_DEF("sameClosure", 2, kuijs__n_same_closure),
    JS_CFUNC_DEF("addRules", 1, kuijs__n_add_rules),
    JS_CFUNC_DEF("animating", 0, kuijs__n_animating),
    JS_CFUNC_DEF("hostIndex", 1, kuijs__n_host_index),
    JS_CFUNC_DEF("hostFields", 1, kuijs__n_host_fields),
    JS_CFUNC_DEF("hostRead", 2, kuijs__n_host_read),
    JS_CFUNC_DEF("hostWrite", 3, kuijs__n_host_write),
    JS_CFUNC_DEF("layout", 4, kuijs__n_layout),
    JS_CFUNC_DEF("editOpen", 1, kuijs__n_edit_open),
    JS_CFUNC_DEF("editComponents", 1, kuijs__n_edit_components),
    JS_CFUNC_DEF("editTree", 2, kuijs__n_edit_tree),
    JS_CFUNC_DEF("editSetAttr", 4, kuijs__n_edit_set_attr),
    JS_CFUNC_DEF("editSetText", 3, kuijs__n_edit_set_text),
    JS_CFUNC_DEF("editInsert", 5, kuijs__n_edit_insert),
    JS_CFUNC_DEF("editRemove", 2, kuijs__n_edit_remove),
    JS_CFUNC_DEF("editMove", 4, kuijs__n_edit_move),
    JS_CFUNC_DEF("editPart", 3, kuijs__n_edit_get_part),
    JS_CFUNC_DEF("editSetPart", 4, kuijs__n_edit_set_part),
    JS_CFUNC_DEF("editComponent", 4, kuijs__n_edit_component),
    JS_CFUNC_DEF("editHistory", 2, kuijs__n_edit_history),
    JS_CFUNC_DEF("editCheck", 1, kuijs__n_edit_check),
    JS_CFUNC_DEF("editText", 1, kuijs__n_edit_text),
    JS_CFUNC_DEF("editExport", 1, kuijs__n_edit_export),
    JS_CFUNC_DEF("editValue", 1, kuijs__n_edit_value),
    JS_CFUNC_DEF("editSave", 2, kuijs__n_edit_save),
    JS_CFUNC_DEF("editSamples", 2, kuijs__n_edit_samples),
    JS_CFUNC_DEF("editPartValue", 3, kuijs__n_edit_part_value),
    JS_CFUNC_DEF("editReadFile", 1, kuijs__n_edit_read_file),
    JS_CFUNC_DEF("editWriteFile", 2, kuijs__n_edit_write_file),
    JS_CFUNC_DEF("preview", 7, kuijs__n_preview),
    JS_CFUNC_DEF("previewClicked", 1, kuijs__n_preview_clicked),
    JS_CFUNC_DEF("previewDrag", 1, kuijs__n_preview_drag),
    JS_CFUNC_DEF("previewBox", 2, kuijs__n_preview_box),
    JS_CFUNC_DEF("previewBoxModel", 2, kuijs__n_preview_box_model),
    JS_CFUNC_DEF("previewAnchor", 2, kuijs__n_preview_anchor),
    JS_CFUNC_DEF("editDownload", 2, kuijs__n_edit_download),
    JS_CFUNC_DEF("previewDrop", 5, kuijs__n_preview_drop),
};

static int kuijs__native_init(JSContext * ctx, JSModuleDef * m)
{
    return JS_SetModuleExportList(ctx, m, kuijs__native, (int)(sizeof(kuijs__native) / sizeof(kuijs__native[0])));
}

/* ---- ffi (after quickjs-ffi) ---- */

#ifndef KUIJS_NO_FFI

// a call's result: small integers widened to a word (libffi's ffi_arg)
#ifdef KUIJS__FFI_LIBFFI
typedef ffi_arg kuijs__retword;
#else
typedef uintptr_t kuijs__retword;
#endif

#ifdef KUIJS__FFI_LIBFFI
static ffi_type * kuijs__ffi_type(const kuijs__ctype t)
{
    switch (t)
    {
        case kuijs__c_void: return &ffi_type_void;
        case kuijs__c_bool: return sizeof(_Bool) == 1 ? &ffi_type_uint8 : &ffi_type_uint32;
        case kuijs__c_i8: return &ffi_type_sint8;
        case kuijs__c_u8: return &ffi_type_uint8;
        case kuijs__c_i16: return &ffi_type_sint16;
        case kuijs__c_u16: return &ffi_type_uint16;
        case kuijs__c_i32: return &ffi_type_sint32;
        case kuijs__c_u32: return &ffi_type_uint32;
        case kuijs__c_i64: return &ffi_type_sint64;
        case kuijs__c_u64: return &ffi_type_uint64;
        case kuijs__c_long: return &ffi_type_slong;
        case kuijs__c_ulong: return &ffi_type_ulong;
        case kuijs__c_size: return sizeof(size_t) == 8 ? &ffi_type_uint64 : &ffi_type_uint32;
        case kuijs__c_float: return &ffi_type_float;
        case kuijs__c_double: return &ffi_type_double;
        default: return &ffi_type_pointer;
    }
}
#endif

static int kuijs__parse_ctype(JSContext * const ctx, JSValueConst v, kuijs__ctype * const out)
{
    size_t n = 0;
    const char * const s = JS_ToCStringLen(ctx, &n, v);
    if (s == NULL) return -1;
    const int r = kuijs__ctype_named(s, n, out);
    if (r < 0) JS_ThrowTypeError(ctx, "ffi: unknown type '%s'", s);
    JS_FreeCString(ctx, s);
    return r;
}

static void * kuijs__ptr(JSContext * const ctx, JSValueConst v)
{
    if (JS_IsNull(v) || JS_IsUndefined(v)) return NULL;
    double d = 0;
    JS_ToFloat64(ctx, &d, v);
    return (void *)(uintptr_t)d;
}

static JSValue kuijs__new_ptr(JSContext * const ctx, const void * const p)
{
    return p == NULL ? JS_NULL : JS_NewFloat64(ctx, (double)(uintptr_t)p);
}

// a JS value into C memory (a type's size, at least a word); strings: a C
// string to free after (*temp)
static int kuijs__to_c(JSContext * const ctx, const kuijs__ctype t, JSValueConst v, void * const out, const char ** const temp)
{
    int64_t i = 0;
    double d = 0;
    switch (t)
    {
        case kuijs__c_float:
        case kuijs__c_double:
            if (JS_ToFloat64(ctx, &d, v) < 0) return -1;
            if (t == kuijs__c_float) *(float *)out = (float)d;
            else *(double *)out = d;
            return 0;
        case kuijs__c_pointer:
            *(void **)out = kuijs__ptr(ctx, v);
            return 0;
        case kuijs__c_string:
            *temp = JS_IsNull(v) || JS_IsUndefined(v) ? NULL : JS_ToCString(ctx, v);
            *(const char **)out = *temp;
            return 0;
        case kuijs__c_bool:
            *(_Bool *)out = JS_ToBool(ctx, v) ? 1 : 0;
            return 0;
        default:
            if (JS_ToInt64Ext(ctx, &i, v) < 0) return -1;
            switch (t)
            {
                case kuijs__c_i8: *(int8_t *)out = (int8_t)i; break;
                case kuijs__c_u8: *(uint8_t *)out = (uint8_t)i; break;
                case kuijs__c_i16: *(int16_t *)out = (int16_t)i; break;
                case kuijs__c_u16: *(uint16_t *)out = (uint16_t)i; break;
                case kuijs__c_i32: *(int32_t *)out = (int32_t)i; break;
                case kuijs__c_u32: *(uint32_t *)out = (uint32_t)i; break;
                case kuijs__c_long: *(long *)out = (long)i; break;
                case kuijs__c_ulong: *(unsigned long *)out = (unsigned long)i; break;
                case kuijs__c_size: *(size_t *)out = (size_t)i; break;
                default: *(int64_t *)out = i; break;
            }
            return 0;
    }
}

// C memory (a return: small integers a word) into a JS value
static JSValue kuijs__from_c(JSContext * const ctx, const kuijs__ctype t, const void * const in, const int returned)
{
    const kuijs__retword w = returned ? *(const kuijs__retword *)in : 0;
    switch (t)
    {
        case kuijs__c_void: return JS_UNDEFINED;
        case kuijs__c_bool: return JS_NewBool(ctx, returned ? w != 0 : *(const _Bool *)in);
        case kuijs__c_i8: return JS_NewInt32(ctx, returned ? (int8_t)w : *(const int8_t *)in);
        case kuijs__c_u8: return JS_NewInt32(ctx, returned ? (uint8_t)w : *(const uint8_t *)in);
        case kuijs__c_i16: return JS_NewInt32(ctx, returned ? (int16_t)w : *(const int16_t *)in);
        case kuijs__c_u16: return JS_NewInt32(ctx, returned ? (uint16_t)w : *(const uint16_t *)in);
        case kuijs__c_i32: return JS_NewInt32(ctx, returned ? (int32_t)w : *(const int32_t *)in);
        case kuijs__c_u32: return JS_NewUint32(ctx, returned ? (uint32_t)w : *(const uint32_t *)in);
        case kuijs__c_i64: return JS_NewInt64(ctx, *(const int64_t *)in);
        case kuijs__c_u64: return JS_NewFloat64(ctx, (double)*(const uint64_t *)in);
        case kuijs__c_long: return JS_NewInt64(ctx, *(const long *)in);
        case kuijs__c_ulong: return JS_NewFloat64(ctx, (double)*(const unsigned long *)in);
        case kuijs__c_size: return JS_NewFloat64(ctx, (double)*(const size_t *)in);
        case kuijs__c_float: return JS_NewFloat64(ctx, *(const float *)in);
        case kuijs__c_double: return JS_NewFloat64(ctx, *(const double *)in);
        case kuijs__c_pointer: return kuijs__new_ptr(ctx, *(void * const *)in);
        case kuijs__c_string:
        {
            const char * const s = *(const char * const *)in;
            return s != NULL ? JS_NewString(ctx, s) : JS_NULL;
        }
    }
    return JS_UNDEFINED;
}

/* ---- the web's calls: through the function table, from JS ---- */

#ifdef KUIJS__FFI_WASM

EM_JS_DEPS(kuijs, "$getWasmTableEntry,$addFunction,$removeFunction,$UTF8ToString");

// fn called with cells' values (8 bytes each), its result into ret; sig:
// the wasm types, the result's first (i, j, f, d; v)
EM_JS(void, kuijs__wasm_call, (void * fn, const char * sig, void * ret, void * cells), {
    const f = getWasmTableEntry(fn);
    const s = UTF8ToString(sig);
    const args = [];
    for (let i = 1; i < s.length; i++) {
        const p = cells + (i - 1) * 8;
        const c = s[i];
        args.push(c === 'j' ? HEAP64[p >> 3] : c === 'f' ? HEAPF32[p >> 2] : c === 'd' ? HEAPF64[p >> 3] : HEAP32[p >> 2]);
    }
    const r = f(...args);
    const c = s[0];
    if (c === 'i') HEAP32[ret >> 2] = r;
    else if (c === 'j') HEAP64[ret >> 3] = r;
    else if (c === 'f') HEAPF32[ret >> 2] = r;
    else if (c === 'd') HEAPF64[ret >> 3] = r;
});

// a C function (its table index) of sig that calls the callback cb: its
// arguments into cells, kuijs__wasm_callback_run, its result after them
EM_JS(int, kuijs__wasm_callback_new, (void * cb, const char * sig, void * cells), {
    const s = UTF8ToString(sig);
    const n = s.length - 1;
    const call = function () {
        for (let i = 0; i < n; i++) {
            const p = cells + i * 8;
            const c = s[i + 1];
            const v = arguments[i];
            if (c === 'j') HEAP64[p >> 3] = v;
            else if (c === 'f') HEAPF32[p >> 2] = v;
            else if (c === 'd') HEAPF64[p >> 3] = v;
            else HEAP32[p >> 2] = v;
        }
        _kuijs__wasm_callback_run(cb);
        const p = cells + n * 8;
        const c = s[0];
        if (c === 'j') return HEAP64[p >> 3];
        if (c === 'f') return HEAPF32[p >> 2];
        if (c === 'd') return HEAPF64[p >> 3];
        if (c === 'i') return HEAP32[p >> 2];
    };
    return addFunction(call, s);
});

EM_JS(void, kuijs__wasm_callback_free, (int fn), { removeFunction(fn); });

static char kuijs__wasm_type(const kuijs__ctype t)
{
    switch (t)
    {
        case kuijs__c_void: return 'v';
        case kuijs__c_float: return 'f';
        case kuijs__c_double: return 'd';
        default: return kuijs__ctype_size(t) == 8 ? 'j' : 'i';
    }
}

// a value (of t, at v) as wasm has it, in a cell; promote: as a variadic
// argument (a float a double)
static void kuijs__wasm_cell(const kuijs__ctype t, const void * const v, void * const out, const int promote)
{
    switch (kuijs__wasm_type(t))
    {
        case 'f':
            if (promote) *(double *)out = *(const float *)v;
            else *(float *)out = *(const float *)v;
            return;
        case 'd': *(double *)out = *(const double *)v; return;
        case 'j': memcpy(out, v, 8); return;
        default:
        {
            int32_t i;
            switch (t)
            {
                case kuijs__c_bool: i = *(const _Bool *)v; break;
                case kuijs__c_i8: i = *(const int8_t *)v; break;
                case kuijs__c_u8: i = *(const uint8_t *)v; break;
                case kuijs__c_i16: i = *(const int16_t *)v; break;
                case kuijs__c_u16: i = *(const uint16_t *)v; break;
                case kuijs__c_pointer: case kuijs__c_string: i = (int32_t)(uintptr_t)*(void * const *)v; break;
                default: memcpy(&i, v, 4); break;
            }
            *(int32_t *)out = i;
            return;
        }
    }
}

#endif // KUIJS__FFI_WASM

/* ---- signatures ---- */

// a signature: return and argument types (nfixed: a variadic function's
// fixed ones; nargs otherwise), and its call prepared (libffi's, or wasm's)
typedef struct kuijs__sig
{
    kuijs__ctype ret;
    kuijs__ctype * args;
    int nargs, nfixed;
#ifdef KUIJS__FFI_LIBFFI
    ffi_cif cif;
    ffi_type ** ffi_args;
#endif
#ifdef KUIJS__FFI_WASM
    // its wasm types, the result's first (a variadic one's last: an i32,
    // its arguments' buffer)
    char * wasm;
#endif
} kuijs__sig;

static int kuijs__sig_alloc(JSContext * const ctx, kuijs__sig * const sig, const int nargs)
{
    memset(sig, 0, sizeof(*sig));
    sig->nargs = sig->nfixed = nargs;
    sig->args = (kuijs__ctype *)calloc((size_t)nargs + 1, sizeof(kuijs__ctype));
    if (sig->args != NULL) return 0;
    JS_ThrowOutOfMemory(ctx);
    return -1;
}

// a signature from JS: ret and args' type names
static int kuijs__sig_types(JSContext * const ctx, kuijs__sig * const sig, const int nfixed, JSValueConst ret, const int nargs, JSValueConst * const args)
{
    if (kuijs__sig_alloc(ctx, sig, nargs) < 0) return -1;
    if (nfixed >= 0 && nfixed < nargs) sig->nfixed = nfixed;
    if (kuijs__parse_ctype(ctx, ret, &sig->ret) < 0) return -1;
    for (int i = 0; i < nargs; i++)
    {
        if (kuijs__parse_ctype(ctx, args[i], &sig->args[i]) < 0) return -1;
        if (sig->args[i] == kuijs__c_void)
        {
            JS_ThrowTypeError(ctx, "ffi: void argument");
            return -1;
        }
        // (variadic arguments promoted, as C's are)
        if (i >= sig->nfixed && sig->args[i] == kuijs__c_float) sig->args[i] = kuijs__c_double;
        else if (i >= sig->nfixed && kuijs__ctype_size(sig->args[i]) < sizeof(int)) sig->args[i] = kuijs__c_i32;
    }
    return 0;
}

// a signature from C's (a typed adapter's)
static int kuijs__sig_typed(JSContext * const ctx, kuijs__sig * const sig, const kuijs__typed * const t)
{
    if (kuijs__sig_alloc(ctx, sig, t->nargs) < 0) return -1;
    sig->ret = t->ret;
    memcpy(sig->args, t->args, (size_t)t->nargs * sizeof(kuijs__ctype));
    return 0;
}

static int kuijs__sig_matches(const kuijs__sig * const sig, const kuijs__typed * const t)
{
    if (sig->nfixed < sig->nargs || sig->nargs != t->nargs) return 0;
    if (kuijs__ctype_class(sig->ret) != kuijs__ctype_class(t->ret)) return 0;
    for (int i = 0; i < t->nargs; i++) if (kuijs__ctype_class(sig->args[i]) != kuijs__ctype_class(t->args[i])) return 0;
    return 1;
}

// its call prepared, for libffi or wasm (not needed by typed adapters)
static int kuijs__sig_prepare(JSContext * const ctx, kuijs__sig * const sig)
{
#if defined(KUIJS__FFI_LIBFFI)
    sig->ffi_args = (ffi_type **)calloc((size_t)sig->nargs + 1, sizeof(ffi_type *));
    if (sig->ffi_args == NULL)
    {
        JS_ThrowOutOfMemory(ctx);
        return -1;
    }
    for (int i = 0; i < sig->nargs; i++) sig->ffi_args[i] = kuijs__ffi_type(sig->args[i]);
    const ffi_status status = sig->nfixed < sig->nargs ?
        ffi_prep_cif_var(&sig->cif, FFI_DEFAULT_ABI, (unsigned)sig->nfixed, (unsigned)sig->nargs, kuijs__ffi_type(sig->ret), sig->ffi_args) :
        ffi_prep_cif(&sig->cif, FFI_DEFAULT_ABI, (unsigned)sig->nargs, kuijs__ffi_type(sig->ret), sig->ffi_args);
    if (status != FFI_OK)
    {
        JS_ThrowTypeError(ctx, "ffi: a signature libffi can't call");
        return -1;
    }
    return 0;
#elif defined(KUIJS__FFI_WASM)
    sig->wasm = (char *)malloc((size_t)sig->nfixed + 3);
    if (sig->wasm == NULL)
    {
        JS_ThrowOutOfMemory(ctx);
        return -1;
    }
    int n = 0;
    sig->wasm[n++] = kuijs__wasm_type(sig->ret);
    for (int i = 0; i < sig->nfixed; i++) sig->wasm[n++] = kuijs__wasm_type(sig->args[i]);
    if (sig->nfixed < sig->nargs) sig->wasm[n++] = 'i';
    sig->wasm[n] = '\0';
    return 0;
#else
    (void)sig;
    JS_ThrowTypeError(ctx, "ffi: no typed adapter for this signature (KUIJS_ADAPTER, KUIJS_CALLBACKS)");
    return -1;
#endif
}

static void kuijs__sig_free(kuijs__sig * const sig)
{
    free(sig->args);
    sig->args = NULL;
#ifdef KUIJS__FFI_LIBFFI
    free(sig->ffi_args);
    sig->ffi_args = NULL;
#endif
#ifdef KUIJS__FFI_WASM
    free(sig->wasm);
    sig->wasm = NULL;
#endif
}

/* ---- CFunction ---- */

typedef struct kuijs__function
{
    kuijs__sig sig;
    void * fn;
    // its typed adapter (else libffi's call, or wasm's)
    const kuijs_adapter * adapter;
} kuijs__function;

static void kuijs__function_finalizer(JSRuntime * rt, JSValue v)
{
    kuijs * const js = (kuijs *)JS_GetRuntimeOpaque(rt);
    kuijs__function * const f = (kuijs__function *)JS_GetOpaque(v, js->function_class);
    if (f == NULL) return;
    kuijs__sig_free(&f->sig);
    free(f);
}

// a symbol: registered (kuijs_register; its adapter), else the app's own
// (or handle's)
static void * kuijs__find(kuijs * const js, void * const handle, const char * const name, const kuijs_adapter ** const adapter)
{
    *adapter = NULL;
    if (handle == NULL)
    {
        for (size_t i = 0; i < js->symbols_n; i++)
        {
            if (strcmp(js->symbols[i].name, name) != 0) continue;
            *adapter = js->symbols[i].adapter;
            return js->symbols[i].pointer;
        }
    }
#ifdef KUIJS__DL
    return dlsym(handle != NULL ? handle : RTLD_DEFAULT, name);
#else
    return NULL;
#endif
}

// new CFunction([handle,] name, nfixed, ret, ...args), or new
// CFunction(name) for one registered with its adapter
static JSValue kuijs__function_new(JSContext * ctx, JSValueConst target, int argc, JSValueConst * argv)
{
    kuijs * const js = kuijs__of(ctx);
    int at = 0;
    void * handle = NULL;
    if (argc > 0 && !JS_IsString(argv[0]))
    {
        handle = kuijs__ptr(ctx, argv[0]);
        at = 1;
    }
    if (argc < at + 1 || (argc < at + 3 && argc != 1)) return JS_ThrowTypeError(ctx, "new CFunction([handle,] name, nfixed, ret, ...args)");
    const char * const name = JS_ToCString(ctx, argv[at]);
    if (name == NULL) return JS_EXCEPTION;
    const kuijs_adapter * typed = NULL;
    void * const fn = kuijs__find(js, handle, name, &typed);
    kuijs__function * const f = fn != NULL ? (kuijs__function *)calloc(1, sizeof(kuijs__function)) : NULL;
    JSValue r = JS_UNDEFINED;
    kuijs__typed t;
    if (fn == NULL) r = JS_ThrowReferenceError(ctx, "ffi: no C function '%s' (kuijs_register it, or export it from the app)", name);
    else if (f == NULL) r = JS_ThrowOutOfMemory(ctx);
    else if (typed != NULL && kuijs__parse_signature(typed->signature, &t) < 0) r = JS_ThrowTypeError(ctx, "ffi: '%s''s adapter has an unknown signature", name);
    else if (argc == 1)
    {
        if (typed == NULL) r = JS_ThrowTypeError(ctx, "ffi: '%s' has no signature (kuijs_register_typed): new CFunction(name, nfixed, ret, ...args)", name);
        else if (kuijs__sig_typed(ctx, &f->sig, &t) < 0) r = JS_EXCEPTION;
    }
    else
    {
        int32_t nfixed = 0;
        if (JS_ToInt32(ctx, &nfixed, argv[at + 1]) < 0 || kuijs__sig_types(ctx, &f->sig, nfixed, argv[at + 2], argc - at - 3, argv + at + 3) < 0) r = JS_EXCEPTION;
        else if (typed != NULL && !kuijs__sig_matches(&f->sig, &t)) r = JS_ThrowTypeError(ctx, "ffi: '%s' is %s", name, typed->signature);
    }
    JS_FreeCString(ctx, name);
    if (f != NULL && JS_IsUndefined(r))
    {
        f->fn = fn;
        // its call: an adapter of its signature, else libffi's or wasm's
        f->adapter = typed;
        for (size_t i = 0; f->adapter == NULL && i < js->adapters_n; i++)
        {
            if (kuijs__sig_matches(&f->sig, &js->adapters[i])) f->adapter = (const kuijs_adapter *)js->adapters[i].what;
        }
        if (f->adapter == NULL && kuijs__sig_prepare(ctx, &f->sig) < 0) r = JS_EXCEPTION;
    }
    if (!JS_IsUndefined(r))
    {
        if (f != NULL)
        {
            kuijs__sig_free(&f->sig);
            free(f);
        }
        return r;
    }
    JSValue proto = JS_GetPropertyStr(ctx, target, "prototype");
    JSValue obj = JS_NewObjectProtoClass(ctx, proto, js->function_class);
    JS_FreeValue(ctx, proto);
    JS_SetOpaque(obj, f);
    return obj;
}

#ifdef KUIJS__FFI_WASM
// fixed arguments a cell each; variadic ones in a buffer (promoted, each at
// its alignment), its pointer the last argument
static int kuijs__wasm_invoke(const kuijs__sig * const sig, void * const fn, void ** const values, void * const ret)
{
    uint64_t * const cells = (uint64_t *)calloc((size_t)sig->nfixed + 1, 8);
    unsigned char * const va = sig->nfixed < sig->nargs ? (unsigned char *)calloc((size_t)(sig->nargs - sig->nfixed) + 1, 8) : NULL;
    if (cells == NULL || (sig->nfixed < sig->nargs && va == NULL))
    {
        free(cells);
        free(va);
        return -1;
    }
    for (int i = 0; i < sig->nfixed; i++) kuijs__wasm_cell(sig->args[i], values[i], &cells[i], 0);
    if (va != NULL)
    {
        size_t at = 0;
        for (int i = sig->nfixed; i < sig->nargs; i++)
        {
            const char c = sig->args[i] == kuijs__c_float ? 'd' : kuijs__wasm_type(sig->args[i]);
            const size_t size = c == 'j' || c == 'd' ? 8u : 4u;
            at = (at + size - 1) & ~(size - 1);
            kuijs__wasm_cell(sig->args[i], values[i], va + at, 1);
            at += size;
        }
        *(int32_t *)&cells[sig->nfixed] = (int32_t)(uintptr_t)va;
    }
    kuijs__wasm_call(fn, sig->wasm, ret, cells);
    free(cells);
    free(va);
    return 0;
}
#endif

// .invoke(...values)
static JSValue kuijs__function_invoke(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    kuijs * const js = kuijs__of(ctx);
    kuijs__function * const f = (kuijs__function *)JS_GetOpaque2(ctx, self, js->function_class);
    if (f == NULL) return JS_EXCEPTION;
    if (argc != f->sig.nargs) return JS_ThrowTypeError(ctx, "ffi: expected %d arguments, got %d", f->sig.nargs, argc);
    // (each argument a 16-byte slot; strings' C copies freed after)
    union { int64_t i; double d; long double ld; void * p; } * const slots = calloc((size_t)argc + 1, 16);
    void ** const values = (void **)calloc((size_t)argc + 1, sizeof(void *));
    const char ** const temps = (const char **)calloc((size_t)argc + 1, sizeof(const char *));
    JSValue result = JS_UNDEFINED;
    if (slots == NULL || values == NULL || temps == NULL) result = JS_ThrowOutOfMemory(ctx);
    else
    {
        int ok = 1;
        for (int i = 0; i < argc && ok; i++)
        {
            values[i] = &slots[i];
            ok = kuijs__to_c(ctx, f->sig.args[i], argv[i], &slots[i], &temps[i]) == 0;
        }
        if (!ok) result = JS_EXCEPTION;
        else
        {
            union { kuijs__retword w; int64_t i; double d; void * p; char bytes[16]; } ret;
            memset(&ret, 0, sizeof(ret));
            if (f->adapter != NULL) f->adapter->call(f->fn, &ret, values);
#if defined(KUIJS__FFI_LIBFFI)
            else ffi_call(&f->sig.cif, FFI_FN(f->fn), &ret, values);
#elif defined(KUIJS__FFI_WASM)
            else if (kuijs__wasm_invoke(&f->sig, f->fn, values, &ret) < 0) ok = 0;
#endif
            result = ok ? kuijs__from_c(ctx, f->sig.ret, &ret, 1) : JS_ThrowOutOfMemory(ctx);
        }
    }
    for (int i = 0; temps != NULL && i < argc; i++) if (temps[i] != NULL) JS_FreeCString(ctx, temps[i]);
    free(slots);
    free(values);
    free((void *)temps);
    return result;
}

/* ---- CCallback ---- */

typedef struct kuijs__callback
{
    kuijs__sig sig;
    // its C function: a registered callbacks' slot, or made for it
    void * code;
    kuijs_callbacks * table;
    int slot;
#ifdef KUIJS__FFI_LIBFFI
    ffi_closure * closure;
#endif
#ifdef KUIJS__FFI_WASM
    // its arguments' cells, its result's after them; its table index
    uint64_t * cells;
    void ** cell_args;
    int wasm_fn;
#endif
    JSContext * ctx;
    JSValue fn;
} kuijs__callback;

// a C call of a callback (args: pointers to its arguments): the JS
// function's result into ret (small integers a word)
static void kuijs__callback_run(kuijs__callback * const cb, void * const ret, void ** const args)
{
    JSContext * const ctx = cb->ctx;
    const size_t ret_size = kuijs__ctype_size(cb->sig.ret) > sizeof(kuijs__retword) ? kuijs__ctype_size(cb->sig.ret) : sizeof(kuijs__retword);
    JSValue * const values = (JSValue *)calloc((size_t)cb->sig.nargs + 1, sizeof(JSValue));
    if (values == NULL || JS_IsUndefined(cb->fn))
    {
        free(values);
        memset(ret, 0, ret_size);
        return;
    }
    for (int i = 0; i < cb->sig.nargs; i++) values[i] = kuijs__from_c(ctx, cb->sig.args[i], args[i], 0);
    JSValue r = JS_Call(ctx, cb->fn, JS_UNDEFINED, cb->sig.nargs, values);
    for (int i = 0; i < cb->sig.nargs; i++) JS_FreeValue(ctx, values[i]);
    free(values);
    if (JS_IsException(r))
    {
        kuijs__exception(kuijs__of(ctx));
        memset(ret, 0, ret_size);
        return;
    }
    const kuijs__ctype t = cb->sig.ret;
    if (t != kuijs__c_void)
    {
        union { int64_t i; double d; float f; void * p; char bytes[16]; } v;
        memset(&v, 0, sizeof(v));
        const char * temp = NULL;
        kuijs__to_c(ctx, t, r, &v, &temp);
        if (t == kuijs__c_float || t == kuijs__c_double || t == kuijs__c_pointer || t == kuijs__c_string || kuijs__ctype_size(t) == 8)
        {
            memcpy(ret, &v, kuijs__ctype_size(t));
        }
        else
        {
            int64_t i = 0;
            JS_ToInt64Ext(ctx, &i, r);
            *(kuijs__retword *)ret = (kuijs__retword)i;
        }
        // (a string's C copy can't outlive this: returned strings are the app's)
        if (temp != NULL) JS_FreeCString(ctx, temp);
    }
    JS_FreeValue(ctx, r);
}

#ifdef KUIJS__FFI_LIBFFI
static void kuijs__callback_ffi(ffi_cif * cif, void * ret, void ** args, void * data)
{
    (void)cif;
    kuijs__callback_run((kuijs__callback *)data, ret, args);
}
#endif

#ifdef KUIJS__FFI_WASM
EMSCRIPTEN_KEEPALIVE void kuijs__wasm_callback_run(void * data);
EMSCRIPTEN_KEEPALIVE void kuijs__wasm_callback_run(void * const data)
{
    kuijs__callback * const cb = (kuijs__callback *)data;
    kuijs__callback_run(cb, &cb->cells[cb->sig.nargs], cb->cell_args);
}
#endif

KUIJS_EXPORT void kuijs_callbacks_call(kuijs_callbacks * const callbacks, const int slot, void * const ret, void ** const args)
{
    kuijs__callback * const cb = callbacks != NULL && slot >= 0 && slot < callbacks->n ? (kuijs__callback *)callbacks->slots[slot] : NULL;
    if (cb != NULL) kuijs__callback_run(cb, ret, args);
    else memset(ret, 0, 2 * sizeof(long long));
}

static void kuijs__callback_free(JSRuntime * const rt, kuijs__callback * const cb)
{
    if (cb->table != NULL) cb->table->slots[cb->slot] = NULL;
    cb->table = NULL;
#ifdef KUIJS__FFI_LIBFFI
    if (cb->closure != NULL) ffi_closure_free(cb->closure);
    cb->closure = NULL;
#endif
#ifdef KUIJS__FFI_WASM
    if (cb->wasm_fn != 0) kuijs__wasm_callback_free(cb->wasm_fn);
    cb->wasm_fn = 0;
    free(cb->cells);
    free(cb->cell_args);
    cb->cells = NULL;
    cb->cell_args = NULL;
#endif
    cb->code = NULL;
    JS_FreeValueRT(rt, cb->fn);
    cb->fn = JS_UNDEFINED;
    kuijs__sig_free(&cb->sig);
}

static void kuijs__callback_finalizer(JSRuntime * rt, JSValue v)
{
    kuijs * const js = (kuijs *)JS_GetRuntimeOpaque(rt);
    kuijs__callback * const cb = (kuijs__callback *)JS_GetOpaque(v, js->callback_class);
    if (cb == NULL) return;
    kuijs__callback_free(rt, cb);
    free(cb);
}

// its C function: a free slot of registered callbacks of its signature,
// else a closure (libffi), or a function added to the table (wasm)
static int kuijs__callback_code(JSContext * const ctx, kuijs * const js, kuijs__callback * const cb)
{
    for (size_t i = 0; i < js->callbacks_n; i++)
    {
        if (!kuijs__sig_matches(&cb->sig, &js->callbacks[i])) continue;
        kuijs_callbacks * const table = (kuijs_callbacks *)js->callbacks[i].what;
        for (int k = 0; k < table->n; k++)
        {
            if (table->slots[k] != NULL) continue;
            table->slots[k] = cb;
            cb->table = table;
            cb->slot = k;
            cb->code = (void *)table->functions[k];
            return 0;
        }
    }
#if defined(KUIJS__FFI_LIBFFI)
    if (kuijs__sig_prepare(ctx, &cb->sig) < 0) return -1;
    cb->closure = (ffi_closure *)ffi_closure_alloc(sizeof(ffi_closure), &cb->code);
    if (cb->closure == NULL || ffi_prep_closure_loc(cb->closure, &cb->sig.cif, kuijs__callback_ffi, cb, cb->code) != FFI_OK)
    {
        JS_ThrowInternalError(ctx, "ffi: no closure");
        return -1;
    }
    return 0;
#elif defined(KUIJS__FFI_WASM)
    if (cb->sig.nfixed < cb->sig.nargs)
    {
        JS_ThrowTypeError(ctx, "ffi: no variadic callbacks on the web");
        return -1;
    }
    if (kuijs__sig_prepare(ctx, &cb->sig) < 0) return -1;
    cb->cells = (uint64_t *)calloc((size_t)cb->sig.nargs + 1, 8);
    cb->cell_args = (void **)calloc((size_t)cb->sig.nargs + 1, sizeof(void *));
    if (cb->cells == NULL || cb->cell_args == NULL)
    {
        JS_ThrowOutOfMemory(ctx);
        return -1;
    }
    for (int i = 0; i < cb->sig.nargs; i++) cb->cell_args[i] = &cb->cells[i];
    cb->wasm_fn = kuijs__wasm_callback_new(cb, cb->sig.wasm, cb->cells);
    cb->code = (void *)(uintptr_t)cb->wasm_fn;
    return 0;
#else
    JS_ThrowTypeError(ctx, "ffi: no callbacks of this signature left (KUIJS_CALLBACKS, kuijs_register_callbacks)");
    return -1;
#endif
}

// new CCallback(fn, nfixed, ret, ...args): .pointer, .free()
static JSValue kuijs__callback_new(JSContext * ctx, JSValueConst target, int argc, JSValueConst * argv)
{
    kuijs * const js = kuijs__of(ctx);
    if (argc < 3 || !JS_IsFunction(ctx, argv[0])) return JS_ThrowTypeError(ctx, "new CCallback(fn, nfixed, ret, ...args)");
    int32_t nfixed = 0;
    if (JS_ToInt32(ctx, &nfixed, argv[1]) < 0) return JS_EXCEPTION;
    kuijs__callback * const cb = (kuijs__callback *)calloc(1, sizeof(kuijs__callback));
    if (cb == NULL) return JS_ThrowOutOfMemory(ctx);
    cb->ctx = ctx;
    cb->fn = JS_DupValue(ctx, argv[0]);
    if (kuijs__sig_types(ctx, &cb->sig, nfixed, argv[2], argc - 3, argv + 3) < 0 || kuijs__callback_code(ctx, js, cb) < 0)
    {
        kuijs__callback_free(JS_GetRuntime(ctx), cb);
        free(cb);
        return JS_EXCEPTION;
    }
    JSValue proto = JS_GetPropertyStr(ctx, target, "prototype");
    JSValue obj = JS_NewObjectProtoClass(ctx, proto, js->callback_class);
    JS_FreeValue(ctx, proto);
    JS_SetOpaque(obj, cb);
    return obj;
}

static JSValue kuijs__callback_pointer(JSContext * ctx, JSValueConst self)
{
    kuijs__callback * const cb = (kuijs__callback *)JS_GetOpaque2(ctx, self, kuijs__of(ctx)->callback_class);
    if (cb == NULL) return JS_EXCEPTION;
    return kuijs__new_ptr(ctx, cb->code);
}

static JSValue kuijs__callback_free_js(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)argc, (void)argv;
    kuijs__callback * const cb = (kuijs__callback *)JS_GetOpaque2(ctx, self, kuijs__of(ctx)->callback_class);
    if (cb == NULL) return JS_EXCEPTION;
    kuijs__callback_free(JS_GetRuntime(ctx), cb);
    return JS_UNDEFINED;
}

/* ---- memory ---- */

static JSValue kuijs__ffi_malloc(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    int64_t n = 0;
    if (JS_ToInt64Ext(ctx, &n, KUIJS__ARG(0)) < 0) return JS_EXCEPTION;
    return kuijs__new_ptr(ctx, malloc(n > 0 ? (size_t)n : 1u));
}

static JSValue kuijs__ffi_free(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    free(kuijs__ptr(ctx, KUIJS__ARG(0)));
    return JS_UNDEFINED;
}

static JSValue kuijs__ffi_sizeof(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    kuijs__ctype t;
    if (kuijs__parse_ctype(ctx, KUIJS__ARG(0), &t) < 0) return JS_EXCEPTION;
    return JS_NewInt32(ctx, (int)kuijs__ctype_size(t));
}

// read(type, pointer), write(type, pointer, value)
static JSValue kuijs__ffi_read(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    kuijs__ctype t;
    if (kuijs__parse_ctype(ctx, KUIJS__ARG(0), &t) < 0) return JS_EXCEPTION;
    void * const p = kuijs__ptr(ctx, KUIJS__ARG(1));
    if (p == NULL) return JS_ThrowTypeError(ctx, "ffi: read from null");
    return kuijs__from_c(ctx, t, p, 0);
}

static JSValue kuijs__ffi_write(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    kuijs__ctype t;
    if (kuijs__parse_ctype(ctx, KUIJS__ARG(0), &t) < 0) return JS_EXCEPTION;
    if (t == kuijs__c_string) return JS_ThrowTypeError(ctx, "ffi: write a string's pointer (newString)");
    void * const p = kuijs__ptr(ctx, KUIJS__ARG(1));
    if (p == NULL) return JS_ThrowTypeError(ctx, "ffi: write to null");
    union { int64_t i; double d; void * p; char bytes[16]; } v;
    const char * temp = NULL;
    if (kuijs__to_c(ctx, t, KUIJS__ARG(2), &v, &temp) < 0) return JS_EXCEPTION;
    memcpy(p, &v, kuijs__ctype_size(t));
    return JS_UNDEFINED;
}

static JSValue kuijs__ffi_read_string(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    const char * const s = (const char *)kuijs__ptr(ctx, KUIJS__ARG(0));
    return s != NULL ? JS_NewString(ctx, s) : JS_NULL;
}

static JSValue kuijs__ffi_new_string(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    size_t n = 0;
    const char * const s = JS_ToCStringLen(ctx, &n, KUIJS__ARG(0));
    if (s == NULL) return JS_EXCEPTION;
    char * const d = (char *)malloc(n + 1);
    if (d != NULL) memcpy(d, s, n + 1);
    JS_FreeCString(ctx, s);
    return kuijs__new_ptr(ctx, d);
}

#ifdef KUIJS__DL
static JSValue kuijs__ffi_dlopen(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    const char * const path = kuijs__str(ctx, KUIJS__ARG(0));
    int32_t flags = RTLD_NOW;
    if (argc > 1) JS_ToInt32(ctx, &flags, argv[1]);
    void * const h = dlopen(path, flags);
    kuijs__unstr(ctx, path);
    return kuijs__new_ptr(ctx, h);
}

static JSValue kuijs__ffi_dlsym(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    const char * const name = kuijs__str(ctx, KUIJS__ARG(1));
    if (name == NULL) return JS_ThrowTypeError(ctx, "dlsym(handle, name)");
    const kuijs_adapter * adapter;
    void * const p = kuijs__find(kuijs__of(ctx), kuijs__ptr(ctx, KUIJS__ARG(0)), name, &adapter);
    kuijs__unstr(ctx, name);
    return kuijs__new_ptr(ctx, p);
}

static JSValue kuijs__ffi_dlclose(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    void * const h = kuijs__ptr(ctx, KUIJS__ARG(0));
    return JS_NewInt32(ctx, h != NULL ? dlclose(h) : -1);
}

static JSValue kuijs__ffi_dlerror(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self, (void)argc, (void)argv;
    const char * const e = dlerror();
    return e != NULL ? JS_NewString(ctx, e) : JS_NULL;
}
#endif

static const JSCFunctionListEntry kuijs__function_proto[] = {
    JS_CFUNC_DEF("invoke", 0, kuijs__function_invoke),
};

static const JSCFunctionListEntry kuijs__callback_proto[] = {
    JS_CGETSET_DEF("pointer", kuijs__callback_pointer, NULL),
    JS_CFUNC_DEF("free", 0, kuijs__callback_free_js),
};

static const JSCFunctionListEntry kuijs__ffi_funcs[] = {
    JS_CFUNC_DEF("malloc", 1, kuijs__ffi_malloc),
    JS_CFUNC_DEF("free", 1, kuijs__ffi_free),
    JS_CFUNC_DEF("sizeof", 1, kuijs__ffi_sizeof),
    JS_CFUNC_DEF("read", 2, kuijs__ffi_read),
    JS_CFUNC_DEF("write", 3, kuijs__ffi_write),
    JS_CFUNC_DEF("readString", 1, kuijs__ffi_read_string),
    JS_CFUNC_DEF("newString", 1, kuijs__ffi_new_string),
#ifdef KUIJS__DL
    JS_CFUNC_DEF("dlopen", 2, kuijs__ffi_dlopen),
    JS_CFUNC_DEF("dlsym", 2, kuijs__ffi_dlsym),
    JS_CFUNC_DEF("dlclose", 1, kuijs__ffi_dlclose),
    JS_CFUNC_DEF("dlerror", 0, kuijs__ffi_dlerror),
    JS_PROP_INT32_DEF("RTLD_LAZY", RTLD_LAZY, JS_PROP_CONFIGURABLE),
    JS_PROP_INT32_DEF("RTLD_NOW", RTLD_NOW, JS_PROP_CONFIGURABLE),
    JS_PROP_INT32_DEF("RTLD_GLOBAL", RTLD_GLOBAL, JS_PROP_CONFIGURABLE),
    JS_PROP_INT32_DEF("RTLD_LOCAL", RTLD_LOCAL, JS_PROP_CONFIGURABLE),
#endif
};

static int kuijs__ffi_init(JSContext * ctx, JSModuleDef * m)
{
    kuijs * const js = kuijs__of(ctx);
    JSValue fproto = JS_NewObject(ctx);
    JS_SetPropertyFunctionList(ctx, fproto, kuijs__function_proto, 1);
    JSValue fctor = JS_NewCFunction2(ctx, kuijs__function_new, "CFunction", 3, JS_CFUNC_constructor, 0);
    JS_SetConstructor(ctx, fctor, fproto);
    JS_SetClassProto(ctx, js->function_class, fproto);
    JSValue cproto = JS_NewObject(ctx);
    JS_SetPropertyFunctionList(ctx, cproto, kuijs__callback_proto, 2);
    JSValue cctor = JS_NewCFunction2(ctx, kuijs__callback_new, "CCallback", 3, JS_CFUNC_constructor, 0);
    JS_SetConstructor(ctx, cctor, cproto);
    JS_SetClassProto(ctx, js->callback_class, cproto);
    JS_SetModuleExport(ctx, m, "CFunction", fctor);
    JS_SetModuleExport(ctx, m, "CCallback", cctor);
    return JS_SetModuleExportList(ctx, m, kuijs__ffi_funcs, (int)(sizeof(kuijs__ffi_funcs) / sizeof(kuijs__ffi_funcs[0])));
}

#else

KUIJS_EXPORT void kuijs_callbacks_call(kuijs_callbacks * const callbacks, const int slot, void * const ret, void ** const args)
{
    (void)callbacks, (void)slot, (void)args;
    memset(ret, 0, 2 * sizeof(long long));
}

#endif // KUIJS_NO_FFI

/* ---- modules ---- */

// a module's JS compiled (a module value; JS_EXCEPTION): .jsx turned to
// JS first
static JSValue kuijs__compile_value(JSContext * const ctx, const char * const name, const char * const source, const size_t len)
{
    const size_t n = strlen(name);
    char * js_text = NULL;
    const char * text = source;
    size_t text_n = len;
    if (n > 4 && strcmp(name + n - 4, ".jsx") == 0)
    {
        char * error = NULL;
        js_text = kuijs_jsx(source, len, name, &error);
        if (js_text == NULL)
        {
            JS_ThrowSyntaxError(ctx, "%s", error != NULL ? error : "JSX");
            free(error);
            return JS_EXCEPTION;
        }
        text = js_text;
        text_n = strlen(js_text);
    }
    JSValue v = JS_Eval(ctx, text, text_n, name, JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY);
    free(js_text);
    return v;
}

// (a module the loader gives QuickJS: it keeps it)
static JSModuleDef * kuijs__compile(JSContext * const ctx, const char * const name, const char * const source, const size_t len)
{
    JSValue v = kuijs__compile_value(ctx, name, source, len);
    if (JS_IsException(v)) return NULL;
    JSModuleDef * const m = (JSModuleDef *)JS_VALUE_GET_PTR(v);
    JS_FreeValue(ctx, v);
    return m;
}

static JSModuleDef * kuijs__load_module(JSContext * ctx, const char * name, void * opaque)
{
    (void)opaque;
    if (strcmp(name, "kui:native") == 0)
    {
        JSModuleDef * const m = JS_NewCModule(ctx, name, kuijs__native_init);
        if (m != NULL) JS_AddModuleExportList(ctx, m, kuijs__native, (int)(sizeof(kuijs__native) / sizeof(kuijs__native[0])));
        return m;
    }
    if (strcmp(name, "kui") == 0) return kuijs__compile(ctx, "kui", kuijs__runtime_js, sizeof(kuijs__runtime_js) - 1);
    if (strcmp(name, "koivg") == 0) return kvgjs_module(ctx, name);
#ifndef KUIJS_NO_FFI
    if (strcmp(name, "ffi") == 0)
    {
        JSModuleDef * const m = JS_NewCModule(ctx, name, kuijs__ffi_init);
        if (m == NULL) return NULL;
        JS_AddModuleExport(ctx, m, "CFunction");
        JS_AddModuleExport(ctx, m, "CCallback");
        JS_AddModuleExportList(ctx, m, kuijs__ffi_funcs, (int)(sizeof(kuijs__ffi_funcs) / sizeof(kuijs__ffi_funcs[0])));
        return m;
    }
#endif
    // (a layout file: its components, kuilayout.h's)
    const size_t name_n = strlen(name);
    const kuijs * const owner = kuijs__of(ctx);
    if ((name_n > 8u && strcmp(name + name_n - 8u, ".kui.jsx") == 0) ||
        (owner->options.is_layout != NULL && owner->options.is_layout(owner->options.userdata, name)))
        return kuijs__layout_module(ctx, name);
    size_t len = 0;
    char * const source = kuijs__read(kuijs__of(ctx), name, &len);
    if (source == NULL)
    {
        JS_ThrowReferenceError(ctx, "can't load module '%s'", name);
        return NULL;
    }
    // (a file it imports: kept for kuijs_file)
    (void)kuijs__file_id(kuijs__of(ctx), name);
    JSModuleDef * const m = kuijs__compile(ctx, name, source, len);
    free(source);
    return m;
}

static JSValue kuijs__console(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv, int magic)
{
    (void)self;
    kuijs * const js = kuijs__of(ctx);
    size_t n = 0, cap = 256;
    char * line = (char *)malloc(cap);
    if (line == NULL) return JS_UNDEFINED;
    line[0] = '\0';
    for (int i = 0; i < argc; i++)
    {
        const char * const s = JS_ToCString(ctx, argv[i]);
        const char * const t = s != NULL ? s : "?";
        const size_t k = strlen(t);
        if (n + k + 2 > cap)
        {
            cap = (n + k + 2) * 2;
            char * const grown = (char *)realloc(line, cap);
            if (grown == NULL) break;
            line = grown;
        }
        if (i > 0) line[n++] = ' ';
        memcpy(line + n, t, k + 1);
        n += k;
        if (s != NULL) JS_FreeCString(ctx, s);
    }
    kuijs__print(js, line, magic);
    free(line);
    return JS_UNDEFINED;
}

/* ---- the host's api ---- */

// the pending jobs (promises) run; 0, or -1 on an exception
static int kuijs__jobs(kuijs * const js)
{
    for (;;)
    {
        JSContext * ctx;
        const int r = JS_ExecutePendingJob(js->rt, &ctx);
        if (r == 0) return 0;
        if (r < 0)
        {
            kuijs__exception(js);
            return -1;
        }
    }
}

static kuijs_result kuijs__start(kuijs * const js)
{
    js->rt = JS_NewRuntime();
    if (js->rt == NULL) return kuijs_alloc;
    JS_SetRuntimeOpaque(js->rt, js);
    if (js->options.memory_limit > 0) JS_SetMemoryLimit(js->rt, js->options.memory_limit);
#ifdef __EMSCRIPTEN__
    // (JS's stack within C's, which is small on the web: -sSTACK_SIZE)
    JS_SetMaxStackSize(js->rt, (emscripten_stack_get_current() - emscripten_stack_get_end()) * 3 / 4);
#endif
    JS_SetModuleLoaderFunc(js->rt, NULL, kuijs__load_module, js);
    js->ctx = JS_NewContext(js->rt);
    if (js->ctx == NULL) return kuijs_alloc;
    JS_SetContextOpaque(js->ctx, js);
    js->kvg = kvgjs_init(js->ctx);
    if (js->kvg == NULL) return kuijs_alloc;
    kvgjs_set_direct(js->kvg, 0);
    // (its colors' helpers: in kui's space)
    kvgjs_set_srgb(js->kvg, kui_colors(js->ui) == kui_colors_srgb);
#ifndef KUIJS_NO_FFI
    JS_NewClassID(js->rt, &js->function_class);
    JS_NewClassID(js->rt, &js->callback_class);
    const JSClassDef fdef = { .class_name = "CFunction", .finalizer = kuijs__function_finalizer };
    const JSClassDef cdef = { .class_name = "CCallback", .finalizer = kuijs__callback_finalizer };
    JS_NewClass(js->rt, js->function_class, &fdef);
    JS_NewClass(js->rt, js->callback_class, &cdef);
#endif
    // console.log, .warn, .error
    JSValue global = JS_GetGlobalObject(js->ctx);
    JSValue console = JS_NewObject(js->ctx);
    JS_SetPropertyStr(js->ctx, console, "log", JS_NewCFunctionMagic(js->ctx, kuijs__console, "log", 1, JS_CFUNC_generic_magic, 0));
    JS_SetPropertyStr(js->ctx, console, "warn", JS_NewCFunctionMagic(js->ctx, kuijs__console, "warn", 1, JS_CFUNC_generic_magic, 1));
    JS_SetPropertyStr(js->ctx, console, "error", JS_NewCFunctionMagic(js->ctx, kuijs__console, "error", 1, JS_CFUNC_generic_magic, 1));
    JS_SetPropertyStr(js->ctx, global, "console", console);
    JS_FreeValue(js->ctx, global);
    // (the runtime first: it sets the JSX transform's globals)
    const char boot[] = "import \"kui\";";
    JSValue v = JS_Eval(js->ctx, boot, sizeof(boot) - 1, "<kuijs>", JS_EVAL_TYPE_MODULE);
    if (JS_IsException(v))
    {
        kuijs__exception(js);
        return kuijs_error;
    }
    JS_FreeValue(js->ctx, v);
    return kuijs__jobs(js) == 0 ? kuijs_ok : kuijs_error;
}

static void kuijs__previews_free(kuijs * js);

static void kuijs__stop(kuijs * const js)
{
    kuijs__previews_free(js);
    for (size_t i = 0; i < js->layouts_n; i++)
    {
        kuilayout_doc_deinit_alloc(js->layouts[i].doc, &mems_system_allocator);
        free(js->layouts[i].file);
    }
    free(js->layouts);
    js->layouts = NULL, js->layouts_n = js->layouts_cap = 0;
    kvgjs_deinit(js->kvg);
    js->kvg = NULL;
    if (js->ctx != NULL) JS_FreeContext(js->ctx);
    if (js->rt != NULL) JS_FreeRuntime(js->rt);
    js->ctx = NULL;
    js->rt = NULL;
}

// (canvases not rendered in the last frame: kui's painter for them gone)
static void kuijs__prune_canvases(kuijs * const js, const kvg_bool all)
{
    size_t kept = 0;
    for (size_t i = 0; i < js->canvases_n; i++)
    {
        kuijs__canvas * const c = &js->canvases[i];
        if (!all && c->frame == js->frames)
        {
            js->canvases[kept++] = *c;
            continue;
        }
        kui_set_painter(js->ui, c->el, NULL, NULL);
        kui_listen(js->ui, c->el, NULL, NULL);
        kvgjs_recording_free(&c->drawn);
        kvgjs_recording_free(&c->next);
        free(c->events);
        free(c->probing);
        free(c->hits);
    }
    js->canvases_n = kept;
}

static kuijs_result kuijs__call_global(kuijs * js, const char * name);

// kui laid out: JS's painters paint (recorded) at their canvases' sizes
static void kuijs__laid_out(kui * ui, void * userdata)
{
    kuijs * const js = (kuijs *)userdata;
    // (the probes' hits, frame by frame as koivg has them, in order: each
    // probe answered by the first frame that tested it, into its canvas)
    if (js->probes_n > 0 && kvg_get_api() != NULL)
    {
        kvg_u64 tested = 0;
        while (js->probes_n > 0 && kvg_next_hits(&tested) == kvg_ok && tested != 0)
        {
            size_t kept = 0;
            for (size_t i = 0; i < js->probes_n; i++)
            {
                struct kuijs__probe * const p = &js->probes[i];
                kvg_hit hits[KVG_MAX_HITS];
                kvg_size n = 0;
                kvg_u64 frame = 0;
                if (kvg_get_hits(p->probe.id, hits, KVG_MAX_HITS, &n, &frame) != kvg_ok || frame == 0)
                {
                    js->probes[kept++] = *p;
                    continue;
                }
                kuijs__canvas * const c = kuijs__canvas_of(js, p->el);
                if (c == NULL) continue;
                struct kuijs__hit h = { .event = p->event };
                for (kvg_size k = 0; k < n; k++)
                {
                    if (hits[k].id >> 16 != c->hit_base) continue;
                    h.ids[h.n] = hits[k].id & 0xffffu;
                    h.colors[h.n] = hits[k].color;
                    h.distances[h.n++] = hits[k].distance;
                }
                // (a standing probe's: given, as a move's, only when what's
                // under the pointer changed)
                if (p->event.kind == KUIJS__HOVER)
                {
                    if (!c->hovered || (c->hover_known && c->hover_n == h.n && memcmp(c->hover_ids, h.ids, h.n * sizeof(kvg_u32)) == 0)) continue;
                    h.event.kind = -1;
                }
                if (!kuijs__grow((void **)&c->hits, &c->hits_cap, c->hits_n + 1, sizeof(*c->hits))) continue;
                c->hits[c->hits_n++] = h;
                c->hover_known = kvg_true;
                c->hover_n = h.n;
                memcpy(c->hover_ids, h.ids, h.n * sizeof(kvg_u32));
            }
            js->probes_n = kept;
        }
        // (one koivg never answers, say its frames dropped: given up on)
        size_t kept = 0;
        for (size_t i = 0; i < js->probes_n; i++)
        {
            if (++js->probes[i].age < 16u) js->probes[kept++] = js->probes[i];
        }
        js->probes_n = kept;
        kvg_hit_probe probes[KVG_MAX_HIT_PROBES];
        for (size_t i = 0; i < js->probes_n; i++) probes[i] = js->probes[i].probe;
        kvg_set_hit_probes(probes, js->probes_n);
    }
    // (the pointer moved over a canvas: an event of its own)
    layz_point at;
    const kvg_bool known = kui_pointer(ui, &at);
    for (size_t i = 0; i < js->canvases_n; i++)
    {
        kuijs__canvas * const c = &js->canvases[i];
        const kvg_bool over = known && kui_hovered(ui, c->el);
        if (over && (!c->hovered || at.x != c->pointer.x || at.y != c->pointer.y)
            && kuijs__grow((void **)&c->events, &c->events_cap, c->events_n + 1, sizeof(kuijs__event)))
        {
            float x, y;
            kui_paint_box(ui, c->el, &x, &y, NULL, NULL);
            c->events[c->events_n++] = (kuijs__event){ -1, at.x - x, at.y - y, at.x - c->pointer.x, at.y - c->pointer.y, 0, 0 };
        }
        if (over)
        {
            float x, y;
            kui_paint_box(ui, c->el, &x, &y, NULL, NULL);
            c->hover_at = (layz_point){ at.x - x, at.y - y };
        }
        else c->hover_known = kvg_false;
        c->hovered = over;
        c->pointer = at;
    }
    if (js->ctx != NULL && js->canvases_n > 0) kuijs__call_global(js, "__kuiPaint");
}

KUIJS_EXPORT kuijs_result kuijs_init(kuijs ** const out, kui * const ui, const kuijs_options * const options)
{
    if (out == NULL || ui == NULL) return kuijs_error;
    kuijs * const js = (kuijs *)calloc(1, sizeof(kuijs));
    if (js == NULL) return kuijs_alloc;
    js->ui = ui;
    if (options != NULL) js->options = *options;
    kui_on_laid_out(ui, kuijs__laid_out, js);
    // (the layout editor's previews: a layout's kui drawn in an element)
    (void)kui_add_painter(ui, "kuilayout-preview", kuijs__preview_paint, js);
    const kuijs_result r = kuijs__start(js);
    if (r != kuijs_ok)
    {
        kuijs_deinit(js);
        return r;
    }
    *out = js;
    return kuijs_ok;
}

KUIJS_EXPORT void kuijs_deinit(kuijs * const js)
{
    if (js == NULL) return;
    kui_on_laid_out(js->ui, NULL, NULL);
    (void)kui_add_painter(js->ui, "kuilayout-preview", NULL, NULL);
    kuijs__prune_canvases(js, kvg_true);
    free(js->canvases);
    kuijs__stop(js);
    for (size_t i = 0; i < js->symbols_n; i++) free(js->symbols[i].name);
    free(js->symbols);
    free(js->adapters);
    free(js->callbacks);
    for (size_t i = 0; i < js->bindings_n; i++)
    {
        free(js->bindings[i].name);
        free(js->bindings[i].fields);
    }
    free(js->bindings);
    for (size_t i = 0; i < js->json_hosts_n; i++)
    {
        free(js->json_hosts[i].name);
        free(js->json_hosts[i].json);
    }
    free(js->json_hosts);
    free(js->entry);
    free(js->entry_source);
    free(js->data);
    free(js->error);
    for (unsigned i = 0; i < js->files_n; i++) free(js->files[i]);
    free(js->files);
    free(js);
}

// a module's source run (its promise waited on: top-level await)
static kuijs_result kuijs__run(kuijs * const js, const char * const name, const char * const source, const size_t len)
{
    JSValue module = kuijs__compile_value(js->ctx, name, source, len);
    if (JS_IsException(module))
    {
        kuijs__exception(js);
        return kuijs_error;
    }
    // (its value given to JS_EvalFunction)
    JSValue v = JS_EvalFunction(js->ctx, module);
    if (JS_IsException(v))
    {
        kuijs__exception(js);
        return kuijs_error;
    }
    if (kuijs__jobs(js) != 0)
    {
        JS_FreeValue(js->ctx, v);
        return kuijs_error;
    }
    if (JS_PromiseState(js->ctx, v) == JS_PROMISE_REJECTED)
    {
        JS_Throw(js->ctx, JS_PromiseResult(js->ctx, v));
        JS_FreeValue(js->ctx, v);
        kuijs__exception(js);
        return kuijs_error;
    }
    JS_FreeValue(js->ctx, v);
    return kuijs_ok;
}

KUIJS_EXPORT kuijs_result kuijs_load(kuijs * const js, const char * const path)
{
    if (js == NULL || path == NULL) return kuijs_error;
    size_t len = 0;
    char * const source = kuijs__read(js, path, &len);
    // (its own file first, for kuijs_file)
    if (source != NULL) (void)kuijs__file_id(js, path);
    if (source == NULL)
    {
        free(js->error);
        js->error = kuijs__strdup("can't read the script");
        kuijs__print(js, js->error, 1);
        return kuijs_error;
    }
    if (js->entry != path)
    {
        char * const entry = kuijs__strdup(path);
        free(js->entry);
        js->entry = entry;
        free(js->entry_source);
        js->entry_source = NULL;
    }
    const kuijs_result r = kuijs__run(js, path, source, len);
    free(source);
    return r;
}

KUIJS_EXPORT kuijs_result kuijs_load_source(kuijs * const js, const char * const name, const char * const source)
{
    if (js == NULL || name == NULL || source == NULL) return kuijs_error;
    if (js->entry != name)
    {
        char * const entry = kuijs__strdup(name);
        free(js->entry);
        js->entry = entry;
    }
    if (js->entry_source != source)
    {
        char * const copy = kuijs__strdup(source);
        free(js->entry_source);
        js->entry_source = copy;
    }
    return kuijs__run(js, name, source, strlen(source));
}

// the app's data into its context (globalThis.__kuiData: useData's)
static kuijs_result kuijs__apply_data(kuijs * const js, const char * const json, const size_t len)
{
    JSValue v = JS_NULL;
    if (json != NULL)
    {
        // (JS_ParseJSON wants its text 0-ended)
        char * const text = (char *)malloc(len + 1);
        if (text == NULL) return kuijs_alloc;
        memcpy(text, json, len);
        text[len] = '\0';
        v = JS_ParseJSON(js->ctx, text, len, "<data>");
        free(text);
        if (JS_IsException(v))
        {
            kuijs__exception(js);
            return kuijs_error;
        }
    }
    JSValue global = JS_GetGlobalObject(js->ctx);
    JS_SetPropertyStr(js->ctx, global, "__kuiData", v);
    JS_FreeValue(js->ctx, global);
    return kuijs_ok;
}

static int kuijs__exists(const char * const path)
{
    FILE * const f = fopen(path, "rb");
    if (f != NULL) fclose(f);
    return f != NULL;
}

KUIJS_EXPORT void kuijs_find_app(const char * const name, const char ** const app, const char ** const data, char * const app_buf,
    char * const data_buf, const size_t cap)
{
    *app = name;
    const size_t n = strlen(name);
    const int jsx = n >= 4 && strcmp(name + n - 4, ".jsx") == 0;
    const int json = n >= 5 && strcmp(name + n - 5, ".json") == 0;
    // (its name: less .jsx or .json)
    const size_t stem = jsx ? n - 4 : json ? n - 5 : n;
    if (stem + 6 > cap) return;
    if (json && *data == NULL) *data = name;
    if (!jsx && (json || !kuijs__exists(name)))
    {
        memcpy(app_buf, name, stem);
        memcpy(app_buf + stem, ".jsx", 5);
        *app = app_buf;
    }
    if (*data != NULL) return;
    memcpy(data_buf, name, stem);
    memcpy(data_buf + stem, ".json", 6);
    if (kuijs__exists(data_buf)) *data = data_buf;
}

// json parsed into the global object's table[name] (merge: through
// __kuiJsonMerge, over what's there)
static kuijs_result kuijs__json_into(kuijs * const js, const char * const table, const char * const name, const char * const json, const size_t len, const int merge)
{
    char * const text = (char *)malloc(len + 1);
    if (text == NULL) return kuijs_alloc;
    memcpy(text, json, len);
    text[len] = '\0';
    JSValue v = JS_ParseJSON(js->ctx, text, len, "<host>");
    free(text);
    if (JS_IsException(v))
    {
        kuijs__exception(js);
        return kuijs_error;
    }
    JSValue global = JS_GetGlobalObject(js->ctx);
    kuijs_result r = kuijs_ok;
    if (merge)
    {
        JSValue fn = JS_GetPropertyStr(js->ctx, global, "__kuiJsonMerge");
        JSValue args[2] = { JS_NewString(js->ctx, name), v };
        JSValue out = JS_IsFunction(js->ctx, fn) ? JS_Call(js->ctx, fn, JS_UNDEFINED, 2, args) : JS_UNDEFINED;
        if (JS_IsException(out)) kuijs__exception(js), r = kuijs_error;
        JS_FreeValue(js->ctx, out);
        JS_FreeValue(js->ctx, args[0]);
        JS_FreeValue(js->ctx, v);
        JS_FreeValue(js->ctx, fn);
    }
    else
    {
        // (the table made here when the runtime hasn't run yet)
        JSValue t = JS_GetPropertyStr(js->ctx, global, table);
        if (!JS_IsObject(t))
        {
            JS_FreeValue(js->ctx, t);
            t = JS_NewObject(js->ctx);
            JS_SetPropertyStr(js->ctx, global, table, JS_DupValue(js->ctx, t));
        }
        JS_SetPropertyStr(js->ctx, t, name, v);
        JS_FreeValue(js->ctx, t);
    }
    JS_FreeValue(js->ctx, global);
    return r;
}

KUIJS_EXPORT kuijs_result kuijs_host_json(kuijs * const js, const char * const name, const char * const json, const size_t len)
{
    if (js == NULL || js->ctx == NULL || name == NULL || json == NULL) return kuijs_error;
    const kuijs_result r = kuijs__json_into(js, "__kuiJsonHosts", name, json, len, 0);
    if (r != kuijs_ok) return r;
    // (kept for a reload)
    struct kuijs__json_host * h = NULL;
    for (size_t i = 0; i < js->json_hosts_n && h == NULL; i++) if (strcmp(js->json_hosts[i].name, name) == 0) h = &js->json_hosts[i];
    if (h == NULL)
    {
        if (js->json_hosts_n == js->json_hosts_cap)
        {
            const size_t cap = js->json_hosts_cap > 0 ? js->json_hosts_cap * 2 : 4;
            struct kuijs__json_host * const grown = (struct kuijs__json_host *)realloc(js->json_hosts, cap * sizeof(*grown));
            if (grown == NULL) return kuijs_alloc;
            js->json_hosts = grown, js->json_hosts_cap = cap;
        }
        char * const n = kuijs__strdup(name);
        if (n == NULL) return kuijs_alloc;
        h = &js->json_hosts[js->json_hosts_n++];
        *h = (struct kuijs__json_host){ .name = n };
    }
    char * const copy = (char *)malloc(len + 1);
    if (copy == NULL) return kuijs_alloc;
    memcpy(copy, json, len);
    copy[len] = '\0';
    free(h->json);
    h->json = copy, h->len = len;
    return kuijs_ok;
}

KUIJS_EXPORT kuijs_result kuijs_host_merge(kuijs * const js, const char * const name, const char * const json, const size_t len)
{
    if (js == NULL || js->ctx == NULL || name == NULL || json == NULL) return kuijs_error;
    return kuijs__json_into(js, NULL, name, json, len, 1);
}

// table's value at key (or the array itself: key NULL) as JSON, emptied
static char * kuijs__take_json(kuijs * const js, const char * const table, const char * const key)
{
    if (js == NULL || js->ctx == NULL) return NULL;
    JSValue global = JS_GetGlobalObject(js->ctx);
    JSValue t = JS_GetPropertyStr(js->ctx, global, table);
    JSValue v = key != NULL ? JS_GetPropertyStr(js->ctx, t, key) : JS_DupValue(js->ctx, t);
    char * out = NULL;
    int64_t n = 0;
    const int some = key != NULL ? JS_IsObject(v) : (JS_GetLength(js->ctx, v, &n) == 0 && n > 0);
    if (some)
    {
        JSValue text = JS_JSONStringify(js->ctx, v, JS_UNDEFINED, JS_UNDEFINED);
        size_t len = 0;
        const char * const s = JS_IsString(text) ? JS_ToCStringLen(js->ctx, &len, text) : NULL;
        if (s != NULL && (out = (char *)malloc(len + 1)) != NULL) memcpy(out, s, len + 1);
        if (s != NULL) JS_FreeCString(js->ctx, s);
        JS_FreeValue(js->ctx, text);
        if (key != NULL)
        {
            JSAtom atom = JS_NewAtom(js->ctx, key);
            JS_DeleteProperty(js->ctx, t, atom, 0);
            JS_FreeAtom(js->ctx, atom);
        }
        else JS_SetPropertyStr(js->ctx, t, "length", JS_NewInt32(js->ctx, 0));
    }
    JS_FreeValue(js->ctx, v);
    JS_FreeValue(js->ctx, t);
    JS_FreeValue(js->ctx, global);
    return out;
}

KUIJS_EXPORT char * kuijs_host_sets(kuijs * const js, const char * const name)
{
    return name != NULL ? kuijs__take_json(js, "__kuiJsonSets", name) : NULL;
}

KUIJS_EXPORT char * kuijs_take_events(kuijs * const js)
{
    return kuijs__take_json(js, "__kuiEmitted", NULL);
}

KUIJS_EXPORT kuijs_result kuijs_set_data(kuijs * const js, const char * const json, const size_t len)
{
    if (js == NULL || js->ctx == NULL) return kuijs_error;
    const kuijs_result r = kuijs__apply_data(js, json, len);
    if (r != kuijs_ok) return r;
    char * const copy = json != NULL ? (char *)malloc(len + 1) : NULL;
    if (json != NULL && copy == NULL) return kuijs_alloc;
    if (copy != NULL) memcpy(copy, json, len), copy[len] = '\0';
    free(js->data);
    js->data = copy;
    js->data_len = len;
    return kuijs_ok;
}

static kuijs_result kuijs__json_into(kuijs * js, const char * table, const char * name, const char * json, size_t len, int merge);

KUIJS_EXPORT kuijs_result kuijs_reload(kuijs * const js)
{
    if (js == NULL || js->entry == NULL) return kuijs_error;
    kuijs__stop(js);
    const kuijs_result r = kuijs__start(js);
    if (r != kuijs_ok) return r;
    if (js->data != NULL && kuijs__apply_data(js, js->data, js->data_len) != kuijs_ok) return kuijs_error;
    for (size_t i = 0; i < js->json_hosts_n; i++)
        if (kuijs__json_into(js, "__kuiJsonHosts", js->json_hosts[i].name, js->json_hosts[i].json, js->json_hosts[i].len, 0) != kuijs_ok) return kuijs_error;
    return js->entry_source != NULL ? kuijs_load_source(js, js->entry, js->entry_source) : kuijs_load(js, js->entry);
}

KUIJS_EXPORT kuijs_result kuijs_reload_source(kuijs * const js, const char * const source)
{
    if (js == NULL || js->entry == NULL || source == NULL) return kuijs_error;
    char * const copy = kuijs__strdup(source);
    if (copy == NULL) return kuijs_alloc;
    free(js->entry_source);
    js->entry_source = copy;
    return kuijs_reload(js);
}

// a global function of the runtime's called (an exception: kuijs_error)
static kuijs_result kuijs__call_global(kuijs * const js, const char * const name)
{
    JSValue global = JS_GetGlobalObject(js->ctx);
    JSValue fn = JS_GetPropertyStr(js->ctx, global, name);
    JS_FreeValue(js->ctx, global);
    kuijs_result r = kuijs_ok;
    if (JS_IsFunction(js->ctx, fn))
    {
        JSValue v = JS_Call(js->ctx, fn, JS_UNDEFINED, 0, NULL);
        if (JS_IsException(v))
        {
            kuijs__exception(js);
            r = kuijs_error;
        }
        JS_FreeValue(js->ctx, v);
    }
    JS_FreeValue(js->ctx, fn);
    return r;
}

KUIJS_EXPORT kuijs_result kuijs_frame(kuijs * const js)
{
    if (js == NULL || js->ctx == NULL) return kuijs_error;
    for (size_t i = 0; i < js->bindings_n; i++) js->bindings[i].changed = 0u;
    js->frames++;
    kuijs_result r = kuijs__call_global(js, "__kuiFrame");
    kuijs__prune_canvases(js, kvg_false);
    if (kuijs__jobs(js) != 0) r = kuijs_error;
    // (the host's state set in it, written: after a failed render too)
    if (kuijs__call_global(js, "__kuiHostFlush") != kuijs_ok) r = kuijs_error;
    return r;
}

KUIJS_EXPORT kuijs_result kuijs_bind(kuijs * const js, const char * const name, void * const state, const kuijs_field * const fields, const size_t fields_n)
{
    if (js == NULL || name == NULL || state == NULL || (fields == NULL && fields_n > 0) || fields_n > 64) return kuijs_error;
    for (size_t i = 0; i < fields_n; i++)
    {
        if (fields[i].name == NULL || fields[i].type > KUIJS_STRING) return kuijs_error;
    }
    kuijs_field * const copy = (kuijs_field *)malloc((fields_n > 0 ? fields_n : 1) * sizeof(kuijs_field));
    if (copy == NULL) return kuijs_alloc;
    if (fields_n > 0) memcpy(copy, fields, fields_n * sizeof(kuijs_field));
    kuijs__binding * b = NULL;
    for (size_t i = 0; i < js->bindings_n && b == NULL; i++) if (strcmp(js->bindings[i].name, name) == 0) b = &js->bindings[i];
    if (b == NULL)
    {
        if (js->bindings_n == js->bindings_cap)
        {
            const size_t cap = js->bindings_cap > 0 ? js->bindings_cap * 2 : 8;
            kuijs__binding * const grown = (kuijs__binding *)realloc(js->bindings, cap * sizeof(kuijs__binding));
            if (grown == NULL)
            {
                free(copy);
                return kuijs_alloc;
            }
            js->bindings = grown;
            js->bindings_cap = cap;
        }
        char * const n = kuijs__strdup(name);
        if (n == NULL)
        {
            free(copy);
            return kuijs_alloc;
        }
        b = &js->bindings[js->bindings_n++];
        *b = (kuijs__binding){ .name = n };
    }
    else
    {
        free(b->fields);
        // (its fields may be others now: the runtime's view of it made again)
        if (js->ctx != NULL)
        {
            JSValue global = JS_GetGlobalObject(js->ctx);
            JSValue forget = JS_GetPropertyStr(js->ctx, global, "__kuiHostForget");
            if (JS_IsFunction(js->ctx, forget))
            {
                JSValue arg = JS_NewString(js->ctx, name);
                JS_FreeValue(js->ctx, JS_Call(js->ctx, forget, JS_UNDEFINED, 1, &arg));
                JS_FreeValue(js->ctx, arg);
            }
            JS_FreeValue(js->ctx, forget);
            JS_FreeValue(js->ctx, global);
        }
    }
    b->state = (unsigned char *)state;
    b->fields = copy;
    b->fields_n = fields_n;
    b->changed = 0u;
    return kuijs_ok;
}

KUIJS_EXPORT int kuijs_changed(const kuijs * const js, const char * const name, const char * const field)
{
    if (js == NULL || name == NULL) return 0;
    for (size_t i = 0; i < js->bindings_n; i++)
    {
        const kuijs__binding * const b = &js->bindings[i];
        if (strcmp(b->name, name) != 0) continue;
        if (field == NULL) return b->changed != 0u;
        for (size_t k = 0; k < b->fields_n; k++) if (strcmp(b->fields[k].name, field) == 0) return (b->changed >> k & 1u) != 0u;
        return 0;
    }
    return 0;
}

static kuijs_result kuijs__register(kuijs * const js, const char * const name, void * const pointer, const kuijs_adapter * const adapter)
{
    if (js == NULL || name == NULL) return kuijs_error;
    for (size_t i = 0; i < js->symbols_n; i++)
    {
        if (strcmp(js->symbols[i].name, name) != 0) continue;
        js->symbols[i].pointer = pointer;
        js->symbols[i].adapter = adapter;
        return kuijs_ok;
    }
    if (js->symbols_n == js->symbols_cap)
    {
        const size_t cap = js->symbols_cap > 0 ? js->symbols_cap * 2 : 16;
        kuijs__symbol * const grown = (kuijs__symbol *)realloc(js->symbols, cap * sizeof(kuijs__symbol));
        if (grown == NULL) return kuijs_alloc;
        js->symbols = grown;
        js->symbols_cap = cap;
    }
    char * const copy = kuijs__strdup(name);
    if (copy == NULL) return kuijs_alloc;
    js->symbols[js->symbols_n++] = (kuijs__symbol){ copy, pointer, adapter };
    return kuijs_ok;
}

KUIJS_EXPORT kuijs_result kuijs_register(kuijs * const js, const char * const name, void * const pointer)
{
    return kuijs__register(js, name, pointer, NULL);
}

// what has a signature (an adapter, callbacks) added to items, its signature
// parsed (an error kept if it can't be)
static kuijs_result kuijs__add_typed(kuijs * const js, kuijs__typed ** const items, size_t * const n, size_t * const cap,
    const void * const what, const char * const signature)
{
    kuijs__typed t;
    memset(&t, 0, sizeof(t));
    if (kuijs__parse_signature(signature, &t) < 0)
    {
        const char * const s = signature != NULL ? signature : "(null)";
        const size_t len = strlen(s) + 64;
        free(js->error);
        js->error = (char *)malloc(len);
        if (js->error != NULL) snprintf(js->error, len, "kuijs: a signature of unknown types: '%s'", s);
        return kuijs_error;
    }
    t.what = what;
    for (size_t i = 0; i < *n; i++) if ((*items)[i].what == what) return kuijs_ok;
    if (*n == *cap)
    {
        const size_t grown_cap = *cap > 0 ? *cap * 2 : 8;
        kuijs__typed * const grown = (kuijs__typed *)realloc(*items, grown_cap * sizeof(kuijs__typed));
        if (grown == NULL) return kuijs_alloc;
        *items = grown;
        *cap = grown_cap;
    }
    (*items)[(*n)++] = t;
    return kuijs_ok;
}

KUIJS_EXPORT kuijs_result kuijs_register_adapter(kuijs * const js, const kuijs_adapter * const adapter)
{
    if (js == NULL || adapter == NULL || adapter->call == NULL) return kuijs_error;
    return kuijs__add_typed(js, &js->adapters, &js->adapters_n, &js->adapters_cap, adapter, adapter->signature);
}

KUIJS_EXPORT kuijs_result kuijs_register_typed(kuijs * const js, const char * const name, void * const fn, const kuijs_adapter * const adapter)
{
    const kuijs_result r = kuijs_register_adapter(js, adapter);
    return r != kuijs_ok ? r : kuijs__register(js, name, fn, adapter);
}

KUIJS_EXPORT kuijs_result kuijs_register_callbacks(kuijs * const js, kuijs_callbacks * const callbacks)
{
    if (js == NULL || callbacks == NULL || callbacks->functions == NULL || callbacks->slots == NULL) return kuijs_error;
    return kuijs__add_typed(js, &js->callbacks, &js->callbacks_n, &js->callbacks_cap, callbacks, callbacks->signature);
}

KUIJS_EXPORT const char * kuijs_last_error(const kuijs * const js)
{
    return js != NULL ? js->error : NULL;
}

KUIJS_EXPORT JSContext * kuijs_context(kuijs * const js)
{
    return js != NULL ? js->ctx : NULL;
}

#endif // KUIJS_JSX_ONLY

#endif // KUIJS_IMPLEMENTED
#endif // KUIJS_IMPLEMENTATION
