#include "test/aurora_test.h"

#include "app/action_map.h"
#include "app/engine.h"

#include "core/memory/heap.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace aurora;
using app::Action;
using app::ActionMap;
using platform::InputCode;
using platform::InputState;
using platform::Key;
using platform::MouseButton;

namespace {

// One frame: clear the edges, apply the changes, update the actions.
template <typename F>
void frame(InputState& input, ActionMap& actions, F&& changes) {
    input.begin_frame();
    changes(input);
    actions.update(input);
}

std::vector<std::string> bindings_of(const ActionMap& actions, const Action& action) {
    std::vector<std::string> names;
    actions.for_each_binding(action.id(), [&](InputCode input) { names.emplace_back(platform::input_name(input)); });
    return names;
}

} // namespace

TEST_SUITE("action_map") {

TEST_CASE("a bound key drives its action: pressed, held, released") {
    ActionMap  actions(MemoryTag::Debug);
    Action     jump{"jump", "Jumps"};
    InputState input;
    actions.add(jump);
    actions.bind("jump", InputCode::key(Key::Space));

    frame(input, actions, [](InputState& in) { in.set(InputCode::key(Key::Space), true); });
    CHECK(jump.pressed());
    CHECK(jump.down());
    CHECK_FALSE(jump.released());

    frame(input, actions, [](InputState&) {});
    CHECK_FALSE(jump.pressed());
    CHECK(jump.down());

    frame(input, actions, [](InputState& in) { in.set(InputCode::key(Key::Space), false); });
    CHECK(jump.released());
    CHECK_FALSE(jump.down());

    frame(input, actions, [](InputState&) {});
    CHECK_FALSE(jump.released());
}

TEST_CASE("with two bindings, the second does not press again while the first is held") {
    ActionMap  actions(MemoryTag::Debug);
    Action     fire{"fire", "Fires"};
    InputState input;
    actions.add(fire);
    actions.bind("fire", InputCode::key(Key::F));
    actions.bind("fire", InputCode::mouse(MouseButton::Left));

    frame(input, actions, [](InputState& in) { in.set(InputCode::key(Key::F), true); });
    CHECK(fire.pressed());
    frame(input, actions, [](InputState& in) { in.set(InputCode::mouse(MouseButton::Left), true); });
    CHECK_FALSE(fire.pressed());
    frame(input, actions, [](InputState& in) { in.set(InputCode::key(Key::F), false); });
    CHECK_FALSE(fire.released()); // the mouse button still holds it
    CHECK(fire.down());
    frame(input, actions, [](InputState& in) { in.set(InputCode::mouse(MouseButton::Left), false); });
    CHECK(fire.released());
}

TEST_CASE("a tap within one frame presses and releases the action in the same frame") {
    ActionMap  actions(MemoryTag::Debug);
    Action     use{"use", "Uses"};
    InputState input;
    actions.add(use);
    actions.bind("use", InputCode::key(Key::E));
    frame(input, actions, [](InputState& in) {
        in.set(InputCode::key(Key::E), true);
        in.set(InputCode::key(Key::E), false);
    });
    CHECK(use.pressed());
    CHECK(use.released());
    CHECK_FALSE(use.down());
}

TEST_CASE("a binding may come before its action; one that never finds it is reported") {
    ActionMap actions(MemoryTag::Debug);
    actions.bind("jump", InputCode::key(Key::J));
    actions.bind("jmup", InputCode::key(Key::K));
    actions.bind("jump", InputCode::key(Key::J)); // duplicate: ignored
    Action jump{"jump", "Jumps"};
    actions.add(jump);
    CHECK(bindings_of(actions, jump) == std::vector<std::string>{"j"});
    CHECK(actions.report_unknown_bindings() == 1);

    InputState input;
    frame(input, actions, [](InputState& in) { in.set(InputCode::key(Key::J), true); });
    CHECK(jump.pressed());
}

TEST_CASE("bind, unbind and bindings are console commands") {
    CVarRegistry registry(MemoryTag::Debug);
    ActionMap    actions(MemoryTag::Debug);
    Action       jump{"jump", "Jumps"};
    actions.add(jump);
    actions.register_commands(registry);

    registry.execute("bind space jump\nbind mouse_left jump\nbind spacebar jump\nbind space");
    registry.apply_queued();
    CHECK(bindings_of(actions, jump) == std::vector<std::string>{"space", "mouse_left"});

    registry.execute("bindings\nunbind jump");
    registry.apply_queued();
    CHECK(bindings_of(actions, jump).empty());
    CHECK(actions.binding_count() == 0);
}

TEST_CASE("duplicate and invalid action names assert and are ignored") {
    ActionMap actions(MemoryTag::Debug);
    Action    a{"same", "First"};
    Action    b{"same", "Second"};
    Action    bad{"has space", "Invalid"};
    actions.add(a);
    CHECK_ASSERTS(actions.add(b));
    CHECK_ASSERTS(actions.add(bad));
    if constexpr (AURORA_ASSERTS_ENABLED) {
        CHECK(actions.action_count() == 1);
    }
}

TEST_CASE("the engine reads bindings from its configuration file before the game adds its own") {
    const std::filesystem::path cfg = std::filesystem::temp_directory_path() / "aurora_bindings_test.cfg";
    {
        std::ofstream file(cfg, std::ios::binary);
        file << "bind j test.jump\nbind mouse_right test.jump\n";
    }
    struct BindingGame final : app::Game {
        Action jump{"test.jump", "Jumps"};
        void register_actions(ActionMap& actions) override {
            actions.add(jump);
            actions.bind("test.jump", InputCode::key(Key::Space));
        }
    } game;

    const std::u8string path = cfg.u8string();
    app::EngineConfig config;
    config.config_file = std::string_view(reinterpret_cast<const char*>(path.data()), path.size());
    config.log_file    = "";
    config.crash_dump  = "";
    config.window      = false;
    {
        app::Engine engine;
        REQUIRE(engine.init(config, game));
        CHECK(bindings_of(engine.actions(), game.jump) == std::vector<std::string>{"j", "mouse_right", "space"});
    }
    std::error_code ignored;
    std::filesystem::remove(cfg, ignored);
}

TEST_CASE("the action map's memory is counted under its tag and freed with it") {
    const auto before = heap::stats(MemoryTag::Debug).live_blocks;
    {
        ActionMap actions(MemoryTag::Debug);
        Action    jump{"jump", "Jumps"};
        actions.add(jump);
        actions.bind("jump", InputCode::key(Key::Space));
        CHECK(heap::stats(MemoryTag::Debug).live_blocks > before);
    }
    CHECK(heap::stats(MemoryTag::Debug).live_blocks == before);
}

} // TEST_SUITE("action_map")
