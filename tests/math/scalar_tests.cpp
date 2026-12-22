#include "test/aurora_test.h"

#include "math/scalar.h"

#include <limits>

using namespace aurora;

TEST_SUITE("math.scalar") {

TEST_CASE("angles convert both ways") {
    CHECK(nearly_equal(radians(180.0f), pi));
    CHECK(nearly_equal(degrees(half_pi), 90.0f));
    CHECK(nearly_equal(degrees(radians(37.5f)), 37.5f));
}

TEST_CASE("clamp and saturate") {
    static_assert(clamp(5.0f, 0.0f, 2.0f) == 2.0f);
    static_assert(clamp(-5.0f, 0.0f, 2.0f) == 0.0f);
    static_assert(saturate(0.25f) == 0.25f);
    CHECK(saturate(7.0f) == 1.0f);
}

TEST_CASE("lerp is exact at both ends and inverse_lerp undoes it") {
    CHECK(lerp(1e8f, 1.0f, 1.0f) == 1.0f); // a + (b - a) * t would give 0
    CHECK(lerp(3.0f, 7.0f, 0.0f) == 3.0f);
    CHECK(nearly_equal(inverse_lerp(3.0f, 7.0f, lerp(3.0f, 7.0f, 0.3f)), 0.3f));
}

TEST_CASE("smoothstep") {
    CHECK(smoothstep(1.0f, 3.0f, 0.0f) == 0.0f);
    CHECK(smoothstep(1.0f, 3.0f, 2.0f) == 0.5f);
    CHECK(smoothstep(1.0f, 3.0f, 9.0f) == 1.0f);
}

TEST_CASE("nearly_equal is absolute near zero and relative for large values") {
    constexpr f32 infinite     = std::numeric_limits<f32>::infinity();
    constexpr f32 not_a_number = std::numeric_limits<f32>::quiet_NaN();
    CHECK(nearly_equal(0.0f, 5e-6f));
    CHECK_FALSE(nearly_equal(0.0f, 5e-5f));
    CHECK(nearly_equal(1e6f, 1e6f + 1.0f));
    CHECK_FALSE(nearly_equal(1e6f, 1e6f + 100.0f));
    CHECK(nearly_equal(infinite, infinite));
    CHECK_FALSE(nearly_equal(infinite, 1.0f));
    CHECK_FALSE(nearly_equal(infinite, -infinite));
    CHECK_FALSE(nearly_equal(not_a_number, not_a_number));
}

} // TEST_SUITE("math.scalar")
