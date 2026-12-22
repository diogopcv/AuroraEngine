#pragma once

#include "math/vec.h"

namespace aurora {

struct IVec2 {
    i32 x = 0;
    i32 y = 0;

    friend constexpr bool operator==(const IVec2&, const IVec2&) = default;
};

struct IVec3 {
    i32 x = 0;
    i32 y = 0;
    i32 z = 0;

    friend constexpr bool operator==(const IVec3&, const IVec3&) = default;
};

// Sizes in pixels.
struct UVec2 {
    u32 x = 0;
    u32 y = 0;

    friend constexpr bool operator==(const UVec2&, const UVec2&) = default;
};

constexpr IVec2 operator+(const IVec2& a, const IVec2& b) { return {a.x + b.x, a.y + b.y}; }
constexpr IVec2 operator-(const IVec2& a, const IVec2& b) { return {a.x - b.x, a.y - b.y}; }
constexpr IVec3 operator+(const IVec3& a, const IVec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
constexpr IVec3 operator-(const IVec3& a, const IVec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }

constexpr Vec2 to_vec2(const IVec2& v) { return {static_cast<f32>(v.x), static_cast<f32>(v.y)}; }
constexpr Vec2 to_vec2(const UVec2& v) { return {static_cast<f32>(v.x), static_cast<f32>(v.y)}; }
constexpr Vec3 to_vec3(const IVec3& v) { return {static_cast<f32>(v.x), static_cast<f32>(v.y), static_cast<f32>(v.z)}; }

// The grid cell holding v: rounds towards minus infinity, unlike a cast. Values must fit in i32.
inline IVec2 floor_to_int(const Vec2& v) {
    return {static_cast<i32>(std::floor(v.x)), static_cast<i32>(std::floor(v.y))};
}
inline IVec3 floor_to_int(const Vec3& v) {
    return {static_cast<i32>(std::floor(v.x)), static_cast<i32>(std::floor(v.y)), static_cast<i32>(std::floor(v.z))};
}

} // namespace aurora
