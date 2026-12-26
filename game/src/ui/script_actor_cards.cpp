#include "manotete/game/ui/script_actor_cards.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/card_surface.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_cast.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_edit_columns_actors_internal_types.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_edit_speaker_cards.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::detail {
namespace {
using engine::ui::make_text_style;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;
using script_edit::actor_field_place;
using script_edit::speaker_card_field_gap;
using script_edit::speaker_card_field_height;
using script_edit::speaker_card_header_gap;
using script_edit::speaker_card_header_height;
using script_edit::speaker_card_padding_bottom;
using script_edit::speaker_card_padding_top;
using script_edit::speaker_card_padding_x;
using script_edit::speaker_card_style;
using script_edit::speaker_expression_cache_limit;
using script_edit::speaker_label_gap;
using script_edit::speaker_lone_actor_position;
} // namespace

float script_actor_cards::actor_card_height() {
    return speaker_card_padding_top + speaker_card_padding_bottom +
           speaker_card_header_height + speaker_card_header_gap +
           (engine::ui::theme::stroke * 2.0F) +
           (static_cast<float>(script_edit::actor_fields) *
            speaker_card_field_height) +
           (static_cast<float>(script_edit::actor_fields - 1) *
            speaker_card_field_gap);
}

const std::vector<std::string> &
script_actor_cards::character_options(script_state &view, core::game &game) {
    const std::vector<script_cast::character_choice> choices =
        game.script_ui().character_choices();

    const std::string_view first =
        engine::i18n::tr(engine::i18n::key::scriptSelectCharacter);

    const std::uint64_t key = script_edit::character_list_key(first, choices);

    script_actor_options &lists = view.actor_options;

    if (lists.characters.empty() || lists.characters_key != key) {
        lists.characters = script_edit::character_list_options(first, choices);
        lists.characters_key = key;
    }

    return lists.characters;
}

const std::vector<std::string> &
script_actor_cards::position_options(script_state &view, std::size_t actors) {
    std::uint64_t key = engine::core::fnv1a(engine::i18n::locale::language());

    key = engine::core::fnv1a_bytes(&actors, sizeof(actors), {key});

    script_actor_options &lists = view.actor_options;

    if (lists.positions.empty() || lists.positions_key != key) {
        std::vector<std::string> options;

        if (actors <= 1) {
            options.emplace_back(
                engine::i18n::tr(engine::i18n::key::scriptSpeakerCenter));
        } else if (actors == 2) {
            options.emplace_back(
                engine::i18n::tr(engine::i18n::key::scriptSpeakerLeft));

            options.emplace_back(
                engine::i18n::tr(engine::i18n::key::scriptSpeakerRight));
        } else {
            options.emplace_back(
                engine::i18n::tr(engine::i18n::key::scriptSpeakerCenter));

            options.emplace_back(
                engine::i18n::tr(engine::i18n::key::scriptSpeakerLeft));

            options.emplace_back(
                engine::i18n::tr(engine::i18n::key::scriptSpeakerRight));
        }

        lists.positions = std::move(options);
        lists.positions_key = key;
    }

    return lists.positions;
}

const std::vector<std::string> &
script_actor_cards::expression_options(script_state &view, core::game &game,
                                       std::string_view character_id) {
    script_actor_options &lists = view.actor_options;

    if (character_id.empty()) {
        return lists.no_expressions;
    }

    std::vector<std::string> names =
        game.script_ui().expression_choices(character_id);

    std::uint64_t key = engine::core::fnv1a(engine::i18n::locale::language());

    key = engine::core::fnv1a(character_id, key);

    key = std::accumulate(names.begin(), names.end(), key,
                          [](std::uint64_t value, const std::string &name) {
                              return engine::core::fnv1a(name, value);
                          });

    for (const auto &entry : lists.expressions) {
        if (entry.first == key) {
            return entry.second;
        }
    }

    if (lists.expressions.size() < speaker_expression_cache_limit) {
        lists.expressions.reserve(speaker_expression_cache_limit);
        lists.expressions.emplace_back(key, std::move(names));
        return lists.expressions.back().second;
    }

    const std::size_t replaced = lists.expression_turn;

    lists.expressions.at(replaced).first = key;
    lists.expressions.at(replaced).second = std::move(names);
    lists.expression_turn = (replaced + 1) % speaker_expression_cache_limit;

    return lists.expressions.at(replaced).second;
}

