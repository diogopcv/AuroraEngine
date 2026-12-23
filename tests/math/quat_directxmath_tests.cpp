#include "test/aurora_test.h"

#include "directxmath_helpers.h"
#include "mat_test_helpers.h"
#include "math/transform.h"

#if AURORA_TEST_DIRECTXMATH

using namespace aurora;
using test::from_dx;
using test::quat_from_dx;
using test::to_dx;

TEST_SUITE("math.quat.directxmath") {

TEST_CASE("quaternions match; products match with the operands swapped") {
    test::MatrixSource source;
    for (i32 i = 0; i < 200; ++i) {
        const Vec3 axis  = source.unit();
        const f32  angle = source.number(-pi, pi);
        const Quat a     = make_quat(axis, angle);
        const Quat b     = make_quat(source.unit(), source.number(-pi, pi));
        const Vec3 v     = source.vec3(-5, 5);
        const f32  t     = source.number(0, 1);
        CHECK(nearly_equal(a, quat_from_dx(DirectX::XMQuaternionRotationAxis(to_dx(axis), angle))));
        CHECK(nearly_equal(a * b, quat_from_dx(DirectX::XMQuaternionMultiply(to_dx(b), to_dx(a)))));
        CHECK(nearly_equal(a * v, xyz(test::vec4_from_dx(DirectX::XMVector3Rotate(to_dx(v), to_dx(a))))));
        CHECK(nearly_equal(make_mat4(to_mat3(a), {}), from_dx(DirectX::XMMatrixRotationQuaternion(to_dx(a)))));
        CHECK(same_rotation(slerp(a, b, t), quat_from_dx(DirectX::XMQuaternionSlerp(to_dx(a), to_dx(b), t)), 1e-4f));
    }
}

TEST_CASE("Euler angles use the same order") {
    test::MatrixSource source;
    for (i32 i = 0; i < 200; ++i) {
        const EulerAngles angles{source.number(-pi, pi), source.number(-pi, pi), source.number(-pi, pi)};
        CHECK(same_rotation(make_quat(angles),
                            quat_from_dx(DirectX::XMQuaternionRotationRollPitchYaw(angles.pitch, angles.yaw, angles.roll))));
    }
}

TEST_CASE("transforms give the same matrix") {
    test::MatrixSource source;
    for (i32 i = 0; i < 200; ++i) {
        const Transform t{source.vec3(-10, 10), make_quat(source.unit(), source.number(-pi, pi)), source.vec3(0.1f, 5)};
        CHECK(nearly_equal(to_mat4(t), from_dx(DirectX::XMMatrixAffineTransformation(to_dx(t.scale), DirectX::XMVectorZero(),
                                                                                     to_dx(t.rotation), to_dx(t.translation)))));
    }
}

} // TEST_SUITE("math.quat.directxmath")

#endif // AURORA_TEST_DIRECTXMATH
