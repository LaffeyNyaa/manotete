#ifndef MANO_GAME_UI_RECORDING_LIST_COLUMN_H
#define MANO_GAME_UI_RECORDING_LIST_COLUMN_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/recording/library_types.h"
#include "manotete/game/ui/action_group.h"

typedef struct mano_game mano_game_t;
typedef struct mano_frame mano_frame_t;
typedef struct mano_recording_manager_state mano_recording_manager_state_t;

/// @return The four localized library action labels in draw order and writes
/// their count to `count`.
const char *const *mano_recording_list_column_action_labels(size_t *count);

/// Paints one recording row and reports whether it was pressed.
bool mano_recording_list_column_draw_list_row(
    const mano_frame_t *frame, mano_widget_id_t id, mano_rect_t box,
    const mano_recording_info_t *entry, bool selected);

/// Draws the library actions with one shared width per fold row; `origin`
/// anchors the band and `opacity` gates the group.
void mano_recording_list_column_draw_actions(
    const mano_game_t *game, const mano_frame_t *frame,
    mano_recording_manager_state_t *state, const mano_action_group_t *group,
    mano_point_t origin, float opacity);

#endif // MANO_GAME_UI_RECORDING_LIST_COLUMN_H
