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

#define KVG_ENSURE_GUARD(ctx, error, expr) do { \
    if (!(expr)) KVG_SET_ERROR(ctx, error); \
} while (0)

#define KVG_TRY_GUARD(ctx, expr) do { \
    const kvg_result _kvg_try_result = (expr); \
    if (_kvg_try_result != kvg_ok) KVG_SET_ERROR(ctx, _kvg_try_result); \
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

#define KVG_POINT_ZERO { .x = 0.0, .y = 0.0 }
#define KVG_POINT_MIN { .x = -(1.0 / 0.0), .y = -(1.0 / 0.0) }
#define KVG_POINT_MAX { .x = (1.0 / 0.0), .y = (1.0 / 0.0) }

typedef struct kvg_bounds
{
    kvg_point min;
    kvg_point max;
} kvg_bounds;

#define KVG_BOUNDS_ZERO { \
    .min = KVG_POINT_ZERO, \
    .max = KVG_POINT_ZERO, \
}

#define KVG_BOUNDS_EMPTY { \
    .min = KVG_POINT_MAX, \
    .max = KVG_POINT_MIN, \
}

#define KVG_BOUNDS_UNBOUNDED { \
    .min = KVG_POINT_MIN, \
    .max = KVG_POINT_MAX, \
}

typedef struct kvg_point_u16
{
    kvg_u16 x, y;
} kvg_point_u16;

#define KVG_POINT_U16_MAX { .x = 0 - 1, .y = 0 - 1 }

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

#define KVG_SCALE(x, y) { \
    .c = { x, 0.0, 0.0, y, 0.0, 0.0 } \
}
#define KVG_SCALE_UNIFORM(s) { \
    .c = { s, 0.0, 0.0, s, 0.0, 0.0 } \
}
#define KVG_TRANSLATE(x, y) { \
    .c = { 1.0, 0.0, 0.0, 1.0, x, y } \
}
#define KVG_TRANSLATE_UNIFORM(s) { \
    .c = { 1.0, 0.0, 0.0, 1.0, s, s } \
}
#define KVG_IDENTITY { \
    .c = { 1.0, 0.0, 0.0, 1.0, 0.0, 0.0 } \
}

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

typedef union kvg_brush_data
{
    kvg_color color;
    kvg_u32 index;
} kvg_brush_data;

typedef enum kvg_brush_kind_enum
{
    kvg_brush_kind_color = 0,
    kvg_brush_kind_index = 1,
} kvg_brush_kind_enum;
typedef kvg_u32 kvg_brush_kind;

typedef struct kvg_brush
{
    kvg_brush_kind kind;
    kvg_brush_data data;
} kvg_brush;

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
    kvg_compose_src_over = 0,
    kvg_compose_dst_over = 1,
    kvg_compose_src = 2,
    kvg_compose_dst = 3,
    kvg_compose_src_in = 4,
    kvg_compose_dst_in = 5,
    kvg_compose_src_out = 6,
    kvg_compose_dst_out = 7,
    kvg_compose_src_atop = 8,
    kvg_compose_dst_atop = 9,
    kvg_compose_xor = 10,
    kvg_compose_plus = 11,
    kvg_compose_plus_lighter = 12,
    kvg_compose_clear = 13,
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
    kvg_size path_capacity;
    kvg_size frame_capacity;
    kvg_size max_scopes;
} kvg_options;

typedef struct kvg_memory
{
    kvg_size path_bytes;
    kvg_size frame_bytes;
    kvg_size scopes_bytes;
} kvg_memory;

KVG_EXPORT void kvg_options_init(kvg_options * options);

KVG_EXPORT kvg_result kvg_api_init(
    kvg_api ** api,
    const kvg_options * options,
    kvg_size buffer_len,
    void * buffer,
    kvg_size * required_size
);

KVG_EXPORT kvg_result kvg_api_init_alloc(
    kvg_api ** api,
    const kvg_options * options,
    const mems_allocator * allocator
);

