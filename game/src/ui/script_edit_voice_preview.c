#include "manotete/game/ui/script_edit_voice_preview.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/background_task_set.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/clip.h"
#include "manotete/game/core/game.h"
#include "manotete/game/data/map.h"
#include "manotete/game/data/script.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/data/store.h"
#include "manotete/game/play/voice_rules.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/script_edit_voice_decoders.h"
#include "manotete/game/ui/script_editor_host.h"

#define MANO_SCRIPT_PREVIEW_SPEAKER 0xFFFF0001U
static const char mano_script_preview_voice_owner = 0;

static void mano_script_edit_voice_decode(void *context) {
    mano_script_preview_voice_job_t *job = context;

    const mano_clip_result_t result =
        mano_audio_decode(job->path, strlen(job->path));

    job->clip = result.value;

    job->ok = result.status == MANO_OK && result.value != NULL &&
              mano_clip_sample_rate(result.value) > 0 &&
              mano_clip_sample_count(result.value) > 0;

    job->done = true;
}

mano_script_edit_voice_scene_t
mano_script_editor_host_scene_of(const mano_script_editor_host_t *host,
                                 size_t scene_index) {
    mano_script_edit_voice_scene_t context;
    memset(&context, 0, sizeof(context));

    if (host == NULL) {
        return context;
    }

    const mano_script_editor_host_t *editor = host;
    const mano_game_t *game = mano_script_editor_host_owner(editor);

    const mano_script_document_t *script =
        mano_script_editor_host_current_script(editor);

    const mano_map_t *map = mano_script_editor_host_bound_map(editor);

    if (script == NULL || map == NULL || scene_index >= script->scenes.count) {
        return context;
    }

    const mano_script_scene_entry_t *entry = &script->scenes.items[scene_index];

    if (!entry->has_map_scene || entry->map_scene < 0 ||
        (size_t)entry->map_scene >= (size_t)mano_map_scene_count(map)) {
        return context;
    }

    context.has_index = true;
    context.index = (int)scene_index;
    context.indoor_echo = mano_script_scene_echo(entry);
    (void)game;
    return context;
}

uint64_t mano_script_editor_host_request_voice_preview(
    const mano_script_editor_host_t *host, const mano_script_state_t *state,
    const char *relative, mano_script_edit_voice_scene_t scene) {
    if (host == NULL || state == NULL || relative == NULL ||
        relative[0] == '\0') {
        return 0;
    }

    mano_game_t *game = mano_script_editor_host_owner(host);

    mano_background_task_set_t *decoders =
        mano_script_edit_voice_decoders_of(state);

    if (decoders == NULL) {
        return 0;
    }

    mano_background_task_set_reap(decoders);
    mano_audio_t *audio = mano_game_audio(game);

    if (audio == NULL) {
        return 0;
    }

    const mano_text_result_t path =
        mano_store_path(mano_game_data(game), relative, strlen(relative));

    if (path.status != MANO_OK || path.text == NULL) {
        return 0;
    }

    mano_script_preview_voice_job_t *job = malloc(sizeof(*job));

    if (job == NULL) {
        free(path.text);
        return 0;
    }

    memset(job, 0, sizeof(*job));
    job->path = path.text;
    job->ok = false;
    job->done = false;

    const bool started =
        decoders != NULL &&
        mano_background_task_set_start(
            decoders, (mano_background_task_t){mano_script_edit_voice_decode,
                                               job}) == MANO_OK;

    if (!started) {
        job->done = true;
    }

    mano_audio_stop_voices(audio, &mano_script_preview_voice_owner);

    const mano_play_voice_context_t context = {
        scene.has_index,
        scene.has_index ? (int32_t)scene.index
                        : MANO_PLAY_VOICE_CONTEXT_NO_SCENE,
        scene.indoor_echo,
    };

    const mano_voice_listener_t listener = {
        {0.0F, 0.0F, 0.0F},
        0.0F,
        mano_play_pack_voice_context(&context),
    };

    mano_audio_set_listener(audio, &listener);

    if (scene.has_index) {
        mano_script_state_set_has_voice_source_scene(state, true);
        mano_script_state_set_voice_source_scene_value(state, scene.index);
        mano_script_state_set_voice_source_echo(state, scene.indoor_echo);
    } else {
        mano_script_state_set_has_voice_source_scene(state, false);
        mano_script_state_set_voice_source_echo(state, false);
    }

    mano_script_editor_host_set_preview_voice_job(host, job);
    const uint64_t token = mano_script_state_voice_token(state) + 1U;
    mano_script_state_set_voice_token(state, token);
    mano_script_state_set_voice_pending(state, true);
    mano_script_state_set_voice_finished(state, false);
    mano_script_state_set_voice_remaining(state, 0.0F);
    return token;
}

