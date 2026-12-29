#include "manotete/engine/ui/scale_policy.h"

float mano_target_ui_scale(int pixel_width, int pixel_height) {
    if (pixel_width <= 0 || pixel_height <= 0) {
        return 1.0F;
    }

    const float width_ratio = (float)pixel_width / MANO_REFERENCE_WIDTH;

    const float height_ratio = (float)pixel_height / MANO_REFERENCE_HEIGHT;

    const float fit = width_ratio < height_ratio ? width_ratio : height_ratio;

    float scale = fit * MANO_SCALE_BOOST;

    if (scale < MANO_SCALE_MIN) {
        scale = MANO_SCALE_MIN;
    } else if (scale > MANO_SCALE_MAX) {
        scale = MANO_SCALE_MAX;
    }

    return scale;
}
