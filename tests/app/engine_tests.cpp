#include "test/aurora_test.h"

#include "app/engine.h"

#include "core/memory/heap.h"
#include "core/profile.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

using namespace aurora;

namespace {

app::EngineConfig headless() {
    app::EngineConfig config;
    config.config_file = "";
    config.log_file    = "";
    config.crash_dump  = "";
    config.window      = false;
    return config;
}

// Quits after a number of fixed steps and records what the engine called.
struct CountingGame final : app::Game {
    u64 quit_after = 10;
    u64 registered = 0, inits = 0, steps = 0, frames = 0, shutdowns = 0;
    f64 last_step_time = -1.0;
    bool steps_in_order = true;
    bool init_result = true;
    CVar<i32> answer{"test.answer", 0, "A game cvar"};

    void register_cvars(CVarRegistry& registry) override {
        ++registered;
        registry.add(answer);
    }
    bool init(app::Engine&) override {
        ++inits;
        return init_result;
    }
    void fixed_update(app::Engine& engine, const app::FrameTime& time) override {
        steps_in_order = steps_in_order && time.step_index == steps && time.game_time == static_cast<f64>(steps) * time.fixed_dt;
        last_step_time = time.game_time;
        if (++steps == quit_after) {
            engine.request_quit();
        }
    }
    void frame_update(app::Engine&, const app::FrameTime& time) override {
        ++frames;
        CHECK(time.alpha >= 0.0f);
        CHECK(time.alpha < 1.0f);
    }
    void shutdown(app::Engine&) override { ++shutdowns; }
};

std::string to_utf8(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return std::string(reinterpret_cast<const char*>(text.data()), text.size());
}

} // namespace

TEST_SUITE("engine") {

TEST_CASE("a headless engine runs the game's steps until it quits, then shuts the game down once") {
    CountingGame game;
    {
        app::Engine engine;
        REQUIRE(engine.init(headless(), game));
        CHECK(game.registered == 1);
        CHECK(game.inits == 1);
        engine.run();
        CHECK(game.steps == 10);
        CHECK(engine.clock().step_count() == 10);
        CHECK(engine.clock().game_time() == 10 * engine.clock().fixed_dt());
        CHECK(game.steps_in_order);
        CHECK(game.frames >= 1);
        CHECK(game.shutdowns == 0);
    }
    CHECK(game.shutdowns == 1);
}

TEST_CASE("a game that fails to initialize fails init and is not shut down") {
    CountingGame game;
    game.init_result = false;
    {
        app::Engine engine;
        CHECK_FALSE(engine.init(headless(), game));
    }
    CHECK(game.shutdowns == 0);
}

TEST_CASE("cvars come from the configuration file, and the command line wins") {
    const std::filesystem::path cfg = std::filesystem::temp_directory_path() / "aurora_engine_test.cfg";
    {
        std::ofstream file(cfg, std::ios::binary);
        file << "# engine test\ntime.scale 4\ntest.answer 41\n";
    }
    const std::string cfg_path = to_utf8(cfg);
    const char* const argv[]   = {"engine_tests", "+test.answer", "42"};

    CountingGame game;
    game.quit_after = 1;
    app::EngineConfig config = headless();
    config.config_file       = cfg_path;
    config.argc              = 3;
    config.argv              = argv;
    {
        app::Engine engine;
        REQUIRE(engine.init(config, game));
        CHECK(game.answer.get() == 42);
        engine.run();
        CHECK(engine.clock().scale() == doctest::Approx(4.0));
    }
    std::error_code ignored;
    std::filesystem::remove(cfg, ignored);
}

TEST_CASE("the quit command ends the loop") {
    struct QuitByCommand final : app::Game {
        u64 frames = 0;
        void frame_update(app::Engine& engine, const app::FrameTime&) override {
            if (++frames == 3) {
                engine.cvars().execute("quit");
            }
        }
    } game;
    app::Engine engine;
    REQUIRE(engine.init(headless(), game));
    engine.run();
    CHECK(game.frames == 4); // the command runs at the next frame start; that frame still completes
}

TEST_CASE("a paused engine runs frames but no steps") {
    struct PausedGame final : app::Game {
        u64 steps = 0, frames = 0;
        void fixed_update(app::Engine&, const app::FrameTime&) override { ++steps; }
        void frame_update(app::Engine& engine, const app::FrameTime&) override {
            if (++frames == 50) {
                engine.request_quit();
            }
        }
    } game;
    const char* const argv[] = {"engine_tests", "+time.paused", "1"};
    app::EngineConfig config = headless();
    config.argc              = 3;
    config.argv              = argv;
    app::Engine engine;
    REQUIRE(engine.init(config, game));
    engine.run();
    CHECK(game.frames == 50);
    CHECK(game.steps == 0);
    CHECK(engine.clock().game_time() == 0.0);
}

TEST_CASE("the engine frees everything it allocated") {
    const auto before = heap::stats(MemoryTag::App).live_blocks;
    {
        CountingGame game;
        app::Engine  engine;
        REQUIRE(engine.init(headless(), game));
        engine.cvars().execute("time.scale 2");
        engine.run();
    }
    CHECK(heap::stats(MemoryTag::App).live_blocks == before);
}

TEST_CASE("profiler.enabled starts the profiler for the engine's lifetime") {
    CountingGame game;
    game.quit_after          = 3;
    const char* const argv[] = {"engine_tests", "+profiler.enabled", "1"};
    app::EngineConfig config = headless();
    config.argc              = 3;
    config.argv              = argv;
    {
        app::Engine engine;
        REQUIRE(engine.init(config, game));
        CHECK(engine.profiler_running() == static_cast<bool>(AURORA_PROFILE));
        CHECK(profiler::is_running() == static_cast<bool>(AURORA_PROFILE));
        engine.run(); // zones and frame marks with the profiler running
    }
    CHECK_FALSE(profiler::is_running());
}

TEST_CASE("without profiler.enabled the profiler stays stopped") {
    CountingGame game;
    app::Engine  engine;
    REQUIRE(engine.init(headless(), game));
    CHECK_FALSE(engine.profiler_running());
    CHECK_FALSE(profiler::is_running());
}

TEST_CASE("init runs once") {
    CountingGame game;
    app::Engine  engine;
    REQUIRE(engine.init(headless(), game));
    bool again = true;
    CHECK_ASSERTS(again = engine.init(headless(), game));
    if constexpr (AURORA_ASSERTS_ENABLED) {
        CHECK_FALSE(again);
    }
}

} // TEST_SUITE("engine")
