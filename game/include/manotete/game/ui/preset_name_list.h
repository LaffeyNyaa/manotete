#ifndef MANO_GAME_UI_PRESET_NAME_LIST_H
#define MANO_GAME_UI_PRESET_NAME_LIST_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/game/data/model_types.h"

#define MANO_PRESET_LIST_INSET 8.0F

/// Callbacks the name list invokes when a preset is added or removed.
typedef struct mano_preset_name_actions {
    void (*add)(void *user);
    void (*remove)(void *user, size_t index);
    void (*select)(void *user, size_t index);
    void *user;
} mano_preset_name_actions_t;

/// Draws the `Add Preset` and `Delete` buttons flanking the name list; returns
/// the box the delete button took, since the list ends one gap above it.
mano_rect_t mano_preset_name_list_draw_buttons(
    const mano_frame_t *frame, const mano_preset_list_t *presets,
    size_t selected_index, mano_rect_t content, float body_bottom, bool ready,
    float alpha, const mano_preset_name_actions_t *actions);

/// Draws one name row and reports whether it was pressed.
bool mano_preset_name_list_draw_row(const mano_frame_t *frame, mano_rect_t row,
                                    size_t index, const char *name,
                                    size_t name_size, bool selected,
                                    float alpha, bool ready);

#endif // MANO_GAME_UI_PRESET_NAME_LIST_H
