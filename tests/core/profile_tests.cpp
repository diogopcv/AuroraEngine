#include "test/aurora_test.h"

#include "core/profile.h"

#include <string_view>
#include <thread>

using namespace aurora;

namespace {

i32 g_name_calls = 0;

[[maybe_unused]] std::string_view counted_name() { // unused when profiling is compiled out
    ++g_name_calls;
    return "dynamic.zone";
}

i32 instrumented_work(i32 n) {
    AURORA_PROFILE_ZONE("profile_tests.work");
    i32 sum = 0;
    for (i32 i = 0; i < n; ++i) {
        AURORA_PROFILE_ZONE("profile_tests.iteration");
        sum += i;
    }
    return sum;
}

void all_macros() {
    CHECK(instrumented_work(100) == 4950);
    {
        AURORA_PROFILE_ZONE_DYNAMIC(counted_name());
    }
    AURORA_PROFILE_FRAME();
    std::thread worker([] {
        AURORA_PROFILE_THREAD("profile_tests.worker");
        CHECK(instrumented_work(10) == 45);
    });
    worker.join();
}

} // namespace

TEST_SUITE("profile") {

TEST_CASE("profiling is compiled in Debug and Development only") {
    CHECK(AURORA_PROFILE == AURORA_DEVELOPMENT);
}

TEST_CASE("with the profiler stopped, every macro is safe and does nothing") {
    REQUIRE_FALSE(profiler::is_running());
    g_name_calls = 0;
    all_macros();
    CHECK(g_name_calls == 0); // a stopped profiler does not even build dynamic names
}

TEST_CASE("a started profiler runs the same code and stops cleanly") {
    // The only test that starts the client (about 200 ms of calibration and its threads).
    const bool started = profiler::start();
    CHECK(started == static_cast<bool>(AURORA_PROFILE));
    CHECK(profiler::is_running() == static_cast<bool>(AURORA_PROFILE));
    if (started) {
        bool again = true;
        CHECK_ASSERTS(again = profiler::start());
        if constexpr (AURORA_ASSERTS_ENABLED) {
            CHECK_FALSE(again);
        }
    }

    g_name_calls = 0;
    all_macros();
    CHECK(g_name_calls == (AURORA_PROFILE ? 1 : 0)); // evaluated once, like a function argument

    profiler::stop();
    CHECK_FALSE(profiler::is_running());
    all_macros(); // stopped again: safe
}

} // TEST_SUITE("profile")
