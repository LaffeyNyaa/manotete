#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/ui/color.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/play/room.h"
#include "manotete/game/play/rules.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/play_shared.h"
#include "manotete/game/ui/play_snapshot_painter.h"
#include "manotete/game/ui/play_stage.h"
#include "manotete/game/ui/play_view.h"
#include "manotete/game/ui/stage_sprite_layout.h"
#include "manotete/game/ui/ui_text.h"

#define MANO_PLAY_SCRIPT_ACTOR_SNAP_OPACITY 0.05F

static mano_play_sprite_slot_t *
play_sprite_slot_find(mano_play_stage_state_t *state, uint32_t player_id) {
    for (size_t index = 0U; index < state->sprite_count; ++index) {
        if (state->sprites[index].player_id == player_id) {
            return &state->sprites[index];
        }
    }

    return NULL;
}

static mano_play_sprite_slot_t *
play_sprite_slot_at(mano_play_stage_state_t *state, uint32_t player_id) {
    mano_play_sprite_slot_t *found = play_sprite_slot_find(state, player_id);

    if (found != NULL) {
        return found;
    }

    if (state->sprite_count >= state->sprite_capacity) {
        size_t next =
            state->sprite_capacity != 0U ? state->sprite_capacity : 8U;

        while (next <= state->sprite_count) {
            next *= 2U;
        }

        mano_play_sprite_slot_t *items =
            realloc(state->sprites, next * sizeof(*items));

        if (items == NULL) {
            return NULL;
        }

        state->sprites = items;
        state->sprite_capacity = next;
    }

    mano_play_sprite_slot_t *slot = &state->sprites[state->sprite_count++];
    memset(slot, 0, sizeof(*slot));
    slot->player_id = player_id;
    return slot;
}

void mano_play_view_draw_background(mano_play_view_t *view,
                                    const mano_game_t *game,
                                    const mano_frame_t *frame,
                                    const mano_play_room_t *room,
                                    bool has_scene, int scene) {
    mano_play_view_state_t *state = mano_play_view_state(view);

    const mano_rect_t viewport =
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame));

    mano_draw_list_fill(mano_surface_painter_draw(mano_frame_surfaces(frame)),
                        viewport, mano_play_stage_fill);

    const mano_text_result_t path =
        mano_play_room_scene_image(room, has_scene, scene);

    if (path.status != MANO_OK || path.text == NULL || path.text[0] == '\0') {
        free(path.text);
        memset(&state->stage.background, 0, sizeof(state->stage.background));
        return;
    }

    if (state->stage.background_src.size != strlen(path.text) ||
        memcmp(mano_play_text_cstr(&state->stage.background_src), path.text,
               strlen(path.text)) != 0) {
        (void)mano_play_text_set(&state->stage.background_src, path.text,
                                 strlen(path.text));
    }

    free(path.text);

    if (!mano_play_resolve_stage_image(
            game, mano_play_text_cstr(&state->stage.background_src),
            state->stage.background_src.size, &state->stage.background)) {
        return;
    }

    mano_stage_draw_background(
        mano_surface_painter_draw(mano_frame_surfaces(frame)), viewport,
        &state->stage.background);
}

