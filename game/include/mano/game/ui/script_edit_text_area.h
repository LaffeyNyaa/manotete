#pragma once

#include "mano/engine/ui/frame.h"
#include "mano/engine/ui/types.h"

#include "mano/game/ui/state.h"

namespace mano::game::ui::script_edit {

using engine::ui::frame_state;
using engine::ui::rect;
using engine::ui::widget_id;

/** Draws the multi line dialogue editor of the editor state; reports whether
    the text changed. */
bool chrome_text_area(frame_state &frame, widget_id id, const rect &box,
                      script_state &editor, bool enabled, float alpha);

} // namespace mano::game::ui::script_edit
