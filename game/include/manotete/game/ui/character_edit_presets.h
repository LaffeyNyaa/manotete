#ifndef MANO_GAME_UI_CHARACTER_EDIT_PRESETS_H
#define MANO_GAME_UI_CHARACTER_EDIT_PRESETS_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/character_edit_fields.h"

typedef struct mano_game mano_game_t;

/// Sets the presets modal's inline message from a localized key.
void mano_character_edit_set_presets_message(const mano_game_t *game,
                                             const char *key, size_t key_size);

/// Clears the caret, selection and inner scroll of the preset editors.
void mano_character_edit_reset_preset_editors(const mano_frame_t *frame);

/// Draws the preset field row that opens the presets modal.
void mano_character_edit_draw_presets_field(
    const mano_game_t *game, const mano_frame_t *frame, mano_rect_t content,
    const mano_character_edit_metrics_t *metrics);

/// Cancels the presets modal, restoring the snapshot and deleting voices
/// created while it was open.
void mano_character_edit_close_presets_modal(const mano_game_t *game);

/// Validates and commits the presets modal.
void mano_character_edit_confirm_presets_modal(const mano_game_t *game);

#endif // MANO_GAME_UI_CHARACTER_EDIT_PRESETS_H