void mano_play_view_draw_player(mano_play_view_t *view, const mano_game_t *game,
                                const mano_frame_t *frame,
                                const mano_play_player_t *player,
                                float opacity) {
    mano_play_view_state_t *state = mano_play_view_state(view);

    mano_play_sprite_slot_t *slot =
        play_sprite_slot_at(&state->stage, player->info.id);

    if (slot == NULL) {
        return;
    }

    const uint32_t current = mano_play_rules_current_expression(player);

    const bool has_previous =
        player->has_previous_expression && player->expression_fade < 1.0F;

    const uint32_t earlier =
        has_previous ? player->previous_expression : current;

    const char *current_path = mano_play_rules_expression_path(player, current);

    const bool current_ready =
        current_path != NULL &&
        mano_play_resolve_stage_image(game, current_path, strlen(current_path),
                                      &slot->images[0]);

    if (has_previous) {
        const char *earlier_path =
            mano_play_rules_expression_path(player, earlier);

        if (earlier_path != NULL) {
            (void)mano_play_resolve_stage_image(
                game, earlier_path, strlen(earlier_path), &slot->images[1]);
        }
    }

    if (!current_ready && !has_previous) {
        return;
    }

    const mano_sprite_change_t change = {
        .previous = has_previous ? &slot->images[1] : NULL,
        .current = &slot->images[0],
        .paint =
            {
                .center_x = player->x,
                .opacity = player->alpha * opacity,
            },
        .previous_humanoid =
            mano_play_rules_expression_humanoid(player, earlier),
        .current_humanoid =
            mano_play_rules_expression_humanoid(player, current),
        .fade = player->expression_fade,
    };

    const mano_stage_sprite_pair_t pair = mano_stage_make_sprite_pair(&change);

    const mano_rect_t viewport =
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame));

    mano_stage_sprite_change(
        mano_surface_painter_draw(mano_frame_surfaces(frame)), viewport, &pair);
}

void mano_play_view_capture_stage(mano_play_view_t *view,
                                  const mano_play_room_t *room, float opacity) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    mano_play_stage_snapshot_t *snapshot = &state->stage.stage_snapshot;
    snapshot->has_scene = state->stage.has_stage_scene;
    snapshot->scene = state->stage.stage_scene;
    free(snapshot->background);
    snapshot->background = NULL;

    if (state->stage.background_src.data != NULL) {
        const size_t size = state->stage.background_src.size;

        snapshot->background = mano_ui_text_duplicate(
            mano_play_text_cstr(&state->stage.background_src), size);
    }

    size_t used = 0U;

    for (size_t index = 0U; index < room->players.count; ++index) {
        const mano_play_player_t *player = &room->players.items[index];

        if (player->info.in_game == 0 ||
            player->alpha <= MANO_PLAY_STAGE_MINIMUM_OPACITY) {
            continue;
        }

        const uint32_t expression = mano_play_rules_current_expression(player);
        const char *path = mano_play_rules_expression_path(player, expression);

        if (path == NULL || path[0] == '\0') {
            continue;
        }

        if (used >= snapshot->sprites.count) {
            size_t next = snapshot->sprites.capacity != 0U
                              ? snapshot->sprites.capacity
                              : 8U;

            while (next <= used) {
                next *= 2U;
            }

            mano_play_sprite_snapshot_t *items =
                realloc(snapshot->sprites.items, next * sizeof(*items));

            if (items == NULL) {
                break;
            }

            snapshot->sprites.items = items;
            snapshot->sprites.capacity = next;
            snapshot->sprites.count = used + 1U;
        }

        mano_play_sprite_snapshot_t *sprite = &snapshot->sprites.items[used];
        free(sprite->path);
        sprite->path = malloc(strlen(path) + 1U);

        if (sprite->path == NULL) {
            continue;
        }

        memcpy(sprite->path, path, strlen(path) + 1U);
        sprite->x = player->x;
        sprite->alpha = player->alpha * opacity;

        sprite->humanoid =
            mano_play_rules_expression_humanoid(player, expression);

        ++used;
    }

    snapshot->sprites.count = used;
}

