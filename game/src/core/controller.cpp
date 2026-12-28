#include "manotete/game/core/controller.h"

#include <memory>
#include <string>
#include <utility>

#include <SDL3/SDL.h>

#include "manotete/game/core/game.h"

namespace manotete::game::core {
struct controller::impl {
    game runtime;
};

controller::controller(const config &source) : impl_(std::make_unique<impl>()) {
    impl_->runtime.configure({
        .app = source.app,
        .gpu = source.gpu,
        .ui = source.ui,
        .audio = source.audio,
        .version = source.version,
    });
}

controller::~controller() = default;

void controller::handle_event(const SDL_Event &event) {
    impl_->runtime.handle_event(event);
}

void controller::update(const engine::platform::frame &window) {
    impl_->runtime.update(window);
}

void controller::draw(const engine::platform::frame &frame) {
    impl_->runtime.draw(frame);
}
} // namespace manotete::game::core
