// kvg_present: koivg's frames shown in a GLFW window, on whichever of its
// backends the machine has:
//
//   metal   koi's Metal: encoded straight into the window's CAMetalLayer
//   webgpu  koi's WebGPU: encoded straight into a surface on the window
//   vulkan  koi's Vulkan (Linux; macOS through MoltenVK): encoded straight
//           into a swapchain on the window
//   gl      koivg's hybrid backend on koi's OpenGL ES 3.0 (desktop GL 3.3,
//           WebGL 2 on the web): encoded into a texture, blitted into the
//           window's framebuffer, swapped
//   cpu     koivg's CPU backend: its pixels uploaded into the window's
//           images (through Metal on macOS, else WebGPU)
//
// Made on the main thread, after kvg_present_hints and the window. Frames
// are drawn and shown on one other thread at a time, between
// kvg_present_attach and kvg_present_detach: a render thread, so the window
// keeps drawing while the main thread's held in a live resize (as
// scriblz's harness does). On the web (Emscripten) there's one thread:
// attach after create, and show frames from the main loop.
//
//     kvg_present_kind kind = kvg_present_parse("webgpu");
//     kvg_present_hints(kind);
//     GLFWwindow * window = glfwCreateWindow(...);
//     kvg_present * p;
//     kvg_present_create(&p, window, kind);                      // main thread
//     glfwSetFramebufferSizeCallback(...kvg_present_resize...)
//     ... render thread:
//     kvg_present_attach(p);                                     // koi's context current
//     kvg_options o = { .backend = kvg_present_kvg_backend(p), ... };
//     each frame: kvg_present_size(p, &w, &h); kvg_set_viewport(0, 0, w, h);
//         kvg_begin_frame(); ...; kvg_end_frame(); kvg_present_frame(p);
//     kvg_present_detach(p);                                     // (koivg's api gone first)

#ifndef KVG_PRESENT_H
#define KVG_PRESENT_H

#include "koivg.h"

typedef struct GLFWwindow GLFWwindow;
typedef struct kvg_present kvg_present;

typedef enum kvg_present_kind_enum
{
    // KOI_BACKEND's (metal, webgpu, vulkan, gl, cpu), else Metal on macOS,
    // WebGPU elsewhere
    kvg_present_auto = 0,
    kvg_present_metal = 1,
    kvg_present_webgpu = 2,
    kvg_present_vulkan = 3,
    kvg_present_gl = 4,
    kvg_present_cpu = 5,
} kvg_present_kind_enum;
typedef kvg_u32 kvg_present_kind;

// a name's kind (NULL: auto); ~0u: not one
kvg_present_kind kvg_present_parse(const char * name);
const char * kvg_present_name(kvg_present_kind kind);
// GLFW's window hints for kind (before glfwCreateWindow): a GL context for
// gl, none else; resizable
void kvg_present_hints(kvg_present_kind kind);

kvg_result kvg_present_create(kvg_present ** out, GLFWwindow * window, kvg_present_kind kind);
// (after kvg_present_detach)
void kvg_present_destroy(kvg_present * present);
kvg_present_kind kvg_present_kind_of(const kvg_present * present);
// the backend koivg's api is to be made with
kvg_backend kvg_present_kvg_backend(const kvg_present * present);

// on the thread that draws: koi's context made (gl's) and current there;
// and gone (its last frame shown)
kvg_result kvg_present_attach(kvg_present * present);
void kvg_present_detach(kvg_present * present);

// the window's framebuffer size (pixels), from its framebuffer size
// callback (the main thread)
void kvg_present_resize(kvg_present * present, int width, int height);
// the size the next frame is shown at (its framebuffer's)
void kvg_present_size(kvg_present * present, int * width, int * height);
// koivg's last frame (after kvg_end_frame) into the window's next image,
// shown (vsynced). Nothing shown (a window minimized, a surface lost):
// kvg_ok, tried again next frame.
kvg_result kvg_present_frame(kvg_present * present);
// the next frame shown read back as it's shown: width by height RGBA bytes
// (sRGB, top row first) into rgba, if it's that size; *done set when it is
// (tests, screenshots)
void kvg_present_capture(kvg_present * present, unsigned char * rgba, int width, int height, int * done);
// the window shown in extended dynamic range (macOS's Metal: a half-float
// layer in extended linear sRGB; koivg's target linear into it, past [0, 1]
// kept: brighter than white up to the display's headroom, past sRGB's gamut
// where the display shows it); main thread, after create. kvg_error: not on
// this kind or system (it stays SDR). hdr: whether it is.
kvg_result kvg_present_set_hdr(kvg_present * present, kvg_bool hdr);
kvg_bool kvg_present_hdr(const kvg_present * present);
// the window's display: whether it shows Display P3's gamut, and its EDR
// headroom (the brightest value it shows now, and can: 1 for SDR) (any NULL
// skipped; elsewhere than macOS: sRGB, 1)
void kvg_present_display(const kvg_present * present, kvg_bool * wide_gamut, float * headroom, float * potential);
// the mouse cursor shown over the window: a CSS cursor's name (text,
// pointer, crosshair, ew-resize...; NULL or another: the arrow), as GLFW's
// standard cursors have it. From any thread: on another, the main thread's
// woken, and shows it in kvg_present_update_cursor (after each wait).
void kvg_present_cursor(kvg_present * present, const char * css);
void kvg_present_update_cursor(kvg_present * present);

#endif
