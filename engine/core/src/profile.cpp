#include "core/profile.h"

#include "core/assert.h"

namespace aurora::profiler {

#if AURORA_PROFILE

bool start() {
    AURORA_ASSERT(!TracyIsStarted, "the profiler is already running");
    if (TracyIsStarted) {
        return false;
    }
    ::tracy::StartupProfiler();
    return true;
}

void stop() {
    if (TracyIsStarted) {
        ::tracy::ShutdownProfiler();
    }
}

bool is_running() {
    return TracyIsStarted;
}

#else

bool start() {
    return false;
}
void stop() {}
bool is_running() {
    return false;
}

#endif

} // namespace aurora::profiler
