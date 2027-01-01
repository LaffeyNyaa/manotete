#ifndef MANO_GAME_UI_PLAY_SCRIPT_LIST_ROW_H
#define MANO_GAME_UI_PLAY_SCRIPT_LIST_ROW_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"

/// The texts of one selectable script row.
typedef struct mano_play_script_row_texts {
    const char *name;
    size_t name_size;
    const char *status;
    size_t status_size;
} mano_play_script_row_texts_t;

/// Paints one row and reports its press.
bool mano_play_script_list_row_draw(const mano_frame_t *frame,
                                    mano_widget_id_t id, mano_rect_t box,
                                    mano_play_script_row_texts_t texts,
                                    bool enabled, bool selected, float opacity);

#endif // MANO_GAME_UI_PLAY_SCRIPT_LIST_ROW_H
