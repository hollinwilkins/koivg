// kuiapp: a kui JSX app in a native window, on any of koivg's backends the
// machine has (examples/present: Metal, WebGPU, Vulkan, GL, the CPU), on a
// render thread: the main thread only waits for the window's events, so it
// keeps drawing while the window's live resized.
//
//     kuiapp app[.jsx] [--data state.json] [--css style.css]... [--font file.ttf]...
//         [--backend metal|webgpu|vulkan|gl|cpu] [--size WxH] [--title text] [--shot file.png [--frames N]]
//         [--edit [--select X,Y] [--host] [--entry page.jsx]]
//
// The app by its name: app.jsx (app, app.jsx or app.json given), its data
// app.json beside it, if there's one (--data: another). Saved, the app's
// loaded again; its data (a JSON file: useData() in the
// app) read again. --css: rules added before the app runs (read once).
// --font: fonts added (Open Sans is there, the default family). --shot: N
// frames (90), then the window's frame written as a PNG, and out. The
// backend: --backend, else KOI_BACKEND, else Metal on macOS, WebGPU
// elsewhere. kui's clipboard is its own (GLFW's is the main thread's).
// --edit: in the editor (kuiedit.h): a click selects what made it (outlined,
// its place in the file printed as file:line:col-line:col), an inspector
// beside it edits its text, attributes and style (the file written); the
// code's edited in another editor (saved, it's taken in, as is a change to
// a .jsx it imports). --select: what's at a point of the
// canvas (in points) selected halfway to the shot (for --shot). --host (the
// web): the page hosting it is the editor around it (the VS Code
// extension): its files are put in the page's file system (taken in as any
// saved file), and edits, selections and the document's state are posted to
// it (Module.kuiHost.post(kind, text)); the code's cursor comes from it
// (Module.kuiHost.cursor: a byte offset). --entry: the page that runs while
// the app's file (a component's) is edited.

#define KOIVG_IMPLEMENTATION
#ifndef __EMSCRIPTEN__
#   define KVG_CPU_POOL
#endif
#define MEMS_IMPLEMENTATION
#define HWDS_IMPLEMENTATION
#define HWRP_IMPLEMENTATION
#define WINDZ_IMPLEMENTATION
#define SCRIPZ_IMPLEMENTATION
#define KB_TEXT_SHAPE_IMPLEMENTATION
#define HWOTF_IMPLEMENTATION
// (fonts built from BMFont and glyph sheets: @font-face)
#define HWOTF_WRITER
#define LAYZ_IMPLEMENTATION
#define ANIMZ_IMPLEMENTATION
#define KUI_IMPLEMENTATION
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
#include "kvg_present.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#ifdef __EMSCRIPTEN__
#   include <GLFW/emscripten_glfw3.h>
#   include <emscripten/emscripten.h>
#   include <emscripten/html5.h>
#else
#   include <png.h>
#endif

#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#ifndef KUIAPP_FONT
#   define KUIAPP_FONT "tests/assets/fonts/open-sans/OpenSans[wdth,wght].ttf"
#endif

#define KUIAPP_MAX 16
#define KUIAPP_KEYS 64

// what the main thread's callbacks gathered, for the render thread
typedef struct app_input
{
    pthread_mutex_t lock;
    float mouse_x, mouse_y;
    unsigned buttons;
    // presses since the last frame, and where the first was (a press and
    // release within a frame still selects in --edit)
    unsigned presses;
    float press_x, press_y;
    // buttons pressed since the last frame: down for it, if released by then
    // (a click within a frame still a click)
    unsigned pressed;
    float wheel_x, wheel_y;
    layz_key keys[KUIAPP_KEYS];
    int keys_n;
    // the modifiers held (GLFW's bits: layz's)
    unsigned mods;
    // the window's pixels a point (its content scale)
    float scale_x, scale_y;
} app_input;

typedef struct app
{
    GLFWwindow * window;
    kvg_present * present;
    app_input input;
    const char * path, * data, * shot;
    const char * css[KUIAPP_MAX], * fonts[KUIAPP_MAX];
    int css_n, fonts_n, frames, edit, host;
    const char * entry;
    float select_x, select_y;
    int select;
    // koivg's largest frame (the largest monitor's pixels)
    int max_w, max_h;
    // the render thread's result
    int status;
} app;

/* ---- the main thread: the window's events ---- */

static app * app_of(GLFWwindow * const window) { return (app *)glfwGetWindowUserPointer(window); }

static void on_framebuffer(GLFWwindow * const window, const int width, const int height)
{
    kvg_present_resize(app_of(window)->present, width, height);
}

static void on_scale(GLFWwindow * const window, const float x, const float y)
{
    app_input * const in = &app_of(window)->input;
    pthread_mutex_lock(&in->lock);
    in->scale_x = x, in->scale_y = y;
    pthread_mutex_unlock(&in->lock);
}

static void on_cursor(GLFWwindow * const window, const double x, const double y)
{
    app_input * const in = &app_of(window)->input;
    pthread_mutex_lock(&in->lock);
    in->mouse_x = (float)x, in->mouse_y = (float)y;
    pthread_mutex_unlock(&in->lock);
}

static void on_button(GLFWwindow * const window, const int button, const int action, const int mods)
{
    if (button < 0 || button > 2) return;
    app_input * const in = &app_of(window)->input;
    pthread_mutex_lock(&in->lock);
    in->mods = (unsigned)mods & 15u;
    if (action == GLFW_PRESS && button == 0 && in->presses++ == 0u) in->press_x = in->mouse_x, in->press_y = in->mouse_y;
    if (action == GLFW_PRESS) in->buttons |= 1u << button, in->pressed |= 1u << button;
    else in->buttons &= ~(1u << button);
    pthread_mutex_unlock(&in->lock);
}

static void on_scroll(GLFWwindow * const window, const double x, const double y)
{
    app_input * const in = &app_of(window)->input;
    pthread_mutex_lock(&in->lock);
    in->wheel_x += (float)x * 60.0f, in->wheel_y += (float)y * 60.0f;
    pthread_mutex_unlock(&in->lock);
}

static void push_key(GLFWwindow * const window, const layz_key key)
{
    app_input * const in = &app_of(window)->input;
    pthread_mutex_lock(&in->lock);
    if (in->keys_n < KUIAPP_KEYS) in->keys[in->keys_n++] = key;
    pthread_mutex_unlock(&in->lock);
}

// a modifier key's bit (GLFW's), else 0
static unsigned mod_of(const int key)
{
    switch (key)
    {
        case GLFW_KEY_LEFT_SHIFT: case GLFW_KEY_RIGHT_SHIFT: return GLFW_MOD_SHIFT;
        case GLFW_KEY_LEFT_CONTROL: case GLFW_KEY_RIGHT_CONTROL: return GLFW_MOD_CONTROL;
        case GLFW_KEY_LEFT_ALT: case GLFW_KEY_RIGHT_ALT: return GLFW_MOD_ALT;
        case GLFW_KEY_LEFT_SUPER: case GLFW_KEY_RIGHT_SUPER: return GLFW_MOD_SUPER;
        default: return 0u;
    }
}

static void on_key(GLFWwindow * const window, const int key, const int scancode, const int action, const int mods)
{
    (void)scancode;
    // (the modifiers held: a modifier's own press or release as it says,
    // whatever its platform reports in mods for it)
    app_input * const in = &app_of(window)->input;
    pthread_mutex_lock(&in->lock);
    const unsigned mod = mod_of(key);
    in->mods = mod == 0u ? (unsigned)mods & 15u : action == GLFW_RELEASE ? in->mods & ~mod : in->mods | mod;
    pthread_mutex_unlock(&in->lock);
    push_key(window, (layz_key){
        .key = key == GLFW_KEY_TAB ? 9u : (layz_u32)key,
        .mods = (layz_u32)mods & 15u,
        .action = action == GLFW_PRESS ? layz_key_press : action == GLFW_REPEAT ? layz_key_repeat : layz_key_release,
    });
}

