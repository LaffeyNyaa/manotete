#ifndef MANOTETE_GAME_UI_NEW_GAME_ROLES_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_NEW_GAME_ROLES_INTERNAL_TYPES_H

namespace manotete::game::ui {
inline constexpr float role_panel_width = 560.0F;
inline constexpr float role_add_width = 460.0F;
inline constexpr float role_header_height = 36.0F;
inline constexpr float role_row_height = 32.0F;
inline constexpr float role_row_pitch = 40.0F;
inline constexpr float role_empty_height = 29.0F;
inline constexpr float role_action_width = 76.0F;
inline constexpr float role_drop_width = 32.0F;
inline constexpr float role_drop_height = 26.0F;
inline constexpr float footer_gap = 16.0F;
inline constexpr float role_first_gap = 8.0F;

/// The shared column metrics one role row draws against.
struct role_row_layout {
    float name_width;
    float rows_top;
    float width;
    float opacity;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_NEW_GAME_ROLES_INTERNAL_TYPES_H
