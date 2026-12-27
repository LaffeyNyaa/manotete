#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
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
#include "manotete/game/data/model.h"
#include "manotete/game/data/script.h"
#include "manotete/game/ui/screen.h"
#include "manotete/game/ui/script_actor_cards.h"
#include "manotete/game/ui/script_cast.h"
#include "manotete/game/ui/script_edit_chrome.h"
#include "manotete/game/ui/script_edit_panels.h"
#include "manotete/game/ui/script_edit_speaker_cards.h"
#include "manotete/game/ui/script_editor_host.h"

namespace manotete::game::ui::script_edit {
std::uint64_t
character_list_key(std::string_view first,
                   const std::vector<script_cast::character_choice> &choices) {
    std::uint64_t key = engine::core::fnv1a(engine::i18n::locale::language());

    key = engine::core::fnv1a(first, key);

    return std::accumulate(
        choices.begin(), choices.end(), key,
        [](std::uint64_t value, const script_cast::character_choice &choice) {
            return engine::core::fnv1a(choice.name,
                                       engine::core::fnv1a(choice.id, value));
        });
}

std::vector<std::string> character_list_options(
    std::string_view first,
    const std::vector<script_cast::character_choice> &choices) {
    std::vector<std::string> options;

    options.reserve(choices.size() + 1);

    options.emplace_back(first);

    std::ranges::transform(choices, std::back_inserter(options),
                           [](const script_cast::character_choice &choice) {
                               return choice.name;
                           });

    return options;
}

namespace {
using engine::ui::make_text_style;
using engine::ui::text_style;
using engine::ui::widget_key;
} // namespace

float actor_card_band_height() {
    return script_actor_cards::actor_card_height() +
           script_actor_cards::speaker_card_margin_bottom;
}

float add_actor_band_height() {
    return script_actor_cards::speaker_add_button_margin_top +
           script_actor_cards::speaker_add_button_height +
           script_actor_cards::speaker_left_padding_bottom;
}
} // namespace manotete::game::ui::script_edit

namespace manotete::game::ui {
void script_editor_host::draw_actors(frame &frame, const rect &view,
                                     script_state &state, float alpha,
                                     const rect &content, float &y) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;
    data::script_line *line = game.script_ui().selected_line();

    y += section_margin_top;

    script_edit::script_edit_chrome_helpers::chrome_section_title(
        frame,
        {
            .x = content.x,
            .y = y - section_glyph_offset,
            .w = content.w,
            .h = section_height,
        },
        engine::i18n::tr(engine::i18n::key::scriptSpeakers), alpha);

    y += section_line_height + section_margin_bottom;

    const std::size_t actors = line == nullptr ? 0 : line->actors.size();

    if (actors == 1 && line->actors.front().position !=
                           script_actor_cards::speaker_lone_actor_position) {
        line->actors.front().position =
            script_actor_cards::speaker_lone_actor_position;

        game.script_ui().save_script();
    }

    const std::vector<std::string> &character_options =
        script_actor_cards::character_options(state, game);

    const std::vector<std::string> &position_options =
        script_actor_cards::position_options(state, actors);

    std::array<std::string_view, actor_fields> field_labels{
        engine::i18n::tr(engine::i18n::key::scriptSpeakerCharacter),
        engine::i18n::tr(engine::i18n::key::scriptSpeakerExpression),
        engine::i18n::tr(engine::i18n::key::scriptSpeakerPosition),
    };

    std::array<float, actor_fields> field_label_widths{};

    const text_style field_label_style = make_text_style(
        14, engine::ui::theme::secondary.scaled_alpha(alpha), text_align::Left,
        script_actor_cards::speaker_card_field_height);

    if (actors > 0) {
        std::ranges::transform(
            field_labels, field_label_widths.begin(),
            [&frame, &field_label_style](std::string_view label) {
                return std::max(label_column, frame.surfaces().text().measure(
                                                  label, field_label_style));
            });
    }

    const std::string_view remove_label =
        engine::i18n::tr(engine::i18n::key::commonDelete);

    const script_actor_cards::speaker_card_style style{
        .field_labels = field_labels,
        .field_label_widths = field_label_widths,
        .character_options = &character_options,
        .position_options = &position_options,
        .field_label_style = field_label_style,
        .title_style = make_text_style(
            engine::ui::theme::small_size,
            engine::ui::theme::body_text.scaled_alpha(alpha), text_align::Left,
            script_actor_cards::speaker_card_header_height,
            engine::ui::font_face::Title),
        .remove_label = remove_label,
        .remove_width = button_width(
            frame, remove_label,
            {.size = engine::ui::theme::body_size, .padding = 10.0F}),
        .alpha = alpha,
        .view = view,
    };

    if (actors > 0) {
        script_actor_cards::draw_speaker_cards(game, frame, state, *line,
                                               actors, style, content, y);
    }
}
} // namespace manotete::game::ui

namespace manotete::game::ui {
void script_editor_host::draw_add_actor(
    frame &frame, script_state &state, float alpha,
    const script_edit::add_actor_place &place) const {
    core::game &game = owner();
    using namespace manotete::game::ui::script_edit;
    const float x = place.x;
    const float width = place.width;
    const float bottom = place.bottom;

    data::script_line *line = game.script_ui().selected_line();

    if (line == nullptr || line->actors.size() >= data::script_actor_limit) {
        return;
    }

    const std::string_view label =
        engine::i18n::tr(engine::i18n::key::scriptSpeakerAdd);

    const float add_width = button_width(
        frame, label,
        {
            .size = engine::ui::theme::body_size,
            .padding = script_actor_cards::speaker_add_button_padding,
        });

    const rect box{
        .x = x,
        .y = bottom - script_actor_cards::speaker_left_padding_bottom -
             script_actor_cards::speaker_add_button_height,
        .w = std::min(add_width, width),
        .h = script_actor_cards::speaker_add_button_height,
    };

    if (script_edit::script_edit_chrome_helpers::chrome_button(
            frame, widget_key("script-speaker-add"), box, label, alpha,
            {.enabled = !state.preview_active})) {
        line->actors.emplace_back();

        if (line->actors.size() == 2) {
            line->actors.back().position =
                line->actors.front().position == 2 ? 1 : 2;
        }

        game.script_ui().save_script();
    }
}
} // namespace manotete::game::ui