static void on_char(GLFWwindow * const window, const unsigned codepoint)
{
    push_key(window, (layz_key){ .codepoint = codepoint });
}

/* ---- the render thread ---- */

// when a file last changed (ns; its size too, so two saves within a clock
// tick still differ), 0: none
static long long modified(const char * const path)
{
    struct stat st;
    if (path == NULL || stat(path, &st) != 0) return 0;
#if defined(__APPLE__)
    const long long ns = (long long)st.st_mtimespec.tv_sec * 1000000000ll + st.st_mtimespec.tv_nsec;
#elif defined(__linux__)
    const long long ns = (long long)st.st_mtim.tv_sec * 1000000000ll + st.st_mtim.tv_nsec;
#else
    const long long ns = (long long)st.st_mtime * 1000000000ll;
#endif
    return ns ^ (long long)st.st_size << 1;
}

static char * read_file(const char * const path, size_t * const len)
{
    FILE * const f = fopen(path, "rb");
    if (f == NULL) return NULL;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char * const bytes = n >= 0 ? (char *)malloc((size_t)n + 1u) : NULL;
    if (bytes != NULL && fread(bytes, 1, (size_t)n, f) != (size_t)n)
    {
        free(bytes);
        fclose(f);
        return NULL;
    }
    fclose(f);
    if (bytes != NULL) bytes[n] = '\0';
    if (len != NULL) *len = (size_t)n;
    return bytes;
}

// @font-face's files: relative to the app's folder (as a page's are to
// it), else to the working one
static char app_dir[1024];

static void * load_app_file(void * const user, const char * const path, kvg_size * const len)
{
    (void)user;
    size_t n = 0;
    char * bytes = NULL;
    if (path[0] != '/' && app_dir[0] != '\0')
    {
        char full[2048];
        snprintf(full, sizeof(full), "%s/%s", app_dir, path);
        bytes = read_file(full, &n);
    }
    if (bytes == NULL) bytes = read_file(path, &n);
    if (bytes != NULL) *len = (kvg_size)n;
    return bytes;
}

static void free_app_file(void * const user, void * const data)
{
    (void)user;
    free(data);
}

static void load_data(kuijs * const js, const char * const path)
{
    size_t n = 0;
    char * const json = read_file(path, &n);
    if (json == NULL) fprintf(stderr, "kuiapp: can't read %s\n", path);
    else if (kuijs_set_data(js, json, n) != kuijs_ok) fprintf(stderr, "kuiapp: %s: %s\n", path, kuijs_last_error(js));
    free(json);
}

static kvg_bool add_font(const char * const path)
{
    size_t n = 0;
    char * const ttf = read_file(path, &n);
    const kvg_bool ok = ttf != NULL && kvg_add_font(ttf, (kvg_size)n) == kvg_ok;
    free(ttf);
    if (!ok) fprintf(stderr, "kuiapp: can't add the font %s\n", path);
    return ok;
}

/* ---- --edit: the editor ---- */

#ifdef __EMSCRIPTEN__
// (--host: the page's hooks)
EM_JS(void, kuiapp_host_post, (const char * kind, const char * text), {
    if (Module.kuiHost && Module.kuiHost.post) Module.kuiHost.post(UTF8ToString(kind), UTF8ToString(text));
});
// the code's cursor's byte offset, once each time it's moved (-1: not moved)
EM_JS(int, kuiapp_host_cursor, (void), {
    if (!Module.kuiHost || Module.kuiHost.cursor === undefined || Module.kuiHost.cursor < 0) return -1;
    var c = Module.kuiHost.cursor;
    Module.kuiHost.cursor = -1;
    return c;
});
#else
static void kuiapp_host_post(const char * const kind, const char * const text) { (void)kind, (void)text; }
static int kuiapp_host_cursor(void) { return -1; }
#endif

// The document's canvas, and an inspector beside it: the selection's text,
// attributes (a component's props) and style, each applied on Enter (an
// empty value removes it), new ones added below; undo, redo, moving and
// removing; inserting JSX before, inside or after it, wrapping it in a new
// element and unwrapping it; the document's conditions ({cond && <X/>}),
// each forced to show or hide what it shows in the editor (the file left as
// it is). The code's edited in another editor (saved, it's taken in;
// the editor's edits are written to the file). A click selects what made it
// (its place printed: file:line:col-line:col); keys, with no field focused:
// Delete removes, Alt+Up and Down move, Cmd (or Ctrl)+Z undoes and with
// Shift redoes, Escape selects nothing; a double click goes to its text;
// dragging it moves it (among its siblings, or into another element: where
// it'll go shown as it's dragged).

#define EDITOR_ROWS 64

// (an inspector field: an attribute's or style's (a name), the text's, or
// a new one's)
typedef enum editor_field_kind
{
    editor_field_text = 0,
    editor_field_attribute = 1,
    editor_field_style = 2,
    editor_field_new_attribute = 3,
    editor_field_new_style = 4,
} editor_field_kind;

typedef struct editor_field
{
    kui_el el;
    // (a new one's name field)
    kui_el name_el;
    int kind;
    char name[64];
    kuiedit_value value_kind;
} editor_field;

typedef struct editor
{
    // the editor's own kui (the inspector, beside the canvas's place), and
    // the document's (the canvas)
    kui * ui;
    kui * doc_ui;
    kuiedit_doc * doc;
    kui_el canvas;
    layz_bounds canvas_at;
    // its files when last looked at (kuiedit_doc_file's order; 0: not yet)
    long long seen[64];
    // the inspector's fields this frame, its buttons, and what they show
    // (the revision and selection they were filled for)
    editor_field fields[EDITOR_ROWS];
    int fields_n;
    kui_el undo, redo, up, down, remove;
    // inserting (its JSX, and where) and wrapping (its tag)
    kui_el insert_field, before, inside, after, wrap_field, wrap, unwrap;
    uint64_t shown_rev;
    kuiedit_selection shown;
    int refill;
    // the last press (a double click)
    double press_at;
    layz_point press;
    // dragging the selection: held since a press on the canvas, moved past
    // a few points, and where it would drop
    int held, dragging, drop_ok;
    kuiedit_drop drop;
    // (--host) posting to the page, and the revision last told it
    int host;
    uint64_t told_rev;
    // editing components: the selection's (its file and where there, found
    // when the inspector's refilled), the documents come from (to go back
    // to), the data the documents run with, and a selection to make once one
    // has run
    char component[1024];
    size_t component_at;
    unsigned component_instance;
    kui_el edit_component, back;
    // the document's conditions' buttons this frame: auto, show, hide
    struct editor_condition { unsigned node; kui_el buttons[3]; } conditions[16];
    int conditions_n;
    struct editor_place { char * path, * entry; size_t at; kuiedit_selection selection; } trail[16];
    int trail_n;
    const char * data;
    size_t pending_at;
    int pending;
    // (its repeat: the instance whose element it is, and which, if it's
    // there; owner 0: the first)
    unsigned pending_owner, pending_index;
} editor;

static const char editor_css[] =
    "#editor { flex-direction: row; width: 100%; height: 100%; }\n"
    "#canvas { flex-grow: 1; height: 100%; }\n"
    "#inspector { width: 320px; height: 100%; flex-direction: column; gap: 6px; padding: 12px; background-color: #f5f6f8;"
    " border-left: 1px solid #d8dbe0; font-size: 12px; color: #222; }\n"
    ".head { font-size: 15px; font-weight: 700; }\n"
    ".where { color: #777; }\n"
    ".section { font-weight: 700; color: #444; margin-top: 10px; }\n"
    ".row { flex-direction: row; gap: 6px; align-items: center; }\n"
    ".label { width: 96px; color: #555; }\n"
    ".field { flex-grow: 1; height: 24px; padding: 3px 6px; background-color: #ffffff; border: 1px solid #cfd3da; border-radius: 4px; }\n"
    ".code { color: #7a3e9d; }\n"
    ".name { width: 96px; height: 24px; padding: 3px 6px; background-color: #ffffff; border: 1px solid #cfd3da; border-radius: 4px; }\n"
    ".buttons { flex-direction: row; gap: 4px; }\n"
    "button { padding: 4px 8px; background-color: #e3e6eb; border-radius: 4px; }\n"
    "button.on { background-color: #2f6fd9; color: #ffffff; }\n"
    ".condition { color: #7a3e9d; }\n"
    ".hint { color: #777; }\n";

