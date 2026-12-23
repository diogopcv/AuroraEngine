#include "test/aurora_test.h"

#include "mat_test_helpers.h"
#include "math/camera.h"

using namespace aurora;

TEST_SUITE("math.camera") {

TEST_CASE("a camera at the origin looks along -Z") {
    CHECK(make_view({}, {}) == Mat4{});
    CHECK(nearly_equal(make_look_at({}, {0, 0, -1}, {0, 1, 0}), Mat4{}));
}

TEST_CASE("look_at puts the target ahead, up above and right to the right") {
    const Vec3 eye{5, 2, 0};
    const Mat4 view = make_look_at(eye, {-5, 2, 0}, {0, 1, 0}); // looking along -X
    CHECK(nearly_equal(transform_point(view, eye), Vec3{0, 0, 0}));
    CHECK(nearly_equal(transform_point(view, {-5, 2, 0}), Vec3{0, 0, -10}));
    CHECK(nearly_equal(transform_direction(view, {0, 1, 0}), Vec3{0, 1, 0}));
    CHECK(nearly_equal(transform_direction(view, {0, 0, -1}), Vec3{1, 0, 0})); // -Z is on the right when facing -X
}

TEST_CASE("look_at accepts any up that is not parallel") {
    CHECK(nearly_equal(make_look_at({1, 2, 3}, {4, 0, -2}, {0, 1, 0}), make_look_at({1, 2, 3}, {4, 0, -2}, {0, 25, 0})));
    CHECK_ASSERTS(static_cast<void>(make_look_at({0, 5, 0}, {0, 0, 0}, {0, 1, 0})));
    CHECK_ASSERTS(static_cast<void>(make_look_at({1, 1, 1}, {1, 1, 1}, {0, 1, 0})));
}

TEST_CASE("make_view inverts the camera's own matrix and agrees with look_at") {
    test::MatrixSource source;
    for (i32 i = 0; i < 200; ++i) {
        const Vec3 position = source.vec3(-10, 10);
        const Quat rotation = make_quat(source.unit(), source.number(-pi, pi));
        const Mat4 view     = make_view(position, rotation);
        CHECK(nearly_equal(view * make_mat4(to_mat3(rotation), position), Mat4{}));

        const Vec3 ahead = position + rotation * Vec3{0, 0, -1};
        const Vec3 above = rotation * Vec3{0, 1, 0};
        CHECK(nearly_equal(make_look_at(position, ahead, above), view, 1e-4f));
    }
}

TEST_CASE("perspective: depth is 1 at the near plane and tends to 0") {
    const Mat4 projection = make_perspective(radians(60.0f), 16.0f / 9.0f, 0.1f);
    CHECK(nearly_equal(project_point(projection, {0, 0, -0.1f}).z, 1.0f));
    CHECK(nearly_equal(project_point(projection, {0, 0, -0.2f}).z, 0.5f));
    f32 previous = 1.0f;
    for (const f32 distance_ahead : {1.0f, 10.0f, 1e3f, 1e6f, 1e9f}) {
        const f32 depth = project_point(projection, {0, 0, -distance_ahead}).z;
        CHECK(depth > 0.0f);
        CHECK(depth < previous);
        previous = depth;
    }
    CHECK(previous < 1e-9f);
    CHECK(nearly_equal(project_point(projection, {0, 0, 1}).z, -0.1f)); // behind the camera: outside 0 to 1
}

TEST_CASE("perspective: the field of view reaches the edges of the screen") {
    const f32  fov        = radians(60.0f);
    const f32  aspect     = 2.0f;
    const Mat4 projection = make_perspective(fov, aspect, 0.1f);
    const f32  top        = 5.0f * std::tan(fov * 0.5f);
    CHECK(nearly_equal(xy(project_point(projection, {0, top, -5})), Vec2{0, 1}));
    CHECK(nearly_equal(xy(project_point(projection, {aspect * top, 0, -5})), Vec2{1, 0}));
}

TEST_CASE("wrong projection arguments assert") {
    CHECK_ASSERTS(static_cast<void>(make_perspective(60.0f, 1.0f, 0.1f))); // degrees
    CHECK_ASSERTS(static_cast<void>(make_perspective(1.0f, 0.0f, 0.1f)));
    CHECK_ASSERTS(static_cast<void>(make_perspective(1.0f, 1.0f, 0.0f)));
    CHECK_ASSERTS(static_cast<void>(make_orthographic(10, 10, 5, 5)));
}

TEST_CASE("orthographic: a box maps to the screen with linear depth") {
    const Mat4 projection = make_orthographic(20, 10, 1, 101);
    CHECK(is_affine(projection));
    CHECK(nearly_equal(project_point(projection, {10, 5, -1}), Vec3{1, 1, 1}));
    CHECK(nearly_equal(project_point(projection, {-10, -5, -101}), Vec3{-1, -1, 0}));
    CHECK(nearly_equal(project_point(projection, {0, 0, -51}), Vec3{0, 0, 0.5f}));
    // The near plane may be behind the camera, which shadow maps use.
    CHECK(nearly_equal(project_point(make_orthographic(1, 1, -50, 50), {0, 0, 50}).z, 1.0f));
}

TEST_CASE("a point projected and unprojected returns") {
    test::MatrixSource source;
    const Mat4         projections[] = {make_perspective(radians(70.0f), 1.5f, 0.1f), make_orthographic(40, 40, 0.1f, 100)};
    for (const Mat4& projection : projections) {
        for (i32 i = 0; i < 200; ++i) {
            const Vec3 position        = source.vec3(-10, 10);
            const Quat rotation        = make_quat(source.unit(), source.number(-pi, pi));
            const Mat4 view_projection = projection * make_view(position, rotation);
            const Vec3 world = position + rotation * Vec3{source.number(-3, 3), source.number(-3, 3), source.number(-30, -1)};
            const Vec3 ndc   = project_point(view_projection, world);
            CHECK(ndc.z > 0.0f);
            CHECK(ndc.z < 1.0f);
            CHECK(nearly_equal(project_point(inverse(view_projection), ndc), world, 1e-3f));
        }
    }
}

TEST_CASE("depth 0 has no point under a perspective") {
    const Mat4 back = inverse(make_perspective(1.0f, 1.0f, 0.1f));
    CHECK((back * Vec4{0.5f, 0.5f, 0, 1}).w == 0.0f); // a direction
    CHECK_ASSERTS(static_cast<void>(project_point(back, {0.5f, 0.5f, 0})));
}

TEST_CASE("pixels and NDC") {
    constexpr UVec2 size{800, 600};
    static_assert(pixel_to_ndc({0, 0}, size) == Vec2{-1, 1}); // top left
    static_assert(pixel_to_ndc({800, 600}, size) == Vec2{1, -1});
    static_assert(pixel_to_ndc({400, 300}, size) == Vec2{0, 0});
    CHECK(nearly_equal(ndc_to_pixel(pixel_to_ndc({123.5f, 45.5f}, size), size), Vec2{123.5f, 45.5f}));
}

} // TEST_SUITE("math.camera")
