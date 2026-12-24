#include "manotete/game/core/recording_flow.h"

#include <cstddef>
#include <exception>
#include <memory>
#include <string>
#include <utility>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/task_pool.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/dialog_host.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/screen_router.h"
#include "manotete/game/net/session.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/play/net_driver.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/recording/library.h"
#include "manotete/game/recording/paths.h"
#include "manotete/game/recording/playback.h"
#include "manotete/game/recording/recorder.h"
#include "manotete/game/recording/recording_text.h"

namespace manotete::game::core {
namespace {
/// The library pair one background prune reads, carried the same way.
struct prune_job {
    std::string root;
    std::string keep_directory;
};
} // namespace

struct recording_flow::impl {
    game *owner;
    std::unique_ptr<recording::library> recordings;
    std::unique_ptr<recording::recorder> recorder;
    std::unique_ptr<recording::playback> playback;
    std::size_t recording_export_index = 0;
    double play_position = 0.0;
    double play_duration = 0.0;
    bool play_loading = false;
    bool play_failed = false;
    bool play_paused = false;
    bool play_seeking = false;

    explicit impl(game &owner_ref) : owner(&owner_ref) {}

    void start_playback(const std::string &directory) {
        stop_playback();

        playback = std::make_unique<recording::playback>(*owner, directory);
        play_loading = true;
        play_failed = false;
        play_position = 0.0;
        play_duration = 0.0;

        owner->reset_play();
        owner->set_screen(screen::Replay);
    }

    void stop_playback() {
        playback.reset();
        play_loading = false;
        play_failed = false;
        play_paused = false;
        play_seeking = false;
        play_position = 0.0;
        play_duration = 0.0;
        owner->set_active_play(nullptr, nullptr);
    }

    void request_seek(double seconds) const {
        if (playback != nullptr) {
            playback->seek(seconds);
        }
    }

    void toggle_pause() const {
        if (playback != nullptr) {
            playback->toggle_paused();
        }
    }

    void begin_session_recording() {
        net::session *active = owner->session();

        if (recorder != nullptr || active == nullptr ||
            active->context().current_stage != net::stage::Playing) {
            return;
        }

        try {
            auto created =
                std::make_unique<recording::recorder>(*owner, *active);

            if (!created->failed()) {
                engine::core::log_info(engine::i18n::key::logRecordingStarted,
                                       created->directory().c_str());
            }

            recorder = std::move(created);
        } catch (const std::exception &error) {
            engine::core::log_error(engine::i18n::key::logRecordingFailed,
                                    error.what());
        } catch (...) {
            const std::string reason = recording::localized(
                engine::i18n::key::logUnexpectedErrorUnknown);

            engine::core::log_error(engine::i18n::key::logRecordingFailed,
                                    reason.c_str());
        }
    }

    void end_session_recording() const {
        if (recorder != nullptr) {
            recorder->finish();
        }
    }

    void update_recording() {
        if (recorder == nullptr) {
            return;
        }

        recorder->update();

        if (!recorder->finished()) {
            return;
        }

        const std::string directory = recorder->directory();
        recorder.reset();

        const std::string root =
            recording::recordings_root(owner->data()->user_dir());

        if (engine::core::task_pool *pool = owner->tasks(); pool != nullptr) {
            auto job = std::make_shared<prune_job>();
            job->root = root;
            job->keep_directory = directory;

            pool->submit({
                .work =
                    [job] {
                        try {
                            recording::prune_recordings(job->root,
                                                        job->keep_directory);
                        } catch (const std::exception &error) {
                            engine::core::log_warning(
                                engine::i18n::key::logRecordingFailed,
                                error.what());
                        } catch (...) {
                            engine::core::log_warning(
                                engine::i18n::key::logUnexpectedErrorUnknown);
                        }
                    },
                .discard = {},
            });
        }
    }

