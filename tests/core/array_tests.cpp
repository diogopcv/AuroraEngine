#include "test/aurora_test.h"

#include "core/containers/array.h"
#include "core/log.h"
#include "core/memory/allocator.h"
#include "core/memory/arena.h"
#include "core/memory/heap.h"

#include <new>
#include <string>
#include <vector>

using namespace aurora;

namespace {

struct Tracked {
    static inline i32 alive = 0;
    std::string name;
    Tracked() { ++alive; }
    explicit Tracked(std::string n) : name(std::move(n)) { ++alive; }
    Tracked(const Tracked& other) : name(other.name) { ++alive; }
    Tracked(Tracked&& other) noexcept : name(std::move(other.name)) { ++alive; }
    Tracked& operator=(Tracked&& other) noexcept {
        name = std::move(other.name);
        return *this;
    }
    Tracked& operator=(const Tracked&) = delete;
    ~Tracked() { --alive; }
};

struct Moves {
    static inline i32 count = 0;
    i32 value = 0;
    explicit Moves(i32 v) : value(v) {}
    Moves(Moves&& other) noexcept : value(other.value) { ++count; }
    Moves& operator=(Moves&&) = delete;
};

struct alignas(64) Wide {
    u8 bytes[64] = {};
};

struct LogCapture {
    bool        enabled = false;
    std::string text;
};

LogCapture g_log;

void capture_sink(const LogMessage& message, void* user_data) {
    auto* capture = static_cast<LogCapture*>(user_data);
    if (capture->enabled) {
        capture->text.append(message.text);
        capture->text.push_back('\n');
    }
}

[[maybe_unused]] std::string captured_callsites() {
    static const bool registered = [] {
        logging::add_sink(capture_sink, &g_log);
        return true;
    }();
    static_cast<void>(registered);
    g_log.text.clear();
    g_log.enabled = true;
    heap::log_live_callsites();
    g_log.enabled = false;
    return g_log.text;
}

} // namespace

