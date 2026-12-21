#pragma once

#include "core/containers/event_queue.h"
#include "core/types.h"
#include "platform/input.h"

#include <string_view>

namespace aurora::platform {

// Windows' reference DPI: 100% scale. A logical pixel is 1/96 inch; physical = logical * dpi / 96.
inline constexpr u32 default_dpi = 96;

enum class WindowEventType : u8 {
    CloseRequested, // the user asked to close (close button, Alt+F4); the window stays open
    Resized,        // the client area changed size; width and height in physical pixels
    DpiChanged,     // the window moved to a monitor with another scale; dpi is the new value
    FocusChanged,   // focused tells which way
};

struct WindowEvent {
    WindowEventType type      = WindowEventType::Resized;
    u32             width     = 0;
    u32             height    = 0;
    u32             dpi       = 0;
    bool            minimized = false;
    bool            focused   = false;
};

struct WindowDesc {
    std::string_view title   = "Aurora";
    u32              width   = 1280; // client area in logical pixels (at 100% scale)
    u32              height  = 720;
    bool             visible = true;
};

// The application window. Single owner on the thread that created it, which must pump its messages.
// Messages become events in an EventQueue the owner swaps at frame start (EventQueue's contract).
// One window per process for now.
class Window {
public:
    Window() = default;
    ~Window();

    Window(const Window&)            = delete;
    Window& operator=(const Window&) = delete;
    Window(Window&&)                 = delete; // the OS keeps a pointer to this object
    Window& operator=(Window&&)      = delete;

    // Makes the process per-monitor DPI aware (v2) and creates the window. False, with a warning, on failure.
    [[nodiscard]] bool create(const WindowDesc& desc);

    // Handles every pending message; events go to events(). Returns without waiting.
    void pump_messages();

    // Blocks until a message arrives, for loops with nothing else to do.
    void wait_for_messages() const;

    EventQueue<WindowEvent>&       events() { return events_; }
    const EventQueue<WindowEvent>& events() const { return events_; }

    // Keyboard and mouse, from raw input while the window has focus. Call input().begin_frame()
    // before pump_messages, once per frame.
    InputState&       input() { return input_; }
    const InputState& input() const { return input_; }

    bool  is_open() const { return handle_ != nullptr; }
    u32   width() const { return width_; }   // client area, physical pixels
    u32   height() const { return height_; }
    u32   dpi() const { return dpi_; } // default_dpi at 100% scale
    f32   dpi_scale() const { return static_cast<f32>(dpi_) / static_cast<f32>(default_dpi); }
    bool  is_minimized() const { return minimized_; }
    bool  has_focus() const { return focused_; }
    void* native_handle() const { return handle_; } // HWND

private:
    friend struct WindowMessages;

    void*                   handle_    = nullptr;
    u32                     width_     = 0;
    u32                     height_    = 0;
    u32                     dpi_       = default_dpi;
    bool                    minimized_ = false;
    bool                    focused_   = false;
    EventQueue<WindowEvent> events_{MemoryTag::Platform};
    InputState              input_;
};

} // namespace aurora::platform
