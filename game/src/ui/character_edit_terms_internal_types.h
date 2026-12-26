#ifndef MANOTETE_GAME_UI_CHARACTER_EDIT_TERMS_INTERNAL_TYPES_H
#define MANOTETE_GAME_UI_CHARACTER_EDIT_TERMS_INTERNAL_TYPES_H

#include "manotete/game/ui/modal_metrics.h"

namespace manotete::game::ui {
/// The widths and fade of one term row, bundled because three adjacent floats
/// can silently trade places at a call site.
struct term_row_metrics {
    float input_width;
    float delete_width;
    float alpha;
};

/// Pure layout measurements of the terms modal, reused by header, rows and
/// notice.
struct terms_layout {
    float line = 0.0F;
    float notice_height = 0.0F;
    float header_row_height = 0.0F;
    float row_pitch = 0.0F;
    float rows_height = 0.0F;
    float add_width = 0.0F;
    float delete_width = 0.0F;
    float row_width = 0.0F;
    float input_width = 0.0F;
    modal_list_layout list;
    bool empty = false;
    bool has_notice = false;
};
} // namespace manotete::game::ui

#endif // MANOTETE_GAME_UI_CHARACTER_EDIT_TERMS_INTERNAL_TYPES_H
