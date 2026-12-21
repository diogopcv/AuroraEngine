#include "app/engine.h"
#include "core/assert.h"
#include "core/containers/array.h"
#include "core/cvar.h"
#include "core/log.h"
#include "core/memory/arena.h"
#include "core/memory/heap.h"
#include "core/memory/memory_report.h"
#include "core/types.h"
#include "platform/file.h"
#include "platform/time.h"
#include "platform/window.h"

#include <atomic>
#include <cstring>
#include <string_view>

using namespace aurora;
using app::Action;

namespace {

struct ProblemCounter {
    std::atomic<i32> warnings{0};
    std::atomic<i32> errors{0};
};

constinit ProblemCounter g_problems;

void counting_sink(const LogMessage& message, void* user_data) {
    auto* counter = static_cast<ProblemCounter*>(user_data);
    if (message.level == LogLevel::Warn) {
        counter->warnings.fetch_add(1, std::memory_order_relaxed);
    } else if (message.level >= LogLevel::Error) {
        counter->errors.fetch_add(1, std::memory_order_relaxed);
    }
}

bool has_arg(int argc, char** argv, const char* name) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], name) == 0) {
            return true;
        }
    }
    return false;
}

// The argument after `name`, or `fallback`.
const char* arg_value(int argc, char** argv, const char* name, const char* fallback) {
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::strcmp(argv[i], name) == 0) {
            return argv[i + 1];
        }
    }
    return fallback;
}

// The sandbox as a game: cvars, fixed steps and window events, logged.
struct SandboxGame final : app::Game {
    CVar<i32> square_count{"sandbox.square_count", 1000, "How many squares the scratch example adds up"};
    CVar<i32> steps{"sandbox.steps", 0, "Fixed steps to run before quitting; 0 runs until the window closes"};

    Action jump{"jump", "Logged when pressed and released"};
    Action pause{"pause", "Toggles time.paused"};
    Action quit{"quit_game", "Ends the sandbox"};

    void register_cvars(CVarRegistry& registry) override {
        registry.add(square_count);
        registry.add(steps);
    }

    // Default bindings in code; sandbox.cfg adds to them.
    void register_actions(app::ActionMap& actions) override {
        actions.add(jump);
        actions.add(pause);
        actions.add(quit);
        actions.bind("jump", platform::InputCode::key(platform::Key::Space));
        actions.bind("jump", platform::InputCode::mouse(platform::MouseButton::Left));
        actions.bind("pause", platform::InputCode::key(platform::Key::P));
        actions.bind("quit_game", platform::InputCode::key(platform::Key::Escape));
    }

    bool init(app::Engine& engine) override {
        for (const Action* action : {&jump, &pause, &quit}) {
            char  text[128] = {};
            usize size      = 0;
            engine.actions().for_each_binding(action->id(), [&](platform::InputCode input) {
                const std::string_view name = platform::input_name(input);
                const std::string_view sep  = size == 0 ? "" : ", ";
                if (size + sep.size() + name.size() < sizeof(text)) {
                    std::memcpy(text + size, sep.data(), sep.size());
                    std::memcpy(text + size + sep.size(), name.data(), name.size());
                    size += sep.size() + name.size();
                }
            });
            AURORA_LOG_INFO("action {}: {}", action->name(), std::string_view(text, size));
        }
        return true;
    }

    void fixed_update(app::Engine& engine, const app::FrameTime& time) override {
        const i32 limit = steps.get();
        if (limit > 0 && time.step_index + 1 >= static_cast<u64>(limit)) {
            engine.request_quit();
        }
    }

