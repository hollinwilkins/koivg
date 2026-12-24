// neon: Lumen Swarm, a twin-stick shooter drawn by koivg, in a native window
// on any of koivg's backends (examples/present), or in a page (the wasm
// presets). Its rules and frames are game.c's; its sounds synth.c's.
//
//     neon [--backend metal|webgpu|vulkan|gl|cpu] [--size WxH] [--demo]
//          [--seed N] [--mute] [--shot file.png [--frames N]] [--autostart]
//
// Keyboard and mouse: WASD (or the arrows) move, the mouse aims, a click
// (held) fires, space (or the right button) bombs, escape or P pauses, R
// starts again. A gamepad: the left stick moves, the right aims and fires,
// a bumper bombs, Start pauses. --demo: it plays itself (--autostart: a
// game started, nothing else; tests). --shot: N frames (300), then the
// window's frame written as a PNG and the frames' mean time, and out.
//
// On the desktop the main thread waits for the window's events (and reads
// the gamepad); a render thread runs the game and draws, so the window keeps
// drawing while it's live resized. On the web there's one thread.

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

#include "koivg.h"
#include "kvg_present.h"
#include "game.h"
#include "synth.h"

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

#ifndef NEON_FONT
#   define NEON_FONT "tests/assets/fonts/IBM_Plex_Mono/IBMPlexMono-Regular.ttf"
#endif

// the fixed step the game's run at (frames take as many as their time does)
#define STEP (1.0f / 120.0f)

// what the main thread's callbacks (and the gamepad) gathered, for the
// render thread
typedef struct input
{
    pthread_mutex_t lock;
    // keys held: W A S D, the arrows
    int up, down, left, right;
    float mouse_x, mouse_y;     // the window's points
    int mouse_moved;
    int firing;                 // the left button held
    // presses since the last frame
    int bombs, pauses, starts;
    // the gamepad, read last
    int pad;
    float pad_move_x, pad_move_y, pad_aim_x, pad_aim_y, pad_trigger;
    int pad_bumpers, pad_start, pad_a;
    // the window's pixels a point
    float scale_x, scale_y;
} input;

typedef struct app
{
    GLFWwindow * window;
    kvg_present * present;
    input in;
    const char * shot;
    int frames, demo, autostart;
    unsigned seed;
    int max_w, max_h;
    int status;
} app;

/* ---- the main thread: the window's events, and the gamepad ---- */

static app * app_of(GLFWwindow * const window) { return (app *)glfwGetWindowUserPointer(window); }

static void on_framebuffer(GLFWwindow * const window, const int width, const int height)
{
    kvg_present_resize(app_of(window)->present, width, height);
}

static void on_scale(GLFWwindow * const window, const float x, const float y)
{
    input * const in = &app_of(window)->in;
    pthread_mutex_lock(&in->lock);
    in->scale_x = x, in->scale_y = y;
    pthread_mutex_unlock(&in->lock);
}

static void on_cursor(GLFWwindow * const window, const double x, const double y)
{
    input * const in = &app_of(window)->in;
    pthread_mutex_lock(&in->lock);
    in->mouse_x = (float)x, in->mouse_y = (float)y;
    in->mouse_moved = 1;
    pthread_mutex_unlock(&in->lock);
}

static void on_button(GLFWwindow * const window, const int button, const int action, const int mods)
{
    (void)mods;
    input * const in = &app_of(window)->in;
    pthread_mutex_lock(&in->lock);
    if (button == GLFW_MOUSE_BUTTON_LEFT)
    {
        in->firing = action == GLFW_PRESS;
        if (action == GLFW_PRESS) in->starts++;
    }
    if (button == GLFW_MOUSE_BUTTON_RIGHT && action == GLFW_PRESS) in->bombs++;
    pthread_mutex_unlock(&in->lock);
}

static void on_key(GLFWwindow * const window, const int key, const int scancode, const int action, const int mods)
{
    (void)scancode, (void)mods;
    if (action == GLFW_REPEAT) return;
    input * const in = &app_of(window)->in;
    const int down = action == GLFW_PRESS;
    pthread_mutex_lock(&in->lock);
    switch (key)
    {
    case GLFW_KEY_W: case GLFW_KEY_UP: in->up = down; break;
    case GLFW_KEY_S: case GLFW_KEY_DOWN: in->down = down; break;
    case GLFW_KEY_A: case GLFW_KEY_LEFT: in->left = down; break;
    case GLFW_KEY_D: case GLFW_KEY_RIGHT: in->right = down; break;
    case GLFW_KEY_SPACE: if (down) in->bombs++; break;
    case GLFW_KEY_ESCAPE: case GLFW_KEY_P: if (down) in->pauses++; break;
    default: break;
    }
    // (any key starts a game; R, too, when one's over)
    if (down && key != GLFW_KEY_ESCAPE && key != GLFW_KEY_P) in->starts++;
    pthread_mutex_unlock(&in->lock);
}

