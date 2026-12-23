#pragma once

#include "math/int_vec.h"
#include "math/mat.h"
#include "math/quat.h"
#include "math/vec.h"

namespace aurora {

// Three spaces, one after the other:
//   world --view--> view --projection--> normalized device coordinates (NDC)
// View space has the camera at the origin, looking along -Z, with +Y up. NDC has x and y from -1 to 1,
// y up, and a reversed depth: 1 at the near plane, falling to 0 with distance.

// World to view, from the camera's position and rotation.
Mat4 make_view(const Vec3& position, const Quat& rotation);

// World to view, for a camera at eye looking at target. up need not be perpendicular to the line of
// sight or unit length, but must not be parallel to it.
Mat4 make_look_at(const Vec3& eye, const Vec3& target, const Vec3& up);

// View to clip space, with no far plane: depth is near_plane / distance. aspect is width / height.
Mat4 make_perspective(f32 vertical_fov, f32 aspect, f32 near_plane);

// View to clip space for a box of this size around the line of sight. Depth falls linearly from 1 at
// near_plane to 0 at far_plane.
Mat4 make_orthographic(f32 width, f32 height, f32 near_plane, f32 far_plane);

// Applies a matrix that may be a projection, dividing by w. With projection * view it takes a world
// point to NDC, meaningful only for points in front of a perspective camera; with the inverse of that
// matrix it takes NDC back to the world. The point must not land at infinity (w = 0): under
// make_perspective, NDC depth 0 does.
Vec3 project_point(const Mat4& m, const Vec3& point);

// Pixels start at the top left corner and go down; the center of the first pixel is (0.5, 0.5).
constexpr Vec2 pixel_to_ndc(const Vec2& pixel, const UVec2& size) {
    AURORA_ASSERT(size.x > 0 && size.y > 0);
    const Vec2 fraction = pixel / to_vec2(size);
    return {2.0f * fraction.x - 1.0f, 1.0f - 2.0f * fraction.y};
}
constexpr Vec2 ndc_to_pixel(const Vec2& ndc, const UVec2& size) {
    return Vec2{0.5f + 0.5f * ndc.x, 0.5f - 0.5f * ndc.y} * to_vec2(size);
}

} // namespace aurora
