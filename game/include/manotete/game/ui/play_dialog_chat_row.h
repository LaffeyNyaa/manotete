#ifndef MANO_GAME_UI_PLAY_DIALOG_CHAT_ROW_H
#define MANO_GAME_UI_PLAY_DIALOG_CHAT_ROW_H

#include <stdbool.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"

typedef struct mano_game mano_game_t;
typedef struct mano_play_room mano_play_room_t;

/// Whether the served speech model accepts a tone prompt for the local player.
bool mano_play_dialog_chat_row_tone_available(const mano_game_t *game,
                                              const mano_play_room_t *room);

/// Whether the local player can send a preset from the chat row.
bool mano_play_dialog_chat_row_preset_available(const mano_game_t *game,
                                                const mano_play_room_t *room);

/// Paints the AI annotation as its own small line and shrinks `text_bottom`.
void mano_play_dialog_chat_row_draw_voice_notice(const mano_play_room_t *room,
                                                 const mano_frame_t *frame,
                                                 mano_rect_t content,
                                                 float *text_bottom);

#endif // MANO_GAME_UI_PLAY_DIALOG_CHAT_ROW_H
