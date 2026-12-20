#include "manotete/engine/ui/scale_policy.h"

#include <algorithm>

namespace manotete::engine::ui {
float target_ui_scale(int pixel_width, int pixel_height) {
    if (pixel_width <= 0 || pixel_height <= 0) {
        return 1.0F;
    }

    const float scale =
        std::min(static_cast<float>(pixel_width) / ui_reference_width,
                 static_cast<float>(pixel_height) / ui_reference_height);

    return std::clamp(scale * ui_scale_boost, ui_scale_min, ui_scale_max);
}
} // namespace manotete::engine::ui
