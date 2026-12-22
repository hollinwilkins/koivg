// Copyright (C) 2026 Hollin Wilkins
// SPDX-License-Identifier: Zlib

#ifndef KUI_RAYLIB_H
#define KUI_RAYLIB_H

/*

kui_raylib.h v0.1.0 - kui in a raylib window
by Hollin Wilkins

WHAT DOES THIS LIBRARY DO?
    Hosts kui (kui.h, and kuijs.h's JSX) in a raylib program: raylib's input
    this frame as kui's (the mouse, its wheel, keys pressed and repeated,
    text typed, the modifiers), raylib's clipboard as kui's, and kui drawn by
    koivg (at the window's pixel scale) into a raylib texture, drawn over
    whatever raylib drew (premultiplied alpha). Built with koi's OpenGL ES
    3.0 backend (KOI_GLES30: koicc's defaults), koivg draws on the GPU in
    raylib's own GL context (koivg's hybrid backend, encoding into the
    texture); otherwise, or with kuiray_options.cpu, on the CPU, uploading
    what changed. A frame whose kui draws the same as the last isn't drawn
    (koivg's work skipped); on the CPU, one that does is drawn only where
    kui's elements are (and were).

USING IT
    InitWindow(1280, 720, "app");
    kuiray * kr;
    kuiray_init(&kr, NULL);                       // after InitWindow
    kuiray_add_font_file(kr, "fonts/OpenSans.ttf");
    kui_options options = { 0 };
    kuiray_clipboard(kr, &options);
    kui_init(&ui, &options);
    while (!WindowShouldClose())
    {
        const layz_input in = kuiray_input(kr);
        // (kuijs_frame(js) here, for JSX)
        kui_update(ui, &in, GetFrameTime(), GetScreenWidth(), GetScreenHeight());
        kuiray_render(kr, ui);                    // before BeginDrawing
        BeginDrawing();
        // ... raylib's own drawing ...
        kuiray_draw(kr);
        EndDrawing();
    }
    kuiray_deinit(kr);

    kuiray_wants_mouse says whether the mouse is over kui (or dragging in
    it), for the program to leave it to kui.

    For kui's backdrop-filter to blur raylib's scene, draw the scene into a
    RenderTexture2D (the window's render size) and kui over it:
        BeginTextureMode(scene);
        // ... raylib's own drawing ...
        EndTextureMode();
        kuiray_render_over(kr, ui, scene.texture);
        BeginDrawing();
        kuiray_draw(kr);                          // the scene and kui
        EndDrawing();

COMPILING & LINKING
    In one C file, after koivg's, layz's and kui's implementations (with
    KVG_CPU_POOL for threads):
        #define KUI_RAYLIB_IMPLEMENTATION
        #include "kui_raylib.h"
    Link raylib.
*/

#include "raylib.h"
#include "kui.h"

#ifndef KUI_RAYLIB_EXPORT
#   ifdef KUI_RAYLIB_STATIC
#       define KUI_RAYLIB_EXPORT static
#   else
#       ifdef __cplusplus
#           define KUI_RAYLIB_EXPORT extern "C"
#       else
#           define KUI_RAYLIB_EXPORT extern
#       endif
#   endif
#endif

typedef struct kuiray kuiray;

typedef struct kuiray_options
{
    // the most pixels drawn across and down (0: the current monitor's, at
    // the window's pixel scale)
    int max_width, max_height;
    // the CPU's threads drawing (0: its cores', at most 8; KVG_CPU_POOL's,
    // else 1)
    int threads;
    // fonts' memory (0: 32 MB)
    size_t fonts_capacity;
    // koivg's frame memory (0: 64 MB; on the CPU, 8 float images at the
    // most pixels more, 16 bytes a pixel each: its target, backdrops and
    // filtered layers)
    size_t frame_capacity;
    // koivg on the CPU even when it can use the GPU
    kvg_bool cpu;
} kuiray_options;

// after InitWindow: a koivg api (hybrid in raylib's GL context, else the
// CPU's), current from now on, and its texture
KUI_RAYLIB_EXPORT kvg_result kuiray_init(kuiray ** kr, const kuiray_options * options);
KUI_RAYLIB_EXPORT void kuiray_deinit(kuiray * kr);
// a font for kui's text (koivg's kvg_add_font, from a file)
KUI_RAYLIB_EXPORT kvg_result kuiray_add_font_file(kuiray * kr, const char * path);
// raylib's clipboard as kui's (options before kui_init)
KUI_RAYLIB_EXPORT void kuiray_clipboard(kuiray * kr, kui_options * options);