KVG_EXPORT void kvg_api_deinit_alloc(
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

KVG_EXPORT kvg_result kvg_set_object_opacity(float opacity);
KVG_EXPORT kvg_result kvg_set_object_mix(kvg_mix mix);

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
KVG_EXPORT kvg_result kvg_set_layer_opacity(float opacity);
KVG_EXPORT kvg_result kvg_set_layer_blend(kvg_mix mix, kvg_compose compose);
KVG_EXPORT kvg_result kvg_set_layer_mix(kvg_mix mix);
KVG_EXPORT kvg_result kvg_set_layer_compose(kvg_compose compose);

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

KVG_EXPORT kvg_result kvg_set_stroke(const kvg_stroke * stroke);
KVG_EXPORT kvg_result kvg_set_stroke_color(kvg_color color);
KVG_EXPORT kvg_result kvg_set_stroke_linear_gradient(const kvg_linear_gradient * gradient);
KVG_EXPORT kvg_result kvg_set_stroke_radial_gradient(const kvg_radial_gradient * gradient);
KVG_EXPORT kvg_result kvg_set_stroke_sweep_gradient(const kvg_sweep_gradient * gradient);
KVG_EXPORT kvg_result kvg_set_stroke_image(const kvg_image * image);
KVG_EXPORT kvg_result kvg_set_stroke_texture(const kvg_texture * texture);

KVG_EXPORT kvg_bool kvg_color_is_hdr(kvg_color color);
KVG_EXPORT kvg_rgba8 kvg_color_to_rgba8(kvg_color color);
KVG_EXPORT kvg_u32 kvg_color_pack_sdr(kvg_color color);
KVG_EXPORT kvg_color kvg_rgba8_to_color(kvg_rgba8 color);
KVG_EXPORT kvg_u32 kvg_rgba8_pack(kvg_rgba8 color);
KVG_EXPORT kvg_rgba8 kvg_rgba8_unpack(kvg_u32 color);

KVG_EXPORT kvg_point kvg_point_create(float x, float y);
KVG_EXPORT kvg_bool kvg_point_equal(kvg_point a, kvg_point b);
KVG_EXPORT kvg_point kvg_point_min(kvg_point a, kvg_point b);
KVG_EXPORT kvg_point kvg_point_max(kvg_point a, kvg_point b);
KVG_EXPORT kvg_point kvg_point_add(kvg_point a, kvg_point b);
KVG_EXPORT kvg_point kvg_point_sub(kvg_point a, kvg_point b);
KVG_EXPORT kvg_point kvg_point_div(kvg_point a, kvg_point b);
KVG_EXPORT kvg_point kvg_point_div_scalar(kvg_point a, float v);
KVG_EXPORT kvg_point kvg_point_mul(kvg_point a, kvg_point b);
KVG_EXPORT kvg_point kvg_point_mul_scalar(kvg_point a, float v);
KVG_EXPORT kvg_point kvg_point_normalize(kvg_point a);
KVG_EXPORT kvg_point kvg_point_midpoint(kvg_point a, kvg_point b);
KVG_EXPORT kvg_point kvg_point_lerp(kvg_point a, kvg_point b, float t);
KVG_EXPORT float kvg_point_dot(kvg_point a, kvg_point b);
KVG_EXPORT float kvg_point_length(kvg_point a);
KVG_EXPORT float kvg_point_length_squared(kvg_point a);
KVG_EXPORT kvg_point kvg_point_rotate(kvg_point p, float angle);
KVG_EXPORT kvg_point kvg_point_transform(kvg_point p, const kvg_transform * z);

KVG_EXPORT kvg_point_u16 kvg_point_u16_add(kvg_point_u16 a, kvg_point_u16 b);
KVG_EXPORT kvg_point_u16 kvg_point_u16_sub(kvg_point_u16 a, kvg_point_u16 b);
KVG_EXPORT kvg_point_u16 kvg_point_u16_mul(kvg_point_u16 a, kvg_point_u16 b);
KVG_EXPORT kvg_point_u16 kvg_point_u16_div(kvg_point_u16 a, kvg_point_u16 b);
KVG_EXPORT kvg_point_u16 kvg_point_u16_grid_location(kvg_point_u16 grid, kvg_size index);

KVG_EXPORT void kvg_bounds_init(kvg_bounds * bounds, float x0, float y0, float x1, float y1);
KVG_EXPORT float kvg_bounds_area(const kvg_bounds * bounds);
KVG_EXPORT void kvg_bounds_translate_in_place(kvg_bounds * bounds, kvg_point point);
KVG_EXPORT void kvg_bounds_extend_point_in_place(kvg_bounds * bounds, kvg_point point);
KVG_EXPORT void kvg_bounds_transform_in_place(kvg_bounds * bounds, const kvg_transform * transform);
KVG_EXPORT void kvg_bounds_inflate_in_place(kvg_bounds * bounds, kvg_point point);
KVG_EXPORT void kvg_bounds_extend_in_place(kvg_bounds * bounds, const kvg_bounds * other);
KVG_EXPORT void kvg_bounds_intersect_in_place(kvg_bounds * bounds, const kvg_bounds * other);

KVG_EXPORT kvg_bool kvg_transform_equal(const kvg_transform * a, const kvg_transform * b);
KVG_EXPORT kvg_bool kvg_transform_is_identity(const kvg_transform * transform);
KVG_EXPORT kvg_bool kvg_transform_is_scale_uniform(const kvg_transform * transform);
KVG_EXPORT float kvg_transform_get_scale_x(const kvg_transform * transform);
KVG_EXPORT float kvg_transform_get_scale_y(const kvg_transform * transform);

KVG_EXPORT void kvg_transform_init_scale(kvg_transform * transform, float x, float y);
KVG_EXPORT void kvg_transform_init_scale_uniform(kvg_transform * transform, float s);
KVG_EXPORT void kvg_transform_init_translate(kvg_transform * transform, float x, float y);
KVG_EXPORT void kvg_transform_init_translate_uniform(kvg_transform * transform, float s);
KVG_EXPORT void kvg_transform_init_rotate(kvg_transform * transform, float r);

KVG_EXPORT void kvg_transform_scale(kvg_transform * transform, float x, float y);
KVG_EXPORT void kvg_transform_scale_uniform(kvg_transform * transform, float s);
KVG_EXPORT void kvg_transform_translate(kvg_transform * transform, float x, float y);
KVG_EXPORT void kvg_transform_translate_uniform(kvg_transform * transform, float s);
KVG_EXPORT void kvg_transform_rotate(kvg_transform * transform, float radians);

KVG_EXPORT void kvg_transform_then_scale(kvg_transform * transform, float x, float y);
KVG_EXPORT void kvg_transform_then_scale_uniform(kvg_transform * transform, float s);
KVG_EXPORT void kvg_transform_then_translate(kvg_transform * transform, float x, float y);
KVG_EXPORT void kvg_transform_then_translate_uniform(kvg_transform * transform, float s);
KVG_EXPORT void kvg_transform_then_rotate(kvg_transform * transform, float radians);

KVG_EXPORT void kvg_transform_apply_xy(const kvg_transform * transform, float * x, float * y);
KVG_EXPORT void kvg_transform_mul(kvg_transform * transform, const kvg_transform * other);
KVG_EXPORT void kvg_transform_mul_reverse(kvg_transform * transform, const kvg_transform * other);
KVG_EXPORT void kvg_transform_inverse(kvg_transform * transform);
KVG_EXPORT float kvg_transform_determinant(const kvg_transform * transform);
KVG_EXPORT void kvg_transform_unit_to_line(
    kvg_transform * transform,
    const kvg_line * line
);
KVG_EXPORT void kvg_transform_line_to_line(
    kvg_transform * transform,
    const kvg_line * from,
    const kvg_line * to
);

#endif // KOIVG_H

#ifdef KOIVG_IMPLEMENTATION
#ifndef KOIVG_IMPLEMENTED
#define KOIVG_IMPLEMENTED

typedef enum kvg__path_tag_enum
{
    kvg__path_tag_line_to = 1u,
    kvg__path_tag_quad_to = 2u,
    kvg__path_tag_cubic_to = 3u,
    kvg__path_tag_segment_mask = 3u,

    kvg__path_tag_subpath_start = 1u << 2u,
    kvg__path_tag_subpath_end = 1u << 3u,
    kvg__path_tag_subpath_closed = 1u << 4u,
    kvg__path_tag_path = 1u << 5u,
    kvg__path_tag_reserved0 = 1u << 6u,
    kvg__path_tag_reserved1 = 1u << 7u,
} kvg__path_tag_enum;
typedef kvg_u8 kvg__path_tag;

typedef struct kvg__path_monoid
{
    kvg_u32 segment_index;
    kvg_u32 segment_offset;
    kvg_u32 path_index;
    kvg_u32 subpath_start;
} kvg__path_monoid;

typedef enum kvg__coverage_tag_enum
{
    // bits 0-2 - coverage type
    kvg__coverage_tag_none = 0u,
    kvg__coverage_tag_path = 1u,
    kvg__coverage_tag_blur = 2u,
    kvg__coverage_tag_mask = 3u,
    kvg__coverage_tag_slug = 4u,
    kvg__coverage_tag_rectangle = 5u,
    kvg__coverage_tag_kind_mask = 7u,

    kvg__coverage_tag_style = 1u << 3u,
    kvg__coverage_tag_fill = 1u << 4u,
    kvg__coverage_tag_stroke = 1u << 5u,
    kvg__coverage_tag_previous = 1u << 6u,
    kvg__coverage_tag_transform = 1u << 7u,
} kvg__coverage_tag_enum;
typedef kvg_u8 kvg__coverage_tag;

typedef struct kvg__coverage_monoid
{
    kvg_u32 transform_index;     // Σ TRANSFORM                    (−1 at use)
    kvg_u32 fill_style_index;    // Σ STYLE & FILL                 (−1 at use)
    kvg_u32 stroke_style_index;  // Σ STYLE & STROKE               (+ stroke_base − 1 at use)
    kvg_u32 path_index;          // Σ kind == path & !PREVIOUS
    kvg_u32 data_offset;         // Σ data_size(kind) & !PREVIOUS  (vec4<u32> units)
} kvg__coverage_monoid;

typedef enum kvg__draw_tag_enum
{
    // bits 0-3 - draw kind
    kvg__draw_tag_none = 0u,
    kvg__draw_tag_solid = 1u,
    kvg__draw_tag_linear_gradient = 2u,
    kvg__draw_tag_radial_gradient = 3u,
    kvg__draw_tag_sweep_gradient = 4u,
    kvg__draw_tag_image = 5u,
    kvg__draw_tag_external_texture = 6u,
    kvg__draw_tag_begin_layer = 7u,
    kvg__draw_tag_end_layer = 8u,
    kvg__draw_tag_kind_mask = 0xfu,

    // bits 4-7 - flags
    kvg__draw_tag_coarse = 1u << 4u,  // 0 = fast path, 1 = coarse path
    kvg__draw_tag_brush_transform = 1u << 5u,
    kvg__draw_tag_hdr = 1u << 6u,
    // opacity < 1: one more f32 paint word (solid colors fold it into alpha)
    kvg__draw_tag_opacity = 1u << 7u,

    // bits 8-23 - reserved

    // bits 24-31 - blend: mix in 24-27, compose in 28-31. 0 = normal +
    // src-over, the only blend the fast path supports.
    kvg__draw_tag_mix_shift = 24u,
    kvg__draw_tag_mix_mask = 0xfu << 24u,
    kvg__draw_tag_compose_shift = 28u,
    kvg__draw_tag_compose_mask = 0xfu << 28u,
    kvg__draw_tag_blend_mask = 0xffu << 24u,
} kvg__draw_tag_enum;
typedef kvg_u32 kvg__draw_tag;

static kvg_u32 kvg__draw_tag_paint_size(const kvg__draw_tag tag)
{
    const kvg_u32 kind = tag & kvg__draw_tag_kind_mask;
    const kvg_u32 opacity = (tag & kvg__draw_tag_opacity) ? 1 : 0;

    switch (kind)
    {
        case kvg__draw_tag_none:
        case kvg__draw_tag_begin_layer:
        case kvg__draw_tag_end_layer: return opacity;
        case kvg__draw_tag_solid: return ((tag & kvg__draw_tag_hdr) ? 2 : 1) + opacity;
        default: return 1 + opacity;
    }
}

typedef struct kvg__draw_monoid
{
    kvg_u32 paint_offset;           // Σ kvg__draw_tag_paint_size  (u32 words)
    kvg_u32 brush_transform_index;  // Σ BRUSH_TRANSFORM  (−1 at use)
    kvg_u32 layer_index;            // Σ kind ∈ {begin_layer, end_layer}  — compaction lane for pairing
} kvg__draw_monoid;

typedef struct kvg__draw_desc
{
    kvg__coverage_tag kind;
    const kvg_transform * transform;

    kvg_fill_kind fill;
    kvg_brush fill_brush;
    const kvg_transform * fill_brush_transform;

    const kvg_stroke * stroke;
    kvg_brush stroke_brush;
    const kvg_transform * stroke_brush_transform;

    kvg_mix mix;
    float opacity;
} kvg__draw_desc;

typedef struct kvg__layer_monoid
{
    kvg_u32 pops;
    kvg_u32 pushes;
} kvg__layer_monoid;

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

#define HWDS_SEGMENT_LIST_DECLARATION
#define HWDS_SEGMENT_LIST_IMPLEMENTATION
#define HWDS_NAME kvg__styles
#define HWDS_ITEM kvg__style
#include "hw_ds.h"

#define HWDS_SEGMENT_LIST_DECLARATION
#define HWDS_SEGMENT_LIST_IMPLEMENTATION
#define HWDS_NAME kvg__transforms
#define HWDS_ITEM kvg_transform
#include "hw_ds.h"

#define HWDS_SEGMENT_LIST_DECLARATION
#define HWDS_SEGMENT_LIST_IMPLEMENTATION
#define HWDS_NAME kvg__path_tags
#define HWDS_ITEM kvg__path_tag
#include "hw_ds.h"

#define HWDS_SEGMENT_LIST_DECLARATION
#define HWDS_SEGMENT_LIST_IMPLEMENTATION
#define HWDS_NAME kvg__coverage_tags
#define HWDS_ITEM kvg__coverage_tag
#include "hw_ds.h"

#define HWDS_SEGMENT_LIST_DECLARATION
#define HWDS_SEGMENT_LIST_IMPLEMENTATION
#define HWDS_NAME kvg__draw_tags
#define HWDS_ITEM kvg__draw_tag
#include "hw_ds.h"

#define HWDS_SEGMENT_LIST_DECLARATION
#define HWDS_SEGMENT_LIST_IMPLEMENTATION
#define HWDS_NAME kvg__draw_paints
#define HWDS_ITEM kvg_u32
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
    mems_allocator allocator;

    kvg__path_tags path_tags;
    kvg__coverage_tags coverage_tags;
    kvg__draw_tags draw_tags;
    kvg__draw_paints draw_paints;
    kvg__points points;

    kvg__transforms transforms;
    kvg__transforms brush_transforms;

    kvg__styles fill_styles;
    kvg__styles stroke_styles;

    kvg_size paths_n;
} kvg__encoder;

typedef enum kvg__path_builder_state_enum
{
    kvg__path_builder_state_init = 0,
    kvg__path_builder_state_move_to = 1,
    kvg__path_builder_state_draw = 2,
} kvg__path_builder_state_enum;
typedef kvg_u32 kvg__path_builder_state;

typedef struct kvg__path_builder
{
    mems_allocator allocator;
    kvg__path_tags tags;
    kvg__points points;
    kvg__path_builder_state state;
    kvg__path_tag * subpath_start;
    kvg_point * start_point;
    kvg_result last_error;
} kvg__path_builder;

typedef struct kvg__scope
{
    const char * name;
    kvg_transform transform;
    kvg_fill_kind fill;
    kvg_stroke stroke;
    kvg_brush brushes[2];
    kvg_mix object_mix;
    float object_opacity;
} kvg__scope;

#define HWDS_LIST_DECLARATION
#define HWDS_LIST_IMPLEMENTATION
#define HWDS_NAME kvg__scopes
#define HWDS_ITEM kvg__scope
#include "hw_ds.h"

typedef struct kvg__device
{
    koi_texture2d target;
    koi_texture2d swap;
    koi_texture2d_array atlas;
} kvg__device;

typedef enum kvg__api_state_enum
{
    // bits 0-1 - api state
    kvg__api_state_init = 0u,
    kvg__api_state_frame = 1u,
    kvg__api_state_draw = 2u,
    kvg__api_state_mask = 3u,

    // bits 2-4 - draw state
    kvg__api_state_draw_init = 0u << 2u,
    kvg__api_state_draw_path = 1u << 2u,
    kvg__api_state_draw_clip = 2u << 2u,
    kvg__api_state_draw_mask = 3u << 2u,
} kvg__api_state_enum;
typedef kvg_u32 kvg__api_state;

struct kvg_api
{
    kvg_options options;
    kvg_memory memory;
    void * buffer;

    kvg__api_state state;
    kvg__device device;
    mems_bump path_arena;
    mems_allocator path_allocator;
    kvg__path_builder path_builder;

    mems_bump frame_arena;
    mems_allocator frame_allocator;
    kvg__encoder encoder;
    kvg__scopes scopes;

    kvg_result last_error;
};

#define KVG__NEAR_ZERO_TOLERANCE (1.0 / (float)(1 << 12))

/*************** FUNCTIONS *****************/

KVG_INLINE kvg_u32 kvg__ctz(kvg_u32 n)
{
    if (n == 0) return 32;
    int count = 0;
    while ((n & 1) == 0) {
        n >>= 1;
        count++;
    }
    return count;
}

KVG_INLINE kvg_u32 kvg__sat_mul(kvg_u32 a, kvg_u32 b)
{
#ifdef __has_builtin
#if __has_builtin(__builtin_mul_overflow)
#define KVG_SAT_MUL_EXISTS

    kvg_u32 c;
    if (__builtin_mul_overflow(a, b, &c)) return ((kvg_u32)0 - 1);
    return c;

#endif
#endif

#ifndef KVG_SAT_MUL_EXISTS

    if (a > 0 && b > 0 && a > ((kvg_u32)0 - (kvg_u32)1) / b) return ((kvg_u32)0 - (kvg_u32)1);
    return a * b;

#endif

}

