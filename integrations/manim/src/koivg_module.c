// _koivg: koivg for Python, as Manim's backends use it (koivg_manim). A
// Renderer draws frames of paths into a target it owns (headless, on the
// GPU through koi, or on the CPU) and reads each back into a buffer: RGBA8,
// premultiplied, rows top to bottom, as Manim's pixel arrays (Cairo's) are.
//
//   r = Renderer(width, height, backend="gpu")    # or "cpu"
//   r.begin((r, g, b, a), background=None)        # a frame: cleared, then
//                                                 # an RGBA8 image drawn
//   r.set_transform(a, b, c, d, e, f)             # user units -> pixels
//   r.draw(points, splits, ops, layout=0)         # a path, drawn by ops
//   r.draw_rects(rects, colors)                   # pixel squares
//   i = r.image(pixels)                           # an image to draw
//   r.draw_image(i, a, b, c, d, e, f, smooth)     # drawn, placed
//   r.draw_image_quad(i, corners, smooth)         # drawn onto a quadrilateral
//   r.free_image(i)
//   r.end(out)                                    # read back into out
//
// points: float64, (n, 2) or (n, 3) (z ignored), as Manim keeps them: each
// cubic segment four points (its start, its two controls, its end; the next
// segment's start its end again). splits: int64 (k, 2), a subpath's first
// point and its end (exclusive); or None, for Manim's: a subpath ends where a
// segment's end isn't (within the tolerance) the next one's start. With
// layout 1 (ManimGL's), points are quadratic segments sharing their ends
// (start, control, end, control, end, ...), and splits are needed. A subpath whose last point is its first
// (Manim's test: within atol + rtol * |b|) is closed.
//
// ops, in order: ("fill", paint) or ("stroke", width, join, cap, paint), or
// ("stroke_each", width, join, cap, colors): each segment stroked alone, its
// color from its start's to its end's (colors float64 (n, 4), a point each;
// layout 1).
// join: 0 bevel, 1 miter, 2 round; cap: 0 butt, 1 square, 2 round. paint:
// (r, g, b, a), or ("linear", x0, y0, x1, y1, stops), stops float64 (m, 4)
// colors evenly spaced from (x0, y0) to (x1, y1), in user units. Colors are
// as Cairo takes them (sRGB values, straight alpha), and blend as Cairo
// blends them (as they are: the target holds them unconverted).
//
// begin's background is an RGBA8 image (premultiplied, as Manim's pixel
// arrays are), drawn over the clear; with a key, it's uploaded only when the
// key changes (Manim draws each frame of an animation over the same image).
// rects: float64 (k, 4), x0 y0 x1 y1 in pixels (no transform); colors:
// float64 (k, 4). An image is RGBA8 (straight alpha, as PIL's), height x
// width x 4, its pixels placed by the transform a..f (image pixels to the
// target's), sampled smoothly or (smooth false) nearest; or onto a
// quadrilateral (in perspective), corners (x, y) where its pixels (0, 0),
// (w, 0), (0, h) and (w, h) land.

#define PY_SSIZE_T_CLEAN
#include <Python.h>

#define KOIVG_IMPLEMENTATION
#define MEMS_IMPLEMENTATION
#define HWDS_IMPLEMENTATION
#define HWRP_IMPLEMENTATION
#define WINDZ_IMPLEMENTATION
#define SCRIPZ_IMPLEMENTATION
#define KB_TEXT_SHAPE_IMPLEMENTATION
#define HWOTF_IMPLEMENTATION
#include "koivg.h"

#include <math.h>
#include <string.h>

// koi's context: made by the first GPU renderer, kept for the process
static koi_context * koivg_py_context;

typedef struct
{
    PyObject_HEAD
    kvg_api * api;
    int width;
    int height;
    int cpu;
    kvg_transform transform;
    // the frame's background image: a texture (GPU) or the pixels (CPU; and
    // their description, which koivg keeps a pointer to till the frame ends)
    koi_texture * background;
    unsigned char * background_pixels;
    kvg_cpu_texture background_cpu;
    long long background_key;
    int in_frame;
    // Manim's closedness test
    double atol;
    double rtol;
    // images (a handle is the index + 1): a texture (GPU) or the pixels
    // (CPU), premultiplied; each allocated alone, so it stays put while a
    // frame points at it
    struct koivg_image
    {
        koi_texture * texture;
        unsigned char * pixels;
        kvg_cpu_texture cpu;
        int width;
        int height;
    } ** images;
    int images_n;
} Renderer;

static PyObject * koivg_error(const char * what)
{
    const char * const detail = koi_get_error_string();
    PyErr_Format(PyExc_RuntimeError, "koivg: %s%s%s", what, detail != NULL && detail[0] ? ": " : "", detail != NULL ? detail : "");
    return NULL;
}

static int koivg_use(Renderer * const self)
{
    if (self->api == NULL)
    {
        PyErr_SetString(PyExc_RuntimeError, "koivg: the renderer is closed");
        return 0;
    }
    if (!self->cpu) koi_set_context(koivg_py_context);
    kvg_set_api(self->api);
    return 1;
}

static void Renderer_free_api(Renderer * const self)
{
    if (self->api == NULL) return;
    if (!self->cpu) koi_set_context(koivg_py_context);
    kvg_set_api(self->api);
    if (self->background != NULL) koi_texture_destroy(self->background);
    self->background = NULL;
    for (int i = 0; i < self->images_n; i++)
    {
        if (self->images[i]->texture != NULL) koi_texture_destroy(self->images[i]->texture);
        PyMem_Free(self->images[i]->pixels);
        PyMem_Free(self->images[i]);
    }
    PyMem_Free(self->images);
    self->images = NULL;
    self->images_n = 0;
    kvg_set_api(NULL);
    kvg_api_deinit_alloc(self->api, &mems_system_allocator);
    self->api = NULL;
    PyMem_Free(self->background_pixels);
    self->background_pixels = NULL;
}

static void Renderer_dealloc(Renderer * const self)
{
    Renderer_free_api(self);
    Py_TYPE(self)->tp_free((PyObject *)self);
}

