#pragma once

#include "core/types.h"

#include <string_view>

namespace aurora::platform {

// Keys by physical position: PS/2 set 1 scancodes, with 0x100 added for the E0-prefixed ones. The
// names are those of the US layout, so `w` is the key below `2` on every layout (Z on AZERTY).
// KEY(enumerator, scancode, config name); the parameter is not X because one of the keys is.
// X(enumerator, scancode, config name)
#define AURORA_KEYS(KEY)                                                                                                 \
    KEY(Escape, 0x01, "escape") KEY(Num1, 0x02, "1") KEY(Num2, 0x03, "2") KEY(Num3, 0x04, "3") KEY(Num4, 0x05, "4")              \
    KEY(Num5, 0x06, "5") KEY(Num6, 0x07, "6") KEY(Num7, 0x08, "7") KEY(Num8, 0x09, "8") KEY(Num9, 0x0A, "9") KEY(Num0, 0x0B, "0") \
    KEY(Minus, 0x0C, "minus") KEY(Equals, 0x0D, "equals") KEY(Backspace, 0x0E, "backspace") KEY(Tab, 0x0F, "tab")            \
    KEY(Q, 0x10, "q") KEY(W, 0x11, "w") KEY(E, 0x12, "e") KEY(R, 0x13, "r") KEY(T, 0x14, "t") KEY(Y, 0x15, "y") KEY(U, 0x16, "u")   \
    KEY(I, 0x17, "i") KEY(O, 0x18, "o") KEY(P, 0x19, "p") KEY(LeftBracket, 0x1A, "left_bracket")                               \
    KEY(RightBracket, 0x1B, "right_bracket") KEY(Enter, 0x1C, "enter") KEY(LeftCtrl, 0x1D, "left_ctrl") KEY(A, 0x1E, "a")      \
    KEY(S, 0x1F, "s") KEY(D, 0x20, "d") KEY(F, 0x21, "f") KEY(G, 0x22, "g") KEY(H, 0x23, "h") KEY(J, 0x24, "j") KEY(K, 0x25, "k")   \
    KEY(L, 0x26, "l") KEY(Semicolon, 0x27, "semicolon") KEY(Apostrophe, 0x28, "apostrophe") KEY(Grave, 0x29, "grave")         \
    KEY(LeftShift, 0x2A, "left_shift") KEY(Backslash, 0x2B, "backslash") KEY(Z, 0x2C, "z") KEY(X, 0x2D, "x") KEY(C, 0x2E, "c")  \
    KEY(V, 0x2F, "v") KEY(B, 0x30, "b") KEY(N, 0x31, "n") KEY(M, 0x32, "m") KEY(Comma, 0x33, "comma") KEY(Period, 0x34, "period") \
    KEY(Slash, 0x35, "slash") KEY(RightShift, 0x36, "right_shift") KEY(NumpadMultiply, 0x37, "numpad_multiply")             \
    KEY(LeftAlt, 0x38, "left_alt") KEY(Space, 0x39, "space") KEY(CapsLock, 0x3A, "caps_lock") KEY(F1, 0x3B, "f1")             \
    KEY(F2, 0x3C, "f2") KEY(F3, 0x3D, "f3") KEY(F4, 0x3E, "f4") KEY(F5, 0x3F, "f5") KEY(F6, 0x40, "f6") KEY(F7, 0x41, "f7")       \
    KEY(F8, 0x42, "f8") KEY(F9, 0x43, "f9") KEY(F10, 0x44, "f10") KEY(NumLock, 0x45, "num_lock")                               \
    KEY(ScrollLock, 0x46, "scroll_lock") KEY(Numpad7, 0x47, "numpad_7") KEY(Numpad8, 0x48, "numpad_8")                      \
    KEY(Numpad9, 0x49, "numpad_9") KEY(NumpadMinus, 0x4A, "numpad_minus") KEY(Numpad4, 0x4B, "numpad_4")                    \
    KEY(Numpad5, 0x4C, "numpad_5") KEY(Numpad6, 0x4D, "numpad_6") KEY(NumpadPlus, 0x4E, "numpad_plus")                      \
    KEY(Numpad1, 0x4F, "numpad_1") KEY(Numpad2, 0x50, "numpad_2") KEY(Numpad3, 0x51, "numpad_3") KEY(Numpad0, 0x52, "numpad_0")\
    KEY(NumpadPeriod, 0x53, "numpad_period") KEY(IsoBackslash, 0x56, "iso_backslash") KEY(F11, 0x57, "f11")                 \
    KEY(F12, 0x58, "f12") KEY(NumpadEnter, 0x11C, "numpad_enter") KEY(RightCtrl, 0x11D, "right_ctrl")                       \
    KEY(NumpadDivide, 0x135, "numpad_divide") KEY(PrintScreen, 0x137, "print_screen") KEY(RightAlt, 0x138, "right_alt")     \
    KEY(Home, 0x147, "home") KEY(Up, 0x148, "up") KEY(PageUp, 0x149, "page_up") KEY(Left, 0x14B, "left")                       \
    KEY(Right, 0x14D, "right") KEY(End, 0x14F, "end") KEY(Down, 0x150, "down") KEY(PageDown, 0x151, "page_down")              \
    KEY(Insert, 0x152, "insert") KEY(Delete, 0x153, "delete") KEY(LeftSuper, 0x15B, "left_super")                           \
    KEY(RightSuper, 0x15C, "right_super") KEY(Menu, 0x15D, "menu")

enum class Key : u16 {
    None = 0,
#define AURORA_KEY_ENUMERATOR(name, code, text) name = code,
    AURORA_KEYS(AURORA_KEY_ENUMERATOR)
#undef AURORA_KEY_ENUMERATOR
};

inline constexpr u32 key_code_count = 0x200; // scancodes and E0 scancodes fit below this

enum class MouseButton : u8 { Left, Right, Middle, X1, X2, Count };

// A key or a mouse button, as bindings name them ("space", "mouse_left").
struct InputCode {
    enum class Kind : u8 { None, Key, Mouse };
    Kind kind  = Kind::None;
    u16  value = 0;