// raylib's input this frame, for kui_update (its keys kr's until the next)
KUI_RAYLIB_EXPORT layz_input kuiray_input(kuiray * kr);
// whether the mouse is kui's: over an element of its (not its root), or
// its buttons pressed there and still down (after kui_update; ask each
// frame: what's under it is kept for the next press)
KUI_RAYLIB_EXPORT kvg_bool kuiray_wants_mouse(kuiray * kr, const kui * ui);

// kui drawn (after kui_update, before BeginDrawing) into kr's texture: only
// when what it draws changed, and only where it draws (and did)
KUI_RAYLIB_EXPORT kvg_result kuiray_render(kuiray * kr, const kui * ui);
// kui drawn over scene (as a RenderTexture2D's texture: the window's render
// size, rows bottom up) into kr's texture, every frame: what kui's
// backdrop filters filter. kuiray_draw then draws both.
KUI_RAYLIB_EXPORT kvg_result kuiray_render_over(kuiray * kr, const kui * ui, Texture2D scene);
// how many times kuiray_render drew (it skips what's unchanged)
KUI_RAYLIB_EXPORT unsigned long kuiray_renders(const kuiray * kr);
// kr's texture drawn over the window (in BeginDrawing ... EndDrawing)
KUI_RAYLIB_EXPORT void kuiray_draw(const kuiray * kr);
KUI_RAYLIB_EXPORT Texture2D kuiray_texture(const kuiray * kr);
// koivg's api (kuiray_init made it current)
KUI_RAYLIB_EXPORT kvg_api * kuiray_api(const kuiray * kr);
// whether koivg draws on the GPU (else the CPU)
KUI_RAYLIB_EXPORT kvg_bool kuiray_gpu(const kuiray * kr);

#endif // KUI_RAYLIB_H

#ifdef KUI_RAYLIB_IMPLEMENTATION
#ifndef KUI_RAYLIB_IMPLEMENTED
#define KUI_RAYLIB_IMPLEMENTED

#include <stdlib.h>
#include <string.h>
#ifdef KVG_CPU_POOL
#   include <unistd.h>
#endif
#include "rlgl.h"

#if defined(KOI_GLES30) && !defined(__EMSCRIPTEN__)
// raylib's GLFW: GL's functions for koi
extern void (*glfwGetProcAddress(const char * name))(void);
static void * kuiray__gl_proc(const char * const name)
{
    return (void *)glfwGetProcAddress(name);
}
#endif

#define KUIRAY__KEYS 64

struct kuiray
{
    kvg_api * api;
#ifdef KVG_CPU_POOL
    kvg_cpu_pool * pool;
#endif
    // on the GPU: koi's context (raylib's GL context) and the texture as koi's
    kvg_bool gpu;
    koi_context * koi;
    koi_texture * target;
    // kuiray_render_over's scene, as koi's (its GL name's)
    koi_texture * scene;
    unsigned scene_id;
    int max_width, max_height;
    // the texture (its size in pixels) and its pixels (sRGB, premultiplied)
    Texture2D texture;
    int width, height;
    unsigned char * pixels;
    // the window's size it was drawn for
    float screen_width, screen_height;
    layz_key keys[KUIRAY__KEYS];
    // the mouse's buttons down; whether they went down over kui
    layz_button buttons;
    kvg_bool captured, over;
    // what was drawn last (kui_draw_hash), and where (pixels); renders made
    kvg_u64 hash;
    int x0, y0, x1, y1;
    unsigned long renders;
};

