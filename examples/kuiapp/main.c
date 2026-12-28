// kuiapp: a kui JSX app in a native window, on any of koivg's backends the
// machine has (examples/present: Metal, WebGPU, Vulkan, GL, the CPU), on a
// render thread: the main thread only waits for the window's events, so it
// keeps drawing while the window's live resized.
//
//     kuiapp app[.jsx] [--data state.json] [--css style.css]... [--font file.ttf]...
//         [--backend metal|webgpu|vulkan|gl|cpu] [--size WxH] [--title text] [--shot file.png [--frames N]]
//         [--edit [--select X,Y]]
//
// The app by its name: app.jsx (app, app.jsx or app.json given), its data
// app.json beside it, if there's one (--data: another). Saved, the app's
// loaded again; its data (a JSON file: useData() in the
// app) read again. --css: rules added before the app runs (read once).
// --font: fonts added (Open Sans is there, the default family). --shot: N
// frames (90), then the window's frame written as a PNG, and out. The
// backend: --backend, else KOI_BACKEND, else Metal on macOS, WebGPU
// elsewhere. kui's clipboard is its own (GLFW's is the main thread's).
// --edit: in the editor (kuiedit.h), the app's canvas beside its code: a
// click on the canvas selects what made it, the code's cursor what's around
// it (the code read only, for now; the file can be changed in another
// editor: saved, it's taken in, as is a change to a .jsx it imports). --select: what's at a point of the
// canvas (in points) selected halfway to the shot (for --shot).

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

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#ifndef KUIAPP_FONT
#   define KUIAPP_FONT "tests/assets/fonts/open-sans/OpenSans[wdth,wght].ttf"
#endif
// (--edit's code)
#ifndef KUIAPP_MONO_FONT
#   define KUIAPP_MONO_FONT "tests/assets/fonts/IBM_Plex_Mono/IBMPlexMono-Regular.ttf"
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
    int css_n, fonts_n, frames, edit;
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
    if (action == GLFW_PRESS) in->buttons |= 1u << button;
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

typedef struct editor
{
    // the editor's own kui (the code view beside the canvas's place), and
    // the document's (the canvas)
    kui * ui;
    kui * doc_ui;
    kui_el canvas, code;
    kuiedit_doc * doc;
    // where the canvas is (as last laid out), and the code's selection as
    // last seen (codepoints)
    layz_bounds canvas_at;
    kvg_u32 anchor, caret;
    // its files when last looked at (kuiedit_doc_file's order; 0: not yet)
    long long seen[64];
} editor;

static const char editor_css[] =
    "#editor { flex-direction: row; width: 100%; height: 100%; }\n"
    "#canvas { flex-grow: 1; height: 100%; }\n"
    "#code { width: 45%; height: 100%; font-family: 'IBM Plex Mono'; font-size: 12px; padding: 8px; background-color: #f4f4f4; }\n";

static kvg_bool editor_init(editor * const e, kui * const doc_ui, const char * const path)
{
    *e = (editor){ .doc_ui = doc_ui };
    size_t n = 0;
    char * const text = read_file(path, &n);
    if (text == NULL)
    {
        fprintf(stderr, "kuiapp: can't read %s\n", path);
        return kvg_false;
    }
    const kuiedit_doc_options o = { .name = path, .text = text, .len = n, .ui = doc_ui };
    const kuiedit_result r = kuiedit_doc_init(&e->doc, &o);
    free(text);
    if (r != kuiedit_ok || kui_init(&e->ui, NULL) != kui_ok || kui_add_rules(e->ui, editor_css) != kui_ok) return kvg_false;
    if (kuiedit_doc_error(e->doc) != NULL) fprintf(stderr, "kuiapp: %s\n", kuiedit_doc_error(e->doc));
    return kvg_true;
}

