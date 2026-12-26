#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_COLUMNS_ACTORS_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_COLUMNS_ACTORS_INTERNAL_TYPES_H

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/script_edit_panels.h"

namespace manotete::game::ui::script_edit {
/// Gap between a speaker card's field label and its dropdown.
inline constexpr float speaker_label_gap = 8.0F;

inline constexpr float speaker_card_padding_x = 12.0F;
inline constexpr float speaker_card_padding_top = 10.0F;
inline constexpr float speaker_card_padding_bottom = 12.0F;
inline constexpr float speaker_card_header_height = 38.0F;
inline constexpr float speaker_card_header_gap = 8.0F;
inline constexpr float speaker_card_field_height = 37.5F;
inline constexpr float speaker_card_field_gap = 6.0F;
inline constexpr float speaker_card_margin_bottom = 12.0F;
inline constexpr float speaker_add_button_padding = 14.0F;
inline constexpr float speaker_add_button_height = 36.0F;
inline constexpr float speaker_add_button_margin_top = 8.0F;
inline constexpr float speaker_left_padding_bottom = 14.0F;

/// How many characters' expression lists the speaker cards keep at once; the
/// stage shows at most three speakers, so the cache survives a line that mixes
/// their expressions without evicting one still on screen.
inline constexpr std::size_t speaker_expression_cache_limit = 8;

/// Position encoding of the center slot; a lone actor always stores it so the
/// data matches the single option its disabled dropdown shows.
inline constexpr int speaker_lone_actor_position = 0;

/// Which dropdown of a speaker card is drawn: the field index and how many
/// actors stand on the line, which together decide its options. A struct so the
/// two counts cannot trade places.
struct actor_field_place {
    std::size_t field = 0;
    std::size_t actors = 0;
};

/// Everything one speaker card needs that is measured once per column draw.
struct speaker_card_style {
    std::array<std::string_view, actor_fields> field_labels;
    std::array<float, actor_fields> field_label_widths;
    const std::vector<std::string> *character_options;
    const std::vector<std::string> *position_options;
    engine::ui::text_style field_label_style;
    engine::ui::text_style title_style;
    std::string_view remove_label;
    float remove_width;
    float alpha;
    engine::ui::rect view;
};
} // namespace manotete::game::ui::script_edit

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_COLUMNS_ACTORS_INTERNAL_TYPES_H
