#ifndef MANO_GAME_UI_SCRIPT_EDIT_STAGE_FLOW_H
#define MANO_GAME_UI_SCRIPT_EDIT_STAGE_FLOW_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/ui/frame.h"
#include "manotete/game/ui/script_edit_stage_flow_types.h"

typedef struct mano_game mano_game_t;

typedef struct mano_map mano_map_t;

typedef struct mano_script_document mano_script_document_t;

typedef struct mano_script_line mano_script_line_t;

typedef struct mano_script_state mano_script_state_t;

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
    const mano_script_state_t *state, bool preview,
    const mano_script_edit_stage_target_t *target, const char *background);

void mano_script_edit_stage_flow_advance_stage_fade(
    const mano_script_state_t *state, float dt);

void mano_script_edit_stage_flow_commit_shown_stage(
    const mano_script_state_t *state, bool preview,
    const mano_script_edit_stage_target_t *target, const char *background);

void mano_script_edit_stage_flow_reset_dialogue_scroll(
    const mano_frame_t *frame, const mano_script_state_t *state,
    bool fade_active, const mano_script_edit_stage_target_t *target);

void mano_script_edit_stage_flow_run_preview_flow(
    const mano_game_t *game, const mano_frame_t *frame,
    const mano_script_state_t *state, const mano_map_t *map,
    const mano_script_edit_stage_target_t *target);

#endif // MANO_GAME_UI_SCRIPT_EDIT_STAGE_FLOW_H
