#ifndef MANO_GAME_UI_CHARACTER_EDIT_TERMS_MODAL_TYPES_H
#define MANO_GAME_UI_CHARACTER_EDIT_TERMS_MODAL_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/modal_metrics.h"

typedef struct mano_game mano_game_t;

typedef struct mano_character mano_character_t;

/// Widths and fade of one term row.
typedef struct mano_term_row_metrics {
    float input_width;
    float delete_width;
    float alpha;
} mano_term_row_metrics_t;

/// Pure layout measurements of the terms modal.
typedef struct mano_terms_layout {
    float line;
    float notice_height;
    float header_row_height;
    float row_pitch;
    float rows_height;
    float add_width;
    float delete_width;
    float row_width;
    float input_width;
    mano_modal_list_layout_t list;
    bool empty;
    bool has_notice;
} mano_terms_layout_t;

#endif // MANO_GAME_UI_CHARACTER_EDIT_TERMS_MODAL_TYPES_H