KVG_INLINE void kvg__sincosf(const float angle, float * const s, float * const c)
{
#if (defined(__GNU_LIBRARY__) || defined(__GLIBC__)) && defined(_GNU_SOURCE)
    sincosf(angle, s, c);
#elif defined(__APPLE__)
    __sincosf(angle, s, c);
#else
    *s = KVG_SINF(angle);
    *c = KVG_COSF(angle);
#endif
}

static kvg_result kvg__result_from_hwds(const hwds_result result)
{
    switch (result)
    {
        case hwds_ok: return kvg_ok;
        case hwds_error: return kvg_error;
        case hwds_alloc: return kvg_alloc;
        default: KVG_ABORT();
    }
}

static void kvg__api_set_state(const kvg__api_state state)
{
    kvg_api * const api = kvg_get_api();
    api->state &= ~kvg__api_state_mask;
    api->state |= state & kvg__api_state_mask;
}

static void kvg__api_set_draw_state(const kvg__api_state state)
{
    kvg_api * const api = kvg_get_api();
    api->state &= ~kvg__api_state_draw_mask;
    api->state |= state & kvg__api_state_draw_mask;
}

static kvg__api_state kvg__api_get_state()
{
    return kvg_get_api()->state & kvg__api_state_mask;
}

static kvg__api_state kvg__api_get_draw_state()
{
    return kvg_get_api()->state & kvg__api_state_draw_mask;
}

static kvg__scope * kvg__api_get_current_scope()
{
    kvg_api * const api = kvg_get_api();
    return api->scopes.items + (api->scopes.len - 1);
}

static kvg_bool kvg__stroke_has_width(const kvg_stroke * const stroke)
{
    return stroke->width > 0.0f;
}

static kvg_bool kvg__stroke_has_dashes(const kvg_stroke * const stroke)
{
    return kvg__stroke_has_width(stroke) && stroke->dashes_len > 0;
}

static kvg_bool kvg__scope_has_fill(const kvg__scope * const scope)
{
    return scope->fill != kvg_fill_none;
}

static kvg_bool kvg__scope_has_stroke(const kvg__scope * const scope)
{
    return kvg__stroke_has_width(&scope->stroke);
}

static kvg_bool kvg__scope_has_dashes(const kvg__scope * const scope)
{
    return kvg__scope_has_stroke(scope) && kvg__stroke_has_dashes(&scope->stroke);
}

static kvg_bool kvg__style_equal(const kvg__style a, const kvg__style b)
{
    return a.flags == b.flags && a.line_width == b.line_width;
}

static kvg__style kvg__style_from_fill(kvg_fill_kind fill);

static kvg__style kvg__style_from_stroke(const kvg_stroke * stroke);

static kvg_result kvg__path_builder_init(
    kvg__path_builder * builder,
    const mems_allocator * allocator
);

static kvg_result kvg__path_builder_move_to(
    kvg__path_builder * builder,
    float x0, float y0
);

static kvg_result kvg__path_builder_line_to(
    kvg__path_builder * builder,
    float x1, float y1
);

static kvg_result kvg__path_builder_quad_to(
    kvg__path_builder * builder,
    float x1, float y1,
    float x2, float y2
);

static kvg_result kvg__path_builder_cubic_to(
    kvg__path_builder * builder,
    float x1, float y1,
    float x2, float y2,
    float x3, float y3
);

static kvg_result kvg__path_builder_close(kvg__path_builder * builder);

static kvg_result kvg__path_builder_subpath_finish(kvg__path_builder * builder);

static kvg_result kvg__path_builder_finish(kvg__path_builder * builder);

static kvg_result kvg__encoder_init(
    kvg__encoder * encoder,
    const mems_allocator * allocator
);

static kvg_result kvg__encoder_push_fill_style(
    kvg__encoder * encoder,
    kvg_fill_kind kind,
    kvg_bool * pushed
);

static kvg_result kvg__encoder_push_stroke_style(
    kvg__encoder * encoder,
    const kvg_stroke * stroke,
    kvg_bool * pushed
);

static kvg_result kvg__encoder_push_transform(
    kvg__encoder * encoder,
    const kvg_transform * transform,
    kvg_bool * pushed
);

static kvg_result kvg__encoder_push_path(
    kvg__encoder * encoder,
    const kvg__path_tags * tags,
    const kvg__points * points
);

static kvg_result kvg__encoder_push_brush_transform(
    kvg__encoder * encoder,
    const kvg_transform * transform,
    kvg_bool * pushed
);

static kvg_result kvg__encoder_push_draw(
    kvg__encoder * encoder,
    kvg_brush brush,
    const kvg_transform * brush_transform,
    kvg_mix mix,
    float opacity
);

static kvg_result kvg__encoder_push_layer(
    kvg__encoder * encoder,
    kvg__draw_tag kind,
    kvg_mix mix,
    kvg_compose compose,
    float opacity
);

static kvg_result kvg__encoder_draw(
    kvg__encoder * encoder,
    const kvg__draw_desc * desc
);


static kvg_bool kvg__global_api_is_set = kvg_false;
static kvg_api * kvg__global_api = KVG_NULL;

/************** PUBLIC API ***************/

