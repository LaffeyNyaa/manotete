#ifndef MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_SHARED_H
#define MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_SHARED_H

#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/state.h"

namespace manotete::game::ui {
/** Width a side button adds to its measured text, shared by the editor's preset
    field row and the modal's list buttons so they match. */
inline constexpr float presets_side_button_extra = 8.0f;

/** Reports a preset problem in the modal's message line, which outlives the
    frame it is written in. */
void set_presets_message(core::state &game, std::string_view key);

/** Commits the modal's draft list: validates it, drops the voice files nothing
    references any more and saves the character. */
void confirm_presets_modal(core::state &game);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_SHARED_H
