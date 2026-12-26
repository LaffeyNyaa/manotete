#include <cstddef>
#include <string>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_export_detail_text.h"
#include "manotete/game/ui/script_export_layout.h"
#include "manotete/game/ui/script_export_progress_dialog.h"
#include "manotete/game/ui/script_export_progress_internal_types.h"
#include "manotete/game/ui/script_work_host.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/export_job.h"

namespace manotete::game::ui::script_export {
namespace {
using engine::ui::frame;
using engine::ui::rect;

/// The detail line and the bar with one gap between them and above the
/// footer.
constexpr float progress_height = dialog_content_top + row_gap +
                                  engine::ui::row_height + row_gap +
                                  engine::ui::row_height + footer_gap +
                                  engine::ui::theme::modal_footer_height +
                                  dialog_padding + engine::ui::theme::stroke;
} // namespace
} // namespace manotete::game::ui::script_export

namespace manotete::game::ui {
void ui::script_work_host::draw_progress() const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_export;

    if (game.script_view() == nullptr) {
        return;
    }

    video_export_session &session = game.script_view()->video_export;

    if (session.job == nullptr) {
        return;
    }

    frame &frame = game.ui()->frame();

    const progress_state current =
        script_export_progress_dialog::sync(session, frame);

    if (!session.progress.visible()) {
        return;
    }

    const float opacity = session.progress.alpha();

    script_export_progress_dialog::sync_title(session, current.phase,
                                              current.terminal);

    // The export keeps running without input, so the shell only dims the
    // backdrop and never blocks the screen underneath.
    const dialog_window shell{
        frame,
        {.width = progress_width, .height = progress_height, .margin = 0.0F},
        session.progress_title,
        opacity,
        true};

    const rect content = shell.content();

    const video::export_job::settings &chosen = session.job->chosen();

    const engine::ui::text_style style = engine::ui::make_text_style(
        16, engine::ui::theme::secondary.scaled_alpha(opacity),
        engine::ui::text_align::Left, engine::ui::row_height);

    const rect detail_box{
        .x = content.x,
        .y = content.y + row_gap,
        .w = content.w,
        .h = engine::ui::row_height,
    };

    frame.surfaces().text().draw(frame.surfaces().draw(),
                                 script_export_detail_text::text(chosen),
                                 detail_box, style);

    const rect progress_box{
        .x = content.x,
        .y = detail_box.bottom() + row_gap,
        .w = content.w,
        .h = engine::ui::row_height,
    };

    script_export_progress_dialog::draw_bar(
        frame, progress_box, {.fraction = session.shown, .opacity = opacity});

    const rect footer{
        .x = content.x,
        .y = content.y + content.h - engine::ui::theme::modal_footer_height,
        .w = content.w,
        .h = engine::ui::theme::modal_footer_height,
    };

    script_export_progress_dialog::draw_cancel(frame, session, footer, opacity,
                                               current.terminal);
}
} // namespace manotete::game::ui
