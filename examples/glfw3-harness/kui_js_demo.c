// kui's JSX scenes, run by kuijs.h: QuickJS, with the JSX turned to JS as
// it loads. kui-js: kui's demo (kui_demo.jsx); kui-form: text inputs
// (kui_form.jsx); kui-layout: its layout's gallery (examples/apps/gallery.jsx). In a window their files are watched: saved, they're
// loaded again (their state starts again; kui's elements are kept).

#include "scenes.h"

#include "kui.h"
#define KUIJS_IMPLEMENTATION
#include "kuijs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifndef KUI_JS_DEMO
#   define KUI_JS_DEMO "examples/glfw3-harness/kui_demo.jsx"
#endif
#ifndef KUI_JS_FORM
#   define KUI_JS_FORM "examples/glfw3-harness/kui_form.jsx"
#endif
#ifndef KUI_JS_LAYOUT
#   define KUI_JS_LAYOUT "examples/apps/gallery.jsx"
#endif

typedef struct js_scene
{
    const char * path;
    // the scene's style sheet (NULL: its script's own)
    const char * sheet;
    kui * ui;
    kuijs * js;
    long long loaded_at;
    kvg_bool started;
    float last;
} js_scene;

static js_scene demo = { KUI_JS_DEMO, kui_demo_sheet };
static js_scene form = { KUI_JS_FORM, NULL };
static js_scene layout = { KUI_JS_LAYOUT, NULL };
// (the harness's hud, white-room and perspective scenes as kui JSX: what
// kui's frames cost against the C ones)
static js_scene hud = { "examples/apps/scenes/hud.jsx", NULL };
static js_scene white_room = { "examples/apps/scenes/white-room.jsx", NULL };
static js_scene perspective = { "examples/apps/scenes/perspective.jsx", NULL };

static long long modified(const char * const path)
{
    struct stat st;
    return stat(path, &st) == 0 ? (long long)st.st_mtime : 0;
}

static const char * get_clipboard(void * const userdata)
{
    (void)userdata;
    return harness_get_clipboard != NULL ? harness_get_clipboard() : NULL;
}

static void set_clipboard(void * const userdata, const char * const text)
{
    (void)userdata;
    if (harness_set_clipboard != NULL) harness_set_clipboard(text);
}

// a file its styles name (@font-face's): by its path from the script's
// directory, else as it is
static void * load_file(void * const user, const char * const path, kvg_size * const len)
{
    const js_scene * const sc = (const js_scene *)user;
    char full[2048];
    const char * const slash = strrchr(sc->path, '/');
    if (path[0] != '/' && slash != NULL) snprintf(full, sizeof(full), "%.*s/%s", (int)(slash - sc->path), sc->path, path);
    else snprintf(full, sizeof(full), "%s", path);
    for (int pass = 0; pass < 2; pass++)
    {
        FILE * const f = fopen(pass == 0 ? full : path, "rb");
        if (f == NULL) continue;
        fseek(f, 0, SEEK_END);
        const long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        void * const data = malloc(n > 0 ? (size_t)n : 1u);
        const kvg_bool read = data != NULL && fread(data, 1, (size_t)n, f) == (size_t)n;
        fclose(f);
        if (!read)
        {
            free(data);
            return NULL;
        }
        *len = (kvg_size)n;
        return data;
    }
    return NULL;
}

static void free_file(void * const user, void * const data)
{
    (void)user;
    free(data);
}

static kvg_bool start(js_scene * const sc)
{
    // (the system's clipboard in a window; kui's own headless; room for
    // scenes of thousands, as kuiapp's)
    kui_options options = { .load_file = load_file, .free_file = free_file, .file_userdata = sc, .max_elements = 16384u };
    if (harness_get_clipboard != NULL)
    {
        options.get_clipboard = get_clipboard;
        options.set_clipboard = set_clipboard;
    }
    if (!harness_open_sans() || kui_init(&sc->ui, &options) != kui_ok) return kvg_false;
    if (sc->sheet != NULL && kui_add_rules(sc->ui, sc->sheet) != kui_ok) return kvg_false;
    if (kuijs_init(&sc->js, sc->ui, NULL) != kuijs_ok) return kvg_false;
    sc->loaded_at = modified(sc->path);
    if (kuijs_load(sc->js, sc->path) != kuijs_ok) return kvg_false;
    // (its @font-face and @sprites rules' files)
    return kui_load_fonts(sc->ui) == kui_ok && kui_load_sprites(sc->ui) == kui_ok;
}

static void run(js_scene * const sc, const float t)
{
    if (!sc->started)
    {
        if (!start(sc)) return;
        sc->started = kvg_true;
        sc->last = t;
        // (a first frame laid out, for what's placed by others' bounds, and
        // focus asked for)
        kuijs_frame(sc->js);
        kui_update(sc->ui, NULL, 0.0f, (float)HARNESS_SIZE, (float)HARNESS_SIZE);
    }
    if (modified(sc->path) != sc->loaded_at)
    {
        sc->loaded_at = modified(sc->path);
        kuijs_reload(sc->js);
    }
    const float dt = t - sc->last;
    sc->last = t;
    layz_key keys[32];
    const int keys_n = harness_now.keys_n < 32 ? harness_now.keys_n : 32;
    for (int i = 0; i < keys_n; i++)
    {
        const harness_key * const k = &harness_now.keys[i];
        keys[i] = (layz_key){ k->key, k->mods, k->action, k->codepoint };
    }
    const layz_input in = {
        .mouse = { harness_now.mouse_x, harness_now.mouse_y },
        .buttons = harness_now.buttons,
        .wheel = { harness_now.wheel_x, harness_now.wheel_y },
        .keys = keys,
        .keys_n = (layz_u32)keys_n,
        .mods = harness_now.mods,
    };
    kuijs_frame(sc->js);
    const float size = (float)HARNESS_SIZE;
    kui_update(sc->ui, &in, dt > 0.0f ? dt : 0.0f, size, size);
    kui_draw(sc->ui);
    harness_cursor = kui_cursor_name(kui_get_cursor(sc->ui));
}

void scene_kui_js(const float t)
{
    run(&demo, t);
}

void scene_kui_form(const float t)
{
    run(&form, t);
}

void scene_kui_layout(const float t)
{
    run(&layout, t);
}

void scene_kui_hud(const float t)
{
    run(&hud, t);
}

void scene_kui_white_room(const float t)
{
    run(&white_room, t);
}

void scene_kui_perspective(const float t)
{
    run(&perspective, t);
}
