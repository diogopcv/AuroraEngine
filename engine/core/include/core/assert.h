#pragma once

#include "core/log.h"

#if defined(_MSC_VER)
    #define AURORA_DEBUG_BREAK() __debugbreak()
#elif defined(__clang__)
    #define AURORA_DEBUG_BREAK() __builtin_debugtrap()
#else
    #include <csignal>
    #define AURORA_DEBUG_BREAK() std::raise(SIGTRAP)
#endif

#if !defined(AURORA_ASSERTS_ENABLED)
    #define AURORA_ASSERTS_ENABLED AURORA_DEVELOPMENT
#endif

namespace aurora {

using AssertHandler = bool (*)(const char* expression, const char* file, i32 line, std::string_view message);

void set_assert_handler(AssertHandler handler);

// Called by AURORA_FATAL after the message is logged, before the process aborts; the platform's
// crash handler installs one that writes a minidump. It should not return; if it does, the process aborts.
using FatalHandler = void (*)();
void set_fatal_handler(FatalHandler handler); // main thread, before other threads start

namespace detail {

bool report_failure(const char* kind, const char* expression, const char* file, i32 line, std::string_view message);

[[noreturn]] void fatal_exit();

template <typename... Args>
bool report_failure_fmt(const char* kind, const char* expression, const char* file, i32 line, std::format_string<Args...> fmt, Args&&... args) {
    char buffer[logging::max_message_length];
    return report_failure(kind, expression, file, line, logging::detail::vformat_into(buffer, fmt.get(), std::make_format_args(args...)));
}

} // namespace detail
} // namespace aurora

#define AURORA_ASSERT(cond, ...)                                              \
    do {                                                                      \
        if constexpr (AURORA_ASSERTS_ENABLED) {                               \
            if (!(cond)) [[unlikely]] {                                       \
                if (::aurora::detail::report_failure_fmt(                     \
                        "ASSERT", #cond, __FILE__, __LINE__, "" __VA_ARGS__)) { \
                    AURORA_DEBUG_BREAK();                                     \
                }                                                             \
            }                                                                 \
        }                                                                     \
    } while (0)

#define AURORA_FATAL(...)                                                     \
    do {                                                                      \
        static_cast<void>(::aurora::detail::report_failure_fmt(               \
            "FATAL", nullptr, __FILE__, __LINE__, __VA_ARGS__));              \
        if constexpr (AURORA_ASSERTS_ENABLED) {                               \
            AURORA_DEBUG_BREAK();                                             \
        }                                                                     \
        ::aurora::detail::fatal_exit();                                       \
    } while (0)

#define AURORA_UNREACHABLE() AURORA_FATAL("Unreachable code was executed")