KVG_EXPORT kvg_result kvg_api_init(
    kvg_api ** const api,
    const kvg_options * const options,
    const kvg_size buffer_len,
    void * const buffer,
    kvg_size * const required_size
)
{
    kvg_options options2 = *options;
    kvg_options_init(&options2);

    kvg_memory memory = (kvg_memory){0};

    memory.path_bytes = options2.path_capacity;
    memory.frame_bytes = options2.frame_capacity;

    KVG_ENSURE(kvg__scopes_init(
        KVG_NULL,
        options2.max_scopes,
        0,
        KVG_NULL,
        &memory.scopes_bytes
    ) == kvg_alloc);

    *required_size = 0;
    *required_size += sizeof(kvg_api);
    *required_size = MEMS_ALIGN_FORWARD(*required_size, MEMS_ALIGN_DEFAULT);
    *required_size += memory.path_bytes;
    *required_size = MEMS_ALIGN_FORWARD(*required_size, MEMS_ALIGN_DEFAULT);
    *required_size += memory.frame_bytes;
    *required_size = MEMS_ALIGN_FORWARD(*required_size, MEMS_ALIGN_DEFAULT);
    *required_size += memory.scopes_bytes;

    if (buffer_len < *required_size) return kvg_alloc;

    kvg_size buffer_offset = 0;

    *api = (kvg_api *)((mems_ptr)buffer + buffer_offset);
    **api = (kvg_api){
        .memory = memory,
        .buffer = buffer,
    };

    buffer_offset += sizeof(kvg_api);
    buffer_offset = MEMS_ALIGN_FORWARD(buffer_offset, MEMS_ALIGN_DEFAULT);

    mems_bump_init(
        &(*api)->path_arena,
        memory.path_bytes,
        (void *)((mems_ptr)buffer + buffer_offset)
    );
    mems_bump_allocator_init(
        &(*api)->path_arena,
        &(*api)->path_allocator
    );

    buffer_offset += memory.path_bytes;
    buffer_offset = MEMS_ALIGN_FORWARD(buffer_offset, MEMS_ALIGN_DEFAULT);

    mems_bump_init(
        &(*api)->frame_arena,
        memory.frame_bytes,
        (void *)((mems_ptr)buffer + buffer_offset)
    );
    mems_bump_allocator_init(
        &(*api)->frame_arena,
        &(*api)->frame_allocator
    );

    buffer_offset += memory.frame_bytes;
    buffer_offset = MEMS_ALIGN_FORWARD(buffer_offset, MEMS_ALIGN_DEFAULT);

    KVG_ENSURE(kvg__scopes_init(
        &(*api)->scopes,
        options2.max_scopes,
        memory.scopes_bytes,
        (void *)((mems_ptr)buffer + buffer_offset),
        &memory.scopes_bytes
    ) == kvg_ok);

    buffer_offset += memory.scopes_bytes;
    KVG_ASSERT(buffer_offset == *required_size);

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_api_init_alloc(
    kvg_api ** const api,
    const kvg_options * const options,
    const mems_allocator * const allocator
)
{
    kvg_size required_size;
    KVG_ENSURE(kvg_api_init(
        api,
        options,
        0,
        KVG_NULL,
        &required_size
    ) == kvg_alloc);

    void * const buffer = mems_allocator_alloc(
        allocator,
        MEMS_ALIGN_DEFAULT,
        required_size
    );
    if (buffer == KVG_NULL) return kvg_alloc;

    return kvg_api_init(
        api,
        options,
        required_size,
        buffer,
        &required_size
    );
}

KVG_EXPORT void kvg_api_deinit_alloc(
    kvg_api * const api,
    const mems_allocator * const allocator
)
{
    mems_allocator_free(allocator, api->buffer);
}

KVG_EXPORT kvg_bool kvg_color_is_hdr(const kvg_color color)
{
    return color.c[0] > 1.0 || color.c[1] > 1.0 || color.c[2] > 1.0 || color.c[3] > 1.0;
}

KVG_INLINE kvg_u8 kvg__color_quantize8_component(float component)
{
    return (kvg_u8)(KVG_CLAMP(component, 0.0, 1.0) * 255.0);
}

KVG_EXPORT kvg_rgba8 kvg_color_to_rgba8(kvg_color color)
{
    return (kvg_rgba8){
        .r = kvg__color_quantize8_component(color.s.r),
        .g = kvg__color_quantize8_component(color.s.g),
        .b = kvg__color_quantize8_component(color.s.b),
        .a = kvg__color_quantize8_component(color.s.a),
    };
}

KVG_EXPORT kvg_u32 kvg_color_pack_sdr(const kvg_color color)
{
    return (kvg_u32)kvg__color_quantize8_component(color.s.r) |
        ((kvg_u32)kvg__color_quantize8_component(color.s.g) << 8u) |
        ((kvg_u32)kvg__color_quantize8_component(color.s.b) << 16u) |
        ((kvg_u32)kvg__color_quantize8_component(color.s.a) << 24u);
}

KVG_EXPORT kvg_color kvg_rgba8_to_color(kvg_rgba8 color)
{
    return (kvg_color){
        .s.r = (float)color.r / 255.0f,
        .s.g = (float)color.g / 255.0f,
        .s.b = (float)color.b / 255.0f,
        .s.a = (float)color.a / 255.0f,
    };
}

KVG_EXPORT kvg_u32 kvg_rgba8_pack(kvg_rgba8 color)
{
    return (kvg_u32)color.r |
        (kvg_u32)color.g << 8u |
        (kvg_u32)color.b << 16u |
        (kvg_u32)color.a << 24u;
}

KVG_EXPORT kvg_rgba8 kvg_rgba8_unpack(kvg_u32 color)
{
    return (kvg_rgba8){
        .r = color << 24u >> 24u,
        .g = color << 16u >> 24u,
        .b = color << 8u >> 24u,
        .a = color >> 24u,
    };
}

KVG_EXPORT kvg_point kvg_point_create(const float x, const float y)
{
    return (kvg_point){ .x = x, .y = y };
}

KVG_EXPORT kvg_bool kvg_point_equal(const kvg_point a, const kvg_point b)
{
    return a.x == b.x && a.y == b.y;
}

KVG_EXPORT kvg_point kvg_point_min(const kvg_point a, const kvg_point b)
{
    return (kvg_point) {
        .x = KVG_MIN(a.x, b.x),
        .y = KVG_MIN(a.y, b.y),
    };
}

KVG_EXPORT kvg_point kvg_point_max(const kvg_point a, const kvg_point b)
{
    return (kvg_point) {
        .x = KVG_MAX(a.x, b.x),
        .y = KVG_MAX(a.y, b.y),
    };
}

KVG_EXPORT kvg_point kvg_point_add(const kvg_point a, const kvg_point b)
{
    return (kvg_point) {
        .x = a.x + b.x,
        .y = a.y + b.y,
    };
}

KVG_EXPORT kvg_point kvg_point_sub(const kvg_point a, const kvg_point b)
{
    return (kvg_point) {
        .x = a.x - b.x,
        .y = a.y - b.y,
    };
}

KVG_EXPORT kvg_point kvg_point_mul(const kvg_point a, const kvg_point b)
{
    return (kvg_point) {
        .x = a.x * b.x,
        .y = a.y * b.y,
    };
}


KVG_EXPORT kvg_point kvg_point_mul_scalar(const kvg_point a, const float v)
{
    return (kvg_point) {
        .x = a.x * v,
        .y = a.y * v,
    };
}

KVG_EXPORT kvg_point kvg_point_div(const kvg_point a, const kvg_point b)
{
    return (kvg_point) {
        .x = a.x / b.x,
        .y = a.y / b.y,
    };
}

KVG_EXPORT kvg_point kvg_point_div_scalar(const kvg_point a, const float v)
{
    return (kvg_point) {
        .x = a.x / v,
        .y = a.y / v,
    };
}

KVG_EXPORT kvg_point kvg_point_normalize(const kvg_point a)
{
    return kvg_point_div_scalar(a, kvg_point_length(a));
}

KVG_EXPORT kvg_point kvg_point_midpoint(const kvg_point a, const kvg_point b)
{
    return kvg_point_mul_scalar(
        kvg_point_add(a, b),
        0.5f
    );
}

KVG_EXPORT kvg_point kvg_point_lerp(kvg_point a, kvg_point b, float t)
{
    return (kvg_point){
        .x = a.x + (b.x - a.x) * t,
        .y = a.y + (b.y - a.y) * t,
    };
}

KVG_EXPORT float kvg_point_dot(const kvg_point a, const kvg_point b)
{
    return a.x * b.x + a.y * b.y;
}

KVG_EXPORT float kvg_point_length(const kvg_point a)
{
    return hypotf(a.x, a.y);
}

KVG_EXPORT float kvg_point_length_squared(const kvg_point a)
{
    return kvg_point_dot(a, a);
}

KVG_EXPORT kvg_point kvg_point_rotate(const kvg_point p, const float angle)
{
    float angle_sin, angle_cos;
    KVG_SINCOSF(angle, &angle_sin, &angle_cos);

    return (kvg_point){
        .x = p.x * angle_cos - p.y * angle_sin,
        .y = p.x * angle_sin + p.y * angle_cos,
    };
}

KVG_EXPORT kvg_point kvg_point_transform(const kvg_point p, const kvg_transform * const z)
{
    const float x = z->c[0] * p.x + z->c[2] * p.y + z->c[4];
    const float y = z->c[1] * p.x + z->c[3] * p.y + z->c[5];

    return (kvg_point){
        .x = x,
        .y = y,
    };
}

KVG_EXPORT kvg_point_u16 kvg_point_u16_add(kvg_point_u16 a, kvg_point_u16 b)
{
    return (kvg_point_u16){
        .x = a.x + b.x,
        .y = a.y + b.y,
    };
}

KVG_EXPORT kvg_point_u16 kvg_point_u16_sub(kvg_point_u16 a, kvg_point_u16 b)
{
    return (kvg_point_u16){
        .x = a.x - b.x,
        .y = a.y - b.y,
    };
}

KVG_EXPORT kvg_point_u16 kvg_point_u16_mul(const kvg_point_u16 a, const kvg_point_u16 b)
{
    return (kvg_point_u16){
        .x = a.x * b.x,
        .y = a.y * b.y,
    };
}

KVG_EXPORT kvg_point_u16 kvg_point_u16_div(kvg_point_u16 a, kvg_point_u16 b)
{
    return (kvg_point_u16){
        .x = a.x / b.x,
        .y = a.y / b.y,
    };
}

KVG_EXPORT kvg_point_u16 kvg_point_u16_grid_location(const kvg_point_u16 grid, const kvg_size index)
{
    return (kvg_point_u16){
        .x = index % grid.x,
        .y = index / grid.x,
    };
}

KVG_EXPORT void kvg_bounds_init(kvg_bounds * bounds, float x0, float y0, float x1, float y1)
{
    bounds->min = (kvg_point){
        .x = KVG_MIN(x0, x1),
        .y = KVG_MIN(y0, y1),
    };

    bounds->max = (kvg_point){
        .x = KVG_MAX(x0, x1),
        .y = KVG_MAX(y0, y1),
    };
}

KVG_EXPORT float kvg_bounds_area(const kvg_bounds * const bounds)
{
    return (bounds->max.x - bounds->min.x) * (bounds->max.y - bounds->min.y);
}

KVG_EXPORT void kvg_bounds_translate_in_place(kvg_bounds * const bounds, const kvg_point translate)
{
    bounds->min = kvg_point_add(bounds->min, translate);
    bounds->max = kvg_point_add(bounds->max, translate);
}

KVG_EXPORT void kvg_bounds_extend_point_in_place(kvg_bounds * bounds, const kvg_point point)
{
    bounds->min = kvg_point_min(bounds->min, point);
    bounds->max = kvg_point_max(bounds->max, point);
}

KVG_EXPORT void kvg_bounds_transform_in_place(kvg_bounds * const bounds, const kvg_transform * const transform)
{
    const kvg_point p0 = kvg_point_transform(bounds->min, transform);
    const kvg_point p1 = kvg_point_transform(bounds->max, transform);

    kvg_bounds_init(bounds, p0.x, p0.y, p1.x, p1.y);
}

KVG_EXPORT void kvg_bounds_inflate_in_place(kvg_bounds * const bounds, const kvg_point point)
{
    bounds->min = kvg_point_sub(bounds->min, point);
    bounds->max = kvg_point_add(bounds->max, point);
}


KVG_EXPORT void kvg_bounds_extend_in_place(kvg_bounds * const bounds, const kvg_bounds * const other)
{
    bounds->min = kvg_point_min(bounds->min, other->min);
    bounds->max = kvg_point_max(bounds->max, other->max);
}

KVG_EXPORT void kvg_bounds_intersect_in_place(kvg_bounds * const bounds, const kvg_bounds * const other)
{
    const kvg_point p0 = kvg_point_max(bounds->min, other->min);
    const kvg_point p1 = kvg_point_min(bounds->max, other->max);

    if (p0.x < p1.x && p0.y < p1.y)
    {
        bounds->min = p0;
        bounds->max = p1;
        return;
    }

    *bounds = (kvg_bounds)KVG_BOUNDS_ZERO;
}

KVG_EXPORT kvg_bool kvg_transform_equal(const kvg_transform * const a, const kvg_transform * const b)
{
    return KVG_MEMCMP(a, b, sizeof(kvg_transform)) == 0;
}

KVG_EXPORT kvg_bool kvg_transform_is_identity(const kvg_transform * transform)
{
    return transform->c[0] == 1.0 &&
        transform->c[1] == 0.0 &&
        transform->c[2] == 0.0 &&
        transform->c[3] == 1.0 &&
        transform->c[4] == 0.0 &&
        transform->c[5] == 0.0;
}

KVG_EXPORT kvg_bool kvg_transform_is_scale_uniform(const kvg_transform * const transform)
{
    return KVG_FABSF(transform->c[0] - transform->c[3]) < KVG__NEAR_ZERO_TOLERANCE;
}

KVG_EXPORT float kvg_transform_get_scale_x(const kvg_transform * const transform)
{
    return KVG_SQRTF(
        (transform->c[0] * transform->c[0]) + (transform->c[1] * transform->c[1])
    );
}

KVG_EXPORT float kvg_transform_get_scale_y(const kvg_transform * const transform)
{
    return KVG_SQRTF(
        (transform->c[2] * transform->c[2]) + (transform->c[3] * transform->c[3])
    );
}

KVG_EXPORT void kvg_transform_init_scale(kvg_transform * const transform, const float x, const float y)
{
    *transform = (kvg_transform)KVG_SCALE(x, y);
}

KVG_EXPORT void kvg_transform_init_scale_uniform(kvg_transform * const transform, const float s)
{
    *transform = (kvg_transform)KVG_SCALE_UNIFORM(s);
}

KVG_EXPORT void kvg_transform_init_translate(kvg_transform * const transform, const float x, const float y)
{
    *transform = (kvg_transform)KVG_TRANSLATE(x, y);
}

KVG_EXPORT void kvg_transform_init_translate_uniform(kvg_transform * const transform, const float s)
{
    *transform = (kvg_transform)KVG_TRANSLATE_UNIFORM(s);
}

KVG_EXPORT void kvg_transform_init_rotate(kvg_transform * const transform, const float r)
{
    float s, c;
    KVG_SINCOSF(r, &s, &c);

    transform->c[0] = c;
    transform->c[1] = s;
    transform->c[2] = -s;
    transform->c[3] = c;
    transform->c[4] = 0.0;
    transform->c[5] = 0.0;
}

KVG_EXPORT void kvg_transform_scale(kvg_transform * const transform, const float x, const float y)
{
    kvg_transform_mul(transform, &(kvg_transform)KVG_SCALE(x, y));
}

KVG_EXPORT void kvg_transform_scale_uniform(kvg_transform * const transform, const float s)
{
    kvg_transform_mul(transform, &(kvg_transform)KVG_SCALE_UNIFORM(s));
}

KVG_EXPORT void kvg_transform_translate(kvg_transform * const transform, const float x, const float y)
{
    kvg_transform_mul(transform, &(kvg_transform)KVG_TRANSLATE(x, y));
}

KVG_EXPORT void kvg_transform_translate_uniform(kvg_transform * const transform, const float s)
{
    kvg_transform_mul(transform, &(kvg_transform)KVG_TRANSLATE_UNIFORM(s));
}

KVG_EXPORT void kvg_transform_rotate(kvg_transform * const transform, const float radians)
{
    kvg_transform rot;
    kvg_transform_init_rotate(&rot, radians);
    kvg_transform_mul(transform, &rot);
}

KVG_EXPORT void kvg_transform_then_scale(kvg_transform * const transform, const float x, const float y)
{
    kvg_transform_mul_reverse(transform, &(kvg_transform)KVG_SCALE(x, y));
}

KVG_EXPORT void kvg_transform_then_scale_uniform(kvg_transform * const transform, const float s)
{
    kvg_transform_mul_reverse(transform, &(kvg_transform)KVG_SCALE_UNIFORM(s));
}

KVG_EXPORT void kvg_transform_then_translate(kvg_transform * const transform, const float x, const float y)
{
    kvg_transform_mul_reverse(transform, &(kvg_transform)KVG_TRANSLATE(x, y));
}

KVG_EXPORT void kvg_transform_then_translate_uniform(kvg_transform * const transform, const float s)
{
    kvg_transform_mul_reverse(transform, &(kvg_transform)KVG_TRANSLATE_UNIFORM(s));
}

KVG_EXPORT void kvg_transform_then_rotate(kvg_transform * const transform, const float radians)
{
    kvg_transform rot;
    kvg_transform_init_rotate(&rot, radians);
    kvg_transform_mul_reverse(transform, &rot);
}

KVG_EXPORT void kvg_transform_apply_xy(const kvg_transform * const transform, float * const x, float * const y)
{
    const float tx = *x;
    const float ty = *y;

    *x = transform->c[0] * tx + transform->c[2] * ty + transform->c[4];
    *y = transform->c[1] * tx + transform->c[3] * ty + transform->c[5];
}

KVG_EXPORT void kvg_transform_mul(kvg_transform * const transform, const kvg_transform * const other)
{
    const float c0 = transform->c[0];
    const float c1 = transform->c[1];
    const float c2 = transform->c[2];
    const float c3 = transform->c[3];
    const float c4 = transform->c[4];
    const float c5 = transform->c[5];

    transform->c[0] = c0 * other->c[0] + c2 * other->c[1];
    transform->c[1] = c1 * other->c[0] + c3 * other->c[1];
    transform->c[2] = c0 * other->c[2] + c2 * other->c[3];
    transform->c[3] = c1 * other->c[2] + c3 * other->c[3];
    transform->c[4] = c0 * other->c[4] + c2 * other->c[5] + c4;
    transform->c[5] = c1 * other->c[4] + c3 * other->c[5] + c5;
}

KVG_EXPORT void kvg_transform_mul_reverse(kvg_transform * const transform, const kvg_transform * const other)
{
    const float c0 = transform->c[0];
    const float c1 = transform->c[1];
    const float c2 = transform->c[2];
    const float c3 = transform->c[3];
    const float c4 = transform->c[4];
    const float c5 = transform->c[5];

    transform->c[0] = other->c[0] * c0 + other->c[2] * c1;
    transform->c[1] = other->c[1] * c0 + other->c[3] * c1;
    transform->c[2] = other->c[0] * c2 + other->c[2] * c3;
    transform->c[3] = other->c[1] * c2 + other->c[3] * c3;
    transform->c[4] = other->c[0] * c4 + other->c[2] * c5 + other->c[4];
    transform->c[5] = other->c[1] * c4 + other->c[3] * c5 + other->c[5];
}

KVG_EXPORT void kvg_transform_inverse(kvg_transform * const transform)
{
    const float inv_det = 1.0 / kvg_transform_determinant(transform);
    const float c0 = transform->c[0];
    const float c1 = transform->c[1];
    const float c2 = transform->c[2];
    const float c3 = transform->c[3];
    const float c4 = transform->c[4];
    const float c5 = transform->c[5];

    transform->c[0] = inv_det * c3;
    transform->c[1] = -inv_det * c1;
    transform->c[2] = -inv_det * c2;
    transform->c[3] = inv_det * c0;
    transform->c[4] = inv_det * (c2 * c5 - c3 * c4);
    transform->c[5] = inv_det * (c1 * c4 - c0 * c5);
}

KVG_EXPORT float kvg_transform_determinant(const kvg_transform * const transform)
{
    return transform->c[0] * transform->c[3] - transform->c[1] * transform->c[2];
}

KVG_EXPORT void kvg_transform_unit_to_line(
    kvg_transform * const transform,
    const kvg_line * const line
)
{
    transform->c[0] = line->p1.y - line->p0.y;
    transform->c[1] = line->p0.x - line->p1.x;
    transform->c[2] = line->p1.x - line->p0.x;
    transform->c[3] = line->p1.y - line->p0.y;
    transform->c[4] = line->p0.x;
    transform->c[5] = line->p0.y;
}

KVG_EXPORT void kvg_transform_line_to_line(
    kvg_transform * const transform,
    const kvg_line * const from,
    const kvg_line * const to
)
{
    kvg_transform unit_to_line2;

    kvg_transform_unit_to_line(transform, from);
    kvg_transform_inverse(transform);
    kvg_transform_unit_to_line(&unit_to_line2, to);
    kvg_transform_mul(transform, &unit_to_line2);
}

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

KVG_EXPORT kvg_result kvg_begin_frame()
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() == kvg__api_state_init);

    mems_bump_reset(&api->frame_arena);
    kvg__encoder_init(
        &api->encoder,
        &api->frame_allocator
    );

    kvg__scopes_reset(&api->scopes);
    kvg__scope * const scope = kvg__scopes_append(&api->scopes);
    KVG_ASSERT(scope != KVG_NULL);

    *scope = (kvg__scope){
        .transform = (kvg_transform)KVG_IDENTITY,
        .object_opacity = 1.0f,
    };

    kvg__api_set_state(kvg__api_state_frame);

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_end_frame()
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() == kvg__api_state_frame);

    kvg__api_set_state(kvg__api_state_init);

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_push_scope()
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() == kvg__api_state_frame);

    kvg__scope * const scope = kvg__scopes_append(&api->scopes);
    KVG_ENSURE_GUARD(api, kvg_alloc, scope != KVG_NULL);
    *scope = api->scopes.items[api->scopes.len - 2];

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_pop_scope()
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() == kvg__api_state_frame);
    KVG_ASSERT(api->scopes.len > 1);

    api->scopes.len--;

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_set_object_opacity(const float opacity)
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() != kvg__api_state_init);

    kvg__api_get_current_scope()->object_opacity = opacity;

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_set_object_mix(const kvg_mix mix)
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() != kvg__api_state_init);

    kvg__api_get_current_scope()->object_mix = mix;

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_set_name(const char * const name)
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() != kvg__api_state_init);

    const kvg_size name_len = strlen(name);
    char * const copy_name = mems_bump_alloc(&api->frame_arena, MEMS_ALIGNOF(char), name_len + 1);
    KVG_ENSURE_GUARD(api, kvg_alloc, copy_name != KVG_NULL);
    strncpy(copy_name, name, name_len);
    copy_name[name_len] = 0;

    kvg__scope * const scope = kvg__api_get_current_scope();
    scope->name = copy_name;

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_set_transform(const kvg_transform * const transform)
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() != kvg__api_state_init);

    kvg__scope * const scope = kvg__api_get_current_scope();
    scope->transform = *transform;

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_mul_transform(const kvg_transform * const transform)
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() != kvg__api_state_init);

    kvg__scope * const scope = kvg__api_get_current_scope();
    kvg_transform_mul(&scope->transform, transform);

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_mul_transform_reverse(const kvg_transform * const transform)
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() != kvg__api_state_init);

    kvg__scope * const scope = kvg__api_get_current_scope();
    kvg_transform_mul_reverse(&scope->transform, transform);

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_scale(const float x, const float y)
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() != kvg__api_state_init);

    kvg__scope * const scope = kvg__api_get_current_scope();
    kvg_transform_scale(&scope->transform, x, y);

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_scale_uniform(const float s)
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() != kvg__api_state_init);

    kvg__scope * const scope = kvg__api_get_current_scope();
    kvg_transform_scale_uniform(&scope->transform, s);

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_translate(const float x, const float y)
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() != kvg__api_state_init);

    kvg__scope * const scope = kvg__api_get_current_scope();
    kvg_transform_translate(&scope->transform, x, y);

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_translate_uniform(const float s)
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() != kvg__api_state_init);

    kvg__scope * const scope = kvg__api_get_current_scope();
    kvg_transform_translate_uniform(&scope->transform, s);

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_rotate(const float rot)
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() != kvg__api_state_init);

    kvg__scope * const scope = kvg__api_get_current_scope();
    kvg_transform_rotate(&scope->transform, rot);

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_push_layer();

