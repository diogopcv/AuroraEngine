# Memory: choosing an allocator

Aurora has no garbage collector. Every allocation has an **owner** that frees it and a **lifetime pattern**, and the lifetime pattern chooses the allocator.

An **allocator** hands out bytes and takes them back; it never constructs objects. Objects of a type live in a **container**, which gets its bytes from an allocator or from a reserved range of pages: choosing a container is a separate question, answered in [Containers](../containers/README.md).

## The question to ask

> Who owns these bytes, and when are they freed?

| Lifetime pattern | Use | Typical data |
|---|---|---|
| Variable size, arbitrary lifetime: **the default** | The heap: [`AURORA_ALLOC`](heap.md) with the owner's tag, or a container on [`Allocator::heap`](allocator.md) | Asset payloads, IO buffers, registries, command lists |
| Only during this function or scope | [`scratch()`](arena.md#scratch-arenas), or a container on [`Allocator::arena`](allocator.md) | Temporary lists, intermediate buffers, string building |
| This frame, passed between systems | [`ArenaRing`](arena.md#the-frame-ring) (frame arena) | Extracted render data, per-frame command lists |
| A larger scope with a clear owner, freed all at once | [`Arena`](arena.md) owned by that system | Loading temporaries, a menu's data, a level's transient data |
| Many raw blocks of one size, freed one by one, referenced by pointer | [`Pool`](pool.md) | Internal nodes of a system (tree nodes, job descriptors) |
| Standard library and foreign code | Global `new` (counted automatically under `General`) | `std::string`, tests and tools, third-party code |

The heap with a tag is the default. A specialized allocator is used only when the lifetime asks for it: freed in bulk, per frame, or by fixed-size block.

```mermaid
flowchart TD
    start([New allocation]) --> objects{Objects of a type?}
    objects -- "yes" --> containers["Choose a container<br/>(Array, HashMap, DenseArray, HandlePool, RefPool)"]
    objects -- "raw bytes" --> scope{Freed at the end of<br/>a scope or frame?}
    scope -- "this scope" --> scratch["scratch()"]
    scope -- "this frame" --> ring["ArenaRing"]
    scope -- "an owner's lifetime,<br/>all at once" --> arena["Arena"]
    scope -- "no, one by one" --> size{Many blocks of<br/>one size?}
    size -- "yes" --> pool["Pool"]
    size -- "no" --> heap["AURORA_ALLOC(tag)"]
```

## How the pieces fit together

```
                    operating system pages
                             |
                     vm:: (reserve/commit)
                             |
                       VirtualBuffer  ---- committed bytes counted per tag
          +--------+--------+-----------------------------------+
          |        |                                            |
        Arena    Pool                          containers: DenseArray, HandlePool, RefPool
          |
   scratch, ArenaRing ----+
                          +--- Allocator --- containers: Array, HashMap
   mimalloc --- heap -----+
         |
   AURORA_ALLOC / global new --- per-tag statistics
```

- [Virtual memory](virtual-memory.md) is the base. A `VirtualBuffer` reserves a large range of address space and commits pages as it grows, so **its base address never changes**. Arenas and pools are built on it, and so are the containers whose addresses must never move (`DenseArray`, `HandlePool`, `RefPool`).
- The [heap](heap.md) (mimalloc) serves everything of variable size and arbitrary lifetime.
- An [`Allocator`](allocator.md) lets `Array` and `HashMap` take their bytes from the heap or from an arena, chosen at construction.
- The [memory report](memory-report.md) reads the counters of both and lists what is still alive.

## Memory tags

Every allocation carries a `MemoryTag` that names the subsystem it belongs to:

| Tag | Used by |
|---|---|
| `General` | Global `new`/`delete`: standard containers, foreign code |
| `Core` | Core's own allocations |
| `Debug` | Debug tools, tests |
| `Scratch` | Per-thread [scratch arenas](arena.md#scratch-arenas); reported apart and never counted as a leak |
| `Platform` | The [platform layer](../../platform/README.md)'s temporaries, such as UTF-16 paths, and window events |
| `App` | The [engine](../../app/README.md): the cvar registry, the configuration file while it is read |

Tags are added when a subsystem's first user appears (`Render`, `Physics`, `Assets` and so on arrive with their steps). Tags make the memory report say "Assets: 120 MB" instead of "300 MB somewhere".

## Rules

1. **Name the owner.** Every allocation belongs to something that frees it, usually in bulk.
2. **The heap with the owner's tag is the default**: `AURORA_ALLOC` for raw blocks, `Array` and `HashMap` for collections. Arenas and pools are used only when the lifetime asks for them (freed in bulk, per frame, or by fixed-size block); reaching for them everywhere would be optimizing before measuring.
3. **The global `new` is for the standard library and foreign code**, counted under `General`. Engine objects are members of their owner or live in a container; no raw `new T` / `delete`.
4. **Third-party libraries are connected to the heap** through their allocation hooks when they are integrated, so their memory shows up under the right tag.
5. **Exhausting a fixed reservation is fatal** (arenas, pools, and the containers on a `VirtualBuffer`). Reservations are sized generously: address space on x64 is 128 TB, and reserving costs nothing until pages are committed. Each structure reports its high-water mark so reservations can be sized from real data.

## Concurrency

All allocators except the heap, and all containers, have **one owner** and no internal synchronization. That is a choice, not a missing feature. Engines in general put concurrency only where allocation and release inherently cross threads, and use per-thread memory everywhere else:

| Kind of allocator | What engines do |
|---|---|
| Virtual memory | Never a concurrent structure. The OS calls are thread-safe; the allocator above synchronizes |
| Linear (arenas) | Per thread (Unity's TLS stack allocator for `Allocator.Temp`, Unreal's `FMemStack`), or shared with an atomic bump pointer for job data with a short lifetime (Unity's thread-safe linear allocator for `Allocator.TempJob`) |
| Fixed-size pools | Single-threaded with an optional lock (Godot's `PagedAllocator<T, thread_safe>`), or lock-free with per-thread caches where objects are created on one thread and freed on another (Unreal's TaskGraph task allocator) |
| Handles and IDs | Reserved concurrently and created at a sync point (Bevy's entity reservation and flush) |
| General heap | Per-thread caches (mimalloc) |

Aurora follows the same pattern: per-thread [scratch arenas](arena.md#scratch-arenas) today; concurrent allocators for jobs arrive with the job system (step 17), when there is something to measure. The one lock-free structure so far is the release list of [`RefPool`](../containers/ref-pool.md), because references are dropped on any thread by design.

A lock-free free list shared by several threads has the **ABA problem**: between reading the top of the list and swapping it, another thread can pop that block and push it back, and the swap succeeds on a list that changed underneath. Arenas do not have this problem (their position only grows), and neither does `RefPool`'s list (threads only push; only the owner removes, and it takes the whole list at once).

## Debug features

| Feature | Where |
|---|---|
| File and line of each heap allocation | [Heap](heap.md#debug-callsite-registry) |
| Freed heap blocks, rewound arena memory and destroyed pool objects filled with `0xDD` | All allocators |
| Double free, foreign pointer and wrong-tag detection | Heap, `Pool` |
| A container outliving its arena detected | [`Allocator`](allocator.md) |
| Stale handles detected | [`HandlePool`, `RefPool`](../containers/README.md) |
| Live memory per tag at any time | [Memory report](memory-report.md) |
