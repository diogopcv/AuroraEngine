# Profiling

`core/profile.h` instruments code for the [Tracy](https://github.com/wolfpld/tracy) profiler: frames, timed zones and thread names, sent live to the Tracy viewer. Engine code uses only these macros and functions, never Tracy directly, so the profiler can be configured or replaced in one place.

```cpp
#include "core/profile.h"

void PhysicsServer::step(f64 dt) {
    AURORA_PROFILE_ZONE("physics.step");        // times the rest of this scope
    for (Body& body : bodies_) {
        AURORA_PROFILE_ZONE("physics.body");    // nested zones show as a tree
        integrate(body, dt);
    }
}
```

| Macro | |
|---|---|
| `AURORA_PROFILE_FRAME()` | Marks the end of a frame. The engine calls it once per frame; the viewer shows frame times from it |
| `AURORA_PROFILE_ZONE("name")` | Times the rest of the enclosing scope under a name. The name must be a string literal |
| `AURORA_PROFILE_ZONE_DYNAMIC(name)` | The same with a name built at run time (`std::string_view`), evaluated once, and only while the profiler runs |
| `AURORA_PROFILE_THREAD("name")` | Names the calling thread in the viewer. [`platform::set_current_thread_name`](../platform/README.md#thread-names) already calls it, so engine threads use that instead |

One zone per scope: for a second zone in the same function, open a block.

## Compiled in, started on request

| Configuration | Profiling |
|---|---|
| Debug, Development (RelWithDebInfo) | **Compiled in, stopped.** It starts only when asked, with the `profiler.enabled` cvar |
| Shipping (Release) | Compiled out: the macros expand to nothing, their arguments are not evaluated, and the Tracy client is not linked |

While stopped, which is the normal case, including every test, the client does not exist: no thread, no allocation, no clock calibration. Each macro is a check that returns at once. Profiling is a tool for whoever is measuring, not a cost every run pays.

To start it, set `profiler.enabled` at startup, on the command line or in the configuration file:

```
sandbox --window +profiler.enabled 1
```

```
# sandbox.cfg or aurora.cfg
profiler.enabled 1
```

The cvar is read-only once the engine runs: the profiler starts during `Engine::init`, before any thread is named, and stops when the engine is destroyed, after every other module, so no thread can still be inside a zone. In Shipping the cvar exists but only logs a warning.

`profiler::start()`, `profiler::stop()` and `profiler::is_running()` are the functions behind it, for tools that do not use the engine.

## Using the viewer

1. Download the viewer of the **same version as the client**, Tracy **v0.15.1**, from the [Tracy releases](https://github.com/wolfpld/tracy/releases) (`Tracy-0.15.1.7z` for Windows). Different versions may not be able to talk to each other.
2. Run a Debug or, better, a Development build with `+profiler.enabled 1`. The log says `engine: profiler started`.
3. Start `tracy-profiler.exe` and connect to `127.0.0.1`. Frames and zones appear live.

Once started, the client **collects nothing until the viewer connects** (on-demand mode), **listens only on localhost** and does not announce itself on the network. Tracy's own crash handler is disabled: the engine's [crash handler](../platform/README.md#crash-handling) is the only one.

The engine's own instrumentation:

| Zone | |
|---|---|
| `frame.start` | Window messages, queued cvar writes and commands, actions |
| `frame.fixed_steps` | All the fixed steps of the frame; one `fixed_update` zone inside per step |
| `frame.update` | The game's `frame_update` |

The main thread is named `main`.

## Call stacks are off

With call stacks, a Tracy thread loads the symbols of every module with DbgHelp as soon as the profiler starts, and the profiler waits for it when it stops. DbgHelp is also single-threaded, and the crash handler needs it to write a minidump. Without call stacks, zones still show their names, files and lines; what is lost is the call stack attached to a zone or an allocation and Tracy's sampling profiler (which on Windows also needs administrator rights).

## Cost

| | |
|---|---|
| **Stopped** (every run without `profiler.enabled`) | A check per macro. Start and exit of a test executable: about 7 ms in the Linux harness, against 4 ms with profiling compiled out |
| **Starting** | About 200 ms: Tracy calibrates the CPU's cycle counter, then starts its threads |
| **Running, no viewer** | A check per zone; Tracy's threads poll for a viewer |
| **Running, viewer connected** | Two timestamps and two queued events per zone, plus the client's threads sending the data (not measured here yet) |
| **Compile time** | `core/profile.h` brings in `tracy/Tracy.hpp`: 0.135 s against 0.028 s for a file with one zone (Clang 18, about 21,000 preprocessed lines). Only files that include `core/profile.h` pay it |

Timestamps come from the CPU's cycle counter, so zones keep full resolution.

Not yet: GPU zones (with the renderer), memory profiling, plots, messages from the log, call stacks and sampling, starting the profiler while the engine runs.

## Tests

`tests/core/profile_tests.cpp`: profiling is compiled in Debug and Development only; with the profiler stopped every macro is safe and dynamic names are not built; a started profiler runs the same code, rejects a second start and stops cleanly, after which the macros are safe again. `tests/app/engine_tests.cpp`: `profiler.enabled` starts the profiler for the engine's lifetime, and without it the profiler stays stopped. Only those two cases start the client.