KUI_RAYLIB_EXPORT kvg_result kuiray_init(kuiray ** const out, const kuiray_options * const options)
{
    const kuiray_options o = options != NULL ? *options : (kuiray_options){ 0 };
    kuiray * const kr = (kuiray *)calloc(1, sizeof(kuiray));
    if (kr == NULL) return kvg_alloc;
    const Vector2 dpi = GetWindowScaleDPI();
    const int monitor = GetCurrentMonitor();
    kr->max_width = o.max_width > 0 ? o.max_width : (int)((float)GetMonitorWidth(monitor) * dpi.x + 0.5f);
    kr->max_height = o.max_height > 0 ? o.max_height : (int)((float)GetMonitorHeight(monitor) * dpi.y + 0.5f);
    // (the window's own, if it's bigger: a monitor's size can be its points)
    if (kr->max_width < GetRenderWidth()) kr->max_width = GetRenderWidth();
    if (kr->max_height < GetRenderHeight()) kr->max_height = GetRenderHeight();
#ifdef KOI_GLES30
    // (raylib's context, current: GL through its loader)
#   ifdef __EMSCRIPTEN__
    if (!o.cpu && koigles30_init(NULL, &kr->koi) == KOI_SUCCESS) kr->gpu = kvg_true;
#   else
    if (!o.cpu && koigles30_init(kuiray__gl_proc, &kr->koi) == KOI_SUCCESS) kr->gpu = kvg_true;
#   endif
    if (kr->gpu) koi_set_context(kr->koi);
#endif
    kvg_options k = {
        .max_dimensions = { .x = (kvg_u32)kr->max_width, .y = (kvg_u32)kr->max_height },
        .backend = kr->gpu ? kvg_backend_hybrid : kvg_backend_cpu,
        .fonts_options = { .capacity = o.fonts_capacity > 0 ? (scripz_size)o.fonts_capacity : (scripz_size)32 << 20 },
        .max_filter_layers = 8,
        .cpu_frame_capacity = o.frame_capacity > 0 ? (kvg_size)o.frame_capacity :
            ((kvg_size)64 << 20) + (kr->gpu ? 0u : (kvg_size)8u * 16u * (kvg_size)kr->max_width * (kvg_size)kr->max_height),
    };
#ifdef KVG_CPU_POOL
    int threads = o.threads;
    if (threads <= 0)
    {
        const long cores = sysconf(_SC_NPROCESSORS_ONLN);
        threads = cores > 8 ? 8 : cores > 0 ? (int)cores : 4;
    }
    if (threads > 1 && kvg_cpu_pool_create((kvg_u32)threads, &kr->pool) == kvg_ok)
    {
        k.start_jobs = kvg_cpu_pool_start;
        k.finish_jobs = kvg_cpu_pool_finish;
        k.jobs_user = kr->pool;
    }
#endif
    const kvg_result r = kvg_api_init_alloc(&kr->api, &k, &mems_system_allocator);
    if (r != kvg_ok)
    {
        kuiray_deinit(kr);
        return r;
    }
    kvg_set_api(kr->api);
    *out = kr;
    return kvg_ok;
}

KUI_RAYLIB_EXPORT void kuiray_deinit(kuiray * const kr)
{
    if (kr == NULL) return;
    if (kr->target != NULL) koi_texture_destroy(kr->target);
    if (kr->scene != NULL) koi_texture_destroy(kr->scene);
    if (kr->texture.id != 0) UnloadTexture(kr->texture);
    free(kr->pixels);
    if (kr->api != NULL)
    {
        if (kvg_get_api() == kr->api) kvg_set_api(NULL);
        kvg_api_deinit_alloc(kr->api, &mems_system_allocator);
    }
    if (kr->koi != NULL)
    {
        if (koi_get_context() == kr->koi) koi_set_context(NULL);
        koi_context_destroy(kr->koi);
    }
#ifdef KVG_CPU_POOL
    kvg_cpu_pool_destroy(kr->pool);
#endif
    free(kr);
}

KUI_RAYLIB_EXPORT kvg_result kuiray_add_font_file(kuiray * const kr, const char * const path)
{
    int n = 0;
    unsigned char * const data = LoadFileData(path, &n);
    if (data == NULL) return kvg_error;
    kvg_set_api(kr->api);
    const kvg_result r = kvg_add_font(data, (kvg_size)n);
    UnloadFileData(data);
    return r;
}

static const char * kuiray__get_clipboard(void * const userdata)
{
    (void)userdata;
    return GetClipboardText();
}

static void kuiray__set_clipboard(void * const userdata, const char * const text)
{
    (void)userdata;
    SetClipboardText(text);
}

KUI_RAYLIB_EXPORT void kuiray_clipboard(kuiray * const kr, kui_options * const options)
{
    options->get_clipboard = kuiray__get_clipboard;
    options->set_clipboard = kuiray__set_clipboard;
    options->clipboard_userdata = kr;
}

