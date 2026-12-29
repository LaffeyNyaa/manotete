#ifndef MANO_GAME_UI_STATE_H
#define MANO_GAME_UI_STATE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/core/screen_router_types.h"
#include "manotete/game/ui/state_types.h"

/// Initializes `state` with the shared fade speeds; release owned texts with
/// `mano_overlay_state_destroy`.
void mano_overlay_state_init(mano_overlay_state_t *state);

/// Releases the owned error texts and queue of `state`.
void mano_overlay_state_destroy(mano_overlay_state_t *state);

/// Queues a copy of `title` and `message` behind the visible error dialog;
/// returns false when the queue is full or allocation fails.
bool mano_overlay_state_push_error(mano_overlay_state_t *state,
                                   const char *title, size_t title_size,
                                   const char *message, size_t message_size);

/// Decides where a new error goes: the dialog on screen keeps its text until it
/// is dismissed, an error arriving while it fades out waits in the queue, and
/// anything beyond the capacity is dropped.
mano_error_admission_t mano_admit_error(bool visible, bool fading,
                                        size_t queued);

/// Whether the error dialog shows nothing and its fade fully closed, so its
/// snapshot can be released and the next queued error may take over.
bool mano_error_dialog_idle(bool open, const mano_fade_t *error);

/// Whether a closed dialog has fully faded out, so its snapshot text may be
/// released without shrinking a panel that is still visible.
bool mano_dialog_released(const mano_fade_t *value);

/// Captures the kind the busy dialog reports on the frame it opens, storing
/// the latched flags in `state`: the panel outlives its job while it fades out,
/// and by then a job of the other kind may already be running behind it.
void mano_overlay_state_latch_busy_kind(mano_overlay_state_t *state, bool busy,
                                        bool exporting);

#endif // MANO_GAME_UI_STATE_H
