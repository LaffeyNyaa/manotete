#include "mano/game/ui/script_export.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "mano/engine/core/log.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"
#include "mano/engine/platform/paths.h"
#include "mano/engine/ui/context.h"
#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/data/script.h"
#include "mano/game/ui/cards.h"
#include "mano/game/ui/error_report.h"
#include "mano/game/ui/export_result.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/screen.h"
#include "mano/game/ui/script_edit_document.h"
#include "mano/game/ui/state.h"
#include "mano/game/video/export.h"

namespace mano::game::ui::script_export {

namespace {

using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::widget_key;

namespace key = engine::i18n::key;

constexpr int resolution_count = 6;
constexpr int frame_rate_count = 3;

constexpr std::array<std::array<int, 2>, resolution_count> resolutions{{
    {640, 360},
    {854, 480},
    {1280, 720},
    {1920, 1080},
    {2560, 1440},
    {3840, 2160},
}};

constexpr std::array<int, frame_rate_count> frame_rates{{24, 30, 60}};
constexpr float settings_width = 600.0f;
constexpr float progress_width = 520.0f;
constexpr float footer_gap = 16.0f;
constexpr float path_gap = 8.0f;
constexpr float path_text_inset = 10.0f;

/** Three control rows with one gap between each and above the footer. */
constexpr float settings_height =
    dialog_content_top + row_gap + 3.0f * (engine::ui::row_height + row_gap) +
    footer_gap + engine::ui::theme::modal_footer_height + dialog_padding +
    engine::ui::theme::stroke;

/** The detail line and the bar with one gap between them and above the
    footer. */
constexpr float progress_height = dialog_content_top + row_gap * 2.0f +
                                  2.0f * engine::ui::row_height + footer_gap +
                                  engine::ui::theme::modal_footer_height +
                                  dialog_padding + engine::ui::theme::stroke;

/** The job caps its own progress just below one while the encoder still drains
    frames, so the shares below split the bar without ever moving it backwards.
 */
constexpr float rendering_complete = 0.99f;

constexpr float preparing_share = 0.08f;
constexpr float rendering_share = 0.86f;
constexpr float finishing_share = 0.06f;

std::string sanitize_name(std::string_view name) {
    std::string out;

    for (const char character : name) {
        const bool bad =
            character == '/' || character == '\\' || character == ':' ||
            character == '*' || character == '?' || character == '"' ||
            character == '<' || character == '>' || character == '|' ||
            static_cast<unsigned char>(character) < 0x20u;

        out.push_back(bad ? '_' : character);
    }

    return out.empty() ? std::string("video") : out;
}

std::string export_root(core::state &game) {
    const char *videos = SDL_GetUserFolder(SDL_FOLDER_VIDEOS);

    if (videos != nullptr && videos[0] != '\0') {
        return videos;
    }

    if (game.data != nullptr && !game.data->user_dir().empty()) {
        return game.data->user_dir();
    }

    return engine::platform::pref_directory();
}

std::string default_path(core::state &game) {
    const data::script_document *script = script_edit::current_script(game);

    const std::string name =
        script == nullptr ? std::string("video") : sanitize_name(script->name);

    return engine::platform::file::join(export_root(game), name + ".mp4");
}

/** The option labels depend only on the language, so a dialog drawn every frame
    formats them once per language instead of nine times per frame. The cached
    language view points into the embedded locale table, which outlives the
    dialog. */
struct option_labels {
    std::string_view language;
    std::vector<std::string> resolutions;
    std::vector<std::string> frame_rates;
};

const option_labels &labels() {
    static option_labels cached;
    const std::string_view language = engine::i18n::language();

    if (cached.language == language && !cached.resolutions.empty()) {
        return cached;
    }

    cached.language = language;
    cached.resolutions.clear();
    cached.frame_rates.clear();
    cached.resolutions.reserve(resolution_count);
    cached.frame_rates.reserve(frame_rate_count);

    for (const std::array<int, 2> &size : resolutions) {
        cached.resolutions.push_back(
            engine::i18n::format(key::videoExportSize, size[0], size[1]));
    }

    for (const int rate : frame_rates) {
        cached.frame_rates.push_back(
            engine::i18n::format(key::videoExportFpsLabel, rate));
    }

    return cached;
}

/** The detail line is constant for a whole job, so it is formatted once per
    chosen setting and language instead of on every frame of the export. */
const std::string &progress_detail(const video::export_job::settings &chosen) {
    static struct {
        std::string_view language;
        int width = 0;
        int height = 0;
        int frame_rate = 0;
        std::string text;
    } cached;

    const std::string_view language = engine::i18n::language();

    if (cached.width == chosen.width && cached.height == chosen.height &&
        cached.frame_rate == chosen.frame_rate && cached.language == language) {
        return cached.text;
    }

    cached.language = language;
    cached.width = chosen.width;
    cached.height = chosen.height;
    cached.frame_rate = chosen.frame_rate;

    const std::string size =
        engine::i18n::format(key::videoExportSize, chosen.width, chosen.height);

    cached.text = engine::i18n::format(key::videoExportInfo, size.c_str(),
                                       chosen.frame_rate);

    return cached.text;
}

/** Dims the screen behind a dialog that may still be fading; the engine
    backdrop has one fixed opacity, so the dialog's own fade scales the dim. */
void dim_backdrop(frame_state &frame, float opacity) {
    frame.draw->fill(frame.viewport,
                     engine::ui::theme::dim.scaled_alpha(opacity));
}

/** Draws the value a dropdown currently shows without any input, so a fading
    dialog can dim it: the live dropdown_button takes no opacity. */
void faded_value_box(frame_state &frame, const rect &box,
                     std::string_view value, float opacity) {
    const engine::ui::corners radius{engine::ui::theme::control_radius};

    frame.draw->fill_rounded(
        box, engine::ui::theme::control.scaled_alpha(opacity), radius);

    frame.draw->stroke(box, engine::ui::theme::border.scaled_alpha(opacity),
                       radius, engine::ui::theme::stroke);

    label(frame,
          box.inset(engine::ui::theme::stroke, 0.0f, engine::ui::theme::stroke,
                    0.0f),
          value, 18, engine::ui::theme::body_text.scaled_alpha(opacity),
          engine::ui::text_align::Center);

    label(frame, {box.right() - 40.0f, box.y, 30.0f, box.h}, "\xE2\x96\xBC", 18,

          engine::ui::theme::secondary.scaled_alpha(opacity),
          engine::ui::text_align::Center);
}

/** Whether the chosen target already exists on disk; a content URI only
    resolves through the Android picker, so it is never probed as a path. */
bool target_exists(const std::string &path) {
    return !engine::platform::file::is_content_uri(path) &&
           engine::platform::file::exists(path);
}

/** Fades the settings dialog out without touching a running job. */
void dismiss_settings(video_export_session &session) {
    session.settings.target = 0.0f;
    session.resolution_open = false;
    session.frame_rate_open = false;
    session.overwrite_pending = false;
}

/** Starts the job and cross-fades the settings dialog out against the progress
    dialog, which then blocks the editor until it fades out again. */
void start_export(core::state &game, video_export_session &session) {
    const std::size_t resolution_index = static_cast<std::size_t>(
        std::clamp(session.resolution, 0, resolution_count - 1));

    const std::size_t frame_rate_index = static_cast<std::size_t>(
        std::clamp(session.frame_rate, 0, frame_rate_count - 1));

    video::export_job::settings chosen;
    chosen.path = session.path;
    chosen.width = resolutions[resolution_index][0];
    chosen.height = resolutions[resolution_index][1];
    chosen.frame_rate = frame_rates[frame_rate_index];
    dismiss_settings(session);
    session.progress.current = 0.0f;
    session.progress.target = 1.0f;
    session.shown = 0.0f;
    session.cancelling = false;
    session.progress_title.clear();
    session.job = std::make_shared<video::export_job>();

    try {
        session.job->start(game, chosen);
    } catch (const std::exception &error) {
        session.job.reset();
        session.progress.target = 0.0f;

        engine::core::log_error(key::logUnexpectedError, error.what());
        engine::core::log_error(key::logVideoExportFailed, chosen.path.c_str());

        show_error(game, std::string(engine::i18n::tr(key::videoExportFailed)),
                   std::string(engine::i18n::tr(key::videoExportFailed)));
    }
}

/** Draws one labeled dropdown row of the settings dialog; while the dialog is
    still fading it shows the plain value, because the live dropdown button
    cannot take the dialog's opacity. */
void draw_choice_row(frame_state &frame, panel_block &block,
                     const row_boxes &row, std::string_view label_text,
                     const std::vector<std::string> &options, int &selected,
                     bool &open, engine::ui::widget_id id, float opacity,
                     bool settled) {
    field_label(frame, row.label, label_text, opacity);

    if (options.empty()) {
        return;
    }

    const int shown =
        std::clamp(selected, 0, static_cast<int>(options.size()) - 1);

    if (!settled) {
        faded_value_box(frame, row.control,
                        options[static_cast<std::size_t>(shown)], opacity);

        return;
    }

    dropdown_state state{open, shown};

    dropdown_field(frame, id, row.control, options, state,
                   [&selected](int picked) { selected = picked; });

    open = state.open;
    block.cover(open, row.control, options.size());
}

void draw_path_row(frame_state &frame, core::state &game, const rect &control,
                   video_export_session &session, float opacity) {
    const std::string_view browse = engine::i18n::tr(key::videoExportBrowse);

    const float browse_width = std::max(96.0f, button_width(frame, browse, 16));

    const rect browse_box{control.x + control.w - browse_width, control.y,
                          browse_width, control.h};

    const rect path_box{control.x, control.y,
                        control.w - browse_width - path_gap, control.h};

    const float radius = engine::ui::theme::input_radius;

    frame.draw->fill_rounded(path_box,
                             engine::ui::theme::input.scaled_alpha(opacity),
                             engine::ui::corners{radius});

    frame.draw->stroke(path_box,
                       engine::ui::theme::border.scaled_alpha(opacity),
                       engine::ui::corners{radius}, engine::ui::theme::stroke);

    std::string shown;

    const engine::ui::text_style style = engine::ui::make_text_style(
        16, engine::ui::theme::secondary.scaled_alpha(opacity),
        engine::ui::text_align::Left, control.h);

    frame.text->elide(session.path, style, path_box.w - path_text_inset * 2.0f,
                      shown, engine::ui::elide_side::Start);

    frame.text->draw(*frame.draw, shown,

                     {path_box.x + path_text_inset, path_box.y,
                      path_box.w - path_text_inset * 2.0f, path_box.h},

                     style);

    engine::ui::button_style button_look;
    button_look.alpha = opacity;

    if (engine::ui::button(frame, widget_key("video-export-browse"), browse_box,
                           browse, button_look)) {
        core::open_save_dialog(game, core::dialog_kind::VideoExport,
                               key::videoExportFilter, "mp4", session.path);
    }
}

/** Draws the resolution, frame rate and path rows into `content`. */
void draw_setting_rows(frame_state &frame, core::state &game,
                       video_export_session &session, panel_block &block,
                       const rect &content, float opacity) {
    const bool settled = session.settings.settled();
    float top = content.y + row_gap;

    const row_boxes resolution_row = split_row(content, top);

    draw_choice_row(frame, block, resolution_row,
                    engine::i18n::tr(key::videoExportResolution),
                    labels().resolutions, session.resolution,
                    session.resolution_open,
                    widget_key("video-export-resolution"), opacity, settled);

    top += engine::ui::row_height + row_gap;

    const row_boxes frame_rate_row = split_row(content, top);

    draw_choice_row(frame, block, frame_rate_row,
                    engine::i18n::tr(key::videoExportFrameRate),
                    labels().frame_rates, session.frame_rate,
                    session.frame_rate_open, widget_key("video-export-fps"),
                    opacity, settled);

    top += engine::ui::row_height + row_gap;

    const row_boxes path_row = split_row(content, top);

    field_label(frame, path_row.label, engine::i18n::tr(key::videoExportPath),
                opacity);

    draw_path_row(frame, game, path_row.control, session, opacity);
}

} // namespace

void open_settings(core::state &game) {
    if (game.script_view == nullptr || !video::export_job::supported()) {
        return;
    }

    script_state &state = *game.script_view;
    video_export_session &session = state.video_export;

    if (state.preview_active || session.job != nullptr ||
        session.settings_open || settings_open(game)) {
        return;
    }

    if (session.path.empty()) {
        session.path = default_path(game);
    }

    session.resolution =
        std::clamp(session.resolution, 0, resolution_count - 1);

    session.frame_rate =
        std::clamp(session.frame_rate, 0, frame_rate_count - 1);

    session.resolution_open = false;
    session.frame_rate_open = false;
    session.cancelling = false;
    session.overwrite_pending = false;
    session.overwrite = {0.0f, 0.0f, 8.0f};
    session.settings.current = 0.0f;
    session.settings.target = 1.0f;
    session.settings_open = true;
}

void close_settings(core::state &game) {
    if (game.script_view == nullptr) {
        return;
    }

    video_export_session &session = game.script_view->video_export;

    if (session.overwrite_pending) {
        session.overwrite_pending = false;
        return;
    }

    dismiss_settings(session);
}

bool settings_open(const core::state &game) {
    if (game.script_view == nullptr) {
        return false;
    }

    const fade &value = game.script_view->video_export.settings;

    return value.current > 0.0f || value.target > 0.0f;
}

void draw_settings(core::state &game) {
    if (game.script_view == nullptr) {
        return;
    }

    video_export_session &session = game.script_view->video_export;
    frame_state &frame = game.ui->frame();

    if (!session.settings_open) {
        session.settings.target = 0.0f;
    }

    session.overwrite.target = session.overwrite_pending ? 1.0f : 0.0f;
    advance_fade(frame, session.settings);
    advance_fade(frame, session.overwrite);

    if (session.settings_open && session.settings.target <= 0.0f &&
        session.settings.settled()) {
        session.settings_open = false;
    }

    if (session.settings.current <= 0.0f) {
        return;
    }

    const float opacity = std::min(session.settings.current, 1.0f);

    const bool prompt_shown =
        session.overwrite_pending || session.overwrite.current > 0.0f;

    const bool interactive = session.settings.settled() &&
                             session.settings.target > 0.0f && !prompt_shown;

    const rect panel{
        (static_cast<float>(frame.dp_width) - settings_width) * 0.5f,
        (static_cast<float>(frame.dp_height) - settings_height) * 0.5f,
        settings_width, settings_height};

    dim_backdrop(frame, opacity);

    const rect content = dialog_panel(
        frame, panel, engine::i18n::tr(key::videoExportSettings), opacity);

    const bool was_interactive = frame.interactive;
    frame.interactive = interactive;

    {
        panel_block block(frame);

        draw_setting_rows(frame, game, session, block, content, opacity);

        const rect footer{content.x,
                          content.y + content.h -
                              engine::ui::theme::modal_footer_height,
                          content.w, engine::ui::theme::modal_footer_height};

        const dialog_action action = dialog_footer(
            frame, footer, engine::i18n::tr(key::videoExportStart),
            engine::i18n::tr(key::commonCancel), true, !session.path.empty(),
            opacity, widget_key("export-dialog-confirm"),
            widget_key("export-dialog-cancel"));

        if (action == dialog_action::Confirm) {
            if (target_exists(session.path)) {
                session.resolution_open = session.frame_rate_open = false;
                session.overwrite_pending = true;
            } else {
                start_export(game, session);
            }
        } else if (action == dialog_action::Cancel) {
            dismiss_settings(session);
        }
    }

    frame.interactive = was_interactive;

    if (session.overwrite_pending || session.overwrite.current > 0.0f) {
        const bool prompt_interactive = session.overwrite_pending &&
                                        session.overwrite.settled() &&
                                        session.settings.settled();

        const std::string body = engine::i18n::format(
            key::videoExportOverwriteBody, session.path.c_str());

        const card_dialog_action choice = draw_package_modal(
            frame, session.overwrite.current, prompt_interactive,
            engine::i18n::tr(key::videoExportOverwriteTitle), body,
            engine::i18n::tr(key::dialogOverwriteTitle), true);

        if (choice == card_dialog_action::Confirm) {
            session.overwrite_pending = false;
            start_export(game, session);
        } else if (choice == card_dialog_action::Cancel) {
            session.overwrite_pending = false;
        }
    }
}

namespace {

/** The bar of the progress dialog redrawn with its fade; the engine progress
    bar takes no opacity, so its look is repeated here around the same boxes. */
void faded_progress_bar(frame_state &frame, const rect &box, float fraction,
                        float opacity) {
    const engine::ui::corners radius{box.h * 0.5f};

    frame.draw->fill_rounded(
        box, engine::ui::theme::input.scaled_alpha(opacity), radius);

    frame.draw->stroke(box, engine::ui::theme::border.scaled_alpha(opacity),
                       radius, engine::ui::theme::stroke);

    const float amount = std::clamp(fraction, 0.0f, 1.0f);

    if (amount > 0.0f) {
        frame.draw->fill_gradient(
            {box.x, box.y, std::max(radius.top_left, box.w * amount), box.h},

            engine::ui::theme::accent_gradient_top.scaled_alpha(opacity),
            engine::ui::theme::accent_gradient_bottom.scaled_alpha(opacity),
            radius);
    }

    char percent[16] = {};

    SDL_snprintf(percent, sizeof(percent),
                 engine::i18n::tr(key::videoExportPercent).data(),
                 static_cast<int>(std::lround(amount * 100.0f)));

    const engine::ui::text_style style = engine::ui::make_text_style(
        14, engine::ui::theme::body_text.scaled_alpha(opacity),
        engine::ui::text_align::Center,
        box.h - engine::ui::theme::stroke * 2.0f);

    frame.text->draw(*frame.draw, percent, box.inset(engine::ui::theme::stroke),
                     style);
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
        // The encoder reports completion before the finishing share advanced to
        // its end, so a successful job still fills the bar completely.
        session.shown = 1.0f;
    }

