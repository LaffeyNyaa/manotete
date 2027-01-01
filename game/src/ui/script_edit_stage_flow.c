#include "manotete/game/ui/script_edit_stage_flow.h"

#include <math.h>
#include <string.h>

#include "manotete/engine/core/utf8.h"
#include "manotete/engine/ui/scroll_widget.h"
#include "manotete/engine/ui/types.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/play/stage_motion.h"
#include "manotete/game/ui/script_edit_dialogue.h"
#include "manotete/game/ui/script_edit_preview.h"
#include "manotete/game/ui/script_editor_host.h"

#define MANO_SCRIPT_EXPORT_LINE_DELAY_SECONDS 5.0
#define MANO_SCRIPT_EXPORT_TYPING_SPEED 32.0

static int mano_script_edit_pacing_frames(double seconds, int frame_rate) {
    const double frames = ceil(seconds * (double)frame_rate);
    return frames > 1.0 ? (int)frames : 1;
}

bool mano_script_edit_stage_flow_flat_line_location(
    const mano_script_document_t *script, size_t index,
    mano_script_edit_flat_place_t *place) {
    if (script == NULL || place == NULL) {
        return false;
    }

    for (size_t current = 0; current < script->scenes.count; ++current) {
        const size_t count = script->scenes.items[current].lines.count;

        if (index < count) {
            place->scene = current;
            place->line = index;
            return true;
        }

        index -= count;
    }

    return false;
}

const mano_script_line_t *
mano_script_edit_stage_flow_line_at(const mano_script_document_t *script,
                                    size_t scene, size_t line) {
    if (script == NULL || scene >= script->scenes.count ||
        line >= script->scenes.items[scene].lines.count) {
        return NULL;
    }

    return &script->scenes.items[scene].lines.items[line];
}

void mano_script_edit_stage_flow_sync_preview_target(
    const mano_script_document_t *script, const mano_script_state_t *state,
    bool preview, mano_script_edit_stage_target_t *target) {
    if (script == NULL || state == NULL || target == NULL) {
        return;
    }

    if (preview && mano_script_state_preview_line(state) <
                       mano_script_state_preview_end(state)) {
        mano_script_edit_flat_place_t place;

        if (mano_script_edit_stage_flow_flat_line_location(
                script, mano_script_state_preview_line(state), &place)) {
            target->scene = place.scene;
            target->line_index = place.line;

            target->line = mano_script_edit_stage_flow_line_at(
                script, place.scene, place.line);
        }

        return;
    }

    if (!preview) {
        target->line = mano_script_edit_stage_flow_line_at(
            script, target->scene, target->line_index);
    }
}

void mano_script_edit_stage_flow_begin_stage_fade_if_changed(
    const mano_script_state_t *state, bool preview,
    const mano_script_edit_stage_target_t *target, const char *background) {
    if (state == NULL || target == NULL) {
        return;
    }

    mano_stage_fade_t *fade = mano_script_state_stage_fade(state);

    if (fade->phase != MANO_STAGE_FADE_PHASE_NONE) {
        return;
    }

    bool changed = false;

    if (preview) {
        changed =
            mano_script_state_has_preview_shown_scene(state) &&
            target->scene != mano_script_state_preview_shown_scene_value(state);
    } else {
        const char *current = mano_script_state_stage_background(state);

        changed =
            mano_script_state_stage_initialized(state) &&
            (target->scene != mano_script_state_stage_scene_value(state) ||
             (background != NULL && current != NULL &&
              strcmp(background, current) != 0) ||
             (background == NULL && current != NULL && current[0] != '\0'));
    }

    if (!changed) {
        return;
    }

    mano_script_edit_stage_fade_from_t from;
    memset(&from, 0, sizeof(from));

    if (preview && mano_script_state_has_preview_shown_scene(state) &&
        mano_script_state_has_preview_shown_line(state)) {
        from.has_scene = true;
        from.scene = mano_script_state_preview_shown_scene_value(state);
        from.has_line = true;
        from.line = mano_script_state_preview_shown_line_value(state);
    } else {
        from.has_scene = mano_script_state_has_stage_scene(state);
        from.scene = mano_script_state_stage_scene_value(state);
        from.has_line = mano_script_state_has_stage_line(state);
        from.line = mano_script_state_stage_line_value(state);
    }

    mano_script_edit_preview_start_stage_fade(
        state, from, mano_script_state_stage_background(state),
        strlen(mano_script_state_stage_background(state)));
}

