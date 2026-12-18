#include "platform/thread.h"

#include "win32/utf16.h"
#include "win32/win32.h"

#include "core/log.h"

namespace aurora::platform {

void set_current_thread_name(std::string_view name) {
    Array<wchar_t> wide(MemoryTag::Platform);
    if (!win32::to_utf16(name, wide)) {
        AURORA_LOG_WARN("thread name is not valid UTF-8");
        return;
    }
    SetThreadDescription(GetCurrentThread(), wide.data());
}

} // namespace aurora::platform
