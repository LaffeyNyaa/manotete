#include "manotete/game/ui/list_row.h"

#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/engine/ui/widgets.h"

namespace manotete::game::ui {
namespace theme = engine::ui::theme;

row_paint list_row_helpers::list_row(frame &frame, const widget_id &id,
                                     const rect &box, const row_look &look,
                                     float opacity) {
    engine::ui::widget_state &widget = frame.state(id);

    const bool pressed =
        frame.buttons().pressable(id, box, widget, look.enabled);

    const float blend =
        frame.buttons().approach_select(widget, look.selected && look.enabled);

    const engine::ui::widget_detail::state_shares shares{
        .hover = widget.hover,
        .select = blend,
        .press = widget.press,
    };

    const engine::ui::color face = engine::ui::widget_detail::face_color(
        {
            .rest = theme::control,
            .hover = theme::control_hover,
            .lit = theme::selected,
            .press = theme::control_press,
        },
        shares);

    const engine::ui::color line = engine::ui::widget_detail::face_color(
        {
            .rest = theme::border,
            .hover = theme::border_hover,
            .lit = theme::border_strong,
            .press = theme::border_press,
        },
        shares);

    const engine::ui::corners radius =
        engine::ui::uniform_corners(theme::control_radius);

    frame.surfaces().draw().fill_rounded(box, face.scaled_alpha(opacity),
                                         radius);

    frame.surfaces().draw().stroke(box, line.scaled_alpha(opacity), radius,
                                   theme::stroke);

    return {
        .pressed = pressed,
        .blend = blend,
    };
}
} // namespace manotete::game::ui
