# Pool

`Pool` is an allocator for raw blocks of one size, freed one by one and referenced by pointer. It hands out bytes and never constructs objects. For typed objects referenced from other systems, use the container [`HandlePool<T>`](../containers/handle-pool.md).


```cpp
#include "core/memory/pool.h"

Pool nodes(sizeof(Node), alignof(Node), 100'000, MemoryTag::Core);
void* block = nodes.alloc();
Node* node  = new (block) Node{};   // the pool hands out raw memory
...
node->~Node();
nodes.free(node);
```

```cpp
class Pool {                                    // one owner; not copyable or movable
public:
    Pool(usize block_size, usize block_alignment, usize max_blocks, MemoryTag tag);
    ~Pool();                                    // asserts if blocks are still live
    [[nodiscard]] void* alloc();
    void free(void* block);
    usize live_count() const; usize capacity() const; usize block_size() const; usize stride() const;
};
```

## How it works

The pool carves a `VirtualBuffer` into blocks of equal size. A freed block stores the pointer to the next free block inside itself (an **intrusive free list**), so the pool needs no memory of its own to track free blocks. Every block is therefore at least the size of a pointer.

```
[ used ][ free ]->[ free ]->[ used ][ free ]-> null
          ^ head
```

Allocation pops the head; free pushes onto it. Both are constant time. The most recently freed block is reused first, which is good for the cache.

## Guarantees and restrictions

- **Blocks are raw memory.** No constructors or destructors run; use placement `new` and call the destructor yourself, or prefer a [`HandlePool`](../containers/handle-pool.md) for typed objects.
- **`free` rejects foreign pointers** (outside the pool, or not at the start of a block) in every build: it asserts and ignores them. `nullptr` is ignored.
- **Double frees are detected in Debug** with one bit per block, and freed blocks are filled with `0xDD`.
- **A full pool is fatal.**
- **One owner, no synchronization.**

## How other engines do it

Godot's `PagedAllocator` is a pool of fixed-size blocks with an optional lock chosen by a template parameter. Unreal's TaskGraph allocates tasks from a lock-free fixed-size allocator with per-thread caches, because tasks are created on one thread and destroyed on another.

## Implementation notes

- The stride is the block size rounded up to the alignment, and at least a pointer, so a free block can hold the free-list link.
- `core/include/core/memory/pool.h`, `core/src/memory/pool.cpp`. Tests: `tests/core/pool_tests.cpp`.

## Status

Implemented. Deferred: a typed `Pool<T>`, thread-safe pools (with the job system).
