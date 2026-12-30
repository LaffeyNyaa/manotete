#ifndef MANO_GAME_UI_PRESET_VOICE_ROW_TYPES_H
#define MANO_GAME_UI_PRESET_VOICE_ROW_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"

/// The four controls of the voice row plus the block height they need.
typedef struct mano_preset_voice_boxes {
    mano_rect_t play;
    mano_rect_t import_box;
    mano_rect_t remove;
    mano_rect_t display;
    float block_height;
} mano_preset_voice_boxes_t;

/// Callbacks the voice row issues when its buttons are pressed.
typedef struct mano_preset_voice_actions {
    void (*play)(void *user);
    void (*import_voice)(void *user);
    void (*remove_voice)(void *user);
    void *user;
} mano_preset_voice_actions_t;

#endif // MANO_GAME_UI_PRESET_VOICE_ROW_TYPES_H
