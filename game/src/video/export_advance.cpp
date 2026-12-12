#include "manotete/game/video/export_advance.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/game/core/state.h"
#include "manotete/game/ui/script_assets.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/export.h"
#include "manotete/game/video/export_capture.h"
#include "manotete/game/video/export_encoder_worker.h"
#include "manotete/game/video/export_job_state.h"
#include "manotete/game/video/export_teardown.h"
#include "manotete/game/video/timeline.h"

namespace manotete::game::video::export_detail {
namespace {
constexpr auto update_budget = std::chrono::milliseconds(8);
constexpr int min_capture_height = 720;
constexpr int capture_width_at_min = 1280;
constexpr int capture_height_at_min = 720;

void start_finishing(export_job_state &state) {
    if (std::cmp_greater_equal(state.pushed, state.frame_count)) {
        state.progress = 0.99f;
    } else {
        state.progress = std::min(
            0.99f, static_cast<float>(state.pushed) /
                       static_cast<float>(std::max(1, state.frame_count)));
    }

    state.phase = export_phase::Finishing;
    state.encoder->finish();
}
} // namespace

export_phase advance(export_job_state &state, core::state &game) {
    if (state.cancel_requested.load() && state.phase != export_phase::Idle &&
        state.phase != export_phase::Cancelled &&
        state.phase != export_phase::Failed &&
        state.phase != export_phase::Done) {
        cancel_job(state, game);
        return state.phase;
    }

    // Measured from the top of the update, so a phase transition that already
    // spent the frame's budget defers the first capture to the next frame.
    const auto started = std::chrono::steady_clock::now();

    switch (state.phase) {
    case export_phase::Preparing: {
        if (!state.audio_finished.load()) {
            return state.phase;
        }

        if (state.audio_thread.joinable()) {
            state.audio_thread.join();
        }

        if (!state.audio.ok) {
            const export_error cause =
                state.audio.cancelled
                    ? export_error::None
                    : (state.audio.write_failed ? export_error::EncodeFailed
                                                : export_error::AudioFailed);

            fail_job(state, game, cause);

            state.phase = state.audio.cancelled ? export_phase::Cancelled
                                                : export_phase::Failed;

            return state.phase;
        }

        if (!state.assets_ready) {
            state.assets_ready =
                ui::script_assets::ready(game, state.preview->preview_assets);

            if (!state.assets_ready) {
                return state.phase;
            }
        }

        if (state.audio.timeline.frame_count <= 0) {
            fail_job(state, game, export_error::Empty);
            return state.phase;
        }

        state.preview->export_voice_durations =
            &state.audio.timeline.voice_seconds;

        state.preview->export_frame_rate = state.chosen.frame_rate;
        state.preview->preview_typer_frames = 0;
        state.preview->preview_voice_frames = 0;
        state.preview->preview_delay_frames = 0;
        state.preview->preview_timer = 0.0f;
        state.preview->played_token = SIZE_MAX;

        state.frame_count = state.audio.timeline.frame_count;
        state.frame_rate = state.chosen.frame_rate;
        state.output_width = state.chosen.width;
        state.output_height = state.chosen.height;

        if (state.output_height < min_capture_height) {
            state.capture_width = capture_width_at_min;
            state.capture_height = capture_height_at_min;
        } else {
            state.capture_width = state.output_width;
            state.capture_height = state.output_height;
        }

        state.encoder = std::make_unique<encoder_worker>();

        const encode_settings settings{.path = state.chosen.path,
                                       .pcm_path = state.plan.pcm_path,
                                       .width = state.output_width,
                                       .height = state.output_height,
                                       .frame_rate = state.frame_rate};

        state.gpu = game.gpu;

        if (!state.gpu->capture_begin(state.capture_width,
                                      state.capture_height)) {
            fail_job(state, game, export_error::EncodeFailed);
            return state.phase;
        }

        state.capture_active = true;

        if (!state.encoder->start(settings)) {
            fail_job(state, game, export_error::EncodeFailed);
            return state.phase;
        }

        state.progress = 0.0f;
        state.phase = export_phase::Rendering;
        return state.phase;
    }

    case export_phase::Rendering: {
        if (state.encoder->failed()) {
            fail_job(state, game,
                     state.encoder->unsupported()
                         ? export_error::EncoderUnavailable
                         : export_error::EncodeFailed);

            return state.phase;
        }

        if (std::cmp_less(state.pushed, state.frame_count) &&
            !state.preview_ended && state.encoder->can_push() &&
            std::chrono::steady_clock::now() - started < update_budget) {
            // Capturing two frames per update overflowed the budget and hitched
            // the editor for the whole job, so at most one is captured here.
            if (!render_frame(state, game)) {
                fail_job(state, game, export_error::EncodeFailed);
                return state.phase;
            }

            state.preview_ended = !state.preview->preview_active;

            if (!state.encoder->push(std::move(state.captured))) {
                state.captured.clear();

                if (state.encoder->failed()) {
                    fail_job(state, game,
                             state.encoder->unsupported()
                                 ? export_error::EncoderUnavailable
                                 : export_error::EncodeFailed);
                }

                return state.phase;
            }

            state.captured.clear();
            ++state.pushed;

            state.progress = std::min(
                0.99f, static_cast<float>(state.pushed) /
                           static_cast<float>(std::max(1, state.frame_count)));
        }

        if (state.preview_ended ||
            std::cmp_greater_equal(state.pushed, state.frame_count)) {
            start_finishing(state);
        }

        return state.phase;
    }

    case export_phase::Finishing: {
        if (!state.encoder->finished()) {
            const float drained =
                static_cast<float>(state.encoder->encoded()) /
                static_cast<float>(std::max(1, state.frame_count));

            state.progress = 0.99f + 0.01f * std::clamp(drained, 0.0f, 1.0f);
            return state.phase;
        }

        if (state.encoder->failed()) {
            fail_job(state, game,
                     state.encoder->unsupported()
                         ? export_error::EncoderUnavailable
                         : export_error::EncodeFailed);

            return state.phase;
        }

        release_job(state, game);
        state.encoder.reset();
        state.progress = 1.0f;
        state.phase = export_phase::Done;
        return state.phase;
    }

    default:
        return state.phase;
    }
}
} // namespace manotete::game::video::export_detail
