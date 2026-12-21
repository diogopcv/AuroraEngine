#include "test/aurora_test.h"

#include "platform/window.h"

#include "core/memory/heap.h"

// The window is Win32 only; the harness builds without it.
#if defined(_WIN32)

    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>

    #include <string_view>

using namespace aurora;

namespace {

HWND hwnd_of(const platform::Window& window) {
    return static_cast<HWND>(window.native_handle());
}

// Pumps, swaps and returns how many events of `type` became readable.
usize collect(platform::Window& window, platform::WindowEventType type, platform::WindowEvent* last = nullptr) {
    window.pump_messages();
    window.events().swap();
    usize count = 0;
    for (const platform::WindowEvent& event : window.events().read()) {
        if (event.type == type) {
            ++count;
            if (last != nullptr) {
                *last = event;
            }
        }
    }
    return count;
}

u32 scaled(u32 logical, u32 dpi) {
    return static_cast<u32>(MulDiv(static_cast<int>(logical), static_cast<int>(dpi), static_cast<int>(platform::default_dpi)));
}

} // namespace

TEST_SUITE("window") {

TEST_CASE("a window opens with its client area scaled to the monitor") {
    platform::Window window;
    REQUIRE(window.create({.title = "Aurora test ção", .width = 640, .height = 360, .visible = false}));
    CHECK(window.is_open());
    CHECK(window.dpi() >= platform::default_dpi);
    CHECK(window.width() == scaled(640, window.dpi()));
    CHECK(window.height() == scaled(360, window.dpi()));

    wchar_t title[64] = {};
    GetWindowTextW(hwnd_of(window), title, 64);
    CHECK(std::wstring_view(title) == L"Aurora test \u00e7\u00e3o");
}

TEST_CASE("resizing reports the new client area") {
    platform::Window window;
    REQUIRE(window.create({.width = 640, .height = 360, .visible = false}));
    collect(window, platform::WindowEventType::Resized); // events from creation

    SetWindowPos(hwnd_of(window), nullptr, 0, 0, 900, 700, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    RECT client{};
    GetClientRect(hwnd_of(window), &client);

    platform::WindowEvent event;
    CHECK(collect(window, platform::WindowEventType::Resized, &event) >= 1);
    CHECK(event.width == static_cast<u32>(client.right));
    CHECK(event.height == static_cast<u32>(client.bottom));
    CHECK(window.width() == static_cast<u32>(client.right));
    CHECK_FALSE(event.minimized);
}

TEST_CASE("closing is a request: the window stays open") {
    platform::Window window;
    REQUIRE(window.create({.visible = false}));
    PostMessageW(hwnd_of(window), WM_CLOSE, 0, 0);
    CHECK(collect(window, platform::WindowEventType::CloseRequested) == 1);
    CHECK(window.is_open());
    CHECK(IsWindow(hwnd_of(window)));
}

TEST_CASE("a DPI change applies the suggested size and reports both") {
    platform::Window window;
    REQUIRE(window.create({.width = 640, .height = 360, .visible = false}));
    collect(window, platform::WindowEventType::Resized);

    // What Windows sends when the window moves to a 200% monitor: the new DPI and a suggested rectangle.
    RECT suggested{100, 100, 100 + 1000, 100 + 600}; // fits any screen: Windows clamps larger windows
    SendMessageW(hwnd_of(window), WM_DPICHANGED, MAKEWPARAM(192, 192), reinterpret_cast<LPARAM>(&suggested));

    window.events().swap();
    usize dpi_events = 0;
    usize resizes    = 0;
    for (const platform::WindowEvent& event : window.events().read()) {
        dpi_events += event.type == platform::WindowEventType::DpiChanged && event.dpi == 192;
        resizes += event.type == platform::WindowEventType::Resized;
    }
    CHECK(dpi_events == 1);
    CHECK(resizes >= 1);
    CHECK(window.dpi() == 192);
    CHECK(window.dpi_scale() == doctest::Approx(2.0f)); // 192 / default_dpi

    RECT outer{};
    GetWindowRect(hwnd_of(window), &outer);
    CHECK(outer.right - outer.left == 1000);
    CHECK(outer.bottom - outer.top == 600);
}

TEST_CASE("one window at a time; a new one can open after the first is gone") {
    {
        platform::Window first;
        REQUIRE(first.create({.visible = false}));
        platform::Window second;
        bool             created = true;
        CHECK_ASSERTS(created = second.create({.visible = false}));
        if constexpr (AURORA_ASSERTS_ENABLED) {
            CHECK_FALSE(created);
            CHECK_FALSE(second.is_open());
        }
    }
    platform::Window again;
    CHECK(again.create({.visible = false}));
}

TEST_CASE("losing focus releases held input; mouse moves set the cursor") {
    platform::Window window;
    REQUIRE(window.create({.visible = false}));
    window.input().begin_frame();
    window.input().set(platform::InputCode::key(platform::Key::W), true);

    window.input().begin_frame();
    SendMessageW(hwnd_of(window), WM_KILLFOCUS, 0, 0);
    CHECK_FALSE(window.input().is_down(platform::Key::W));
    CHECK(window.input().was_released(platform::Key::W));

    SendMessageW(hwnd_of(window), WM_MOUSEMOVE, 0, MAKELPARAM(123, 45));
    CHECK(window.input().cursor_x() == 123);
    CHECK(window.input().cursor_y() == 45);
}

TEST_CASE("Alt alone does not open the window menu") {
    platform::Window window;
    REQUIRE(window.create({.visible = false}));
    // DefWindowProc would enter the menu loop here and only return after the menu closes.
    CHECK(SendMessageW(hwnd_of(window), WM_SYSCOMMAND, SC_KEYMENU, 0) == 0);
}

TEST_CASE("a window allocates nothing that outlives it") {
    const auto before = heap::stats(MemoryTag::Platform).live_blocks;
    {
        platform::Window window;
        REQUIRE(window.create({.visible = false}));
        SetWindowPos(hwnd_of(window), nullptr, 0, 0, 500, 400, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        collect(window, platform::WindowEventType::Resized);
    }
    CHECK(heap::stats(MemoryTag::Platform).live_blocks == before);
}

} // TEST_SUITE("window")

#endif // _WIN32
