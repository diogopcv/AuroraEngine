#include "test/aurora_test.h"

#include "app/game_clock.h"

using namespace aurora;
using app::GameClock;

namespace {

constexpr f64 dt = GameClock::default_fixed_dt;

// Runs one frame and returns how many steps it produced.
u64 frame(GameClock& clock, f64 real_seconds) {
    clock.begin_frame(real_seconds);
    u64 steps = 0;
    while (clock.next_step()) {
        ++steps;
    }
    return steps;
}

} // namespace

TEST_SUITE("game_clock") {

TEST_CASE("frames at the step rate give one step each, and game time is steps times dt") {
    GameClock clock;
    for (i32 i = 0; i < 600; ++i) {
        REQUIRE(frame(clock, dt) == 1);
    }
    CHECK(clock.step_count() == 600);
    CHECK(clock.game_time() == 600 * dt);
    CHECK(clock.game_time() == doctest::Approx(10.0));
    CHECK(clock.real_time() == doctest::Approx(10.0));
    CHECK(clock.frame_count() == 600);
}

TEST_CASE("faster frames accumulate; slower frames run several steps") {
    GameClock clock;
    CHECK(frame(clock, dt / 2) == 0); // 120 Hz display
    CHECK(clock.alpha() == doctest::Approx(0.5f));
    CHECK(frame(clock, dt / 2) == 1);
    CHECK(clock.alpha() == doctest::Approx(0.0f));
    CHECK(frame(clock, 3 * dt) == 3); // 20 Hz
}

TEST_CASE("the step count matches accumulated game time at any frame rate, within one step") {
    GameClock clock;
    const f64 frames[] = {0.007, 0.013, 0.021, 0.0167, 0.004, 0.033};
    f64       expected = 0.0;
    for (i32 i = 0; i < 1000; ++i) {
        const f64 real = frames[i % 6];
        frame(clock, real);
        expected += real;
        REQUIRE(clock.game_time() <= expected + 1e-9);
        REQUIRE(clock.game_time() > expected - dt);
    }
}

TEST_CASE("the time scale changes game time, not real time") {
    GameClock clock;
    clock.set_scale(0.5);
    for (i32 i = 0; i < 120; ++i) {
        frame(clock, dt);
    }
    CHECK(clock.step_count() == 60);
    CHECK(clock.game_time() == doctest::Approx(1.0));
    CHECK(clock.real_time() == doctest::Approx(2.0));

    clock.set_scale(4.0);
    CHECK(frame(clock, dt) == 4);

    clock.set_scale(-1.0); // counts as 0
    CHECK(clock.scale() == 0.0);
    CHECK(frame(clock, dt) == 0);
}

TEST_CASE("pausing stops game time and keeps the leftover") {
    GameClock clock;
    frame(clock, dt * 1.5);
    const f32 alpha = clock.alpha();
    const u64 steps = clock.step_count();

    clock.set_paused(true);
    for (i32 i = 0; i < 100; ++i) {
        CHECK(frame(clock, dt) == 0);
    }
    CHECK(clock.step_count() == steps);
    CHECK(clock.alpha() == alpha);
    CHECK(clock.real_time() == doctest::Approx(dt * 101.5));

    clock.set_paused(false);
    CHECK(frame(clock, dt / 2) == 1); // the leftover half step completes
}

TEST_CASE("a long frame is clamped, so the game never runs more than a quarter second of steps") {
    GameClock clock;
    CHECK(frame(clock, 5.0) == 15); // 0.25 s at 60 Hz
    CHECK(clock.real_time() == doctest::Approx(5.0));
    CHECK(frame(clock, -1.0) == 0); // garbage counts as an empty frame
}

TEST_CASE("alpha stays below 1 just short of a step, where f32 rounding would reach it") {
    GameClock clock;
    clock.begin_frame(dt * (1.0 - 1e-9)); // as an f32 ratio this rounds to exactly 1.0f
    CHECK_FALSE(clock.next_step());
    CHECK(clock.alpha() < 1.0f);
    CHECK(clock.alpha() > 0.999f);
    CHECK(clock.frame_time().alpha < 1.0f);
}

TEST_CASE("alpha stays below 1 when a frame stops before its steps are done") {
    GameClock clock;
    clock.begin_frame(dt * 3.5);
    REQUIRE(clock.next_step()); // the game quits after one step; two and a half are left
    CHECK(clock.alpha() < 1.0f);
    CHECK(clock.frame_time().alpha < 1.0f);
}

TEST_CASE("step and frame times describe the current step and the frame") {
    GameClock clock;
    clock.begin_frame(dt * 2.25);
    REQUIRE(clock.next_step());
    const app::FrameTime first = clock.step_time();
    CHECK(first.step_index == 0);
    CHECK(first.game_time == 0.0);
    CHECK(first.fixed_dt == dt);
    CHECK(first.frame_index == 0);
    REQUIRE(clock.next_step());
    CHECK(clock.step_time().step_index == 1);
    CHECK(clock.step_time().game_time == dt);
    CHECK_FALSE(clock.next_step());

    const app::FrameTime frame_time = clock.frame_time();
    CHECK(frame_time.step_index == 2);
    CHECK(frame_time.game_time == 2 * dt);
    CHECK(frame_time.alpha == doctest::Approx(0.25f));
    CHECK(frame_time.real_dt == doctest::Approx(dt * 2.25));
}

} // TEST_SUITE("game_clock")
