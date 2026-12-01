#pragma once

#include "core/handle.h"
#include "core/types.h"

#include <type_traits>

namespace aurora {

// Finalizer of splitmix64: spreads every input bit over the low bits used as bucket index.
constexpr u64 hash_mix(u64 x) {
    x ^= x >> 30;
    x *= 0xbf58476d1ce4e5b9ull;
    x ^= x >> 27;
    x *= 0x94d049bb133111ebull;
    x ^= x >> 31;
    return x;
}

// Key hashes for HashMap. Other key types add a `u64 hash_value(Key)` overload in their own
// namespace, found by argument-dependent lookup. Runtime-only: never persist these values.
template <typename T>
    requires std::is_integral_v<T> || std::is_enum_v<T>
constexpr u64 hash_value(T value) {
    if constexpr (std::is_enum_v<T>) {
        return hash_mix(static_cast<u64>(static_cast<std::underlying_type_t<T>>(value)));
    } else {
        return hash_mix(static_cast<u64>(value));
    }
}

template <typename T>
u64 hash_value(T* pointer) {
    return hash_mix(reinterpret_cast<uptr>(pointer));
}

template <typename T>
constexpr u64 hash_value(Handle<T> handle) {
    return hash_mix((static_cast<u64>(handle.generation) << 32) | handle.index);
}

} // namespace aurora
