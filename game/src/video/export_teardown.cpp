#include "manotete/game/video/export_teardown.h"

#include <string>
#include <utility>

#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"
#include "manotete/game/ui/script_edit_preview.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/export_job.h"
#include "manotete/game/video/view_swap.h"

namespace manotete::game::video::export_detail {
namespace {
void remove_pcm(export_job_state &state) {
    if (!state.pcm_removed && !state.plan.pcm_path.empty()) {
        engine::platform::file::remove(state.plan.pcm_path);
        state.pcm_removed = true;
    }
}
} // namespace

std::string make_pcm_path() {
    return engine::platform::file::temp_path(engine::platform::file::join({
        .directory = engine::platform::pref_directory(),
        .name = "video_export_audio.pcm",
    }));
}

void release_capture(export_job_state &state) {
    if (state.capture_active && state.gpu != nullptr) {
        state.gpu->capture_end();
    }

    state.capture_active = false;
}

void end_preview(export_job_state &state, core::state &game) {
    if (state.preview == nullptr || !state.preview->preview_active) {
        return;
    }

    view_swap swap(game, state.preview);
    ui::script_edit::end_script_preview(game);
}

void release_job(export_job_state &state, core::state &game) {
    release_capture(state);
    end_preview(state, game);

    if (state.audio_thread.joinable()) {
        state.audio_thread.join();
    }

    remove_pcm(state);
}

void fail_job(export_job_state &state, core::state &game, export_error cause,
              std::string detail) {
    state.cancel_requested.store(true);
    release_capture(state);
    end_preview(state, game);

    if (state.audio_thread.joinable()) {
        state.audio_thread.join();
    }

    if (state.encoder != nullptr) {
        state.encoder->cancel();
        state.encoder.reset();
    }

    remove_pcm(state);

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

bool cancel_job(export_job_state &state, core::state &game) {
    state.cancel_requested.store(true);
    release_capture(state);
    end_preview(state, game);

    if (state.audio_thread.joinable()) {
        if (!state.audio_finished.load()) {
            return false;
        }

        state.audio_thread.join();
    }

    if (state.encoder != nullptr) {
        state.encoder->cancel();
        state.encoder.reset();
    }

    remove_pcm(state);

    state.phase = export_phase::Cancelled;
    return true;
}

void abandon_job(export_job_state &state) {
    state.cancel_requested.store(true);
    release_capture(state);

    if (state.audio_thread.joinable()) {
        state.audio_thread.join();
    }

    if (state.encoder != nullptr) {
        state.encoder->cancel();
    }

    remove_pcm(state);
}
} // namespace manotete::game::video::export_detail
