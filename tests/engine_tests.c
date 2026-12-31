// kui_engine.h: an app drawn into an engine's texture on its own device
// (Metal's device and queue; or, built with ENGINE_TESTS_D3D11, Direct3D
// 11's device and immediate context, through DXVK on Linux; or, with
// ENGINE_TESTS_VULKAN, a Vulkan device the test makes, as an engine does; or,
// with ENGINE_TESTS_GL, a GL 3.3 context of a hidden GLFW window's),
// its input, data and errors

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#ifdef ENGINE_TESTS_VULKAN
#   include <dlfcn.h>
#endif
#ifdef ENGINE_TESTS_GL
#   define GLFW_INCLUDE_NONE
#   include <GLFW/glfw3.h>
#endif

#include "unity.h"
#include "unity_internals.h"

#define KOIVG_IMPLEMENTATION
#define MEMS_IMPLEMENTATION
#define HWDS_IMPLEMENTATION
#define HWRP_IMPLEMENTATION
#define WINDZ_IMPLEMENTATION
#define SCRIPZ_IMPLEMENTATION
#define KB_TEXT_SHAPE_IMPLEMENTATION
#define HWOTF_IMPLEMENTATION
#define HWOTF_WRITER
#define LAYZ_IMPLEMENTATION
#define ANIMZ_IMPLEMENTATION
#define KUI_IMPLEMENTATION
#define KUIJS_IMPLEMENTATION
#define KUI_ENGINE_IMPLEMENTATION

#include "koivg.h"
#include "layz.h"
#include "kui.h"
#include "kuijs.h"
#include "kui_engine.h"

#define W 64u
#define H 48u

// the engine's: its context (its device and queue) and its texture
static koi_context * engine;
static koi_texture * target;

// ---- the engine's device and textures: Metal's, Direct3D 11's or Vulkan's

#if defined(ENGINE_TESTS_D3D11) && !defined(KOI_D3D11)
#error "ENGINE_TESTS_D3D11 needs Koi's Direct3D 11 backend (koicc --koi-backends=...,d3d11)"
#endif
#if defined(ENGINE_TESTS_VULKAN) && !defined(KOI_VULKAN)
#error "ENGINE_TESTS_VULKAN needs Koi's Vulkan backend"
#endif
#if defined(ENGINE_TESTS_GL) && !defined(KOI_GLES30)
#error "ENGINE_TESTS_GL needs Koi's OpenGL ES 3 backend"
#endif

// a texture of the engine's: its target (BGRA8 sRGB), a sprite sheet's
// (RGBA8) or a compressed one's (BC1)
enum { native_target, native_rgba8, native_bc1 };
typedef struct native_texture
{
#if defined(ENGINE_TESTS_D3D11)
    koid11_texture x;
#elif defined(ENGINE_TESTS_VULKAN)
    koiv_texture v;
    // (as the engine gives it to kue)
    kue_vulkan_image image;
#elif defined(ENGINE_TESTS_GL)
    koigles20_texture g;
    kue_gl_texture image;
#else
    koim_texture m;
#endif
} native_texture;

static native_texture native;

#ifdef ENGINE_TESTS_VULKAN
// the engine's own Vulkan device: its instance, the first GPU (KOI_ADAPTER
// cpu: the CPU's, lavapipe), what Koi needs enabled on it (as an engine adds
// it), and the engine's Koi context on it for its textures
static struct
{
    VkInstance instance;
    VkPhysicalDevice physical;
    VkDevice device;
    VkQueue queue;
    koiv_device_config config;
} vk;

static koi_result vulkan_start(void)
{
    void * const lib = dlopen("libvulkan.so.1", RTLD_NOW);
    if (lib == NULL) return KOI_ERROR_NO_DEVICE;
    const PFN_vkGetInstanceProcAddr gipa = (PFN_vkGetInstanceProcAddr)dlsym(lib, "vkGetInstanceProcAddr");
    if (gipa == NULL) return KOI_ERROR_NO_DEVICE;
    const PFN_vkCreateInstance create_instance = (PFN_vkCreateInstance)gipa(VK_NULL_HANDLE, "vkCreateInstance");
    const VkApplicationInfo info = { .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3 };
    const VkInstanceCreateInfo ii = { .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &info };
    if (create_instance == NULL || create_instance(&ii, NULL, &vk.instance) != VK_SUCCESS) return KOI_ERROR_NO_DEVICE;
    const PFN_vkEnumeratePhysicalDevices enumerate = (PFN_vkEnumeratePhysicalDevices)gipa(vk.instance, "vkEnumeratePhysicalDevices");
    const PFN_vkGetPhysicalDeviceProperties properties = (PFN_vkGetPhysicalDeviceProperties)gipa(vk.instance, "vkGetPhysicalDeviceProperties");
    const PFN_vkCreateDevice create_device = (PFN_vkCreateDevice)gipa(vk.instance, "vkCreateDevice");
    VkPhysicalDevice physicals[16];
    uint32_t n = 16u;
    if (enumerate(vk.instance, &n, physicals) < 0 || n == 0u) return KOI_ERROR_NO_DEVICE;
    const char * const adapter = getenv("KOI_ADAPTER");
    const int cpu = adapter != NULL && strcmp(adapter, "cpu") == 0;
    for (uint32_t i = 0; i < n && vk.physical == VK_NULL_HANDLE; i++)
    {
        VkPhysicalDeviceProperties p;
        properties(physicals[i], &p);
        if ((p.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU) == cpu) vk.physical = physicals[i];
    }
    if (vk.physical == VK_NULL_HANDLE) return KOI_ERROR_NO_DEVICE;
    const koi_result r = koiv_device_config_get(vk.instance, vk.physical, &vk.config);
    if (r != KOI_SUCCESS) return r;
    const float priority = 1.0f;
    const VkDeviceQueueCreateInfo queue = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = vk.config.queue_family, .queueCount = 1u, .pQueuePriorities = &priority,
    };
    const VkDeviceCreateInfo di = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .pNext = &vk.config.features, .queueCreateInfoCount = 1u, .pQueueCreateInfos = &queue,
        .enabledExtensionCount = vk.config.extension_count, .ppEnabledExtensionNames = vk.config.extensions,
    };
    if (create_device(vk.physical, &di, NULL, &vk.device) != VK_SUCCESS) return KOI_ERROR_NO_DEVICE;
    const PFN_vkGetDeviceProcAddr gdpa = (PFN_vkGetDeviceProcAddr)gipa(vk.instance, "vkGetDeviceProcAddr");
    const PFN_vkGetDeviceQueue get_queue = (PFN_vkGetDeviceQueue)gdpa(vk.device, "vkGetDeviceQueue");
    get_queue(vk.device, vk.config.queue_family, 0u, &vk.queue);
    const koiv_context_options o = {
        .enabled_extension_count = vk.config.extension_count, .enabled_extensions = vk.config.extensions, .enabled_features = &vk.config.features,
        .queue = vk.queue,
    };
    return koiv_context_create2(vk.instance, vk.physical, vk.device, vk.config.queue_family, &o, &engine);
}
#endif

