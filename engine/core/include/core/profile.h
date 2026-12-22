#pragma once

#include "core/types.h"

// Profiling instrumentation over the Tracy client. With AURORA_PROFILE (default: AURORA_DEVELOPMENT,
// so Debug and Development) the client is linked but stays stopped until profiler::start() (the
// engine calls it when the cvar profiler.enabled is set); while stopped, every macro is a check and
// does nothing else. Without AURORA_PROFILE (Shipping) the macros expand to nothing and their
// arguments are not evaluated. Engine code uses only these macros and functions, never Tracy directly.
//
//   AURORA_PROFILE_FRAME();                  once per frame, at its end
//   AURORA_PROFILE_ZONE("physics.step");     times the rest of the enclosing scope; a literal
//   AURORA_PROFILE_ZONE_DYNAMIC(name);       the same with a runtime name (std::string_view)
//   AURORA_PROFILE_THREAD("render");         names the calling thread in the profiler
//
// One zone per scope: open a block for a second one. Any thread.
#if !defined(AURORA_PROFILE)
    #define AURORA_PROFILE AURORA_DEVELOPMENT
#endif

namespace aurora::profiler {

// Starts the client: it calibrates its clock (about 200 ms), starts its threads and waits for a
// viewer on localhost. Main thread, once, before other engine threads start, so they can be named.
// False when profiling is compiled out.
bool start();
// Stops the client. Main thread, after every other thread that uses the macros has finished.
void stop();
bool is_running();

} // namespace aurora::profiler

#if AURORA_PROFILE
    #include <tracy/Tracy.hpp>

    #include <string_view>

    #define AURORA_PROFILE_FRAME() \
        do {                       \
            if (TracyIsStarted) {  \
                FrameMark;         \
            }                      \
        } while (0)
    // One variable per line, so nested scopes do not shadow each other (-Wshadow).
    #define AURORA_PROFILE_ZONE_VAR TracyConcat(aurora_profile_zone_, TracyLine)
    // Inactive while stopped: the zone does not touch the client (its constructor short-circuits).
    #define AURORA_PROFILE_ZONE(name) ZoneNamedN(AURORA_PROFILE_ZONE_VAR, name, TracyIsStarted)
    #define AURORA_PROFILE_ZONE_DYNAMIC(name)                                                         \
        ZoneNamed(AURORA_PROFILE_ZONE_VAR, TracyIsStarted);                                           \
        do {                                                                                          \
            if (TracyIsStarted) {                                                                     \
                const ::std::string_view aurora_profile_zone_name_ = (name);                          \
                AURORA_PROFILE_ZONE_VAR.Name(aurora_profile_zone_name_.data(), aurora_profile_zone_name_.size()); \
            }                                                                                         \
        } while (0)
    #define AURORA_PROFILE_THREAD(name)          \
        do {                                     \
            if (TracyIsStarted) {                \
                ::tracy::SetThreadName(name);    \
            }                                    \
        } while (0)
#else
    #define AURORA_PROFILE_FRAME()            static_cast<void>(0)
    #define AURORA_PROFILE_ZONE(name)         static_cast<void>(0)
    #define AURORA_PROFILE_ZONE_DYNAMIC(name) static_cast<void>(0)
    #define AURORA_PROFILE_THREAD(name)       static_cast<void>(0)
#endif
