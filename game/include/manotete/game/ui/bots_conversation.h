#ifndef MANO_GAME_UI_BOTS_CONVERSATION_H
#define MANO_GAME_UI_BOTS_CONVERSATION_H

#include <stdbool.h>
#include <stdint.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"

#define MANO_BOTS_CONVERSATION_LINE_GAP 12.0F
#define MANO_BOTS_CONVERSATION_PAGE_SIZE 20U
#define MANO_BOTS_CONVERSATION_BUBBLE_SHARE 0.70F
#define MANO_BOTS_CONVERSATION_BUBBLE_PADDING_X 12.0F
#define MANO_BOTS_CONVERSATION_BUBBLE_PADDING_Y 8.0F
#define MANO_BOTS_CONVERSATION_BUBBLE_NAME_GAP 2.0F
#define MANO_BOTS_CONVERSATION_BOTTOM_SLACK 24.0F
#define MANO_BOTS_CONVERSATION_APPEAR_SECONDS 0.35F
#define MANO_BOTS_CONVERSATION_SPRING_OMEGA 14.0F
#define MANO_BOTS_CONVERSATION_NO_ORDINAL UINT32_MAX

typedef struct mano_frame mano_frame_t;
typedef struct mano_bot_info mano_bot_info_t;
typedef struct mano_bot_window_view mano_bot_window_view_t;
typedef struct mano_play_room_driver mano_play_room_driver_t;

/// The text styles a conversation row paints with, shared between layout and
/// drawing so both frames measure the same font and tint.
typedef struct mano_bots_row_styles {
    mano_text_style_t reply;
    mano_text_style_t heard;
    mano_text_style_t notice;
    mano_text_style_t name;
    mano_text_style_t system;
} mano_bots_row_styles_t;

/// Draws the empty conversation pane.
void mano_bots_conversation_draw_empty(const mano_frame_t *frame,
                                       mano_rect_t pane, float opacity);

/// Draws the conversation pane of one computer player: replies on the left,
/// heard lines on the right, and tool and observed lines centered.
void mano_bots_conversation_draw(const mano_frame_t *frame,
                                 const mano_bot_info_t *bot,
                                 const mano_bot_window_view_t *view,
                                 mano_rect_t pane, bool ready, float opacity,
                                 const mano_play_room_driver_t *driver);

#endif // MANO_GAME_UI_BOTS_CONVERSATION_H
