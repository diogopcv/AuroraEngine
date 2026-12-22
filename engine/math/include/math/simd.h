#pragma once

#include "core/types.h"
#include "math/vec.h"

#include <emmintrin.h> // SSE2, present on every x64 processor

namespace aurora {

// Four f32 lanes in a register. For local variables in hot loops, not for storage: keep data in
// arrays of f32 or Vec types and use load and store, which accept any address.
struct F32x4 {
    __m128 v;
};

// The result of a comparison: every bit of a lane is set or clear.
struct Mask32x4 {
    __m128 v;
};

inline F32x4 splat(f32 value) { return {_mm_set1_ps(value)}; }
inline F32x4 make_f32x4(f32 x, f32 y, f32 z, f32 w) { return {_mm_setr_ps(x, y, z, w)}; }

inline F32x4 load(const f32* four_floats) { return {_mm_loadu_ps(four_floats)}; }
inline F32x4 load(const Vec4& v) { return {_mm_loadu_ps(&v.x)}; }
inline F32x4 load(const Vec3& v, f32 w) { return {_mm_setr_ps(v.x, v.y, v.z, w)}; }

inline void store(f32* four_floats, F32x4 a) { _mm_storeu_ps(four_floats, a.v); }
inline Vec4 to_vec4(F32x4 a) {
    Vec4 result;
    _mm_storeu_ps(&result.x, a.v);
    return result;
}

inline F32x4 operator+(F32x4 a, F32x4 b) { return {_mm_add_ps(a.v, b.v)}; }
inline F32x4 operator-(F32x4 a, F32x4 b) { return {_mm_sub_ps(a.v, b.v)}; }
inline F32x4 operator*(F32x4 a, F32x4 b) { return {_mm_mul_ps(a.v, b.v)}; }
inline F32x4 operator/(F32x4 a, F32x4 b) { return {_mm_div_ps(a.v, b.v)}; }
inline F32x4 operator-(F32x4 a) { return {_mm_xor_ps(a.v, _mm_set1_ps(-0.0f))}; }

// a * b + c, rounded twice: SSE2 has no fused multiply-add.
inline F32x4 mul_add(F32x4 a, F32x4 b, F32x4 c) { return a * b + c; }

inline F32x4 min(F32x4 a, F32x4 b) { return {_mm_min_ps(a.v, b.v)}; }
inline F32x4 max(F32x4 a, F32x4 b) { return {_mm_max_ps(a.v, b.v)}; }
inline F32x4 abs(F32x4 a) { return {_mm_andnot_ps(_mm_set1_ps(-0.0f), a.v)}; }
inline F32x4 sqrt(F32x4 a) { return {_mm_sqrt_ps(a.v)}; }

inline Mask32x4 operator<(F32x4 a, F32x4 b) { return {_mm_cmplt_ps(a.v, b.v)}; }
inline Mask32x4 operator<=(F32x4 a, F32x4 b) { return {_mm_cmple_ps(a.v, b.v)}; }
inline Mask32x4 operator>(F32x4 a, F32x4 b) { return {_mm_cmpgt_ps(a.v, b.v)}; }
inline Mask32x4 operator>=(F32x4 a, F32x4 b) { return {_mm_cmpge_ps(a.v, b.v)}; }

inline Mask32x4 operator&(Mask32x4 a, Mask32x4 b) { return {_mm_and_ps(a.v, b.v)}; }
inline Mask32x4 operator|(Mask32x4 a, Mask32x4 b) { return {_mm_or_ps(a.v, b.v)}; }

// One bit per lane, lane 0 in bit 0.
inline u32 bits(Mask32x4 mask) { return static_cast<u32>(_mm_movemask_ps(mask.v)); }
inline bool any(Mask32x4 mask) { return bits(mask) != 0; }
inline bool all(Mask32x4 mask) { return bits(mask) == 0xF; }

// Per lane: if_set where the mask is set, if_clear elsewhere.
inline F32x4 select(Mask32x4 mask, F32x4 if_set, F32x4 if_clear) {
    return {_mm_or_ps(_mm_and_ps(mask.v, if_set.v), _mm_andnot_ps(mask.v, if_clear.v))};
}

// The lanes of a in the given order: swizzle<0, 0, 0, 0>(a) repeats lane 0.
template <u32 X, u32 Y, u32 Z, u32 W>
F32x4 swizzle(F32x4 a) {
    static_assert(X < 4 && Y < 4 && Z < 4 && W < 4);
    return {_mm_shuffle_ps(a.v, a.v, _MM_SHUFFLE(W, Z, Y, X))};
}

// Lanes 0 to 2 as vectors; lane 3 of the result is 0 for finite input.
inline F32x4 cross3(F32x4 a, F32x4 b) {
    return swizzle<1, 2, 0, 3>(a * swizzle<1, 2, 0, 3>(b) - swizzle<1, 2, 0, 3>(a) * b);
}

// Treats the four registers as the rows of a 4x4 matrix and swaps rows and columns in place.
inline void transpose(F32x4& a, F32x4& b, F32x4& c, F32x4& d) {
    _MM_TRANSPOSE4_PS(a.v, b.v, c.v, d.v);
}

// The sum of the four lanes.
inline f32 horizontal_sum(F32x4 a) {
    const __m128 pairs = _mm_add_ps(a.v, _mm_movehl_ps(a.v, a.v));
    return _mm_cvtss_f32(_mm_add_ss(pairs, _mm_shuffle_ps(pairs, pairs, 1)));
}

} // namespace aurora
