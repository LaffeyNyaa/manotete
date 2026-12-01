#pragma once

#include <memory>
#include <string>

#include <SDL3/SDL.h>

#include "mano/engine/gpu/renderer.h"
#include "mano/engine/media/audio.h"
#include "mano/engine/platform/app.h"
#include "mano/engine/ui/context.h"

namespace mano::game::core {

/** The whole game module: menus, editors, lobby, networking and play. */
class controller {
  public:
    struct config {
        engine::platform::app *app = nullptr;
        engine::gpu::renderer *gpu = nullptr;
        engine::ui::context *ui = nullptr;
        engine::media::audio *audio = nullptr;
        std::string version;
    };

    /** Throws std::runtime_error when the user data cannot be loaded. */
    explicit controller(const config &source);

    ~controller();
    controller(const controller &) = delete;
    controller &operator=(const controller &) = delete;

    void handle_event(const SDL_Event &event);
    void update(int width, int height, int pixel_width, int pixel_height);

    /** Draws and presents one frame. */
    void draw(const engine::platform::frame &frame);

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

} // namespace mano::game::core
