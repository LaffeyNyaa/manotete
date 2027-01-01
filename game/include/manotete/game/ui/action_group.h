#ifndef MANO_GAME_UI_ACTION_GROUP_H
#define MANO_GAME_UI_ACTION_GROUP_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/screen_types.h"

/// A band of equal-width action buttons that fills its column and folds onto
/// more rows rather than clipping when that column narrows.
typedef struct mano_action_group {
    float width;
    size_t columns;
    float gap;
    float row_height;
} mano_action_group_t;

/// @return A one-column group initialized to `MANO_ROW_HEIGHT`.
mano_action_group_t mano_action_group_default(void);

/// Computes the shared button width and fold column count for `count` labels
/// laid out across `content`.
mano_action_group_t mano_measure_action_group(
    const mano_frame_t *frame, mano_rect_t content, const char *const *labels,
    size_t count, mano_button_metrics_t metrics, float gap, float row_height);

/// @return The vertical space a `group` holding `count` buttons needs folded.
float mano_action_group_band(const mano_action_group_t *group, size_t count);

/// @return The box of the button at `index` anchored at `origin`.
mano_rect_t mano_action_group_cell(const mano_action_group_t *group,
                                   mano_point_t origin, size_t index);

#endif // MANO_GAME_UI_ACTION_GROUP_H
