#include "manotete/game/video/export_capture.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <span>
#include <vector>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/state.h"
#include "manotete/game/ui/script_edit_preview.h"
#include "manotete/game/ui/script_edit_stage.h"
#include "manotete/game/video/export_job_state.h"
#include "manotete/game/video/view_swap.h"

namespace manotete::game::video::export_detail {
namespace {
std::vector<std::uint8_t> downscale(const std::vector<std::uint8_t> &source,
                                    const engine::ui::pixel_extent &from,
                                    const engine::ui::pixel_extent &to) {
    const int source_width = from.width;
    const int source_height = from.height;
    const int width = to.width;
    const int height = to.height;

    std::vector<std::uint8_t> target(static_cast<std::size_t>(width) *
                                     static_cast<std::size_t>(height) * 4U);

    const std::span<std::uint8_t> surface{target};

    const float x_ratio =
        static_cast<float>(source_width) / static_cast<float>(width);

    const float y_ratio =
        static_cast<float>(source_height) / static_cast<float>(height);

    for (int y = 0; y < height; ++y) {
        const float source_y =
            ((static_cast<float>(y) + 0.5F) * y_ratio) - 0.5F;

        const float clamped_y =
            std::clamp(source_y, 0.0F, static_cast<float>(source_height - 1));

        const int top = static_cast<int>(clamped_y);
        const int bottom = std::min(top + 1, source_height - 1);
        const float blend_y = clamped_y - static_cast<float>(top);

        for (int x = 0; x < width; ++x) {
            const float source_x =
                ((static_cast<float>(x) + 0.5F) * x_ratio) - 0.5F;

            const float clamped_x = std::clamp(
                source_x, 0.0F, static_cast<float>(source_width - 1));

            const int left = static_cast<int>(clamped_x);
            const int right = std::min(left + 1, source_width - 1);
            const float blend_x = clamped_x - static_cast<float>(left);

            const std::size_t top_left =
                ((static_cast<std::size_t>(top) *
                  static_cast<std::size_t>(source_width)) +
                 static_cast<std::size_t>(left)) *
                4U;

            const std::size_t top_right =
                ((static_cast<std::size_t>(top) *
                  static_cast<std::size_t>(source_width)) +
                 static_cast<std::size_t>(right)) *
                4U;

            const std::size_t bottom_left =
                ((static_cast<std::size_t>(bottom) *
                  static_cast<std::size_t>(source_width)) +
                 static_cast<std::size_t>(left)) *
                4U;

            const std::size_t bottom_right =
                ((static_cast<std::size_t>(bottom) *
                  static_cast<std::size_t>(source_width)) +
                 static_cast<std::size_t>(right)) *
                4U;

            const std::size_t pixel_base = ((static_cast<std::size_t>(y) *
                                             static_cast<std::size_t>(width)) +
                                            static_cast<std::size_t>(x)) *
                                           4U;

            const std::span<std::uint8_t> pixel =
                surface.subspan(pixel_base, 4U);

            for (std::size_t channel = 0; channel < 4U; ++channel) {
                const float top_value =
                    (static_cast<float>(source.at(top_left + channel)) *
                     (1.0F - blend_x)) +
                    (static_cast<float>(source.at(top_right + channel)) *
                     blend_x);

                const float bottom_value =
                    (static_cast<float>(source.at(bottom_left + channel)) *
                     (1.0F - blend_x)) +
                    (static_cast<float>(source.at(bottom_right + channel)) *
                     blend_x);

                pixel.subspan(channel, 1).front() = static_cast<std::uint8_t>(
                    (top_value * (1.0F - blend_y)) + (bottom_value * blend_y));
            }
        }
    }

    return target;
}
} // namespace

bool render_frame(export_job_state &state, core::state &game) {
    if (!game.gpu->capture_frame_begin()) {
        return false;
    }

    bool ok = false;

    try {
        {
            view_swap swap(game, state.preview);

            engine::ui::context &ui = *game.ui;
            const float delta = 1.0F / static_cast<float>(state.frame_rate);

            ui.begin_frame(
                {.width = state.capture_width, .height = state.capture_height},
                {.width = state.capture_width, .height = state.capture_height},
                delta);

            engine::ui::frame_state &frame = ui.frame();
            frame.interactive = false;
            frame.blocked = true;
            frame.draw->fill(frame.viewport, engine::ui::theme::backdrop);

            ui::script_edit::draw_script_edit_stage(game);
            ui::script_edit::draw_script_preview_black(game);

            ui.end_frame();
            ui.render();
        }

        engine::gpu::pixel_size surface;

        const std::size_t expected =
            static_cast<std::size_t>(state.capture_width) *
            static_cast<std::size_t>(state.capture_height) * 4U;

        ok = game.gpu->capture_read(state.captured, surface) &&
             surface.width == state.capture_width &&
             surface.height == state.capture_height &&
             state.captured.size() == expected;

        if (ok && (state.capture_width != state.output_width ||
                   state.capture_height != state.output_height)) {
            state.captured = downscale(
                state.captured,
                {.width = state.capture_width, .height = state.capture_height},
                {.width = state.output_width, .height = state.output_height});
        }
    } catch (const std::exception &) {
        ok = false;
    } catch (...) {
        ok = false;
    }

    // A bound capture frame left open would draw the next on-screen frame into
    // the offscreen target, so the bracket closes on every exit path.
    game.gpu->capture_frame_end();
    return ok;
}
} // namespace manotete::game::video::export_detail
