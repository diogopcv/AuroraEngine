# Core layer

`core` is the lowest library of the engine. Every other layer links it; it links nothing from the engine. It contains the vocabulary every file uses (types, logging, assertions), the memory infrastructure, the engine containers, string IDs, console variables, events and the profiling macros.

```
engine/core/
├── include/core/
│   ├── types.h            numeric types, size literals
│   ├── log.h              AURORA_LOG_*
│   ├── assert.h           AURORA_ASSERT, AURORA_FATAL, AURORA_UNREACHABLE
│   ├── handle.h           Handle<T>
│   ├── hash.h             key hashes for HashMap
│   ├── string_id.h        StringId, "name"_sid
│   ├── cvar.h             CVar<T>, CVarRegistry
│   ├── command.h          CommandFn, command-line tokenizing
│   ├── delegate.h         Delegate<Args...>, DelegateHandle
│   ├── profile.h          AURORA_PROFILE_* (Tracy)
│   ├── containers/        typed storage: Array, HashMap, DenseArray, HandlePool, RefPool, EventQueue
│   └── memory/            bytes: virtual memory, heap, arena, pool, Allocator, tags, report
└── src/
    ├── log.cpp, assert.cpp, string_id.cpp, cvar.cpp, command.cpp
    ├── memory/            allocator implementations
    └── win32/             virtual_memory.cpp: the only Windows code in core
```

## Modules

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="../images/core-dark.svg">
  <img alt="The core layer: foundations, containers, the memory stack from the allocator down to virtual memory, and configuration and messaging" src="../images/core-light.svg" width="100%">
</picture>


| Module | Header | Guide |
|---|---|---|
| Types | `core/types.h` | [types.md](types.md) |
| Logging | `core/log.h` | [logging.md](logging.md) |
| Assertions | `core/assert.h` | [assertions.md](assertions.md) |
| Memory (allocators) | `core/memory/*.h` | [memory/README.md](memory/README.md) |
| Containers | `core/containers/*.h`, `core/handle.h`, `core/hash.h` | [containers/README.md](containers/README.md) |
| String IDs | `core/string_id.h` | [string-id.md](string-id.md) |
| Profiling | `core/profile.h` | [profiling.md](profiling.md) |
| Console variables and commands | `core/cvar.h`, `core/command.h` | [cvars.md](cvars.md) |
| Events and delegates | `core/containers/event_queue.h`, `core/delegate.h` | [events.md](events.md) |

## What core may and may not do

- `core` uses the C++ standard library, which already wraps the operating system (stdio, `<format>`, `<atomic>`, `thread_local`).
- The only direct operating-system calls are for virtual memory, in `src/win32/virtual_memory.cpp`. Window, input, files and time belong to the `platform` layer.
- `core` has one third-party dependency, mimalloc, linked privately: no public core header includes it.

## Thread safety at a glance

| Component | Contract |
|---|---|
| Logging | Any thread. Sinks are added by the main thread only |
| Assertions | Any thread. The assert handler is set by the main thread before other threads start |
| Heap | Any thread |
| `VirtualBuffer`, `Arena`, `Pool`, and every container | One owner, on its thread; a container on an arena stays on the arena's thread |
| Scratch arenas | One pair per thread |
| `Ref<T>` copies and destruction | Any thread; the owner of the `RefPool` creates, mutates and collects |
| `StringId` | Any thread; the Debug name table has its own lock |
| `CVarRegistry`, text cvars | Main thread only; changes apply at frame start |
| `EventQueue`, `Delegate` | Single owner on its thread; events become readable at `swap()`, callbacks run on the owner's thread |
| Numeric cvars | `get()` from any thread; written only by the registry on the main thread, at startup and at frame start |
