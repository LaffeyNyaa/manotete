#ifndef MANOTETE_GAME_CORE_CONTROLLER_H
#define MANOTETE_GAME_CORE_CONTROLLER_H

#include <memory>
#include <string>

#include <SDL3/SDL.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/platform/app.h"
#include "manotete/engine/ui/context.h"

namespace manotete::game::core {
/// The whole game module: menus, editors, lobby, networking and play.
class controller {
  public:
    struct config {
        engine::platform::app *app = nullptr;
        engine::gpu::renderer *gpu = nullptr;
        engine::ui::context *ui = nullptr;
        engine::media::audio *audio = nullptr;
        std::string version;
    };

    /// Throws std::runtime_error when the user data cannot be loaded.
    explicit controller(const config &source);

    ~controller();
    controller(const controller &) = delete;
    controller &operator=(const controller &) = delete;
    controller(controller &&) = delete;
    controller &operator=(controller &&) = delete;

    void handle_event(const SDL_Event &event);

    /// Steps one frame. `window` carries the dp and pixel sizes together, the
    /// same block `draw` receives, so a screen can never read a width where its
    /// height belongs.
    void update(const engine::platform::frame &window);

    void draw(const engine::platform::frame &frame);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::core

#endif // MANOTETE_GAME_CORE_CONTROLLER_H
