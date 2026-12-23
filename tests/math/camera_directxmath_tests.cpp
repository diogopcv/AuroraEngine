#include "test/aurora_test.h"

#include "directxmath_helpers.h"
#include "mat_test_helpers.h"
#include "math/camera.h"

#if AURORA_TEST_DIRECTXMATH

using namespace aurora;
using test::from_dx;
using test::to_dx;

TEST_SUITE("math.camera.directxmath") {

TEST_CASE("look_at stores the same floats") {
    test::MatrixSource source;
    for (i32 i = 0; i < 200; ++i) {
        const Vec3 eye    = source.vec3(-10, 10);
        const Vec3 target = eye + source.unit() * source.number(1, 20);
        const Vec3 up     = orthonormal_basis(normalize(target - eye)).tangent + source.vec3(-0.3f, 0.3f);
        CHECK(nearly_equal(make_look_at(eye, target, up), from_dx(DirectX::XMMatrixLookAtRH(to_dx(eye), to_dx(target), to_dx(up))), 1e-4f));
    }
}

// Swapping the planes makes DirectXMath's depth reversed; it has no infinite far plane, so a distant one stands in.
TEST_CASE("projections match with the planes swapped") {
    test::MatrixSource source;
    for (i32 i = 0; i < 200; ++i) {
        const f32 fov        = source.number(0.3f, 2.5f);
        const f32 aspect     = source.number(0.5f, 3.0f);
        const f32 near_plane = source.number(0.01f, 1.0f);
        const f32 far_plane  = near_plane + source.number(1, 500);
        CHECK(nearly_equal(make_perspective(fov, aspect, near_plane),
                           from_dx(DirectX::XMMatrixPerspectiveFovRH(fov, aspect, near_plane * 1e7f, near_plane))));
        CHECK(nearly_equal(make_orthographic(aspect * 10, 10, near_plane, far_plane),
                           from_dx(DirectX::XMMatrixOrthographicRH(aspect * 10, 10, far_plane, near_plane))));
    }
}

} // TEST_SUITE("math.camera.directxmath")

#endif // AURORA_TEST_DIRECTXMATH
