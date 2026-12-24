#include "manotete/game/ui/script_export.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iterator>
#include <memory>
#include <ranges>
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
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/dialog_window.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/export_result.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/interactivity_scope.h"
#include "manotete/game/ui/label_cache.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_export_layout.h"
#include "manotete/game/ui/script_work_host.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/export_job.h"

namespace manotete::game::ui::script_export {
namespace {
struct script_export_local {
    static std::string export_root(core::game &game);
    static std::string default_path(core::game &game);

    static void start_export(core::game &game,
                             video_export_session &video_session);

    static void draw_settings_footer(core::game &game,
                                     video_export_session &session,
                                     frame &frame, const rect &content,
                                     float opacity);

    static void draw_overwrite_prompt(core::game &game,
                                      video_export_session &video_session,
                                      frame &frame);

    static void dismiss_settings(video_export_session &session);

    static void draw_choice_row(frame &frame, panel_block &block,
                                const row_boxes &row,
                                std::string_view label_text,
                                const std::vector<std::string> &options,
                                engine::ui::widget_id id,
                                dropdown_state &choice, float opacity);

    static void draw_path_row(frame &frame, core::game &game,
                              const rect &control,
                              video_export_session &session, float opacity);

    static void draw_setting_rows(frame &frame, core::game &game,
                                  video_export_session &session,
                                  panel_block &block, const rect &content,
                                  float opacity);

    static void advance_export_dialogs(video_export_session &session,
                                       frame &frame);
};
} // namespace
} // namespace manotete::game::ui::script_export

namespace manotete::game::ui::script_export {
namespace {
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::widget_key;

namespace key = engine::i18n::key;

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
constexpr float settings_width = 600.0F;
constexpr float path_gap = 8.0F;
constexpr float path_text_inset = 10.0F;

/// Three control rows with one gap between each and above the footer.
constexpr float settings_height =
    dialog_content_top + row_gap + (3.0F * (engine::ui::row_height + row_gap)) +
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
            static_cast<unsigned char>(character) < 0x20U;

        return bad ? '_' : character;
    });

    return out.empty() ? std::string("video") : out;
}

std::string script_export_local::export_root(core::game &game) {
    const char *videos = SDL_GetUserFolder(SDL_FOLDER_VIDEOS);

    if (videos != nullptr && !std::string_view{videos}.empty()) {
        return videos;
    }

    if (game.data() != nullptr && !game.data()->user_dir().empty()) {
        return game.data()->user_dir();
    }

    return engine::platform::paths::pref_directory();
}

std::string script_export_local::default_path(core::game &game) {
    const data::script_document *script = game.script_ui().current_script();

    const std::string name =
        script == nullptr ? std::string("video") : sanitize_name(script->name);

    return engine::platform::file::join({
        .directory = script_export_local::export_root(game),
        .name = name + ".mp4",
    });
}

/// Holds the formatted labels because the dialog reads them on every frame.
struct option_label_cache {
    struct option_labels {
        std::uint64_t key = 0;
        std::vector<std::string> resolutions;
        std::vector<std::string> frame_rates;
    };

    static option_label_cache &instance() {
        static option_label_cache cache;
        return cache;
    }

    const option_labels &labels() {
        const std::uint64_t key =
            label_key_text(label_key_seed(), engine::i18n::locale::language());

        if (key == cached.key && !cached.resolutions.empty()) {
            return cached;
        }

        cached.key = key;
        cached.resolutions.clear();
        cached.frame_rates.clear();
        cached.resolutions.reserve(resolution_count);
        cached.frame_rates.reserve(frame_rate_count);

        std::ranges::transform(
            resolutions, std::back_inserter(cached.resolutions),
            [](const std::array<int, 2> &size) {
                return engine::i18n::format(key::videoExportSize, size.at(0),
                                            size.at(1));
            });

        std::ranges::transform(
            frame_rates, std::back_inserter(cached.frame_rates),
            [](const int rate) {
                return engine::i18n::format(key::videoExportFpsLabel, rate);
            });

        return cached;
    }

    option_labels cached;
};

const option_label_cache::option_labels &labels() {
    return option_label_cache::instance().labels();
}

/// Whether the chosen target already exists on disk; a content URI only
/// resolves through the Android picker, so it is never probed as a path.
/// @param path Game-form path using forward slashes.
/// @return True when the operation succeeded; false on refusal or failure.
/// @throws std::bad_alloc or std::exception when allocating or when file, JSON
/// or engine operations
///         fail.
bool target_exists(const std::string &path) {
    return !engine::platform::file::file_io::is_content_uri(path) &&
           engine::platform::file::file_io::exists(path);
}

/// Fades the settings dialog out without touching a running job.
/// @param session Session owning the connection and its peer state.
void script_export_local::dismiss_settings(video_export_session &session) {
    session.settings.sync(false);
    session.resolution_open = false;
    session.frame_rate_open = false;
    session.overwrite_pending = false;
}

