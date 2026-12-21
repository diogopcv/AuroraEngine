#include "platform/input.h"

#include "core/assert.h"

#include <iterator>

namespace aurora::platform {

namespace {

struct KeyName {
    Key              key;
    std::string_view name;
};

constexpr KeyName key_names[] = {
#define AURORA_KEY_NAME(name, code, text) {Key::name, text},
    AURORA_KEYS(AURORA_KEY_NAME)
#undef AURORA_KEY_NAME
};

constexpr std::string_view mouse_names[] = {"mouse_left", "mouse_right", "mouse_middle", "mouse_x1", "mouse_x2"};
static_assert(std::size(mouse_names) == static_cast<usize>(MouseButton::Count));

bool equals_ignoring_case(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (usize i = 0; i < a.size(); ++i) {
        const char x = (a[i] >= 'A' && a[i] <= 'Z') ? static_cast<char>(a[i] - 'A' + 'a') : a[i];
        if (x != b[i]) {
            return false;
        }
    }
    return true;
}

} // namespace

std::string_view input_name(InputCode input) {
    if (input.kind == InputCode::Kind::Mouse && input.value < std::size(mouse_names)) {
        return mouse_names[input.value];
    }
    if (input.kind == InputCode::Kind::Key) {
        for (const KeyName& entry : key_names) {
            if (static_cast<u16>(entry.key) == input.value) {
                return entry.name;
            }
        }
    }
    return {};
}

InputCode input_from_name(std::string_view name) {
    for (const KeyName& entry : key_names) {
        if (equals_ignoring_case(name, entry.name)) {
            return InputCode::key(entry.key);
        }
    }
    for (usize i = 0; i < std::size(mouse_names); ++i) {
        if (equals_ignoring_case(name, mouse_names[i])) {
            return InputCode::mouse(static_cast<MouseButton>(i));
        }
    }
    return {};
}

u32 InputState::bit_of(InputCode input) {
    switch (input.kind) {
        case InputCode::Kind::Key:
            return input.value < key_code_count ? input.value : bit_count;
        case InputCode::Kind::Mouse:
            return input.value < static_cast<u16>(MouseButton::Count) ? key_code_count + input.value : bit_count;
        case InputCode::Kind::None:
            break;
    }
    return bit_count;
}

void InputState::begin_frame() {
    for (u32 i = 0; i < word_count; ++i) {
        pressed_[i]  = 0;
        released_[i] = 0;
    }
    mouse_dx_ = 0;
    mouse_dy_ = 0;
    wheel_    = 0.0f;
}

bool InputState::is_down(InputCode input) const {
    const u32 bit = bit_of(input);
    return bit < bit_count && test(down_, bit);
}

bool InputState::was_pressed(InputCode input) const {
    const u32 bit = bit_of(input);
    return bit < bit_count && test(pressed_, bit);
}

bool InputState::was_released(InputCode input) const {
    const u32 bit = bit_of(input);
    return bit < bit_count && test(released_, bit);
}

void InputState::set(InputCode input, bool down) {
    const u32 bit = bit_of(input);
    AURORA_ASSERT(bit < bit_count, "invalid input code (kind {}, value {})", static_cast<u32>(input.kind), input.value);
    if (bit >= bit_count) {
        return;
    }
    const u64 mask = u64{1} << (bit % 64);
    u64&      word = down_[bit / 64];
    if (down == ((word & mask) != 0)) {
        return; // auto-repeat, or a release of a key that was never seen going down
    }
    if (down) {
        word |= mask;
        pressed_[bit / 64] |= mask;
    } else {
        word &= ~mask;
        released_[bit / 64] |= mask;
    }
}

void InputState::add_mouse_motion(i32 dx, i32 dy) {
    mouse_dx_ += dx;
    mouse_dy_ += dy;
}

void InputState::add_wheel(f32 notches) {
    wheel_ += notches;
}

void InputState::set_cursor(i32 x, i32 y) {
    cursor_x_ = x;
    cursor_y_ = y;
}

void InputState::release_all() {
    for (u32 i = 0; i < word_count; ++i) {
        released_[i] |= down_[i];
        down_[i] = 0;
    }
}

} // namespace aurora::platform