/// The selected option of one card field; a field that shows a character's
/// expressions hands its list back through `expressions` because the dropdown
/// borrows it as its labels.
/// @param game Game services supplying state, settings and engine handles.
/// @param state Mutable state updated during the call.
/// @param actor Read-only data::script_actor borrowed for the call.
/// @param place Scene card whose opacity and box are derived.
/// @param expressions Borrowed std::vector<std::string> * pointer, or nullptr
/// when absent.
/// @return Computed count or index.
/// @throws std::bad_alloc when allocating state or buffers.
int script_actor_cards::field_selected(
    core::game &game, script_state &state, const data::script_actor &actor,
    const actor_field_place &place,
    const std::vector<std::string> *&expressions) {
    const std::size_t field = place.field;
    const std::size_t actors = place.actors;

    expressions = nullptr;

    if (field == 0) {
        const std::vector<script_cast::character_choice> choices =
            game.script_ui().character_choices();

        const auto found = std::ranges::find_if(
            choices, [&actor](const script_cast::character_choice &choice) {
                return choice.id == actor.character_id;
            });

        if (found == std::ranges::end(choices)) {
            return 0;
        }

        return static_cast<int>(found - choices.begin()) + 1;
    }

    if (field == 1) {
        expressions = &script_actor_cards::expression_options(
            state, game, actor.character_id);

        int selected = 0;

        for (std::size_t index = 0; index < expressions->size(); ++index) {
            if ((*expressions).at(index) == actor.expression) {
                selected = static_cast<int>(index);
            }
        }

        return selected;
    }

    if (actors == 2) {
        return actor.position == 2 ? 1 : 0;
    }

    return std::clamp(actor.position, 0, 2);
}

/// One labelled dropdown row of a speaker card; the picked index is applied by
/// `apply_actor_change`, which saves the script.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param state Mutable state updated during the call.
/// @param line Line whose speaker card is drawn.
/// @param row Zero-based row index.
/// @param place Scene card whose opacity and box are derived.
/// @param inner Read-only rect borrowed for the call.
/// @param field_y Scalar value in field y, in the units of the surrounding
/// layout.
/// @param style Visual style constants applied to the drawn widget.
/// @throws std::bad_alloc when allocating state or buffers.
void script_actor_cards::draw_field(core::game &game, frame &frame,
                                    script_state &state,
                                    data::script_line &line, std::size_t row,
                                    const actor_field_place &place,
                                    const rect &inner, float field_y,
                                    const speaker_card_style &style) {
    const std::size_t field = place.field;
    const std::size_t actors = place.actors;

    const rect field_box{
        .x = inner.x,
        .y = field_y,
        .w = inner.w,
        .h = speaker_card_field_height,
    };

    const float field_label_width = style.field_label_widths.at(field);

    frame.surfaces().text().draw(frame.surfaces().draw(),
                                 style.field_labels.at(field),
                                 {
                                     .x = field_box.x,
                                     .y = field_box.y,
                                     .w = field_label_width,
                                     .h = speaker_card_field_height,
                                 },
                                 style.field_label_style);

    const rect box{
        .x = field_box.x + field_label_width + speaker_label_gap,
        .y = field_box.y,
        .w = field_box.w - field_label_width - speaker_label_gap,
        .h = speaker_card_field_height,
    };

    const data::script_actor &actor = line.actors.at(row);

    const std::vector<std::string> *expressions = nullptr;

    const int selected = script_actor_cards::field_selected(game, state, actor,
                                                            place, expressions);

    const std::vector<std::string> *options_ptr = &*style.position_options;

    if (field == 0) {
        options_ptr = &*style.character_options;
    } else if (field == 1) {
        options_ptr = expressions;
    }

    const std::vector<std::string> &options = *options_ptr;

    bool &open = state.actor_open.at(row).at(field);

    script_edit::close_scrolled_dropdown({.view = style.view, .value_box = box},
                                         open);

    const bool was = open;

    const bool position_field = field == 2;

    script_edit::script_edit_chrome_helpers::chrome_dropdown(
        frame,
        widget_key("script-actor", (row * script_edit::actor_fields) + field),
        box, options, selected, open, style.alpha,
        [&game, row, field](int index) {
            game.script_ui().apply_actor_change({.row = row, .field = field},
                                                index);
        },
        !position_field || actors > 1, true,
        {
            .pad_left = 10.0F,
            .pad_right = 26.0F,
            .arrow_right = script_edit::arrow_margin_tight,
        },
        &state.dropdown_area);

    if (!was && open) {
        script_edit::script_edit_panels_helpers::close_dropdowns(state, &open);
    }
}

