#ifndef MANOTETE_GAME_UI_PLAY_SCRIPT_PANEL_INTERNAL_H
#define MANOTETE_GAME_UI_PLAY_SCRIPT_PANEL_INTERNAL_H

#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/play/driver.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
/** The gaps and the status size the window's two panes share, so the list and
    the details keep one spacing instead of drifting apart. */
inline constexpr float script_pane_gap = 16.0f;

inline constexpr float script_row_gap = 4.0f;
inline constexpr int script_status_size = 14;

/** The status one script row shows: whether every player already holds it. */
std::string_view script_status(const play::script_entry &entry,
                               std::string_view playing);

/** The right pane: the selected script's details, its teleport target and the
    play control. */
void draw_script_details_pane(engine::ui::frame_state &frame, play_state &state,
                              play::driver *driver,
                              const engine::ui::rect &pane,
                              const play::script_entry *selected,
                              std::string_view playing, bool ready,
                              float opacity);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_PLAY_SCRIPT_PANEL_INTERNAL_H
