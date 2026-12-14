#ifndef KOIVG_H
#define KOIVG_H

#ifndef KVG_NO_CRT
#   include <stddef.h>
#   include <stdint.h>
#   include <stdbool.h>
#   include <stdio.h>
#   include <string.h>
#   include <math.h>
#endif

#ifndef KVG_NO_CRT
#   ifndef kvg_size
#       define kvg_size size_t
#   endif
#   ifndef kvg_ptr
#       define kvg_ptr uintptr_t
#   endif
#   ifndef kvg_u8
#       define kvg_u8 uint8_t
#   endif
#   ifndef kvg_u16
#       define kvg_u16 uint16_t
#   endif
#   ifndef kvg_u32
#       define kvg_u32 uint32_t
#   endif
#   ifndef kvg_u64
#       define kvg_u64 uint64_t
#   endif
#   ifndef kvg_i8
#       define kvg_i8 int8_t
#   endif
#   ifndef kvg_i16
#       define kvg_i16 int16_t
#   endif
#   ifndef kvg_i32
#       define kvg_i32 int32_t
#   endif
#   ifndef kvg_bool
#       define kvg_bool bool
#   endif
#   ifndef kvg_true
#       define kvg_true true
#   endif
#   ifndef kvg_false
#       define kvg_false false
#   endif
#   ifndef KVG_NULL
#       define KVG_NULL NULL
#   endif
#else
#   ifndef kvg_size
#      if defined(__SIZE_TYPE__)
#          define kvg_size __SIZE_TYPE__
#      elif defined(__x86_64__) || defined(_M_X64) || defined(__aarch64__) || \
       defined(__LP64__) || defined(_LP64) || (defined(__WORDSIZE) && __WORDSIZE == 64)
#          define kvg_size unsigned long long
#      elif defined(__i386__) || defined(_M_IX86) || defined(__arm__) || \
       defined(__ILP32__) || (defined(__WORDSIZE) && __WORDSIZE == 32)
#          define kvg_size unsigned int
#      else
#          define kvg_size unsigned long
#      endif
#   endif
#   ifndef kvg_ptr
#       if defined(__UINTPTR_TYPE__)
#           define kvg_ptr __UINTPTR_TYPE__
#       elif defined(__x86_64__) || defined(_M_X64) || defined(__aarch64__) || \
        defined(__LP64__) || defined(_LP64) || defined(_WIND64)
#           define kvg_ptr unsigned long long
#       elif defined(__i386__) || defined(_M_IX86) || defined(__arm__) || \
        defined(__ILP32__) || defined(_WIN32)
#           define kvg_ptr unsigned int
#       else
#           define kvg_ptr unsigned long
#       endif
#   endif
#   ifndef kvg_u8
#      define kvg_u8 unsigned char
#   endif
#   ifndef kvg_u16
#       define kvg_u16 unsigned short
#   endif
#   ifndef kvg_u32
#      define kvg_u32 unsigned
#   endif
#   ifndef kvg_u64
#      define kvg_u64 unsigned long long
#   endif
#   ifndef kvg_i8
#      define kvg_i8 char
#   endif
#   ifndef kvg_i16
#       define kvg_i16 short
#   endif
#   ifndef kvg_i32
#      define kvg_i32 int
#   endif
#   ifndef kvg_bool
#       define kvg_bool int
#   endif
#   ifndef kvg_true
#       define kvg_true 1
#   endif
#   ifndef kvg_false
#       define kvg_false 0
#   endif
#   ifndef KVG_NULL
#      define KVG_NULL 0
#   endif
#endif

#ifndef KVG_U32_MAX
#    define KVG_U32_MAX ((kvg_u32)0 - 1)
#endif

#ifndef KVG_EXPORT
#   ifdef KVG_STATIC
#       define KVG_EXPORT static
#   else
#       ifdef __cplusplus
#           define KVG_EXPORT extern "C"
#       else
#           define KVG_EXPORT extern
#       endif
#   endif
#endif

#ifdef _MSC_VER
#   define KVG_INLINE static __forceinline
#   define KVG_NOINLINE static __declspec(noinline)
#   define KVG_ALIGNOF __alignof
#else
#   ifdef __has_attribute
#       if __has_attribute(always_inline)
#           define KVG_INLINE static inline __attribute__((always_inline))
#       endif
#       if __has_attribute(noinline)
#           define KVG_NOINLINE static __attribute__((noinline))
#       endif
#   endif
#   define KVG_ALIGNOF __alignof__
#endif

#ifndef KVG_INLINE
#   define KVG_INLINE static inline
#endif

#ifndef KVG_NOINLINE
#   define KVG_NOINLINE static
#endif

/*  ===================================================
    EXTERNAL FUNCTIONS
    =================================================== */

