#include "manotete/game/ui/list_row.h"

#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"

namespace manotete::game::ui {
namespace theme = engine::ui::theme;

row_paint list_row(frame_state &frame, const widget_id &id, const rect &box,
                   const row_look &look, float opacity) {
    engine::ui::widget_state &widget = frame.state(id);

    const bool pressed =
        engine::ui::pressable(frame, id, box, widget, look.enabled);

    const float blend = engine::ui::widget_detail::approach_select(
        frame, widget, look.selected && look.enabled);

    engine::ui::color face =
        engine::ui::mix(theme::control, theme::control_hover, widget.hover);

    face = engine::ui::mix(face, theme::control_press, widget.press);
    face = engine::ui::mix(face, theme::selected, blend);

    const engine::ui::color idle_line =
        engine::ui::mix(theme::border, theme::border_hover, widget.hover);

    const engine::ui::color line =
        engine::ui::mix(idle_line, theme::border_strong, blend);

    const engine::ui::corners radius =
        engine::ui::uniform_corners(theme::control_radius);

    frame.draw->fill_rounded(box, face.scaled_alpha(opacity), radius);

    frame.draw->stroke(box, line.scaled_alpha(opacity), radius, theme::stroke);

    return {
        .pressed = pressed,
        .blend = blend,
    };
}
} // namespace manotete::game::ui