static float dead_zone(const float v)
{
    return fabsf(v) < 0.18f ? 0.0f : v;
}

// the first gamepad's sticks, triggers and buttons (GLFW's: the main thread)
static void read_gamepad(input * const in)
{
    GLFWgamepadstate state;
    int found = 0;
    for (int j = GLFW_JOYSTICK_1; j <= GLFW_JOYSTICK_LAST && !found; j++)
    {
        if (glfwJoystickIsGamepad(j) && glfwGetGamepadState(j, &state)) found = 1;
    }
    pthread_mutex_lock(&in->lock);
    if (!found) in->pad = 0;
    else
    {
        in->pad = 1;
        in->pad_move_x = dead_zone(state.axes[GLFW_GAMEPAD_AXIS_LEFT_X]);
        in->pad_move_y = dead_zone(state.axes[GLFW_GAMEPAD_AXIS_LEFT_Y]);
        in->pad_aim_x = dead_zone(state.axes[GLFW_GAMEPAD_AXIS_RIGHT_X]);
        in->pad_aim_y = dead_zone(state.axes[GLFW_GAMEPAD_AXIS_RIGHT_Y]);
        in->pad_trigger = state.axes[GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER];
        const int bumpers = state.buttons[GLFW_GAMEPAD_BUTTON_LEFT_BUMPER] || state.buttons[GLFW_GAMEPAD_BUTTON_RIGHT_BUMPER] ||
            state.axes[GLFW_GAMEPAD_AXIS_LEFT_TRIGGER] > 0.5f;
        const int start = state.buttons[GLFW_GAMEPAD_BUTTON_START];
        const int a = state.buttons[GLFW_GAMEPAD_BUTTON_A];
        // (presses: held now, not before)
        if (bumpers && !in->pad_bumpers) in->bombs++;
        if (start && !in->pad_start) in->pauses++, in->starts++;
        if (a && !in->pad_a) in->starts++;
        in->pad_bumpers = bumpers, in->pad_start = start, in->pad_a = a;
    }
    pthread_mutex_unlock(&in->lock);
}

/* ---- the render thread ---- */

static int add_font(const char * const path)
{
    FILE * const f = fopen(path, "rb");
    if (f == NULL) return 0;
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    void * const bytes = n > 0 ? malloc((size_t)n) : NULL;
    const int read = bytes != NULL && fread(bytes, 1, (size_t)n, f) == (size_t)n;
    fclose(f);
    const int ok = read && kvg_add_font(bytes, (kvg_size)n) == kvg_ok;
    free(bytes);
    return ok;
}

#ifdef __EMSCRIPTEN__
static void write_png(const char * const path, unsigned char * const pixels, const int width, const int height)
{
    (void)pixels, (void)width, (void)height;
    printf("neon: no --shot on the web (%s)\n", path);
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
    printf(ok ? "neon: wrote %s\n" : "neon: writing %s failed\n", path);
}
#endif

// the frame's input for the game, from what's been gathered (and taken)
static void take_input(app * const a, game * const g, const int fw, const int fh, game_input * const out)
{
    memset(out, 0, sizeof(*out));
    input * const in = &a->in;
    pthread_mutex_lock(&in->lock);
    out->move_x = (float)(in->right - in->left);
    out->move_y = (float)(in->down - in->up);
    out->bomb = in->bombs > 0;
    out->pause = in->pauses > 0;
    out->start = in->starts > 0;
    in->bombs = in->pauses = in->starts = 0;
    const int pad = in->pad;
    if (pad && (in->pad_move_x != 0.0f || in->pad_move_y != 0.0f))
    {
        out->move_x = in->pad_move_x;
        out->move_y = in->pad_move_y;
    }
    if (pad && (in->pad_aim_x != 0.0f || in->pad_aim_y != 0.0f))
    {
        // the right stick aims, and fires
        out->aim = game_aim_direction;
        out->aim_x = in->pad_aim_x, out->aim_y = in->pad_aim_y;
        out->fire = 1;
        in->mouse_moved = 0;
    }
    else if (in->mouse_moved || in->firing)
    {
        out->aim = game_aim_point;
        game_screen_to_world(g, (float)fw, (float)fh, in->mouse_x * in->scale_x, in->mouse_y * in->scale_y, &out->aim_x, &out->aim_y);
        out->fire = in->firing;
    }
    if (pad && in->pad_trigger > 0.3f) out->fire = 1;
    pthread_mutex_unlock(&in->lock);
}

