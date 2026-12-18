#include "test/aurora_test.h"

#include "platform/file.h"

#include "core/memory/arena.h"
#include "core/memory/heap.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

using namespace aurora;

namespace {

std::filesystem::path utf8_path(std::string_view text) {
    return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(text.data()), text.size()));
}

std::string to_utf8(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return std::string(reinterpret_cast<const char*>(text.data()), text.size());
}

// Writes a file with the standard library, independent of the code under test, and removes it at the end.
struct TempFile {
    std::filesystem::path path;

    TempFile(const std::filesystem::path& p, std::string_view contents) : path(p) {
        std::ofstream file(path, std::ios::binary);
        file.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    }
    ~TempFile() {
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
    }
};

std::string_view as_text(const Array<u8>& bytes) {
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

std::string executable_dir() {
    Array<char> dir(MemoryTag::Debug);
    REQUIRE(platform::executable_directory(dir));
    return std::string(dir.data(), dir.size());
}

constexpr std::string_view non_ascii_name = "aurora_ção_日本_ü.txt";

} // namespace

TEST_SUITE("file") {

TEST_CASE("a file with a non-ASCII absolute path is read byte for byte") {
    const std::string contents("line one\nlinha dois\r\n\0binary\xff", 30);
    const TempFile    file(std::filesystem::temp_directory_path() / utf8_path(non_ascii_name), contents);

    Array<u8> bytes(MemoryTag::Debug);
    REQUIRE(platform::read_file(to_utf8(file.path), bytes) == platform::FileResult::Ok);
    CHECK(as_text(bytes) == contents);
}

TEST_CASE("a relative path is relative to the executable's folder") {
    const std::string dir = executable_dir();
    const TempFile    file(utf8_path(dir) / utf8_path(non_ascii_name), "next to the executable");

    Array<u8> bytes(MemoryTag::Debug);
    REQUIRE(platform::read_file(non_ascii_name, bytes) == platform::FileResult::Ok);
    CHECK(as_text(bytes) == "next to the executable");
}

TEST_CASE("the executable's folder uses forward slashes and ends with one") {
    const std::string dir = executable_dir();
    REQUIRE(!dir.empty());
    CHECK(dir.back() == '/');
    CHECK(dir.find('\\') == std::string::npos);
    CHECK(std::filesystem::is_directory(utf8_path(dir)));
}

TEST_CASE("a missing file or folder is NotFound and leaves the array empty") {
    Array<u8> bytes(MemoryTag::Debug);
    bytes.push_back(7);
    CHECK(platform::read_file("no_such_file_aurora.bin", bytes) == platform::FileResult::NotFound);
    CHECK(bytes.size() == 0);
    CHECK(platform::read_file("no_such_folder_aurora/file.bin", bytes) == platform::FileResult::NotFound);
}

TEST_CASE("an empty file reads as zero bytes") {
    const TempFile file(std::filesystem::temp_directory_path() / "aurora_empty.bin", "");
    Array<u8>      bytes(MemoryTag::Debug);
    bytes.push_back(7);
    CHECK(platform::read_file(to_utf8(file.path), bytes) == platform::FileResult::Ok);
    CHECK(bytes.size() == 0);
}

TEST_CASE("a file can be read into an array on a scratch arena") {
    const TempFile file(std::filesystem::temp_directory_path() / "aurora_scratch.txt", "scratch contents");
    ScratchScope   s = scratch();
    Array<u8>      bytes(Allocator::arena(s.arena()));
    REQUIRE(platform::read_file(to_utf8(file.path), bytes) == platform::FileResult::Ok);
    CHECK(as_text(bytes) == "scratch contents");
}

TEST_CASE("reading allocates nothing that outlives the call") {
    const TempFile file(std::filesystem::temp_directory_path() / "aurora_count.txt", "counted");
    const auto     before = heap::stats(MemoryTag::Platform).live_blocks;
    {
        Array<u8> bytes(MemoryTag::Debug);
        CHECK(platform::read_file(to_utf8(file.path), bytes) == platform::FileResult::Ok);
        CHECK(platform::read_file("relative_missing_aurora.bin", bytes) == platform::FileResult::NotFound);
    }
    CHECK(heap::stats(MemoryTag::Platform).live_blocks == before);
}

} // TEST_SUITE("file")
