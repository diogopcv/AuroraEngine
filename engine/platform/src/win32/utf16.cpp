#include "win32/utf16.h"

#include "win32/win32.h"

#include <climits>
#include <cstring>

namespace aurora::platform::win32 {

bool to_utf16(std::string_view text, Array<wchar_t>& out) {
    out.clear();
    AURORA_ASSERT(text.size() < INT_MAX, "text of {} bytes is too long to convert", text.size());
    if (text.size() >= INT_MAX) {
        return false;
    }
    const int length = static_cast<int>(text.size());
    if (length > 0) {
        const int needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), length, nullptr, 0);
        if (needed <= 0) {
            return false;
        }
        out.resize(static_cast<usize>(needed));
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), length, out.data(), needed);
    }
    out.push_back(L'\0');
    return true;
}

bool append_utf8(const wchar_t* text, usize length, Array<char>& out) {
    AURORA_ASSERT(length < INT_MAX, "text of {} units is too long to convert", length);
    if (length == 0) {
        return true;
    }
    if (length >= INT_MAX) {
        return false;
    }
    const int units  = static_cast<int>(length);
    const int needed = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, units, nullptr, 0, nullptr, nullptr);
    if (needed <= 0) {
        return false;
    }
    const usize start = out.size();
    out.resize(start + static_cast<usize>(needed));
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, units, out.data() + start, needed, nullptr, nullptr);
    return true;
}

bool executable_directory_utf16(Array<wchar_t>& out) {
    out.clear();
    // GetModuleFileNameW truncates silently when the buffer is too small, so grow until it fits.
    usize capacity = MAX_PATH;
    for (;;) {
        out.resize(capacity);
        const DWORD written = GetModuleFileNameW(nullptr, out.data(), static_cast<DWORD>(capacity));
        if (written == 0) {
            out.clear();
            return false;
        }
        if (written < capacity) {
            out.resize(written);
            break;
        }
        capacity *= 2;
    }
    while (out.size() > 0 && out.back() != L'\\' && out.back() != L'/') {
        out.pop_back();
    }
    return out.size() > 0;
}

namespace {

bool is_absolute(std::string_view path) {
    if (!path.empty() && (path[0] == '/' || path[0] == '\\')) {
        return true; // rooted or UNC
    }
    return path.size() >= 2 && path[1] == ':'; // drive letter
}

} // namespace

bool to_native_path(std::string_view path, Array<wchar_t>& out) {
    if (is_absolute(path)) {
        return to_utf16(path, out);
    }
    Array<wchar_t> relative(MemoryTag::Platform);
    if (!to_utf16(path, relative) || !executable_directory_utf16(out)) {
        out.clear();
        return false;
    }
    const usize start = out.size();
    out.resize(start + relative.size()); // relative ends with its terminator
    std::memcpy(out.data() + start, relative.data(), relative.size() * sizeof(wchar_t));
    return true;
}

} // namespace aurora::platform::win32