#ifdef ENGINE_TESTS_GL
// the engine's GL context: a hidden window's, OpenGL 3.3 core, current on
// this thread throughout; the engine's Koi context on it for its textures
static koi_result gl_start(void)
{
    if (!glfwInit()) return KOI_ERROR_NO_DEVICE;
    glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    GLFWwindow * const window = glfwCreateWindow(64, 64, "engine_tests_gl", NULL, NULL);
    if (window == NULL) return KOI_ERROR_NO_DEVICE;
    glfwMakeContextCurrent(window);
    return koigles30_init((koigles30_get_proc)glfwGetProcAddress, &engine);
}
#endif

static koi_result engine_start(void)
{
#if defined(ENGINE_TESTS_D3D11)
    return koid11_init(&engine);
#elif defined(ENGINE_TESTS_VULKAN)
    return vulkan_start();
#elif defined(ENGINE_TESTS_GL)
    return gl_start();
#else
    return koim_init(&engine);
#endif
}

static void engine_give_device(void)
{
#if defined(ENGINE_TESTS_D3D11)
    kue_set_d3d11_device(koid11_context_get_device(engine), koid11_context_get_context(engine));
#elif defined(ENGINE_TESTS_GL)
    kue_set_gl_device((void *)glfwGetProcAddress);
#elif defined(ENGINE_TESTS_VULKAN)
    kue_set_vulkan_device(vk.instance, vk.physical, vk.device, vk.queue, vk.config.queue_family, vk.config.extensions, vk.config.extension_count,
        &vk.config.features);
#else
    kue_set_metal_device(koim_context_get_device(engine), koim_context_get_queue(engine));
#endif
}

static koi_result native_create(native_texture * const t, const int kind, const unsigned w, const unsigned h)
{
#if defined(ENGINE_TESTS_VULKAN)
    // (VK_FORMAT_B8G8R8A8_SRGB, R8G8B8A8_UNORM, BC1_RGBA_UNORM_BLOCK)
    const VkFormat format = kind == native_target ? VK_FORMAT_B8G8R8A8_SRGB : kind == native_rgba8 ? VK_FORMAT_R8G8B8A8_UNORM : VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
    const koi_result r = koiv_texture_create(koiv_texture_desc(.format = format, .width = w, .height = h), &t->v);
    t->image = (kue_vulkan_image){ .image = (void *)t->v.image, .view = (void *)t->v.view, .format = (unsigned)t->v.format, .width = w, .height = h };
    // (its move to VK_IMAGE_LAYOUT_GENERAL submitted, as an engine's image
    // is in it before kue draws: Unity's AccessTexture)
    return r == KOI_SUCCESS ? koi_device_synchronize() : r;
#elif defined(ENGINE_TESTS_GL)
    // (GL_SRGB8_ALPHA8, GL_RGBA8, GL_COMPRESSED_RGBA_S3TC_DXT1_EXT; bytes)
    const unsigned format = kind == native_target ? 0x8C43u : kind == native_rgba8 ? 0x8058u : 0x83F1u;
    const koi_result r = koigles20_texture_create(koigles20_texture_desc(.format = format, .type = kind == native_bc1 ? 0u : 0x1401u, .width = w, .height = h, .mip_levels = 1u), &t->g);
    t->image = (kue_gl_texture){ .name = t->g.texture, .internal_format = format, .width = w, .height = h };
    return r;
#elif defined(ENGINE_TESTS_D3D11)
    // (DXGI_FORMAT_B8G8R8A8_UNORM_SRGB, R8G8B8A8_UNORM, BC1_UNORM)
    const unsigned format = kind == native_target ? 91u : kind == native_rgba8 ? 28u : 71u;
    return koid11_texture_create(koid11_texture_desc(.format = format, .width = w, .height = h), &t->x);
#else
    // (MTLPixelFormatBGRA8Unorm_sRGB, RGBA8Unorm, BC1_RGBA; BC1 read only)
    const unsigned format = kind == native_target ? 81u : kind == native_rgba8 ? 70u : 130u;
    return koim_texture_create(koim_texture_desc(.format = format, .width = w, .height = h, .usage = kind == native_bc1 ? 1u : 0u), &t->m);
#endif
}

