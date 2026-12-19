#pragma once

#include "core/types.h"

namespace aurora::platform::win32 {

// Appends raw bytes to the open log file without taking its lock, for the crash handler.
// Does nothing when no log file is open.
void write_log_file_unlocked(const char* text, usize size);

} // namespace aurora::platform::win32
