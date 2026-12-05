#include "mano/game/ui/character_edit_form.h"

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

#include "mano/engine/core/utf8.h"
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
#include "mano/game/ui/cards.h"
#include "mano/game/ui/character_edit_layout.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/screen.h"
#include "mano/game/ui/screens.h"
#include "mano/game/ui/state.h"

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
constexpr float terms_panel_width = 640.0f;
constexpr float scrollbar_width = 10.0f;
constexpr float side_button_extra = 8.0f;
constexpr float checkbox_size = 24.0f;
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

constexpr std::array<std::string_view, 3> gender_keys{
    engine::i18n::key::genderMale, engine::i18n::key::genderFemale,
    engine::i18n::key::genderOther};

std::vector<std::string> gender_options() {
    std::vector<std::string> options;
    options.reserve(gender_keys.size());

    for (const std::string_view key : gender_keys) {
        options.emplace_back(engine::i18n::tr(key));
    }

    return options;
}

std::vector<std::string> tts_options() {
    std::vector<std::string> options;
    options.reserve(static_cast<std::size_t>(data::tts_language::Count));

    for (int index = 0; index < static_cast<int>(data::tts_language::Count);
         ++index) {
        options.emplace_back(
            data::tts_label(static_cast<data::tts_language>(index)));
    }

    return options;
}

