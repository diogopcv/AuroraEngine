#include "math/mat.h"

namespace aurora {

namespace {

// Shared by inverse and determinant: Lengyel, "Foundations of Game Engine Development", vol. 1, 1.7.
// The matrix is split into the upper parts a, b, c, d of its columns and its last row (x, y, z, w).
struct Minors {
    F32x4 s, t, u, v;
    f32   det;
};

struct Columns {
    F32x4 a, b, c, d;
};

Columns load_columns(const Mat4& m) {
    return {load(m.columns[0]), load(m.columns[1]), load(m.columns[2]), load(m.columns[3])};
}

// Lane 3 of every result is 0: the crosses clear it, and in u and v it is x * y - y * x.
Minors compute_minors(const Columns& m) {
    Minors result;
    result.s   = cross3(m.a, m.b);
    result.t   = cross3(m.c, m.d);
    result.u   = m.a * swizzle<3, 3, 3, 3>(m.b) - m.b * swizzle<3, 3, 3, 3>(m.a);
    result.v   = m.c * swizzle<3, 3, 3, 3>(m.d) - m.d * swizzle<3, 3, 3, 3>(m.c);
    result.det = horizontal_sum(result.s * result.v + result.t * result.u);
    return result;
}

} // namespace

Mat3 inverse(const Mat3& m) {
    const Vec3 row0 = cross(m.columns[1], m.columns[2]);
    const Vec3 row1 = cross(m.columns[2], m.columns[0]);
    const Vec3 row2 = cross(m.columns[0], m.columns[1]);
    const f32  det  = dot(row2, m.columns[2]);
    AURORA_ASSERT(det != 0.0f, "the matrix has no inverse");
    const f32 scale = 1.0f / det;
    return transpose(Mat3{{row0 * scale, row1 * scale, row2 * scale}});
}

Mat3 make_rotation(const Vec3& unit_axis, f32 angle) {
    const Vec3& n = unit_axis;
    AURORA_ASSERT(nearly_equal(length_squared(n), 1.0f, 1e-3f), "the axis must be a unit vector");
    const f32  s = std::sin(angle);
    const f32  c = std::cos(angle);
    const Vec3 k = n * (1.0f - c);
    return {{{k.x * n.x + c, k.x * n.y + s * n.z, k.x * n.z - s * n.y},
             {k.y * n.x - s * n.z, k.y * n.y + c, k.y * n.z + s * n.x},
             {k.z * n.x + s * n.y, k.z * n.y - s * n.x, k.z * n.z + c}}};
}

f32 determinant(const Mat4& m) { return compute_minors(load_columns(m)).det; }

Mat4 inverse(const Mat4& m) {
    const Columns col           = load_columns(m);
    const auto [s, t, u, v, det] = compute_minors(col);
    AURORA_ASSERT(det != 0.0f, "the matrix has no inverse");

    const F32x4 scale = splat(1.0f / det);

    // The first three lanes of each row of the inverse.
    F32x4 row0 = cross3(col.b, v) + t * swizzle<3, 3, 3, 3>(col.b);
    F32x4 row1 = cross3(v, col.a) - t * swizzle<3, 3, 3, 3>(col.a);
    F32x4 row2 = cross3(col.d, u) + s * swizzle<3, 3, 3, 3>(col.d);
    F32x4 row3 = cross3(u, col.c) - s * swizzle<3, 3, 3, 3>(col.c);
    transpose(row0, row1, row2, row3);

    // The last column: the dot products -(b . t), a . t, -(d . s), c . s, summed side by side.
    F32x4 x = -(col.b * t);
    F32x4 y = col.a * t;
    F32x4 z = -(col.d * s);
    F32x4 w = col.c * s;
    transpose(x, y, z, w);

    return {{to_vec4(row0 * scale), to_vec4(row1 * scale), to_vec4(row2 * scale), to_vec4((x + y + z) * scale)}};
}

Mat4 inverse_affine(const Mat4& m) {
    AURORA_ASSERT(is_affine(m));
    const Columns col  = load_columns(m);
    F32x4         row0 = cross3(col.b, col.c);
    F32x4         row1 = cross3(col.c, col.a);
    F32x4         row2 = cross3(col.a, col.b);
    F32x4         zero = splat(0.0f);
    const f32     det  = horizontal_sum(row2 * col.c);
    AURORA_ASSERT(det != 0.0f, "the matrix has no inverse");

    const F32x4 scale = splat(1.0f / det);
    transpose(row0, row1, row2, zero);
    row0 = row0 * scale;
    row1 = row1 * scale;
    row2 = row2 * scale;
    const F32x4 offset = row0 * swizzle<0, 0, 0, 0>(col.d) + row1 * swizzle<1, 1, 1, 1>(col.d) + row2 * swizzle<2, 2, 2, 2>(col.d);
    return {{to_vec4(row0), to_vec4(row1), to_vec4(row2), to_vec4(make_f32x4(0, 0, 0, 1) - offset)}};
}

// The inverse transpose is the cofactor matrix over the determinant. Only its direction matters, so
// the division is dropped and just the determinant's sign is kept.
Mat3 normal_matrix(const Mat4& m) {
    const Mat3 linear = to_mat3(m);
    const Vec3 c0     = cross(linear.columns[1], linear.columns[2]);
    const Vec3 c1     = cross(linear.columns[2], linear.columns[0]);
    const Vec3 c2     = cross(linear.columns[0], linear.columns[1]);
    const f32  sign   = dot(c2, linear.columns[2]) < 0.0f ? -1.0f : 1.0f;
    return {{c0 * sign, c1 * sign, c2 * sign}};
}

bool decompose(const Mat4& m, TrsParts& out) {
    if (!is_affine(m)) {
        return false;
    }
    Mat3 axes = to_mat3(m);
    Vec3 factors;
    for (usize i = 0; i < 3; ++i) {
        const f32 squared = length_squared(axes.columns[i]);
        if (!(squared > min_normalizable_length_squared)) { // also rejects NaN
            return false;
        }
        factors[i] = std::sqrt(squared);
        axes.columns[i] /= factors[i];
    }

    constexpr f32 max_shear = 1e-4f; // cosine between axes that should be perpendicular
    if (std::fabs(dot(axes.columns[0], axes.columns[1])) > max_shear ||
        std::fabs(dot(axes.columns[0], axes.columns[2])) > max_shear ||
        std::fabs(dot(axes.columns[1], axes.columns[2])) > max_shear) {
        return false;
    }

    if (determinant(axes) < 0.0f) {
        factors.x       = -factors.x;
        axes.columns[0] = -axes.columns[0];
    }
    out = {xyz(m.columns[3]), axes, factors};
    return true;
}

} // namespace aurora
