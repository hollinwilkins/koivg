// kui-raylib: a raylib scene (a spinning cube) with a kui panel over it,
// written in JSX (app.jsx, loaded again when it's saved), or with
// --immediate in C (kui's immediate API: build_panel, below), the same
// panel either way (style.css's styles). The scene is drawn into a render
// texture and kui over it (kuiray_render_over), so the glass's
// backdrop-filter filters it. The JSX shares C's state: the scene's and the
// stats' structs, bound (kuijs_bind) for its useHost; C's panel uses them
// as they are.
//     kui-raylib [--immediate] [app.jsx] [--shot file.png]   (--shot: 90
//     frames, then a screenshot into the working directory, and out)

#define KOIVG_IMPLEMENTATION
#define KVG_CPU_POOL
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
#define KUI_RAYLIB_IMPLEMENTATION

#include "koivg.h"
#include "layz.h"
#include "kui.h"
#include "kuijs.h"
#include "kui_raylib.h"
#include "rlgl.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifndef KUI_RAYLIB_APP
#   define KUI_RAYLIB_APP "integrations/raylib/example/app.jsx"
#endif
#ifndef KUI_RAYLIB_STYLE
#   define KUI_RAYLIB_STYLE "integrations/raylib/example/style.css"
#endif
#ifndef KUI_RAYLIB_FONT
#   define KUI_RAYLIB_FONT "tests/assets/fonts/open-sans/OpenSans[wdth,wght].ttf"
#endif

/* ---- the scene's state, the JSX's too ---- */

// the panel's: the cube's color (0xrrggbb), its spin (degrees a second), the
// label over it, and the window's title (applied as the JSX changes it)
typedef struct scene_state
{
    unsigned color;
    float spin;
    char label[128];
    char title[128];
} scene_state;

static scene_state scene = { 0xe6783cu, 45.0f, "Kui w/ Raylib", "kui-raylib" };

static const kuijs_field scene_fields[] = {
    KUIJS_FIELD(scene_state, color, KUIJS_UINT),
    KUIJS_FIELD(scene_state, spin, KUIJS_FLOAT),
    KUIJS_FIELD(scene_state, label, KUIJS_STRING),
    KUIJS_FIELD(scene_state, title, KUIJS_STRING),
};

// C's, for the panel to show (once a second): frames a second, kui's draws,
// and the last one's time
typedef struct stats_state
{
    int fps;
    unsigned renders;
    float render_ms;
} stats_state;

static stats_state stats;

static const kuijs_field stats_fields[] = {
    KUIJS_FIELD(stats_state, fps, KUIJS_INT),
    KUIJS_FIELD(stats_state, renders, KUIJS_UINT),
    KUIJS_FIELD(stats_state, render_ms, KUIJS_FLOAT),
};

/* ---- a canvas: kui's element drawn by C's koivg ---- */

// the spin as a dial (-180 to 180 degrees a second, over its top half), in
// the cube's color: C's panel's (kui_canvas; app.jsx's dial tag is its JS
// twin). It reads the scene: its data is set to the spin and color, so kui
// knows to draw it again when they change.
static void paint_dial(kui * ui, kui_el el, float w, float h, void * userdata)
{
    (void)ui, (void)el, (void)userdata;
    const float stroke_w = 8.0f;
    const float r = fminf(0.5f * w, h) - stroke_w;
    if (!(r > 0.0f)) return;
    const float cx = 0.5f * w, cy = h - 0.5f * stroke_w;
    float t = (scene.spin + 180.0f) / 360.0f;
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    const float a = 3.14159265f * (1.0f - t);
    kvg_set_fill(kvg_fill_none);
    kvg_set_stroke(&(kvg_stroke){ .width = stroke_w, .start_cap = kvg_cap_round, .end_cap = kvg_cap_round });
    // (its track: left, top, right)
    kvg_set_stroke_color(kvg_color_srgba8(58, 66, 86, 255));
    kvg_begin_path();
    kvg_move_to(cx - r, cy);
    kvg_arc_to(cx, cy - r, r, r, 0.0f, kvg_false, kvg_true);
    kvg_arc_to(cx + r, cy, r, r, 0.0f, kvg_false, kvg_true);
    kvg_end_path();
    // (the spin: from the left, clockwise)
    kvg_set_stroke_color(kvg_color_srgba8((kvg_u8)(scene.color >> 16), (kvg_u8)(scene.color >> 8), (kvg_u8)scene.color, 255));
    kvg_begin_path();
    kvg_move_to(cx - r, cy);
    kvg_arc_to(cx + r * cosf(a), cy - r * sinf(a), r, r, 0.0f, kvg_false, kvg_true);
    kvg_end_path();
    // (a needle's hub, and the needle)
    kvg_set_stroke(&(kvg_stroke){ .width = 3.0f, .start_cap = kvg_cap_round, .end_cap = kvg_cap_round });
    kvg_set_stroke_color(kvg_color_srgba8(232, 235, 242, 255));
    kvg_begin_path();
    kvg_move_to(cx, cy);
    kvg_line_to(cx + 0.7f * r * cosf(a), cy - 0.7f * r * sinf(a));
    kvg_end_path();
}

