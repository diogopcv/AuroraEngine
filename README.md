# Aurora Engine

Aurora is a 3D game engine written from scratch in C++20 as a learning project. It targets Windows through the Win32 API and renders with DirectX 12.

> **Status:** Stage 1 (Foundation). Step 1, the core layer, is complete: build system, logging, assertions, unit tests, the memory infrastructure (virtual memory, heap, arenas, pools, allocators, leak reports), the engine containers (arrays, hash maps, dense arrays, handle pools, reference counting), string IDs, console variables and events. Step 2, the platform layer and the engine loop, is complete: the Debug, Development and Shipping build configurations, raw time, files with UTF-8 paths, thread names, the log file and crash handler (minidumps), a DPI-aware window, `app::Engine` with the game clock and the fixed-step main loop, keyboard and mouse input with action bindings, and profiling with Tracy. Step 3, math, is in progress: vectors, matrices, quaternions, transforms, cameras and SIMD are done, geometry is next. See the [roadmap](docs/roadmap.md).

**Documentation:** [docs/](docs/README.md) has a guide for each part of the engine: the ideas behind it, how to use it, when to use it and when not to, and its restrictions.

## Goals

- **Learn how an engine works by building its architecture by hand.** The platform layer, math, physics, the rendering hardware interface (RHI) over DirectX 12, the renderer, the ECS, the asset system and cooker, reflection, the job system, the console, events, animation, particles and the editor are all written from scratch.
- **Use libraries only for specialized domains** that teach little about engine architecture:

