#include "mano/game/ui/script_edit_text_area.h"

#include <cstddef>

#include "mano/engine/ui/widgets.h"

#include "mano/game/ui/state.h"

namespace mano::game::ui::script_edit {

namespace {

constexpr std::size_t text_area_capacity = 8192;

} // namespace

bool chrome_text_area(frame_state &frame, widget_id id, const rect &box,
                      script_state &editor, bool enabled, float alpha) {
    return engine::ui::text_area(frame, id, box, editor.line_text,
                                 text_area_capacity, enabled, alpha)
        .changed;
}

} // namespace mano::game::ui::script_edit
