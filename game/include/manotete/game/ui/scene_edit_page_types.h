#ifndef MANO_GAME_UI_SCENE_EDIT_PAGE_TYPES_H
#define MANO_GAME_UI_SCENE_EDIT_PAGE_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/game/ui/card_grid_drawer.h"
#include "manotete/game/ui/fade.h"
#include "manotete/game/ui/form_types.h"
#include "manotete/game/ui/scene_edit_layout.h"

typedef struct mano_game mano_game_t;

typedef struct mano_map mano_map_t;

typedef struct mano_map_editor_state mano_map_editor_state_t;

typedef struct mano_scene mano_scene_t;

typedef struct mano_panel_block mano_panel_block_t;

/// Owned list of NUL-terminated labels kept while a dropdown stays open.
typedef struct mano_label_list {
    char **items;
    size_t count;
    size_t capacity;
} mano_label_list_t;

/// View state of one scene editor visit. Allocated by the scene editor host
/// into `mano_game_scene_view_slot`.
struct mano_scene_state {
    size_t synced_scene;
    bool preview_ready;
    mano_fade_t preview_fade;
    mano_fade_t adjacent_modal;
    mano_reorder_list_view_t adjacent;
    mano_dropdown_state_t adjacent_dropdown;
    mano_dropdown_state_t music_dropdown;
    bool adjacent_dialog_open;

    /// Heap-owned edit buffers; the text field widget reallocs them in place.
    mano_text_buffer_t name;

    mano_text_buffer_t x;
    mano_text_buffer_t y;
    mano_text_buffer_t z;
    mano_text_buffer_t yaw;

    /// Cached music dropdown labels and the key they were built for.
    mano_label_list_t music_labels;

    uint64_t music_labels_key;
};

typedef struct mano_scene_state mano_scene_state_t;

#endif // MANO_GAME_UI_SCENE_EDIT_PAGE_TYPES_H