// the keys kui knows: raylib's are GLFW's (as kui's KUI_KEY_*)
static const int kuiray__keys[] = {
    KEY_SPACE, KEY_ESCAPE, KEY_ENTER, KEY_KP_ENTER, KEY_TAB, KEY_BACKSPACE, KEY_DELETE, KEY_RIGHT, KEY_LEFT, KEY_DOWN, KEY_UP,
    KEY_HOME, KEY_END, KEY_PAGE_UP, KEY_PAGE_DOWN, KEY_A, KEY_C, KEY_V, KEY_X, KEY_Z, KEY_Y,
};

KUI_RAYLIB_EXPORT layz_input kuiray_input(kuiray * const kr)
{
    kvg_u32 mods = 0;
    if (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) mods |= KUI_MOD_SHIFT;
    if (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)) mods |= KUI_MOD_CONTROL;
    if (IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT)) mods |= KUI_MOD_ALT;
    if (IsKeyDown(KEY_LEFT_SUPER) || IsKeyDown(KEY_RIGHT_SUPER)) mods |= KUI_MOD_SUPER;
    kvg_u32 n = 0;
    // keys pressed, and held (the system's repeat); then text typed
    for (size_t i = 0; i < sizeof(kuiray__keys) / sizeof(kuiray__keys[0]) && n < KUIRAY__KEYS; i++)
    {
        const int key = kuiray__keys[i];
        if (!IsKeyPressed(key) && !IsKeyPressedRepeat(key)) continue;
        kr->keys[n++] = (layz_key){ .key = (kvg_u32)(key == KEY_KP_ENTER ? KEY_ENTER : key), .mods = mods, .action = layz_key_press };
    }
    for (int c = GetCharPressed(); c != 0 && n < KUIRAY__KEYS; c = GetCharPressed())
    {
        kr->keys[n++] = (layz_key){ .mods = mods, .action = layz_key_press, .codepoint = (kvg_u32)c };
    }
    layz_button buttons = 0;
    if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) buttons |= layz_button_left;
    if (IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) buttons |= layz_button_right;
    if (IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)) buttons |= layz_button_middle;
    const Vector2 mouse = GetMousePosition();
    if (kr->buttons == 0u && buttons != 0u) kr->captured = kr->over;
    if (buttons == 0u) kr->captured = kvg_false;
    kr->buttons = buttons;
    // (the wheel's steps as pixels; up positive, as GLFW's)
    const Vector2 wheel = GetMouseWheelMoveV();
    return (layz_input){
        .mouse = { mouse.x, mouse.y },
        .buttons = buttons,
        .wheel = { wheel.x * 40.0f, wheel.y * 40.0f },
        .keys = kr->keys,
        .keys_n = n,
    };
}

KUI_RAYLIB_EXPORT kvg_bool kuiray_wants_mouse(kuiray * const kr, const kui * const ui)
{
    const Vector2 mouse = GetMousePosition();
    const kui_el el = kui_hit(ui, mouse.x, mouse.y);
    kr->over = el != 0u && el != kui_root(ui);
    return kr->over || kr->captured;
}

// raylib's GL state (rlgl's, cached) as it keeps it, after koi's draws
static void kuiray__gl_restore(void)
{
#if defined(KOI_GLES30) && !defined(__EMSCRIPTEN__)
    // (what koi's draws set that rlgl doesn't set again: depth writes, the
    // active unit, samplers bound to units, the stencil test, the winding
    // that faces front, the faces culled)
    static void (*depth_mask)(unsigned char), (*active_texture)(unsigned), (*bind_sampler)(unsigned, unsigned), (*disable)(unsigned);
    static void (*front_face)(unsigned), (*cull_face)(unsigned);
    if (depth_mask == NULL)
    {
        front_face = (void (*)(unsigned))kuiray__gl_proc("glFrontFace");
        cull_face = (void (*)(unsigned))kuiray__gl_proc("glCullFace");
        depth_mask = (void (*)(unsigned char))kuiray__gl_proc("glDepthMask");
        active_texture = (void (*)(unsigned))kuiray__gl_proc("glActiveTexture");
        bind_sampler = (void (*)(unsigned, unsigned))kuiray__gl_proc("glBindSampler");
        disable = (void (*)(unsigned))kuiray__gl_proc("glDisable");
    }
    if (depth_mask != NULL) depth_mask(1);
    if (bind_sampler != NULL) for (unsigned u = 0; u < 16u; u++) bind_sampler(u, 0u);
    if (active_texture != NULL) active_texture(0x84C0u);
    if (disable != NULL) disable(0x0B90u);
    if (front_face != NULL) front_face(0x0901u);
    if (cull_face != NULL) cull_face(0x0405u);
#endif
    rlViewport(0, 0, GetRenderWidth(), GetRenderHeight());
    rlEnableColorBlend();
    rlColorMask(true, true, true, true);
    rlDisableScissorTest();
    rlEnableBackfaceCulling();
    // (its blend mode cached: set another, then its own)
    rlSetBlendMode(BLEND_ADDITIVE);
    rlSetBlendMode(BLEND_ALPHA);
}

