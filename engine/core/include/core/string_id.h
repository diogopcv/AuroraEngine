#pragma once

#include "core/hash.h"
#include "core/types.h"

#include <compare>
#include <string_view>
#include <type_traits>

// Debug builds keep an id -> text table for logs and the debugger, and check it for collisions.
#if !defined(AURORA_STRING_ID_NAMES)
    #define AURORA_STRING_ID_NAMES AURORA_DEBUG
#endif

namespace aurora {

// A name as a 64-bit FNV-1a hash of its exact bytes. Stable across runs and machines, so it may be
// persisted; changing the algorithm is a format break. 0 means "no name".
struct StringId {
    u64 value = 0;

    constexpr bool is_valid() const { return value != 0; }

    friend constexpr bool operator==(StringId, StringId) = default;
    friend constexpr auto operator<=>(StringId, StringId) = default;
};

namespace detail {

inline constexpr u64 fnv1a_offset_basis = 0xcbf29ce484222325ull;
inline constexpr u64 fnv1a_prime        = 0x100000001b3ull;

constexpr u64 fnv1a_64(std::string_view text) {
    u64 hash = fnv1a_offset_basis;
    for (const char c : text) {
        hash ^= static_cast<u8>(c);
        hash *= fnv1a_prime;
    }
    return hash;
}

// Records `text` for `id`; asserts when `id` already names another text. No-op without names.
void register_string_id_name(StringId id, std::string_view text);

} // namespace detail

// Constant-evaluated: only hashes. At runtime in Debug: also records the text (thread-safe).
constexpr StringId make_string_id(std::string_view text) {
    const StringId id{detail::fnv1a_64(text)};
    if constexpr (AURORA_STRING_ID_NAMES) {
        if (!std::is_constant_evaluated()) {
            detail::register_string_id_name(id, text);
        }
    }
    return id;
}

// Always computed at compile time, so the text is not recorded: string_id_name knows it once the
// same text went through make_string_id at runtime.
consteval StringId operator""_sid(const char* text, usize length) {
    return StringId{detail::fnv1a_64(std::string_view(text, length))};
}

// The recorded text, or "?" (always "?" without names). Valid for the rest of the program.
std::string_view string_id_name(StringId id);

// Runtime-only bucket hash for HashMap; the id itself is the persistable value.
constexpr u64 hash_value(StringId id) {
    return hash_mix(id.value);
}

} // namespace aurora
