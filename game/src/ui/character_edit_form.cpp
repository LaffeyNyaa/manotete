#include "manotete/game/ui/character_edit_form.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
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
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/rename.h"
#include "manotete/game/editor/editor.h"
#include "manotete/game/ui/cards.h"
#include "manotete/game/ui/character_edit_layout.h"
#include "manotete/game/ui/editor_host.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/screen_host.h"
#include "manotete/game/ui/screens.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
namespace {
struct character_edit_form_local {
    static void commit_character_name(core::game &game, character_state &view,
                                      data::character &entry);

    static void tint_input_text(frame &frame, widget_id id, const rect &box,
                                std::string_view text, color tint);

    static void sync_option_labels(character_state &view);

    static void draw_labels(frame &frame, const row_boxes &name_row,
                            const row_boxes &color_row,
                            const row_boxes &gender_row,
                            const row_boxes &tts_row);

    static void draw_name_and_color(core::game &game, frame &frame,
                                    character_state &view,
                                    data::character &entry,
                                    const row_boxes &name_row,
                                    const row_boxes &color_row,
                                    const edit_metrics &metrics);

    static void draw_gender_dropdown(core::game &game, frame &frame,
                                     character_state &view,
                                     data::character &entry,
                                     const row_boxes &gender_row,
                                     panel_block &panel);

    static void
    draw_tts_and_terms(core::game &game, frame &frame, character_state &view,
                       data::character &entry, const row_boxes &tts_row,
                       const edit_metrics &metrics, panel_block &panel);
};
} // namespace
} // namespace manotete::game::ui

