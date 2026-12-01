#pragma once

#include "core/assert.h"
#include "core/hash.h"
#include "core/memory/align.h"
#include "core/memory/allocator.h"
#include "core/memory/memory_tag.h"
#include "core/types.h"

#include <concepts>
#include <cstring>
#include <new>
#include <source_location>
#include <type_traits>
#include <utility>

namespace aurora {

template <typename K>
concept HashKey = std::is_trivially_copyable_v<K> && std::equality_comparable<K> && requires(const K& key) {
    { hash_value(key) } -> std::same_as<u64>;
};

// Open addressing with linear probing over a power-of-two table, at most 3/4 full, in one block
// from the Allocator the map was constructed with (the tagged heap by default).
// Erase shifts later entries back, so there are no tombstones. Insert and erase invalidate
// pointers to values; iteration order is unspecified. One owner, no internal synchronization.
// Move-only.
template <HashKey K, typename V>
class HashMap {
    static_assert(std::is_nothrow_move_constructible_v<V>, "rehash and erase move values: V needs a nothrow move constructor");
    static_assert(std::is_nothrow_destructible_v<V>);

public:
    static constexpr usize min_capacity = 8;

    explicit HashMap(Allocator allocator) : allocator_(allocator) {}

    explicit HashMap(MemoryTag tag, std::source_location location = std::source_location::current())
        : allocator_(Allocator::heap(tag, location)) {}

    ~HashMap() { release(); }

    HashMap(const HashMap&) = delete;
    HashMap& operator=(const HashMap&) = delete;

    HashMap(HashMap&& other) noexcept : allocator_(other.allocator_) { take(other); }

    HashMap& operator=(HashMap&& other) noexcept {
        if (this != &other) {
            release();
            allocator_ = other.allocator_;
            take(other);
        }
        return *this;
    }

    // nullptr when absent.
    V* find(const K& key) {
        const usize slot = find_slot(key);
        return slot == npos ? nullptr : values_ + slot;
    }

    const V* find(const K& key) const {
        const usize slot = find_slot(key);
        return slot == npos ? nullptr : values_ + slot;
    }

    bool contains(const K& key) const { return find_slot(key) != npos; }

    // Constructs the value only when the key is absent. Returns the value and whether it
    // was inserted. Arguments may refer to values of this map, even when it grows.
    template <typename... Args>
    std::pair<V*, bool> try_emplace(const K& key, Args&&... args) {
        const usize existing = find_slot(key);
        if (existing != npos) {
            return {values_ + existing, false};
        }
        if (needs_growth(size_ + 1)) {
            V value(std::forward<Args>(args)...);
            rehash(grown_capacity(size_ + 1));
            return {insert_new(key, std::move(value)), true};
        }
        return {insert_new(key, std::forward<Args>(args)...), true};
    }

    // Returns false when the key was absent.
    bool erase(const K& key) {
        usize hole = find_slot(key);
        if (hole == npos) {
            return false;
        }
        values_[hole].~V();
        for (usize next = (hole + 1) & mask(); states_[next] != 0; next = (next + 1) & mask()) {
            const usize home = hash_value(keys_[next]) & mask();
            // The entry may move back only if its home is not inside (hole, next], cyclically.
            const bool home_after_hole = hole < next ? (home > hole && home <= next) : (home > hole || home <= next);
            if (home_after_hole) {
                continue;
            }
            keys_[hole] = keys_[next];
            ::new (static_cast<void*>(values_ + hole)) V(std::move(values_[next]));
            values_[next].~V();
            hole = next;
        }
        states_[hole] = 0;
        --size_;
        return true;
    }

    // f(const K&, V&) for every entry, in unspecified order. f must not insert or erase.
    template <typename F>
    void for_each(F&& f) {
        for (usize i = 0; i < capacity_; ++i) {
            if (states_[i] != 0) {
                f(static_cast<const K&>(keys_[i]), values_[i]);
            }
        }
    }

    template <typename F>
    void for_each(F&& f) const {
        for (usize i = 0; i < capacity_; ++i) {
            if (states_[i] != 0) {
                f(static_cast<const K&>(keys_[i]), static_cast<const V&>(values_[i]));
            }
        }
    }

    // After reserve(n), n entries fit without rehashing.
    void reserve(usize count) {
        if (needs_growth(count)) {
            rehash(grown_capacity(count));
        }
    }

    // Destroys the entries and keeps the memory.
    void clear() {
        destroy_entries();
        size_ = 0;
    }

