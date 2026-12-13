#include "manotete/game/ui/script_export.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <exception>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/export_result.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_export_layout.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/export.h"

namespace manotete::game::ui::script_export {
namespace {
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::widget_key;

namespace key = engine::i18n::key;

/** Restores the frame's interactivity when the scope exits, so a call that
    throws while the export dialog temporarily overrides the flag cannot leave
    every later frame non-interactive. */
struct interactivity_scope {
    engine::ui::frame_state &frame;
    bool restore;

    interactivity_scope(engine::ui::frame_state &target, bool value)
        : frame(target), restore(target.interactive) {
        frame.interactive = value;
    }

    ~interactivity_scope() { frame.interactive = restore; }

    interactivity_scope(const interactivity_scope &) = delete;
    interactivity_scope &operator=(const interactivity_scope &) = delete;
    interactivity_scope(interactivity_scope &&) = delete;
    interactivity_scope &operator=(interactivity_scope &&) = delete;
};

constexpr int resolution_count = 6;
constexpr int frame_rate_count = 3;

constexpr std::array<std::array<int, 2>, resolution_count> resolutions{
    {
        {640, 360},
        {854, 480},
        {1280, 720},
        {1920, 1080},
        {2560, 1440},
        {3840, 2160},
    },
};

constexpr std::array<int, frame_rate_count> frame_rates{{24, 30, 60}};
constexpr float settings_width = 600.0f;
constexpr float path_gap = 8.0f;
constexpr float path_text_inset = 10.0f;

/** Three control rows with one gap between each and above the footer. */
const float settings_height =
    dialog_content_top + row_gap + (3.0f * (engine::ui::row_height + row_gap)) +
    footer_gap + engine::ui::theme::modal_footer_height + dialog_padding +
    engine::ui::theme::stroke;

std::string sanitize_name(std::string_view name) {
    std::string out;

    out.reserve(name.size());

    std::ranges::transform(name, std::back_inserter(out), [](char character) {
        const bool bad =
            character == '/' || character == '\\' || character == ':' ||
            character == '*' || character == '?' || character == '"' ||
            character == '<' || character == '>' || character == '|' ||
            static_cast<unsigned char>(character) < 0x20u;

        return bad ? '_' : character;
    });

    return out.empty() ? std::string("video") : out;
}

std::string export_root(core::state &game) {
    const char *videos = SDL_GetUserFolder(SDL_FOLDER_VIDEOS);

    if (videos != nullptr && *videos != '\0') {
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

/** Holds the formatted labels because the dialog reads them on every frame. */
class option_label_cache {
  public:
    const option_labels &labels() {
        const std::string_view language = engine::i18n::language();

        if (cached_.language == language && !cached_.resolutions.empty()) {
            return cached_;
        }

        cached_.language = language;
        cached_.resolutions.clear();
        cached_.frame_rates.clear();
        cached_.resolutions.reserve(resolution_count);
        cached_.frame_rates.reserve(frame_rate_count);

        std::ranges::transform(
            resolutions, std::back_inserter(cached_.resolutions),
            [](const std::array<int, 2> &size) {
                return engine::i18n::format(key::videoExportSize, size.at(0),
                                            size.at(1));
            });

        std::ranges::transform(
            frame_rates, std::back_inserter(cached_.frame_rates),
            [](const int rate) {
                return engine::i18n::format(key::videoExportFpsLabel, rate);
            });

        return cached_;
    }

  private:
    option_labels cached_;
};

const option_labels &labels() {
    static option_label_cache instance;
    return instance.labels();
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
    chosen.width = resolutions.at(resolution_index).at(0);
    chosen.height = resolutions.at(resolution_index).at(1);
    chosen.frame_rate = frame_rates.at(frame_rate_index);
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

/** Draws one labeled dropdown row of the settings dialog; the widget takes the
    dialog's opacity, so a fading dialog dims it and ignores its input. */
void draw_choice_row(frame_state &frame, panel_block &block,
                     const row_boxes &row, std::string_view label_text,
                     const std::vector<std::string> &options,
                     engine::ui::widget_id id, dropdown_state &choice,
                     float opacity) {
    field_label(frame, row.label, label_text, opacity);

    if (options.empty()) {
        return;
    }

    const int shown =
        std::clamp(choice.selected, 0, static_cast<int>(options.size()) - 1);

    dropdown_state state{.open = choice.open, .selected = shown};

    dropdown_field(
        frame, id, row.control, options, state,
        [&choice](int picked) { choice.selected = picked; }, true, opacity);

    choice.open = state.open;
    block.cover(state.open, row.control, options.size());
}

void draw_path_row(frame_state &frame, core::state &game, const rect &control,
                   video_export_session &session, float opacity) {
    const std::string_view browse = engine::i18n::tr(key::videoExportBrowse);

    const float browse_width =
        std::max(96.0f, button_width(frame, browse, {.size = 16}));

    const rect browse_box{
        .x = control.x + control.w - browse_width,
        .y = control.y,
        .w = browse_width,
        .h = control.h,
    };

    const rect path_box{
        .x = control.x,
        .y = control.y,
        .w = control.w - browse_width - path_gap,
        .h = control.h,
    };

    const float radius = engine::ui::theme::input_radius;

    frame.draw->fill_rounded(path_box,
                             engine::ui::theme::input.scaled_alpha(opacity),
                             engine::ui::uniform_corners(radius));

    frame.draw->stroke(
        path_box, engine::ui::theme::border.scaled_alpha(opacity),
        engine::ui::uniform_corners(radius), engine::ui::theme::stroke);

    std::string shown;

    const engine::ui::text_style style = engine::ui::make_text_style(
        16, engine::ui::theme::secondary.scaled_alpha(opacity),
        engine::ui::text_align::Left, control.h);

    frame.text->elide(session.path, style,
                      path_box.w - (path_text_inset * 2.0f), shown,
                      engine::ui::elide_side::Start);

    frame.text->draw(*frame.draw, shown,
                     {
                         .x = path_box.x + path_text_inset,
                         .y = path_box.y,
                         .w = path_box.w - (path_text_inset * 2.0f),
                         .h = path_box.h,
                     },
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
    float top = content.y + row_gap;

    const row_boxes resolution_row = split_row(content, top);

    dropdown_state resolution{
        .open = session.resolution_open,
        .selected = session.resolution,
    };

    draw_choice_row(frame, block, resolution_row,
                    engine::i18n::tr(key::videoExportResolution),
                    labels().resolutions, widget_key("video-export-resolution"),
                    resolution, opacity);

    session.resolution_open = resolution.open;
    session.resolution = resolution.selected;

    top += engine::ui::row_height + row_gap;

    const row_boxes frame_rate_row = split_row(content, top);

    dropdown_state frame_rate{
        .open = session.frame_rate_open,
        .selected = session.frame_rate,
    };

    draw_choice_row(frame, block, frame_rate_row,
                    engine::i18n::tr(key::videoExportFrameRate),
                    labels().frame_rates, widget_key("video-export-fps"),
                    frame_rate, opacity);

    session.frame_rate_open = frame_rate.open;
    session.frame_rate = frame_rate.selected;

    top += engine::ui::row_height + row_gap;

    const row_boxes path_row = split_row(content, top);

    field_label(frame, path_row.label, engine::i18n::tr(key::videoExportPath),
                opacity);

    draw_path_row(frame, game, path_row.control, session, opacity);
}

/** Advances both fades every frame, even while the settings dialog is only
    fading out, so the overwrite prompt cannot outlive it. */
void advance_export_dialogs(video_export_session &session, frame_state &frame) {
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
}

/** The footer of the settings dialog; confirming asks first when the target
    file would be replaced. */
void draw_settings_footer(core::state &game, video_export_session &session,
                          frame_state &frame, const rect &content,
                          float opacity) {
    const rect footer{
        .x = content.x,
        .y = content.y + content.h - engine::ui::theme::modal_footer_height,
        .w = content.w,
        .h = engine::ui::theme::modal_footer_height,
    };

    const dialog_action action =
        dialog_footer(frame, footer,
                      {
                          .confirm = engine::i18n::tr(key::videoExportStart),
                          .cancel = engine::i18n::tr(key::commonCancel),
                      },
                      {
                          .confirm_primary = true,
                          .confirm_enabled = !session.path.empty(),
                          .opacity = opacity,
                      },
                      widget_key("export-dialog-confirm"),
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

/** Confirms replacing the file the export would overwrite. */
void draw_overwrite_prompt(core::state &game, video_export_session &session,
                           frame_state &frame) {
    if (!session.overwrite_pending && session.overwrite.current <= 0.0f) {
        return;
    }

    const bool prompt_interactive = session.overwrite_pending &&
                                    session.overwrite.settled() &&
                                    session.settings.settled();

    const std::string body = engine::i18n::format(key::videoExportOverwriteBody,
                                                  session.path.c_str());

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
    session.overwrite = {.current = 0.0f, .target = 0.0f, .speed = 8.0f};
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

    advance_export_dialogs(session, frame);

    if (session.settings.current <= 0.0f) {
        return;
    }

    const float opacity = std::min(session.settings.current, 1.0f);

    const bool prompt_shown =
        session.overwrite_pending || session.overwrite.current > 0.0f;

    const bool interactive = session.settings.settled() &&
                             session.settings.target > 0.0f && !prompt_shown;

    const rect panel{
        .x = (static_cast<float>(frame.dp_width) - settings_width) * 0.5f,
        .y = (static_cast<float>(frame.dp_height) - settings_height) * 0.5f,
        .w = settings_width,
        .h = settings_height,
    };

    engine::ui::modal_backdrop(frame, opacity);

    const rect content = dialog_panel(
        frame, panel, engine::i18n::tr(key::videoExportSettings), opacity);

    {
        interactivity_scope scope(frame, interactive);

        panel_block block(frame);

        draw_setting_rows(frame, game, session, block, content, opacity);
        draw_settings_footer(game, session, frame, content, opacity);
    }

    draw_overwrite_prompt(game, session, frame);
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
} // namespace manotete::game::ui::script_export
