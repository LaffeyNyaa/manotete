#ifndef MANO_GAME_UI_PLAY_SCRIPT_PANEL_H
#define MANO_GAME_UI_PLAY_SCRIPT_PANEL_H

#include <stddef.h>

#include "manotete/game/play/driver_types.h"
#include "manotete/game/ui/play_view_types.h"

typedef struct mano_play_room_driver mano_play_room_driver_t;

/// The gaps and status size the window's two panes share.
#define MANO_PLAY_SCRIPT_PANE_GAP 16.0F
#define MANO_PLAY_SCRIPT_ROW_GAP 4.0F
#define MANO_PLAY_SCRIPT_STATUS_SIZE 14

/// The status one script row shows, or NULL when the entry is absent.
const char *mano_play_script_panel_status(const mano_play_script_entry_t *entry,
                                          const char *playing,
                                          size_t playing_size, size_t *size);

void mano_play_script_panel_refresh_entries(
    mano_play_script_panel_state_t *state,
    const mano_play_room_driver_t *driver);

void mano_play_script_panel_refresh_teleport_options(
    mano_play_script_panel_state_t *state,
    const mano_play_room_driver_t *driver);

void mano_play_script_panel_refresh_library_options(
    mano_play_script_panel_state_t *state,
    const mano_play_room_driver_t *driver);

/// Releases the strings and lists owned by the script panel state.
void mano_play_script_panel_state_release(
    mano_play_script_panel_state_t *state);

#endif // MANO_GAME_UI_PLAY_SCRIPT_PANEL_H
