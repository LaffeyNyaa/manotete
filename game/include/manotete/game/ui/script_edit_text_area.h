#ifndef MANOTETE_GAME_UI_SCRIPT_EDIT_TEXT_AREA_H
#define MANOTETE_GAME_UI_SCRIPT_EDIT_TEXT_AREA_H

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::script_edit {
using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::widget_id;

/** Draws the multi line dialogue editor of the editor state; reports whether
    the text changed. */
bool chrome_text_area(frame_state &frame, widget_id id, const rect &box,
                      script_state &editor, bool enabled, float alpha);
} // namespace manotete::game::ui::script_edit

#endif // MANOTETE_GAME_UI_SCRIPT_EDIT_TEXT_AREA_H
