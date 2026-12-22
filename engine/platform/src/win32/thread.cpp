#include "platform/thread.h"

#include "win32/utf16.h"
#include "win32/win32.h"

#include "core/log.h"
#include "core/profile.h"

#include <cstring>

namespace aurora::platform {

void set_current_thread_name(std::string_view name) {
    // The profiler first: on Windows it also calls SetThreadDescription, converting with mbstowcs
    // (the system code page, not UTF-8), so ours must come after it to be the one that stays.
    // It keeps its own copy of the bytes, which its viewer shows as UTF-8.
    char        terminated[64];
    const usize size = name.size() < sizeof(terminated) ? name.size() : sizeof(terminated) - 1;
    std::memcpy(terminated, name.data(), size);
    terminated[size] = '\0';
    AURORA_PROFILE_THREAD(terminated);

    Array<wchar_t> wide(MemoryTag::Platform);
    if (!win32::to_utf16(name, wide)) {
        AURORA_LOG_WARN("thread name is not valid UTF-8");
        return;
    }
    SetThreadDescription(GetCurrentThread(), wide.data());
}

} // namespace aurora::platform