#ifndef KVG_NO_CRT
#   ifndef KVG_LOG_ERROR
#       define KVG_LOG_ERROR(...) fprintf(stderr, __VA_ARGS__)
#   endif
#   ifndef KVG_SPRINTF
#       define KVG_SPRINTF(...) sprintf(__VA_ARGS__)
#   endif
#   ifndef KVG_ABORT
#       define KVG_ABORT() abort()
#   endif
#   ifndef KVG_MALLOC
#       define KVG_MALLOC(size) malloc(size)
#   endif
#   ifndef KVG_FREE
#       define KVG_FREE(ptr) free(ptr)
#   endif
#   ifndef KVG_QSORT
#       define KVG_QSORT(base, nel, width, compare) qsort(base, nel, width, compare)
#   endif
#   ifndef KVG_MEMCPY
#       define KVG_MEMCPY(dst, src, size) memcpy(dst, src, size)
#   endif
#   ifndef KVG_MEMCMP
#       define KVG_MEMCMP(a, b, size) memcmp(a, b, size)
#   endif
#   ifndef KVG_MEMMOVE
#       define KVG_MEMMOVE(dst, src, size) memmove(dst, src, size)
#   endif
#   ifndef KVG_MEMSET
#       define KVG_MEMSET(ptr, value, size) memset(ptr, value, size)
#   endif
#   ifndef KVG_STRLEN
#       define KVG_STRLEN(str) strlen(str)
#   endif
#   ifndef KVG_FMODF
#       define KVG_FMODF(a, b) fmodf(a, b)
#   endif
#   ifndef KVG_FABSF
#       define KVG_FABSF(v) fabsf(v)
#   endif
#   ifndef KVG_FMAXF
#       define KVG_FMAXF(a, b) fmaxf(a, b)
#   endif
#   ifndef KVG_FMINF
#       define KVG_FMINF(a, b) fminf(a, b)
#   endif
#   ifndef KVG_SQRTF
#       define KVG_SQRTF(v) sqrtf(v)
#   endif
#   ifndef KVG_CBRTF
#       define KVG_CBRTF(v) cbrtf(v)
#   endif
#   ifndef KVG_CEILF
#       define KVG_CEILF(v) ceilf(v)
#   endif
#   ifndef KVG_FLOORF
#       define KVG_FLOORF(v) floorf(v)
#   endif
#   ifndef KVG_ROUNDF
#       define KVG_ROUNDF(v) roundf(v)
#   endif
#   ifndef KVG_CTZ
#       define KVG_CTZ(v) kvg__ctz(v)
#   endif
#   ifndef KVG_SAT_MUL
#       define KVG_SAT_MUL(a, b) kvg__sat_mul(a, b)
#   endif
#   ifndef KVG_SINCOSF
#       define KVG_SINCOSF(angle, s, c) kvg__sincosf(angle, s, c)
#   endif
#   ifndef KVG_ASINF
#       define KVG_ASINF(v) asinf(v)
#   endif
#   ifndef KVG_SINF
#       define KVG_SINF(v) sinf(v)
#   endif
#   ifndef KVG_ACOSF
#       define KVG_ACOSF(v) acosf(v)
#   endif
#   ifndef KVG_COSF
#       define KVG_COSF(v) cosf(v)
#   endif
#   ifndef KVG_TANF
#       define KVG_TANF(a) tanf(a)
#   endif
#   ifndef KVG_ATAN2F
#       define KVG_ATAN2F(a, b) atan2f(a, b)
#   endif
#   ifndef KVG_POWF
#       define KVG_POWF(a, b) powf(a, b)
#   endif
#   ifndef KVG_EXPF
#       define KVG_EXPF(v) expf(v)
#   endif
#   ifndef KVG_LOGF
#       define KVG_LOGF(v) logf(v)
#   endif
#   ifndef KVG_COPYSIGNF
#       define KVG_COPYSIGNF(a, b) copysignf(a, b)
#   endif
#   ifndef KVG_ASSERT
#       if defined(KVG_NO_ASSERT) || defined(NDEBUG)
#           define KVG_ASSERT(condition) ((void)(condition))
#       else
#           ifdef KVG_STACKTRACE_ENABLED
#               define KVG_ASSERT(condition) do { \
    if (!(condition)) { \
        KVG_LOG_ERROR("Assertion failed: %s, file %s:%d\n\n", \
                #condition, __FILE__, __LINE__); \
        const char * stacktrace = b_stacktrace_get_string(); \
        KVG_LOG_ERROR("%s", stacktrace); \
        KVG_FREE((void *)stacktrace); \
        KVG_ABORT(); \
    } \
} while (0)
#           else
#               define KVG_ASSERT(condition) do { \
    if (!(condition)) { \
        KVG_LOG_ERROR("Assertion failed: %s, file %s:%d\n\n", \
                #condition, __FILE__, __LINE__); \
        KVG_ABORT(); \
    } \
} while (0)
#           endif
#       endif
#   endif
#else
#   ifndef KVG_MEMCPY
#       define KVG_MEMCPY(dst, src, size) do { \
    for (kvg_size kvg__memcpy_i = 0; kvg__memcpy_i < size; kvg__memcpy_i++) \
        { ((kvg_u8 *)dst)[kvg__memcpy_i] = ((kvg_u8 *)src)[kvg__memcpy_i]; } \
} while (0)
#   endif
#   ifndef KVG_MEMCMP
KVG_INLINE int kvg__memcmp(void * const a, void * const b, const int n)
{
    for (int i = 0; i < n; i++)
    {
        if (((kvg_u8 *)a)[i] < ((kvg_u8 *)b)[i]) return -1;
        else if (((kvg_u8 *)a)[i] > ((kvg_u8 *)b)[i]) return 1;
    }

    return 0;
}

