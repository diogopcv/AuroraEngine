#pragma once

#include "core/containers/array.h"
#include "core/cvar.h"
#include "core/string_id.h"
#include "core/types.h"
#include "platform/input.h"

#include <string_view>

namespace aurora::app {

// A named thing the player does ("jump", "fire"), bound to keys or mouse buttons. A member of its
// owner, like a cvar, and registered with ActionMap::add. Read on the main thread after the frame
// start: pressed() and released() hold for the whole frame, so in fixed_update they are seen by
// every step of the frame (or by none, in a frame with no steps).
class Action {
public:
    Action(const char* name, const char* help);

    Action(const Action&)            = delete;
    Action& operator=(const Action&) = delete;

    bool down() const { return down_; }
    bool pressed() const { return pressed_; }   // went down this frame
    bool released() const { return released_; } // went up this frame

    const char* name() const { return name_; }
    const char* help() const { return help_; }
    StringId    id() const { return id_; }

private:
    friend class ActionMap;

    const char* name_;
    const char* help_;
    StringId    id_;
    bool        down_     = false;
    bool        pressed_  = false;
    bool        released_ = false;
};

// Actions and their bindings. Owned by app::Engine; main thread only. Bindings may name an action
// before it registers (the configuration file is read first); report_unknown_bindings warns about
// the ones that never found their action. Not copyable or movable.
class ActionMap {
public:
    static constexpr usize max_action_name = 31;

    explicit ActionMap(MemoryTag tag);

    ActionMap(const ActionMap&)            = delete;
    ActionMap& operator=(const ActionMap&) = delete;

    // `action` must outlive the map. A duplicate or invalid name asserts and is ignored.
    void add(Action& action);

    // Adds a binding; binding the same input to the same action twice does nothing.
    void bind(std::string_view action, platform::InputCode input);
    // Removes every binding of `action`.
    void unbind(std::string_view action);

    // The commands `bind <input> <action>`, `unbind <action>` and `bindings`.
    void register_commands(CVarRegistry& registry);

    usize report_unknown_bindings();

    // Frame start, after the window's messages: recomputes every action from the input.
    void update(const platform::InputState& input);

    // The inputs bound to `action`, in binding order. f(platform::InputCode).
    template <typename F>
    void for_each_binding(StringId action, F&& f) const {
        for (const Binding& binding : bindings_) {
            if (binding.action_id == action) {
                f(binding.input);
            }
        }
    }

    usize action_count() const { return actions_.size(); }
    usize binding_count() const { return bindings_.size(); }

private:
    struct Binding {
        char                action_name[max_action_name + 1];
        StringId            action_id;
        platform::InputCode input;
        Action*             action; // nullptr until the action registers
    };

    Action* find_action(StringId id) const;

    Array<Action*> actions_;
    Array<Binding> bindings_;
};

} // namespace aurora::app
