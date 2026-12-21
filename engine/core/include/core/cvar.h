#pragma once

#include "core/command.h"
#include "core/containers/array.h"
#include "core/containers/hash_map.h"
#include "core/memory/memory_tag.h"
#include "core/string_id.h"
#include "core/types.h"

#include <atomic>
#include <concepts>
#include <string_view>

namespace aurora {

enum class CVarFlags : u8 {
    None     = 0,
    Saved    = 1 << 0, // written back to aurora.cfg (when saving arrives)
    ReadOnly = 1 << 1, // set only from aurora.cfg and the command line, never from the console
};

constexpr CVarFlags operator|(CVarFlags a, CVarFlags b) {
    return static_cast<CVarFlags>(static_cast<u8>(a) | static_cast<u8>(b));
}

constexpr bool has_flag(CVarFlags flags, CVarFlags flag) {
    return (static_cast<u8>(flags) & static_cast<u8>(flag)) != 0;
}

enum class CVarType : u8 { Bool, I32, F32, String };

const char* cvar_type_name(CVarType type);

// What every cvar shares. Name and help must outlive the cvar (string literals). Not copyable or
// movable: the registry keeps its address. Constructing one registers nothing (see CVarRegistry).
class CVarBase {
public:
    CVarBase(const CVarBase&) = delete;
    CVarBase& operator=(const CVarBase&) = delete;
    CVarBase(CVarBase&&) = delete;
    CVarBase& operator=(CVarBase&&) = delete;

    const char* name() const { return name_; }
    StringId    id() const { return id_; }
    const char* help() const { return help_; }
    CVarFlags   flags() const { return flags_; }
    CVarType    type() const { return type_; }

protected:
    CVarBase(const char* name, const char* help, CVarFlags flags, CVarType type)
        : name_(name), help_(help), id_(make_string_id(name)), flags_(flags), type_(type) {}
    ~CVarBase() = default;

private:
    const char* name_;
    const char* help_;
    StringId    id_;
    CVarFlags   flags_;
    CVarType    type_;
};

template <typename T>
concept CVarNumber = std::same_as<T, bool> || std::same_as<T, i32> || std::same_as<T, f32>;

// bool, i32 or f32; text values use CVar<std::string_view> below. Read with get() from any thread
// (relaxed atomic). Writes happen only in CVarRegistry, on the main thread.
template <typename T>
class CVar final : public CVarBase {
    static_assert(CVarNumber<T>, "CVar<T> takes bool, i32, f32 or std::string_view");
    static_assert(std::atomic<T>::is_always_lock_free);

public:
    CVar(const char* name, T default_value, const char* help, CVarFlags flags = CVarFlags::None)
        : CVarBase(name, help, flags, type_of()), value_(default_value), default_(default_value) {}

    T get() const { return value_.load(std::memory_order_relaxed); }
    T default_value() const { return default_; }

private:
    friend class CVarRegistry;

    static constexpr CVarType type_of() {
        if constexpr (std::same_as<T, bool>) {
            return CVarType::Bool;
        } else if constexpr (std::same_as<T, i32>) {
            return CVarType::I32;
        } else {
            return CVarType::F32;
        }
    }

    void store(T value) { value_.store(value, std::memory_order_relaxed); }

    std::atomic<T> value_;
    T              default_;
};

// A text cvar: main thread only. Owns its value once it differs from the default (until Q31 an
// Array<char> on the heap under `tag`); allocates nothing while it holds the default.
template <>
class CVar<std::string_view> final : public CVarBase {
public:
    CVar(const char* name, const char* default_value, const char* help, CVarFlags flags = CVarFlags::None,
         MemoryTag tag = MemoryTag::Core);

    // Valid until the registry next writes this cvar (at frame start).
    std::string_view get() const;
    std::string_view default_value() const { return default_; }

private:
    friend class CVarRegistry;

    void store(std::string_view value);

    Array<char> value_;
    const char* default_;
    bool        overridden_ = false;
};

// Every cvar and command by name. Owned by app::Engine as its first member, so it outlives the
// modules whose cvars it points to. Main thread only. Not copyable or movable.
//
// Startup: set_pending_from_config, then set_pending_from_command_line (later values win); each
// module's register_cvars calls add(), which applies the pending value; report_unknown_pending at
// the end of init. Every frame: apply_queued() at frame start runs the lines given to execute().
class CVarRegistry {
public:
    explicit CVarRegistry(MemoryTag tag);

    CVarRegistry(const CVarRegistry&) = delete;
    CVarRegistry& operator=(const CVarRegistry&) = delete;
    CVarRegistry(CVarRegistry&&) = delete;
    CVarRegistry& operator=(CVarRegistry&&) = delete;

    // A name already used by a cvar or a command asserts and is ignored.
    template <typename T>
    void add(CVar<T>& cvar) {
        add_cvar(cvar);
    }

    // `name` and `help` must outlive the registry (string literals).
    void add_command(const char* name, CommandFn fn, void* user_data, const char* help);

    // A value for a cvar that registers later; replaces an earlier value for the same name. If the
    // cvar is already registered, the value applies now. Values ignore ReadOnly. If `name` is a
    // registered command, it runs now with `value` split into arguments (startup commands such as
    // `bind space jump`); a command registered later is not run, and its name is reported as unknown.
    void set_pending(std::string_view name, std::string_view value);

    // aurora.cfg text: one `name value` per line; blank lines and lines starting with # or // skipped.
    void set_pending_from_config(std::string_view text);

    // `+name value` pairs; other arguments (and argv[0]) are left to the application.
    void set_pending_from_command_line(i32 argc, const char* const* argv);

    // Warns about pending values whose cvar never registered, drops them, and returns how many.
    usize report_unknown_pending();

    // Queues each line of `text` for the next apply_queued: `name` prints a cvar, `name value` sets
    // it, anything else runs a command (built in: `help`, `find <prefix>`).
    void execute(std::string_view text);

    // Frame start: runs the queued lines and returns how many ran. Lines queued while running
    // wait for the next call.
    usize apply_queued();

    bool  contains(StringId name) const { return entries_.contains(name); }
    usize size() const { return entries_.size(); }

private:
    struct Entry {
        const char* name;
        const char* help;
        CVarBase*   cvar; // nullptr for a command
        CommandFn   fn;
        void*       user_data;
    };

    struct Pending {
        Array<char> text; // name followed by value, in one allocation
        usize       name_length;

        std::string_view name() const { return {text.data(), name_length}; }
        std::string_view value() const { return {text.data() + name_length, text.size() - name_length}; }
    };

    void add_cvar(CVarBase& cvar);
    bool add_entry(StringId id, const Entry& entry);
    void run_line(std::string_view line);
    bool assign(CVarBase& cvar, std::string_view value, const char* source); // value text only, no name
    void print(const Entry& entry) const;
    void list(std::string_view prefix) const;

    static void help_command(std::span<const std::string_view> args, void* user_data);
    static void find_command(std::span<const std::string_view> args, void* user_data);

    MemoryTag                  tag_;
    HashMap<StringId, Entry>   entries_;
    HashMap<StringId, Pending> pending_;
    Array<char>                queue_; // queued lines, each ending in '\n'
};

} // namespace aurora
