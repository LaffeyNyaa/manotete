#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/progress_draw.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/label_cache.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_export.h"
#include "manotete/game/ui/script_export_layout.h"
#include "manotete/game/ui/script_work_host.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/export_job.h"

namespace manotete::game::ui::script_export {
namespace {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_key;

namespace key = engine::i18n::key;

/// The detail line and the bar with one gap between them and above the
/// footer.
constexpr float progress_height = dialog_content_top + (row_gap * 2.0F) +
                                  (2.0F * engine::ui::row_height) + footer_gap +
                                  engine::ui::theme::modal_footer_height +
                                  dialog_padding + engine::ui::theme::stroke;

/// The detail line is constant for a whole job, so it is formatted once per
/// chosen setting and language instead of on every frame of the export.
struct export_detail_cache {
    static export_detail_cache &instance() {
        static export_detail_cache cache;
        return cache;
    }

    const std::string &text(const video::export_job::settings &chosen) {
        std::uint64_t key =
            label_key_text(label_key_seed(), engine::i18n::locale::language());

        key = label_key_value(key, static_cast<std::uint64_t>(chosen.width));
        key = label_key_value(key, static_cast<std::uint64_t>(chosen.height));

        key =
            label_key_value(key, static_cast<std::uint64_t>(chosen.frame_rate));

        if (!cache.matches(key)) {
            const std::string size = engine::i18n::format(
                key::videoExportSize, chosen.width, chosen.height);

            cache.store(key, engine::i18n::format(key::videoExportInfo, size,
                                                  chosen.frame_rate));
        }

        return cache.text();
    }

    label_cache cache;
};

const std::string &progress_detail(const video::export_job::settings &chosen) {
    return export_detail_cache::instance().text(chosen);
}

/// How far the export has filled the bar and how visible the bar is; one struct
/// so the two floats cannot trade places.
struct bar_fade {
    float fraction = 0.0F;
    float opacity = 0.0F;
};

/// The bar of the progress dialog with its fade; the engine bar owns the track,
/// fill and label, so this binds the dialog's look to it and hands over the
/// localized percentage the export dialog shows.
struct progress_state;

struct script_export_progress_local {
    static void faded_progress_bar(frame &frame, const rect &box,
                                   const bar_fade &fade);

    static progress_state sync_progress(video_export_session &session,
                                        frame &frame);

    static void sync_progress_title(video_export_session &session,
                                    video::export_phase phase, bool terminal);

    static void draw_progress_cancel(frame &frame,
                                     video_export_session &session,
                                     const rect &footer, float opacity,
                                     bool terminal);
};

void script_export_progress_local::faded_progress_bar(frame &frame,
                                                      const rect &box,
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

/// The phase the job reports and whether it is one the dialog lingers on before
/// it fades out.
struct progress_state {
    video::export_phase phase;
    bool terminal;
};

/// Advances the dialog's fade and the bar's monotonic fraction; the encoder
/// reports completion before the finishing share advanced to its end, so a
/// successful job still fills the bar completely.
/// @param session Session owning the connection and its peer state.
/// @param frame Current UI frame whose surface draws the widgets.
progress_state
script_export_progress_local::sync_progress(video_export_session &session,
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

/// Keeps one title for the whole fade out of a terminal state, so a finished
/// job does not rename itself while it fades.
/// @param session Session owning the connection and its peer state.
/// @param phase Borrowed video::export_phase supplied by the caller.
/// @param terminal True to enable terminal; false to leave it off.
void script_export_progress_local::sync_progress_title(
    video_export_session &session, video::export_phase phase, bool terminal) {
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
/// @param terminal True to enable terminal; false to leave it off.
void script_export_progress_local::draw_progress_cancel(
    frame &frame, video_export_session &session, const rect &footer,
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
        script_export_progress_local::sync_progress(session, frame);

    if (!session.progress.visible()) {
        return;
    }

    const float opacity = session.progress.alpha();

    script_export_progress_local::sync_progress_title(session, current.phase,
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
                                 progress_detail(chosen), detail_box, style);

    const rect progress_box{
        .x = content.x,
        .y = detail_box.bottom() + row_gap,
        .w = content.w,
        .h = engine::ui::row_height,
    };

    script_export_progress_local::faded_progress_bar(
        frame, progress_box, {.fraction = session.shown, .opacity = opacity});

    const rect footer{
        .x = content.x,
        .y = content.y + content.h - engine::ui::theme::modal_footer_height,
        .w = content.w,
        .h = engine::ui::theme::modal_footer_height,
    };

    script_export_progress_local::draw_progress_cancel(
        frame, session, footer, opacity, current.terminal);
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_export {
} // namespace manotete::game::ui::script_export
