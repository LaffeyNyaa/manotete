#include "manotete/game/ui/script_edit_preview.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/media/audio.h"
#include "manotete/engine/ui/context.h"
#include "manotete/engine/ui/draw_list.h"
#include "manotete/engine/ui/frame_metrics.h"
#include "manotete/engine/ui/surface_painter.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/ui/dialogue.h"
#include "manotete/game/ui/script_assets.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_edit_preview_flow.h"
#include "manotete/game/ui/script_editor_host.h"

#define MANO_SCRIPT_PREVIEW_BLACK_FADE 0.5F
#define MANO_SCRIPT_PREVIEW_BLACK_HOLD 1.0F

static size_t
mano_script_edit_total_lines(const mano_script_document_t *script) {
    size_t total = 0;

    for (size_t i = 0; i < script->scenes.count; ++i) {
        total += script->scenes.items[i].lines.count;
    }

    return total;
}

static float mano_script_edit_clamp01(float value) {
    return value < 0.0F ? 0.0F : (value > 1.0F ? 1.0F : value);
}

void mano_script_edit_preview_start_stage_fade(
    mano_script_state_t *state, mano_script_edit_stage_fade_from_t from,
    const char *background, size_t background_size) {
    if (state == NULL) {
        return;
    }

    mano_stage_fade_t *fade = mano_script_state_stage_fade(state);
    memset(fade, 0, sizeof(*fade));
    fade->phase = MANO_STAGE_FADE_PHASE_IN;
    fade->has_scene = from.has_scene;
    fade->scene = from.scene;
    fade->has_line = from.has_line;
    fade->line = from.line;

    if (background != NULL && background_size > 0) {
        const size_t size = background_size < 512U ? background_size : 511U;
        char *copy = malloc(size + 1U);

        if (copy != NULL) {
            memcpy(copy, background, size);
            copy[size] = '\0';
            free(fade->background);
            fade->background = copy;
        }
    }
}

bool mano_script_editor_host_preview_available(
    const mano_script_editor_host_t *host, bool scene_only) {
    if (host == NULL) {
        return false;
    }

    const mano_game_t *game = mano_script_editor_host_owner(host);

    mano_script_document_t *script =
        mano_script_editor_host_current_script(host);

    if (script == NULL) {
        return false;
    }

    if (!scene_only) {
        return mano_script_edit_total_lines(script) > 0;
    }

    const mano_script_state_t *state = mano_game_script_view(game);

    const size_t scene =
        state != NULL ? mano_script_state_scene_index(state) : 0;

    return scene < script->scenes.count &&
           script->scenes.items[scene].lines.count > 0;
}

void mano_script_editor_host_begin_preview(
    const mano_script_editor_host_t *host, bool scene_only) {
    if (host == NULL) {
        return;
    }

    mano_game_t *game = mano_script_editor_host_owner(host);
    mano_script_state_t *state = mano_game_script_view(game);

    if (state == NULL) {
        return;
    }

    mano_script_document_t *script =
        mano_script_editor_host_current_script(host);

    if (script == NULL) {
        return;
    }

    size_t start = 0;
    size_t end = mano_script_edit_total_lines(script);

    if (scene_only) {
        const size_t scene = mano_script_state_scene_index(state);

        if (scene < script->scenes.count) {
            for (size_t i = 0; i < scene; ++i) {
                start += script->scenes.items[i].lines.count;
            }

            end = start + script->scenes.items[scene].lines.count;
        } else {
            end = 0;
        }
    }

    mano_script_editor_host_stop_voice_preview(host, state);

    if (start >= end) {
        return;
    }

    mano_script_state_set_preview_line(state, start);
    mano_script_state_set_preview_end(state, end);
    mano_script_state_set_preview_timer(state, 0.0F);
    mano_preview_black_t *black = mano_script_state_black(state);
    memset(black, 0, sizeof(*black));
    mano_script_state_set_has_preview_shown_scene(state, false);
    mano_script_state_set_has_preview_shown_line(state, false);
    free(mano_script_state_stage_fade(state)->background);

    memset(mano_script_state_stage_fade(state), 0,
           sizeof(*mano_script_state_stage_fade(state)));

    mano_script_state_set_stage_background(state, "", 0);
    mano_script_state_set_stage_initialized(state, false);
    mano_script_state_set_voice_mode(state, MANO_VOICE_PREVIEW_MODE_NONE);
    mano_script_state_set_voice_pending(state, false);
    mano_script_state_set_voice_finished(state, false);
    mano_script_state_set_voice_remaining(state, 0.0F);
    mano_script_state_set_has_played_token(state, false);
    mano_script_state_set_preview_active(state, true);
    mano_script_state_set_preview_scene_only(state, scene_only);
    mano_script_state_set_chrome_visible(state, false);
    mano_script_state_set_preview_music_path(state, "", 0);

    if (!mano_script_state_export_mode(state)) {
        black->phase = MANO_PREVIEW_BLACK_PHASE_COVER;
    }

    mano_typewriter_t *typer = mano_script_state_preview_typer(state);
    typer->shown = 0.0F;
    typer->length = 0;
    mano_script_state_set_has_preview_typer_line(state, false);

    mano_text_list_t *assets = mano_script_state_preview_assets(state);
    mano_text_list_destroy(assets);

    if (scene_only) {
        *assets = mano_script_editor_host_scene_paths(
            host, mano_script_state_scene_index(state));
    } else {
        *assets = mano_script_editor_host_script_paths(host);
    }

    mano_script_editor_host_prefetch(host, assets);

    mano_audio_t *audio = mano_game_audio(game);

    if (audio != NULL && !mano_script_state_export_mode(state)) {
        mano_audio_stop_music(audio, 0.0F);
    }
}

