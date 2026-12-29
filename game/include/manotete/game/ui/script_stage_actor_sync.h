#ifndef MANO_GAME_UI_SCRIPT_STAGE_ACTOR_SYNC_H
#define MANO_GAME_UI_SCRIPT_STAGE_ACTOR_SYNC_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/ui/state_script.h"

typedef struct mano_game mano_game_t;
typedef struct mano_script_state mano_script_state_t;

/// One sprite the current line asks the stage to show, resolved to the picture
/// the actor layer draws this frame.
typedef struct mano_script_stage_draw_target {
    char *character_id;
    size_t slot;
    mano_texture_id_t texture;
    int width;
    int height;
    float center;
    bool humanoid;
    bool resolved;
} mano_script_stage_draw_target_t;

/// Owned collection of stage draw targets; release with
/// `mano_script_stage_draw_targets_destroy`.
typedef struct mano_script_stage_draw_target_list {
    mano_script_stage_draw_target_t *items;
    size_t count;
    size_t capacity;
} mano_script_stage_draw_target_list_t;

void mano_script_stage_draw_targets_destroy(
    mano_script_stage_draw_target_list_t *targets);

/// The sprites the given line asks for, with each texture resolved and its
/// pixel size measured on first use.
mano_status_t
mano_script_stage_collect_targets(mano_game_t *game, mano_script_state_t *state,
                                  const mano_script_line_t *line,
                                  mano_script_stage_draw_target_list_t *out);

/// Applies the targets to the actors, keeping an outgoing picture for its
/// cross-fade.
void mano_script_stage_reconcile_actors(
    mano_script_stage_actors_t *actors,
    const mano_script_stage_draw_target_list_t *targets);

/// Advances every actor's fade, slide and expression cross-fade one frame.
void mano_script_stage_advance_actors(mano_script_stage_actors_t *actors,
                                      float dt);

#endif // MANO_GAME_UI_SCRIPT_STAGE_ACTOR_SYNC_H
