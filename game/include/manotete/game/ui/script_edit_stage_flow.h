#ifndef MANO_GAME_UI_SCRIPT_EDIT_STAGE_FLOW_H
#define MANO_GAME_UI_SCRIPT_EDIT_STAGE_FLOW_H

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

bool mano_script_edit_stage_flow_flat_line_location(
    const mano_script_document_t *script, size_t index,
    mano_script_edit_flat_place_t *place);

const mano_script_line_t *
mano_script_edit_stage_flow_line_at(const mano_script_document_t *script,
                                    size_t scene, size_t line);

void mano_script_edit_stage_flow_sync_preview_target(
    const mano_script_document_t *script, const mano_script_state_t *state,
    bool preview, mano_script_edit_stage_target_t *target);

void mano_script_edit_stage_flow_begin_stage_fade_if_changed(
    mano_script_state_t *state, bool preview,
    const mano_script_edit_stage_target_t *target, const char *background);

void mano_script_edit_stage_flow_advance_stage_fade(mano_script_state_t *state,
                                                    float dt);

void mano_script_edit_stage_flow_commit_shown_stage(
    mano_script_state_t *state, bool preview,
    const mano_script_edit_stage_target_t *target, const char *background);

void mano_script_edit_stage_flow_reset_dialogue_scroll(
    mano_frame_t *frame, mano_script_state_t *state, bool fade_active,
    const mano_script_edit_stage_target_t *target);

void mano_script_edit_stage_flow_run_preview_flow(
    mano_game_t *game, mano_frame_t *frame, mano_script_state_t *state,
    const mano_map_t *map, const mano_script_edit_stage_target_t *target);

#endif // MANO_GAME_UI_SCRIPT_EDIT_STAGE_FLOW_H