namespace manotete::game::ui {
namespace {
using engine::ui::color;
using engine::ui::frame;
using engine::ui::rect;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;
using engine::ui::widget_state;

constexpr float channel_gap = 8.0F;
constexpr float side_button_extra = 8.0F;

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

/// Draws the text of an input in a custom tint, since fields have one color.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param id Widget identifier carrying pressed state across frames.
/// @param box Rectangle the widget occupies in logical pixels.
/// @param text Borrowed UTF-8 text; must outlive the call.
/// @param tint Borrowed color supplied by the caller.
/// @throws std::bad_alloc when drawing, formatting or allocating state.
void character_edit_form_local::tint_input_text(frame &frame, widget_id id,
                                                const rect &box,
                                                std::string_view text,
                                                color tint) {
    if (text.empty()) {
        return;
    }

    widget_state &state = frame.state(id);
    const rect content = box.inset(12.0F, 5.0F, 12.0F, 5.0F);

    const text_style style =
        engine::ui::make_text_style(engine::ui::theme::body_size, tint);

    frame.surfaces().draw().push_clip(content);

    frame.surfaces().text().draw(frame.surfaces().draw(), text,
                                 {
                                     .x = content.x - state.scroll,
                                     .y = content.y,
                                     .w = content.w + state.scroll,
                                     .h = content.h,
                                 },
                                 style);

    frame.surfaces().draw().pop_clip();
}

/// The gender and TTS dropdown labels, rebuilt only when the language changes;
/// the dropdown panel asks for them every frame it stays open.
/// @param view View state read and updated for this frame.
/// @throws std::bad_alloc when allocating state or buffers.
void character_edit_form_local::sync_option_labels(character_state &view) {
    const std::string_view language = engine::i18n::locale::language();

    if (view.options_language == language && view.gender_options != nullptr &&
        view.tts_options != nullptr) {
        return;
    }

    view.options_language = language;

    view.gender_options =
        std::make_shared<const std::vector<std::string>>(gender_options());

    view.tts_options =
        std::make_shared<const std::vector<std::string>>(tts_options());
}

/// Commits the name field once it loses focus or its edit is submitted; the
/// rename moves the folder and follows into every reference, or changes
/// nothing, puts the stored name back and reports why in the error dialog.
/// @param game Game services supplying state, settings and engine handles.
/// @param view View state read and updated for this frame.
/// @param entry Single element of the caller's collection, read only.
/// @throws std::bad_alloc when allocating state or buffers.
void character_edit_form_local::commit_character_name(core::game &game,
                                                      character_state &view,
                                                      data::character &entry) {
    std::array<char, data::name_capacity> stored{};
    store_text(stored, entry.name);

    std::vector<std::string> previous_sprites;

    (void)game.screens_ui().commit_rename_field({
        .buffer = view.name,
        .inline_message = game.character_editor().message,
        .stored = std::string_view(stored.data()),
        .stored_name = entry.name,
        .stored_id = entry.id,
        .title_key = engine::i18n::key::characterEdit,
        .rename =
            [&game, &entry, &previous_sprites](std::string_view value) {
                if (value != entry.id) {
                    previous_sprites.reserve(entry.expressions.size());

                    std::ranges::transform(entry.expressions,
                                           std::back_inserter(previous_sprites),
                                           [](const data::expression &item) {
                                               return item.sprite;
                                           });
                }

                return data::store::character_rename(
                    *game.data(), game.character_editor().character_index,
                    value);
            },
        .succeeded =
            [&game, &view, &entry, &previous_sprites](std::string_view old_id) {
                // The rename moves the sprite files, so their textures are
                // cached under paths that nothing references again.
                std::ranges::for_each(previous_sprites,
                                      [&game](const std::string &sprite) {
                                          game.forget_texture(sprite);
                                      });

                if (old_id != entry.id &&
                    game.remap_lobby_character(old_id, entry.id)) {
                    game.save_settings();
                }

                view.synced_id = entry.id;
                store_text(view.name, entry.name);
            },
    });
}
} // namespace

void ui::editor_host::sync_character(character_state &view,
                                     const data::character &entry) const {
    core::game &game = owner();
    view.synced_character = game.character_editor().character_index;
    view.synced_id = entry.id;

    store_text(view.name, entry.name);

    const auto [red, green, blue] = entry.color;

    store_formatted(view.red, "{}", static_cast<unsigned>(red));

    store_formatted(view.green, "{}", static_cast<unsigned>(green));

    store_formatted(view.blue, "{}", static_cast<unsigned>(blue));

    view.gender_index = std::clamp(static_cast<int>(entry.gender), 0,
                                   static_cast<int>(gender_keys.size()) - 1);

    view.tts_index =
        std::clamp(static_cast<int>(entry.speech_language), 0,
                   static_cast<int>(data::tts_language::Count) - 1);

    view.gender_open = false;
    view.tts_open = false;
    view.expressions = reorder_list_view{};
}

void character_edit_form_local::draw_labels(frame &frame,
                                            const row_boxes &name_row,
                                            const row_boxes &color_row,
                                            const row_boxes &gender_row,
                                            const row_boxes &tts_row) {
    screen_helpers::field_label(
        frame, name_row.label,
        engine::i18n::tr(engine::i18n::key::characterName));

    screen_helpers::field_label(
        frame, color_row.label,
        engine::i18n::tr(engine::i18n::key::characterThemeColor));

    screen_helpers::field_label(
        frame, gender_row.label,
        engine::i18n::tr(engine::i18n::key::characterGender));

    screen_helpers::field_label(
        frame, tts_row.label,
        engine::i18n::tr(engine::i18n::key::characterTtsLanguage));
}

void character_edit_form_local::draw_name_and_color(
    core::game &game, frame &frame, character_state &view,
    data::character &entry, const row_boxes &name_row,
    const row_boxes &color_row, const edit_metrics &metrics) {
    const widget_id name_id = widget_key("char-name");

    const engine::ui::text_input_result name_result =
        screen_helpers::text_field(frame, name_id, name_row.control,
                                   game.field_texts(), view.name);

    if (name_result.submitted) {
        frame.consume_key(SDLK_RETURN);
        frame.consume_key(SDLK_KP_ENTER);
    }

    tint_input_text(
        frame, name_id, name_row.control, view.name.data(),
        engine::ui::rgb((static_cast<std::uint32_t>(entry.color.at(0)) << 16U) |
                        (static_cast<std::uint32_t>(entry.color.at(1)) << 8U) |
                        static_cast<std::uint32_t>(entry.color.at(2))));

    if (name_result.submitted || !name_result.focused) {
        commit_character_name(game, view, entry);
    }

    game.editors_ui().draw_color_channels(frame, view, entry, color_row.control,
                                          metrics.color_top);
}

void character_edit_form_local::draw_gender_dropdown(
    core::game &game, frame &frame, character_state &view,
    data::character &entry, const row_boxes &gender_row, panel_block &panel) {
    sync_option_labels(view);

    dropdown_state gender{
        .open = view.gender_open,
        .selected = view.gender_index,
    };

    form_helpers::dropdown_field(
        frame, widget_key("dd-gender"), gender_row.control,
        [&view] { return view.gender_options; }, gender,
        [&entry, &game](int index) {
            entry.gender = static_cast<data::gender_kind>(index);
            std::ignore = game.data()->character_save(entry);
        },
        &panel,
        {
            .shown = gender_label,
            .before_panel = {},
            .enabled = true,
            .opacity = 1.0F,
        });

    view.gender_open = gender.open;
    view.gender_index = static_cast<int>(gender.selected.value_or(0));
}

void character_edit_form_local::draw_tts_and_terms(
    core::game &game, frame &frame, character_state &view,
    data::character &entry, const row_boxes &tts_row,
    const edit_metrics &metrics, panel_block &panel) {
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

    dropdown_state tts{.open = view.tts_open, .selected = view.tts_index};

    form_helpers::dropdown_field(
        frame, widget_key("dd-tts"), tts_box,
        [&view] { return view.tts_options; }, tts,
        [&entry, &game](int index) {
            entry.speech_language = static_cast<data::tts_language>(index);
            std::ignore = game.data()->character_save(entry);
        },
        &panel,
        {
            .shown = tts_label_of,
            .before_panel = {},
            .enabled = true,
            .opacity = 1.0F,
        });

    view.tts_open = tts.open;
    view.tts_index = static_cast<int>(tts.selected.value_or(0));

    if (frame.buttons().button(widget_key("char-terms"), terms_box,
                               engine::i18n::tr(engine::i18n::key::terms))) {
        game.character_editor().terms_snapshot = entry.terms;
        game.character_editor().terms_modal_open = true;
        view.gender_open = false;
        view.tts_open = false;
    }
}

void ui::editor_host::draw_fields(frame &frame, character_state &view,
                                  data::character &entry, const rect &content,
                                  const edit_metrics &metrics,
                                  panel_block &panel) const {
    core::game &game = owner();
    const row_boxes name_row = split_row(content, metrics.name_top);
    const row_boxes color_row = split_row(content, metrics.color_top);
    const row_boxes gender_row = split_row(content, metrics.gender_top);
    const row_boxes tts_row = split_row(content, metrics.tts_top);

    character_edit_form_local::draw_labels(frame, name_row, color_row,
                                           gender_row, tts_row);

    character_edit_form_local::draw_name_and_color(
        game, frame, view, entry, name_row, color_row, metrics);

    character_edit_form_local::draw_gender_dropdown(game, frame, view, entry,
                                                    gender_row, panel);

    character_edit_form_local::draw_tts_and_terms(game, frame, view, entry,
                                                  tts_row, metrics, panel);
}
} // namespace manotete::game::ui
