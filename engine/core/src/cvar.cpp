#include "core/cvar.h"

#include "core/assert.h"
#include "core/log.h"
#include "core/memory/allocator.h"
#include "core/memory/arena.h"

#include <algorithm>
#include <charconv>
#include <cstring>

namespace aurora {

namespace {

// Lookups hash without recording the text: console typos must not fill the Debug name table.
StringId lookup_id(std::string_view name) {
    return StringId{detail::fnv1a_64(name)};
}

bool is_valid_name(std::string_view name) {
    if (name.empty()) {
        return false;
    }
    return std::none_of(name.begin(), name.end(), [](char c) { return c == ' ' || c == '\t' || c == '"' || c == '\n' || c == '\r'; });
}

std::string_view strip_quotes(std::string_view value) {
    if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
        return value.substr(1, value.size() - 2);
    }
    return value;
}

bool parse_bool(std::string_view text, bool& out) {
    if (text == "1" || text == "true" || text == "on") {
        out = true;
        return true;
    }
    if (text == "0" || text == "false" || text == "off") {
        out = false;
        return true;
    }
    return false;
}

template <typename T>
bool parse_number(std::string_view text, T& out) {
    const char* const first = text.data();
    const char* const last  = text.data() + text.size();
    const auto [end, error] = std::from_chars(first, last, out);
    return error == std::errc() && end == last;
}

void copy_into(Array<char>& destination, std::string_view text) {
    destination.resize(text.size());
    if (!text.empty()) {
        std::memcpy(destination.data(), text.data(), text.size());
    }
}

std::string_view view_of(const Array<char>& text) {
    return {text.data(), text.size()};
}

} // namespace

const char* cvar_type_name(CVarType type) {
    switch (type) {
        case CVarType::Bool:   return "bool";
        case CVarType::I32:    return "i32";
        case CVarType::F32:    return "f32";
        case CVarType::String: return "string";
    }
    return "?";
}

// --- CVar<std::string_view> ---

CVar<std::string_view>::CVar(const char* name, const char* default_value, const char* help, CVarFlags flags, MemoryTag tag)
    : CVarBase(name, help, flags, CVarType::String), value_(tag), default_(default_value) {}

std::string_view CVar<std::string_view>::get() const {
    return overridden_ ? view_of(value_) : std::string_view(default_);
}

void CVar<std::string_view>::store(std::string_view value) {
    copy_into(value_, value);
    overridden_ = true;
}

// --- CVarRegistry ---

CVarRegistry::CVarRegistry(MemoryTag tag) : tag_(tag), entries_(tag), pending_(tag), queue_(tag) {
    add_command("help", &help_command, this, "Lists every cvar and command");
    add_command("find", &find_command, this, "find <prefix>: lists the cvars and commands whose name starts with prefix");
}

bool CVarRegistry::add_entry(StringId id, const Entry& entry) {
    const bool valid = is_valid_name(entry.name);
    AURORA_ASSERT(valid, "cvar or command name \"{}\" is empty or has spaces or quotes", entry.name);
    if (!valid) {
        return false;
    }
    const bool inserted = entries_.try_emplace(id, entry).second;
    AURORA_ASSERT(inserted, "\"{}\" is already registered as a cvar or command", entry.name);
    return inserted;
}

void CVarRegistry::add_cvar(CVarBase& cvar) {
    if (!add_entry(cvar.id(), Entry{cvar.name(), cvar.help(), &cvar, nullptr, nullptr})) {
        return;
    }
    Pending* const pending = pending_.find(cvar.id());
    if (pending == nullptr) {
        return;
    }
    static_cast<void>(assign(cvar, pending->value(), "startup"));
    pending_.erase(cvar.id());
}

void CVarRegistry::add_command(const char* name, CommandFn fn, void* user_data, const char* help) {
    AURORA_ASSERT(fn != nullptr, "command \"{}\" has no function", name);
    if (fn == nullptr) {
        return;
    }
    static_cast<void>(add_entry(make_string_id(name), Entry{name, help, nullptr, fn, user_data}));
}

