#include "manotete/game/ui/script_export.h"

#include <algorithm>
#include <string>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/interactivity_scope.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_export_dialog.h"
#include "manotete/game/ui/script_export_internal_types.h"
#include "manotete/game/ui/script_work_host.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/export_job.h"

namespace manotete::game::ui::script_export {
namespace {
namespace key = engine::i18n::key;
} // namespace
} // namespace manotete::game::ui::script_export

namespace manotete::game::ui {
void ui::script_work_host::open_settings() const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_export;

    if (game.script_view() == nullptr || !video::export_job::supported()) {
        return;
    }

    script_state &state = *game.script_view();
    video_export_session &session = state.video_export;

    if (state.preview_active || session.job != nullptr ||
        session.settings_open || settings_open(game)) {
        return;
    }

    if (session.path.empty()) {
        session.path = detail::script_export_dialog::default_path(game);
    }

    session.resolution =
        std::clamp(session.resolution, 0, resolution_count - 1);

    session.frame_rate =
        std::clamp(session.frame_rate, 0, frame_rate_count - 1);

    session.resolution_open = false;
    session.frame_rate_open = false;
    session.cancelling = false;
    session.overwrite_pending = false;
    session.overwrite.reset();
    session.settings.reset();
    session.settings.sync(true);
    session.settings_open = true;
}
} // namespace manotete::game::ui

namespace manotete::game::ui {
void ui::script_work_host::close_settings() const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_export;

    if (game.script_view() == nullptr) {
        return;
    }

    video_export_session &session = game.script_view()->video_export;

    if (session.overwrite_pending) {
        session.overwrite_pending = false;
        return;
    }

    detail::script_export_dialog::dismiss_settings(session);
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_export {
bool settings_open(const core::game &game) {
    if (game.script_view() == nullptr) {
        return false;
    }

    const fade &value = game.script_view()->video_export.settings;

    return value.alive();
}
} // namespace manotete::game::ui::script_export

namespace manotete::game::ui {
void ui::script_work_host::draw_settings() const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_export;

    if (game.script_view() == nullptr) {
        return;
    }

    video_export_session &session = game.script_view()->video_export;
    frame &frame = game.ui()->frame();

    detail::script_export_dialog::advance_export_dialogs(session, frame);

    if (!session.settings.visible()) {
        return;
    }

    const float opacity = session.settings.alpha();

    const bool prompt_shown =
        session.overwrite_pending || session.overwrite.visible();

    const bool interactive = session.settings.settled() &&
                             session.settings.target > 0.0F && !prompt_shown;

    {
        // The shell ends with this scope so the overwrite prompt drawn below
        // keeps whatever interactivity the screen had before the dialog.
        const dialog_window shell{frame,
                                  {
                                      .width = settings_width,
                                      .height = settings_height,
                                      .margin = 0.0F,
                                  },
                                  engine::i18n::tr(key::videoExportSettings),
                                  opacity,
                                  interactive};

        const rect content = shell.content();

        interactivity_scope scope(frame, interactive);

        panel_block block(frame);

        detail::script_export_dialog::draw_setting_rows(
            frame, game, session, block, content, opacity);

        detail::script_export_dialog::draw_settings_footer(game, session, frame,
                                                           content, opacity);
    }

    detail::script_export_dialog::draw_overwrite_prompt(game, session, frame);
}
} // namespace manotete::game::ui

namespace manotete::game::ui {
void ui::script_work_host::script_export_update() const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_export;

    if (game.script_view() == nullptr) {
        return;
    }

    script_state &state = *game.script_view();
    video_export_session &session = state.video_export;

    if (session.job == nullptr) {
        return;
    }

    if (game.screens().current_screen() != core::screen::ScriptEdit) {
        session.job->cancel();
    }

    const video::export_phase phase = session.job->update(game);

    if (phase == video::export_phase::Preparing ||
        phase == video::export_phase::Rendering ||
        phase == video::export_phase::Finishing) {
        return;
    }

    session.progress.sync(false);

    if (!session.progress.settled()) {
        return;
    }

    game.screens_ui().report_result();
    session.job.reset();
    session.cancelling = false;
    session.progress_title.clear();
}
} // namespace manotete::game::ui
