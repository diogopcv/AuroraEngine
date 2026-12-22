#pragma once

#include "core/types.h"

#include <limits>

namespace aurora {

inline constexpr f32 pi      = 3.14159265358979323846f;
inline constexpr f32 two_pi  = 6.28318530717958647693f;
inline constexpr f32 half_pi = 1.57079632679489661923f;

inline constexpr f32 default_tolerance = 1e-5f;

constexpr f32 radians(f32 angle_in_degrees) { return angle_in_degrees * (pi / 180.0f); }
constexpr f32 degrees(f32 angle_in_radians) { return angle_in_radians * (180.0f / pi); }

constexpr f32 clamp(f32 value, f32 low, f32 high) {
    return value < low ? low : (value > high ? high : value);
}

constexpr f32 saturate(f32 value) { return clamp(value, 0.0f, 1.0f); }

// Exact at t = 0 and t = 1; t is not clamped.
constexpr f32 lerp(f32 a, f32 b, f32 t) { return a * (1.0f - t) + b * t; }

// The t for which lerp(a, b, t) is value; a and b must differ.
constexpr f32 inverse_lerp(f32 a, f32 b, f32 value) { return (value - a) / (b - a); }

constexpr f32 smoothstep(f32 edge0, f32 edge1, f32 value) {
    const f32 t = saturate(inverse_lerp(edge0, edge1, value));
    return t * t * (3.0f - 2.0f * t);
}

// Absolute near zero, relative for magnitudes above 1. False when either value is NaN.
constexpr bool nearly_equal(f32 a, f32 b, f32 tolerance = default_tolerance) {
    if (a == b) {
        return true; // equal infinities
    }
    const f32 difference = a > b ? a - b : b - a;
    const f32 abs_a      = a < 0.0f ? -a : a;
    const f32 abs_b      = b < 0.0f ? -b : b;
    const f32 largest    = abs_a > abs_b ? abs_a : abs_b;
    if (largest > std::numeric_limits<f32>::max()) {
        return false; // one infinity: the relative bound below would be infinite too
    }
    return difference <= tolerance * (largest > 1.0f ? largest : 1.0f);
}

} // namespace aurora
