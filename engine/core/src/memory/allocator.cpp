#include "core/memory/allocator.h"

#include "core/assert.h"
#include "core/memory/arena.h"
#include "core/memory/heap.h"

namespace aurora {

Allocator Allocator::heap(MemoryTag tag, std::source_location location) {
    return Allocator{Kind::Heap, nullptr, tag, location.file_name(), static_cast<i32>(location.line())};
}

Allocator Allocator::arena(Arena& source) {
    return Allocator{Kind::Arena, &source, source.tag(), nullptr, 0};
}

void* Allocator::allocate(usize size, usize alignment) const {
    if (kind_ == Kind::Arena) {
        return arena_->push(size, alignment);
    }
    void* const block = ::aurora::heap::alloc(size, alignment, tag_, file_, line_);
    if (block == nullptr) {
        AURORA_FATAL("heap [{}] out of memory: {} bytes, alignment {}", memory_tag_name(tag_), size, alignment);
    }
    return block;
}

bool Allocator::try_extend(void* block, usize old_size, usize new_size) const {
    return kind_ == Kind::Arena && arena_->try_extend(block, old_size, new_size);
}

void Allocator::deallocate(void* block, usize size) const {
    static_cast<void>(size);
    if (block == nullptr || kind_ == Kind::Arena) {
        return;
    }
    ::aurora::heap::free(block, tag_);
}

bool Allocator::is_live(const void* block, usize size) const {
    return block == nullptr || kind_ == Kind::Heap || arena_->is_live(block, size);
}

} // namespace aurora
