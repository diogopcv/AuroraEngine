# App layer

`app` holds `app::Engine`, the one object that owns the engine's modules, the game clock and the main loop. It sits at the top of the stack and depends on everything below it (today `core` and `platform`). Game code plugs into it through a small interface, `app::Game`.

```
engine/app/
├── include/app/
│   ├── engine.h      Engine, Game, EngineConfig
│   ├── action_map.h  Action, ActionMap: input bindings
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
2. Registers the engine's own cvars and commands (below), so the configuration file can use them.
3. Reads **startup settings**: the configuration file (`aurora.cfg` next to the executable, one `name value` per line; a missing file is normal), then the command line (`+name value`), so the command line wins. A value for a cvar that is not registered yet waits until it is; a line naming an engine command, such as `bind space jump`, runs at once. Then, if `profiler.enabled` is set, starts the [profiler](../core/profiling.md), and names the main thread `main`.
4. Creates the **window**, unless `EngineConfig::window` is `false` (headless, for tests and tools). If the window cannot be created, `init` fails.
5. Lets the game register its cvars (`Game::register_cvars`) and its actions and default bindings (`Game::register_actions`), then **warns about every startup value whose cvar never registered and every binding whose action never registered** (a typo in `aurora.cfg` shows up here, by name).
6. Calls `Game::init`; if it returns `false`, `init` fails.

The destructor calls `Game::shutdown` first, if the game's init succeeded, while every module still exists, and logs a summary line. Then the members are destroyed: the clock, the actions, the window, the cvars, the cvar registry, because every cvar registered in it must be gone before it, and last the profiler, after every module that could still be inside a zone.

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

1. **Frame start**, on the main thread: the real time of the last frame is measured; the input's per-frame part is cleared; the window's messages are handled (keyboard and mouse included) and its event queue is swapped, so this frame reads the events since the last one; a close request ends the loop after this frame; the cvar writes and commands queued since the last frame are applied, so every cvar holds one value for the whole frame; then every action is recomputed from the input.
2. **Fixed steps**: the game clock turns the frame's real time into whole steps of game time, and `Game::fixed_update` runs once per step. Simulation goes here.
3. **Frame update**: `Game::frame_update` runs once, with `alpha`, the fraction of a step left over, for interpolating between the last two steps when drawing.

While the window is minimized, the loop sleeps until a message arrives instead of spinning.

Each part of the frame is a [profiler](../core/profiling.md) zone (`frame.start`, `frame.fixed_steps` with one `fixed_update` per step, `frame.update`), and the frame ends with a frame mark.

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

The engine also has `profiler.enabled` (default `0`, read-only once running): set at startup, it starts the [profiler](../core/profiling.md) for the engine's lifetime.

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

## Actions

Game code does not ask whether the space bar is down; it asks whether **jump** was pressed. An `Action` is a named thing the player does, a member of its owner like a cvar, and the `ActionMap` (owned by the engine) binds keys and mouse buttons to it.

```cpp
struct MyGame final : app::Game {
    app::Action jump{"jump", "Jumps"};

    void register_actions(app::ActionMap& actions) override {
        actions.add(jump);
        actions.bind("jump", platform::InputCode::key(platform::Key::Space));   // a default
    }
    void frame_update(app::Engine&, const app::FrameTime&) override {
        if (jump.pressed()) { /* ... */ }
    }
};
```

| `Action` | |
|---|---|
| `down()` | Any of its inputs is held |
| `pressed()` | It went down this frame. With two bindings, the second does not press it again while the first is held |
| `released()` | It went up this frame. A tap within one frame gives both `pressed()` and `released()` |

Bindings:

- **In code**: `ActionMap::bind(action, input)` in `register_actions`, for the defaults.
- **In the configuration file or the console**: `bind <input> <action>`, for example `bind mouse_right jump`. Inputs are named by their position on a US keyboard, whatever the player's layout (`w` is the key below `2`), and mouse buttons are `mouse_left`, `mouse_right`, `mouse_middle`, `mouse_x1`, `mouse_x2`; the full list is in the [platform layer](../platform/README.md#input).
- An action may have several bindings; binding the same input twice does nothing. `unbind <action>` removes all of an action's bindings.
- The configuration file is read before the game registers its actions, so its bindings come first and the game's defaults are added after them. A configuration file therefore adds to the defaults; it cannot remove them yet.

**Actions and fixed steps.** `pressed()` and `released()` hold for the whole frame. A frame may run several fixed steps or none, so a press read in `fixed_update` is seen by every step of that frame, or by none. Read presses in `frame_update` and hand the result to the simulation; `down()` is safe anywhere.

Raw values (mouse motion, the wheel, the cursor position) come from `Engine::input()`.

## Commands

| Command | |
|---|---|
| `quit` | Ends the loop after this frame |
| `bind <input> <action>` | Adds a binding |
| `unbind <action>` | Removes every binding of the action |
| `bindings` | Lists every binding, marking those whose action does not exist |

## Restrictions

- **The loop does not wait between frames.** With nothing to draw and no vertical sync, it runs as fast as the processor allows (millions of frames a second headless), and a window keeps one core busy. Presenting with vertical sync (step 4) paces it.
- One engine at a time, and `init` runs once.
- Main thread only.

## Tests

`tests/app/` (`app_tests`):

- game clock: alpha stays below 1 just short of a step (where rounding to `f32` would reach 1) and when a frame stops before its steps are done; frames at the step rate give one step each and game time is exactly steps times the step; faster frames accumulate and slower ones run several steps; at irregular frame times the step count stays within one step of the accumulated time; the scale changes game time and not real time; pausing keeps the leftover; a 5 s frame runs 15 steps; `step_time` and `frame_time` describe the step and the frame;
- actions: a key drives its action through pressed, held and released; a second binding does not press again while the first is held; a tap within one frame presses and releases; a binding may come before its action, and one that never finds it is reported; `bind`, `unbind` and `bindings` work as commands; duplicate and invalid names assert; the engine reads bindings from its configuration file before the game adds its own; memory is counted and freed;
- engine (headless): the game's steps run in order until it quits, and its shutdown runs once, after the loop and before the engine is gone; a game that fails to initialize fails `init` and is not shut down; cvars come from the configuration file and the command line wins; the `quit` command ends the loop; a paused engine runs frames and no steps; the engine frees all its memory; a second `init` asserts.

The sandbox runs the loop under CTest too: `sandbox +sandbox.steps 30 +time.scale 4` must report exactly 0.500 s of game time, and a plain run must show the bindings from its `sandbox.cfg` before the ones from code.
