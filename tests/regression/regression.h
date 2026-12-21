#ifndef KOIVG_REGRESSION_H
#define KOIVG_REGRESSION_H

#include "koivg.h"

// A regression scene: init (optional, once, before its first frame: images,
// text) and draw, a frame's content in a width x height target.
typedef struct regression_scene
{
    const char * name;
    void (*init)(void);
    void (*draw)(float width, float height);
} regression_scene;

// scriblz's scenes (scenes.c), drawn at REGRESSION_SIZE
#define REGRESSION_SIZE 512
extern const regression_scene regression_scenes[];
extern const int regression_scenes_n;

// a PNG (sRGB-encoded) as an atlas image
kvg_bool regression_load_image(const char * path, kvg_u32 * id, kvg_u32 * width, kvg_u32 * height);

#endif
