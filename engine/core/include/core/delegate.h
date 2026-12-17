#pragma once

#include "core/assert.h"
#include "core/containers/array.h"
#include "core/handle.h"
#include "core/memory/memory_tag.h"
#include "core/types.h"

#include <source_location>

namespace aurora {

struct DelegateSubscription; // tag type only
using DelegateHandle = Handle<DelegateSubscription>;

// A list of callbacks invoked together, for rare engine notifications. Callbacks are a function
// pointer plus a user pointer, so subscribing allocates nothing once the slot array has grown.
// Single owner on its thread; not copyable or movable, because subscribers keep handles into it.
// Call order is not specified.
template <typename... Args>
class Delegate {
public:
    using Fn = void (*)(void* user_data, Args... args);

    explicit Delegate(MemoryTag tag, std::source_location location = std::source_location::current())
        : slots_(tag, location) {}

    ~Delegate() {
        AURORA_ASSERT(live_count_ == 0, "delegate destroyed with {} live subscription(s)", live_count_);
    }

    Delegate(const Delegate&) = delete;
    Delegate& operator=(const Delegate&) = delete;
    Delegate(Delegate&&) = delete;
    Delegate& operator=(Delegate&&) = delete;

    // A subscription made during invoke() is first called by the next invoke().
    [[nodiscard]] DelegateHandle subscribe(Fn fn, void* user_data) {
        AURORA_ASSERT(fn != nullptr, "subscribe needs a function");
        if (fn == nullptr) {
            return {};
        }
        u32 index = 0;
        if (free_head_ != no_slot && !invoking_) {
            index      = free_head_;
            free_head_ = slots_[index].next_free;
        } else {
            index = static_cast<u32>(slots_.size());
            slots_.emplace_back();
        }
        Slot& slot     = slots_[index];
        slot.fn        = fn;
        slot.user_data = user_data;
        slot.next_free = no_slot;
        ++live_count_;
        return DelegateHandle{index, slot.generation};
    }

    // A stale or invalid handle asserts and is ignored. Allowed during invoke(): the callback
    // is not called afterwards, even in the current invoke().
    void unsubscribe(DelegateHandle handle) {
        const bool live = is_subscribed(handle);
        AURORA_ASSERT(live, "unsubscribe with a stale or invalid handle (index {}, generation {})", handle.index,
                      handle.generation);
        if (!live) {
            return;
        }
        Slot& slot      = slots_[handle.index];
        slot.fn         = nullptr;
        slot.user_data  = nullptr;
        slot.generation = slot.generation == max_generation ? 1 : slot.generation + 1;
        slot.next_free  = free_head_;
        free_head_      = handle.index;
        --live_count_;
    }

    bool is_subscribed(DelegateHandle handle) const {
        return handle.is_valid() && handle.index < slots_.size() && slots_[handle.index].fn != nullptr &&
               slots_[handle.index].generation == handle.generation;
    }

    // Calls every live callback once. Invoking again from inside a callback asserts and does nothing.
    void invoke(Args... args) {
        AURORA_ASSERT(!invoking_, "delegate invoked from inside its own callback");
        if (invoking_) {
            return;
        }
        invoking_ = true;
        const usize count = slots_.size(); // subscriptions added meanwhile go past this
        for (usize i = 0; i < count; ++i) {
            const Slot slot = slots_[i];   // by value: a callback may grow the array
            if (slot.fn != nullptr) {
                slot.fn(slot.user_data, args...);
            }
        }
        invoking_ = false;
    }

    usize live_count() const { return live_count_; }
    bool  empty() const { return live_count_ == 0; }

private:
    static constexpr u32 no_slot        = 0xFFFF'FFFF;
    static constexpr u32 max_generation = 0xFFFF'FFFF;

    struct Slot {
        Fn    fn         = nullptr;
        void* user_data  = nullptr;
        u32   generation = 1;
        u32   next_free  = no_slot;
    };

    Array<Slot> slots_;
    u32         free_head_  = no_slot;
    usize       live_count_ = 0;
    bool        invoking_   = false;
};

} // namespace aurora