    void sync_active_play() {
        if (playback != nullptr) {
            playback->update();

            const recording::playback::status current = playback->state();

            play_loading = current == recording::playback::status::Loading;
            play_failed = current == recording::playback::status::Failed;
            play_paused = playback->paused();
            play_seeking = playback->busy();
            play_position = playback->position();
            play_duration = playback->duration();
            owner->set_active_play(&playback->room(), playback.get());

            if (current == recording::playback::status::Failed &&
                owner->screens().current_screen() == screen::Replay) {
                const std::string error = playback->error();

                owner->show_error(std::string(engine::i18n::tr(
                                      engine::i18n::key::recordingErrorOpen)),
                                  error);

                stop_playback();
                owner->set_screen(screen::RecordingManager);
            }
        } else if (net::session *session = owner->session();
                   session != nullptr) {
            std::unique_ptr<play::net_driver> &driver_slot =
                owner->session_driver_slot();

            if (driver_slot == nullptr || &driver_slot->session() != session) {
                driver_slot = std::make_unique<play::net_driver>(*session);
            }

            owner->set_active_play(&session->room(), driver_slot.get());
            play_loading = false;
            play_failed = false;
        } else {
            owner->session_driver_slot().reset();
            owner->set_active_play(nullptr, nullptr);
        }
    }

    void shutdown() {
        if (recorder != nullptr) {
            recorder->finish();
            recorder.reset();
        }

        playback.reset();
        recordings.reset();
    }
};

recording_flow::recording_flow(game &owner)
    : impl_(std::make_unique<impl>(owner)) {}

recording_flow::~recording_flow() = default;

void recording_flow::start_playback(const std::string &directory) {
    impl_->start_playback(directory);
}

void recording_flow::stop_playback() { impl_->stop_playback(); }

void recording_flow::request_seek(double seconds) {
    impl_->request_seek(seconds);
}

void recording_flow::toggle_pause() { impl_->toggle_pause(); }

void recording_flow::begin_session_recording() {
    impl_->begin_session_recording();
}

void recording_flow::end_session_recording() { impl_->end_session_recording(); }

void recording_flow::update() {
    impl_->update_recording();
    impl_->sync_active_play();
}

void recording_flow::shutdown() { impl_->shutdown(); }

recording::library *recording_flow::library() {
    return impl_->recordings.get();
}

const recording::library *recording_flow::library() const {
    return impl_->recordings.get();
}

void recording_flow::set_library(std::unique_ptr<recording::library> value) {
    impl_->recordings = std::move(value);
}

recording::recorder *recording_flow::recorder() {
    return impl_->recorder.get();
}

void recording_flow::set_recorder(std::unique_ptr<recording::recorder> value) {
    impl_->recorder = std::move(value);
}

recording::playback *recording_flow::playback() {
    return impl_->playback.get();
}

double recording_flow::play_position() const { return impl_->play_position; }

void recording_flow::set_play_position(double value) {
    impl_->play_position = value;
}

double recording_flow::play_duration() const { return impl_->play_duration; }

void recording_flow::set_play_duration(double value) {
    impl_->play_duration = value;
}

bool recording_flow::play_loading() const { return impl_->play_loading; }

void recording_flow::set_play_loading(bool value) {
    impl_->play_loading = value;
}

bool recording_flow::play_failed() const { return impl_->play_failed; }

void recording_flow::set_play_failed(bool value) { impl_->play_failed = value; }

bool recording_flow::play_paused() const { return impl_->play_paused; }

void recording_flow::set_play_paused(bool value) { impl_->play_paused = value; }

bool recording_flow::play_seeking() const { return impl_->play_seeking; }

void recording_flow::set_play_seeking(bool value) {
    impl_->play_seeking = value;
}

std::size_t recording_flow::recording_export_index() const {
    return impl_->recording_export_index;
}

void recording_flow::set_recording_export_index(std::size_t value) {
    impl_->recording_export_index = value;
}
} // namespace manotete::game::core
