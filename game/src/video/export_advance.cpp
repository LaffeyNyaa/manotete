#include "manotete/game/video/export_advance.h"

#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <utility>

#include "manotete/engine/gpu/renderer.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/script_assets.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/encoder_worker.h"
#include "manotete/game/video/export_job.h"
#include "manotete/game/video/export_job_state.h"
#include "manotete/game/video/timeline.h"

namespace manotete::game::video {
namespace {
constexpr auto update_budget = std::chrono::milliseconds(8);
constexpr int min_capture_height = 720;
constexpr int capture_width_at_min = 1280;
constexpr int capture_height_at_min = 720;
} // namespace

void export_job::start_finishing(export_detail::export_job_state &state) {
    if (std::cmp_greater_equal(state.pushed, state.frame_count)) {
        state.progress = 0.99F;
    } else {
        state.progress = std::min(
            0.99F, static_cast<float>(state.pushed) /
                       static_cast<float>(std::max(1, state.frame_count)));
    }

    state.phase = export_phase::Finishing;
    state.encoder->finish();
}

/// An unavailable encoder is a different user error than a mid-job encode
/// failure, but both end the job the same way.
/// @param state Read-only state consulted for this frame.
export_error
export_job::encoder_failure(const export_detail::export_job_state &state) {
    return state.encoder->unsupported() ? export_error::EncoderUnavailable
                                        : export_error::EncodeFailed;
}

/// Configures the preview, capture size and encoder for a job whose audio and
/// assets are ready; false when the audio is empty or capture/encoder cannot
/// start, after failing the job.
/// @param state Mutable state updated during the call.
/// @param game Game services supplying state, settings and engine handles.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when allocating state or buffers.
bool export_job::start_rendering(export_detail::export_job_state &state,
                                 core::game &game) {
    if (state.audio.timeline.frame_count <= 0) {
        export_job::fail_job(state, game, export_error::Empty);
        return false;
    }

    state.preview->export_voice_durations = &state.audio.timeline.voice_seconds;

    state.preview->export_frame_rate = state.chosen.frame_rate;
    state.preview->preview_typer_frames = 0;
    state.preview->preview_voice_frames = 0;
    state.preview->preview_delay_frames = 0;
    state.preview->preview_timer = 0.0F;
    state.preview->played_token = std::nullopt;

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

    const encode_settings settings{
        .path = state.chosen.path,
        .pcm_path = state.plan.pcm_path,
        .width = state.output_width,
        .height = state.output_height,
        .frame_rate = state.frame_rate,
    };

    state.gpu = game.gpu();

    if (!state.gpu->capture_begin(
            {.width = state.capture_width, .height = state.capture_height})) {
        export_job::fail_job(state, game, export_error::EncodeFailed);
        return false;
    }

    state.capture_active = true;

    if (!state.encoder->start(settings)) {
        export_job::fail_job(state, game, export_error::EncodeFailed);
        return false;
    }

    state.progress = 0.0F;
    state.phase = export_phase::Rendering;
    return true;
}

/// Moves the job from waiting on audio to a started encoder, or out of the
/// phase with the failure that stopped it.
/// @param state Mutable state updated during the call.
/// @param game Game services supplying state, settings and engine handles.
/// @throws std::exception when a called operation fails or allocates.
export_phase
export_job::advance_preparing(export_detail::export_job_state &state,
                              core::game &game) {
    if (!state.audio_finished.load()) {
        return state.phase;
    }

    if (state.audio_thread.joinable()) {
        state.audio_thread.join();
    }

    if (!state.audio.ok) {
        export_error cause = export_error::AudioFailed;

        if (state.audio.cancelled) {
            cause = export_error::None;
        } else if (state.audio.write_failed) {
            cause = export_error::EncodeFailed;
        }

        export_job::fail_job(state, game, cause);

        state.phase = state.audio.cancelled ? export_phase::Cancelled
                                            : export_phase::Failed;

        return state.phase;
    }

    if (!state.assets_ready) {
        state.assets_ready =
            game.script_ui().ready(state.preview->preview_assets);

        if (!state.assets_ready) {
            return state.phase;
        }
    }

    static_cast<void>(export_job::start_rendering(state, game));
    return state.phase;
}

/// Captures at most one frame per update; capturing two overflowed the budget
/// and hitched the editor for the whole job.
/// @param state Mutable state updated during the call.
/// @param game Game services supplying state, settings and engine handles.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
bool export_job::capture_push_frame(export_detail::export_job_state &state,
                                    core::game &game) {
    if (!export_job::render_frame(state, game)) {
        export_job::fail_job(state, game, export_error::EncodeFailed);
        return false;
    }

    state.preview_ended = !state.preview->preview_active;

    if (!state.encoder->push(std::move(state.captured))) {
        state.captured.clear();

        if (state.encoder->failed()) {
            export_job::fail_job(state, game,
                                 export_job::encoder_failure(state));
        }

        return false;
    }

    state.captured.clear();
    ++state.pushed;

    state.progress =
        std::min(0.99F, static_cast<float>(state.pushed) /
                            static_cast<float>(std::max(1, state.frame_count)));

    return true;
}

export_phase export_job::advance_rendering(
    export_detail::export_job_state &state, core::game &game,
    const std::chrono::steady_clock::time_point &started) {
    if (state.encoder->failed()) {
        export_job::fail_job(state, game, export_job::encoder_failure(state));
        return state.phase;
    }

    if (std::cmp_less(state.pushed, state.frame_count) &&
        !state.preview_ended && state.encoder->can_push() &&
        std::chrono::steady_clock::now() - started < update_budget &&
        !export_job::capture_push_frame(state, game)) {
        return state.phase;
    }

    if (state.preview_ended ||
        std::cmp_greater_equal(state.pushed, state.frame_count)) {
        start_finishing(state);
    }

    return state.phase;
}

export_phase
export_job::advance_finishing(export_detail::export_job_state &state,
                              core::game &game) {
    if (!state.encoder->finished()) {
        const float drained =
            static_cast<float>(state.encoder->encoded()) /
            static_cast<float>(std::max(1, state.frame_count));

        state.progress = 0.99F + (0.01F * std::clamp(drained, 0.0F, 1.0F));
        return state.phase;
    }

    if (state.encoder->failed()) {
        export_job::fail_job(state, game, export_job::encoder_failure(state));
        return state.phase;
    }

    export_job::release_job(state, game);
    state.encoder.reset();
    state.progress = 1.0F;
    state.phase = export_phase::Done;
    return state.phase;
}

export_phase export_job::advance(export_detail::export_job_state &state,
                                 core::game &game) {
    if (state.cancel_requested.load() && state.phase != export_phase::Idle &&
        state.phase != export_phase::Cancelled &&
        state.phase != export_phase::Failed &&
        state.phase != export_phase::Done) {
        export_job::cancel_job(state, game);
        return state.phase;
    }

    // Measured from the top of the update, so a phase transition that already
    // spent the frame's budget defers the first capture to the next frame.
    const auto started = std::chrono::steady_clock::now();

    switch (state.phase) {
    case export_phase::Preparing:
        return export_job::advance_preparing(state, game);

    case export_phase::Rendering:
        return export_job::advance_rendering(state, game, started);

    case export_phase::Finishing:
        return export_job::advance_finishing(state, game);

    default:
        return state.phase;
    }
}
} // namespace manotete::game::video
