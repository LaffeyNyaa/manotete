#include "manotete/game/ui/export_result.h"

#include <string>
#include <string_view>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/state.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/export.h"

namespace manotete::game::ui::script_export {

namespace {

namespace key = engine::i18n::key;

} // namespace

void report_result(core::state &game) {
    if (game.script_view == nullptr) {
        return;
    }

    script_state &state = *game.script_view;
    video_export_session &session = state.video_export;

    if (session.job == nullptr) {
        return;
    }

    const video::export_job &job = *session.job;

    if (job.phase() == video::export_phase::Done) {
        const std::string path = job.chosen().path;
        engine::core::log_info(key::logVideoExportFinished, path.c_str());

        state.message =
            engine::i18n::format(key::videoExportDone, path.c_str());

        state.message_modal.target = 1.0f;
        return;
    }

    if (job.phase() != video::export_phase::Failed) {
        return;
    }

    const std::string &path =
        job.error_path().empty() ? job.chosen().path : job.error_path();

    std::string_view reason = key::videoExportFailed;

    switch (job.error()) {
    case video::export_error::Empty:
        reason = key::videoExportEmpty;
        break;
    case video::export_error::EncoderUnavailable:
        reason = key::videoExportEncoderUnavailable;
        break;
    case video::export_error::EncodeFailed:
        reason = key::videoExportWriteFailed;
        break;
    default:
        break;
    }

    if (job.error() == video::export_error::AudioFailed) {
        engine::core::log_error(key::logVideoExportAudioFailed, path.c_str());
    } else {
        engine::core::log_error(key::logVideoExportFailed, path.c_str());
    }

    if (!job.error_detail().empty()) {
        engine::core::log_error(key::logUnexpectedError,
                                job.error_detail().c_str());
    }

    show_error(game, std::string(engine::i18n::tr(key::videoExportFailed)),
               std::string(engine::i18n::tr(reason)));
}

} // namespace manotete::game::ui::script_export
