#pragma once

#include "core/assert.h"
#include "core/memory/allocator.h"
#include "core/memory/memory_tag.h"
#include "core/types.h"

#include <new>
#include <source_location>
#include <span>
#include <type_traits>
#include <utility>

namespace aurora {

// Growable contiguous array. Its bytes come from the Allocator it was constructed with (the tagged
// heap by default). Growing moves the elements, except on an arena whose last push is this array's
// block; callers must still treat any call that may grow as invalidating pointers and spans.
// One owner, no internal synchronization. Move-only.
template <typename T>
class Array {
    static_assert(std::is_nothrow_move_constructible_v<T>, "growth moves elements: T needs a nothrow move constructor");
    static_assert(std::is_nothrow_destructible_v<T>);

public:
    static constexpr usize min_capacity = 4;

    explicit Array(Allocator allocator) : allocator_(allocator) {}

    explicit Array(MemoryTag tag, std::source_location location = std::source_location::current())
        : allocator_(Allocator::heap(tag, location)) {}

    ~Array() { release(); }

    Array(const Array&) = delete;
    Array& operator=(const Array&) = delete;

    Array(Array&& other) noexcept
        : allocator_(other.allocator_),
          data_(std::exchange(other.data_, nullptr)),
          size_(std::exchange(other.size_, 0)),
          capacity_(std::exchange(other.capacity_, 0)) {}

    // The allocator moves with the elements.
    Array& operator=(Array&& other) noexcept {
        if (this != &other) {
            release();
            allocator_ = other.allocator_;
            data_      = std::exchange(other.data_, nullptr);
            size_      = std::exchange(other.size_, 0);
            capacity_  = std::exchange(other.capacity_, 0);
        }
        return *this;
    }

    // Arguments may refer to elements of this array, even when it grows.
    template <typename... Args>
    T& emplace_back(Args&&... args) {
        if (size_ < capacity_) {
            T* element = ::new (static_cast<void*>(data_ + size_)) T(std::forward<Args>(args)...);
            ++size_;
            return *element;
        }
        check_live();
        const usize new_capacity = grown_capacity(size_ + 1);
        if (extend_in_place(new_capacity)) {
            T* element = ::new (static_cast<void*>(data_ + size_)) T(std::forward<Args>(args)...);
            ++size_;
            return *element;
        }
        T* const    new_data     = allocate(new_capacity);
        T* const    element      = ::new (static_cast<void*>(new_data + size_)) T(std::forward<Args>(args)...);
        move_into(new_data);
        allocator_.deallocate(data_, capacity_ * sizeof(T));
        data_     = new_data;
        capacity_ = new_capacity;
        ++size_;
        return *element;
    }

    void push_back(const T& value) { emplace_back(value); }
    void push_back(T&& value) { emplace_back(std::move(value)); }

    void pop_back() {
        AURORA_ASSERT(size_ > 0, "pop_back on an empty array");
        if (size_ == 0) {
            return;
        }
        --size_;
        data_[size_].~T();
    }

    // The last element moves into `index`; order is not kept.
    void swap_remove(usize index)
        requires std::is_nothrow_move_assignable_v<T>
    {
        AURORA_ASSERT(index < size_, "swap_remove index {} out of range [0, {})", index, size_);
        if (index >= size_) {
            return;
        }
        const usize last = size_ - 1;
        if (index != last) {
            data_[index] = std::move(data_[last]);
        }
        data_[last].~T();
        --size_;
    }

    // Destroys the elements and keeps the memory.
    void clear() {
        destroy_range(0, size_);
        size_ = 0;
    }

    void reserve(usize count) {
        if (count <= capacity_) {
            return;
        }
        check_live();
        if (extend_in_place(count)) {
            return;
        }
        T* const new_data = allocate(count);
        move_into(new_data);
        allocator_.deallocate(data_, capacity_ * sizeof(T));
        data_     = new_data;
        capacity_ = count;
    }

    // New elements are value-initialized.
    void resize(usize count)
        requires std::is_default_constructible_v<T>
    {
        if (count < size_) {
            destroy_range(count, size_);
            size_ = count;
            return;
        }
        if (count > capacity_) {
            reserve(grown_capacity(count));
        }
        for (; size_ < count; ++size_) {
            ::new (static_cast<void*>(data_ + size_)) T();
        }
    }

