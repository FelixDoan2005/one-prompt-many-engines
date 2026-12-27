// Thin wrappers over the integer vector instructions used by the network.
// AVX2 when the build enables it, SSE2 on any other x86-64, plain loops
// elsewhere.
#pragma once

#include "common.h"

#if defined(__AVX2__)
#include <immintrin.h>
#elif defined(__SSE2__)
#include <emmintrin.h>
#endif

namespace LARK_NS::simd {

#if defined(__AVX2__)

using Vec = __m256i;
constexpr int LANES16 = 16;
LARK_INLINE Vec load(const void* p) { return _mm256_load_si256(static_cast<const Vec*>(p)); }
LARK_INLINE void store(void* p, Vec v) { _mm256_store_si256(static_cast<Vec*>(p), v); }
LARK_INLINE Vec zero() { return _mm256_setzero_si256(); }
LARK_INLINE Vec set16(int v) { return _mm256_set1_epi16(i16(v)); }
LARK_INLINE Vec add16(Vec a, Vec b) { return _mm256_add_epi16(a, b); }
LARK_INLINE Vec sub16(Vec a, Vec b) { return _mm256_sub_epi16(a, b); }
LARK_INLINE Vec min16(Vec a, Vec b) { return _mm256_min_epi16(a, b); }
LARK_INLINE Vec max16(Vec a, Vec b) { return _mm256_max_epi16(a, b); }
LARK_INLINE Vec mullo16(Vec a, Vec b) { return _mm256_mullo_epi16(a, b); }
LARK_INLINE Vec madd16(Vec a, Vec b) { return _mm256_madd_epi16(a, b); }
LARK_INLINE Vec mulhi_u16(Vec a, Vec b) { return _mm256_mulhi_epu16(a, b); }
template <int N>
LARK_INLINE Vec shl16(Vec a) { return _mm256_slli_epi16(a, N); }
LARK_INLINE Vec add32(Vec a, Vec b) { return _mm256_add_epi32(a, b); }
LARK_INLINE i32 sum32(Vec v) {
    __m128i s = _mm_add_epi32(_mm256_castsi256_si128(v), _mm256_extracti128_si256(v, 1));
    s = _mm_add_epi32(s, _mm_shuffle_epi32(s, 0x4E));
    s = _mm_add_epi32(s, _mm_shuffle_epi32(s, 0xB1));
    return _mm_cvtsi128_si32(s);
}

#elif defined(__SSE2__)

using Vec = __m128i;
constexpr int LANES16 = 8;
LARK_INLINE Vec load(const void* p) { return _mm_load_si128(static_cast<const Vec*>(p)); }
LARK_INLINE void store(void* p, Vec v) { _mm_store_si128(static_cast<Vec*>(p), v); }
LARK_INLINE Vec zero() { return _mm_setzero_si128(); }
LARK_INLINE Vec set16(int v) { return _mm_set1_epi16(i16(v)); }
LARK_INLINE Vec add16(Vec a, Vec b) { return _mm_add_epi16(a, b); }
LARK_INLINE Vec sub16(Vec a, Vec b) { return _mm_sub_epi16(a, b); }
LARK_INLINE Vec min16(Vec a, Vec b) { return _mm_min_epi16(a, b); }
LARK_INLINE Vec max16(Vec a, Vec b) { return _mm_max_epi16(a, b); }
LARK_INLINE Vec mullo16(Vec a, Vec b) { return _mm_mullo_epi16(a, b); }
LARK_INLINE Vec madd16(Vec a, Vec b) { return _mm_madd_epi16(a, b); }
LARK_INLINE Vec mulhi_u16(Vec a, Vec b) { return _mm_mulhi_epu16(a, b); }
template <int N>
LARK_INLINE Vec shl16(Vec a) { return _mm_slli_epi16(a, N); }
LARK_INLINE Vec add32(Vec a, Vec b) { return _mm_add_epi32(a, b); }
LARK_INLINE i32 sum32(Vec s) {
    s = _mm_add_epi32(s, _mm_shuffle_epi32(s, 0x4E));
    s = _mm_add_epi32(s, _mm_shuffle_epi32(s, 0xB1));
    return _mm_cvtsi128_si32(s);
}

#else

struct Vec {
    i16 v[8];
};
constexpr int LANES16 = 8;
LARK_INLINE Vec load(const void* p) {
    Vec r;
    std::memcpy(&r, p, sizeof(r));
    return r;
}
LARK_INLINE void store(void* p, Vec v) { std::memcpy(p, &v, sizeof(v)); }
LARK_INLINE Vec set16(int x) {
    Vec r;
    for (i16& e : r.v) e = i16(x);
    return r;
}
LARK_INLINE Vec zero() { return set16(0); }
#define LARK_LANEWISE(name, expr)              \
    LARK_INLINE Vec name(Vec a, Vec b) {       \
        for (int i = 0; i < 8; ++i) {          \
            const int x = a.v[i], y = b.v[i];  \
            a.v[i] = i16(expr);                \
        }                                      \
        return a;                              \
    }
LARK_LANEWISE(add16, x + y)
LARK_LANEWISE(sub16, x - y)
LARK_LANEWISE(min16, x < y ? x : y)
LARK_LANEWISE(max16, x > y ? x : y)
LARK_LANEWISE(mullo16, x * y)
LARK_LANEWISE(mulhi_u16, u32(u16(x)) * u32(u16(y)) >> 16)
#undef LARK_LANEWISE
template <int N>
LARK_INLINE Vec shl16(Vec a) {
    for (i16& e : a.v) e = i16(e << N);
    return a;
}
LARK_INLINE Vec madd16(Vec a, Vec b) {
    Vec r;
    for (int i = 0; i < 4; ++i) {
        const i32 s = i32(a.v[2 * i]) * b.v[2 * i] + i32(a.v[2 * i + 1]) * b.v[2 * i + 1];
        std::memcpy(&r.v[2 * i], &s, 4);
    }
    return r;
}
LARK_INLINE Vec add32(Vec a, Vec b) {
    for (int i = 0; i < 4; ++i) {
        i32 x, y;
        std::memcpy(&x, &a.v[2 * i], 4);
        std::memcpy(&y, &b.v[2 * i], 4);
        x += y;
        std::memcpy(&a.v[2 * i], &x, 4);
    }
    return a;
}
LARK_INLINE i32 sum32(Vec a) {
    i32 s = 0;
    for (int i = 0; i < 4; ++i) {
        i32 x;
        std::memcpy(&x, &a.v[2 * i], 4);
        s += x;
    }
    return s;
}

#endif

}  // namespace LARK_NS::simd
