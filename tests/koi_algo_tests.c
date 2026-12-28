#include "unity.h"
#include "unity_internals.h"

#include "koi_algo.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Tests koi_algo.h's prefix sum with monoids that are NOT commutative, so any
// combine taken in the wrong order changes the result. Each scan is checked
// against an independent reference and against the sequential host version.
// Every test runs on Koi's CPU runtime, then again on the default GPU backend.

static const char * backend_name = "";

void setUp(void)
{
}

void tearDown(void)
{
}

/************** monoids ****************/

// affine maps x -> a * x + b (mod 2^32), combined as "a then b": composition
// is associative but not commutative
typedef struct affine
{
    unsigned a;
    unsigned b;
} affine;

__host__ __device__ static affine affine_identity(void)
{
    return (affine){ .a = 1u, .b = 0u };
}

__host__ __device__ static affine affine_combine(const affine f, const affine g)
{
    // g(f(x)) = g.a * (f.a * x + f.b) + g.b
    return (affine){ .a = g.a * f.a, .b = g.a * f.b + g.b };
}

__host__ __device__ static affine affine_from_input(const affine input, const unsigned index)
{
    (void)index;
    return input;
}

// bicyclic: unmatched (pops, pushes) of a bracket sequence
typedef struct bicyclic
{
    unsigned pops;
    unsigned pushes;
} bicyclic;

enum { OTHER = 0u, PUSH = 1u, POP = 2u };

__host__ __device__ static bicyclic bicyclic_identity(void)
{
    return (bicyclic){ 0u, 0u };
}

__host__ __device__ static bicyclic bicyclic_combine(const bicyclic a, const bicyclic b)
{
    return (bicyclic){
        .pops = a.pops + (b.pops > a.pushes ? b.pops - a.pushes : 0u),
        .pushes = b.pushes + (a.pushes > b.pops ? a.pushes - b.pops : 0u),
    };
}

__host__ __device__ static bicyclic bicyclic_from_input(const unsigned input, const unsigned index)
{
    (void)index;
    return (bicyclic){ .pops = input == POP ? 1u : 0u, .pushes = input == PUSH ? 1u : 0u };
}

// index + 1 of the last flagged input (0 = none): checks the index argument
__host__ __device__ static unsigned last_identity(void)
{
    return 0u;
}

__host__ __device__ static unsigned last_combine(const unsigned a, const unsigned b)
{
    return a > b ? a : b;
}

__host__ __device__ static unsigned last_from_input(const unsigned input, const unsigned index)
{
    return input != 0u ? index + 1u : 0u;
}

/************** instances ****************/

#define KOI_ALGO_PREFIX_SUM_DECLARATION
#define KOI_ALGO_PREFIX_SUM_IMPLEMENTATION
#define KOI_ALGO_STATIC
#define KOI_ALGO_NAME affine
#define KOI_ALGO_INPUT affine
#define KOI_ALGO_MONOID affine
#define KOI_ALGO_IDENTITY affine_identity
#define KOI_ALGO_COMBINE affine_combine
#define KOI_ALGO_FROM_INPUT affine_from_input
#include "koi_algo.h"

#define KOI_ALGO_PREFIX_SUM_DECLARATION
#define KOI_ALGO_PREFIX_SUM_IMPLEMENTATION
#define KOI_ALGO_NAME bicyclic
#define KOI_ALGO_INPUT unsigned
#define KOI_ALGO_MONOID bicyclic
#define KOI_ALGO_IDENTITY bicyclic_identity
#define KOI_ALGO_COMBINE bicyclic_combine
#define KOI_ALGO_FROM_INPUT bicyclic_from_input
#include "koi_algo.h"

