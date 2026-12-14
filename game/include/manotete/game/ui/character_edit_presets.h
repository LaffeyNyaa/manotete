#ifndef MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_H
#define MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_H

#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/state.h"
#include "manotete/game/ui/character_edit_layout.h"

namespace manotete::game::ui {
using engine::ui::frame_state;
using engine::ui::rect;

void draw_presets_field(core::state &game, frame_state &frame,
                        const rect &content, const edit_metrics &metrics);

/** Draws the modal that edits the character's presets, their speech and
    optional recorded voices. */
void draw_presets_modal(core::state &game, frame_state &frame, float opacity,
                        bool interactive);

/** Restores the preset list from the snapshot taken when the modal opened and
    deletes the voice files imported while it was open. */
void close_presets_modal(core::state &game);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_CHARACTER_EDIT_PRESETS_H
