#ifndef MANOTETE_GAME_UI_PLAY_SCRIPT_PANEL_INTERNAL_H
#define MANOTETE_GAME_UI_PLAY_SCRIPT_PANEL_INTERNAL_H

#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
/// The gaps and the status size the window's two panes share, so the list and
/// the details keep one spacing instead of drifting apart.
inline constexpr float script_pane_gap = 16.0F;

inline constexpr float script_row_gap = 4.0F;
inline constexpr int script_status_size = 14;

/// The status one script row shows: whether every player already holds it.
std::string_view script_status(const play::script_entry &entry,
                               std::string_view playing);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_SCRIPT_PANEL_INTERNAL_H