// a smaller workgroup, so the multi-chunk path of scan_reduced is cheap
#define KOI_ALGO_PREFIX_SUM_DECLARATION
#define KOI_ALGO_PREFIX_SUM_IMPLEMENTATION
#define KOI_ALGO_NAME affine64
#define KOI_ALGO_INPUT affine
#define KOI_ALGO_MONOID affine
#define KOI_ALGO_IDENTITY affine_identity
#define KOI_ALGO_COMBINE affine_combine
#define KOI_ALGO_FROM_INPUT affine_from_input
#define KOI_ALGO_WORKGROUP_SIZE 64u
#include "koi_algo.h"

#define KOI_ALGO_PREFIX_SUM_DECLARATION
#define KOI_ALGO_PREFIX_SUM_IMPLEMENTATION
#define KOI_ALGO_NAME last
#define KOI_ALGO_INPUT unsigned
#define KOI_ALGO_MONOID unsigned
#define KOI_ALGO_IDENTITY last_identity
#define KOI_ALGO_COMBINE last_combine
#define KOI_ALGO_FROM_INPUT last_from_input
#include "koi_algo.h"

// u8 tags, 4 per word: count of tags with bit 0, and index + 1 of the last
// tag with bit 1. A zero byte contributes nothing, as U8_TAG requires.
typedef struct tag_monoid
{
    unsigned count;
    unsigned last;
} tag_monoid;

__host__ __device__ static tag_monoid tag_identity(void)
{
    return (tag_monoid){ 0u, 0u };
}

__host__ __device__ static tag_monoid tag_combine(const tag_monoid a, const tag_monoid b)
{
    return (tag_monoid){ .count = a.count + b.count, .last = a.last > b.last ? a.last : b.last };
}

__host__ __device__ static tag_monoid tag_from_word(const unsigned word, const unsigned word_i)
{
    tag_monoid m = { 0u, 0u };
    for (unsigned k = 0u; k < 4u; k++)
    {
        const unsigned tag = (word >> (8u * k)) & 0xffu;
        m.count += tag & 1u;
        if (tag & 2u) m.last = word_i * 4u + k + 1u;
    }
    return m;
}

#define KOI_ALGO_PREFIX_SUM_DECLARATION
#define KOI_ALGO_PREFIX_SUM_IMPLEMENTATION
#define KOI_ALGO_PREFIX_SUM_U8_TAG
#define KOI_ALGO_NAME tags
#define KOI_ALGO_INPUT unsigned
#define KOI_ALGO_MONOID tag_monoid
#define KOI_ALGO_IDENTITY tag_identity
#define KOI_ALGO_COMBINE tag_combine
#define KOI_ALGO_FROM_INPUT tag_from_word
#include "koi_algo.h"

// the per-tag helpers on the device
__compute__ koi_workgroup_size(64, 1, 1)
void expand_tags(
    const unsigned * const tag_words,
    const tag_monoid * const word_monoids,
    tag_monoid * const exclusive,
    tag_monoid * const inclusive,
    const unsigned tags_n
)
{
    const unsigned i = koi_global_id.x;
    if (i < tags_n)
    {
        exclusive[i] = tags_prefix_tag_monoid(tag_words, word_monoids, i);
        inclusive[i] = tags_prefix_tag_monoid_inclusive(tag_words, word_monoids, i);
    }
}

// the radix sort's histogram scan: unsigned sums
__host__ __device__ static unsigned u32_zero(void)
{
    return 0u;
}

__host__ __device__ static unsigned u32_add(const unsigned a, const unsigned b)
{
    return a + b;
}

__host__ __device__ static unsigned u32_from_input(const unsigned input, const unsigned index)
{
    (void)index;
    return input;
}

#define KOI_ALGO_PREFIX_SUM_DECLARATION
#define KOI_ALGO_PREFIX_SUM_IMPLEMENTATION
#define KOI_ALGO_STATIC
#define KOI_ALGO_NAME u32_sum
#define KOI_ALGO_INPUT unsigned
#define KOI_ALGO_MONOID unsigned
#define KOI_ALGO_IDENTITY u32_zero
#define KOI_ALGO_COMBINE u32_add
#define KOI_ALGO_FROM_INPUT u32_from_input
#include "koi_algo.h"

