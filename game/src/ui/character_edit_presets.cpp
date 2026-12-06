#include "mano/game/ui/character_edit_presets.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/platform/file.h"
#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/text_engine.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/types.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/editor/editor.h"
#include "mano/game/ui/character_edit_layout.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/screen.h"
#include "mano/game/ui/state.h"

namespace mano::game::ui {

namespace {

using engine::ui::button_style;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;
using engine::ui::widget_state;

constexpr float presets_panel_width = 760.0f;
constexpr float list_share = 0.34f;
constexpr float column_gap = 20.0f;
constexpr float field_gap = 4.0f;
constexpr float list_row_gap = 4.0f;
constexpr float list_inset = 8.0f;
constexpr float scrollbar_width = 10.0f;
constexpr float side_button_extra = 8.0f;
constexpr float row_pitch = engine::ui::row_height + list_row_gap;
constexpr std::size_t speech_lines = 8;
constexpr std::size_t speech_min_lines = 3;
constexpr int caption_size = 16;

/** The file name part of a stored data-root-relative path. */
std::string_view file_name(std::string_view path) {
    const std::size_t slash = path.find_last_of("/\\");

    return slash == std::string_view::npos ? path : path.substr(slash + 1);
}

void set_presets_message(core::state &game, std::string_view key) {
    editor::set_message(game.character_editor.presets_message.data(),
                        engine::i18n::tr(key).data());
}

/** Whether every preset can be committed: at most `max_presets` entries, each
    with a unique trimmed name and a non-empty speech text, all within their
    byte capacities. Reports the first problem in the modal's message line. */
bool presets_valid(core::state &game, const data::character &entry) {
    if (entry.presets.size() > data::max_presets) {
        set_presets_message(game, engine::i18n::key::presetsErrorLimit);

        return false;
    }

    std::vector<std::string> names;
    names.reserve(entry.presets.size());

    for (const data::preset &item : entry.presets) {
        const std::string trimmed_name = data::name_trim(item.name);

        if (trimmed_name.empty()) {
            set_presets_message(game, engine::i18n::key::presetsErrorNameEmpty);

            return false;
        }

        if (trimmed_name.size() > data::preset_name_capacity) {
            set_presets_message(game, engine::i18n::key::presetsErrorNameLong);

            return false;
        }

        const std::string folded = data::name_folded(trimmed_name);

        if (std::find(names.begin(), names.end(), folded) != names.end()) {
            set_presets_message(game, engine::i18n::key::presetsErrorNameTaken);

            return false;
        }

        names.push_back(folded);

        if (data::name_trim(item.text).empty()) {
            set_presets_message(game,
                                engine::i18n::key::presetsErrorSpeechEmpty);

            return false;
        }

        if (item.text.size() > data::preset_text_capacity) {
            set_presets_message(game,
                                engine::i18n::key::presetsErrorSpeechLong);

            return false;
        }
    }

    return true;
}

void open_presets_modal(core::state &game, frame_state &frame) {
    core::character_editor_state &editor = game.character_editor;
    data::character *entry = editor::current_character(game);

    if (entry == nullptr || editor.presets_modal_open) {
        return;
    }

    editor.presets_snapshot = entry->presets;
    editor.presets_created_voices.clear();
    editor.presets_message[0] = '\0';
    editor.presets_modal_open = true;

    if (game.character_view != nullptr) {
        game.character_view->preset_index = 0;
    }

    widget_state &scroll = frame.state(widget_key("presets-scroll"));

    scroll.scroll = 0.0f;
    scroll.scroll_shown = 0.0f;
}

void remove_voice_file(core::state &game, std::string_view relative) {
    if (relative.empty()) {
        return;
    }

    engine::platform::file::remove(game.data->path(std::string(relative)));
}

/** Deletes the given stored voice paths that no preset references any more, so
    a replaced or removed voice never leaves its file behind. */
void remove_unreferenced_voices(core::state &game, const data::character &entry,
                                const std::vector<std::string> &candidates) {
    for (const std::string &relative : candidates) {
        if (relative.empty() || relative == entry.voice) {
            continue;
        }

        const bool referenced =
            std::find_if(entry.presets.begin(), entry.presets.end(),
                         [&relative](const data::preset &item) {
                             return item.voice == relative;
                         }) != entry.presets.end();

        if (!referenced) {
            remove_voice_file(game, relative);
        }
    }
}

} // namespace

void close_presets_modal(core::state &game) {
    core::character_editor_state &editor = game.character_editor;

    if (!editor.presets_modal_open) {
        return;
    }

    if (data::character *entry = editor::current_character(game)) {
        entry->presets = editor.presets_snapshot;
        game.data->character_save(*entry);
    }

    for (const std::string &relative : editor.presets_created_voices) {
        remove_voice_file(game, relative);
    }

    editor.presets_created_voices.clear();
    editor.presets_modal_open = false;
}

namespace {

void confirm_presets_modal(core::state &game) {
    core::character_editor_state &editor = game.character_editor;
    data::character *entry = editor::current_character(game);

    if (!editor.presets_modal_open || entry == nullptr) {
        return;
    }

    if (!presets_valid(game, *entry)) {
        return;
    }

    for (data::preset &item : entry->presets) {
        item.name = data::name_trim(item.name);
    }

    std::vector<std::string> stale;

    stale.reserve(editor.presets_snapshot.size() +
                  editor.presets_created_voices.size());

    for (const data::preset &item : editor.presets_snapshot) {
        stale.push_back(item.voice);
    }

    stale.insert(stale.end(), editor.presets_created_voices.begin(),
                 editor.presets_created_voices.end());

    remove_unreferenced_voices(game, *entry, stale);

    game.data->character_save(*entry);

    editor.presets_created_voices.clear();
    editor.presets_modal_open = false;
}

/** Lays out the left preset-name column and reports the pressed row, or null.
 */
std::optional<std::size_t>
draw_preset_names(core::state &game, frame_state &frame, data::character &entry,
                  character_state &view, const rect &content, float body_bottom,
                  float alpha, bool ready) {
    core::character_editor_state &editor_game = game.character_editor;
    const std::size_t count = entry.presets.size();
    const bool at_capacity = count >= data::max_presets;

    const float add_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::presetsAdd)) +
        side_button_extra;

