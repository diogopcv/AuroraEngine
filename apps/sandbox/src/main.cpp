#include "core/assert.h"
#include "core/containers/array.h"
#include "core/cvar.h"
#include "core/log.h"
#include "core/memory/arena.h"
#include "core/memory/heap.h"
#include "core/memory/memory_report.h"
#include "core/types.h"
#include "platform/crash.h"
#include "platform/file.h"
#include "platform/log_file.h"
#include "platform/time.h"
#include "platform/window.h"

#include <atomic>
#include <cstring>
#include <string_view>

using namespace aurora;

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

// The sandbox's cvars, members of their owner as in every module.
struct SandboxCVars {
    CVar<i32> square_count{"sandbox.square_count", 1000, "How many squares the scratch example adds up"};

    void register_cvars(CVarRegistry& registry) { registry.add(square_count); }
};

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

// Opens a window and logs its events until it is closed. The engine loop replaces this in 2.5.
void run_window() {
    platform::Window window;
    if (!window.create({.title = "Aurora sandbox"})) {
        return;
    }
    AURORA_LOG_INFO("window: {}x{} pixels at {} dpi", window.width(), window.height(), window.dpi());

    bool open = true;
    while (open) {
        window.wait_for_messages();
        window.pump_messages();
        window.events().swap();
        for (const platform::WindowEvent& event : window.events().read()) {
            switch (event.type) {
                case platform::WindowEventType::CloseRequested:
                    AURORA_LOG_INFO("window: close requested");
                    open = false;
                    break;
                case platform::WindowEventType::Resized:
                    AURORA_LOG_INFO("window: resized to {}x{}{}", event.width, event.height,
                                    event.minimized ? " (minimized)" : "");
                    break;
                case platform::WindowEventType::DpiChanged:
                    AURORA_LOG_INFO("window: dpi changed to {} ({}%)", event.dpi, event.dpi * 100 / 96);
                    break;
                case platform::WindowEventType::FocusChanged:
                    AURORA_LOG_INFO("window: focus {}", event.focused ? "gained" : "lost");
                    break;
            }
        }
    }
}

} // namespace

int main(int argc, char** argv) {
    const u64 start_ticks = platform::ticks_now();
    logging::add_sink(counting_sink, &g_problems);
    // Next to the executable; app::Engine will do this in its init (step 2).
    static_cast<void>(platform::open_log_file(arg_value(argc, argv, "--log", "sandbox.log")));
    static_cast<void>(platform::install_crash_handler(arg_value(argc, argv, "--dump", "sandbox_crash.dmp")));

    AURORA_LOG_INFO("sandbox initiated ({})", AURORA_DEBUG ? "Debug" : AURORA_DEVELOPMENT ? "Development" : "Shipping");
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

    if (has_arg(argc, argv, "--window")) {
        run_window();
    }

    if (has_arg(argc, argv, "--crash")) {
        AURORA_LOG_INFO("writing through a null pointer");
        volatile i32* volatile null_pointer = nullptr;
        *null_pointer = 42;
    }

    {
        // Startup order of app::Engine (step 2): pending values, registration, unknown-name report.
        CVarRegistry cvars(MemoryTag::Core);
        cvars.set_pending_from_command_line(argc, argv);
        SandboxCVars sandbox_cvars;
        sandbox_cvars.register_cvars(cvars);
        cvars.report_unknown_pending();
        cvars.apply_queued(); // frame start

        const i32 count = sandbox_cvars.square_count.get();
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
    }

    if (has_arg(argc, argv, "--leak")) {
        void* leak = AURORA_ALLOC(64, 16, MemoryTag::Debug);
        static_cast<void>(leak);
        AURORA_LOG_INFO("leaking 64 bytes on purpose");
    }

    const i32 warnings = g_problems.warnings.load();
    const i32 errors   = g_problems.errors.load();
    AURORA_LOG_INFO("end: {} warning(s), {} error(s) in {:.3f} ms", warnings, errors,
                    platform::ticks_to_seconds(platform::ticks_now() - start_ticks) * 1000.0);

    memory::shutdown_report();
    return 0;
}
