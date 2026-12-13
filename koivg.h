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

#include "hw_mems.h"

typedef struct kvg_path kvg_path;
typedef struct kvg_pathb kvg_pathb;



#endif // KOIVG_H

#ifdef KOIVG_IMPLEMENTATION
#define KOIVG_IMPLEMENTATION

#endif // KOIVG_IMPLEMENTATION