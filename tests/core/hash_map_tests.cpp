#include "test/aurora_test.h"

#include "core/containers/hash_map.h"
#include "core/handle.h"
#include "core/memory/allocator.h"
#include "core/memory/arena.h"
#include "core/memory/heap.h"

#include <algorithm>
#include <chrono>
#include <new>
#include <string>
#include <unordered_map>
#include <vector>

using namespace aurora;

namespace {

struct Tracked {
    static inline i32 alive = 0;
    std::string name;
    explicit Tracked(std::string n) : name(std::move(n)) { ++alive; }
    Tracked(const Tracked& other) : name(other.name) { ++alive; }
    Tracked(Tracked&& other) noexcept : name(std::move(other.name)) { ++alive; }
    Tracked& operator=(const Tracked&) = delete;
    Tracked& operator=(Tracked&&) = delete;
    ~Tracked() { --alive; }
};

struct Mesh;
enum class Slot : u8 { A, B, C };

u64 next_random(u64& state) {
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    return state;
}

} // namespace

TEST_SUITE("hash_map") {

TEST_CASE("an empty map allocates nothing and finds nothing") {
    const heap::TagStats before = heap::stats(MemoryTag::Core);
    {
        HashMap<u64, i32> map(MemoryTag::Core);
        CHECK(map.empty());
        CHECK(map.find(42) == nullptr);
        CHECK_FALSE(map.erase(42));
    }
    CHECK(heap::stats(MemoryTag::Core).total_allocations == before.total_allocations);
}

TEST_CASE("try_emplace inserts once and find returns the value") {
    HashMap<u64, i32> map(MemoryTag::Core);
    const auto [first, inserted] = map.try_emplace(7, 70);
    CHECK(inserted);
    CHECK(*first == 70);

    const auto [again, inserted_again] = map.try_emplace(7, 99);
    CHECK_FALSE(inserted_again);
    CHECK(again == first);
    CHECK(*map.find(7) == 70);
    CHECK(map.contains(7));
    CHECK(map.size() == 1);
}

TEST_CASE("the map stays at most three quarters full") {
    HashMap<u32, u32> map(MemoryTag::Core);
    for (u32 i = 0; i < 1000; ++i) {
        map.try_emplace(i, i * 2);
        CHECK(map.size() * 4 <= map.capacity() * 3);
    }
    bool all_found = true;
    for (u32 i = 0; i < 1000; ++i) {
        const u32* value = map.find(i);
        all_found = all_found && value != nullptr && *value == i * 2;
    }
    CHECK(all_found);
}

TEST_CASE("random inserts and erases match std::unordered_map") {
    HashMap<u64, u64> map(MemoryTag::Core);
    std::unordered_map<u64, u64> reference;
    u64 state = 0x9E3779B97F4A7C15ull;

    bool consistent = true;
    for (i32 step = 0; step < 50'000; ++step) {
        const u64 key = next_random(state) % 2048; // small key space: many collisions and erases
        if (next_random(state) % 3 == 0) {
            consistent = consistent && map.erase(key) == (reference.erase(key) == 1);
        } else {
            const bool inserted = map.try_emplace(key, key + 1).second;
            consistent = consistent && inserted == reference.try_emplace(key, key + 1).second;
        }
        consistent = consistent && map.size() == reference.size();
    }
    CHECK(consistent);

    for (u64 key = 0; key < 2048; ++key) {
        const auto it = reference.find(key);
        const u64* value = map.find(key);
        consistent = consistent && (it == reference.end() ? value == nullptr : value != nullptr && *value == it->second);
    }
    CHECK(consistent);

    usize visited = 0;
    map.for_each([&](const u64& key, u64& value) {
        ++visited;
        consistent = consistent && reference.at(key) == value;
    });
    CHECK(visited == reference.size());
    CHECK(consistent);
}

TEST_CASE("values are destroyed exactly once") {
    const i32 before = Tracked::alive;
    {
        HashMap<u32, Tracked> map(MemoryTag::Core);
        for (u32 i = 0; i < 200; ++i) {
            map.try_emplace(i, std::to_string(i));
        }
        CHECK(Tracked::alive == before + 200);
        for (u32 i = 0; i < 200; i += 2) {
            CHECK(map.erase(i));
        }
        CHECK(Tracked::alive == before + 100);
        CHECK(map.find(3)->name == "3");

        const usize capacity = map.capacity();
        map.clear();
        CHECK(Tracked::alive == before);
        CHECK(map.capacity() == capacity);
        CHECK(map.find(3) == nullptr);
        map.try_emplace(1u, "left for the destructor");
    }
    CHECK(Tracked::alive == before);
}

TEST_CASE("a value of the map can be copied into a new entry while it grows") {
    HashMap<u32, Tracked> map(MemoryTag::Core);
    map.try_emplace(0u, "a long name that does not fit in a small string buffer");
    u32 key = 1;
    while ((map.size() + 1) * 4 <= map.capacity() * 3) {
        map.try_emplace(key++, "filler");
    }
    const usize capacity = map.capacity();
    const Tracked& source = *map.find(0);
    map.try_emplace(key, source); // grows: source lives in the old table
    CHECK(map.capacity() > capacity);
    CHECK(map.find(key)->name == map.find(0)->name);
}

TEST_CASE("reserve avoids rehashing") {
    HashMap<u64, u64> map(MemoryTag::Core);
    map.reserve(100);
    const usize capacity = map.capacity();
    for (u64 i = 0; i < 100; ++i) {
        map.try_emplace(i, i);
    }
    CHECK(map.capacity() == capacity);
}

TEST_CASE("memory is one block under the owner's tag, freed on destruction") {
    const heap::TagStats before = heap::stats(MemoryTag::Core);
    {
        HashMap<u64, u64> map(MemoryTag::Core);
        for (u64 i = 0; i < 1000; ++i) {
            map.try_emplace(i, i);
        }
        CHECK(heap::stats(MemoryTag::Core).live_blocks == before.live_blocks + 1);
    }
    CHECK(heap::stats(MemoryTag::Core).live_bytes == before.live_bytes);
    CHECK(heap::stats(MemoryTag::Core).live_blocks == before.live_blocks);
}

TEST_CASE("moving transfers the table") {
    HashMap<u64, i32> a(MemoryTag::Core);
    a.try_emplace(1, 10);
    HashMap<u64, i32> b(std::move(a));
    CHECK(a.empty()); // NOLINT(bugprone-use-after-move): the moved-from state is part of the contract
    CHECK(a.find(1) == nullptr);
    CHECK(*b.find(1) == 10);

    HashMap<u64, i32> c(MemoryTag::Core);
    c.try_emplace(2, 20);
    c = std::move(b);
    CHECK(c.find(2) == nullptr);
    CHECK(*c.find(1) == 10);
}

TEST_CASE("handles, enums and pointers are keys") {
    HashMap<Handle<Mesh>, i32> by_handle(MemoryTag::Core);
    by_handle.try_emplace(Handle<Mesh>{3, 1}, 1);
    CHECK(by_handle.find(Handle<Mesh>{3, 2}) == nullptr);
    CHECK(*by_handle.find(Handle<Mesh>{3, 1}) == 1);

    HashMap<Slot, i32> by_enum(MemoryTag::Core);
    by_enum.try_emplace(Slot::B, 2);
    CHECK(*by_enum.find(Slot::B) == 2);

    i32 target = 0;
    HashMap<const i32*, i32> by_pointer(MemoryTag::Core);
    by_pointer.try_emplace(&target, 3);
    CHECK(*by_pointer.find(&target) == 3);
}

// Run by hand: core_tests --no-skip --test-case="benchmark*"
TEST_CASE("benchmark: HashMap against std::unordered_map" * doctest::skip()) {
    using Clock = std::chrono::steady_clock;
    constexpr usize key_count = 20'000;
    constexpr i32   rounds    = 50;

    std::vector<u64> keys(key_count);
    u64 state = 0x9E3779B97F4A7C15ull;
    for (u64& key : keys) {
        key = next_random(state);
    }
    const auto ms = [](Clock::time_point start) {
        return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    };

    // Best of several runs on fresh maps, so neither side pays the first page faults alone.
    constexpr i32 runs = 5;
    double map_insert = 1e30;
    double std_insert = 1e30;
    for (i32 run = 0; run < runs; ++run) {
        HashMap<u64, u64> fresh(MemoryTag::Core);
        Clock::time_point start = Clock::now();
        for (const u64 key : keys) {
            fresh.try_emplace(key, key);
        }
        map_insert = std::min(map_insert, ms(start));

        std::unordered_map<u64, u64> std_fresh;
        start = Clock::now();
        for (const u64 key : keys) {
            std_fresh.try_emplace(key, key);
        }
        std_insert = std::min(std_insert, ms(start));
    }

    HashMap<u64, u64> map(MemoryTag::Core);
    std::unordered_map<u64, u64> std_map;
    for (const u64 key : keys) {
        map.try_emplace(key, key);
        std_map.try_emplace(key, key);
    }

    u64 sum = 0;
    double map_find = 1e30;
    double std_find = 1e30;
    for (i32 run = 0; run < runs; ++run) {
        Clock::time_point start = Clock::now();
        for (i32 r = 0; r < rounds; ++r) {
            for (const u64 key : keys) {
                sum += *map.find(key);
            }
        }
        map_find = std::min(map_find, ms(start));

        start = Clock::now();
        for (i32 r = 0; r < rounds; ++r) {
            for (const u64 key : keys) {
                sum += std_map.find(key)->second;
            }
        }
        std_find = std::min(std_find, ms(start));
    }

    MESSAGE("insert ", key_count, ": HashMap ", map_insert, " ms, std::unordered_map ", std_insert, " ms");
    MESSAGE("find x", rounds, ": HashMap ", map_find, " ms, std::unordered_map ", std_find, " ms (", sum % 2, ")");
}

TEST_CASE("a map on an arena rehashes inside the arena") {
    Arena arena(4_MB, MemoryTag::Core);
    const heap::TagStats before = heap::stats(MemoryTag::Core);
    {
        HashMap<u64, u64> map(Allocator::arena(arena));
        for (u64 i = 0; i < 1000; ++i) {
            map.try_emplace(i, i * 3);
        }
        CHECK(map.allocator().is_arena());
        CHECK(*map.find(999) == 2997);
        CHECK(map.erase(5));
        CHECK(map.find(5) == nullptr);
    }
    CHECK(heap::stats(MemoryTag::Core).total_allocations == before.total_allocations);
}

TEST_CASE("destroying a map after its arena rewound asserts") {
    if constexpr (AURORA_ASSERTS_ENABLED) {
        Arena arena(1_MB, MemoryTag::Core);
        const ArenaMark mark = arena.mark();
        alignas(HashMap<u64, u64>) unsigned char storage[sizeof(HashMap<u64, u64>)];
        auto* map = ::new (static_cast<void*>(storage)) HashMap<u64, u64>(Allocator::arena(arena));
        map->try_emplace(1, 1);
        arena.rewind(mark);
        CHECK_ASSERTS(map->~HashMap());
    }
}

} // TEST_SUITE