static int Renderer_init(Renderer * const self, PyObject * const args, PyObject * const kwargs)
{
    static char * keywords[] = { "width", "height", "backend", NULL };
    int width, height;
    const char * backend = "gpu";
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "ii|s", keywords, &width, &height, &backend)) return -1;
    if (width < 1 || height < 1 || width > 16384 || height > 16384)
    {
        PyErr_SetString(PyExc_ValueError, "koivg: width and height must be 1 to 16384");
        return -1;
    }
    Renderer_free_api(self);
    self->cpu = strcmp(backend, "cpu") == 0;
    if (!self->cpu && strcmp(backend, "gpu") != 0)
    {
        PyErr_SetString(PyExc_ValueError, "koivg: backend must be \"gpu\" or \"cpu\"");
        return -1;
    }
    if (!self->cpu && koivg_py_context == NULL)
    {
        const koi_backend order[] = { KOI_BACKEND_METAL, KOI_BACKEND_VULKAN, KOI_BACKEND_WEBGPU, KOI_BACKEND_NONE };
        if (koi_init(getenv("KOI_BACKEND") != NULL ? NULL : order, &koivg_py_context) != KOI_SUCCESS)
        {
            koivg_error("koi_init failed");
            return -1;
        }
    }
    if (!self->cpu) koi_set_context(koivg_py_context);
    kvg_options options = {
        .max_dimensions = { .x = (kvg_u16)width, .y = (kvg_u16)height },
        .target_format = kvg_target_format_rgba8,
        // every frame whole: drawn again (grown) until it fits
        .overflow_policy = kvg_overflow_policy_rerun,
        .backend = self->cpu ? kvg_backend_cpu : kvg_backend_koi,
        .cpu_frame_capacity = self->cpu ? (kvg_size)256 * 1024 * 1024 : 0,
        .gradients_capacity = 8192,
        .gradient_color_stops_capacity = 1u << 17,
        .gradient_colors_capacity = (kvg_size)16 << 20,
    };
    if (kvg_api_init_alloc(&self->api, &options, &mems_system_allocator) != kvg_ok)
    {
        self->api = NULL;
        koivg_error("kvg_api_init failed");
        return -1;
    }
    self->width = width;
    self->height = height;
    self->transform = (kvg_transform)KVG_IDENTITY;
    self->atol = 1e-6;
    self->rtol = 1e-5;
    self->in_frame = 0;
    self->background_key = -1;
    return 0;
}

// a color as Cairo takes one: each component kept to 0..1 (Manim's 3D
// shading makes some past 1)
static kvg_color koivg_color(const double r, const double g, const double b, const double a)
{
    const double c[4] = { r, g, b, a };
    kvg_color color;
    for (int i = 0; i < 4; i++) color.c[i] = (float)(c[i] < 0.0 ? 0.0 : c[i] > 1.0 ? 1.0 : c[i] == c[i] ? c[i] : 0.0);
    return color;
}

// (r, g, b, a) as a color
static int koivg_color_of(PyObject * const o, kvg_color * const color)
{
    double c[4];
    if (!PyArg_ParseTuple(o, "dddd", &c[0], &c[1], &c[2], &c[3])) return 0;
    *color = koivg_color(c[0], c[1], c[2], c[3]);
    return 1;
}

// a paint set as the scope's fill (stroke: its stroke)
static int koivg_set_paint(PyObject * const paint, const int stroke)
{
    if (!PyTuple_Check(paint) || PyTuple_GET_SIZE(paint) < 1)
    {
        PyErr_SetString(PyExc_TypeError, "koivg: a paint is (r, g, b, a) or (\"linear\", x0, y0, x1, y1, stops)");
        return 0;
    }
    PyObject * const first = PyTuple_GET_ITEM(paint, 0);
    if (!PyUnicode_Check(first))
    {
        kvg_color color;
        if (!koivg_color_of(paint, &color)) return 0;
        return (stroke ? kvg_set_stroke_color(color) : kvg_set_fill_color(color)) == kvg_ok ? 1 : (koivg_error("setting a color failed"), 0);
    }
    const char * kind;
    double x0, y0, x1, y1;
    PyObject * stops_object;
    if (!PyArg_ParseTuple(paint, "sddddO", &kind, &x0, &y0, &x1, &y1, &stops_object)) return 0;
    if (strcmp(kind, "linear") != 0)
    {
        PyErr_Format(PyExc_ValueError, "koivg: no paint kind \"%s\"", kind);
        return 0;
    }
    Py_buffer stops;
    if (PyObject_GetBuffer(stops_object, &stops, PyBUF_C_CONTIGUOUS | PyBUF_FORMAT | PyBUF_ND) != 0) return 0;
    int ok = 0;
    const Py_ssize_t n = stops.len / (Py_ssize_t)(4 * sizeof(double));
    if (stops.format == NULL || strcmp(stops.format, "d") != 0 || stops.len % (Py_ssize_t)(4 * sizeof(double)) != 0 || n < 1)
    {
        PyErr_SetString(PyExc_ValueError, "koivg: stops must be float64, (m, 4)");
    }
    else
    {
        const double * const s = (const double *)stops.buf;
        // (one stop: a solid of its color)
        kvg_color_stop * const list = PyMem_Malloc((size_t)(n > 1 ? n : 2) * sizeof(kvg_color_stop));
        if (list == NULL) PyErr_NoMemory();
        else
        {
            const Py_ssize_t m = n > 1 ? n : 2;
            for (Py_ssize_t i = 0; i < m; i++)
            {
                const double * const rgba = s + 4 * (n > 1 ? i : 0);
                list[i] = (kvg_color_stop){
                    .offset = (float)i / (float)(m - 1),
                    .color = koivg_color(rgba[0], rgba[1], rgba[2], rgba[3]),
                };
            }
            const kvg_linear_gradient gradient = {
                .extend = kvg_extend_pad,
                .stops = { .len = (kvg_u32)m, .stops = list },
                .line = { .p0 = { (float)x0, (float)y0 }, .p1 = { (float)x1, (float)y1 } },
            };
            kvg_result result;
            if (fabs(x1 - x0) < 2.2e-16 && fabs(y1 - y0) < 2.2e-16)
            {
                // a gradient with no length: Cairo's, its stops' average (each
                // span's middle, by its width)
                kvg_color average = { .c = { 0.0f, 0.0f, 0.0f, 0.0f } };
                for (Py_ssize_t i = 0; i + 1 < m; i++)
                {
                    const float span = list[i + 1].offset - list[i].offset;
                    for (int c = 0; c < 4; c++) average.c[c] += 0.5f * span * (list[i].color.c[c] + list[i + 1].color.c[c]);
                }
                result = stroke ? kvg_set_stroke_color(average) : kvg_set_fill_color(average);
            }
            else result = stroke ? kvg_set_stroke_linear_gradient(&gradient) : kvg_set_fill_linear_gradient(&gradient);
            PyMem_Free(list);
            if (result == kvg_ok) ok = 1;
            else koivg_error("setting a gradient failed");
        }
    }
    PyBuffer_Release(&stops);
    return ok;
}

