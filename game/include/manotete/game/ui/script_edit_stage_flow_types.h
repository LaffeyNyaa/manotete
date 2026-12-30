#ifndef MANO_GAME_UI_SCRIPT_EDIT_STAGE_FLOW_TYPES_H
#define MANO_GAME_UI_SCRIPT_EDIT_STAGE_FLOW_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"

typedef struct mano_game mano_game_t;

typedef struct mano_map mano_map_t;

typedef struct mano_script_document mano_script_document_t;

typedef struct mano_script_line mano_script_line_t;

typedef struct mano_script_state mano_script_state_t;

/// Where a flat preview index lands in the script; a struct so the two out
/// indices cannot be handed to each other's place.
typedef struct mano_script_edit_flat_place {
    size_t scene;
    size_t line;
} mano_script_edit_flat_place_t;

/// What the stage should show this frame: the scene, line and map image.
typedef struct mano_script_edit_stage_target {
    size_t scene;
    size_t line_index;
    const mano_script_line_t *line;
    const char *image;
} mano_script_edit_stage_target_t;

#endif // MANO_GAME_UI_SCRIPT_EDIT_STAGE_FLOW_TYPES_H
