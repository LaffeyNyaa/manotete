#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <numeric>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/engine/core/hash.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_edit_speaker_cards.h"

namespace manotete::game::ui::script_edit {
std::uint64_t
character_list_key(std::string_view first,
                   const std::vector<data::character> &characters) {
    std::uint64_t key = engine::core::fnv1a(engine::i18n::language());

    key = engine::core::fnv1a(first, key);

    return std::accumulate(
        characters.begin(), characters.end(), key,
        [](std::uint64_t value, const data::character &character) {
            return engine::core::fnv1a(
                character.name, engine::core::fnv1a(character.id, value));
        });
}

std::vector<std::string>
character_list_options(std::string_view first,
                       const std::vector<data::character> &characters) {
    std::vector<std::string> options;

    options.reserve(characters.size() + 1);

    options.emplace_back(first);

    std::ranges::transform(
        characters, std::back_inserter(options),
        [](const data::character &character) { return character.name; });

    return options;
}

namespace {
using engine::ui::corners;
using engine::ui::make_text_style;
using engine::ui::text_style;
using engine::ui::widget_id;
using engine::ui::widget_key;

constexpr float label_gap = 8.0f;
constexpr float card_padding_x = 12.0f;
constexpr float card_padding_top = 10.0f;
constexpr float card_padding_bottom = 12.0f;
constexpr float card_header_height = 38.0f;
constexpr float card_header_gap = 8.0f;
constexpr float card_field_height = 37.5f;
constexpr float card_field_gap = 6.0f;
constexpr float card_margin_bottom = 12.0f;
constexpr float add_button_padding = 14.0f;
constexpr float add_button_height = 36.0f;
constexpr float add_button_margin_top = 8.0f;
constexpr float left_padding_bottom = 14.0f;

/** How many characters' expression lists the speaker cards keep at once; the
    stage shows at most three speakers, so the cache survives a line that mixes
    their expressions without evicting one still on screen. */
constexpr std::size_t actor_expression_cache_limit = 8;

/** Position encoding of the center slot; a lone actor always stores it so the
    data matches the single option its disabled dropdown shows. */
constexpr int lone_actor_position = 0;

float actor_card_height() {
    return card_padding_top + card_padding_bottom + card_header_height +
           card_header_gap + (engine::ui::theme::stroke * 2.0f) +
           (static_cast<float>(actor_fields) * card_field_height) +
           (static_cast<float>(actor_fields - 1) * card_field_gap);
}

const std::vector<std::string> &actor_character_options(script_state &view,
                                                        core::state &game) {
    const std::vector<data::character> &characters = game.data->characters();

    const std::string_view first =
        engine::i18n::tr(engine::i18n::key::scriptSelectCharacter);

    const std::uint64_t key = character_list_key(first, characters);

    script_actor_options &lists = view.actor_options;

    if (lists.characters.empty() || lists.characters_key != key) {
        lists.characters = character_list_options(first, characters);
        lists.characters_key = key;
    }

    return lists.characters;
}

const std::vector<std::string> &actor_position_options(script_state &view,
                                                       std::size_t actors) {
    std::uint64_t key = engine::core::fnv1a(engine::i18n::language());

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
actor_expression_options(script_state &view, const data::character *character) {
    script_actor_options &lists = view.actor_options;

    if (character == nullptr) {
        return lists.no_expressions;
    }

    std::uint64_t key = engine::core::fnv1a(engine::i18n::language());

    key = engine::core::fnv1a(character->id, key);

    key = std::accumulate(
        character->expressions.begin(), character->expressions.end(), key,
        [](std::uint64_t value, const data::expression &expression) {
            return engine::core::fnv1a(expression.name, value);
        });

    for (const auto &entry : lists.expressions) {
        if (entry.first == key) {
            return entry.second;
        }
    }

    std::vector<std::string> options;

    options.reserve(character->expressions.size());

    std::ranges::transform(
        character->expressions, std::back_inserter(options),
        [](const data::expression &expression) { return expression.name; });

    if (lists.expressions.size() < actor_expression_cache_limit) {
        lists.expressions.reserve(actor_expression_cache_limit);
        lists.expressions.emplace_back(key, std::move(options));
        return lists.expressions.back().second;
    }

    const std::size_t replaced = lists.expression_turn;

    lists.expressions.at(replaced).first = key;
    lists.expressions.at(replaced).second = std::move(options);
    lists.expression_turn = (replaced + 1) % actor_expression_cache_limit;

    return lists.expressions.at(replaced).second;
}

/** Which dropdown of a speaker card is drawn: the field index and how many
    actors stand on the line, which together decide its options. A struct so the
    two counts cannot trade places. */
struct actor_field_place {
    std::size_t field = 0;
    std::size_t actors = 0;
};

/** The selected option of one card field; a field that shows a character's
    expressions hands its list back through `expressions` because the dropdown
    borrows it as its labels. */
int actor_field_selected(core::state &game, script_state &state,
                         const data::script_actor &actor,
                         const actor_field_place &place,
                         const std::vector<std::string> *&expressions) {
    const std::size_t field = place.field;
    const std::size_t actors = place.actors;

    expressions = nullptr;

    if (field == 0) {
        const std::vector<data::character> &characters =
            game.data->characters();

        const auto found = std::ranges::find_if(
            characters, [&actor](const data::character &character) {
                return character.id == actor.character_id;
            });

        if (found == std::ranges::end(characters)) {
            return 0;
        }

        return static_cast<int>(found - characters.begin()) + 1;
    }

    if (field == 1) {
        expressions = &actor_expression_options(
            state, character_by_id(game, actor.character_id));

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

/** Everything one speaker card needs that is measured once per column draw. */
struct speaker_card_style {
    std::array<std::string_view, actor_fields> field_labels;
    std::array<float, actor_fields> field_label_widths;
    const std::vector<std::string> *character_options;
    const std::vector<std::string> *position_options;
    text_style field_label_style;
    text_style title_style;
    std::string_view remove_label;
    float remove_width;
    float alpha;
    rect view;
};

/** One labelled dropdown row of a speaker card; the picked index is applied by
    `apply_actor_change`, which saves the script. */
void draw_speaker_field(core::state &game, frame_state &frame,
                        script_state &state, data::script_line &line,
                        std::size_t row, const actor_field_place &place,
                        const rect &inner, float field_y,
                        const speaker_card_style &style) {
    const std::size_t field = place.field;
    const std::size_t actors = place.actors;

    const rect field_box{
        .x = inner.x,
        .y = field_y,
        .w = inner.w,
        .h = card_field_height,
    };

    const float field_label_width = style.field_label_widths.at(field);

    frame.text->draw(*frame.draw, style.field_labels.at(field),
                     {
                         .x = field_box.x,
                         .y = field_box.y,
                         .w = field_label_width,
                         .h = card_field_height,
                     },
                     style.field_label_style);

    const rect box{
        .x = field_box.x + field_label_width + label_gap,
        .y = field_box.y,
        .w = field_box.w - field_label_width - label_gap,
        .h = card_field_height,
    };

    const data::script_actor &actor = line.actors.at(row);

    const std::vector<std::string> *expressions = nullptr;

    const int selected =
        actor_field_selected(game, state, actor, place, expressions);

    const std::vector<std::string> *options_ptr = &*style.position_options;

    if (field == 0) {
        options_ptr = &*style.character_options;
    } else if (field == 1) {
        options_ptr = expressions;
    }

    const std::vector<std::string> &options = *options_ptr;

    bool &open = state.actor_open.at(row).at(field);

    close_scrolled_dropdown({.view = style.view, .value_box = box}, open);

    const bool was = open;

    const bool position_field = field == 2;

    chrome_dropdown(
        frame, widget_key("script-actor", (row * actor_fields) + field), box,
        options, selected, open, style.alpha,
        [&game, row, field](int index) {
            apply_actor_change(game, {.row = row, .field = field}, index);
        },
        !position_field || actors > 1, true,
        {
            .pad_left = 10.0f,
            .pad_right = 26.0f,
            .arrow_right = arrow_margin_tight,
        },
        &state.dropdown_area);

    if (!was && open) {
        close_dropdowns(state, &open);
    }
}

/** Draws one speaker card and reports whether it was removed, which stops the
    column from laying out the cards that shifted up. */
bool draw_speaker_card(core::state &game, frame_state &frame,
                       script_state &state, data::script_line &line,
                       std::size_t row, std::size_t actors,
                       const speaker_card_style &style, const rect &content,
                       float y) {
    const rect card{
        .x = content.x,
        .y = y,
        .w = content.w,
        .h = actor_card_height(),
    };

    const corners card_radius = engine::ui::uniform_corners(10.0f);

    frame.draw->fill_rounded(
        card, engine::ui::theme::surface.scaled_alpha(style.alpha),
        card_radius);

    frame.draw->stroke(card,
                       engine::ui::theme::border.scaled_alpha(style.alpha),
                       card_radius, engine::ui::theme::stroke);

    const rect inner =
        card.inset(card_padding_x + engine::ui::theme::stroke,
                   card_padding_top + engine::ui::theme::stroke,
                   card_padding_x + engine::ui::theme::stroke,
                   card_padding_bottom + engine::ui::theme::stroke);

    std::string title{
        engine::i18n::tr(engine::i18n::key::scriptSpeakerCharacter)};

    title += ' ';
    title += std::to_string(row + 1);

    frame.text->draw(
        *frame.draw, title,
        {.x = inner.x, .y = inner.y, .w = inner.w, .h = card_header_height},
        style.title_style);

    const rect remove_box{
        .x = inner.right() - style.remove_width,
        .y = inner.y,
        .w = style.remove_width,
        .h = card_header_height,
    };

    const widget_id remove_id = widget_key("script-actor-remove", row);

    if (chrome_button(frame, remove_id, remove_box, style.remove_label,
                      style.alpha, false, true, true, 18)) {
        line.actors.erase(line.actors.begin() +
                          static_cast<std::ptrdiff_t>(row));

        if (line.actors.size() == 1) {
            line.actors.front().position = lone_actor_position;
        }

        state.actor_open.fill({});
        save_script(game);

        return true;
    }

    float field_y = inner.y + card_header_height + card_header_gap;

    for (std::size_t field = 0; field < actor_fields; ++field) {
        draw_speaker_field(game, frame, state, line, row,
                           {.field = field, .actors = actors}, inner, field_y,
                           style);

        field_y += card_field_height + card_field_gap;
    }

    return false;
}

/** The cards of one line, with the column cursor in `y`. */
void draw_speaker_cards(core::state &game, frame_state &frame,
                        script_state &state, data::script_line &line,
                        std::size_t actors, const speaker_card_style &style,
                        const rect &content, float &y) {
    for (std::size_t row = 0; row < actors; ++row) {
        if (draw_speaker_card(game, frame, state, line, row, actors, style,
                              content, y)) {
            break;
        }

        y += actor_card_band_height();
    }
}
} // namespace

float actor_card_band_height() {
    return actor_card_height() + card_margin_bottom;
}

float add_actor_band_height() {
    return add_button_margin_top + add_button_height + left_padding_bottom;
}

void draw_actors(core::state &game, frame_state &frame, const rect &view,
                 script_state &state, float alpha, const rect &content,
                 float &y) {
    data::script_line *line = selected_line(game);

    y += section_margin_top;

    chrome_section_title(frame,
                         {
                             .x = content.x,
                             .y = y - section_glyph_offset,
                             .w = content.w,
                             .h = section_height,
                         },
                         engine::i18n::tr(engine::i18n::key::scriptSpeakers),
                         alpha);

    y += section_line_height + section_margin_bottom;

    const std::size_t actors = line == nullptr ? 0 : line->actors.size();

    if (actors == 1 && line->actors.front().position != lone_actor_position) {
        line->actors.front().position = lone_actor_position;
        save_script(game);
    }

    const std::vector<std::string> &character_options =
        actor_character_options(state, game);

    const std::vector<std::string> &position_options =
        actor_position_options(state, actors);

    std::array<std::string_view, actor_fields> field_labels{
        engine::i18n::tr(engine::i18n::key::scriptSpeakerCharacter),
        engine::i18n::tr(engine::i18n::key::scriptSpeakerExpression),
        engine::i18n::tr(engine::i18n::key::scriptSpeakerPosition),
    };

    std::array<float, actor_fields> field_label_widths{};

    const text_style field_label_style =
        make_text_style(14, engine::ui::theme::secondary.scaled_alpha(alpha),
                        text_align::Left, card_field_height);

    if (actors > 0) {
        std::ranges::transform(
            field_labels, field_label_widths.begin(),
            [&frame, &field_label_style](std::string_view label) {
                return std::max(label_column,
                                frame.text->measure(label, field_label_style));
            });
    }

    const std::string_view remove_label =
        engine::i18n::tr(engine::i18n::key::commonDelete);

    const speaker_card_style style{
        .field_labels = field_labels,
        .field_label_widths = field_label_widths,
        .character_options = &character_options,
        .position_options = &position_options,
        .field_label_style = field_label_style,
        .title_style = make_text_style(
            16, engine::ui::theme::body_text.scaled_alpha(alpha),
            text_align::Left, card_header_height, engine::ui::font_face::Title),
        .remove_label = remove_label,
        .remove_width =
            button_width(frame, remove_label, {.size = 18, .padding = 10.0f}),

        .alpha = alpha,
        .view = view,
    };

    if (actors > 0) {
        draw_speaker_cards(game, frame, state, *line, actors, style, content,
                           y);
    }
}

void draw_add_actor(core::state &game, frame_state &frame, script_state &state,
                    float alpha, const add_actor_place &place) {
    const float x = place.x;
    const float width = place.width;
    const float bottom = place.bottom;

    data::script_line *line = selected_line(game);

    if (line == nullptr || line->actors.size() >= data::script_actor_limit) {
        return;
    }

    const std::string_view label =
        engine::i18n::tr(engine::i18n::key::scriptSpeakerAdd);

    const float add_width =
        button_width(frame, label, {.size = 18, .padding = add_button_padding});

    const rect box{
        .x = x,
        .y = bottom - left_padding_bottom - add_button_height,
        .w = std::min(add_width, width),
        .h = add_button_height,
    };

    if (chrome_button(frame, widget_key("script-speaker-add"), box, label,
                      alpha, false, false, !state.preview_active, 18)) {
        line->actors.emplace_back();

        if (line->actors.size() == 2) {
            line->actors.back().position =
                line->actors.front().position == 2 ? 1 : 2;
        }

        save_script(game);
    }
}
} // namespace manotete::game::ui::script_edit