    static constexpr InputCode key(Key k) { return {Kind::Key, static_cast<u16>(k)}; }
    static constexpr InputCode mouse(MouseButton b) { return {Kind::Mouse, static_cast<u16>(b)}; }
    constexpr bool is_valid() const { return kind != Kind::None; }
    friend constexpr bool operator==(InputCode, InputCode) = default;
};

// The name in configuration files, or "" for an unnamed key.
std::string_view input_name(InputCode input);
// The code for a name, ASCII case-insensitive; invalid (kind None) for an unknown name.
InputCode input_from_name(std::string_view name);

// Keyboard and mouse state for one frame. The window writes it from raw input; tests write it directly.
// begin_frame() at frame start clears the per-frame part (presses, releases, motion, wheel), then the
// messages of the frame update it, so a key pressed and released within one frame still shows both.
// Single owner, main thread.
class InputState {
public:
    void begin_frame();

    bool is_down(InputCode input) const;
    bool was_pressed(InputCode input) const;  // went down during this frame's messages
    bool was_released(InputCode input) const; // went up during this frame's messages

    bool is_down(Key key) const { return is_down(InputCode::key(key)); }
    bool was_pressed(Key key) const { return was_pressed(InputCode::key(key)); }
    bool was_released(Key key) const { return was_released(InputCode::key(key)); }
    bool is_down(MouseButton b) const { return is_down(InputCode::mouse(b)); }
    bool was_pressed(MouseButton b) const { return was_pressed(InputCode::mouse(b)); }
    bool was_released(MouseButton b) const { return was_released(InputCode::mouse(b)); }

    i32 mouse_dx() const { return mouse_dx_; } // raw mouse counts this frame, unaffected by cursor speed
    i32 mouse_dy() const { return mouse_dy_; } // positive is down
    f32 wheel() const { return wheel_; }       // notches this frame, positive away from the user
    i32 cursor_x() const { return cursor_x_; } // last cursor position in the client area, physical pixels
    i32 cursor_y() const { return cursor_y_; }

    // Writers. A repeated "down" (keyboard auto-repeat) changes nothing.
    void set(InputCode input, bool down);
    void add_mouse_motion(i32 dx, i32 dy);
    void add_wheel(f32 notches);
    void set_cursor(i32 x, i32 y);
    // Everything held goes up (released this frame): focus lost, so no key stays stuck.
    void release_all();

private:
    static constexpr u32 bit_count  = key_code_count + static_cast<u32>(MouseButton::Count);
    static constexpr u32 word_count = (bit_count + 63) / 64;

    static u32  bit_of(InputCode input);
    static bool test(const u64 (&bits)[word_count], u32 bit) { return (bits[bit / 64] >> (bit % 64)) & 1u; }

    u64 down_[word_count]     = {};
    u64 pressed_[word_count]  = {};
    u64 released_[word_count] = {};
    i32 mouse_dx_ = 0, mouse_dy_ = 0;
    f32 wheel_    = 0.0f;
    i32 cursor_x_ = 0, cursor_y_ = 0;
};

} // namespace aurora::platform
