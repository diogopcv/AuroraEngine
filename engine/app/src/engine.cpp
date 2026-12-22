#include "app/engine.h"

#include "core/assert.h"
#include "core/log.h"
#include "core/profile.h"
#include "platform/crash.h"
#include "platform/file.h"
#include "platform/log_file.h"
#include "platform/thread.h"
#include "platform/time.h"

#include <span>
#include <string_view>

namespace aurora::app {

namespace {

void quit_command(std::span<const std::string_view> /*args*/, void* user_data) {
    static_cast<Engine*>(user_data)->request_quit();
}

void read_config_file(CVarRegistry& cvars, std::string_view path) {
    if (path.empty()) {
        return;
    }
    Array<u8> bytes(MemoryTag::App);
    switch (platform::read_file(path, bytes)) {
        case platform::FileResult::Ok:
            cvars.set_pending_from_config({reinterpret_cast<const char*>(bytes.data()), bytes.size()});
            AURORA_LOG_INFO("engine: read {}", path);
            break;
        case platform::FileResult::NotFound:
            AURORA_LOG_INFO("engine: no {}, using defaults", path);
            break;
        case platform::FileResult::Failed: // already logged
            break;
    }
}

} // namespace

Engine::Engine()
    : cvars_(MemoryTag::App),
      time_scale_("time.scale", 1.0f, "Game time per real second (0 stops it, 0.5 is slow motion)"),
      time_paused_("time.paused", false, "Stops game time; real time and frames go on"),
      profiler_enabled_("profiler.enabled", false,
                        "Starts the Tracy profiler at startup (Debug and Development; set in a config file or with +profiler.enabled 1)",
                        CVarFlags::ReadOnly),
      actions_(MemoryTag::App) {}

Engine::ProfilerLifetime::~ProfilerLifetime() {
    if (running) {
        profiler::stop();
    }
}

Engine::~Engine() {
    if (game_ != nullptr) {
        game_->shutdown(*this);
        AURORA_LOG_INFO("engine: shut down after {} frames and {} steps ({:.3f} s of game time)", clock_.frame_count(),
                        clock_.step_count(), clock_.game_time());
    }
    // Members are destroyed after this, in reverse order: clock, window, cvars, registry.
}

bool Engine::init(const EngineConfig& config, Game& game) {
    AURORA_ASSERT(!initialized_, "Engine::init runs once");
    if (initialized_) {
        return false;
    }
    initialized_ = true;

    // Process-wide services first, so everything after them is logged to the file and dumped on a crash.
    if (!config.log_file.empty()) {
        static_cast<void>(platform::open_log_file(config.log_file)); // warned; the console still works
    }
    if (!config.crash_dump.empty()) {
        static_cast<void>(platform::install_crash_handler(config.crash_dump)); // warned; crashes end without a dump
    }
    AURORA_LOG_INFO("engine: starting ({})", AURORA_DEBUG ? "Debug" : AURORA_DEVELOPMENT ? "Development" : "Shipping");

    // The engine's cvars and commands come first, so the configuration file can run its commands
    // (bind) and set engine cvars directly; game cvars wait as pending values until the game registers.
    cvars_.add(time_scale_);
    cvars_.add(time_paused_);
    cvars_.add(profiler_enabled_);
    cvars_.add_command("quit", quit_command, this, "Ends the main loop after this frame");
    actions_.register_commands(cvars_);

    // The configuration file, then the command line, so the command line wins.
    read_config_file(cvars_, config.config_file);
    cvars_.set_pending_from_command_line(config.argc, config.argv);

    // The profiler before any thread is named, so the viewer gets the names.
    if (profiler_enabled_.get()) {
        if (profiler::start()) {
            profiler_.running = true;
            AURORA_LOG_INFO("engine: profiler started; connect Tracy v0.15.1 to localhost");
        } else {
            AURORA_LOG_WARN("engine: profiler.enabled is set, but profiling is compiled out of this build");
        }
    }
    platform::set_current_thread_name("main");

    if (config.window) {
        if (!window_.create(config.window_desc)) {
            return false; // warned
        }
        AURORA_LOG_INFO("engine: window {}x{} pixels at {} dpi", window_.width(), window_.height(), window_.dpi());
    }

    game.register_cvars(cvars_);
    game.register_actions(actions_);
    cvars_.report_unknown_pending();
    actions_.report_unknown_bindings();

    if (!game.init(*this)) {
        AURORA_LOG_ERROR("engine: the game failed to initialize");
        return false;
    }
    game_ = &game;
    return true;
}

void Engine::run() {
    AURORA_ASSERT(game_ != nullptr, "Engine::run needs a successful init");
    if (game_ == nullptr) {
        return;
    }
    last_ticks_ = platform::ticks_now();
    while (!quit_requested_) {
        frame();
    }
}

void Engine::frame() {
    // Frame start (main thread): real time, window messages, then queued cvar writes and commands.
    {
        AURORA_PROFILE_ZONE("frame.start");
        frame_start();
    }
    {
        AURORA_PROFILE_ZONE("frame.fixed_steps");
        while (!quit_requested_ && clock_.next_step()) {
            AURORA_PROFILE_ZONE("fixed_update");
            game_->fixed_update(*this, clock_.step_time());
        }
    }
    {
        AURORA_PROFILE_ZONE("frame.update");
        game_->frame_update(*this, clock_.frame_time());
    }
    AURORA_PROFILE_FRAME();
}

void Engine::frame_start() {
    const u64 now = platform::ticks_now();
    const f64 real_seconds = platform::ticks_to_seconds(now - last_ticks_);
    last_ticks_ = now;

    window_.input().begin_frame();
    if (window_.is_open()) {
        if (window_.is_minimized()) {
            window_.wait_for_messages(); // nothing to show: sleep until restored or closed
        }
        window_.pump_messages();
        window_.events().swap();
        for (const platform::WindowEvent& event : window_.events().read()) {
            if (event.type == platform::WindowEventType::CloseRequested) {
                request_quit();
            }
        }
    }
    cvars_.apply_queued();
    actions_.update(window_.input()); // after the commands, so a bind takes effect this frame

    clock_.set_scale(time_scale_.get());
    clock_.set_paused(time_paused_.get());
    clock_.begin_frame(real_seconds);
}

} // namespace aurora::app
