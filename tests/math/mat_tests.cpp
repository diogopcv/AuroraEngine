#include "test/aurora_test.h"

#include "mat_test_helpers.h"
#include "math/mat.h"

#include <algorithm>
#include <chrono>
#include <vector>

using namespace aurora;

TEST_SUITE("math.mat") {

TEST_CASE("the default matrix is the identity") {
    static_assert(Mat3{} * Vec3{1, 2, 3} == Vec3{1, 2, 3});
    CHECK(Mat4{} * Vec4{1, 2, 3, 4} == Vec4{1, 2, 3, 4});
    CHECK(Mat4{} * make_translation({1, 2, 3}) == make_translation({1, 2, 3}));
}

TEST_CASE("indexing is by column, then row") {
    Mat4 m = make_translation({7, 8, 9});
    CHECK(m[3] == Vec4{7, 8, 9, 1});
    m[0][2] = 5.0f; // column 0, row 2
    CHECK(m * Vec4{1, 0, 0, 0} == Vec4{1, 0, 5, 0});
    CHECK_ASSERTS(static_cast<void>(m[4]));
    CHECK_ASSERTS(static_cast<void>(Mat3{}[3]));
}

TEST_CASE("A * B applies B first") {
    const Mat4 move = make_translation({10, 0, 0});
    const Mat4 grow = make_mat4(make_scaling({2, 2, 2}), {});
    CHECK(transform_point(move * grow, {1, 0, 0}) == Vec3{12, 0, 0});
    CHECK(transform_point(grow * move, {1, 0, 0}) == Vec3{22, 0, 0});
}

TEST_CASE("products match the scalar reference") {
    test::MatrixSource source;
    for (i32 i = 0; i < 200; ++i) {
        const Mat4 a = source.general();
        const Mat4 b = source.general();
        const Vec4 v = make_vec4(source.vec3(-5, 5), source.number(-5, 5));
        CHECK(nearly_equal(a * b, test::scalar_multiply(a, b)));
        CHECK(nearly_equal((a * b) * v, a * (b * v), 1e-4f));
    }
}

TEST_CASE("rotation is counterclockwise around an axis that points at the viewer") {
    CHECK(nearly_equal(make_rotation({0, 0, 1}, half_pi) * Vec3{1, 0, 0}, Vec3{0, 1, 0}));
    CHECK(nearly_equal(make_rotation({1, 0, 0}, half_pi) * Vec3{0, 1, 0}, Vec3{0, 0, 1}));
    CHECK(nearly_equal(make_rotation({0, 1, 0}, half_pi) * Vec3{0, 0, 1}, Vec3{1, 0, 0}));
    const Vec3 axis = normalize(Vec3{1, 2, 3});
    const Mat3 m    = make_rotation(axis, 1.2f);
    CHECK(nearly_equal(m * axis, axis));
    CHECK(nearly_equal(determinant(m), 1.0f));
    CHECK(nearly_equal(transpose(m) * m, Mat3{}));
    CHECK_ASSERTS(static_cast<void>(make_rotation({0, 2, 0}, 1.0f)));
}

TEST_CASE("transpose") {
    static_assert(transpose(Mat3{{{1, 2, 3}, {4, 5, 6}, {7, 8, 9}}}) == Mat3{{{1, 4, 7}, {2, 5, 8}, {3, 6, 9}}});
    const Mat4 m{{{1, 2, 3, 4}, {5, 6, 7, 8}, {9, 10, 11, 12}, {13, 14, 15, 16}}};
    CHECK(transpose(m)[0] == Vec4{1, 5, 9, 13});
    CHECK(transpose(transpose(m)) == m);
}

TEST_CASE("determinants") {
    static_assert(determinant(make_scaling({2, 3, 4})) == 24.0f);
    static_assert(determinant(make_scaling({-1, 1, 1})) == -1.0f);
    CHECK(determinant(make_mat4(make_scaling({2, 3, 4}), {5, 6, 7})) == 24.0f);
    CHECK(determinant(Mat4{{{0, 1, 0, 0}, {1, 0, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}}) == -1.0f); // two columns swapped
    CHECK(determinant(Mat4{{{0, 0, 0, 1}, {0, 1, 0, 0}, {0, 0, 1, 0}, {1, 0, 0, 0}}}) == -1.0f);
}

TEST_CASE("a matrix times its inverse is the identity, on both sides") {
    test::MatrixSource source;
    for (i32 i = 0; i < 200; ++i) {
        const Mat4 general = source.general();
        CHECK(nearly_equal(general * inverse(general), Mat4{}));
        CHECK(nearly_equal(inverse(general) * general, Mat4{}));

        const Mat4 affine = source.affine();
        CHECK(nearly_equal(affine * inverse_affine(affine), Mat4{}));
        CHECK(nearly_equal(inverse_affine(affine), inverse(affine), 1e-4f));
        CHECK(is_affine(inverse_affine(affine)));

        const Mat3 linear = to_mat3(affine);
        CHECK(nearly_equal(linear * inverse(linear), Mat3{}));
    }
}

TEST_CASE("small scales invert, singular matrices assert") {
    const Mat4 tiny = make_mat4(make_scaling({1e-4f, 1e-4f, 1e-4f}), {1, 2, 3});
    CHECK(nearly_equal(tiny * inverse(tiny), Mat4{}));
    CHECK(nearly_equal(tiny * inverse_affine(tiny), Mat4{}));

    const Mat4 flat = make_mat4(make_scaling({1, 1, 0}), {});
    CHECK_ASSERTS(static_cast<void>(inverse(flat)));
    CHECK_ASSERTS(static_cast<void>(inverse_affine(flat)));
}

TEST_CASE("points move with the translation, directions do not") {
    const Mat4 m = make_mat4(make_scaling({2, 2, 2}), {1, 0, 0});
    CHECK(transform_point(m, {1, 1, 1}) == Vec3{3, 2, 2});
    CHECK(transform_direction(m, {1, 1, 1}) == Vec3{2, 2, 2});

    Mat4 projective;
    projective[2][3] = -1.0f;
    CHECK_ASSERTS(static_cast<void>(transform_point(projective, {})));
    CHECK_ASSERTS(static_cast<void>(inverse_affine(projective)));
}

TEST_CASE("normal_matrix keeps normals perpendicular and on the same side") {
    test::MatrixSource source;
    for (i32 i = 0; i < 100; ++i) {
        const f32  mirror = i % 2 == 0 ? 1.0f : -1.0f;
        const Mat4 m      = source.affine() * make_mat4(make_scaling({mirror, 1, 1}), {});
        const Vec3 normal = source.unit();
        const auto [tangent, bitangent] = orthonormal_basis(normal);
        const Vec3 moved  = normalize(normal_matrix(m) * normal);
        CHECK(nearly_equal(dot(moved, transform_direction(m, tangent)), 0.0f));
        CHECK(nearly_equal(dot(moved, transform_direction(m, bitangent)), 0.0f));
        CHECK(dot(moved, transform_direction(m, normal)) > 0.0f);
    }
    const Mat4 flat = make_mat4(make_scaling({1, 1, 0}), {});
    CHECK(normalize(normal_matrix(flat) * Vec3{0, 0, 1}) == Vec3{0, 0, 1});
}

TEST_CASE("decompose recovers translation, rotation and scale") {
    test::MatrixSource source;
    for (i32 i = 0; i < 100; ++i) {
        const Vec3 offset = source.vec3(-10, 10);
        const Mat3 turn   = make_rotation(source.unit(), source.number(-pi, pi));
        Vec3       factors = source.vec3(0.1f, 5.0f);
        if (i % 2 == 0) {
            factors.x = -factors.x;
        }
        TrsParts parts;
        REQUIRE(decompose(make_mat4(turn * make_scaling(factors), offset), parts));
        CHECK(parts.translation == offset);
        CHECK(nearly_equal(parts.rotation, turn));
        CHECK(nearly_equal(parts.scale, factors));
    }

    // A mirror on another axis cannot be told apart, but the parts still rebuild the matrix.
    const Mat4 mirrored_y = make_mat4(make_scaling({1, -2, 3}), {});
    TrsParts   parts;
    REQUIRE(decompose(mirrored_y, parts));
    CHECK(nearly_equal(determinant(parts.rotation), 1.0f));
    CHECK(nearly_equal(make_mat4(parts.rotation * make_scaling(parts.scale), parts.translation), mirrored_y));
}

TEST_CASE("decompose refuses matrices with no TRS form") {
    TrsParts parts;
    parts.translation = {1, 2, 3};
    CHECK_FALSE(decompose(make_mat4(make_scaling({1, 0, 1}), {}), parts));

    // Non-uniform scale after a rotation: this is why Transform will not compose by multiplication.
    const Mat3 sheared = make_scaling({4, 1, 1}) * make_rotation({0, 0, 1}, radians(45.0f));
    CHECK_FALSE(decompose(make_mat4(sheared, {}), parts));

    Mat4 projective;
    projective[2][3] = -1.0f;
    CHECK_FALSE(decompose(projective, parts));
    CHECK(parts.translation == Vec3{1, 2, 3}); // untouched
}

// Run by hand: math_tests --no-skip --test-case="benchmark*"
TEST_CASE("benchmark: Mat4 with SIMD against scalar code" * doctest::skip()) {
    constexpr usize    count = 1024;
    test::MatrixSource source;
    std::vector<Mat4>  a(count);
    std::vector<Mat4>  b(count);
    std::vector<Mat4>  out(count);
    for (usize i = 0; i < count; ++i) {
        a[i] = source.affine();
        b[i] = source.affine();
    }
    const auto best_ns = [&](auto&& operation) {
        f64 best = 1e30;
        for (i32 run = 0; run < 200; ++run) {
            const auto start = std::chrono::steady_clock::now();
            for (usize i = 0; i < count; ++i) {
                out[i] = operation(a[i], b[i]);
            }
            const std::chrono::duration<f64, std::nano> elapsed = std::chrono::steady_clock::now() - start;
            best = std::min(best, elapsed.count() / static_cast<f64>(count));
        }
        return best;
    };
    MESSAGE("product, scalar:  ", best_ns([](const Mat4& x, const Mat4& y) { return test::scalar_multiply(x, y); }), " ns");
    MESSAGE("product, SIMD:    ", best_ns([](const Mat4& x, const Mat4& y) { return x * y; }), " ns");
    MESSAGE("inverse (SIMD):   ", best_ns([](const Mat4& x, const Mat4&) { return inverse(x); }), " ns");
    MESSAGE("inverse_affine:   ", best_ns([](const Mat4& x, const Mat4&) { return inverse_affine(x); }), " ns");
}

} // TEST_SUITE("math.mat")