static void
mano_script_edit_advance_export_fade(const mano_script_state_t *state,
                                     bool fading_in) {
    mano_stage_fade_t *fade = mano_script_state_stage_fade(state);

    const int limit = mano_script_edit_pacing_frames(
        (double)MANO_PLAY_STAGE_SCENE_FADE_SECONDS,
        mano_script_state_export_frame_rate(state));

    ++fade->frames;
    const float progress = (float)fade->frames / (float)limit;

    if (fading_in) {
        fade->alpha = progress < 1.0F ? progress : 1.0F;

        if (fade->frames >= limit) {
            fade->alpha = 1.0F;
            fade->phase = MANO_STAGE_FADE_PHASE_OUT;
            fade->frames = 0;
        }

        return;
    }

    fade->alpha = 1.0F - progress > 0.0F ? 1.0F - progress : 0.0F;

    if (fade->frames >= limit) {
        fade->alpha = 0.0F;
        fade->phase = MANO_STAGE_FADE_PHASE_NONE;
        fade->frames = 0;
    }
}

void mano_script_edit_stage_flow_advance_stage_fade(
    const mano_script_state_t *state, float dt) {
    if (state == NULL) {
        return;
    }

    mano_stage_fade_t *fade = mano_script_state_stage_fade(state);
    const bool fading_in = fade->phase == MANO_STAGE_FADE_PHASE_IN;

    if (!fading_in && fade->phase != MANO_STAGE_FADE_PHASE_OUT) {
        return;
    }

    if (mano_script_state_export_mode(state)) {
        mano_script_edit_advance_export_fade(state, fading_in);
        return;
    }

    if (fading_in) {
        fade->alpha += dt / MANO_PLAY_STAGE_SCENE_FADE_SECONDS;

        if (fade->alpha >= 1.0F) {
            fade->alpha = 1.0F;
            fade->phase = MANO_STAGE_FADE_PHASE_OUT;
        }

        return;
    }

    fade->alpha -= dt / MANO_PLAY_STAGE_SCENE_FADE_SECONDS;

    if (fade->alpha <= 0.0F) {
        fade->alpha = 0.0F;
        fade->phase = MANO_STAGE_FADE_PHASE_NONE;
    }
}

void mano_script_edit_stage_flow_commit_shown_stage(
    const mano_script_state_t *state, bool preview,
    const mano_script_edit_stage_target_t *target, const char *background) {
    if (state == NULL || target == NULL) {
        return;
    }

    if (preview) {
        mano_script_state_set_has_preview_shown_scene(state, true);
        mano_script_state_set_preview_shown_scene_value(state, target->scene);
        mano_script_state_set_has_preview_shown_line(state, true);

        mano_script_state_set_preview_shown_line_value(state,
                                                       target->line_index);
    } else {
        mano_script_state_set_has_stage_scene(state, true);
        mano_script_state_set_stage_scene_value(state, target->scene);
        mano_script_state_set_has_stage_line(state, true);
        mano_script_state_set_stage_line_value(state, target->line_index);
    }

    mano_script_state_set_stage_background(
        state, background != NULL ? background : "",
        background != NULL ? strlen(background) : 0);

    mano_script_state_set_stage_initialized(state, true);
}

