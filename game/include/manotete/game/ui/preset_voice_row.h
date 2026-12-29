#ifndef MANO_GAME_UI_PRESET_VOICE_ROW_H
#define MANO_GAME_UI_PRESET_VOICE_ROW_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"

/// Width a side button adds to its measured text so preset rows match.
#define MANO_PRESETS_SIDE_BUTTON_EXTRA 8.0F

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

/// The share the detail rows give their label, measured from the widest of
/// their labels so the name and voice controls line up.
float mano_preset_voice_row_label_share(mano_frame_t *frame, mano_rect_t pane);

/// Measures the row from the button labels the current language provides.
mano_preset_voice_boxes_t
mano_preset_voice_row_measure_boxes(mano_frame_t *frame, mano_rect_t control,
                                    float voice_top);

/// Draws the stored file name, or the placeholder while no voice is set.
void mano_preset_voice_row_draw_display(mano_frame_t *frame,
                                        mano_rect_t display_box,
                                        const char *voice, size_t voice_size,
                                        float alpha);

/// Draws the preview, import and remove buttons of the row.
void mano_preset_voice_row_draw_buttons(
    mano_frame_t *frame, const mano_preset_voice_boxes_t *boxes, bool has_voice,
    bool previewing, float alpha, bool ready,
    const mano_preset_voice_actions_t *actions);

/// The item a running voice preview belongs to, so selecting another preset
/// stops the preview even when two presets share a voice file.
/// @param character_id Borrowed character identity.
/// @param index Preset index.
/// @param voice Borrowed stored voice path.
/// @return OK and the malloced key, which the caller frees; ERR_ALLOC on
/// failure.
mano_text_result_t mano_preset_voice_row_preview_key(const char *character_id,
                                                     size_t index,
                                                     const char *voice,
                                                     size_t voice_size);

#endif // MANO_GAME_UI_PRESET_VOICE_ROW_H
