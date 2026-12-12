#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <string_view>

#include <SDL3/SDL.h>

#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/progress_draw.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_export.h"
#include "manotete/game/ui/script_export_layout.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/export.h"

namespace manotete::game::ui::script_export {
namespace {
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::widget_key;

namespace key = engine::i18n::key;

/** The detail line and the bar with one gap between them and above the
    footer. */
const float progress_height = dialog_content_top + row_gap * 2.0f +
                              2.0f * engine::ui::row_height + footer_gap +
                              engine::ui::theme::modal_footer_height +
                              dialog_padding + engine::ui::theme::stroke;

/** The detail line is constant for a whole job, so it is formatted once per
    chosen setting and language instead of on every frame of the export. */
class export_detail_cache {
  public:
    const std::string &text(const video::export_job::settings &chosen) {
        const std::string_view language = engine::i18n::language();

        if (cached_.width == chosen.width && cached_.height == chosen.height &&
            cached_.frame_rate == chosen.frame_rate &&
            cached_.language == language) {
            return cached_.text;
        }

        cached_.language = language;
        cached_.width = chosen.width;
        cached_.height = chosen.height;
        cached_.frame_rate = chosen.frame_rate;

        const std::string size = engine::i18n::format(
            key::videoExportSize, chosen.width, chosen.height);

        cached_.text = engine::i18n::format(key::videoExportInfo, size.c_str(),
                                            chosen.frame_rate);

        return cached_.text;
    }

