#include "manotete/game/video/export.h"

#include <algorithm>
#include <atomic>
#include <exception>
#include <memory>
#include <string>
#include <thread>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/video/encoder.h"
#include "manotete/game/core/state.h"
#include "manotete/game/ui/script_edit_preview.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/export_advance.h"
#include "manotete/game/video/export_job_state.h"
#include "manotete/game/video/export_snapshot.h"
#include "manotete/game/video/export_teardown.h"
#include "manotete/game/video/export_view_swap.h"
#include "manotete/game/video/timeline.h"

namespace manotete::game::video {
namespace {
namespace key = engine::i18n::key;
} // namespace

struct export_job::impl {
    export_detail::export_job_state state;

    impl() = default;
    ~impl();

    impl(const impl &) = delete;
    impl &operator=(const impl &) = delete;
    impl(impl &&) = delete;
    impl &operator=(impl &&) = delete;

    void start_audio();
};

export_job::impl::~impl() { export_detail::abandon_job(state); }

void export_job::impl::start_audio() {
    state.audio_thread = std::thread([this] {
        try {
            render_export_audio(state.plan, state.audio,
                                state.cancel_requested);
        } catch (const std::exception &) {
            state.audio.ok = false;
            state.audio.cancelled = false;

            state.audio.error =
                std::string(engine::i18n::tr(key::exportAudioWorkerFailed));
        } catch (...) {
            state.audio.ok = false;
            state.audio.cancelled = false;

            state.audio.error =
                std::string(engine::i18n::tr(key::exportAudioWorkerFailed));
        }
        state.audio_finished.store(true);
    });
}

export_job::export_job() : impl_(std::make_unique<impl>()) {}

export_job::~export_job() = default;

bool export_job::supported() { return engine::video::encoder_available(); }

void export_job::start(core::state &game, const settings &chosen) {
    export_detail::export_job_state &job = impl_->state;

    if (job.phase != export_phase::Idle) {
        return;
    }

    job.cancel_requested.store(false);
    job.chosen = chosen;
    job.failure_path = chosen.path;

    if (game.script_view == nullptr) {
        job.failure = export_error::Empty;
        job.phase = export_phase::Failed;
        return;
    }

    if (chosen.path.empty() || chosen.frame_rate <= 0 || chosen.width <= 0 ||
        chosen.height <= 0) {
        job.failure = export_error::Empty;
        job.phase = export_phase::Failed;
        return;
    }

    try {
        export_detail::snapshot_plan(job, game);
    } catch (const std::exception &error) {
        job.failure = export_error::Empty;
        job.failure_detail = error.what();
        job.phase = export_phase::Failed;
        return;
    }

    if (job.plan.lines.empty()) {
        job.failure = export_error::Empty;
        job.phase = export_phase::Failed;
        return;
    }

    job.preview = std::make_unique<ui::script_state>();
    job.preview->export_mode = true;
    job.phase = export_phase::Preparing;
    job.progress = 0.0f;

    {
        export_detail::view_swap swap(game, job.preview);
        ui::script_edit::begin_script_preview(game, false);
    }

    if (!job.preview->preview_active) {
        job.failure = export_error::Empty;
        job.phase = export_phase::Failed;
        return;
    }

    try {
        impl_->start_audio();
    } catch (const std::exception &error) {
        export_detail::fail_job(job, game, export_error::AudioFailed,
                                error.what());
    }
}

export_phase export_job::update(core::state &game) {
    export_detail::export_job_state &job = impl_->state;

    if (job.phase == export_phase::Idle || job.phase == export_phase::Done ||
        job.phase == export_phase::Failed ||
        job.phase == export_phase::Cancelled) {
        return job.phase;
    }

    return export_detail::advance(job, game);
}

void export_job::cancel() { impl_->state.cancel_requested.store(true); }

export_phase export_job::phase() const { return impl_->state.phase; }

float export_job::audio_progress() const {
    const export_detail::export_job_state &job = impl_->state;

    if (job.phase != export_phase::Preparing) {
        return 1.0f;
    }

    const float mixed = job.audio.progress.load(std::memory_order_relaxed);

    // The preview textures upload between the mix and the first captured frame,
    // so the last tenth of the share waits for that upload to finish.
    return job.assets_ready ? mixed : std::min(mixed, 0.9f);
}

float export_job::progress() const { return impl_->state.progress; }

const export_job::settings &export_job::chosen() const {
    return impl_->state.chosen;
}

export_error export_job::error() const { return impl_->state.failure; }

const std::string &export_job::error_path() const {
    return impl_->state.failure_path;
}

const std::string &export_job::error_detail() const {
    return impl_->state.failure_detail;
}
} // namespace manotete::game::video
