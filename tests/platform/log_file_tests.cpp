#include "test/aurora_test.h"

#include "platform/crash.h"
#include "platform/file.h"
#include "platform/log_file.h"

#include "core/log.h"

#include <filesystem>
#include <string>
#include <string_view>

using namespace aurora;

namespace {

std::string to_utf8(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return std::string(reinterpret_cast<const char*>(text.data()), text.size());
}

} // namespace

TEST_SUITE("log_file") {

// One case: the log file and the crash handler are process-wide and can be set up once.
TEST_CASE("messages reach the log file, which opens once") {
    const std::filesystem::path path = std::filesystem::temp_directory_path() / "aurora_platform_tests.log";
    REQUIRE(platform::open_log_file(to_utf8(path)));

    AURORA_LOG_INFO("log file test message {}", 1234);
    AURORA_LOG_WARN("log file test warning");

    Array<u8> bytes(MemoryTag::Debug);
    REQUIRE(platform::read_file(to_utf8(path), bytes) == platform::FileResult::Ok);
    const std::string_view text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    CHECK(text.find("[INFO ] log file test message 1234") != std::string_view::npos);
    CHECK(text.find("[WARN ] log file test warning  (log_file_tests.cpp:") != std::string_view::npos);

    bool second = true;
    CHECK_ASSERTS(second = platform::open_log_file(to_utf8(path)));
    if constexpr (AURORA_ASSERTS_ENABLED) {
        CHECK_FALSE(second);
    }
}

TEST_CASE("the crash handler installs once and rejects paths it cannot hold") {
    const std::string too_long(2000, 'x');
    CHECK_FALSE(platform::install_crash_handler(too_long));

    const std::filesystem::path dump = std::filesystem::temp_directory_path() / "aurora_platform_tests.dmp";
    REQUIRE(platform::install_crash_handler(to_utf8(dump)));

    bool second = true;
    CHECK_ASSERTS(second = platform::install_crash_handler(to_utf8(dump)));
    if constexpr (AURORA_ASSERTS_ENABLED) {
        CHECK_FALSE(second);
    }
}

} // TEST_SUITE("log_file")
