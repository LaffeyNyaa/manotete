#include "mano/apps/windowed.h"

#include <exception>
#include <memory>
#include <string>

#include <SDL3/SDL.h>

#include "mano/apps/loading_splash.h"
#include "mano/engine/core/log.h"
#include "mano/engine/gpu/renderer.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/media/audio.h"
#include "mano/engine/platform/app.h"
#include "mano/engine/ui/context.h"
#include "mano/game/core/controller.h"

#ifdef _WIN32
#include "mano/apps/console_attach.h"
#endif

namespace mano::apps {

int run_windowed(const command_line &args) {
    mano::engine::platform::app::config app_config;

    app_config.title =
        std::string(mano::engine::i18n::tr(mano::engine::i18n::key::gameTitle));

    app_config.width = 1280;
    app_config.height = 720;
    app_config.vsync = true;

    const auto app = std::make_unique<mano::engine::platform::app>(app_config);

    mano::engine::gpu::renderer::config gpu_config;
    gpu_config.window = app->window();
    gpu_config.vsync = app_config.vsync;
    gpu_config.clear_shader_cache = args.clear_shader_cache;

    const auto gpu = std::make_unique<mano::engine::gpu::renderer>(gpu_config);

    const auto ui = std::make_unique<mano::engine::ui::context>(*gpu);

#ifdef __ANDROID__
    SDL_SetWindowFullscreen(app->window(), true);
#endif

    if (!run_loading_splash(*app, *gpu, *ui)) {
        return 0;
    }

    mano::engine::media::audio audio;

    mano::game::core::controller::config game_config;
    game_config.app = app.get();
    game_config.gpu = gpu.get();
    game_config.ui = ui.get();
    game_config.audio = &audio;
    game_config.version = MANO_PROJECT_VERSION;

    const auto game =
        std::make_unique<mano::game::core::controller>(game_config);

    mano::game::core::controller *game_ptr = game.get();

    mano::engine::platform::app::callbacks callbacks;

    callbacks.on_event = [game_ptr](const SDL_Event &event) {
        game_ptr->handle_event(event);
    };

    callbacks.on_update = [game_ptr](int width, int height, int pixel_width,
                                     int pixel_height) {
        game_ptr->update(width, height, pixel_width, pixel_height);
    };

    callbacks.on_draw = [game_ptr](const mano::engine::platform::frame &frame) {
        game_ptr->draw(frame);
    };

#ifdef _WIN32
    /* A control event from before the event queue exists cannot raise
       SDL_EVENT_QUIT, so it is honoured here instead of being dropped. */
    if (console::interrupted()) {
        return 0;
    }
#endif

    try {
        app->run(callbacks);
    } catch (const std::exception &error) {
        mano::engine::core::log_error(
            mano::engine::i18n::key::logUnexpectedError, error.what());

        return 1;
    } catch (...) {
        mano::engine::core::log_error(
            mano::engine::i18n::key::logUnexpectedErrorUnknown);

        return 1;
    }

    return 0;
}

} // namespace mano::apps