KVG_EXPORT kvg_result kvg_pop_layer();

KVG_EXPORT kvg_result kvg_set_layer_opacity(float opacity);

KVG_EXPORT kvg_result kvg_set_layer_blend(kvg_mix mix, kvg_compose compose);

KVG_EXPORT kvg_result kvg_set_layer_mix(kvg_mix mix);

KVG_EXPORT kvg_result kvg_set_layer_compose(kvg_compose compose);

KVG_EXPORT kvg_result kvg_begin_path()
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() == kvg__api_state_frame);

    mems_bump_reset(&api->path_arena);
    kvg__path_builder_init(
        &api->path_builder,
        &api->path_allocator
    );
    kvg__api_set_state(kvg__api_state_draw);
    kvg__api_set_draw_state(kvg__api_state_draw_path);

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_end_path()
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() == kvg__api_state_draw);
    KVG_ASSERT(kvg__api_get_draw_state() != kvg__api_state_draw_init);

    kvg__api_set_state(kvg__api_state_frame);
    kvg__api_set_draw_state(kvg__api_state_draw_init);

    if (api->path_builder.tags.len == 0) return kvg_ok;

    const kvg__scope * const scope = kvg__api_get_current_scope();
    if (kvg__stroke_has_dashes(&scope->stroke))
    {
        KVG_PANIC("dashes not yet supported");
    }

    if (!kvg__scope_has_fill(scope) && !kvg__scope_has_stroke(scope)) return kvg_ok;
    if (!(scope->object_opacity > 0.0f)) return kvg_ok;

    KVG_TRY_GUARD(api, kvg__encoder_draw(
        &api->encoder,
        &(kvg__draw_desc){
            .kind = kvg__coverage_tag_path,
            .transform = &scope->transform,
            .fill = scope->fill,
            .fill_brush = scope->brushes[0],
            .stroke = &scope->stroke,
            .stroke_brush = scope->brushes[1],
            .mix = scope->object_mix,
            .opacity = scope->object_opacity,
        }
    ));

    KVG_TRY_GUARD(api, kvg__path_builder_finish(&api->path_builder));

    KVG_TRY_GUARD(api, kvg__encoder_push_path(
        &api->encoder,
        &api->path_builder.tags,
        &api->path_builder.points
    ));

    return kvg_ok;
}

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

