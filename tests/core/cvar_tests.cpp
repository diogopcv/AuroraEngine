#include "test/aurora_test.h"

#include "core/command.h"
#include "core/cvar.h"
#include "core/log.h"
#include "core/memory/heap.h"

#include <atomic>
#include <string>
#include <thread>
#include <vector>

using namespace aurora;

namespace {

struct LogCapture {
    bool        enabled = false;
    std::string text;
};

LogCapture g_capture;

void capture_sink(const LogMessage& message, void* user_data) {
    auto* capture = static_cast<LogCapture*>(user_data);
    if (capture->enabled) {
        capture->text.append(message.text);
        capture->text.push_back('\n');
    }
}

// Captures what the registry logs while alive.
struct CapturedLog {
    CapturedLog() {
        static const bool registered = [] {
            logging::add_sink(capture_sink, &g_capture);
            return true;
        }();
        static_cast<void>(registered);
        g_capture.text.clear();
        g_capture.enabled = true;
    }
    ~CapturedLog() { g_capture.enabled = false; }

    CapturedLog(const CapturedLog&) = delete;
    CapturedLog& operator=(const CapturedLog&) = delete;

    bool contains(std::string_view text) const { return g_capture.text.find(text) != std::string::npos; }
};

struct TestCVars {
    CVar<bool>             flag{"test.flag", false, "A flag"};
    CVar<i32>              count{"test.count", 10, "A count"};
    CVar<f32>              scale{"test.scale", 1.5f, "A scale"};
    CVar<std::string_view> title{"test.title", "Aurora", "A title"};
    CVar<i32>              locked{"test.locked", 1, "Set at startup only", CVarFlags::ReadOnly};

    void register_cvars(CVarRegistry& registry) {
        registry.add(flag);
        registry.add(count);
        registry.add(scale);
        registry.add(title);
        registry.add(locked);
    }
};

} // namespace

