#include "manotete/engine/ui/surfaces.h"

#include <math.h>

mano_rect_t mano_contain_rect(mano_rect_t content, float aspect) {
    if (aspect <= 0.0F) {
        return content;
    }

    float width = content.w;
    float height = content.w / aspect;

    if (height > content.h) {
        height = content.h;
        width = content.h * aspect;
    }

    width = fmaxf(1.0F, floorf(width));
    height = fmaxf(1.0F, floorf(height));

    return (mano_rect_t){
        .x = content.x + ((content.w - width) * 0.5F),
        .y = content.y + ((content.h - height) * 0.5F),
        .w = width,
        .h = height,
    };
}
