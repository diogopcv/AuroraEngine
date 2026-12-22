#include "math/vec.h"

namespace aurora {

// Duff et al., "Building an Orthonormal Basis, Revisited" (JCGT 2017): no branch, no square root.
OrthonormalBasis orthonormal_basis(const Vec3& unit_normal) {
    const Vec3& n = unit_normal;
    AURORA_ASSERT(nearly_equal(length_squared(n), 1.0f, 1e-3f), "the normal must be a unit vector");
    const f32 sign = std::copysign(1.0f, n.z);
    const f32 a    = -1.0f / (sign + n.z);
    const f32 b    = n.x * n.y * a;
    return {
        .tangent   = {1.0f + sign * n.x * n.x * a, sign * b, -sign * n.x},
        .bitangent = {b, sign + n.y * n.y * a, -n.y},
    };
}

} // namespace aurora
