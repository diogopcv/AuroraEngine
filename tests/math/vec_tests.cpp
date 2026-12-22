#include "test/aurora_test.h"

#include "math/vec.h"

using namespace aurora;

TEST_SUITE("math.vec") {

TEST_CASE("default is zero and operators work per component") {
    static_assert(Vec3{} == Vec3{0.0f, 0.0f, 0.0f});
    static_assert(Vec3{1, 2, 3} + Vec3{4, 5, 6} == Vec3{5, 7, 9});
    static_assert(Vec3{4, 5, 6} - Vec3{1, 2, 3} == Vec3{3, 3, 3});
    static_assert(Vec3{1, 2, 3} * Vec3{4, 5, 6} == Vec3{4, 10, 18});
    static_assert(Vec4{2, 4, 6, 8} / 2.0f == Vec4{1, 2, 3, 4});
    static_assert(2.0f * Vec2{1, 2} == Vec2{2, 4});
    static_assert(-Vec2{1, -2} == Vec2{-1, 2});

    Vec3 v{1, 2, 3};
    v += Vec3{1, 1, 1};
    v *= 2.0f;
    v -= Vec3{4, 0, 0};
    v /= 2.0f;
    CHECK(v == Vec3{0, 3, 4});
}

TEST_CASE("components by index") {
    Vec4 v{1, 2, 3, 4};
    v[2] = 9.0f;
    CHECK(v.z == 9.0f);
    const Vec4& constant = v;
    CHECK(constant[0] == 1.0f);
    CHECK(constant[3] == 4.0f);
    CHECK_ASSERTS(static_cast<void>(constant[4]));
}

TEST_CASE("conversions between sizes") {
    static_assert(make_vec4(Vec3{1, 2, 3}, 1.0f) == Vec4{1, 2, 3, 1});
    static_assert(xyz(Vec4{1, 2, 3, 4}) == Vec3{1, 2, 3});
    static_assert(xy(make_vec3(Vec2{1, 2}, 3.0f)) == Vec2{1, 2});
}

TEST_CASE("cross follows the right-handed convention") {
    constexpr Vec3 x{1, 0, 0};
    constexpr Vec3 y{0, 1, 0};
    constexpr Vec3 z{0, 0, 1};
    static_assert(cross(x, y) == z);
    static_assert(cross(y, z) == x);
    static_assert(cross(z, x) == y);

    const Vec3 a{1.5f, -2.0f, 0.5f};
    const Vec3 b{0.25f, 3.0f, -1.0f};
    CHECK(nearly_equal(dot(cross(a, b), a), 0.0f));
    CHECK(nearly_equal(dot(cross(a, b), b), 0.0f));
    CHECK(cross(a, b) == -cross(b, a));
    // |a x b|^2 + (a . b)^2 = |a|^2 |b|^2
    CHECK(nearly_equal(length_squared(cross(a, b)) + dot(a, b) * dot(a, b), length_squared(a) * length_squared(b)));
}

TEST_CASE("length and normalize") {
    CHECK(length(Vec2{3, 4}) == 5.0f);
    CHECK(distance(Vec3{1, 1, 1}, Vec3{1, 4, 5}) == 5.0f);
    CHECK(nearly_equal(length(normalize(Vec3{1, -2, 3})), 1.0f));
    CHECK(nearly_equal(normalize(Vec3{0, 0, 1e-6f}), Vec3{0, 0, 1}));
    CHECK_ASSERTS(static_cast<void>(normalize(Vec3{})));
}

TEST_CASE("normalize_or falls back when there is no direction") {
    constexpr Vec3 up{0, 1, 0};
    CHECK(normalize_or(Vec3{}, up) == up);
    CHECK(nearly_equal(normalize_or(Vec3{2, 0, 0}, up), Vec3{1, 0, 0}));
}

TEST_CASE("min, max, abs, clamp and lerp per component") {
    static_assert(min(Vec3{1, 5, 3}, Vec3{4, 2, 3}) == Vec3{1, 2, 3});
    static_assert(max(Vec3{1, 5, 3}, Vec3{4, 2, 3}) == Vec3{4, 5, 3});
    static_assert(abs(Vec3{-1, 2, -3}) == Vec3{1, 2, 3});
    static_assert(clamp(Vec2{-1, 9}, Vec2{0, 0}, Vec2{5, 5}) == Vec2{0, 5});
    static_assert(lerp(Vec2{0, 10}, Vec2{10, 20}, 0.5f) == Vec2{5, 15});
}

TEST_CASE("reflect, project and reject") {
    static_assert(reflect(Vec3{1, -1, 0}, Vec3{0, 1, 0}) == Vec3{1, 1, 0});
    static_assert(project(Vec3{3, 4, 0}, Vec3{2, 0, 0}) == Vec3{3, 0, 0});
    static_assert(reject(Vec3{3, 4, 0}, Vec3{2, 0, 0}) == Vec3{0, 4, 0});
    CHECK_ASSERTS(static_cast<void>(project(Vec3{1, 0, 0}, Vec3{})));
}

TEST_CASE("orthonormal_basis is right-handed for any normal, both poles included") {
    const Vec3 normals[] = {{0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {0, -1, 0},
                            normalize(Vec3{1, 2, 3}), normalize(Vec3{-3, 1, -0.5f}), normalize(Vec3{1e-4f, 1e-4f, -1})};
    for (const Vec3& n : normals) {
        const auto [tangent, bitangent] = orthonormal_basis(n);
        CHECK(nearly_equal(length(tangent), 1.0f));
        CHECK(nearly_equal(length(bitangent), 1.0f));
        CHECK(nearly_equal(dot(tangent, bitangent), 0.0f));
        CHECK(nearly_equal(cross(tangent, bitangent), n));
    }
    CHECK_ASSERTS(static_cast<void>(orthonormal_basis(Vec3{2, 0, 0})));
}

} // TEST_SUITE("math.vec")