std::string_view gender_label(int index) {
    if (index < 0 || static_cast<std::size_t>(index) >= gender_keys.size()) {
        return engine::i18n::tr(gender_keys.front());
    }

    return engine::i18n::tr(gender_keys[static_cast<std::size_t>(index)]);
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

    text_style style = engine::ui::make_text_style(
        18, engine::ui::theme::body_text, text_align::Center, box.h);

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

/** Draws centered text that may overflow its narrow column, so it must be
    painted after the widgets it overlaps. */
void centered_label(frame_state &frame, float center_x, const rect &row,
                    std::string_view text, int size, color tint) {
    const text_style style =
        engine::ui::make_text_style(size, engine::ui::theme::body_text);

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

    const text_style style = engine::ui::make_text_style(18, tint);

    frame.draw->push_clip(content);

    frame.text->draw(*frame.draw, text,

                     {content.x - state.scroll, content.y,
                      content.w + state.scroll, content.h},

                     style);
    frame.draw->pop_clip();
}

/** A dropdown keeps painting its option panel while it opens or closes, so its
    labels must exist then even though the button alone would not need them. */
bool dropdown_visible(frame_state &frame, widget_id id, bool open) {
    return open || frame.state(id).reveal > 0.0f;
}

/** Fills the localized `%s` of a message with the name the player typed. */
void report_name_error(core::state &game, std::string_view reason,
                       const std::string &name) {
    const std::string message = engine::i18n::format(reason, name.c_str());

    editor::set_message(game.character_editor.message.data(), message.c_str());
}

/** Commits the name field once it loses focus or its edit is submitted; the
    rename moves the folder and follows into every reference, or changes
    nothing and reports why. */
void commit_character_name(core::state &game, character_state &view,
                           data::character &entry) {
    // The field buffer is always null-terminated, so this avoids a copy on the
    // path that runs every frame the field is not focused.
    const std::string_view typed(view.name.data());

    std::array<char, data::name_capacity> stored{};
    store_text(stored.data(), stored.size(), entry.name);

    if (typed == std::string_view(stored.data())) {
        return;
    }

    const std::string_view value = engine::core::trim_ascii(typed);

    if (value == entry.name && value == entry.id) {
        return;
    }

    const std::string old_id = entry.id;

    std::vector<std::string> previous_sprites;

    if (value != entry.id) {
        previous_sprites.reserve(entry.expressions.size());

        for (const data::expression &item : entry.expressions) {
            previous_sprites.push_back(item.sprite);
        }
    }

    const std::string_view failure = data::character_rename(
        *game.data, game.character_editor.character_index, value);

    if (!failure.empty()) {
        report_name_error(game, failure, std::string(value));

        return;
    }

    game.character_editor.message[0] = '\0';

    // The rename moves the sprite files, so their textures are cached under
    // paths that nothing references again.
    for (const std::string &sprite : previous_sprites) {
        editor::forget_texture(game, sprite);
    }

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

    view.gender_index = std::clamp(static_cast<int>(entry.gender), 0,
                                   static_cast<int>(gender_keys.size()) - 1);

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

    const std::size_t count = entry->terms.size();
    const bool empty = count == 0;
    const bool at_capacity = count >= data::term_capacity;
    const bool has_notice = empty || at_capacity;

    const float line = frame.text->line_height(
        engine::ui::make_text_style(18, engine::ui::theme::secondary));

    const float notice_height = has_notice ? term_row_gap + line : 0.0f;

    const float header_row_height = engine::ui::row_height;
    const float row_pitch = term_row_gap + engine::ui::row_height;
    const float rows_height = static_cast<float>(count) * row_pitch;

    const float fixed_body = header_row_height + notice_height + message_gap +
                             engine::ui::theme::modal_footer_height;

    const float max_list_height = std::max(
        0.0f, frame.dp_height - page_padding_y * 2.0f - dialog_content_top -
                  dialog_padding - engine::ui::theme::stroke - fixed_body);

    const float list_height = std::min(rows_height, max_list_height);

    const float height = dialog_content_top + fixed_body + list_height +
                         dialog_padding + engine::ui::theme::stroke;

    const float alpha = std::clamp(opacity, 0.0f, 1.0f);
    const bool ready = interactive && alpha >= 1.0f;

    const rect box{(frame.dp_width - terms_panel_width) * 0.5f,
                   (frame.dp_height - height) * 0.5f, terms_panel_width,
                   height};

    engine::ui::modal_backdrop(frame, alpha);

    std::optional<input_block> guard;

    if (!ready) {
        guard.emplace(frame);
    }

    const rect content = dialog_panel(
        frame, box, engine::i18n::tr(engine::i18n::key::termsTitle), alpha);

    const float add_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::commonAdd)) +
        side_button_extra;

    engine::ui::button_style add_style;
    add_style.alpha = alpha;
    add_style.disabled = at_capacity;

    const rect add_box{content.right() - add_width, content.y, add_width,
                       header_row_height};

    if (engine::ui::button(frame, widget_key("terms-add"), add_box,
                           engine::i18n::tr(engine::i18n::key::commonAdd),
                           add_style)) {
        entry->term_add();
    }

    const float delete_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::commonDelete)) +
        side_button_extra;

    const float row_width = content.w - scrollbar_width;

    const float input_width =
        (row_width - delete_width - body_gap * 2.0f) * 0.5f;

    label(frame, {content.x, content.y, input_width, header_row_height},

          engine::i18n::tr(engine::i18n::key::termsSource), label_size,
          engine::ui::theme::secondary.scaled_alpha(alpha));

    label(frame,

          {content.x + input_width + body_gap, content.y, input_width,
           header_row_height},

          engine::i18n::tr(engine::i18n::key::termsTarget), label_size,
          engine::ui::theme::secondary.scaled_alpha(alpha));

    const rect list_box{content.x, content.y + header_row_height, content.w,
                        list_height};

    const bool scrollable = rows_height > list_height;

    if (scrollable) {
        // Rows hidden by the clip keep their hit boxes, so presses on the
        // labels above and the notice below must be claimed before the rows.
        engine::ui::pressable(
            frame, widget_key("terms-list-top"),
            {content.x, content.y, content.w, header_row_height},

            frame.state(widget_key("terms-list-top")), true);

        engine::ui::pressable(frame, widget_key("terms-list-bottom"),

                              {content.x, list_box.bottom(), content.w,
                               notice_height + message_gap},

                              frame.state(widget_key("terms-list-bottom")),
                              true);

        // A closed window keeps the scroll offset at its top, so the next term
        // list opens at the first row instead of somewhere mid-list.
        if (!game.character_editor.terms_modal_open) {
            widget_state &scroll = frame.state(widget_key("terms-scroll"));

            scroll.scroll = 0.0f;
            scroll.scroll_shown = 0.0f;
        }
    }

    float offset = 0.0f;

    if (count > 0) {
        offset = engine::ui::scroll_area(frame, widget_key("terms-scroll"),
                                         list_box, rows_height);
    }

    for (std::size_t index = 0; index < count; ++index) {
        const rect row{list_box.x,
                       list_box.y + term_row_gap +
                           static_cast<float>(index) * row_pitch - offset,
                       row_width, engine::ui::row_height};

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
    }

    if (count > 0) {
        engine::ui::scroll_area_end(frame, widget_key("terms-scroll"), list_box,
                                    rows_height, offset, alpha);
    }

    if (has_notice) {
        const rect notice{content.x, list_box.bottom() + term_row_gap,
                          content.w, line};

        label(frame, notice,
              engine::i18n::tr(empty ? engine::i18n::key::termsEmpty
                                     : engine::i18n::key::termsLimit),
              18, engine::ui::theme::secondary.scaled_alpha(alpha));
    }

    const float footer_top = list_box.bottom() + notice_height + message_gap;

    const dialog_action action =
        dialog_footer(frame,

                      {content.x, footer_top, content.w,
                       engine::ui::theme::modal_footer_height},

                      engine::i18n::tr(engine::i18n::key::commonOk),
                      engine::i18n::tr(engine::i18n::key::commonCancel), false,
                      true, alpha, widget_key("character-dialog-confirm"),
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
    const row_boxes humanoid_row = split_row(content, metrics.humanoid_top);
    const row_boxes tts_row = split_row(content, metrics.tts_top);

    field_label(frame, name_row.label,
                engine::i18n::tr(engine::i18n::key::characterName));

    field_label(frame, color_row.label,
                engine::i18n::tr(engine::i18n::key::characterThemeColor));

    field_label(frame, gender_row.label,
                engine::i18n::tr(engine::i18n::key::characterGender));

    field_label(frame, humanoid_row.label,
                engine::i18n::tr(engine::i18n::key::characterHumanoid));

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
        game.data->character_save(entry);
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

    const widget_id gender_id = widget_key("dd-gender");

    engine::ui::dropdown_button(frame, gender_id, gender_row.control,
                                gender_label(view.gender_index),
                                view.gender_open);

    panel.cover(view.gender_open, gender_row.control, gender_keys.size());

    const widget_id humanoid_row_id = widget_key("char-humanoid-row");

    if (engine::ui::pressable(frame, humanoid_row_id,

                              {content.x, metrics.humanoid_top, content.w,
                               engine::ui::row_height},

                              frame.state(humanoid_row_id), true)) {
        entry.humanoid = !entry.humanoid;
        game.data->character_save(entry);
    }

    engine::ui::checkbox(
        frame, widget_key("char-humanoid"),

        {humanoid_row.control.x,
         metrics.humanoid_top + (engine::ui::row_height - checkbox_size) * 0.5f,
         checkbox_size, checkbox_size},

        entry.humanoid);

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

    panel.cover(view.tts_open, tts_box,
                static_cast<std::size_t>(data::tts_language::Count));

    if (engine::ui::button(frame, widget_key("char-terms"), terms_box,
                           engine::i18n::tr(engine::i18n::key::terms))) {
        game.character_editor.terms_snapshot = entry.terms;
        game.character_editor.terms_modal_open = true;
        view.gender_open = false;
        view.tts_open = false;
    }

    if (dropdown_visible(frame, gender_id, view.gender_open)) {
        const std::vector<std::string> options = gender_options();

        if (dropdown_animated(frame, gender_id, gender_row.control, options,
                              view.gender_index, view.gender_open) >= 0) {
            entry.gender = static_cast<data::gender_kind>(view.gender_index);
            game.data->character_save(entry);
        }
    }

    if (dropdown_visible(frame, tts_id, view.tts_open)) {
        const std::vector<std::string> options = tts_options();

        if (dropdown_animated(frame, tts_id, tts_box, options, view.tts_index,
                              view.tts_open) >= 0) {
            entry.speech_language =
                static_cast<data::tts_language>(view.tts_index);

            game.data->character_save(entry);
        }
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
        const float line = frame.text->line_height(
            engine::ui::make_text_style(18, engine::ui::theme::secondary));

        label(frame,

              {content.x,
               metrics.fish_id_top + engine::ui::row_height + body_gap,
               content.w, line},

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
        game.data->character_save(*entry);
    }

    editor.terms_modal_open = false;
}

void confirm_terms_modal(core::state &game) {
    core::character_editor_state &editor = game.character_editor;

    if (!editor.terms_modal_open) {
        return;
    }

    if (data::character *entry = editor::current_character(game)) {
        game.data->character_save(*entry);
    }

    editor.terms_modal_open = false;
}

void update_dialogs(core::state &game, frame_state &frame,
                    character_state &view) {
    if (view.delete_modal.current > 0.0f) {
        const card_dialog_action action = draw_delete_modal(
            frame, view.delete_modal.current, game.delete_confirm_open,
            delete_confirm_text(game));

        if (action == card_dialog_action::Confirm) {
            editor::execute_delete(game);
            game.delete_confirm_open = false;
            view.expressions = reorder_list_view{};
            view.expressions_ready = false;
        } else if (action == card_dialog_action::Cancel) {
            game.delete_confirm_open = false;
        }
    }

    if (game.package_modal_active == core::package_modal::Message) {
        view.package_message_text = game.package_message;
    }

    if (view.package_message_modal.current > 0.0f) {
        const card_dialog_action action = draw_message_modal(
            frame, view.package_message_modal.current,
            game.package_modal_active == core::package_modal::Message,
            engine::i18n::tr(engine::i18n::key::dialogExportTitle),
            view.package_message_text);

        if (action != card_dialog_action::None) {
            core::close_package_modal(game);
        }
    }

    if (dialog_released(view.package_message_modal)) {
        view.package_message_text.clear();
    }
}

} // namespace mano::game::ui