static int koivg_close_enough(const double a, const double b, const double atol, const double rtol)
{
    return fabs(a - b) <= atol + rtol * fabs(b);
}

// the path, from points (stride doubles a point) and splits
static int koivg_path(Renderer * const self, const double * const points, const Py_ssize_t n, const int stride, const long long * const splits, const Py_ssize_t k, const int layout)
{
    if (kvg_begin_path() != kvg_ok) return (koivg_error("kvg_begin_path failed"), 0);
    for (Py_ssize_t s = 0; s < k; s++)
    {
        const long long start = splits[2 * s], end = splits[2 * s + 1];
        if (start < 0 || end > n || end - start < (layout == 1 ? 3 : 4)) continue;
        const double * const p = points + start * stride;
        kvg_move_to((float)p[0], (float)p[1]);
        if (layout == 1)
        {
            for (long long i = start; i + 3 <= end; i += 2)
            {
                const double * const q = points + (i + 1) * stride;
                kvg_quad_to((float)q[0], (float)q[1], (float)q[stride], (float)q[stride + 1]);
            }
        }
        else
        {
            for (long long i = start; i + 4 <= end; i += 4)
            {
                const double * const q = points + (i + 1) * stride;
                kvg_cubic_to((float)q[0], (float)q[1], (float)q[stride], (float)q[stride + 1], (float)q[2 * stride], (float)q[2 * stride + 1]);
            }
        }
        // Manim's: closed when its last point is (nearly) its first
        const double * const last = points + (end - 1) * stride;
        if (koivg_close_enough(p[0], last[0], self->atol, self->rtol) && koivg_close_enough(p[1], last[1], self->atol, self->rtol)) kvg_close();
    }
    return kvg_end_path() == kvg_ok ? 1 : (koivg_error("kvg_end_path failed"), 0);
}

// Manim's subpaths (get_subpath_split_indices_from_points, in x and y): a
// split where a segment's end isn't close to the next's start (NaN never
// is; infinities are when they're the same). splits: room for n / 4 + 1.
static Py_ssize_t koivg_splits(const Renderer * const self, const double * const points, const Py_ssize_t n, const int stride, long long * const splits)
{
    if (n < 4) return 0;
    Py_ssize_t k = 0;
    long long first = 0;
    for (Py_ssize_t i = 4; i < n; i += 4)
    {
        const double * const end = points + (i - 1) * stride;
        const double * const start = points + i * stride;
        int close = 1;
        for (int c = 0; c < 2; c++)
        {
            const double e = end[c], s = start[c];
            close = close && (fabs(e - s) <= self->atol + self->rtol * fabs(s) || e == s);
        }
        if (close) continue;
        splits[2 * k] = first;
        splits[2 * k + 1] = i;
        k++;
        first = i;
    }
    splits[2 * k] = first;
    splits[2 * k + 1] = n;
    return k + 1;
}

static PyObject * Renderer_begin(Renderer * const self, PyObject * const args, PyObject * const kwargs)
{
    static char * keywords[] = { "clear", "background", "key", NULL };
    PyObject * clear_object = NULL;
    PyObject * background_object = Py_None;
    PyObject * key_object = Py_None;
    if (!PyArg_ParseTupleAndKeywords(args, kwargs, "|OOO", keywords, &clear_object, &background_object, &key_object)) return NULL;
    long long key = -1;
    if (key_object != Py_None && (key = PyLong_AsLongLong(key_object)) == -1 && PyErr_Occurred()) return NULL;
    if (!koivg_use(self)) return NULL;
    kvg_color clear = { .c = { 0.0f, 0.0f, 0.0f, 0.0f } };
    if (clear_object != NULL && clear_object != Py_None && !koivg_color_of(clear_object, &clear)) return NULL;
    if (self->in_frame)
    {
        PyErr_SetString(PyExc_RuntimeError, "koivg: begin while a frame is open");
        return NULL;
    }
    if (kvg_begin_frame() != kvg_ok) return koivg_error("kvg_begin_frame failed");
    self->in_frame = 1;
    kvg_set_viewport(0u, 0u, (kvg_u32)self->width, (kvg_u32)self->height);
    if (kvg_clear_viewport(clear) != kvg_ok) return koivg_error("clearing failed");
    if (background_object == Py_None) Py_RETURN_NONE;

    // the background: drawn over the clear, pixel for pixel
    Py_buffer image;
    if (PyObject_GetBuffer(background_object, &image, PyBUF_C_CONTIGUOUS) != 0) return NULL;
    const size_t bytes = (size_t)self->width * (size_t)self->height * 4u;
    if ((size_t)image.len != bytes)
    {
        PyBuffer_Release(&image);
        PyErr_SetString(PyExc_ValueError, "koivg: the background must be height x width x 4 bytes");
        return NULL;
    }
    int ok = 1;
    // (the same key: uploaded already)
    const int upload = key < 0 || key != self->background_key;
    self->background_key = -1;
    kvg_texture texture = {
        .extend_x = kvg_extend_pad, .extend_y = kvg_extend_pad, .quality = kvg_quality_low,
    };
    if (self->cpu)
    {
        if (self->background_pixels == NULL) self->background_pixels = PyMem_Malloc(bytes);
        if (self->background_pixels == NULL) ok = (PyErr_NoMemory(), 0);
        else
        {
            // (kept, and described in self: both must outlive the frame)
            if (upload) memcpy(self->background_pixels, image.buf, bytes);
            self->background_cpu = (kvg_cpu_texture){
                .pixels = self->background_pixels, .format = kvg_pixel_format_rgba8,
                .width = (kvg_u32)self->width, .height = (kvg_u32)self->height, .layers = 1,
                .stride = (kvg_size)self->width * 4u, .layer_stride = bytes,
            };
            texture.cpu = &self->background_cpu;
        }
    }
    else
    {
        if (self->background == NULL && koi_texture_create(
            koi_texture_desc(.format = KOI_FORMAT_RGBA8_UNORM, .width = (uint32_t)self->width, .height = (uint32_t)self->height, .usage = KOI_TEXTURE_USAGE_SAMPLED),
            &self->background
        ) != KOI_SUCCESS) ok = (koivg_error("making the background texture failed"), 0);
        else if (upload && koi_texture_write(self->background, 0, 0, image.buf, 0) != KOI_SUCCESS) ok = (koivg_error("uploading the background failed"), 0);
        texture.texture = self->background;
    }
    PyBuffer_Release(&image);
    if (!ok) return NULL;
    self->background_key = key;
    kvg_push_scope();
    const kvg_stroke none = { .width = 0.0f };
    kvg_set_stroke(&none);
    kvg_set_fill(kvg_fill_non_zero);
    const kvg_result set = kvg_set_fill_texture(&texture);
    const kvg_result drawn = set == kvg_ok ? kvg_draw_rect(0.0f, 0.0f, (float)self->width, (float)self->height) : set;
    kvg_pop_scope();
    if (drawn != kvg_ok) return koivg_error("drawing the background failed");
    Py_RETURN_NONE;
}

