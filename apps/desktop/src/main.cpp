#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <SDL3/SDL.h>

#if defined(__ANDROID__) || defined(_WIN32)
#include <SDL3/SDL_main.h>
#endif

#include "mano/engine/core/log.h"
#include "mano/engine/gpu/renderer.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/media/audio.h"
#include "mano/engine/platform/app.h"
#include "mano/engine/platform/file.h"
#include "mano/engine/ui/context.h"

#include "mano/game/core/controller.h"
#include "mano/game/core/headless.h"

#include "command_line.h"

#ifdef _WIN32
#include "console_attach.h"
#endif

#ifdef __ANDROID__

namespace {

bool assets_current(const std::string &base, const char *version) {
    const std::string marker =
        mano::engine::platform::file::join(base, "assets.version");

    std::string stored;

    try {
        stored = mano::engine::platform::file::read_text(marker);
    } catch (const std::exception &) {
        return false;
    }

    return stored == version;
}

void write_asset_marker(const std::string &base, const char *version) {
    mano::engine::platform::file::write_text(
        mano::engine::platform::file::join(base, "assets.version"), version);
}

/** Extracts a single APK asset into the app's private storage. */
bool extract_asset(const std::string &base, const std::string &name) {
    const std::string source =
        mano::engine::platform::file::join("assets", name);

    const std::string target = mano::engine::platform::file::join(
        mano::engine::platform::file::join(base, "assets"), name);

    const std::size_t slash = target.find_last_of("/\\");

    if (slash != std::string::npos &&
        !mano::engine::platform::file::make_dir(target.substr(0, slash))) {
        return false;
    }

    try {
        const std::vector<std::uint8_t> data =
            mano::engine::platform::file::read(source);

        return mano::engine::platform::file::write(target, data.data(),
                                                   data.size());
    } catch (const std::exception &) {
        return false;
    }
}

/* APK assets are only reachable through SDL's asset backend, while the rest
   of the engine assumes plain files. Unpack them into the app's private
   storage on first run (and on version bumps) so both access paths work. */
bool extract_android_assets(const char *version) {
    const char *raw_base = SDL_GetBasePath();

    if (raw_base == nullptr) {
        return false;
    }

    const std::string base = raw_base;

    if (assets_current(base, version)) {
        return true;
    }

    std::string list;

    try {
        list = mano::engine::platform::file::read_text(
            mano::engine::platform::file::join("assets", "assets.list"));
    } catch (const std::exception &) {
        return false;
    }

    bool ok = true;
    std::size_t cursor = 0;

    while (cursor < list.size()) {
        std::size_t end = list.find('\n', cursor);

        if (end == std::string::npos) {
            end = list.size();
        }

        std::size_t stop = end;

        if (stop > cursor && list[stop - 1] == '\r') {
            --stop;
        }

        const std::string name = list.substr(cursor, stop - cursor);

        if (!name.empty() && !extract_asset(base, name)) {
            mano::engine::core::log_error(
                mano::engine::i18n::key::logAssetExtractFailed, name.c_str());

            ok = false;
        }

        cursor = end + 1;
    }

    if (ok) {
        write_asset_marker(base, version);
    }

    return ok;
}

} // namespace

#endif // __ANDROID__

namespace {

/** How long a headless mode sleeps between two room frames. */
constexpr std::uint64_t headless_tick_ms = 10;

/** Runs a room that no window shows, until Ctrl+C, a closed console or an
    error ends it. */
int run_headless_server(std::string_view map_name) {
    mano::game::core::headless_server server;

    if (!server.open(map_name)) {
        return 1;
    }

    for (;;) {
#ifdef _WIN32
        if (mano::apps::console::interrupted()) {
            break;
        }
#endif

        if (!server.tick()) {
            break;
        }

        SDL_Delay(headless_tick_ms);
    }

    return server.failed() ? 1 : 0;
}

/** Runs a mode that needs no window, so the process only reports what it did
    through the log and its exit code. */
int run_headless(const mano::apps::command_line &args) {
    if (!SDL_Init(SDL_INIT_EVENTS)) {
        mano::engine::core::log_error(mano::engine::i18n::key::cliSdlInitFailed,
                                      SDL_GetError());

        SDL_Quit();
        return 1;
    }

    const int result =
        args.mode == mano::apps::launch_mode::Import
            ? (mano::game::core::headless_import(args.argument) ? 0 : 1)
            : run_headless_server(args.argument);

    SDL_Quit();
    return result;
}

/** Closes the log the same way however the process ends. */
int finish_process(int code) {
    mano::engine::core::log_info(mano::engine::i18n::key::logShutdown);
    mano::engine::core::log_close();

#ifdef _WIN32
    mano::apps::console::finish_shutdown();
#endif

    return code;
}

/* How long one frame of the loading screen may spend packing baked glyphs, so
   its progress bar keeps animating smoothly. */
constexpr std::uint64_t font_bake_budget_microseconds = 1500;

/* The shader warm-up is a short, fixed stage, so it owns only a small first
   slice of the loading bar; both stages share one axis, which keeps the bar
   moving forward instead of restarting when the title switches. */
constexpr float shader_progress_share = 0.15f;

/** Fraction of the whole startup the loading bar shows. The shader warm-up owns
    only a small slice and the glyph prebake the rest, so the bar keeps moving
    forward instead of restarting when the title switches. */
float loading_progress(mano::engine::gpu::renderer &gpu, bool shader_phase,
                       float font_fraction) {
    if (!shader_phase) {
        return font_fraction;
    }

    float shader_fraction = 1.0f;

    if (gpu.shader_cache_pending()) {
        std::uint32_t step = 0;
        std::uint32_t total = 0;
        gpu.shader_cache_progress(step, total);

        if (total > 0) {
            shader_fraction =
                static_cast<float>(step) / static_cast<float>(total);
        }
    }

    return shader_progress_share * shader_fraction +
           (1.0f - shader_progress_share) * font_fraction;
}

/* One screen covers the whole startup: it fades in once, keeps the shader
   warm-up and then the glyph prebake behind the same panel while its title
   switches between them, and fades out once when both are done. Returns false
   when the user closed the window while it was up. */
bool run_loading_splash(mano::engine::platform::app &app,
                        mano::engine::gpu::renderer &gpu,
                        mano::engine::ui::context &ui) {
    SDL_Window *window = app.window();
    const bool shader_phase = gpu.shader_cache_pending();
    bool showing = true;

    while (showing) {
        SDL_Event event;

        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT ||
                event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                return false;
            }
        }