void mano_script_editor_host_end_preview(
    const mano_script_editor_host_t *host) {
    if (host == NULL) {
        return;
    }

    mano_script_state_t *state =
        mano_game_script_view(mano_script_editor_host_owner(host));

    if (state == NULL || !mano_script_state_preview_active(state)) {
        return;
    }

    if (mano_script_state_export_mode(state)) {
        mano_script_edit_preview_finish_content(
            mano_script_editor_host_owner(host), state);

        memset(mano_script_state_black(state), 0, sizeof(mano_preview_black_t));
        return;
    }

    mano_script_edit_preview_begin_closing(mano_script_editor_host_owner(host),
                                           state);
}

void mano_script_editor_host_advance_preview(
    const mano_script_editor_host_t *host) {
    if (host == NULL) {
        return;
    }

    mano_game_t *game = mano_script_editor_host_owner(host);
    mano_script_state_t *state = mano_game_script_view(game);

    if (state == NULL || !mano_script_state_preview_active(state)) {
        return;
    }

    const size_t line = mano_script_state_preview_line(state);

    if (line + 1U >= mano_script_state_preview_end(state)) {
        mano_script_editor_host_end_preview(host);
        return;
    }

    mano_script_editor_host_stop_voice_preview(host, state);
    mano_script_state_set_preview_line(state, line + 1U);
    mano_script_state_set_preview_timer(state, 0.0F);
    mano_script_state_set_has_played_token(state, false);
    mano_script_state_set_voice_mode(state, MANO_VOICE_PREVIEW_MODE_NONE);
    mano_script_state_set_voice_pending(state, false);
    mano_script_state_set_voice_finished(state, false);
    mano_script_state_set_voice_remaining(state, 0.0F);
    mano_script_state_set_preview_typer_frames(state, 0);
    mano_script_state_set_preview_voice_frames(state, 0);
    mano_script_state_set_preview_delay_frames(state, 0);
}

void mano_script_editor_host_draw_script_preview_black(
    const mano_script_editor_host_t *host) {
    if (host == NULL) {
        return;
    }

    mano_script_state_t *state =
        mano_game_script_view(mano_script_editor_host_owner(host));

    if (state == NULL) {
        return;
    }

    const float alpha =
        mano_script_edit_clamp01(mano_script_state_black(state)->alpha);

    if (alpha <= 0.0F) {
        return;
    }

    mano_frame_t *frame =
        mano_context_frame(mano_game_ui(mano_script_editor_host_owner(host)));

    const mano_color_t black = {0, 0, 0, (uint8_t)(alpha * 255.0F)};

    mano_draw_list_fill(
        mano_surface_painter_draw(mano_frame_surfaces(frame)),
        mano_frame_metrics_viewport(mano_frame_metrics_of(frame)), black);
}

void mano_script_editor_host_update_preview_black(
    const mano_script_editor_host_t *host, mano_script_state_t *state,
    float delta) {
    if (host == NULL || state == NULL) {
        return;
    }

    mano_game_t *game = mano_script_editor_host_owner(host);
    mano_preview_black_t *black = mano_script_state_black(state);

    switch (black->phase) {
    case MANO_PREVIEW_BLACK_PHASE_COVER:
        black->alpha += delta / MANO_SCRIPT_PREVIEW_BLACK_FADE;

        if (black->alpha < 1.0F) {
            break;
        }

        black->alpha = 1.0F;
        black->phase = MANO_PREVIEW_BLACK_PHASE_HOLD;
        black->held = 0.0F;

        if (black->closing) {
            mano_script_edit_preview_finish_content(game, state);
        }

        break;
    case MANO_PREVIEW_BLACK_PHASE_HOLD:
        black->held += delta;

        if (black->held < MANO_SCRIPT_PREVIEW_BLACK_HOLD) {
            break;
        }

        if (!black->closing &&
            !mano_script_editor_host_ready(
                host, mano_script_state_preview_assets(state))) {
            break;
        }

        black->phase = MANO_PREVIEW_BLACK_PHASE_REVEAL;
        break;
    case MANO_PREVIEW_BLACK_PHASE_REVEAL:
        black->alpha -= delta / MANO_SCRIPT_PREVIEW_BLACK_FADE;

        if (black->alpha > 0.0F) {
            break;
        }

        black->alpha = 0.0F;
        black->phase = MANO_PREVIEW_BLACK_PHASE_NONE;
        black->closing = false;
        break;
    default:
        break;
    }
}
