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

/// What one teardown entry does beyond the shared release of the capture, the
/// audio thread and the PCM file; bundled so two flags cannot trade places.
struct teardown_steps {
    bool end_preview = false;
    bool wait_audio = false;
    bool cancel_encoder = false;
    bool reset_encoder = false;
};

/// Releases the capture, preview, audio thread, encoder and PCM file; false
/// when `wait_audio` is set and the audio thread has not finished yet, which
/// leaves the job to retry the cancel on a later frame.
bool teardown(export_job_state &state, core::state *game,
              const teardown_steps &steps) {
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
    static_cast<void>(teardown(state, &game, {.end_preview = true}));
}

void fail_job(export_job_state &state, core::state &game, export_error cause,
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

bool cancel_job(export_job_state &state, core::state &game) {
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

void abandon_job(export_job_state &state) {
    state.cancel_requested.store(true);
    static_cast<void>(teardown(state, nullptr, {.cancel_encoder = true}));
}
} // namespace manotete::game::video::export_detail
