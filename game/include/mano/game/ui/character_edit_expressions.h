#pragma once

#include "mano/engine/ui/frame.h"

#include "mano/game/core/state.h"
#include "mano/game/data/model.h"
#include "mano/game/ui/character_edit_layout.h"
#include "mano/game/ui/state.h"

namespace mano::game::ui {

using engine::ui::frame_state;
using engine::ui::rect;

/** Draws the expression cards and the plus card. */
void draw_expressions(core::state &game, frame_state &frame,
                      character_state &view, data::character &entry,
                      const rect &content, const edit_metrics &metrics,
                      bool assets_ready);

/** Draws the modal that creates or edits one expression. */
void draw_expression_modal(core::state &game, frame_state &frame, float opacity,
                           bool interactive);

} // namespace mano::game::ui
