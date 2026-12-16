#include "manotete/apps/loading_splash.h"

#include <cstdint>

#include <SDL3/SDL.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/platform/app.h"
#include "manotete/engine/ui/context.h"

namespace manotete::apps {
namespace {
/* One frame may spend only this long packing baked glyphs so the progress bar
   keeps animating. */
constexpr std::uint64_t font_bake_budget_microseconds = 1500;

/* The shader warm-up is a short fixed stage, so it owns only a small first
   slice of the one axis both stages share and the bar never restarts. */
constexpr float shader_progress_share = 0.15F;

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
} // namespace

bool run_loading_splash(manotete::engine::platform::app &app,
                        manotete::engine::gpu::renderer &gpu,
                        manotete::engine::ui::context &ui) {
    SDL_Window *window = app.window();

    ui.begin_font_prebake();

    // Both slow stages already live on disk, so showing one frame of a bar
    // that cannot move is worse than showing none: the menu fades in from
    // black instead of the splash ever appearing.
    if (!gpu.shader_cache_pending() && ui.font_prebake_cached()) {
        ui.finish_splash();
        return true;
    }

    const bool shader_phase = gpu.shader_cache_pending();
    bool showing = true;

    ui.begin_splash_text();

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
                               ? manotete::engine::ui::splash_phase::Shaders
                               : manotete::engine::ui::splash_phase::Fonts;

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
} // namespace manotete::apps