KVG_EXPORT kvg_result kvg_move_to(
    const float x0, const float y0
)
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() == kvg__api_state_draw);
    KVG_ASSERT(kvg__api_get_draw_state() != kvg__api_state_draw_init);

    KVG_TRY_GUARD(api, kvg__path_builder_move_to(
        &api->path_builder,
        x0, y0
    ));

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_line_to(
    const float x1, const float y1
)
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() == kvg__api_state_draw);
    KVG_ASSERT(kvg__api_get_draw_state() != kvg__api_state_draw_init);

    KVG_TRY_GUARD(api, kvg__path_builder_line_to(
        &api->path_builder,
        x1, y1
    ));

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_quad_to(
    const float x1, const float y1,
    const float x2, const float y2
)
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() == kvg__api_state_draw);
    KVG_ASSERT(kvg__api_get_draw_state() != kvg__api_state_draw_init);

    KVG_TRY_GUARD(api, kvg__path_builder_quad_to(
        &api->path_builder,
        x1, y1,
        x2, y2
    ));

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_cubic_to(
    const float x1, const float y1,
    const float x2, const float y2,
    const float x3, const float y3
)
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() == kvg__api_state_draw);
    KVG_ASSERT(kvg__api_get_draw_state() != kvg__api_state_draw_init);

    KVG_TRY_GUARD(api, kvg__path_builder_cubic_to(
        &api->path_builder,
        x1, y1,
        x2, y2,
        x3, y3
    ));

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_close()
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() == kvg__api_state_draw);
    KVG_ASSERT(kvg__api_get_draw_state() != kvg__api_state_draw_init);

    KVG_TRY_GUARD(api, kvg__path_builder_close(
        &api->path_builder
    ));

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_set_fill(const kvg_fill_kind kind)
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() != kvg__api_state_init);

    kvg__scope * const scope = kvg__api_get_current_scope();
    scope->fill = kind;

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_set_fill_color(const kvg_color color)
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() != kvg__api_state_init);

    kvg__scope * const scope = kvg__api_get_current_scope();
    scope->brushes[0] = (kvg_brush){
        .kind = kvg_brush_kind_color,
        .data.color = color,
    };

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_set_fill_linear_gradient(const kvg_linear_gradient * gradient);

KVG_EXPORT kvg_result kvg_set_fill_radial_gradient(const kvg_radial_gradient * gradient);

KVG_EXPORT kvg_result kvg_set_fill_sweep_gradient(const kvg_sweep_gradient * gradient);

KVG_EXPORT kvg_result kvg_set_fill_image(const kvg_image * image);

KVG_EXPORT kvg_result kvg_set_fill_texture(const kvg_texture * texture);

KVG_EXPORT kvg_result kvg_set_stroke(const kvg_stroke * const stroke)
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() != kvg__api_state_init);

    kvg__scope * const scope = kvg__api_get_current_scope();
    scope->stroke = *stroke;

    if (kvg__stroke_has_dashes(&scope->stroke))
    {
        KVG_ASSERT(stroke->dashes != KVG_NULL);
        
        float * const copy_dashes = (float *)mems_allocator_alloc(
            &api->frame_allocator,
            MEMS_ALIGNOF(float),
            scope->stroke.dashes_len * sizeof(float)
        );
        KVG_ENSURE_GUARD(api, kvg_alloc, copy_dashes != KVG_NULL);

        KVG_MEMCPY(copy_dashes, scope->stroke.dashes, scope->stroke.dashes_len * sizeof(float));
        scope->stroke.dashes = copy_dashes;
    }

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_set_stroke_color(const kvg_color color)
{
    kvg_api * const api = kvg_get_api();
    KVG_GUARD(api);
    KVG_ASSERT(kvg__api_get_state() != kvg__api_state_init);

    kvg__scope * const scope = kvg__api_get_current_scope();
    scope->brushes[1] = (kvg_brush){
        .kind = kvg_brush_kind_color,
        .data.color = color,
    };

    return kvg_ok;
}

KVG_EXPORT kvg_result kvg_set_stroke_linear_gradient(const kvg_linear_gradient * gradient);

KVG_EXPORT kvg_result kvg_set_stroke_radial_gradient(const kvg_radial_gradient * gradient);

KVG_EXPORT kvg_result kvg_set_stroke_sweep_gradient(const kvg_sweep_gradient * gradient);

KVG_EXPORT kvg_result kvg_set_stroke_image(const kvg_image * image);

KVG_EXPORT kvg_result kvg_set_stroke_texture(const kvg_texture * texture);

#ifndef KVG_OPTIONS_DEFAULT_MAX_DIMENSIONS_X
#   define KVG_OPTIONS_DEFAULT_MAX_DIMENSIONS_X 2048
#endif
#ifndef KVG_OPTIONS_DEFAULT_MAX_DIMENSIONS_Y
#   define KVG_OPTIONS_DEFAULT_MAX_DIMENSIONS_Y 2048
#endif
#ifndef KVG_OPTIONS_DEFAULT_PATH_CAPACITY
#   define KVG_OPTIONS_DEFAULT_PATH_CAPACITY 4 * 1024 * 1024
#endif
#ifndef KVG_OPTIONS_DEFAULT_FRAME_CAPACITY
#   define KVG_OPTIONS_DEFAULT_FRAME_CAPACITY 256 * 1024 * 1024
#endif
#ifndef KVG_OPTIONS_DEFAULT_MAX_SCOPES
#   define KVG_OPTIONS_DEFAULT_MAX_SCOPES 512
#endif

KVG_EXPORT void kvg_options_init(kvg_options * options)
{
    if (options->is_initialized) return;

    options->max_dimensions.x = options->max_dimensions.x == 0 ? KVG_OPTIONS_DEFAULT_MAX_DIMENSIONS_X : options->max_dimensions.x;
    options->max_dimensions.y = options->max_dimensions.y == 0 ? KVG_OPTIONS_DEFAULT_MAX_DIMENSIONS_Y : options->max_dimensions.y;
    options->path_capacity = options->path_capacity == 0 ? KVG_OPTIONS_DEFAULT_PATH_CAPACITY : options->path_capacity;
    options->frame_capacity = options->frame_capacity == 0 ? KVG_OPTIONS_DEFAULT_FRAME_CAPACITY : options->frame_capacity;
    options->max_scopes = options->max_scopes == 0 ? KVG_OPTIONS_DEFAULT_MAX_SCOPES : options->max_scopes;

    options->is_initialized = kvg_true;
}

/************** PRIVATE ****************/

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
        case kvg_join_miter: join = kvg__style_join_miter; break;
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

static kvg_result kvg__path_builder_init(
    kvg__path_builder * const builder,
    const mems_allocator * allocator
)
{
    *builder = (kvg__path_builder){
        .allocator = *allocator,
    };

    return kvg_ok;
}

static kvg_result kvg__path_builder_move_to(
    kvg__path_builder * const builder,
    const float x0, const float y0
)
{
    KVG_GUARD(builder);

    switch (builder->state)
    {
        case kvg__path_builder_state_init:
        {
            kvg_point * const add_point = kvg__points_append_alloc(&builder->points, &builder->allocator);
            if (add_point == KVG_NULL) KVG_SET_ERROR(builder, kvg_alloc);
            *add_point = (kvg_point){ x0, y0 };
            builder->start_point = add_point;
            builder->state = kvg__path_builder_state_move_to;
        } break;
        case kvg__path_builder_state_move_to:
        {
            kvg_point * const last_point = kvg__points_get_last(&builder->points);
            KVG_ASSERT(last_point != KVG_NULL);
            *last_point = (kvg_point){ x0, y0 };
        } break;
        case kvg__path_builder_state_draw:
        {
            KVG_TRY(kvg__path_builder_subpath_finish(builder));

            kvg_point * const add_point = kvg__points_append_alloc(&builder->points, &builder->allocator);
            if (add_point == KVG_NULL) KVG_SET_ERROR(builder, kvg_alloc);
            *add_point = (kvg_point){ x0, y0 };
            builder->start_point = add_point;
            builder->state = kvg__path_builder_state_move_to;
        } break;
        default: KVG_ABORT();
    }

    return kvg_ok;
}

static kvg_result kvg__path_builder_line_to(
    kvg__path_builder * const builder,
    const float x1, const float y1
)
{
    KVG_GUARD(builder);

    if (builder->state == kvg__path_builder_state_init)
    {
        if (builder->start_point != KVG_NULL)
        {
            KVG_TRY(kvg__path_builder_move_to(builder, builder->start_point->x, builder->start_point->y));
        }
        else
        {
            return kvg__path_builder_move_to(builder, x1, y1);
        }
    }

    switch (builder->state)
    {
        case kvg__path_builder_state_move_to:
        case kvg__path_builder_state_draw:
        {
            const kvg_point * const last_point = kvg__points_get_last(&builder->points);

            if (kvg_point_equal((kvg_point){ x1, y1 }, *last_point)) return kvg_ok;

            kvg__path_tag * const add_tag = kvg__path_tags_append_alloc(&builder->tags, &builder->allocator);
            kvg_point * const add_point = kvg__points_append_alloc(&builder->points, &builder->allocator);

            if (add_tag == KVG_NULL) KVG_SET_ERROR(builder, kvg_alloc);
            if (add_point == KVG_NULL) KVG_SET_ERROR(builder, kvg_alloc);

            if (builder->state == kvg__path_builder_state_move_to)
            {
                builder->subpath_start = kvg__path_tags_get_last(&builder->tags);
                builder->state = kvg__path_builder_state_draw;
            }

            *add_tag = kvg__path_tag_line_to;
            *add_point = (kvg_point){ x1, y1 };
        } break;
        default: KVG_ABORT();
    }

    return kvg_ok;
}

static kvg_result kvg__path_builder_quad_to(
    kvg__path_builder * const builder,
    const float x1, const float y1,
    const float x2, const float y2
)
{
    KVG_GUARD(builder);

    if (builder->state == kvg__path_builder_state_init)
    {
        if (builder->start_point != KVG_NULL)
        {
            KVG_TRY(kvg__path_builder_move_to(builder, builder->start_point->x, builder->start_point->y));
        }
        else
        {
            return kvg__path_builder_move_to(builder, x2, y2);
        }
    }

    switch (builder->state)
    {
        case kvg__path_builder_state_move_to:
        case kvg__path_builder_state_draw:
        {
            const kvg_point * const last_point = kvg__points_get_last(&builder->points);

            if (
                kvg_point_equal((kvg_point){ x1, y1 }, *last_point) &&
                kvg_point_equal((kvg_point){ x2, y2 }, *last_point)
            ) return kvg_ok;

            kvg__path_tag * const add_tag = kvg__path_tags_append_alloc(&builder->tags, &builder->allocator);
            kvg_point * const add_point1 = kvg__points_append_alloc(&builder->points, &builder->allocator);
            kvg_point * const add_point2 = kvg__points_append_alloc(&builder->points, &builder->allocator);

            if (add_tag == KVG_NULL) KVG_SET_ERROR(builder, kvg_alloc);
            if (add_point1 == KVG_NULL) KVG_SET_ERROR(builder, kvg_alloc);
            if (add_point2 == KVG_NULL) KVG_SET_ERROR(builder, kvg_alloc);

            if (builder->state == kvg__path_builder_state_move_to)
            {
                builder->subpath_start = kvg__path_tags_get_last(&builder->tags);
                builder->state = kvg__path_builder_state_draw;
            }

            *add_tag = kvg__path_tag_quad_to;
            *add_point1 = (kvg_point){ x1, y1 };
            *add_point2 = (kvg_point){ x2, y2 };
        } break;
        default: KVG_ABORT();
    }

    return kvg_ok;
}