static void * render(void * const arg)
{
    app * const a = (app *)arg;
    a->status = 1;
    if (kvg_present_attach(a->present) != kvg_ok)
    {
        fprintf(stderr, "neon: starting %s failed (%s)\n", kvg_present_name(kvg_present_kind_of(a->present)), koi_get_error_string());
        glfwSetWindowShouldClose(a->window, GLFW_TRUE);
        glfwPostEmptyEvent();
        return NULL;
    }
    const kvg_backend backend = kvg_present_kvg_backend(a->present);
#ifdef KVG_CPU_POOL
    kvg_cpu_pool * pool = NULL;
    if (backend != kvg_backend_koi) kvg_cpu_pool_create(8u, &pool);
#endif
    const kvg_options options = {
        .max_dimensions = { .x = (kvg_u32)a->max_w, .y = (kvg_u32)a->max_h },
        .backend = backend,
#ifdef KVG_CPU_POOL
        .start_jobs = pool != NULL ? kvg_cpu_pool_start : NULL,
        .finish_jobs = pool != NULL ? kvg_cpu_pool_finish : NULL,
        .jobs_user = pool,
#endif
        .cpu_frame_capacity = backend == kvg_backend_cpu ? (kvg_size)512 << 20 : 0,
        .max_filter_layers = 4,
        .fonts_options = { .capacity = (scripz_size)8 << 20 },
    };
    kvg_api * api = NULL;
    if (kvg_api_init_alloc(&api, &options, &mems_system_allocator) != kvg_ok)
    {
        fprintf(stderr, "neon: koivg's start failed (%s)\n", koi_get_error_string());
        glfwSetWindowShouldClose(a->window, GLFW_TRUE);
        glfwPostEmptyEvent();
        return NULL;
    }
    kvg_set_api(api);
    if (!add_font(NEON_FONT)) fprintf(stderr, "neon: can't add the font %s\n", NEON_FONT);
    kvg_set_default_font_family(game_font_family());

    game * const g = game_create(a->seed);
    double last = glfwGetTime();
    float behind = 0.0f;
    unsigned char * shot = NULL;
    int shot_done = 0;
    const double started = glfwGetTime();
    for (int frame = 0; g != NULL && !glfwWindowShouldClose(a->window); frame++)
    {
#ifdef __EMSCRIPTEN__
        // (one thread: the page's events, then a frame, then the browser's)
        if (frame > 0) koi_wait_frame();
        glfwPollEvents();
        read_gamepad(&a->in);
#endif
        int fw, fh;
        kvg_present_size(a->present, &fw, &fh);
        if (fw <= 0 || fh <= 0) continue;
        if (fw > a->max_w) fw = a->max_w;
        if (fh > a->max_h) fh = a->max_h;

        game_input in;
        take_input(a, g, fw, fh, &in);
        if (a->demo) game_demo_input(g, &in);
        if (a->autostart && frame < 60) in.start = 1;
        // the time since the last frame, in fixed steps (--shot: one frame
        // a 60th, whatever it took)
        const double now = glfwGetTime();
        behind += a->shot != NULL ? 1.0f / 60.0f : (float)(now - last);
        last = now;
        if (behind > 0.25f) behind = 0.25f;
        int first = 1;
        while (behind >= STEP)
        {
            game_update(g, &in, STEP);
            // (presses count once)
            if (first) in.bomb = in.pause = in.start = 0, first = 0;
            behind -= STEP;
        }

        kvg_set_viewport(0u, 0u, (kvg_u32)fw, (kvg_u32)fh);
        kvg_clear((kvg_color){ .c = { 0.0f, 0.0f, 0.02f, 1.0f } });
        if (kvg_begin_frame() != kvg_ok) break;
        game_draw(g, (float)fw, (float)fh);
        const kvg_result ended = kvg_end_frame();
        if (ended != kvg_ok)
        {
            fprintf(stderr, "neon: frame %d failed (%d: %s)\n", frame, (int)ended, koi_get_error_string());
            break;
        }
        if (a->shot != NULL && frame + 1 >= a->frames && !shot_done)
        {
            unsigned char * const grown = (unsigned char *)realloc(shot, (size_t)fw * (size_t)fh * 4u);
            if (grown != NULL) shot = grown, kvg_present_capture(a->present, shot, fw, fh, &shot_done);
        }
        if (kvg_present_frame(a->present) != kvg_ok && frame < 3) fprintf(stderr, "neon: showing a frame failed (%s)\n", koi_get_error_string());
        if (shot_done)
        {
            write_png(a->shot, shot, fw, fh);
            printf("neon: score %d; %.2f ms a frame (%d frames, %dx%d)\n", game_score(g), (glfwGetTime() - started) * 1000.0 / (frame + 1), frame + 1, fw, fh);
            break;
        }
    }
    free(shot);
    if (backend != kvg_backend_cpu) koi_device_synchronize();
    game_destroy(g);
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
    fprintf(stderr, "usage: neon [--backend metal|webgpu|vulkan|gl|cpu] [--size WxH] [--demo] [--seed N] [--mute] [--shot file.png [--frames N]]\n");
    return 2;
}

