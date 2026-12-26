#ifndef MANOTETE_GAME_UI_ROLE_SELECT_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_ROLE_SELECT_INTERNAL_TYPES_H

#include "manotete/engine/ui/types.h"

namespace manotete::game::ui {
/// The outer page box and the inner scroll viewport of the role picker.
struct role_select_boxes {
    engine::ui::rect scroll;
    engine::ui::rect body;
};

inline constexpr float role_summary_gap = 14.0F;
inline constexpr float role_summary_line = 26.0F;
inline constexpr float role_summary_spacing = 24.0F;
inline constexpr float role_scroll_gap = 16.0F;
inline constexpr float role_scroll_padding = 16.0F;
inline constexpr float role_scroll_radius = 12.0F;
inline constexpr float role_card_width = 160.0F;
inline constexpr float role_card_height = 240.0F;
inline constexpr float role_card_margin = 12.0F;
inline constexpr int role_empty_gap = 24;
inline constexpr float role_observer_button_height = 46.0F;
inline constexpr float role_observer_button_gap = 12.0F;
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_ROLE_SELECT_INTERNAL_TYPES_H