static PyObject * Renderer_set_transform(Renderer * const self, PyObject * const args)
{
    double c[6];
    if (!PyArg_ParseTuple(args, "dddddd", &c[0], &c[1], &c[2], &c[3], &c[4], &c[5])) return NULL;
    self->transform = (kvg_transform){ .c = { (float)c[0], (float)c[1], (float)c[2], (float)c[3], (float)c[4], (float)c[5] } };
    Py_RETURN_NONE;
}

static PyObject * Renderer_set_closed_tolerance(Renderer * const self, PyObject * const args)
{
    if (!PyArg_ParseTuple(args, "dd", &self->atol, &self->rtol)) return NULL;
    Py_RETURN_NONE;
}

// each quadratic segment (layout 1) stroked alone, its color its ends'
static int koivg_stroke_each(const double * const points, const Py_ssize_t n, const int stride, const long long * const splits, const Py_ssize_t k, const double * const colors)
{
    for (Py_ssize_t s = 0; s < k; s++)
    {
        const long long start = splits[2 * s], end = splits[2 * s + 1];
        if (start < 0 || end > n) continue;
        for (long long i = start; i + 3 <= end; i += 2)
        {
            const double * const a = points + i * stride;
            const double * const c = points + (i + 1) * stride;
            const double * const b = points + (i + 2) * stride;
            const double * const ca = colors + 4 * i;
            const double * const cb = colors + 4 * (i + 2);
            kvg_color_stop stops[2] = {
                { .offset = 0.0f, .color = koivg_color(ca[0], ca[1], ca[2], ca[3]) },
                { .offset = 1.0f, .color = koivg_color(cb[0], cb[1], cb[2], cb[3]) },
            };
            const kvg_bool same = memcmp(ca, cb, 4 * sizeof(double)) == 0 || (a[0] == b[0] && a[1] == b[1]);
            const kvg_linear_gradient gradient = {
                .extend = kvg_extend_pad,
                .stops = { .len = 2, .stops = stops },
                .line = { .p0 = { (float)a[0], (float)a[1] }, .p1 = { (float)b[0], (float)b[1] } },
            };
            if ((same ? kvg_set_stroke_color(stops[0].color) : kvg_set_stroke_linear_gradient(&gradient)) != kvg_ok) return 0;
            if (kvg_begin_path() != kvg_ok) return 0;
            kvg_move_to((float)a[0], (float)a[1]);
            kvg_quad_to((float)c[0], (float)c[1], (float)b[0], (float)b[1]);
            if (kvg_end_path() != kvg_ok) return 0;
        }
    }
    return 1;
}