void mano_play_view_stage_script_actors(mano_play_view_t *view,
                                        const mano_game_t *game,
                                        const mano_play_script_line_t *line) {
    mano_play_view_state_t *state = mano_play_view_state(view);

    const size_t members = line->actors.count < MANO_MAX_SCRIPT_ACTORS
                               ? line->actors.count
                               : MANO_MAX_SCRIPT_ACTORS;

    for (size_t slot = 0U; slot < MANO_MAX_SCRIPT_ACTORS; ++slot) {
        mano_play_stage_actor_t *actor = &state->stage.script_actors[slot];

        if (slot >= members || line->actors.items[slot].sprite == NULL ||
            line->actors.items[slot].sprite[0] == '\0') {
            actor->target_alpha = 0.0F;
            continue;
        }

        const mano_play_script_actor_t *staged = &line->actors.items[slot];

        if (actor->sprite == NULL ||
            strcmp(actor->sprite, staged->sprite) != 0) {
            if (actor->sprite != NULL && actor->sprite[0] != '\0' &&
                actor->image.texture != MANO_TEXTURE_NONE) {
                actor->previous = actor->image;
                actor->has_previous = true;
                actor->previous_humanoid = actor->humanoid;
                actor->expression_fade = 0.0F;
            }

            free(actor->sprite);
            actor->sprite = malloc(strlen(staged->sprite) + 1U);

            if (actor->sprite != NULL) {
                memcpy(actor->sprite, staged->sprite,
                       strlen(staged->sprite) + 1U);
            }
        }

        actor->humanoid = staged->humanoid;
        actor->target_alpha = 1.0F;

        const mano_play_actor_placement_t placement = {
            .members = members,
            .position = (int)staged->position,
        };

        const mano_play_standing_layout_t layout = {
            .members = members,
            .slot = mano_play_rules_script_actor_slot(&placement),
        };

        actor->target_x = mano_play_rules_standing_x(&layout);

        if (actor->alpha <= MANO_PLAY_SCRIPT_ACTOR_SNAP_OPACITY) {
            actor->x = actor->target_x;
            actor->x_velocity = 0.0F;
        }

        if (actor->sprite != NULL) {
            (void)mano_play_resolve_stage_image(
                game, actor->sprite, strlen(actor->sprite), &actor->image);
        }
    }
}

void mano_play_view_draw_script_actors(mano_play_view_t *view,
                                       const mano_frame_t *frame) {
    const mano_play_view_state_t *state = mano_play_view_state_const(view);

    const mano_rect_t viewport =
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame));

    for (size_t index = 0U; index < MANO_MAX_SCRIPT_ACTORS; ++index) {
        const mano_play_stage_actor_t *actor =
            &state->stage.script_actors[index];

        const bool has_previous =
            actor->has_previous && actor->expression_fade < 1.0F;

        const mano_stage_sprite_pair_t pair = {
            .previous =
                has_previous ? actor->previous.texture : MANO_TEXTURE_NONE,
            .current = actor->image.texture,
            .previous_width = has_previous ? actor->previous.width : 0.0F,
            .previous_height = has_previous ? actor->previous.height : 0.0F,
            .current_width = actor->image.width,
            .current_height = actor->image.height,
            .paint = {.center_x = actor->x, .opacity = actor->alpha},
            .previous_humanoid = actor->previous_humanoid,
            .current_humanoid = actor->humanoid,
            .fade = actor->expression_fade,
        };

        mano_stage_sprite_change(
            mano_surface_painter_draw(mano_frame_surfaces(frame)), viewport,
            &pair);
    }
}

static void play_draw_script_stage(mano_play_view_t *view, mano_game_t *game,
                                   mano_frame_t *frame,
                                   const mano_play_room_t *room) {
    mano_play_view_state_t *state = mano_play_view_state(view);

    const mano_rect_t viewport =
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame));

    mano_draw_list_fill(mano_surface_painter_draw(mano_frame_surfaces(frame)),
                        viewport, mano_play_stage_fill);

    const char *background = room->script.line.background;
    const size_t size = background != NULL ? strlen(background) : 0U;

    if (state->stage.script_background_src.size != size ||
        (size > 0U &&
         memcmp(mano_play_text_cstr(&state->stage.script_background_src),
                background, size) != 0)) {
        (void)mano_play_text_set(&state->stage.script_background_src,
                                 background, size);

        memset(&state->stage.script_background, 0,
               sizeof(state->stage.script_background));
    }

    if (mano_play_resolve_stage_image(
            game, mano_play_text_cstr(&state->stage.script_background_src),
            state->stage.script_background_src.size,
            &state->stage.script_background)) {
        mano_stage_draw_background(
            mano_surface_painter_draw(mano_frame_surfaces(frame)), viewport,
            &state->stage.script_background);
    }

    mano_play_view_stage_script_actors(view, game, &room->script.line);
    mano_play_view_draw_script_actors(view, frame);
}