    T& operator[](usize index) {
        AURORA_ASSERT(index < size_, "index {} out of range [0, {})", index, size_);
        return data_[index];
    }

    const T& operator[](usize index) const {
        AURORA_ASSERT(index < size_, "index {} out of range [0, {})", index, size_);
        return data_[index];
    }

    T& back() {
        AURORA_ASSERT(size_ > 0, "back on an empty array");
        return data_[size_ - 1];
    }

    const T& back() const {
        AURORA_ASSERT(size_ > 0, "back on an empty array");
        return data_[size_ - 1];
    }

    T*       data() { return data_; }
    const T* data() const { return data_; }
    T*       begin() { return data_; }
    T*       end() { return data_ + size_; }
    const T* begin() const { return data_; }
    const T* end() const { return data_ + size_; }

    std::span<T>       span() { return {data_, size_}; }
    std::span<const T> span() const { return {data_, size_}; }

    usize            size() const { return size_; }
    usize            capacity() const { return capacity_; }
    bool             empty() const { return size_ == 0; }
    MemoryTag        tag() const { return allocator_.tag(); }
    const Allocator& allocator() const { return allocator_; }

private:
    static constexpr usize max_count = static_cast<usize>(-1) / sizeof(T);

    // A request above max_count comes back unchanged, so allocate() reports it instead of looping.
    usize grown_capacity(usize required) const {
        if (required > max_count) {
            return required;
        }
        usize grown = capacity_ < min_capacity ? min_capacity : capacity_;
        while (grown < required) {
            grown = grown > max_count / 2 ? max_count : grown * 2;
        }
        return grown;
    }

    T* allocate(usize count) const {
        if (count > max_count) {
            AURORA_FATAL("array [{}] too large: {} elements of {} bytes", memory_tag_name(tag()), count, sizeof(T));
        }
        return static_cast<T*>(allocator_.allocate(count * sizeof(T), alignof(T)));
    }

    // Before growing: an arena rewound under this live array may already have handed its memory to
    // someone else. Assert, then drop the elements without running destructors and start empty.
    void check_live() {
        const bool live = allocator_.is_live(data_, capacity_ * sizeof(T));
        AURORA_ASSERT(live, "array [{}]: its arena was rewound while the array was alive", memory_tag_name(tag()));
        if (!live) {
            data_     = nullptr;
            size_     = 0;
            capacity_ = 0;
        }
    }

    // On an arena whose last push is this array's block, grows without moving anything.
    bool extend_in_place(usize new_capacity) {
        if (data_ == nullptr || new_capacity > max_count) {
            return false;
        }
        if (!allocator_.try_extend(data_, capacity_ * sizeof(T), new_capacity * sizeof(T))) {
            return false;
        }
        capacity_ = new_capacity;
        return true;
    }

    // Moves the elements into `destination` and destroys the originals.
    void move_into(T* destination) {
        for (usize i = 0; i < size_; ++i) {
            ::new (static_cast<void*>(destination + i)) T(std::move(data_[i]));
            data_[i].~T();
        }
    }

    void destroy_range(usize first, usize last) {
        if constexpr (!std::is_trivially_destructible_v<T>) {
            for (usize i = first; i < last; ++i) {
                data_[i].~T();
            }
        }
    }

    // An arena rewound under a live array leaves its elements in recycled memory: their
    // destructors must not run.
    void release() {
        const usize bytes = capacity_ * sizeof(T);
        const bool  live  = allocator_.is_live(data_, bytes);
        AURORA_ASSERT(live, "array [{}]: its arena was rewound while the array was alive", memory_tag_name(tag()));
        if (live) {
            destroy_range(0, size_);
            allocator_.deallocate(data_, bytes);
        }
        data_     = nullptr;
        size_     = 0;
        capacity_ = 0;
    }

    Allocator allocator_;
    T*        data_     = nullptr;
    usize     size_     = 0;
    usize     capacity_ = 0;
};

} // namespace aurora