// items sorted by key ^ param (so param reaches the digit function); index
// is the item's original position, to check stability
typedef struct pair
{
    unsigned key;
    unsigned index;
} pair;

__host__ __device__ static unsigned pair_digit(const pair item, const unsigned shift, const unsigned param)
{
    return (item.key ^ param) >> shift;
}

#define KOI_ALGO_RADIX_SORT_DECLARATION
#define KOI_ALGO_RADIX_SORT_IMPLEMENTATION
#define KOI_ALGO_STATIC
#define KOI_ALGO_NAME pairs
#define KOI_ALGO_ITEM pair
#define KOI_ALGO_RADIX_DIGIT pair_digit
#define KOI_ALGO_RADIX_SCAN u32_sum
#include "koi_algo.h"

/************** running a scan ****************/

// Runs NAME's GPU scan over host inputs and returns the exclusive monoids
// (n of them, caller frees), checking them against the sequential version.
// The indirect scan runs too, its count on the device and its capacity
// past it, and must give the same monoids.
#define DEFINE_GPU_SCAN(NAME, INPUT, MONOID) \
static MONOID * NAME##_gpu_scan(const INPUT * const inputs, const unsigned n) \
{ \
    const unsigned capacity = n + 300u; \
    const unsigned groups_n = NAME##_prefix_groups_n(capacity); \
    const size_t alloc_n = capacity; \
    koi_dptr(INPUT) d_inputs; \
    koi_dptr(MONOID) d_reduced; \
    koi_dptr(MONOID) d_monoids; \
    koi_dptr(unsigned) d_count; \
    koi_dptr(koi_dispatch_indirect_args) d_indirect; \
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_inputs, alloc_n * sizeof(INPUT))); \
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_reduced, groups_n * sizeof(MONOID))); \
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_monoids, alloc_n * sizeof(MONOID))); \
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_count, sizeof(unsigned))); \
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_indirect, 3u * sizeof(koi_dispatch_indirect_args))); \
    if (n > 0) TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(d_inputs, inputs, n * sizeof(INPUT))); \
    TEST_ASSERT_EQUAL(KOI_SUCCESS, NAME##_prefix_sum(d_inputs, d_reduced, d_monoids, n)); \
    MONOID * const monoids = malloc(alloc_n * sizeof(MONOID)); \
    TEST_ASSERT_NOT_NULL(monoids); \
    if (n > 0) TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(monoids, d_monoids, n * sizeof(MONOID))); \
    \
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(d_count, &n, sizeof(n))); \
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memset(d_monoids, 0, alloc_n * sizeof(MONOID))); \
    TEST_ASSERT_EQUAL(KOI_SUCCESS, NAME##_prefix_sum_indirect(d_inputs, d_reduced, d_monoids, capacity, d_count, d_indirect)); \
    MONOID * const indirect = malloc(alloc_n * sizeof(MONOID)); \
    TEST_ASSERT_NOT_NULL(indirect); \
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(indirect, d_monoids, alloc_n * sizeof(MONOID))); \
    if (n > 0) TEST_ASSERT_EQUAL_MEMORY_MESSAGE(monoids, indirect, n * sizeof(MONOID), backend_name); \
    /* nothing past the count is written */ \
    MONOID zero; \
    memset(&zero, 0, sizeof(zero)); \
    for (unsigned i = n; i < capacity; i++) TEST_ASSERT_EQUAL_MEMORY_MESSAGE(&zero, &indirect[i], sizeof(MONOID), backend_name); \
    free(indirect); \
    koi_free(d_inputs); \
    koi_free(d_reduced); \
    koi_free(d_monoids); \
    koi_free(d_count); \
    koi_free(d_indirect); \
    \
    MONOID * const sequential = malloc(alloc_n * sizeof(MONOID)); \
    TEST_ASSERT_NOT_NULL(sequential); \
    NAME##_prefix_sum_sequential(inputs, sequential, n); \
    for (unsigned i = 0; i < n; i++) \
    { \
        char message[96]; \
        snprintf(message, sizeof(message), "%s: %s gpu != sequential at %u", backend_name, #NAME, i); \
        TEST_ASSERT_EQUAL_MEMORY_MESSAGE(&sequential[i], &monoids[i], sizeof(MONOID), message); \
    } \
    free(sequential); \
    return monoids; \
}