#       define KVG_MEMCMP(a, b, size) kvg__memcmp(a, b, n)
#   endif
#   ifndef KVG_MEMSET
#       define KVG_MEMSET(ptr, value, size) do { \
    for (kvg_size kvg__memset_i = 0; kvg__memset_i < size; kvg__memset_i++) \
        { ((int *)ptr)[kvg__memset_i] = value; } \
} while (0)
#   endif
#   ifndef KVG_STRLEN
KVG_INLINE kvg_size kvg__strlen(const char * str)
{
    kvg_size size = 0;
    char * cur = str;
    while (*cur != 0)
    {
        cur++;
        size++;
    }

    return size;
}
#       define KVG_STRLEN(str) kvg__strlen(str)
#   endif
#   ifndef KVG_FABSF
#       define KVG_FABSF(v) ((v) < 0.0f ? -(v) : (v))
#   endif
#   ifndef KVG_FMAXF
#       define KVG_FMAXF(a, b) ((a) > (b) ? (a) : (b))
#   endif
#   ifndef KVG_FMINF
#       define KVG_FMINF(a, b) ((a) < (b) ? (a) : (b))
#   endif
#   ifndef KVG_CEILF
#       define KVG_CEILF(v) ((float)((int)(v) + ((v) > (float)(int)(v) ? 1 : 0)))
#   endif
#   ifndef KVG_FLOORF
#       define KVG_FLOORF(v) ((float)((int)(v) - ((v) < (float)(int)(v) ? 1 : 0)))
#   endif
#   ifndef KVG_ROUNDF
#       define KVG_ROUNDF(v) KVG_FLOORF((v) + 0.5f)
#   endif
#   ifndef KVG_COPYSIGNF
#       define KVG_COPYSIGNF(a, b) ((b) < 0.0f ? -KVG_FABSF(a) : KVG_FABSF(a))
#   endif
#   ifndef KVG_ASSERT
#       if defined(KVG_NO_ASSERT) || defined(NDEBUG)
#           define KVG_ASSERT(condition) ((void)(condition))
#       else
#           define KVG_ASSERT(condition) do { \
    if (!(condition)) { \
        KVG_LOG_ERROR("Assertion failed: %s, file %s:%d\n\n", \
                #condition, __FILE__, __LINE__); \
        KVG_ABORT(); \
    } \
} while (0)
#       endif
#   endif
#endif

#ifndef KVG_PANIC
#   define KVG_PANIC(...) do { \
    KVG_LOG_ERROR(__VA_ARGS__); \
    abort(); \
} while(0)
#endif

#ifndef KVG_PI
#   define KVG_PI 3.14159265358979323846
#endif
#ifndef KVG_PI_2
#   define KVG_PI_2 (KVG_PI / 2.0)
#endif
#ifndef KVG_PI_4
#   define KVG_PI_4 (KVG_PI / 4.0)
#endif
#ifndef KVG_FRAC2_SQRT_PI
#   define KVG_FRAC2_SQRT_PI 1.12837916709551257389615890312154517
#endif
#ifndef KVG_SQRT1_2
#   define KVG_SQRT1_2 0.7071067811865475
#endif

/*  ===================================================
    ERROR HANDLING AND UTILITY MACROS
    =================================================== */

// like KVG_ASSERT, but executes even if assertions disabled
#ifdef KVG_STACKTRACE_ENABLED
#   define KVG_ENSURE(condition) do { \
    if (!(condition)) { \
        KVG_LOG_ERROR("Assertion failed: %s, file %s:%d\n\n", \
                #condition, __FILE__, __LINE__); \
        kvg_stacktrace_log(); \
        kvg_stacktrace_free(); \
        KVG_ABORT(); \
    } \
    else { \
        kvg_stacktrace_free(); \
    } \
} while (0)
#else
#   define KVG_ENSURE(condition) do { \
    if (!(condition)) { \
        KVG_LOG_ERROR("Assertion failed: %s, file %s:%d\n", \
                #condition, __FILE__, __LINE__); \
        KVG_ABORT(); \
    } \
} while (0)
#endif

#ifndef KVG_USE
#   define KVG_USE(x) do { \
    (void)sizeof((x), (char)0); /* NOLINT(bugprone-sizeof-expression) */ \
} while (0)
#endif

#ifndef KVG_ERROR
#   ifdef KVG_STACKTRACE_ENABLED
#      include "b_stacktrace.h"
#      define KVG_ERROR(e) do { \
       kvg_stacktrace_append(e, __FILE__, __LINE__); \
       return e; \
}    while (0)
#   else
#      define KVG_ERROR(e) do { \
        abort(); \
        return e; \
}    while (0)
#   endif
#endif

#define KVG_GUARD(ctx) do { \
    if (ctx->last_error != kvg_ok) return ctx->last_error; \
} while (0)

#define KVG_SET_ERROR(ctx, error) do { \
    ctx->last_error = error; \
    return error; \
} while (0)

