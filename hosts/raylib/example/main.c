// kui-raylib: a raylib scene (a spinning cube) with a kui panel over it,
// written in JSX (app.jsx, loaded again when it's saved). The scene is drawn
// into a render texture and kui over it (kuiray_render_over), so the
// panel's backdrop-filter blurs it. The JSX calls C:
// the scene's functions (typed adapters: no libffi needed) and raylib's own
// (GetFPS, SetWindowTitle: the ffi module, by their signatures).
//     kui-raylib [app.jsx] [--shot file.png]   (--shot: 90 frames, then a
//     screenshot into the working directory, and out)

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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifndef KUI_RAYLIB_APP
#   define KUI_RAYLIB_APP "hosts/raylib/example/app.jsx"
#endif
#ifndef KUI_RAYLIB_FONT
#   define KUI_RAYLIB_FONT "tests/assets/fonts/open-sans/OpenSans[wdth,wght].ttf"
#endif

/* ---- the scene, and what the JSX calls ---- */

static struct
{
    Color color;
    float spin, angle;
    char label[128];
    float render_ms;
} scene = { { 230, 120, 60, 255 }, 45.0f, 0.0f, "kui + raylib", 0.0f };

static void set_color(const int r, const int g, const int b)
{
    scene.color = (Color){ (unsigned char)r, (unsigned char)g, (unsigned char)b, 255 };
}
static void set_spin(const double degrees) { scene.spin = (float)degrees; }
static double get_spin(void) { return scene.spin; }
static void set_label(const char * const text)
{
    snprintf(scene.label, sizeof(scene.label), "%s", text != NULL ? text : "");
}
static double render_ms(void) { return scene.render_ms; }
static kuiray * host;
static double renders(void) { return (double)kuiray_renders(host); }

KUIJS_ADAPTER_VOID(set_color_adapter, int, int, int);
KUIJS_ADAPTER_VOID(set_spin_adapter, double);
KUIJS_ADAPTER0(get_spin_adapter, double);
KUIJS_ADAPTER_VOID(set_label_adapter, const char *);
KUIJS_ADAPTER0(render_ms_adapter, double);
KUIJS_ADAPTER0(renders_adapter, double);

static void register_scene(kuijs * const js)
{
    kuijs_register_typed(js, "set_color", (void *)set_color, &set_color_adapter);
    kuijs_register_typed(js, "set_spin", (void *)set_spin, &set_spin_adapter);
    kuijs_register_typed(js, "get_spin", (void *)get_spin, &get_spin_adapter);
    kuijs_register_typed(js, "set_label", (void *)set_label, &set_label_adapter);
    kuijs_register_typed(js, "render_ms", (void *)render_ms, &render_ms_adapter);
    kuijs_register_typed(js, "renders", (void *)renders, &renders_adapter);
    // (raylib's: found by name, called through libffi, as any C function)
    kuijs_register(js, "GetFPS", (void *)GetFPS);
    kuijs_register(js, "SetWindowTitle", (void *)SetWindowTitle);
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
    for (int i = 1; i < argc; i++)
    {
        if (strcmp(argv[i], "--shot") == 0 && i + 1 < argc) shot = argv[++i];
        else app = argv[i];
    }
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_WINDOW_HIGHDPI | FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    InitWindow(1280, 760, "kui-raylib");
    SetTargetFPS(60);

    kuiray * kr = NULL;
    // (KUI_RAYLIB_CPU: koivg on the CPU, even with the GPU)
    const kuiray_options ko = { .cpu = getenv("KUI_RAYLIB_CPU") != NULL };
    if (kuiray_init(&host, &ko) == kvg_ok) kr = host;
    if (kr == NULL || kuiray_add_font_file(kr, KUI_RAYLIB_FONT) != kvg_ok)
    {
        fprintf(stderr, "kui-raylib: koivg's start, or its font (%s), failed\n", KUI_RAYLIB_FONT);
        return 1;
    }
    kvg_set_default_font_family("Open Sans");
    kui_options options = { 0 };
    kuiray_clipboard(kr, &options);
    kui * ui = NULL;
    kuijs * js = NULL;
    if (kui_init(&ui, &options) != kui_ok || kuijs_init(&js, ui, NULL) != kuijs_ok) return 1;
    register_scene(js);
    long long loaded_at = modified(app);
    if (kuijs_load(js, app) != kuijs_ok) fprintf(stderr, "kui-raylib: %s\n", kuijs_last_error(js));

    Camera3D camera = { .position = { 6.0f, 4.0f, 6.0f }, .target = { 0.0f, 0.5f, 0.0f }, .up = { 0.0f, 1.0f, 0.0f }, .fovy = 45.0f };
    // the scene's texture (kui's backdrop), at the window's render size
    RenderTexture2D backdrop = { 0 };
    for (int frame = 0; !WindowShouldClose(); frame++)
    {
        if (shot != NULL && frame == 90)
        {
            TakeScreenshot(shot);
            printf("kui-raylib: kui drawn %lu times in %d frames, last in %.2f ms\n", kuiray_renders(kr), frame, scene.render_ms);
            break;
        }
        // (app.jsx saved: loaded again; what's registered is kept)
        if (modified(app) != loaded_at)
        {
            loaded_at = modified(app);
            if (kuijs_reload(js) != kuijs_ok) fprintf(stderr, "kui-raylib: %s\n", kuijs_last_error(js));
        }
        const layz_input in = kuiray_input(kr);
        kuijs_frame(js);
        kui_update(ui, &in, GetFrameTime(), (float)GetScreenWidth(), (float)GetScreenHeight());
        // (the camera orbits with the mouse where kui doesn't have it)
        if (!kuiray_wants_mouse(kr, ui)) UpdateCamera(&camera, CAMERA_ORBITAL);
        scene.angle += scene.spin * GetFrameTime();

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
        rlRotatef(scene.angle, 0.0f, 1.0f, 0.0f);
        DrawCube((Vector3){ 0 }, 2.0f, 2.0f, 2.0f, scene.color);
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
        scene.render_ms = (float)((GetTime() - t0) * 1000.0);

        BeginDrawing();
        kuiray_draw(kr);
        EndDrawing();
    }

    if (backdrop.id != 0) UnloadRenderTexture(backdrop);
    kuijs_deinit(js);
    kui_deinit(ui);
    kuiray_deinit(kr);
    CloseWindow();
    return 0;
}
