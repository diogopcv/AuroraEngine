# Console variables and commands

A **cvar** is an engine setting with a name, a type, a default value and a help text, which can be changed without recompiling: from the configuration file, from the command line or, later, from the in-game console. A **command** is a name that runs a function. Both live in one `CVarRegistry`.

```cpp
#include "core/cvar.h"

// A module's cvars are members of the module.
struct RenderCVars {
    CVar<bool> vsync{"r.vsync", true, "Vertical sync"};
    CVar<f32>  exposure{"r.exposure", 1.0f, "Camera exposure", CVarFlags::Saved};
};

void RenderServer::register_cvars(CVarRegistry& registry) {
    registry.add(cvars_.vsync);
    registry.add(cvars_.exposure);
    registry.add_command("r.reload_shaders", &reload_shaders, this, "Recompiles every shader");
}

if (cvars_.vsync.get()) { ... }               // read like a variable, from any thread
```

```cpp
enum class CVarFlags : u8 { None, Saved, ReadOnly };
template <typename T> class CVar;              // bool, i32, f32, std::string_view
    CVar(const char* name, T default_value, const char* help, CVarFlags flags = CVarFlags::None);
    T get() const; T default_value() const; const char* name() const; StringId id() const;

using CommandFn = void (*)(std::span<const std::string_view> args, void* user_data);

class CVarRegistry {                           // main thread only; not copyable or movable
public:
    explicit CVarRegistry(MemoryTag tag);
    template <typename T> void add(CVar<T>& cvar);
    void add_command(const char* name, CommandFn fn, void* user_data, const char* help);
    void set_pending(std::string_view name, std::string_view value);
    void set_pending_from_config(std::string_view text);
    void set_pending_from_command_line(i32 argc, const char* const* argv);
    usize report_unknown_pending();
    void execute(std::string_view text);       // queued
    usize apply_queued();                      // frame start
    bool contains(StringId name) const; usize size() const;
};
```

## How it works

**Registration is explicit.** Constructing a `CVar` registers nothing. Each module lists its cvars in a `register_cvars(CVarRegistry&)` function, and the engine calls those functions in order at startup. No global object, no dependency on the order in which the linker initializes files, and no cvar lost because the linker dropped the object file that declared it. The registry is the engine's first member, so it outlives every module whose cvars it points to.

**Startup values wait for their cvar.** The configuration file and the command line are read before any module exists, so their values are kept as *pending* until the cvar with that name registers; `add` then applies it. At the end of startup, `report_unknown_pending` warns about names that no module registered (usually a typo) and drops them.

**Startup lines may also run commands.** If a line's name is a command that is already registered, it runs at once, with the rest of the line as its arguments: `bind space jump` in a configuration file, or `+bind "space jump"` on the command line. Only commands registered before the file is read can run this way (the engine registers its own first); a command registered later is not run, and its name is reported as unknown.

```
set_pending_from_config(text)        ─┐  pending: name → value text
set_pending_from_command_line(argv)  ─┘  (a later value replaces an earlier one)
module.register_cvars(registry)      ──>  add(cvar): applies its pending value
report_unknown_pending()             ──>  warns about the rest
every frame: apply_queued()          ──>  runs the lines given to execute()
```

**Changes at runtime are queued.** `execute` only stores text; `apply_queued`, called once at the start of each frame on the main thread, runs it. Every value therefore stays the same for the whole frame, whichever thread reads it. Lines queued by a command while the queue runs wait for the next frame.

## Syntax

| Source | Form | Example |
|---|---|---|
| Configuration text | One `name value` per line; blank lines and lines starting with `#` or `//` are skipped | `r.vsync 0` |
| Command line | `+name value`; other arguments are left to the application | `sandbox.exe +r.vsync 0` |
| `execute` | `name` prints the cvar; `name value` sets it; anything else runs a command with its arguments | `r.exposure 1.5` |

Built-in commands: `help` lists every cvar and command, sorted by name; `find <prefix>` lists those whose name starts with the prefix.

Values: `bool` accepts `1`/`0`, `true`/`false`, `on`/`off`; for `i32` and `f32` the whole value must be a number in range (`12abc` and `99999999999` are rejected); text may be quoted, and an unquoted text value is everything after the name. Command arguments are split on spaces, and a quoted argument keeps its spaces. A line has at most 16 words.

## Guarantees and restrictions

- **Invalid input never changes a value.** An unknown name, a value that does not parse or a console write to a `ReadOnly` cvar logs a warning and leaves everything as it was.
- **`ReadOnly`** cvars are set only from the configuration file and the command line, for settings read once at startup (a window mode, a thread count). **`Saved`** marks cvars that will be written back to the configuration file when saving exists.
- **Names** must not be empty or contain spaces or quotes. A name already taken by a cvar or a command asserts and the second registration is ignored. Names and help texts are kept as pointers: pass string literals.
- **Cvars cannot move or be copied**, because the registry keeps their addresses. They are members of a module that does not move either.
- **Threading:** the registry, `execute` and text cvars are main-thread only. Numeric cvars (`bool`, `i32`, `f32`) are relaxed atomics: any thread may call `get()`, and only the registry writes them, on the main thread: at startup and in `apply_queued`. A text value returned by `get()` is valid until the next frame start.
- **Memory:** the registry's tables and queue are on the heap under the tag it was given. A text cvar allocates nothing while it holds its default, and owns a copy (under its own tag, `Core` by default) once changed. Both are freed with their owners.
- **A startup value for a cvar that is already registered** applies at once.

## Pitfalls and advice

- **Read a cvar where it is used**, with `get()`, rather than copying it at startup, unless the setting really is read once (then make it `ReadOnly`).
- **Prefix names with the module**: `r.` for render, `phys.` for physics, `sandbox.` for the sandbox. `find r.` then lists a module's settings.
- **Commands get views into the line being executed.** Copy an argument that must outlive the call.

## Debugging

The Visual Studio debugger shows a cvar as `name = value`; a text cvar still at its default shows `(default)`.

## How other engines do it

Quake introduced cvars and the `+name value` command line, which Source's `ConVar` keeps. Unreal's `TAutoConsoleVariable` registers itself from a static constructor, which is convenient but depends on initialization order and can lose variables in object files the linker drops; Aurora registers explicitly instead, at the cost of one line per cvar. Unreal also keeps a "set by" priority (constructor, ini, command line, console); Aurora keeps only the order of the startup sources. Godot's closest equivalent is `ProjectSettings`, a typed key-value store edited in the editor. Bevy configures through resources inserted into the app.

## Implementation notes

- `core/include/core/cvar.h`, `core/include/core/command.h` (`CommandFn`, `tokenize_command`), `core/src/cvar.cpp`, `core/src/command.cpp`.
- Entries are a `HashMap<StringId, Entry>`; console lookups hash the typed name without recording it in the Debug name table.
- Tests: `tests/core/cvar_tests.cpp` (tokenizing, explicit registration, pending values from configuration text and the command line, unknown names, queued writes, invalid values, `ReadOnly`, commands and the lines they queue, `help` and `find`, duplicate and invalid names, memory under tags, a thread reading a cvar while the main thread writes it, also under ThreadSanitizer). The sandbox tests set a cvar from the command line and report an unknown one.

## Status

Implemented. The engine reads `aurora.cfg` and the command line at startup and applies queued writes at frame start (see the [app layer](../app/README.md#startup-and-shutdown)); the console window arrives with the debug overlay. Deferred: saving `Saved` cvars, value ranges, change callbacks, auto-completion.
