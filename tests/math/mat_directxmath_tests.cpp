#include "test/aurora_test.h"

#include "mat_test_helpers.h"
#include "math/mat.h"

// DirectXMath comes with the Windows SDK. It is only a reference here; the engine does not use it.
#if __has_include(<DirectXMath.h>)
    #include <DirectXMath.h>

    #include <bit>

using namespace aurora;

namespace {

// DirectXMath multiplies row vectors by row-major matrices; Aurora multiplies column-major matrices by
// column vectors. Each matrix is the other's transpose, stored in the other order, so the sixteen floats
// are the same and are copied as they are. Products swap: XMMatrixMultiply(A, B) is B * A.
DirectX::XMMATRIX to_dx(const Mat4& m) {
    const auto stored = std::bit_cast<DirectX::XMFLOAT4X4>(m);
    return DirectX::XMLoadFloat4x4(&stored);
}

Mat4 from_dx(DirectX::FXMMATRIX m) {
    DirectX::XMFLOAT4X4 stored;
    DirectX::XMStoreFloat4x4(&stored, m);
    return std::bit_cast<Mat4>(stored);
}

DirectX::XMVECTOR to_dx(const Vec3& v) { return DirectX::XMVectorSet(v.x, v.y, v.z, 0.0f); }

} // namespace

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

        const Vec3          v = source.vec3(-5, 5);
        DirectX::XMFLOAT4   transformed;
        DirectX::XMStoreFloat4(&transformed, DirectX::XMVector4Transform(DirectX::XMVectorSet(v.x, v.y, v.z, 1.0f), to_dx(a)));
        CHECK(nearly_equal(a * make_vec4(v, 1.0f), std::bit_cast<Vec4>(transformed)));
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

#endif // __has_include(<DirectXMath.h>)
