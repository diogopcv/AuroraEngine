#include "test/aurora_test.h"

#include "directxmath_helpers.h"
#include "mat_test_helpers.h"

#if AURORA_TEST_DIRECTXMATH

using namespace aurora;
using test::from_dx;
using test::to_dx;

TEST_SUITE("math.mat.directxmath") {

TEST_CASE("constructors store the same floats") {
    test::MatrixSource source;
    for (i32 i = 0; i < 100; ++i) {
        const Vec3 v     = source.vec3(-5, 5);
        const Vec3 axis  = source.unit();
        const f32  angle = source.number(-pi, pi);
        CHECK(make_translation(v) == from_dx(DirectX::XMMatrixTranslation(v.x, v.y, v.z)));
        CHECK(make_mat4(make_scaling(v), {}) == from_dx(DirectX::XMMatrixScaling(v.x, v.y, v.z)));
        CHECK(nearly_equal(make_mat4(make_rotation(axis, angle), {}), from_dx(DirectX::XMMatrixRotationAxis(to_dx(axis), angle))));
    }
}

TEST_CASE("products match with the operands swapped") {
    test::MatrixSource source;
    for (i32 i = 0; i < 100; ++i) {
        const Mat4 a = source.general();
        const Mat4 b = source.affine();
        CHECK(nearly_equal(a * b, from_dx(DirectX::XMMatrixMultiply(to_dx(b), to_dx(a)))));

        const Vec4 v = make_vec4(source.vec3(-5, 5), 1.0f);
        CHECK(nearly_equal(a * v, test::vec4_from_dx(DirectX::XMVector4Transform(DirectX::XMVectorSet(v.x, v.y, v.z, v.w), to_dx(a)))));
    }
}

TEST_CASE("transpose, determinant and inverse match") {
    test::MatrixSource source;
    for (i32 i = 0; i < 100; ++i) {
        for (const Mat4& m : {source.general(), source.affine()}) {
            CHECK(transpose(m) == from_dx(DirectX::XMMatrixTranspose(to_dx(m))));
            DirectX::XMVECTOR det;
            const Mat4        expected = from_dx(DirectX::XMMatrixInverse(&det, to_dx(m)));
            CHECK(nearly_equal(inverse(m), expected, 1e-4f));
            CHECK(nearly_equal(determinant(m), DirectX::XMVectorGetX(det), 1e-4f));
        }
    }
}

} // TEST_SUITE("math.mat.directxmath")

#endif // AURORA_TEST_DIRECTXMATH