#ifndef KVG_TRY
#   define KVG_TRY(expr) do { \
    const kvg_result _kvg_try_result = (expr); \
    if (_kvg_try_result != kvg_ok) KVG_ERROR(_kvg_try_result); \
} while (0)
#endif

#ifndef KVG_MIN
#   define KVG_MIN(a, b) ((a) < (b) ? (a) : (b))
#endif

#ifndef KVG_MAX
#   define KVG_MAX(a, b) ((a) > (b) ? (a) : (b))
#endif

#ifndef KVG_CLAMP
#   define KVG_CLAMP(v, lo, hi) (((v) < (lo)) ? (lo) : (((v) > (hi)) ? (hi) : (v)))
#endif

#include "koi.h"
#include "hw_mems.h"
#include "hw_ds.h"
#include "hw_simd.h"

typedef enum kvg_result_enum
{
    kvg_ok = 0,
    kvg_error = 1,
    kvg_alloc = 2,
} kvg_result_enum;
typedef kvg_u32 kvg_result;

typedef struct kvg_api kvg_api;

typedef struct kvg_point
{
    float x, y;
} kvg_point;

typedef struct kvg_bounds
{
    kvg_point min;
    kvg_point max;
} kvg_bounds;

typedef struct kvg_point_u16
{
    kvg_u16 x, y;
} kvg_point_u16;

typedef struct kvg_bounds_u16
{
    kvg_point_u16 min;
    kvg_point_u16 max;
} kvg_bounds_u16;

typedef struct kvg_line
{
    kvg_point p0;
    kvg_point p1;
} kvg_line;

typedef struct kvg_quadbez
{
    kvg_point p0;
    kvg_point p1;
    kvg_point p2;
} kvg_quadbez;

typedef struct kvg_cubicbez
{
    kvg_point p0;
    kvg_point p1;
    kvg_point p2;
    kvg_point p3;
} kvg_cubicbez;

typedef struct kvg_transform
{
    float c[6];
} kvg_transform;

typedef struct kvg_rgba8
{
    kvg_u8 r, g, b, a;
} kvg_rgba8;

typedef struct kvg_rgba
{
    float r, g, b, a;
} kvg_rgba;

typedef union kvg_color
{
    float c[4];
    kvg_rgba s;
} kvg_color;

typedef struct kvg_color_stop
{
    float offset;
    kvg_color color;
} kvg_color_stop;

typedef struct kvg_stops
{
    kvg_u32 len;
    kvg_color_stop * stops;
} kvg_stops;

typedef enum kvg_mix_enum
{
    kvg_mix_normal = 0,
    kvg_mix_multiply = 1,
    kvg_mix_screen = 2,
    kvg_mix_overlay = 3,
    kvg_mix_darken = 4,
    kvg_mix_lighten = 5,
    kvg_mix_color_dodge = 6,
    kvg_mix_color_burn = 7,
    kvg_mix_hard_light = 8,
    kvg_mix_soft_light = 9,
    kvg_mix_difference = 10,
    kvg_mix_exclusion = 11,
    kvg_mix_hue = 12,
    kvg_mix_saturation = 13,
    kvg_mix_color = 14,
    kvg_mix_luminosity = 15,
} kvg_mix_enum;
typedef kvg_u32 kvg_mix;

typedef enum kvg_compose_enum
{
    kvg_compose_clear = 0,
    kvg_compose_src = 1,
    kvg_compose_dst = 2,
    kvg_compose_src_over = 3,
    kvg_compose_dst_over = 4,
    kvg_compose_src_in = 5,
    kvg_compose_dst_in = 6,
    kvg_compose_src_out = 7,
    kvg_compose_dst_out = 8,
    kvg_compose_src_atop = 9,
    kvg_compose_dst_atop = 10,
    kvg_compose_xor = 11,
    kvg_compose_plus = 12,
    kvg_compose_plus_lighter = 13,
} kvg_compose_enum;
typedef kvg_u32 kvg_compose;

typedef struct kvg_blur
{
    const kvg_transform * transform;
    kvg_bounds rect;
    kvg_color color;
    float radius;
    float stddev;
    kvg_bool invert;
    kvg_bool border;
    kvg_bounds inner_rect;
    float inner_radius;
} kvg_blur;

typedef enum kvg_fill_kind_enum
{
    kvg_fill_none = 0,
    kvg_fill_non_zero = 1,
    kvg_fill_even_odd = 2,
} kvg_fill_kind_enum;
typedef kvg_u32 kvg_fill_kind;

typedef enum kvg_join_enum
{
    kvg_join_bevel = 0,
    kvg_join_miter = 1,
    kvg_join_round = 2,
} kvg_join_enum;
typedef kvg_u32 kvg_join;

typedef enum kvg_cap_enum
{
    kvg_cap_butt = 0,
    kvg_cap_square = 1,
    kvg_cap_round = 2,
} kvg_cap_enum;
typedef kvg_u32 kvg_cap;

typedef struct kvg_stroke
{
    float width;
    kvg_join join;
    float miter_limit;
    kvg_cap start_cap;
    kvg_cap end_cap;
    float dash_offset;
    kvg_size dashes_len;
    float * dashes;
} kvg_stroke;

