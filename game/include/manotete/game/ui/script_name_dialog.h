#ifndef MANO_GAME_UI_SCRIPT_NAME_DIALOG_H
#define MANO_GAME_UI_SCRIPT_NAME_DIALOG_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/engine/ui/widget_common.h"
#include "manotete/game/ui/form.h"

typedef struct mano_game mano_game_t;
typedef struct mano_frame mano_frame_t;
typedef struct mano_script_state mano_script_state_t;

#define MANO_SCRIPT_DIALOG_WIDTH 460.0F
#define MANO_SCRIPT_DIALOG_ERROR_HEIGHT 22.0F
#define MANO_SCRIPT_DIALOG_FIELD_GAP 10.0F
#define MANO_SCRIPT_DIALOG_FOOTER_GAP 16.0F

/// What the name dialog's height depends on.
typedef struct mano_script_name_dialog_options {
    bool has_error;
    bool has_map_row;
} mano_script_name_dialog_options_t;

/// @return OK and the owned localized message for `key`, with `name` in its
/// placeholder when non-empty; the caller frees `text`.
mano_text_result_t mano_script_name_dialog_localized_message(const char *key,
                                                             const char *name);

/// @return Height the name dialog needs for `options`, in logical pixels.
float mano_script_name_dialog_height(mano_script_name_dialog_options_t options);

/// Draws the name field and the map picker of the create dialog.
void mano_script_name_dialog_draw_rows(mano_game_t *game, mano_frame_t *frame,
                                       mano_script_state_t *state,
                                       mano_rect_t content, float alpha,
                                       bool ready,
                                       mano_text_input_result_t *name_result,
                                       float *error_top);

/// Draws the error line under the name field when there is one.
void mano_script_name_dialog_draw_name_error(mano_frame_t *frame,
                                             const char *error, float left,
                                             float top, float width,
                                             float opacity);

/// Applies the create dialog's footer action and the keys it answers.
void mano_script_name_dialog_apply_create_result(
    mano_frame_t *frame, mano_game_t *game, mano_script_state_t *state,
    mano_dialog_action_t action, bool ready, bool submitted, bool has_maps);

/// Renames the script the dialog was opened for, or records why it cannot.
void mano_script_name_dialog_confirm_rename(mano_game_t *game,
                                            mano_script_state_t *state);

#endif // MANO_GAME_UI_SCRIPT_NAME_DIALOG_H