    button_style add_style;
    add_style.alpha = alpha;
    add_style.disabled = at_capacity || !ready;

    if (engine::ui::button(
            frame, widget_key("presets-add"),
            {content.x, content.y, add_width, engine::ui::row_height},

            engine::i18n::tr(engine::i18n::key::presetsAdd), add_style)) {
        if (entry.preset_add() != nullptr) {
            view.preset_index = entry.presets.size() - 1;
            editor_game.presets_message[0] = '\0';
        }
    }

    const float delete_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::commonDelete)) +
        side_button_extra;

    const rect delete_box{content.x, body_bottom - engine::ui::row_height,
                          delete_width, engine::ui::row_height};

    button_style delete_style;
    delete_style.alpha = alpha;
    delete_style.disabled = count == 0 || !ready;

    if (engine::ui::button(frame, widget_key("presets-delete"), delete_box,
                           engine::i18n::tr(engine::i18n::key::commonDelete),
                           delete_style)) {
        if (view.preset_index < count) {
            entry.preset_remove(view.preset_index);
            editor_game.presets_message[0] = '\0';
        }
    }

    const float list_top = content.y + engine::ui::row_height + list_row_gap;

    const float list_height =
        std::max(0.0f, delete_box.y - list_row_gap - list_top);

    const rect list_box{content.x, list_top, content.w, list_height};
    const float rows_height = static_cast<float>(count) * row_pitch;

    if (rows_height > list_height) {
        // Rows hidden by the clip keep their hit boxes, so the add and delete
        // buttons above and below must claim presses first.
        const widget_id top_id = widget_key("presets-list-top");
        const widget_id bottom_id = widget_key("presets-list-bottom");

        engine::ui::pressable(frame, top_id,

                              {content.x, content.y, content.w,
                               engine::ui::row_height + list_row_gap},

                              frame.state(top_id), true);

        engine::ui::pressable(frame, bottom_id,

                              {content.x, delete_box.y - list_row_gap,
                               content.w,
                               engine::ui::row_height + list_row_gap},

                              frame.state(bottom_id), true);
    }

    float offset = 0.0f;

    if (count > 0) {
        offset = engine::ui::scroll_area(frame, widget_key("presets-scroll"),
                                         list_box, rows_height);
    }

    std::optional<std::size_t> pressed;

    for (std::size_t index = 0; index < count; ++index) {
        const rect row{list_box.x,
                       list_box.y + static_cast<float>(index) * row_pitch -
                           offset,
                       list_box.w - scrollbar_width, engine::ui::row_height};

        if (index == view.preset_index) {
            frame.draw->fill(
                row, engine::ui::theme::accent_soft.scaled_alpha(alpha));
        }

        if (frame.hot(row)) {
            frame.draw->fill(
                row, engine::ui::theme::control_hover.scaled_alpha(alpha));
        }

        const widget_id row_id = widget_key("preset-row", index);

        if (engine::ui::pressable(frame, row_id, row, frame.state(row_id),
                                  ready)) {
            pressed = index;
        }

        frame.draw->push_clip(row);

        label(frame,
              {row.x + list_inset, row.y, row.w - list_inset * 2.0f, row.h},

              entry.presets[index].name, engine::ui::theme::body_size,
              engine::ui::theme::body_text.scaled_alpha(alpha));

        frame.draw->pop_clip();
    }

    if (count > 0) {
        engine::ui::scroll_area_end(frame, widget_key("presets-scroll"),
                                    list_box, rows_height, offset, alpha);
    }

    return pressed;
}

