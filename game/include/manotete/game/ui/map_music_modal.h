#ifndef MANO_GAME_UI_MAP_MUSIC_MODAL_H
#define MANO_GAME_UI_MAP_MUSIC_MODAL_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/theme.h"
#include "manotete/engine/ui/widget_common.h"

typedef struct mano_game mano_game_t;
typedef struct mano_map mano_map_t;

#define MANO_MAP_MUSIC_PANEL_WIDTH 560.0F
#define MANO_MAP_MUSIC_MODAL_MARGIN 12.0F
#define MANO_MAP_MUSIC_CONTENT_TITLE_HEIGHT 80.0F
#define MANO_MAP_MUSIC_HEADER_TOP 8.0F
#define MANO_MAP_MUSIC_BAR_HEADER_HEIGHT 36.0F
#define MANO_MAP_MUSIC_HEAD_TOP 56.0F
#define MANO_MAP_MUSIC_HEAD_HEIGHT 24.0F
#define MANO_MAP_MUSIC_LIST_TOP 88.0F
#define MANO_MAP_MUSIC_LIST_MAX_HEIGHT 320.0F
#define MANO_MAP_MUSIC_ROW_HEIGHT 36.0F
#define MANO_MAP_MUSIC_ROW_PITCH 44.0F
#define MANO_MAP_MUSIC_ROW_INSET 8.0F
#define MANO_MAP_MUSIC_COLUMN_GAP 8.0F
#define MANO_MAP_MUSIC_PREVIEW_WIDTH 78.0F
#define MANO_MAP_MUSIC_DELETE_WIDTH 28.0F
#define MANO_MAP_MUSIC_GLOBAL_WIDTH 24.0F
#define MANO_MAP_MUSIC_EMPTY_TOP 34.0F
#define MANO_MAP_MUSIC_EMPTY_HEIGHT 26.0F
#define MANO_MAP_MUSIC_FOOTER_GAP 16.0F
#define MANO_MAP_MUSIC_BUTTON_HEIGHT 34.0F
#define MANO_MAP_MUSIC_HEAD_SIZE 14
#define MANO_MAP_MUSIC_HOVER_SPEED 8.0F

/// Token identifying the editor's music preview to the arbitrator.
extern const char mano_map_music_preview_owner;

/// Boxes of the controls inside one music row.
typedef struct mano_map_music_row_boxes {
    float global_x;
    float preview_x;
    float delete_x;
    mano_rect_t global_box;
    mano_rect_t preview_box;
    mano_rect_t delete_box;
} mano_map_music_row_boxes_t;

/// Measured shell and list geometry of the music modal.
typedef struct mano_map_music_modal_layout {
    float rows_height;
    float chrome;
    float shell_height;
    float list_height;
    mano_rect_t list_box;
    float rows_width;
    mano_rect_t add_box;
} mano_map_music_modal_layout_t;

/// Stops the preview and clears the preview index.
void mano_map_music_stop_preview(mano_game_t *game);

/// Toggles playback of `index`, stopping any previous preview.
void mano_map_music_toggle_preview(mano_game_t *game, size_t index);

/// Deletes a track, dropping its file and saving the map.
void mano_map_music_delete_track(mano_game_t *game, size_t index);

/// Flips the global-play flag of a track and saves the map.
void mano_map_music_toggle_global(mano_game_t *game, size_t index);

/// Stops a preview whose audio stream failed.
void mano_map_music_sync_preview(mano_game_t *game);

/// Draws a two-state button for the preview and delete controls.
bool mano_map_music_color_button(mano_frame_t *frame, mano_widget_id_t id,
                                 mano_rect_t box, const char *text,
                                 size_t text_size, bool engaged, float opacity);

/// Measures the control boxes of one track row.
mano_map_music_row_boxes_t mano_map_music_measure_row_boxes(mano_rect_t row);

/// Measures the modal shell for `count` tracks.
mano_map_music_modal_layout_t mano_map_music_measure_modal(size_t count);

/// Draws the column heads and the scrolling track rows.
void mano_map_music_draw_header_and_rows(
    mano_frame_t *frame, mano_game_t *game, const mano_map_t *map_data,
    mano_rect_t content, const mano_map_music_modal_layout_t *layout,
    float opacity);

/// Draws one track row with its global checkbox, preview and delete buttons.
void mano_map_music_draw_row(mano_frame_t *frame, mano_game_t *game,
                             const mano_map_t *map_data, size_t index,
                             mano_rect_t row, float opacity);

#endif // MANO_GAME_UI_MAP_MUSIC_MODAL_H
