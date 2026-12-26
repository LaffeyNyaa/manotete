#include "manotete/game/ui/online_config_voices.h"

#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/i18n/locale.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/lobby_host.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/voice_completion_queue.h"
#include "manotete/game/ui/voice_job_runner.h"

namespace manotete::game::ui {
namespace i18n = engine::i18n;

void lobby_host::queue_list(online_config_fields::voices value) const {
    core::game &game = owner();

    detail::voice_job_runner::submit(game, value,
                                     {
                                         .api_key = (*value.api_key),
                                         .voice_id = "",
                                         .delete_operation = false,
                                         .delete_all_operation = false,
                                         .screen = value.screen,
                                         .session = value.session,
                                     },
                                     i18n::key::roomClonedVoiceListFailed);
}

void lobby_host::queue_delete(online_config_fields::voices value,
                              const std::string &voice_id) const {
    core::game &game = owner();

    detail::voice_job_runner::submit(game, value,
                                     {
                                         .api_key = (*value.api_key),
                                         .voice_id = voice_id,
                                         .delete_operation = true,
                                         .delete_all_operation = false,
                                         .screen = value.screen,
                                         .session = value.session,
                                     },
                                     i18n::key::roomClonedVoiceDeleteFailed);
}

void lobby_host::queue_delete_all(online_config_fields::voices value) const {
    core::game &game = owner();

    detail::voice_job_runner::submit(game, value,
                                     {
                                         .api_key = (*value.api_key),
                                         .voice_id = "",
                                         .delete_operation = true,
                                         .delete_all_operation = true,
                                         .screen = value.screen,
                                         .session = value.session,
                                     },
                                     i18n::key::roomClonedVoiceDeleteFailed);
}

void lobby_host::show_error(std::string_view key) const {
    core::game &game = owner();

    game.screens_ui().show_error(
        std::string(i18n::tr(i18n::key::errVoiceOperation)),
        std::string(i18n::tr(key)));
}
} // namespace manotete::game::ui

namespace manotete::game::ui::online_config_fields::voices_detail {
std::vector<voice_completion> take_completions(std::string_view screen) {
    return detail::voice_completion_queue::instance().take(screen);
}
} // namespace manotete::game::ui::online_config_fields::voices_detail
