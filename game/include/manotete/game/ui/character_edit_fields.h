#ifndef MANO_GAME_UI_CHARACTER_EDIT_FIELDS_H
#define MANO_GAME_UI_CHARACTER_EDIT_FIELDS_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/game/core/game_types.h"
#include "manotete/game/ui/card_grid_drawer.h"
#include "manotete/game/ui/character_edit_fields_types.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/scene_edit_page.h"
#include "manotete/game/ui/voice_preview.h"

#define MANO_CHARACTER_PERSONA_CAPACITY 8192U

#define MANO_CHARACTER_PERSONA_BOX_LINES 7U

#define MANO_CHARACTER_BODY_GAP 12.0F

#define MANO_CHARACTER_MESSAGE_GAP 16.0F

#define MANO_CHARACTER_SECTION_HEIGHT 26.0F

typedef struct mano_game mano_game_t;

typedef struct mano_character mano_character_t;

typedef struct mano_panel_block mano_panel_block_t;

/// Initializes an empty character view state.
void mano_character_state_init(mano_character_state_t *view);

/// Releases every buffer and label owned by `view`.
void mano_character_state_destroy(mano_character_state_t *view);

/// Copies the stored character into the view's edit buffers.
void mano_character_edit_sync_character(mano_character_state_t *view,
                                        const mano_character_t *entry);

/// @return Number of selectable gender options.
size_t mano_character_edit_gender_option_count(void);

/// Validates and commits the character name field.
void mano_character_edit_commit_name(const mano_game_t *game,
                                     const mano_character_state_t *view,
                                     mano_character_t *entry);

/// Tints the text of a color channel field when its value is rejected.
void mano_character_edit_tint_input_text(const mano_frame_t *frame,
                                         mano_widget_id_t id, mano_rect_t box);

/// Rebuilds the localized gender and TTS option labels.
void mano_character_edit_sync_option_labels(mano_character_state_t *view);

/// Draws the name field and the RGB color channels.
void mano_character_edit_draw_name_and_color(
    const mano_game_t *game, const mano_frame_t *frame,
    const mano_character_state_t *view, mano_character_t *entry,
    mano_rect_t name_control, mano_rect_t color_control,
    const mano_character_edit_metrics_t *metrics);

/// Draws the gender dropdown; its option panel blocks the controls it covers
/// through `covered`.
void mano_character_edit_draw_gender_dropdown(const mano_game_t *game,
                                              const mano_frame_t *frame,
                                              mano_character_state_t *view,
                                              mano_character_t *entry,
                                              mano_rect_t control,
                                              mano_panel_block_t *covered);

/// Draws the TTS language dropdown; its option panel blocks the controls it
/// covers through `covered`.
void mano_character_edit_draw_tts_dropdown(const mano_game_t *game,
                                           const mano_frame_t *frame,
                                           mano_character_state_t *view,
                                           mano_character_t *entry,
                                           mano_rect_t control,
                                           mano_panel_block_t *covered);

#endif // MANO_GAME_UI_CHARACTER_EDIT_FIELDS_H
