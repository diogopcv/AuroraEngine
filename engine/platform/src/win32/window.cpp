#include "platform/window.h"

#include "win32/utf16.h"
#include "win32/win32.h"

#include "core/assert.h"
#include "core/log.h"

#include <atomic>

namespace aurora::platform {

namespace {

constexpr const wchar_t* class_name   = L"AuroraWindow";
constexpr DWORD          window_style = WS_OVERLAPPEDWINDOW;

constinit std::atomic<bool> g_window_exists{false}; // one window per process for now (main thread)

HINSTANCE instance() {
    return GetModuleHandleW(nullptr);
}

} // namespace

// Has access to the window's state; the window procedure forwards every message here.
struct WindowMessages {
    static LRESULT handle(Window& window, HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
        switch (message) {
            case WM_CLOSE:
                window.events_.push({.type = WindowEventType::CloseRequested});
                return 0; // the owner decides; DefWindowProc would destroy the window

            case WM_SIZE: {
                window.minimized_ = wparam == SIZE_MINIMIZED;
                if (!window.minimized_) {
                    window.width_  = LOWORD(lparam);
                    window.height_ = HIWORD(lparam);
                }
                window.events_.push({.type      = WindowEventType::Resized,
                                     .width     = window.width_,
                                     .height    = window.height_,
                                     .dpi       = window.dpi_,
                                     .minimized = window.minimized_});
                return 0;
            }

            case WM_DPICHANGED: {
                window.dpi_ = HIWORD(wparam); // x and y DPI are always equal
                window.events_.push({.type = WindowEventType::DpiChanged, .dpi = window.dpi_});
                // Per-monitor v2: apply the size Windows suggests, which keeps the logical size. The
                // resulting WM_SIZE reports the new client area.
                const RECT* suggested = reinterpret_cast<const RECT*>(lparam);
                SetWindowPos(hwnd, nullptr, suggested->left, suggested->top, suggested->right - suggested->left,
                             suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
                return 0;
            }

            case WM_SETFOCUS:
            case WM_KILLFOCUS:
                window.focused_ = message == WM_SETFOCUS;
                window.events_.push({.type = WindowEventType::FocusChanged, .focused = window.focused_});
                return 0;

            default:
                return DefWindowProcW(hwnd, message, wparam, lparam);
        }
    }
};

namespace {

LRESULT CALLBACK window_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lparam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto* window = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (window == nullptr) {
        return DefWindowProcW(hwnd, message, wparam, lparam); // messages before WM_NCCREATE
    }
    return WindowMessages::handle(*window, hwnd, message, wparam, lparam);
}

} // namespace

Window::~Window() {
    if (handle_ == nullptr) {
        return;
    }
    const HWND hwnd = static_cast<HWND>(handle_);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0); // no more messages reach this object
    DestroyWindow(hwnd);
    UnregisterClassW(class_name, instance());
    handle_ = nullptr;
    g_window_exists.store(false, std::memory_order_relaxed);
}

bool Window::create(const WindowDesc& desc) {
    const bool already_exists = g_window_exists.load(std::memory_order_relaxed);
    AURORA_ASSERT(!already_exists && handle_ == nullptr, "only one window is supported");
    if (already_exists || handle_ != nullptr) {
        return false;
    }

    // Process-wide and settable once; fails harmlessly when a manifest or an earlier call already set it.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    WNDCLASSEXW window_class{};
    window_class.cbSize        = sizeof(window_class);
    window_class.style         = CS_HREDRAW | CS_VREDRAW;
    window_class.lpfnWndProc   = window_proc;
    window_class.hInstance     = instance();
    window_class.hCursor       = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); // IDC_ARROW, which is narrow without UNICODE
    window_class.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    window_class.lpszClassName = class_name;
    if (RegisterClassExW(&window_class) == 0) {
        AURORA_LOG_WARN("could not register the window class: error {}", GetLastError());
        return false;
    }

    Array<wchar_t> title(MemoryTag::Platform);
    if (!win32::to_utf16(desc.title, title)) {
        title.clear();
        title.push_back(L'\0');
    }

    // Size for the primary monitor's scale; corrected below if the window opens on another monitor.
    const UINT system_dpi = GetDpiForSystem();
    RECT       rect{0, 0, MulDiv(static_cast<int>(desc.width), static_cast<int>(system_dpi), static_cast<int>(default_dpi)),
              MulDiv(static_cast<int>(desc.height), static_cast<int>(system_dpi), static_cast<int>(default_dpi))};
    AdjustWindowRectExForDpi(&rect, window_style, FALSE, 0, system_dpi);

    const HWND hwnd = CreateWindowExW(0, class_name, title.data(), window_style, CW_USEDEFAULT, CW_USEDEFAULT,
                                      rect.right - rect.left, rect.bottom - rect.top, nullptr, nullptr, instance(), this);
    if (hwnd == nullptr) {
        AURORA_LOG_WARN("could not create the window: error {}", GetLastError());
        UnregisterClassW(class_name, instance());
        return false;
    }
    handle_ = hwnd;
    g_window_exists.store(true, std::memory_order_relaxed);

    dpi_ = GetDpiForWindow(hwnd);
    if (dpi_ != system_dpi) {
        RECT corrected{0, 0, MulDiv(static_cast<int>(desc.width), static_cast<int>(dpi_), static_cast<int>(default_dpi)),
                       MulDiv(static_cast<int>(desc.height), static_cast<int>(dpi_), static_cast<int>(default_dpi))};
        AdjustWindowRectExForDpi(&corrected, window_style, FALSE, 0, dpi_);
        SetWindowPos(hwnd, nullptr, 0, 0, corrected.right - corrected.left, corrected.bottom - corrected.top,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    RECT client{};
    GetClientRect(hwnd, &client);
    width_  = static_cast<u32>(client.right - client.left);
    height_ = static_cast<u32>(client.bottom - client.top);

    if (desc.visible) {
        ShowWindow(hwnd, SW_SHOW);
    }
    return true;
}

void Window::pump_messages() {
    MSG message;
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

void Window::wait_for_messages() const {
    WaitMessage();
}

} // namespace aurora::platform