static int editor_write(void * const userdata, const char * const name, const char * const text, const size_t len)
{
    editor * const e = (editor *)userdata;
    FILE * const f = fopen(name, "wb");
    if (f == NULL) return 1;
    const size_t n = fwrite(text, 1, len, f);
    fclose(f);
    // (our own write: not taken in again)
    e->seen[0] = modified(name);
    // (the host's editor holds the text: the edit's its)
    if (e->host) kuiapp_host_post("edit", text);
    return n == len ? 0 : 1;
}

static void load_data(kuijs * js, const char * path);

// a document opened (its text from its file; entry: the page that runs, or
// NULL), its data given, run
static kvg_bool editor_open(editor * const e, const char * const path, const char * const entry)
{
    size_t n = 0;
    char * const text = read_file(path, &n);
    if (text == NULL)
    {
        fprintf(stderr, "kuiapp: can't read %s\n", path);
        return kvg_false;
    }
    kuiedit_doc * doc;
    const kuiedit_doc_options o = { .name = path, .text = text, .len = n, .ui = e->doc_ui, .write = editor_write, .write_userdata = e, .entry = entry };
    const kuiedit_result r = kuiedit_doc_init(&doc, &o);
    free(text);
    if (r != kuiedit_ok) return kvg_false;
    if (e->doc != NULL) kuiedit_doc_deinit(e->doc);
    e->doc = doc;
    memset(e->seen, 0, sizeof(e->seen));
    e->refill = 1;
    if (e->data != NULL) load_data(kuiedit_doc_js(doc), e->data);
    kuiedit_doc_run(doc);
    if (kuiedit_doc_error(doc) != NULL) fprintf(stderr, "kuiapp: %s\n", kuiedit_doc_error(doc));
    return kvg_true;
}

static kvg_bool editor_init(editor * const e, kui * const doc_ui, const char * const path, const char * const entry, const char * const data)
{
    *e = (editor){ .doc_ui = doc_ui, .refill = 1, .data = data };
    if (kui_init(&e->ui, NULL) != kui_ok || kui_add_rules(e->ui, editor_css) != kui_ok) return kvg_false;
    return editor_open(e, path, entry);
}

static void editor_deinit(editor * const e)
{
    kuiedit_doc_deinit(e->doc);
    for (int i = 0; i < e->trail_n; i++) free(e->trail[i].path), free(e->trail[i].entry);
    kui_deinit(e->ui);
}

static char * editor_strdup(const char * const s)
{
    if (s == NULL) return NULL;
    char * const c = (char *)malloc(strlen(s) + 1u);
    if (c != NULL) strcpy(c, s);
    return c;
}

// the selected call site's component edited: its file, with the page (this
// document's entry, else this document) running; back: the document before
static void editor_edit_component(editor * const e)
{
    if (e->component[0] == '\0') return;
    const char * const here = kuiedit_doc_file(e->doc, 0);
    // (defined here: just selected)
    if (strcmp(e->component, here) == 0)
    {
        kuiedit_select_offset(e->doc, e->component_at);
        return;
    }
    const char * const page = kuiedit_doc_entry(e->doc) != NULL ? kuiedit_doc_entry(e->doc) : here;
    if (e->host)
    {
        char open[2400];
        snprintf(open, sizeof(open), "%zu\t%s\t%s", e->component_at, e->component, page);
        kuiapp_host_post("open", open);
        return;
    }
    if (e->trail_n == 16) return;
    size_t s = 0, t;
    kuiedit_selection_range(e->doc, &s, &t);
    struct editor_place * const back = &e->trail[e->trail_n];
    *back = (struct editor_place){ editor_strdup(here), editor_strdup(kuiedit_doc_entry(e->doc)), s, kuiedit_selected(e->doc) };
    char component[1024];
    strcpy(component, e->component);
    char * const entry = editor_strdup(page);
    if (editor_open(e, component, entry))
    {
        e->trail_n++;
        e->pending = 1, e->pending_at = e->component_at, e->pending_owner = e->component_instance, e->pending_index = 0;
    }
    else free(back->path), free(back->entry);
    free(entry);
}

static void editor_back(editor * const e)
{
    if (e->trail_n == 0) return;
    struct editor_place * const back = &e->trail[--e->trail_n];
    if (editor_open(e, back->path, back->entry))
    {
        e->pending = 1, e->pending_at = back->at;
        e->pending_owner = back->selection.owner, e->pending_index = back->selection.index;
    }
    free(back->path), free(back->entry);
}

// files changed outside (another editor saved): the document's own text
// taken in, else it run again for an import's
static void editor_watch(editor * const e)
{
    int own = 0, imports = 0;
    for (unsigned i = 0; i < 64; i++)
    {
        const char * const name = kuiedit_doc_file(e->doc, i);
        if (name == NULL) break;
        const long long m = modified(name);
        if (e->seen[i] != 0 && m != e->seen[i] && m != 0)
        {
            if (i == 0) own = 1;
            else imports = 1;
        }
        e->seen[i] = m;
    }
    if (own)
    {
        size_t n = 0;
        char * const text = read_file(kuiedit_doc_file(e->doc, 0), &n);
        if (text != NULL) kuiedit_doc_set_text(e->doc, text, n);
        free(text);
    }
    else if (imports) kuiedit_doc_reload(e->doc);
    if ((own || imports) && kuiedit_doc_error(e->doc) != NULL) fprintf(stderr, "kuiapp: %s\n", kuiedit_doc_error(e->doc));
}

// a byte offset's line and column (1-based, codepoints)
static void editor_line_col(editor * const e, const size_t at, size_t * const line, size_t * const col)
{
    const ropez_rope text = kuiedit_doc_text(e->doc);
    const size_t l = ropez_line_of(text, at);
    *line = l + 1u;
    *col = ropez_convert(text, at, ropez_metric_bytes, ropez_metric_codepoints) -
        ropez_convert(text, ropez_line_start(text, l), ropez_metric_bytes, ropez_metric_codepoints) + 1u;
}

// where the selection is in its file: file:line:col-line:col
static void editor_print_selection(editor * const e)
{
    size_t s, t, l0, c0, l1, c1;
    if (!kuiedit_selection_range(e->doc, &s, &t)) return;
    editor_line_col(e, s, &l0, &c0);
    editor_line_col(e, t, &l1, &c1);
    printf("%s:%zu:%zu-%zu:%zu\n", kuiedit_doc_file(e->doc, 0), l0, c0, l1, c1);
    fflush(stdout);
    if (e->host)
    {
        char range[64];
        snprintf(range, sizeof(range), "%zu %zu", s, t);
        kuiapp_host_post("select", range);
    }
}

// a canvas point (its own, from its top left) in the document's ui (a pixel
// root's: its offset and scale undone)
static void editor_to_doc(const editor * const e, float * const x, float * const y)
{
    float vx, vy, k;
    kui_view(e->doc_ui, &vx, &vy, &k);
    *x = (*x - vx) / k, *y = (*y - vy) / k;
}

static void editor_select(editor * const e, float x, float y)
{
    editor_to_doc(e, &x, &y);
    if (kuiedit_select_at(e->doc, x, y)) editor_print_selection(e);
}

/* ---- the inspector ---- */

static void editor_label(kui * const ui, const char * const key, const char * const cls, const char * const text)
{
    kui_set_text(ui, kui_leaf(ui, "text", key, cls), text);
}

static kui_el editor_button(kui * const ui, const char * const key, const char * const text)
{
    const kui_el b = kui_leaf(ui, "button", key, NULL);
    kui_set_text(ui, b, text);
    return b;
}

