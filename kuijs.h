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
    the ffi module (libffi: any C function by its signature).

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
    bounds(el): an element's box { x, y, width, height } at the last update
    addRules(css), animating()

    Elements are kui's tags (box, text, button, scroll; any other a box) with
    key, class (or className: a string, an array, or { name: on }), style (a
    string, or an object: { marginTop: 4 } is "margin-top: 4px"), id,
    disabled, draggable, ref, autoFocus, and handlers: onClick ({ clicks }),
    onDrag ({ dx, dy }), onMouseDown, onMouseUp, onMouseEnter, onMouseLeave,
    onFocus, onBlur. Handlers are called as the element renders, with what
    kui's last update had. A <text>, or a <button> of only text, holds its
    text; other text is a text element of its own. <input> (one line of
    editable text): value (controlled: kept until the user edits it; their
    edit goes to onChange, and the value next given), or defaultValue,
    placeholder, onChange ({ value }), onSubmit ({ value }: Enter).

THE MODULE "ffi" (after quickjs-ffi: libffi)
    new CFunction(name, nfixed, ret, ...args)     a C function: by a name
        kuijs_register gave, else the app's own symbols (dlsym); or
        new CFunction(handle, name, ...) from dlopen. .invoke(...values)
    new CCallback(fn, nfixed, ret, ...args)       a JS function as a C one:
        .pointer, .free()
    dlopen(path, flags), dlsym(handle, name), dlclose(handle), dlerror()
    malloc(n), free(p), read(type, p), write(type, p, value),
    readString(p), newString(s) (malloc'd), sizeof(type)
    Types: void, bool, char, int8, uint8, int16, uint16, int32, uint32,
    int64, uint64, int, uint, long, ulong, size_t, float, double, pointer,
    string (char *: a JS string in, copied out). nfixed: the fixed
    arguments of a variadic function (all of them otherwise). Pointers are
    numbers.

COMPILING & LINKING
    In one C file, after kui's (KUI_IMPLEMENTATION ...):
        #define KUIJS_IMPLEMENTATION
        #include "kuijs.h"
    Link quickjs-ng (dependencies/quickjs-ng: quickjs.c, dtoa.c, libregexp.c,
    libunicode.c) and libffi (-lffi), or define KUIJS_NO_FFI. KUIJS_JSX_ONLY:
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

#ifndef KUIJS_JSX_ONLY

#include "kui.h"
#include "quickjs.h"

typedef struct kuijs kuijs;

typedef struct kuijs_options
{
    // the JS heap's limit in bytes (0: none)
    size_t memory_limit;
    // console.log's and errors' text (NULL: stdout and stderr)
    void (*print)(void * userdata, const char * text, int is_error);
    void * userdata;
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

// a frame: the mounted element rendered into kui (kui_begin ... kui_end),
// effects and promises run; before kui_update
KUIJS_EXPORT kuijs_result kuijs_frame(kuijs * js);

// a C function or value the ffi module finds by name (before the app's
// symbols)
KUIJS_EXPORT kuijs_result kuijs_register(kuijs * js, const char * name, void * pointer);

// the last error's text (a script's exception with its stack)
KUIJS_EXPORT const char * kuijs_last_error(const kuijs * js);
// its JS context (more modules of the app's own)
KUIJS_EXPORT JSContext * kuijs_context(kuijs * js);

#endif // KUIJS_JSX_ONLY
#endif // KUIJS_H

#ifdef KUIJS_IMPLEMENTATION
#ifndef KUIJS_IMPLEMENTED
#define KUIJS_IMPLEMENTED

#include <stdarg.h>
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

// whitespace in JSX skipped (its newlines kept for later)
static const char * kuijs__skip(kuijs__jsx * const x, const char * p, const char * const end)
{
    while (p < end && kuijs__space(*p))
    {
        if (*p == '\n') x->newlines++;
        p++;
    }
    return p;
}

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

static const char * kuijs__js(kuijs__jsx * x, const char * p, const char * end, char closer);
static const char * kuijs__element(kuijs__jsx * x, const char * p, const char * end);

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

// an element (or fragment) at '<': __jsx(type, props, ...children)
static const char * kuijs__element(kuijs__jsx * const x, const char * p, const char * const end)
{
    const char * const start = p;
    p++;
    p = kuijs__skip(x, p, end);
    const char * name = p;
    while (p < end && (kuijs__ident(*p) || *p == '.' || *p == ':' || *p == '-')) p++;
    const size_t name_n = (size_t)(p - name);
    kuijs__puts(x, "__jsx(");
    if (name_n == 0) kuijs__puts(x, "__jsxFragment");
    else if ((name[0] >= 'a' && name[0] <= 'z') && memchr(name, '.', name_n) == NULL) kuijs__literal(x, name, name_n, 0);
    else kuijs__put(x, name, name_n);

    // attributes: name, name="text", name={expr}, name=<el/>, {...spread}
    int props = 0;
    for (;;)
    {
        p = kuijs__skip(x, p, end);
        if (p >= end) return kuijs__fail(x, start, "unclosed element");
        if (*p == '>' || (*p == '/' && p + 1 < end && p[1] == '>')) break;
        kuijs__puts(x, props == 0 ? ", {" : ", ");
        kuijs__flush_newlines(x);
        props++;
        if (*p == '{')
        {
            p = kuijs__skip(x, p + 1, end);
            if (end - p < 3 || strncmp(p, "...", 3) != 0) return kuijs__fail(x, p, "expected {...spread}");
            kuijs__puts(x, "...(");
            p = kuijs__js(x, p + 3, end, '}');
            if (p == NULL) return NULL;
            kuijs__puts(x, ")");
            p++;
            continue;
        }
        const char * const an = p;
        while (p < end && (kuijs__ident(*p) || *p == '-' || *p == ':')) p++;
        if (p == an) return kuijs__fail(x, p, "expected an attribute");
        kuijs__literal(x, an, (size_t)(p - an), 0);
        kuijs__puts(x, ": ");
        p = kuijs__skip(x, p, end);
        if (p < end && *p == '=')
        {
            p = kuijs__skip(x, p + 1, end);
            if (p < end && (*p == '"' || *p == '\''))
            {
                const char q = *p;
                const char * const v = ++p;
                while (p < end && *p != q) p++;
                if (p >= end) return kuijs__fail(x, v, "unterminated attribute");
                kuijs__literal(x, v, (size_t)(p - v), 1);
                p++;
            }
            else if (p < end && *p == '{')
            {
                kuijs__puts(x, "(");
                p = kuijs__js(x, p + 1, end, '}');
                if (p == NULL) return NULL;
                kuijs__puts(x, ")");
                p++;
            }
            else if (p < end && *p == '<')
            {
                p = kuijs__element(x, p, end);
                if (p == NULL) return NULL;
            }
            else return kuijs__fail(x, p, "expected an attribute's value");
        }
        else kuijs__puts(x, "true");
    }
    if (props > 0) kuijs__puts(x, "}");
    else kuijs__puts(x, ", null");
    if (*p == '/')
    {
        kuijs__puts(x, ")");
        kuijs__flush_newlines(x);
        return p + 2;
    }
    p++;

    // children to </name>
    for (;;)
    {
        const char * t = p;
        while (t < end && *t != '<' && *t != '{') t++;
        if (t >= end) return kuijs__fail(x, start, "unclosed element");
        kuijs__text(x, p, t, 0);
        p = t;
        if (*p == '{')
        {
            // an expression, or a comment ({/* */}, or nothing)
            const char * q = p + 1;
            for (;;)
            {
                while (q < end && kuijs__space(*q)) q++;
                if (q + 1 < end && q[0] == '/' && q[1] == '*')
                {
                    const char * const c = strstr(q + 2, "*/");
                    if (c == NULL || c >= end) return kuijs__fail(x, q, "unclosed comment");
                    for (const char * k = q; k < c; k++) if (*k == '\n') x->newlines++;
                    q = c + 2;
                    continue;
                }
                break;
            }
            if (q < end && *q == '}')
            {
                for (const char * k = p; k < q; k++) if (*k == '\n') x->newlines++;
                p = q + 1;
                continue;
            }
            kuijs__puts(x, ", ");
            kuijs__flush_newlines(x);
            p = kuijs__js(x, p + 1, end, '}');
            if (p == NULL) return NULL;
            p++;
            continue;
        }
        if (p + 1 < end && p[1] == '/')
        {
            const char * q = kuijs__skip(x, p + 2, end);
            const char * const cn = q;
            while (q < end && (kuijs__ident(*q) || *q == '.' || *q == ':' || *q == '-')) q++;
            if ((size_t)(q - cn) != name_n || strncmp(cn, name, name_n) != 0) return kuijs__fail(x, p, "mismatched closing tag");
            q = kuijs__skip(x, q, end);
            if (q >= end || *q != '>') return kuijs__fail(x, q, "expected '>'");
            kuijs__puts(x, ")");
            kuijs__flush_newlines(x);
            return q + 1;
        }
        kuijs__puts(x, ", ");
        kuijs__flush_newlines(x);
        p = kuijs__element(x, p, end);
        if (p == NULL) return NULL;
    }
}

static int kuijs__word(const char * const s, const size_t n, const char * const w) { return strlen(w) == n && strncmp(s, w, n) == 0; }

// JS copied (JSX in it turned to calls) to closer at depth 0 (or end):
// where it stopped (at closer)
static const char * kuijs__js(kuijs__jsx * const x, const char * p, const char * const end, const char closer)
{
    // whether an expression can start here (so '<' is JSX, '/' a regex)
    int expr = 1;
    int depth = 0;
    while (p < end)
    {
        const char c = *p;
        if (kuijs__space(c))
        {
            kuijs__put(x, p, 1);
            p++;
            continue;
        }
        if (c == '/' && p + 1 < end && p[1] == '/')
        {
            const char * q = p;
            while (q < end && *q != '\n') q++;
            kuijs__put(x, p, (size_t)(q - p));
            p = q;
            continue;
        }
        if (c == '/' && p + 1 < end && p[1] == '*')
        {
            const char * const q = strstr(p + 2, "*/");
            if (q == NULL || q + 2 > end) return kuijs__fail(x, p, "unclosed comment");
            kuijs__put(x, p, (size_t)(q + 2 - p));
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
            kuijs__put(x, p, (size_t)(q + 1 - p));
            p = q + 1;
            expr = 0;
            continue;
        }
        if (c == '`')
        {
            // a template: its ${ } JS, perhaps with JSX
            kuijs__put(x, p, 1);
            p++;
            while (p < end && *p != '`')
            {
                if (*p == '\\' && p + 1 < end)
                {
                    kuijs__put(x, p, 2);
                    p += 2;
                    continue;
                }
                if (*p == '$' && p + 1 < end && p[1] == '{')
                {
                    kuijs__put(x, p, 2);
                    p = kuijs__js(x, p + 2, end, '}');
                    if (p == NULL) return NULL;
                    kuijs__put(x, "}", 1);
                    p++;
                    continue;
                }
                kuijs__put(x, p, 1);
                p++;
            }
            if (p >= end) return kuijs__fail(x, p, "unterminated template");
            kuijs__put(x, p, 1);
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
            kuijs__put(x, p, n);
            p = q;
            continue;
        }
        if (c >= '0' && c <= '9')
        {
            const char * q = p;
            while (q < end && (kuijs__ident(*q) || *q == '.')) q++;
            kuijs__put(x, p, (size_t)(q - p));
            p = q;
            expr = 0;
            continue;
        }
        if (c == '<' && expr && p + 1 < end && (kuijs__ident_start(p[1]) || p[1] == '>'))
        {
            p = kuijs__element(x, p, end);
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
            kuijs__put(x, p, (size_t)(q - p));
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
        kuijs__put(x, p, 1);
        expr = !(c == ')' || c == ']' || c == '}');
        p++;
    }
    if (closer != '\0') return kuijs__fail(x, p, "unclosed expression");
    return p;
}

KUIJS_EXPORT char * kuijs_jsx(const char * const source, const size_t len, const char * const file, char ** const error)
{
    kuijs__jsx x = { source, file != NULL ? file : "<source>", NULL, 0, 0, 0, NULL };
    if (error != NULL) *error = NULL;
    kuijs__put(&x, "", 0);
    const char * const end = kuijs__js(&x, source, source + len, '\0');
    if (end == NULL || x.error != NULL)
    {
        free(x.out);
        if (error != NULL) *error = x.error;
        else free(x.error);
        return NULL;
    }
    return x.out;
}

#ifndef KUIJS_JSX_ONLY

#if !defined(_WIN32)
#   include <dlfcn.h>
#endif
#ifndef KUIJS_NO_FFI
#   ifdef __APPLE__
#       include <ffi/ffi.h>
#   else
#       include <ffi.h>
#   endif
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
    "// what kui's last update had (a click, a drag) as they render.\n"
    "import * as N from \"kui:native\";\n"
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
    "// instances by kui's id for them: their hooks; those rendered this frame\n"
    "const instances = new Map();\n"
    "let seen = new Set();\n"
    "let current = null;\n"
    "let effects = [];\n"
    "const contexts = new Map();\n"
    "\n"
    "function slot() {\n"
    "  if (current === null) throw new Error(\"hooks are called in a component, as it renders\");\n"
    "  const hooks = current.hooks;\n"
    "  const i = current.index++;\n"
    "  if (i >= hooks.length) hooks.push({});\n"
    "  return hooks[i];\n"
    "}\n"
    "\n"
    "export function useState(initial) {\n"
    "  const s = slot();\n"
    "  if (!(\"value\" in s)) {\n"
    "    s.value = typeof initial === \"function\" ? initial() : initial;\n"
    "    s.set = (next) => {\n"
    "      s.value = typeof next === \"function\" ? next(s.value) : next;\n"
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
    "      s.value = s.reducer(s.value, action);\n"
    "    };\n"
    "  }\n"
    "  s.reducer = reducer;\n"
    "  return [s.value, s.dispatch];\n"
    "}\n"
    "\n"
    "export function useRef(initial) {\n"
    "  const s = slot();\n"
    "  if (!(\"ref\" in s)) s.ref = { current: initial === undefined ? null : initial };\n"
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
    "  return stack !== undefined && stack.length > 0 ? stack[stack.length - 1] : context.value;\n"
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
    "function styleText(style) {\n"
    "  if (typeof style === \"string\") return style;\n"
    "  let text = \"\";\n"
    "  for (const name in style) {\n"
    "    const value = style[name];\n"
    "    if (value === undefined || value === null || value === false) continue;\n"
    "    text += kebab(name) + \": \" + (typeof value === \"number\" ? value + \"px\" : value) + \"; \";\n"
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
    "function events(el, props) {\n"
    "  if (props.onClick !== undefined) {\n"
    "    const clicks = N.clicked(el);\n"
    "    if (clicks > 0) props.onClick({ type: \"click\", target: el, clicks });\n"
    "  }\n"
    "  if (props.onDrag !== undefined) {\n"
    "    const d = N.dragged(el);\n"
    "    if (d !== null) props.onDrag({ type: \"drag\", target: el, dx: d[0], dy: d[1] });\n"
    "  }\n"
    "  const happened = N.happened(el);\n"
    "  if (happened === 0) return;\n"
    "  const fire = (bit, name, type) => {\n"
    "    if ((happened & bit) !== 0 && props[name] !== undefined) props[name]({ type, target: el });\n"
    "  };\n"
    "  fire(PRESS, \"onMouseDown\", \"mousedown\");\n"
    "  fire(RELEASE, \"onMouseUp\", \"mouseup\");\n"
    "  fire(ENTER, \"onMouseEnter\", \"mouseenter\");\n"
    "  fire(LEAVE, \"onMouseLeave\", \"mouseleave\");\n"
    "  fire(FOCUS, \"onFocus\", \"focus\");\n"
    "  fire(BLUR, \"onBlur\", \"blur\");\n"
    "}\n"
    "\n"
    "// inputs given their default value, and focused (autoFocus), already\n"
    "const started = new Set();\n"
    "\n"
    "// an input's value (controlled: the app's, unless the user just edited it)\n"
    "// and events: changed, submitted (Enter)\n"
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
    "function element(node) {\n"
    "  const { type, props } = node;\n"
    "  const children = flatten(node.children.length > 0 ? node.children : props.children !== undefined ? [props.children] : [], []);\n"
    "  const key = keyOf(props);\n"
    "  const classes = classText(props.class !== undefined ? props.class : props.className);\n"
    "  // text (and buttons of text) a leaf with its text; else children inside\n"
    "  const text = (type === \"text\" || type === \"button\") && children.length > 0 && children.every(isText);\n"
    "  if (type === \"text\" && !text && children.length > 0) throw new Error(\"<text> holds text\");\n"
    "  let el;\n"
    "  if (text) {\n"
    "    el = N.leaf(type, key, classes);\n"
    "    N.setText(el, children.join(\"\"));\n"
    "  } else el = children.length > 0 ? N.open(type, key, classes) : N.leaf(type, key, classes);\n"
    "  if (props.style !== undefined) N.setStyle(el, styleText(props.style));\n"
    "  if (props.id !== undefined) N.setId(el, String(props.id));\n"
    "  if (props.disabled !== undefined) N.setDisabled(el, !!props.disabled);\n"
    "  if (props.draggable !== undefined || props.onDrag !== undefined) N.setDraggable(el, props.draggable !== undefined ? !!props.draggable : true);\n"
    "  if (type === \"input\") input(el, props);\n"
    "  else if (props.autoFocus && !started.has(el)) {\n"
    "    started.add(el);\n"
    "    N.focus(el);\n"
    "  }\n"
    "  if (props.ref !== undefined && props.ref !== null) {\n"
    "    if (typeof props.ref === \"function\") props.ref(el);\n"
    "    else props.ref.current = el;\n"
    "  }\n"
    "  events(el, props);\n"
    "  if (!text && children.length > 0) {\n"
    "    for (const child of children) render(child);\n"
    "    N.close();\n"
    "  }\n"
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
    "  if (instance === undefined) instances.set(id, (instance = { hooks: [] }));\n"
    "  seen.add(id);\n"
    "  const outer = current;\n"
    "  current = { hooks: instance.hooks, index: 0 };\n"
    "  try {\n"
    "    const out = type(all);\n"
    "    current = outer;\n"
    "    render(out);\n"
    "  } finally {\n"
    "    current = outer;\n"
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
    "  if (root === null) return;\n"
    "  seen = new Set();\n"
    "  effects = [];\n"
    "  N.begin();\n"
    "  try {\n"
    "    render(root);\n"
    "  } finally {\n"
    "    N.end();\n"
    "    current = null;\n"
    "    contexts.clear();\n"
    "  }\n"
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
    "/* ---- kui's own ---- */\n"
    "\n"
    "// an element's box (from the last update): { x, y, width, height }\n"
    "export const bounds = N.bounds;\n"
    "// style rules (kui's CSS-like text)\n"
    "export const addRules = N.addRules;\n"
    "// elements mid-transition\n"
    "export const animating = N.animating;\n"
    "\n";
// ---- end of runtime.js ----

typedef struct kuijs__symbol
{
    char * name;
    void * pointer;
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
    // components' ids (kui keeps one in each instance's state)
    unsigned ids;
    JSClassID function_class, callback_class;
};

static char * kuijs__strdup(const char * const s)
{
    if (s == NULL) return NULL;
    const size_t n = strlen(s);
    char * const d = (char *)malloc(n + 1);
    if (d != NULL) memcpy(d, s, n + 1);
    return d;
}

static char * kuijs__read(const char * const path, size_t * const len)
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

static JSValue kuijs__n_set_disabled(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    kui_set_disabled(kuijs__of(ctx)->ui, kuijs__el(ctx, KUIJS__ARG(0)), JS_ToBool(ctx, KUIJS__ARG(1)) ? kvg_true : kvg_false);
    return JS_UNDEFINED;
}

static JSValue kuijs__n_set_draggable(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self;
    kui_set_draggable(kuijs__of(ctx)->ui, kuijs__el(ctx, KUIJS__ARG(0)), JS_ToBool(ctx, KUIJS__ARG(1)) ? kvg_true : kvg_false);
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

static JSValue kuijs__n_component_end(JSContext * ctx, JSValueConst self, int argc, JSValueConst * argv)
{
    (void)self, (void)argc, (void)argv;
    kui_component_end(kuijs__of(ctx)->ui);
    return JS_UNDEFINED;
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
    JS_CFUNC_DEF("changed", 1, kuijs__n_changed),
    JS_CFUNC_DEF("submitted", 1, kuijs__n_submitted),
    JS_CFUNC_DEF("focus", 1, kuijs__n_focus),
    JS_CFUNC_DEF("setDisabled", 2, kuijs__n_set_disabled),
    JS_CFUNC_DEF("setDraggable", 2, kuijs__n_set_draggable),
    JS_CFUNC_DEF("clicked", 1, kuijs__n_clicked),
    JS_CFUNC_DEF("happened", 1, kuijs__n_happened),
    JS_CFUNC_DEF("dragged", 1, kuijs__n_dragged),
    JS_CFUNC_DEF("bounds", 1, kuijs__n_bounds),
    JS_CFUNC_DEF("componentBegin", 2, kuijs__n_component_begin),
    JS_CFUNC_DEF("componentEnd", 0, kuijs__n_component_end),
    JS_CFUNC_DEF("addRules", 1, kuijs__n_add_rules),
    JS_CFUNC_DEF("animating", 0, kuijs__n_animating),
};

static int kuijs__native_init(JSContext * ctx, JSModuleDef * m)
{
    return JS_SetModuleExportList(ctx, m, kuijs__native, (int)(sizeof(kuijs__native) / sizeof(kuijs__native[0])));
}

/* ---- ffi (after quickjs-ffi) ---- */

#ifndef KUIJS_NO_FFI

typedef enum kuijs__ctype
{
    kuijs__c_void, kuijs__c_bool, kuijs__c_i8, kuijs__c_u8, kuijs__c_i16, kuijs__c_u16, kuijs__c_i32, kuijs__c_u32,
    kuijs__c_i64, kuijs__c_u64, kuijs__c_long, kuijs__c_ulong, kuijs__c_size, kuijs__c_float, kuijs__c_double,
    kuijs__c_pointer, kuijs__c_string,
} kuijs__ctype;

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
};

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

static size_t kuijs__ctype_size(const kuijs__ctype t)
{
    return t == kuijs__c_void ? 0u : kuijs__ffi_type(t)->size;
}

static int kuijs__parse_ctype(JSContext * const ctx, JSValueConst v, kuijs__ctype * const out)
{
    const char * const s = JS_ToCString(ctx, v);
    if (s == NULL) return -1;
    for (size_t i = 0; i < sizeof(kuijs__ctypes) / sizeof(kuijs__ctypes[0]); i++)
    {
        if (strcmp(s, kuijs__ctypes[i].name) != 0) continue;
        *out = kuijs__ctypes[i].type;
        JS_FreeCString(ctx, s);
        return 0;
    }
    JS_ThrowTypeError(ctx, "ffi: unknown type '%s'", s);
    JS_FreeCString(ctx, s);
    return -1;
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

// C memory (a return: libffi's word for small integers) into a JS value
static JSValue kuijs__from_c(JSContext * const ctx, const kuijs__ctype t, const void * const in, const int returned)
{
    // (returned small integers widened to ffi_arg)
    const ffi_arg w = returned ? *(const ffi_arg *)in : 0;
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

// a signature: return and argument types, prepared (nfixed: a variadic
// function's fixed ones)
typedef struct kuijs__sig
{
    ffi_cif cif;
    kuijs__ctype ret;
    kuijs__ctype * args;
    ffi_type ** ffi_args;
    int nargs;
} kuijs__sig;

static int kuijs__sig_init(JSContext * const ctx, kuijs__sig * const sig, const int nfixed, JSValueConst ret, const int nargs, JSValueConst * const args)
{
    memset(sig, 0, sizeof(*sig));
    if (kuijs__parse_ctype(ctx, ret, &sig->ret) < 0) return -1;
    sig->nargs = nargs;
    sig->args = (kuijs__ctype *)calloc((size_t)nargs + 1, sizeof(kuijs__ctype));
    sig->ffi_args = (ffi_type **)calloc((size_t)nargs + 1, sizeof(ffi_type *));
    if (sig->args == NULL || sig->ffi_args == NULL)
    {
        JS_ThrowOutOfMemory(ctx);
        return -1;
    }
    for (int i = 0; i < nargs; i++)
    {
        if (kuijs__parse_ctype(ctx, args[i], &sig->args[i]) < 0) return -1;
        if (sig->args[i] == kuijs__c_void)
        {
            JS_ThrowTypeError(ctx, "ffi: void argument");
            return -1;
        }
        sig->ffi_args[i] = kuijs__ffi_type(sig->args[i]);
    }
    const ffi_status status = nfixed >= 0 && nfixed < nargs ?
        ffi_prep_cif_var(&sig->cif, FFI_DEFAULT_ABI, (unsigned)nfixed, (unsigned)nargs, kuijs__ffi_type(sig->ret), sig->ffi_args) :
        ffi_prep_cif(&sig->cif, FFI_DEFAULT_ABI, (unsigned)nargs, kuijs__ffi_type(sig->ret), sig->ffi_args);
    if (status != FFI_OK)
    {
        JS_ThrowTypeError(ctx, "ffi: a signature libffi can't call");
        return -1;
    }
    return 0;
}

static void kuijs__sig_free(kuijs__sig * const sig)
{
    free(sig->args);
    free(sig->ffi_args);
    sig->args = NULL;
    sig->ffi_args = NULL;
}

typedef struct kuijs__function
{
    kuijs__sig sig;
    void * fn;
} kuijs__function;

static void kuijs__function_finalizer(JSRuntime * rt, JSValue v)
{
    kuijs * const js = (kuijs *)JS_GetRuntimeOpaque(rt);
    kuijs__function * const f = (kuijs__function *)JS_GetOpaque(v, js->function_class);
    if (f == NULL) return;
    kuijs__sig_free(&f->sig);
    free(f);
}

// a symbol: registered (kuijs_register), else the app's own (or handle's)
static void * kuijs__find(kuijs * const js, void * const handle, const char * const name)
{
    if (handle == NULL)
    {
        for (size_t i = 0; i < js->symbols_n; i++) if (strcmp(js->symbols[i].name, name) == 0) return js->symbols[i].pointer;
    }
#if !defined(_WIN32)
    return dlsym(handle != NULL ? handle : RTLD_DEFAULT, name);
#else
    return NULL;
#endif
}

// new CFunction([handle,] name, nfixed, ret, ...args)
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
    if (argc < at + 3) return JS_ThrowTypeError(ctx, "new CFunction([handle,] name, nfixed, ret, ...args)");
    const char * const name = JS_ToCString(ctx, argv[at]);
    if (name == NULL) return JS_EXCEPTION;
    void * const fn = kuijs__find(js, handle, name);
    if (fn == NULL)
    {
        JSValue e = JS_ThrowReferenceError(ctx, "ffi: no C function '%s' (kuijs_register it, or export it from the app)", name);
        JS_FreeCString(ctx, name);
        return e;
    }
    JS_FreeCString(ctx, name);
    int32_t nfixed = 0;
    if (JS_ToInt32(ctx, &nfixed, argv[at + 1]) < 0) return JS_EXCEPTION;
    kuijs__function * const f = (kuijs__function *)calloc(1, sizeof(kuijs__function));
    if (f == NULL) return JS_ThrowOutOfMemory(ctx);
    f->fn = fn;
    if (kuijs__sig_init(ctx, &f->sig, nfixed, argv[at + 2], argc - at - 3, argv + at + 3) < 0)
    {
        kuijs__sig_free(&f->sig);
        free(f);
        return JS_EXCEPTION;
    }
    JSValue proto = JS_GetPropertyStr(ctx, target, "prototype");
    JSValue obj = JS_NewObjectProtoClass(ctx, proto, js->function_class);
    JS_FreeValue(ctx, proto);
    JS_SetOpaque(obj, f);
    return obj;
}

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
            union { ffi_arg w; int64_t i; double d; void * p; char bytes[16]; } ret;
            memset(&ret, 0, sizeof(ret));
            ffi_call(&f->sig.cif, FFI_FN(f->fn), &ret, values);
            result = kuijs__from_c(ctx, f->sig.ret, &ret, 1);
        }
    }
    for (int i = 0; temps != NULL && i < argc; i++) if (temps[i] != NULL) JS_FreeCString(ctx, temps[i]);
    free(slots);
    free(values);
    free((void *)temps);
    return result;
}

typedef struct kuijs__callback
{
    kuijs__sig sig;
    ffi_closure * closure;
    void * code;
    JSContext * ctx;
    JSValue fn;
} kuijs__callback;

// a C call of a callback: its arguments to JS, the function's result back
static void kuijs__callback_call(ffi_cif * cif, void * ret, void ** args, void * data)
{
    (void)cif;
    kuijs__callback * const cb = (kuijs__callback *)data;
    JSContext * const ctx = cb->ctx;
    JSValue * const values = (JSValue *)calloc((size_t)cb->sig.nargs + 1, sizeof(JSValue));
    for (int i = 0; i < cb->sig.nargs; i++) values[i] = kuijs__from_c(ctx, cb->sig.args[i], args[i], 0);
    JSValue r = JS_Call(ctx, cb->fn, JS_UNDEFINED, cb->sig.nargs, values);
    for (int i = 0; i < cb->sig.nargs; i++) JS_FreeValue(ctx, values[i]);
    free(values);
    if (JS_IsException(r))
    {
        kuijs__exception(kuijs__of(ctx));
        memset(ret, 0, cb->sig.cif.rtype->size > sizeof(ffi_arg) ? cb->sig.cif.rtype->size : sizeof(ffi_arg));
        return;
    }
    if (cb->sig.ret != kuijs__c_void)
    {
        // (small integers returned as a whole ffi_arg)
        union { int64_t i; double d; float f; void * p; char bytes[16]; } v;
        memset(&v, 0, sizeof(v));
        const char * temp = NULL;
        kuijs__to_c(ctx, cb->sig.ret, r, &v, &temp);
        const kuijs__ctype t = cb->sig.ret;
        if (t == kuijs__c_float) *(float *)ret = v.f;
        else if (t == kuijs__c_double) *(double *)ret = v.d;
        else if (t == kuijs__c_pointer || t == kuijs__c_string) *(void **)ret = v.p;
        else if (t == kuijs__c_i64 || t == kuijs__c_u64 || t == kuijs__c_long || t == kuijs__c_ulong || t == kuijs__c_size) *(int64_t *)ret = v.i;
        else
        {
            int64_t i = 0;
            JS_ToInt64Ext(ctx, &i, r);
            *(ffi_arg *)ret = (ffi_arg)i;
        }
        // (a string's C copy can't outlive this: returned strings are the app's)
        if (temp != NULL) JS_FreeCString(ctx, temp);
    }
    JS_FreeValue(ctx, r);
}

static void kuijs__callback_free(JSRuntime * const rt, kuijs__callback * const cb)
{
    if (cb->closure != NULL) ffi_closure_free(cb->closure);
    cb->closure = NULL;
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
    if (kuijs__sig_init(ctx, &cb->sig, nfixed, argv[2], argc - 3, argv + 3) < 0)
    {
        kuijs__callback_free(JS_GetRuntime(ctx), cb);
        free(cb);
        return JS_EXCEPTION;
    }
    cb->closure = (ffi_closure *)ffi_closure_alloc(sizeof(ffi_closure), &cb->code);
    if (cb->closure == NULL || ffi_prep_closure_loc(cb->closure, &cb->sig.cif, kuijs__callback_call, cb, cb->code) != FFI_OK)
    {
        kuijs__callback_free(JS_GetRuntime(ctx), cb);
        free(cb);
        return JS_ThrowInternalError(ctx, "ffi: no closure");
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

#if !defined(_WIN32)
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
    void * const p = kuijs__find(kuijs__of(ctx), kuijs__ptr(ctx, KUIJS__ARG(0)), name);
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
#if !defined(_WIN32)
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
    size_t len = 0;
    char * const source = kuijs__read(name, &len);
    if (source == NULL)
    {
        JS_ThrowReferenceError(ctx, "can't load module '%s'", name);
        return NULL;
    }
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
    JS_SetModuleLoaderFunc(js->rt, NULL, kuijs__load_module, js);
    js->ctx = JS_NewContext(js->rt);
    if (js->ctx == NULL) return kuijs_alloc;
    JS_SetContextOpaque(js->ctx, js);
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

static void kuijs__stop(kuijs * const js)
{
    if (js->ctx != NULL) JS_FreeContext(js->ctx);
    if (js->rt != NULL) JS_FreeRuntime(js->rt);
    js->ctx = NULL;
    js->rt = NULL;
}

KUIJS_EXPORT kuijs_result kuijs_init(kuijs ** const out, kui * const ui, const kuijs_options * const options)
{
    if (out == NULL || ui == NULL) return kuijs_error;
    kuijs * const js = (kuijs *)calloc(1, sizeof(kuijs));
    if (js == NULL) return kuijs_alloc;
    js->ui = ui;
    if (options != NULL) js->options = *options;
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
    kuijs__stop(js);
    for (size_t i = 0; i < js->symbols_n; i++) free(js->symbols[i].name);
    free(js->symbols);
    free(js->entry);
    free(js->entry_source);
    free(js->error);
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
    char * const source = kuijs__read(path, &len);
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

KUIJS_EXPORT kuijs_result kuijs_reload(kuijs * const js)
{
    if (js == NULL || js->entry == NULL) return kuijs_error;
    kuijs__stop(js);
    const kuijs_result r = kuijs__start(js);
    if (r != kuijs_ok) return r;
    return js->entry_source != NULL ? kuijs_load_source(js, js->entry, js->entry_source) : kuijs_load(js, js->entry);
}

KUIJS_EXPORT kuijs_result kuijs_frame(kuijs * const js)
{
    if (js == NULL || js->ctx == NULL) return kuijs_error;
    JSValue global = JS_GetGlobalObject(js->ctx);
    JSValue frame = JS_GetPropertyStr(js->ctx, global, "__kuiFrame");
    JS_FreeValue(js->ctx, global);
    kuijs_result r = kuijs_ok;
    if (JS_IsFunction(js->ctx, frame))
    {
        JSValue v = JS_Call(js->ctx, frame, JS_UNDEFINED, 0, NULL);
        if (JS_IsException(v))
        {
            kuijs__exception(js);
            r = kuijs_error;
        }
        JS_FreeValue(js->ctx, v);
    }
    JS_FreeValue(js->ctx, frame);
    if (kuijs__jobs(js) != 0) r = kuijs_error;
    return r;
}

KUIJS_EXPORT kuijs_result kuijs_register(kuijs * const js, const char * const name, void * const pointer)
{
    if (js == NULL || name == NULL) return kuijs_error;
    for (size_t i = 0; i < js->symbols_n; i++)
    {
        if (strcmp(js->symbols[i].name, name) != 0) continue;
        js->symbols[i].pointer = pointer;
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
    js->symbols[js->symbols_n++] = (kuijs__symbol){ copy, pointer };
    return kuijs_ok;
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
