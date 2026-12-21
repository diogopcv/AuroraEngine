#pragma once

#include "core/types.h"

namespace aurora::app {

// What a system knows about time. Passed by parameter; there is no global clock.
struct FrameTime {
    f64 fixed_dt    = 0.0; // game seconds per fixed step
    f64 game_time   = 0.0; // game seconds: in fixed_update, at the start of this step; in frame_update, after all steps
    f64 real_time   = 0.0; // real seconds since the clock started, pauses and scale included
    f64 real_dt     = 0.0; // real seconds of this frame, before clamping
    u64 frame_index = 0;   // 0 for the first frame
    u64 step_index  = 0;   // in fixed_update, this step (0 for the first); in frame_update, steps completed
    f32 alpha       = 0.0f; // in frame_update, the fraction of a step left over, in [0, 1): for interpolation
};

// Turns real frame time into fixed steps of game time. Game time advances only by whole steps, so
// game_time is always step_count * fixed_dt. Pure: the engine feeds it real time; tests feed it numbers.
//
//   clock.begin_frame(real_seconds);
//   while (clock.next_step()) { fixed_update(clock.step_time()); }
//   frame_update(clock.frame_time());
class GameClock {
public:
    static constexpr f64 default_fixed_dt  = 1.0 / 60.0;
    static constexpr f64 max_frame_seconds = 0.25; // a longer frame (breakpoint, loading) counts as this

    explicit GameClock(f64 fixed_dt = default_fixed_dt);

    void set_scale(f64 scale); // negative values count as 0
    void set_paused(bool paused);

    // Adds a frame: real time always; game time, clamped to max_frame_seconds and scaled, unless paused.
    void begin_frame(f64 real_seconds);

    // True if a whole step is due; consumes it. Stopping early keeps the rest for the next frame.
    [[nodiscard]] bool next_step();

    FrameTime step_time() const;  // for the step next_step just consumed
    FrameTime frame_time() const; // after the steps of this frame

    f64  fixed_dt() const { return fixed_dt_; }
    f64  game_time() const { return static_cast<f64>(steps_) * fixed_dt_; }
    f64  real_time() const { return real_time_; }
    u64  step_count() const { return steps_; }
    u64  frame_count() const { return frames_; }
    f32  alpha() const { return static_cast<f32>(accumulator_ / fixed_dt_); }
    f64  scale() const { return scale_; }
    bool paused() const { return paused_; }

private:
    f64  fixed_dt_;
    f64  accumulator_ = 0.0;
    f64  real_time_   = 0.0;
    f64  real_dt_     = 0.0;
    f64  scale_       = 1.0;
    u64  steps_       = 0;
    u64  frames_      = 0;
    bool paused_      = false;
};

} // namespace aurora::app