// a field: an input, filled with value when the inspector's refilled
static editor_field * editor_add_field(editor * const e, const int kind, const char * const name, const size_t name_len, const kuiedit_prop * const p, const char * const key)
{
    if (e->fields_n >= EDITOR_ROWS) return NULL;
    editor_field * const f = &e->fields[e->fields_n++];
    *f = (editor_field){ .kind = kind };
    snprintf(f->name, sizeof(f->name), "%.*s", (int)name_len, name);
    f->value_kind = p != NULL ? p->kind : kuiedit_value_string;
    f->el = kui_leaf(e->ui, "input", key, p != NULL && p->kind == kuiedit_value_code ? "field code" : "field");
    if (e->refill)
    {
        char value[1024] = "";
        if (p != NULL) snprintf(value, sizeof(value), "%.*s", (int)p->value_len, p->value);
        if (p != NULL && p->kind == kuiedit_value_bare) snprintf(value, sizeof(value), "true");
        kui_set_value(e->ui, f->el, value);
    }
    return f;
}

// rows of props (attributes or styles), and one to add another
static void editor_props(editor * const e, const kuiedit_prop * const props, const size_t n, const int kind, const char * const prefix)
{
    char key[96];
    for (size_t i = 0; i < n; i++)
    {
        // (a style's spread or shorthand: no name to edit it by)
        if (props[i].name_len == 0) continue;
        snprintf(key, sizeof(key), "%s:%.*s", prefix, (int)props[i].name_len, props[i].name);
        kui_open(e->ui, "box", key, "row");
        char name[64];
        snprintf(name, sizeof(name), "%.*s", (int)props[i].name_len, props[i].name);
        editor_label(e->ui, "name", "label", name);
        editor_add_field(e, kind, props[i].name, props[i].name_len, &props[i], "value");
        kui_close(e->ui);
    }
    snprintf(key, sizeof(key), "%s+", prefix);
    kui_open(e->ui, "box", key, "row");
    const kui_el name = kui_leaf(e->ui, "input", "name", "name");
    editor_field * const f = editor_add_field(e, kind == editor_field_attribute ? editor_field_new_attribute : editor_field_new_style, "", 0, NULL, "value");
    if (e->refill)
    {
        kui_set_value(e->ui, name, "");
        kui_set_placeholder(e->ui, name, "name");
        if (f != NULL) kui_set_placeholder(e->ui, f->el, "value");
    }
    if (f != NULL) f->name_el = name;
    kui_close(e->ui);
}

// the document's conditions: each forced to show or hide what it shows, or
// left to its code
static void editor_conditions(editor * const e)
{
    kui * const ui = e->ui;
    kuiedit_condition cs[16];
    const size_t n = kuiedit_conditions(e->doc, cs, 16);
    e->conditions_n = 0;
    if (n == 0) return;
    editor_label(ui, "conditions-head", "section", "Conditions");
    for (size_t i = 0; i < n && i < 16; i++)
    {
        char key[48], text[160];
        snprintf(key, sizeof(key), "c%u", cs[i].node);
        kui_open(ui, "box", key, "row");
        static const char * const now[] = { "false", "true", "both" };
        snprintf(text, sizeof(text), "%.*s%s (%s)", cs[i].len > 40 ? 40 : (int)cs[i].len, cs[i].text, cs[i].len > 40 ? "..." : "",
            cs[i].value >= 0 && cs[i].value <= 2 ? now[cs[i].value] : "not run");
        editor_label(ui, "text", "label condition", text);
        struct editor_condition * const c = &e->conditions[e->conditions_n++];
        c->node = cs[i].node;
        static const char * const names[] = { "Auto", "Show", "Hide" };
        for (int b = 0; b < 3; b++)
        {
            // (the one it's at: auto, forced true, forced false)
            const int on = b == 0 ? cs[i].forced < 0 : b == 1 ? cs[i].forced == 1 : cs[i].forced == 0;
            c->buttons[b] = kui_leaf(ui, "button", names[b], on ? "on" : NULL);
            kui_set_text(ui, c->buttons[b], names[b]);
        }
        kui_close(ui);
    }
}

static void editor_inspector(editor * const e)
{
    kui * const ui = e->ui;
    e->fields_n = 0;
    e->undo = e->redo = e->up = e->down = e->remove = 0u;
    e->insert_field = e->before = e->inside = e->after = e->wrap_field = e->wrap = e->unwrap = 0u;
    e->edit_component = e->back = 0u;
    kui_set_id(ui, kui_open(ui, "box", "inspector", NULL), "inspector");
    const kuiedit_selection sel = kuiedit_selected(e->doc);
    const kuijs_syntax * const tree = kuiedit_doc_syntax(e->doc);
    if (e->trail_n > 0)
    {
        char back[300];
        const char * const from = e->trail[e->trail_n - 1].path;
        const char * const slash = strrchr(from, '/');
        snprintf(back, sizeof(back), "Back to %s", slash != NULL ? slash + 1 : from);
        e->back = editor_button(ui, "back", back);
    }
    kui_open(ui, "box", "buttons", "buttons");
    e->undo = editor_button(ui, "undo", "Undo");
    e->redo = editor_button(ui, "redo", "Redo");
    if (sel.node != KUIJS_NO_NODE && tree != NULL)
    {
        e->up = editor_button(ui, "up", "Up");
        e->down = editor_button(ui, "down", "Down");
        e->remove = editor_button(ui, "remove", "Remove");
    }
    kui_close(ui);
    if (kuiedit_doc_error(e->doc) != NULL) editor_label(ui, "error", "hint", kuiedit_doc_error(e->doc));
    if (sel.node == KUIJS_NO_NODE || tree == NULL)
    {
        editor_label(ui, "hint", "hint", "Click something on the canvas to select it.");
        editor_conditions(e);
        kui_close(ui);
        return;
    }
    const kuijs_node * const n = &tree->nodes[sel.node];
    char head[128];
    snprintf(head, sizeof(head), "<%.*s>", (int)(n->name_end - n->name_start), tree->source + n->name_start);
    editor_label(ui, "head", "head", head);
    size_t line, col;
    editor_line_col(e, n->start, &line, &col);
    char where[64];
    snprintf(where, sizeof(where), "line %zu, column %zu", line, col);
    editor_label(ui, "where", "where", where);
    // (a component's call site: its own file to edit)
    if (e->refill) e->component[0] = '\0', kuiedit_component(e->doc, e->component, sizeof(e->component), &e->component_at, &e->component_instance);
    if (e->component[0] != '\0') e->edit_component = editor_button(ui, "edit-component", "Edit component");

    // inserting, wrapping
    editor_label(ui, "insert-head", "section", "Insert");
    kui_open(ui, "box", "insert-row", "row");
    e->insert_field = kui_leaf(ui, "input", "insert", "field code");
    if (e->refill) kui_set_placeholder(ui, e->insert_field, "<text>Text</text>");
    kui_close(ui);
    kui_open(ui, "box", "insert-buttons", "buttons");
    e->before = editor_button(ui, "before", "Before");
    e->inside = editor_button(ui, "inside", "Inside");
    e->after = editor_button(ui, "after", "After");
    kui_close(ui);
    kui_open(ui, "box", "wrap-row", "row");
    e->wrap_field = kui_leaf(ui, "input", "wrap", "name");
    if (e->refill) kui_set_placeholder(ui, e->wrap_field, "box");
    e->wrap = editor_button(ui, "wrap", "Wrap");
    e->unwrap = editor_button(ui, "unwrap", "Unwrap");
    kui_close(ui);

    const char * text;
    size_t text_n;
    // (text: not a component's that has none)
    const char c0 = tree->source[n->name_start];
    if (kuiedit_element_text(e->doc, &text, &text_n) && !(c0 >= 'A' && c0 <= 'Z' && (n->flags & kuijs_node_self_closing)))
    {
        editor_label(ui, "text-head", "section", "Text");
        const kuiedit_prop p = { "", 0, text, text_n, kuiedit_value_string };
        kui_open(ui, "box", "text-row", "row");
        editor_add_field(e, editor_field_text, "", 0, &p, "text");
        kui_close(ui);
    }
    if (n->kind == kuijs_node_element)
    {
        kuiedit_prop props[EDITOR_ROWS];
        const char c = tree->source[n->name_start];
        editor_label(ui, "attr-head", "section", c >= 'A' && c <= 'Z' ? "Props" : "Attributes");
        // (a style object the inspector edits: in Style only)
        kuiedit_prop styles[EDITOR_ROWS];
        int editable = 0;
        const size_t styles_n = kuiedit_styles(e->doc, styles, EDITOR_ROWS, &editable);
        size_t count = kuiedit_attributes(e->doc, props, EDITOR_ROWS), kept = 0;
        for (size_t i = 0; i < count && i < EDITOR_ROWS; i++)
        {
            if (editable && props[i].name_len == 5 && strncmp(props[i].name, "style", 5) == 0) continue;
            props[kept++] = props[i];
        }
        editor_props(e, props, kept, editor_field_attribute, "a");
        count = styles_n;
        memcpy(props, styles, sizeof(styles));
        editor_label(ui, "style-head", "section", "Style");
        if (editable) editor_props(e, props, count < EDITOR_ROWS ? count : EDITOR_ROWS, editor_field_style, "s");
        else editor_label(ui, "style-code", "hint", "Its style is code: edit it in the file.");
    }
    editor_conditions(e);
    kui_close(ui);
}