void CVarRegistry::set_pending(std::string_view name, std::string_view value) {
    name = trim_command(name);
    if (!is_valid_name(name)) {
        AURORA_LOG_WARN("cvar: ignoring a startup value for an invalid name \"{}\"", name);
        return;
    }
    const StringId id = lookup_id(name);
    if (Entry* const entry = entries_.find(id); entry != nullptr) {
        if (entry->cvar == nullptr) {
            // A startup command (`bind space jump` in a config file): runs now, the value split into arguments.
            const TokenizedLine tokens = tokenize_command(value);
            if (tokens.truncated) {
                AURORA_LOG_WARN("cvar: \"{}\" has more than {} words; the rest is ignored", name, max_command_tokens);
            }
            entry->fn(tokens.span(), entry->user_data);
            return;
        }
        static_cast<void>(assign(*entry->cvar, value, "startup"));
        return;
    }

    pending_.erase(id);
    Pending pending{Array<char>(tag_), name.size()};
    pending.text.reserve(name.size() + value.size());
    copy_into(pending.text, name);
    pending.text.resize(name.size() + value.size());
    if (!value.empty()) {
        std::memcpy(pending.text.data() + name.size(), value.data(), value.size());
    }
    pending_.try_emplace(id, std::move(pending));
}

void CVarRegistry::set_pending_from_config(std::string_view text) {
    while (!text.empty()) {
        const usize      newline = text.find('\n');
        std::string_view line    = text.substr(0, newline);
        text.remove_prefix(newline == std::string_view::npos ? text.size() : newline + 1);

        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }
        line = trim_command(line);
        if (line.empty() || line.front() == '#' || line.starts_with("//")) {
            continue;
        }

        const usize            name_end = std::min(line.find_first_of(" \t"), line.size());
        const std::string_view name     = line.substr(0, name_end);
        const std::string_view value    = strip_quotes(trim_command(line.substr(name_end)));
        if (value.empty()) {
            AURORA_LOG_WARN("cvar: config line \"{}\" has no value", line);
            continue;
        }
        set_pending(name, value);
    }
}

void CVarRegistry::set_pending_from_command_line(i32 argc, const char* const* argv) {
    for (i32 i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (!arg.starts_with('+')) {
            continue;
        }
        if (i + 1 >= argc || std::string_view(argv[i + 1]).starts_with('+')) {
            AURORA_LOG_WARN("cvar: command-line argument {} has no value", arg);
            continue;
        }
        set_pending(arg.substr(1), argv[++i]);
    }
}

usize CVarRegistry::report_unknown_pending() {
    const usize count = pending_.size();
    pending_.for_each([](const StringId&, Pending& pending) {
        AURORA_LOG_WARN("cvar: unknown cvar \"{}\" set at startup to \"{}\"", pending.name(), pending.value());
    });
    pending_.clear();
    return count;
}

void CVarRegistry::execute(std::string_view text) {
    const usize old_size = queue_.size();
    queue_.resize(old_size + text.size() + 1);
    if (!text.empty()) {
        std::memcpy(queue_.data() + old_size, text.data(), text.size());
    }
    queue_[old_size + text.size()] = '\n';
}

usize CVarRegistry::apply_queued() {
    // Taken whole, so lines queued by commands go to the (now empty) queue for the next frame.
    const Array<char> lines(std::move(queue_));
    std::string_view  rest  = view_of(lines);
    usize             count = 0;
    while (!rest.empty()) {
        const usize newline = rest.find('\n');
        std::string_view line = rest.substr(0, newline);
        rest.remove_prefix(newline == std::string_view::npos ? rest.size() : newline + 1);
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }
        if (!trim_command(line).empty()) {
            run_line(line);
            ++count;
        }
    }
    return count;
}

void CVarRegistry::run_line(std::string_view line) {
    const TokenizedLine tokens = tokenize_command(line);
    if (tokens.count == 0) {
        return;
    }
    const std::string_view name = tokens.tokens[0];
    Entry* const entry = entries_.find(lookup_id(name));
    if (entry == nullptr) {
        AURORA_LOG_WARN("console: unknown cvar or command \"{}\"", name);
        return;
    }
    if (tokens.truncated) {
        AURORA_LOG_WARN("console: \"{}\" has more than {} words; the rest is ignored", name, max_command_tokens);
    }

    if (entry->cvar == nullptr) {
        entry->fn(tokens.span().subspan(1), entry->user_data);
        return;
    }

    CVarBase& cvar = *entry->cvar;
    if (tokens.count == 1) {
        print(*entry);
        return;
    }
    if (has_flag(cvar.flags(), CVarFlags::ReadOnly)) {
        AURORA_LOG_WARN("console: {} is read-only; set it in aurora.cfg or on the command line", cvar.name());
        return;
    }

    std::string_view value;
    if (cvar.type() == CVarType::String && tokens.count > 2) {
        // Unquoted text with spaces: everything after the name.
        const usize name_end = static_cast<usize>(name.data() + name.size() - line.data());
        value = trim_command(line.substr(name_end));
    } else if (cvar.type() == CVarType::String) {
        value = tokens.tokens[1];
    } else {
        if (tokens.count != 2) {
            AURORA_LOG_WARN("console: {} takes one value", cvar.name());
            return;
        }
        value = tokens.tokens[1];
    }
    if (assign(cvar, value, "console")) {
        print(*entry);
    }
}