// its native handle: an id<MTLTexture>, an ID3D11Texture2D or a
// kue_vulkan_image *
static void * native_handle(native_texture * const t)
{
#if defined(ENGINE_TESTS_VULKAN) || defined(ENGINE_TESTS_GL)
    return &t->image;
#elif defined(ENGINE_TESTS_D3D11)
    return t->x.resource;
#else
    return t->m.texture;
#endif
}

static koi_result native_wrap(native_texture * const t, const int kind, koi_texture ** const out)
{
#if defined(ENGINE_TESTS_VULKAN)
    (void)kind;
    return koi_texture_from_koiv(&t->v, out);
#elif defined(ENGINE_TESTS_GL)
    (void)kind;
    return koi_texture_from_koigles20(&t->g, out);
#elif defined(ENGINE_TESTS_D3D11)
    return koi_texture_from_koid11(t->x.resource, kind == native_target ? KOI_FORMAT_BGRA8_UNORM_SRGB :
        kind == native_rgba8 ? KOI_FORMAT_RGBA8_UNORM : KOI_FORMAT_BC1_RGBA_UNORM, out);
#else
    (void)kind;
    return koi_texture_from_koim(&t->m, out);
#endif
}

static void native_destroy(native_texture * const t)
{
#if defined(ENGINE_TESTS_VULKAN)
    koiv_texture_destroy(&t->v);
#elif defined(ENGINE_TESTS_GL)
    koigles20_texture_destroy(&t->g);
#elif defined(ENGINE_TESTS_D3D11)
    koid11_texture_destroy(&t->x);
#else
    koim_texture_destroy(&t->m);
#endif
}

static int draw_into(kue_app * const app, native_texture * const t)
{
#if defined(ENGINE_TESTS_VULKAN)
    return kue_draw_vulkan(app, &t->image);
#elif defined(ENGINE_TESTS_GL)
    return kue_draw_gl(app, &t->image);
#elif defined(ENGINE_TESTS_D3D11)
    return kue_draw_d3d11(app, native_handle(t), 1);
#else
    return kue_draw_metal(app, native_handle(t));
#endif
}

static char * read_all(const char * const path, size_t * const len)
{
    FILE * const f = fopen(path, "rb");
    if (f == NULL) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char * const bytes = (char *)malloc((size_t)n);
    if (bytes != NULL && fread(bytes, 1, (size_t)n, f) != (size_t)n) n = 0;
    fclose(f);
    *len = (size_t)n;
    return bytes;
}

static int errors, warnings;
static void on_log(void * const user, const int level, const char * const message)
{
    (void)user;
    if (level >= 2) errors++;
    if (level == 1) warnings++;
    printf("log %d: %s\n", level, message);
}

void setUp(void) {}
void tearDown(void) {}

// the texture's pixel at (x, y) as 0xRRGGBBAA (it's BGRA; GL's RGBA: GL ES
// has no BGRA sRGB format), read on the engine's context
static unsigned pixel(const unsigned x, const unsigned y)
{
    static unsigned char rgba[W * H * 4u];
    koi_set_context(engine);
    TEST_ASSERT_EQUAL_INT(KOI_SUCCESS, koi_texture_read(target, 0u, 0u, rgba, 0u));
    const unsigned char * const p = rgba + (y * W + x) * 4u;
#ifdef ENGINE_TESTS_GL
    return (unsigned)p[0] << 24 | (unsigned)p[1] << 16 | (unsigned)p[2] << 8 | p[3];
#else
    return (unsigned)p[2] << 24 | (unsigned)p[1] << 16 | (unsigned)p[0] << 8 | p[3];
#endif
}

static int draw(kue_app * const app, const double t)
{
    kue_set_time(app, t);
    return draw_into(app, &native);
}

static void test_draw(void)
{
    kue_app * const app = kue_create("tests/assets/engine/app.jsx", 0);
    TEST_ASSERT_NOT_NULL(app);
    TEST_ASSERT_EQUAL_INT(1, draw(app, 0.0));
    TEST_ASSERT_EQUAL_UINT32(1u, kue_frames(app));
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, pixel(20u, 20u));
    // (cleared transparent around it)
    TEST_ASSERT_EQUAL_HEX32(0u, pixel(62u, 44u));
    TEST_ASSERT_EQUAL_HEX32(0u, pixel(5u, 5u));

    // hovered: the app's, its cursor
    kue_pointer(app, 20.0f, 20.0f, 0u);
    draw(app, 0.016);
    TEST_ASSERT_EQUAL_INT(1, kue_wants_pointer(app));
    TEST_ASSERT_EQUAL_STRING("pointer", kue_cursor(app));
    // (pressed and released between frames: a click)
    kue_pointer(app, 20.0f, 20.0f, 1u);
    kue_pointer(app, 20.0f, 20.0f, 0u);
    draw(app, 0.032);
    // (released the next; the app told the one after, built again the next)
    draw(app, 0.040);
    draw(app, 0.044);
    draw(app, 0.048);
    TEST_ASSERT_EQUAL_HEX32(0x00ff00ffu, pixel(20u, 20u));
    // (past the app's elements: the engine's)
    kue_pointer(app, 62.0f, 44.0f, 0u);
    draw(app, 0.064);
    TEST_ASSERT_EQUAL_INT(0, kue_wants_pointer(app));

    // its data
    static const char json[] = "{\"color\": \"#0000ff\"}";
    kue_set_data(app, json, sizeof(json) - 1u);
    draw(app, 0.080);
    TEST_ASSERT_EQUAL_HEX32(0x0000ffffu, pixel(20u, 20u));

    // scaled: laid out at half the texture's pixels, drawn twice as large
    // (the pointer off it: not hovered, at its own color; clicked, it has
    // the focus: its ring at its edges)
    kue_set_scale(app, 2.0f);
    kue_pointer(app, 2.0f, 2.0f, 0u);
    draw(app, 0.096);
    TEST_ASSERT_EQUAL_HEX32(0u, pixel(15u, 15u));
    TEST_ASSERT_EQUAL_HEX32(0x0000ffffu, pixel(32u, 32u));
    TEST_ASSERT_EQUAL_HEX32(0x0000ffffu, pixel(60u, 40u));
    TEST_ASSERT_EQUAL_INT(0, errors);
    kue_destroy(app);
    kue_collect();
}