/** Lays out the right detail pane of the preset the list selected. */
void draw_preset_detail(core::state &game, frame_state &frame,
                        data::character &entry, character_state &view,
                        const rect &pane, float body_bottom, float alpha,
                        bool ready) {
    core::character_editor_state &editor_game = game.character_editor;
    data::preset &item = entry.presets[view.preset_index];

    const row_boxes name_row = split_row(pane, pane.y);

    field_label(frame, name_row.label,
                engine::i18n::tr(engine::i18n::key::presetsName), alpha);

    if (engine::ui::text_input(frame, widget_key("preset-name"),
                               name_row.control, item.name,
                               data::preset_name_capacity, false, alpha)
            .changed) {
        editor_game.presets_message[0] = '\0';
    }

    const float line = frame.text->line_height(engine::ui::make_text_style(
        caption_size, engine::ui::theme::secondary));

    const float speech_caption_top = pane.y + engine::ui::row_height + body_gap;

    label(frame, {pane.x, speech_caption_top, pane.w, line},

          engine::i18n::tr(engine::i18n::key::presetsSpeech), caption_size,
          engine::ui::theme::secondary.scaled_alpha(alpha));

    const float voice_top = body_bottom - engine::ui::row_height;
    const float speech_top = speech_caption_top + line + field_gap;

    const rect speech_box{pane.x, speech_top, pane.w,
                          std::max(0.0f, voice_top - speech_top - body_gap)};

    if (engine::ui::text_area(frame, widget_key("preset-speech"), speech_box,
                              item.text, data::preset_text_capacity, ready,
                              alpha)
            .changed) {
        editor_game.presets_message[0] = '\0';
    }

    const row_boxes voice_row = split_row(pane, voice_top);

    field_label(frame, voice_row.label,
                engine::i18n::tr(engine::i18n::key::presetsVoice), alpha);

    const float import_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::commonImport)) +
        side_button_extra;

    const float remove_width =
        button_width(frame,
                     engine::i18n::tr(engine::i18n::key::scriptVoiceDelete)) +
        side_button_extra;

    const rect remove_box{voice_row.control.right() - remove_width, voice_top,
                          remove_width, engine::ui::row_height};

    const rect import_box{remove_box.x - column_gap - import_width, voice_top,
                          import_width, engine::ui::row_height};

    const rect display_box{
        voice_row.control.x, voice_top,
        std::max(0.0f, import_box.x - voice_row.control.x - column_gap),
        engine::ui::row_height};

    if (display_box.w > 0.0f) {
        frame.draw->push_clip(display_box);

        label(frame, display_box,
              item.voice.empty()
                  ? engine::i18n::tr(engine::i18n::key::presetsVoiceNone)
                  : file_name(item.voice),
              engine::ui::theme::body_size,
              engine::ui::theme::secondary.scaled_alpha(alpha));

        frame.draw->pop_clip();
    }

    button_style import_style;
    import_style.alpha = alpha;
    import_style.disabled = !ready;

    if (engine::ui::button(frame, widget_key("preset-voice-import"), import_box,
                           engine::i18n::tr(engine::i18n::key::commonImport),
                           import_style)) {
        editor_game.preset_voice_target = view.preset_index;
        editor_game.presets_message[0] = '\0';

        core::open_dialog(game, core::dialog_kind::CharacterPresetVoice,
                          engine::i18n::key::filterAudio, "wav;mp3;ogg");
    }

    button_style remove_style;
    remove_style.alpha = alpha;
    remove_style.disabled = item.voice.empty() || !ready;

    if (engine::ui::button(
            frame, widget_key("preset-voice-remove"), remove_box,
            engine::i18n::tr(engine::i18n::key::scriptVoiceDelete),
            remove_style)) {
        item.voice.clear();
        editor_game.presets_message[0] = '\0';
    }
}

} // namespace

