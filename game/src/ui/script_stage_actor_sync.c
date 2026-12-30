#include "manotete/game/ui/script_stage_actor_sync.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/anim.h"
#include "manotete/engine/gpu/renderer.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/model.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/script_editor_host.h"

static const mano_expression_t *
mano_script_stage_find_expression(const mano_character_t *character,
                                  const mano_script_actor_t *actor) {
    if (character == NULL || actor == NULL || actor->expression == NULL) {
        return NULL;
    }

    for (size_t i = 0; i < character->expressions.count; ++i) {
        const mano_expression_t *item = character->expressions.items + i;

        if (item->name != NULL && strcmp(item->name, actor->expression) == 0) {
            return item;
        }
    }

    return character->expressions.count > 0 ? character->expressions.items
                                            : NULL;
}

static void
mano_script_stage_target_release(mano_script_stage_draw_target_t *target) {
    free(target->character_id);
    target->character_id = NULL;
}

// Stores a copy of the target and takes ownership of its character_id; a
// false result means the item was not stored and the caller still owns it.
static bool
mano_script_stage_targets_push(mano_script_stage_draw_target_list_t *out,
                               const mano_script_stage_draw_target_t *target) {
    for (size_t i = 0; i < out->count; ++i) {
        if (out->items[i].slot == target->slot) {
            mano_script_stage_target_release(out->items + i);
            out->items[i] = *target;
            return true;
        }
    }

    if (out->count == out->capacity) {
        const size_t capacity = out->capacity == 0U ? 4U : out->capacity * 2U;

        mano_script_stage_draw_target_t *items =
            realloc(out->items, capacity * sizeof(*items));

        if (items == NULL) {
            return false;
        }

        out->items = items;
        out->capacity = capacity;
    }

    out->items[out->count++] = *target;
    return true;
}

void mano_script_stage_draw_targets_destroy(
    mano_script_stage_draw_target_list_t *targets) {
    if (targets == NULL) {
        return;
    }

    for (size_t i = 0; i < targets->count; ++i) {
        mano_script_stage_target_release(targets->items + i);
    }

    free(targets->items);
    targets->items = NULL;
    targets->count = 0;
    targets->capacity = 0;
}

mano_status_t
mano_script_stage_collect_targets(mano_game_t *game, mano_script_state_t *state,
                                  const mano_script_line_t *line,
                                  mano_script_stage_draw_target_list_t *out) {
    (void)state;

    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    out->items = NULL;
    out->count = 0;
    out->capacity = 0;

    if (line == NULL) {
        return MANO_OK;
    }

    const size_t members = line->actors.count;

    for (size_t index = 0; index < members; ++index) {
        const mano_script_actor_t *actor = line->actors.items + index;

        const mano_character_t *character =
            mano_script_editor_host_character_by_id(
                mano_game_script_ui(game), actor->character_id,
                actor->character_id != NULL ? strlen(actor->character_id) : 0);

        if (character == NULL) {
            continue;
        }

        const mano_expression_t *expression =
            mano_script_stage_find_expression(character, actor);

        if (expression == NULL) {
            continue;
        }

        mano_script_stage_draw_target_t target = {0};

        target.character_id = mano_script_strdup(
            actor->character_id,
            actor->character_id != NULL ? strlen(actor->character_id) : 0);

        if (target.character_id == NULL) {
            mano_script_stage_target_release(&target);
            mano_script_stage_draw_targets_destroy(out);
            return MANO_ERR_ALLOC;
        }

        target.slot = index;
        target.humanoid = !expression->non_humanoid;

        const mano_play_actor_placement_t placement = {members,
                                                       actor->position};

        const mano_play_standing_layout_t group = {
            members,
            mano_play_rules_script_actor_slot(&placement),
        };

        target.center = mano_play_rules_standing_x(&group);

        const mano_texture_id_t texture =
            expression->sprite == NULL || expression->sprite[0] == '\0'
                ? MANO_TEXTURE_NONE
                : mano_game_resolve_texture(game, expression->sprite);

        if (texture != MANO_TEXTURE_NONE) {
            const mano_pixel_size_t size =
                mano_renderer_texture_size(mano_game_gpu(game), texture);

            if (size.height > 0) {
                target.texture = texture;
                target.width = size.width;
                target.height = size.height;
                target.resolved = true;
            }
        }

        if (!mano_script_stage_targets_push(out, &target)) {
            mano_script_stage_target_release(&target);
            mano_script_stage_draw_targets_destroy(out);
            return MANO_ERR_ALLOC;
        }
    }

    return MANO_OK;
}

