#include "manotete/game/ui/action_group.h"

#include <math.h>

#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/ui/screen.h"

mano_action_group_t mano_action_group_default(void) {
    return (mano_action_group_t){
        .width = 0.0F,
        .columns = 1,
        .gap = 8.0F,
        .row_height = MANO_ROW_HEIGHT,
    };
}

mano_action_group_t mano_measure_action_group(
    const mano_frame_t *frame, mano_rect_t content, const char *const *labels,
    size_t count, mano_button_metrics_t metrics, float gap, float row_height) {
    float measured = 0.0F;

    for (size_t i = 0; i < count; ++i) {
        const char *label =
            labels != NULL && labels[i] != NULL ? labels[i] : "";

        const float width =
            mano_screen_button_width(frame, label, strlen(label), metrics);

        if (width > measured) {
            measured = width;
        }
    }

    for (size_t columns = count; columns > 1; --columns) {
        const float shared =
            (content.w - (gap * (float)(columns - 1U))) / (float)columns;

        if (measured <= shared) {
            return (mano_action_group_t){
                .width = shared,
                .columns = columns,
                .gap = gap,
                .row_height = row_height,
            };
        }
    }

    return (mano_action_group_t){
        .width = content.w > measured ? content.w : measured,
        .columns = 1,
        .gap = gap,
        .row_height = row_height,
    };
}

float mano_action_group_band(const mano_action_group_t *group, size_t count) {
    const size_t columns = group->columns > 0 ? group->columns : 1U;
    const float rows = ceilf((float)count / (float)columns);
    const float used = rows > 1.0F ? rows : 1.0F;
    return (used * group->row_height) + ((used - 1.0F) * group->gap);
}

mano_rect_t mano_action_group_cell(const mano_action_group_t *group,
                                   mano_point_t origin, size_t index) {
    const size_t columns = group->columns > 0 ? group->columns : 1U;
    const size_t row = index / columns;
    const size_t column = index % columns;

    return (mano_rect_t){
        .x = origin.x + ((float)column * (group->width + group->gap)),
        .y = origin.y + ((float)row * (group->row_height + group->gap)),
        .w = group->width,
        .h = group->row_height,
    };
}
