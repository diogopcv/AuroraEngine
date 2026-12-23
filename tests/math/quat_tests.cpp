#include "test/aurora_test.h"

#include "mat_test_helpers.h"
#include "math/quat.h"

using namespace aurora;

namespace {

Quat random_rotation(test::MatrixSource& source) { return make_quat(source.unit(), source.number(-pi, pi)); }

f32 angle_between(const Quat& a, const Quat& b) { return to_axis_angle(inverse(a) * b).angle; }

} // namespace

TEST_SUITE("math.quat") {

TEST_CASE("the default quaternion does not rotate") {
    static_assert(Quat{} * Vec3{1, 2, 3} == Vec3{1, 2, 3});
    static_assert(Quat{} * Quat{} == Quat{});
    CHECK(to_mat3(Quat{}) == Mat3{});
}

TEST_CASE("rotation is counterclockwise around an axis that points at the viewer") {
    CHECK(nearly_equal(make_quat({0, 0, 1}, half_pi) * Vec3{1, 0, 0}, Vec3{0, 1, 0}));
    CHECK(nearly_equal(make_quat({1, 0, 0}, half_pi) * Vec3{0, 1, 0}, Vec3{0, 0, 1}));
    CHECK(nearly_equal(make_quat({0, 1, 0}, half_pi) * Vec3{0, 0, 1}, Vec3{1, 0, 0}));
    CHECK_ASSERTS(static_cast<void>(make_quat({0, 2, 0}, 1.0f)));
    CHECK_ASSERTS(static_cast<void>(Quat{1, 1, 1, 1} * Vec3{1, 0, 0}));
}

TEST_CASE("a quaternion and its matrix rotate alike, and convert both ways") {
    test::MatrixSource source;
    for (i32 i = 0; i < 300; ++i) {
        const Vec3 axis  = source.unit();
        const f32  angle = source.number(-pi, pi);
        const Quat a     = make_quat(axis, angle);
        const Quat b     = random_rotation(source);
        const Vec3 v     = source.vec3(-5, 5);
        CHECK(nearly_equal(to_mat3(a), make_rotation(axis, angle)));
        CHECK(nearly_equal(a * v, to_mat3(a) * v));
        CHECK(nearly_equal(to_mat3(a * b), to_mat3(a) * to_mat3(b)));
        CHECK(nearly_equal((a * b) * v, a * (b * v)));
        CHECK(same_rotation(to_quat(to_mat3(a)), a));
        CHECK(nearly_equal(inverse(a) * (a * v), v));
    }
}

TEST_CASE("to_quat handles half turns, where w is 0") {
    for (const Vec3& axis : {Vec3{1, 0, 0}, Vec3{0, 1, 0}, Vec3{0, 0, 1}, normalize(Vec3{1, 1, 0}), normalize(Vec3{-1, 2, 3})}) {
        const Quat q = make_quat(axis, pi);
        CHECK(same_rotation(to_quat(to_mat3(q)), q));
    }
    CHECK_ASSERTS(static_cast<void>(to_quat(make_scaling({2, 2, 2}))));
    CHECK_ASSERTS(static_cast<void>(to_quat(make_scaling({-1, 1, 1}))));
}

TEST_CASE("normalize repairs drift") {
    const Quat step = make_quat(normalize(Vec3{1, 2, 3}), 0.01f);
    Quat       q;
    for (i32 i = 0; i < 100'000; ++i) {
        q = normalize(q * step);
    }
    CHECK(nearly_equal(dot(q, q), 1.0f));
    CHECK_ASSERTS(static_cast<void>(normalize(Quat{0, 0, 0, 0})));
}

TEST_CASE("axis and angle come back, small angles included") {
    test::MatrixSource source;
    for (const f32 angle : {1e-5f, 0.001f, 0.5f, 2.0f, 3.1f}) {
        const Vec3 axis            = source.unit();
        const auto [found, amount] = to_axis_angle(make_quat(axis, angle));
        CHECK(nearly_equal(amount / angle, 1.0f, 1e-4f));
        CHECK(nearly_equal(found, axis, 1e-4f));
    }
    CHECK(to_axis_angle(Quat{}).angle == 0.0f);
    // Three quarters of a turn one way is a quarter the other way.
    const auto [axis, angle] = to_axis_angle(make_quat({0, 1, 0}, 1.5f * pi));
    CHECK(nearly_equal(angle, half_pi));
    CHECK(nearly_equal(axis, Vec3{0, -1, 0}));
}

TEST_CASE("Euler angles: roll first, then pitch, then yaw") {
    CHECK(nearly_equal(make_quat(EulerAngles{.pitch = 0.3f}), make_quat({1, 0, 0}, 0.3f)));
    CHECK(nearly_equal(make_quat(EulerAngles{.yaw = 0.3f}), make_quat({0, 1, 0}, 0.3f)));
    CHECK(nearly_equal(make_quat(EulerAngles{.roll = 0.3f}), make_quat({0, 0, 1}, 0.3f)));

    const EulerAngles angles{.pitch = 0.5f, .yaw = -1.0f, .roll = 2.0f};
    const Quat        q = make_quat(angles);
    CHECK(nearly_equal(q, make_quat({0, 1, 0}, -1.0f) * make_quat({1, 0, 0}, 0.5f) * make_quat({0, 0, 1}, 2.0f)));
    const EulerAngles found = to_euler(q);
    CHECK(nearly_equal(found.pitch, angles.pitch));
    CHECK(nearly_equal(found.yaw, angles.yaw));
    CHECK(nearly_equal(found.roll, angles.roll));

    test::MatrixSource source;
    for (i32 i = 0; i < 300; ++i) {
        const Quat turn = random_rotation(source);
        CHECK(same_rotation(make_quat(to_euler(turn)), turn));
    }
}

TEST_CASE("Euler angles still rebuild the rotation at and near the poles") {
    for (const f32 sign : {1.0f, -1.0f}) {
        for (const f32 offset : {0.0f, 1e-5f, 1e-4f, 1e-3f, 1e-2f}) {
            const Quat        q     = make_quat(EulerAngles{sign * (half_pi - offset), 0.7f, 0.4f});
            const EulerAngles found = to_euler(q);
            CHECK(same_rotation(make_quat(found), q, 1e-3f));
        }
        CHECK(to_euler(make_quat(EulerAngles{sign * half_pi, 0.7f, 0.4f})).roll == 0.0f);
    }
}

TEST_CASE("make_quat_between takes one vector to the other") {
    test::MatrixSource source;
    for (i32 i = 0; i < 300; ++i) {
        const Vec3 from = source.unit();
        const Vec3 to   = source.unit();
        CHECK(nearly_equal(make_quat_between(from, to) * from, to));
        CHECK(nearly_equal(make_quat_between(from, -from) * from, -from));
        CHECK(nearly_equal(make_quat_between(from, from), Quat{}));
        for (const f32 offset : {1e-1f, 1e-2f, 1e-3f, 1e-4f, 1e-5f, 1e-6f, 1e-7f}) {
            const Vec3 almost_opposite = normalize(-from + source.vec3(-offset, offset));
            CHECK(nearly_equal(make_quat_between(from, almost_opposite) * from, almost_opposite));
        }
    }
    CHECK(nearly_equal(make_quat_between({1, 0, 0}, {0, 1, 0}), make_quat({0, 0, 1}, half_pi)));
}

TEST_CASE("slerp turns at constant speed") {
    const Vec3 axis = normalize(Vec3{1, 2, 3});
    const Quat a    = make_quat(axis, 0.2f);
    const Quat b    = make_quat(axis, 2.8f);
    for (const f32 t : {0.0f, 0.1f, 0.25f, 0.5f, 0.9f, 1.0f}) {
        CHECK(nearly_equal(slerp(a, b, t), make_quat(axis, lerp(0.2f, 2.8f, t))));
    }
}

TEST_CASE("interpolation takes the shorter arc and stays unit length") {
    test::MatrixSource source;
    for (i32 i = 0; i < 300; ++i) {
        const Quat a = random_rotation(source);
        const Quat b = random_rotation(source);
        const f32  t = source.number(0.0f, 1.0f);
        CHECK(same_rotation(slerp(a, b, t), slerp(a, -b, t)));
        CHECK(same_rotation(nlerp(a, b, t), nlerp(a, -b, t)));
        CHECK(nearly_equal(dot(slerp(a, b, t), slerp(a, b, t)), 1.0f));
        CHECK(same_rotation(nlerp(a, b, 0.5f), slerp(a, b, 0.5f)));
        CHECK(same_rotation(nlerp(a, b, 1.0f), b));
        CHECK(same_rotation(slerp(a, b, 1.0f), b));
        CHECK(nearly_equal(angle_between(a, slerp(a, b, t)), t * angle_between(a, b), 1e-3f));
    }
}

TEST_CASE("slerp between equal, opposite-sign and half-turn rotations") {
    const Quat a = make_quat({0, 1, 0}, 0.5f);
    CHECK(nearly_equal(slerp(a, a, 0.3f), a));
    CHECK(nearly_equal(slerp(a, -a, 0.3f), a));
    const Quat nearby = make_quat({0, 1, 0}, 0.5001f);
    CHECK(nearly_equal(slerp(a, nearby, 0.5f), make_quat({0, 1, 0}, 0.50005f)));
    const Quat half_turn = make_quat({0, 1, 0}, pi);
    CHECK(nearly_equal(std::fabs((slerp(Quat{}, half_turn, 0.5f) * Vec3{1, 0, 0}).z), 1.0f)); // either way round
}

} // TEST_SUITE("math.quat")