// a field's text as a value: what it was (code stays code), else a number,
// true or false, or a string
static kuiedit_value editor_kind_of(const editor_field * const f, const char * const v)
{
    if (f->value_kind == kuiedit_value_code) return kuiedit_value_code;
    const char * at;
    size_t n;
    const kuiedit_value k = kuiedit__classify(v, strlen(v), &at, &n);
    return k == kuiedit_value_number || k == kuiedit_value_bool ? k : kuiedit_value_string;
}

static void editor_apply(editor * const e, const editor_field * const f)
{
    const char * const v = kui_get_value(e->ui, f->el);
    const char * const value = v != NULL && v[0] != '\0' ? v : NULL;
    kuiedit_result r = kuiedit_ok;
    switch (f->kind)
    {
    case editor_field_text: r = kuiedit_set_element_text(e->doc, v != NULL ? v : ""); break;
    case editor_field_attribute: r = kuiedit_set_attribute(e->doc, f->name, value != NULL ? editor_kind_of(f, value) : kuiedit_value_bare, value); break;
    case editor_field_style: r = kuiedit_set_style(e->doc, f->name, value != NULL ? editor_kind_of(f, value) : kuiedit_value_bare, value); break;
    default:
    {
        const char * const name = kui_get_value(e->ui, f->name_el);
        if (name == NULL || name[0] == '\0' || value == NULL) return;
        const kuiedit_value kind = editor_kind_of(f, value);
        r = f->kind == editor_field_new_attribute ? kuiedit_set_attribute(e->doc, name, kind, value) : kuiedit_set_style(e->doc, name, kind, value);
    }
    }
    if (r != kuiedit_ok) fprintf(stderr, "kuiapp: that can't be changed here (edit it in the file)\n");
}

static void editor_report(const kuiedit_result r)
{
    if (r == kuiedit_error) fprintf(stderr, "kuiapp: that can't be done here (edit it in the file)\n");
}

// what the insert field holds (else a text)
static void editor_insert(editor * const e, const int where)
{
    const char * const v = kui_get_value(e->ui, e->insert_field);
    editor_report(kuiedit_insert(e->doc, v != NULL && v[0] != '\0' ? v : "<text>Text</text>", where));
}

static int editor_typing(const editor * const e)
{
    if ((e->insert_field != 0u && kui_focused(e->ui, e->insert_field)) || (e->wrap_field != 0u && kui_focused(e->ui, e->wrap_field))) return 1;
    for (int i = 0; i < e->fields_n; i++)
    {
        if (kui_focused(e->ui, e->fields[i].el) || (e->fields[i].name_el != 0u && kui_focused(e->ui, e->fields[i].name_el))) return 1;
    }
    return 0;
}


// keys, with no field focused
static void editor_keys(editor * const e, const layz_input * const in)
{
    if (editor_typing(e)) return;
    for (layz_u32 i = 0; i < in->keys_n; i++)
    {
        const layz_key * const k = &in->keys[i];
        if (k->codepoint != 0u || k->action == layz_key_release) continue;
        const int cmd = (k->mods & (GLFW_MOD_SUPER | GLFW_MOD_CONTROL)) != 0u;
        const int has = kuiedit_selected(e->doc).node != KUIJS_NO_NODE;
        if (k->key == GLFW_KEY_Z && cmd)
        {
            if (k->mods & GLFW_MOD_SHIFT) { if (kuiedit_can_redo(e->doc)) kuiedit_redo(e->doc); }
            else if (kuiedit_can_undo(e->doc)) kuiedit_undo(e->doc);
        }
        else if ((k->key == GLFW_KEY_DELETE || k->key == GLFW_KEY_BACKSPACE) && has) editor_report(kuiedit_remove(e->doc));
        else if ((k->key == GLFW_KEY_UP || k->key == GLFW_KEY_DOWN) && (k->mods & GLFW_MOD_ALT) && has)
            editor_report(kuiedit_move(e->doc, k->key == GLFW_KEY_UP ? -1 : 1));
        else if (k->key == GLFW_KEY_ESCAPE) kuiedit_select(e->doc, (kuiedit_selection){ KUIJS_NO_NODE, 0, 0 });
    }
}

