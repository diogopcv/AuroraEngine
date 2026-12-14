# Array and HashMap

```cpp
#include "core/containers/array.h"
#include "core/containers/hash_map.h"

class CommandList {
    Array<Command> commands_{MemoryTag::Core};          // on the heap, counted under Core
};

ScratchScope scratch_scope = scratch();
Array<Token> tokens(Allocator::arena(scratch_scope.arena()));   // freed with the scope

HashMap<StringId, CVarEntry> by_name(MemoryTag::Core);
auto [entry, inserted] = by_name.try_emplace(id, cvar); // constructs only if the key is new
if (CVarEntry* found = by_name.find(id)) { ... }        // nullptr when absent
by_name.erase(id);
```

## Concepts

### Why engine containers

The standard containers work, and Aurora still uses `std::span`, `std::array`, `std::string_view` and `<algorithm>` everywhere. Engine code uses its own `Array<T>` and `HashMap<K, V>` for growable collections. Both take an [`Allocator`](../memory/allocator.md), the tagged heap by default, because:

| | Standard containers | `Array`, `HashMap` |
|---|---|---|
| Where the bytes come from | The global heap | The [`Allocator`](../memory/allocator.md) given at construction: the heap with the owner's tag, or an arena |
| Memory counted as | `General` (through global `new`) | The owner's tag, or the arena's |
| Callsite in the Debug leak report | `operator new` | The line where the container was constructed |
| Hash map storage | One allocation per entry, linked nodes | One block, entries side by side |
| Error paths | Exceptions (`at`, `length_error`, `bad_alloc`) | Asserts and fatal errors |
| Copies | Implicit | None: move-only |

A tagged allocator for the standard containers would fix the tag, but the tag would become part of the type, and the recorded callsite would still be inside the standard library.

### Array

A contiguous, growable array. When it is full it allocates a block twice as large, moves the elements and frees the old block. Growing therefore **moves the elements**: any call that may grow (`emplace_back`, `push_back`, `reserve`, `resize`) invalidates pointers, references and spans into the array. On an arena whose last push is the array's block, the block grows in place instead; that saves memory, but code must still treat growth as invalidating, because it depends on what else used the arena.

| | `Array<T>` | [`DenseArray<T>`](dense-array.md) |
|---|---|---|
| Memory | Its allocator: heap or arena | One virtual-memory reservation |
| Capacity | Unbounded | Fixed maximum; full is fatal |
| Pointers after growing | Invalid | Still valid |
| Movable | Yes | No |
| Use for | Lists owned by a system: commands, registrations, parsed values | ECS columns, particle attributes |

### HashMap

Open addressing with linear probing. The table has a power-of-two number of slots and is never more than three quarters full; a key lives at the slot its hash points to, or the first free slot after it.

```
slots:   [ 0 ][ 1 ][ 2 ][ 3 ][ 4 ][ 5 ][ 6 ][ 7 ]
          a      b    c    —    d    —    —    e
hash(c) = 1: slot 1 is taken by b, so c goes to slot 2
```

Erasing does not leave a marker behind (a "tombstone"): the following entries of the same run are shifted back into the hole when their home slot allows it, so lookups never pass through dead slots. Keys, values and slot states live in **one block** from the map's allocator, so a map allocates once per growth, not once per entry.

Keys are small values compared with `==`: integers, enums, pointers, `Handle<T>` and [`StringId`](../string-id.md). Each key type provides `u64 hash_value(Key)`; `core/hash.h` provides it for integers, enums, pointers and handles, and `core/string_id.h` for `StringId`. These hashes are runtime-only and never persisted.

## API

```cpp
template <typename T>
class Array {                                   // move-only
public:
    explicit Array(Allocator allocator);
    explicit Array(MemoryTag tag, std::source_location location = std::source_location::current());   // Allocator::heap(tag)
    template <typename... Args> T& emplace_back(Args&&... args);
    void push_back(const T& value); void push_back(T&& value);
    void pop_back();
    void swap_remove(usize index);              // the last element fills the hole
    void clear();                               // destroys the elements, keeps the memory
    void reserve(usize count);
    void resize(usize count);                   // new elements are value-initialized
    T& operator[](usize index); T& back();      // and const versions
    T* data(); T* begin(); T* end(); std::span<T> span();
    usize size() const; usize capacity() const; bool empty() const;
    MemoryTag tag() const; const Allocator& allocator() const;
};

template <typename K>
concept HashKey = std::is_trivially_copyable_v<K> && std::equality_comparable<K>
               && requires(const K& key) { { hash_value(key) } -> std::same_as<u64>; };

template <HashKey K, typename V>
class HashMap {                                 // move-only
public:
    explicit HashMap(Allocator allocator);
    explicit HashMap(MemoryTag tag, std::source_location location = std::source_location::current());   // Allocator::heap(tag)
    V* find(const K& key);                      // nullptr when absent; const version too
    bool contains(const K& key) const;
    template <typename... Args> std::pair<V*, bool> try_emplace(const K& key, Args&&... args);
    bool erase(const K& key);                   // false when absent
    template <typename F> void for_each(F&& f); // f(const K&, V&); const version too
    void reserve(usize count);                  // count entries fit without rehashing
    void clear();                               // destroys the entries, keeps the memory
    usize size() const; usize capacity() const; bool empty() const;
    MemoryTag tag() const; const Allocator& allocator() const;
};
```