    if (session.progress.current <= 0.0f) {
        return;
    }

    const float opacity = std::min(session.progress.current, 1.0f);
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

    const rect panel{
        (static_cast<float>(frame.dp_width) - progress_width) * 0.5f,
        (static_cast<float>(frame.dp_height) - progress_height) * 0.5f,
        progress_width, progress_height};

    dim_backdrop(frame, opacity);

    const rect content =
        dialog_panel(frame, panel, session.progress_title, opacity);

    const video::export_job::settings &chosen = session.job->chosen();

    const engine::ui::text_style style = engine::ui::make_text_style(
        16, engine::ui::theme::secondary.scaled_alpha(opacity),
        engine::ui::text_align::Left, engine::ui::row_height);

    const rect detail_box{content.x, content.y + row_gap, content.w,
                          engine::ui::row_height};

    frame.text->draw(*frame.draw, progress_detail(chosen), detail_box, style);

    const rect progress_box{content.x, detail_box.bottom() + row_gap, content.w,
                            engine::ui::row_height};

    faded_progress_bar(frame, progress_box, session.shown, opacity);

    const rect footer{content.x,
                      content.y + content.h -
                          engine::ui::theme::modal_footer_height,
                      content.w, engine::ui::theme::modal_footer_height};

    constexpr float cancel_gap = 8.0f;
    const float cancel_width = (footer.w - cancel_gap) * 0.5f;

    const rect cancel_box{footer.x + cancel_width + cancel_gap, footer.y,
                          cancel_width, footer.h};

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

void update(core::state &game) {
    if (game.script_view == nullptr) {
        return;
    }

    script_state &state = *game.script_view;
    video_export_session &session = state.video_export;

    if (session.job == nullptr) {
        return;
    }

    if (game.current_screen != core::screen::ScriptEdit) {
        session.job->cancel();
    }

    const video::export_phase phase = session.job->update(game);

    if (phase == video::export_phase::Preparing ||
        phase == video::export_phase::Rendering ||
        phase == video::export_phase::Finishing) {
        return;
    }

    session.progress.target = 0.0f;

    if (!session.progress.settled()) {
        return;
    }

    report_result(game);
    session.job.reset();
    session.cancelling = false;
    session.progress_title.clear();
}

} // namespace mano::game::ui::script_export
