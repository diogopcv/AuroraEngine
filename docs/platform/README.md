# Platform layer

`platform` holds the engine's operating-system code: everything that talks to Windows, except the virtual memory calls in `core`. It depends only on `core`. Higher layers never include `<windows.h>`; they use the functions here.

```
engine/platform/
├── include/platform/
│   ├── time.h      raw high-resolution time
│   ├── file.h      whole-file reads, the executable's folder
│   └── thread.h    thread names
└── src/win32/      the Windows implementation; UTF-8 <-> UTF-16 conversion happens only here
```

Implemented so far: raw time, file reading and thread names. The window, input, the crash handler and the log file arrive with the next sub-steps of step 2 (see the [roadmap](../roadmap.md)).

All text crosses this layer as UTF-8. Windows wants UTF-16, so the conversion happens inside `src/win32/` and nowhere else.

## Raw time

```cpp
#include "platform/time.h"

const u64 start = platform::ticks_now();
do_work();
const f64 seconds = platform::ticks_to_seconds(platform::ticks_now() - start);
```

| Function | Returns |
|---|---|
| `ticks_now()` | The high-resolution counter (`QueryPerformanceCounter`). Monotonic: it never goes backwards, and it does not jump when the wall clock changes |
| `ticks_per_second()` | The counter's frequency, fixed at boot |
| `ticks_to_seconds(ticks)` | A tick count, usually a difference, as seconds |

Only differences between two readings mean anything; a single reading has no meaning as a date. This is **real time**. Game time, with time scale and pause, will be the engine's game clock, built on top of these functions; systems will receive their time from it and never call `ticks_now()` themselves.

Any thread may call these functions.

## Files

```cpp
#include "platform/file.h"

Array<u8> bytes(MemoryTag::Core);
switch (platform::read_file("aurora.cfg", bytes)) {
    case platform::FileResult::Ok:       use(bytes.span()); break;
    case platform::FileResult::NotFound: break;           // often normal: use defaults
    case platform::FileResult::Failed:   break;           // already logged as a warning
}
```

`read_file(path, out)` replaces the contents of `out` with the whole file. The caller's array decides where the bytes live and under which [memory tag](../core/memory/README.md#memory-tags): the heap with the caller's tag, or an [arena](../core/memory/arena.md), including a scratch arena. On any failure `out` is left empty.

| Result | Meaning |
|---|---|
| `Ok` | The file was read; an empty file gives zero bytes |
| `NotFound` | The file, or one of the folders on its path, does not exist. Not logged, because a missing optional file is common |
| `Failed` | Anything else: access denied, the file locked by another program, a path that is not valid UTF-8. A warning with the Windows error code is logged |

Paths:

- **UTF-8**, with `/` or `\` as separators. `"assets/ção.png"` works.
- **A relative path is relative to the executable's folder, never to the working directory.** The working directory depends on how the program was started (Visual Studio, CTest, a shortcut, a terminal), so it is never used.
- An absolute path (`C:/...`, `\\server\share\...`, or a path starting with `/` or `\`) is used as given.

`executable_directory(out)` replaces the contents of an `Array<char>` with the executable's folder: UTF-8, `/` separators, ending in `/`. Use it to show or build paths; to read a file next to the executable, pass the relative path to `read_file` instead.

### Memory

The UTF-16 path that Windows needs is a temporary on the heap under the `Platform` tag, freed before the function returns. It is not put on a scratch arena on purpose: the caller's array may itself live on the thread's scratch arena, and a temporary scope there could be rewound under it while it grows.

### Restrictions

- Whole files only: there is no streaming, seeking or writing yet. Writing arrives with the log file; loading large assets moves to a dedicated IO thread later.
- Paths longer than `MAX_PATH` (260 characters) are not supported.
- Any thread may call `read_file`; the file is opened for reading with read sharing, so other readers are allowed and writers are not.

## Thread names

```cpp
#include "platform/thread.h"

platform::set_current_thread_name("render");
```

Names the calling thread with `SetThreadDescription`. The name appears in the Visual Studio threads window and in crash dumps. Every thread the engine starts names itself first. The profiler gets its own thread names through its macros, once it is integrated.

## Tests

`tests/platform/` (`platform_tests`):

- time: the frequency is positive and constant, the counter never goes backwards over 100,000 readings, a 50 ms sleep measures at least 45 ms;
- files: a file with a non-ASCII name (`aurora_ção_日本_ü.txt`) is read byte for byte by absolute path and by a path relative to the executable; a missing file or folder is `NotFound` and leaves the array empty; an empty file gives zero bytes; reading into an array on a scratch arena works; no `Platform` memory outlives a call. The test files are written with the standard library, independently of the code under test;
- threads: a UTF-8 name set on a thread is read back with `GetThreadDescription`.