void mano_play_view_draw_play_stage(mano_play_view_t *view,
                                    const mano_game_t *game,
                                    const mano_frame_t *frame) {
    mano_play_view_state_t *state = mano_play_view_state(view);
    const mano_play_room_t *room = mano_game_active_play_room_const(game);

    if (room == NULL) {
        return;
    }

    int32_t scene = 0;
    const bool has_scene = mano_play_room_current_scene(room, &scene);
    const float dt = mano_frame_metrics_dt(mano_frame_metrics_of(frame));

    // A playback owns the stage: the room's players are hidden and a scene
    // switch the script makes is part of the script, not a walk to fade.
    if (room->script.active) {
        state->stage.has_shown_scene = has_scene;
        state->stage.shown_scene = scene;
        memset(&state->stage.transition, 0, sizeof(state->stage.transition));
        state->script_panel.stage_live = true;
        play_draw_script_stage(view, game, frame, room);
        return;
    }

    if (state->script_panel.stage_live) {
        mano_play_stage_retire_script_stage(&state->stage);
        state->script_panel.stage_live = false;
    }

    if (!state->stage.has_shown_scene) {
        state->stage.has_shown_scene = has_scene;
        state->stage.shown_scene = scene;
    }

    if (has_scene != state->stage.has_shown_scene ||
        (has_scene && scene != state->stage.shown_scene)) {
        if (state->stage.transition.phase == MANO_PLAY_SCENE_FADE_NONE) {
            state->stage.transition.outgoing = state->stage.stage_snapshot;

            memset(&state->stage.stage_snapshot, 0,
                   sizeof(state->stage.stage_snapshot));

            state->stage.transition.phase = MANO_PLAY_SCENE_FADE_IN;
            state->stage.transition.alpha = 0.0F;
        }

        state->stage.has_shown_scene = has_scene;
        state->stage.shown_scene = scene;
    }

    if (state->stage.transition.phase == MANO_PLAY_SCENE_FADE_IN) {
        mano_play_snapshot_painter_draw(game, frame,
                                        &state->stage.transition.outgoing,
                                        1.0F - state->stage.transition.alpha);

        state->stage.transition.alpha +=
            dt / MANO_PLAY_STAGE_SCENE_FADE_SECONDS;

        if (state->stage.transition.alpha >= 1.0F) {
            state->stage.transition.alpha = 1.0F;
            state->stage.transition.phase = MANO_PLAY_SCENE_FADE_OUT;
        }
    } else {
        mano_play_view_draw_background(view, game, frame, room, has_scene,
                                       scene);

        const float opacity =
            state->stage.transition.phase == MANO_PLAY_SCENE_FADE_OUT
                ? 1.0F - state->stage.transition.alpha
                : 1.0F;

        for (size_t index = 0U; index < room->players.count; ++index) {
            const mano_play_player_t *player = &room->players.items[index];

            if (player->info.in_game != 0 &&
                player->alpha > MANO_PLAY_STAGE_MINIMUM_OPACITY) {
                mano_play_view_draw_player(view, game, frame, player, opacity);
            }
        }

        mano_play_view_capture_stage(view, room, opacity);

        if (state->stage.transition.phase == MANO_PLAY_SCENE_FADE_OUT) {
            state->stage.transition.alpha -=
                dt / MANO_PLAY_STAGE_SCENE_FADE_SECONDS;

            if (state->stage.transition.alpha <= 0.0F) {
                state->stage.transition.alpha = 0.0F;
                state->stage.transition.phase = MANO_PLAY_SCENE_FADE_NONE;
            }
        }
    }

    if (state->stage.transition.phase != MANO_PLAY_SCENE_FADE_NONE) {
        const uint8_t alpha = (uint8_t)fminf(
            255.0F, fmaxf(0.0F, state->stage.transition.alpha * 255.0F));

        const mano_color_t black = {0U, 0U, 0U, alpha};

        mano_draw_list_fill(
            mano_surface_painter_draw(mano_frame_surfaces(frame)),
            mano_frame_metrics_viewport(mano_frame_metrics_of(frame)), black);
    }
}
