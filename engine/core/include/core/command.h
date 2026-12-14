#pragma once

#include "core/types.h"

#include <span>
#include <string_view>

namespace aurora {

inline constexpr usize max_command_tokens = 16;

// A console command. `args` excludes the command name and points into the line being executed:
// copy anything kept after the call. Runs on the main thread at frame start.
using CommandFn = void (*)(std::span<const std::string_view> args, void* user_data);

struct TokenizedLine {
    std::string_view tokens[max_command_tokens];
    usize            count     = 0;
    bool             truncated = false; // more than max_command_tokens tokens

    std::span<const std::string_view> span() const { return {tokens, count}; }
};

// Splits on spaces and tabs. A token that starts with '"' runs to the next '"' (or the end) and
// loses its quotes, so it may contain spaces. Tokens are views into `line`.
TokenizedLine tokenize_command(std::string_view line);

// `line` without leading and trailing spaces and tabs.
std::string_view trim_command(std::string_view line);

} // namespace aurora
