#include "test/aurora_test.h"

#include "mat_test_helpers.h"
#include "math/transform.h"

using namespace aurora;

namespace {

Transform random_transform(test::MatrixSource& source) {
    return {source.vec3(-10, 10), make_quat(source.unit(), source.number(-pi, pi)), source.vec3(0.1f, 5.0f)};
}

} // namespace

TEST_SUITE("math.transform") {

TEST_CASE("the default transform changes nothing") {
    static_assert(transform_point(Transform{}, {1, 2, 3}) == Vec3{1, 2, 3});
    CHECK(to_mat4(Transform{}) == Mat4{});
}

TEST_CASE("scale, then rotation, then translation") {
    const Transform t{{10, 0, 0}, make_quat({0, 0, 1}, half_pi), {2, 1, 1}};
    CHECK(nearly_equal(transform_point(t, {1, 0, 0}), Vec3{10, 2, 0}));
    CHECK(nearly_equal(transform_direction(t, {1, 0, 0}), Vec3{0, 2, 0}));
}

TEST_CASE("a transform and its matrix agree, and the inverse undoes it") {
    test::MatrixSource source;
    for (i32 i = 0; i < 200; ++i) {
        const Transform t     = random_transform(source);
        const Vec3      point = source.vec3(-5, 5);
        CHECK(nearly_equal(transform_point(t, point), transform_point(to_mat4(t), point)));
        CHECK(nearly_equal(transform_direction(t, point), transform_direction(to_mat4(t), point)));
        CHECK(nearly_equal(inverse_transform_point(t, transform_point(t, point)), point, 1e-4f));
    }
    CHECK_ASSERTS(static_cast<void>(inverse_transform_point({.scale = {1, 0, 1}}, {})));
}

TEST_CASE("lerp interpolates each part") {
    const Transform a{{0, 0, 0}, {}, {1, 1, 1}};
    const Transform b{{10, 0, 0}, make_quat({0, 1, 0}, half_pi), {3, 3, 3}};
    const Transform middle = lerp(a, b, 0.5f);
    CHECK(middle.translation == Vec3{5, 0, 0});
    CHECK(middle.scale == Vec3{2, 2, 2});
    CHECK(nearly_equal(middle.rotation, make_quat({0, 1, 0}, half_pi * 0.5f)));
}

TEST_CASE("decompose recovers the transform") {
    test::MatrixSource source;
    for (i32 i = 0; i < 200; ++i) {
        Transform t = random_transform(source);
        if (i % 2 == 0) {
            t.scale.x = -t.scale.x;
        }
        Transform found;
        REQUIRE(decompose(to_mat4(t), found));
        CHECK(found.translation == t.translation);
        CHECK(same_rotation(found.rotation, t.rotation));
        CHECK(nearly_equal(found.scale, t.scale));
    }

    // A mirror on another axis cannot be told apart, but the result still rebuilds the matrix.
    const Mat4 mirrored_y = make_mat4(make_scaling({1, -2, 3}), {});
    Transform  found;
    REQUIRE(decompose(mirrored_y, found));
    CHECK(nearly_equal(to_mat4(found), mirrored_y));
}

TEST_CASE("decompose refuses matrices that no transform gives") {
    Transform found{.translation = {1, 2, 3}};
    CHECK_FALSE(decompose(make_mat4(make_scaling({1, 0, 1}), {}), found));

    // A child turned 45 degrees under a parent stretched along X: the reason Transforms do not multiply.
    const Transform parent{.scale = {4, 1, 1}};
    const Transform child{.rotation = make_quat({0, 0, 1}, radians(45.0f))};
    CHECK_FALSE(decompose(to_mat4(parent) * to_mat4(child), found));

    Mat4 projective;
    projective[2][3] = -1.0f;
    CHECK_FALSE(decompose(projective, found));
    CHECK(found.translation == Vec3{1, 2, 3}); // untouched
}

} // TEST_SUITE("math.transform")