static void click(kue_app * const app, const float x, const float y, double * const t)
{
    kue_pointer(app, x, y, 0u);
    draw(app, *t += 0.016);
    kue_pointer(app, x, y, 1u);
    kue_pointer(app, x, y, 0u);
    // (pressed, released, the app told, built again)
    for (int i = 0; i < 4; i++) draw(app, *t += 0.016);
}

static size_t take(kue_app * const app, char * const out, const size_t cap)
{
    const size_t n = kue_take(app, out, cap);
    TEST_ASSERT_TRUE(n < cap);
    return n;
}

// a layout's component as the app: its props a host's, its host's fields
// bound, a set taken by the engine (kept over a push from before the
// engine had it, dropped once it has), its events
static void test_layout_hosts(void)
{
    errors = 0;
    kue_app * const app = kue_create_layout("tests/assets/engine/card.kui.jsx", "Card", "panel", 0);
    TEST_ASSERT_NOT_NULL(app);
    static const char red[] = "{\"color\": \"#ff0000\", \"level\": 2}";
    static const char green[] = "{\"color\": \"#00ff00\", \"level\": 2}";
    static const char blue[] = "{\"color\": \"#0000ff\", \"level\": 2}";
    kue_set_host(app, "player", red, sizeof(red) - 1u, 0u);
    kue_set_host(app, "panel", "{\"size\": 40}", 12u, 0u);
    double t = 0.0;
    TEST_ASSERT_EQUAL_INT(1, draw(app, t));
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, pixel(20u, 20u));
    char out[512];
    take(app, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("{\"sets\":[],\"events\":[]}", out);

    click(app, 20.0f, 20.0f, &t);
    TEST_ASSERT_EQUAL_HEX32(0x00ff00ffu, pixel(30u, 30u));
    // (too small: nothing taken)
    TEST_ASSERT_TRUE(kue_take(app, out, 8u) > 8u);
    take(app, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("{\"sets\":[{\"seq\":1,\"host\":\"player\",\"fields\":{\"color\":\"#00ff00\"}}],\"events\":[]}", out);

    // the engine's push from before it had the set: the set over it
    kue_set_host(app, "player", red, sizeof(red) - 1u, 0u);
    draw(app, t += 0.016);
    TEST_ASSERT_EQUAL_HEX32(0x00ff00ffu, pixel(30u, 30u));
    // it has it, then changes it: its own
    kue_set_host(app, "player", green, sizeof(green) - 1u, 1u);
    draw(app, t += 0.016);
    kue_set_host(app, "player", blue, sizeof(blue) - 1u, 1u);
    draw(app, t += 0.016);
    TEST_ASSERT_EQUAL_HEX32(0x0000ffffu, pixel(30u, 30u));

    // an event the layout doesn't handle: the engine's
    click(app, 55.0f, 15.0f, &t);
    take(app, out, sizeof(out));
    TEST_ASSERT_EQUAL_STRING("{\"sets\":[],\"events\":[[\"poke\",[7]]]}", out);

    // its props from the panel's host
    kue_set_host(app, "panel", "{\"size\": 20}", 12u, 0u);
    draw(app, t += 0.016);
    TEST_ASSERT_EQUAL_HEX32(0x0000ffffu, pixel(20u, 30u));
    TEST_ASSERT_EQUAL_HEX32(0u, pixel(45u, 30u));
    TEST_ASSERT_EQUAL_INT(0, errors);
    kue_destroy(app);
    kue_collect();
}

// the engine's files (its assets): the app, its import, a layout file, none
// on the disk; an import given again, the app loaded again
static void test_files(void)
{
    errors = warnings = 0;
    kue_app * const app = kue_create("assets/ui/app.jsx", 0);
    static const char main[] =
        "import { mount, addRules } from 'kui';\n"
        "addRules('@font-face { font-family: \"Given\"; src: url(../fonts/given.ttf); }');\n"
        "import { color } from './part.js';\n"
        "import { Tile } from './tile.kui.jsx';\n"
        "mount(<box style={{ padding: 10 }}><Tile shade={color} /><text style={{ fontFamily: 'Given', fontSize: 12, color: '#000000' }}>Hi</text></box>);\n";
    static const char tile[] =
        "import { layout, props } from \"kui/layout\";\n"
        "export const Tile = layout({\n"
        "  props: props({ shade: \"color\" }, { shade: \"#000000\" }),\n"
        "  render: ({ shade }) => <box style={{ width: 40, height: 40, background: shade }} />,\n"
        "});\n";
    static const char red[] = "export const color = '#ff0000';\n";
    static const char green[] = "export const color = '#00ff00';\n";
    kue_set_file(app, "assets/ui/app.jsx", main, sizeof(main) - 1u);
    // (given unnormal: found as normal)
    kue_set_file(app, "assets/./other/../ui/tile.kui.jsx", tile, sizeof(tile) - 1u);
    kue_set_file(app, "assets/ui/part.js", red, sizeof(red) - 1u);
    // (an @font-face's file, beside the app's folder)
    size_t ttf_n = 0u;
    char * const ttf = read_all("tests/assets/fonts/open-sans/OpenSans[wdth,wght].ttf", &ttf_n);
    kue_set_file(app, "assets/fonts/given.ttf", ttf, ttf_n);
    free(ttf);
    double t = 0.0;
    TEST_ASSERT_EQUAL_INT(1, draw(app, t));
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, pixel(20u, 20u));
    // (its text in the @font-face's family, Given: Open Sans by another
    // name, found by that name: drawn)
    unsigned dark = 0;
    for (unsigned y = 0; y < H; y++)
        for (unsigned x = 50; x < W; x++)
        {
            const unsigned p = pixel(x, y);
            dark += (p >> 24) < 0x60u && (p >> 16 & 0xffu) < 0x60u && (p >> 8 & 0xffu) < 0x60u && (p & 0xffu) > 0x80u;
        }
    TEST_ASSERT_TRUE(dark > 0u);
    // (the same again: nothing; another: loaded again)
    kue_set_file(app, "assets/ui/part.js", red, sizeof(red) - 1u);
    draw(app, t += 0.016);
    kue_set_file(app, "assets/ui/part.js", green, sizeof(green) - 1u);
    draw(app, t += 0.016);
    draw(app, t += 0.016);
    TEST_ASSERT_EQUAL_HEX32(0x00ff00ffu, pixel(20u, 20u));
    // a layout given under another name (an engine's conversion: a prefab's)
    static const char swapped[] =
        "import { mount } from 'kui';\n"
        "import { Tile } from './panel.prefab';\n"
        "mount(<box style={{ padding: 10 }}><Tile shade='#0000ff' /></box>);\n";
    kue_set_layout_file(app, "assets/ui/panel.prefab", tile, sizeof(tile) - 1u);
    kue_set_file(app, "assets/ui/app.jsx", swapped, sizeof(swapped) - 1u);
    draw(app, t += 0.016);
    draw(app, t += 0.016);
    TEST_ASSERT_EQUAL_HEX32(0x0000ffffu, pixel(20u, 20u));
    TEST_ASSERT_EQUAL_INT(0, errors);
    // (its font found)
    TEST_ASSERT_EQUAL_INT(0, warnings);
    kue_destroy(app);
    kue_collect();
}