typedef kvg_u32 kvg_extend;
typedef enum kvg_extend_enum
{
    kvg_extend_pad = 0,
    kvg_extend_repeat = 1,
    kvg_extend_reflect = 2,
} kvg_extend_enum;

typedef kvg_u32 kvg_pixel_format;
typedef enum kvg_pixel_format_enum
{
    kvg_pixel_format_rgba8 = 0,
    kvg_pixel_format_rgba16f = 1,
    kvg_pixel_format_rgba32f = 2,
} kvg_pixel_format_enum;

typedef kvg_u32 kvg_quality;
typedef enum kvg_quality_enum
{
    kvg_quality_low = 0,
    kvg_quality_medium = 1,
    kvg_quality_high = 2,
} kvg_quality_enum;

typedef struct kvg_linear_gradient
{
    const kvg_transform * transform;
    kvg_extend extend;
    kvg_stops stops;
    kvg_line line;
} kvg_linear_gradient;

typedef struct kvg_radial_gradient
{
    const kvg_transform * transform;
    kvg_extend extend;
    kvg_stops stops;
    kvg_point start_center;
    float start_radius;
    kvg_point end_center;
    float end_radius;
} kvg_radial_gradient;

typedef struct kvg_sweep_gradient
{
    const kvg_transform * transform;
    kvg_extend extend;
    kvg_stops stops;
    kvg_point center;
    float start_angle;
    float end_angle;
} kvg_sweep_gradient;

typedef enum kvg_tint_mode_enum
{
    kvg_tint_alpha_mask = 0,
    kvg_tint_multiply = 1,
} kvg_tint_mode_enum;
typedef kvg_u32 kvg_tint_mode;

typedef struct kvg_tint
{
    kvg_tint_mode mode;
    kvg_color color;
} kvg_tint;

typedef struct kvg_image
{
    const kvg_transform * transform;
    kvg_extend extend_x, extend_y;
    kvg_quality quality;
    kvg_u32 image_id;
    const kvg_tint * tint;
    const kvg_bounds_u16 * rect;
} kvg_image;

typedef struct kvg_texture
{
    const kvg_transform * transform;
    void * texture;
    kvg_bool is_opaque;
    kvg_extend extend_x, extend_y;
    kvg_quality quality;
    const kvg_tint * tint;
    const kvg_bounds_u16 * rect;
} kvg_texture;

typedef struct kvg_options
{
    kvg_bool is_initialized;

    kvg_point_u16 max_dimensions;
    kvg_size staging_capacity;
    kvg_size frame_capacity;
} kvg_options;

KVG_EXPORT void kvg_options_init(kvg_options * options);

KVG_EXPORT kvg_result kvg_api_init(
    kvg_api ** api,
    kvg_size buffer_len,
    void * buffer,
    kvg_size * required_size
);

KVG_EXPORT kvg_result kvg_api_init_alloc(
    kvg_api ** api,
    const mems_allocator * allocator
);

KVG_EXPORT kvg_result kvg_api_deinit_alloc(
    kvg_api * api,
    const mems_allocator * allocator
);

KVG_EXPORT void kvg_set_api(kvg_api * api);
KVG_EXPORT kvg_api * kvg_get_api();

KVG_EXPORT kvg_result kvg_clear(kvg_color color);
KVG_EXPORT kvg_result kvg_begin_frame();
KVG_EXPORT kvg_result kvg_end_frame();

KVG_EXPORT kvg_result kvg_push_scope();
KVG_EXPORT kvg_result kvg_pop_scope();

KVG_EXPORT kvg_result kvg_set_name(const char * name);
KVG_EXPORT kvg_result kvg_set_transform(const kvg_transform * transform);
KVG_EXPORT kvg_result kvg_mul_transform(const kvg_transform * transform);
KVG_EXPORT kvg_result kvg_mul_transform_reverse(const kvg_transform * transform);
KVG_EXPORT kvg_result kvg_scale(float x, float y);
KVG_EXPORT kvg_result kvg_scale_uniform(float s);
KVG_EXPORT kvg_result kvg_translate(float x, float y);
KVG_EXPORT kvg_result kvg_translate_uniform(float s);
KVG_EXPORT kvg_result kvg_rotate(float rot);

KVG_EXPORT kvg_result kvg_push_layer();
KVG_EXPORT kvg_result kvg_pop_layer();
KVG_EXPORT kvg_result kvg_set_opacity(float opacity);
KVG_EXPORT kvg_result kvg_set_blend(kvg_mix mix, kvg_compose compose);
KVG_EXPORT kvg_result kvg_set_mix(kvg_mix mix);
KVG_EXPORT kvg_result kvg_set_compose(kvg_compose compose);

KVG_EXPORT kvg_result kvg_begin_path();
KVG_EXPORT kvg_result kvg_end_path();
KVG_EXPORT kvg_result kvg_draw_rect(float x, float y, float width, float height);
KVG_EXPORT kvg_result kvg_draw_blur(const kvg_blur * blur);
KVG_EXPORT kvg_result kvg_draw_slug();
KVG_EXPORT kvg_result kvg_draw_mask();