DEFINE_GPU_SCAN(affine, affine, affine)
DEFINE_GPU_SCAN(affine64, affine, affine)
DEFINE_GPU_SCAN(bicyclic, unsigned, bicyclic)
DEFINE_GPU_SCAN(last, unsigned, unsigned)
DEFINE_GPU_SCAN(tags, unsigned, tag_monoid)

static unsigned lcg(unsigned * const state)
{
    *state = *state * 1664525u + 1013904223u;
    return *state;
}

/************** checks ****************/

// reference: compose the maps one at a time, in order
static void check_affine(const unsigned n, const unsigned seed, const int small_wg)
{
    affine * const inputs = malloc((n > 0 ? n : 1) * sizeof(affine));
    TEST_ASSERT_NOT_NULL(inputs);
    unsigned state = seed;
    for (unsigned i = 0; i < n; i++)
    {
        // odd multipliers never collapse the product to 0
        inputs[i] = (affine){ .a = lcg(&state) | 1u, .b = lcg(&state) };
    }

    affine * const monoids = small_wg ? affine64_gpu_scan(inputs, n) : affine_gpu_scan(inputs, n);

    affine expected = { 1u, 0u };
    for (unsigned i = 0; i < n; i++)
    {
        char message[96];
        snprintf(message, sizeof(message), "%s: affine at %u", backend_name, i);
        TEST_ASSERT_EQUAL_HEX32_MESSAGE(expected.a, monoids[i].a, message);
        TEST_ASSERT_EQUAL_HEX32_MESSAGE(expected.b, monoids[i].b, message);
        expected.a = inputs[i].a * expected.a;
        expected.b = inputs[i].a * expected.b + inputs[i].b;
    }

    free(monoids);
    free(inputs);
}

// reference: simulate the stack. Before input i, pops counts pops that found
// the stack empty and pushes is the stack's size.
static void check_bicyclic(const unsigned n, const unsigned seed)
{
    unsigned * const inputs = malloc((n > 0 ? n : 1) * sizeof(unsigned));
    TEST_ASSERT_NOT_NULL(inputs);
    unsigned state = seed;
    for (unsigned i = 0; i < n; i++) inputs[i] = (lcg(&state) >> 16) % 3u;

    bicyclic * const monoids = bicyclic_gpu_scan(inputs, n);

    unsigned pops = 0;
    unsigned depth = 0;
    for (unsigned i = 0; i < n; i++)
    {
        char message[96];
        snprintf(message, sizeof(message), "%s: bicyclic at %u", backend_name, i);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(pops, monoids[i].pops, message);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(depth, monoids[i].pushes, message);
        if (inputs[i] == PUSH) depth++;
        if (inputs[i] == POP)
        {
            if (depth > 0) depth--;
            else pops++;
        }
    }

    free(monoids);
    free(inputs);
}

static void check_last(const unsigned n, const unsigned seed)
{
    unsigned * const inputs = malloc((n > 0 ? n : 1) * sizeof(unsigned));
    TEST_ASSERT_NOT_NULL(inputs);
    unsigned state = seed;
    // sparse flags, so "last" stays the same across long runs and workgroups
    for (unsigned i = 0; i < n; i++) inputs[i] = (lcg(&state) >> 16) % 997u == 0u;

    unsigned * const monoids = last_gpu_scan(inputs, n);

    unsigned last = 0;
    for (unsigned i = 0; i < n; i++)
    {
        char message[96];
        snprintf(message, sizeof(message), "%s: last at %u", backend_name, i);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(last, monoids[i], message);
        if (inputs[i]) last = i + 1u;
    }

    free(monoids);
    free(inputs);
}

