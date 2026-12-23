# Roadmap

Six stages and seventeen steps (step 9 has two parts). Each step depends only on the previous ones and has a "done when" criterion. The sequence defines the order of **first versions**: going back to a lower layer when a later step needs something is expected.

## Rules

1. **Do not skip from the triangle straight to the RHI.** Write the concrete DirectX 12 triangle first, then extract the abstraction from working code.
2. **Decide structure early; tune locally with measurements.** An optimization that changes an API, a data layout, or an ownership or threading contract is designed together with its system, at the latest before its first consumer, because doing it later means changing every caller. It may rest on an analysis instead of a measurement when the cost is bounded and computable. An optimization that stays inside one implementation waits until the profiler (Tracy, in early as a measuring tool) or a memory report shows the need. Simple, correct code first in both cases. Dedicated threads (render, IO, audio) are architectural boundaries, not optimizations: they arrive at steps 8, 9 and 17.
3. **Return to lower layers when needed, not before.**
4. **Closed scope per step.** Extensions are listed and deferred.
5. **Order by first user, not by layer.** A lower-layer system gets its first version when something above needs it. Contracts that make later changes cheap are decided early: systems declare which components they read and write from step 7; simulation updates are functions over ranges of dense arrays without global state; components are plain data that reference other objects only through handles.
6. **Docs are part of done.** A step is done when its code, its tests and its guide in `docs/` are updated together.

## Step 1: the core layer

| # | Sub-step | Done when | Status |
|---|---|---|---|
| 1.1 | Build: CMake layers, presets, `types.h` | The sandbox builds and runs in Debug and Release | Done |
| 1.2 | Log and assert | The sandbox logs; an assert breaks at its line in Debug; a fatal error aborts in every build | Done |
| 1.3 | Tests: doctest, assert handler, `CHECK_ASSERTS` | A failing test reports file and line and the executable returns an error; `CHECK_ASSERTS` detects an assert and reports a missing one; tests appear individually in CTest | Done |
| 1.4 | Virtual memory and `VirtualBuffer` | Reserve 1 GB, grow by commit, the base address never changes | Done |
| 1.5 | Heap (mimalloc), memory tags, tracking, global `new`/`delete` | A deliberate leak shows in the report with file and line; `std::vector` allocations are counted | Done |
| 1.6 | Arena: marks, scopes, per-thread scratch, frame ring | Alignment, mark and rewind, Debug fill and the ring work in tests | Done |
| 1.7 | `Pool` and `HandlePool` | A stale handle returns `nullptr`; a reused slot gets a new generation; destroying a pool with live objects asserts | Done |
| 1.8 | `RefPool` and `Ref` | The last `Ref` frees the object; a multithreaded copy stress test keeps counts correct | Done |
| 1.9 | `DenseArray` | Swap-remove keeps it dense; one million elements without reallocation | Done |
| 1.10 | Shutdown report | A clean sandbox exit reports zero live bytes; an injected leak is reported | Done |
| 1.11a | Containers and allocators: `Array<T>`, `HashMap<K, V>` on an `Allocator` (heap or arena), headers split into containers and memory, debugger views | Heap memory is counted under the owner's tag with the callsite; containers on an arena allocate nothing from the heap and a rewound arena under a live container asserts; random inserts and erases match `std::unordered_map`; element lifetimes balance; the debugger shows elements and entries | Done |
| 1.11 | String IDs, console variables and commands | `"name"_sid` hashes at compile time and matches the runtime hash; Debug names and collision checks work; variables registered explicitly by their module and set from configuration text, the command line and code; queued writes applied at frame start; a test builds its own registry | Done |
| 1.12 | `EventQueue` and `Delegate` | Events written in one phase are read in the next; stale subscription handles are detected | Done |

## Step 2: platform and engine loop

