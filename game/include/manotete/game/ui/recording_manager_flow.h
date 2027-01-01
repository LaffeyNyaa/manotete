#ifndef MANO_GAME_UI_RECORDING_MANAGER_FLOW_H
#define MANO_GAME_UI_RECORDING_MANAGER_FLOW_H

#include <stddef.h>

#include "manotete/game/recording/library_types.h"
#include "manotete/game/ui/recording_manager.h"

typedef struct mano_game mano_game_t;

/// Routes the details transition, swapping the painted entry only while the
/// panel is transparent; returning to the outgoing entry reverses the fade.
void mano_recording_manager_update_details(
    const mano_recording_info_t *entry, mano_recording_manager_state_t *state);

/// Reports a finished library operation under the dialog that asked for it.
void mano_recording_manager_report_result(
    const mano_game_t *game, mano_recording_manager_state_t *state);

/// Point the details thumbnail at the shown recording and prefetch it.
void mano_recording_manager_sync_details_thumbnail(
    const mano_game_t *game, const mano_recording_info_list_t *entries,
    const mano_recording_manager_state_t *state);

#endif // MANO_GAME_UI_RECORDING_MANAGER_FLOW_H