// (press: where the frame's first left press was, if it had one; the
// document gets only the pointer: the editor's clicks select)
static void editor_frame(editor * const e, const layz_input * const in, const layz_point * const press, const float dt, const float width, const float height)
{
    editor_watch(e);
    if (e->host)
    {
        // the code's cursor: what's around it; the document's state told
        // when it changed (its revision, and its error or none)
        const int cursor = kuiapp_host_cursor();
        if (cursor >= 0) kuiedit_select_offset(e->doc, (size_t)cursor);
        const uint64_t rev = kuiedit_doc_revision(e->doc);
        if (rev != e->told_rev)
        {
            e->told_rev = rev;
            const char * const error = kuiedit_doc_error(e->doc);
            char state[1024];
            snprintf(state, sizeof(state), "%llu %s", (unsigned long long)rev, error != NULL ? error : "");
            kuiapp_host_post("state", state);
        }
    }
    // the document, at the canvas's size
    const layz_point at = e->canvas_at.min;
    float cw = e->canvas_at.max.x - at.x, ch = e->canvas_at.max.y - at.y;
    if (!(cw > 0.0f) || !(ch > 0.0f)) cw = width - 320.0f, ch = height;
    const layz_input doc_in = { .mouse = { in->mouse.x - at.x, in->mouse.y - at.y } };
    if (kuiedit_doc_frame(e->doc) != kuiedit_ok && kuijs_last_error(kuiedit_doc_js(e->doc)) != NULL)
    {
        static int told;
        if (!told++) fprintf(stderr, "kuiapp: %s\n", kuijs_last_error(kuiedit_doc_js(e->doc)));
    }
    kui_update(e->doc_ui, &doc_in, dt, cw, ch);
    // (a document just opened: its selection, now it's run)
    if (e->pending)
    {
        e->pending = 0;
        if (kuiedit_select_offset(e->doc, e->pending_at))
        {
            // (the repeat it was, where it's there)
            kuiedit_selection sel = kuiedit_selected(e->doc);
            if (e->pending_owner != 0u)
            {
                sel.owner = e->pending_owner, sel.index = e->pending_index;
                kuiedit_select(e->doc, sel);
                layz_bounds b;
                if (kuiedit_selection_bounds(e->doc, &b, 1) == 0) kuiedit_select_offset(e->doc, e->pending_at);
            }
            editor_print_selection(e);
        }
    }

    // the editor: the canvas's place, and the inspector (refilled when the
    // text or the selection changed)
    const kuiedit_selection sel = kuiedit_selected(e->doc);
    const uint64_t rev = kuiedit_doc_revision(e->doc);
    if (rev != e->shown_rev || sel.node != e->shown.node || sel.owner != e->shown.owner || sel.index != e->shown.index) e->refill = 1;
    e->shown_rev = rev, e->shown = sel;
    kui_begin(e->ui, 0u);
    kui_set_id(e->ui, kui_open(e->ui, "box", "editor", NULL), "editor");
    e->canvas = kui_leaf(e->ui, "box", "canvas", NULL);
    kui_set_id(e->ui, e->canvas, "canvas");
    editor_inspector(e);
    kui_close(e->ui);
    kui_end(e->ui);
    e->refill = 0;
    kui_update(e->ui, in, dt, width, height);
    e->canvas_at = kui_bounds(e->ui, e->canvas);

    // the inspector's: a field applied, a button pressed
    for (int i = 0; i < e->fields_n; i++)
    {
        if (kui_submitted(e->ui, e->fields[i].el))
        {
            editor_apply(e, &e->fields[i]);
            break;
        }
    }
    if (e->undo != 0u && kui_clicked(e->ui, e->undo) && kuiedit_can_undo(e->doc)) kuiedit_undo(e->doc);
    if (e->redo != 0u && kui_clicked(e->ui, e->redo) && kuiedit_can_redo(e->doc)) kuiedit_redo(e->doc);
    if (e->up != 0u && kui_clicked(e->ui, e->up)) editor_report(kuiedit_move(e->doc, -1));
    if (e->down != 0u && kui_clicked(e->ui, e->down)) editor_report(kuiedit_move(e->doc, 1));
    if (e->remove != 0u && kui_clicked(e->ui, e->remove)) editor_report(kuiedit_remove(e->doc));
    if (e->before != 0u && kui_clicked(e->ui, e->before)) editor_insert(e, kuiedit_before);
    if (e->inside != 0u && kui_clicked(e->ui, e->inside)) editor_insert(e, kuiedit_inside);
    if ((e->after != 0u && kui_clicked(e->ui, e->after)) || (e->insert_field != 0u && kui_submitted(e->ui, e->insert_field))) editor_insert(e, kuiedit_after);
    if ((e->wrap != 0u && kui_clicked(e->ui, e->wrap)) || (e->wrap_field != 0u && kui_submitted(e->ui, e->wrap_field)))
    {
        const char * const tag = kui_get_value(e->ui, e->wrap_field);
        editor_report(kuiedit_wrap(e->doc, tag != NULL && tag[0] != '\0' ? tag : "box"));
    }
    if (e->unwrap != 0u && kui_clicked(e->ui, e->unwrap)) editor_report(kuiedit_unwrap(e->doc));
    for (int i = 0; i < e->conditions_n; i++)
    {
        for (int b = 0; b < 3; b++)
        {
            if (kui_clicked(e->ui, e->conditions[i].buttons[b])) kuiedit_force_condition(e->doc, e->conditions[i].node, b == 0 ? -1 : b == 1 ? 1 : 0);
        }
    }
    if (e->edit_component != 0u && kui_clicked(e->ui, e->edit_component)) editor_edit_component(e);
    else if (e->back != 0u && kui_clicked(e->ui, e->back)) editor_back(e);
    editor_keys(e, in);

    // a drag of the selection: where it would drop, shown; let go, moved
    const layz_bounds c = e->canvas_at;
    if (e->held)
    {
        if ((in->buttons & 1u) == 0u)
        {
            if (e->dragging && e->drop_ok) editor_report(kuiedit_move_to(e->doc, &e->drop));
            e->held = e->dragging = e->drop_ok = 0;
        }
        else
        {
            if (!e->dragging && fabsf(in->mouse.x - e->press.x) + fabsf(in->mouse.y - e->press.y) > 4.0f) e->dragging = 1;
            if (e->dragging)
            {
                float x = in->mouse.x - c.min.x, y = in->mouse.y - c.min.y;
                editor_to_doc(e, &x, &y);
                e->drop_ok = kuiedit_drop_at(e->doc, x, y, &e->drop);
            }
        }
    }
    // a click on the canvas: what made it (twice: its text to edit)
    if (press != NULL && press->x >= c.min.x && press->x < c.max.x && press->y >= c.min.y && press->y < c.max.y)
    {
        e->held = (in->buttons & 1u) != 0u, e->dragging = e->drop_ok = 0;
        const double now = glfwGetTime();
        const int twice = now - e->press_at < 0.4 && fabsf(press->x - e->press.x) < 4.0f && fabsf(press->y - e->press.y) < 4.0f;
        e->press_at = now, e->press = *press;
        editor_select(e, press->x - c.min.x, press->y - c.min.y);
        if (twice)
        {
            const char * text;
            size_t n;
            if (kuiedit_element_text(e->doc, &text, &n)) e->refill = 1, e->press_at = 0.0;
            // (focused once the inspector's made its field)
            for (int i = 0; i < e->fields_n; i++)
            {
                if (e->fields[i].kind == editor_field_text) kui_focus(e->ui, e->fields[i].el);
            }
        }
    }
}

static void outline(const layz_bounds b, const float w, const kvg_color color)
{
    const float x = b.min.x, y = b.min.y, bw = b.max.x - b.min.x, bh = b.max.y - b.min.y;
    kvg_set_fill_color(color);
    kvg_draw_rect(x - w, y - w, bw + 2.0f * w, w);
    kvg_draw_rect(x - w, y + bh, bw + 2.0f * w, w);
    kvg_draw_rect(x - w, y, w, bh);
    kvg_draw_rect(x + bw, y, w, bh);
}

static void editor_draw(editor * const e)
{
    kui_draw(e->ui);
    const layz_bounds c = e->canvas_at;
    kvg_push_scope();
    kvg_translate(c.min.x, c.min.y);
    kvg_clip_rect(0.0f, 0.0f, c.max.x - c.min.x, c.max.y - c.min.y);
    kui_draw(e->doc_ui);
    // (in the document's ui's place: a pixel root's offset and scale; lines
    // as thin as they are unscaled)
    float vx, vy, k;
    kui_view(e->doc_ui, &vx, &vy, &k);
    kvg_translate(vx, vy);
    kvg_scale(k, k);
    // the selection: its repeat picked, and the others (a map's items)
    layz_bounds b[64];
    const size_t n = kuiedit_selection_bounds(e->doc, b, 64);
    for (size_t i = n < 64 ? n : 64; i-- > 0;)
    {
        outline(b[i], (i == 0 ? 2.0f : 1.0f) / k, i == 0 ? (kvg_color){ .c = { 0.05f, 0.4f, 1.0f, 1.0f } } : (kvg_color){ .c = { 0.45f, 0.65f, 1.0f, 0.8f } });
    }
    // a drag's drop: where it goes in, and the line it goes at
    if (e->dragging && e->drop_ok)
    {
        outline(e->drop.into, 1.5f / k, (kvg_color){ .c = { 0.1f, 0.65f, 0.35f, 1.0f } });
        const layz_bounds l = e->drop.line;
        const float w = 1.0f / k;
        kvg_set_fill_color((kvg_color){ .c = { 0.05f, 0.4f, 1.0f, 1.0f } });
        kvg_draw_rect(l.min.x - w, l.min.y - w, l.max.x - l.min.x + 2.0f * w, l.max.y - l.min.y + 2.0f * w);
    }
    kvg_pop_clip();
    kvg_pop_scope();
}

