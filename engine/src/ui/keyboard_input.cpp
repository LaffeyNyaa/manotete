#include "manotete/engine/ui/keyboard_input.h"

#include <algorithm>
#include <cstdint>
#include <ranges>
#include <string>
#include <vector>

#include <SDL3/SDL.h>

namespace manotete::engine::ui {
struct keyboard_input::impl {
    std::vector<key_event> keys;
    std::string text_input;
    std::string composition;
};

keyboard_input::keyboard_input() : impl_(std::make_unique<impl>()) {}

keyboard_input::~keyboard_input() = default;

void keyboard_input::swap(keyboard_values &values) {
    impl_->keys.swap(values.keys);
    impl_->text_input.swap(values.text_input);
    impl_->composition.swap(values.composition);
}

bool keyboard_input::consume_key(std::uint32_t keycode) {
    const auto found =
        std::ranges::find_if(impl_->keys, [keycode](const key_event &event) {
            return !event.repeat && event.keycode == keycode;
        });

    if (found == impl_->keys.end()) {
        return false;
    }

    impl_->keys.erase(found);
    return true;
}

bool keyboard_input::caret_restart() const {
    return std::ranges::any_of(impl_->keys, [](const key_event &key) {
        if (key.repeat) {
            return false;
        }

        switch (key.keycode) {
        case SDLK_LCTRL:
        case SDLK_RCTRL:
        case SDLK_LSHIFT:
        case SDLK_RSHIFT:
        case SDLK_LALT:
        case SDLK_RALT:
        case SDLK_LGUI:
        case SDLK_RGUI:
        case SDLK_MODE:
            return false;
        default:
            return true;
        }
    });
}

void keyboard_input::set_keys(const std::vector<key_event> &values) {
    impl_->keys = values;
}

void keyboard_input::set_text_input(const std::string &value) {
    impl_->text_input = value;
}

void keyboard_input::set_composition(const std::string &value) {
    impl_->composition = value;
}

void keyboard_input::clear_text_input() { impl_->text_input.clear(); }

void keyboard_input::clear_keys() { impl_->keys.clear(); }

const std::vector<key_event> &keyboard_input::keys() const {
    return impl_->keys;
}

const std::string &keyboard_input::text_input() const {
    return impl_->text_input;
}

const std::string &keyboard_input::composition() const {
    return impl_->composition;
}
} // namespace manotete::engine::ui