// a sprite set of the engine's textures (a host's field's: art.ui), drawn
// from them in place: its rows top down, then bottom up (Unity's), the
// same; a nine-slice's border-image; one tinted
static void test_sprites(void)
{
    errors = warnings = 0;
    // 8 x 8: red above, green below (rows top down), and the same bottom up
    static unsigned char down[8 * 8 * 4], up[8 * 8 * 4];
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++)
        {
            unsigned char * const p = down + (y * 8 + x) * 4;
            p[0] = y < 4 ? 255 : 0, p[1] = y < 4 ? 0 : 255, p[2] = 0, p[3] = 255;
            memcpy(up + ((7 - y) * 8 + x) * 4, p, 4);
        }
    native_texture natives[2];
    koi_set_context(engine);
    for (int i = 0; i < 2; i++)
    {
        TEST_ASSERT_EQUAL_INT(KOI_SUCCESS, native_create(&natives[i], native_rgba8, 8u, 8u));
        koi_texture * t = NULL;
        TEST_ASSERT_EQUAL_INT(KOI_SUCCESS, native_wrap(&natives[i], native_rgba8, &t));
        TEST_ASSERT_EQUAL_INT(KOI_SUCCESS, koi_texture_write(t, 0u, 0u, i == 0 ? down : up, 0u));
        koi_texture_destroy(t);
    }
    // (written: done before the engine's drawing reads them)
    TEST_ASSERT_EQUAL_INT(KOI_SUCCESS, koi_device_synchronize());
    kue_app * const app = kue_create("assets/ui/art.jsx", 0);
    static const char source[] =
        "import { mount, addRules } from 'kui';\n"
        "addRules('.top { width: 16px; height: 8px; background-image: sprite(art.ui, top); }"
        " .bottom { width: 16px; height: 8px; background-image: sprite(art.ui, bottom); }"
        " .tinted { width: 16px; height: 8px; background-image: sprite(art.ui, top); tint: #000000; }"
        " .stretched { width: 16px; height: 16px; background-image: sprite(art.ui, all); background-size: 100% 100%; background-repeat: no-repeat; }');\n"
        "mount(<box style={{ flexDirection: 'column', padding: 4 }}><box class='top' /><box class='bottom' /><box class='tinted' /><box class='stretched' /></box>);\n";
    kue_set_file(app, "assets/ui/art.jsx", source, sizeof(source) - 1u);
    static const char body[] = "top: 0 0 8 4; bottom: 0 4 8 4; all: 0 0 8 8;";
    void * texture = native_handle(&natives[0]);
    kue_set_sprites(app, "art.ui", body, &texture, 1u, 0);
    double t = 0.0;
    TEST_ASSERT_EQUAL_INT(1, draw(app, t));
    draw(app, t += 0.016);
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, pixel(10u, 6u));
    TEST_ASSERT_EQUAL_HEX32(0x00ff00ffu, pixel(10u, 14u));
    // tinted (-kui-tint: an engine's tinted image's): its red times black
    TEST_ASSERT_EQUAL_HEX32(0x000000ffu, pixel(10u, 22u));
    // stretched (background-size: 100% 100%): its 8 x 8 over 16 x 16
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, pixel(10u, 30u));
    TEST_ASSERT_EQUAL_HEX32(0x00ff00ffu, pixel(10u, 42u));
    // bottom up: flipped as drawn
    texture = native_handle(&natives[1]);
    kue_set_sprites(app, "art.ui", body, &texture, 1u, KUE_SPRITES_FLIP_Y);
    draw(app, t += 0.016);
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, pixel(10u, 6u));
    TEST_ASSERT_EQUAL_HEX32(0x00ff00ffu, pixel(10u, 14u));
    TEST_ASSERT_EQUAL_INT(0, errors);
    kue_destroy(app);

    // sprites as data: a layout's <sprite src={item.icon} />, each icon
    // { set, sprite } (an engine's sprite: Unity's), 8 x 4 each, stacked
    kue_app * const icons = kue_create_layout("tests/assets/engine/icons.kui.jsx", "Icons", NULL, 0);
    kue_set_sprites(icons, "art.ui", body, &texture, 1u, KUE_SPRITES_FLIP_Y | KUE_SPRITES_NEAREST);
    static const char bag[] = "{\"items\": [{\"icon\": {\"set\": \"art.ui\", \"sprite\": \"bottom\"}}, {\"icon\": {\"set\": \"art.ui\", \"sprite\": \"top\"}}]}";
    kue_set_host(icons, "bag", bag, sizeof(bag) - 1u, 0u);
    draw(icons, t += 0.016);
    draw(icons, t += 0.016);
    TEST_ASSERT_EQUAL_HEX32(0x00ff00ffu, pixel(6u, 6u));
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, pixel(6u, 10u));
    TEST_ASSERT_EQUAL_HEX32(0u, pixel(14u, 6u));
    TEST_ASSERT_EQUAL_INT(0, errors);
    kue_destroy(icons);

    // an animation by its name as a sprite's (an engine's clip): played
    kue_app * const blink = kue_create("assets/ui/blink.jsx", 0);
    static const char blinking[] =
        "import { mount } from 'kui';\n"
        "mount(<box style={{ padding: 4 }}><sprite src='art.ui/blink' playing /></box>);\n";
    kue_set_file(blink, "assets/ui/blink.jsx", blinking, sizeof(blinking) - 1u);
    static const char animated[] = "top: 0 0 8 4; bottom: 0 4 8 4; blink: top 100, bottom 100;";
    kue_set_sprites(blink, "art.ui", animated, &texture, 1u, KUE_SPRITES_FLIP_Y);
    t = 10.0;
    draw(blink, t);
    draw(blink, t += 0.02);
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, pixel(6u, 6u));
    draw(blink, t += 0.1);
    TEST_ASSERT_EQUAL_HEX32(0x00ff00ffu, pixel(6u, 6u));
    draw(blink, t += 0.1);
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, pixel(6u, 6u));
    TEST_ASSERT_EQUAL_INT(0, errors);
    kue_destroy(blink);
    kue_collect();
    koi_set_context(engine);
    for (int i = 0; i < 2; i++) native_destroy(&natives[i]);
}

