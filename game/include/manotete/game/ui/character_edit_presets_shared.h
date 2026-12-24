#ifndef MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_SHARED_H
#define MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_SHARED_H

#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/game.h"

namespace manotete::game::ui {
/// Width a side button adds to its measured text, shared by the editor's preset
/// field row and the modal's list buttons so they match.
inline constexpr float presets_side_button_extra = 8.0F;
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_SHARED_H
