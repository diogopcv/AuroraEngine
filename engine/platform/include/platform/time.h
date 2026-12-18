#pragma once

#include "core/types.h"

// Raw time from the high-resolution counter (QueryPerformanceCounter). Monotonic, any thread.
// Game time, scale and pause live in the engine's game clock, not here.
namespace aurora::platform {

u64 ticks_now();
u64 ticks_per_second(); // fixed at boot

f64 ticks_to_seconds(u64 ticks);

} // namespace aurora::platform
