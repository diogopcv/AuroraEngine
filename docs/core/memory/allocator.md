# Allocator: where a container's bytes come from

```cpp
#include "core/memory/allocator.h"

Array<Command> commands(MemoryTag::Core);                         // shorthand for Allocator::heap(MemoryTag::Core)
HashMap<u64, Entry> lookup(Allocator::heap(MemoryTag::Core));

ScratchScope scratch_scope = scratch();
Array<Token> tokens(Allocator::arena(scratch_scope.arena()));    // freed when the scope ends
```

## Concepts

An **allocator** hands out bytes and takes them back; it never constructs objects. A **container** owns objects of a type, constructs and destroys them, and decides how they are found. `Allocator` is the small value that connects the two: a container is constructed with one, keeps it for its whole life, and asks it for every block it needs.

```
Array<T> / HashMap<K, V>
 ├── container: construct/destroy, growth, lookup, iteration
 └── Allocator (value, fixed at construction)
       ├── heap  → heap::alloc(size, alignment, tag, file, line); freed block by block
       └── arena → arena.push(size, alignment), or grow the last push in place; freed only when the arena rewinds
```

The set of sources is closed and there are no virtual calls: `allocate` is one branch on the kind. The container's type does not change with the source, so an `Array<Token>` on a scratch arena and one on the heap are the same type and can be passed to the same functions.

| Source | Freed | Counted under | Use for |
|---|---|---|---|
| `Allocator::heap(tag)` | Block by block, by the container | `tag`, with the callsite where the allocator was made | Collections owned by a system for an arbitrary time |
| `Allocator::arena(arena)` | All at once, when the arena rewinds | The arena's tag | Lists that die with a scope (scratch) or a frame (frame arena) |

## API

```cpp
class Allocator {                               // small value, copyable
public:
    static Allocator heap(MemoryTag tag, std::source_location location = std::source_location::current());
    static Allocator arena(Arena& source);

    [[nodiscard]] void* allocate(usize size, usize alignment) const;   // fatal when exhausted
    [[nodiscard]] bool try_extend(void* block, usize old_size, usize new_size) const;   // arena's last push only; heap: false
    void deallocate(void* block, usize size) const;                    // arena: does nothing
    bool is_live(const void* block, usize size) const;                 // false for a block an arena rewound past
    bool is_arena() const;
    MemoryTag tag() const;
};
```

## Guarantees and restrictions

- **Allocation never returns `nullptr`.** An exhausted heap or arena is fatal, with the tag and the size.
- **On an arena, `deallocate` does nothing**, and growth depends on what was pushed since the container's block:
  - **Its block is the arena's last push:** `try_extend` grows it in place. Nothing moves and nothing is wasted. This is the usual case of a list built in a loop.
  - **Something was pushed after it:** the container takes a new block and moves; the old block stays until the arena rewinds. With doubling growth, the abandoned blocks add up to almost one final capacity, so the arena holds about 2× the final capacity, and up to about 4× the bytes in use.
  - Calling `reserve` before filling avoids both cases when the size is known or can be estimated.
- **The heap never extends in place**: `try_extend` returns `false` and the container moves, as `std::vector` does.
- **An arena-backed container must die before its arena rewinds past it.** Growing in place never touches other owners' blocks: it succeeds only when the container's block is the arena's last push, and it takes free space above it. The danger is a rewind while the container is alive, typically a scope opened on the same arena while the container grows:

  ```cpp
  Array<Token> tokens(Allocator::arena(arena));
  tokens.push_back(first);
  {
      ArenaScope scope(arena);          // mark at the end of the array's block
      for (...) tokens.push_back(t);    // grows past the mark (in place or into a new block)
  }                                     // rewind: that memory is free again, the array still uses it
  arena.push(256);                      // overwrites the array's elements
  ```

  The same happens without in-place growth (the new block would sit above the mark). Grow such a container outside the scope, or give the scope another arena (`scratch(conflict)`). `Array` checks `is_live` before it grows and in its destructor; `HashMap` in its destructor. A rewound arena asserts; the destructor then skips the element destructors, and growth drops the elements and starts empty, because their memory may already hold something else.
- **An arena-backed container stays on the arena's thread.** Arenas have one owner, and scratch arenas belong to one thread.
- **The allocator is fixed at construction** and moves with the container's elements. There is no way to change it afterwards.

## How other engines do it

| Engine | Where the bytes come from | How a container chooses |
|---|---|---|
| Unreal | Always the global `FMalloc`; the container's allocation *policy* (`FDefaultAllocator`, `TInlineAllocator`, `TMemStackAllocator`) only shapes the storage | Template parameter: each policy is a different container type |
| EASTL | An allocator object inside each container; EA games route it to their `ICoreAllocator` interface at runtime | Template parameter plus the object's state |
| Unity (`NativeArray`) | `Allocator.Temp`, `TempJob` or `Persistent` | A value passed at construction; one container type |

Aurora follows Unity's shape: one container type and a value chosen at construction, with a closed set of sources so no virtual dispatch is needed.

## Implementation notes

- `core/include/core/memory/allocator.h`, `core/src/memory/allocator.cpp`. The header only declares `Arena`, so code that uses containers does not depend on the arena or heap headers. The heap source calls `heap::alloc` and `heap::free`; the arena source calls `Arena::push` and `Arena::is_live`. Keeping these out of line costs one call per container growth, next to an allocation that is already out of line.
- Tests: `tests/core/allocator_tests.cpp`, plus the arena cases in `array_tests.cpp` and `hash_map_tests.cpp`.

## Status

Implemented: heap and arena sources, growing in place on an arena. Deferred: a level-heap source (levels, step 15), inline storage, growing in place on the heap (`mi_expand`).
