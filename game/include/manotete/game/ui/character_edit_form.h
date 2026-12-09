#pragma once

#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/character_edit_layout.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {

using engine::ui::frame_state;
using engine::ui::rect;

/** Fills the view buffers from the character the editor opened. */
void sync_character(core::state &game, character_state &view,
                    const data::character &entry);

/** Draws the character fields above the expression cards. */
void draw_fields(core::state &game, frame_state &frame, character_state &view,
                 data::character &entry, const rect &content,
                 const edit_metrics &metrics, panel_block &panel);

/** Draws the red, green and blue channel inputs of the theme color row and
    saves the character when one changes. */
void draw_color_channels(core::state &game, frame_state &frame,
                         character_state &view, data::character &entry,
                         const rect &control, float top);

/** Draws the voice sample row and the edit message below the expression
    cards. */
void draw_voice_sample(core::state &game, frame_state &frame,
                       const data::character &entry, const rect &content,
                       const edit_metrics &metrics);

/** Binds an externally created Fish voice by its manually entered id. */
void draw_fish_voice(core::state &game, frame_state &frame,
                     data::character &entry, const rect &content,
                     const edit_metrics &metrics);

/** Draws the modal that edits the translation terms of the character. */
void draw_terms_modal(core::state &game, frame_state &frame, float opacity,
                      bool interactive);

/** Handles the delete and package message dialogs of the editor. */
void update_dialogs(core::state &game, frame_state &frame,
                    character_state &view);

} // namespace manotete::game::ui
