#include "manotete/game/ui/script_edit_stage_draw.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/gpu/renderer_types.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/game/core/game.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/ui/script_stage_actor_sync.h"
#include "manotete/game/ui/stage_image_resolver.h"
#include "manotete/game/ui/stage_sprite_layout.h"

void mano_script_editor_host_draw_stage_background(
    const mano_script_editor_host_t *host, const mano_frame_t *frame,
    const mano_script_state_t *state, const char *path) {
    if (host == NULL || frame == NULL || state == NULL) {
        return;
    }

    const size_t size = path != NULL ? strlen(path) : 0;

    if (size == 0) {
        mano_script_state_set_stage_background(state, "", 0);
        mano_script_state_set_background_texture(state, MANO_TEXTURE_NONE);
        mano_script_state_set_background_width(state, 0);
        mano_script_state_set_background_height(state, 0);
        return;
    }

    const char *current = mano_script_state_stage_background(state);

    if (current == NULL || strcmp(current, path) != 0) {
        mano_script_state_set_stage_background(state, path, size);
        mano_script_state_set_background_texture(state, MANO_TEXTURE_NONE);
        mano_script_state_set_background_width(state, 0);
        mano_script_state_set_background_height(state, 0);
    }

    mano_play_stage_image_t image;
    image.texture = mano_script_state_background_texture(state);
    image.width = (float)mano_script_state_background_width(state);
    image.height = (float)mano_script_state_background_height(state);

    if (!mano_stage_image_resolver_resolve_path(
            mano_script_editor_host_owner(host), path, size, &image)) {
        mano_script_state_set_background_texture(state, MANO_TEXTURE_NONE);
        mano_script_state_set_background_width(state, 0);
        mano_script_state_set_background_height(state, 0);
        return;
    }

    mano_script_state_set_background_texture(state, image.texture);
    mano_script_state_set_background_width(state, (int)image.width);
    mano_script_state_set_background_height(state, (int)image.height);

    mano_stage_draw_background(
        mano_surface_painter_draw(mano_frame_surfaces(frame)),
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame)), &image);
}

void mano_script_editor_host_draw_stage_sprites(
    const mano_script_editor_host_t *host, const mano_frame_t *frame,
    const mano_script_state_t *state, const mano_script_line_t *line,
    float opacity) {
    if (host == NULL || frame == NULL || state == NULL) {
        return;
    }

    mano_script_stage_draw_target_list_t targets;
    memset(&targets, 0, sizeof(targets));

    if (mano_script_stage_collect_targets(mano_script_editor_host_owner(host),
                                          state, line, &targets) != MANO_OK) {
        return;
    }

    mano_script_stage_actors_t *actors = mano_script_state_stage_actors(state);
    mano_script_stage_reconcile_actors(actors, &targets);

    mano_script_stage_advance_actors(
        actors, mano_frame_metrics_dt(mano_frame_metrics_of(frame)));

    const mano_rect_t viewport =
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame));

    mano_draw_list_t *draw =
        mano_surface_painter_draw(mano_frame_surfaces(frame));

    for (size_t i = 0; i < actors->count; ++i) {
        const mano_script_stage_actor_t *actor = &actors->items[i];

        const mano_play_stage_image_t current = {
            actor->texture,
            (float)actor->width,
            (float)actor->height,
        };

        const bool has_previous =
            actor->has_previous_texture && actor->expression_fade < 1.0F;

        const mano_play_stage_image_t previous = {
            has_previous ? actor->previous_texture : MANO_TEXTURE_NONE,
            (float)actor->previous_width,
            (float)actor->previous_height,
        };

        const mano_sprite_change_t change = {
            has_previous ? &previous : NULL,
            &current,
            {actor->x, actor->alpha * opacity},
            actor->previous_humanoid,
            actor->humanoid,
            actor->expression_fade,
        };

        const mano_stage_sprite_pair_t pair =
            mano_stage_make_sprite_pair(&change);

        // One command blends the two images pixel by pixel, so the outgoing
        // sprite never dims the scene through the character.
        mano_stage_sprite_change(draw, viewport, &pair);
    }

    mano_script_stage_draw_targets_destroy(&targets);
}
