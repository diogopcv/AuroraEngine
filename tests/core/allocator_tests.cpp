#include "test/aurora_test.h"

#include "core/memory/align.h"
#include "core/memory/allocator.h"
#include "core/memory/arena.h"
#include "core/memory/heap.h"

using namespace aurora;

TEST_SUITE("allocator") {

TEST_CASE("a heap allocator counts blocks under its tag") {
    const heap::TagStats before = heap::stats(MemoryTag::Core);
    const Allocator allocator = Allocator::heap(MemoryTag::Core);
    CHECK_FALSE(allocator.is_arena());
    CHECK(allocator.tag() == MemoryTag::Core);

    void* block = allocator.allocate(256, 64);
    CHECK(is_aligned(block, 64));
    CHECK(heap::stats(MemoryTag::Core).live_blocks == before.live_blocks + 1);
    CHECK(allocator.is_live(block, 256));

    allocator.deallocate(block, 256);
    CHECK(heap::stats(MemoryTag::Core).live_blocks == before.live_blocks);
}

TEST_CASE("an arena allocator pushes on the arena and never frees") {
    Arena arena(1_MB, MemoryTag::Core);
    const heap::TagStats before = heap::stats(MemoryTag::Core);
    const Allocator allocator = Allocator::arena(arena);
    CHECK(allocator.is_arena());
    CHECK(allocator.tag() == MemoryTag::Core);

    void* block = allocator.allocate(100, 32);
    CHECK(is_aligned(block, 32));
    CHECK(arena.position() >= 100);
    CHECK(heap::stats(MemoryTag::Core).total_allocations == before.total_allocations);

    const usize position = arena.position();
    allocator.deallocate(block, 100);
    CHECK(arena.position() == position);
}

TEST_CASE("an arena block stops being live when the arena rewinds past it") {
    Arena arena(1_MB, MemoryTag::Core);
    const Allocator allocator = Allocator::arena(arena);
    const ArenaMark mark = arena.mark();

    void* block = allocator.allocate(64, 16);
    CHECK(allocator.is_live(block, 64));
    CHECK(allocator.is_live(nullptr, 0));

    arena.rewind(mark);
    CHECK_FALSE(allocator.is_live(block, 64));
}

TEST_CASE("try_extend grows only the arena's last block") {
    Arena arena(1_MB, MemoryTag::Core);
    void* first = arena.push(64);
    CHECK(arena.try_extend(first, 64, 128));
    CHECK(arena.is_live(first, 128));
    const usize position = arena.position();

    void* second = arena.push(32);
    CHECK_FALSE(arena.try_extend(first, 128, 256));
    CHECK(arena.position() == position + 32);
    CHECK(arena.try_extend(second, 32, 32));
    CHECK_FALSE(arena.try_extend(nullptr, 0, 16));
    CHECK_ASSERTS(static_cast<void>(arena.try_extend(second, 32, 16)));
}

TEST_CASE("only the arena source extends in place") {
    Arena arena(1_MB, MemoryTag::Core);
    const Allocator on_arena = Allocator::arena(arena);
    void* block = on_arena.allocate(64, 16);
    CHECK(on_arena.try_extend(block, 64, 96));

    const Allocator on_heap = Allocator::heap(MemoryTag::Core);
    void* heap_block = on_heap.allocate(64, 16);
    CHECK_FALSE(on_heap.try_extend(heap_block, 64, 96));
    on_heap.deallocate(heap_block, 64);
}

TEST_CASE("a pointer from outside the arena is never live and never extends") {
    Arena arena(1_MB, MemoryTag::Core);
    static_cast<void>(arena.push(64));
    void* foreign = AURORA_ALLOC(64, 16, MemoryTag::Core);
    CHECK_FALSE(arena.is_live(foreign, 64));
    CHECK_FALSE(arena.try_extend(foreign, 64, 128));
    heap::free(foreign, MemoryTag::Core);

    Arena other(1_MB, MemoryTag::Core);
    void* elsewhere = other.push(64);
    CHECK_FALSE(arena.is_live(elsewhere, 64));
    CHECK_FALSE(arena.try_extend(elsewhere, 64, 128));
}

TEST_CASE("is_live covers the whole block") {
    Arena arena(1_MB, MemoryTag::Core);
    auto* first = static_cast<u8*>(arena.push(32, 16));
    CHECK(arena.is_live(first, 32));
    CHECK(arena.is_live(first + 16, 16));
    CHECK_FALSE(arena.is_live(first, 33));
    CHECK_FALSE(arena.is_live(first + 16, 17));
}

} // TEST_SUITE
