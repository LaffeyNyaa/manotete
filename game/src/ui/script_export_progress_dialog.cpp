#include "manotete/game/ui/script_export_progress_dialog.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/progress_draw.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_export_layout.h"
#include "manotete/game/ui/script_export_progress_internal_types.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::script_export {
namespace {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_key;

namespace key = engine::i18n::key;

/// How much of the whole job each phase owns; preparation reports its own
/// fraction, so the bar moves from the start and each phase hands over to the
/// next without moving backwards.
/// @param job In-flight job whose stage and error state are advanced.
/// @return Computed value in the units of the surrounding layout.
float overall_progress(const video::export_job &job) {
    switch (job.phase()) {
    case video::export_phase::Preparing:
        return preparing_share * std::clamp(job.audio_progress(), 0.0F, 1.0F);
    case video::export_phase::Rendering:
        return preparing_share +
               (rendering_share *
                std::clamp(job.progress() / rendering_complete, 0.0F, 1.0F));
    case video::export_phase::Finishing:
        return preparing_share + rendering_share +
               (finishing_share *
                std::clamp((job.progress() - rendering_complete) /
                               (1.0F - rendering_complete),
                           0.0F, 1.0F));
    case video::export_phase::Done:
        return 1.0F;
    default:
        return 0.0F;
    }
}
} // namespace

void script_export_progress_dialog::draw_bar(frame &frame, const rect &box,
                                             const bar_fade &fade) {
    const float amount = std::clamp(fade.fraction, 0.0F, 1.0F);

    const std::string percent =
        engine::i18n::format(key::videoExportPercent,
                             static_cast<int>(std::lround(amount * 100.0F)));

    engine::ui::widget_detail::progress_bar_style style;
    style.radius = engine::ui::uniform_corners(box.h * 0.5F);
    style.track = engine::ui::theme::input;
    style.border = engine::ui::theme::border;
    style.fill = engine::ui::theme::blue;
    style.text = engine::ui::theme::body_text;
    style.label_inset = engine::ui::theme::stroke;
    style.fill_floor = style.radius.top_left;
    style.opacity = fade.opacity;
    style.percent_text = percent;

    engine::ui::widget_detail::progress_draw::draw_progress_bar(
        frame.surfaces().draw(), frame.surfaces().text(), box, amount, style);
}

/// Advances the dialog's fade and the bar's monotonic fraction; the encoder
/// reports completion before the finishing share advanced to its end, so a
/// successful job still fills the bar completely.
/// @param session Session owning the connection and its peer state.
/// @param frame Current UI frame whose surface draws the widgets.
progress_state
script_export_progress_dialog::sync(video_export_session &session,
                                    frame &frame) {
    const video::export_phase phase = session.job->phase();

    const bool terminal = phase == video::export_phase::Idle ||
                          phase == video::export_phase::Done ||
                          phase == video::export_phase::Failed ||
                          phase == video::export_phase::Cancelled;

    session.progress.sync(!terminal);
    screen_helpers::advance_fade(frame, session.progress);

    if (!terminal) {
        session.shown = std::max(session.shown, overall_progress(*session.job));
    } else if (phase == video::export_phase::Done) {
        session.shown = 1.0F;
    }

    return {.phase = phase, .terminal = terminal};
}

void script_export_progress_dialog::sync_title(video_export_session &session,
                                               video::export_phase phase,
                                               bool terminal) {
    std::string_view title = engine::i18n::tr(key::videoExporting);

    switch (phase) {
    case video::export_phase::Preparing:
        title = engine::i18n::tr(key::videoExportPreparing);
        break;
    case video::export_phase::Finishing:
        title = engine::i18n::tr(key::videoExportFinishing);
        break;
    case video::export_phase::Cancelled:
        title = engine::i18n::tr(key::videoExportCancelling);
        break;
    default:
        break;
    }

    if (session.cancelling) {
        title = engine::i18n::tr(key::videoExportCancelling);
    }

    if (!terminal || session.progress_title.empty()) {
        session.progress_title.assign(title);
    }
}

/// The cancel button and the input gate: the editor stays blocked until the job
/// ends, and the button only reacts on a settled frame.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param session Session owning the connection and its peer state.
/// @param footer Footer rectangle or button identifiers of the dialog.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @param terminal True when the dialog is fading a finished job out.
void script_export_progress_dialog::draw_cancel(frame &frame,
                                                video_export_session &session,
                                                const rect &footer,
                                                float opacity, bool terminal) {
    const float cancel_gap = 8.0F;
    const float cancel_width = (footer.w - cancel_gap) * 0.5F;

    const rect cancel_box{
        .x = footer.x + cancel_width + cancel_gap,
        .y = footer.y,
        .w = cancel_width,
        .h = footer.h,
    };

    engine::ui::button_style cancel_style;

    cancel_style.alpha = opacity;
    cancel_style.disabled = session.cancelling;

    const bool was_interactive = frame.focus().interactive();
    const bool was_blocked = frame.focus().blocked();

    frame.focus().set_interactive(!terminal && session.progress.settled());
    frame.focus().set_blocked(false);

    if (frame.buttons().button(widget_key("video-export-cancel"), cancel_box,
                               engine::i18n::tr(key::commonCancel),
                               cancel_style)) {
        session.cancelling = true;
        session.job->cancel();
    }

    frame.focus().set_interactive(was_interactive);
    frame.focus().set_blocked(was_blocked);
}
} // namespace manotete::game::ui::script_export
