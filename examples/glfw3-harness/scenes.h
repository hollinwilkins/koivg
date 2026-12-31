#ifndef KOIVG_HARNESS_SCENES_H
#define KOIVG_HARNESS_SCENES_H

#include "koivg.h"

// A test scene draws one frame's content, between kvg_begin_frame and
// kvg_end_frame, in the backing texture's pixels (HARNESS_SIZE square).
// t is the time in seconds since the harness started, for scenes that move.

// the backing texture's size (default 1024; the harness's --size)
extern int harness_size;
#define HARNESS_SIZE harness_size

typedef struct harness_scene
{
    const char * name;
    const char * description;
    void (*draw)(float t);
} harness_scene;

extern const harness_scene harness_scenes[];
extern const int harness_scenes_n;

// The window's input for interactive scenes (main.c's, each frame; none
// headless): the cursor in the target's pixels, buttons (bit 0 left, 1
// right, 2 middle), the wheel since the last frame (pixels, positive up or
// left) and the keys (GLFW's codes; Tab as 9; mods' bit 0 Shift; action 0
// press, 1 repeat, 2 release).
// (mods: GLFW's bits; a key 0 with a codepoint: text typed)
typedef struct harness_key
{
    unsigned key, mods, action, codepoint;
} harness_key;

typedef struct harness_input
{
    float mouse_x, mouse_y;
    unsigned buttons;
    float wheel_x, wheel_y;
    harness_key keys[32];
    int keys_n;
    // the modifiers held (GLFW's bits)
    unsigned mods;
} harness_input;

extern harness_input harness_now;
// the cursor a scene asks for over the window, a CSS cursor's name (NULL:
// the arrow; kui's kui_cursor_name), set as it draws
extern const char * harness_cursor;

// the system clipboard, in a window (NULL headless: kui keeps its own)
extern const char * (*harness_get_clipboard)(void);
extern void (*harness_set_clipboard)(const char * text);

// Open Sans added to the api (once): kvg_false if it couldn't be
kvg_bool harness_open_sans(void);

// layz.h's demo (layz_demo.c): a UI laid out by layz, drawn with koivg
void scene_layz_demo(float t);
// kui.h's demo (kui_demo.c): the same UI as kui elements and a style sheet
void scene_kui_demo(float t);
// the same, made each frame with kui's immediate API
void scene_kui_immediate(float t);
// the kui demo's style sheet (kui_demo.c)
extern const char kui_demo_sheet[];
// the same UI as JSX (kui_demo.jsx), run by kuijs.h (kui_js_demo.c)
void scene_kui_js(float t);
// text inputs in a JSX form (kui_form.jsx)
void scene_kui_form(float t);
void scene_kui_layout(float t);
// the hud, white-room and perspective scenes as kui JSX (examples/apps/scenes)
void scene_kui_hud(float t);
void scene_kui_white_room(float t);
void scene_kui_perspective(float t);

const harness_scene * harness_find_scene(const char * name);

// the tiger scenes (tiger.c): an SVG file, given with --svg; not in "all"
extern const harness_scene harness_tiger_scenes[];
extern const int harness_tiger_scenes_n;
void harness_set_svg(const char * path);
// the SVG's drawn size, from (0, 0) (else its viewBox's, else its bounds')
void harness_set_svg_size(float size);

#endif
