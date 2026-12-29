#include "manotete/game/video/export_capture.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/focus_state.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/export_job.h"
#include "manotete/game/video/export_job_state.h"
#include "manotete/game/video/view_swap.h"

typedef struct mano_axis_tap {
    int first;
    int second;
    float blend;
} mano_axis_tap_t;

typedef struct mano_channel_quad {
    uint8_t top_left;
    uint8_t top_right;
    uint8_t bottom_left;
    uint8_t bottom_right;
} mano_channel_quad_t;

typedef struct mano_channel_blend {
    float x;
    float y;
} mano_channel_blend_t;

static float clamp_float(float value, float low, float high) {
    if (value < low) {
        return low;
    }

    if (value > high) {
        return high;
    }

    return value;
}

static mano_axis_tap_t sample_axis(int coordinate, int extent, float ratio) {
    const float source = (((float)coordinate + 0.5F) * ratio) - 0.5F;
    const float clamped = clamp_float(source, 0.0F, (float)(extent - 1));
    const int first = (int)clamped;

    return (mano_axis_tap_t){
        .first = first,
        .second = first + 1 < extent ? first + 1 : extent - 1,
        .blend = clamped - (float)first,
    };
}

static uint8_t blend_channel(const mano_channel_quad_t *quad,
                             const mano_channel_blend_t *blend) {
    const float top = ((float)quad->top_left * (1.0F - blend->x)) +
                      ((float)quad->top_right * blend->x);

    const float bottom = ((float)quad->bottom_left * (1.0F - blend->x)) +
                         ((float)quad->bottom_right * blend->x);

    return (uint8_t)((top * (1.0F - blend->y)) + (bottom * blend->y));
}

static uint8_t *downscale(const uint8_t *source, int source_width,
                          int source_height, int width, int height,
                          size_t *out_size) {
    const size_t bytes = (size_t)width * (size_t)height * 4U;
    uint8_t *target = malloc(bytes);

    if (target == NULL) {
        return NULL;
    }

    const float x_ratio = (float)source_width / (float)width;
    const float y_ratio = (float)source_height / (float)height;

    for (int y = 0; y < height; ++y) {
        const mano_axis_tap_t rows = sample_axis(y, source_height, y_ratio);
        const size_t top_row = (size_t)rows.first * (size_t)source_width * 4U;

        const size_t bottom_row =
            (size_t)rows.second * (size_t)source_width * 4U;

        for (int x = 0; x < width; ++x) {
            const mano_axis_tap_t columns =
                sample_axis(x, source_width, x_ratio);

            const size_t top_left = top_row + (size_t)columns.first * 4U;
            const size_t top_right = top_row + (size_t)columns.second * 4U;
            const size_t bottom_left = bottom_row + (size_t)columns.first * 4U;

            const size_t bottom_right =
                bottom_row + (size_t)columns.second * 4U;

            const size_t out = (((size_t)y * (size_t)width) + (size_t)x) * 4U;

            for (size_t channel = 0U; channel < 4U; ++channel) {
                target[out + channel] = blend_channel(
                    &(mano_channel_quad_t){
                        .top_left = source[top_left + channel],
                        .top_right = source[top_right + channel],
                        .bottom_left = source[bottom_left + channel],
                        .bottom_right = source[bottom_right + channel],
                    },
                    &(mano_channel_blend_t){
                        .x = columns.blend,
                        .y = rows.blend,
                    });
            }
        }
    }

    *out_size = bytes;
    return target;
}

static bool capture_buffer_assign(mano_video_export_job_state_t *state,
                                  uint8_t *pixels, size_t size, bool owned) {
    if (!owned) {
        uint8_t *copy = malloc(size);

        if (copy == NULL) {
            return false;
        }

        memcpy(copy, pixels, size);
        pixels = copy;
    }

    free(state->captured);
    state->captured = pixels;
    state->captured_size = size;
    state->captured_capacity = size;
    return true;
}

bool mano_video_export_job_render_frame(mano_video_export_job_state_t *state,
                                        mano_game_t *game) {
    if (state == NULL || game == NULL || state->gpu == NULL ||
        !mano_renderer_capture_frame_begin(state->gpu)) {
        return false;
    }

    bool ok = false;

    {
        mano_video_view_swap_t *swap =
            mano_video_view_swap_create(game, &state->preview);

        if (swap != NULL) {
            mano_context_t *ui = mano_game_ui(game);

            const float delta =
                1.0F / (float)(state->frame_rate > 0 ? state->frame_rate : 1);

            const mano_pixel_extent_t extent = {
                .width = state->capture_width,
                .height = state->capture_height,
            };

            mano_context_begin_frame(ui,
                                     (mano_dp_extent_t){
                                         .width = state->capture_width,
                                         .height = state->capture_height,
                                     },
                                     extent, delta);

            mano_frame_t *frame = mano_context_frame(ui);

            if (frame != NULL) {
                mano_focus_state_set_interactive(mano_frame_focus(frame),
                                                 false);

                mano_focus_state_set_blocked(mano_frame_focus(frame), true);

                mano_draw_list_fill(
                    mano_surface_painter_draw(mano_frame_surfaces(frame)),
                    mano_frame_metrics_viewport(mano_frame_metrics_of(frame)),
                    mano_theme_backdrop);
            }

            mano_script_editor_host_draw_script_edit_stage(
                mano_game_script_ui(game));

            mano_script_editor_host_draw_script_preview_black(
                mano_game_script_ui(game));

            mano_context_end_frame(ui);
            mano_context_render(ui);
            mano_video_view_swap_destroy(swap);
            ok = true;
        }
    }

    const size_t expected =
        (size_t)state->capture_width * (size_t)state->capture_height * 4U;

    mano_pixel_size_t surface = {0, 0};

    const mano_bytes_result_t read =
        mano_renderer_capture_read(state->gpu, &surface);

    ok = ok && read.status == MANO_OK && read.data != NULL &&
         surface.width == state->capture_width &&
         surface.height == state->capture_height && read.size == expected;

    if (ok && (state->capture_width != state->output_width ||
               state->capture_height != state->output_height)) {
        size_t scaled_size = 0U;

        uint8_t *scaled =
            downscale(read.data, state->capture_width, state->capture_height,
                      state->output_width, state->output_height, &scaled_size);

        ok = scaled != NULL &&
             capture_buffer_assign(state, scaled, scaled_size, true);
    } else if (ok) {
        ok = capture_buffer_assign(state, read.data, read.size, true);
    }

    if (!ok) {
        free(read.data);
    }

    // A bound capture frame left open would draw the next on-screen frame into
    // the offscreen target, so the bracket closes on every exit path.
    mano_renderer_capture_frame_end(state->gpu);
    return ok;
}
