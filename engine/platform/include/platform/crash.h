#pragma once

#include <string_view>

namespace aurora::platform {

// Installs the crash handler: an unhandled exception (access violation, breakpoint without a debugger...)
// or an AURORA_FATAL writes a minidump to `dump_path` (rules of read_file), logs one line to the log
// file and stderr, and ends the process. Main thread, once, before other threads start.
// False (with a warning) if the path is invalid or too long.
[[nodiscard]] bool install_crash_handler(std::string_view dump_path);

} // namespace aurora::platform
