#include "mano/game/ui/recording_manager.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "mano/engine/gpu/renderer.h"
#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/types.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/assets/cache.h"
#include "mano/game/core/recording_flow.h"
#include "mano/game/core/state.h"
#include "mano/game/recording/definition.h"
#include "mano/game/recording/library.h"
#include "mano/game/recording/paths.h"
#include "mano/game/ui/cards.h"
#include "mano/game/ui/error_report.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/screen.h"

namespace mano::game::ui {

namespace {

using engine::ui::corners;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::widget_id;
using engine::ui::widget_key;

namespace key = engine::i18n::key;
namespace theme = engine::ui::theme;

constexpr float column_gap = 16.0f;
constexpr float list_share = 0.38f;
constexpr float panel_padding = 16.0f;
constexpr float header_gap = 16.0f;
constexpr float list_row_height = 56.0f;
constexpr float list_row_gap = 6.0f;
constexpr float row_text_padding = 12.0f;
constexpr float row_first_line = 24.0f;
constexpr float row_second_line = 20.0f;
constexpr float actions_gap = 12.0f;
constexpr float action_gap = 8.0f;
constexpr float thumbnail_size = 260.0f;
constexpr float thumbnail_gap = 18.0f;
constexpr float recovered_height = 22.0f;
constexpr float dialog_width = 460.0f;
constexpr float dialog_footer_gap = 16.0f;
constexpr float dialog_footer_height = 40.0f;

engine::ui::text_style make_style(int size, const engine::ui::color &tint,
                                  text_align align, float line_height = 0.0f) {
    engine::ui::text_style style;
    style.size = size;
    style.face = engine::ui::font_face::Body;
    style.tint = tint;
    style.align = align;

    if (line_height > 0.0f) {
        style.line_height = line_height;
    }

    return style;
}

/** Formats the localized text of `key_text`; translating here instead of at
    every call site keeps a caller from handing the key id to printf as the
    format string, which paints the raw id into the message. */
template <typename... Args>
std::string format_text(std::string_view key_text, const Args &...args) {
    char buffer[1024];

    std::snprintf(buffer, sizeof(buffer), engine::i18n::tr(key_text).data(),
                  args...);

    return buffer;
}

std::string wall_clock(std::int64_t epoch_ms) {
    const std::time_t seconds = static_cast<std::time_t>(epoch_ms / 1000);
    std::tm broken{};

#ifdef _WIN32
    localtime_s(&broken, &seconds);
#else
    localtime_r(&seconds, &broken);
#endif

    char text[64] = {};

    std::snprintf(text, sizeof(text), "%04d-%02d-%02d %02d:%02d",
                  broken.tm_year + 1900, broken.tm_mon + 1, broken.tm_mday,
                  broken.tm_hour, broken.tm_min);

    return text;
}

/** `text` without the surrounding whitespace, so a name of only spaces is
    rejected like an empty one. */
std::string trim_space(std::string_view text) {
    const std::size_t begin = text.find_first_not_of(" \t\r\n");

    if (begin == std::string_view::npos) {
        return {};
    }

    const std::size_t end = text.find_last_not_of(" \t\r\n");

    return std::string(text.substr(begin, end - begin + 1));
}

std::string thumbnail_path(const recording::recording_info &entry) {
    if (entry.meta.thumbnail.empty()) {
        return {};
    }

    return recording::asset_path(entry.directory, entry.meta.thumbnail);
}

/** Routes the details transition, swapping the painted entry only while the
    panel is transparent; returning to the outgoing entry reverses the fade. */
void update_details(const recording::recording_info *entry,
                    recording_manager_state &state) {
    const std::string wanted =
        entry == nullptr ? std::string{} : entry->directory;

    if (state.details_phase == recording_details_phase::Out &&
        state.details_fade.settled()) {
        state.details_directory = wanted;

        state.details_phase = wanted.empty() ? recording_details_phase::None
                                             : recording_details_phase::In;

        state.details_fade.target = wanted.empty() ? 0.0f : 1.0f;
        state.details_fade.speed = 1.0f / recording_detail_fade_in_seconds;
    } else if (wanted != state.details_directory) {
        if (state.details_fade.current <= 0.0f) {
            state.details_directory = wanted;

            state.details_phase = wanted.empty() ? recording_details_phase::None
                                                 : recording_details_phase::In;

            state.details_fade.target = wanted.empty() ? 0.0f : 1.0f;
            state.details_fade.speed = 1.0f / recording_detail_fade_in_seconds;
        } else {
            state.details_phase = recording_details_phase::Out;
            state.details_fade.target = 0.0f;
            state.details_fade.speed = 1.0f / recording_detail_fade_out_seconds;
        }
    } else if (state.details_phase == recording_details_phase::Out) {
        state.details_phase = recording_details_phase::In;
        state.details_fade.target = 1.0f;
        state.details_fade.speed = 1.0f / recording_detail_fade_in_seconds;
    }

    if (state.details_phase == recording_details_phase::In &&
        state.details_fade.settled()) {
        state.details_phase = recording_details_phase::None;
    }
}

void clamp_selection(core::state &game, recording_manager_state &state) {
    const std::size_t count = game.recordings->entries().size();

    if (count == 0) {
        state.selected = 0;

        return;
    }

    if (state.selected >= count) {
        state.selected = count - 1;
    }
}

void reset_scroll(frame_state &frame, recording_manager_state &state) {
    engine::ui::widget_state &scroll =
        frame.state(widget_key("recording-list"));

    scroll.scroll = 0.0f;
    scroll.scroll_shown = 0.0f;
    state.list_scroll = 0.0f;
}

void reveal_selection(frame_state &frame, recording_manager_state &state,
                      const rect &viewport, float content_height) {
    const float maximum = std::max(0.0f, content_height - viewport.h);
    const float step = list_row_height + list_row_gap;
    const float top = static_cast<float>(state.selected) * step;
    const float bottom = top + list_row_height;

    if (top < state.list_scroll) {
        state.list_scroll = top;
    } else if (bottom > state.list_scroll + viewport.h) {
        state.list_scroll = bottom - viewport.h;
    }

    state.list_scroll = std::clamp(state.list_scroll, 0.0f, maximum);

    engine::ui::widget_state &scroll =
        frame.state(widget_key("recording-list"));

    scroll.scroll = state.list_scroll;
    scroll.scroll_shown = state.list_scroll;
}

struct column_boxes {
    rect left_panel;
    rect left_content;
    rect list;
    float actions_top = 0.0f;
    rect right_panel;
    rect right_content;
};

column_boxes column_layout(const frame_state &frame) {
    const rect area = page_area(frame);

    const float top = area.y + header_height + header_gap;
    const float height = area.h - header_height - header_gap;
    const float left_width = area.w * list_share;

    const rect left_panel{area.x, top, left_width, height};

    const rect right_panel{left_panel.right() + column_gap, top,
                           area.w - left_width - column_gap, height};

    const rect left_content = left_panel.inset(panel_padding);

    return {left_panel,
            left_content,

            {left_content.x, left_content.y, left_content.w,
             left_content.h - engine::ui::row_height - actions_gap},

            left_content.bottom() - engine::ui::row_height,

            right_panel,
            right_panel.inset(panel_padding)};
}

bool draw_list_row(frame_state &frame, const widget_id &id, const rect &box,
                   const recording::recording_info &entry, bool selected) {
    engine::ui::widget_state &widget = frame.state(id);

    const bool pressed = engine::ui::pressable(frame, id, box, widget, true);

    engine::ui::color face =
        selected ? theme::control_hover
                 : engine::ui::mix(theme::control, theme::control_hover,
                                   widget.hover);

    face = engine::ui::mix(face, theme::control_press, widget.press);

    const engine::ui::color line =
        selected
            ? theme::accent
            : engine::ui::mix(theme::border, theme::border_hover, widget.hover);

    const corners radius{theme::control_radius};

    frame.draw->fill_rounded(box, face, radius);
    frame.draw->stroke(box, line, radius, theme::stroke);

    const float line_top =
        box.y + (list_row_height - row_first_line - row_second_line) * 0.5f;

    const float text_width = box.w - row_text_padding * 2.0f;
    const float map_width = text_width * 0.42f;
    const float room_width = text_width - map_width - action_gap;

    const std::string_view room = entry.meta.room_name.empty()
                                      ? std::string_view(entry.name)
                                      : std::string_view(entry.meta.room_name);

    engine::ui::text_style room_style =
        make_style(18, theme::body_text, text_align::Left, row_first_line);

    room_style.ellipsis = true;

    frame.text->draw(
        *frame.draw, room,
        {box.x + row_text_padding, line_top, room_width, row_first_line},

        room_style);

    engine::ui::text_style map_style =
        make_style(16, theme::secondary, text_align::Right, row_first_line);

    map_style.ellipsis = true;

    frame.text->draw(*frame.draw, entry.meta.map_name,

                     {box.x + row_text_padding + room_width + action_gap,
                      line_top, map_width, row_first_line},

                     map_style);

    frame.text->draw(
        *frame.draw, wall_clock(entry.meta.start_ms),

        {box.x + row_text_padding, line_top + row_first_line, text_width,
         row_second_line},

        make_style(16, theme::secondary, text_align::Left, row_second_line));

    return pressed;
}

/** Draws the four library actions with one shared width: filling the column
    takes priority over per-label measurement, except when a label would clip.
 */
void draw_actions(core::state &game, frame_state &frame,
                  recording_manager_state &state, const rect &content,
                  float top) {
    const std::array<std::string_view, 4> labels{
        engine::i18n::tr(key::recordingActionRename),
        engine::i18n::tr(key::commonDelete),
        engine::i18n::tr(key::commonImport),
        engine::i18n::tr(key::commonExport)};

    const std::array<widget_id, 4> ids{
        widget_key("recording-rename"), widget_key("recording-delete"),
        widget_key("recording-import"), widget_key("recording-export")};

    const std::size_t count = game.recordings->entries().size();
    const bool busy = game.recordings->scanning() || game.recordings->busy();
    const bool selected = count > 0 && state.selected < count;

    const std::array<bool, 4> enabled{selected && !busy, selected && !busy,
                                      !busy, selected && !busy};

    float measured = 0.0f;

    for (const std::string_view label : labels) {
        measured = std::max(measured, button_width(frame, label));
    }

    const float width =
        std::max((content.w - action_gap * 3.0f) / 4.0f, measured);

    float x = content.x;

    for (std::size_t index = 0; index < labels.size(); ++index) {
        engine::ui::button_style style;
        style.disabled = !enabled[index];

        const rect box{x, top, width, engine::ui::row_height};

        const bool pressed =
            engine::ui::button(frame, ids[index], box, labels[index], style);

        x += width + action_gap;

        if (!pressed || !enabled[index]) {
            continue;
        }

        switch (index) {
        case 0:
            store_text(state.name.data(), state.name.size(),
                       game.recordings->entries()[state.selected].name);

            state.name_focus = true;
            state.rename_open = true;
            state.rename_modal.target = 1.0f;

            break;
        case 1:
            state.delete_open = true;
            state.delete_modal.target = 1.0f;
            break;
        case 2:
            state.pending_action = recording_manager_state::action::Import;

            core::open_dialog(game, core::dialog_kind::RecordingImport,
                              key::recordingFilter, "manorecord");

            break;
        case 3:
            state.pending_action = recording_manager_state::action::Export;
            game.recording_export_index = state.selected;

            core::open_save_dialog(
                game, core::dialog_kind::RecordingExport, key::recordingFilter,
                "manorecord",

                game.recordings->entries()[state.selected].name +
                    recording::package_extension);

            break;
        default:
            break;
        }
    }
}

void draw_thumbnail(core::state &game, frame_state &frame, const rect &box,
                    const std::string &path, float opacity) {
    const corners radius{theme::card_radius};
    const float alpha = std::clamp(opacity, 0.0f, 1.0f);

    frame.draw->fill_rounded(box, theme::control.scaled_alpha(alpha), radius);

    const engine::gpu::texture_id texture =
        path.empty() ? engine::gpu::texture_none : game.assets->texture(path);

    if (texture == engine::gpu::texture_none) {
        label(frame, box, engine::i18n::tr(key::loadingTitle), 18,
              theme::secondary.scaled_alpha(alpha), text_align::Center);
    } else {
        const std::pair<int, int> size = game.gpu->texture_size(texture);

        const float aspect = size.first > 0 && size.second > 0
                                 ? static_cast<float>(size.first) /
                                       static_cast<float>(size.second)
                                 : 1.0f;

        engine::ui::image_style style;
        style.radius = radius;
        style.cover = true;
        style.tint = style.tint.scaled_alpha(alpha);

        frame.draw->image(texture, box, style, aspect);
    }

    frame.draw->stroke(box, theme::border.scaled_alpha(alpha), radius,
                       theme::stroke);
}

void draw_details(frame_state &frame, const rect &area,
                  const recording::recording_info &entry, float opacity) {
    const float alpha = std::clamp(opacity, 0.0f, 1.0f);

    const std::array<std::string_view, 5> labels{
        engine::i18n::tr(key::labelRoom), engine::i18n::tr(key::mapName),
        engine::i18n::tr(key::recordingStartTime),
        engine::i18n::tr(key::recordingEndTime),
        engine::i18n::tr(key::recordingDuration)};

    const std::uint64_t total_seconds = entry.meta.duration_ms / 1000;

    const std::array<std::string, 5> values{
        entry.meta.room_name, entry.meta.map_name,
        wall_clock(entry.meta.start_ms), wall_clock(entry.meta.end_ms),
        format_text(key::recordingDurationValue,
                    static_cast<int>(total_seconds / 60),
                    static_cast<int>(total_seconds % 60))};

    for (std::size_t index = 0; index < labels.size(); ++index) {
        const float top = area.y + static_cast<float>(index) *
                                       (engine::ui::row_height + row_gap);

        const row_boxes row = split_row(area, top);

        field_label(frame, row.label, labels[index], alpha);

        engine::ui::text_style style =
            make_style(18, theme::body_text.scaled_alpha(alpha),
                       text_align::Left, row.control.h);

        style.ellipsis = true;

        frame.text->draw(*frame.draw, values[index], row.control, style);
    }

    if (entry.meta.recovered) {
        const float top = area.y + static_cast<float>(labels.size()) *
                                       (engine::ui::row_height + row_gap);

        label(frame, {area.x, top, area.w, recovered_height},

              engine::i18n::tr(key::recordingRecovered), 16,
              theme::secondary.scaled_alpha(alpha));
    }
}

void draw_list_column(core::state &game, frame_state &frame,
                      recording_manager_state &state,
                      const column_boxes &boxes) {
    const corners panel_radius{theme::panel_radius};

    frame.draw->fill_rounded(boxes.left_panel, theme::panel, panel_radius);

    frame.draw->stroke(boxes.left_panel, theme::border, panel_radius,
                       theme::stroke);

    const std::vector<recording::recording_info> &entries =
        game.recordings->entries();

    const std::size_t count = entries.size();
    const bool scanning = game.recordings->scanning();

    if (scanning || count == 0) {
        const std::string_view text = engine::i18n::tr(
            scanning ? key::recordingListLoading : key::recordingListEmpty);

        label(frame, boxes.list, text, 18, theme::secondary,
              text_align::Center);
    } else {
        const float step = list_row_height + list_row_gap;

        const float content_height =
            static_cast<float>(count) * step - list_row_gap;

        if (state.reveal_selection) {
            reveal_selection(frame, state, boxes.list, content_height);
            state.reveal_selection = false;
        }

        const float offset = engine::ui::scroll_area(
            frame, widget_key("recording-list"), boxes.list, content_height);

        state.list_scroll = offset;

        for (std::size_t index = 0; index < count; ++index) {
            const rect row{boxes.list.x,
                           boxes.list.y - offset +
                               static_cast<float>(index) * step,
                           boxes.list.w, list_row_height};

            if (row.bottom() < boxes.list.y || row.y > boxes.list.bottom()) {
                continue;
            }

            if (draw_list_row(frame, widget_key("recording-row", index), row,
                              entries[index], index == state.selected)) {
                state.selected = index;
            }
        }

        engine::ui::scroll_area_end(frame, widget_key("recording-list"),
                                    boxes.list, content_height, offset);
    }

    draw_actions(game, frame, state, boxes.left_content, boxes.actions_top);
}

void draw_details_column(core::state &game, frame_state &frame,
                         recording_manager_state &state,
                         const column_boxes &boxes) {
    const corners panel_radius{theme::panel_radius};

    frame.draw->fill_rounded(boxes.right_panel, theme::panel, panel_radius);

    frame.draw->stroke(boxes.right_panel, theme::border, panel_radius,
                       theme::stroke);

    const std::vector<recording::recording_info> &entries =
        game.recordings->entries();

    const bool selected = state.selected < entries.size();

    const bool busy = game.recordings->scanning() || game.recordings->busy();

    const std::string_view play_label = engine::i18n::tr(key::recordingPlay);

    const rect play_box{
        boxes.right_content.right() - button_width(frame, play_label),
        boxes.right_content.bottom() - engine::ui::row_height,
        button_width(frame, play_label), engine::ui::row_height};

    const float alpha = std::clamp(state.details_fade.current, 0.0f, 1.0f);

    for (const recording::recording_info &entry : entries) {
        if (entry.directory != state.details_directory) {
            continue;
        }

        const float available =
            boxes.right_content.h - engine::ui::row_height - thumbnail_gap;

        const float size = std::min(thumbnail_size,
                                    std::min(boxes.right_content.w, available));

        const rect thumbnail{boxes.right_content.x, boxes.right_content.y, size,
                             size};

        draw_thumbnail(game, frame, thumbnail, thumbnail_path(entry),
                       alpha * state.thumbnail_fade.current);

        const rect details{boxes.right_content.x,
                           thumbnail.bottom() + thumbnail_gap,
                           boxes.right_content.w,
                           play_box.y - thumbnail_gap - thumbnail.bottom()};

        draw_details(frame, details, entry, alpha);

        break;
    }

    engine::ui::button_style style;
    style.primary = true;
    style.alpha = alpha;
    style.disabled = !selected || busy || !entries[state.selected].playable;

    if (engine::ui::button(frame, widget_key("recording-play"), play_box,
                           play_label, style) &&
        selected && !busy && entries[state.selected].playable) {
        core::start_recording_playback(game, entries[state.selected].directory);
    }
}

void draw_rename_dialog(core::state &game, frame_state &frame,
                        recording_manager_state &state) {
    state.rename_modal.target = state.rename_open ? 1.0f : 0.0f;

    const float alpha = std::clamp(state.rename_modal.current, 0.0f, 1.0f);

    const bool ready = !frame.blocked && state.rename_open &&
                       state.rename_modal.current >= 1.0f;

    const float height = dialog_content_top + row_gap + engine::ui::row_height +
                         dialog_footer_gap + dialog_footer_height +
                         dialog_padding + theme::stroke;

    const rect box{(static_cast<float>(frame.dp_width) - dialog_width) * 0.5f,
                   (static_cast<float>(frame.dp_height) - height) * 0.5f,
                   dialog_width, height};

    engine::ui::modal_backdrop(frame, alpha);

    std::optional<input_block> guard;

    if (!ready) {
        guard.emplace(frame);
    }

    const rect content = dialog_panel(
        frame, box, engine::i18n::tr(key::recordingRenameTitle), alpha);

    const rect field{content.x, content.y + row_gap, content.w,
                     engine::ui::row_height};

    const widget_id field_id = widget_key("recording-rename-input");

    if (state.name_focus && ready) {
        frame.focus_id = field_id;
        state.name_focus = false;
    }

    const engine::ui::text_input_result result = text_field(
        frame, field_id, field, state.name, state.name.size() - 1, alpha);

    const std::string name =
        trim_space(buffer_text(state.name.data(), state.name.size()));

    const rect footer{content.x, content.bottom() - dialog_footer_height,
                      content.w, dialog_footer_height};

    dialog_action action =
        dialog_footer(frame, footer, engine::i18n::tr(key::commonOk),
                      engine::i18n::tr(key::commonCancel), true, !name.empty(),
                      alpha, widget_key("recording-rename-confirm"),
                      widget_key("recording-rename-cancel"));

    if (!ready) {
        return;
    }

    if (result.submitted && !name.empty()) {
        action = dialog_action::Confirm;
    }

    if (action == dialog_action::Cancel || escape_pressed(frame)) {
        state.rename_open = false;
        state.rename_modal.target = 0.0f;
        frame.focus_id = 0;

        return;
    }

    if (action != dialog_action::Confirm) {
        return;
    }

    const std::vector<recording::recording_info> &entries =
        game.recordings->entries();

    if (state.selected < entries.size()) {
        game.recordings->rename(state.selected, name);

        state.pending_action = recording_manager_state::action::Rename;
    }

    state.rename_open = false;
    state.rename_modal.target = 0.0f;
}

void draw_delete_dialog(core::state &game, frame_state &frame,
                        recording_manager_state &state) {
    state.delete_modal.target = state.delete_open ? 1.0f : 0.0f;

    const float alpha = std::clamp(state.delete_modal.current, 0.0f, 1.0f);

    const bool ready = !frame.blocked && state.delete_open &&
                       state.delete_modal.current >= 1.0f;

    const std::vector<recording::recording_info> &entries =
        game.recordings->entries();

    std::string body;

    if (state.selected < entries.size()) {
        body = format_text(key::recordingDeleteBody,
                           entries[state.selected].name.c_str());
    }

    const card_dialog_action action =
        draw_delete_modal(frame, alpha, ready, body);

    if (action == card_dialog_action::Confirm) {
        if (state.selected < entries.size()) {
            game.recordings->remove(state.selected);

            state.pending_action = recording_manager_state::action::Delete;
        }

        core::sync_menu_background_library(game);

        state.delete_open = false;
        state.delete_modal.target = 0.0f;
    } else if (action == card_dialog_action::Cancel) {
        state.delete_open = false;
        state.delete_modal.target = 0.0f;
    }
}

} // namespace

void enter_recording_manager(core::state &game) {
    game.recording_view = std::make_unique<recording_manager_state>();

    game.return_menu_confirm_open = false;
    game.return_menu_confirm_alpha = 0.0f;

    game.recordings->refresh();
}

void draw_recording_manager(core::state &game) {
    frame_state &frame = game.ui->frame();

    if (game.recording_view == nullptr) {
        game.recording_view = std::make_unique<recording_manager_state>();
    }

    recording_manager_state &state = *game.recording_view;

    game.recordings->update();

    const recording::library_result result = game.recordings->take_result();

    if (result.ready) {
        if (!result.ok) {
            std::string_view title = key::errImportFailed;

            switch (state.pending_action) {
            case recording_manager_state::action::Rename:
                title = key::recordingRenameTitle;
                break;
            case recording_manager_state::action::Delete:
                title = key::commonDelete;
                break;
            case recording_manager_state::action::Import:
                title = key::dialogImportTitle;
                break;
            case recording_manager_state::action::Export:
                title = key::dialogExportTitle;
                break;
            case recording_manager_state::action::None:
                break;
            }

            show_error(game, std::string(engine::i18n::tr(title)),
                       result.message);
        }

        state.pending_action = recording_manager_state::action::None;
    }

    if (game.recordings->consume_changed()) {
        clamp_selection(game, state);
        reset_scroll(frame, state);
        state.reveal_selection = true;
    }

    clamp_selection(game, state);

    const std::vector<recording::recording_info> &entries =
        game.recordings->entries();

    const recording::recording_info *selected =
        state.selected < entries.size() ? &entries[state.selected] : nullptr;

    const std::string selected_directory =
        selected == nullptr ? std::string{} : selected->directory;

    if (state.shown_directory != selected_directory) {
        state.shown_directory = selected_directory;
        state.reveal_selection = true;

        const std::string wanted_thumbnail =
            selected == nullptr ? std::string{} : thumbnail_path(*selected);

        if (!wanted_thumbnail.empty()) {
            game.assets->prefetch(wanted_thumbnail);
        }
    }

    const recording::recording_info *shown = nullptr;

    for (const recording::recording_info &entry : entries) {
        if (entry.directory == state.details_directory) {
            shown = &entry;

            break;
        }
    }

    const std::string shown_thumbnail =
        shown == nullptr ? std::string{} : thumbnail_path(*shown);

    if (state.thumbnail_path_shown != shown_thumbnail) {
        state.thumbnail_path_shown = shown_thumbnail;
        state.thumbnail_fade.current = 0.0f;
        state.thumbnail_fade.target = 0.0f;

        if (!shown_thumbnail.empty()) {
            game.assets->prefetch(shown_thumbnail);
        }
    }

    if (shown_thumbnail.empty() || game.assets->settled(shown_thumbnail)) {
        state.thumbnail_fade.target = 1.0f;
    }

    advance_fade(frame, state.thumbnail_fade);
    advance_fade(frame, state.details_fade);
    update_details(selected, state);

    const bool modal_active =
        state.rename_open || state.delete_open ||
        state.rename_modal.target > 0.0f || state.rename_modal.current > 0.0f ||
        state.delete_modal.target > 0.0f || state.delete_modal.current > 0.0f;

    if (modal_active && consume_escape(frame)) {
        state.rename_open = false;
        state.rename_modal.target = 0.0f;
        state.delete_open = false;
        state.delete_modal.target = 0.0f;
        frame.focus_id = 0;
    }

    frame.draw->fill(frame.viewport, theme::backdrop);

    std::optional<input_block> guard;

    if (modal_active) {
        guard.emplace(frame);
    }

    if (page_header(frame, engine::i18n::tr(key::menuRecordingManager), true)) {
        core::set_screen(game, core::screen::Menu);
    }

    const column_boxes boxes = column_layout(frame);

    draw_list_column(game, frame, state, boxes);
    draw_details_column(game, frame, state, boxes);

    guard.reset();

    if (state.rename_open || state.rename_modal.target > 0.0f ||
        state.rename_modal.current > 0.0f) {
        draw_rename_dialog(game, frame, state);
    }

    if (state.delete_open || state.delete_modal.target > 0.0f ||
        state.delete_modal.current > 0.0f) {
        draw_delete_dialog(game, frame, state);
    }

    advance_fade(frame, state.rename_modal);
    advance_fade(frame, state.delete_modal);
}

} // namespace mano::game::ui
