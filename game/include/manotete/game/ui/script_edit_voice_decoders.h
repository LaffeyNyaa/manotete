#ifndef MANO_GAME_UI_SCRIPT_EDIT_VOICE_DECODERS_H
#define MANO_GAME_UI_SCRIPT_EDIT_VOICE_DECODERS_H

typedef struct mano_background_task_set mano_background_task_set_t;
typedef struct mano_script_state mano_script_state_t;

/// The decode threads behind a script editor's voice preview, created on first
/// use and owned by its state, so closing the editor joins whatever still
/// decodes instead of leaving the thread detached.
/// @return The decoders of `state`, or NULL when they cannot be allocated.
mano_background_task_set_t *
mano_script_edit_voice_decoders_of(const mano_script_state_t *state);

#endif // MANO_GAME_UI_SCRIPT_EDIT_VOICE_DECODERS_H