static void check_tags(const unsigned tags_n, const unsigned seed)
{
    const unsigned words_n = tags_prefix_tag_words_n(tags_n);
    // zeroed, so the padding after the last tag is zero
    unsigned * const words = calloc(words_n > 0 ? words_n : 1, sizeof(unsigned));
    TEST_ASSERT_NOT_NULL(words);
    unsigned char * const bytes = (unsigned char *)words;
    unsigned state = seed;
    for (unsigned i = 0; i < tags_n; i++) bytes[i] = (unsigned char)(lcg(&state) >> 24);

    tag_monoid * const monoids = tags_gpu_scan(words, words_n);

    // the helpers on the device
    tag_monoid * exclusive = KOI_ALGO_NULL;
    tag_monoid * inclusive = KOI_ALGO_NULL;
    if (tags_n > 0)
    {
        koi_dptr(unsigned) d_words;
        koi_dptr(tag_monoid) d_monoids;
        koi_dptr(tag_monoid) d_exclusive;
        koi_dptr(tag_monoid) d_inclusive;
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_words, words_n * sizeof(unsigned)));
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_monoids, words_n * sizeof(tag_monoid)));
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_exclusive, tags_n * sizeof(tag_monoid)));
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_inclusive, tags_n * sizeof(tag_monoid)));
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(d_words, words, words_n * sizeof(unsigned)));
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(d_monoids, monoids, words_n * sizeof(tag_monoid)));
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_launch(
            expand_tags,
            koi_dim3_make((tags_n + 63u) / 64u, 1, 1),
            d_words, d_monoids, d_exclusive, d_inclusive, tags_n
        ));
        exclusive = malloc(tags_n * sizeof(tag_monoid));
        inclusive = malloc(tags_n * sizeof(tag_monoid));
        TEST_ASSERT_NOT_NULL(exclusive);
        TEST_ASSERT_NOT_NULL(inclusive);
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(exclusive, d_exclusive, tags_n * sizeof(tag_monoid)));
        TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(inclusive, d_inclusive, tags_n * sizeof(tag_monoid)));
        koi_free(d_words);
        koi_free(d_monoids);
        koi_free(d_exclusive);
        koi_free(d_inclusive);
    }

    tag_monoid expected = { 0u, 0u };
    for (unsigned i = 0; i < tags_n; i++)
    {
        char message[96];
        snprintf(message, sizeof(message), "%s: tag %u", backend_name, i);

        const tag_monoid host_exclusive = tags_prefix_tag_monoid(words, monoids, i);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected.count, host_exclusive.count, message);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected.last, host_exclusive.last, message);
        TEST_ASSERT_EQUAL_MEMORY_MESSAGE(&host_exclusive, &exclusive[i], sizeof(tag_monoid), message);

        expected.count += bytes[i] & 1u;
        if (bytes[i] & 2u) expected.last = i + 1u;

        const tag_monoid host_inclusive = tags_prefix_tag_monoid_inclusive(words, monoids, i);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected.count, host_inclusive.count, message);
        TEST_ASSERT_EQUAL_UINT32_MESSAGE(expected.last, host_inclusive.last, message);
        TEST_ASSERT_EQUAL_MEMORY_MESSAGE(&host_inclusive, &inclusive[i], sizeof(tag_monoid), message);
    }

    free(exclusive);
    free(inclusive);
    free(monoids);
    free(words);
}

/************** radix sort ****************/

static unsigned sort_bits;
static unsigned sort_param;

static unsigned sort_key(const pair p)
{
    const unsigned k = p.key ^ sort_param;
    return sort_bits >= 32u ? k : k & ((1u << sort_bits) - 1u);
}

// by key bits, then original position: what a stable sort gives
static int compare_pairs(const void * const a, const void * const b)
{
    const pair * const pa = a;
    const pair * const pb = b;
    const unsigned ka = sort_key(*pa);
    const unsigned kb = sort_key(*pb);
    if (ka != kb) return ka < kb ? -1 : 1;
    if (pa->index != pb->index) return pa->index < pb->index ? -1 : 1;
    return 0;
}

