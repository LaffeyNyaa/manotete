#include "manotete/engine/ui/surfaces.h"

#include <algorithm>
#include <cmath>

namespace manotete::engine::ui {
rect contain_rect(const rect &content, float aspect) {
    if (aspect <= 0.0F) {
        return content;
    }

    float width = content.w;
    float height = content.w / aspect;

    if (height > content.h) {
        height = content.h;
        width = content.h * aspect;
    }

    width = std::max(1.0F, std::floor(width));
    height = std::max(1.0F, std::floor(height));

    return {
        .x = content.x + ((content.w - width) * 0.5F),
        .y = content.y + ((content.h - height) * 0.5F),
        .w = width,
        .h = height,
    };
}
} // namespace manotete::engine::ui
