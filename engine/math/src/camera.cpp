#include "math/camera.h"

namespace aurora {

// The inverse of a rotation followed by a translation.
Mat4 make_view(const Vec3& position, const Quat& rotation) {
    const Mat3 world_to_view = transpose(to_mat3(rotation));
    return make_mat4(world_to_view, -(world_to_view * position));
}

Mat4 make_look_at(const Vec3& eye, const Vec3& target, const Vec3& up) {
    const Vec3 back  = normalize(eye - target); // the camera's +Z
    const Vec3 right = cross(up, back);
    AURORA_ASSERT(length_squared(right) > 1e-8f * length_squared(up), "up is parallel to the line of sight");
    const Vec3 x             = normalize(right);
    const Mat3 world_to_view = transpose(Mat3{{x, cross(back, x), back}});
    return make_mat4(world_to_view, -(world_to_view * eye));
}

Mat4 make_perspective(f32 vertical_fov, f32 aspect, f32 near_plane) {
    AURORA_ASSERT(vertical_fov > 0.0f && vertical_fov < pi, "the field of view is an angle in radians");
    AURORA_ASSERT(aspect > 0.0f && near_plane > 0.0f);
    const f32 focal = 1.0f / std::tan(vertical_fov * 0.5f);
    // Clip z is near_plane and w is the distance (-z), so depth is near_plane / distance.
    return {{{focal / aspect, 0, 0, 0}, {0, focal, 0, 0}, {0, 0, 0, -1}, {0, 0, near_plane, 0}}};
}

Mat4 make_orthographic(f32 width, f32 height, f32 near_plane, f32 far_plane) {
    AURORA_ASSERT(width > 0.0f && height > 0.0f && far_plane > near_plane);
    const f32 scale = 1.0f / (far_plane - near_plane);
    return {{{2.0f / width, 0, 0, 0}, {0, 2.0f / height, 0, 0}, {0, 0, scale, 0}, {0, 0, far_plane * scale, 1}}};
}

Vec3 project_point(const Mat4& m, const Vec3& point) {
    const Vec4 result = m * make_vec4(point, 1.0f);
    AURORA_ASSERT(result.w != 0.0f, "the point is at infinity");
    return xyz(result) / result.w;
}

} // namespace aurora
