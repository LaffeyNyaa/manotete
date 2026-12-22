#include "manotete/apps/loading_splash.h"

#include <cstdint>

#include <SDL3/SDL.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/platform/app.h"
#include "manotete/engine/platform/pref_migration.h"
#include "manotete/engine/ui/context.h"

namespace manotete::apps {
namespace {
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

float loading_progress(manotete::engine::gpu::renderer &gpu, bool shader_phase,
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

/// The label the shared bar carries this frame; the migration owns it for its
/// short hold before the shader and font stages take the axis over.
manotete::engine::ui::splash_phase splash_stage(bool migrating,
                                                bool shaders_pending) {
    if (migrating) {
        return manotete::engine::ui::splash_phase::Migrate;
    }

    return shaders_pending ? manotete::engine::ui::splash_phase::Shaders
                           : manotete::engine::ui::splash_phase::Fonts;
}

/// The one fraction both stages share. The migrate slice sits at the front of
/// the axis, so the bar starts at its share and never moves backwards; while
/// the hold runs it reports the share as done, or the whole when no other
/// stage has work left.
float combined_progress(bool migrated, bool migrating, bool rest_pending,
                        float base) {
    if (migrating) {
        return rest_pending ? migrate_progress_share : 1.0F;
    }

    if (!migrated) {
        return base;
    }

    return migrate_progress_share + ((1.0F - migrate_progress_share) * base);
}
} // namespace

bool run_loading_splash(manotete::engine::platform::app &app,
                        manotete::engine::gpu::renderer &gpu,
                        manotete::engine::ui::context &ui) {
    SDL_Window *window = app.window();

    ui.begin_font_prebake();

    // Both slow stages already live on disk, so showing one frame of a bar
    // that cannot move is worse than showing none: the menu fades in from
    // black instead of the splash ever appearing. A migration that this launch
    // performed still deserves its label, so it forces the screen to show.
    const bool migrated =
        manotete::engine::platform::pref_migration_was_needed();

    if (!migrated && !gpu.shader_cache_pending() && ui.font_prebake_cached()) {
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

        const bool migrating =
            migrated && SDL_GetTicks() - started < migrate_hold_milliseconds;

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
} // namespace manotete::apps
