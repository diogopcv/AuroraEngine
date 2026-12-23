#pragma once

#include "math/mat.h"
#include "math/quat.h"
#include "math/vec.h"

namespace aurora {

// Scale, then rotation, then translation, as in glTF nodes. There is no Transform * Transform: a
// non-uniform scale after a rotation is a shear, which this type cannot hold. Compose to_mat4 results.
struct Transform {
    Vec3 translation{};
    Quat rotation{};
    Vec3 scale{1, 1, 1};

    friend constexpr bool operator==(const Transform&, const Transform&) = default;
};

static_assert(sizeof(Transform) == 40);

Mat4 to_mat4(const Transform& t);

constexpr Vec3 transform_point(const Transform& t, const Vec3& point) {
    return t.translation + t.rotation * (t.scale * point);
}

// Scales and rotates; ignores the translation.
constexpr Vec3 transform_direction(const Transform& t, const Vec3& direction) {
    return t.rotation * (t.scale * direction);
}

// From the outer space back to the local one. No scale may be 0.
constexpr Vec3 inverse_transform_point(const Transform& t, const Vec3& point) {
    AURORA_ASSERT(t.scale.x != 0.0f && t.scale.y != 0.0f && t.scale.z != 0.0f, "a scale of 0 cannot be undone");
    return (inverse(t.rotation) * (point - t.translation)) / t.scale;
}

// Between two states of one object: translation and scale in a straight line, rotation with nlerp.
Transform lerp(const Transform& a, const Transform& b, f32 t);

// The transform whose to_mat4 is m. False, leaving out unchanged, when there is none: m is not affine,
// has shear or has a scale of 0. A mirrored matrix gets a negative scale.x.
[[nodiscard]] bool decompose(const Mat4& m, Transform& out);

} // namespace aurora