// Sorts n items held in a buffer `extra` items longer (the count is read on
// the device) by key_bits, and checks the first n against a stable host
// sort and the sequential version. Keys are random in key_spread bits, so
// many repeat.
static void check_radix(const unsigned n, const unsigned extra, const unsigned key_bits, const unsigned key_spread, const unsigned param, const unsigned seed)
{
    const unsigned capacity = n + extra;
    const unsigned alloc_n = capacity > 0 ? capacity : 1;
    pair * const items = malloc(alloc_n * sizeof(pair));
    TEST_ASSERT_NOT_NULL(items);
    unsigned state = seed;
    for (unsigned i = 0; i < capacity; i++)
    {
        const unsigned r = lcg(&state) ^ (lcg(&state) >> 16);
        items[i].key = key_spread >= 32u ? r : r & ((1u << key_spread) - 1u);
        items[i].index = i < n ? i : 0xdeadbeefu;
    }

    const unsigned histograms_n = pairs_radix_histograms_n(capacity);
    const unsigned reduced_n = u32_sum_prefix_groups_n(histograms_n);
    koi_dptr(pair) d_items;
    koi_dptr(pair) d_scratch;
    koi_dptr(unsigned) d_histograms;
    koi_dptr(unsigned) d_offsets;
    koi_dptr(unsigned) d_reduced;
    koi_dptr(unsigned) d_count;
    koi_dptr(koi_dispatch_indirect_args) d_indirect;
    koi_dptr(unsigned) d_histograms_count;
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_indirect, pairs_radix_dispatch_n() * sizeof(koi_dispatch_indirect_args)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_histograms_count, sizeof(unsigned)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_items, alloc_n * sizeof(pair)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_scratch, alloc_n * sizeof(pair)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_histograms, (histograms_n > 0 ? histograms_n : 1) * sizeof(unsigned)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_offsets, (histograms_n > 0 ? histograms_n : 1) * sizeof(unsigned)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_reduced, (reduced_n > 0 ? reduced_n : 1) * sizeof(unsigned)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_count, sizeof(unsigned)));
    if (capacity > 0) TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(d_items, items, capacity * sizeof(pair)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(d_count, &n, sizeof(n)));

    koi_dptr(pair) d_sorted;
    TEST_ASSERT_EQUAL(KOI_SUCCESS, pairs_radix_sort(
        d_items, d_scratch, d_histograms, d_offsets, d_reduced, capacity, d_count, d_indirect, d_histograms_count,
        key_bits, param, &d_sorted
    ));
    const unsigned passes = (key_bits + 3u) / 4u;
    TEST_ASSERT_TRUE(d_sorted == ((capacity > 0 && passes % 2u == 1u) ? d_scratch : d_items));

    pair * const actual = malloc(alloc_n * sizeof(pair));
    TEST_ASSERT_NOT_NULL(actual);
    if (n > 0) TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_memcpy(actual, d_sorted, n * sizeof(pair)));

    sort_bits = passes * 4u;
    sort_param = param;
    pair * const expected = malloc(alloc_n * sizeof(pair));
    memcpy(expected, items, n * sizeof(pair));
    qsort(expected, n, sizeof(pair), compare_pairs);

    char message[128];
    snprintf(message, sizeof(message), "%s: radix n %u extra %u bits %u", backend_name, n, extra, key_bits);
    if (n > 0) TEST_ASSERT_EQUAL_MEMORY_MESSAGE(expected, actual, n * sizeof(pair), message);

    // the host version agrees
    pair * const scratch = malloc(alloc_n * sizeof(pair));
    pairs_radix_sort_sequential(items, scratch, n, key_bits, param);
    if (n > 0) TEST_ASSERT_EQUAL_MEMORY_MESSAGE(expected, items, n * sizeof(pair), message);

    free(scratch);
    free(expected);
    free(actual);
    free(items);
    koi_free(d_items);
    koi_free(d_scratch);
    koi_free(d_histograms);
    koi_free(d_offsets);
    koi_free(d_reduced);
    koi_free(d_count);
    koi_free(d_indirect);
    koi_free(d_histograms_count);
}


