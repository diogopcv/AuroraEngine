# Math layer

`math` holds the engine's math types and functions. It depends only on `core`, allocates nothing and has no state.

```
engine/math/include/math/
├── scalar.h    constants, angles, interpolation, approximate comparison
├── vec.h       Vec2, Vec3, Vec4
├── int_vec.h   IVec2, IVec3, UVec2
├── mat.h       Mat3, Mat4
├── quat.h      Quat, axis and angle, Euler angles
├── transform.h Transform: translation, rotation, scale
├── camera.h    view and projection matrices, pixels and NDC
└── simd.h      F32x4: four f32 in a register
```

Implemented: scalars, vectors, matrices, quaternions, transforms, cameras and SIMD. Geometry, color and random numbers are in the [roadmap](../roadmap.md#step-3-math).

## Conventions

| Topic | Choice |
|---|---|
| Coordinate system | Right-handed, Y up (as in glTF): `cross(x, y)` is `z` |
| Vectors | Column vectors: `M * v`, and `A * B` applies `B` first |
| Matrices | Column-major: `m[column][row]`, the default packing of HLSL, so a `Mat4` is uploaded as it is and shaders use `mul(M, v)` |
| Angles | Radians; `radians(90.0f)` converts |
| Depth | Reversed: 1 at the near plane, 0 at infinity |
| Quaternions | `(x, y, z, w)`, as in glTF; `a * b` applies `b` first, like matrices |

## Vectors

```cpp
#include "math/vec.h"

const Vec3 to_target = target - position;
const Vec3 direction = normalize_or(to_target, forward);
position += direction * (speed * dt);
```

The types are plain structs that start at zero. Operators work per component, `*` between vectors included; `dot` and `cross` have names. Everything that needs no square root is `constexpr`.

| Function | Notes |
|---|---|
| `dot`, `cross`, `length`, `length_squared`, `distance` | `cross` is `Vec3` only. Compare squared lengths to avoid the square root |
| `normalize(v)` | Asserts when `v` has no direction |
| `normalize_or(v, fallback)` | Use it when `v` may be zero |
| `min`, `max`, `abs`, `clamp`, `lerp` | Per component; `lerp` does not clamp `t` |
| `reflect`, `project`, `reject` | `reflect` needs a unit normal; the other two accept any non-zero vector |
| `orthonormal_basis(n)` | A tangent and bitangent for a unit normal, with no special case at the poles |
| `make_vec3`, `make_vec4`, `xy`, `xyz` | Change size. `w` is 1 for points and 0 for directions |

`IVec2` and `IVec3` are for grid cells, and `UVec2` for sizes in pixels. `floor_to_int` finds the cell holding a point; a plain cast would round `-0.5` to cell 0 instead of -1.

### Comparing

`==` is exact. `nearly_equal(a, b, tolerance)` is absolute for values up to 1 and relative above, `1e-5` by default. It works for scalars and vectors, and is false when a value is NaN.

## Matrices

```cpp
#include "math/mat.h"

const Mat3 turn  = make_rotation({0, 1, 0}, radians(90.0f));
const Mat4 world = make_mat4(turn * make_scaling({2, 2, 2}), position); // scale, then rotate, then move
const Vec3 corner = transform_point(world, {1, 1, 1});
```

`Mat3` holds rotation and scale; `Mat4` adds translation and projection. A default matrix is the identity. An initializer lists **columns**, so a matrix written out in code looks transposed next to a textbook.

| Function | Notes |
|---|---|
| `make_translation`, `make_mat4(linear, offset)` | Build a `Mat4` |
| `make_scaling`, `make_rotation(axis, angle)`, `to_mat3` | Build a `Mat3`. Rotation is counterclockwise when the axis points at the viewer |
| `transform_point`, `transform_direction` | The point version adds the translation and asserts that the matrix is affine |
| `transpose`, `determinant` | A negative determinant means the matrix mirrors |
| `inverse` | Any invertible matrix; asserts when the determinant is 0 |
| `inverse_affine` | Cheaper, for matrices whose last row is (0, 0, 0, 1): everything except projections |
| `normal_matrix` | For surface normals: plain multiplication tilts them under non-uniform scale. Normalize the result; for an object flattened by a scale of 0 some normals become zero, so use `normalize_or` |

The product and both inverses of `Mat4` use SIMD inside. The matrix itself stays packed, with no extra alignment.

A `Mat3` is 36 bytes. An HLSL constant buffer starts each column of a `float3x3` at a 16-byte boundary, so do not copy a `Mat3` into one; use a `Mat4` or three `Vec4`.

## Quaternions

```cpp
#include "math/quat.h"

const Quat turn    = make_quat({0, 1, 0}, radians(90.0f));
const Vec3 forward = turn * Vec3{0, 0, -1};
const Quat halfway = slerp(Quat{}, turn, 0.5f);
```

A `Quat` holds a rotation in four floats and interpolates well. The default is no rotation. Rotations are **unit** quaternions, and the functions assert it: after many products, call `normalize`.

| Function | Notes |
|---|---|
| `make_quat(axis, angle)`, `to_axis_angle` | Counterclockwise when the axis points at the viewer |
| `make_quat(EulerAngles)`, `to_euler` | Roll (Z) first, then pitch (X), then yaw (Y) |
| `make_quat_between(from, to)` | The shortest rotation between two unit vectors |
| `to_mat3`, `to_quat` | `to_quat` asserts that the matrix is a pure rotation |
| `inverse`, `a * b`, `q * v` | `q * v` rotates a vector. To rotate many by the same quaternion, convert to a `Mat3` once |
| `nlerp`, `slerp` | Both take the shorter arc. `nlerp` is cheaper, and its speed varies slightly; `slerp` turns at constant speed |
| `same_rotation` | Compares rotations. `q` and `-q` are the same rotation, so `==` and `nearly_equal` can say no when the answer is yes |

Use `EulerAngles` for input and editing, such as a camera's yaw and pitch, and never to store or interpolate a rotation. Looking straight up or down, yaw and roll turn around the same axis (gimbal lock): `to_euler` then returns a roll of 0.

## Transforms

```cpp
#include "math/transform.h"

const Transform local{.translation = {0, 1, 0}, .scale = {2, 2, 2}};
const Mat4 world = parent_world * to_mat4(local);
```

A `Transform` applies scale, then rotation, then translation. It is the form to store and animate: each part can be edited or interpolated alone.

| Function | Notes |
|---|---|
| `to_mat4` | For hierarchies and rendering |
| `transform_point`, `transform_direction`, `inverse_transform_point` | The inverse asserts that no scale is 0 |
| `lerp` | Interpolates each part, the rotation with `nlerp` |
| `decompose(matrix, out)` | The way back. Returns `false` when no transform gives that matrix: shear, a scale of 0, or a projection |

**Transforms do not multiply.** A parent stretched along one axis and a child rotated by 45 degrees give a shear, which translation, rotation and scale cannot express. Hierarchies multiply matrices.

## Cameras

```cpp
#include "math/camera.h"

const Mat4 view            = make_view(position, rotation);
const Mat4 projection      = make_perspective(radians(60.0f), aspect, 0.1f);
const Mat4 view_projection = projection * view;
const Vec3 ndc             = project_point(view_projection, world_point);
```

The view matrix takes world coordinates to the camera's: the camera at the origin, looking along **-Z**, with +Y up. The projection takes them to normalized device coordinates (NDC): x and y from -1 to 1 with y up, and depth from 0 to 1.

| Function | Notes |
|---|---|
| `make_view(position, rotation)` | For a camera moved by code, such as a free camera or an entity |
| `make_look_at(eye, target, up)` | For a camera aimed at a point. Asserts when `up` is parallel to the line of sight |
| `make_perspective(vertical_fov, aspect, near_plane)` | No far plane. The angle is in radians |
| `make_orthographic(width, height, near_plane, far_plane)` | For shadow maps and 2D. Needs a far plane, because depth is linear |
| `project_point(m, point)` | Multiplies and divides by w. With `inverse(view_projection)` it goes back from NDC to the world |
| `pixel_to_ndc`, `ndc_to_pixel` | Pixels start at the top left and go down |

**Depth is reversed.** It is 1 at the near plane and falls to 0 with distance (`near_plane / distance` in a perspective). Floats are most precise near 0, and a perspective squeezes everything distant into a small range; putting that range near 0 makes the two cancel out, so distant surfaces do not flicker against each other. Rendering has to agree: clear the depth buffer to **0**, use a floating-point depth format, and keep the **greater** depth.

With no far plane, NDC depth 0 is infinitely far away: it stands for a direction, not a point, and `project_point` asserts on it. A point behind a perspective camera also gives x and y that look valid; check that depth is between 0 and 1.

## Against DirectXMath

The tests compare results with DirectXMath, which uses row vectors and row-major storage. The two differences cancel in memory: the same transform is the same sixteen floats, with no transposition. Only the order of products changes: `XMMatrixMultiply(A, B)` is `B * A` here, and `XMQuaternionMultiply(A, B)` too. For projections, use its `RH` functions with the near and far planes swapped, which reverses the depth.

## SIMD

There are two kinds of type, for two jobs:

| | `Vec2`, `Vec3`, `Vec4` | `F32x4` |
|---|---|---|
| Lives in | Components, arrays, files, GPU buffers | Local variables in a hot loop |
| Size and alignment | 8, 12 and 16 bytes, aligned to 4 | One 16-byte register |
| Means | One point, direction or color | Four numbers, usually one component of four objects |

Storage types carry no extra alignment, so `Vec3` is exactly three floats and matches a vertex buffer. `load` and `store` accept any address.

The gain comes from processing **four objects at once**, with each component in its own array, not from putting one `Vec3` in a register:

```cpp
#include "math/simd.h"

// Which of four spheres touch the inner side of a plane?
const F32x4 distances = load(xs + i) * splat(plane.x) + load(ys + i) * splat(plane.y)
                      + load(zs + i) * splat(plane.z) + splat(plane.w);
const u32 inside = bits(distances >= -load(radii + i)); // one bit per sphere
```

Comparisons give a `Mask32x4`. `select` picks per lane in place of a branch; `any`, `all` and `bits` bring the answer back to ordinary code. `swizzle<X, Y, Z, W>` reorders lanes and `horizontal_sum` adds them. `cross3` and `transpose` are the building blocks of the matrix inverses.

- **Write ordinary vector code first.** Use `F32x4` in a loop over many objects that the [profiler](../core/profiling.md) shows is hot.
- The instructions are SSE2, which every x64 processor has. SSE2 has no fused multiply-add, so `mul_add` rounds twice.
- When a lane is NaN, comparisons are false, and `min` and `max` return the second argument.
- `load(const f32*)` reads four floats: never pass it the address of a `Vec3`. Use `load(v, w)`.

## Threads and memory

Every function is pure: any thread may call it, and nothing is shared or allocated.
