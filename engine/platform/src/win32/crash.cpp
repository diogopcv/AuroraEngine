#include "platform/crash.h"

#include "win32/log_file_internal.h"
#include "win32/utf16.h"
#include "win32/win32.h"

#include "core/assert.h"
#include "core/log.h"

#include <dbghelp.h>

#include <atomic>
#include <charconv>
#include <cstring>

namespace aurora::platform {

namespace {

// Everything the crash path needs is prepared at install time: after a crash the heap may be corrupt,
// so the handler allocates nothing, takes no lock it could already hold, and uses no C runtime stdio.
constexpr usize max_path_units = 1024;

constinit wchar_t           g_dump_path[max_path_units] = {};
constinit char              g_dump_path_utf8[max_path_units] = {};
constinit std::atomic<bool> g_installed{false};
constinit std::atomic<bool> g_crashing{false};

constexpr DWORD fatal_exception_code = 0xE0A0'F001; // AURORA_FATAL, raised by no one: only reported

// Longest text around the dump path: "[FATAL] crash: unhandled exception ", the code and address in hex,
// "could not write the minidump " and "\r\n" add up to about 108 bytes. The line lives on the stack of
// the crash path, which may be a stack overflow, so it stays small.
constexpr usize crash_line_fixed = 128;

struct Line {
    char  text[max_path_units + crash_line_fixed];
    usize size = 0;

    void add(std::string_view s) {
        const usize n = s.size() < sizeof(text) - size ? s.size() : sizeof(text) - size;
        std::memcpy(text + size, s.data(), n);
        size += n;
    }
    void add_hex(u64 value) {
        add("0x");
        const auto result = std::to_chars(text + size, text + sizeof(text), value, 16);
        size = static_cast<usize>(result.ptr - text);
    }
};

void write_line(const Line& line) {
    win32::write_log_file_unlocked(line.text, line.size);
    DWORD written = 0;
    WriteFile(GetStdHandle(STD_ERROR_HANDLE), line.text, static_cast<DWORD>(line.size), &written, nullptr);
}

bool write_dump(EXCEPTION_POINTERS* exception) {
    const HANDLE file = CreateFileW(g_dump_path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    MINIDUMP_EXCEPTION_INFORMATION info{};
    info.ThreadId          = GetCurrentThreadId();
    info.ExceptionPointers = exception;
    info.ClientPointers    = FALSE;

    const auto type = static_cast<MINIDUMP_TYPE>(MiniDumpWithThreadInfo | MiniDumpWithIndirectlyReferencedMemory);
    const BOOL ok   = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, type, &info, nullptr, nullptr);
    CloseHandle(file);
    return ok != FALSE;
}

void handle_crash(EXCEPTION_POINTERS* exception) {
    if (g_crashing.exchange(true, std::memory_order_acq_rel)) {
        Sleep(INFINITE); // another thread is already writing the dump; the process ends with it
    }

    const EXCEPTION_RECORD& record = *exception->ExceptionRecord;
    Line line;
    if (record.ExceptionCode == fatal_exception_code) {
        line.add("[FATAL] crash: fatal error; ");
    } else {
        line.add("[FATAL] crash: unhandled exception ");
        line.add_hex(record.ExceptionCode);
        line.add(" at ");
        line.add_hex(reinterpret_cast<uptr>(record.ExceptionAddress));
        line.add("; ");
    }
    const bool written = write_dump(exception);
    line.add(written ? "minidump written to " : "could not write the minidump ");
    line.add(g_dump_path_utf8);
    line.add("\r\n");
    write_line(line);
}

LONG WINAPI unhandled_exception_filter(EXCEPTION_POINTERS* exception) {
    handle_crash(exception);
    return EXCEPTION_EXECUTE_HANDLER; // ends the process with the exception code
}

// AURORA_FATAL has no exception: build one from the current context so the dump shows this stack.
void fatal_handler() {
    CONTEXT context{};
    RtlCaptureContext(&context);
    EXCEPTION_RECORD record{};
    record.ExceptionCode    = fatal_exception_code;
    record.ExceptionAddress = reinterpret_cast<void*>(context.Rip);
    EXCEPTION_POINTERS pointers{&record, &context};
    handle_crash(&pointers);
    TerminateProcess(GetCurrentProcess(), 3); // the exit code of abort()
}

} // namespace

bool install_crash_handler(std::string_view dump_path) {
    const bool already_installed = g_installed.load(std::memory_order_relaxed); // main thread only
    AURORA_ASSERT(!already_installed, "the crash handler is already installed");
    if (already_installed) {
        return false;
    }

    Array<wchar_t> native(MemoryTag::Platform);
    if (!win32::to_native_path(dump_path, native)) {
        AURORA_LOG_WARN("minidump path \"{}\" is not valid UTF-8", dump_path);
        return false;
    }
    if (native.size() > max_path_units || dump_path.size() >= max_path_units) {
        AURORA_LOG_WARN("minidump path \"{}\" is longer than {} characters", dump_path, max_path_units - 1);
        return false;
    }
    std::memcpy(g_dump_path, native.data(), native.size() * sizeof(wchar_t)); // includes the terminator
    std::memcpy(g_dump_path_utf8, dump_path.data(), dump_path.size());
    g_dump_path_utf8[dump_path.size()] = '\0';

    SetUnhandledExceptionFilter(unhandled_exception_filter);
    set_fatal_handler(fatal_handler);
    g_installed.store(true, std::memory_order_relaxed);
    return true;
}

} // namespace aurora::platform
