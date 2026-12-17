// Copyright (C) 2026 Hollin Wilkins
// SPDX-License-Identifier: Zlib

#ifndef KOI_ALGO_H
#define KOI_ALGO_H

/*

koi_algo.h v0.1.0 - generic data-parallel algorithms for koi
by Hollin Wilkins

WHAT DOES THIS LIBRARY DO?
    Generic GPU algorithms written as koi kernels, instantiated per element
    and monoid type with macros, like hw_ds.h.

    For each instance you include this header twice: once for the
    declarations, and once for the implementation (kernels and host code).
    Before including the header, you configure the instance using macro
    definitions. The configuration macros are cleared after every include.

FEATURE OVERVIEW
    - prefix sum - an exclusive scan of a monoid over an array of opaque
        inputs. The monoid needs only to be associative: combine is never
        asked to commute, so non-commutative monoids (bicyclic, function
        composition, ...) work. Includes a sequential host version of the
        same scan, for contexts where launching kernels is slower than a loop.

PREFIX SUM
    Configuration:
        KOI_ALGO_NAME           prefix for the generated names (required)
        KOI_ALGO_INPUT          input element type (required)
        KOI_ALGO_MONOID         monoid type (required)
        KOI_ALGO_IDENTITY       KOI_ALGO_MONOID f(void): the identity (required)
        KOI_ALGO_COMBINE        KOI_ALGO_MONOID f(a, b): a then b, associative
                                (required)
        KOI_ALGO_FROM_INPUT     KOI_ALGO_MONOID f(KOI_ALGO_INPUT input,
                                unsigned index): one input's monoid; index is
                                its position in the array (required)
        KOI_ALGO_WORKGROUP_SIZE invocations per workgroup, a power of two
                                (default 256); must match between the
                                declaration and the implementation

        KOI_ALGO_PREFIX_SUM_U8_TAG
                                optional, define to treat each input as a u32
                                word of 4 u8 tags (KOI_ALGO_INPUT unsigned)
                                and generate the per-tag helpers below;
                                FROM_INPUT(word, word_index) must give a zero
                                byte the identity's contribution

        IDENTITY, COMBINE and FROM_INPUT must be __host__ __device__.

    Generated:
        unsigned NAME_prefix_groups_n(unsigned n)
            workgroups for n inputs: the length of the reduced buffer
        koi_algo_result NAME_prefix_sum(inputs, reduced, monoids, n)
            launches the scan on the current koi context: monoids[i] is the
            combine of inputs [0, i), in order. reduced holds groups_n
            monoids of scratch. Fails with koi_algo_too_large if groups_n
            exceeds KOI_ALGO_MAX_GROUPS.
        KOI_ALGO_MONOID NAME_prefix_sum_sequential(inputs, monoids, n)
            the same exclusive scan as a host loop over host memory; returns
            the total. monoids may be NULL to only compute the total.
        kernels NAME_prefix_reduce, NAME_prefix_scan_reduced, NAME_prefix_scan

        with KOI_ALGO_PREFIX_SUM_U8_TAG, in the declaration (__host__ __device__):
        unsigned NAME_prefix_tag_words_n(unsigned tags_n)
            words for tags_n tags: the n to scan
        KOI_ALGO_MONOID NAME_prefix_tag_monoid(tag_words, word_monoids, tag_i)
            exclusive monoid of one tag: the combine of tags [0, tag_i)
        KOI_ALGO_MONOID NAME_prefix_tag_monoid_inclusive(tag_words, word_monoids, tag_i)
            the combine of tags [0, tag_i]

    Example:
        #define KOI_ALGO_PREFIX_SUM_DECLARATION
        #define KOI_ALGO_NAME u32_sum
        #define KOI_ALGO_INPUT unsigned
        #define KOI_ALGO_MONOID unsigned
        #define KOI_ALGO_IDENTITY u32_zero
        #define KOI_ALGO_COMBINE u32_add
        #define KOI_ALGO_FROM_INPUT u32_from_input
        #include "koi_algo.h"

        // again for the implementation, in one file
        #define KOI_ALGO_PREFIX_SUM_IMPLEMENTATION
        ... the same configuration ...
        #include "koi_algo.h"

        koi_algo_result r = u32_sum_prefix_sum(d_in, d_reduced, d_out, n);

    Algorithm: three launches. reduce gives each workgroup's total with an
    ordered upsweep; scan_reduced turns the totals into exclusive workgroup
    prefixes in one workgroup, chunk by chunk with a carry; scan runs an
    inclusive Hillis-Steele scan per workgroup and prepends its prefix.
    Every combine takes the earlier range as its left operand.

COMPILING & LINKING
    Requires koi.h and a koi compiler (koicc) for the kernels. Define
    KOI_ALGO_STATIC to declare the generated host functions static.

*/