// on the GPU: the whole window, into the texture (as koi's)
static kvg_result kuiray__render_gpu(
    kuiray * const kr, const kui * const ui, const int w, const int h, const int sw, const int sh, const float sx, const float sy,
    const Texture2D * const scene
)
{
    kvg_bool fresh = kvg_false;
    if (w != kr->width || h != kr->height)
    {
        if (kr->target != NULL) koi_texture_destroy(kr->target);
        kr->target = NULL;
        if (kr->texture.id != 0) UnloadTexture(kr->texture);
        kr->texture = (Texture2D){
            .id = rlLoadTexture(NULL, w, h, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8, 1),
            .width = w, .height = h, .mipmaps = 1, .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8,
        };
        if (kr->texture.id == 0) return kvg_error;
        SetTextureFilter(kr->texture, TEXTURE_FILTER_BILINEAR);
        // (GL_RGBA8, GL_UNSIGNED_BYTE)
        const koigles20_texture t = { .texture = kr->texture.id, .format = 0x8058u, .type = 0x1401u, .width = (uint32_t)w, .height = (uint32_t)h, .mip_levels = 1 };
        if (koi_texture_from_koigles20(&t, &kr->target) != KOI_SUCCESS) return kvg_error;
        kr->width = w;
        kr->height = h;
        fresh = kvg_true;
    }
    kr->screen_width = (float)sw;
    kr->screen_height = (float)sh;
    const kvg_u64 hash = kui_draw_hash(ui) ^ (kvg_u64)w * 0x9e3779b97f4a7c15ull ^ (kvg_u64)h;
    if (scene == NULL && !fresh && hash == kr->hash) return kvg_ok;
    kr->hash = scene == NULL ? hash : 0u;
    if (scene != NULL && (kr->scene == NULL || kr->scene_id != scene->id))
    {
        if (kr->scene != NULL) koi_texture_destroy(kr->scene);
        kr->scene = NULL;
        const koigles20_texture t = {
            .texture = scene->id, .format = 0x8058u, .type = 0x1401u, .width = (uint32_t)scene->width, .height = (uint32_t)scene->height, .mip_levels = 1,
        };
        if (koi_texture_from_koigles20(&t, &kr->scene) != KOI_SUCCESS) return kvg_error;
        kr->scene_id = scene->id;
    }
    rlDrawRenderBatchActive();
    kvg_set_api(kr->api);
    kvg_result r = kvg_set_viewport(0u, 0u, (kvg_u32)w, (kvg_u32)h);
    // (the scene under kui: its rows bottom up, sRGB)
    if (r == kvg_ok && scene != NULL) r = kvg_load(&(kvg_texture){ .texture = kr->scene }, kvg_encoding_srgb, kvg_true);
    else if (r == kvg_ok) r = kvg_clear((kvg_color){ .c = { 0.0f, 0.0f, 0.0f, 0.0f } });
    if (r == kvg_ok) r = kvg_begin_frame();
    if (r == kvg_ok)
    {
        kvg_push_scope();
        kvg_scale(sx, sy);
        kui_draw((kui *)ui);
        kvg_pop_scope();
        r = kvg_end_frame();
    }
    if (r == kvg_ok) r = kvg_encode(&(kvg_texture){ .texture = kr->target }, kvg_encoding_srgb);
    kuiray__gl_restore();
    if (r == kvg_ok) kr->renders++;
    return r;
}

