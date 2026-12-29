#ifndef MANO_GAME_UI_CHARACTER_EDIT_FIELDS_H
#define MANO_GAME_UI_CHARACTER_EDIT_FIELDS_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/game/core/game_types.h"
#include "manotete/game/ui/card_grid_drawer.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/form.h"
#include "manotete/game/ui/scene_edit_page.h"
#include "manotete/game/ui/voice_preview.h"

#define MANO_CHARACTER_PERSONA_CAPACITY 8192U
#define MANO_CHARACTER_PERSONA_BOX_LINES 7U
#define MANO_CHARACTER_BODY_GAP 12.0F
#define MANO_CHARACTER_MESSAGE_GAP 16.0F
#define MANO_CHARACTER_SECTION_HEIGHT 26.0F

/// Vertical anchors of the character editor form.
typedef struct mano_character_edit_metrics {
    float name_top;
    float color_top;
    float gender_top;
    float tts_top;
    float tone_top;
    float presets_top;
    float persona_top;
    float section_top;
    float grid_top;
    float grid_height;
    float message_top;
    float content_height;
} mano_character_edit_metrics_t;

/// Per-visit view state of the character editor, allocated into
/// `mano_game_character_view_slot`.
struct mano_character_state {
    size_t synced_character;
    char *synced_id;
    bool expressions_ready;
    mano_fade_t expressions_fade;
    mano_reorder_list_view_t expressions;
    mano_fade_t expression_modal;
    mano_fade_t terms_modal;
    mano_fade_t presets_modal;
    mano_fade_t tone_modal;
    mano_fade_t delete_modal;
    mano_fade_t package_message_modal;
    char package_message_text[MANO_GAME_MESSAGE_CAPACITY];
    size_t preset_index;

    mano_text_buffer_t name;
    mano_text_buffer_t persona;
    mano_text_buffer_t red;
    mano_text_buffer_t green;
    mano_text_buffer_t blue;
    int gender_index;
    int tts_index;
    bool gender_open;
    bool tts_open;

    char *options_language;
    mano_label_list_t gender_options;
    mano_label_list_t tts_options;

    /// Voice preview and the key of the preset it currently belongs to.
    mano_voice_preview_t *preset_preview;

    char *preset_preview_source;
};
typedef struct mano_character_state mano_character_state_t;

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
void mano_character_edit_commit_name(mano_game_t *game,
                                     mano_character_state_t *view,
                                     mano_character_t *entry);

/// Tints the text of a color channel field when its value is rejected.
void mano_character_edit_tint_input_text(mano_frame_t *frame,
                                         mano_widget_id_t id, mano_rect_t box);

/// Rebuilds the localized gender and TTS option labels.
void mano_character_edit_sync_option_labels(mano_character_state_t *view);

/// Draws the field labels of the character form.
void mano_character_edit_draw_labels(mano_frame_t *frame, mano_rect_t name_row,
                                     mano_rect_t color_row,
                                     mano_rect_t gender_row,
                                     mano_rect_t tts_row);

/// Draws the name field and the RGB color channels.
void mano_character_edit_draw_name_and_color(
    mano_game_t *game, mano_frame_t *frame, mano_character_state_t *view,
    mano_character_t *entry, mano_rect_t name_control,
    mano_rect_t color_control, const mano_character_edit_metrics_t *metrics);

/// Draws the gender dropdown.
void mano_character_edit_draw_gender_dropdown(
    mano_game_t *game, mano_frame_t *frame, mano_character_state_t *view,
    mano_character_t *entry, mano_rect_t control, mano_panel_block_t *covered);

/// Draws the TTS language dropdown and the terms button.
void mano_character_edit_draw_tts_and_terms(
    mano_game_t *game, mano_frame_t *frame, mano_character_state_t *view,
    mano_character_t *entry, mano_rect_t control,
    const mano_character_edit_metrics_t *metrics, mano_panel_block_t *covered);

#endif // MANO_GAME_UI_CHARACTER_EDIT_FIELDS_H
