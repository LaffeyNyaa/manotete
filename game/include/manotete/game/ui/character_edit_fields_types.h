#ifndef MANO_GAME_UI_CHARACTER_EDIT_FIELDS_TYPES_H
#define MANO_GAME_UI_CHARACTER_EDIT_FIELDS_TYPES_H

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

/// Vertical anchors of the character editor form.
typedef struct mano_character_edit_metrics {
    float name_top;
    float color_top;
    float gender_top;
    float tts_top;
    float tone_top;
    float terms_top;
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

#endif // MANO_GAME_UI_CHARACTER_EDIT_FIELDS_TYPES_H
