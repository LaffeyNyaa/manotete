#pragma once

#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/types.h"

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/ui/form.h"
#include "mano/game/ui/state.h"

namespace mano::game::ui {

using engine::ui::frame_state;
using engine::ui::rect;

inline constexpr float body_gap = 12.0f;

inline constexpr float message_gap = 16.0f;

inline constexpr float dialog_footer_height = 40.0f;

/** The top edge of every block on the character edit page and the content
    height its scroll area uses. */
struct edit_metrics {
    float name_top = 0.0f;
    float color_top = 0.0f;
    float gender_top = 0.0f;
    float tts_top = 0.0f;
    float section_top = 0.0f;
    float grid_top = 0.0f;
    float grid_height = 0.0f;
    float voice_top = 0.0f;
    float content_height = 0.0f;
};

/** Saves the edited character through the game data store. */
inline void save_character(core::state &game, const data::character &entry) {
    game.data->character_save(entry);
}

/** Fills the view buffers from the character the editor opened. */
void sync_character(core::state &game, character_state &view,
                    const data::character &entry);

/** Draws the character fields above the expression cards. */
void draw_fields(core::state &game, frame_state &frame, character_state &view,
                 data::character &entry, const rect &content,
                 const edit_metrics &metrics, panel_block &panel);

/** Draws the voice sample row and the edit message below the expression
    cards. */
void draw_voice_sample(core::state &game, frame_state &frame,
                       const data::character &entry, const rect &content,
                       const edit_metrics &metrics);

/** Draws the expression cards and the plus card. */
void draw_expressions(core::state &game, frame_state &frame,
                      character_state &view, data::character &entry,
                      const rect &content, const edit_metrics &metrics,
                      bool assets_ready);

/** Draws the modal that creates or edits one expression. */
void draw_expression_modal(core::state &game, frame_state &frame, float opacity,
                           bool interactive);

/** Draws the modal that edits the translation terms of the character. */
void draw_terms_modal(core::state &game, frame_state &frame, float opacity,
                      bool interactive);

} // namespace mano::game::ui
