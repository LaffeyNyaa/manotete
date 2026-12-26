#include "manotete/apps/launcher.h"

#include <cstdint>
#include <exception>
#include <memory>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/apps/exit_code.h"
#include "manotete/engine/core/log.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/platform/app.h"
#include "manotete/engine/platform/pref_migration.h"
#include "manotete/engine/ui/context.h"
#include "manotete/game/core/controller.h"
#include "manotete/game/core/headless.h"
#include "manotete/game/core/headless_ops.h"
#include "manotete/game/play/voice_rules.h"

namespace manotete::apps {
namespace {
/// A room tick every 10 ms keeps the server responsive without spinning.
constexpr std::uint64_t headless_tick_ms = 10;

// One frame may spend only this long packing baked glyphs so the progress bar
// keeps animating.
constexpr std::uint64_t font_bake_budget_microseconds = 1500;

// The shader warm-up is a short fixed stage, so it owns only a small first
// slice of the one axis both stages share and the bar never restarts.
constexpr float shader_progress_share = 0.15F;

// The migration already finished before the window existed, so it only claims
// a small leading slice of the shared bar that shows as completed at once.
constexpr float migrate_progress_share = 0.1F;

// How long the finished migration keeps the bar's title on its own label
// before the shader and font stages take the axis over.
constexpr std::uint64_t migrate_hold_milliseconds = 600;
} // namespace

struct launcher::impl {
    console_host *console;

    explicit impl(console_host &host) : console(&host) {}

    /// @param package Path of the package to import.
    /// @return Completed or Failed.
    /// @throws std::bad_alloc or std::runtime_error when importing allocates.
    [[nodiscard]] static int run_import(const std::string &package) {
        return manotete::game::core::headless_ops::headless_import(package)
                   ? static_cast<int>(exit_code::Completed)
                   : static_cast<int>(exit_code::Failed);
    }

    /// @param map_query Map query the headless server should open.
    /// @return Completed, Failed or Interrupted.
    /// @throws std::bad_alloc or std::runtime_error when opening the server
    ///         allocates.
    [[nodiscard]] int run_map(std::string_view map_query) const {
        manotete::game::core::headless_server server;

        if (!server.open(map_query)) {
            return static_cast<int>(exit_code::Failed);
        }

        for (;;) {
            // A control event from before SDL's event queue existed never
            // reached it, so it is honoured here as well.
            if (console->interrupted()) {
                return static_cast<int>(exit_code::Interrupted);
            }

            if (!server.tick()) {
                break;
            }

            SDL_Delay(headless_tick_ms);
        }

        return server.failed() ? static_cast<int>(exit_code::Failed)
                               : static_cast<int>(exit_code::Completed);
    }

    /// @param args Parsed launch request selecting the headless mode.
    /// @return One of `exit_code`.
    /// @throws std::bad_alloc or std::runtime_error when the headless server
    ///         allocates its state.
    [[nodiscard]] int run_headless(const command_line &args) const {
        if (!SDL_Init(SDL_INIT_EVENTS)) {
            manotete::engine::core::log_error(
                manotete::engine::i18n::key::cliSdlInitFailed, SDL_GetError());

            SDL_Quit();
            return static_cast<int>(exit_code::Failed);
        }

        const int result = args.mode == launch_mode::Import
                               ? run_import(args.argument)
                               : run_map(args.argument);

        SDL_Quit();
        return result;
    }

    /// @param gpu Renderer reporting shader warm-up progress.
    /// @param shader_phase True from the start of the shader warm-up.
    /// @param font_fraction Fraction of baked glyphs, 0 to 1.
    /// @return Combined progress along the shared splash bar.
    [[nodiscard]] static float
    loading_progress(manotete::engine::gpu::renderer &gpu, bool shader_phase,
                     float font_fraction) {
        if (!shader_phase) {
            return font_fraction;
        }

        float shader_fraction = 1.0F;

        if (gpu.shader_cache_pending()) {
            const manotete::engine::gpu::shader_cache_status counts =
                gpu.shader_cache_progress();

            if (counts.total > 0) {
                shader_fraction = static_cast<float>(counts.step) /
                                  static_cast<float>(counts.total);
            }
        }

        return (shader_progress_share * shader_fraction) +
               ((1.0F - shader_progress_share) * font_fraction);
    }

    /// The label the shared bar carries this frame; the migration owns it for
    /// its short hold before the shader and font stages take the axis over.
    /// @param migrating True while the migration label is held.
    /// @param shaders_pending True while shader warm-up is unfinished.
    /// @return Splash stage to display.
    [[nodiscard]] static manotete::engine::ui::splash_phase
    splash_stage(bool migrating, bool shaders_pending) {
        if (migrating) {
            return manotete::engine::ui::splash_phase::Migrate;
        }

        return shaders_pending ? manotete::engine::ui::splash_phase::Shaders
                               : manotete::engine::ui::splash_phase::Fonts;
    }