static void editor_deinit(editor * const e)
{
    kuiedit_doc_deinit(e->doc);
    kui_deinit(e->ui);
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

// the code's selection on the selected node (its bytes as codepoints)
static void editor_show_selection(editor * const e)
{
    size_t s, t;
    if (!kuiedit_selection_range(e->doc, &s, &t)) return;
    const ropez_rope text = kuiedit_doc_text(e->doc);
    e->anchor = (kvg_u32)ropez_convert(text, s, ropez_metric_bytes, ropez_metric_codepoints);
    e->caret = (kvg_u32)ropez_convert(text, t, ropez_metric_bytes, ropez_metric_codepoints);
    kui_focus(e->ui, e->code);
    kui_select(e->ui, e->code, e->anchor, e->caret);
}

// (press: where the frame's first left press was, if it had one)
static void editor_frame(editor * const e, const layz_input * const in, const layz_point * const press, const float dt, const float width, const float height)
{
    editor_watch(e);
    // the document, at the canvas's size, given only the pointer (the
    // editor's clicks select)
    const layz_point at = e->canvas_at.min;
    float cw = e->canvas_at.max.x - at.x, ch = e->canvas_at.max.y - at.y;
    if (!(cw > 0.0f) || !(ch > 0.0f)) cw = width * 0.55f, ch = height;
    const layz_input doc_in = { .mouse = { in->mouse.x - at.x, in->mouse.y - at.y } };
    if (kuiedit_doc_frame(e->doc) != kuiedit_ok && kuijs_last_error(kuiedit_doc_js(e->doc)) != NULL)
    {
        static int told;
        if (!told++) fprintf(stderr, "kuiapp: %s\n", kuijs_last_error(kuiedit_doc_js(e->doc)));
    }
    kui_update(e->doc_ui, &doc_in, dt, cw, ch);

    // the editor: the canvas's place, and the code
    kui_begin(e->ui, 0u);
    kui_set_id(e->ui, kui_open(e->ui, "box", "editor", NULL), "editor");
    e->canvas = kui_leaf(e->ui, "box", "canvas", NULL);
    kui_set_id(e->ui, e->canvas, "canvas");
    e->code = kui_leaf(e->ui, "textarea", "code", NULL);
    kui_set_id(e->ui, e->code, "code");
    // (its text the document's, every frame: read only)
    kui_set_value(e->ui, e->code, kuiedit_doc_source(e->doc));
    kui_close(e->ui);
    kui_end(e->ui);
    kui_update(e->ui, in, dt, width, height);
    e->canvas_at = kui_bounds(e->ui, e->canvas);

    // a click on the canvas: what made it, shown in the code
    const layz_bounds c = e->canvas_at;
    if (press != NULL && press->x >= c.min.x && press->x < c.max.x && press->y >= c.min.y && press->y < c.max.y)
    {
        if (kuiedit_select_at(e->doc, press->x - c.min.x, press->y - c.min.y)) editor_show_selection(e);
        return;
    }
    // the code's cursor moved: what's around it
    kvg_u32 anchor, caret;
    kui_selection(e->ui, e->code, &anchor, &caret);
    if (anchor != e->anchor || caret != e->caret)
    {
        e->anchor = anchor, e->caret = caret;
        kuiedit_select_offset(e->doc, ropez_convert(kuiedit_doc_text(e->doc), caret, ropez_metric_codepoints, ropez_metric_bytes));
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
    // the selection: its repeat picked, and the others (a map's items)
    layz_bounds b[64];
    const size_t n = kuiedit_selection_bounds(e->doc, b, 64);
    for (size_t i = n < 64 ? n : 64; i-- > 0;)
    {
        outline(b[i], i == 0 ? 2.0f : 1.0f, i == 0 ? (kvg_color){ .c = { 0.05f, 0.4f, 1.0f, 1.0f } } : (kvg_color){ .c = { 0.45f, 0.65f, 1.0f, 0.8f } });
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
    if (a->edit) add_font(KUIAPP_MONO_FONT);
    kvg_set_default_font_family("Open Sans");

    kui * ui = NULL;
    kuijs * js = NULL;
    static editor ed;
    if (kui_init(&ui, NULL) != kui_ok) return NULL;
    if (a->edit)
    {
        if (!editor_init(&ed, ui, a->path)) return NULL;
        js = kuiedit_doc_js(ed.doc);
    }
    else if (kuijs_init(&js, ui, NULL) != kuijs_ok) return NULL;
    for (int i = 0; i < a->css_n; i++)
    {
        char * const css = read_file(a->css[i], NULL);
        if (css == NULL || kui_add_rules(ui, css) != kui_ok) fprintf(stderr, "kuiapp: the styles of %s failed\n", a->css[i]);
        free(css);
    }
    if (a->data != NULL) load_data(js, a->data);
    long long app_at = modified(a->path), data_at = modified(a->data);
    if (a->edit) kuiedit_doc_run(ed.doc);
    else if (kuijs_load(js, a->path) != kuijs_ok) fprintf(stderr, "kuiapp: %s\n", kuijs_last_error(js));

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
            load_data(js, a->data);
        }
        // (the input since the last frame)
        layz_key keys[KUIAPP_KEYS];
        layz_input in = { 0 };
        float scale_x, scale_y;
        layz_point press;
        int pressed;
        pthread_mutex_lock(&a->input.lock);
        in.mouse = (layz_point){ a->input.mouse_x, a->input.mouse_y };
        in.buttons = a->input.buttons;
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
            if (a->select && frame == a->frames / 2 && kuiedit_select_at(ed.doc, a->select_x, a->select_y)) editor_show_selection(&ed);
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
        "[--backend metal|webgpu|vulkan|gl|cpu] [--size WxH] [--title text] [--shot file.png [--frames N]] [--edit [--select X,Y]]\n");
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