        int width = 0;
        int height = 0;
        SDL_GetWindowSize(window, &width, &height);

        if (width <= 0 || height <= 0) {
            SDL_Delay(1);
            continue;
        }

        int pixel_width = width;
        int pixel_height = height;
        SDL_GetWindowSizeInPixels(window, &pixel_width, &pixel_height);

        ui.advance_font_prebake(font_bake_budget_microseconds);

        const bool shaders_pending = gpu.shader_cache_pending();

        const auto phase = shaders_pending
                               ? mano::engine::ui::splash_phase::Shaders
                               : mano::engine::ui::splash_phase::Fonts;

        const float progress =
            loading_progress(gpu, shader_phase, ui.font_prebake_progress());

        const bool done = !shaders_pending && !ui.font_prebake_pending();

        showing = ui.splash_frame(width, height, pixel_width, pixel_height,
                                  phase, progress, done);

        if (shaders_pending) {
            gpu.shader_cache_advance();
        }
    }

    ui.finish_splash();
    return true;
}

} // namespace

int main(int argc, char *argv[]) {
#ifdef _WIN32
    mano::apps::console::attach();
#endif

#ifdef __ANDROID__
    SDL_SetHint(SDL_HINT_ANDROID_TRAP_BACK_BUTTON, "1");
    extract_android_assets(MANO_PROJECT_VERSION);

    // The SDL activity overrides the manifest orientation whenever a window
    // is created; pin landscape through the SDL hint so the game stays
    // horizontal regardless of the initial surface size.
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
#endif

    mano::engine::i18n::set_language(mano::engine::i18n::detect());

    const std::string language_code(mano::engine::i18n::language());

    mano::engine::core::log_info(mano::engine::i18n::key::logStartup,
                                 MANO_PROJECT_VERSION, SDL_GetPlatform(),
                                 language_code.c_str());

    const std::optional<mano::apps::command_line> options =
        mano::apps::parse_command_line(argc, argv);

    if (!options) {
        return finish_process(1);
    }

    if (options->mode != mano::apps::launch_mode::Windowed) {
        return finish_process(run_headless(*options));
    }

    mano::engine::platform::app::config app_config;

    app_config.title =
        std::string(mano::engine::i18n::tr(mano::engine::i18n::key::gameTitle));

    app_config.width = 1280;
    app_config.height = 720;
    app_config.vsync = true;

    std::unique_ptr<mano::engine::platform::app> app;

    try {
        app = std::make_unique<mano::engine::platform::app>(app_config);
    } catch (const std::exception &) {
        return 1;
    }

    mano::engine::gpu::renderer::config gpu_config;
    gpu_config.window = app->window();
    gpu_config.vsync = app_config.vsync;
    gpu_config.clear_shader_cache = options->clear_shader_cache;

    std::unique_ptr<mano::engine::gpu::renderer> gpu;

    try {
        gpu = std::make_unique<mano::engine::gpu::renderer>(gpu_config);
    } catch (const std::exception &) {
        return 1;
    }

    std::unique_ptr<mano::engine::ui::context> ui;

    try {
        ui = std::make_unique<mano::engine::ui::context>(*gpu);
    } catch (const std::exception &) {
        return 1;
    }

    /* The loading screen must print before anything else can bake, and the rest
       of the interface then bakes behind it. */
    ui->begin_splash_text();
    ui->begin_font_prebake();

    bool splash_done = false;

    try {
        splash_done = run_loading_splash(*app, *gpu, *ui);
    } catch (const std::exception &) {
        return 1;
    }

    if (!splash_done) {
        return 0;
    }

    mano::engine::media::audio audio;

    mano::game::core::controller::config game_config;
    game_config.app = app.get();
    game_config.gpu = gpu.get();
    game_config.ui = ui.get();
    game_config.audio = &audio;
    game_config.version = MANO_PROJECT_VERSION;

    std::unique_ptr<mano::game::core::controller> game;

    try {
        game = std::make_unique<mano::game::core::controller>(game_config);
    } catch (const std::exception &) {
        return 1;
    }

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

    bool quit_requested = false;

#ifdef _WIN32
    quit_requested = mano::apps::console::interrupted();
#endif

    /* A terminal control event that arrives before the event queue exists
       cannot raise SDL_EVENT_QUIT, so it is honoured here instead of being
       dropped. */
    if (!quit_requested) {
        try {
            app->run(callbacks);
        } catch (const std::exception &error) {
            mano::engine::core::log_error(
                mano::engine::i18n::key::logUnexpectedError, error.what());
        } catch (...) {
            mano::engine::core::log_error(
                mano::engine::i18n::key::logUnexpectedErrorUnknown);
        }
    }

    return finish_process(0);
}
