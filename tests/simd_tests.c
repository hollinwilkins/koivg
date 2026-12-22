#include "unity.h"
#include "unity_internals.h"

#include "hw_simd.h"

#include <stdint.h>

// hw_simd.h's integer lanes and hash, checked against plain C: built once
// with SIMD (HWSIMD_ENABLED) and once without, so every backend agrees

void setUp(void) {}
void tearDown(void) {}

static uint32_t rotl(const uint32_t x, const int n) { return (x << n) | (x >> (32 - n)); }

static uint32_t word_le(const unsigned char * b)
{
    return (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24;
}

// the hash in scalar C: four murmur3 lanes over 16-byte blocks (the tail zero
// padded), mixed in order with the length
static uint32_t reference_hash(const unsigned char * bytes, const uint32_t len, const uint32_t seed)
{
    uint32_t acc[4] = { seed, seed ^ 0x9e3779b9u, seed ^ 0x7f4a7c15u, seed ^ 0x94d049bbu };
    for (uint32_t i = 0; i < len; i += 16u)
    {
        unsigned char block[16] = {0};
        for (uint32_t j = 0; j < 16u && i + j < len; j++) block[j] = bytes[i + j];
        for (int l = 0; l < 4; l++)
        {
            uint32_t k = word_le(block + l * 4) * 0xcc9e2d51u;
            k = rotl(k, 15) * 0x1b873593u;
            acc[l] = rotl(acc[l] ^ k, 13) * 5u + 0xe6546b64u;
        }
    }
    uint32_t h = len;
    for (int l = 0; l < 4; l++) h = rotl(h ^ acc[l], 13) * 5u + 0xe6546b64u;
    h ^= h >> 16; h *= 0x85ebca6bu; h ^= h >> 13; h *= 0xc2b2ae35u;
    return h ^ (h >> 16);
}

static void test_u32x4_ops(void)
{
    const unsigned char bytes[17] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
    const uint32_t a[4] = { 0xffffffffu, 0x80000001u, 12345u, 0x9e3779b9u };
    const uint32_t b[4] = { 2u, 0x7fffffffu, 0xdeadbeefu, 3u };
    const hwsimd_u32x4 va = hwsimd_u32x4_set(a[0], a[1], a[2], a[3]);
    const hwsimd_u32x4 vb = hwsimd_u32x4_set(b[0], b[1], b[2], b[3]);
    uint32_t r[4];
    hwsimd_u32x4_store(r, hwsimd_u32x4_add(va, vb));
    for (int i = 0; i < 4; i++) TEST_ASSERT_EQUAL_HEX32(a[i] + b[i], r[i]);
    hwsimd_u32x4_store(r, hwsimd_u32x4_mul(va, vb));
    for (int i = 0; i < 4; i++) TEST_ASSERT_EQUAL_HEX32(a[i] * b[i], r[i]);
    hwsimd_u32x4_store(r, hwsimd_u32x4_xor(va, vb));
    for (int i = 0; i < 4; i++) TEST_ASSERT_EQUAL_HEX32(a[i] ^ b[i], r[i]);
    hwsimd_u32x4_store(r, hwsimd_u32x4_or(va, vb));
    for (int i = 0; i < 4; i++) TEST_ASSERT_EQUAL_HEX32(a[i] | b[i], r[i]);
    for (int n = 1; n < 32; n += 5)
    {
        hwsimd_u32x4_store(r, hwsimd_u32x4_shl(va, n));
        for (int i = 0; i < 4; i++) TEST_ASSERT_EQUAL_HEX32(a[i] << n, r[i]);
        hwsimd_u32x4_store(r, hwsimd_u32x4_shr(va, n));
        for (int i = 0; i < 4; i++) TEST_ASSERT_EQUAL_HEX32(a[i] >> n, r[i]);
        hwsimd_u32x4_store(r, hwsimd_u32x4_rotl(va, n));
        for (int i = 0; i < 4; i++) TEST_ASSERT_EQUAL_HEX32(rotl(a[i], n), r[i]);
    }
    hwsimd_u32x4_store(r, hwsimd_u32x4_splat(7u));
    for (int i = 0; i < 4; i++) TEST_ASSERT_EQUAL_HEX32(7u, r[i]);
    // unaligned
    hwsimd_u32x4_store(r, hwsimd_u32x4_loadu(bytes + 1));
    for (int i = 0; i < 4; i++) TEST_ASSERT_EQUAL_HEX32(word_le(bytes + 1 + i * 4), r[i]);
}

static void test_hash32(void)
{
    unsigned char bytes[80];
    uint32_t x = 1u;
    for (int i = 0; i < 80; i++)
    {
        x = x * 1664525u + 1013904223u;
        bytes[i] = (unsigned char)(x >> 24);
    }
    for (uint32_t len = 0; len <= 79u; len++)
    {
        TEST_ASSERT_EQUAL_HEX32(reference_hash(bytes + 1, len, 0u), hwsimd_hash32(bytes + 1, len, 0u));
        TEST_ASSERT_EQUAL_HEX32(reference_hash(bytes, len, 0xabcdu), hwsimd_hash32(bytes, len, 0xabcdu));
    }
    // a zero tail isn't the same as a shorter input
    const unsigned char zeros[8] = {0};
    TEST_ASSERT_NOT_EQUAL(hwsimd_hash32(zeros, 4u, 0u), hwsimd_hash32(zeros, 8u, 0u));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_u32x4_ops);
    RUN_TEST(test_hash32);
    return UNITY_END();
}