KVG_EXPORT kvg_result kvg_begin_clip();
KVG_EXPORT kvg_result kvg_end_clip();
KVG_EXPORT kvg_result kvg_pop_clip();
KVG_EXPORT kvg_result kvg_clip_rect(float x, float y, float width, float height);
KVG_EXPORT kvg_result kvg_clip_blur(const kvg_blur * blur);
KVG_EXPORT kvg_result kvg_clip_slug();
KVG_EXPORT kvg_result kvg_clip_mask();

KVG_EXPORT kvg_result kvg_move_to(float x0, float y0);
KVG_EXPORT kvg_result kvg_line_to(float x1, float y1);
KVG_EXPORT kvg_result kvg_quad_to(float x1, float y1, float x2, float y2);
KVG_EXPORT kvg_result kvg_cubic_to(float x1, float y1, float x2, float y2, float x3, float y3);
KVG_EXPORT kvg_result kvg_close();

KVG_EXPORT kvg_result kvg_set_fill(kvg_fill_kind kind);
KVG_EXPORT kvg_result kvg_set_fill_color(kvg_color color);
KVG_EXPORT kvg_result kvg_set_fill_linear_gradient(const kvg_linear_gradient * gradient);
KVG_EXPORT kvg_result kvg_set_fill_radial_gradient(const kvg_radial_gradient * gradient);
KVG_EXPORT kvg_result kvg_set_fill_sweep_gradient(const kvg_sweep_gradient * gradient);
KVG_EXPORT kvg_result kvg_set_fill_image(const kvg_image * image);
KVG_EXPORT kvg_result kvg_set_fill_texture(const kvg_texture * texture);

KVG_EXPORT kvg_result kvg_set_stroke();
KVG_EXPORT kvg_result kvg_set_stroke_color(kvg_color color);
KVG_EXPORT kvg_result kvg_set_stroke_linear_gradient(const kvg_linear_gradient * gradient);
KVG_EXPORT kvg_result kvg_set_stroke_radial_gradient(const kvg_radial_gradient * gradient);
KVG_EXPORT kvg_result kvg_set_stroke_sweep_gradient(const kvg_sweep_gradient * gradient);
KVG_EXPORT kvg_result kvg_set_stroke_image(const kvg_image * image);
KVG_EXPORT kvg_result kvg_set_stroke_texture(const kvg_texture * texture);

#endif // KOIVG_H

#ifdef KOIVG_IMPLEMENTATION
#ifndef KOIVG_IMPLEMENTED
#define KOIVG_IMPLEMENTED

typedef enum kvg__path_segment_kind_enum
{
    kvg__path_segment_kind_i16 = 0x0,
    kvg__path_segment_kind_f32 = 0x8,

    kvg__path_segment_kind_line_to = 0x1,
    kvg__path_segment_kind_quad_to = 0x2,
    kvg__path_segment_kind_cubic_to = 0x3,

    kvg__path_segment_kind_line_to_i16 = kvg__path_segment_kind_line_to | kvg__path_segment_kind_i16,
    kvg__path_segment_kind_quad_to_i16 = kvg__path_segment_kind_quad_to | kvg__path_segment_kind_i16,
    kvg__path_segment_kind_cubic_to_i16 = kvg__path_segment_kind_cubic_to | kvg__path_segment_kind_i16,

    kvg__path_segment_kind_line_to_f32 = kvg__path_segment_kind_line_to | kvg__path_segment_kind_f32,
    kvg__path_segment_kind_quad_to_f32 = kvg__path_segment_kind_quad_to | kvg__path_segment_kind_f32,
    kvg__path_segment_kind_cubic_to_f32 = kvg__path_segment_kind_cubic_to | kvg__path_segment_kind_f32,
} kvg__path_segment_kind_enum;
typedef kvg_u32 kvg__path_segment_kind;

typedef enum kvg__path_tag_flag_enum
{
    kvg__path_tag_transform = 0x20,
    kvg__path_tag_path = 0x10,
    kvg__path_tag_style = 0x40,
    kvg__path_tag_subpath_end = 0x4,
} kvg__path_tag_flag_enum;
typedef kvg_u32 kvg__path_tag_flag;

typedef kvg_u32 kvg__path_tag;

typedef struct kvg__path_monoid
{
    kvg_u32 transform_index;
    kvg_u32 segment_index;
    kvg_u32 segment_offset;
    kvg_u32 style_index;
    kvg_u32 path_index;
} kvg__path_monoid;

typedef enum kvg__style_kind_enum
{
    kvg__style_kind_fill = 0,
    kvg__style_kind_stroke = 0x80000000u,
} kvg__style_kind_enum;

typedef enum kvg__style_fill_kind_enum
{
    kvg__style_fill_kind_non_zero = 0,
    kvg__style_fill_kind_even_odd = 0x40000000u,
} kvg__style_fill_kind_enum;

typedef enum kvg__style_join_enum
{
    kvg__style_join_bevel = 0,
    kvg__style_join_miter = 0x10000000u,
    kvg__style_join_round = 0x20000000u,
    kvg__style_join_mask = 0x30000000u,
} kvg__style_join_enum;

