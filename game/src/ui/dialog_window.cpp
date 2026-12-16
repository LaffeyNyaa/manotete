#include "manotete/game/ui/dialog_window.h"

#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
dialog_window::dialog_window(frame_state &frame, const dialog_shape &shape,
                             std::string_view title, float opacity, bool ready)
    : alpha_(engine::ui::modal_alpha(opacity)), ready_(ready),
      scope_(frame, alpha_, !ready) {
    const engine::ui::rect box =
        engine::ui::panel_box(frame, {
                                         .width = shape.width,
                                         .height = shape.height,
                                         .margin = shape.margin,
                                     });

    content_ = dialog_panel(frame, box, title, alpha_);
}

rect dialog_window::footer_box() const {
    return {
        .x = content_.x,
        .y = content_.bottom() - engine::ui::theme::modal_footer_height,
        .w = content_.w,
        .h = engine::ui::theme::modal_footer_height,
    };
}
} // namespace manotete::game::ui
