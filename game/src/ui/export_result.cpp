#include "export_result.h"

#include <cstdio>
#include <string>
#include <string_view>

#include "mano/engine/core/log.h"
#include "mano/engine/i18n/locale.h"

#include "mano/game/core/state.h"
#include "mano/game/ui/error_report.h"
#include "mano/game/ui/state.h"
#include "mano/game/video/export.h"

namespace mano::game::ui::script_export {

namespace {

namespace key = engine::i18n::key;

/** Formats the localized text of `key_text`; translating here instead of at
    every call site keeps a caller from handing the key id to printf as the
    format string, which paints the raw id into the message. */
template <typename... Args>
std::string format_text(std::string_view key_text, const Args &...args) {
    char buffer[1024];

    std::snprintf(buffer, sizeof(buffer), engine::i18n::tr(key_text).data(),
                  args...);

    return buffer;
}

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

        state.message = format_text(key::videoExportDone, path.c_str());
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

} // namespace mano::game::ui::script_export
