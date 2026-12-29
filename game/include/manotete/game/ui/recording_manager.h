#ifndef MANO_GAME_UI_RECORDING_MANAGER_H
#define MANO_GAME_UI_RECORDING_MANAGER_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/ui/fade.h"

/// Tracks whether the details panel is fading to or from the current entry,
/// so the entry is only swapped once the panel is transparent.
typedef enum mano_recording_details_phase {
    MANO_RECORDING_DETAILS_PHASE_NONE = 0,
    MANO_RECORDING_DETAILS_PHASE_OUT,
    MANO_RECORDING_DETAILS_PHASE_IN,
} mano_recording_details_phase_t;

/// The library operation the screen last started, so a failed result can be
/// reported under the dialog that asked for it.
typedef enum mano_recording_manager_action {
    MANO_RECORDING_MANAGER_ACTION_NONE = 0,
    MANO_RECORDING_MANAGER_ACTION_RENAME,
    MANO_RECORDING_MANAGER_ACTION_DELETE,
    MANO_RECORDING_MANAGER_ACTION_IMPORT,
    MANO_RECORDING_MANAGER_ACTION_EXPORT,
} mano_recording_manager_action_t;

/// Matches the menu background subtitle transition so selection changes feel
/// like the rest of the UI.
#define MANO_RECORDING_DETAIL_FADE_IN_SECONDS 0.25F
#define MANO_RECORDING_DETAIL_FADE_OUT_SECONDS 0.3F
#define MANO_RECORDING_NAME_CAPACITY 160U

/// The recording manager screen's own view data. Every string is owned.
typedef struct mano_recording_manager_state {
    size_t selected;
    float list_scroll;
    bool rename_open;
    bool delete_open;
    bool name_focus;
    char name[MANO_RECORDING_NAME_CAPACITY];
    mano_fade_t rename_modal;
    mano_fade_t delete_modal;

    /// The selection shown on the last frame, so a new selection is scrolled
    /// into view and its thumbnail starts decoding before its first draw.
    char *shown_directory;

    /// The directory whose details are painted; it lags the selection until
    /// the outgoing details are fully transparent.
    char *details_directory;

    /// Full path of the painted thumbnail, including the recording directory,
    /// so sibling recordings with the same thumbnail name cannot reuse a
    /// stale fade or texture.
    char *thumbnail_path_shown;

    mano_recording_details_phase_t details_phase;
    mano_fade_t details_fade;
    mano_fade_t thumbnail_fade;
    mano_recording_manager_action_t pending_action;

    /// The selected row is scrolled back into view on this frame.
    bool reveal_selection;
} mano_recording_manager_state_t;

/// Initializes `state` with its fade speeds and empty texts.
void mano_recording_manager_state_init(mano_recording_manager_state_t *state);

/// Releases owned texts of `state` without freeing the state itself.
void mano_recording_manager_state_destroy(
    mano_recording_manager_state_t *state);

#endif // MANO_GAME_UI_RECORDING_MANAGER_H