/* ---- the panel in C: kui's immediate API (--immediate) ---- */

// (as app.jsx's)
static const struct { const char * name; unsigned rgb; } colors[] = {
    { "orange", 0xe6783cu }, { "teal", 0x28b4aau }, { "violet", 0x9664e6u }, { "gold", 0xebbe3cu },
};

static const char * const filter_names[] = {
    "None", "Frosted", "Heavy blur", "Dimmed", "Grayscale", "Sepia", "Inverted", "Hue shift", "High contrast",
    "Dilate", "Erode", "Sharpen", "Emboss", "Edges", "Channels rotated", "Luminance to alpha", "Spotlight", "Sheen",
};
static const char * const filter_css[] = {
    "none",
    "blur(14px) saturate(1.5)",
    "blur(32px)",
    "blur(10px) brightness(0.55)",
    "blur(6px) grayscale(1)",
    "blur(4px) sepia(0.9)",
    "invert(1)",
    "blur(8px) hue-rotate(150deg) saturate(1.6)",
    "contrast(1.8) saturate(1.8)",
    "dilate(4px)",
    "erode(3px)",
    "blur(1px) convolve(0 -1 0 -1 5 -1 0 -1 0)",
    "grayscale(1) convolve(-2 -1 0 -1 0 1 0 1 2 bias 0.5 preserve-alpha)",
    "convolve(-1 -1 -1 -1 8 -1 -1 -1 -1 preserve-alpha)",
    "blur(6px) color-matrix(0 0 1 0 0  1 0 0 0 0  0 1 0 0 0  0 0 0 1 0)",
    "luminance-to-alpha()",
    "blur(4px) diffuse-lighting(spot 50% -60px 220 50% 100% 0 focus 4 cone 30deg constant 1.4)",
    "blur(8px) specular-lighting(point 75% 25% 90 shininess 20 constant 1.2)",
};
#define FILTERS (sizeof(filter_names) / sizeof(filter_names[0]))

// the glass's filter (Frosted)
static kvg_u32 filter = 1u;