typedef enum kvg__style_cap_enum
{
    kvg__style_cap_butt = 0,
    kvg__style_cap_square = 0x01000000u,
    kvg__style_cap_round = 0x02000000u,

    kvg__style_start_cap_butt = kvg__style_cap_butt << 2u,
    kvg__style_start_cap_square = kvg__style_cap_square << 2u,
    kvg__style_start_cap_round = kvg__style_cap_round << 2u,

    kvg__style_end_cap_butt = kvg__style_cap_butt,
    kvg__style_end_cap_square = kvg__style_cap_square,
    kvg__style_end_cap_round = kvg__style_cap_round,

    kvg__style_start_cap_mask = 0x0c000000u,
    kvg__style_end_cap_mask = 0x03000000u,
} kvg__style_cap_enum;

#define KVG__STYLE_MITER_LIMIT_MASK (0xffffu)

typedef struct kvg__style
{
    kvg_u32 flags;
    float line_width;
} kvg__style;

typedef struct kvg__device
{
    koi_texture2d target;
    koi_texture2d swap;
    koi_texture2d_array atlas;
} kvg__device;

struct kvg_api
{
    kvg_options options;
    kvg__device device;
    mems_bump staging_arena;
    mems_bump frame_arena;
    kvg_result last_error;
};

#define HWDS_SEGMENT_LIST_DECLARATION
#define HWDS_SEGMENT_LIST_IMPLEMENTATION
#define HWDS_NAME kvg__path_tags
#define HWDS_ITEM kvg__path_tag
#include "hw_ds.h"

#define HWDS_SEGMENT_LIST_DECLARATION
#define HWDS_SEGMENT_LIST_IMPLEMENTATION
#define HWDS_NAME kvg__points
#define HWDS_ITEM kvg_point
#include "hw_ds.h"

typedef enum kvg__encoder_bits_enum
{
    kvg__encoder_bits_style_pending = 1u << 0u,
    kvg__encoder_bits_transform_pending = 1u << 1u,
} kvg__encoder_bits_enum;

typedef struct kvg__encoder
{
    mems_bump arena;
    const mems_allocator * allocator;
    kvg__path_tags path_tags;
    kvg__points points;
} kvg__encoder;

static kvg__path_tag kvg__path_tag_create(kvg__path_segment_kind kind, kvg__path_tag_flag flags);

static kvg_result kvg__encoder_init(
    kvg__encoder ** encoder,
    kvg_size capacity,
    kvg_size buffer_len,
    void * buffer,
    kvg_size * required_size
);

static kvg_result kvg__encoder_push_style(
    kvg__encoder * const encoder,
    const kvg_fill_kind fill
);

static kvg_result kvg__encoder_push_transform(
    kvg__encoder * encoder,
    const kvg_transform transform
);

static kvg_result kvg__encoder_begin_path(
    kvg__encoder * encoder,
    kvg_size buffer_len,
    void * buffer
);

static kvg_result kvg__encoder_end_path(kvg__encoder * encoder);

static kvg_result kvg__encoder_move_to(
    kvg__encoder * encoder,
    float x0, float y0
);

static kvg_result kvg__encoder_line_to(
    kvg__encoder * encoder,
    float x1, float y1
);

static kvg_result kvg__encoder_quad_to(
    kvg__encoder * encoder,
    float x1, float y1,
    float x2, float y2
);

static kvg_result kvg__encoder_cubic_to(
    kvg__encoder * encoder,
    float x1, float y1,
    float x2, float y2,
    float x3, float y3
);

static kvg_result kvg__encoder_close(kvg__encoder * encoder);


static kvg_bool kvg__global_api_is_set = kvg_false;
static kvg_api * kvg__global_api = KVG_NULL;

KVG_EXPORT void kvg_set_api(kvg_api * const api)
{
    kvg__global_api = api;
}

KVG_EXPORT kvg_api * kvg_get_api()
{
    return kvg__global_api;
}

KVG_EXPORT kvg_result kvg_clear(const kvg_color color)
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);

    koi_clear_value v;

    if (koi_texture_clear(api->device.target, &(koi_clear_value) {
        .color = { color.s.r, color.s.g, color.s.b, color.s.a },
    }) != KOI_SUCCESS)
    {
        KVG_SET_ERROR(api, kvg_error);
    }

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_begin_frame();
KVG_EXPORT kvg_result kvg_end_frame();

KVG_EXPORT kvg_result kvg_push_scope();
KVG_EXPORT kvg_result kvg_pop_scope();

#ifndef KVG_OPTIONS_DEFAULT_MAX_DIMENSIONS_X
#   define KVG_OPTIONS_DEFAULT_MAX_DIMENSIONS_X 2048
#endif
#ifndef KVG_OPTIONS_DEFAULT_MAX_DIMENSIONS_Y
#   define KVG_OPTIONS_DEFAULT_MAX_DIMENSIONS_Y 2048
#endif
#ifndef KVG_OPTIONS_DEFAULT_STAGING_CAPACITY
#   define KVG_OPTIONS_DEFAULT_STAGING_CAPACITY 4 * 1024 * 1024
#endif
#ifndef KVG_OPTIONS_DEFAULT_FRAME_CAPACITY
#   define KVG_OPTIONS_DEFAULT_FRAME_CAPACITY 256 * 1024 * 1024
#endif