/// Draws one speaker card and reports whether it was removed, which stops the
/// column from laying out the cards that shifted up.
/// @param game Game services supplying state, settings and engine handles.
/// @param frame Current UI frame whose surface draws the widgets.
/// @param state Mutable state updated during the call.
/// @param line Line whose speaker card is drawn.
/// @param row Zero-based row index.
/// @param actors Number of speaker cards on the line.
/// @param style Visual style constants applied to the drawn widget.
/// @param content Inner content rectangle, excluding panel padding.
/// @param y Vertical cursor in logical pixels, advanced by the call.
/// @return True when the card was removed; false otherwise.
/// @throws std::bad_alloc when allocating state or buffers.
bool script_actor_cards::draw_card(core::game &game, frame &frame,
                                   script_state &state, data::script_line &line,
                                   std::size_t row, std::size_t actors,
                                   const speaker_card_style &style,
                                   const rect &content, float y) {
    const rect card{
        .x = content.x,
        .y = y,
        .w = content.w,
        .h = script_actor_cards::actor_card_height(),
    };

    card_surface_helpers::draw_card_face(
        frame, card_geometry_flush(card, 10.0F), {.opacity = style.alpha});

    const rect inner =
        card.inset(speaker_card_padding_x + engine::ui::theme::stroke,
                   speaker_card_padding_top + engine::ui::theme::stroke,
                   speaker_card_padding_x + engine::ui::theme::stroke,
                   speaker_card_padding_bottom + engine::ui::theme::stroke);

    std::string title{
        engine::i18n::tr(engine::i18n::key::scriptSpeakerCharacter)};

    title += ' ';
    title += std::to_string(row + 1);

    frame.surfaces().text().draw(frame.surfaces().draw(), title,
                                 {
                                     .x = inner.x,
                                     .y = inner.y,
                                     .w = inner.w,
                                     .h = speaker_card_header_height,
                                 },
                                 style.title_style);

    const rect remove_box{
        .x = inner.right() - style.remove_width,
        .y = inner.y,
        .w = style.remove_width,
        .h = speaker_card_header_height,
    };

    const widget_id remove_id = widget_key("script-actor-remove", row);

    if (script_edit::script_edit_chrome_helpers::chrome_button(
            frame, remove_id, remove_box, style.remove_label, style.alpha,
            {.danger = true, .enabled = true})) {
        line.actors.erase(line.actors.begin() +
                          static_cast<std::ptrdiff_t>(row));

        if (line.actors.size() == 1) {
            line.actors.front().position = speaker_lone_actor_position;
        }

        state.actor_open.fill({});
        game.script_ui().save_script();

        return true;
    }

    float field_y =
        inner.y + speaker_card_header_height + speaker_card_header_gap;

    for (std::size_t field = 0; field < script_edit::actor_fields; ++field) {
        script_actor_cards::draw_field(game, frame, state, line, row,
                                       {.field = field, .actors = actors},
                                       inner, field_y, style);

        field_y += speaker_card_field_height + speaker_card_field_gap;
    }

    return false;
}

void script_actor_cards::draw_speaker_cards(core::game &game, frame &frame,
                                            script_state &state,
                                            data::script_line &line,
                                            std::size_t actors,
                                            const speaker_card_style &style,
                                            const rect &content, float &y) {
    for (std::size_t row = 0; row < actors; ++row) {
        if (script_actor_cards::draw_card(game, frame, state, line, row, actors,
                                          style, content, y)) {
            break;
        }

        y += script_edit::actor_card_band_height();
    }
}
} // namespace manotete::game::ui::detail
