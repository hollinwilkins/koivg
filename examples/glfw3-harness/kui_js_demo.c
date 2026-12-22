// kui's demo as JSX (kui_demo.jsx) run by kuijs.h: QuickJS, with the JSX
// turned to JS as it loads. In a window the file is watched: saved, it's
// loaded again (its state starts again; kui's elements are kept).

#include "scenes.h"

#include "kui.h"
#define KUIJS_IMPLEMENTATION
#include "kuijs.h"

#include <sys/stat.h>

#ifndef KUI_JS_DEMO
#   define KUI_JS_DEMO "examples/glfw3-harness/kui_demo.jsx"
#endif

static kui * ui;
static kuijs * js;
static long long loaded_at;

static long long modified(const char * const path)
{
    struct stat st;
    return stat(path, &st) == 0 ? (long long)st.st_mtime : 0;
}

static kvg_bool start(void)
{
    if (!harness_open_sans() || kui_init(&ui, NULL) != kui_ok || kui_add_rules(ui, kui_demo_sheet) != kui_ok) return kvg_false;
    if (kuijs_init(&js, ui, NULL) != kuijs_ok) return kvg_false;
    loaded_at = modified(KUI_JS_DEMO);
    return kuijs_load(js, KUI_JS_DEMO) == kuijs_ok;
}

void scene_kui_js(const float t)
{
    static kvg_bool started;
    static float last;
    if (!started)
    {
        if (!start()) return;
        started = kvg_true;
        last = t;
        // (a first frame laid out, for what's placed by others' bounds: the knob)
        kuijs_frame(js);
        kui_update(ui, NULL, 0.0f, (float)HARNESS_SIZE, (float)HARNESS_SIZE);
    }
    if (modified(KUI_JS_DEMO) != loaded_at)
    {
        loaded_at = modified(KUI_JS_DEMO);
        kuijs_reload(js);
    }
    const float dt = t - last;
    last = t;
    layz_key keys[32];
    const int keys_n = harness_now.keys_n < 32 ? harness_now.keys_n : 32;
    for (int i = 0; i < keys_n; i++)
    {
        const harness_key * const k = &harness_now.keys[i];
        keys[i] = (layz_key){ k->key, (k->mods & 1u) != 0u ? LAYZ_MOD_SHIFT : 0u, k->action, k->codepoint };
    }
    const layz_input in = {
        .mouse = { harness_now.mouse_x, harness_now.mouse_y },
        .buttons = harness_now.buttons,
        .wheel = { harness_now.wheel_x, harness_now.wheel_y },
        .keys = keys,
        .keys_n = (layz_u32)keys_n,
    };
    kuijs_frame(js);
    const float size = (float)HARNESS_SIZE;
    kui_update(ui, &in, dt > 0.0f ? dt : 0.0f, size, size);
    kui_draw(ui);
}
