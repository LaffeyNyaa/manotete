#ifndef MANOTETE_GAME_UI_SCRIPT_LIST_MODALS_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_SCRIPT_LIST_MODALS_INTERNAL_TYPES_H

namespace manotete::game::ui::script_list {
inline constexpr float script_dialog_width = 460.0F;
inline constexpr float script_dialog_error_height = 22.0F;
inline constexpr float script_dialog_field_gap = 10.0F;
inline constexpr float script_dialog_footer_gap = 16.0F;

/// What the name dialog's height depends on; bundled because both are plain
/// bools a call could swap.
struct name_dialog_options {
    bool has_error = false;
    bool has_map_row = false;
};
} // namespace manotete::game::ui::script_list

#endif // MANOTETE_GAME_UI_SCRIPT_LIST_MODALS_INTERNAL_TYPES_H
