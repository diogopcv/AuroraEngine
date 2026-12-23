#include "math/transform.h"

namespace aurora {

Mat4 to_mat4(const Transform& t) {
    Mat3 linear = to_mat3(t.rotation);
    linear.columns[0] *= t.scale.x;
    linear.columns[1] *= t.scale.y;
    linear.columns[2] *= t.scale.z;
    return make_mat4(linear, t.translation);
}

Transform lerp(const Transform& a, const Transform& b, f32 t) {
    return {lerp(a.translation, b.translation, t), nlerp(a.rotation, b.rotation, t), lerp(a.scale, b.scale, t)};
}

bool decompose(const Mat4& m, Transform& out) {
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
    out = {xyz(m.columns[3]), to_quat(axes), factors};
    return true;
}

} // namespace aurora
