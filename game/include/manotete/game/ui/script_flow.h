#ifndef MANOTETE_GAME_UI_SCRIPT_FLOW_H
#define MANOTETE_GAME_UI_SCRIPT_FLOW_H

#include <cstddef>

#include "manotete/game/core/state.h"

namespace manotete::game::ui::script_flow {
/** Leaves the main menu for the script list. */
void enter_list(core::state &game);

/** Opens one script from the list, or a new one when the index is out of range.
 */
void enter_edit(core::state &game, std::size_t index);

/** Handles Esc inside the script screens; returns true when consumed. */
bool escape(core::state &game);
} // namespace manotete::game::ui::script_flow

#endif // MANOTETE_GAME_UI_SCRIPT_FLOW_H
