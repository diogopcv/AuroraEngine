#include "core/command.h"

namespace aurora {

namespace {

bool is_space(char c) {
    return c == ' ' || c == '\t';
}

} // namespace

std::string_view trim_command(std::string_view line) {
    while (!line.empty() && is_space(line.front())) {
        line.remove_prefix(1);
    }
    while (!line.empty() && is_space(line.back())) {
        line.remove_suffix(1);
    }
    return line;
}

TokenizedLine tokenize_command(std::string_view line) {
    TokenizedLine result;
    usize i = 0;
    while (i < line.size()) {
        while (i < line.size() && is_space(line[i])) {
            ++i;
        }
        if (i == line.size()) {
            break;
        }

        usize begin = i;
        usize end   = 0;
        if (line[i] == '"') {
            begin = ++i;
            while (i < line.size() && line[i] != '"') {
                ++i;
            }
            end = i;
            if (i < line.size()) {
                ++i; // closing quote
            }
        } else {
            while (i < line.size() && !is_space(line[i])) {
                ++i;
            }
            end = i;
        }

        if (result.count == max_command_tokens) {
            result.truncated = true;
            break;
        }
        result.tokens[result.count++] = line.substr(begin, end - begin);
    }
    return result;
}

} // namespace aurora