#include "koi.h"

#ifndef KOI_ALGO_EXPORT
#   ifdef KOI_ALGO_STATIC
#       define KOI_ALGO_EXPORT static
#   else
#       ifdef __cplusplus
#           define KOI_ALGO_EXPORT extern "C"
#       else
#           define KOI_ALGO_EXPORT extern
#       endif
#   endif
#endif

#ifndef KOI_ALGO_NULL
#   define KOI_ALGO_NULL ((void *)0)
#endif

// koi checks maxComputeWorkgroupsPerDimension at launch
#ifndef KOI_ALGO_MAX_GROUPS
#   define KOI_ALGO_MAX_GROUPS 65535u
#endif

#define KOI_ALGO_CONCAT_RAW(a, b) a##_##b
#define KOI_ALGO_CONCAT(a, b) KOI_ALGO_CONCAT_RAW(a, b)
#define KOI_ALGO_NAME_(b) KOI_ALGO_CONCAT(KOI_ALGO_NAME, b)

// koi_launch pastes its kernel argument (__koi_stub_##kernel), which would
// stop a generated name like KOI_ALGO_NAME_(x) from expanding: go through a
// macro that expands it first
#define KOI_ALGO_LAUNCH(kernel, ...) koi_launch(kernel, __VA_ARGS__)

typedef unsigned koi_algo_result;
typedef enum koi_algo_result_enum
{
    koi_algo_ok = 0u,
    koi_algo_error = 1u,       // a koi call failed
    koi_algo_too_large = 2u,   // more workgroups than KOI_ALGO_MAX_GROUPS
} koi_algo_result_enum;

#endif // KOI_ALGO_H

/************** PREFIX SUM ****************/

#if defined(KOI_ALGO_PREFIX_SUM_DECLARATION) || defined(KOI_ALGO_PREFIX_SUM_IMPLEMENTATION)

#ifndef KOI_ALGO_WORKGROUP_SIZE
#   define KOI_ALGO_WORKGROUP_SIZE 256u
#endif

#endif

#ifdef KOI_ALGO_PREFIX_SUM_DECLARATION

KOI_ALGO_EXPORT unsigned KOI_ALGO_NAME_(prefix_groups_n)(unsigned n);

KOI_ALGO_EXPORT koi_algo_result KOI_ALGO_NAME_(prefix_sum)(
    koi_dptr(KOI_ALGO_INPUT) inputs,
    koi_dptr(KOI_ALGO_MONOID) reduced,
    koi_dptr(KOI_ALGO_MONOID) monoids,
    unsigned n
);

KOI_ALGO_EXPORT KOI_ALGO_MONOID KOI_ALGO_NAME_(prefix_sum_sequential)(
    const KOI_ALGO_INPUT * inputs,
    KOI_ALGO_MONOID * monoids,
    unsigned n
);

#ifdef KOI_ALGO_PREFIX_SUM_U8_TAG

// Inputs are u32 words of 4 u8 tags (tag i in byte i & 3, little-endian), so
// the scan gives one exclusive monoid per word. These read one tag's monoid
// from the word monoids, on the host or the device. They need FROM_INPUT to
// treat a zero byte as the identity: the word is masked to the tags before
// (or through) tag_i, and the padding after the last tag must be zero too.

// words holding tags_n tags
__host__ __device__ static unsigned KOI_ALGO_NAME_(prefix_tag_words_n)(const unsigned tags_n)
{
    return (unsigned)(((unsigned long long)tags_n + 3u) / 4u);
}

// combine of tags [0, tag_i)
__host__ __device__ static KOI_ALGO_MONOID KOI_ALGO_NAME_(prefix_tag_monoid)(
    const unsigned * const tag_words,
    const KOI_ALGO_MONOID * const word_monoids,
    const unsigned tag_i
)
{
    const unsigned word_i = tag_i >> 2u;
    const unsigned below = (1u << ((tag_i & 3u) * 8u)) - 1u;
    return KOI_ALGO_COMBINE(
        word_monoids[word_i],
        KOI_ALGO_FROM_INPUT(tag_words[word_i] & below, word_i)
    );
}

// combine of tags [0, tag_i]
__host__ __device__ static KOI_ALGO_MONOID KOI_ALGO_NAME_(prefix_tag_monoid_inclusive)(
    const unsigned * const tag_words,
    const KOI_ALGO_MONOID * const word_monoids,
    const unsigned tag_i
)
{
    const unsigned word_i = tag_i >> 2u;
    // 0xff, 0xffff, 0xffffff, 0xffffffff without shifting by 32
    const unsigned through = 0xffffffffu >> ((3u - (tag_i & 3u)) * 8u);
    return KOI_ALGO_COMBINE(
        word_monoids[word_i],
        KOI_ALGO_FROM_INPUT(tag_words[word_i] & through, word_i)
    );
}