static kvg_result kvg__path_builder_cubic_to(
    kvg__path_builder * const builder,
    const float x1, const float y1,
    const float x2, const float y2,
    const float x3, const float y3
)
{
    KVG_GUARD(builder);

    if (builder->state == kvg__path_builder_state_init)
    {
        if (builder->start_point != KVG_NULL)
        {
            KVG_TRY(kvg__path_builder_move_to(builder, builder->start_point->x, builder->start_point->y));
        }
        else
        {
            return kvg__path_builder_move_to(builder, x3, y3);
        }
    }

    switch (builder->state)
    {
        case kvg__path_builder_state_move_to:
        case kvg__path_builder_state_draw:
        {
            const kvg_point * const last_point = kvg__points_get_last(&builder->points);

            if (
                kvg_point_equal((kvg_point){ x1, y1 }, *last_point) &&
                kvg_point_equal((kvg_point){ x2, y2 }, *last_point) &&
                kvg_point_equal((kvg_point){ x3, y3 }, *last_point)
            ) return kvg_ok;

            kvg__path_tag * const add_tag = kvg__path_tags_append_alloc(&builder->tags, &builder->allocator);
            kvg_point * const add_point1 = kvg__points_append_alloc(&builder->points, &builder->allocator);
            kvg_point * const add_point2 = kvg__points_append_alloc(&builder->points, &builder->allocator);
            kvg_point * const add_point3 = kvg__points_append_alloc(&builder->points, &builder->allocator);

            if (add_tag == KVG_NULL) KVG_SET_ERROR(builder, kvg_alloc);
            if (add_point1 == KVG_NULL) KVG_SET_ERROR(builder, kvg_alloc);
            if (add_point2 == KVG_NULL) KVG_SET_ERROR(builder, kvg_alloc);
            if (add_point3 == KVG_NULL) KVG_SET_ERROR(builder, kvg_alloc);

            if (builder->state == kvg__path_builder_state_move_to)
            {
                builder->subpath_start = kvg__path_tags_get_last(&builder->tags);
                builder->state = kvg__path_builder_state_draw;
            }

            *add_tag = kvg__path_tag_cubic_to;
            *add_point1 = (kvg_point){ x1, y1 };
            *add_point2 = (kvg_point){ x2, y2 };
            *add_point3 = (kvg_point){ x3, y3 };
        } break;
        default: KVG_ABORT();
    }

    return kvg_ok;
}

static kvg_result kvg__path_builder_close(kvg__path_builder * const builder)
{
    KVG_GUARD(builder);

    switch (builder->state)
    {
        case kvg__path_builder_state_draw:
        {
            const kvg_point * const last_point = kvg__points_get_last(&builder->points);

            KVG_ASSERT(last_point != KVG_NULL);
            KVG_ASSERT(builder->subpath_start != KVG_NULL);

            if (!kvg_point_equal(*builder->start_point, *last_point))
            {
                KVG_TRY(kvg__path_builder_line_to(builder, builder->start_point->x, builder->start_point->y));
            }

            *builder->subpath_start |= kvg__path_tag_subpath_closed;
            KVG_TRY(kvg__path_builder_subpath_finish(builder));
        } break;
        case kvg__path_builder_state_init:
        case kvg__path_builder_state_move_to:
        {
            KVG_TRY(kvg__path_builder_subpath_finish(builder));
        } break;
        default: KVG_ABORT();
    }

    return kvg_ok;
}

static kvg_result kvg__path_builder_subpath_finish(kvg__path_builder * const builder)
{
    KVG_GUARD(builder);

    switch (builder->state)
    {
        case kvg__path_builder_state_draw:
        {
            kvg__path_tag * const subpath_end = kvg__path_tags_get_last(&builder->tags);

            KVG_ASSERT(builder->subpath_start != KVG_NULL);
            KVG_ASSERT(subpath_end != KVG_NULL);

            *builder->subpath_start |= kvg__path_tag_subpath_start;
            *subpath_end |= kvg__path_tag_subpath_end;

            builder->subpath_start = KVG_NULL;
            builder->start_point = kvg__points_get_last(&builder->points);
            builder->state = kvg__path_builder_state_init;
        } break;
        case kvg__path_builder_state_init: break;
        case kvg__path_builder_state_move_to:
        {
            builder->points.len--;
            builder->start_point = KVG_NULL;
            builder->state = kvg__path_builder_state_init;
        } break;
        default: KVG_ABORT();
    }

    return kvg_ok;
}

static kvg_result kvg__path_builder_finish(kvg__path_builder * const builder)
{
    KVG_GUARD(builder);

    switch (builder->state)
    {
        case kvg__path_builder_state_init: return kvg_ok;
        case kvg__path_builder_state_move_to:
        case kvg__path_builder_state_draw:
        {
            KVG_TRY(kvg__path_builder_subpath_finish(builder));
        } break;
        default: KVG_ABORT();
    }

    return kvg_ok;
}

static kvg_result kvg__encoder_init(
    kvg__encoder * const encoder,
    const mems_allocator * const allocator
)
{
    *encoder = (kvg__encoder){
        .allocator = *allocator,
    };

    return kvg_ok;
}

static kvg_result kvg__encoder_push_fill_style(
    kvg__encoder * const encoder,
    const kvg_fill_kind kind,
    kvg_bool * const pushed
)
{
    const kvg__style * const last_style = kvg__styles_get_last(&encoder->fill_styles);
    const kvg__style style = kvg__style_from_fill(kind);

    if (
        last_style != KVG_NULL &&
        kvg__style_equal(style, *last_style)
    )
    {
        *pushed = kvg_false;
        return kvg_ok;
    }

    kvg__style * const add_style = kvg__styles_append_alloc(&encoder->fill_styles, &encoder->allocator);
    if (add_style == KVG_NULL) return kvg_alloc;

    *add_style = style;
    *pushed = kvg_true;

    return kvg_ok;
}

static kvg_result kvg__encoder_push_stroke_style(
    kvg__encoder * const encoder,
    const kvg_stroke * const stroke,
    kvg_bool * const pushed
)
{
    const kvg__style * const last_style = kvg__styles_get_last(&encoder->stroke_styles);
    const kvg__style style = kvg__style_from_stroke(stroke);

    if (
        last_style != KVG_NULL &&
        kvg__style_equal(style, *last_style)
    )
    {
        *pushed = kvg_false;
        return kvg_ok;
    }

    kvg__style * const add_style = kvg__styles_append_alloc(&encoder->stroke_styles, &encoder->allocator);
    if (add_style == KVG_NULL) return kvg_alloc;

    *add_style = style;
    *pushed = kvg_true;

    return kvg_ok;
}

static kvg_result kvg__encoder_push_transform(
    kvg__encoder * const encoder,
    const kvg_transform * const transform,
    kvg_bool * const pushed
)
{
    const kvg_transform * const last_transform = kvg__transforms_get_last(&encoder->transforms);
    if (
        last_transform != KVG_NULL &&
        kvg_transform_equal(last_transform, transform)
    )
    {
        *pushed = kvg_false;
        return kvg_ok;
    }

    kvg_transform * const add_transform = kvg__transforms_append_alloc(&encoder->transforms, &encoder->allocator);
    if (add_transform == KVG_NULL) return kvg_alloc;

    *add_transform = *transform;
    *pushed = kvg_true;

    return kvg_ok;
}

static kvg_result kvg__encoder_push_path(
    kvg__encoder * const encoder,
    const kvg__path_tags * const tags,
    const kvg__points * const points
)
{
    kvg__path_tag * const path_tag = kvg__path_tags_append_alloc(
        &encoder->path_tags,
        &encoder->allocator
    );
    if (path_tag == KVG_NULL) return kvg_alloc;

    *path_tag = kvg__path_tag_path;

    if (!kvg__path_tags_append_list_alloc(
        &encoder->path_tags,
        &encoder->allocator,
        tags
    )) return kvg_alloc;

    if (!kvg__points_append_list_alloc(
        &encoder->points,
        &encoder->allocator,
        points
    )) return kvg_alloc;

    encoder->paths_n++;

    return kvg_ok;
}

static kvg_result kvg__encoder_push_brush_transform(
    kvg__encoder * const encoder,
    const kvg_transform * transform,
    kvg_bool * const pushed
)
{
    if (transform == KVG_NULL) transform = &(kvg_transform)KVG_IDENTITY;

    const kvg_transform * const last_transform = kvg__transforms_get_last(&encoder->brush_transforms);
    if (
        last_transform != KVG_NULL &&
        kvg_transform_equal(last_transform, transform)
    )
    {
        *pushed = kvg_false;
        return kvg_ok;
    }

    kvg_transform * const add_transform = kvg__transforms_append_alloc(&encoder->brush_transforms, &encoder->allocator);
    if (add_transform == KVG_NULL) return kvg_alloc;

    *add_transform = *transform;
    *pushed = kvg_true;

    return kvg_ok;
}

static kvg_u32 kvg__encode_color_paint(const kvg_color color, kvg_u32 * const words)
{
    if (kvg_color_is_hdr(color))
    {
        const hwsimd_f32x4 clamped = hwsimd_f32x4_safeclamp(
            hwsimd_f32x4_load(color.c),
            hwsimd_f32x4_splat(0.0f),
            hwsimd_f32x4_set(65504.0f, 65504.0f, 65504.0f, 1.0f)
        );
        hwsimd_u16 halves[4];
        hwsimd_f16x4_store(halves, hwsimd_f32x4_to_f16x4(clamped));

        words[0] = (kvg_u32)halves[0] | (kvg_u32)halves[1] << 16u;
        words[1] = (kvg_u32)halves[2] | (kvg_u32)halves[3] << 16u;
        return 2;
    }

    words[0] = kvg_color_pack_sdr(color);
    return 1;
}

static kvg_result kvg__encoder_push_paint_words(
    kvg__encoder * const encoder,
    const kvg_u32 words_n,
    const kvg_u32 * const words
)
{
    for (kvg_u32 i = 0; i < words_n; i++)
    {
        kvg_u32 * const word = kvg__draw_paints_append_alloc(
            &encoder->draw_paints,
            &encoder->allocator
        );
        if (word == KVG_NULL) return kvg_alloc;

        *word = words[i];
    }

    return kvg_ok;
}

static kvg_u32 kvg__opacity_word(const float opacity)
{
    kvg_u32 word;
    KVG_MEMCPY(&word, &opacity, sizeof(word));
    return word;
}

static kvg_result kvg__encoder_push_draw(
    kvg__encoder * const encoder,
    const kvg_brush brush,
    const kvg_transform * const brush_transform,
    const kvg_mix mix,
    const float opacity
)
{
    KVG_ASSERT(mix <= (kvg__draw_tag_mix_mask >> kvg__draw_tag_mix_shift));
    KVG_ASSERT(opacity > 0.0f && opacity <= 1.0f);

    kvg__draw_tag kind;
    kvg_u32 paint[3];
    kvg_u32 paint_n;

    switch (brush.kind)
    {
        case kvg_brush_kind_color:
        {
            kvg_color color = brush.data.color;
            color.s.a *= opacity;

            kind = kvg__draw_tag_solid |
                (kvg_color_is_hdr(color) ? kvg__draw_tag_hdr : 0);
            paint_n = kvg__encode_color_paint(color, paint);
        } break;
        case kvg_brush_kind_index:
        {
            KVG_PANIC("brush tables not yet supported");
        } break;
        default: KVG_ABORT();
    }

    if (opacity < 1.0f && (kind & kvg__draw_tag_kind_mask) != kvg__draw_tag_solid)
    {
        kind |= kvg__draw_tag_opacity;
        paint[paint_n++] = kvg__opacity_word(opacity);
    }

    kvg_bool pushed_brush_transform;
    KVG_TRY(kvg__encoder_push_brush_transform(
        encoder,
        brush_transform,
        &pushed_brush_transform
    ));

    kvg__draw_tag * const draw_tag = kvg__draw_tags_append_alloc(
        &encoder->draw_tags,
        &encoder->allocator
    );
    if (draw_tag == KVG_NULL) return kvg_alloc;

    *draw_tag = kind |
        (kvg__draw_tag)mix << kvg__draw_tag_mix_shift |
        // a mix reads the backdrop, which needs the coarse path
        (mix != kvg_mix_normal ? kvg__draw_tag_coarse : 0) |
        (pushed_brush_transform ? kvg__draw_tag_brush_transform : 0);

    KVG_ASSERT(paint_n == kvg__draw_tag_paint_size(*draw_tag));
    return kvg__encoder_push_paint_words(encoder, paint_n, paint);
}