KVG_EXPORT void kvg_options_init(kvg_options * options)
{
    if (options->is_initialized) return;

    options->max_dimensions.x = options->max_dimensions.x == 0 ? KVG_OPTIONS_DEFAULT_MAX_DIMENSIONS_X : options->max_dimensions.x;
    options->max_dimensions.y = options->max_dimensions.y == 0 ? KVG_OPTIONS_DEFAULT_MAX_DIMENSIONS_Y : options->max_dimensions.y;
    options->staging_capacity = options->staging_capacity == 0 ? KVG_OPTIONS_DEFAULT_STAGING_CAPACITY : options->staging_capacity;
    options->frame_capacity = options->frame_capacity == 0 ? KVG_OPTIONS_DEFAULT_FRAME_CAPACITY : options->frame_capacity;

    options->is_initialized = kvg_true;
}

/************** PRIVATE ****************/

static kvg__path_tag kvg__path_tag_create(const kvg__path_segment_kind kind, const kvg__path_tag_flag flags)
{
    return kind | flags;
}

static kvg__style kvg__style_from_fill(const kvg_fill_kind fill)
{
    const kvg_u32 fill_bit = fill == kvg_fill_non_zero ?
        kvg__style_fill_kind_non_zero :
        kvg__style_fill_kind_even_odd;

    return (kvg__style){
        .flags = fill_bit,
        .line_width = 0.0f,
    };
}

static kvg__style kvg__style_from_stroke(const kvg_stroke * const stroke)
{
    if (stroke->width <= 0.0f) return (kvg__style){ 0 };

    const kvg_u32 style = kvg__style_kind_stroke;

    kvg_u32 join = 0;
    switch (stroke->join)
    {
        case kvg_join_bevel: join = kvg__style_join_bevel; break;
        case kvg_join_miter: join = kvg__style_join_round; break;
        case kvg_join_round: join = kvg__style_join_round; break;
        default: KVG_ABORT();
    }

    kvg_u32 start_cap = 0;
    switch (stroke->start_cap)
    {
        case kvg_cap_butt: start_cap = kvg__style_start_cap_butt; break;
        case kvg_cap_square: start_cap = kvg__style_start_cap_square; break;
        case kvg_cap_round: start_cap = kvg__style_start_cap_round; break;
        default: KVG_ABORT();
    }

    kvg_u32 end_cap = 0;
    switch (stroke->end_cap)
    {
        case kvg_cap_butt: end_cap = kvg__style_end_cap_butt; break;
        case kvg_cap_square: end_cap = kvg__style_end_cap_square; break;
        case kvg_cap_round: end_cap = kvg__style_end_cap_round; break;
        default: KVG_ABORT();
    }

    const kvg_u32 miter_limit = (kvg_u32)hwsimd_float_to_half(stroke->miter_limit);

    return (kvg__style){
        .flags = style | join | start_cap | end_cap | miter_limit,
        .line_width = stroke->width,
    };
}

static kvg_result kvg__encoder_init(
    kvg__encoder ** const encoder,
    const kvg_size capacity,
    const kvg_size buffer_len,
    void * const buffer,
    kvg_size * const required_size
)
{
    *required_size = 0;
    *required_size += sizeof(kvg__encoder);
    *required_size = MEMS_ALIGN_FORWARD(*required_size, MEMS_ALIGN_DEFAULT);
    *required_size += capacity;

    if (buffer_len < *required_size) return kvg_alloc;

    kvg_size buffer_offset = 0;

    *encoder = (kvg__encoder *)((mems_ptr)buffer + buffer_offset);
    **encoder = (kvg__encoder){0};
    buffer_offset = MEMS_ALIGN_FORWARD(buffer_offset, MEMS_ALIGN_DEFAULT);

    mems_bump_alloc(
        &(*encoder)->arena,
        MEMS_ALIGN_DEFAULT,
        capacity
    );

    buffer_offset += capacity;
    KVG_ASSERT(buffer_offset == *required_size);

    return kvg_ok;
}

static kvg_result kvg__encoder_begin_path(
    kvg__encoder * encoder,
    kvg_size buffer_len,
    void * buffer
);

static kvg_result kvg__encoder_end_path(kvg__encoder * encoder);

static kvg_result kvg__encoder_move_to(
    kvg__encoder * encoder,
    float x0, float y0
);

static kvg_result kvg__encoder_line_to(
    kvg__encoder * encoder,
    float x1, float y1
);

static kvg_result kvg__encoder_quad_to(
    kvg__encoder * encoder,
    float x1, float y1,
    float x2, float y2
);

static kvg_result kvg__encoder_cubic_to(
    kvg__encoder * encoder,
    float x1, float y1,
    float x2, float y2,
    float x3, float y3
);

static kvg_result kvg__encoder_close(kvg__encoder * encoder);

#endif
#endif // KOIVG_IMPLEMENTATION
