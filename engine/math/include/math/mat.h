#pragma once

#include "math/simd.h"
#include "math/vec.h"

namespace aurora {

// Column-major matrices for column vectors: m[column][row], M * v, and A * B applies B first.
// The default is the identity. An initializer lists columns, so it reads transposed on the page.

struct Mat3 {
    Vec3 columns[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};

    constexpr Vec3& operator[](usize column) {
        AURORA_ASSERT(column < 3);
        return columns[column];
    }
    constexpr const Vec3& operator[](usize column) const {
        AURORA_ASSERT(column < 3);
        return columns[column];
    }

    friend constexpr bool operator==(const Mat3&, const Mat3&) = default;
};

struct Mat4 {
    Vec4 columns[4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};

    constexpr Vec4& operator[](usize column) {
        AURORA_ASSERT(column < 4);
        return columns[column];
    }
    constexpr const Vec4& operator[](usize column) const {
        AURORA_ASSERT(column < 4);
        return columns[column];
    }

    friend constexpr bool operator==(const Mat4&, const Mat4&) = default;
};

static_assert(sizeof(Mat3) == 36 && alignof(Mat3) == 4);
static_assert(sizeof(Mat4) == 64 && alignof(Mat4) == 4);

// Mat3

constexpr Vec3 operator*(const Mat3& m, const Vec3& v) {
    return m.columns[0] * v.x + m.columns[1] * v.y + m.columns[2] * v.z;
}

constexpr Mat3 operator*(const Mat3& a, const Mat3& b) {
    return {{a * b.columns[0], a * b.columns[1], a * b.columns[2]}};
}

constexpr Mat3 transpose(const Mat3& m) {
    const Vec3& a = m.columns[0];
    const Vec3& b = m.columns[1];
    const Vec3& c = m.columns[2];
    return {{{a.x, b.x, c.x}, {a.y, b.y, c.y}, {a.z, b.z, c.z}}};
}

// The signed volume of the box spanned by the columns; negative when the matrix mirrors.
constexpr f32 determinant(const Mat3& m) {
    return dot(cross(m.columns[0], m.columns[1]), m.columns[2]);
}

// m must be invertible.
Mat3 inverse(const Mat3& m);

constexpr bool nearly_equal(const Mat3& a, const Mat3& b, f32 tolerance = default_tolerance) {
    return nearly_equal(a.columns[0], b.columns[0], tolerance) && nearly_equal(a.columns[1], b.columns[1], tolerance) &&
           nearly_equal(a.columns[2], b.columns[2], tolerance);
}

// Counterclockwise when the axis points at the viewer.
Mat3 make_rotation(const Vec3& unit_axis, f32 angle);

// Mat4

namespace detail {

// The columns of a matrix weighted by the lanes of v.
inline F32x4 combine(F32x4 c0, F32x4 c1, F32x4 c2, F32x4 c3, F32x4 v) {
    return (c0 * swizzle<0, 0, 0, 0>(v) + c1 * swizzle<1, 1, 1, 1>(v)) +
           (c2 * swizzle<2, 2, 2, 2>(v) + c3 * swizzle<3, 3, 3, 3>(v));
}

} // namespace detail

inline Vec4 operator*(const Mat4& m, const Vec4& v) {
    return to_vec4(detail::combine(load(m.columns[0]), load(m.columns[1]), load(m.columns[2]), load(m.columns[3]), load(v)));
}

inline Mat4 operator*(const Mat4& a, const Mat4& b) {
    const F32x4 c0 = load(a.columns[0]);
    const F32x4 c1 = load(a.columns[1]);
    const F32x4 c2 = load(a.columns[2]);
    const F32x4 c3 = load(a.columns[3]);
    return {{to_vec4(detail::combine(c0, c1, c2, c3, load(b.columns[0]))),
             to_vec4(detail::combine(c0, c1, c2, c3, load(b.columns[1]))),
             to_vec4(detail::combine(c0, c1, c2, c3, load(b.columns[2]))),
             to_vec4(detail::combine(c0, c1, c2, c3, load(b.columns[3])))}};
}

constexpr Mat4 transpose(const Mat4& m) {
    const Vec4& a = m.columns[0];
    const Vec4& b = m.columns[1];
    const Vec4& c = m.columns[2];
    const Vec4& d = m.columns[3];
    return {{{a.x, b.x, c.x, d.x}, {a.y, b.y, c.y, d.y}, {a.z, b.z, c.z, d.z}, {a.w, b.w, c.w, d.w}}};
}

f32 determinant(const Mat4& m);

// m must be invertible. For any matrix; inverse_affine is cheaper when it applies.
Mat4 inverse(const Mat4& m);

constexpr bool nearly_equal(const Mat4& a, const Mat4& b, f32 tolerance = default_tolerance) {
    return nearly_equal(a.columns[0], b.columns[0], tolerance) && nearly_equal(a.columns[1], b.columns[1], tolerance) &&
           nearly_equal(a.columns[2], b.columns[2], tolerance) && nearly_equal(a.columns[3], b.columns[3], tolerance);
}

// Affine matrices: a Mat3 and a translation, with (0, 0, 0, 1) as the last row. Every combination of
// translation, rotation, scale and shear is one; a perspective projection is not.

constexpr bool is_affine(const Mat4& m) {
    return m.columns[0].w == 0.0f && m.columns[1].w == 0.0f && m.columns[2].w == 0.0f && m.columns[3].w == 1.0f;
}

constexpr Mat4 make_mat4(const Mat3& linear, const Vec3& offset) {
    return {{make_vec4(linear.columns[0], 0.0f), make_vec4(linear.columns[1], 0.0f), make_vec4(linear.columns[2], 0.0f),
             make_vec4(offset, 1.0f)}};
}

constexpr Mat4 make_translation(const Vec3& offset) { return make_mat4(Mat3{}, offset); }

constexpr Mat3 make_scaling(const Vec3& factors) {
    return {{{factors.x, 0, 0}, {0, factors.y, 0}, {0, 0, factors.z}}};
}

// The upper-left 3x3: the matrix without its translation.
constexpr Mat3 to_mat3(const Mat4& m) {
    return {{xyz(m.columns[0]), xyz(m.columns[1]), xyz(m.columns[2])}};
}

// m must be affine: a projection needs m * make_vec4(point, 1) and a division by w.
constexpr Vec3 transform_point(const Mat4& m, const Vec3& point) {
    AURORA_ASSERT(is_affine(m));
    return xyz(m.columns[0]) * point.x + xyz(m.columns[1]) * point.y + xyz(m.columns[2]) * point.z + xyz(m.columns[3]);
}

// Ignores the translation. Not for surface normals: see normal_matrix.
constexpr Vec3 transform_direction(const Mat4& m, const Vec3& direction) {
    return xyz(m.columns[0]) * direction.x + xyz(m.columns[1]) * direction.y + xyz(m.columns[2]) * direction.z;
}

// m must be affine and invertible.
Mat4 inverse_affine(const Mat4& m);

// Keeps normals perpendicular to their surface under non-uniform scale. The results are not unit
// length: normalize them. Works for flattened objects (one scale of 0), which have no inverse.
Mat3 normal_matrix(const Mat4& m);

struct TrsParts {
    Vec3 translation;
    Mat3 rotation;
    Vec3 scale{1, 1, 1};
};

// Splits m into translation * rotation * scale. False, leaving out unchanged, when no such split
// exists: m is not affine, has shear or has a scale of 0. A mirrored matrix gets a negative scale.x.
[[nodiscard]] bool decompose(const Mat4& m, TrsParts& out);

} // namespace aurora