static kvg_result kvg__encoder_push_layer(
    kvg__encoder * const encoder,
    const kvg__draw_tag kind,
    const kvg_mix mix,
    const kvg_compose compose,
    const float opacity
)
{
    KVG_ASSERT(kind == kvg__draw_tag_begin_layer || kind == kvg__draw_tag_end_layer);
    KVG_ASSERT(
        kind == kvg__draw_tag_begin_layer ||
        (mix == kvg_mix_normal && compose == kvg_compose_src_over && opacity == 1.0f)
    );
    KVG_ASSERT(mix <= (kvg__draw_tag_mix_mask >> kvg__draw_tag_mix_shift));
    KVG_ASSERT(compose <= (kvg__draw_tag_compose_mask >> kvg__draw_tag_compose_shift));

    // layers have no coverage: a placeholder keeps draw i at coverage i
    kvg__coverage_tag * const coverage_tag = kvg__coverage_tags_append_alloc(
        &encoder->coverage_tags,
        &encoder->allocator
    );
    if (coverage_tag == KVG_NULL) return kvg_alloc;

    *coverage_tag = kvg__coverage_tag_none;

    const kvg_bool has_opacity = opacity < 1.0f;

    kvg__draw_tag * const draw_tag = kvg__draw_tags_append_alloc(
        &encoder->draw_tags,
        &encoder->allocator
    );
    if (draw_tag == KVG_NULL) return kvg_alloc;

    *draw_tag = kind |
        kvg__draw_tag_coarse |
        (has_opacity ? kvg__draw_tag_opacity : 0) |
        (kvg__draw_tag)mix << kvg__draw_tag_mix_shift |
        (kvg__draw_tag)compose << kvg__draw_tag_compose_shift;

    if (!has_opacity) return kvg_ok;

    const kvg_u32 word = kvg__opacity_word(opacity);
    return kvg__encoder_push_paint_words(encoder, 1, &word);
}

static kvg_result kvg__encoder_draw(
    kvg__encoder * const encoder,
    const kvg__draw_desc * const desc
)
{
    KVG_ASSERT((desc->kind & ~kvg__coverage_tag_kind_mask) == 0);
    KVG_ASSERT(desc->kind != kvg__coverage_tag_none);
    KVG_ASSERT(encoder->coverage_tags.len == encoder->draw_tags.len);

    if (!(desc->opacity > 0.0f)) return kvg_ok;
    const float opacity = desc->opacity < 1.0f ? desc->opacity : 1.0f;

    const kvg_bool is_fill = desc->fill != kvg_fill_none;
    const kvg_bool is_stroke = desc->stroke != KVG_NULL && kvg__stroke_has_width(desc->stroke);

    const kvg_bool needs_layer = is_fill && is_stroke &&
        (desc->mix != kvg_mix_normal || opacity < 1.0f);
    const kvg_mix mix = needs_layer ? kvg_mix_normal : desc->mix;
    const float draw_opacity = needs_layer ? 1.0f : opacity;

    if (needs_layer)
    {
        KVG_TRY(kvg__encoder_push_layer(
            encoder,
            kvg__draw_tag_begin_layer,
            desc->mix,
            kvg_compose_src_over,
            opacity
        ));
    }

    kvg_bool pushed_transform = kvg_false;
    if (is_fill || is_stroke)
    {
        KVG_TRY(kvg__encoder_push_transform(
            encoder,
            desc->transform,
            &pushed_transform
        ));
    }

    if (is_fill)
    {
        kvg_bool pushed_style;
        KVG_TRY(kvg__encoder_push_fill_style(
            encoder,
            desc->fill,
            &pushed_style
        ));

        kvg__coverage_tag * const coverage_tag = kvg__coverage_tags_append_alloc(
            &encoder->coverage_tags,
            &encoder->allocator
        );
        if (coverage_tag == KVG_NULL) return kvg_alloc;

        *coverage_tag = desc->kind |
            kvg__coverage_tag_fill |
            (pushed_style ? kvg__coverage_tag_style : 0) |
            (pushed_transform ? kvg__coverage_tag_transform : 0);

        KVG_TRY(kvg__encoder_push_draw(
            encoder,
            desc->fill_brush,
            desc->fill_brush_transform,
            mix,
            draw_opacity
        ));

        // the stroke shares this entry's transform
        pushed_transform = kvg_false;
    }

    if (is_stroke)
    {
        kvg_bool pushed_style;
        KVG_TRY(kvg__encoder_push_stroke_style(
            encoder,
            desc->stroke,
            &pushed_style
        ));

        kvg__coverage_tag * const coverage_tag = kvg__coverage_tags_append_alloc(
            &encoder->coverage_tags,
            &encoder->allocator
        );
        if (coverage_tag == KVG_NULL) return kvg_alloc;

        *coverage_tag = desc->kind |
            kvg__coverage_tag_stroke |
            (pushed_style ? kvg__coverage_tag_style : 0) |
            (pushed_transform ? kvg__coverage_tag_transform : 0) |
            (is_fill ? kvg__coverage_tag_previous : 0);

        KVG_TRY(kvg__encoder_push_draw(
            encoder,
            desc->stroke_brush,
            desc->stroke_brush_transform,
            mix,
            draw_opacity
        ));
    }

    if (needs_layer)
    {
        KVG_TRY(kvg__encoder_push_layer(
            encoder,
            kvg__draw_tag_end_layer,
            kvg_mix_normal,
            kvg_compose_src_over,
            1.0f
        ));
    }

    return kvg_ok;
}

/************** GPU: PATH TAG SCAN ****************/

#define KVG__PATH_TAG_SCAN_WG 256u
#define KVG__PATH_TAG_SCAN_TAGS_PER_WG (KVG__PATH_TAG_SCAN_WG * 4u)

__host__ __device__ static unsigned kvg__byte_sum(const unsigned x)
{
    return (x * 0x01010101u) >> 24u;
}

__host__ __device__ static kvg__path_monoid kvg__path_monoid_identity(void)
{
    return (kvg__path_monoid){};
}

__host__ __device__ static kvg__path_monoid kvg__path_monoid_combine(
    const kvg__path_monoid a,
    const kvg__path_monoid b
)
{
    return (kvg__path_monoid){
        .segment_index = a.segment_index + b.segment_index,
        .segment_offset = a.segment_offset + b.segment_offset,
        .path_index = a.path_index + b.path_index,
        .subpath_start = a.subpath_start > b.subpath_start ? a.subpath_start : b.subpath_start,
    };
}

// word_i is the word's index in the tag stream, for the absolute positions
// of the subpath_start lane
__host__ __device__ static kvg__path_monoid kvg__path_monoid_from_word(
    const unsigned word,
    const unsigned word_i
)
{
    const unsigned ones = 0x01010101u;
    const unsigned seg = word & (ones * 3u);
    const unsigned is_seg = (seg | (seg >> 1u)) & ones;
    const unsigned start = (word >> 2u) & ones;
    const unsigned end = (word >> 3u) & ones;
    const unsigned path = (word >> 5u) & ones;

    // 1 + byte position of the last START in the word, 0 if none
    const unsigned last_start =
        (start & 0x01000000u) ? 4u :
        (start & 0x00010000u) ? 3u :
        (start & 0x00000100u) ? 2u :
        (start & 0x00000001u) ? 1u : 0u;

    kvg__path_monoid m;
    m.segment_index = kvg__byte_sum(is_seg);
    m.segment_offset = kvg__byte_sum(seg + (end & is_seg));
    m.path_index = kvg__byte_sum(path);
    m.subpath_start = last_start != 0u ? word_i * 4u + last_start : 0u;
    return m;
}

// kernels kvg__path_tag_prefix_reduce / _prefix_scan_reduced / _prefix_scan
// and host kvg__path_tag_prefix_sum / _prefix_sum_sequential, over packed tag
// words (4 tags each): one exclusive monoid per word. With U8_TAG it also
// generates kvg__path_tag_prefix_tag_words_n and
// kvg__path_tag_prefix_tag_monoid(_inclusive) to read one tag's monoid.
#define KOI_ALGO_PREFIX_SUM_DECLARATION
#define KOI_ALGO_PREFIX_SUM_U8_TAG
#define KOI_ALGO_PREFIX_SUM_IMPLEMENTATION
#define KOI_ALGO_STATIC
#define KOI_ALGO_NAME kvg__path_tag
#define KOI_ALGO_INPUT unsigned
#define KOI_ALGO_MONOID kvg__path_monoid
#define KOI_ALGO_IDENTITY kvg__path_monoid_identity
#define KOI_ALGO_COMBINE kvg__path_monoid_combine
#define KOI_ALGO_FROM_INPUT kvg__path_monoid_from_word
#define KOI_ALGO_WORKGROUP_SIZE KVG__PATH_TAG_SCAN_WG
#include "koi_algo.h"

static kvg_u32 kvg__path_tag_scan_groups_n(const kvg_size tags_n)
{
    return kvg__path_tag_prefix_groups_n(kvg__path_tag_prefix_tag_words_n((unsigned)tags_n));
}

static void kvg__encoder_pack_tags(
    const kvg__encoder * const encoder,
    kvg_u32 * const words
)
{
    const kvg_size tags_n = encoder->path_tags.len;
    const kvg_u32 words_n = kvg__path_tag_prefix_tag_words_n((unsigned)tags_n);
    if (words_n > 0) words[words_n - 1] = 0;

    kvg_u8 * const bytes = (kvg_u8 *)words;
    for (kvg_size i = 0; i < tags_n; i++)
    {
        bytes[i] = *kvg__path_tags_get(&encoder->path_tags, i);
    }
}

static kvg_result kvg__path_tag_scan_launch(
    koi_dptr(kvg_u32) tag_words,
    koi_dptr(kvg__path_monoid) reduced,
    koi_dptr(kvg__path_monoid) monoids,
    const kvg_size tags_n
)
{
    // too many tags for one dispatch (65535 workgroups * 1024 tags) is an error
    const koi_result result = kvg__path_tag_prefix_sum(
        tag_words,
        reduced,
        monoids,
        kvg__path_tag_prefix_tag_words_n((unsigned)tags_n)
    );
    return result == KOI_SUCCESS ? kvg_ok : kvg_error;
}

#endif
#endif // KOIVG_IMPLEMENTATION