  private:
    struct entry {
        std::string_view language;
        int width = 0;
        int height = 0;
        int frame_rate = 0;
        std::string text;
    } cached_;
};

const std::string &progress_detail(const video::export_job::settings &chosen) {
    static export_detail_cache instance;
    return instance.text(chosen);
}

/** How far the export has filled the bar and how visible the bar is; one struct
    so the two floats cannot trade places. */
struct bar_fade {
    float fraction = 0.0f;
    float opacity = 0.0f;
};

/** The bar of the progress dialog with its fade; the engine bar owns the track,
    fill and label, so this binds the dialog's look to it and hands over the
    localized percentage the export dialog shows. */
void faded_progress_bar(frame_state &frame, const rect &box,
                        const bar_fade &fade) {
    const float amount = std::clamp(fade.fraction, 0.0f, 1.0f);

    const std::string format{engine::i18n::tr(key::videoExportPercent)};

    std::array<char, 16> percent{};

    SDL_snprintf(percent.data(), percent.size(), format.c_str(),
                 static_cast<int>(std::lround(amount * 100.0f)));

    engine::ui::widget_detail::progress_bar_style style;
    style.radius = engine::ui::uniform_corners(box.h * 0.5f);
    style.track = engine::ui::theme::input;
    style.border = engine::ui::theme::border;
    style.fill_top = engine::ui::theme::accent_gradient_top;
    style.fill_bottom = engine::ui::theme::accent_gradient_bottom;
    style.text = engine::ui::theme::body_text;
    style.label_inset = engine::ui::theme::stroke;
    style.fill_floor = style.radius.top_left;
    style.opacity = fade.opacity;
    style.percent_text = percent.data();

    engine::ui::widget_detail::draw_progress_bar(*frame.draw, *frame.text, box,
                                                 amount, style);
}

/** How much of the whole job each phase owns; preparation reports its own
    fraction, so the bar moves from the start and each phase hands over to the
    next without moving backwards. */
float overall_progress(const video::export_job &job) {
    switch (job.phase()) {
    case video::export_phase::Preparing:
        return preparing_share * std::clamp(job.audio_progress(), 0.0f, 1.0f);
    case video::export_phase::Rendering:
        return preparing_share +
               rendering_share *
                   std::clamp(job.progress() / rendering_complete, 0.0f, 1.0f);
    case video::export_phase::Finishing:
        return preparing_share + rendering_share +
               finishing_share *
                   std::clamp((job.progress() - rendering_complete) /
                                  (1.0f - rendering_complete),
                              0.0f, 1.0f);
    case video::export_phase::Done:
        return 1.0f;
    default:
        return 0.0f;
    }
}

/** The phase the job reports and whether it is one the dialog lingers on before
    it fades out. */
struct progress_state {
    video::export_phase phase;
    bool terminal;
};

/** Advances the dialog's fade and the bar's monotonic fraction; the encoder
    reports completion before the finishing share advanced to its end, so a
    successful job still fills the bar completely. */
progress_state sync_progress(video_export_session &session,
                             frame_state &frame) {
    const video::export_phase phase = session.job->phase();

    const bool terminal = phase == video::export_phase::Idle ||
                          phase == video::export_phase::Done ||
                          phase == video::export_phase::Failed ||
                          phase == video::export_phase::Cancelled;

    session.progress.target = terminal ? 0.0f : 1.0f;
    advance_fade(frame, session.progress);

    if (!terminal) {
        session.shown = std::max(session.shown, overall_progress(*session.job));
    } else if (phase == video::export_phase::Done) {
        session.shown = 1.0f;
    }

    return {.phase = phase, .terminal = terminal};
}

/** Keeps one title for the whole fade out of a terminal state, so a finished
    job does not rename itself while it fades. */
void sync_progress_title(video_export_session &session,
                         video::export_phase phase, bool terminal) {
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

/** The cancel button and the input gate: the editor stays blocked until the job
    ends, and the button only reacts on a settled frame. */
void draw_progress_cancel(frame_state &frame, video_export_session &session,
                          const rect &footer, float opacity, bool terminal) {
    const float cancel_gap = 8.0f;
    const float cancel_width = (footer.w - cancel_gap) * 0.5f;

    const rect cancel_box{.x = footer.x + cancel_width + cancel_gap,
                          .y = footer.y,
                          .w = cancel_width,
                          .h = footer.h};

    engine::ui::button_style cancel_style;

    cancel_style.alpha = opacity;
    cancel_style.disabled = session.cancelling;

    const bool was_interactive = frame.interactive;
    const bool was_blocked = frame.blocked;

    frame.interactive = !terminal && session.progress.settled();
    frame.blocked = false;

    if (engine::ui::button(frame, widget_key("video-export-cancel"), cancel_box,
                           engine::i18n::tr(key::commonCancel), cancel_style)) {
        session.cancelling = true;
        session.job->cancel();
    }

    frame.interactive = was_interactive;
    frame.blocked = was_blocked;
}
} // namespace

void draw_progress(core::state &game) {
    if (game.script_view == nullptr) {
        return;
    }

    video_export_session &session = game.script_view->video_export;

    if (session.job == nullptr) {
        return;
    }

    frame_state &frame = game.ui->frame();
    const progress_state current = sync_progress(session, frame);

    if (session.progress.current <= 0.0f) {
        return;
    }

    const float opacity = std::min(session.progress.current, 1.0f);

    sync_progress_title(session, current.phase, current.terminal);

    const rect panel{
        .x = (static_cast<float>(frame.dp_width) - progress_width) * 0.5f,
        .y = (static_cast<float>(frame.dp_height) - progress_height) * 0.5f,
        .w = progress_width,
        .h = progress_height};

    engine::ui::modal_backdrop(frame, opacity);

    const rect content =
        dialog_panel(frame, panel, session.progress_title, opacity);

    const video::export_job::settings &chosen = session.job->chosen();

    const engine::ui::text_style style = engine::ui::make_text_style(
        16, engine::ui::theme::secondary.scaled_alpha(opacity),
        engine::ui::text_align::Left, engine::ui::row_height);

    const rect detail_box{.x = content.x,
                          .y = content.y + row_gap,
                          .w = content.w,
                          .h = engine::ui::row_height};

    frame.text->draw(*frame.draw, progress_detail(chosen), detail_box, style);

    const rect progress_box{.x = content.x,
                            .y = detail_box.bottom() + row_gap,
                            .w = content.w,
                            .h = engine::ui::row_height};

    faded_progress_bar(frame, progress_box,
                       {.fraction = session.shown, .opacity = opacity});

    const rect footer{.x = content.x,
                      .y = content.y + content.h -
                           engine::ui::theme::modal_footer_height,
                      .w = content.w,
                      .h = engine::ui::theme::modal_footer_height};

    draw_progress_cancel(frame, session, footer, opacity, current.terminal);
}
} // namespace manotete::game::ui::script_export