bool CVarRegistry::assign(CVarBase& cvar, std::string_view value, const char* source) {
    bool ok = false;
    switch (cvar.type()) {
        case CVarType::Bool: {
            bool parsed = false;
            ok = parse_bool(value, parsed);
            if (ok) {
                static_cast<CVar<bool>&>(cvar).store(parsed);
            }
            break;
        }
        case CVarType::I32: {
            i32 parsed = 0;
            ok = parse_number(value, parsed);
            if (ok) {
                static_cast<CVar<i32>&>(cvar).store(parsed);
            }
            break;
        }
        case CVarType::F32: {
            f32 parsed = 0.0f;
            ok = parse_number(value, parsed);
            if (ok) {
                static_cast<CVar<f32>&>(cvar).store(parsed);
            }
            break;
        }
        case CVarType::String:
            static_cast<CVar<std::string_view>&>(cvar).store(value);
            ok = true;
            break;
    }
    if (!ok) {
        AURORA_LOG_WARN("cvar: \"{}\" is not a valid {} for {} ({})", value, cvar_type_name(cvar.type()), cvar.name(), source);
    }
    return ok;
}

void CVarRegistry::print(const Entry& entry) const {
    if (entry.cvar == nullptr) {
        AURORA_LOG_INFO("  {}: {}", entry.name, entry.help);
        return;
    }
    const CVarBase&   cvar      = *entry.cvar;
    const char* const read_only = has_flag(cvar.flags(), CVarFlags::ReadOnly) ? ", read-only" : "";
    switch (cvar.type()) {
        case CVarType::Bool: {
            const auto& typed = static_cast<const CVar<bool>&>(cvar);
            AURORA_LOG_INFO("  {} = {} (bool, default {}{}): {}", cvar.name(), typed.get(), typed.default_value(), read_only, cvar.help());
            break;
        }
        case CVarType::I32: {
            const auto& typed = static_cast<const CVar<i32>&>(cvar);
            AURORA_LOG_INFO("  {} = {} (i32, default {}{}): {}", cvar.name(), typed.get(), typed.default_value(), read_only, cvar.help());
            break;
        }
        case CVarType::F32: {
            const auto& typed = static_cast<const CVar<f32>&>(cvar);
            AURORA_LOG_INFO("  {} = {} (f32, default {}{}): {}", cvar.name(), typed.get(), typed.default_value(), read_only, cvar.help());
            break;
        }
        case CVarType::String: {
            const auto& typed = static_cast<const CVar<std::string_view>&>(cvar);
            AURORA_LOG_INFO("  {} = \"{}\" (string, default \"{}\"{}): {}", cvar.name(), typed.get(), typed.default_value(), read_only, cvar.help());
            break;
        }
    }
}

void CVarRegistry::list(std::string_view prefix) const {
    ScratchScope        scope = scratch();
    Array<const Entry*> found(Allocator::arena(scope.arena()));
    entries_.for_each([&](const StringId&, const Entry& entry) {
        if (std::string_view(entry.name).starts_with(prefix)) {
            found.push_back(&entry);
        }
    });
    std::sort(found.begin(), found.end(), [](const Entry* a, const Entry* b) { return std::strcmp(a->name, b->name) < 0; });
    for (const Entry* entry : found) {
        print(*entry);
    }
    AURORA_LOG_INFO("{} match(es)", found.size());
}

void CVarRegistry::help_command(std::span<const std::string_view>, void* user_data) {
    static_cast<const CVarRegistry*>(user_data)->list("");
}

void CVarRegistry::find_command(std::span<const std::string_view> args, void* user_data) {
    if (args.size() != 1) {
        AURORA_LOG_WARN("console: find takes one prefix");
        return;
    }
    static_cast<const CVarRegistry*>(user_data)->list(args[0]);
}

} // namespace aurora
