#include "manotete/game/ui/character_edit_form.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include <SDL3/SDL.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/rename.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/character_edit_layout.h"
#include "manotete/game/ui/error_report.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
using engine::ui::color;
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;
using engine::ui::widget_state;

constexpr float channel_gap = 8.0f;
constexpr float side_button_extra = 8.0f;
constexpr float checkbox_size = 24.0f;

constexpr std::array<std::string_view, 3> gender_keys{
    engine::i18n::key::genderMale,
    engine::i18n::key::genderFemale,
    engine::i18n::key::genderOther,
};

std::vector<std::string> gender_options() {
    std::vector<std::string> options;
    options.reserve(gender_keys.size());

    std::ranges::transform(gender_keys, std::back_inserter(options),
                           [](std::string_view key) {
                               return std::string(engine::i18n::tr(key));
                           });

    return options;
}

std::vector<std::string> tts_options() {
    std::vector<std::string> options;
    options.reserve(static_cast<std::size_t>(data::tts_language::Count));

    std::ranges::transform(
        std::views::iota(0, static_cast<int>(data::tts_language::Count)),
        std::back_inserter(options), [](int index) {
            return std::string(
                data::tts_label(static_cast<data::tts_language>(index)));
        });

    return options;
}

std::string_view gender_label(int index) {
    if (index < 0 || static_cast<std::size_t>(index) >= gender_keys.size()) {
        return engine::i18n::tr(gender_keys.front());
    }

    return engine::i18n::tr(gender_keys.at(static_cast<std::size_t>(index)));
}

std::string_view tts_label_of(int index) {
    const int clamped =
        std::clamp(index, 0, static_cast<int>(data::tts_language::Count) - 1);

    return data::tts_label(static_cast<data::tts_language>(clamped));
}

/** Draws the text of an input in a custom tint, since fields have one color. */
void tint_input_text(frame_state &frame, widget_id id, const rect &box,
                     std::string_view text, color tint) {
    if (text.empty()) {
        return;
    }

    widget_state &state = frame.state(id);
    const rect content = box.inset(12.0f, 5.0f, 12.0f, 5.0f);

    const text_style style = engine::ui::make_text_style(18, tint);

    frame.draw->push_clip(content);

    frame.text->draw(*frame.draw, text,
                     {
                         .x = content.x - state.scroll,
                         .y = content.y,
                         .w = content.w + state.scroll,
                         .h = content.h,
                     },
                     style);

    frame.draw->pop_clip();
}

/** A dropdown keeps painting its option panel while it opens or closes, so its
    labels must exist then even though the button alone would not need them. */
bool dropdown_visible(frame_state &frame, widget_id id, bool open) {
    return open || frame.state(id).reveal > 0.0f;
}

/** Shows the localized reason a rename was rejected in the shared error dialog
    and clears the inline message, which remains for the editor's other
    failures: the field is already back to the stored name, so a line about the
    rejected text would point at text the player can no longer see. */
void report_name_error(core::state &game, std::string_view reason,
                       const std::string &name) {
    game.character_editor.message.at(0) = '\0';

    const std::string title(engine::i18n::tr(engine::i18n::key::characterEdit));

    const std::string message = engine::i18n::format(reason, name.c_str());

    show_error(game, title, message);
}