    void frame_update(app::Engine& engine, const app::FrameTime& time) override {
        if (jump.pressed()) {
            AURORA_LOG_INFO("input: jump pressed");
        }
        if (jump.released()) {
            AURORA_LOG_INFO("input: jump released");
        }
        if (pause.pressed()) {
            const bool paused = engine.clock().paused();
            engine.cvars().execute(paused ? "time.paused 0" : "time.paused 1"); // applies at the next frame start
        }
        if (quit.pressed()) {
            engine.request_quit();
        }
        if (!engine.has_window()) {
            return;
        }
        const platform::InputState& input = engine.input();
        if (input.mouse_dx() != 0 || input.mouse_dy() != 0 || input.wheel() != 0.0f) {
            AURORA_LOG_TRACE("input: mouse {:+} {:+}, wheel {:+.2f}, cursor {} {}", input.mouse_dx(), input.mouse_dy(),
                             input.wheel(), input.cursor_x(), input.cursor_y());
        }
        for (const platform::WindowEvent& event : engine.window().events().read()) {
            switch (event.type) {
                case platform::WindowEventType::CloseRequested:
                    AURORA_LOG_INFO("window: close requested");
                    break;
                case platform::WindowEventType::Resized:
                    AURORA_LOG_INFO("window: resized to {}x{}{}", event.width, event.height,
                                    event.minimized ? " (minimized)" : "");
                    break;
                case platform::WindowEventType::DpiChanged:
                    AURORA_LOG_INFO("window: dpi changed to {} ({}%)", event.dpi, event.dpi * 100 / platform::default_dpi);
                    break;
                case platform::WindowEventType::FocusChanged:
                    AURORA_LOG_INFO("window: focus {}", event.focused ? "gained" : "lost");
                    break;
            }
        }
        // One line per second of real time, to watch the clock (try +time.scale 0.5 or time.paused 1).
        if (static_cast<u64>(time.real_time) != last_report_second_) {
            last_report_second_ = static_cast<u64>(time.real_time);
            AURORA_LOG_INFO("clock: {} frames, {} steps, {:.2f} s game time, {:.2f} s real time", time.frame_index + 1,
                            time.step_index, time.game_time, time.real_time);
        }
    }

    void shutdown(app::Engine& engine) override {
        const app::GameClock& clock = engine.clock();
        if (clock.step_count() > 0) {
            AURORA_LOG_INFO("sandbox: ran {} steps: {:.3f} s of game time", clock.step_count(), clock.game_time());
        }
    }

private:
    u64 last_report_second_ = 0;
};

} // namespace

int main(int argc, char** argv) {
    const u64 start_ticks = platform::ticks_now();
    logging::add_sink(counting_sink, &g_problems);

    SandboxGame game; // outlives the engine
    {
        app::Engine engine;
        const app::EngineConfig config{
            .argc        = argc,
            .argv        = argv,
            .config_file = "sandbox.cfg",
            .log_file    = arg_value(argc, argv, "--log", "sandbox.log"),
            .crash_dump  = arg_value(argc, argv, "--dump", "sandbox_crash.dmp"),
            .window      = has_arg(argc, argv, "--window"),
            .window_desc = {.title = "Aurora sandbox"},
        };
        if (!engine.init(config, game)) {
            memory::shutdown_report();
            return 1;
        }

        AURORA_LOG_TRACE("trace only appears in Debug mode: {} + {} = {}", 2, 3, 2 + 3);
        AURORA_LOG_INFO("u64 has {} bytes, usize has {} bytes", sizeof(u64), sizeof(usize));
        AURORA_LOG_WARN("this is an example warning");

        {
            Array<char> folder(MemoryTag::Platform);
            if (platform::executable_directory(folder)) {
                AURORA_LOG_INFO("executable folder: {}", std::string_view(folder.data(), folder.size()));
            }
        }

        if (has_arg(argc, argv, "--assert")) {
            const i32 index = 7;
            const i32 count = 4;
            AURORA_ASSERT(index < count, "index {} out of bounds [0, {})", index, count);
            AURORA_LOG_INFO("continuing after assert");
        }

        if (has_arg(argc, argv, "--fatal")) {
            AURORA_FATAL("unrecoverable error example (code {})", 42);
        }

        if (has_arg(argc, argv, "--crash")) {
            AURORA_LOG_INFO("writing through a null pointer");
            volatile i32* volatile null_pointer = nullptr;
            *null_pointer = 42;
        }

        const i32 count = game.square_count.get();
        if (count < 0) {
            AURORA_LOG_WARN("sandbox.square_count must not be negative, got {}", count);
        } else {
            ScratchScope s = scratch();
            u64* squares = s.arena().push_array<u64>(static_cast<usize>(count));
            u64 sum = 0;
            for (u64 i = 0; i < static_cast<u64>(count); ++i) {
                squares[i] = i * i;
                sum += squares[i];
            }
            AURORA_LOG_INFO("scratch: the first {} squares add up to {}", count, sum);
        }

        if (engine.has_window() || game.steps.get() > 0) {
            engine.run();
        }

        if (has_arg(argc, argv, "--leak")) {
            void* leak = AURORA_ALLOC(64, 16, MemoryTag::Debug);
            static_cast<void>(leak);
            AURORA_LOG_INFO("leaking 64 bytes on purpose");
        }
    } // ~Engine: the game's shutdown, then every module in reverse order

    const i32 warnings = g_problems.warnings.load();
    const i32 errors   = g_problems.errors.load();
    AURORA_LOG_INFO("end: {} warning(s), {} error(s) in {:.3f} ms", warnings, errors,
                    platform::ticks_to_seconds(platform::ticks_now() - start_ticks) * 1000.0);

    memory::shutdown_report();
    return 0;
}
