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
class game;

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

    /// Wires the engine services into the game and loads the saved state.
    /// @param source External engine services owned by the app.
    /// @throws std::runtime_error when no UI context was supplied or user data
    ///         cannot be loaded; std::bad_alloc on allocation failure.
    explicit controller(const config &source);

    ~controller();
    controller(const controller &) = delete;
    controller &operator=(const controller &) = delete;
    controller(controller &&) = delete;
    controller &operator=(controller &&) = delete;

    void handle_event(const SDL_Event &event);

    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    /// Steps one frame. `window` carries the dp and pixel sizes together, the
    /// same block `draw` receives, so a screen can never read a width where its
    /// height belongs.
    /// @param window Current window dimensions in dp and pixels.
    /// @throws std::bad_alloc or std::runtime_error on allocation or I/O.
    void update(const engine::platform::frame &window);

    void draw(const engine::platform::frame &frame);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::game::core

#endif // MANOTETE_GAME_CORE_CONTROLLER_H
