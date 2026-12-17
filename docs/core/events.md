# Events and delegates

Systems need to tell each other that something happened without calling each other directly. Aurora has two tools for that, and no global event bus:

| Tool | For | Example |
|---|---|---|
| `EventQueue<T>` | Many events of one type, produced in one phase and processed in the next | Key presses, window resizes, collisions, "entity died" |
| `Delegate<Args...>` | A rare notification that a few listeners react to immediately | "Device lost", "asset reloaded", "level unloaded" |

A global bus (any code publishes any event, any code subscribes) hides who talks to whom, leaves listeners dangling when their owners die, and makes the threading unclear. Both tools here have one owner, are typed, and say exactly when their data is valid.

## EventQueue

```cpp
#include "core/containers/event_queue.h"

struct KeyEvent { u32 scancode; bool pressed; };
EventQueue<KeyEvent> keys(MemoryTag::Core);

keys.push({30, true});                       // during the phase: platform code writes
keys.swap();                                 // phase boundary: written events become readable
for (const KeyEvent& key : keys.read()) {    // next phase: any number of readers
    ...
}
```

```cpp
template <typename T> class EventQueue {     // single owner; move-only
public:
    explicit EventQueue(MemoryTag tag);
    template <typename... Args> T& emplace(Args&&... args);
    void push(const T& event); void push(T&& event);
    std::span<const T> read() const;         // events written before the last swap(), in write order
    void swap();                             // written -> readable; the old readable events are destroyed
    void clear();                            // drops both buffers' events
    usize written_count() const; usize readable_count() const; MemoryTag tag() const;
};
```

### How it works

The queue has two buffers. Writers append to one; readers see the other. `swap()` hands the written events over to the readers and destroys the ones they already had, then the emptied buffer collects the next phase's events.

```
           phase k                        swap()                   phase k + 1
written:   [ e1 e2 e3 ]  ───────────────────────────────────>   readable: [ e1 e2 e3 ]
readable:  [ events of k-1 ]  ── destroyed, buffer reused ──>   written:  [ ]  <- new events
```

Every event is readable for exactly one phase, and every reader sees the same events: reading consumes nothing. An event written while readers iterate (for example, a reaction to another event) waits for the next phase, so a chain of reactions advances one phase at a time instead of looping inside one.

Who calls `swap()` is the queue's owner, at a phase boundary it chooses: the engine at frame start for platform events, and from the ECS onwards the scheduler between system phases.

### Guarantees and restrictions

- **One phase of latency, always.** An event is never seen in the phase that wrote it.
- **`read()` is valid until the next `swap()` or `clear()`.** Do not keep the span or pointers into it across a phase boundary; copy what must survive.
- **Memory:** two heap `Array`s under the owner's tag. `swap()` and `clear()` keep the capacity, so after the first frames a queue allocates nothing. The events are destroyed when dropped, so `T` may own resources, though plain data is the norm.
- **Threading:** single owner, no synchronization. Writers and readers are on the owner's thread. Several threads may read in a phase where nobody writes; queues between threads are a different tool (a single-producer single-consumer ring, planned for the IO thread).

## Delegate

```cpp
#include "core/delegate.h"

Delegate<u32, u32> resized(MemoryTag::Core);        // width, height

void on_resized(void* user_data, u32 width, u32 height) {
    static_cast<SwapChain*>(user_data)->resize(width, height);
}

DelegateHandle handle = resized.subscribe(&on_resized, &swap_chain);
resized.invoke(1920, 1080);                          // calls every subscriber now
resized.unsubscribe(handle);                         // before swap_chain goes away
```

```cpp
struct DelegateSubscription;
using DelegateHandle = Handle<DelegateSubscription>;  // index + generation

template <typename... Args> class Delegate {         // single owner; not copyable or movable
public:
    using Fn = void (*)(void* user_data, Args... args);
    explicit Delegate(MemoryTag tag);
    ~Delegate();                                      // asserts if subscriptions are still live
    [[nodiscard]] DelegateHandle subscribe(Fn fn, void* user_data);
    void unsubscribe(DelegateHandle handle);          // stale or invalid: asserts, ignored
    bool is_subscribed(DelegateHandle handle) const;
    void invoke(Args... args);
    usize live_count() const; bool empty() const;
};
```

### How it works

Subscriptions are slots in an `Array`: a function pointer, a user pointer and a generation. `subscribe` takes a free slot (or appends one) and returns its index and generation. `unsubscribe` clears the slot, increments its generation and puts it on a free list, so a handle kept after unsubscribing no longer matches: using it asserts instead of removing someone else's subscription. The same scheme as [`HandlePool`](containers/handle-pool.md), without its fixed reservation.

A callback is a plain function plus a `void*`, the same shape as console commands: subscribing never allocates beyond the slot array, and there is no hidden copy of a lambda's captures.

### Changes during `invoke`

| Inside a callback | Result |
|---|---|
| `unsubscribe` (itself or another) | Allowed; that callback is not called again, even later in the same `invoke` |
| `subscribe` | Allowed; the new callback is first called by the next `invoke` |
| `invoke` on the same delegate | Asserts and does nothing |

### Guarantees and restrictions

- **Call order is not specified.** Subscribers must not depend on each other's order; if they do, they need a different design (an explicit sequence of calls).
- **Subscribers unsubscribe before they die,** and the delegate must outlive its subscribers: destroying a delegate with live subscriptions asserts, because the handles its subscribers hold would point into a destroyed object.
- **A handle from another delegate of the same type is not detected** if its index and generation happen to match a live slot. Keep each handle next to the delegate it came from.
- **Arguments** are passed to each callback as given to `invoke`; prefer small values or `const&`.
- **Memory:** one heap `Array` of slots under the owner's tag; freed slots are reused, so subscribing and unsubscribing in a loop does not grow it.
- **Threading:** single owner. `subscribe`, `unsubscribe` and `invoke` happen on the owner's thread, and callbacks run on it.

## How other engines do it

Bevy has the closest model to `EventQueue`: since 0.17 it calls these buffered events *messages*. Its `Messages<T>` also swaps two buffers every update, but each `MessageReader` keeps a cursor and reads both buffers, so a reader can see a message in the same update it was written, and messages live for two updates. Aurora keeps one shared view and no cursors, at the cost of one phase of latency. Unreal's multicast delegates (`DECLARE_MULTICAST_DELEGATE`) and Godot's signals correspond to `Delegate`: both bind objects and methods through their reflection or binding systems and allow any number of listeners; Godot's signals are declared by name and connected to callables. Unity's C# events are multicast delegates of the language.

## Implementation notes

- `core/include/core/containers/event_queue.h`, `core/include/core/delegate.h` (header only).
- Tests: `tests/core/event_queue_tests.cpp` (phase order, shared reads, events written while reading, element lifetimes through `swap`/`clear`/destruction, no allocation in steady state, moves) and `tests/core/delegate_tests.cpp` (stale handles and generations, self-unsubscribe, subscribing during `invoke`, slot reuse not happening inside `invoke`, reentrant `invoke`, live subscriptions at destruction, reference arguments, memory under tags).

## Status

Implemented. Deferred: events between threads (the SPSC queue), per-reader cursors, a delegate with a guaranteed call order, scoped subscriptions that unsubscribe on destruction.
