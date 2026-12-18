#pragma once

#include "core/containers/array.h"
#include "core/types.h"

#include <string_view>

// UTF-8 <-> UTF-16 at the Win32 boundary. Temporaries go on the heap under MemoryTag::Platform:
// these are cold paths, and the heap cannot be rewound under a caller's arena-backed array.
namespace aurora::platform::win32 {

// Replaces `out` with `text` in UTF-16 plus a terminating zero. False for invalid UTF-8.
bool to_utf16(std::string_view text, Array<wchar_t>& out);

// Appends `length` UTF-16 units as UTF-8, without a terminator. False for invalid UTF-16.
bool append_utf8(const wchar_t* text, usize length, Array<char>& out);

// Replaces `out` with the executable's folder in UTF-16, ending in a separator, without a terminator.
bool executable_directory_utf16(Array<wchar_t>& out);

// Replaces `out` with a zero-terminated path for CreateFileW: absolute paths as given,
// relative ones joined to the executable's folder. False for invalid UTF-8.
bool to_native_path(std::string_view path, Array<wchar_t>& out);

} // namespace aurora::platform::win32
