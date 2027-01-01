#ifndef MANO_GAME_UI_SCRIPT_EDIT_PREVIEW_FLOW_H
#define MANO_GAME_UI_SCRIPT_EDIT_PREVIEW_FLOW_H

typedef struct mano_game mano_game_t;
typedef struct mano_script_state mano_script_state_t;

/// Starts closing the preview behind the black mask instead of dropping it at
/// once, so the editor never flashes the previewed stage.
void mano_script_edit_preview_begin_closing(const mano_game_t *game,
                                            const mano_script_state_t *state);

/// Drops everything the preview put on the stage, so the editor shows its own
/// content again.
void mano_script_edit_preview_finish_content(const mano_game_t *game,
                                             const mano_script_state_t *state);

#endif // MANO_GAME_UI_SCRIPT_EDIT_PREVIEW_FLOW_H