static PyObject * Renderer_draw(Renderer * const self, PyObject * const args)
{
    PyObject * points_object;
    PyObject * splits_object;
    PyObject * ops;
    int layout = 0;
    if (!PyArg_ParseTuple(args, "OOO|i", &points_object, &splits_object, &ops, &layout)) return NULL;
    if (layout != 0 && layout != 1)
    {
        PyErr_SetString(PyExc_ValueError, "koivg: layout is 0 (Manim's cubics) or 1 (ManimGL's quadratics)");
        return NULL;
    }
    if (layout == 1 && splits_object == Py_None)
    {
        PyErr_SetString(PyExc_ValueError, "koivg: ManimGL's quadratics need their splits");
        return NULL;
    }
    if (!koivg_use(self)) return NULL;
    if (!self->in_frame)
    {
        PyErr_SetString(PyExc_RuntimeError, "koivg: draw outside a frame (begin first)");
        return NULL;
    }
    PyObject * const op_list = PySequence_Fast(ops, "koivg: ops must be a sequence");
    if (op_list == NULL) return NULL;
    Py_buffer points, splits;
    const int computed = splits_object == Py_None;
    if (PyObject_GetBuffer(points_object, &points, PyBUF_C_CONTIGUOUS | PyBUF_FORMAT | PyBUF_ND) != 0)
    {
        Py_DECREF(op_list);
        return NULL;
    }
    if (!computed && PyObject_GetBuffer(splits_object, &splits, PyBUF_C_CONTIGUOUS | PyBUF_FORMAT | PyBUF_ND) != 0)
    {
        PyBuffer_Release(&points);
        Py_DECREF(op_list);
        return NULL;
    }
    PyObject * result = NULL;
    long long * found = NULL;
    const int stride = points.ndim == 2 ? (int)points.shape[1] : 2;
    if (points.format == NULL || strcmp(points.format, "d") != 0 || (stride != 2 && stride != 3))
    {
        PyErr_SetString(PyExc_ValueError, "koivg: points must be float64, (n, 2) or (n, 3)");
    }
    else if (!computed && (splits.format == NULL || (strcmp(splits.format, "q") != 0 && strcmp(splits.format, "l") != 0) || splits.itemsize != 8 || splits.len % 16 != 0))
    {
        PyErr_SetString(PyExc_ValueError, "koivg: splits must be int64, (k, 2)");
    }
    else if (computed && (found = PyMem_Malloc(((size_t)(points.len / (Py_ssize_t)(stride * sizeof(double))) / 4u + 1u) * 2u * sizeof(long long))) == NULL)
    {
        PyErr_NoMemory();
    }
    else
    {
        const Py_ssize_t n = points.len / (Py_ssize_t)(stride * sizeof(double));
        const Py_ssize_t k = computed ? koivg_splits(self, (const double *)points.buf, n, stride, found) : splits.len / 16;
        const long long * const split_list = computed ? found : (const long long *)splits.buf;
        int ok = 1;
        kvg_push_scope();
        kvg_set_transform(&self->transform);
        for (Py_ssize_t i = 0; ok && i < PySequence_Fast_GET_SIZE(op_list); i++)
        {
            PyObject * const op = PySequence_Fast_GET_ITEM(op_list, i);
            const char * kind;
            if (!PyTuple_Check(op) || PyTuple_GET_SIZE(op) < 2 || (kind = PyUnicode_AsUTF8(PyTuple_GET_ITEM(op, 0))) == NULL)
            {
                if (!PyErr_Occurred()) PyErr_SetString(PyExc_TypeError, "koivg: an op is (\"fill\", paint) or (\"stroke\", width, join, cap, paint)");
                ok = 0;
                break;
            }
            if (strcmp(kind, "fill") == 0)
            {
                const kvg_stroke none = { .width = 0.0f };
                kvg_set_stroke(&none);
                kvg_set_fill(kvg_fill_non_zero);
                ok = koivg_set_paint(PyTuple_GET_ITEM(op, 1), 0) && koivg_path(self, (const double *)points.buf, n, stride, split_list, k, layout);
            }
            else if (strcmp(kind, "stroke") == 0)
            {
                const char * unused;
                double width;
                int join, cap;
                PyObject * paint;
                if (!PyArg_ParseTuple(op, "sdiiO", &unused, &width, &join, &cap, &paint))
                {
                    ok = 0;
                    break;
                }
                const kvg_stroke stroke = {
                    .width = (float)width,
                    .join = join == 2 ? kvg_join_round : join == 0 ? kvg_join_bevel : kvg_join_miter,
                    // Cairo's default
                    .miter_limit = 10.0f,
                    .start_cap = cap == 2 ? kvg_cap_round : cap == 1 ? kvg_cap_square : kvg_cap_butt,
                    .end_cap = cap == 2 ? kvg_cap_round : cap == 1 ? kvg_cap_square : kvg_cap_butt,
                };
                kvg_set_fill(kvg_fill_none);
                kvg_set_stroke(&stroke);
                ok = koivg_set_paint(paint, 1) && koivg_path(self, (const double *)points.buf, n, stride, split_list, k, layout);
            }
            else if (strcmp(kind, "stroke_each") == 0)
            {
                const char * unused;
                double width;
                int join, cap;
                PyObject * colors_object;
                if (layout != 1 || !PyArg_ParseTuple(op, "sdiiO", &unused, &width, &join, &cap, &colors_object))
                {
                    if (!PyErr_Occurred()) PyErr_SetString(PyExc_ValueError, "koivg: stroke_each is for layout 1");
                    ok = 0;
                    break;
                }
                Py_buffer colors;
                if (PyObject_GetBuffer(colors_object, &colors, PyBUF_C_CONTIGUOUS | PyBUF_FORMAT) != 0)
                {
                    ok = 0;
                    break;
                }
                if (colors.format == NULL || strcmp(colors.format, "d") != 0 || colors.len != (Py_ssize_t)(n * 4 * sizeof(double)))
                {
                    PyErr_SetString(PyExc_ValueError, "koivg: stroke_each's colors must be float64, (n, 4): a point each");
                    ok = 0;
                }
                else
                {
                    const kvg_stroke stroke = {
                        .width = (float)width,
                        .join = join == 2 ? kvg_join_round : join == 0 ? kvg_join_bevel : kvg_join_miter,
                        .miter_limit = 10.0f,
                        .start_cap = cap == 2 ? kvg_cap_round : cap == 1 ? kvg_cap_square : kvg_cap_butt,
                        .end_cap = cap == 2 ? kvg_cap_round : cap == 1 ? kvg_cap_square : kvg_cap_butt,
                    };
                    kvg_set_fill(kvg_fill_none);
                    kvg_set_stroke(&stroke);
                    ok = koivg_stroke_each((const double *)points.buf, n, stride, split_list, k, (const double *)colors.buf);
                    if (!ok) koivg_error("stroking segments failed");
                }
                PyBuffer_Release(&colors);
            }
            else
            {
                PyErr_Format(PyExc_ValueError, "koivg: no op \"%s\"", kind);
                ok = 0;
            }
        }
        kvg_pop_scope();
        if (ok) result = Py_NewRef(Py_None);
    }
    PyBuffer_Release(&points);
    if (!computed) PyBuffer_Release(&splits);
    PyMem_Free(found);
    Py_DECREF(op_list);
    return result;
}

static int koivg_in_frame(Renderer * const self)
{
    if (!koivg_use(self)) return 0;
    if (!self->in_frame)
    {
        PyErr_SetString(PyExc_RuntimeError, "koivg: drawing outside a frame (begin first)");
        return 0;
    }
    return 1;
}