#endif // KOI_ALGO_PREFIX_SUM_U8_TAG

#endif // KOI_ALGO_PREFIX_SUM_DECLARATION

#ifdef KOI_ALGO_PREFIX_SUM_IMPLEMENTATION

// the upsweep pairs (2sl, 2sl + s) and relies on the size being a power of two
typedef char KOI_ALGO_NAME_(prefix_workgroup_size_is_power_of_two)[
    (KOI_ALGO_WORKGROUP_SIZE & (KOI_ALGO_WORKGROUP_SIZE - 1u)) == 0u ? 1 : -1
];

// Inclusive Hillis-Steele scan of one value per invocation; sh[l] holds the
// inclusive value afterwards (visible to the whole workgroup).
__device__ static KOI_ALGO_MONOID KOI_ALGO_NAME_(prefix_workgroup_scan)(
    KOI_ALGO_MONOID * const sh,
    KOI_ALGO_MONOID agg
)
{
    const unsigned l = koi_local_index;
    sh[l] = agg;
    for (unsigned offset = 1u; offset < KOI_ALGO_WORKGROUP_SIZE; offset <<= 1u)
    {
        koi_workgroup_barrier();
        if (l >= offset)
        {
            agg = KOI_ALGO_COMBINE(sh[l - offset], agg);
        }
        koi_workgroup_barrier();
        sh[l] = agg;
    }
    koi_workgroup_barrier();
    return agg;
}

// reduced[wg] = combine of the workgroup's inputs, in order
__compute__ koi_workgroup_size(KOI_ALGO_WORKGROUP_SIZE, 1, 1)
void KOI_ALGO_NAME_(prefix_reduce)(
    const KOI_ALGO_INPUT * const inputs,
    KOI_ALGO_MONOID * const reduced,
    const unsigned n
)
{
    __workgroup__ KOI_ALGO_MONOID sh[KOI_ALGO_WORKGROUP_SIZE];

    const unsigned l = koi_local_index;
    const unsigned i = koi_global_id.x;

    sh[l] = i < n ? KOI_ALGO_FROM_INPUT(inputs[i], i) : KOI_ALGO_IDENTITY();

    // Ordered upsweep: at stride s, invocation l combines the adjacent pair
    // (2sl, 2sl + s), left operand first. Active invocations stay contiguous
    // (l < WG / 2s). idx + s < WG because idx is a multiple of 2s and WG is a
    // power of two.
    for (unsigned s = 1u; s < KOI_ALGO_WORKGROUP_SIZE; s <<= 1u)
    {
        koi_workgroup_barrier();
        const unsigned idx = 2u * s * l;
        if (idx < KOI_ALGO_WORKGROUP_SIZE)
        {
            sh[idx] = KOI_ALGO_COMBINE(sh[idx], sh[idx + s]);
        }
    }

    // invocation 0 wrote sh[0] at every step, so it reads its own write
    if (l == 0u) reduced[koi_workgroup_id.x] = sh[0];
}

// Turns the workgroup totals into exclusive workgroup prefixes, in place.
// Launched as a single workgroup; loops over chunks with a carry.
__compute__ koi_workgroup_size(KOI_ALGO_WORKGROUP_SIZE, 1, 1)
void KOI_ALGO_NAME_(prefix_scan_reduced)(
    KOI_ALGO_MONOID * const reduced,
    const unsigned groups_n
)
{
    __workgroup__ KOI_ALGO_MONOID sh[KOI_ALGO_WORKGROUP_SIZE];

    const unsigned l = koi_local_index;
    KOI_ALGO_MONOID carry = KOI_ALGO_IDENTITY();

    for (unsigned base = 0u; base < groups_n; base += KOI_ALGO_WORKGROUP_SIZE)
    {
        const unsigned i = base + l;
        const KOI_ALGO_MONOID value = i < groups_n ? reduced[i] : KOI_ALGO_IDENTITY();

        KOI_ALGO_NAME_(prefix_workgroup_scan)(sh, value);

        const KOI_ALGO_MONOID exclusive = l > 0u ? sh[l - 1u] : KOI_ALGO_IDENTITY();
        if (i < groups_n) reduced[i] = KOI_ALGO_COMBINE(carry, exclusive);

        carry = KOI_ALGO_COMBINE(carry, sh[KOI_ALGO_WORKGROUP_SIZE - 1u]);

        // everyone has read sh before the next chunk overwrites it
        koi_workgroup_barrier();
    }
}

