#include "test/aurora_test.h"

#include "core/containers/hash_map.h"
#include "core/string_id.h"

#include <string>
#include <thread>
#include <vector>

using namespace aurora;

// Known FNV-1a 64 values: the algorithm is a persisted format.
static_assert(""_sid.value == 0xcbf29ce484222325ull);
static_assert("a"_sid.value == 0xaf63dc4c8601ec8cull);
static_assert("foobar"_sid.value == 0x85944171f73967e8ull);
static_assert(make_string_id("r.vsync") == "r.vsync"_sid);
static_assert("r.vsync"_sid != "r.vsynC"_sid);
static_assert(!StringId{}.is_valid() && ""_sid.is_valid());

TEST_SUITE("string_id") {

TEST_CASE("the literal and the runtime hash agree") {
    const std::string text = std::string("player.") + "speed";
    CHECK(make_string_id(text) == "player.speed"_sid);
    CHECK(make_string_id(std::string_view("player.speed", 6)) == "player"_sid);
}

TEST_CASE("names are recorded at runtime in Debug only") {
    const std::string text = "string_id.test.recorded";
    const StringId    id   = make_string_id(text);
    if constexpr (AURORA_STRING_ID_NAMES) {
        CHECK(string_id_name(id) == "string_id.test.recorded");
    } else {
        CHECK(string_id_name(id) == "?");
    }
    CHECK(string_id_name("string_id.test.never_made_at_runtime"_sid) == "?");
}

TEST_CASE("recording the same text again is fine, a different text with the same id asserts") {
    const StringId id = make_string_id("string_id.test.same");
    CHECK(make_string_id("string_id.test.same") == id);
    if constexpr (AURORA_STRING_ID_NAMES) {
        CHECK_ASSERTS(detail::register_string_id_name(id, "string_id.test.other"));
        CHECK(string_id_name(id) == "string_id.test.same");
    }
}

TEST_CASE("ids are HashMap keys") {
    HashMap<StringId, i32> map(MemoryTag::Core);
    map.try_emplace("a"_sid, 1);
    map.try_emplace("b"_sid, 2);
    CHECK(*map.find(make_string_id("a")) == 1);
    CHECK(*map.find("b"_sid) == 2);
    CHECK(map.find("c"_sid) == nullptr);
}

TEST_CASE("names can be made from several threads at once") {
    constexpr i32 thread_count = 4;
    constexpr i32 per_thread   = 500;
    std::vector<std::thread> threads;
    for (i32 t = 0; t < thread_count; ++t) {
        threads.emplace_back([] {
            for (i32 i = 0; i < per_thread; ++i) {
                const std::string text = "string_id.test.thread." + std::to_string(i);
                const StringId    id   = make_string_id(text);
                static_cast<void>(string_id_name(id));
            }
        });
    }
    for (std::thread& thread : threads) {
        thread.join();
    }
    if constexpr (AURORA_STRING_ID_NAMES) {
        CHECK(string_id_name(make_string_id("string_id.test.thread.42")) == "string_id.test.thread.42");
    }
}

} // TEST_SUITE