// the panel and the glass, built again each frame (before kui_update): what
// the last update had (clicks, edits) read as they're made, and acted on
static void build_panel(kui * const ui)
{
    kui_begin(ui, 0);
    kui_open(ui, "box", "app", NULL);
    kui_open(ui, "box", "panel", "panel");
    kui_text(ui, NULL, "title", "Cube");
    kui_open(ui, "text", NULL, "muted");
    kui_span(ui, NULL, NULL, NULL, "Drawn by ");
    kui_span(ui, "b", NULL, NULL, "raylib");
    kui_span(ui, NULL, NULL, NULL, ". C IMGUI by ");
    kui_span(ui, NULL, NULL, "key", "kui");
    kui_span(ui, NULL, NULL, NULL, ".");
    kui_close(ui);

    kui_open(ui, "box", "swatches", "row");
    for (kvg_u32 i = 0; i < sizeof(colors) / sizeof(colors[0]); i++)
    {
        kui_index(ui, i);
        const kui_el swatch = kui_leaf(ui, "box", "swatch", scene.color == colors[i].rgb ? "swatch on" : "swatch");
        kui_style(ui, kui_fmt(ui, "background: #%06x", colors[i].rgb));
        if (kui_clicked(ui, swatch)) scene.color = colors[i].rgb;
    }
    kui_close(ui);

    kui_open(ui, "box", "speed", "row");
    if (kui_button(ui, "slower", NULL, "Slower")) scene.spin -= 15.0f;
    kui_text(ui, "spin", NULL, kui_fmt(ui, "%d°/s", (int)(scene.spin + (scene.spin < 0.0f ? -0.5f : 0.5f))));
    if (kui_button(ui, "faster", NULL, "Faster")) scene.spin += 15.0f;
    kui_close(ui);
    kui_set_data(ui, kui_canvas(ui, "dial", "dial", paint_dial, NULL), kui_fmt(ui, "%g %06x", scene.spin, scene.color));

    // (the label edited in place; Enter its text into the window's title)
    kui_text_input(ui, "label", NULL, scene.label, sizeof(scene.label));
    const kui_el label = kui_last(ui);
    kui_set_placeholder(ui, label, "A label over the cube");
    if (kui_submitted(ui, label))
    {
        snprintf(scene.title, sizeof(scene.title), "kui-raylib: %s", scene.label);
        SetWindowTitle(scene.title);
    }
    kui_text(ui, NULL, "muted", "Enter sets the window's title.");

    kui_text(ui, NULL, "muted", "The glass's backdrop filter");
    kui_choose(ui, "filter", NULL, filter_names, (kvg_u32)FILTERS, &filter);
    if (filter >= FILTERS) filter = 0u;
    kui_text(ui, "css", "code", kui_fmt(ui, "backdrop-filter: %s;", filter_css[filter]));
    kui_text(ui, "stats", "muted", kui_fmt(ui, "%d fps · %.1f ms/frame · frame count %u", stats.fps, stats.render_ms, stats.renders));
    kui_close(ui);

    kui_open(ui, "box", "glass", "glass");
    kui_style(ui, kui_fmt(ui, "backdrop-filter: %s", filter_css[filter]));
    kui_open(ui, "box", "name", NULL);
    kui_style(ui, "height: 80px; justify-content: center; align-items: center; width: grow");
    kui_text(ui, NULL, "title", filter_names[filter]);
    kui_style(ui, "text-align: center; width: grow");
    kui_close(ui);
    kui_close(ui);
    kui_close(ui);
    kui_end(ui);
}

static long long modified(const char * const path)
{
    struct stat st;
    return stat(path, &st) == 0 ? (long long)st.st_mtime : 0;
}

