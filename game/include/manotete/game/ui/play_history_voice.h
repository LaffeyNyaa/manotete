#ifndef MANO_GAME_UI_PLAY_HISTORY_VOICE_H
#define MANO_GAME_UI_PLAY_HISTORY_VOICE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"
typedef struct mano_play_history_line mano_play_history_line_t;
typedef struct mano_play_history_paint mano_play_history_paint_t;
typedef struct mano_play_history_layout_entry mano_play_history_layout_entry_t;

/// Paints one history row's voice button and reports the press.
bool mano_play_history_voice_draw(const mano_frame_t *frame, mano_rect_t body,
                                  mano_widget_id_t id, mano_rect_t box,
                                  const char *label, size_t label_size,
                                  bool enabled, float opacity);

/// Draws the disabled control of a restored line whose voice is gone.
void mano_play_history_voice_draw_restored(
    const mano_frame_t *frame, mano_rect_t body,
    const mano_play_history_paint_t *paint,
    const mano_play_history_line_t *entry,
    const mano_play_history_layout_entry_t *measured, float y);

#endif // MANO_GAME_UI_PLAY_HISTORY_VOICE_H
