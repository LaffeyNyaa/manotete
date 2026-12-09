#include "manotete/apps/windowed.h"

#include <exception>
#include <memory>
#include <string>

#include <SDL3/SDL.h>

#include "manotete/apps/loading_splash.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/platform/app.h"
#include "manotete/engine/ui/context.h"
#include "manotete/game/core/controller.h"

#ifdef _WIN32
#include "manotete/apps/console_attach.h"
#endif

namespace manotete::apps {

int run_windowed(const command_line &args) {
    manotete::engine::platform::app::config app_config;

    app_config.title = std::string(
        manotete::engine::i18n::tr(manotete::engine::i18n::key::gameTitle));

    app_config.width = 1280;
    app_config.height = 720;
    app_config.vsync = true;

    const auto app =
        std::make_unique<manotete::engine::platform::app>(app_config);

    manotete::engine::gpu::renderer::config gpu_config;
    gpu_config.window = app->window();
    gpu_config.vsync = app_config.vsync;
    gpu_config.clear_shader_cache = args.clear_shader_cache;

    const auto gpu =
        std::make_unique<manotete::engine::gpu::renderer>(gpu_config);

    const auto ui = std::make_unique<manotete::engine::ui::context>(*gpu);

#ifdef __ANDROID__
    SDL_SetWindowFullscreen(app->window(), true);
#endif

    if (!run_loading_splash(*app, *gpu, *ui)) {
        return 0;
    }

    manotete::engine::media::audio audio;

    manotete::game::core::controller::config game_config;
    game_config.app = app.get();
    game_config.gpu = gpu.get();
    game_config.ui = ui.get();
    game_config.audio = &audio;
    game_config.version = MANOTETE_PROJECT_VERSION;

    const auto game =
        std::make_unique<manotete::game::core::controller>(game_config);

    manotete::game::core::controller *game_ptr = game.get();

    manotete::engine::platform::app::callbacks callbacks;

    callbacks.on_event = [game_ptr](const SDL_Event &event) {
        game_ptr->handle_event(event);
    };

    callbacks.on_update = [game_ptr](int width, int height, int pixel_width,
                                     int pixel_height) {
        game_ptr->update(width, height, pixel_width, pixel_height);
    };

    callbacks.on_draw =
        [game_ptr](const manotete::engine::platform::frame &frame) {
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
        manotete::engine::core::log_error(
            manotete::engine::i18n::key::logUnexpectedError, error.what());

        return 1;
    } catch (...) {
        manotete::engine::core::log_error(
            manotete::engine::i18n::key::logUnexpectedErrorUnknown);

        return 1;
    }

    return 0;
}

} // namespace manotete::apps