| # | Sub-step | Done when | Status |
|---|---|---|---|
| 2.1 | Build: Debug, Development and Shipping configurations; asserts follow Development; exceptions settled | The three configurations build; asserts are on in Development and off in Shipping | Done |
| 2.2 | Platform basics: raw time, files (UTF-8 paths, relative to the executable), thread names | Tests read a file with a non-ASCII path; the timer is monotonic | Done |
| 2.3 | Log file and crash handler: minidump, log flush; fatal errors take the same path | A forced crash writes a minidump and the log reaches the file | Done |
| 2.4 | Window: Win32, per-monitor DPI, message pump, platform events into event queues | The window resizes and handles DPI changes | Done |
| 2.5 | `app::Engine` and the loop: game interface, game clock, fixed step, queued cvar writes and event-queue swaps at frame start, `aurora.cfg` read from disk | The step counter matches game time, including scale and pause; shutdown runs in reverse order with no leaks | Done |
| 2.6 | Input: scancodes, Raw Input, action bindings in code and config | Input actions are logged | Done |
| 2.7 | Tracy: compiled into Debug and Development, started with `profiler.enabled`; frame marks, a zone per phase, thread names | Tracy shows frames and zones; Shipping builds without Tracy (the console arrives in step 6) | Done |

The crash handler comes early because it helps debug the rest; the loop comes before input because input is read through the loop's queue swaps; Tracy comes last because its frame marks need the loop.

## Step 3: math

| # | Sub-step | Done when | Status |
|---|---|---|---|
| 3.1 | Scalars, `Vec2/3/4`, integer vectors, `F32x4` (four-lane SIMD) | Vector identities pass; SIMD operations match the scalar ones; loads work at any address | Done |
| 3.2 | `Mat3` and `Mat4` with SIMD inside: product, transpose, inverse, affine inverse, normal matrix | `M * inverse(M)` is the identity; results match DirectXMath and a scalar reference; a benchmark reports scalar against SIMD | Done |
| 3.3 | `Quat` and `Transform`: axis-angle, Euler, matrix conversions, `slerp`, `nlerp`, decomposition of a matrix | Rotating by a quaternion and by its matrix agree; interpolation edge cases pass | Done |
| 3.4 | Camera: `look_at`, reversed-Z perspective and orthographic, projecting and unprojecting points | The near plane maps to depth 1 and infinity tends to 0; a point projected and unprojected returns | Done |
| 3.5 | Geometry: plane, ray, sphere, boxes, frustum; the ray under the cursor, ray casts, closest points, culling four spheres at a time | Known hits and misses; four-lane culling matches the scalar test | |
| 3.6 | Color and packing: sRGB, `f16`, normalized integers, octahedral normals | Round trips stay within the format's precision | |
| 3.7 | Random numbers and curves: PCG32, directions and disk points, cubic Hermite | The generator matches its reference sequence | |

## All steps

