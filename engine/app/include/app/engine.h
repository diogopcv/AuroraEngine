#pragma once

#include "app/action_map.h"
#include "app/game_clock.h"

#include "core/cvar.h"
#include "core/types.h"
#include "platform/window.h"

#include <string_view>

namespace aurora::app {

class Engine;

// The game's side of the engine. The engine calls it; it never calls the engine's loop.
// Must outlive the Engine it is given to.
class Game {
public:
    virtual ~Game() = default;

    // Called during Engine::init, before unknown cvar names are reported.
    virtual void register_cvars(CVarRegistry& /*registry*/) {}
    // Called during Engine::init after register_cvars: add the game's actions and their default bindings.
    virtual void register_actions(ActionMap& /*actions*/) {}
    // Called at the end of Engine::init; false makes init fail.
    virtual bool init(Engine& /*engine*/) { return true; }
    // Zero or more times per frame, once per fixed step of game time.
    virtual void fixed_update(Engine& /*engine*/, const FrameTime& /*time*/) {}
    // Once per frame, after the fixed steps; time.alpha tells how far into the next step the frame is.
    virtual void frame_update(Engine& /*engine*/, const FrameTime& /*time*/) {}
    // Called when the engine shuts down, if init succeeded, before any module is destroyed.
    virtual void shutdown(Engine& /*engine*/) {}
};

struct EngineConfig {
    i32                argc        = 0;       // for `+name value` cvars; other arguments are ignored
    const char* const* argv        = nullptr;
    std::string_view   config_file = "aurora.cfg";       // cvars; relative to the executable; may be missing
    std::string_view   log_file    = "aurora.log";       // empty: no log file
    std::string_view   crash_dump  = "aurora_crash.dmp"; // empty: no crash handler
    bool               window      = true;               // false: headless, for tests and tools
    platform::WindowDesc window_desc;
};

// The composition root: owns every module as a member, in dependency order (the cvar registry first),
// starts them in init and stops them in reverse order in its destructor. Main thread only.
//
//   Game        game;      // outlives the engine
//   Engine      engine;    // members default-constructed: nothing started
//   if (!engine.init(config, game)) return 1;
//   engine.run();          // until quit
//   }                      // ~Engine: game.shutdown(), then members destroyed in reverse
//   memory::shutdown_report();
class Engine {
public:
    Engine();
    ~Engine();

    Engine(const Engine&)            = delete;
    Engine& operator=(const Engine&) = delete;
    Engine(Engine&&)                 = delete;
    Engine& operator=(Engine&&)      = delete;

    // Log file, crash handler, engine cvars and commands, aurora.cfg then the command line (cvar
    // values wait for their cvar; commands such as bind run at once), window, the game's cvars and
    // actions, the unknown-name reports, then the game's init. Stops at the first failure and returns
    // false; what was started is stopped by the destructor. Once.
    [[nodiscard]] bool init(const EngineConfig& config, Game& game);

    // The main loop, until request_quit, a close request from the window, or the `quit` command.
    void run();

    // Ends the loop after the current frame.
    void request_quit() { quit_requested_ = true; }

    CVarRegistry&          cvars() { return cvars_; }
    ActionMap&             actions() { return actions_; }
    const platform::InputState& input() const { return window_.input(); } // empty when headless
    platform::Window&      window() { return window_; }
    const GameClock&       clock() const { return clock_; }
    bool                   profiler_running() const { return profiler_.running; }
    bool                   has_window() const { return window_.is_open(); }

private:
    void frame();
    void frame_start();

    // Stops the profiler, if init started it, after every other member is gone (so after every
    // thread that uses the profiling macros has been joined).
    struct ProfilerLifetime {
        bool running = false;
        ~ProfilerLifetime();
    };

    // Destroyed in reverse order: the registry after every cvar registered in it, the profiler last.
    ProfilerLifetime profiler_;
    CVarRegistry     cvars_;
    CVar<f32>        time_scale_;
    CVar<bool>       time_paused_;
    CVar<bool>       profiler_enabled_;
    platform::Window window_;
    ActionMap        actions_;
    GameClock        clock_;

    Game* game_             = nullptr; // set by a successful init
    u64   last_ticks_       = 0;
    bool  initialized_      = false;
    bool  quit_requested_   = false;
};

} // namespace aurora::app
