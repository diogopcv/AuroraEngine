# String IDs

A `StringId` is a name turned into a 64-bit number. Engines use names everywhere (cvars, animation clips, materials, asset paths) and compare and look them up all the time. Comparing two `StringId`s compares two integers, using one as a `HashMap` key costs 8 bytes and no allocation, and the value is the same in every run and on every machine, so it can be written into files.

```cpp
#include "core/string_id.h"

constexpr StringId walk = "walk"_sid;                  // hashed at compile time: no runtime cost
StringId id = make_string_id(name_read_from_a_file);   // the same hash at runtime
if (clip.name == "walk"_sid) { ... }                   // an integer comparison
HashMap<StringId, Clip> clips(MemoryTag::Core);        // a cheap key

AURORA_LOG_INFO("playing {}", string_id_name(id));     // Debug: "walk"; otherwise "?"
```

```cpp
struct StringId {
    u64 value = 0;                                     // 0 = no name
    constexpr bool is_valid() const;
};                                                      // ==, <=>, hash_value for HashMap
constexpr StringId make_string_id(std::string_view text);
consteval StringId operator""_sid(const char* text, usize length);
std::string_view string_id_name(StringId id);
```

## How it works

The hash is **FNV-1a 64** over the exact bytes of the text: no case folding, no path normalization. `"Walk"` and `"walk"` are different names. The empty string is a valid name whose hash is the FNV offset basis, not 0.

The text itself is lost. Debug builds keep a table from id to text, so logs and tools can still show names:

- `make_string_id` called at runtime records its text (in the program's static initialization, a module, a test, anywhere).
- `"..."_sid` is always evaluated by the compiler and records nothing. Its name shows once the same text has gone through `make_string_id` at runtime, which is what registering a cvar does.
- If two different texts produce the same id, recording the second one asserts. With 64 bits, the chance of any collision among 300,000 names is about one in 400 million; the check makes one visible instead of silent.

`AURORA_STRING_ID_NAMES` (default: on in Debug) controls the table. Without it, `string_id_name` always returns `"?"` and `make_string_id` only hashes.

## When to use it

- **Names that are compared or looked up**: cvar and command names, clip and bone names, material parameters, asset names.
- **Names stored in cooked data** that the runtime must match against code: write the `u64`.

Not for text shown to players or for text that has to be read back: a `StringId` cannot be turned back into text outside Debug.

## Guarantees and restrictions

- **Stable.** The same text gives the same id in every build, run and machine. Changing the hash function would change every stored id.
- **Exact bytes.** Normalize text (case, slashes) before hashing if two spellings must match.
- **`hash_value(StringId)` is for `HashMap` buckets only.** It mixes the id again and is not persisted; the id is.
- **Threading:** `make_string_id` and `string_id_name` may be called from any thread. The Debug table is protected by a mutex and nothing logs or asserts while holding it. Ids are plain values.
- **Memory:** the Debug table lives for the whole process and is never destroyed, because names are recorded during static initialization and read until exit. Like the heap's callsite table, it takes its memory straight from mimalloc, outside the tagged heap, so it never appears in the shutdown report. Views returned by `string_id_name` stay valid for the rest of the program.

## Debugging

The Visual Studio debugger shows a `StringId` as its value in hexadecimal (`none` for 0). To see a name, call `aurora::string_id_name(id)` in the Watch window of a Debug build.

## How other engines do it

Naughty Dog's engines use `SID("name")`, a 32-bit hash with a tool that keeps the text; Aurora uses 64 bits to make collisions negligible. Unreal's `FName` and Godot's `StringName` intern every string in a global table and keep an index into it: the text is always available, but creating a name takes a lock and the index differs between runs, so it cannot be stored in files. Bevy has no global name type; components and labels are compared by type or by `String`.

## Implementation notes

- `core/include/core/string_id.h`, `core/src/string_id.cpp`.
- Tests: `tests/core/string_id_tests.cpp` (known FNV-1a values checked at compile time, literal against runtime hash, the Debug table, the collision assert, `HashMap` keys, names made from four threads at once; the threaded case also passes under ThreadSanitizer).

## Status

Implemented. Deferred: a `std::formatter` that prints the name, natvis showing the text, a tool that collects `_sid` literals for Release builds.
