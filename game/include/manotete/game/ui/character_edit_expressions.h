#ifndef MANOTETE_GAME_UI_CHARACTER_EDIT_EXPRESSIONS_H
#define MANOTETE_GAME_UI_CHARACTER_EDIT_EXPRESSIONS_H

#include "manotete/engine/ui/frame.h"
#include "manotete/game/core/state.h"
#include "manotete/game/data/model.h"
#include "manotete/game/ui/character_edit_layout.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui {
using engine::ui::frame_state;
using engine::ui::rect;

void draw_expressions(core::state &game, frame_state &frame,
                      character_state &view, data::character &entry,
                      const rect &content, const edit_metrics &metrics,
                      bool assets_ready);

void draw_expression_modal(core::state &game, frame_state &frame, float opacity,
                           bool interactive);
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_CHARACTER_EDIT_EXPRESSIONS_H
