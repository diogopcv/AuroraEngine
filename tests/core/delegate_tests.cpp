#include "test/aurora_test.h"

#include "core/delegate.h"
#include "core/memory/heap.h"

#include <algorithm>
#include <vector>

using namespace aurora;

namespace {

struct Listener {
    std::vector<i32> received;
};

void record(void* user_data, i32 width, i32 height) {
    static_cast<Listener*>(user_data)->received.push_back(width * 1000 + height);
}

using ResizeDelegate = Delegate<i32, i32>;

struct SelfRemover {
    ResizeDelegate* delegate = nullptr;
    DelegateHandle  handle;
    i32             calls = 0;
};

void remove_self(void* user_data, i32, i32) {
    auto* self = static_cast<SelfRemover*>(user_data);
    ++self->calls;
    self->delegate->unsubscribe(self->handle);
}

struct Subscriber {
    ResizeDelegate* delegate = nullptr;
    Listener        late;
    DelegateHandle  late_handle;
    i32             calls = 0;
};

void subscribe_another(void* user_data, i32, i32) {
    auto* self = static_cast<Subscriber*>(user_data);
    ++self->calls;
    if (!self->late_handle.is_valid()) {
        self->late_handle = self->delegate->subscribe(&record, &self->late);
    }
}

struct Reentrant {
    ResizeDelegate* delegate = nullptr;
    i32             calls = 0;
};

void invoke_again(void* user_data, i32 width, i32 height) {
    auto* self = static_cast<Reentrant*>(user_data);
    ++self->calls;
    CHECK_ASSERTS(self->delegate->invoke(width, height));
}

void reference_arg(void* user_data, const std::vector<i32>& values) {
    *static_cast<usize*>(user_data) += values.size();
}

} // namespace

TEST_SUITE("delegate") {

TEST_CASE("invoke calls every subscriber with the arguments") {
    ResizeDelegate resized(MemoryTag::Core);
    Listener       a;
    Listener       b;
    const DelegateHandle ha = resized.subscribe(&record, &a);
    const DelegateHandle hb = resized.subscribe(&record, &b);
    CHECK(resized.live_count() == 2);

    resized.invoke(1920, 1080);
    CHECK(a.received == std::vector<i32>{1921080});
    CHECK(b.received == std::vector<i32>{1921080});

    resized.unsubscribe(ha);
    resized.unsubscribe(hb);
    CHECK(resized.empty());
}

TEST_CASE("a stale handle is detected and a reused slot gets a new generation") {
    ResizeDelegate       resized(MemoryTag::Core);
    Listener             a;
    const DelegateHandle first = resized.subscribe(&record, &a);
    CHECK(resized.is_subscribed(first));
    resized.unsubscribe(first);
    CHECK_FALSE(resized.is_subscribed(first));

    const DelegateHandle second = resized.subscribe(&record, &a);
    CHECK(second.index == first.index);
    CHECK(second.generation != first.generation);
    CHECK_FALSE(resized.is_subscribed(first));

    CHECK_ASSERTS(resized.unsubscribe(first));
    CHECK(resized.is_subscribed(second)); // the stale unsubscribe did not touch the new one
    CHECK_ASSERTS(resized.unsubscribe(DelegateHandle{}));
    CHECK_ASSERTS(resized.unsubscribe(DelegateHandle{99, 1}));

    resized.unsubscribe(second);
}

TEST_CASE("a callback may unsubscribe itself and is not called again") {
    ResizeDelegate resized(MemoryTag::Core);
    SelfRemover    once{&resized, {}, 0};
    Listener       other;
    once.handle = resized.subscribe(&remove_self, &once);
    const DelegateHandle h = resized.subscribe(&record, &other);

    resized.invoke(1, 2);
    resized.invoke(3, 4);
    CHECK(once.calls == 1);
    CHECK(other.received.size() == 2);
    resized.unsubscribe(h);
}

TEST_CASE("a subscription made during invoke starts with the next invoke") {
    ResizeDelegate resized(MemoryTag::Core);
    Subscriber     subscriber{&resized, {}, {}, 0};
    const DelegateHandle h = resized.subscribe(&subscribe_another, &subscriber);

    resized.invoke(1, 1);
    CHECK(subscriber.late.received.empty());
    resized.invoke(2, 2);
    CHECK(subscriber.late.received == std::vector<i32>{2002});

    resized.unsubscribe(subscriber.late_handle);
    resized.unsubscribe(h);
}

TEST_CASE("a subscription made during invoke does not reuse a slot freed in the same invoke") {
    ResizeDelegate resized(MemoryTag::Core);
    SelfRemover    remover{&resized, {}, 0};
    Subscriber     subscriber{&resized, {}, {}, 0};
    remover.handle = resized.subscribe(&remove_self, &remover);      // slot 0, freed during invoke
    const DelegateHandle h = resized.subscribe(&subscribe_another, &subscriber);

    resized.invoke(5, 5);
    CHECK(subscriber.late.received.empty());
    CHECK(subscriber.late_handle.index == 2);

    resized.unsubscribe(subscriber.late_handle);
    resized.unsubscribe(h);
}

TEST_CASE("invoking from inside a callback asserts and does nothing") {
    ResizeDelegate resized(MemoryTag::Core);
    Reentrant      reentrant{&resized, 0};
    const DelegateHandle h = resized.subscribe(&invoke_again, &reentrant);
    resized.invoke(1, 1);
    CHECK(reentrant.calls == 1);
    resized.unsubscribe(h);
}

TEST_CASE("destroying a delegate with live subscriptions asserts") {
    Listener a;
    CHECK_ASSERTS([&] {
        ResizeDelegate resized(MemoryTag::Core);
        static_cast<void>(resized.subscribe(&record, &a));
    }());
}

TEST_CASE("subscribing a null function asserts and returns an invalid handle") {
    ResizeDelegate resized(MemoryTag::Core);
    DelegateHandle handle;
    CHECK_ASSERTS(handle = resized.subscribe(nullptr, nullptr));
    CHECK_FALSE(handle.is_valid());
    CHECK(resized.empty());
}

TEST_CASE("arguments may be references") {
    Delegate<const std::vector<i32>&> changed(MemoryTag::Core);
    usize total = 0;
    const DelegateHandle h = changed.subscribe(&reference_arg, &total);
    const std::vector<i32> values{1, 2, 3};
    changed.invoke(values);
    CHECK(total == 3);
    changed.unsubscribe(h);
}

TEST_CASE("slots are counted under the tag, reused, and freed with the delegate") {
    const heap::TagStats before = heap::stats(MemoryTag::Debug);
    {
        ResizeDelegate resized(MemoryTag::Debug);
        Listener       a;
        CHECK(heap::stats(MemoryTag::Debug).total_allocations == before.total_allocations);
        for (i32 i = 0; i < 1000; ++i) {
            const DelegateHandle h = resized.subscribe(&record, &a);
            resized.unsubscribe(h);
        }
        CHECK(heap::stats(MemoryTag::Debug).total_allocations == before.total_allocations + 1);
    }
    CHECK(heap::stats(MemoryTag::Debug).live_blocks == before.live_blocks);
}

} // TEST_SUITE
