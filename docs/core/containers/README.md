# Containers: choosing a container

A **container** owns objects of one type: it constructs and destroys them and decides how they are found (by index, key or handle). It gets its bytes from somewhere else: an [allocator](../memory/README.md) or a reserved range of pages. The containers here are chosen by **how the objects are accessed**; where the bytes come from is a property of each one.

## The question to ask

> How do other parts of the code find these objects, and must their addresses stay put?

| Access | Use | Typical data |
|---|---|---|
| A list owned by one system, by index or iteration | [`Array<T>`](array-hash-map.md) | Commands, registrations, parsed values, temporary lists |
| Lookup by a small key (ID, handle, pointer) | [`HashMap<K, V>`](array-hash-map.md) | Registries by name, caches by handle |
| Iterated in bulk, order irrelevant, addresses must not move as it grows | [`DenseArray<T>`](dense-array.md) | ECS component columns, particle attributes |
| Referenced from other systems, destroyed one by one | [`HandlePool<T>`](handle-pool.md) | Server resources: meshes, textures, rigid bodies, voices |
| Shared, with no single last owner | [`RefPool<T>`](ref-pool.md) | Assets |
| Written in one phase, read by everyone in the next | [`EventQueue<T>`](../events.md) | Platform events, gameplay events |

## Where the bytes come from

| | Heap or arena, through an [`Allocator`](../memory/allocator.md) | One reserved range ([`VirtualBuffer`](../memory/virtual-memory.md)) |
|---|---|---|
| Containers | `Array`, `HashMap`, `EventQueue` | `DenseArray`, `HandlePool`, `RefPool` |
| Capacity | Unbounded (heap) or the arena's | Fixed maximum; full is fatal |
| Growing | Moves the elements | Commits pages in place: addresses never change |
| Counted under | The allocator's tag | The tag given at construction |

`DenseArray` and `Array` are the same idea with different storage. The guarantee that addresses survive growth belongs to the type, so it is visible in the code: an ECS column is a `DenseArray`, never an `Array` that happens to sit on a particular allocator.

## Common rules

- **One owner, no internal synchronization.** Other threads may read in a phase where nobody changes the container. `Ref<T>` copies are the one exception: any thread.
- **No exceptions.** Exhausting memory or a fixed capacity is fatal; misuse asserts, then does nothing.
- **Elements need a `noexcept` move constructor** where the container moves them.
- **Readable in the debugger**: `engine/aurora.natvis` covers `Array`, `HashMap`, `DenseArray`, `EventQueue`, `Handle` and `Allocator`.

| Guide | Content |
|---|---|
| [Array and HashMap](array-hash-map.md) | Growable array, open-addressing hash map, key hashes, debugger views |
| [Dense array](dense-array.md) | `DenseArray<T>`, swap-remove, growth in place |
| [Handles and HandlePool](handle-pool.md) | `Handle<T>`, `HandlePool<T>`, stale-handle detection |
| [Reference counting](ref-pool.md) | `RefPool<T>`, `Ref<T>`, deferred release |
| [Events and delegates](../events.md) | `EventQueue<T>`, double-buffered events; `Delegate` (not a container) |