/// Starts the job and cross-fades the settings dialog out against the progress
/// dialog, which then blocks the editor until it fades out again.
/// @param game Game services supplying state, settings and engine handles.
/// @param session Session owning the connection and its peer state.
/// @throws std::bad_alloc when allocating, formatting or logging.
void script_export_local::start_export(core::game &game,
                                       video_export_session &session) {
    const std::size_t resolution_index = static_cast<std::size_t>(
        std::clamp(session.resolution, 0, resolution_count - 1));

    const std::size_t frame_rate_index = static_cast<std::size_t>(
        std::clamp(session.frame_rate, 0, frame_rate_count - 1));

    video::export_job::settings chosen;
    chosen.path = session.path;
    chosen.width = resolutions.at(resolution_index).at(0);
    chosen.height = resolutions.at(resolution_index).at(1);
    chosen.frame_rate = frame_rates.at(frame_rate_index);
    script_export_local::dismiss_settings(session);
    session.progress.reset();
    session.progress.sync(true);
    session.shown = 0.0F;
    session.cancelling = false;
    session.progress_title.clear();
    session.job = std::make_shared<video::export_job>();

    try {
        session.job->start(game, chosen);
    } catch (const std::exception &error) {
        session.job.reset();
        session.progress.sync(false);

        engine::core::log_error(key::logUnexpectedError, error.what());
        engine::core::log_error(key::logVideoExportFailed, chosen.path);

        game.screens_ui().show_error(
            std::string(engine::i18n::tr(key::videoExportFailed)),
            std::string(engine::i18n::tr(key::videoExportFailed)));
    }
}

/// Draws one labeled dropdown row of the settings dialog; the widget takes the
/// dialog's opacity, so a fading dialog dims it and ignores its input.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param block Panel block accumulating the drawn rows.
/// @param row Row rectangle in logical pixels.
/// @param label_text Borrowed UTF-8 text; must outlive the call.
/// @param options Read-only std::vector<std::string> borrowed for the call.
/// @param id Widget identifier carrying pressed state across frames.
/// @param choice Borrowed dropdown_state supplied by the caller.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void script_export_local::draw_choice_row(
    frame &frame, panel_block &block, const row_boxes &row,
    std::string_view label_text, const std::vector<std::string> &options,
    engine::ui::widget_id id, dropdown_state &choice, float opacity) {
    screen_helpers::field_label(frame, row.label, label_text, opacity);

    if (options.empty()) {
        return;
    }

    const std::size_t shown =
        std::min(choice.selected.value_or(0), options.size() - 1);

    dropdown_state state{.open = choice.open, .selected = shown};

    form_helpers::dropdown_field(
        frame, id, row.control, options, state,
        [&choice](int picked) {
            choice.selected = static_cast<std::size_t>(picked);
        },
        true, opacity);

    choice.open = state.open;
    block.cover(state.open, row.control, options.size());
}

void script_export_local::draw_path_row(frame &frame, core::game &game,
                                        const rect &control,
                                        video_export_session &session,
                                        float opacity) {
    const std::string_view browse = engine::i18n::tr(key::videoExportBrowse);

    const float browse_width =
        std::max(96.0F, button_width(frame, browse, {.size = 16}));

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

    frame.surfaces().draw().fill_rounded(
        path_box, engine::ui::theme::input.scaled_alpha(opacity),
        engine::ui::uniform_corners(radius));

    frame.surfaces().draw().stroke(
        path_box, engine::ui::theme::border.scaled_alpha(opacity),
        engine::ui::uniform_corners(radius), engine::ui::theme::stroke);

    std::string shown;

    const engine::ui::text_style style = engine::ui::make_text_style(
        16, engine::ui::theme::secondary.scaled_alpha(opacity),
        engine::ui::text_align::Left, control.h);

    frame.surfaces().text().elide(session.path, style,
                                  path_box.w - (path_text_inset * 2.0F), shown,
                                  engine::ui::elide_side::Start);

    frame.surfaces().text().draw(frame.surfaces().draw(), shown,
                                 {
                                     .x = path_box.x + path_text_inset,
                                     .y = path_box.y,
                                     .w = path_box.w - (path_text_inset * 2.0F),
                                     .h = path_box.h,
                                 },
                                 style);

    engine::ui::button_style button_look;
    button_look.alpha = opacity;

    if (frame.buttons().button(widget_key("video-export-browse"), browse_box,
                               browse, button_look)) {
        game.open_save_dialog(core::dialog_kind::VideoExport,
                              key::videoExportFilter, "mp4", session.path);
    }
}

