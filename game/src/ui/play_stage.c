#include "manotete/game/ui/play_stage.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/anim.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/play_shared.h"

void mano_play_stage_advance_script_actors(const mano_play_stage_state_t *state,
                                           float dt) {
    if (state == NULL) {
        return;
    }

    for (size_t index = 0; index < MANO_MAX_SCRIPT_ACTORS; ++index) {
        mano_play_stage_actor_t *actor = &state->script_actors[index];

        if ((actor->sprite == NULL || actor->sprite[0] == '\0') &&
            actor->alpha <= 0.0F && !actor->has_previous) {
            continue;
        }

        const float fade_step = dt * MANO_PLAY_STAGE_SPRITE_FADE_RATE;

        if (actor->alpha < actor->target_alpha) {
            actor->alpha = fminf(actor->target_alpha, actor->alpha + fade_step);
        } else {
            actor->alpha = fmaxf(actor->target_alpha, actor->alpha - fade_step);
        }

        actor->x = mano_anim_spring_step(
            actor->x, &actor->x_velocity, actor->target_x,
            (mano_anim_spring_timing_t){
                .delta_time = dt,
                .omega = MANO_PLAY_STAGE_SPRITE_SLIDE_OMEGA,
            });

        if (actor->has_previous) {
            actor->expression_fade +=
                dt * MANO_PLAY_STAGE_SPRITE_EXPRESSION_FADE_RATE;

            if (actor->expression_fade >= 1.0F) {
                actor->expression_fade = 1.0F;
                actor->has_previous = false;
            }
        }

        if (actor->target_alpha <= 0.0F &&
            actor->alpha <= MANO_PLAY_STAGE_MINIMUM_OPACITY) {
            memset(actor, 0, sizeof(*actor));
            actor->expression_fade = 1.0F;
            actor->x = 0.5F;
            actor->target_x = 0.5F;
            actor->humanoid = true;
            actor->previous_humanoid = true;
        }
    }
}

void mano_play_stage_retire_script_stage(mano_play_stage_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_play_text_clear(&state->script_background_src);
    memset(&state->script_background, 0, sizeof(state->script_background));

    for (size_t index = 0; index < MANO_MAX_SCRIPT_ACTORS; ++index) {
        free(state->script_actors[index].sprite);

        memset(&state->script_actors[index], 0,
               sizeof(state->script_actors[index]));

        state->script_actors[index].expression_fade = 1.0F;
        state->script_actors[index].x = 0.5F;
        state->script_actors[index].target_x = 0.5F;
        state->script_actors[index].humanoid = true;
        state->script_actors[index].previous_humanoid = true;
    }
}

static void play_sprite_snapshot_release(mano_play_sprite_snapshot_t *sprite) {
    free(sprite->path);
    sprite->path = NULL;
}

void mano_play_stage_state_release(mano_play_stage_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_play_text_release(&state->background_src);
    mano_play_text_release(&state->script_background_src);
    free(state->sprites);
    free(state->portraits);
    state->sprites = NULL;
    state->portraits = NULL;
    state->sprite_count = 0;
    state->sprite_capacity = 0;
    state->portrait_count = 0;
    state->portrait_capacity = 0;

    free(state->stage_snapshot.background);
    state->stage_snapshot.background = NULL;

    for (size_t index = 0; index < state->stage_snapshot.sprites.count;
         ++index) {
        play_sprite_snapshot_release(
            &state->stage_snapshot.sprites.items[index]);
    }

    free(state->stage_snapshot.sprites.items);
    state->stage_snapshot.sprites.items = NULL;
    state->stage_snapshot.sprites.count = 0;
    state->stage_snapshot.sprites.capacity = 0;

    mano_play_stage_retire_script_stage(state);
}
