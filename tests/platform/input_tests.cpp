#include "test/aurora_test.h"

#include "platform/input.h"

using namespace aurora;
using platform::InputCode;
using platform::InputState;
using platform::Key;
using platform::MouseButton;

TEST_SUITE("input") {

TEST_CASE("every key and mouse button has a name that maps back to it") {
#define AURORA_KEY_ROUND_TRIP(name, code, text)                                    \
    CHECK(platform::input_name(InputCode::key(Key::name)) == std::string_view(text)); \
    CHECK(platform::input_from_name(text) == InputCode::key(Key::name));
    AURORA_KEYS(AURORA_KEY_ROUND_TRIP)
#undef AURORA_KEY_ROUND_TRIP
    for (u16 i = 0; i < static_cast<u16>(MouseButton::Count); ++i) {
        const InputCode button = InputCode::mouse(static_cast<MouseButton>(i));
        CHECK(platform::input_from_name(platform::input_name(button)) == button);
    }
}

TEST_CASE("names ignore case; unknown names and codes have none") {
    CHECK(platform::input_from_name("SPACE") == InputCode::key(Key::Space));
    CHECK(platform::input_from_name("Mouse_Left") == InputCode::mouse(MouseButton::Left));
    CHECK_FALSE(platform::input_from_name("spacebar").is_valid());
    CHECK_FALSE(platform::input_from_name("").is_valid());
    CHECK(platform::input_name(InputCode::key(static_cast<Key>(0x7F))).empty());
    CHECK(platform::input_name(InputCode{}).empty());
}

TEST_CASE("a key goes down, stays down across frames, and goes up") {
    InputState input;
    input.begin_frame();
    input.set(InputCode::key(Key::W), true);
    CHECK(input.is_down(Key::W));
    CHECK(input.was_pressed(Key::W));
    CHECK_FALSE(input.was_released(Key::W));

    input.begin_frame();
    input.set(InputCode::key(Key::W), true); // auto-repeat
    CHECK(input.is_down(Key::W));
    CHECK_FALSE(input.was_pressed(Key::W));

    input.begin_frame();
    input.set(InputCode::key(Key::W), false);
    CHECK_FALSE(input.is_down(Key::W));
    CHECK(input.was_released(Key::W));
    CHECK_FALSE(input.is_down(Key::S));
}

TEST_CASE("a tap within one frame shows as pressed and released") {
    InputState input;
    input.begin_frame();
    input.set(InputCode::mouse(MouseButton::Left), true);
    input.set(InputCode::mouse(MouseButton::Left), false);
    CHECK_FALSE(input.is_down(MouseButton::Left));
    CHECK(input.was_pressed(MouseButton::Left));
    CHECK(input.was_released(MouseButton::Left));
}

TEST_CASE("losing focus releases everything held") {
    InputState input;
    input.begin_frame();
    input.set(InputCode::key(Key::LeftShift), true);
    input.set(InputCode::mouse(MouseButton::Right), true);
    input.begin_frame();
    input.release_all();
    CHECK_FALSE(input.is_down(Key::LeftShift));
    CHECK(input.was_released(Key::LeftShift));
    CHECK(input.was_released(MouseButton::Right));
    CHECK_FALSE(input.was_released(Key::A)); // only what was held
}

TEST_CASE("mouse motion and wheel add up within a frame and reset at the next") {
    InputState input;
    input.begin_frame();
    input.add_mouse_motion(3, -2);
    input.add_mouse_motion(4, 5);
    input.add_wheel(1.0f);
    input.add_wheel(0.5f);
    input.set_cursor(100, 200);
    CHECK(input.mouse_dx() == 7);
    CHECK(input.mouse_dy() == 3);
    CHECK(input.wheel() == doctest::Approx(1.5f));

    input.begin_frame();
    CHECK(input.mouse_dx() == 0);
    CHECK(input.wheel() == 0.0f);
    CHECK(input.cursor_x() == 100); // a position, not a delta
    CHECK(input.cursor_y() == 200);
}

TEST_CASE("an invalid input code asserts and changes nothing") {
    InputState input;
    CHECK_ASSERTS(input.set(InputCode{}, true));
    CHECK_ASSERTS(input.set(InputCode::key(static_cast<Key>(0x300)), true));
    CHECK_FALSE(input.is_down(InputCode{}));
}

} // TEST_SUITE("input")
