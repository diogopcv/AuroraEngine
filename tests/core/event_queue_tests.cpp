#include "test/aurora_test.h"

#include "core/containers/event_queue.h"
#include "core/memory/heap.h"

#include <string>
#include <vector>

using namespace aurora;

namespace {

struct KeyEvent {
    i32  scancode = 0;
    bool pressed  = false;
};

struct Tracked {
    static inline i32 alive = 0;
    i32 value = 0;
    explicit Tracked(i32 v) : value(v) { ++alive; }
    Tracked(const Tracked& other) : value(other.value) { ++alive; }
    Tracked(Tracked&& other) noexcept : value(other.value) { ++alive; }
    ~Tracked() { --alive; }
    Tracked& operator=(const Tracked&) = delete;
};

std::vector<i32> scancodes(const EventQueue<KeyEvent>& queue) {
    std::vector<i32> out;
    for (const KeyEvent& event : queue.read()) {
        out.push_back(event.scancode);
    }
    return out;
}

} // namespace

TEST_SUITE("event_queue") {

TEST_CASE("events written in one phase are read in the next, in write order") {
    EventQueue<KeyEvent> queue(MemoryTag::Core);
    queue.push({30, true});
    queue.emplace(31, false);
    CHECK(queue.read().empty());
    CHECK(queue.written_count() == 2);

    queue.swap();
    CHECK(scancodes(queue) == std::vector<i32>{30, 31});
    CHECK(queue.written_count() == 0);

    queue.push({32, true});
    CHECK(scancodes(queue) == std::vector<i32>{30, 31}); // writing does not change what is read

    queue.swap();
    CHECK(scancodes(queue) == std::vector<i32>{32});

    queue.swap();
    CHECK(queue.read().empty());
}

TEST_CASE("every reader sees the same events") {
    EventQueue<KeyEvent> queue(MemoryTag::Core);
    queue.push({1, true});
    queue.swap();
    CHECK(queue.read().size() == 1);
    CHECK(queue.read().size() == 1);
    CHECK(queue.readable_count() == 1);
}

TEST_CASE("an event written while reading waits for the next phase") {
    EventQueue<KeyEvent> queue(MemoryTag::Core);
    queue.push({1, true});
    queue.swap();
    for (const KeyEvent& event : queue.read()) {
        queue.push({event.scancode + 1, true}); // may refer to a readable event
    }
    CHECK(scancodes(queue) == std::vector<i32>{1});
    queue.swap();
    CHECK(scancodes(queue) == std::vector<i32>{2});
}

TEST_CASE("events are destroyed when dropped by swap, clear and the destructor") {
    {
        EventQueue<Tracked> queue(MemoryTag::Core);
        queue.emplace(1);
        queue.emplace(2);
        CHECK(Tracked::alive == 2);
        queue.swap();
        CHECK(Tracked::alive == 2);
        queue.emplace(3);
        queue.swap();
        CHECK(Tracked::alive == 1);
        CHECK(queue.read()[0].value == 3);

        queue.emplace(4);
        queue.clear();
        CHECK(Tracked::alive == 0);
        CHECK(queue.read().empty());

        queue.emplace(5);
        queue.swap();
        queue.emplace(6);
    }
    CHECK(Tracked::alive == 0);
}

TEST_CASE("a queue in steady state allocates nothing and frees everything with its owner") {
    const heap::TagStats before = heap::stats(MemoryTag::Debug);
    {
        EventQueue<KeyEvent> queue(MemoryTag::Debug);
        CHECK(heap::stats(MemoryTag::Debug).total_allocations == before.total_allocations);
        for (i32 frame = 0; frame < 3; ++frame) {
            for (i32 i = 0; i < 100; ++i) {
                queue.push({i, true});
            }
            queue.swap();
        }
        const u64 warmed = heap::stats(MemoryTag::Debug).total_allocations;
        for (i32 frame = 0; frame < 10; ++frame) {
            for (i32 i = 0; i < 100; ++i) {
                queue.push({i, true});
            }
            queue.swap();
        }
        CHECK(heap::stats(MemoryTag::Debug).total_allocations == warmed);
        CHECK(queue.tag() == MemoryTag::Debug);
    }
    CHECK(heap::stats(MemoryTag::Debug).live_blocks == before.live_blocks);
}

TEST_CASE("a moved queue keeps its events") {
    EventQueue<KeyEvent> queue(MemoryTag::Core);
    queue.push({7, true});
    queue.swap();
    queue.push({8, true});

    EventQueue<KeyEvent> moved(std::move(queue));
    CHECK(scancodes(moved) == std::vector<i32>{7});
    moved.swap();
    CHECK(scancodes(moved) == std::vector<i32>{8});
}

} // TEST_SUITE
