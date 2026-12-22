#pragma once

#include "core/assert.h"
#include "core/types.h"
#include "math/scalar.h"

#include <cmath>
#include <concepts>

namespace aurora {

// Storage types: tightly packed f32 with no alignment beyond 4 bytes, so they can sit in vertex
// buffers and cooked files as they are. math/simd.h loads them into registers.

struct Vec2 {
    f32 x = 0.0f;
    f32 y = 0.0f;

    constexpr f32& operator[](usize index) {
        AURORA_ASSERT(index < 2);
        return index == 0 ? x : y;
    }
    constexpr f32 operator[](usize index) const {
        AURORA_ASSERT(index < 2);
        return index == 0 ? x : y;
    }

    friend constexpr bool operator==(const Vec2&, const Vec2&) = default;
};

constexpr Vec2 operator-(const Vec2& v) { return {-v.x, -v.y}; }
constexpr Vec2 operator+(const Vec2& a, const Vec2& b) { return {a.x + b.x, a.y + b.y}; }
constexpr Vec2 operator-(const Vec2& a, const Vec2& b) { return {a.x - b.x, a.y - b.y}; }
constexpr Vec2 operator*(const Vec2& a, const Vec2& b) { return {a.x * b.x, a.y * b.y}; }
constexpr Vec2 operator/(const Vec2& a, const Vec2& b) { return {a.x / b.x, a.y / b.y}; }
constexpr Vec2 operator*(const Vec2& v, f32 s) { return {v.x * s, v.y * s}; }
constexpr Vec2 operator*(f32 s, const Vec2& v) { return v * s; }
constexpr Vec2 operator/(const Vec2& v, f32 s) { return {v.x / s, v.y / s}; }
constexpr Vec2& operator+=(Vec2& a, const Vec2& b) { return a = a + b; }
constexpr Vec2& operator-=(Vec2& a, const Vec2& b) { return a = a - b; }
constexpr Vec2& operator*=(Vec2& v, f32 s) { return v = v * s; }
constexpr Vec2& operator/=(Vec2& v, f32 s) { return v = v / s; }

constexpr f32 dot(const Vec2& a, const Vec2& b) { return a.x * b.x + a.y * b.y; }
constexpr Vec2 min(const Vec2& a, const Vec2& b) { return {a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y}; }
constexpr Vec2 max(const Vec2& a, const Vec2& b) { return {a.x > b.x ? a.x : b.x, a.y > b.y ? a.y : b.y}; }
constexpr Vec2 abs(const Vec2& v) { return {v.x < 0.0f ? -v.x : v.x, v.y < 0.0f ? -v.y : v.y}; }
constexpr bool nearly_equal(const Vec2& a, const Vec2& b, f32 tolerance = default_tolerance) {
    return nearly_equal(a.x, b.x, tolerance) && nearly_equal(a.y, b.y, tolerance);
}

struct Vec3 {
    f32 x = 0.0f;
    f32 y = 0.0f;
    f32 z = 0.0f;

    constexpr f32& operator[](usize index) {
        AURORA_ASSERT(index < 3);
        return index == 0 ? x : index == 1 ? y : z;
    }
    constexpr f32 operator[](usize index) const {
        AURORA_ASSERT(index < 3);
        return index == 0 ? x : index == 1 ? y : z;
    }