void mano_script_editor_host_update_voice_preview(
    const mano_script_editor_host_t *host, const mano_script_state_t *state,
    float delta) {
    if (host == NULL || state == NULL) {
        return;
    }

    mano_game_t *game = mano_script_editor_host_owner(host);

    mano_background_task_set_t *decoders =
        mano_script_edit_voice_decoders_of(state);

    if (decoders != NULL) {
        mano_background_task_set_reap(decoders);
    }

    if (mano_script_state_export_mode(state)) {
        if (mano_script_state_voice_mode(state) !=
                MANO_VOICE_PREVIEW_MODE_LINE ||
            mano_script_state_voice_finished(state)) {
            return;
        }

        const int frames = mano_script_state_preview_voice_frames(state);
        const int next = frames > 0 ? frames - 1 : 0;
        mano_script_state_set_preview_voice_frames(state, next);

        const float remaining =
            (float)next / (float)mano_script_state_export_frame_rate(state);

        mano_script_state_set_voice_remaining(state, remaining);

        if (next <= 0) {
            mano_script_state_set_voice_remaining(state, 0.0F);
            mano_script_state_set_voice_finished(state, true);
        }

        return;
    }

    if (mano_script_state_voice_pending(state)) {
        mano_script_preview_voice_job_t *job =
            mano_script_editor_host_take_preview_voice_job(host);

        if (job != NULL) {
            if (job->done) {
                mano_script_state_set_voice_pending(state, false);

                if (job->ok) {
                    mano_audio_t *audio = mano_game_audio(game);

                    const mano_play_voice_context_t source = {
                        mano_script_state_has_voice_source_scene(state),
                        mano_script_state_has_voice_source_scene(state)
                            ? (int32_t)
                                  mano_script_state_voice_source_scene_value(
                                      state)
                            : MANO_PLAY_VOICE_CONTEXT_NO_SCENE,
                        mano_script_state_voice_source_echo(state),
                    };

                    const mano_voice_pose_t pose = {
                        {0.0F, 0.0F, 0.0F},
                        mano_play_pack_voice_context(&source),
                    };

                    (void)mano_audio_append_voice(
                        audio, MANO_SCRIPT_PREVIEW_SPEAKER,
                        (uint32_t)mano_script_state_voice_token(state),
                        job->clip, &pose, true,
                        &mano_script_preview_voice_owner);

                    const float remaining =
                        (float)mano_clip_frame_count(job->clip) /
                        (float)mano_clip_sample_rate(job->clip);

                    mano_script_state_set_voice_remaining(state, remaining);

                    mano_script_state_set_voice_finished(state,
                                                         remaining <= 0.0F);
                } else {
                    mano_script_state_set_voice_mode(
                        state, MANO_VOICE_PREVIEW_MODE_NONE);

                    mano_script_state_set_voice_finished(state, false);
                }

                mano_script_editor_host_destroy_preview_voice_job(job);
            } else {
                mano_script_editor_host_set_preview_voice_job(host, job);
            }
        }
    }

    if (mano_script_state_voice_mode(state) == MANO_VOICE_PREVIEW_MODE_NONE ||
        mano_script_state_voice_pending(state) ||
        mano_script_state_voice_finished(state)) {
        return;
    }

    const float remaining = mano_script_state_voice_remaining(state) - delta;

    if (remaining > 0.0F) {
        mano_script_state_set_voice_remaining(state, remaining);
        return;
    }

    mano_script_state_set_voice_remaining(state, 0.0F);
    mano_script_state_set_voice_finished(state, true);

    if (mano_script_state_voice_mode(state) ==
        MANO_VOICE_PREVIEW_MODE_AUDITION) {
        mano_script_state_set_voice_mode(state, MANO_VOICE_PREVIEW_MODE_NONE);
    }
}

void mano_script_editor_host_stop_voice_preview(
    const mano_script_editor_host_t *host, const mano_script_state_t *state) {
    if (host == NULL || state == NULL) {
        return;
    }

    mano_background_task_set_t *decoders =
        mano_script_edit_voice_decoders_of(state);

    if (decoders != NULL) {
        mano_background_task_set_reap(decoders);
    }

    mano_script_editor_host_set_preview_voice_job(host, NULL);
    mano_script_state_set_voice_pending(state, false);
    mano_script_state_set_voice_mode(state, MANO_VOICE_PREVIEW_MODE_NONE);
    mano_script_state_set_voice_finished(state, false);
    mano_script_state_set_voice_remaining(state, 0.0F);
    mano_script_state_set_has_voice_source_scene(state, false);
    mano_script_state_set_voice_source_echo(state, false);
    mano_audio_t *audio = mano_game_audio(mano_script_editor_host_owner(host));

    if (audio != NULL && !mano_script_state_export_mode(state)) {
        mano_audio_stop_voices(audio, &mano_script_preview_voice_owner);
    }
}
