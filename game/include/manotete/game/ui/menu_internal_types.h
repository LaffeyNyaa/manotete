#ifndef MANOTETE_GAME_UI_MENU_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_MENU_INTERNAL_TYPES_H

#include <string_view>

namespace manotete::game::core {
class game;
} // namespace manotete::game::core

namespace manotete::game::ui {
struct menu_entry {
    std::string_view id;
    std::string_view key;
    void (*action)(core::game &);
};

/// Where the version badge sits: the last dp row above the bottom margin, from
/// which both button columns and the repository link hang. Shared because the
/// page lays the columns out and the columns measure their own bottom against
/// the same badge.
inline constexpr float menu_column_margin = 20.0F;

inline constexpr float menu_version_height = 19.0F;
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_MENU_INTERNAL_TYPES_H
