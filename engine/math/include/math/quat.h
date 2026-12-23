#pragma once

#include "math/mat.h"
#include "math/vec.h"

namespace aurora {

// A rotation: (x, y, z) is the axis times sin(angle / 2), w is cos(angle / 2), as in glTF. The default
// is no rotation. Rotations are unit quaternions; q and -q are the same rotation.
struct Quat {
    f32 x = 0.0f;
    f32 y = 0.0f;
    f32 z = 0.0f;
    f32 w = 1.0f;

    friend constexpr bool operator==(const Quat&, const Quat&) = default;
};

static_assert(sizeof(Quat) == 16 && alignof(Quat) == 4);

constexpr Quat operator-(const Quat& q) { return {-q.x, -q.y, -q.z, -q.w}; }

constexpr f32 dot(const Quat& a, const Quat& b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }

constexpr bool is_unit(const Quat& q) { return nearly_equal(dot(q, q), 1.0f, 1e-3f); }

// a * b applies b first, like matrices.
constexpr Quat operator*(const Quat& a, const Quat& b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
            a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
            a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}

// Rotates v.
constexpr Vec3 operator*(const Quat& q, const Vec3& v) {
    AURORA_ASSERT(is_unit(q));
    const Vec3 u{q.x, q.y, q.z};
    const Vec3 t = 2.0f * cross(u, v);
    return v + q.w * t + cross(u, t);
}

// The opposite rotation.
constexpr Quat inverse(const Quat& q) {
    AURORA_ASSERT(is_unit(q));
    return {-q.x, -q.y, -q.z, q.w};
}

// Long chains of products drift from unit length: normalize the result now and then.
Quat normalize(const Quat& q);

constexpr bool nearly_equal(const Quat& a, const Quat& b, f32 tolerance = default_tolerance) {
    return nearly_equal(a.x, b.x, tolerance) && nearly_equal(a.y, b.y, tolerance) && nearly_equal(a.z, b.z, tolerance) &&
           nearly_equal(a.w, b.w, tolerance);
}

// Also true when the signs differ.
constexpr bool same_rotation(const Quat& a, const Quat& b, f32 tolerance = default_tolerance) {
    return nearly_equal(a, b, tolerance) || nearly_equal(a, -b, tolerance);
}

// Counterclockwise when the axis points at the viewer.
Quat make_quat(const Vec3& unit_axis, f32 angle);

struct AxisAngle {
    Vec3 axis{1, 0, 0};
    f32  angle = 0.0f; // 0 to pi
};

AxisAngle to_axis_angle(const Quat& q);

// Angles in radians. Applied to an object in the order roll (around Z), pitch (X), yaw (Y).
struct EulerAngles {
    f32 pitch = 0.0f;
    f32 yaw   = 0.0f;
    f32 roll  = 0.0f;
};

Quat make_quat(const EulerAngles& angles);

// Pitch is within -pi/2 to pi/2. Looking straight up or down, yaw and roll turn around the same axis:
// roll is then 0 and yaw holds both.
EulerAngles to_euler(const Quat& q);

Mat3 to_mat3(const Quat& q);

// m must be a pure rotation: no scale, shear or mirroring.
Quat to_quat(const Mat3& m);

// The shortest rotation that takes one unit vector to the other. For opposite vectors, half a turn
// around some perpendicular axis.
Quat make_quat_between(const Vec3& unit_from, const Vec3& unit_to);

// Both interpolate along the shorter arc and return a unit quaternion. nlerp is cheaper and its
// speed varies slightly along the arc; slerp turns at constant speed.
Quat nlerp(const Quat& a, const Quat& b, f32 t);
Quat slerp(const Quat& a, const Quat& b, f32 t);

} // namespace aurora
