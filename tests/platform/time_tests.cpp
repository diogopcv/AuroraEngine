#include "test/aurora_test.h"

#include "platform/time.h"

#include <chrono>
#include <thread>

using namespace aurora;

TEST_SUITE("time") {

TEST_CASE("the counter runs at a fixed positive frequency") {
    CHECK(platform::ticks_per_second() > 0);
    CHECK(platform::ticks_per_second() == platform::ticks_per_second());
}

TEST_CASE("the counter never goes backwards") {
    u64 previous = platform::ticks_now();
    for (i32 i = 0; i < 100'000; ++i) {
        const u64 now = platform::ticks_now();
        REQUIRE(now >= previous);
        previous = now;
    }
}

TEST_CASE("elapsed ticks match a sleep") {
    const u64 start = platform::ticks_now();
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    const f64 elapsed = platform::ticks_to_seconds(platform::ticks_now() - start);
    CHECK(elapsed >= 0.045); // sleeps never end early, apart from rounding
    CHECK(elapsed < 2.0);    // generous: CI machines stall
}

} // TEST_SUITE("time")