/** Commits the name field once it loses focus or its edit is submitted; the
    rename moves the folder and follows into every reference, or changes
    nothing, puts the stored name back and reports why in the error dialog. */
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

        std::ranges::transform(
            entry.expressions, std::back_inserter(previous_sprites),
            [](const data::expression &item) { return item.sprite; });
    }

    const std::string_view failure = data::character_rename(
        *game.data, game.character_editor.character_index, value);

    if (!failure.empty()) {
        store_text(view.name.data(), view.name.size(), entry.name);

        report_name_error(game, failure, std::string(value));

        return;
    }

    game.character_editor.message.at(0) = '\0';

    // The rename moves the sprite files, so their textures are cached under
    // paths that nothing references again.
    std::ranges::for_each(previous_sprites, [&game](const std::string &sprite) {
        editor::forget_texture(game, sprite);
    });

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

    store_formatted(view.red.data(), view.red.size(), "{}",
                    static_cast<unsigned>(red));

    store_formatted(view.green.data(), view.green.size(), "{}",
                    static_cast<unsigned>(green));

    store_formatted(view.blue.data(), view.blue.size(), "{}",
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

    const engine::ui::text_input_result name_result = text_field(
        frame, name_id, name_row.control, game.field_texts, view.name);

    if (name_result.submitted) {
        frame.consume_key(SDLK_RETURN);
        frame.consume_key(SDLK_KP_ENTER);
    }

    tint_input_text(
        frame, name_id, name_row.control, view.name.data(),
        engine::ui::rgb((static_cast<std::uint32_t>(entry.color.at(0)) << 16u) |
                        (static_cast<std::uint32_t>(entry.color.at(1)) << 8u) |
                        static_cast<std::uint32_t>(entry.color.at(2))));

    if (name_result.submitted || !name_result.focused) {
        commit_character_name(game, view, entry);
    }

    draw_color_channels(game, frame, view, entry, color_row.control,
                        metrics.color_top);

    const widget_id gender_id = widget_key("dd-gender");

    engine::ui::dropdown_button(frame, gender_id, gender_row.control,
                                gender_label(view.gender_index),
                                view.gender_open);

    panel.cover(view.gender_open, gender_row.control, gender_keys.size());

    const widget_id humanoid_row_id = widget_key("char-humanoid-row");

    if (engine::ui::pressable(frame, humanoid_row_id,
                              {
                                  .x = content.x,
                                  .y = metrics.humanoid_top,
                                  .w = content.w,
                                  .h = engine::ui::row_height,
                              },
                              frame.state(humanoid_row_id), true)) {
        entry.humanoid = !entry.humanoid;
        std::ignore = game.data->character_save(entry);
    }

    engine::ui::checkbox(
        frame, widget_key("char-humanoid"),
        {
            .x = humanoid_row.control.x,
            .y = metrics.humanoid_top +
                 ((engine::ui::row_height - checkbox_size) * 0.5f),
            .w = checkbox_size,
            .h = checkbox_size,
        },
        entry.humanoid);

    const float terms_width =
        button_width(frame, engine::i18n::tr(engine::i18n::key::terms)) +
        side_button_extra;

    const rect tts_box{
        .x = tts_row.control.x,
        .y = metrics.tts_top,
        .w = tts_row.control.w - terms_width - channel_gap,
        .h = engine::ui::row_height,
    };

    const rect terms_box{
        .x = tts_row.control.right() - terms_width,
        .y = metrics.tts_top,
        .w = terms_width,
        .h = engine::ui::row_height,
    };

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

        dropdown_state gender{
            .open = view.gender_open,
            .selected = view.gender_index,
        };

        if (dropdown_animated(frame, gender_id, gender_row.control, options,
                              gender) >= 0) {
            entry.gender = static_cast<data::gender_kind>(gender.selected);
            std::ignore = game.data->character_save(entry);
        }

        view.gender_open = gender.open;
        view.gender_index = gender.selected;
    }

    if (dropdown_visible(frame, tts_id, view.tts_open)) {
        const std::vector<std::string> options = tts_options();

        dropdown_state tts{.open = view.tts_open, .selected = view.tts_index};

        if (dropdown_animated(frame, tts_id, tts_box, options, tts) >= 0) {
            entry.speech_language =
                static_cast<data::tts_language>(tts.selected);

            std::ignore = game.data->character_save(entry);
        }

        view.tts_open = tts.open;
        view.tts_index = tts.selected;
    }
}
} // namespace manotete::game::ui
