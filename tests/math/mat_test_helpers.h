#pragma once

#include "math/mat.h"

#include <random>

namespace aurora::test {

// Reference implementations, written for clarity: no SIMD.
inline Mat4 scalar_multiply(const Mat4& a, const Mat4& b) {
    Mat4 result;
    for (usize column = 0; column < 4; ++column) {
        for (usize row = 0; row < 4; ++row) {
            f32 sum = 0.0f;
            for (usize i = 0; i < 4; ++i) {
                sum += a[i][row] * b[column][i];
            }
            result[column][row] = sum;
        }
    }
    return result;
}

class MatrixSource {
public:
    f32  number(f32 low, f32 high) { return std::uniform_real_distribution<f32>(low, high)(m_engine); }
    Vec3 vec3(f32 low, f32 high) { return {number(low, high), number(low, high), number(low, high)}; }
    Vec3 unit() { return normalize_or(vec3(-1.0f, 1.0f), Vec3{0, 1, 0}); }

    Mat4 affine() {
        const Mat3 turn = make_rotation(unit(), number(-pi, pi));
        return make_mat4(turn * make_scaling(vec3(0.5f, 2.0f)), vec3(-10.0f, 10.0f));
    }

    // No structure, but diagonally dominant, so it is far from singular.
    Mat4 general() {
        Mat4 result;
        for (usize column = 0; column < 4; ++column) {
            for (usize row = 0; row < 4; ++row) {
                result[column][row] = number(-1.0f, 1.0f) + (column == row ? 4.0f : 0.0f);
            }
        }
        return result;
    }

private:
    std::mt19937 m_engine{12345};
};

} // namespace aurora::test