static void
mano_script_stage_actors_push(mano_script_stage_actors_t *actors,
                              const mano_script_stage_draw_target_t *target) {
    if (actors->count == actors->capacity) {
        const size_t capacity =
            actors->capacity == 0U ? 4U : actors->capacity * 2U;

        mano_script_stage_actor_t *items =
            realloc(actors->items, capacity * sizeof(*items));

        if (items == NULL) {
            return;
        }

        actors->items = items;
        actors->capacity = capacity;
    }

    mano_script_stage_actor_t item = {0};

    item.character_id = mano_script_strdup(
        target->character_id,
        target->character_id != NULL ? strlen(target->character_id) : 0);

    if (item.character_id == NULL) {
        return;
    }

    item.slot = target->slot;
    item.texture = target->texture;
    item.width = target->width;
    item.height = target->height;
    item.humanoid = target->humanoid;
    item.alpha = 0.0F;
    item.target_alpha = 1.0F;
    item.x = target->center;
    item.target_x = target->center;
    item.x_velocity = 0.0F;
    item.expression_fade = 1.0F;
    actors->items[actors->count++] = item;
}

static bool mano_script_stage_targets_has_slot(
    const mano_script_stage_draw_target_list_t *targets, size_t slot) {
    for (size_t i = 0; i < targets->count; ++i) {
        if (targets->items[i].slot == slot) {
            return true;
        }
    }

    return false;
}

void mano_script_stage_reconcile_actors(
    mano_script_stage_actors_t *actors,
    const mano_script_stage_draw_target_list_t *targets) {
    if (actors == NULL || targets == NULL) {
        return;
    }

    for (size_t i = 0; i < targets->count; ++i) {
        const mano_script_stage_draw_target_t *target = targets->items + i;
        mano_script_stage_actor_t *found = NULL;

        for (size_t j = 0; j < actors->count; ++j) {
            if (actors->items[j].slot == target->slot) {
                found = actors->items + j;
                break;
            }
        }

        if (found == NULL) {
            if (target->resolved) {
                mano_script_stage_actors_push(actors, target);
            }

            continue;
        }

        if (target->resolved && found->texture != target->texture) {
            found->has_previous_texture = true;
            found->previous_texture = found->texture;
            found->previous_width = found->width;
            found->previous_height = found->height;
            found->previous_humanoid = found->humanoid;
            found->expression_fade = 0.0F;
            found->texture = target->texture;
            found->width = target->width;
            found->height = target->height;
            found->humanoid = target->humanoid;
        } else if (target->resolved) {
            found->humanoid = target->humanoid;
        }

        if (target->character_id != NULL) {
            char *copy = mano_script_strdup(target->character_id,
                                            strlen(target->character_id));

            if (copy != NULL) {
                free(found->character_id);
                found->character_id = copy;
            }
        }

        if (found->alpha <= 0.05F) {
            found->x = target->center;
            found->x_velocity = 0.0F;
        }

        found->target_x = target->center;
        found->target_alpha = 1.0F;
    }

    for (size_t i = 0; i < actors->count; ++i) {
        if (!mano_script_stage_targets_has_slot(targets,
                                                actors->items[i].slot)) {
            actors->items[i].target_alpha = 0.0F;
        }
    }
}

void mano_script_stage_advance_actors(mano_script_stage_actors_t *actors,
                                      float dt) {
    if (actors == NULL) {
        return;
    }

    const float alpha_step = dt * MANO_PLAY_STAGE_SPRITE_FADE_RATE;

    for (size_t i = 0; i < actors->count; ++i) {
        mano_script_stage_actor_t *actor = actors->items + i;

        if (actor->alpha < actor->target_alpha) {
            actor->alpha = actor->target_alpha < actor->alpha + alpha_step
                               ? actor->target_alpha
                               : actor->alpha + alpha_step;
        } else if (actor->alpha > actor->target_alpha) {
            actor->alpha = actor->target_alpha > actor->alpha - alpha_step
                               ? actor->target_alpha
                               : actor->alpha - alpha_step;
        }

        const mano_anim_spring_timing_t timing = {
            dt,
            MANO_PLAY_STAGE_SPRITE_SLIDE_OMEGA,
        };

        actor->x = mano_anim_spring_step(actor->x, &actor->x_velocity,
                                         actor->target_x, timing);

        if (actor->has_previous_texture) {
            actor->expression_fade +=
                dt * MANO_PLAY_STAGE_SPRITE_EXPRESSION_FADE_RATE;

            if (actor->expression_fade >= 1.0F) {
                actor->expression_fade = 1.0F;
                actor->has_previous_texture = false;
            }
        }
    }

    size_t kept = 0;

    for (size_t i = 0; i < actors->count; ++i) {
        mano_script_stage_actor_t *actor = actors->items + i;

        if (actor->target_alpha <= 0.0F &&
            actor->alpha <= MANO_PLAY_STAGE_MINIMUM_OPACITY) {
            free(actor->character_id);
            continue;
        }

        if (kept != i) {
            actors->items[kept] = *actor;
        }

        ++kept;
    }

    actors->count = kept;
}
