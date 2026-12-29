#ifndef MANO_GAME_UI_STATE_TYPES_H
#define MANO_GAME_UI_STATE_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/core/screen_router_types.h"
#include "manotete/game/ui/fade.h"

/// One error waiting behind the visible dialog, shown once the previous one
/// has finished fading out. Both texts are `malloc`ed and owned by the entry.
typedef struct mano_queued_error {
    char *title;
    char *message;
} mano_queued_error_t;

/// How many errors may wait behind the visible dialog. The newest beyond it is
/// dropped, because the failure that arrived first is the one the player still
/// has to read.
#define MANO_ERROR_QUEUE_CAPACITY 8U

/// The fps hud and the import dialogs drawn over every screen. The heap-owned
/// texts and queue belong to the state and are released by
/// `mano_overlay_state_destroy`.
typedef struct mano_overlay_state {
    mano_fade_t busy;
    mano_fade_t error;
    mano_fade_t hud_fade;

    /// The job kind the busy panel is showing, frozen when it opened.
    bool busy_open;

    bool busy_exporting;

    /// The texts the error dialog draws, frozen when it opened.
    char *error_title;

    char *error_message;

    /// Errors that arrived while the previous one was still fading out.
    mano_queued_error_t *error_queue;

    size_t error_queue_count;
    size_t error_queue_capacity;
} mano_overlay_state_t;

#endif // MANO_GAME_UI_STATE_TYPES_H
