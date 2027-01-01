#ifndef MANO_GAME_UI_ONLINE_CONFIG_FIELDS_H
#define MANO_GAME_UI_ONLINE_CONFIG_FIELDS_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/game/core/text_list_types.h"
#include "manotete/game/ui/form_types.h"
#include "manotete/game/ui/online_api_dialog_types.h"
#include "manotete/game/ui/online_models.h"

typedef struct mano_frame mano_frame_t;
typedef struct mano_panel_block mano_panel_block_t;

#define MANO_ONLINE_CONFIG_PANEL_WIDTH 760.0F
#define MANO_ONLINE_CONFIG_VOICE_PANEL_WIDTH 560.0F
#define MANO_ONLINE_CONFIG_FORM_ROW_GAP 12.0F
#define MANO_ONLINE_CONFIG_FORM_HEIGHT                                         \
    ((3.0F * (36.0F + MANO_ONLINE_CONFIG_FORM_ROW_GAP)) -                      \
     MANO_ONLINE_CONFIG_FORM_ROW_GAP)
#define MANO_ONLINE_CONFIG_VOICES_BUTTON_PADDING 16.0F
#define MANO_ONLINE_CONFIG_VOICE_DELETE_PADDING 24.0F
#define MANO_ONLINE_CONFIG_VOICE_CANCEL_PADDING 32.0F
#define MANO_ONLINE_CONFIG_VOICES_BUTTON_GAP 8.0F
#define MANO_ONLINE_CONFIG_FOOTER_GAP 16.0F
#define MANO_ONLINE_CONFIG_VOICE_LIST_GAP 8.0F
#define MANO_ONLINE_CONFIG_VOICE_ROW_HEIGHT 32.0F
#define MANO_ONLINE_CONFIG_VOICE_ROW_PITCH 40.0F
#define MANO_ONLINE_CONFIG_VOICE_EMPTY_HEIGHT 30.0F
#define MANO_ONLINE_CONFIG_VOICE_LIST_MAX 320.0F

/// One editable stage form: dropdown positions and an owned API key. The
/// dropdown states are borrowed from the persistent modal, so an open panel
/// survives the per-frame form rebuild.
typedef struct mano_online_config_form {
    int provider_index;
    int model_index;
    mano_dropdown_state_t *provider_state;
    mano_dropdown_state_t *model_state;
    mano_text_buffer_t key;
} mano_online_config_form_t;

/// Initializes a form with `key` copied (NULL means empty).
void mano_online_config_form_init(mano_online_config_form_t *form,
                                  int provider_index, int model_index,
                                  const char *key, size_t key_size);

/// Releases the form's owned key and zeroes it.
void mano_online_config_form_destroy(mano_online_config_form_t *form);

/// Rebuilds the localized provider labels of every stage when the language
/// changed.
void mano_online_config_fields_sync_labels(mano_online_api_state_t *state);

/// @return Borrowed provider labels of `stage`.
const mano_text_list_t *
mano_online_config_fields_provider_labels(const mano_online_api_state_t *state,
                                          mano_online_stage_t stage);

/// Draws the provider, model and key rows of one stage inside `content`.
/// `provider_state` and `model_state` are the persistent dropdown states of
/// the modal; the open panel is covered by `covered` while it overlaps the
/// rows below it.
void mano_online_config_fields_draw_form(
    const mano_frame_t *frame, const mano_online_api_state_t *state,
    mano_rect_t content, float top, mano_online_stage_t stage,
    mano_online_config_form_t *form, float opacity, bool focus_request,
    float model_trailing, mano_dropdown_state_t *provider_state,
    mano_dropdown_state_t *model_state, mano_panel_block_t *covered);

/// Draws the cloned voice rows in `box` and reports which row's delete button
/// was pressed, or SIZE_MAX when none was.
size_t mano_online_config_fields_draw_voice_list(const mano_frame_t *frame,
                                                 const mano_text_list_t *ids,
                                                 const char *widget_prefix,
                                                 mano_rect_t box,
                                                 float opacity);

#endif // MANO_GAME_UI_ONLINE_CONFIG_FIELDS_H
