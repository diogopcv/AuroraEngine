#pragma once

#include <string_view>

namespace aurora::platform {

// Names the calling thread for the debugger, crash dumps and the profiler (UTF-8; the profiler
// keeps the first 63 bytes).
void set_current_thread_name(std::string_view name);

} // namespace aurora::platform
