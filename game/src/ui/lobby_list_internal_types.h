#ifndef MANOTETE_GAME_UI_LOBBY_LIST_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_LOBBY_LIST_INTERNAL_TYPES_H

#include <string_view>

namespace manotete::game::ui {
/// The four texts of one server row; bundled because four adjacent string views
/// can silently be passed in the wrong slots.
struct server_row_labels {
    std::string_view name;
    std::string_view address;
    std::string_view players;
    std::string_view latency;
};

inline constexpr float server_list_panel_gap = 12.0F;
inline constexpr float server_list_padding = 16.0F;
inline constexpr float server_list_toolbar_height = 40.0F;
inline constexpr float server_list_toolbar_gap = 12.0F;
inline constexpr float server_list_action_gap = 8.0F;
inline constexpr float server_list_row_height = 56.0F;
inline constexpr float server_list_row_gap = 6.0F;
inline constexpr float server_list_row_padding = 13.0F;
inline constexpr float server_list_row_padding_y = 8.0F;
inline constexpr float server_list_name_height = 22.0F;
inline constexpr float server_list_detail_gap = 2.0F;
inline constexpr float server_list_detail_height = 18.0F;
inline constexpr float server_list_latency_width = 130.0F;
inline constexpr float server_list_players_width = 72.0F;
inline constexpr float server_list_column_gap = 8.0F;
inline constexpr float server_list_empty_line = 30.0F;
inline constexpr float server_list_message_line = 22.0F;
inline constexpr float server_list_message_gap = 10.0F;
inline constexpr float server_list_double_click_window = 0.35F;
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_LOBBY_LIST_INTERNAL_TYPES_H
