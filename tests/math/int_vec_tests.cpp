#include "test/aurora_test.h"

#include "math/int_vec.h"

using namespace aurora;

TEST_SUITE("math.int_vec") {

TEST_CASE("integer vectors add, subtract, compare and convert") {
    static_assert(IVec3{1, 2, 3} + IVec3{1, 1, 1} == IVec3{2, 3, 4});
    static_assert(IVec2{1, 2} - IVec2{3, 3} == IVec2{-2, -1});
    static_assert(to_vec2(UVec2{1920, 1080}) == Vec2{1920.0f, 1080.0f});
    static_assert(to_vec3(IVec3{-1, 0, 1}) == Vec3{-1.0f, 0.0f, 1.0f});
    CHECK(UVec2{1, 2} != UVec2{2, 1});
}

TEST_CASE("floor_to_int rounds towards minus infinity") {
    CHECK(floor_to_int(Vec3{1.9f, -0.1f, -2.0f}) == IVec3{1, -1, -2});
    CHECK(floor_to_int(Vec2{-1.5f, 0.5f}) == IVec2{-2, 0});
}

} // TEST_SUITE("math.int_vec")
