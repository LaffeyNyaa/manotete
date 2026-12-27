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
#include "manotete/game/core/game.h"
#include "manotete/game/ui/script_edit_preview.h"
#include "manotete/game/ui/script_edit_stage.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/video/export_job.h"
#include "manotete/game/video/export_job_state.h"
#include "manotete/game/video/view_swap.h"

namespace manotete::game::video {
namespace {
/// The two source pixels and blend weight one output axis samples, clamped at
/// the edges so no out-of-range tap is ever read.
struct axis_tap {
    int first = 0;
    int second = 0;
    float blend = 0.0F;
};

/// One output axis's coordinate and the source extent it samples from.
struct axis_position {
    int coordinate;
    int extent;
};

/// The four source pixels one output pixel blends from.
struct channel_quad {
    std::uint8_t top_left;
    std::uint8_t top_right;
    std::uint8_t bottom_left;
    std::uint8_t bottom_right;
};

/// The horizontal and vertical weight between the two taps of each axis.
struct channel_blend {
    float x;
    float y;
};

/// One output row of the downscale and the source row width it reads through.
struct downscale_geometry {
    int source_width;
    int width;
    int y;
};

axis_tap sample_axis(const axis_position &position, float ratio) {
    const float source =
        ((static_cast<float>(position.coordinate) + 0.5F) * ratio) - 0.5F;

    const float clamped =
        std::clamp(source, 0.0F, static_cast<float>(position.extent - 1));

    const int first = static_cast<int>(clamped);

    return {
        .first = first,
        .second = std::min(first + 1, position.extent - 1),
        .blend = clamped - static_cast<float>(first),
    };
}

std::uint8_t blend_channel(const channel_quad &quad,
                           const channel_blend &blend) {
    const float top = (static_cast<float>(quad.top_left) * (1.0F - blend.x)) +
                      (static_cast<float>(quad.top_right) * blend.x);

    const float bottom =
        (static_cast<float>(quad.bottom_left) * (1.0F - blend.x)) +
        (static_cast<float>(quad.bottom_right) * blend.x);

    return static_cast<std::uint8_t>((top * (1.0F - blend.y)) +
                                     (bottom * blend.y));
}

std::size_t pixel_offset(int x, int y, int width) {
    return ((static_cast<std::size_t>(y) * static_cast<std::size_t>(width)) +
            static_cast<std::size_t>(x)) *
           4U;
}

void downscale_row(const std::vector<std::uint8_t> &source,
                   std::span<std::uint8_t> surface,
                   const downscale_geometry &geometry, const axis_tap &rows,
                   float x_ratio) {
    const std::size_t top_row = static_cast<std::size_t>(rows.first) *
                                static_cast<std::size_t>(geometry.source_width);

    const std::size_t bottom_row =
        static_cast<std::size_t>(rows.second) *
        static_cast<std::size_t>(geometry.source_width);

    for (int x = 0; x < geometry.width; ++x) {
        const axis_tap columns = sample_axis(
            {.coordinate = x, .extent = geometry.source_width}, x_ratio);

        const std::size_t top_left =
            (top_row + static_cast<std::size_t>(columns.first)) * 4U;

        const std::size_t top_right =
            (top_row + static_cast<std::size_t>(columns.second)) * 4U;

        const std::size_t bottom_left =
            (bottom_row + static_cast<std::size_t>(columns.first)) * 4U;

        const std::size_t bottom_right =
            (bottom_row + static_cast<std::size_t>(columns.second)) * 4U;

        const std::size_t out = pixel_offset(x, geometry.y, geometry.width);

        for (std::size_t channel = 0; channel < 4U; ++channel) {
            // `out` is derived from the clamped x tap and the row width.
            // NOLINTNEXTLINE(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access)
            surface[out + channel] = blend_channel(
                {
                    .top_left = source.at(top_left + channel),
                    .top_right = source.at(top_right + channel),
                    .bottom_left = source.at(bottom_left + channel),
                    .bottom_right = source.at(bottom_right + channel),
                },
                {.x = columns.blend, .y = rows.blend});
        }
    }
}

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
        downscale_row(
            source, surface,
            {.source_width = source_width, .width = width, .y = y},
            sample_axis({.coordinate = y, .extent = source_height}, y_ratio),
            x_ratio);
    }

    return target;
}
} // namespace

bool export_job::render_frame(export_job_state &state, core::game &game) {
    if (!game.gpu()->capture_frame_begin()) {
        return false;
    }

    bool ok = false;

    try {
        {
            view_swap swap(game, state.preview);

            engine::ui::context &ui = *game.ui();
            const float delta = 1.0F / static_cast<float>(state.frame_rate);

            ui.begin_frame(
                {.width = state.capture_width, .height = state.capture_height},
                {.width = state.capture_width, .height = state.capture_height},
                delta);

            engine::ui::frame &frame = ui.frame();
            frame.focus().set_interactive(false);
            frame.focus().set_blocked(true);

            frame.surfaces().draw().fill(frame.metrics().viewport(),
                                         engine::ui::theme::backdrop);

            game.script_ui().draw_script_edit_stage();
            game.script_ui().draw_script_preview_black();

            ui.end_frame();
            ui.render();
        }

        engine::gpu::pixel_size surface;

        const std::size_t expected =
            static_cast<std::size_t>(state.capture_width) *
            static_cast<std::size_t>(state.capture_height) * 4U;

        ok = game.gpu()->capture_read(state.captured, surface) &&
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
    game.gpu()->capture_frame_end();
    return ok;
}
} // namespace manotete::game::video