// -kui-fill (UGUI's filled images): a box half filled from the left, a
// quarter round from its top clockwise, half from the bottom; none
static void test_fills(void)
{
    errors = 0;
    kue_app * const app = kue_create("assets/ui/fills.jsx", 0);
    static const char source[] =
        "import { mount } from 'kui';\n"
        "const box = (color, fill, h) => <box style={{ width: 32, height: h, background: color, fill }} />;\n"
        "mount(<box style={{ flexDirection: 'column' }}>\n"
        "  <box>{box('#ff0000', 'horizontal 0.5', 32)}{box('#0000ff', 'radial360 0.25 top', 32)}</box>\n"
        "  <box>{box('#00ff00', 'vertical 0.5 bottom', 16)}{box('#ff0000', 'radial90 0 bottom-left', 16)}</box>\n"
        "</box>);\n";
    kue_set_file(app, "assets/ui/fills.jsx", source, sizeof(source) - 1u);
    double t = 0.0;
    draw(app, t);
    draw(app, t += 0.016);
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, pixel(8u, 16u));
    TEST_ASSERT_EQUAL_HEX32(0u, pixel(24u, 16u));
    TEST_ASSERT_EQUAL_HEX32(0x0000ffffu, pixel(56u, 8u));
    TEST_ASSERT_EQUAL_HEX32(0u, pixel(40u, 8u));
    TEST_ASSERT_EQUAL_HEX32(0u, pixel(56u, 24u));
    TEST_ASSERT_EQUAL_HEX32(0u, pixel(40u, 24u));
    TEST_ASSERT_EQUAL_HEX32(0x00ff00ffu, pixel(8u, 44u));
    TEST_ASSERT_EQUAL_HEX32(0u, pixel(8u, 36u));
    TEST_ASSERT_EQUAL_HEX32(0u, pixel(48u, 40u));
    TEST_ASSERT_EQUAL_INT(0, errors);
    kue_destroy(app);
    kue_collect();
}

