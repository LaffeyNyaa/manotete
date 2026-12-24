#include "manotete/game/ui/dialog_window.h"

#include <memory>
#include <optional>
#include <string_view>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/types.h"
#include "manotete/engine/ui/widgets.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/screen.h"

namespace manotete::game::ui {
struct dialog_window::impl {
    float alpha = 0.0F;
    bool ready = false;
    std::optional<engine::ui::modal_scope> scope;
    rect content{};

    impl(engine::ui::frame &frame, const dialog_shape &shape,
         std::string_view title, float opacity, bool ready_input)
        : alpha(engine::ui::modal_alpha(opacity)), ready(ready_input) {
        scope.emplace(frame, alpha, !ready_input);

        const rect box = engine::ui::layout_engine::panel_box(
            frame.metrics(), {
                                 .width = shape.width,
                                 .height = shape.height,
                                 .margin = shape.margin,
                             });

        content = form_helpers::dialog_panel(frame, box, title, alpha);
    }
};

dialog_window::dialog_window(engine::ui::frame &frame,
                             const dialog_shape &shape, std::string_view title,
                             float opacity, bool ready)
    : impl_(std::make_unique<impl>(frame, shape, title, opacity, ready)) {}

dialog_window::~dialog_window() = default;

float dialog_window::alpha() const { return impl_->alpha; }

bool dialog_window::ready() const { return impl_->ready; }

const rect &dialog_window::content() const { return impl_->content; }

rect dialog_window::footer_box() const {
    const rect &area = impl_->content;

    return {
        .x = area.x,
        .y = area.bottom() - engine::ui::theme::modal_footer_height,
        .w = area.w,
        .h = engine::ui::theme::modal_footer_height,
    };
}
} // namespace manotete::game::ui
