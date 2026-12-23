#pragma once

#include "math/mat.h"
#include "math/quat.h"

// DirectXMath comes with the Windows SDK. It is only a reference here; the engine does not use it.
#if __has_include(<DirectXMath.h>)
    #define AURORA_TEST_DIRECTXMATH 1
    #include <DirectXMath.h>

    #include <bit>

namespace aurora::test {

// DirectXMath multiplies row vectors by row-major matrices; Aurora multiplies column-major matrices by
// column vectors. Each matrix is the other's transpose, stored in the other order, so the sixteen floats
// are the same and are copied as they are. Products swap: XMMatrixMultiply(A, B) is B * A.
inline DirectX::XMMATRIX to_dx(const Mat4& m) {
    const auto stored = std::bit_cast<DirectX::XMFLOAT4X4>(m);
    return DirectX::XMLoadFloat4x4(&stored);
}

inline Mat4 from_dx(DirectX::FXMMATRIX m) {
    DirectX::XMFLOAT4X4 stored;
    DirectX::XMStoreFloat4x4(&stored, m);
    return std::bit_cast<Mat4>(stored);
}

inline DirectX::XMVECTOR to_dx(const Vec3& v) { return DirectX::XMVectorSet(v.x, v.y, v.z, 0.0f); }
inline DirectX::XMVECTOR to_dx(const Quat& q) { return DirectX::XMVectorSet(q.x, q.y, q.z, q.w); }

inline Vec4 vec4_from_dx(DirectX::FXMVECTOR v) {
    DirectX::XMFLOAT4 stored;
    DirectX::XMStoreFloat4(&stored, v);
    return std::bit_cast<Vec4>(stored);
}
inline Quat quat_from_dx(DirectX::FXMVECTOR v) { return std::bit_cast<Quat>(vec4_from_dx(v)); }

} // namespace aurora::test

#else
    #define AURORA_TEST_DIRECTXMATH 0
#endif
