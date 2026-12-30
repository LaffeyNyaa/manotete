#ifndef MANO_GAME_UI_MODAL_METRICS_H
#define MANO_GAME_UI_MODAL_METRICS_H

#include <stdbool.h>

#include "manotete/game/ui/modal_metrics_types.h"

/// Smallest band a centered modal keeps between its panel and every window
/// edge, so an oversized dialog clamps to the screen instead of being cut off.
#define MANO_MODAL_MARGIN 16.0F

/// Computes the panel height, clamped list height and footer edge shared by
/// the scrollable and fixed-body modals.
mano_modal_list_layout_t
mano_modal_list_layout(mano_modal_layout_input_t input);

#endif // MANO_GAME_UI_MODAL_METRICS_H