// drawn at a size of its own in its texture (kue_set_size: a window's,
// its texture kept larger): laid out at it, its corner's box there
static void test_size(void)
{
    errors = 0;
    kue_app * const app = kue_create("assets/ui/size.jsx", 0);
    static const char source[] =
        "import { mount } from 'kui';\n"
        "mount(<box style={{ width: 'grow', height: 'grow', justifyContent: 'end', alignItems: 'end' }}>"
        "<box style={{ width: 8, height: 8, background: '#00ff00' }} /></box>);\n";
    kue_set_file(app, "assets/ui/size.jsx", source, sizeof(source) - 1u);
    double t = 0.0;
    draw(app, t);
    draw(app, t += 0.016);
    TEST_ASSERT_EQUAL_HEX32(0x00ff00ffu, pixel(W - 4u, H - 4u));
    kue_set_size(app, 32u, 24u);
    draw(app, t += 0.016);
    TEST_ASSERT_EQUAL_HEX32(0x00ff00ffu, pixel(28u, 20u));
    // (0: all of it again)
    kue_set_size(app, 0u, 0u);
    draw(app, t += 0.016);
    TEST_ASSERT_EQUAL_HEX32(0u, pixel(28u, 20u));
    TEST_ASSERT_EQUAL_HEX32(0x00ff00ffu, pixel(W - 4u, H - 4u));
    TEST_ASSERT_EQUAL_INT(0, errors);
    kue_destroy(app);
    kue_collect();
}

// the keys an app takes (kue_takes_key: the rest its engine's, Cmd+Q):
// the shortcuts it asks for; a text field focused, its typing and edits,
// not the engine's menus
static void test_keys(void)
{
    errors = 0;
    kue_app * const app = kue_create("assets/ui/keys.jsx", 0);
    static const char source[] =
        "import { mount, pressed } from 'kui';\n"
        "function App() {\n"
        "  pressed('mod+z');\n"
        "  return <box><input id='name' style={{ width: 40, height: 16 }} /></box>;\n"
        "}\n"
        "mount(<App />);\n";
    kue_set_file(app, "assets/ui/keys.jsx", source, sizeof(source) - 1u);
    double t = 0.0;
    draw(app, t);
    draw(app, t += 0.016);
    // (Cmd: 8; Ctrl: 2)
    TEST_ASSERT_EQUAL_INT(1, kue_takes_key(app, KUI_KEY_Z, 8u));
    TEST_ASSERT_EQUAL_INT(1, kue_takes_key(app, KUI_KEY_Z, 2u));
    TEST_ASSERT_EQUAL_INT(0, kue_takes_key(app, 'Q', 8u));
    TEST_ASSERT_EQUAL_INT(0, kue_takes_key(app, 'P', 8u));
    TEST_ASSERT_EQUAL_INT(0, kue_takes_key(app, 'B', 0u));
    // the input clicked: its typing, its copy, still not Cmd+Q
    kue_pointer(app, 10.0f, 8.0f, 1u);
    kue_pointer(app, 10.0f, 8.0f, 0u);
    draw(app, t += 0.016);
    draw(app, t += 0.016);
    TEST_ASSERT_EQUAL_INT(1, kue_takes_key(app, 'B', 0u));
    TEST_ASSERT_EQUAL_INT(1, kue_takes_key(app, KUI_KEY_C, 8u));
    TEST_ASSERT_EQUAL_INT(1, kue_takes_key(app, KUI_KEY_LEFT, 8u));
    TEST_ASSERT_EQUAL_INT(0, kue_takes_key(app, 'Q', 8u));
    TEST_ASSERT_EQUAL_INT(0, errors);
    kue_destroy(app);
    kue_collect();
}

// a plane through a camera (kue_set_projection): laid out at its own size,
// drawn through the homography (a third its size, moved; then leaning back,
// its far edge smaller), the pointer mapped back onto it
static void test_projection(void)
{
    errors = 0;
    kue_app * const app = kue_create("assets/ui/plane.jsx", 0);
    static const char source[] =
        "import { mount } from 'kui';\n"
        "mount(<box style={{ width: 'grow', height: 'grow', background: '#ff0000', cursor: 'pointer' }} />);\n";
    kue_set_file(app, "assets/ui/plane.jsx", source, sizeof(source) - 1u);
    const float h[9] = { 0.3f, 0.0f, 10.0f, 0.0f, 0.3f, 10.0f, 0.0f, 0.0f, 1.0f };
    kue_set_projection(app, h, 100u, 100u);
    double t = 0.0;
    draw(app, t);
    draw(app, t += 0.016);
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, pixel(20u, 20u));
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, pixel(38u, 38u));
    TEST_ASSERT_EQUAL_HEX32(0u, pixel(45u, 20u));
    // (over it: its; past it: not)
    kue_pointer(app, 20.0f, 20.0f, 0u);
    draw(app, t += 0.016);
    TEST_ASSERT_EQUAL_INT(1, kue_wants_pointer(app));
    kue_pointer(app, 45.0f, 20.0f, 0u);
    draw(app, t += 0.016);
    TEST_ASSERT_EQUAL_INT(0, kue_wants_pointer(app));
    // leaning back: (x, y) to (x, y) / (1 + y / 100), its bottom edge half
    // as wide as its top
    const float lean[9] = { 0.6f, 0.0f, 2.0f, 0.0f, 0.6f, 2.0f, 0.0f, 0.01f, 1.0f };
    kue_set_projection(app, lean, 100u, 100u);
    draw(app, t += 0.016);
    // (its bottom corners at x 32 and y 32: near its top's right, empty below)
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, pixel(55u, 4u));
    TEST_ASSERT_EQUAL_HEX32(0u, pixel(40u, 30u));
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, pixel(20u, 30u));
    // rounded (30 px corners) and leaning back: its corners cut where they
    // are in perspective (paths, not blurs drawn by an affine part)
    static const char rounded[] =
        "import { mount } from 'kui';\n"
        "mount(<box style={{ width: 'grow', height: 'grow', background: '#ff0000', borderRadius: 30 }} />);\n";
    kue_set_file(app, "assets/ui/plane.jsx", rounded, sizeof(rounded) - 1u);
    draw(app, t += 0.016);
    draw(app, t += 0.016);
    // (its bottom right: (95, 95) past its corner's curve, at (30, 30);
    // (85, 85) in it, at (28, 28); its top left's (2, 2) past, at (3, 3))
    TEST_ASSERT_EQUAL_HEX32(0u, pixel(30u, 30u));
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, pixel(28u, 28u));
    TEST_ASSERT_EQUAL_HEX32(0u, pixel(3u, 3u));
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, pixel(20u, 20u));
    kue_set_projection(app, NULL, 0u, 0u);
    TEST_ASSERT_EQUAL_INT(0, errors);
    kue_destroy(app);
    kue_collect();
}