    usize            size() const { return size_; }
    usize            capacity() const { return capacity_; }
    bool             empty() const { return size_ == 0; }
    MemoryTag        tag() const { return allocator_.tag(); }
    const Allocator& allocator() const { return allocator_; }

private:
    void destroy_entries() {
        for (usize i = 0; i < capacity_; ++i) {
            if (states_[i] != 0) {
                values_[i].~V();
                states_[i] = 0;
            }
        }
    }

    static constexpr usize npos = static_cast<usize>(-1);
    static constexpr usize max_capacity = usize{1} << 40;

    usize mask() const { return capacity_ - 1; }

    bool needs_growth(usize count) const { return count > capacity_ - capacity_ / 4; }

    static usize grown_capacity(usize count) {
        usize grown = min_capacity;
        while (count > grown - grown / 4) {
            if (grown >= max_capacity) {
                AURORA_FATAL("hash map too large: {} entries", count);
            }
            grown *= 2;
        }
        return grown;
    }

    usize find_slot(const K& key) const {
        if (size_ == 0) {
            return npos;
        }
        for (usize i = hash_value(key) & mask(); states_[i] != 0; i = (i + 1) & mask()) {
            if (keys_[i] == key) {
                return i;
            }
        }
        return npos;
    }

    // The key is absent and there is room.
    template <typename... Args>
    V* insert_new(const K& key, Args&&... args) {
        usize i = hash_value(key) & mask();
        while (states_[i] != 0) {
            i = (i + 1) & mask();
        }
        ::new (static_cast<void*>(keys_ + i)) K(key);
        V* value = ::new (static_cast<void*>(values_ + i)) V(std::forward<Args>(args)...);
        states_[i] = 1;
        ++size_;
        return value;
    }

    struct Layout {
        usize values_offset;
        usize states_offset;
        usize bytes;
    };

    static Layout layout(usize capacity) {
        const usize values_offset = align_up(capacity * sizeof(K), alignof(V));
        const usize states_offset = values_offset + capacity * sizeof(V);
        return {values_offset, states_offset, states_offset + capacity};
    }

    static constexpr usize block_alignment = alignof(K) > alignof(V) ? alignof(K) : alignof(V);

    void rehash(usize new_capacity) {
        const Layout l = layout(new_capacity);
        u8* const block = static_cast<u8*>(allocator_.allocate(l.bytes, block_alignment));
        std::memset(block + l.states_offset, 0, new_capacity);

        K* const     old_keys     = keys_;
        V* const     old_values   = values_;
        u8* const    old_states   = states_;
        const usize  old_capacity = capacity_;

        keys_     = reinterpret_cast<K*>(block);
        values_   = reinterpret_cast<V*>(block + l.values_offset);
        states_   = block + l.states_offset;
        capacity_ = new_capacity;
        size_     = 0;

        for (usize i = 0; i < old_capacity; ++i) {
            if (old_states[i] != 0) {
                insert_new(old_keys[i], std::move(old_values[i]));
                old_values[i].~V();
            }
        }
        allocator_.deallocate(old_keys, old_capacity == 0 ? 0 : layout(old_capacity).bytes);
    }

    void take(HashMap& other) {
        keys_     = std::exchange(other.keys_, nullptr);
        values_   = std::exchange(other.values_, nullptr);
        states_   = std::exchange(other.states_, nullptr);
        size_     = std::exchange(other.size_, 0);
        capacity_ = std::exchange(other.capacity_, 0);
    }

    // An arena rewound under a live map leaves its entries in recycled memory: their destructors
    // must not run.
    void release() {
        const usize bytes = capacity_ == 0 ? 0 : layout(capacity_).bytes;
        const bool  live  = allocator_.is_live(keys_, bytes);
        AURORA_ASSERT(live, "hash map [{}]: its arena was rewound while the map was alive", memory_tag_name(tag()));
        if (live) {
            destroy_entries();
            allocator_.deallocate(keys_, bytes);
        }
        size_     = 0;
        keys_     = nullptr;
        values_   = nullptr;
        states_   = nullptr;
        capacity_ = 0;
    }

    Allocator allocator_;
    K*        keys_     = nullptr;   // start of the single block
    V*        values_   = nullptr;
    u8*       states_   = nullptr;   // 0 empty, 1 full
    usize     size_     = 0;
    usize     capacity_ = 0;
};

} // namespace aurora
