#ifndef MANO_GAME_UI_MODAL_METRICS_TYPES_H
#define MANO_GAME_UI_MODAL_METRICS_TYPES_H

#include <stdbool.h>

/// Measurements a centered modal's list and footer depend on.
typedef struct mano_modal_layout_input {
    float viewport_height;
    float margin;
    float dialog_overhead;
    float fixed_body;
    float rows_height;
    float header_height;
    float footer_gap;
    float content_y;
    bool clamp_to_viewport;
} mano_modal_layout_input_t;

/// Derived panel height, list box top and height, and footer top in the same
/// coordinate space as `content_y`.
typedef struct mano_modal_list_layout {
    float height;
    float list_height;
    float list_y;
    float footer_top;
} mano_modal_list_layout_t;

#endif // MANO_GAME_UI_MODAL_METRICS_TYPES_H