| Library | Use | Status |
|---|---|---|
| [mimalloc](https://github.com/microsoft/mimalloc) | General-purpose heap behind `core/memory` | Integrated |
| [doctest](https://github.com/doctest/doctest) | Unit tests, only in `tests/` | Integrated |
| [Dear ImGui](https://github.com/ocornut/imgui) | Debug overlay, console window, editor UI | Planned |
| [cgltf](https://github.com/jkuhlmann/cgltf), [stb_image](https://github.com/nothings/stb) | Reading glTF and images, only inside the asset cooker | Planned |
| A BC texture compressor (to be chosen) | Texture compression inside the asset cooker | Planned |
| [DXC](https://github.com/microsoft/DirectXShaderCompiler) | Offline HLSL compilation | Planned |
| [miniaudio](https://github.com/mackron/miniaudio) | Audio backend | Planned |
| [Tracy](https://github.com/wolfpld/tracy) | Profiler, compiled into Debug and Development builds and started on request | Integrated |

- **Keep every milestone visible.** Each step ends with something running on screen or a test passing.
- **Closed scopes.** Each system gets a minimal, complete first version; extensions are listed and deferred.

## Quick start

Requirements: Windows 10 or 11 (x64) and Visual Studio 2026 with the **Desktop development with C++** workload, which includes MSVC, CMake and Ninja.

From a **Developer PowerShell for VS 2026**:

```powershell
cmake --preset windows-ninja
cmake --build --preset ninja-debug
ctest --preset ninja-debug
.\build\windows-ninja\bin\Debug\sandbox.exe
```

For a Visual Studio solution, use `cmake --preset windows-vs` and open `build\windows-vs\aurora.sln`; F5 runs the sandbox. In VS Code, the CMake Tools extension with the `windows-ninja` preset works without a Developer PowerShell.

More in [Building](docs/build.md) (presets, options, compiler flags, precompiled header, adding a layer) and [Testing](docs/testing.md) (writing tests, testing asserts, adding tests for a layer).

### The sandbox

The sandbox is a small game on top of `app::Engine`: it starts the engine headless (or with a window), logs the executable's folder, adds up squares on a scratch arena and, if asked, runs the main loop. Optional arguments show the failure paths, the loop and console variables:

| Argument | Debug | Development (RelWithDebInfo) | Shipping (Release) |
|---|---|---|---|
| `--assert` | Logs the failed assertion and breaks into the debugger | Same as Debug | Assertion is compiled out; the program continues |
| `--fatal` | Logs the error and breaks into the debugger; with no debugger attached, writes a minidump and ends | Same as Debug | Logs the error, writes a minidump and ends |
| `--window` | Opens a window and runs the main loop until it is closed, logging window events, the `jump` action (space, left or right mouse button, J) and, once a second, the clock; P pauses, Escape quits | Same | Same |
| `+sandbox.steps N` | Runs the main loop for `N` fixed steps (at 60 per second of game time), then quits; combine with `+time.scale 4` or `+time.paused 1` | Same | Same |
| `--crash` | Writes through a null pointer: the crash handler writes a minidump and a last log line | Same | Same |
| `+profiler.enabled 1` | Starts the [Tracy profiler](docs/core/profiling.md); connect the viewer to localhost | Same | Warns: profiling is compiled out |
| `--log name`, `--dump name` | Log file and minidump names, next to the executable (default `sandbox.log`, `sandbox_crash.dmp`) | Same | Same |
| `--leak` | Leaks 64 bytes; the shutdown report lists them with file and line | Leaks 64 bytes; the shutdown report lists the tag | Same as Development |
| `+name value` | Sets a [console variable](docs/core/cvars.md) at startup, for example `+sandbox.square_count 10`; an unknown name is reported | Same | Same |

Every run writes its log to `sandbox.log` next to the executable and reads `sandbox.cfg` there: startup cvars and input bindings, commented. The build copies [`apps/sandbox/sandbox.cfg`](apps/sandbox/sandbox.cfg) next to the executable, so edit that one. The first log line names the configuration. See [build configurations](docs/build.md#build-configurations).

At exit, the sandbox prints the [shutdown memory report](docs/core/memory/memory-report.md).

## Architecture

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/architecture-dark.svg">
  <img alt="Aurora's six layers, from tools down to core, with the modules in each" src="docs/images/architecture-light.svg" width="100%">
</picture>

Each module is a static library that can include only the headers of the layers below it, which the build enforces. Servers never depend on each other; small bridge modules connect them to the world, and `app::Engine` owns them all. Objects refer to each other through generational handles; every allocation has an explicit owner; the renderer never reads the world directly; threads exchange copies, not shared state. See [Architecture](docs/architecture.md).

### Inside the core layer

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/core-dark.svg">
  <img alt="The core layer: foundations, containers, the memory stack from the allocator down to virtual memory, and configuration and messaging" src="docs/images/core-light.svg" width="100%">
</picture>

### Threads

The main thread runs the frame. The render, IO and audio threads, and later a pool of workers, receive work only through frame packets and queues.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/threads-dark.svg">
  <img alt="The main thread's frame steps and how it talks to the IO, audio, worker and render threads" src="docs/images/threads-light.svg" width="100%">
</picture>

### Assets

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/images/asset-pipeline-dark.svg">
  <img alt="Offline, the cooker turns sources into cooked files; at runtime the IO thread, the assets module and the render server load them" src="docs/images/asset-pipeline-light.svg" width="100%">
</picture>

### Core layer (implemented)

| Area | Guide |
|---|---|
| Types, logging, assertions | [types](docs/core/types.md) · [logging](docs/core/logging.md) · [assertions](docs/core/assertions.md) |
| Memory | [Choosing an allocator](docs/core/memory/README.md): [virtual memory](docs/core/memory/virtual-memory.md) · [heap](docs/core/memory/heap.md) · [arena](docs/core/memory/arena.md) · [pool](docs/core/memory/pool.md) · [allocator](docs/core/memory/allocator.md) · [memory report](docs/core/memory/memory-report.md) |
| Containers | [Choosing a container](docs/core/containers/README.md): [array and hash map](docs/core/containers/array-hash-map.md) · [dense array](docs/core/containers/dense-array.md) · [handles and handle pool](docs/core/containers/handle-pool.md) · [reference counting](docs/core/containers/ref-pool.md) |
| Names, settings and events | [string IDs](docs/core/string-id.md) · [console variables and commands](docs/core/cvars.md) · [events and delegates](docs/core/events.md) |
| Profiling | [profiling with Tracy](docs/core/profiling.md) |

### App layer

[`app::Engine`, the game interface, the game clock, the main loop and input actions](docs/app/README.md).

### Math layer

[Scalar helpers, vectors, matrices, quaternions, transforms, cameras and SIMD](docs/math/README.md).

### Platform layer

[Raw time, files, thread names, the log file, crash handling, the window and input](docs/platform/README.md).

## Repository layout

```
AuroraEngine/
├── apps/sandbox/          Test application for the engine
├── cmake/                 Build helpers: flags, precompiled header, engine_add_layer(), engine_add_executable()
├── docs/                  Architecture and subsystem guides; diagrams in docs/images/
├── engine/
│   ├── core/              Types, logging, assertions, memory, containers, string IDs, cvars, events, profiling
│   ├── math/              Scalar helpers, vectors, matrices, quaternions, transforms, cameras, SIMD
│   ├── platform/          Raw time, files, thread names, log file, crash handler, window, keyboard and mouse
│   └── app/               app::Engine, the game interface, the game clock and the main loop
├── tests/
│   ├── framework/         Test main (doctest) and CHECK_ASSERTS
│   ├── core/              Unit tests for the core layer
│   ├── math/              Unit tests for the math layer
│   ├── platform/          Unit tests for the platform layer
│   └── app/               Unit tests for the engine and the game clock
├── CMakeLists.txt
└── CMakePresets.json
```

## Roadmap

| Stage | Steps | Status |
|---|---|---|
| 1. Foundation | Build and core · Platform and engine loop · Math | In progress (core, platform and engine loop done; math started) |
| 2. First image | DirectX 12 triangle · RHI · Render server and debug overlay | |
| 3. World | ECS and hierarchy · Extract and render thread · Assets and cooker · Asynchronous loading | |
| 4. Image and simulation | Lighting · Collision · Solver | |
| 5. Motion and effects | Animation · Particles | |
| 6. Tools and scale | Reflection and serialization · Editor · Jobs and audio | |

Every step, its scope and its "done when" criterion: [docs/roadmap.md](docs/roadmap.md).

## Conventions

- Namespace `aurora`; every macro starts with `AURORA_`; targets are aliased `aurora::<layer>`.
- No exceptions in engine code. Programming errors are assertions; expected failures are return values.
- UTF-8 for all source code and strings. Conversion to UTF-16 happens only inside Win32 code.
- Every shared structure has a documented threading contract, and every allocation has a named owner.
- Code comments are short and explain only what the code cannot say; the guides in `docs/` explain the rest.