// a sprite set of a compressed texture (BC1: Unity's on a Mac), drawn from
// it in place: 8 x 8, its blocks red above, green below
static void test_compressed_sprites(void)
{
    errors = 0;
    koi_set_context(engine);
    if (koi_format_supported(KOI_FORMAT_BC1_RGBA_UNORM) != KOI_SUCCESS)
    {
        printf("engine_tests: no BC1 here, skipped\n");
        return;
    }
    // (BC1: two 565 colours, both red or both green, every texel colour 0)
    static const unsigned char blocks[4][8] = {
        { 0x00, 0xf8, 0x00, 0xf8, 0, 0, 0, 0 }, { 0x00, 0xf8, 0x00, 0xf8, 0, 0, 0, 0 },
        { 0xe0, 0x07, 0xe0, 0x07, 0, 0, 0, 0 }, { 0xe0, 0x07, 0xe0, 0x07, 0, 0, 0, 0 },
    };
    native_texture packed;
    TEST_ASSERT_EQUAL_INT(KOI_SUCCESS, native_create(&packed, native_bc1, 8u, 8u));
    koi_texture * t = NULL;
    TEST_ASSERT_EQUAL_INT(KOI_SUCCESS, native_wrap(&packed, native_bc1, &t));
    TEST_ASSERT_EQUAL_INT(KOI_FORMAT_BC1_RGBA_UNORM, koi_texture_get_desc(t).format);
    TEST_ASSERT_EQUAL_INT(KOI_SUCCESS, koi_texture_write(t, 0u, 0u, blocks, 0u));
    koi_texture_destroy(t);
    TEST_ASSERT_EQUAL_INT(KOI_SUCCESS, koi_device_synchronize());

    kue_app * const app = kue_create("assets/ui/packed.jsx", 0);
    static const char source[] =
        "import { mount, addRules } from 'kui';\n"
        "addRules('.top { width: 16px; height: 8px; background-image: sprite(art.packed, top); }"
        " .bottom { width: 16px; height: 8px; background-image: sprite(art.packed, bottom); }');\n"
        "mount(<box style={{ flexDirection: 'column', padding: 4 }}><box class='top' /><box class='bottom' /></box>);\n";
    kue_set_file(app, "assets/ui/packed.jsx", source, sizeof(source) - 1u);
    void * texture = native_handle(&packed);
    kue_set_sprites(app, "art.packed", "top: 0 0 8 4; bottom: 0 4 8 4;", &texture, 1u, KUE_SPRITES_NEAREST);
    draw(app, 0.0);
    draw(app, 0.016);
    TEST_ASSERT_EQUAL_HEX32(0xff0000ffu, pixel(10u, 6u));
    TEST_ASSERT_EQUAL_HEX32(0x00ff00ffu, pixel(10u, 14u));
    TEST_ASSERT_EQUAL_INT(0, errors);
    kue_destroy(app);
    kue_collect();
    koi_set_context(engine);
    native_destroy(&packed);
}

static void test_errors(void)
{
    errors = 0;
    kue_app * const app = kue_create("tests/assets/engine/missing.jsx", 0);
    draw(app, 0.0);
    char error[256];
    TEST_ASSERT_TRUE(kue_error(app, error, sizeof(error)) > 0u);
    TEST_ASSERT_NOT_NULL(strstr(error, "missing.jsx"));
    TEST_ASSERT_TRUE(errors > 0);
    kue_destroy(app);
    kue_collect();
}

int main(void)
{
    if (engine_start() != KOI_SUCCESS)
    {
        printf("engine_tests: no engine device (%s), skipped\n", koi_get_error_string());
        return 0;
    }
    koi_set_context(engine);
    if (native_create(&native, native_target, W, H) != KOI_SUCCESS || native_wrap(&native, native_target, &target) != KOI_SUCCESS)
    {
        printf("engine_tests: no texture (%s)\n", koi_get_error_string());
        return 1;
    }
    size_t ttf_n = 0u;
    char * const ttf = read_all("tests/assets/fonts/open-sans/OpenSans[wdth,wght].ttf", &ttf_n);
    kue_configure(256u, 256u, ttf, ttf_n, "Open Sans");
    free(ttf);
    kue_set_log(on_log, NULL);
    engine_give_device();

    UNITY_BEGIN();
    RUN_TEST(test_draw);
    RUN_TEST(test_layout_hosts);
    RUN_TEST(test_files);
    RUN_TEST(test_sprites);
    RUN_TEST(test_compressed_sprites);
    RUN_TEST(test_fills);
    RUN_TEST(test_size);
    RUN_TEST(test_keys);
    RUN_TEST(test_projection);
    RUN_TEST(test_errors);
    const int failed = UNITY_END();
    kue_shutdown();
    koi_set_context(engine);
    koi_texture_destroy(target);
    native_destroy(&native);
    koi_context_destroy(engine);
    return failed;
}