static PyObject * Renderer_draw_rects(Renderer * const self, PyObject * const args)
{
    PyObject * rects_object;
    PyObject * colors_object;
    if (!PyArg_ParseTuple(args, "OO", &rects_object, &colors_object)) return NULL;
    if (!koivg_in_frame(self)) return NULL;
    Py_buffer rects, colors;
    if (PyObject_GetBuffer(rects_object, &rects, PyBUF_C_CONTIGUOUS | PyBUF_FORMAT) != 0) return NULL;
    if (PyObject_GetBuffer(colors_object, &colors, PyBUF_C_CONTIGUOUS | PyBUF_FORMAT) != 0)
    {
        PyBuffer_Release(&rects);
        return NULL;
    }
    PyObject * result = NULL;
    const Py_ssize_t n = rects.len / (Py_ssize_t)(4 * sizeof(double));
    if (rects.format == NULL || strcmp(rects.format, "d") != 0 || colors.format == NULL || strcmp(colors.format, "d") != 0 ||
        rects.len % (Py_ssize_t)(4 * sizeof(double)) != 0 || colors.len != rects.len)
    {
        PyErr_SetString(PyExc_ValueError, "koivg: rects and colors must be float64, (k, 4) each");
    }
    else
    {
        const double * const r = (const double *)rects.buf;
        const double * const c = (const double *)colors.buf;
        kvg_push_scope();
        const kvg_stroke none = { .width = 0.0f };
        kvg_set_stroke(&none);
        kvg_set_fill(kvg_fill_non_zero);
        kvg_result drawn = kvg_ok;
        for (Py_ssize_t i = 0; i < n && drawn == kvg_ok; i++)
        {
            const double * const q = r + 4 * i;
            const double * const rgba = c + 4 * i;
            drawn = kvg_set_fill_color(koivg_color(rgba[0], rgba[1], rgba[2], rgba[3]));
            if (drawn == kvg_ok) drawn = kvg_draw_rect((float)q[0], (float)q[1], (float)(q[2] - q[0]), (float)(q[3] - q[1]));
        }
        kvg_pop_scope();
        if (drawn == kvg_ok) result = Py_NewRef(Py_None);
        else koivg_error("drawing rects failed");
    }
    PyBuffer_Release(&rects);
    PyBuffer_Release(&colors);
    return result;
}

static PyObject * Renderer_image(Renderer * const self, PyObject * const args)
{
    PyObject * pixels_object;
    if (!PyArg_ParseTuple(args, "O", &pixels_object)) return NULL;
    if (!koivg_use(self)) return NULL;
    Py_buffer pixels;
    if (PyObject_GetBuffer(pixels_object, &pixels, PyBUF_C_CONTIGUOUS | PyBUF_ND) != 0) return NULL;
    if (pixels.ndim != 3 || pixels.shape[2] != 4 || pixels.itemsize != 1 || pixels.shape[0] < 1 || pixels.shape[1] < 1 ||
        pixels.shape[0] > 16384 || pixels.shape[1] > 16384)
    {
        PyBuffer_Release(&pixels);
        PyErr_SetString(PyExc_ValueError, "koivg: an image is uint8, height x width x 4");
        return NULL;
    }
    const int height = (int)pixels.shape[0], width = (int)pixels.shape[1];
    const size_t bytes = (size_t)width * (size_t)height * 4u;
    // premultiplied, as koivg samples textures
    unsigned char * const copy = PyMem_Malloc(bytes);
    if (copy == NULL)
    {
        PyBuffer_Release(&pixels);
        return PyErr_NoMemory();
    }
    const unsigned char * const src = (const unsigned char *)pixels.buf;
    for (size_t i = 0; i < bytes; i += 4)
    {
        const unsigned a = src[i + 3];
        copy[i] = (unsigned char)((src[i] * a + 127u) / 255u);
        copy[i + 1] = (unsigned char)((src[i + 1] * a + 127u) / 255u);
        copy[i + 2] = (unsigned char)((src[i + 2] * a + 127u) / 255u);
        copy[i + 3] = (unsigned char)a;
    }
    PyBuffer_Release(&pixels);
    int slot = -1;
    for (int i = 0; i < self->images_n; i++)
    {
        if (self->images[i]->width == 0)
        {
            slot = i;
            break;
        }
    }
    if (slot < 0)
    {
        struct koivg_image ** const grown = PyMem_Realloc(self->images, (size_t)(self->images_n + 1) * sizeof(*grown));
        struct koivg_image * const made = PyMem_Calloc(1, sizeof(*made));
        if (grown != NULL) self->images = grown;
        if (grown == NULL || made == NULL)
        {
            PyMem_Free(made);
            PyMem_Free(copy);
            return PyErr_NoMemory();
        }
        self->images[self->images_n] = made;
        slot = self->images_n++;
    }
    struct koivg_image * const image = self->images[slot];
    *image = (struct koivg_image){ .width = width, .height = height };
    if (self->cpu)
    {
        image->pixels = copy;
        image->cpu = (kvg_cpu_texture){
            .pixels = copy, .format = kvg_pixel_format_rgba8,
            .width = (kvg_u32)width, .height = (kvg_u32)height, .layers = 1,
            .stride = (kvg_size)width * 4u, .layer_stride = bytes,
        };
    }
    else
    {
        const int made = koi_texture_create(
            koi_texture_desc(.format = KOI_FORMAT_RGBA8_UNORM, .width = (uint32_t)width, .height = (uint32_t)height, .usage = KOI_TEXTURE_USAGE_SAMPLED),
            &image->texture
        ) == KOI_SUCCESS && koi_texture_write(image->texture, 0, 0, copy, 0) == KOI_SUCCESS;
        PyMem_Free(copy);
        if (!made)
        {
            if (image->texture != NULL) koi_texture_destroy(image->texture);
            *image = (struct koivg_image){0};
            return koivg_error("uploading an image failed");
        }
    }
    return PyLong_FromLong(slot + 1);
}

static struct koivg_image * koivg_image_of(Renderer * const self, const int handle)
{
    if (handle < 1 || handle > self->images_n || self->images[handle - 1]->width == 0)
    {
        PyErr_SetString(PyExc_ValueError, "koivg: no such image");
        return NULL;
    }
    return self->images[handle - 1];
}

