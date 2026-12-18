#include "platform/time.h"

#include "win32/win32.h"

namespace aurora::platform {

u64 ticks_now() {
    LARGE_INTEGER counter;
    QueryPerformanceCounter(&counter); // never fails on Windows XP and later
    return static_cast<u64>(counter.QuadPart);
}

u64 ticks_per_second() {
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    return static_cast<u64>(frequency.QuadPart);
}

f64 ticks_to_seconds(u64 ticks) {
    return static_cast<f64>(ticks) / static_cast<f64>(ticks_per_second());
}

} // namespace aurora::platform
