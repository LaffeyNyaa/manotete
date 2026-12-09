#pragma once

#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/character_edit_layout.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {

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

} // namespace manotete::game::ui