int main(int argc, char ** argv)
{
    static app a;
    int width = 1600, height = 960, mute = 0;
    kvg_present_kind backend = kvg_present_auto;
    a.frames = 300;
    a.seed = 0x5eed1234u;
    for (int i = 1; i < argc; i++)
    {
        const int more = i + 1 < argc;
        if (strcmp(argv[i], "--size") == 0 && more)
        {
            if (sscanf(argv[++i], "%dx%d", &width, &height) != 2 || width < 64 || height < 64) return usage();
        }
        else if (strcmp(argv[i], "--shot") == 0 && more) a.shot = argv[++i];
        else if (strcmp(argv[i], "--frames") == 0 && more) a.frames = atoi(argv[++i]);
        else if (strcmp(argv[i], "--seed") == 0 && more) a.seed = (unsigned)strtoul(argv[++i], NULL, 10);
        else if (strcmp(argv[i], "--demo") == 0) a.demo = 1;
        else if (strcmp(argv[i], "--autostart") == 0) a.autostart = 1;
        else if (strcmp(argv[i], "--mute") == 0) mute = 1;
        else if (strcmp(argv[i], "--backend") == 0 && more)
        {
            backend = kvg_present_parse(argv[++i]);
            if (backend == ~0u) return usage();
        }
        else return usage();
    }

    if (!glfwInit())
    {
        fprintf(stderr, "neon: no window system\n");
        return 1;
    }
    kvg_present_hints(backend);
    a.window = glfwCreateWindow(width, height, "Lumen Swarm", NULL, NULL);
    if (a.window == NULL)
    {
        glfwTerminate();
        return 1;
    }
#ifdef __EMSCRIPTEN__
    emscripten_glfw_make_canvas_resizable(a.window, "#canvas-container", NULL);
#endif
    if (kvg_present_create(&a.present, a.window, backend) != kvg_ok)
    {
        fprintf(stderr, "neon: showing koivg in the window failed (%s)\n", koi_get_error_string());
        glfwTerminate();
        return 1;
    }
    printf("neon: %s\n", kvg_present_name(kvg_present_kind_of(a.present)));
    if (!mute && !synth_start()) fprintf(stderr, "neon: no sound (the audio device didn't start)\n");
    pthread_mutex_init(&a.in.lock, NULL);
    glfwGetWindowContentScale(a.window, &a.in.scale_x, &a.in.scale_y);
    glfwSetWindowUserPointer(a.window, &a);
    glfwSetFramebufferSizeCallback(a.window, on_framebuffer);
    glfwSetWindowContentScaleCallback(a.window, on_scale);
    glfwSetCursorPosCallback(a.window, on_cursor);
    glfwSetMouseButtonCallback(a.window, on_button);
    glfwSetKeyCallback(a.window, on_key);
    kvg_present_cursor(a.present, "crosshair");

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
    // (the main thread waits for events, and reads the gamepad; the render
    // thread runs the game and draws)
    pthread_t thread;
    if (pthread_create(&thread, NULL, render, &a) != 0) return 1;
    while (!glfwWindowShouldClose(a.window))
    {
        glfwWaitEventsTimeout(0.004);
        read_gamepad(&a.in);
        kvg_present_update_cursor(a.present);
    }
    pthread_join(thread, NULL);
#endif
    synth_stop();
    kvg_present_destroy(a.present);
    glfwDestroyWindow(a.window);
    glfwTerminate();
    return a.status;
}
