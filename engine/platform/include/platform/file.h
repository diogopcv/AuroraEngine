#pragma once

#include "core/containers/array.h"
#include "core/types.h"

#include <string_view>

// Whole-file access. Paths are UTF-8; '/' and '\' both work as separators. A relative path is
// relative to the executable's folder, never to the working directory. Any thread.
namespace aurora::platform {

enum class FileResult : u8 {
    Ok,
    NotFound, // the file or one of its folders does not exist
    Failed,   // anything else (access denied, sharing violation, invalid UTF-8); logged as a warning
};

// Replaces the contents of `out` with the file's bytes. On failure `out` is left empty.
[[nodiscard]] FileResult read_file(std::string_view path, Array<u8>& out);

// Replaces the contents of `out` with the executable's folder: UTF-8, '/' separators, ending in '/'.
[[nodiscard]] bool executable_directory(Array<char>& out);

} // namespace aurora::platform