/************** tests ****************/

// sizes around the workgroup (256) and past one scan_reduced chunk (256
// workgroups), where the carry is used
#define WG 256u
// (4 workgroups of inputs: the last scanned in one launch)
static const unsigned sizes[] = { 0u, 1u, 2u, WG - 1u, WG, WG + 1u, WG * 4u, WG * 4u + 1u, WG * 37u + 5u, WG * (WG * 2u + 3u) + 7u };
#define SIZES_N (sizeof(sizes) / sizeof(sizes[0]))

void test_affine_is_ordered(void)
{
    for (unsigned k = 0; k < SIZES_N; k++) check_affine(sizes[k], 100u + k, 0);
}

void test_affine_small_workgroup(void)
{
    // 64-wide workgroups: more than one scan_reduced chunk at 64 * 64 + 1
    const unsigned small[] = { 63u, 64u, 65u, 64u * 64u, 64u * 64u + 1u, 64u * (64u * 3u + 1u) + 9u };
    for (unsigned k = 0; k < sizeof(small) / sizeof(small[0]); k++) check_affine(small[k], 200u + k, 1);
}

void test_bicyclic(void)
{
    for (unsigned k = 0; k < SIZES_N; k++) check_bicyclic(sizes[k], 300u + k);
}

void test_index_argument(void)
{
    for (unsigned k = 0; k < SIZES_N; k++) check_last(sizes[k], 400u + k);
}

void test_u8_tags(void)
{
    // tag counts that end mid-word, at a word, and across workgroups (1024 tags)
    const unsigned tag_sizes[] = { 0u, 1u, 3u, 4u, 5u, 1023u, 1024u, 1025u, 1024u * 37u + 3u, 1024u * 300u + 2u };
    for (unsigned k = 0; k < sizeof(tag_sizes) / sizeof(tag_sizes[0]); k++) check_tags(tag_sizes[k], 500u + k);
}

void test_too_many_workgroups_is_refused(void)
{
    koi_dptr(unsigned) d_inputs;
    koi_dptr(unsigned) d_reduced;
    koi_dptr(unsigned) d_monoids;
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_inputs, sizeof(unsigned)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_reduced, sizeof(unsigned)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_monoids, sizeof(unsigned)));

    // one workgroup too many: refused before anything is launched
    const unsigned n = KOI_ALGO_MAX_GROUPS * WG + 1u;
    TEST_ASSERT_EQUAL_UINT32(KOI_ALGO_MAX_GROUPS + 1u, last_prefix_groups_n(n));
    TEST_ASSERT_EQUAL(KOI_ERROR_LIMIT_EXCEEDED, last_prefix_sum(d_inputs, d_reduced, d_monoids, n));
    TEST_ASSERT_EQUAL(KOI_ERROR_LIMIT_EXCEEDED, last_prefix_sum_indirect(d_inputs, d_reduced, d_monoids, n, d_inputs, KOI_ALGO_NULL));

    koi_free(d_inputs);
    koi_free(d_reduced);
    koi_free(d_monoids);
}

void test_radix_sizes(void)
{
    for (unsigned k = 0; k < SIZES_N; k++) check_radix(sizes[k], 0u, 32u, 32u, 0u, 600u + k);
}

// few distinct keys: long runs of equal keys must keep their order
void test_radix_is_stable(void)
{
    check_radix(WG * 41u + 7u, 0u, 8u, 3u, 0u, 700u);
}

// only the low key_bits sort; the bits above are ignored, an odd number of
// passes ends in the scratch buffer, and param reaches the digit function
void test_radix_key_bits(void)
{
    const unsigned bits[] = { 0u, 1u, 4u, 5u, 13u, 21u, 31u };
    for (unsigned k = 0; k < sizeof(bits) / sizeof(bits[0]); k++)
    {
        check_radix(WG * 9u + 3u, 0u, bits[k], 32u, 0x5a5a5a5au, 800u + k);
    }
}

