#ifndef MANO_GAME_UI_SERVER_PANEL_H
#define MANO_GAME_UI_SERVER_PANEL_H

#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/play_layout_types.h"
#include "manotete/game/ui/play_view_types.h"

typedef struct mano_frame mano_frame_t;
typedef struct mano_game mano_game_t;
typedef struct mano_play_room mano_play_room_t;
typedef struct mano_play_room_driver mano_play_room_driver_t;

#define MANO_SERVER_THUMB_SIZE 202.0F
#define MANO_SERVER_INFO_GAP 20.0F
#define MANO_SERVER_LINE_HEIGHT 44.0F
#define MANO_SERVER_LABEL_WIDTH 76.0F
#define MANO_SERVER_ADMIN_BUTTON_HEIGHT 64.0F
#define MANO_SERVER_ADMIN_BUTTON_GAP 12.0F
#define MANO_SERVER_ADMIN_BUTTON_SIZE 20

/// Draws the room's map thumbnail, or the loading placeholder while the
/// texture is not available locally.
void mano_server_panel_draw_server_thumb(const mano_game_t *game,
                                         const mano_frame_t *frame,
                                         mano_rect_t box, float opacity);

/// Draws the room's name, map name and people count beside the thumbnail.
void mano_server_panel_draw_server_summary(const mano_game_t *game,
                                           const mano_frame_t *frame,
                                           mano_rect_t body, float opacity);

/// Draws the common admin entries and returns the top edge for optional ones.
float mano_server_panel_draw_common_admin_buttons(
    const mano_frame_t *frame, mano_play_view_state_t *state,
    const mano_play_room_t *room, mano_rect_t body,
    mano_play_admin_column_metrics_t metrics);

/// Draws the script and bots entries when the room offers them.
void mano_server_panel_draw_optional_admin_buttons(
    const mano_frame_t *frame, mano_play_view_state_t *state,
    const mano_play_room_t *room, const mano_play_room_driver_t *driver,
    mano_rect_t body, mano_play_admin_column_metrics_t metrics, float next_y);

#endif // MANO_GAME_UI_SERVER_PANEL_H