int main(int argc, char ** argv)
{
    const char * app = KUI_RAYLIB_APP;
    const char * shot = NULL;
    kvg_bool immediate = kvg_false;
    for (int i = 1; i < argc; i++)
    {
        if (strcmp(argv[i], "--shot") == 0 && i + 1 < argc) shot = argv[++i];
        else if (strcmp(argv[i], "--immediate") == 0) immediate = kvg_true;
        else app = argv[i];
    }
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_WINDOW_HIGHDPI | FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    InitWindow(1280, 760, "kui-raylib");
    SetTargetFPS(60);

    kuiray * kr = NULL;
    if (kuiray_init(&kr, NULL) != kvg_ok) kr = NULL;
    if (kr == NULL || kuiray_add_font_file(kr, KUI_RAYLIB_FONT) != kvg_ok)
    {
        fprintf(stderr, "kui-raylib: koivg's start, or its font (%s), failed\n", KUI_RAYLIB_FONT);
        return 1;
    }
    kvg_set_default_font_family("Open Sans");
    kui_options options = { 0 };
    kuiray_clipboard(kr, &options);
    kui * ui = NULL;
    if (kui_init(&ui, &options) != kui_ok) return 1;
    char * const css = LoadFileText(KUI_RAYLIB_STYLE);
    if (css == NULL || kui_add_rules(ui, css) != kui_ok) fprintf(stderr, "kui-raylib: its styles (%s) failed\n", KUI_RAYLIB_STYLE);
    UnloadFileText(css);
    // (the JSX's panel: its script, and C's state bound for it)
    kuijs * js = NULL;
    long long loaded_at = 0;
    if (!immediate)
    {
        if (kuijs_init(&js, ui, NULL) != kuijs_ok) return 1;
        kuijs_bind(js, "scene", &scene, scene_fields, sizeof(scene_fields) / sizeof(scene_fields[0]));
        kuijs_bind(js, "stats", &stats, stats_fields, sizeof(stats_fields) / sizeof(stats_fields[0]));
        loaded_at = modified(app);
        if (kuijs_load(js, app) != kuijs_ok) fprintf(stderr, "kui-raylib: %s\n", kuijs_last_error(js));
    }

    Camera3D camera = { .position = { 6.0f, 4.0f, 6.0f }, .target = { 0.0f, 0.5f, 0.0f }, .up = { 0.0f, 1.0f, 0.0f }, .fovy = 45.0f };
    // the scene's texture (kui's backdrop), at the window's render size
    RenderTexture2D backdrop = { 0 };
    float angle = 0.0f, render_ms = 0.0f;
    double stats_at = -1.0;
    for (int frame = 0; !WindowShouldClose(); frame++)
    {
        if (shot != NULL && frame == 90)
        {
            TakeScreenshot(shot);
            printf("kui-raylib: kui drawn %lu times in %d frames, last in %.2f ms\n", kuiray_renders(kr), frame, render_ms);
            break;
        }
        // (the stats, once a second; then the panel built: C's, or the JSX
        // run and what it changed applied)
        if (GetTime() - stats_at >= 1.0)
        {
            stats_at = GetTime();
            stats = (stats_state){ GetFPS(), (unsigned)kuiray_renders(kr), render_ms };
        }
        const layz_input in = kuiray_input(kr);
        if (immediate) build_panel(ui);
        else
        {
            // (app.jsx saved: loaded again; what's bound is kept)
            if (modified(app) != loaded_at)
            {
                loaded_at = modified(app);
                if (kuijs_reload(js) != kuijs_ok) fprintf(stderr, "kui-raylib: %s\n", kuijs_last_error(js));
            }
            kuijs_frame(js);
            if (kuijs_changed(js, "scene", "title")) SetWindowTitle(scene.title);
        }
        kui_update(ui, &in, GetFrameTime(), (float)GetScreenWidth(), (float)GetScreenHeight());
        // (the camera orbits with the mouse where kui doesn't have it)
        if (!kuiray_wants_mouse(kr, ui)) UpdateCamera(&camera, CAMERA_ORBITAL);
        kuiray_cursor(kr, ui);
        angle += scene.spin * GetFrameTime();

        if (backdrop.texture.width != GetRenderWidth() || backdrop.texture.height != GetRenderHeight())
        {
            if (backdrop.id != 0) UnloadRenderTexture(backdrop);
            backdrop = LoadRenderTexture(GetRenderWidth(), GetRenderHeight());
        }
        BeginTextureMode(backdrop);
        ClearBackground((Color){ 24, 26, 33, 255 });
        BeginMode3D(camera);
        DrawGrid(12, 1.0f);
        const Vector3 at = { 0.0f, 1.0f, 0.0f };
        rlPushMatrix();
        rlTranslatef(at.x, at.y, at.z);
        rlRotatef(angle, 0.0f, 1.0f, 0.0f);
        const Color color = { (unsigned char)(scene.color >> 16), (unsigned char)(scene.color >> 8), (unsigned char)scene.color, 255 };
        DrawCube((Vector3){ 0 }, 2.0f, 2.0f, 2.0f, color);
        DrawCubeWires((Vector3){ 0 }, 2.0f, 2.0f, 2.0f, (Color){ 20, 20, 20, 255 });
        rlPopMatrix();
        EndMode3D();
        const Vector2 p = GetWorldToScreen((Vector3){ 0.0f, 2.6f, 0.0f }, camera);
        // (2D in points: the texture's at the window's pixel scale)
        rlPushMatrix();
        rlScalef((float)GetRenderWidth() / (float)GetScreenWidth(), (float)GetRenderHeight() / (float)GetScreenHeight(), 1.0f);
        DrawText(scene.label, (int)p.x - MeasureText(scene.label, 22) / 2, (int)p.y, 22, RAYWHITE);
        rlPopMatrix();
        EndTextureMode();

        // kui over it (the time of its drawing)
        const double t0 = GetTime();
        static int render_errors = 0;
        if (kuiray_render_over(kr, ui, backdrop.texture) != kvg_ok && render_errors++ < 3) fprintf(stderr, "kui-raylib: drawing kui failed (%s)\n", koi_get_error_string());
        render_ms = (float)((GetTime() - t0) * 1000.0);

        BeginDrawing();
        kuiray_draw(kr);
        EndDrawing();
    }

    if (backdrop.id != 0) UnloadRenderTexture(backdrop);
    if (js != NULL) kuijs_deinit(js);
    kui_deinit(ui);
    kuiray_deinit(kr);
    CloseWindow();
    return 0;
}
