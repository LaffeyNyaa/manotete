#include "manotete/game/ui/script_edit_text_area.h"

#include <cstddef>

#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/state.h"

namespace manotete::game::ui::script_edit {
namespace {
constexpr std::size_t text_area_capacity = 8192;
} // namespace

bool script_edit_text_area_helpers::chrome_text_area(frame &frame, widget_id id,
                                                     const rect &box,
                                                     script_state &editor,
                                                     bool enabled,
                                                     float alpha) {
    return frame.text_areas()
        .text_area(id, box, editor.line_text, text_area_capacity, enabled,
                   alpha)
        .changed;
}
} // namespace manotete::game::ui::script_edit
