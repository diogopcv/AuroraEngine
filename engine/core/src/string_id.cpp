#include "core/string_id.h"

#include "core/assert.h"

#if AURORA_STRING_ID_NAMES
    #include <mimalloc.h>

    #include <functional>
    #include <mutex>
    #include <new>
    #include <string>
    #include <unordered_map>
#endif

namespace aurora {

#if AURORA_STRING_ID_NAMES

namespace {

// Like the heap's callsite registry: Debug-only, allocated straight from mimalloc so it is neither
// counted under a tag nor reported as a leak, and never destroyed, because names are recorded from
// static initializers and read until the process ends.
using Text = std::basic_string<char, std::char_traits<char>, mi_stl_allocator<char>>;
using NameMap = std::unordered_map<u64, Text, std::hash<u64>, std::equal_to<u64>,
                                   mi_stl_allocator<std::pair<const u64, Text>>>;

struct Registry {
    std::mutex mutex;
    NameMap    names;
};

Registry& registry() {
    static Registry* instance = new (mi_malloc(sizeof(Registry))) Registry();
    return *instance;
}

} // namespace

namespace detail {

void register_string_id_name(StringId id, std::string_view text) {
    bool collision = false;
    Text existing;
    {
        Registry& r = registry();
        const std::lock_guard lock(r.mutex);
        const auto [it, inserted] = r.names.try_emplace(id.value, text);
        if (!inserted && it->second != text) {
            collision = true;
            existing  = it->second;
        }
    }
    // After unlocking: a log sink may create names.
    AURORA_ASSERT(!collision, "StringId collision: \"{}\" and \"{}\" both hash to {:#018x}", existing, text, id.value);
}

} // namespace detail

std::string_view string_id_name(StringId id) {
    Registry& r = registry();
    const std::lock_guard lock(r.mutex);
    const auto it = r.names.find(id.value);
    // Nodes never move or disappear, so the view outlives the lock.
    return it != r.names.end() ? std::string_view(it->second) : std::string_view("?");
}

#else

namespace detail {

void register_string_id_name(StringId, std::string_view) {}

} // namespace detail

std::string_view string_id_name(StringId) {
    return "?";
}

#endif

} // namespace aurora
