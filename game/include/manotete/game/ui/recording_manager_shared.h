#ifndef MANO_GAME_UI_RECORDING_MANAGER_SHARED_H
#define MANO_GAME_UI_RECORDING_MANAGER_SHARED_H

#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/recording/library_types.h"
#include "manotete/game/ui/recording_manager.h"

#define MANO_RECORDING_COLUMN_GAP 16.0F
#define MANO_RECORDING_LIST_SHARE 0.38F
#define MANO_RECORDING_PANEL_PADDING 16.0F
#define MANO_RECORDING_HEADER_GAP 16.0F
#define MANO_RECORDING_LIST_ROW_HEIGHT 56.0F
#define MANO_RECORDING_LIST_ROW_GAP 6.0F
#define MANO_RECORDING_ROW_TEXT_PADDING 12.0F
#define MANO_RECORDING_ROW_FIRST_LINE 24.0F
#define MANO_RECORDING_ROW_SECOND_LINE 20.0F
#define MANO_RECORDING_ACTIONS_GAP 12.0F
#define MANO_RECORDING_ACTION_GAP 8.0F
#define MANO_RECORDING_THUMBNAIL_SIZE 260.0F
#define MANO_RECORDING_THUMBNAIL_GAP 18.0F
#define MANO_RECORDING_RECOVERED_HEIGHT 22.0F
#define MANO_RECORDING_DIALOG_WIDTH 460.0F
#define MANO_RECORDING_DIALOG_FOOTER_GAP 16.0F

typedef struct mano_frame mano_frame_t;

/// The two columns of the recording manager and the list box between them.
typedef struct mano_column_boxes {
    mano_rect_t left_panel;
    mano_rect_t left_content;
    mano_rect_t list;
    float actions_top;
    mano_rect_t right_panel;
    mano_rect_t right_content;
} mano_column_boxes_t;

/// Computes the column layout below the page header.
mano_column_boxes_t mano_recording_column_layout(const mano_frame_t *frame);

/// @return OK and the owned thumbnail path of `entry`, or an empty result when
/// the recording has no thumbnail.
mano_text_result_t
mano_recording_manager_thumbnail_path(const mano_recording_info_t *entry);

/// Returns the recording list's scroll region to its top.
void mano_recording_manager_reset_scroll(const mano_frame_t *frame,
                                         mano_recording_manager_state_t *state);

/// Scrolls the selected row into view when it left the viewport.
void mano_recording_manager_reveal_selection(
    const mano_frame_t *frame, const mano_recording_manager_state_t *state,
    mano_rect_t viewport, float content_height);

#endif // MANO_GAME_UI_RECORDING_MANAGER_SHARED_H
