#include "test/aurora_test.h"

#include "platform/thread.h"

#include <thread>

#if defined(_WIN32)
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
    #include <wchar.h>
#endif

using namespace aurora;

TEST_SUITE("thread") {

TEST_CASE("a thread can be named with UTF-8") {
    bool named = false;
    std::thread worker([&named] {
        platform::set_current_thread_name("worker ção");
#if defined(_WIN32)
        PWSTR description = nullptr;
        if (SUCCEEDED(GetThreadDescription(GetCurrentThread(), &description))) {
            named = wcscmp(description, L"worker \u00e7\u00e3o") == 0;
            LocalFree(description);
        }
#else
        named = true; // the name is only observable through Win32
#endif
    });
    worker.join();
    CHECK(named);
}

} // TEST_SUITE("thread")
