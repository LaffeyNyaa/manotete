#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <SDL3/SDL.h>

#include "mano/engine/i18n/locale.h"
#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/text_engine.h"
#include "mano/engine/ui/theme.h"
#include "mano/engine/ui/types.h"
#include "mano/engine/ui/widgets.h"

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/data/rename.h"
#include "mano/game/editor/editor.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/screen.h"
#include "mano/game/ui/screens.h"
#include "mano/game/ui/state.h"

#include "character_edit_shared.h"

namespace mano::game::ui {

namespace {

using engine::ui::color;
using engine::ui::corners;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_align;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;
using engine::ui::widget_state;

constexpr float channel_label_width = 24.0f;
constexpr float channel_input_width = 76.0f;
constexpr float channel_gap = 8.0f;
constexpr float term_row_gap = 8.0f;
constexpr float side_button_extra = 8.0f;
constexpr float terms_panel_width = 640.0f;
constexpr float hover_speed = 8.0f;
constexpr float press_speed = 14.0f;
constexpr int label_size = 16;

const color delete_background = engine::ui::rgb(0xA61C28);
const color delete_active = engine::ui::rgb(0x5E0A10);

/** The file name part of a path. */
std::string_view file_name(std::string_view path) {
    const std::size_t slash = path.find_last_of("/\\");

    return slash == std::string_view::npos ? path : path.substr(slash + 1);
}

std::vector<std::string> gender_options() {
    return {std::string(engine::i18n::tr(engine::i18n::key::genderMale)),
            std::string(engine::i18n::tr(engine::i18n::key::genderFemale)),
            std::string(engine::i18n::tr(engine::i18n::key::genderOther))};
}

std::vector<std::string> tts_options() {
    std::vector<std::string> options;

    for (int index = 0; index < static_cast<int>(data::tts_language::Count);
         ++index) {
        options.emplace_back(
            data::tts_label(static_cast<data::tts_language>(index)));
    }

    return options;
}

std::string_view gender_label(int index) {
    constexpr std::array<std::string_view, 3> keys{
        engine::i18n::key::genderMale, engine::i18n::key::genderFemale,
        engine::i18n::key::genderOther};

    if (index < 0 || static_cast<std::size_t>(index) >= keys.size()) {
        return engine::i18n::tr(keys.front());
    }

    return engine::i18n::tr(keys[static_cast<std::size_t>(index)]);
}

std::string_view tts_label_of(int index) {
    const int clamped =
        std::clamp(index, 0, static_cast<int>(data::tts_language::Count) - 1);

    return data::tts_label(static_cast<data::tts_language>(clamped));
}

/** Draws a button with the red danger face of the delete controls, faded with
    the modal around it. */
bool danger_button(frame_state &frame, widget_id id, const rect &box,
                   std::string_view label_text, float opacity) {
    widget_state &state = frame.state(id);
    const bool hot = frame.hot(box);

    state.hovered = hot;

    frame.approach(state.hover, hot ? 1.0f : 0.0f, hover_speed);

    const bool held = frame.mouse_down && frame.pressed_id == id;

    frame.approach(state.press, held ? 1.0f : 0.0f, press_speed);

    const float alpha = std::clamp(opacity, 0.0f, 1.0f);

    const color face =
        engine::ui::mix(engine::ui::mix(delete_background,
                                        engine::ui::theme::accent, state.hover),
                        delete_active, state.press);

    const corners radius{engine::ui::theme::control_radius};

    frame.draw->fill_rounded(box, face.scaled_alpha(alpha), radius);

    frame.draw->stroke(box, engine::ui::theme::accent_deep.scaled_alpha(alpha),
                       radius, engine::ui::theme::stroke);

    text_style style;
    style.size = 18;
    style.align = text_align::Center;
    style.line_height = box.h;
    style.tint = style.tint.scaled_alpha(alpha);

    frame.text->draw(*frame.draw, label_text, box, style);

    bool pressed = false;

    if (hot && frame.mouse_pressed && frame.pressed_id == 0) {
        frame.pressed_id = id;
    }

    if (frame.mouse_released && frame.pressed_id == id) {
        frame.pressed_id = 0;
        pressed = frame.hot(box);
    }

    return pressed;
}

/** The row geometry of the term modal. */
struct terms_metrics {
    float height = 0.0f;
};

terms_metrics measure_terms(const frame_state &frame, std::size_t terms,
                            bool has_notice) {
    text_style style;
    style.size = 18;
    const float line = frame.text->line_height(style);

    terms_metrics metrics;

    const float rows =
        static_cast<float>(terms) * (term_row_gap + engine::ui::row_height);

    const float notice = has_notice ? term_row_gap + line : 0.0f;

    const float body = term_row_gap + engine::ui::row_height + rows + notice +
                       message_gap + dialog_footer_height;

    metrics.height = 59.0f + body + dialog_padding + engine::ui::theme::stroke;

    return metrics;
}

/** Draws centered text that may overflow its narrow column, so it must be
    painted after the widgets it overlaps. */
void centered_label(frame_state &frame, float center_x, const rect &row,
                    std::string_view text, int size, color tint) {
    text_style style;
    style.size = static_cast<float>(size);
    const float width = frame.text->measure(text, style) + 4.0f;

    label(frame, {center_x - width * 0.5f, row.y, width, row.h}, text, size,
          tint, text_align::Center);
}

/** Draws the text of an input in a custom tint, since fields have one color. */
void tint_input_text(frame_state &frame, widget_id id, const rect &box,
                     std::string_view text, color tint) {
    if (text.empty()) {
        return;
    }

    engine::ui::widget_state &state = frame.state(id);
    const rect content = box.inset(12.0f, 5.0f, 12.0f, 5.0f);

    text_style style;
    style.size = 18;
    style.tint = tint;

    frame.draw->push_clip(content);

    frame.text->draw(*frame.draw, text,

                     {content.x - state.scroll, content.y,
                      content.w + state.scroll, content.h},

                     style);
    frame.draw->pop_clip();
}

/** The text the name field shows when it holds `stored`, so a stored name
    clipped to the field capacity is not mistaken for a pending edit. */
std::string shown_name(const std::string &stored) {
    std::array<char, data::name_capacity> buffer{};

    store_text(buffer.data(), buffer.size(), stored);

    return buffer_text(buffer.data(), buffer.size());
}

/** Fills the localized `%s` of a message with the name the player typed. */
void report_name_error(core::state &game, std::string_view reason,
                       const std::string &name) {
    const std::string format(engine::i18n::tr(reason));

    std::array<char, core::message_capacity> message{};

    SDL_snprintf(message.data(), message.size(), format.c_str(), name.c_str());
    editor::set_message(game.character_editor.message.data(), message.data());
}

/** Commits the name field once it loses focus or its edit is submitted; the
    rename moves the folder and follows into every reference, or changes
    nothing and reports why. */
void commit_character_name(core::state &game, character_state &view,
                           data::character &entry) {
    const std::string raw = buffer_text(view.name.data(), view.name.size());

    if (raw == shown_name(entry.name)) {
        return;
    }

    const std::string value = data::name_trim(raw);

    if (value == entry.name && value == entry.id) {
        return;
    }

    const std::string old_id = entry.id;

    const std::string_view failure = data::character_rename(
        *game.data, game.character_editor.character_index, value);

    if (!failure.empty()) {
        report_name_error(game, failure, value);

        return;
    }

    game.character_editor.message[0] = '\0';

    if (old_id != entry.id &&
        core::remap_lobby_character(game, old_id, entry.id)) {
        core::save_settings(game);
    }

    view.synced_id = entry.id;
    store_text(view.name.data(), view.name.size(), entry.name);
}

} // namespace

void sync_character(core::state &game, character_state &view,
                    const data::character &entry) {
    view.synced_character = game.character_editor.character_index;
    view.synced_id = entry.id;

    store_text(view.name.data(), view.name.size(), entry.name);

    const auto [red, green, blue] = entry.color;

    std::snprintf(view.red.data(), view.red.size(), "%u",
                  static_cast<unsigned>(red));

    std::snprintf(view.green.data(), view.green.size(), "%u",
                  static_cast<unsigned>(green));

    std::snprintf(view.blue.data(), view.blue.size(), "%u",
                  static_cast<unsigned>(blue));

    view.gender_index =
        std::clamp(static_cast<int>(entry.gender), 0,
                   static_cast<int>(gender_options().size()) - 1);

    view.tts_index =
        std::clamp(static_cast<int>(entry.speech_language), 0,
                   static_cast<int>(data::tts_language::Count) - 1);

    view.gender_open = false;
    view.tts_open = false;
    view.expressions = reorder_list_view{};
}

void draw_terms_modal(core::state &game, frame_state &frame, float opacity,
                      bool interactive) {
    data::character *entry = editor::current_character(game);

    if (entry == nullptr) {
        return;
    }

    const bool empty = entry->terms.empty();
    const bool at_capacity = entry->terms.size() >= data::term_capacity;

    const terms_metrics metrics =
        measure_terms(frame, entry->terms.size(), empty || at_capacity);

    const float alpha = std::clamp(opacity, 0.0f, 1.0f);
    const bool ready = interactive && alpha >= 1.0f;

    const rect box{(frame.dp_width - terms_panel_width) * 0.5f,
                   (frame.dp_height - metrics.height) * 0.5f, terms_panel_width,
                   metrics.height};

    engine::ui::modal_backdrop(frame, alpha);

    std::optional<input_block> guard;

    if (!ready) {
        guard.emplace(frame);
    }

    const rect content = dialog_panel(
        frame, box, engine::i18n::tr(engine::i18n::key::termsTitle), alpha);

    const float header_top = content.y + term_row_gap;

    const float add_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::commonAdd)) +
        side_button_extra;

    const float column_width = (content.w - add_width - body_gap) * 0.5f;

    label(frame, {content.x, header_top, column_width, engine::ui::row_height},

          engine::i18n::tr(engine::i18n::key::termsSource), label_size,
          engine::ui::theme::secondary.scaled_alpha(alpha));

    label(frame,

          {content.x + column_width, header_top, column_width,
           engine::ui::row_height},

          engine::i18n::tr(engine::i18n::key::termsTarget), label_size,
          engine::ui::theme::secondary.scaled_alpha(alpha));

    const rect add_box{content.right() - add_width, header_top, add_width,
                       engine::ui::row_height};

    engine::ui::button_style add_style;
    add_style.alpha = alpha;

    if (engine::ui::button(frame, widget_key("terms-add"), add_box,
                           engine::i18n::tr(engine::i18n::key::commonAdd),
                           add_style) &&
        !at_capacity) {
        entry->term_add();
    }

    const float delete_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::commonDelete)) +
        side_button_extra;

    const float input_width =
        (content.w - delete_width - body_gap * 2.0f) * 0.5f;

    float row_top = header_top + engine::ui::row_height;

    for (std::size_t index = 0; index < entry->terms.size(); ++index) {
        row_top += term_row_gap;
        const rect row{content.x, row_top, content.w, engine::ui::row_height};

        if (frame.hot(row)) {
            frame.draw->fill(
                row, engine::ui::theme::control_hover.scaled_alpha(alpha));
        }

        engine::ui::text_input(frame, widget_key("term-source", index),
                               {row.x, row.y, input_width, row.h},

                               entry->terms[index].source, 0, false, alpha);

        engine::ui::text_input(
            frame, widget_key("term-target", index),
            {row.x + input_width + body_gap, row.y, input_width, row.h},

            entry->terms[index].target, 0, false, alpha);

        const rect remove_box{row.x + (input_width + body_gap) * 2.0f, row.y,
                              delete_width, row.h};

        if (danger_button(frame, widget_key("term-delete", index), remove_box,
                          engine::i18n::tr(engine::i18n::key::commonDelete),
                          alpha)) {
            entry->term_remove(index);

            break;
        }

        row_top += engine::ui::row_height;
    }

    float footer_top = row_top + message_gap;

    if (empty || at_capacity) {
        text_style style;
        style.size = 18;
        const float line = frame.text->line_height(style);
        const rect notice{content.x, row_top + term_row_gap, content.w, line};

        label(frame, notice,
              engine::i18n::tr(empty ? engine::i18n::key::termsEmpty
                                     : engine::i18n::key::termsLimit),
              18, engine::ui::theme::secondary.scaled_alpha(alpha));

        footer_top = notice.bottom() + message_gap;
    }

    const dialog_action action = dialog_footer(
        frame, {content.x, footer_top, content.w, dialog_footer_height},

        engine::i18n::tr(engine::i18n::key::commonOk),
        engine::i18n::tr(engine::i18n::key::commonCancel), false, true, alpha,
        widget_key("character-dialog-confirm"),
        widget_key("character-dialog-cancel"));

    if (!ready) {
        return;
    }

    if (action == dialog_action::Confirm || enter_pressed(frame)) {
        confirm_terms_modal(game);
    } else if (action == dialog_action::Cancel || escape_pressed(frame)) {
        close_terms_modal(game);
    }
}