/// Draws the resolution, frame rate and path rows into `content`.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param game Game services supplying state, settings and engine handles.
/// @param session Session owning the connection and its peer state.
/// @param block Panel block accumulating the drawn rows.
/// @param content Inner content rectangle, excluding panel padding.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void script_export_local::draw_setting_rows(frame &frame, core::game &game,
                                            video_export_session &session,
                                            panel_block &block,
                                            const rect &content,
                                            float opacity) {
    float top = content.y + row_gap;

    const row_boxes resolution_row = split_row(content, top);

    dropdown_state resolution{
        .open = session.resolution_open,
        .selected = session.resolution,
    };

    script_export_local::draw_choice_row(
        frame, block, resolution_row,
        engine::i18n::tr(key::videoExportResolution), labels().resolutions,
        widget_key("video-export-resolution"), resolution, opacity);

    session.resolution_open = resolution.open;
    session.resolution = static_cast<int>(resolution.selected.value_or(0));

    top += engine::ui::row_height + row_gap;

    const row_boxes frame_rate_row = split_row(content, top);

    dropdown_state frame_rate{
        .open = session.frame_rate_open,
        .selected = session.frame_rate,
    };

    script_export_local::draw_choice_row(
        frame, block, frame_rate_row,
        engine::i18n::tr(key::videoExportFrameRate), labels().frame_rates,
        widget_key("video-export-fps"), frame_rate, opacity);

    session.frame_rate_open = frame_rate.open;
    session.frame_rate = static_cast<int>(frame_rate.selected.value_or(0));

    top += engine::ui::row_height + row_gap;

    const row_boxes path_row = split_row(content, top);

    screen_helpers::field_label(
        frame, path_row.label, engine::i18n::tr(key::videoExportPath), opacity);

    script_export_local::draw_path_row(frame, game, path_row.control, session,
                                       opacity);
}

/// Advances both fades every frame, even while the settings dialog is only
/// fading out, so the overwrite prompt cannot outlive it.
/// @param session Session owning the connection and its peer state.
/// @param frame Current UI frame whose surface draws the widgets.
void script_export_local::advance_export_dialogs(video_export_session &session,
                                                 frame &frame) {
    if (!session.settings_open) {
        session.settings.sync(false);
    }

    session.overwrite.sync(session.overwrite_pending);
    screen_helpers::advance_fade(frame, session.settings);
    screen_helpers::advance_fade(frame, session.overwrite);

    if (session.settings_open && session.settings.released()) {
        session.settings_open = false;
    }
}

/// The footer of the settings dialog; confirming asks first when the target
/// file would be replaced.
/// @param game Game services supplying state, settings and engine handles.
/// @param session Session owning the connection and its peer state.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param content Inner content rectangle, excluding panel padding.
/// @param opacity Clamped fade opacity in 0 to 1.
/// @throws std::exception when a called operation fails or allocates.
void script_export_local::draw_settings_footer(core::game &game,
                                               video_export_session &session,
                                               frame &frame,
                                               const rect &content,
                                               float opacity) {
    const rect footer{
        .x = content.x,
        .y = content.y + content.h - engine::ui::theme::modal_footer_height,
        .w = content.w,
        .h = engine::ui::theme::modal_footer_height,
    };

    const dialog_action action = form_helpers::dialog_footer(
        frame, footer,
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
            script_export_local::start_export(game, session);
        }
    } else if (action == dialog_action::Cancel) {
        script_export_local::dismiss_settings(session);
    }
}

/// Confirms replacing the file the export would overwrite.
/// @param game Game services supplying state, settings and engine handles.
/// @param session Session owning the connection and its peer state.
/// @param frame Current UI frame whose surface draws the widgets.
/// @throws std::bad_alloc when allocating state or buffers.
void script_export_local::draw_overwrite_prompt(core::game &game,
                                                video_export_session &session,
                                                frame &frame) {
    if (!session.overwrite_pending && !session.overwrite.visible()) {
        return;
    }

    const bool prompt_interactive = session.overwrite_pending &&
                                    session.overwrite.settled() &&
                                    session.settings.settled();

    const std::string body =
        engine::i18n::format(key::videoExportOverwriteBody, session.path);

    const card_dialog_action choice = cards_helpers::draw_package_modal(
        frame, session.overwrite.current, prompt_interactive,
        engine::i18n::tr(key::videoExportOverwriteTitle), body,
        engine::i18n::tr(key::dialogOverwriteTitle), true);

    if (choice == card_dialog_action::Confirm) {
        session.overwrite_pending = false;
        script_export_local::start_export(game, session);
    } else if (choice == card_dialog_action::Cancel) {
        session.overwrite_pending = false;
    }
}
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
        session.path = script_export_local::default_path(game);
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

namespace manotete::game::ui::script_export {

} // namespace manotete::game::ui::script_export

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

    script_export_local::dismiss_settings(session);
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

    script_export_local::advance_export_dialogs(session, frame);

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

        script_export_local::draw_setting_rows(frame, game, session, block,
                                               content, opacity);

        script_export_local::draw_settings_footer(game, session, frame, content,
                                                  opacity);
    }

    script_export_local::draw_overwrite_prompt(game, session, frame);
}
} // namespace manotete::game::ui

namespace manotete::game::ui::script_export {

} // namespace manotete::game::ui::script_export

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

namespace manotete::game::ui::script_export {
} // namespace manotete::game::ui::script_export