| # | Step | Scope | Done when |
|---|---|---|---|
| **Stage 1** | **Foundation** | | |
| 1 | Build and core | Sub-steps 1.1–1.12 (with 1.11a) | All sub-steps done |
| 2 | Platform and engine loop | Win32 window (per-monitor DPI), input (scancodes, Raw Input) with action bindings, files (UTF-8 paths), raw time; platform events into event queues; `app::Engine` owning the systems, with the game clock and the fixed-step loop; Tracy instrumentation; crash handler with minidumps; a Development build configuration | The window resizes and handles DPI changes; input actions are logged; the step counter matches game time, including scale and pause; Tracy shows frames and zones; a forced crash writes a minidump and flushes the log; shutdown runs in reverse order and reports no leaks |
| 3 | Math | Sub-steps 3.1–3.7: documented conventions; vectors, matrices, quaternions, transforms, SIMD; camera helpers with reversed-Z projection; geometry queries; color and packing; random numbers and curves | Unit tests pass, including comparisons with DirectXMath |
| **Stage 2** | **First image** | | |
| 4 | DirectX 12 triangle | Device, queue, swap chain, two frames in flight with fences, shaders compiled offline, debug layer on, the DirectX 12 Agility SDK shipped next to the executable, a clear error when the GPU lacks the required features | A triangle on screen; resizing without debug-layer errors; no leak warnings on exit |
| 5 | RHI | Buffers and textures as handles, GPU memory management, bindless descriptors, upload ring, barriers, command lists, debug names and GPU markers | The triangle again, with no DirectX 12 call outside `rhi/d3d12/` |
| 6 | Render server | Meshes and camera through handles, frustum culling, basic directional light, debug draw; a `debug` module with the ImGui overlay, console window and a panel showing how full each pool and arena is | A free camera around lit cubes, a debug grid, a frame-time panel and console variables editable live; cubes outside the view are not drawn |
| **Stage 3** | **World** | | |
| 7 | ECS and hierarchy | Entities as handles, components in dense arrays, queries, event queues in the scheduler, parent/child transforms; systems declare which components they read and write; the first bridge module | A thousand moving entities; a "solar system" of nested transforms; `world` builds and is tested without any server |
| 8 | Extract and render thread | Extract systems in `render_bridge`, interpolation between fixed steps, a render thread fed by frame packets, an option to run rendering inline | Motion stays smooth at any refresh rate; `render` includes nothing from `world`; the scene runs the same with the render thread on or off; resizing does not deadlock |
| 9a | Cooker and assets | Asset cooker (meshes, textures, shaders, incremental), an asset manifest, `assets` with reference-counted handles and a loader registry, synchronous loading; mesh, texture and shader loaders in `render` | A cooked glTF model renders textured; `assets` includes no server header |
| 9b | Asynchronous loading and hot reload | IO thread with request and completion queues, a per-frame finalization budget, folder watching, hot reload | Loading does not stall the frame; editing a source asset updates the running game |
| **Stage 4** | **Image and simulation** | | |
| 10 | Lighting | PBR, one shadowed directional light, point lights, HDR with tone mapping, a simple render graph | A glTF scene with shadows and distinct materials |
| 11 | Collision | Rigid bodies, uniform-grid broadphase, sphere, plane and box narrowphase, ray and shape casts, triggers | Spheres and boxes fall and bounce, with contacts drawn by debug draw; a ray picks the body under the cursor |
| 12 | Solver | Sequential impulses, friction, warm starting, sleeping | A stack of 10 boxes stands still; sleeping bodies cost nothing |
| **Stage 5** | **Motion and effects** | | |
| 13 | Animation | Skeleton sampling, GPU skinning, crossfade | A skinned glTF character plays and crossfades between two clips |
| 14 | Particles | Attributes in dense arrays, one emitter type, instanced billboards, a sorted transparent pass | An emitter renders correctly blended in the lit scene |
| **Stage 6** | **Tools and scale** | | |
| 15 | Reflection and serialization | Manual type registration, a text scene format, level load and unload on a level heap, game states | A saved scene reloads identically; loading another level frees the previous one completely |
| 16 | Editor | Entity hierarchy, inspector from reflection, gizmos, play and stop, undo and redo | A scene is built and played without touching code |
| 17 | Jobs and audio | Thread pool, parallel systems, audio server with a lock-free audio thread and 3D attenuation and panning | The profiler shows work across cores; collisions play sounds |

## Deferred extensions

| Area | First version | Later |
|---|---|---|
| Tests | doctest, assert handler, `CHECK_ASSERTS` | Death tests (a child process) |
| Logging | Synchronous sinks | Asynchronous logging, only if the profiler shows contention |
| Memory | Single-owner allocators, per-thread scratch | Concurrent allocators for jobs (step 17), level heaps, `trim()` |
| Containers | `Array`, `HashMap` on the heap or an arena | Level-heap source, inline storage, growing in place on an arena, raw-copy relocation, `HashSet`, an engine string type |
| Math | Four-lane SIMD on SSE2 | Eight lanes (AVX2), 64-bit floats, noise |
| Console | Variables, commands, config, ImGui window | Scripting |
| Render thread | Frame packets, inline mode at startup | Switching at runtime, a separate submission thread |
| IO | One thread, blocking reads | Overlapped IO, priorities, cancellation |
| Lighting | PBR, one shadowed directional light, point lights | Ambient occlusion, reflections, cascaded shadows |
| Physics | Spheres, planes, boxes | General convex shapes (GJK/EPA) |
| Animation | Playback, loop, crossfade, GPU skinning | State machines, IK, blend trees |
| Particles | CPU simulation, one emitter type | Parallel update, GPU particles |
| Cooker | Meshes, textures, shaders | Packaging |
| Audio | Command queues, fixed voice pool | Streaming music, effects |