## Guarantees and restrictions

- **Memory and ownership.** The container owns its elements; its [`Allocator`](../memory/allocator.md), fixed at construction, says where the bytes come from. An empty container allocates nothing.
  - **Heap** (the `MemoryTag` constructor, or `Allocator::heap`): the block is freed when the container grows and in its destructor. It is counted under the tag, with the file and line where the allocator was made. For a local variable that is its declaration; for a class member, GCC and Clang report the owner's constructor, even when the member has a default initializer.
  - **Arena** (`Allocator::arena`): blocks are pushed on the arena and freed only when the arena rewinds. If the array's block is still the arena's last push, growing extends it in place; otherwise it moves and leaves the old block behind (see [Allocator](../memory/allocator.md#guarantees-and-restrictions) for the numbers). `HashMap` always rehashes into a new block, because it needs the old table while it copies. The container must be destroyed before its arena rewinds past it, which also rules out growing it inside a scope opened on the same arena (example in [Allocator](../memory/allocator.md#guarantees-and-restrictions)). A rewound arena is detected when the container is destroyed and, for `Array`, also when it grows: it asserts, skips the element destructors and, when growing, starts again empty.
- **Pointers are invalidated by growth.** For `Array`, by any call that may grow. For `HashMap`, by every `try_emplace` that inserts and by every `erase`, which shifts entries. Keep keys or indices, not pointers, across those calls.
- **Arguments may come from the same container.** `array.push_back(array[0])` and `map.try_emplace(k, *map.find(other))` are safe even when they grow.
- **Requirements on element types.** Elements and values need a `noexcept` move constructor (growth and erase move them); `Array::swap_remove` also needs a `noexcept` move assignment. Keys must be trivially copyable.
- **No exceptions.** Running out of memory or an impossible size is fatal, including a `reserve` or `resize` larger than the address space can hold. Out-of-range access, `pop_back` and `back` on an empty array, and `swap_remove` out of range assert; `pop_back` and `swap_remove` then do nothing.
- **Iteration order of `HashMap` is unspecified** and changes with inserts and erases. `for_each` must not insert or erase.
- **No copies.** Both are move-only. The allocator moves with the elements; a moved-from container is empty.
- **Threading:** no internal synchronization. One owner changes the container on its thread. Several threads may read it at the same time only in a phase where nobody changes it. A container on an arena also stays on the arena's thread: one on a scratch arena never leaves its thread.

## Pitfalls and advice

- **Do not hold a pointer from `find` across `try_emplace` or `erase`.**
- **Call `reserve` when the final size is known**, for example before filling a registry from a list.
- **Choose the owner's tag.** A container inside the render server uses the render tag, not `General`.
- **Short-lived lists go on an arena.** Use `Allocator::arena` with a [scratch arena](../memory/arena.md#scratch-arenas) for lists that die with a function, or the frame arena for data that dies with the frame, and keep the container inside that scope.

## Debugging

`engine/aurora.natvis` gives the Visual Studio debugger readable views of `Array`, `HashMap`, `DenseArray` and `Handle`: elements as a list, map entries as `[key] value`, and size, capacity, tag and source (heap or arena). `engine_add_executable()` embeds it in the PDB of every engine executable, with both the Visual Studio and the Ninja presets. To check it, enable *Natvis diagnostic messages* in the debugger's output options: a view that fails to load or evaluate is reported there.

## How other engines do it

Unreal has `TArray`, `TSet` and `TMap`, whose allocation policy is a template parameter (`TInlineAllocator` keeps the first elements inside the container); the bytes always come from the global allocator. EASTL gives each container an allocator object that decides where the bytes come from, and Unity's `NativeArray` takes an `Allocator` value (`Temp`, `TempJob`, `Persistent`): Aurora's `Allocator` follows Unity's shape, one container type with the source chosen at construction. Godot does not use the standard containers in engine code: `LocalVector` is its plain dynamic array, `Vector` adds copy-on-write, and `AHashMap` is its open-addressing map. Both assume elements can be moved with a raw memory copy; Aurora does not assume that yet. Bevy uses the Rust standard containers and the `hashbrown` hash map.

## Implementation notes

- `core/include/core/containers/array.h`, `hash_map.h`, and `core/include/core/hash.h` (header only).
- `hash_mix` is the splitmix64 finalizer, so low bits of the hash depend on every bit of the key.
- Tests: `tests/core/array_tests.cpp` and `tests/core/hash_map_tests.cpp` (growth, element lifetimes, tags and callsites, arena-backed containers and the rewound-arena assert, self-referencing inserts, moves, asserts, and 50,000 random inserts and erases checked against `std::unordered_map`). A benchmark against `std::unordered_map` is skipped in normal runs: `core_tests --no-skip --test-case="benchmark*"`.

## Status

Implemented. Deferred: inline storage for small arrays, moving elements with a raw memory copy, `HashSet`, an order-preserving remove, an engine string type.
