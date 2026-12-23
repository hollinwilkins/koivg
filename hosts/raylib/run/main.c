// kui-run: any kui JSX app in a raylib window. Its file is watched (saved:
// loaded again), and so is its data, a JSON file the app reads with
// useData() (saved: read again, the app rendered with it next frame).
//
//     kui-run app.jsx [--data state.json] [--css style.css]... [--font file.ttf]...
//         [--size WxH] [--title text] [--shot file.png [--frames N]]
//
// --css: rules added before the app runs (read once). --font: fonts added
// (Open Sans is there, the default family; a font's family is its own name).
// --shot: N frames (90), then a screenshot into the working directory, and
// out. The window resizes: the app laid out in it.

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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#ifndef KUI_RUN_FONT
#   define KUI_RUN_FONT "tests/assets/fonts/open-sans/OpenSans[wdth,wght].ttf"
#endif

#define KUI_RUN_MAX 16

static long long modified(const char * const path)
{
    struct stat st;
    return path != NULL && stat(path, &st) == 0 ? (long long)st.st_mtime : 0;
}

// the data file into the app (an error: said, the data as it was)
static void load_data(kuijs * const js, const char * const path)
{
    int len = 0;
    unsigned char * const bytes = LoadFileData(path, &len);
    if (bytes == NULL)
    {
        fprintf(stderr, "kui-run: can't read %s\n", path);
        return;
    }
    if (kuijs_set_data(js, (const char *)bytes, (size_t)len) != kuijs_ok) fprintf(stderr, "kui-run: %s: %s\n", path, kuijs_last_error(js));
    UnloadFileData(bytes);
}

static int usage(void)
{
    fprintf(stderr, "usage: kui-run app.jsx [--data state.json] [--css style.css]... [--font file.ttf]... "
        "[--size WxH] [--title text] [--shot file.png [--frames N]]\n");
    return 2;
}

int main(int argc, char ** argv)
{
    const char * app = NULL, * data = NULL, * shot = NULL, * title = "kui-run";
    const char * css[KUI_RUN_MAX], * fonts[KUI_RUN_MAX];
    int css_n = 0, fonts_n = 0, width = 1024, height = 768, frames = 90;
    for (int i = 1; i < argc; i++)
    {
        const kvg_bool more = i + 1 < argc;
        if (strcmp(argv[i], "--data") == 0 && more) data = argv[++i];
        else if (strcmp(argv[i], "--css") == 0 && more && css_n < KUI_RUN_MAX) css[css_n++] = argv[++i];
        else if (strcmp(argv[i], "--font") == 0 && more && fonts_n < KUI_RUN_MAX) fonts[fonts_n++] = argv[++i];
        else if (strcmp(argv[i], "--size") == 0 && more)
        {
            if (sscanf(argv[++i], "%dx%d", &width, &height) != 2 || width < 64 || height < 64) return usage();
        }
        else if (strcmp(argv[i], "--title") == 0 && more) title = argv[++i];
        else if (strcmp(argv[i], "--shot") == 0 && more) shot = argv[++i];
        else if (strcmp(argv[i], "--frames") == 0 && more) frames = atoi(argv[++i]);
        else if (argv[i][0] == '-' || app != NULL) return usage();
        else app = argv[i];
    }
    if (app == NULL) return usage();

    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_WINDOW_HIGHDPI | FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    SetTraceLogLevel(LOG_WARNING);
    InitWindow(width, height, title);
    SetTargetFPS(60);

    kuiray * kr = NULL;
    if (kuiray_init(&kr, NULL) != kvg_ok || kuiray_add_font_file(kr, KUI_RUN_FONT) != kvg_ok)
    {
        fprintf(stderr, "kui-run: koivg's start, or its font (%s), failed\n", KUI_RUN_FONT);
        return 1;
    }
    for (int i = 0; i < fonts_n; i++) if (kuiray_add_font_file(kr, fonts[i]) != kvg_ok) fprintf(stderr, "kui-run: can't add the font %s\n", fonts[i]);
    kvg_set_default_font_family("Open Sans");
    kui_options options = { 0 };
    kuiray_clipboard(kr, &options);
    kui * ui = NULL;
    if (kui_init(&ui, &options) != kui_ok) return 1;
    for (int i = 0; i < css_n; i++)
    {
        char * const text = LoadFileText(css[i]);
        if (text == NULL || kui_add_rules(ui, text) != kui_ok) fprintf(stderr, "kui-run: the styles of %s failed\n", css[i]);
        if (text != NULL) UnloadFileText(text);
    }
    kuijs * js = NULL;
    if (kuijs_init(&js, ui, NULL) != kuijs_ok) return 1;
    if (data != NULL) load_data(js, data);
    long long app_at = modified(app), data_at = modified(data);
    if (kuijs_load(js, app) != kuijs_ok) fprintf(stderr, "kui-run: %s\n", kuijs_last_error(js));

    for (int frame = 0; !WindowShouldClose(); frame++)
    {
        if (shot != NULL && frame == frames)
        {
            TakeScreenshot(shot);
            break;
        }
        // (saved: the app loaded again, the data read again)
        if (modified(app) != app_at)
        {
            app_at = modified(app);
            if (kuijs_reload(js) != kuijs_ok) fprintf(stderr, "kui-run: %s\n", kuijs_last_error(js));
        }
        if (data != NULL && modified(data) != data_at)
        {
            data_at = modified(data);
            load_data(js, data);
        }
        const layz_input in = kuiray_input(kr);
        if (kuijs_frame(js) != kuijs_ok && frame < 3) fprintf(stderr, "kui-run: %s\n", kuijs_last_error(js));
        kui_update(ui, &in, GetFrameTime(), (float)GetScreenWidth(), (float)GetScreenHeight());
        if (kuiray_render(kr, ui) != kvg_ok && frame < 3) fprintf(stderr, "kui-run: drawing failed (%s)\n", koi_get_error_string());
        BeginDrawing();
        ClearBackground((Color){ 255, 255, 255, 255 });
        kuiray_draw(kr);
        EndDrawing();
    }

    kuijs_deinit(js);
    kui_deinit(ui);
    kuiray_deinit(kr);
    CloseWindow();
    return 0;
}
