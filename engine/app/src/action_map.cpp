#include "app/action_map.h"

#include "core/assert.h"
#include "core/command.h"
#include "core/log.h"

#include <cstring>
#include <span>

namespace aurora::app {

namespace {

bool is_valid_action_name(std::string_view name) {
    if (name.empty() || name.size() > ActionMap::max_action_name) {
        return false;
    }
    for (const char c : name) {
        if (c == ' ' || c == '\t' || c == '"') {
            return false;
        }
    }
    return true;
}

StringId action_id(std::string_view name) {
    return StringId{detail::fnv1a_64(name)}; // lookups do not record names (as console lookups, D78)
}

void bind_command(std::span<const std::string_view> args, void* user_data) {
    if (args.size() != 2) {
        AURORA_LOG_WARN("bind: usage is bind <key or mouse button> <action>");
        return;
    }
    const platform::InputCode input = platform::input_from_name(args[0]);
    if (!input.is_valid()) {
        AURORA_LOG_WARN("bind: unknown key or mouse button \"{}\"", args[0]);
        return;
    }
    static_cast<ActionMap*>(user_data)->bind(args[1], input);
}

void unbind_command(std::span<const std::string_view> args, void* user_data) {
    if (args.size() != 1) {
        AURORA_LOG_WARN("unbind: usage is unbind <action>");
        return;
    }
    static_cast<ActionMap*>(user_data)->unbind(args[0]);
}

} // namespace

Action::Action(const char* name, const char* help) : name_(name), help_(help), id_(make_string_id(name)) {}

ActionMap::ActionMap(MemoryTag tag) : actions_(tag), bindings_(tag) {}

Action* ActionMap::find_action(StringId id) const {
    for (Action* action : actions_) {
        if (action->id() == id) {
            return action;
        }
    }
    return nullptr;
}

void ActionMap::add(Action& action) {
    const bool valid = is_valid_action_name(action.name());
    AURORA_ASSERT(valid, "action name \"{}\" is empty, longer than {} characters or has spaces or quotes", action.name(),
                  max_action_name);
    const bool duplicate = valid && find_action(action.id()) != nullptr;
    AURORA_ASSERT(!duplicate, "action \"{}\" is already registered", action.name());
    if (!valid || duplicate) {
        return;
    }
    actions_.push_back(&action);
    for (Binding& binding : bindings_) {
        if (binding.action_id == action.id()) {
            binding.action = &action;
        }
    }
}

void ActionMap::bind(std::string_view action, platform::InputCode input) {
    if (!is_valid_action_name(action)) {
        AURORA_LOG_WARN("bind: invalid action name \"{}\"", action);
        return;
    }
    AURORA_ASSERT(input.is_valid(), "binding an invalid input to \"{}\"", action);
    if (!input.is_valid()) {
        return;
    }
    const StringId id = action_id(action);
    for (const Binding& binding : bindings_) {
        if (binding.action_id == id && binding.input == input) {
            return;
        }
    }
    Binding binding{};
    std::memcpy(binding.action_name, action.data(), action.size());
    binding.action_id = id;
    binding.input     = input;
    binding.action    = find_action(id);
    bindings_.push_back(binding);
}

void ActionMap::unbind(std::string_view action) {
    const StringId id = action_id(action);
    for (usize i = bindings_.size(); i-- > 0;) {
        if (bindings_[i].action_id == id) {
            // Ordered removal keeps the binding order that `bindings` and for_each_binding show.
            for (usize j = i; j + 1 < bindings_.size(); ++j) {
                bindings_[j] = bindings_[j + 1];
            }
            bindings_.pop_back();
        }
    }
}

void ActionMap::register_commands(CVarRegistry& registry) {
    registry.add_command("bind", &bind_command, this, "bind <key or mouse button> <action>: adds a binding");
    registry.add_command("unbind", &unbind_command, this, "unbind <action>: removes every binding of the action");
    registry.add_command(
        "bindings",
        [](std::span<const std::string_view>, void* user_data) {
            const auto& map = *static_cast<const ActionMap*>(user_data);
            for (const Binding& binding : map.bindings_) {
                AURORA_LOG_INFO("  {} -> {}{}", platform::input_name(binding.input), binding.action_name,
                                binding.action == nullptr ? " (no such action)" : "");
            }
        },
        this, "Lists every binding");
}

usize ActionMap::report_unknown_bindings() {
    usize count = 0;
    for (const Binding& binding : bindings_) {
        if (binding.action == nullptr) {
            AURORA_LOG_WARN("input: \"{}\" is bound to unknown action \"{}\"", platform::input_name(binding.input),
                            binding.action_name);
            ++count;
        }
    }
    return count;
}

void ActionMap::update(const platform::InputState& input) {
    for (Action* action : actions_) {
        bool down = false, any_pressed = false, any_released = false;
        for (const Binding& binding : bindings_) {
            if (binding.action == action) {
                down         = down || input.is_down(binding.input);
                any_pressed  = any_pressed || input.was_pressed(binding.input);
                any_released = any_released || input.was_released(binding.input);
            }
        }
        const bool was_down = action->down_;
        // A tap within one frame (pressed and released, not down) still counts as both.
        action->pressed_  = !was_down && (down || any_pressed);
        action->released_ = !down && (was_down || (any_pressed && any_released));
        action->down_     = down;
    }
}

} // namespace aurora::app
