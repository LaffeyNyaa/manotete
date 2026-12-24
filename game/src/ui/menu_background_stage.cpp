#include "manotete/game/ui/menu_background_stage.h"

#include <algorithm>
#include <cstdint>

#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/types.h"

namespace manotete::game::ui {
namespace {
using engine::ui::color;
} // namespace

void menu_background_stage_helpers::draw_menu_stage_mask(
    engine::ui::frame &frame, float alpha) {
    const float clamped = std::clamp(alpha, 0.0F, 1.0F);

    if (clamped <= 0.0F) {
        return;
    }

    frame.surfaces().draw().fill(
        frame.metrics().viewport(),
        color{
            .r = 0,
            .g = 0,
            .b = 0,
            .a = static_cast<std::uint8_t>(clamped * 255.0F),
        });
}
} // namespace manotete::game::ui
