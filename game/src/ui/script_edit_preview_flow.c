#include "manotete/game/ui/script_edit_preview_flow.h"

#include <stdlib.h>

#include "manotete/engine/media/audio.h"
#include "manotete/game/core/game.h"
#include "manotete/game/core/text_list.h"
#include "manotete/game/ui/script_editor_host.h"

void mano_script_edit_preview_begin_closing(const mano_game_t *game,
                                            const mano_script_state_t *state) {
    mano_preview_black_t *black = mano_script_state_black(state);

    if (black->closing) {
        return;
    }

    black->closing = true;
    black->phase = MANO_PREVIEW_BLACK_PHASE_COVER;
    black->held = 0.0F;

    mano_script_editor_host_stop_voice_preview(mano_game_script_ui(game),
                                               state);

    mano_script_state_set_preview_music_path(state, "", 0);

    if (mano_game_audio(game) != NULL &&
        !mano_script_state_export_mode(state)) {
        mano_audio_stop_music(mano_game_audio(game), MANO_MUSIC_FADE_SECONDS);
    }
}

void mano_script_edit_preview_finish_content(const mano_game_t *game,
                                             const mano_script_state_t *state) {
    mano_script_editor_host_stop_voice_preview(mano_game_script_ui(game),
                                               state);

    mano_script_state_set_preview_active(state, false);
    mano_script_state_set_preview_scene_only(state, false);
    mano_script_state_set_preview_timer(state, 0.0F);
    mano_script_state_set_preview_end(state, 0);
    mano_script_state_set_has_preview_shown_scene(state, false);
    mano_script_state_set_has_preview_shown_line(state, false);

    mano_stage_fade_t *fade = mano_script_state_stage_fade(state);
    fade->phase = MANO_STAGE_FADE_PHASE_NONE;
    fade->alpha = 0.0F;
    fade->frames = 0;
    fade->has_scene = false;
    fade->has_line = false;
    free(fade->background);
    fade->background = NULL;

    mano_script_state_set_stage_background(state, "", 0);
    mano_script_state_set_stage_initialized(state, false);
    mano_script_state_set_chrome_visible(state, true);
    mano_script_state_set_has_played_token(state, false);
    mano_script_state_set_preview_music_path(state, "", 0);

    mano_typewriter_t *typer = mano_script_state_preview_typer(state);
    typer->shown = 0.0F;
    typer->length = 0;
    mano_script_state_set_has_preview_typer_line(state, false);
    mano_text_list_clear(mano_script_state_preview_assets(state));

    if (mano_game_audio(game) != NULL &&
        !mano_script_state_export_mode(state)) {
        mano_audio_stop_music(mano_game_audio(game), MANO_MUSIC_FADE_SECONDS);
    }
}