    /// The one fraction both stages share. The migrate slice sits at the front
    /// of the axis, so the bar starts at its share and never moves backwards;
    /// while the hold runs it reports the share as done, or the whole when no
    /// other stage has work left.
    /// @param migrated True when this launch performed a migration.
    /// @param migrating True while the migration label is held.
    /// @param rest_pending True while shaders or glyphs still need work.
    /// @param base Fraction of the non-migration stages.
    /// @return Fraction to report on the shared bar.
    [[nodiscard]] static float combined_progress(bool migrated, bool migrating,
                                                 bool rest_pending,
                                                 float base) {
        if (migrating) {
            return rest_pending ? migrate_progress_share : 1.0F;
        }

        if (!migrated) {
            return base;
        }

        return migrate_progress_share +
               ((1.0F - migrate_progress_share) * base);
    }

    /// @param app Platform window driving the splash.
    /// @param gpu Renderer whose shader cache is warming up.
    /// @param ui Context that draws the splash and bakes glyphs.
    /// @return False when the window closed meanwhile.
    /// @throws std::bad_alloc when splash text buffers allocate.
    [[nodiscard]] static bool
    run_loading_splash(manotete::engine::platform::app &app,
                       manotete::engine::gpu::renderer &gpu,
                       manotete::engine::ui::context &ui) {
        SDL_Window *window = app.window();

        ui.begin_font_prebake();

        // Both slow stages already live on disk, so showing one frame of a bar
        // that cannot move is worse than showing none: the menu fades in from
        // black instead of the splash ever appearing. A migration that this
        // launch performed still deserves its label, so it forces the screen to
        // show.
        const bool migrated =
            manotete::engine::platform::pref_migration_was_needed();

        if (!migrated && !gpu.shader_cache_pending() &&
            ui.font_prebake_cached()) {
            ui.finish_splash();
            return true;
        }

        const bool shader_phase = gpu.shader_cache_pending();
        bool showing = true;

        const std::uint64_t started = SDL_GetTicks();

        ui.begin_splash_text();

        while (showing) {
            SDL_Event event{};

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

            const bool migrating = migrated && SDL_GetTicks() - started <
                                                   migrate_hold_milliseconds;

            const bool shaders_pending = gpu.shader_cache_pending();
            const bool fonts_pending = ui.font_prebake_pending();
            const bool rest_pending = shaders_pending || fonts_pending;

            const float base =
                loading_progress(gpu, shader_phase, ui.font_prebake_progress());

            const float progress =
                combined_progress(migrated, migrating, rest_pending, base);

            const bool done = !migrating && !rest_pending;

            showing = ui.splash_frame(width, height, pixel_width, pixel_height,
                                      splash_stage(migrating, shaders_pending),
                                      progress, done);

            if (shaders_pending) {
                gpu.shader_cache_advance();
            }
        }

        ui.finish_splash();
        return true;
    }

    /// @param args Parsed launch request.
    /// @return Zero.
    /// @throws std::bad_alloc or std::runtime_error when the window, renderer
    ///         or UI context cannot be created.
    [[nodiscard]] int run_windowed(const command_line &args) const {
        manotete::engine::platform::app::config app_config;

        app_config.title = std::string(
            manotete::engine::i18n::tr(manotete::engine::i18n::key::gameTitle));

        app_config.width = 1280;
        app_config.height = 720;
        app_config.vsync = true;

        const auto app =
            std::make_unique<manotete::engine::platform::app>(app_config);

        const manotete::engine::gpu::renderer::config gpu_config{
            .window = app->window(),
            .vsync = app_config.vsync,
            .clear_shader_cache = args.clear_shader_cache,
        };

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

        audio.set_rule(manotete::game::play::make_voice_rule());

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

        callbacks.on_update =
            [game_ptr](const manotete::engine::platform::frame &window) {
                game_ptr->update(window);
            };

        callbacks.on_draw =
            [game_ptr](const manotete::engine::platform::frame &frame) {
                game_ptr->draw(frame);
            };

        // A control event from before the event queue exists cannot raise
        // SDL_EVENT_QUIT, so it is honoured here instead of being dropped.
        if (console->interrupted()) {
            return 0;
        }

        app->run(callbacks);

        return 0;
    }
};

launcher::launcher(console_host &console)
    : impl_(std::make_unique<impl>(console)) {}

launcher::~launcher() = default;

int launcher::run_windowed(const command_line &args) {
    return impl_->run_windowed(args);
}

int launcher::run_headless(const command_line &args) {
    return impl_->run_headless(args);
}

bool launcher::run_loading_splash(manotete::engine::platform::app &app,
                                  manotete::engine::gpu::renderer &gpu,
                                  manotete::engine::ui::context &ui) {
    return launcher::impl::run_loading_splash(app, gpu, ui);
}
} // namespace manotete::apps