// monoids[i] = reduced[wg] then the workgroup's inputs before i
__compute__ koi_workgroup_size(KOI_ALGO_WORKGROUP_SIZE, 1, 1)
void KOI_ALGO_NAME_(prefix_scan)(
    const KOI_ALGO_INPUT * const inputs,
    const KOI_ALGO_MONOID * const reduced,
    KOI_ALGO_MONOID * const monoids,
    const unsigned n
)
{
    __workgroup__ KOI_ALGO_MONOID sh[KOI_ALGO_WORKGROUP_SIZE];

    const unsigned l = koi_local_index;
    const unsigned i = koi_global_id.x;

    KOI_ALGO_NAME_(prefix_workgroup_scan)(
        sh,
        i < n ? KOI_ALGO_FROM_INPUT(inputs[i], i) : KOI_ALGO_IDENTITY()
    );

    KOI_ALGO_MONOID prefix = reduced[koi_workgroup_id.x];
    if (l > 0u) prefix = KOI_ALGO_COMBINE(prefix, sh[l - 1u]);

    if (i < n) monoids[i] = prefix;
}

KOI_ALGO_EXPORT unsigned KOI_ALGO_NAME_(prefix_groups_n)(const unsigned n)
{
    return (unsigned)(((unsigned long long)n + KOI_ALGO_WORKGROUP_SIZE - 1u) / KOI_ALGO_WORKGROUP_SIZE);
}

KOI_ALGO_EXPORT koi_algo_result KOI_ALGO_NAME_(prefix_sum)(
    koi_dptr(KOI_ALGO_INPUT) inputs,
    koi_dptr(KOI_ALGO_MONOID) reduced,
    koi_dptr(KOI_ALGO_MONOID) monoids,
    const unsigned n
)
{
    if (n == 0u) return koi_algo_ok;

    const unsigned groups_n = KOI_ALGO_NAME_(prefix_groups_n)(n);
    if (groups_n > KOI_ALGO_MAX_GROUPS) return koi_algo_too_large;

    const koi_dim3 groups = koi_dim3_make(groups_n, 1, 1);

    if (KOI_ALGO_LAUNCH(KOI_ALGO_NAME_(prefix_reduce), groups, inputs, reduced, n) != KOI_SUCCESS)
    {
        return koi_algo_error;
    }
    if (KOI_ALGO_LAUNCH(KOI_ALGO_NAME_(prefix_scan_reduced), koi_dim3_make(1, 1, 1), reduced, groups_n) != KOI_SUCCESS)
    {
        return koi_algo_error;
    }
    if (KOI_ALGO_LAUNCH(KOI_ALGO_NAME_(prefix_scan), groups, inputs, reduced, monoids, n) != KOI_SUCCESS)
    {
        return koi_algo_error;
    }

    return koi_algo_ok;
}

KOI_ALGO_EXPORT KOI_ALGO_MONOID KOI_ALGO_NAME_(prefix_sum_sequential)(
    const KOI_ALGO_INPUT * const inputs,
    KOI_ALGO_MONOID * const monoids,
    const unsigned n
)
{
    KOI_ALGO_MONOID agg = KOI_ALGO_IDENTITY();
    for (unsigned i = 0u; i < n; i++)
    {
        if (monoids != KOI_ALGO_NULL) monoids[i] = agg;
        agg = KOI_ALGO_COMBINE(agg, KOI_ALGO_FROM_INPUT(inputs[i], i));
    }
    return agg;
}

#endif // KOI_ALGO_PREFIX_SUM_IMPLEMENTATION

#undef KOI_ALGO_PREFIX_SUM_DECLARATION
#undef KOI_ALGO_PREFIX_SUM_IMPLEMENTATION

#undef KOI_ALGO_NAME
#undef KOI_ALGO_INPUT
#undef KOI_ALGO_MONOID
#undef KOI_ALGO_IDENTITY
#undef KOI_ALGO_COMBINE
#undef KOI_ALGO_FROM_INPUT
#undef KOI_ALGO_WORKGROUP_SIZE
#undef KOI_ALGO_PREFIX_SUM_U8_TAG

#ifndef KOI_ALGO_LICENSE
#define KOI_ALGO_LICENSE

/*
Zlib License

Copyright (c) 2026 Hollin Wilkins

This software is provided 'as-is', without any express or implied
warranty. In no event will the authors be held liable for any damages
arising from the use of this software.

Permission is granted to anyone to use this software for any purpose,
including commercial applications, and to alter it and redistribute it
freely, subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not
   claim that you wrote the original software. If you use this software
   in a product, an acknowledgment in the product documentation would be
   appreciated but is not required.
2. Altered source versions must be plainly marked as such, and must not be
   misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.
*/

#endif // KOI_ALGO_LICENSE
