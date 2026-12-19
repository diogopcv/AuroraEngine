#include "platform/log_file.h"

#include "win32/log_file_internal.h"
#include "win32/utf16.h"
#include "win32/win32.h"

#include "core/assert.h"
#include "core/log.h"

#include <atomic>
#include <format>

namespace aurora::platform {

namespace {

// Process-lifetime state: sinks must outlive every thread that logs, so this is not an engine member.
// The sink sees the handle through the sink list's release/acquire; the atomic is for the crash path,
// which reads it without going through that list.
constinit std::atomic<HANDLE> g_file{nullptr};
constinit SRWLOCK             g_lock = SRWLOCK_INIT;

const char* file_name(const char* path) {
    const char* name = path;
    for (const char* p = path; *p != '\0'; ++p) {
        if (*p == '/' || *p == '\\') {
            name = p + 1;
        }
    }
    return name;
}

void write_all(HANDLE file, const char* text, usize size) {
    while (size > 0) {
        DWORD written = 0;
        if (!WriteFile(file, text, static_cast<DWORD>(size), &written, nullptr) || written == 0) {
            return; // a sink must not log; a full disk loses the line
        }
        text += written;
        size -= written;
    }
}

// Longest text around a message: "[LEVEL] ", "  (", the file name, ":", the line, ")" and "\r\n".
constexpr usize line_overhead = 256;

void log_file_sink(const LogMessage& message, void* /*user_data*/) {
    char buffer[logging::max_message_length + line_overhead];
    const auto result =
        message.level >= LogLevel::Warn
            ? std::format_to_n(buffer, sizeof(buffer), "[{:<5}] {}  ({}:{})\r\n", logging::level_name(message.level),
                               message.text, file_name(message.file), message.line)
            : std::format_to_n(buffer, sizeof(buffer), "[{:<5}] {}\r\n", logging::level_name(message.level), message.text);
    usize size = static_cast<usize>(result.size);
    if (result.size >= static_cast<std::ptrdiff_t>(sizeof(buffer))) {
        size                       = sizeof(buffer); // truncated: keep the line ending
        buffer[sizeof(buffer) - 2] = '\r';
        buffer[sizeof(buffer) - 1] = '\n';
    }

    const HANDLE file = g_file.load(std::memory_order_relaxed); // ordered by the sink list
    AcquireSRWLockExclusive(&g_lock); // keeps lines from different threads whole
    write_all(file, buffer, size);
    ReleaseSRWLockExclusive(&g_lock);
}

} // namespace

bool open_log_file(std::string_view path) {
    const bool already_open = g_file.load(std::memory_order_relaxed) != nullptr; // main thread only
    AURORA_ASSERT(!already_open, "the log file is already open");
    if (already_open) {
        return false;
    }

    HANDLE file = INVALID_HANDLE_VALUE;
    {
        Array<wchar_t> native(MemoryTag::Platform);
        if (!win32::to_native_path(path, native)) {
            AURORA_LOG_WARN("log file path \"{}\" is not valid UTF-8", path);
            return false;
        }
        // Readers may open it while the engine runs; nobody else may write.
        file = CreateFileW(native.data(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    }
    if (file == INVALID_HANDLE_VALUE) {
        AURORA_LOG_WARN("could not create the log file \"{}\": error {}", path, GetLastError());
        return false;
    }

    g_file.store(file, std::memory_order_release);
    logging::add_sink(log_file_sink);
    return true;
}

namespace win32 {

void write_log_file_unlocked(const char* text, usize size) {
    const HANDLE file = g_file.load(std::memory_order_acquire);
    if (file != nullptr) {
        write_all(file, text, size);
    }
}

} // namespace win32
} // namespace aurora::platform
