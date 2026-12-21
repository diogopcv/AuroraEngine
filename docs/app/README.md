# App layer

`app` holds `app::Engine`, the one object that owns the engine's modules, the game clock and the main loop. It sits at the top of the stack and depends on everything below it (today `core` and `platform`). Game code plugs into it through a small interface, `app::Game`.

```
engine/app/
├── include/app/
│   ├── engine.h      Engine, Game, EngineConfig
│   └── game_clock.h  GameClock, FrameTime
└── src/
```

## A program

```cpp
#include "app/engine.h"

struct MyGame final : app::Game {
    CVar<f32> speed{"game.speed", 2.0f, "Units per second"};
    f32       position = 0.0f;

    void register_cvars(CVarRegistry& registry) override { registry.add(speed); }
    void fixed_update(app::Engine&, const app::FrameTime& time) override {
        position += speed.get() * static_cast<f32>(time.fixed_dt);
    }
};

int main(int argc, char** argv) {
    MyGame game;                                  // outlives the engine
    {
        app::Engine engine;                       // nothing started yet
        app::EngineConfig config;
        config.argc = argc;
        config.argv = argv;
        if (!engine.init(config, game)) {
            return 1;
        }
        engine.run();                             // until quit
    }                                             // the game's shutdown, then every module in reverse
    memory::shutdown_report();                    // after everything is gone
}
```

## Startup and shutdown

The engine's modules are **members of `Engine`, in dependency order**. The constructor starts nothing. `init(config, game)` starts them in order and stops at the first failure, returning `false`; whatever had started is stopped by the destructor. C++ destroys members in reverse order, so shutdown needs no list of its own and is always the exact reverse of startup.

What `init` does, in order:

1. Opens the **log file** and installs the **crash handler** (see the [platform layer](../platform/README.md)), so everything after them is in the log and a crash during startup leaves a minidump. Either may fail with a warning; the engine goes on without it.
2. Collects **startup cvar values**: the configuration file (`aurora.cfg` next to the executable, one `name value` per line; a missing file is normal), then the command line (`+name value`), so the command line wins. Values wait until their cvar registers.
3. Registers the engine's own cvars and commands (below).
4. Creates the **window**, unless `EngineConfig::window` is `false` (headless, for tests and tools). If the window cannot be created, `init` fails.
5. Lets the game register its cvars (`Game::register_cvars`), then **warns about every startup value whose cvar never registered** (a typo in `aurora.cfg` shows up here, by name).
6. Calls `Game::init`; if it returns `false`, `init` fails.

The destructor calls `Game::shutdown` first, if the game's init succeeded, while every module still exists, and logs a summary line. Then the members are destroyed: the clock, the window, the cvars, and the cvar registry last, because every cvar registered in it must be gone before it.

The game object is not owned by the engine: it must be created before the engine and destroyed after it.

| `EngineConfig` | Default | |
|---|---|---|
| `argc`, `argv` | none | Scanned for `+name value`; other arguments are left to the program |
| `config_file` | `aurora.cfg` | Empty: none |
| `log_file` | `aurora.log` | Empty: no log file |
| `crash_dump` | `aurora_crash.dmp` | Empty: no crash handler |
| `window`, `window_desc` | `true`, 1280×720 "Aurora" | See [Window](../platform/README.md#window) |

Paths are relative to the executable's folder.

## The frame

`run()` repeats one frame until something asks to quit:

```
frame start ─> fixed steps (0..N) ─> frame update ─> (render, from step 4)
```

1. **Frame start**, on the main thread: the real time of the last frame is measured; the window's messages are handled and its event queue is swapped, so this frame reads the events since the last one; a close request ends the loop after this frame; then the cvar writes and commands queued since the last frame are applied, so every cvar holds one value for the whole frame.
2. **Fixed steps**: the game clock turns the frame's real time into whole steps of game time, and `Game::fixed_update` runs once per step. Simulation goes here.
3. **Frame update**: `Game::frame_update` runs once, with `alpha`, the fraction of a step left over, for interpolating between the last two steps when drawing.

While the window is minimized, the loop sleeps until a message arrives instead of spinning.

Ways to end the loop: `Engine::request_quit()` (from the game), the window's close button, or the `quit` command. The current frame always completes; steps still due in it are skipped.

## Game time

`GameClock` separates **game time** from **real time**:

- Real frame time is clamped to **0.25 s**, so a long frame (a breakpoint, a slow load) does not make the game run hundreds of steps to catch up.
- It is multiplied by the **time scale** and added to an accumulator, unless the game is **paused**.
- The accumulator is spent in **fixed steps of 1/60 s**. Game time advances only by whole steps, so **game time is always the step count times the step**, exactly.

| Cvar | Default | |
|---|---|---|
| `time.scale` | `1` | Game seconds per real second: `0.5` is slow motion, `0` stops the game (negative values count as 0) |
| `time.paused` | `0` | Stops game time; real time, frames and `frame_update` go on |

Systems receive the time as a `FrameTime` parameter; there is no global clock to ask.

| `FrameTime` | In `fixed_update` | In `frame_update` |
|---|---|---|
| `fixed_dt` | The step, 1/60 s | Same |
| `game_time` | Game time at the **start** of this step | Game time after all steps |
| `step_index` | This step, from 0 | Steps completed |
| `alpha` | 0 | Fraction of a step left over, in [0, 1) |
| `real_time`, `real_dt`, `frame_index` | Real seconds since start, real seconds of this frame (before clamping), frame number from 0 | Same |

`GameClock` itself is pure: it does not read the time, the engine feeds it. Tests drive it with exact numbers:

```cpp
app::GameClock clock;
clock.begin_frame(real_seconds);
while (clock.next_step()) { fixed_update(clock.step_time()); }
frame_update(clock.frame_time());
```

## Commands

| Command | |
|---|---|
| `quit` | Ends the loop after this frame |

## Restrictions

- **The loop does not wait between frames.** With nothing to draw and no vertical sync, it runs as fast as the processor allows (millions of frames a second headless), and a window keeps one core busy. Presenting with vertical sync (step 4) paces it.
- One engine at a time, and `init` runs once.
- Main thread only.

## Tests

`tests/app/` (`app_tests`):

- game clock: frames at the step rate give one step each and game time is exactly steps times the step; faster frames accumulate and slower ones run several steps; at irregular frame times the step count stays within one step of the accumulated time; the scale changes game time and not real time; pausing keeps the leftover; a 5 s frame runs 15 steps; `step_time` and `frame_time` describe the step and the frame;
- engine (headless): the game's steps run in order until it quits, and its shutdown runs once, after the loop and before the engine is gone; a game that fails to initialize fails `init` and is not shut down; cvars come from the configuration file and the command line wins; the `quit` command ends the loop; a paused engine runs frames and no steps; the engine frees all its memory; a second `init` asserts.

The sandbox runs the loop under CTest too: `sandbox +sandbox.steps 30 +time.scale 4` must report exactly 0.500 s of game time.