void draw_presets_field(core::state &game, frame_state &frame,
                        const rect &content, const edit_metrics &metrics) {
    const row_boxes row = split_row(content, metrics.presets_top);

    field_label(frame, row.label,
                engine::i18n::tr(engine::i18n::key::presetsField));

    const float width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::presetsTitle)) +
        side_button_extra;

    if (engine::ui::button(
            frame, widget_key("char-presets"),
            {row.control.x, metrics.presets_top, width, engine::ui::row_height},

            engine::i18n::tr(engine::i18n::key::presetsTitle))) {
        open_presets_modal(game, frame);
    }
}

void draw_presets_modal(core::state &game, frame_state &frame, float opacity,
                        bool interactive) {
    core::character_editor_state &editor_game = game.character_editor;
    data::character *entry = editor::current_character(game);

    if (entry == nullptr || game.character_view == nullptr) {
        return;
    }

    character_state &view = *game.character_view;
    const float alpha = std::clamp(opacity, 0.0f, 1.0f);
    const bool ready = interactive && alpha >= 1.0f;
    const std::size_t count = entry->presets.size();

    if (count == 0) {
        view.preset_index = 0;
    } else if (view.preset_index >= count) {
        view.preset_index = count - 1;
    }

    text_style body_style = engine::ui::make_text_style(
        engine::ui::theme::body_size, engine::ui::theme::body_text);

    const float line = frame.text->line_height(body_style);

    text_style wrap_style = body_style;
    wrap_style.wrap = true;
    const float wrapped_line = frame.text->line_height(wrap_style);
    const float wrap_gap = std::max(0.0f, wrap_style.line_gap);

    const float default_speech =
        2.0f * engine::ui::text_box_padding_y +
        static_cast<float>(speech_lines) * wrapped_line +
        static_cast<float>(speech_lines - 1) * wrap_gap;

    const float min_speech =
        2.0f * engine::ui::text_box_padding_y +
        static_cast<float>(speech_min_lines) * wrapped_line +
        static_cast<float>(speech_min_lines - 1) * wrap_gap;

    const float fixed_body = engine::ui::row_height + body_gap + line +
                             field_gap + body_gap + engine::ui::row_height;

    float speech_height = default_speech;

    float height = dialog_content_top + fixed_body + speech_height +
                   message_gap + line + message_gap +
                   engine::ui::theme::modal_footer_height + dialog_padding +
                   engine::ui::theme::stroke;

    const float max_height = frame.dp_height - page_padding_y * 2.0f;

    if (height > max_height) {
        const float shrink =
            std::min(height - max_height, default_speech - min_speech);

        speech_height -= shrink;
        height -= shrink;
    }

    if (height > max_height && speech_height > 0.0f) {
        const float extra = std::min(height - max_height, speech_height);

        speech_height -= extra;
        height -= extra;
    }

    const float width =
        std::min(presets_panel_width, frame.dp_width - page_padding_x * 2.0f);

    const rect box{(frame.dp_width - width) * 0.5f,
                   (frame.dp_height - height) * 0.5f, width, height};

    engine::ui::modal_backdrop(frame, alpha);

    std::optional<input_block> guard;

    if (!ready) {
        guard.emplace(frame);
    }

    const rect content = dialog_panel(
        frame, box, engine::i18n::tr(engine::i18n::key::presetsTitle), alpha);

    const float footer_top =
        content.y + content.h - engine::ui::theme::modal_footer_height;

    const float message_top = footer_top - message_gap - line;
    const float body_bottom = message_top - message_gap;

    const char *message = editor_game.presets_message[0] != '\0'
                              ? editor_game.presets_message.data()
                              : "";

    const float list_width = content.w * list_share;

    const rect list_area{content.x, content.y, list_width,
                         std::max(0.0f, body_bottom - content.y)};

    const rect pane{content.x + list_width + column_gap, content.y,
                    std::max(0.0f, content.w - list_width - column_gap),
                    std::max(0.0f, body_bottom - content.y)};

    if (const std::optional<std::size_t> picked = draw_preset_names(
            game, frame, *entry, view, list_area, body_bottom, alpha, ready)) {
        view.preset_index = *picked;
        editor_game.presets_message[0] = '\0';
    }

    const std::size_t current = entry->presets.size();

    if (current == 0) {
        view.preset_index = 0;

        label(frame,

              {list_area.x, list_area.y + engine::ui::row_height + list_row_gap,
               list_area.w, line},

              engine::i18n::tr(engine::i18n::key::presetsEmpty), caption_size,
              engine::ui::theme::secondary.scaled_alpha(alpha));
    } else {
        if (view.preset_index >= current) {
            view.preset_index = current - 1;
        }

        if (pane.w > 0.0f) {
            draw_preset_detail(game, frame, *entry, view, pane, body_bottom,
                               alpha, ready);
        }
    }

    if (message[0] != '\0') {
        label(frame, {content.x, message_top, content.w, line}, message,

              engine::ui::theme::body_size,
              engine::ui::theme::error.scaled_alpha(alpha));
    }

    const dialog_action action =
        dialog_footer(frame,

                      {content.x, footer_top, content.w,
                       engine::ui::theme::modal_footer_height},

                      engine::i18n::tr(engine::i18n::key::commonConfirm),
                      engine::i18n::tr(engine::i18n::key::commonCancel), true,
                      true, alpha, widget_key("presets-dialog-confirm"),
                      widget_key("presets-dialog-cancel"));

    if (!ready) {
        return;
    }

    if (action == dialog_action::Confirm) {
        confirm_presets_modal(game);
    } else if (action == dialog_action::Cancel || escape_pressed(frame)) {
        close_presets_modal(game);
    }
}

} // namespace mano::game::ui
