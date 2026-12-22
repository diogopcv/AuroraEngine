# Platform layer

`platform` holds the engine's operating-system code: everything that talks to Windows, except the virtual memory calls in `core`. It depends only on `core`. Higher layers never include `<windows.h>`; they use the functions here.

```
engine/platform/
├── include/platform/
│   ├── time.h      raw high-resolution time
│   ├── file.h      whole-file reads, the executable's folder
│   ├── thread.h    thread names
│   ├── log_file.h  the log file sink
│   ├── crash.h     the crash handler: minidump and a last log line
│   ├── window.h    the application window and its events
│   └── input.h     keyboard and mouse state, key names
└── src/win32/      the Windows implementation; UTF-8 <-> UTF-16 conversion happens only here
```

Implemented: raw time, file reading, thread names, the log file, the crash handler, the window, and keyboard and mouse input.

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

Only differences between two readings mean anything; a single reading has no meaning as a date. This is **real time**. Game time, with time scale and pause, is the engine's [game clock](../app/README.md#game-time), built on top of these functions; systems receive their time from it and never call `ticks_now()` themselves.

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

- Whole files only: there is no streaming, seeking or general writing yet (the [log file](#log-file) has its own writer); loading large assets moves to a dedicated IO thread later.
- Paths longer than `MAX_PATH` (260 characters) are not supported.
- Any thread may call `read_file`. The file is opened with read and write sharing, so it can be read while another handle writes it (the open log file, a file the cooker is rewriting); the result is whatever had been written when its size was read.

## Thread names

```cpp
#include "platform/thread.h"

platform::set_current_thread_name("render");
```

Names the calling thread with `SetThreadDescription` and in the [profiler](../core/profiling.md). The name appears in the Visual Studio threads window, in crash dumps and in Tracy (which keeps the first 63 bytes). Every thread the engine starts names itself first; the engine names the main thread `main`. The profiler is told first, because on Windows Tracy also sets the thread description, converting the name with the system code page instead of UTF-8; the engine's own UTF-8 conversion runs after it and is the one that stays.

## Log file

```cpp
#include "platform/log_file.h"

platform::open_log_file("aurora.log");   // next to the executable
```

`open_log_file(path)` creates the file (replacing an old one) and adds a [log sink](../core/logging.md#sinks) that writes every message to it, in the console's format, with Windows line endings. The path follows the [file rules](#files): UTF-8, relative to the executable's folder.

- **Nothing is buffered in the process.** Each message is one `WriteFile`, so it is in the operating system's hands before the call returns: a crash right after a log call still leaves the line in the file. There is no flush to call. The cost is one system call per message, a few microseconds, which matters only if something logs in a hot loop (it should not).
- **Lines stay whole.** A slim reader/writer lock around the write keeps lines from different threads from interleaving. It is the one lock on the logging path, like the C runtime's lock in the console sink.
- **Other programs may read the file while the engine runs**, so it can be followed live; nothing else may write to it.
- **Once per process, from the main thread.** A second call asserts and returns `false`. The file stays open until the process ends: sinks cannot be removed and must outlive every thread that logs, so the sink's state lives in the platform layer for the whole process, not in an engine object.

If the file cannot be created, `open_log_file` logs a warning (to the console) and returns `false`; the engine runs without it.

## Crash handling

```cpp
#include "platform/crash.h"

platform::install_crash_handler("aurora_crash.dmp");
```

After `install_crash_handler(dump_path)`, two things end the process through the same path:

| Cause | Examples |
|---|---|
| An **unhandled exception** | Access violation (null or dangling pointer), stack overflow, integer division by zero, a breakpoint with no debugger attached |
| **`AURORA_FATAL`** (and `AURORA_UNREACHABLE`) | Out of memory, an exhausted reservation, a missing device. In Debug and Development the fatal error first breaks into the debugger; with no debugger attached, that breakpoint is itself the unhandled exception |

The path:

1. A **minidump** is written to `dump_path` (same path rules as files). It holds every thread's stack and the memory they point to, and opens in Visual Studio or WinDbg next to the executable's `.pdb`, at the line that crashed. A fatal error builds the exception from the current context, so the dump shows the `AURORA_FATAL` call.
2. One line goes to the log file and to `stderr`: `[FATAL] crash: unhandled exception 0xC0000005 at 0x...; minidump written to aurora_crash.dmp`, or `crash: fatal error; ...`. The fatal error's own message is already in the log, logged by `AURORA_FATAL` before the crash path.
3. The process ends: with the exception code for an exception, with exit code 3 (as `abort()`) for a fatal error. Windows shows no "stopped working" dialog.

When a debugger is attached, it gets unhandled exceptions first and the handler does not run: you debug the live process instead of a dump.

### What the handler does not do, and why

After a crash the heap may be corrupt and the crashing thread may hold any lock. So the handler allocates nothing (the dump path is converted and stored when the handler is installed), does not go through the log sinks (it writes its line straight to the log file and to `stderr`, without their locks), and does not use the C runtime's `printf`. If two threads crash at once, the first writes the dump and the other waits until the process ends.

Restrictions:

- Install it **once, from the main thread, before other threads start**; a second call asserts and returns `false`. The dump path may have at most 1023 characters.
- The dump is written from inside the crashing process. A stack overflow leaves the handler little stack, so that dump can fail; a crash in `dbghelp` itself cannot be dumped. Writing dumps from a separate process (as Crashpad does) would fix both and is deferred.
- `abort()`, `std::terminate`, pure virtual calls and invalid arguments to C runtime functions end the process through the C runtime, not through this handler. Engine code reports such problems with `AURORA_FATAL` instead.
- Each crash replaces the previous dump at the same path.

## Window

```cpp
#include "platform/window.h"

platform::Window window;
if (!window.create({.title = "Aurora", .width = 1280, .height = 720})) {
    return false;                                  // already logged
}

for (;;) {                                         // once per frame, at frame start
    window.pump_messages();                        // OS messages become events
    window.events().swap();                        // this frame's events become readable
    for (const platform::WindowEvent& event : window.events().read()) {
        if (event.type == platform::WindowEventType::CloseRequested) { /* quit */ }
    }
    // ... update, render ...
}
```

`Window` owns the Win32 window. It is created in two phases, like the engine's modules: construction does nothing, `create` returns `false` (with a warning) if the window cannot be made, and the destructor closes it. It cannot be copied or moved, because Windows keeps a pointer to the object for its messages.

### Events

Windows delivers messages by calling a function of the window, possibly while another message is being handled. `Window` turns them into `WindowEvent`s in an [`EventQueue`](../core/events.md): `pump_messages` handles every pending message and appends events, and the owner swaps the queue at frame start so that the frame reads one stable list.

| Event | Fields | Sent when |
|---|---|---|
| `CloseRequested` | | The user clicks the close button or presses Alt+F4. **The window stays open**: the owner decides whether to quit, and destroying the `Window` closes it |
| `Resized` | `width`, `height`, `dpi`, `minimized` | The client area changes size, including when it is minimized (`minimized` true; the size stays the last one, never 0×0) and restored |
| `DpiChanged` | `dpi` | The window moves to a monitor with another scale. A `Resized` follows |
| `FocusChanged` | `focused` | The window gains or loses keyboard focus |

The current state is also available directly: `width()`, `height()`, `dpi()`, `dpi_scale()`, `is_minimized()`, `has_focus()`. `native_handle()` returns the `HWND` for the renderer's swap chain.

### Sizes and DPI

`create` makes the process **per-monitor DPI aware (v2)**, so Windows never stretches the window's pixels: on a 150% monitor a 1280×720 window has 1920×1080 pixels, and the renderer draws all of them.

- `WindowDesc` sizes are **logical pixels**, the size at 100% scale. The window opens with that size on whatever monitor it appears.
- Everything the window reports (`width()`, `height()`, `Resized`) is **physical pixels**, what the swap chain needs. `dpi_scale()` (`dpi() / default_dpi`) converts between the two. `platform::default_dpi` is 96, Windows' 100% scale: a logical pixel is 1/96 inch.
- When the window moves to a monitor with another scale, it takes the size Windows suggests, which keeps its logical size, and reports `DpiChanged` and then `Resized`.

### Restrictions

- **One window per process**: a second `create` asserts and returns `false`. A new window can be created after the first is destroyed.
- **One thread**: the window belongs to the thread that created it, and only that thread receives its messages, so `pump_messages` must run there (the main thread).
- **The frame stops while the user drags the border or the title bar.** Windows runs its own message loop until the mouse is released, so `pump_messages` does not return in the meantime; the events arrive when it does. Rendering during the drag needs the loop to keep running from a timer or a separate thread, and is deferred.
- No full screen, no borderless mode, no fixed size, no icon yet.

`wait_for_messages()` blocks until a message arrives, for a loop with nothing else to do between messages. The engine loop uses it while the window is minimized.

## Input

```cpp
const platform::InputState& input = window.input();
if (input.was_pressed(platform::Key::Space)) { /* ... */ }
const i32 dx = input.mouse_dx();               // raw counts this frame
```

Game code usually reads [actions](../app/README.md#actions) instead of keys; `InputState` is what actions are computed from, and the place for raw values.

| `InputState` | |
|---|---|
| `is_down(key or button)` | Held now |
| `was_pressed(...)`, `was_released(...)` | Went down, or up, during this frame's messages. A key pressed and released within one frame shows both |
| `mouse_dx()`, `mouse_dy()` | Raw mouse counts this frame, unaffected by the cursor speed setting (positive y is down) |
| `wheel()` | Wheel notches this frame, positive away from the user |
| `cursor_x()`, `cursor_y()` | Last cursor position in the client area, physical pixels |

Every frame, `begin_frame()` clears the per-frame part (presses, releases, motion, wheel) before the window's messages are handled; `app::Engine` does this at frame start.

### Keys are positions, not letters

The keyboard is read through **raw input**, which reports **scancodes**: which physical key moved, not which character it types. `Key::W` is the key below `2` on every keyboard, so on a French AZERTY keyboard it is the key labeled Z, and a game bound to W/A/S/D works without remapping. Keys are named after the US layout (`InputCode::key(Key::W)`, `"w"` in configuration files):

| Group | Names |
|---|---|
| Letters and digits | `a` … `z`, `0` … `9` |
| Function keys | `f1` … `f12` |
| Modifiers | `left_shift`, `right_shift`, `left_ctrl`, `right_ctrl`, `left_alt`, `right_alt`, `left_super`, `right_super`, `menu`, `caps_lock` |
| Editing and movement | `escape`, `tab`, `space`, `enter`, `backspace`, `insert`, `delete`, `home`, `end`, `page_up`, `page_down`, `up`, `down`, `left`, `right` |
| Punctuation | `minus`, `equals`, `left_bracket`, `right_bracket`, `backslash`, `semicolon`, `apostrophe`, `grave`, `comma`, `period`, `slash`, `iso_backslash` |
| Numeric keypad | `numpad_0` … `numpad_9`, `numpad_period`, `numpad_plus`, `numpad_minus`, `numpad_multiply`, `numpad_divide`, `numpad_enter`, `num_lock` |
| Others | `print_screen`, `scroll_lock` |
| Mouse | `mouse_left`, `mouse_right`, `mouse_middle`, `mouse_x1`, `mouse_x2` |

Names are case-insensitive. `input_name(code)` and `input_from_name(text)` convert between codes and names.

### Behavior

- **Only while the window has focus.** When it loses focus, everything held is released (and reported as released), because the key-up messages go to the other window: no key stays stuck after Alt+Tab.
- **Alt and F10 do not open the window menu.** Windows would otherwise enter its menu loop and stop the frame until the menu closed. Alt+F4 still closes the window.
- **Auto-repeat is ignored**: holding a key gives one press.
- Absolute mouse positions (remote desktop, some tablets) give no motion, and Pause is not reported.
- Not supported yet: gamepads, text input (typed characters, for the console), and rebinding at runtime from a menu.

## Tests

`tests/platform/` (`platform_tests`):

- time: the frequency is positive and constant, the counter never goes backwards over 100,000 readings, a 50 ms sleep measures at least 45 ms;
- files: a file with a non-ASCII name (`aurora_ção_日本_ü.txt`) is read byte for byte by absolute path and by a path relative to the executable; a missing file or folder is `NotFound` and leaves the array empty; an empty file gives zero bytes; reading into an array on a scratch arena works; no `Platform` memory outlives a call. The test files are written with the standard library, independently of the code under test;
- threads: a UTF-8 name set on a thread is read back with `GetThreadDescription`;
- log file: messages and warnings reach the file in the console's format; a second `open_log_file` asserts;
- crash handler: a path that is too long is refused; a second install asserts;
- input: every key and mouse button has a name that maps back to it; names ignore case; a key goes down, repeats without a new press, goes up; a tap within one frame shows both; losing focus releases only what was held; mouse motion and wheel add up within a frame and reset; invalid codes assert;
- window (hidden windows): the client area matches the logical size times the scale, and a UTF-8 title survives; a resize reports the new client area; a close request leaves the window open; a simulated move to a 200% monitor applies the suggested size and reports the new DPI; a second window asserts and a new one opens after the first is gone; losing focus releases held input and mouse moves set the cursor; Alt alone does not open the window menu; no `Platform` memory outlives the window.

The crash path itself ends the process, so it is tested through the sandbox: `sandbox.crash` writes through a null pointer and `sandbox.fatal` calls `AURORA_FATAL`. Each test is a CMake script that deletes the old files, runs the sandbox and expects it to fail, then checks that the dump exists and starts with the minidump signature `MDMP`, and that the log file holds both the last message before the crash and the handler's line. On failure it prints the log file and the sandbox's output.
