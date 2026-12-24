#include <string>
#include <utility>

#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/script_edit_preview.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/export_job.h"
#include "manotete/game/video/export_job_state.h"
#include "manotete/game/video/view_swap.h"

namespace manotete::game::video {
std::string export_job::make_pcm_path() {
    return engine::platform::file::file_io::temp_path(
        engine::platform::file::join({
            .directory = engine::platform::paths::pref_directory(),
            .name = "video_export_audio.pcm",
        }));
}

void export_job::remove_pcm(export_detail::export_job_state &state) {
    if (!state.pcm_removed && !state.plan.pcm_path.empty()) {
        engine::platform::file::file_io::remove(state.plan.pcm_path);
        state.pcm_removed = true;
    }
}

void export_job::release_capture(export_detail::export_job_state &state) {
    if (state.capture_active && state.gpu != nullptr) {
        state.gpu->capture_end();
    }

    state.capture_active = false;
}

/// Releases the capture, preview, audio thread, encoder and PCM file; false
/// when `wait_audio` is set and the audio thread has not finished yet, which
/// leaves the job to retry the cancel on a later frame.
/// @param state Mutable state updated during the call.
/// @param game Game services supplying state, settings and engine handles.
/// @param steps Read-only teardown_steps borrowed for the call.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
bool export_job::teardown(export_detail::export_job_state &state,
                          core::game *game, const teardown_steps &steps) {
    release_capture(state);

    if (steps.end_preview && game != nullptr) {
        end_preview(state, *game);
    }

    if (state.audio_thread.joinable()) {
        if (steps.wait_audio && !state.audio_finished.load()) {
            return false;
        }

        state.audio_thread.join();
    }

    if (state.encoder != nullptr && steps.cancel_encoder) {
        state.encoder->cancel();

        if (steps.reset_encoder) {
            state.encoder.reset();
        }
    }

    remove_pcm(state);
    return true;
}

void export_job::end_preview(export_detail::export_job_state &state,
                             core::game &game) {
    if (state.preview == nullptr || !state.preview->preview_active) {
        return;
    }

    export_detail::view_swap swap(game, state.preview);
    game.script_ui().end_script_preview();
}

void export_job::release_job(export_detail::export_job_state &state,
                             core::game &game) {
    static_cast<void>(teardown(state, &game, {.end_preview = true}));
}

void export_job::fail_job(export_detail::export_job_state &state,
                          core::game &game, export_error cause,
                          std::string detail) {
    state.cancel_requested.store(true);

    teardown(
        state, &game,
        {.end_preview = true, .cancel_encoder = true, .reset_encoder = true});

    state.failure = cause;
    state.failure_path = state.chosen.path;
    state.failure_detail = std::move(detail);

    if ((cause == export_error::AudioFailed ||
         cause == export_error::EncodeFailed) &&
        !state.audio.error.empty()) {
        state.failure_detail = state.audio.error;
    }

    state.phase = export_phase::Failed;
}

bool export_job::cancel_job(export_detail::export_job_state &state,
                            core::game &game) {
    state.cancel_requested.store(true);

    if (!teardown(state, &game,
                  {
                      .end_preview = true,
                      .wait_audio = true,
                      .cancel_encoder = true,
                      .reset_encoder = true,
                  })) {
        return false;
    }

    state.phase = export_phase::Cancelled;
    return true;
}

void export_job::abandon_job(export_detail::export_job_state &state) {
    state.cancel_requested.store(true);
    static_cast<void>(teardown(state, nullptr, {.cancel_encoder = true}));
}
} // namespace manotete::game::video
