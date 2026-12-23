#include "math/quat.h"

namespace aurora {

Quat normalize(const Quat& q) {
    const f32 squared = dot(q, q);
    AURORA_ASSERT(squared > min_normalizable_length_squared, "normalizing a zero quaternion");
    const f32 scale = 1.0f / std::sqrt(squared);
    return {q.x * scale, q.y * scale, q.z * scale, q.w * scale};
}

Quat make_quat(const Vec3& unit_axis, f32 angle) {
    AURORA_ASSERT(nearly_equal(length_squared(unit_axis), 1.0f, 1e-3f), "the axis must be a unit vector");
    const Vec3 v = unit_axis * std::sin(angle * 0.5f);
    return {v.x, v.y, v.z, std::cos(angle * 0.5f)};
}

AxisAngle to_axis_angle(const Quat& q) {
    AURORA_ASSERT(is_unit(q));
    const Quat shorter = q.w < 0.0f ? -q : q;
    const Vec3 v{shorter.x, shorter.y, shorter.z};
    const f32  sine = length(v);
    if (sine < 1e-12f) {
        return {}; // no rotation: any axis will do
    }
    return {v / sine, 2.0f * std::atan2(sine, shorter.w)}; // acos(w) loses small angles
}

Quat make_quat(const EulerAngles& angles) {
    const Quat pitch{std::sin(angles.pitch * 0.5f), 0, 0, std::cos(angles.pitch * 0.5f)};
    const Quat yaw{0, std::sin(angles.yaw * 0.5f), 0, std::cos(angles.yaw * 0.5f)};
    const Quat roll{0, 0, std::sin(angles.roll * 0.5f), std::cos(angles.roll * 0.5f)};
    return yaw * pitch * roll;
}

EulerAngles to_euler(const Quat& q) {
    const Mat3  m = to_mat3(q);
    const Vec3& x = m.columns[0];
    const Vec3& y = m.columns[1];
    const Vec3& z = m.columns[2];

    const f32   cos_pitch = std::sqrt(z.x * z.x + z.z * z.z);
    EulerAngles angles;
    angles.pitch = std::atan2(-z.y, cos_pitch);
    if (cos_pitch < 3e-4f) { // straight up or down: the terms below are mostly rounding error
        angles.yaw = std::atan2(-x.z, x.x);
    } else {
        angles.yaw  = std::atan2(z.x, z.z);
        angles.roll = std::atan2(x.y, y.y);
    }
    return angles;
}

Mat3 to_mat3(const Quat& q) {
    AURORA_ASSERT(is_unit(q));
    const f32 xx = 2.0f * q.x * q.x;
    const f32 yy = 2.0f * q.y * q.y;
    const f32 zz = 2.0f * q.z * q.z;
    const f32 xy = 2.0f * q.x * q.y;
    const f32 xz = 2.0f * q.x * q.z;
    const f32 yz = 2.0f * q.y * q.z;
    const f32 wx = 2.0f * q.w * q.x;
    const f32 wy = 2.0f * q.w * q.y;
    const f32 wz = 2.0f * q.w * q.z;
    return {{{1.0f - yy - zz, xy + wz, xz - wy}, {xy - wz, 1.0f - xx - zz, yz + wx}, {xz + wy, yz - wx, 1.0f - xx - yy}}};
}

// Mike Day, "Converting a Rotation Matrix to a Quaternion": each branch divides by a component that is
// at least 1/2, so none loses precision.
Quat to_quat(const Mat3& m) {
    const Vec3& a = m.columns[0];
    const Vec3& b = m.columns[1];
    const Vec3& c = m.columns[2];
    AURORA_ASSERT(nearly_equal(transpose(m) * m, Mat3{}, 1e-3f) && determinant(m) > 0.0f, "the matrix is not a pure rotation");

    Quat q;
    f32  t; // four times the square of the largest component of its branch
    if (c.z < 0.0f) {
        if (a.x > b.y) {
            t = 1.0f + a.x - b.y - c.z;
            q = {t, a.y + b.x, c.x + a.z, b.z - c.y};
        } else {
            t = 1.0f - a.x + b.y - c.z;
            q = {a.y + b.x, t, b.z + c.y, c.x - a.z};
        }
    } else {
        if (a.x < -b.y) {
            t = 1.0f - a.x - b.y + c.z;
            q = {c.x + a.z, b.z + c.y, t, a.y - b.x};
        } else {
            t = 1.0f + a.x + b.y + c.z;
            q = {b.z - c.y, c.x - a.z, a.y - b.x, t};
        }
    }
    const f32 scale = 0.5f / std::sqrt(t);
    return {q.x * scale, q.y * scale, q.z * scale, q.w * scale};
}

Quat make_quat_between(const Vec3& unit_from, const Vec3& unit_to) {
    AURORA_ASSERT(nearly_equal(length_squared(unit_from), 1.0f, 1e-3f) && nearly_equal(length_squared(unit_to), 1.0f, 1e-3f),
                  "both vectors must be unit vectors");
    // The quaternion is (cross(from, to), 1 + dot(from, to)), normalized. Both parts are computed from
    // the sum, which is exact for nearly opposite vectors, where the direct forms are rounding error.
    const Vec3 sum = unit_from + unit_to;
    const f32  w   = 0.5f * length_squared(sum);
    if (w < 1e-12f) {
        const Vec3 axis = orthonormal_basis(unit_from).tangent;
        return {axis.x, axis.y, axis.z, 0.0f};
    }
    const Vec3 v = cross(unit_from, sum);
    return normalize(Quat{v.x, v.y, v.z, w});
}

namespace {

Quat weighted_sum(const Quat& a, f32 weight_a, const Quat& b, f32 weight_b) {
    return {a.x * weight_a + b.x * weight_b, a.y * weight_a + b.y * weight_b, a.z * weight_a + b.z * weight_b,
            a.w * weight_a + b.w * weight_b};
}

} // namespace

Quat nlerp(const Quat& a, const Quat& b, f32 t) {
    AURORA_ASSERT(is_unit(a) && is_unit(b));
    return normalize(weighted_sum(a, 1.0f - t, b, dot(a, b) < 0.0f ? -t : t));
}

Quat slerp(const Quat& a, const Quat& b, f32 t) {
    AURORA_ASSERT(is_unit(a) && is_unit(b));
    const f32 signed_cosine = dot(a, b);
    const f32 cosine        = std::fabs(signed_cosine);
    if (cosine > 0.9995f) {
        return nlerp(a, b, t); // the sine below tends to 0, and both paths agree
    }
    const f32 angle    = std::acos(cosine);
    const f32 weight_a = std::sin((1.0f - t) * angle);
    const f32 weight_b = std::sin(t * angle);
    return normalize(weighted_sum(a, weight_a, b, signed_cosine < 0.0f ? -weight_b : weight_b)); // normalizing divides by sin(angle)
}

} // namespace aurora