TEST_SUITE("cvar") {

TEST_CASE("tokenize_command splits on spaces and keeps quoted text whole") {
    const TokenizedLine line = tokenize_command("  find  \"two words\" last\t");
    REQUIRE(line.count == 3);
    CHECK(line.tokens[0] == "find");
    CHECK(line.tokens[1] == "two words");
    CHECK(line.tokens[2] == "last");
    CHECK_FALSE(line.truncated);

    CHECK(tokenize_command("say \"unterminated text").tokens[1] == "unterminated text");
    CHECK(tokenize_command("   ").count == 0);
    CHECK(tokenize_command("a b c d e f g h i j k l m n o p q").truncated);
    CHECK(trim_command(" \t x y \t") == "x y");
}

TEST_CASE("a cvar holds its default and is registered only by add") {
    CVarRegistry registry(MemoryTag::Core);
    const usize  built_in = registry.size();
    TestCVars    cvars;
    CHECK(registry.size() == built_in);
    CHECK_FALSE(registry.contains("test.flag"_sid));

    cvars.register_cvars(registry);
    CHECK(registry.size() == built_in + 5);
    CHECK(registry.contains("test.flag"_sid));
    CHECK(cvars.count.id() == "test.count"_sid);
    CHECK(cvars.count.get() == 10);
    CHECK(cvars.scale.get() == 1.5f);
    CHECK(cvars.title.get() == "Aurora");
    CHECK(cvars.locked.type() == CVarType::I32);
}

TEST_CASE("config and command-line values wait until their cvar registers, the command line winning") {
    CVarRegistry registry(MemoryTag::Core);
    registry.set_pending_from_config("# comment\n"
                                     "// another comment\n"
                                     "\n"
                                     "test.flag 1\r\n"
                                     "test.count 20\n"
                                     "  test.title \"Aurora Engine\"  \n"
                                     "test.locked 7\n");
    const char* argv[] = {"sandbox.exe", "--other", "+test.count", "30", "+test.scale", "0.25"};
    registry.set_pending_from_command_line(6, argv);

    TestCVars cvars;
    cvars.register_cvars(registry);
    CHECK(cvars.flag.get());
    CHECK(cvars.count.get() == 30);
    CHECK(cvars.scale.get() == 0.25f);
    CHECK(cvars.title.get() == "Aurora Engine");
    CHECK(cvars.locked.get() == 7);
    CHECK(registry.report_unknown_pending() == 0);
}

TEST_CASE("a startup value for an already registered cvar applies at once") {
    CVarRegistry registry(MemoryTag::Core);
    TestCVars    cvars;
    cvars.register_cvars(registry);
    registry.set_pending("test.count", "4");
    CHECK(cvars.count.get() == 4);
}

TEST_CASE("unknown startup values are reported once and dropped") {
    CVarRegistry registry(MemoryTag::Core);
    const char*  argv[] = {"sandbox.exe", "+test.missing", "1", "+test.dangling"};
    CapturedLog  log;
    registry.set_pending_from_command_line(4, argv);
    CHECK(log.contains("+test.dangling has no value"));

    CHECK(registry.report_unknown_pending() == 1);
    CHECK(log.contains("unknown cvar \"test.missing\" set at startup to \"1\""));
    CHECK(registry.report_unknown_pending() == 0);
}

TEST_CASE("console lines wait for apply_queued") {
    CVarRegistry registry(MemoryTag::Core);
    TestCVars    cvars;
    cvars.register_cvars(registry);

    registry.execute("test.count 5\ntest.flag on");
    registry.execute("test.title  Hello there ");
    registry.execute("test.scale -2.5");
    CHECK(cvars.count.get() == 10);
    CHECK(cvars.title.get() == "Aurora");

    CHECK(registry.apply_queued() == 4);
    CHECK(cvars.count.get() == 5);
    CHECK(cvars.flag.get());
    CHECK(cvars.title.get() == "Hello there");
    CHECK(cvars.scale.get() == -2.5f);
    CHECK(registry.apply_queued() == 0);
}

TEST_CASE("invalid values warn and keep the previous value") {
    CVarRegistry registry(MemoryTag::Core);
    TestCVars    cvars;
    cvars.register_cvars(registry);
    CapturedLog  log;

    registry.execute("test.flag maybe\ntest.count 12abc\ntest.count 99999999999\ntest.scale x\ntest.count 1 2");
    registry.apply_queued();
    CHECK_FALSE(cvars.flag.get());
    CHECK(cvars.count.get() == 10);
    CHECK(cvars.scale.get() == 1.5f);
    CHECK(log.contains("\"maybe\" is not a valid bool for test.flag"));
    CHECK(log.contains("\"12abc\" is not a valid i32"));
    CHECK(log.contains("\"99999999999\" is not a valid i32"));
    CHECK(log.contains("test.count takes one value"));
}

TEST_CASE("read-only cvars ignore the console") {
    CVarRegistry registry(MemoryTag::Core);
    TestCVars    cvars;
    cvars.register_cvars(registry);
    CapturedLog  log;

    registry.execute("test.locked 3");
    registry.apply_queued();
    CHECK(cvars.locked.get() == 1);
    CHECK(log.contains("test.locked is read-only"));
}

TEST_CASE("a name alone prints the cvar; an unknown name warns") {
    CVarRegistry registry(MemoryTag::Core);
    TestCVars    cvars;
    cvars.register_cvars(registry);
    CapturedLog  log;

    registry.execute("test.count\nno.such.thing 1");
    registry.apply_queued();
    CHECK(log.contains("test.count = 10 (i32, default 10): A count"));
    CHECK(log.contains("unknown cvar or command \"no.such.thing\""));
}

namespace {

struct CommandLog {
    CVarRegistry*            registry = nullptr;
    std::vector<std::string> args;
    i32                      calls = 0;
};

void record_command(std::span<const std::string_view> args, void* user_data) {
    auto* log = static_cast<CommandLog*>(user_data);
    ++log->calls;
    for (const std::string_view arg : args) {
        log->args.emplace_back(arg);
    }
    log->registry->execute("test.count 77");
}

} // namespace

TEST_CASE("commands get their arguments and lines they queue run on the next apply") {
    CVarRegistry registry(MemoryTag::Core);
    TestCVars    cvars;
    cvars.register_cvars(registry);
    CommandLog   log{&registry, {}, 0};
    registry.add_command("test.record", &record_command, &log, "Records its arguments");

    registry.execute("test.record one \"two words\"");
    CHECK(registry.apply_queued() == 1);
    CHECK(log.calls == 1);
    CHECK(log.args == std::vector<std::string>{"one", "two words"});
    CHECK(cvars.count.get() == 10);

    CHECK(registry.apply_queued() == 1);
    CHECK(cvars.count.get() == 77);
}

TEST_CASE("a registered command in a config file or on the command line runs at startup") {
    CVarRegistry registry(MemoryTag::Core);
    CommandLog   log{&registry, {}, 0};
    registry.add_command("test.record", &record_command, &log, "Records its arguments");

    registry.set_pending_from_config("# startup commands\ntest.record space jump\n");
    CHECK(log.calls == 1);
    CHECK(log.args == std::vector<std::string>{"space", "jump"});

    log.args.clear();
    const char* const argv[] = {"test", "+test.record", "mouse_left fire"};
    registry.set_pending_from_command_line(3, argv);
    CHECK(log.calls == 2);
    CHECK(log.args == std::vector<std::string>{"mouse_left", "fire"});
    CHECK(registry.report_unknown_pending() == 0);
}

TEST_CASE("a command that registers after the config was read is reported as unknown, not run") {
    CVarRegistry registry(MemoryTag::Core);
    registry.set_pending_from_config("test.late now\n");
    CommandLog log{&registry, {}, 0};
    registry.add_command("test.late", &record_command, &log, "Registered too late");
    CHECK(log.calls == 0);
    CHECK(registry.report_unknown_pending() == 1);
}

TEST_CASE("help and find list cvars and commands by name") {
    CVarRegistry registry(MemoryTag::Core);
    TestCVars    cvars;
    cvars.register_cvars(registry);
    CapturedLog  log;

    registry.execute("find test.s");
    registry.apply_queued();
    CHECK(log.contains("test.scale = 1.5"));
    CHECK(log.contains("1 match(es)"));
    CHECK_FALSE(log.contains("test.count"));

    registry.execute("help");
    registry.apply_queued();
    CHECK(log.contains("find: find <prefix>"));
    CHECK(log.contains("7 match(es)"));
}

TEST_CASE("duplicate and invalid names assert and are ignored") {
    CVarRegistry registry(MemoryTag::Core);
    TestCVars    cvars;
    cvars.register_cvars(registry);
    const usize size = registry.size();

    CVar<i32> twin{"test.count", 0, "Same name"};
    CHECK_ASSERTS(registry.add(twin));
    CHECK_ASSERTS(registry.add_command("test.flag", &record_command, nullptr, "Same name as a cvar"));
    CVar<i32> spaced{"bad name", 0, "Has a space"};
    CHECK_ASSERTS(registry.add(spaced));
    CHECK(registry.size() == size);
}

TEST_CASE("text values are owned on the heap only after a change, and freed with the cvar") {
    const heap::TagStats before = heap::stats(MemoryTag::Debug);
    {
        CVarRegistry           registry(MemoryTag::Core);
        CVar<std::string_view> name{"test.name", "default", "A name", CVarFlags::None, MemoryTag::Debug};
        registry.add(name);
        CHECK(heap::stats(MemoryTag::Debug).total_allocations == before.total_allocations);

        registry.execute("test.name changed");
        registry.apply_queued();
        CHECK(name.get() == "changed");
        CHECK(heap::stats(MemoryTag::Debug).live_blocks == before.live_blocks + 1);
    }
    CHECK(heap::stats(MemoryTag::Debug).live_blocks == before.live_blocks);
}

TEST_CASE("the registry's memory is counted under its tag and freed with it") {
    const heap::TagStats before = heap::stats(MemoryTag::Debug);
    {
        CVarRegistry registry(MemoryTag::Debug);
        TestCVars    cvars;
        cvars.register_cvars(registry);
        registry.set_pending("test.unknown", "1");
        registry.execute("test.count 3");
        CHECK(heap::stats(MemoryTag::Debug).live_blocks > before.live_blocks);
        registry.apply_queued();
    }
    CHECK(heap::stats(MemoryTag::Debug).live_blocks == before.live_blocks);
}

TEST_CASE("numeric cvars can be read from another thread while main applies writes") {
    CVarRegistry registry(MemoryTag::Core);
    TestCVars    cvars;
    cvars.register_cvars(registry);

    std::atomic<bool> stop{false};
    std::atomic<i32>  max_seen{0};
    std::thread reader([&] {
        while (!stop.load(std::memory_order_acquire)) {
            const i32 value = cvars.count.get();
            if (value > max_seen.load(std::memory_order_relaxed)) {
                max_seen.store(value, std::memory_order_relaxed);
            }
        }
    });
    for (i32 i = 11; i <= 200; ++i) {
        registry.execute("test.count " + std::to_string(i));
        registry.apply_queued();
    }
    stop.store(true, std::memory_order_release);
    reader.join();
    CHECK(cvars.count.get() == 200);
    CHECK(max_seen.load() <= 200);
}

} // TEST_SUITE
