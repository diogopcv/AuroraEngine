#pragma once

#include <string_view>

namespace aurora::platform {

// Creates (or truncates) the log file and adds it as a log sink. The path follows read_file's rules
// (UTF-8, relative to the executable). Each message is written straight to the file with no buffer
// in the process, so everything logged before a crash is in the file. The file stays open until the
// process ends. Main thread, once; false (with a warning) if the file cannot be created.
[[nodiscard]] bool open_log_file(std::string_view path);

} // namespace aurora::platform