static PyObject * Renderer_free_image(Renderer * const self, PyObject * const args)
{
    int handle;
    if (!PyArg_ParseTuple(args, "i", &handle)) return NULL;
    if (!koivg_use(self)) return NULL;
    struct koivg_image * const image = koivg_image_of(self, handle);
    if (image == NULL) return NULL;
    if (self->in_frame)
    {
        PyErr_SetString(PyExc_RuntimeError, "koivg: an image freed during a frame (it may be drawn in it)");
        return NULL;
    }
    if (image->texture != NULL) koi_texture_destroy(image->texture);
    PyMem_Free(image->pixels);
    *image = (struct koivg_image){0};
    Py_RETURN_NONE;
}

static PyObject * Renderer_draw_image(Renderer * const self, PyObject * const args)
{
    int handle, smooth;
    double m[6];
    if (!PyArg_ParseTuple(args, "iddddddp", &handle, &m[0], &m[1], &m[2], &m[3], &m[4], &m[5], &smooth)) return NULL;
    if (!koivg_in_frame(self)) return NULL;
    struct koivg_image * const image = koivg_image_of(self, handle);
    if (image == NULL) return NULL;
    kvg_texture texture = {
        .extend_x = kvg_extend_pad, .extend_y = kvg_extend_pad,
        .quality = smooth ? kvg_quality_high : kvg_quality_low,
    };
    // (the image's description: koivg keeps the pointer till the frame ends)
    if (self->cpu) texture.cpu = &image->cpu;
    else texture.texture = image->texture;
    // in the image's pixels, placed by m
    const kvg_transform place = { .c = { (float)m[0], (float)m[1], (float)m[2], (float)m[3], (float)m[4], (float)m[5] } };
    kvg_push_scope();
    kvg_set_transform(&place);
    const kvg_stroke none = { .width = 0.0f };
    kvg_set_stroke(&none);
    kvg_set_fill(kvg_fill_non_zero);
    kvg_result drawn = kvg_set_fill_texture(&texture);
    if (drawn == kvg_ok) drawn = kvg_draw_rect(0.0f, 0.0f, (float)image->width, (float)image->height);
    kvg_pop_scope();
    if (drawn != kvg_ok) return koivg_error("drawing an image failed");
    Py_RETURN_NONE;
}

// the homography taking a w x h image's pixels to a quadrilateral: q[0..3]
// where (0, 0), (w, 0), (w, h) and (0, h) land (Heckbert's square to quad,
// then the image's size); kvg_false when it's degenerate
static kvg_bool koivg_quad_projection(const double q[4][2], const double w, const double h, kvg_projection * const p)
{
    const double x0 = q[0][0], y0 = q[0][1], x1 = q[1][0], y1 = q[1][1];
    const double x2 = q[2][0], y2 = q[2][1], x3 = q[3][0], y3 = q[3][1];
    const double sx = x0 - x1 + x2 - x3, sy = y0 - y1 + y2 - y3;
    double a, b, c, d, e, f, g, k;
    if (fabs(sx) < 1e-9 && fabs(sy) < 1e-9)
    {
        a = x1 - x0, b = x2 - x1, c = x0;
        d = y1 - y0, e = y2 - y1, f = y0;
        g = 0.0, k = 0.0;
    }
    else
    {
        const double dx1 = x1 - x2, dx2 = x3 - x2, dy1 = y1 - y2, dy2 = y3 - y2;
        const double det = dx1 * dy2 - dx2 * dy1;
        if (fabs(det) < 1e-12) return kvg_false;
        g = (sx * dy2 - dx2 * sy) / det;
        k = (dx1 * sy - sx * dy1) / det;
        a = x1 - x0 + g * x1, b = x3 - x0 + k * x3, c = x0;
        d = y1 - y0 + g * y1, e = y3 - y0 + k * y3, f = y0;
    }
    // (in the image's pixels; w positive over it, as koivg's planes have it)
    const double m[9] = { a / w, b / h, c, d / w, e / h, f, g / w, k / h, 1.0 };
    const double center = m[6] * 0.5 * w + m[7] * 0.5 * h + m[8];
    if (!(fabs(center) > 1e-12)) return kvg_false;
    const double sign = center > 0.0 ? 1.0 : -1.0;
    for (int i = 0; i < 9; i++) p->h[i] = (float)(sign * m[i]);
    p->depth[0] = p->depth[1] = p->depth[2] = 0.0f;
    return kvg_true;
}

static PyObject * Renderer_draw_image_quad(Renderer * const self, PyObject * const args)
{
    int handle, smooth;
    double q[4][2];
    // corners for (0, 0), (w, 0), (0, h), (w, h)
    if (!PyArg_ParseTuple(args, "i((dd)(dd)(dd)(dd))p", &handle, &q[0][0], &q[0][1], &q[1][0], &q[1][1], &q[3][0], &q[3][1], &q[2][0], &q[2][1], &smooth)) return NULL;
    if (!koivg_in_frame(self)) return NULL;
    struct koivg_image * const image = koivg_image_of(self, handle);
    if (image == NULL) return NULL;
    kvg_projection projection;
    if (!koivg_quad_projection(q, (double)image->width, (double)image->height, &projection)) Py_RETURN_NONE;
    kvg_texture texture = {
        .extend_x = kvg_extend_pad, .extend_y = kvg_extend_pad,
        .quality = smooth ? kvg_quality_high : kvg_quality_low,
    };
    if (self->cpu) texture.cpu = &image->cpu;
    else texture.texture = image->texture;
    // on the image's plane, in its pixels
    kvg_push_scope();
    const kvg_transform identity = KVG_IDENTITY;
    kvg_set_transform(&identity);
    kvg_set_projection(&projection);
    const kvg_stroke none = { .width = 0.0f };
    kvg_set_stroke(&none);
    kvg_set_fill(kvg_fill_non_zero);
    kvg_result drawn = kvg_set_fill_texture(&texture);
    if (drawn == kvg_ok) drawn = kvg_draw_rect(0.0f, 0.0f, (float)image->width, (float)image->height);
    kvg_pop_scope();
    if (drawn != kvg_ok) return koivg_error("drawing an image failed");
    Py_RETURN_NONE;
}