void draw_fields(core::state &game, frame_state &frame, character_state &view,
                 data::character &entry, const rect &content,
                 const edit_metrics &metrics, panel_block &panel) {
    const row_boxes name_row = split_row(content, metrics.name_top);
    const row_boxes color_row = split_row(content, metrics.color_top);
    const row_boxes gender_row = split_row(content, metrics.gender_top);
    const row_boxes tts_row = split_row(content, metrics.tts_top);

    field_label(frame, name_row.label,
                engine::i18n::tr(engine::i18n::key::characterName));

    field_label(frame, color_row.label,
                engine::i18n::tr(engine::i18n::key::characterThemeColor));

    field_label(frame, gender_row.label,
                engine::i18n::tr(engine::i18n::key::characterGender));

    field_label(frame, tts_row.label,
                engine::i18n::tr(engine::i18n::key::characterTtsLanguage));

    const widget_id name_id = widget_key("char-name");

    const engine::ui::text_input_result name_result =
        text_field(frame, name_id, name_row.control, view.name);

    if (name_result.submitted || !name_result.focused) {
        commit_character_name(game, view, entry);
    }

    tint_input_text(
        frame, name_id, name_row.control, view.name.data(),
        engine::ui::rgb((static_cast<std::uint32_t>(entry.color[0]) << 16) |
                        (static_cast<std::uint32_t>(entry.color[1]) << 8) |
                        entry.color[2]));

    struct channel {
        std::array<char, 4> &buffer;
        std::uint8_t &value;
        std::string_view label_key;
    };

    const std::array<channel, 3> channels{{
        {view.red, entry.color[0], engine::i18n::key::colorRed},
        {view.green, entry.color[1], engine::i18n::key::colorGreen},
        {view.blue, entry.color[2], engine::i18n::key::colorBlue},
    }};

    float x = color_row.control.x + channel_label_width;
    bool color_changed = false;

    for (std::size_t index = 0; index < channels.size(); ++index) {
        const channel &item = channels[index];

        if (text_field(frame, widget_key("char-channel", index),

                       {x, metrics.color_top, channel_input_width,
                        engine::ui::row_height},

                       item.buffer)
                .changed) {
            const int value = std::clamp(std::atoi(item.buffer.data()), 0, 255);

            if (item.value != value) {
                item.value = static_cast<std::uint8_t>(value);
                color_changed = true;
            }
        }

        x += channel_input_width + channel_label_width + channel_gap;
    }

    if (color_changed) {
        save_character(game, entry);
    }

    x = color_row.control.x;

    for (std::size_t index = 0; index < channels.size(); ++index) {
        centered_label(
            frame, x + channel_label_width * 0.5f,
            {x, metrics.color_top, channel_label_width, engine::ui::row_height},

            engine::i18n::tr(channels[index].label_key), label_size,
            engine::ui::theme::secondary);

        x += channel_label_width + channel_input_width + channel_gap;
    }

    const std::vector<std::string> genders = gender_options();
    const widget_id gender_id = widget_key("dd-gender");

    engine::ui::dropdown_button(frame, gender_id, gender_row.control,
                                gender_label(view.gender_index),
                                view.gender_open);

    panel.cover(view.gender_open, gender_row.control, genders.size());

    const std::vector<std::string> tts = tts_options();

    const float terms_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::terms)) +
        side_button_extra;

    const rect tts_box{tts_row.control.x, metrics.tts_top,
                       tts_row.control.w - terms_width - channel_gap,
                       engine::ui::row_height};

    const rect terms_box{tts_row.control.right() - terms_width, metrics.tts_top,
                         terms_width, engine::ui::row_height};

    const widget_id tts_id = widget_key("dd-tts");

    engine::ui::dropdown_button(frame, tts_id, tts_box,
                                tts_label_of(view.tts_index), view.tts_open);

    panel.cover(view.tts_open, tts_box, tts.size());

    if (engine::ui::button(frame, widget_key("char-terms"), terms_box,
                           engine::i18n::tr(engine::i18n::key::terms))) {
        game.character_editor.terms_snapshot = entry.terms;
        game.character_editor.terms_modal_open = true;
        view.gender_open = false;
        view.tts_open = false;
    }

    int selected_gender = view.gender_index;

    const int picked_gender =
        dropdown_animated(frame, gender_id, gender_row.control, genders,
                          selected_gender, view.gender_open);

    if (picked_gender >= 0) {
        view.gender_index = picked_gender;

        entry.gender = static_cast<data::gender_kind>(picked_gender);
        save_character(game, entry);
    }

    const int picked_tts = dropdown_animated(frame, tts_id, tts_box, tts,
                                             view.tts_index, view.tts_open);

    if (picked_tts >= 0) {
        view.tts_index = picked_tts;

        entry.speech_language = static_cast<data::tts_language>(picked_tts);
        save_character(game, entry);
    }
}

