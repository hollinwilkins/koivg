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

const harness_scene * harness_find_scene(const char * name);

// the tiger scenes (tiger.c): an SVG file, given with --svg; not in "all"
extern const harness_scene harness_tiger_scenes[];
extern const int harness_tiger_scenes_n;
void harness_set_svg(const char * path);
// the SVG's drawn size, from (0, 0) (else its viewBox's, else its bounds')
void harness_set_svg_size(float size);

#endif
