#include "manotete/game/ui/text_shadow.h"

#include <string_view>

#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/text_engine.h"
#include "manotete/engine/ui/theme.h"

namespace manotete::game::ui {
void text_shadow_helpers::draw_text_shadow(engine::ui::frame &frame,
                                           std::string_view text,
                                           const engine::ui::rect &box,
                                           const engine::ui::text_style &style,
                                           float alpha) {
    engine::ui::text_style shadow = style;
    shadow.tint = engine::ui::theme::backdrop.scaled_alpha(alpha);

    const engine::ui::rect offset{
        .x = box.x + text_shadow_offset,
        .y = box.y + text_shadow_offset,
        .w = box.w,
        .h = box.h,
    };

    frame.surfaces().text().draw(frame.surfaces().draw(), text, offset, shadow);
}
} // namespace manotete::game::ui