void draw_voice_sample(core::state &game, frame_state &frame,
                       const data::character &entry, const rect &content,
                       const edit_metrics &metrics) {
    const row_boxes voice_row = split_row(content, metrics.voice_top);

    field_label(frame, voice_row.label,
                engine::i18n::tr(engine::i18n::key::characterVoiceSample));

    const float import_width =
        button_width(
            frame, engine::i18n::tr(engine::i18n::key::characterImportVoice)) +
        side_button_extra;

    const rect import_box{voice_row.control.right() - import_width,
                          metrics.voice_top, import_width,
                          engine::ui::row_height};

    label(frame,

          {voice_row.control.x, metrics.voice_top,
           voice_row.control.w - import_width - channel_gap,
           engine::ui::row_height},

          entry.voice.empty()
              ? engine::i18n::tr(engine::i18n::key::labelNotSelected)
              : file_name(entry.voice),
          label_size, engine::ui::theme::secondary);

    if (engine::ui::button(
            frame, widget_key("char-voice-import"), import_box,
            engine::i18n::tr(engine::i18n::key::characterImportVoice))) {
        core::open_dialog(game, core::dialog_kind::CharacterVoice,
                          engine::i18n::key::filterAudio, "wav;mp3");
    }

    if (game.character_editor.message[0] != '\0') {
        text_style style;
        style.size = 18;
        const float line = frame.text->line_height(style);

        label(
            frame,
            {content.x, voice_row.control.bottom() + body_gap, content.w, line},

            game.character_editor.message.data(), 18,
            engine::ui::theme::secondary);
    }
}

void close_terms_modal(core::state &game) {
    core::character_editor_state &editor = game.character_editor;

    if (!editor.terms_modal_open) {
        return;
    }

    if (data::character *entry = editor::current_character(game)) {
        entry->terms = editor.terms_snapshot;
        save_character(game, *entry);
    }

    editor.terms_modal_open = false;

    if (game.character_view != nullptr) {
        game.character_view->term_scroll = 0.0f;
    }
}

void confirm_terms_modal(core::state &game) {
    core::character_editor_state &editor = game.character_editor;

    if (!editor.terms_modal_open) {
        return;
    }

    if (data::character *entry = editor::current_character(game)) {
        save_character(game, *entry);
    }

    editor.terms_modal_open = false;

    if (game.character_view != nullptr) {
        game.character_view->term_scroll = 0.0f;
    }
}

} // namespace mano::game::ui
