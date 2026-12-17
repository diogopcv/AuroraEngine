#pragma once

#include "core/containers/array.h"
#include "core/memory/memory_tag.h"
#include "core/types.h"

#include <source_location>
#include <span>
#include <utility>

namespace aurora {

// Typed events written in one phase and read in the next. Two buffers: writers append to one,
// readers see the other, and swap() at the phase boundary hands the written events over and
// drops the ones already read. Every reader sees the same events; nobody consumes them.
// Single owner on its thread; move-only. Both buffers are heap Arrays under `tag` and keep
// their capacity, so a queue in steady state allocates nothing.
template <typename T>
class EventQueue {
public:
    explicit EventQueue(MemoryTag tag, std::source_location location = std::source_location::current())
        : written_(tag, location), readable_(tag, location) {}

    // Writers, during the phase. Arguments may refer to readable events.
    template <typename... Args>
    T& emplace(Args&&... args) {
        return written_.emplace_back(std::forward<Args>(args)...);
    }

    void push(const T& event) { written_.emplace_back(event); }
    void push(T&& event) { written_.emplace_back(std::move(event)); }

    // Events written before the last swap(), in write order. Valid until the next swap().
    std::span<const T> read() const { return {readable_.data(), readable_.size()}; }

    // Phase boundary: written events become readable; the previous readable ones are destroyed.
    void swap() {
        readable_.clear();
        std::swap(readable_, written_);
    }

    // Drops both buffers' events (for example when a level unloads); keeps the memory.
    void clear() {
        written_.clear();
        readable_.clear();
    }

    usize written_count() const { return written_.size(); }
    usize readable_count() const { return readable_.size(); }
    MemoryTag tag() const { return written_.tag(); }

private:
    Array<T> written_;
    Array<T> readable_;
};

} // namespace aurora
