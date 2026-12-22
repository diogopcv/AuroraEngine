# Math layer

`math` holds the engine's math types and functions. It depends only on `core`, allocates nothing and has no state.

```
engine/math/include/math/
├── scalar.h    constants, angles, interpolation, approximate comparison
├── vec.h       Vec2, Vec3, Vec4
├── int_vec.h   IVec2, IVec3, UVec2
└── simd.h      F32x4: four f32 in a register
```

Implemented: scalars, vectors and SIMD. Matrices, quaternions, cameras and geometry are in the [roadmap](../roadmap.md#step-3-math).

## Conventions

| Topic | Choice |
|---|---|
| Coordinate system | Right-handed, Y up (as in glTF): `cross(x, y)` is `z` |
| Vectors | Column vectors |
| Angles | Radians; `radians(90.0f)` converts |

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

Comparisons give a `Mask32x4`. `select` picks per lane in place of a branch; `any`, `all` and `bits` bring the answer back to ordinary code. `swizzle<X, Y, Z, W>` reorders lanes and `horizontal_sum` adds them.

- **Write ordinary vector code first.** Use `F32x4` in a loop over many objects that the [profiler](../core/profiling.md) shows is hot.
- The instructions are SSE2, which every x64 processor has. SSE2 has no fused multiply-add, so `mul_add` rounds twice.
- When a lane is NaN, comparisons are false, and `min` and `max` return the second argument.
- `load(const f32*)` reads four floats: never pass it the address of a `Vec3`. Use `load(v, w)`.

## Threads and memory

Every function is pure: any thread may call it, and nothing is shared or allocated.