void mano_script_edit_stage_flow_reset_dialogue_scroll(
    const mano_frame_t *frame, const mano_script_state_t *state,
    bool fade_active, const mano_script_edit_stage_target_t *target) {
    if (fade_active || state == NULL || target == NULL) {
        return;
    }

    if (mano_script_state_has_dialogue_scroll_scene(state) &&
        mano_script_state_dialogue_scroll_scene_value(state) == target->scene &&
        mano_script_state_has_dialogue_scroll_line(state) &&
        mano_script_state_dialogue_scroll_line_value(state) ==
            target->line_index) {
        return;
    }

    mano_script_state_set_has_dialogue_scroll_scene(state, true);
    mano_script_state_set_dialogue_scroll_scene_value(state, target->scene);
    mano_script_state_set_has_dialogue_scroll_line(state, true);
    mano_script_state_set_dialogue_scroll_line_value(state, target->line_index);

    mano_scroll_widget_reset(
        mano_frame_scrolling(frame),
        mano_widget_key(MANO_SCRIPT_EDIT_DIALOGUE_SCROLL_NAME,
                        MANO_SCRIPT_EDIT_DIALOGUE_SCROLL_SIZE));
}

static void mano_script_edit_advance_preview_typing(
    const mano_script_state_t *state,
    const mano_script_edit_stage_target_t *target) {
    if (!mano_script_state_export_mode(state)) {
        return;
    }

    const int frames = mano_script_state_preview_typer_frames(state) + 1;
    mano_script_state_set_preview_typer_frames(state, frames);

    const int characters =
        target->line != NULL && target->line->text != NULL
            ? (int)mano_utf8_count(target->line->text,
                                   strlen(target->line->text))
            : 0;

    const int typing_frames = mano_script_edit_pacing_frames(
        (double)characters *
            (double)mano_script_state_export_frame_rate(state) /
            MANO_SCRIPT_EXPORT_TYPING_SPEED,
        1);

    if (frames >= typing_frames) {
        mano_typewriter_finish(mano_script_state_preview_typer(state));
    }
}

void mano_script_edit_stage_flow_run_preview_flow(
    const mano_game_t *game, const mano_frame_t *frame,
    const mano_script_state_t *state, const mano_map_t *map,
    const mano_script_edit_stage_target_t *target) {
    if (state == NULL || target == NULL) {
        return;
    }

    const size_t preview_line = mano_script_state_preview_line(state);

    if (preview_line < mano_script_state_preview_end(state) &&
        (!mano_script_state_has_played_token(state) ||
         mano_script_state_played_token_value(state) != preview_line)) {
        mano_script_state_set_has_played_token(state, true);
        mano_script_state_set_played_token_value(state, preview_line);

        mano_script_editor_host_start_preview_line(
            mano_game_script_ui(game), state, map, target->scene, target->line);
    }

    const float dt = mano_frame_metrics_dt(mano_frame_metrics_of(frame));
    mano_typewriter_t *typer = mano_script_state_preview_typer(state);
    mano_typewriter_advance(typer, dt);
    mano_script_edit_advance_preview_typing(state, target);

    if (mano_script_state_voice_mode(state) == MANO_VOICE_PREVIEW_MODE_LINE) {
        if (mano_script_state_voice_pending(state) ||
            !mano_script_state_voice_finished(state) ||
            !mano_typewriter_complete(typer)) {
            return;
        }

        mano_script_editor_host_advance_preview(mano_game_script_ui(game));
        return;
    }

    if (!mano_typewriter_complete(typer)) {
        mano_script_state_set_preview_timer(state, 0.0F);
        return;
    }

    if (mano_script_state_export_mode(state)) {
        const int delay_frames =
            mano_script_state_preview_delay_frames(state) + 1;

        mano_script_state_set_preview_delay_frames(state, delay_frames);

        if (delay_frames >= mano_script_edit_pacing_frames(
                                MANO_SCRIPT_EXPORT_LINE_DELAY_SECONDS,
                                mano_script_state_export_frame_rate(state))) {
            mano_script_editor_host_advance_preview(mano_game_script_ui(game));
        }

        return;
    }

    const float timer = mano_script_state_preview_timer(state) + dt;
    mano_script_state_set_preview_timer(state, timer);

    if (timer >= (float)MANO_SCRIPT_EXPORT_LINE_DELAY_SECONDS) {
        mano_script_editor_host_advance_preview(mano_game_script_ui(game));
    }
}
