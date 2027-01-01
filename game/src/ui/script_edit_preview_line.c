#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/media/audio.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/data/store.h"
#include "manotete/game/ui/script_edit_preview.h"
#include "manotete/game/ui/script_editor_host.h"

void mano_script_editor_host_play_line_music(
    const mano_script_editor_host_t *host, const mano_script_state_t *state,
    const mano_map_t *map, const mano_script_line_t *line) {
    if (host == NULL || state == NULL || mano_script_state_export_mode(state)) {
        return;
    }

    char *wanted = NULL;
    float gain = 1.0F;
    size_t wanted_size = 0;

    if (map != NULL && line != NULL && line->music_id != NULL) {
        size_t index = 0;

        if (mano_map_music_index(map, line->music_id, strlen(line->music_id),
                                 &index)) {
            const mano_music_track_t *track =
                mano_map_music_const_at(map, index);

            if (track != NULL && track->rel != NULL) {
                const mano_text_result_t resolved = mano_store_path(
                    mano_game_data(mano_script_editor_host_owner(host)),
                    track->rel, strlen(track->rel));

                if (resolved.status == MANO_OK && resolved.text != NULL) {
                    wanted = resolved.text;
                    wanted_size = strlen(wanted);
                    gain = track->gain;
                }
            }
        }
    }

    const char *current = mano_script_state_preview_music_path(state);

    if ((wanted == NULL && (current == NULL || current[0] == '\0')) ||
        (wanted != NULL && current != NULL && strcmp(wanted, current) == 0)) {
        free(wanted);
        return;
    }

    mano_audio_t *audio = mano_game_audio(mano_script_editor_host_owner(host));

    if (audio == NULL) {
        free(wanted);
        return;
    }

    mano_script_state_set_preview_music_path(
        state, wanted != NULL ? wanted : "", wanted_size);

    if (wanted == NULL) {
        mano_audio_stop_music(audio, 0.0F);
    } else {
        (void)mano_audio_play_music(audio, wanted, wanted_size, gain, true,
                                    0.0F);
    }

    free(wanted);
}

void mano_script_editor_host_start_preview_line(
    const mano_script_editor_host_t *host, const mano_script_state_t *state,
    const mano_map_t *map, size_t scene, const mano_script_line_t *line) {
    if (host == NULL || state == NULL) {
        return;
    }

    mano_script_editor_host_stop_voice_preview(host, state);

    mano_script_state_set_preview_timer(state, 0.0F);
    mano_script_state_set_voice_mode(state, MANO_VOICE_PREVIEW_MODE_NONE);
    mano_script_state_set_voice_pending(state, false);
    mano_script_state_set_voice_finished(state, false);
    mano_script_state_set_voice_remaining(state, 0.0F);
    mano_script_state_set_preview_delay_frames(state, 0);
    mano_script_state_set_preview_typer_frames(state, 0);
    mano_script_state_set_preview_voice_frames(state, 0);

    // The landed `mano_script_state_t` has no `export_voice_durations` field;
    // export pacing carries voice timing elsewhere and is reported as a gap.
    if (mano_script_state_export_mode(state)) {
        return;
    }

    mano_script_editor_host_play_line_music(host, state, map, line);

    if (line == NULL || !line->voice_ready || line->voice == NULL ||
        line->voice[0] == '\0') {
        return;
    }

    mano_script_state_set_voice_mode(state, MANO_VOICE_PREVIEW_MODE_LINE);

    const mano_script_edit_voice_scene_t voice_scene =
        mano_script_editor_host_scene_of(host, scene);

    if (mano_script_editor_host_request_voice_preview(host, state, line->voice,
                                                      voice_scene) == 0U) {
        mano_script_state_set_voice_mode(state, MANO_VOICE_PREVIEW_MODE_NONE);
    }
}
