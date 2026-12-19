#include "platform/file.h"

#include "win32/utf16.h"
#include "win32/win32.h"

#include "core/log.h"

namespace aurora::platform {

namespace {

// Closes the handle on every return path.
struct FileHandle {
    HANDLE handle = INVALID_HANDLE_VALUE;
    ~FileHandle() {
        if (handle != INVALID_HANDLE_VALUE) {
            CloseHandle(handle);
        }
    }
};

FileResult open_failure(std::string_view path, DWORD error) {
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) {
        return FileResult::NotFound;
    }
    AURORA_LOG_WARN("could not open \"{}\": error {}", path, error);
    return FileResult::Failed;
}

} // namespace

FileResult read_file(std::string_view path, Array<u8>& out) {
    out.clear();

    // Write sharing lets this read a file another handle is writing, such as the open log file;
    // the bytes are whatever was written when the size was read.
    FileHandle file;
    {
        Array<wchar_t> native(MemoryTag::Platform);
        if (!win32::to_native_path(path, native)) {
            AURORA_LOG_WARN("path \"{}\" is not valid UTF-8", path);
            return FileResult::Failed;
        }
        file.handle = CreateFileW(native.data(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                  FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    }
    if (file.handle == INVALID_HANDLE_VALUE) {
        return open_failure(path, GetLastError());
    }

    LARGE_INTEGER size;
    if (!GetFileSizeEx(file.handle, &size) || size.QuadPart < 0) {
        AURORA_LOG_WARN("could not get the size of \"{}\": error {}", path, GetLastError());
        return FileResult::Failed;
    }
    const usize total = static_cast<usize>(size.QuadPart);
    out.resize(total);

    // ReadFile takes a 32-bit count, so large files are read in pieces.
    usize done = 0;
    while (done < total) {
        const usize remaining = total - done;
        const DWORD chunk     = remaining > 0x4000'0000u ? 0x4000'0000u : static_cast<DWORD>(remaining);
        DWORD       read      = 0;
        if (!ReadFile(file.handle, out.data() + done, chunk, &read, nullptr) || read == 0) {
            AURORA_LOG_WARN("could not read \"{}\": error {}", path, GetLastError());
            out.clear();
            return FileResult::Failed;
        }
        done += read;
    }
    return FileResult::Ok;
}

bool executable_directory(Array<char>& out) {
    out.clear();
    Array<wchar_t> wide(MemoryTag::Platform);
    if (!win32::executable_directory_utf16(wide) || !win32::append_utf8(wide.data(), wide.size(), out)) {
        out.clear();
        return false;
    }
    for (char& c : out) {
        if (c == '\\') {
            c = '/';
        }
    }
    return true;
}

} // namespace aurora::platform
