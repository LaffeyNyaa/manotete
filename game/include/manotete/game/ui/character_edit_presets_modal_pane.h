#ifndef MANO_GAME_UI_CHARACTER_EDIT_PRESETS_MODAL_PANE_H
#define MANO_GAME_UI_CHARACTER_EDIT_PRESETS_MODAL_PANE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/ui/character_edit_fields.h"

typedef struct mano_game mano_game_t;
typedef struct mano_character mano_character_t;

/// Draws the name, speech and voice detail pane of the selected preset.
void mano_character_edit_draw_preset_detail(const mano_game_t *game,
                                            const mano_frame_t *frame,
                                            mano_character_t *entry,
                                            const mano_character_state_t *view,
                                            mano_rect_t pane, float body_bottom,
                                            bool ready, float alpha);

/// Stops a running voice preview when the selected preset changed or the modal
/// is no longer interactive.
void mano_character_edit_sync_preset_preview(const mano_game_t *game,
                                             const mano_character_t *entry,
                                             const mano_character_state_t *view,
                                             bool ready);

#endif // MANO_GAME_UI_CHARACTER_EDIT_PRESETS_MODAL_PANE_H