#ifdef __EMSCRIPTEN__
static void write_png(const char * const path, unsigned char * const pixels, const int width, const int height)
{
    (void)pixels, (void)width, (void)height;
    printf("kuiapp: no --shot on the web (%s)\n", path);
}
#else
// RGBA bytes (sRGB, premultiplied) as a PNG, unpremultiplied
static void write_png(const char * const path, unsigned char * const pixels, const int width, const int height)
{
    FILE * const file = fopen(path, "wb");
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png != NULL ? png_create_info_struct(png) : NULL;
    int ok = file != NULL && info != NULL;
    if (ok && !setjmp(png_jmpbuf(png)))
    {
        png_init_io(png, file);
        png_set_IHDR(png, info, (png_uint_32)width, (png_uint_32)height, 8, PNG_COLOR_TYPE_RGBA, PNG_INTERLACE_NONE,
            PNG_COMPRESSION_TYPE_BASE, PNG_FILTER_TYPE_BASE);
        png_write_info(png, info);
        for (int y = 0; y < height; y++)
        {
            unsigned char * const row = pixels + (size_t)y * (size_t)width * 4u;
            for (int x = 0; x < width; x++)
            {
                unsigned char * const p = row + x * 4;
                for (int k = 0; k < 3 && p[3] != 0u; k++) p[k] = (unsigned char)(p[k] * 255u / p[3] > 255u ? 255u : p[k] * 255u / p[3]);
            }
            png_write_row(png, row);
        }
        png_write_end(png, NULL);
    }
    else ok = 0;
    png_destroy_write_struct(&png, &info);
    if (file != NULL) fclose(file);
    printf(ok ? "kuiapp: wrote %s\n" : "kuiapp: writing %s failed\n", path);
}
#endif

static void * render(void * const arg)
{
    app * const a = (app *)arg;
    a->status = 1;
    if (kvg_present_attach(a->present) != kvg_ok)
    {
        fprintf(stderr, "kuiapp: starting %s failed (%s)\n", kvg_present_name(kvg_present_kind_of(a->present)), koi_get_error_string());
        glfwSetWindowShouldClose(a->window, GLFW_TRUE);
        glfwPostEmptyEvent();
        return NULL;
    }
    const kvg_backend backend = kvg_present_kvg_backend(a->present);
    // (the CPU's work, and the hybrid's front end, on threads)
#ifdef KVG_CPU_POOL
    kvg_cpu_pool * pool = NULL;
    if (backend != kvg_backend_koi) kvg_cpu_pool_create(8u, &pool);
#else
    void * const pool = NULL;
#endif
    const int max_w = a->max_w, max_h = a->max_h;
    const kvg_options options = {
        .max_dimensions = { .x = (kvg_u32)max_w, .y = (kvg_u32)max_h },
        .backend = backend,
#ifdef KVG_CPU_POOL
        .start_jobs = pool != NULL ? kvg_cpu_pool_start : NULL,
        .finish_jobs = pool != NULL ? kvg_cpu_pool_finish : NULL,
        .jobs_user = pool,
#endif
        .cpu_frame_capacity = backend == kvg_backend_cpu ? (kvg_size)512 << 20 : 0,
        .max_filter_layers = 8,
        .fonts_options = { .capacity = (scripz_size)32 << 20 },
    };
    kvg_api * api = NULL;
    if (kvg_api_init_alloc(&api, &options, &mems_system_allocator) != kvg_ok)
    {
        fprintf(stderr, "kuiapp: koivg's start failed (%s)\n", koi_get_error_string());
        glfwSetWindowShouldClose(a->window, GLFW_TRUE);
        glfwPostEmptyEvent();
        return NULL;
    }
    kvg_set_api(api);
    if (!add_font(KUIAPP_FONT)) return NULL;
    for (int i = 0; i < a->fonts_n; i++) add_font(a->fonts[i]);
    kvg_set_default_font_family("Open Sans");

    kui * ui = NULL;
    kuijs * js = NULL;
    static editor ed;
    {
        const char * const slash = strrchr(a->path, '/');
        snprintf(app_dir, sizeof(app_dir), "%.*s", slash != NULL ? (int)(slash - a->path) : 0, a->path);
    }
    const kui_options ui_options = { .load_file = load_app_file, .free_file = free_app_file };
    if (kui_init(&ui, &ui_options) != kui_ok) return NULL;
    if (a->edit)
    {
        ed.host = a->host;
        if (!editor_init(&ed, ui, a->path, a->entry, a->data)) return NULL;
        ed.host = a->host;
        js = kuiedit_doc_js(ed.doc);
    }
    else if (kuijs_init(&js, ui, NULL) != kuijs_ok) return NULL;
    for (int i = 0; i < a->css_n; i++)
    {
        char * const css = read_file(a->css[i], NULL);
        if (css == NULL || kui_add_rules(ui, css) != kui_ok) fprintf(stderr, "kuiapp: the styles of %s failed\n", a->css[i]);
        free(css);
    }
    if (a->data != NULL && !a->edit) load_data(js, a->data);
    long long app_at = modified(a->path), data_at = modified(a->data);
    if (a->edit) { }
    else if (kuijs_load(js, a->path) != kuijs_ok) fprintf(stderr, "kuiapp: %s\n", kuijs_last_error(js));
    if (kui_load_fonts(ui) != kui_ok) fprintf(stderr, "kuiapp: an @font-face's font failed to load\n");
    if (kui_load_sprites(ui) != kui_ok) fprintf(stderr, "kuiapp: an @sprites rule's sprites failed to load\n");

    double last = glfwGetTime();
    unsigned char * shot = NULL;
    int shot_done = 0;
    for (int frame = 0; !glfwWindowShouldClose(a->window); frame++)
    {
#ifdef __EMSCRIPTEN__
        // (one thread: the page's events, then a frame, then the browser's)
        if (frame > 0) koi_wait_frame();
        glfwPollEvents();
#endif
        if (!a->edit && modified(a->path) != app_at)
        {
            app_at = modified(a->path);
            if (kuijs_reload(js) != kuijs_ok) fprintf(stderr, "kuiapp: %s\n", kuijs_last_error(js));
        }
        if (a->data != NULL && modified(a->data) != data_at)
        {
            data_at = modified(a->data);
            load_data(a->edit ? kuiedit_doc_js(ed.doc) : js, a->data);
        }
        // (the input since the last frame)
        layz_key keys[KUIAPP_KEYS];
        layz_input in = { 0 };
        float scale_x, scale_y;
        layz_point press;
        int pressed;
        pthread_mutex_lock(&a->input.lock);
        in.mouse = (layz_point){ a->input.mouse_x, a->input.mouse_y };
        in.buttons = a->input.buttons | a->input.pressed;
        a->input.pressed = 0u;
        in.wheel = (layz_point){ a->input.wheel_x, a->input.wheel_y };
        memcpy(keys, a->input.keys, sizeof(layz_key) * (size_t)a->input.keys_n);
        in.keys = keys;
        in.keys_n = (layz_u32)a->input.keys_n;
        in.mods = a->input.mods;
        a->input.wheel_x = a->input.wheel_y = 0.0f;
        pressed = a->input.presses > 0u;
        press = (layz_point){ a->input.press_x, a->input.press_y };
        a->input.presses = 0u;
        a->input.keys_n = 0;
        scale_x = a->input.scale_x, scale_y = a->input.scale_y;
        pthread_mutex_unlock(&a->input.lock);
        const double now = glfwGetTime();
        const float dt = (float)(now - last);
        last = now;

        // (laid out in points, the framebuffer's size over its pixels a point,
        // so a live resize's frames never pair one size with the other's
        // last: drawn at the same scale every frame; past koivg's largest
        // frame, cut off, not shrunk)
        int fw, fh;
        kvg_present_size(a->present, &fw, &fh);
        if (fw <= 0 || fh <= 0 || !(scale_x > 0.0f) || !(scale_y > 0.0f)) continue;
        if (a->edit)
        {
            editor_frame(&ed, &in, pressed ? &press : NULL, dt, (float)fw / scale_x, (float)fh / scale_y);
            // (once its layout's settled: halfway to the shot)
            if (a->select && frame == a->frames / 2) editor_select(&ed, a->select_x, a->select_y);
        }
        else
        {
            if (kuijs_frame(js) != kuijs_ok && frame < 3) fprintf(stderr, "kuiapp: %s\n", kuijs_last_error(js));
            kui_update(ui, &in, dt, (float)fw / scale_x, (float)fh / scale_y);
        }
        kvg_present_cursor(a->present, kui_cursor_name(kui_get_cursor(a->edit ? ed.ui : ui)));
        const float sx = scale_x, sy = scale_y;
        if (fw > max_w) fw = max_w;
        if (fh > max_h) fh = max_h;
        kvg_set_viewport(0u, 0u, (kvg_u32)fw, (kvg_u32)fh);
        kvg_clear((kvg_color){ .c = { 1.0f, 1.0f, 1.0f, 1.0f } });
        if (kvg_begin_frame() != kvg_ok) break;
        kvg_push_scope();
        kvg_scale(sx, sy);
        if (a->edit) editor_draw(&ed);
        else kui_draw(ui);
        kvg_pop_scope();
        const kvg_result ended = kvg_end_frame();
        if (ended != kvg_ok)
        {
            fprintf(stderr, "kuiapp: frame %d failed (%d: %s)\n", frame, (int)ended, koi_get_error_string());
            break;
        }
        // (--shot: the frame as the window shows it, read back)
        if (a->shot != NULL && frame + 1 >= a->frames && !shot_done)
        {
            unsigned char * const grown = (unsigned char *)realloc(shot, (size_t)fw * (size_t)fh * 4u);
            if (grown != NULL) shot = grown, kvg_present_capture(a->present, shot, fw, fh, &shot_done);
        }
        if (kvg_present_frame(a->present) != kvg_ok && frame < 3) fprintf(stderr, "kuiapp: showing a frame failed (%s)\n", koi_get_error_string());
        if (shot_done)
        {
            write_png(a->shot, shot, fw, fh);
            break;
        }
    }
    free(shot);
    if (backend != kvg_backend_cpu) koi_device_synchronize();
    if (a->edit) editor_deinit(&ed);
    else kuijs_deinit(js);
    kui_deinit(ui);
    kvg_set_api(NULL);
    kvg_api_deinit_alloc(api, &mems_system_allocator);
#ifdef KVG_CPU_POOL
    kvg_cpu_pool_destroy(pool);
#endif
    kvg_present_detach(a->present);
    a->status = 0;
    glfwSetWindowShouldClose(a->window, GLFW_TRUE);
    glfwPostEmptyEvent();
    return NULL;
}