TEST_SUITE("array") {

TEST_CASE("an empty array allocates nothing") {
    const heap::TagStats before = heap::stats(MemoryTag::Core);
    {
        Array<i32> values(MemoryTag::Core);
        CHECK(values.empty());
        CHECK(values.capacity() == 0);
        CHECK(values.data() == nullptr);
    }
    CHECK(heap::stats(MemoryTag::Core).total_allocations == before.total_allocations);
}

TEST_CASE("push_back grows and keeps the values in order") {
    Array<i32> values(MemoryTag::Core);
    for (i32 i = 0; i < 1000; ++i) {
        values.push_back(i);
    }
    CHECK(values.size() == 1000);
    CHECK(values.capacity() >= 1000);
    bool in_order = true;
    for (i32 i = 0; i < 1000; ++i) {
        in_order = in_order && values[static_cast<usize>(i)] == i;
    }
    CHECK(in_order);
    CHECK(values.back() == 999);
    CHECK(values.span().size() == 1000);
}

TEST_CASE("memory is counted under the owner's tag and freed on destruction") {
    const heap::TagStats before_core    = heap::stats(MemoryTag::Core);
    const heap::TagStats before_general = heap::stats(MemoryTag::General);
    heap::TagStats during;
    {
        Array<u64> values(MemoryTag::Core);
        values.reserve(512);
        during = heap::stats(MemoryTag::Core);
        CHECK(heap::stats(MemoryTag::General).live_bytes == before_general.live_bytes);
    }
    CHECK(during.live_bytes >= before_core.live_bytes + 512 * sizeof(u64));
    CHECK(heap::stats(MemoryTag::Core).live_bytes == before_core.live_bytes);
    CHECK(heap::stats(MemoryTag::Core).live_blocks == before_core.live_blocks);
}

TEST_CASE("the heap records where the array was declared") {
    if constexpr (AURORA_DEBUG) {
        const i32 line = __LINE__ + 1;
        Array<u64> values(MemoryTag::Core);
        values.push_back(1);
        const std::string callsite = "array_tests.cpp(" + std::to_string(line) + ")";
        CHECK(captured_callsites().find(callsite) != std::string::npos);
    }
}

TEST_CASE("an element of the array can be appended while it grows") {
    Array<Tracked> names(MemoryTag::Core);
    names.emplace_back("a long name that does not fit in a small string buffer");
    while (names.size() < names.capacity()) {
        names.emplace_back("filler");
    }
    names.push_back(names[0]); // forces growth while copying from the old buffer
    CHECK(names.back().name == names[0].name);
}

TEST_CASE("elements are destroyed exactly once") {
    const i32 before = Tracked::alive;
    {
        Array<Tracked> names(MemoryTag::Core);
        for (i32 i = 0; i < 100; ++i) {
            names.emplace_back(std::to_string(i));
        }
        CHECK(Tracked::alive == before + 100);
        names.pop_back();
        names.swap_remove(0);
        CHECK(Tracked::alive == before + 98);
        CHECK(names[0].name == "98");
        names.resize(10);
        CHECK(Tracked::alive == before + 10);
        names.resize(20);
        CHECK(Tracked::alive == before + 20);
        CHECK(names[19].name.empty());
        const usize capacity = names.capacity();
        names.clear();
        CHECK(Tracked::alive == before);
        CHECK(names.capacity() == capacity);
        names.emplace_back("left for the destructor");
    }
    CHECK(Tracked::alive == before);
}

TEST_CASE("swap_remove moves the last element into the hole") {
    Array<i32> values(MemoryTag::Core);
    for (i32 i = 0; i < 5; ++i) {
        values.push_back(i * 10);
    }
    values.swap_remove(1);
    CHECK(std::vector<i32>(values.begin(), values.end()) == std::vector<i32>{0, 40, 20, 30});
    values.swap_remove(3);
    CHECK(std::vector<i32>(values.begin(), values.end()) == std::vector<i32>{0, 40, 20});
}

TEST_CASE("moving transfers the memory and leaves the source empty") {
    const heap::TagStats before = heap::stats(MemoryTag::Core);
    {
        Array<i32> a(MemoryTag::Core);
        a.push_back(7);
        const i32* const data = a.data();

        Array<i32> b(std::move(a));
        CHECK(b.data() == data);
        CHECK(b.size() == 1);
        CHECK(a.empty()); // NOLINT(bugprone-use-after-move): the moved-from state is part of the contract
        CHECK(a.capacity() == 0);

        Array<i32> c(MemoryTag::Core);
        c.push_back(1);
        c.push_back(2);
        c = std::move(b);
        CHECK(c.size() == 1);
        CHECK(c[0] == 7);
        CHECK(heap::stats(MemoryTag::Core).live_blocks == before.live_blocks + 1);
    }
    CHECK(heap::stats(MemoryTag::Core).live_blocks == before.live_blocks);
}

TEST_CASE("reserve on the heap allocates the exact capacity, moves each element once and frees the old block") {
    const heap::TagStats before = heap::stats(MemoryTag::Core);
    {
        Array<Moves> values(MemoryTag::Core);
        for (i32 i = 0; i < 3; ++i) {
            values.emplace_back(i);
        }
        Moves::count = 0;
        const heap::TagStats grown = heap::stats(MemoryTag::Core);

        values.reserve(37);
        CHECK(values.capacity() == 37);
        CHECK(Moves::count == 3);
        CHECK(heap::stats(MemoryTag::Core).live_blocks == grown.live_blocks);
        CHECK(heap::stats(MemoryTag::Core).total_allocations == grown.total_allocations + 1);
        CHECK(values[0].value == 0);
        CHECK(values[2].value == 2);

        values.reserve(10);
        CHECK(values.capacity() == 37);
        CHECK(heap::stats(MemoryTag::Core).total_allocations == grown.total_allocations + 1);
    }
    CHECK(heap::stats(MemoryTag::Core).live_blocks == before.live_blocks);
}

TEST_CASE("reserve and growth keep over-aligned elements aligned") {
    Array<Wide> values(MemoryTag::Core);
    values.reserve(5);
    CHECK(reinterpret_cast<uptr>(values.data()) % 64 == 0);
    for (i32 i = 0; i < 100; ++i) {
        values.emplace_back();
    }
    CHECK(values.capacity() >= 100);
    CHECK(reinterpret_cast<uptr>(values.data()) % 64 == 0);
}

TEST_CASE("misuse asserts and leaves the array unchanged") {
    Array<i32> values(MemoryTag::Core);
    CHECK_ASSERTS(values.pop_back());
    values.push_back(1);
    CHECK_ASSERTS(values.swap_remove(1));
    CHECK_ASSERTS(static_cast<void>(values[1]));
    CHECK(values.size() == 1);
}

TEST_CASE("an array on an arena grows inside the arena and allocates nothing on the heap") {
    Arena arena(1_MB, MemoryTag::Core);
    const heap::TagStats before = heap::stats(MemoryTag::Core);
    {
        Array<i32> values(Allocator::arena(arena));
        for (i32 i = 0; i < 1000; ++i) {
            values.push_back(i);
        }
        CHECK(values.tag() == MemoryTag::Core);
        CHECK(values.allocator().is_arena());
        CHECK(values[999] == 999);
        CHECK(arena.position() >= 1000 * sizeof(i32));
    }
    CHECK(heap::stats(MemoryTag::Core).total_allocations == before.total_allocations);
}

TEST_CASE("an array whose block is the arena's last push grows in place") {
    Arena arena(1_MB, MemoryTag::Core);
    Array<u64> values(Allocator::arena(arena));
    values.push_back(0);
    const u64* const data        = values.data();
    const usize      block_start = arena.position() - values.capacity() * sizeof(u64);

    for (u64 i = 1; i < 1000; ++i) {
        values.push_back(i);
    }
    CHECK(values.data() == data);
    CHECK(arena.position() == block_start + values.capacity() * sizeof(u64));
    CHECK(arena.high_water() >= arena.position());
    CHECK(values[999] == 999);

    values.reserve(4096);
    CHECK(values.data() == data);
    CHECK(values.capacity() == 4096);
}

TEST_CASE("an array moves when the arena was used after its block") {
    Arena arena(1_MB, MemoryTag::Core);
    Array<i32> values(Allocator::arena(arena));
    while (values.size() < Array<i32>::min_capacity) {
        values.push_back(static_cast<i32>(values.size()));
    }
    const i32* const data = values.data();
    static_cast<void>(arena.push(16));

    values.push_back(4);
    CHECK(values.data() != data);
    bool in_order = true;
    for (usize i = 0; i < values.size(); ++i) {
        in_order = in_order && values[i] == static_cast<i32>(i);
    }
    CHECK(in_order);
}

TEST_CASE("growing after the arena rewound under the array asserts and starts empty") {
    if constexpr (AURORA_ASSERTS_ENABLED) {
        Arena arena(1_MB, MemoryTag::Core);
        Array<i32> values(Allocator::arena(arena));
        values.push_back(0);
        {
            ArenaScope scope(arena);                 // mark at the end of the array's block
            while (values.size() < 64) {
                values.push_back(static_cast<i32>(values.size()));   // grows in place, past the mark
            }
        }                                            // rewind: the array's tail is free again
        while (values.size() < values.capacity()) {
            values.push_back(0);
        }
        CHECK_ASSERTS(values.push_back(7));
        CHECK(values.size() == 1);
        CHECK(values[0] == 7);
    }
}

TEST_CASE("an array on a scratch arena is freed with the scope") {
    usize position = 0;
    {
        ScratchScope scratch_scope = scratch();
        position = scratch_scope.arena().position();
        Array<u64> values(Allocator::arena(scratch_scope.arena()));
        values.resize(100);
        CHECK(scratch_scope.arena().position() > position);
    }
    ScratchScope again = scratch();
    CHECK(again.arena().position() == position);
}

TEST_CASE("moving keeps the allocator with the elements") {
    Arena arena(1_MB, MemoryTag::Core);
    Array<i32> on_arena(Allocator::arena(arena));
    on_arena.push_back(1);
    Array<i32> target(MemoryTag::Core);
    target = std::move(on_arena);
    CHECK(target.allocator().is_arena());
    CHECK(target[0] == 1);
}

TEST_CASE("destroying an array after its arena rewound asserts and skips the destructors") {
    if constexpr (AURORA_ASSERTS_ENABLED) {
        Arena arena(1_MB, MemoryTag::Core);
        const ArenaMark mark  = arena.mark();
        const i32       alive = Tracked::alive;

        alignas(Array<Tracked>) unsigned char storage[sizeof(Array<Tracked>)];
        auto* names = ::new (static_cast<void*>(storage)) Array<Tracked>(Allocator::arena(arena));
        names->emplace_back("x");
        arena.rewind(mark);

        CHECK_ASSERTS(names->~Array());
        CHECK(Tracked::alive == alive + 1); // the element was not destroyed
        Tracked::alive = alive;
    }
}

} // TEST_SUITE
