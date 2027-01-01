#ifndef MANO_GAME_UI_LIST_ROW_H
#define MANO_GAME_UI_LIST_ROW_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/ui/list_row_types.h"

/// Paints the shared selectable-row face ladder and reports whether it was
/// pressed; the caller tints its row text with `blend`.
mano_row_paint_t mano_list_row_paint(const mano_frame_t *frame,
                                     mano_widget_id_t id, mano_rect_t box,
                                     mano_row_look_t look, float opacity);

#endif // MANO_GAME_UI_LIST_ROW_H
