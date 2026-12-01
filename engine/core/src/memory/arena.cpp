#include "core/memory/arena.h"

#include "core/assert.h"
#include "core/memory/align.h"

#include <algorithm>
#include <cstring>

namespace aurora {

Arena::Arena(usize reserve_bytes, MemoryTag tag) {
    if (!buffer_.reserve(reserve_bytes, tag)) {
        AURORA_FATAL("arena [{}] could not reserve {} bytes of address space", memory_tag_name(tag), reserve_bytes);
    }
}

void* Arena::push(usize size, usize alignment) {
    AURORA_ASSERT(is_power_of_two(alignment), "alignment {} is not a power of two", alignment);
    if (!is_power_of_two(alignment)) {
        alignment = default_alignment;
    }

    const uptr  base     = reinterpret_cast<uptr>(buffer_.data());
    const usize start    = align_up(base + position_, alignment) - base;
    const usize capacity = buffer_.capacity();
    if (start > capacity || size > capacity - start) {
        AURORA_FATAL("arena [{}] exhausted: capacity {} bytes, used {}, requested {} (alignment {})",
                     memory_tag_name(tag()), capacity, position_, size, alignment);
    }

    advance_to(start + size);
    return buffer_.data() + start;
}

bool Arena::try_extend(void* block, usize old_size, usize new_size) {
    AURORA_ASSERT(new_size >= old_size, "try_extend cannot shrink: {} bytes to {}", old_size, new_size);
    if (block == nullptr || new_size < old_size) {
        return false;
    }
    // Integers, not pointers: `block` may come from anywhere, and comparing or subtracting pointers
    // into different objects is unspecified or undefined.
    const uptr address = reinterpret_cast<uptr>(block);
    const uptr base    = reinterpret_cast<uptr>(buffer_.data());
    if (address < base || address - base > position_) {
        return false;
    }
    const usize start = static_cast<usize>(address - base);
    if (old_size != position_ - start) {
        return false;
    }

    const usize capacity = buffer_.capacity();
    if (new_size > capacity - start) {
        AURORA_FATAL("arena [{}] exhausted: capacity {} bytes, used {}, extending a block of {} to {}",
                     memory_tag_name(tag()), capacity, position_, old_size, new_size);
    }
    advance_to(start + new_size);
    return true;
}

void Arena::advance_to(usize end) {
    if (end > buffer_.committed()) {
        const usize target = std::min(align_up(end, commit_chunk), buffer_.capacity());
        if (!buffer_.ensure_committed(target)) {
            AURORA_FATAL("arena [{}] out of memory: could not commit {} bytes", memory_tag_name(tag()), target);
        }
    }
    position_   = end;
    high_water_ = std::max(high_water_, end);
}

void Arena::rewind(ArenaMark mark) {
    AURORA_ASSERT(mark.position <= position_, "rewinding forward: mark {} is past position {}", mark.position, position_);
    if (mark.position > position_) {
        return;
    }
    if constexpr (AURORA_DEBUG) {
        std::memset(buffer_.data() + mark.position, 0xDD, position_ - mark.position);
    }
    position_ = mark.position;
}

ScratchScope scratch(const Arena* conflict) {
    thread_local Arena arenas[2] = {
        Arena(scratch_reserve_bytes, MemoryTag::Scratch),
        Arena(scratch_reserve_bytes, MemoryTag::Scratch),
    };
    return ScratchScope(&arenas[0] == conflict ? arenas[1] : arenas[0]);
}

} // namespace aurora