static int usage(void)
{
    fprintf(stderr, "usage: kuiapp app[.jsx] [--data state.json] [--css style.css]... [--font file.ttf]... "
        "[--backend metal|webgpu|vulkan|gl|cpu] [--size WxH] [--title text] [--shot file.png [--frames N]] [--edit [--select X,Y] [--host] [--entry page.jsx]]\n");
    return 2;
}

int main(int argc, char ** argv)
{
    static app a;
    const char * title = "kuiapp";
    int width = 1024, height = 768;
    kvg_present_kind backend = kvg_present_auto;
    a.frames = 90;
    for (int i = 1; i < argc; i++)
    {
        const int more = i + 1 < argc;
        if (strcmp(argv[i], "--data") == 0 && more) a.data = argv[++i];
        else if (strcmp(argv[i], "--css") == 0 && more && a.css_n < KUIAPP_MAX) a.css[a.css_n++] = argv[++i];
        else if (strcmp(argv[i], "--font") == 0 && more && a.fonts_n < KUIAPP_MAX) a.fonts[a.fonts_n++] = argv[++i];
        else if (strcmp(argv[i], "--size") == 0 && more)
        {
            if (sscanf(argv[++i], "%dx%d", &width, &height) != 2 || width < 64 || height < 64) return usage();
        }
        else if (strcmp(argv[i], "--title") == 0 && more) title = argv[++i];
        else if (strcmp(argv[i], "--shot") == 0 && more) a.shot = argv[++i];
        else if (strcmp(argv[i], "--frames") == 0 && more) a.frames = atoi(argv[++i]);
        else if (strcmp(argv[i], "--edit") == 0) a.edit = 1;
        else if (strcmp(argv[i], "--host") == 0) a.host = 1;
        else if (strcmp(argv[i], "--entry") == 0 && more) a.entry = argv[++i];
        else if (strcmp(argv[i], "--select") == 0 && more)
        {
            if (sscanf(argv[++i], "%f,%f", &a.select_x, &a.select_y) != 2) return usage();
            a.select = 1;
        }
        else if (strcmp(argv[i], "--backend") == 0 && more)
        {
            backend = kvg_present_parse(argv[++i]);
            if (backend == ~0u) return usage();
        }
        else if (argv[i][0] == '-' || a.path != NULL) return usage();
        else a.path = argv[i];
    }
    if (a.path == NULL) return usage();
    static char app_buf[1024], data_buf[1024];
    kuijs_find_app(a.path, &a.path, &a.data, app_buf, data_buf, sizeof(app_buf));

    if (!glfwInit())
    {
        fprintf(stderr, "kuiapp: no window system\n");
        return 1;
    }
    kvg_present_hints(backend);
    a.window = glfwCreateWindow(width, height, title, NULL, NULL);
    if (a.window == NULL)
    {
        glfwTerminate();
        return 1;
    }
#ifdef __EMSCRIPTEN__
    // (the canvas as large as its container, the page: shell.html)
    emscripten_glfw_make_canvas_resizable(a.window, "#canvas-container", NULL);
#endif
    if (kvg_present_create(&a.present, a.window, backend) != kvg_ok)
    {
        fprintf(stderr, "kuiapp: showing koivg in the window failed (%s)\n", koi_get_error_string());
        glfwTerminate();
        return 1;
    }
    printf("kuiapp: %s\n", kvg_present_name(kvg_present_kind_of(a.present)));
    pthread_mutex_init(&a.input.lock, NULL);
    glfwGetWindowContentScale(a.window, &a.input.scale_x, &a.input.scale_y);
    glfwSetWindowUserPointer(a.window, &a);
    glfwSetFramebufferSizeCallback(a.window, on_framebuffer);
    glfwSetWindowContentScaleCallback(a.window, on_scale);
    glfwSetCursorPosCallback(a.window, on_cursor);
    glfwSetMouseButtonCallback(a.window, on_button);
    glfwSetScrollCallback(a.window, on_scroll);
    glfwSetKeyCallback(a.window, on_key);
    glfwSetCharCallback(a.window, on_char);

    // (koivg's frames up to the largest monitor's pixels)
    int monitors_n = 0;
    GLFWmonitor ** const monitors = glfwGetMonitors(&monitors_n);
    for (int i = 0; i < monitors_n; i++)
    {
        const GLFWvidmode * const mode = glfwGetVideoMode(monitors[i]);
        float sx = 1.0f, sy = 1.0f;
        glfwGetMonitorContentScale(monitors[i], &sx, &sy);
        if (mode != NULL && (int)(mode->width * sx) > a.max_w) a.max_w = (int)(mode->width * sx);
        if (mode != NULL && (int)(mode->height * sy) > a.max_h) a.max_h = (int)(mode->height * sy);
    }
#ifdef __EMSCRIPTEN__
    // (the page's: as large as its screen, in its pixels)
    {
        int sw = 0, sh = 0;
        emscripten_get_screen_size(&sw, &sh);
        const double dpr = emscripten_get_device_pixel_ratio();
        if ((int)(sw * dpr) > a.max_w) a.max_w = (int)(sw * dpr);
        if ((int)(sh * dpr) > a.max_h) a.max_h = (int)(sh * dpr);
    }
#endif
    if (a.max_w < 2048) a.max_w = 2048;
    if (a.max_h < 2048) a.max_h = 2048;
#ifdef __EMSCRIPTEN__
    render(&a);
#else
    // (the main thread waits for events; the render thread draws)
    pthread_t thread;
    if (pthread_create(&thread, NULL, render, &a) != 0) return 1;
    while (!glfwWindowShouldClose(a.window))
    {
        glfwWaitEvents();
        kvg_present_update_cursor(a.present);
    }
    pthread_join(thread, NULL);
#endif

    kvg_present_destroy(a.present);
    glfwDestroyWindow(a.window);
    glfwTerminate();
    return a.status;
}
