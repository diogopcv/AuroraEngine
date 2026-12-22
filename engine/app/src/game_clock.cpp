#include "app/game_clock.h"

#include "core/assert.h"

namespace aurora::app {

GameClock::GameClock(f64 fixed_dt) : fixed_dt_(fixed_dt) {
    AURORA_ASSERT(fixed_dt > 0.0, "the fixed step must be positive, got {}", fixed_dt);
    if (!(fixed_dt_ > 0.0)) {
        fixed_dt_ = default_fixed_dt;
    }
}

void GameClock::set_scale(f64 scale) {
    scale_ = scale > 0.0 ? scale : 0.0;
}

void GameClock::set_paused(bool paused) {
    paused_ = paused;
}

void GameClock::begin_frame(f64 real_seconds) {
    if (!(real_seconds > 0.0)) {
        real_seconds = 0.0; // a counter read twice in the same tick, or garbage
    }
    ++frames_;
    real_time_ += real_seconds;
    real_dt_ = real_seconds;
    if (!paused_) {
        accumulator_ += (real_seconds < max_frame_seconds ? real_seconds : max_frame_seconds) * scale_;
    }
}

bool GameClock::next_step() {
    if (accumulator_ < fixed_dt_) {
        return false;
    }
    accumulator_ -= fixed_dt_;
    ++steps_;
    return true;
}

f32 GameClock::alpha() const {
    // Rounding to f32 reaches 1.0f within 2^-25 (about 3e-8) below a whole step, and a frame stopped by a
    // quit can leave a whole step or more: either way the contract is [0, 1).
    constexpr f32 below_one = 0x1.fffffep-1f; // the largest f32 below 1
    const f32     a         = static_cast<f32>(accumulator_ / fixed_dt_);
    return a < 1.0f ? a : below_one;
}

FrameTime GameClock::step_time() const {
    AURORA_ASSERT(steps_ > 0, "step_time is for inside the next_step loop");
    const u64 index = steps_ > 0 ? steps_ - 1 : 0;
    return {
        .fixed_dt    = fixed_dt_,
        .game_time   = static_cast<f64>(index) * fixed_dt_,
        .real_time   = real_time_,
        .real_dt     = real_dt_,
        .frame_index = frames_ > 0 ? frames_ - 1 : 0,
        .step_index  = index,
        .alpha       = 0.0f,
    };
}

FrameTime GameClock::frame_time() const {
    return {
        .fixed_dt    = fixed_dt_,
        .game_time   = game_time(),
        .real_time   = real_time_,
        .real_dt     = real_dt_,
        .frame_index = frames_ > 0 ? frames_ - 1 : 0,
        .step_index  = steps_,
        .alpha       = alpha(),
    };
}

} // namespace aurora::app
