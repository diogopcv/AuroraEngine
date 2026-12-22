#include "test/aurora_test.h"

#include "math/simd.h"

#include <cmath>
#include <limits>

using namespace aurora;

TEST_SUITE("math.simd") {

TEST_CASE("load and store work at any f32 address") {
    f32 values[9] = {0, 1, 2, 3, 4, 5, 6, 7, 8};
    for (usize offset = 0; offset < 4; ++offset) { // at least three of these are not 16-byte aligned
        const F32x4 lanes = load(values + offset);
        f32         out[9] = {};
        store(out + offset, lanes);
        for (usize i = 0; i < 4; ++i) {
            CHECK(out[offset + i] == values[offset + i]);
        }
        CHECK(out[offset + 4] == 0.0f);
    }
    CHECK(to_vec4(load(Vec4{1, 2, 3, 4})) == Vec4{1, 2, 3, 4});
    CHECK(to_vec4(load(Vec3{1, 2, 3}, 9.0f)) == Vec4{1, 2, 3, 9});
    CHECK(to_vec4(splat(7.0f)) == Vec4{7, 7, 7, 7});
}

TEST_CASE("arithmetic matches Vec4") {
    const Vec4  a{1.5f, -2.0f, 3.25f, 0.1f};
    const Vec4  b{4.0f, 0.5f, -1.0f, 3.0f};
    const F32x4 x = load(a);
    const F32x4 y = load(b);
    CHECK(to_vec4(x + y) == a + b);
    CHECK(to_vec4(x - y) == a - b);
    CHECK(to_vec4(x * y) == a * b);
    CHECK(to_vec4(x / y) == a / b);
    CHECK(to_vec4(-x) == -a);
    CHECK(to_vec4(min(x, y)) == min(a, b));
    CHECK(to_vec4(max(x, y)) == max(a, b));
    CHECK(to_vec4(abs(x)) == abs(a));
    CHECK(nearly_equal(to_vec4(mul_add(x, y, x)), a * b + a));
    CHECK(to_vec4(sqrt(make_f32x4(1, 4, 9, 16))) == Vec4{1, 2, 3, 4});
    CHECK(nearly_equal(horizontal_sum(x * y), dot(a, b)));
}

TEST_CASE("comparisons, masks and select") {
    const F32x4 a = make_f32x4(1, 2, 3, 4);
    const F32x4 b = splat(3.0f);
    CHECK(bits(a < b) == 0b0011);
    CHECK(bits(a <= b) == 0b0111);
    CHECK(bits(a > b) == 0b1000);
    CHECK(bits(a >= b) == 0b1100);
    CHECK(bits((a < b) | (a > b)) == 0b1011);
    CHECK(bits((a <= b) & (a >= b)) == 0b0100);
    CHECK(any(a > b));
    CHECK_FALSE(any(a > splat(9.0f)));
    CHECK(all(a > splat(0.0f)));
    CHECK_FALSE(all(a > b));
    CHECK(to_vec4(select(a < b, a, splat(-1.0f))) == Vec4{1, 2, -1, -1});

    const F32x4 not_a_number = splat(std::numeric_limits<f32>::quiet_NaN());
    CHECK_FALSE(any(not_a_number <= not_a_number));
}

TEST_CASE("swizzle names lanes in result order") {
    const F32x4 a = make_f32x4(10, 11, 12, 13);
    CHECK(to_vec4(swizzle<0, 0, 0, 0>(a)) == Vec4{10, 10, 10, 10});
    CHECK(to_vec4(swizzle<3, 2, 1, 0>(a)) == Vec4{13, 12, 11, 10});
    CHECK(to_vec4(swizzle<1, 2, 0, 3>(a)) == Vec4{11, 12, 10, 13});
}

TEST_CASE("cross3 matches cross and clears lane 3") {
    const Vec3 a{1.5f, -2.0f, 0.5f};
    const Vec3 b{0.25f, 3.0f, -1.0f};
    CHECK(to_vec4(cross3(load(a, 7.0f), load(b, 9.0f))) == make_vec4(cross(a, b), 0.0f));
}

TEST_CASE("transpose swaps rows and columns") {
    F32x4 a = make_f32x4(1, 2, 3, 4);
    F32x4 b = make_f32x4(5, 6, 7, 8);
    F32x4 c = make_f32x4(9, 10, 11, 12);
    F32x4 d = make_f32x4(13, 14, 15, 16);
    transpose(a, b, c, d);
    CHECK(to_vec4(a) == Vec4{1, 5, 9, 13});
    CHECK(to_vec4(b) == Vec4{2, 6, 10, 14});
    CHECK(to_vec4(c) == Vec4{3, 7, 11, 15});
    CHECK(to_vec4(d) == Vec4{4, 8, 12, 16});
}

} // TEST_SUITE("math.simd")
