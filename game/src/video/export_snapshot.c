#include "manotete/game/video/export_snapshot.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/platform/file.h"
#include "manotete/engine/platform/paths.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/script.h"
#include "manotete/game/play/room_runtime.h"
#include "manotete/game/ui/script_editor_host.h"
#include "manotete/game/video/export_job.h"
#include "manotete/game/video/export_job_state.h"
#include "manotete/game/video/export_snapshot.h"
#include "manotete/game/video/timeline.h"

static void set_line_text(char **slot, const char *text) {
    (void)mano_play_set_text(slot, text, text != NULL ? strlen(text) : 0U);
}

mano_status_t mano_video_export_job_make_pcm_path(char **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;
    const mano_text_result_t pref = mano_paths_pref_directory();

    if (pref.status != MANO_OK) {
        return pref.status;
    }

    const mano_text_result_t joined =
        mano_file_join(pref.text, strlen(pref.text), "video_export_audio.pcm",
                       strlen("video_export_audio.pcm"));

    free(pref.text);

    if (joined.status != MANO_OK) {
        return joined.status;
    }

    const mano_text_result_t temp =
        mano_file_temp_path(joined.text, strlen(joined.text));

    free(joined.text);

    if (temp.status != MANO_OK) {
        return temp.status;
    }

    *out = temp.text;
    return MANO_OK;
}

mano_status_t
mano_video_export_job_snapshot_plan(mano_video_export_job_state_t *state,
                                    const mano_game_t *game) {
    if (state == NULL || game == NULL) {
        return MANO_ERR_INVALID;
    }

    const mano_script_editor_host_t *host = mano_game_script_ui(game);

    const mano_script_document_t *script =
        mano_script_editor_host_current_script(host);

    const mano_map_t *map = mano_script_editor_host_bound_map(host);

    if (script == NULL) {
        return MANO_ERR_NOT_FOUND;
    }

    mano_video_export_plan_destroy(&state->plan);
    state->plan.frame_rate = state->chosen.frame_rate;
    const mano_settings_t *settings = mano_game_settings_const(game);
    state->plan.voice_volume = settings != NULL ? settings->voice_volume : 1.0F;
    state->plan.music_volume = settings != NULL ? settings->music_volume : 1.0F;

    char *pcm_path = NULL;

    const mano_status_t pcm_status =
        mano_video_export_job_make_pcm_path(&pcm_path);

    if (pcm_status != MANO_OK) {
        return pcm_status;
    }

    state->plan.pcm_path = pcm_path;

    const size_t music_count = map != NULL ? map->musics.count : 0U;

    char **music_paths =
        calloc(music_count == 0U ? 1U : music_count, sizeof(char *));

    float *music_gains =
        calloc(music_count == 0U ? 1U : music_count, sizeof(float));

    bool *music_resolved =
        calloc(music_count == 0U ? 1U : music_count, sizeof(bool));

    if (music_paths == NULL || music_gains == NULL || music_resolved == NULL) {
        free(music_paths);
        free(music_gains);
        free(music_resolved);
        return MANO_ERR_ALLOC;
    }

    mano_status_t status = MANO_OK;

    for (size_t scene_index = 0U;
         scene_index < script->scenes.count && status == MANO_OK;
         ++scene_index) {
        const mano_script_scene_entry_t *scene =
            &script->scenes.items[scene_index];

        const bool map_scene_valid =
            map != NULL && scene->has_map_scene &&
            (size_t)scene->map_scene < map->scenes.count;

        for (size_t i = 0; i < scene->lines.count; ++i) {
            const mano_script_line_t *line = &scene->lines.items[i];
            mano_video_export_line_t out = {0};
            out.music_gain = 1.0F;
            out.has_script_scene = true;
            out.script_scene = (int)scene_index;
            out.has_scene = scene->has_map_scene;
            out.scene = scene->map_scene;
            out.indoor_echo = scene->indoor_echo;
            set_line_text(&out.text, line->text);

            if (line->voice_ready && line->voice != NULL &&
                line->voice[0] != '\0') {
                const mano_text_result_t path = mano_store_path(
                    mano_game_data(game), line->voice, strlen(line->voice));

                if (path.status == MANO_OK) {
                    out.voice_path = path.text;
                } else {
                    status = path.status;
                }
            }

            if (status == MANO_OK && map_scene_valid &&
                line->music_id != NULL && line->music_id[0] != '\0') {
                size_t music = 0U;

                if (mano_map_music_index(map, line->music_id,
                                         strlen(line->music_id), &music)) {
                    if (!music_resolved[music]) {
                        music_resolved[music] = true;

                        const mano_music_track_t *track =
                            mano_map_music_const_at(map, music);

                        if (track != NULL && track->rel != NULL) {
                            const mano_text_result_t path =
                                mano_store_path(mano_game_data(game),
                                                track->rel, strlen(track->rel));

                            if (path.status == MANO_OK) {
                                music_paths[music] = path.text;
                            } else {
                                status = path.status;
                            }
                        }

                        music_gains[music] = track != NULL ? track->gain : 1.0F;
                    }

                    if (status == MANO_OK && music_paths[music] != NULL) {
                        set_line_text(&out.music_path, music_paths[music]);
                        out.music_gain = music_gains[music];
                    }
                }
            }

            if (status == MANO_OK) {
                status =
                    mano_video_export_line_list_push(&state->plan.lines, &out);
            }

            mano_video_export_line_destroy(&out);
        }
    }

    for (size_t i = 0; i < music_count; ++i) {
        free(music_paths[i]);
    }

    free(music_paths);
    free(music_gains);
    free(music_resolved);

    if (status != MANO_OK) {
        mano_video_export_plan_destroy(&state->plan);
    }

    return status;
}
