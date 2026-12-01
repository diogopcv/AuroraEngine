#pragma once

#include "core/memory/memory_tag.h"
#include "core/types.h"

#include <source_location>

namespace aurora {

class Arena;

// Where a container's bytes come from: the tagged heap or an arena. A small value with a closed
// set of sources and no virtual calls; a container keeps the one it was constructed with.
class Allocator {
public:
    // Heap blocks counted under `tag`, with the callsite where the allocator was made.
    static Allocator heap(MemoryTag tag, std::source_location location = std::source_location::current());

    // Blocks pushed on `source` and freed only when the arena rewinds. The container must be
    // destroyed before that, and stays on the arena's owner thread.
    static Allocator arena(Arena& source);

    // Fatal when the source is exhausted.
    [[nodiscard]] void* allocate(usize size, usize alignment) const;

    // Grows `block` without moving it: true only on an arena whose last push is `block`. The heap
    // always returns false, so the caller allocates a new block and moves.
    [[nodiscard]] bool try_extend(void* block, usize old_size, usize new_size) const;

    // Heap: frees the block. Arena: does nothing; the arena frees in bulk.
    void deallocate(void* block, usize size) const;

    // False only for an arena block that the arena has already rewound past.
    bool is_live(const void* block, usize size) const;

    bool      is_arena() const { return kind_ == Kind::Arena; }
    MemoryTag tag() const { return tag_; }

private:
    enum class Kind : u8 { Heap, Arena };

    Allocator(Kind kind, Arena* arena, MemoryTag tag, const char* file, i32 line)
        : arena_(arena), file_(file), line_(line), tag_(tag), kind_(kind) {}

    Arena*      arena_;
    const char* file_;
    i32         line_;
    MemoryTag   tag_;
    Kind        kind_;
};

} // namespace aurora
