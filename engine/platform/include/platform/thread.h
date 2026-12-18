#pragma once

#include <string_view>

namespace aurora::platform {

// Names the calling thread for the debugger and crash dumps (UTF-8).
void set_current_thread_name(std::string_view name);

} // namespace aurora::platform
