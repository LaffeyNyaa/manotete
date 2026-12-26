#include "manotete/game/ui/script_export_dialog.h"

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
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_export_internal_types.h"
#include "manotete/game/ui/script_export_layout.h"
#include "manotete/game/ui/script_export_option_labels.h"
#include "manotete/game/ui/state.h"
#include "manotete/game/video/export_job.h"

namespace manotete::game::ui::detail {
namespace {
using engine::ui::widget_key;
using script_export::footer_gap;
using script_export::frame_rate_count;
using script_export::frame_rates;
using script_export::resolution_count;
using script_export::resolutions;
using script_export::script_export_option_labels;
using script_export::settings_height;
using script_export::settings_width;

namespace key = engine::i18n::key;

constexpr float path_gap = 8.0F;
constexpr float path_text_inset = 10.0F;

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
} // namespace

std::string script_export_dialog::export_root(core::game &game) {
    const char *videos = SDL_GetUserFolder(SDL_FOLDER_VIDEOS);

    if (videos != nullptr && !std::string_view{videos}.empty()) {
        return videos;
    }

    if (game.data() != nullptr && !game.data()->user_dir().empty()) {
        return game.data()->user_dir();
    }

    return engine::platform::paths::pref_directory();
}

std::string script_export_dialog::default_path(core::game &game) {
    const data::script_document *script = game.script_ui().current_script();

    const std::string name =
        script == nullptr ? std::string("video") : sanitize_name(script->name);

    return engine::platform::file::join({
        .directory = script_export_dialog::export_root(game),
        .name = name + ".mp4",
    });
}

void script_export_dialog::dismiss_settings(video_export_session &session) {
    session.settings.sync(false);
    session.resolution_open = false;
    session.frame_rate_open = false;
    session.overwrite_pending = false;
}

void script_export_dialog::start_export(core::game &game,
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
    script_export_dialog::dismiss_settings(session);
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

void script_export_dialog::draw_choice_row(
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

void script_export_dialog::draw_path_row(frame &frame, core::game &game,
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

void script_export_dialog::draw_setting_rows(frame &frame, core::game &game,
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

    script_export_dialog::draw_choice_row(
        frame, block, resolution_row,
        engine::i18n::tr(key::videoExportResolution),
        script_export_option_labels::labels().resolutions,
        widget_key("video-export-resolution"), resolution, opacity);

    session.resolution_open = resolution.open;
    session.resolution = static_cast<int>(resolution.selected.value_or(0));

    top += engine::ui::row_height + row_gap;

    const row_boxes frame_rate_row = split_row(content, top);

    dropdown_state frame_rate{
        .open = session.frame_rate_open,
        .selected = session.frame_rate,
    };

    script_export_dialog::draw_choice_row(
        frame, block, frame_rate_row,
        engine::i18n::tr(key::videoExportFrameRate),
        script_export_option_labels::labels().frame_rates,
        widget_key("video-export-fps"), frame_rate, opacity);

    session.frame_rate_open = frame_rate.open;
    session.frame_rate = static_cast<int>(frame_rate.selected.value_or(0));

    top += engine::ui::row_height + row_gap;

    const row_boxes path_row = split_row(content, top);

    screen_helpers::field_label(
        frame, path_row.label, engine::i18n::tr(key::videoExportPath), opacity);

    script_export_dialog::draw_path_row(frame, game, path_row.control, session,
                                        opacity);
}

void script_export_dialog::advance_export_dialogs(video_export_session &session,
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

void script_export_dialog::draw_settings_footer(core::game &game,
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
            script_export_dialog::start_export(game, session);
        }
    } else if (action == dialog_action::Cancel) {
        script_export_dialog::dismiss_settings(session);
    }
}

void script_export_dialog::draw_overwrite_prompt(core::game &game,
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
        script_export_dialog::start_export(game, session);
    } else if (choice == card_dialog_action::Cancel) {
        session.overwrite_pending = false;
    }
}
} // namespace manotete::game::ui::detail
