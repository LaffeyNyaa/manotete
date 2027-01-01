#include "manotete/game/ui/script_edit_stage.h"

#include <stdint.h>
#include <string.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/ui/script_edit_dialogue.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_edit_stage_draw.h"
#include "manotete/game/ui/script_edit_stage_flow.h"
#include "manotete/game/ui/script_editor_host.h"

static const char *mano_script_edit_target_image(
    const mano_map_t *map, const mano_script_document_t *script, size_t scene) {
    if (script == NULL || scene >= script->scenes.count) {
        return NULL;
    }

    const mano_script_scene_entry_t *entry = &script->scenes.items[scene];

    if (map == NULL || !entry->has_map_scene || entry->map_scene < 0) {
        return NULL;
    }

    const mano_scene_t *bound =
        mano_map_scene_const_at(map, (size_t)entry->map_scene);

    return bound != NULL ? bound->image : NULL;
}

static void
mano_script_edit_sync_stage_preview(const mano_script_editor_host_t *host,
                                    const mano_frame_t *frame,
                                    const mano_script_state_t *state) {
    const float dt = mano_frame_metrics_dt(mano_frame_metrics_of(frame));

    mano_script_document_t *script =
        mano_script_editor_host_current_script(host);

    if (script == NULL) {
        return;
    }

    mano_script_editor_host_update_voice_preview(host, state, dt);
    mano_script_editor_host_update_preview_black(host, state, dt);

    const mano_map_t *map = mano_script_editor_host_bound_map(host);
    const bool preview = mano_script_state_preview_active(state);
    mano_script_edit_stage_target_t target;
    memset(&target, 0, sizeof(target));
    target.scene = mano_script_state_scene_index(state);
    target.line_index = mano_script_state_line_index(state);

    mano_script_edit_stage_flow_sync_preview_target(script, state, preview,
                                                    &target);

    target.image = mano_script_edit_target_image(map, script, target.scene);

    if (preview && (!mano_script_state_has_preview_typer_line(state) ||
                    mano_script_state_preview_typer_line_value(state) !=
                        mano_script_state_preview_line(state))) {
        mano_script_state_set_has_preview_typer_line(state, true);

        mano_script_state_set_preview_typer_line_value(
            state, mano_script_state_preview_line(state));

        mano_script_state_set_preview_typer_frames(state, 0);
        mano_script_state_set_preview_delay_frames(state, 0);
        mano_script_state_set_preview_voice_frames(state, 0);

        const size_t length =
            target.line != NULL && target.line->text != NULL
                ? mano_utf8_count(target.line->text, strlen(target.line->text))
                : 0;

        mano_typewriter_reset(mano_script_state_preview_typer(state), length);
    }

    mano_script_edit_stage_flow_begin_stage_fade_if_changed(
        state, preview, &target, target.image);

    const bool was_fading_in =
        mano_script_state_stage_fade(state)->phase == MANO_STAGE_FADE_PHASE_IN;

    mano_script_edit_stage_flow_advance_stage_fade(state, dt);

    if (was_fading_in && mano_script_state_stage_fade(state)->phase ==
                             MANO_STAGE_FADE_PHASE_OUT) {
        mano_script_edit_stage_flow_commit_shown_stage(state, preview, &target,
                                                       target.image);
    }
}

static void
mano_script_edit_draw_stage_layers(const mano_script_editor_host_t *host,
                                   const mano_frame_t *frame,
                                   const mano_script_state_t *state) {
    mano_script_document_t *script =
        mano_script_editor_host_current_script(host);

    if (script == NULL) {
        return;
    }

    const mano_map_t *map = mano_script_editor_host_bound_map(host);
    const bool preview = mano_script_state_preview_active(state);
    mano_script_edit_stage_target_t target;
    memset(&target, 0, sizeof(target));
    target.scene = mano_script_state_scene_index(state);
    target.line_index = mano_script_state_line_index(state);

    mano_script_edit_stage_flow_sync_preview_target(script, state, preview,
                                                    &target);

    target.image = mano_script_edit_target_image(map, script, target.scene);

    const mano_stage_fade_t *fade = mano_script_state_stage_fade(state);
    const bool fade_active = fade->phase != MANO_STAGE_FADE_PHASE_NONE;
    const mano_script_line_t *draw_line = target.line;
    const char *draw_image = target.image;

    if (fade->phase == MANO_STAGE_FADE_PHASE_IN) {
        const bool has_scene = fade->has_scene && fade->has_line;

        draw_line = has_scene ? mano_script_edit_stage_flow_line_at(
                                    script, fade->scene, fade->line)
                              : NULL;

        draw_image = fade->background;
    }

    mano_script_editor_host_draw_stage_background(host, frame, state,
                                                  draw_image);

    const float sprite_opacity = fade_active ? 1.0F - fade->alpha : 1.0F;

    mano_script_editor_host_draw_stage_sprites(host, frame, state, draw_line,
                                               sprite_opacity);

    if (fade_active && fade->alpha > 0.0F) {
        const float alpha = fade->alpha > 1.0F ? 1.0F : fade->alpha;
        const mano_color_t black = {0, 0, 0, (uint8_t)(alpha * 255.0F)};

        mano_draw_list_fill(
            mano_surface_painter_draw(mano_frame_surfaces(frame)),
            mano_frame_metrics_viewport(mano_frame_metrics_of(frame)), black);
    }

    mano_script_edit_stage_flow_reset_dialogue_scroll(frame, state, fade_active,
                                                      &target);

    const mano_script_line_t empty_line = {0};

    mano_script_editor_host_draw_script_dialogue(
        host, frame, fade_active ? &empty_line : target.line,
        preview && !fade_active ? mano_script_state_preview_typer(state)
                                : NULL);

    if (!fade_active) {
        mano_script_edit_stage_flow_commit_shown_stage(state, preview, &target,
                                                       target.image);
    }

    if (!preview || fade_active ||
        mano_preview_black_blocking(mano_script_state_black(state))) {
        return;
    }

    mano_script_edit_stage_flow_run_preview_flow(
        mano_script_editor_host_owner(host), frame, state, map, &target);
}

void mano_script_editor_host_draw_script_edit_stage(
    const mano_script_editor_host_t *host) {
    if (host == NULL) {
        return;
    }

    mano_game_t *game = mano_script_editor_host_owner(host);
    mano_script_state_t *state = mano_game_script_view(game);

    if (state == NULL) {
        return;
    }

    mano_frame_t *frame = mano_context_frame(mano_game_ui(game));
    mano_script_edit_sync_stage_preview(host, frame, state);
    mano_script_edit_draw_stage_layers(host, frame, state);
}