static PyObject * Renderer_end(Renderer * const self, PyObject * const args)
{
    PyObject * out_object;
    if (!PyArg_ParseTuple(args, "O", &out_object)) return NULL;
    if (!koivg_use(self)) return NULL;
    if (!self->in_frame)
    {
        PyErr_SetString(PyExc_RuntimeError, "koivg: end without begin");
        return NULL;
    }
    Py_buffer out;
    if (PyObject_GetBuffer(out_object, &out, PyBUF_C_CONTIGUOUS | PyBUF_WRITABLE) != 0) return NULL;
    const size_t bytes = (size_t)self->width * (size_t)self->height * 4u;
    if ((size_t)out.len != bytes)
    {
        PyBuffer_Release(&out);
        PyErr_SetString(PyExc_ValueError, "koivg: out must be height x width x 4 bytes, writable");
        return NULL;
    }
    self->in_frame = 0;
    int ok = 1;
    const char * failed = NULL;
    Py_BEGIN_ALLOW_THREADS
    if (kvg_end_frame() != kvg_ok) ok = 0, failed = "kvg_end_frame failed";
    else if (!self->cpu)
    {
        if (koi_texture_read(kvg_get_target(), 0, 0, out.buf, 0) != KOI_SUCCESS) ok = 0, failed = "reading the frame back failed";
    }
    else
    {
        kvg_pixels pixels;
        if (kvg_get_target_pixels(&pixels) != kvg_ok) ok = 0, failed = "reading the frame back failed";
        else
        {
            unsigned char * const o = (unsigned char *)out.buf;
            for (int y = 0; y < self->height; y++)
            {
                const float * const row = pixels.data + (size_t)y * pixels.stride;
                unsigned char * const dst = o + (size_t)y * (size_t)self->width * 4u;
                for (int x = 0; x < self->width * 4; x++)
                {
                    const float v = row[x];
                    dst[x] = (unsigned char)(v <= 0.0f ? 0.0f : v >= 1.0f ? 255.0f : v * 255.0f + 0.5f);
                }
            }
        }
    }
    Py_END_ALLOW_THREADS
    PyBuffer_Release(&out);
    if (!ok) return koivg_error(failed);
    Py_RETURN_NONE;
}

static PyObject * Renderer_close(Renderer * const self, PyObject * const unused)
{
    (void)unused;
    Renderer_free_api(self);
    Py_RETURN_NONE;
}

static PyObject * Renderer_get_size(Renderer * const self, void * const unused)
{
    (void)unused;
    return Py_BuildValue("(ii)", self->width, self->height);
}

static PyObject * Renderer_get_backend(Renderer * const self, void * const unused)
{
    (void)unused;
    if (self->cpu) return PyUnicode_FromString("cpu");
    return PyUnicode_FromString(koivg_py_context != NULL ? koi_backend_name(koi_context_get_backend(koivg_py_context)) : "gpu");
}

static PyMethodDef Renderer_methods[] = {
    { "begin", (PyCFunction)(void (*)(void))Renderer_begin, METH_VARARGS | METH_KEYWORDS, "begin(clear=(r, g, b, a), background=None): starts a frame" },
    { "set_transform", (PyCFunction)Renderer_set_transform, METH_VARARGS, "set_transform(a, b, c, d, e, f): user units to pixels" },
    { "set_closed_tolerance", (PyCFunction)Renderer_set_closed_tolerance, METH_VARARGS, "set_closed_tolerance(atol, rtol): when a subpath is closed" },
    { "draw", (PyCFunction)Renderer_draw, METH_VARARGS, "draw(points, splits, ops, layout=0): a path, drawn by each op" },
    { "draw_rects", (PyCFunction)Renderer_draw_rects, METH_VARARGS, "draw_rects(rects, colors): pixel rects, each its color" },
    { "image", (PyCFunction)Renderer_image, METH_VARARGS, "image(pixels): an image's handle (RGBA8, straight alpha)" },
    { "free_image", (PyCFunction)Renderer_free_image, METH_VARARGS, "free_image(handle)" },
    { "draw_image", (PyCFunction)Renderer_draw_image, METH_VARARGS, "draw_image(handle, a, b, c, d, e, f, smooth): its pixels placed by a..f" },
    { "draw_image_quad", (PyCFunction)Renderer_draw_image_quad, METH_VARARGS, "draw_image_quad(handle, ((x, y) x 4), smooth): onto the corners of (0, 0), (w, 0), (0, h), (w, h)" },
    { "end", (PyCFunction)Renderer_end, METH_VARARGS, "end(out): ends the frame, reading it back into out" },
    { "close", (PyCFunction)Renderer_close, METH_NOARGS, "close(): frees the renderer" },
    { NULL, NULL, 0, NULL },
};

static PyGetSetDef Renderer_getset[] = {
    { "size", (getter)Renderer_get_size, NULL, "(width, height)", NULL },
    { "backend", (getter)Renderer_get_backend, NULL, "the backend drawing: \"cpu\" or koi's (\"metal\", ...)", NULL },
    { NULL, NULL, NULL, NULL, NULL },
};

static PyTypeObject RendererType = {
    PyVarObject_HEAD_INIT(NULL, 0)
    .tp_name = "_koivg.Renderer",
    .tp_basicsize = sizeof(Renderer),
    .tp_flags = Py_TPFLAGS_DEFAULT,
    .tp_doc = "Frames of paths drawn by koivg, read back as RGBA8",
    .tp_new = PyType_GenericNew,
    .tp_init = (initproc)Renderer_init,
    .tp_dealloc = (destructor)Renderer_dealloc,
    .tp_methods = Renderer_methods,
    .tp_getset = Renderer_getset,
};

static struct PyModuleDef koivg_module = {
    PyModuleDef_HEAD_INIT, "_koivg", "koivg: frames of paths, for Manim", -1, NULL, NULL, NULL, NULL, NULL,
};

PyMODINIT_FUNC PyInit__koivg(void)
{
    if (PyType_Ready(&RendererType) < 0) return NULL;
    PyObject * const module = PyModule_Create(&koivg_module);
    if (module == NULL) return NULL;
    if (PyModule_AddObjectRef(module, "Renderer", (PyObject *)&RendererType) < 0)
    {
        Py_DECREF(module);
        return NULL;
    }
    return module;
}