    friend constexpr bool operator==(const Vec3&, const Vec3&) = default;
};

constexpr Vec3 operator-(const Vec3& v) { return {-v.x, -v.y, -v.z}; }
constexpr Vec3 operator+(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
constexpr Vec3 operator-(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
constexpr Vec3 operator*(const Vec3& a, const Vec3& b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
constexpr Vec3 operator/(const Vec3& a, const Vec3& b) { return {a.x / b.x, a.y / b.y, a.z / b.z}; }
constexpr Vec3 operator*(const Vec3& v, f32 s) { return {v.x * s, v.y * s, v.z * s}; }
constexpr Vec3 operator*(f32 s, const Vec3& v) { return v * s; }
constexpr Vec3 operator/(const Vec3& v, f32 s) { return {v.x / s, v.y / s, v.z / s}; }
constexpr Vec3& operator+=(Vec3& a, const Vec3& b) { return a = a + b; }
constexpr Vec3& operator-=(Vec3& a, const Vec3& b) { return a = a - b; }
constexpr Vec3& operator*=(Vec3& v, f32 s) { return v = v * s; }
constexpr Vec3& operator/=(Vec3& v, f32 s) { return v = v / s; }

constexpr f32 dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
constexpr Vec3 min(const Vec3& a, const Vec3& b) { return {a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y, a.z < b.z ? a.z : b.z}; }
constexpr Vec3 max(const Vec3& a, const Vec3& b) { return {a.x > b.x ? a.x : b.x, a.y > b.y ? a.y : b.y, a.z > b.z ? a.z : b.z}; }
constexpr Vec3 abs(const Vec3& v) { return {v.x < 0.0f ? -v.x : v.x, v.y < 0.0f ? -v.y : v.y, v.z < 0.0f ? -v.z : v.z}; }
constexpr bool nearly_equal(const Vec3& a, const Vec3& b, f32 tolerance = default_tolerance) {
    return nearly_equal(a.x, b.x, tolerance) && nearly_equal(a.y, b.y, tolerance) && nearly_equal(a.z, b.z, tolerance);
}

struct Vec4 {
    f32 x = 0.0f;
    f32 y = 0.0f;
    f32 z = 0.0f;
    f32 w = 0.0f;

    constexpr f32& operator[](usize index) {
        AURORA_ASSERT(index < 4);
        return index == 0 ? x : index == 1 ? y : index == 2 ? z : w;
    }
    constexpr f32 operator[](usize index) const {
        AURORA_ASSERT(index < 4);
        return index == 0 ? x : index == 1 ? y : index == 2 ? z : w;
    }

    friend constexpr bool operator==(const Vec4&, const Vec4&) = default;
};

constexpr Vec4 operator-(const Vec4& v) { return {-v.x, -v.y, -v.z, -v.w}; }
constexpr Vec4 operator+(const Vec4& a, const Vec4& b) { return {a.x + b.x, a.y + b.y, a.z + b.z, a.w + b.w}; }
constexpr Vec4 operator-(const Vec4& a, const Vec4& b) { return {a.x - b.x, a.y - b.y, a.z - b.z, a.w - b.w}; }
constexpr Vec4 operator*(const Vec4& a, const Vec4& b) { return {a.x * b.x, a.y * b.y, a.z * b.z, a.w * b.w}; }
constexpr Vec4 operator/(const Vec4& a, const Vec4& b) { return {a.x / b.x, a.y / b.y, a.z / b.z, a.w / b.w}; }
constexpr Vec4 operator*(const Vec4& v, f32 s) { return {v.x * s, v.y * s, v.z * s, v.w * s}; }
constexpr Vec4 operator*(f32 s, const Vec4& v) { return v * s; }
constexpr Vec4 operator/(const Vec4& v, f32 s) { return {v.x / s, v.y / s, v.z / s, v.w / s}; }
constexpr Vec4& operator+=(Vec4& a, const Vec4& b) { return a = a + b; }
constexpr Vec4& operator-=(Vec4& a, const Vec4& b) { return a = a - b; }
constexpr Vec4& operator*=(Vec4& v, f32 s) { return v = v * s; }
constexpr Vec4& operator/=(Vec4& v, f32 s) { return v = v / s; }

constexpr f32 dot(const Vec4& a, const Vec4& b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
constexpr Vec4 min(const Vec4& a, const Vec4& b) { return {a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y, a.z < b.z ? a.z : b.z, a.w < b.w ? a.w : b.w}; }
constexpr Vec4 max(const Vec4& a, const Vec4& b) { return {a.x > b.x ? a.x : b.x, a.y > b.y ? a.y : b.y, a.z > b.z ? a.z : b.z, a.w > b.w ? a.w : b.w}; }
constexpr Vec4 abs(const Vec4& v) { return {v.x < 0.0f ? -v.x : v.x, v.y < 0.0f ? -v.y : v.y, v.z < 0.0f ? -v.z : v.z, v.w < 0.0f ? -v.w : v.w}; }
constexpr bool nearly_equal(const Vec4& a, const Vec4& b, f32 tolerance = default_tolerance) {
    return nearly_equal(a.x, b.x, tolerance) && nearly_equal(a.y, b.y, tolerance) && nearly_equal(a.z, b.z, tolerance) && nearly_equal(a.w, b.w, tolerance);
}

static_assert(sizeof(Vec2) == 8 && sizeof(Vec3) == 12 && sizeof(Vec4) == 16);
static_assert(alignof(Vec2) == 4 && alignof(Vec3) == 4 && alignof(Vec4) == 4);

constexpr Vec2 xy(const Vec3& v) { return {v.x, v.y}; }
constexpr Vec3 xyz(const Vec4& v) { return {v.x, v.y, v.z}; }
constexpr Vec3 make_vec3(const Vec2& v, f32 z) { return {v.x, v.y, z}; }
constexpr Vec4 make_vec4(const Vec3& v, f32 w) { return {v.x, v.y, v.z, w}; } // w: 1 for points, 0 for directions

template <typename T>
concept FloatVector = std::same_as<T, Vec2> || std::same_as<T, Vec3> || std::same_as<T, Vec4>;

template <FloatVector V>
constexpr f32 length_squared(const V& v) {
    return dot(v, v);
}

template <FloatVector V>
f32 length(const V& v) {
    return std::sqrt(dot(v, v));
}

template <FloatVector V>
f32 distance(const V& a, const V& b) {
    return length(a - b);
}

// Below this squared length a vector has no reliable direction.
inline constexpr f32 min_normalizable_length_squared = 1e-30f;

// v must have a direction; use normalize_or when it may be zero.
template <FloatVector V>
V normalize(const V& v) {
    const f32 squared = dot(v, v);
    AURORA_ASSERT(squared > min_normalizable_length_squared, "normalizing a vector with no direction");
    return v / std::sqrt(squared);
}

template <FloatVector V>
V normalize_or(const V& v, const V& fallback) {
    const f32 squared = dot(v, v);
    return squared > min_normalizable_length_squared ? v / std::sqrt(squared) : fallback;
}

template <FloatVector V>
constexpr V clamp(const V& v, const V& low, const V& high) {
    return min(max(v, low), high);
}

template <FloatVector V>
constexpr V lerp(const V& a, const V& b, f32 t) {
    return a * (1.0f - t) + b * t;
}

// The direction v bounces off a surface with this unit normal.
template <FloatVector V>
constexpr V reflect(const V& v, const V& unit_normal) {
    return v - unit_normal * (2.0f * dot(v, unit_normal));
}

// The part of v along onto, which need not be unit length but must not be zero.
template <FloatVector V>
constexpr V project(const V& v, const V& onto) {
    const f32 squared = dot(onto, onto);
    AURORA_ASSERT(squared > min_normalizable_length_squared, "projecting onto a vector with no direction");
    return onto * (dot(v, onto) / squared);
}

// The part of v perpendicular to from.
template <FloatVector V>
constexpr V reject(const V& v, const V& from) {
    return v - project(v, from);
}

constexpr Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

struct OrthonormalBasis {
    Vec3 tangent;
    Vec3 bitangent;
};

// Two unit vectors perpendicular to unit_normal and to each other: cross(tangent, bitangent) is unit_normal.
OrthonormalBasis orthonormal_basis(const Vec3& unit_normal);

} // namespace aurora