KUI_RAYLIB_EXPORT kvg_result kuiray_render(kuiray * const kr, const kui * const ui)
{
    // (at the window's pixel scale: its render size over its size in points)
    const int sw = GetScreenWidth(), sh = GetScreenHeight();
    int w = GetRenderWidth(), h = GetRenderHeight();
    if (w > kr->max_width) w = kr->max_width;
    if (h > kr->max_height) h = kr->max_height;
    if (w <= 0 || h <= 0 || sw <= 0 || sh <= 0) return kvg_ok;
    const float sx = (float)w / (float)sw, sy = (float)h / (float)sh;
    if (kr->gpu) return kuiray__render_gpu(kr, ui, w, h, sw, sh, sx, sy, NULL);
    kvg_bool fresh = kvg_false;
    if (w != kr->width || h != kr->height)
    {
        if (kr->texture.id != 0) UnloadTexture(kr->texture);
        free(kr->pixels);
        kr->pixels = (unsigned char *)calloc((size_t)w * (size_t)h, 4u);
        if (kr->pixels == NULL) return kvg_alloc;
        const Image image = { .data = kr->pixels, .width = w, .height = h, .mipmaps = 1, .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
        kr->texture = LoadTextureFromImage(image);
        SetTextureFilter(kr->texture, TEXTURE_FILTER_BILINEAR);
        kr->width = w;
        kr->height = h;
        fresh = kvg_true;
    }
    kr->screen_width = (float)sw;
    kr->screen_height = (float)sh;
    // (nothing changed: what's drawn kept)
    const kvg_u64 hash = kui_draw_hash(ui) ^ (kvg_u64)w * 0x9e3779b97f4a7c15ull ^ (kvg_u64)h;
    if (!fresh && hash == kr->hash) return kvg_ok;
    kr->hash = hash;
    // what's drawn now, and was (cleared): in pixels, a little out for
    // antialiasing
    const layz_bounds b = kui_draw_bounds(ui);
    int x0 = (int)(b.min.x * sx) - 2, y0 = (int)(b.min.y * sy) - 2;
    int x1 = (int)(b.max.x * sx + 0.999f) + 2, y1 = (int)(b.max.y * sy + 0.999f) + 2;
    if (!(b.max.x > b.min.x)) x0 = y0 = x1 = y1 = 0;
    const int nx0 = x0, ny0 = y0, nx1 = x1, ny1 = y1;
    if (!fresh && kr->x1 > kr->x0)
    {
        if (x1 <= x0) x0 = kr->x0, y0 = kr->y0, x1 = kr->x1, y1 = kr->y1;
        else
        {
            x0 = x0 < kr->x0 ? x0 : kr->x0;
            y0 = y0 < kr->y0 ? y0 : kr->y0;
            x1 = x1 > kr->x1 ? x1 : kr->x1;
            y1 = y1 > kr->y1 ? y1 : kr->y1;
        }
    }
    kr->x0 = nx0, kr->y0 = ny0, kr->x1 = nx1, kr->y1 = ny1;
    x0 = x0 < 0 ? 0 : x0;
    y0 = y0 < 0 ? 0 : y0;
    x1 = x1 > w ? w : x1;
    y1 = y1 > h ? h : y1;
    if (x1 <= x0 || y1 <= y0) return kvg_ok;
    const int rw = x1 - x0, rh = y1 - y0;
    // (the region drawn from koivg's origin, into its own rows)
    kvg_set_api(kr->api);
    kvg_result r = kvg_set_viewport(0u, 0u, (kvg_u32)rw, (kvg_u32)rh);
    if (r == kvg_ok) r = kvg_clear((kvg_color){ .c = { 0.0f, 0.0f, 0.0f, 0.0f } });
    if (r == kvg_ok) r = kvg_begin_frame();
    if (r != kvg_ok) return r;
    kvg_push_scope();
    kvg_translate(-(float)x0, -(float)y0);
    kvg_scale(sx, sy);
    kui_draw((kui *)ui);
    kvg_pop_scope();
    r = kvg_end_frame();
    if (r != kvg_ok) return r;
    const kvg_cpu_texture cpu = {
        .pixels = kr->pixels, .format = kvg_pixel_format_rgba8, .width = (kvg_u32)rw, .height = (kvg_u32)rh,
        .layers = 1u, .stride = (kvg_size)rw * 4u,
    };
    r = kvg_encode(&(kvg_texture){ .cpu = &cpu }, kvg_encoding_srgb);
    if (r != kvg_ok) return r;
    UpdateTextureRec(kr->texture, (Rectangle){ (float)x0, (float)y0, (float)rw, (float)rh }, kr->pixels);
    kr->renders++;
    return kvg_ok;
}

KUI_RAYLIB_EXPORT kvg_result kuiray_render_over(kuiray * const kr, const kui * const ui, const Texture2D scene)
{
    const int sw = GetScreenWidth(), sh = GetScreenHeight();
    int w = GetRenderWidth(), h = GetRenderHeight();
    if (w > kr->max_width) w = kr->max_width;
    if (h > kr->max_height) h = kr->max_height;
    if (w <= 0 || h <= 0 || sw <= 0 || sh <= 0) return kvg_ok;
    const float sx = (float)w / (float)sw, sy = (float)h / (float)sh;
    if (kr->gpu) return kuiray__render_gpu(kr, ui, w, h, sw, sh, sx, sy, &scene);

    // on the CPU: the scene's pixels read back, kui over them, the whole
    // window uploaded
    if (w != kr->width || h != kr->height)
    {
        if (kr->texture.id != 0) UnloadTexture(kr->texture);
        free(kr->pixels);
        kr->pixels = (unsigned char *)calloc((size_t)w * (size_t)h, 4u);
        if (kr->pixels == NULL) return kvg_alloc;
        const Image image = { .data = kr->pixels, .width = w, .height = h, .mipmaps = 1, .format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8 };
        kr->texture = LoadTextureFromImage(image);
        SetTextureFilter(kr->texture, TEXTURE_FILTER_BILINEAR);
        kr->width = w;
        kr->height = h;
    }
    kr->screen_width = (float)sw;
    kr->screen_height = (float)sh;
    kr->hash = 0u;
    kr->x0 = kr->y0 = kr->x1 = kr->y1 = 0;
    Image pixels = LoadImageFromTexture(scene);
    if (pixels.data == NULL) return kvg_error;
    ImageFormat(&pixels, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
    const kvg_cpu_texture in = {
        .pixels = pixels.data, .format = kvg_pixel_format_rgba8, .width = (kvg_u32)pixels.width, .height = (kvg_u32)pixels.height, .layers = 1u,
    };
    kvg_set_api(kr->api);
    // (its rows as GL keeps them: bottom up)
    kvg_result r = kvg_set_viewport(0u, 0u, (kvg_u32)w, (kvg_u32)h);
    if (r == kvg_ok) r = kvg_load(&(kvg_texture){ .cpu = &in }, kvg_encoding_srgb, kvg_true);
    if (r == kvg_ok) r = kvg_begin_frame();
    if (r == kvg_ok)
    {
        kvg_push_scope();
        kvg_scale(sx, sy);
        kui_draw((kui *)ui);
        kvg_pop_scope();
        r = kvg_end_frame();
    }
    UnloadImage(pixels);
    if (r != kvg_ok) return r;
    const kvg_cpu_texture out = { .pixels = kr->pixels, .format = kvg_pixel_format_rgba8, .width = (kvg_u32)w, .height = (kvg_u32)h, .layers = 1u };
    r = kvg_encode(&(kvg_texture){ .cpu = &out }, kvg_encoding_srgb);
    if (r != kvg_ok) return r;
    UpdateTexture(kr->texture, kr->pixels);
    kr->renders++;
    return kvg_ok;
}

KUI_RAYLIB_EXPORT void kuiray_draw(const kuiray * const kr)
{
    if (kr->texture.id == 0) return;
    BeginBlendMode(BLEND_ALPHA_PREMULTIPLY);
    const Rectangle from = { 0.0f, 0.0f, (float)kr->width, (float)kr->height };
    const Rectangle to = { 0.0f, 0.0f, kr->screen_width, kr->screen_height };
    DrawTexturePro(kr->texture, from, to, (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    EndBlendMode();
}

KUI_RAYLIB_EXPORT unsigned long kuiray_renders(const kuiray * const kr)
{
    return kr->renders;
}

KUI_RAYLIB_EXPORT Texture2D kuiray_texture(const kuiray * const kr)
{
    return kr->texture;
}

KUI_RAYLIB_EXPORT kvg_api * kuiray_api(const kuiray * const kr)
{
    return kr->api;
}

KUI_RAYLIB_EXPORT kvg_bool kuiray_gpu(const kuiray * const kr)
{
    return kr->gpu;
}

#endif // KUI_RAYLIB_IMPLEMENTED
#endif // KUI_RAYLIB_IMPLEMENTATION