// the count, read on the device, is less than the buffer: items past it are
// neither sorted nor written over the first count
void test_radix_count_below_capacity(void)
{
    check_radix(0u, WG * 2u, 16u, 32u, 0u, 900u);
    check_radix(WG * 5u + 1u, WG * 3u + 9u, 16u, 32u, 0u, 901u);
}

void test_radix_too_many_workgroups_is_refused(void)
{
    koi_dptr(pair) d_items;
    koi_dptr(unsigned) d_small;
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_items, sizeof(pair)));
    TEST_ASSERT_EQUAL(KOI_SUCCESS, koi_malloc(&d_small, sizeof(unsigned)));
    koi_dptr(pair) d_sorted;
    TEST_ASSERT_EQUAL(KOI_ERROR_LIMIT_EXCEEDED, pairs_radix_sort(
        d_items, d_items, d_small, d_small, d_small, KOI_ALGO_MAX_GROUPS * WG + 1u, d_small, KOI_ALGO_NULL, d_small, 8u, 0u, &d_sorted
    ));
    koi_free(d_items);
    koi_free(d_small);
}

void test_sequential_total(void)
{
    const affine inputs[] = { { 3u, 1u }, { 5u, 2u }, { 7u, 3u } };
    // x -> 7(5(3x + 1) + 2) + 3 = 105x + 52
    const affine total = affine_prefix_sum_sequential(inputs, KOI_ALGO_NULL, 3);
    TEST_ASSERT_EQUAL_UINT32(105u, total.a);
    TEST_ASSERT_EQUAL_UINT32(52u, total.b);
}

/************** main ****************/

static void run_all(void)
{
    RUN_TEST(test_affine_is_ordered);
    RUN_TEST(test_affine_small_workgroup);
    RUN_TEST(test_bicyclic);
    RUN_TEST(test_index_argument);
    RUN_TEST(test_u8_tags);
    RUN_TEST(test_too_many_workgroups_is_refused);
    RUN_TEST(test_radix_sizes);
    RUN_TEST(test_radix_is_stable);
    RUN_TEST(test_radix_key_bits);
    RUN_TEST(test_radix_count_below_capacity);
    RUN_TEST(test_radix_too_many_workgroups_is_refused);
}

int main(void)
{
    UNITY_BEGIN();

    RUN_TEST(test_sequential_total);

    koi_context * cpu = KOI_ALGO_NULL;
    if (koi_init_host(&cpu) == KOI_SUCCESS)
    {
        koi_set_context(cpu);
        backend_name = "cpu";
        run_all();
        koi_context_destroy(cpu);
    }
    else
    {
        printf("koi_init_host failed: %s\n", koi_get_error_string());
    }

    // the first GPU backend that starts (KOI_BACKEND picks one)
    const koi_backend gpu_order[] = { KOI_BACKEND_METAL, KOI_BACKEND_VULKAN, KOI_BACKEND_WEBGPU, KOI_BACKEND_NONE };
    koi_context * gpu = KOI_ALGO_NULL;
    if (koi_init(getenv("KOI_BACKEND") ? KOI_ALGO_NULL : gpu_order, &gpu) == KOI_SUCCESS)
    {
        koi_set_context(gpu);
        switch (koi_context_get_backend(gpu))
        {
            case KOI_BACKEND_METAL: backend_name = "metal"; break;
            case KOI_BACKEND_VULKAN: backend_name = "vulkan"; break;
            case KOI_BACKEND_WEBGPU: backend_name = "webgpu"; break;
            default: backend_name = "other"; break;
        }
        printf("GPU backend: %s\n", backend_name);
        run_all();
        koi_context_destroy(gpu);
    }
    else
    {
        printf("no GPU context, GPU runs skipped: %s\n", koi_get_error_string());
    }

    return UNITY_END();
}
