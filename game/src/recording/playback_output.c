#include "manotete/game/recording/playback_output.h"

#include <stdlib.h>
#include <string.h>

#include "manotete/game/play/voice_rules.h"
#include "manotete/game/recording/replay_state.h"

#define MANO_REPLAY_VOICE_TRIM_THRESHOLD_MS 50ULL
#define MANO_REPLAY_SCRIPT_UTTERANCE_BASE 0xC0000000U

void mano_playback_output_append_timeline_voice(
    const mano_audio_t *audio, const mano_play_room_t *room,
    const mano_recording_voice_event_t *voice, const mano_clip_t *clip,
    uint64_t offset_ms, const void *owner) {
    if (audio == NULL || voice == NULL || clip == NULL) {
        return;
    }

    mano_clip_t *trimmed = NULL;
    const mano_clip_t *chunk = clip;

    if (offset_ms >= MANO_REPLAY_VOICE_TRIM_THRESHOLD_MS) {
        trimmed = mano_replay_state_trim_voice(clip, offset_ms);

        if (trimmed == NULL) {
            return;
        }

        chunk = trimmed;
    }

    bool script_voice = voice->utterance >= MANO_REPLAY_SCRIPT_UTTERANCE_BASE;
    bool has_scene = voice->has_scene;
    int32_t scene = voice->scene;

    if (script_voice) {
        has_scene = room->has_listener_scene;
        scene = room->listener_scene;
    }

    float position[3] = {0.0F, 0.0F, 0.0F};
    bool indoor_echo = false;

    if (has_scene && scene >= 0 && (size_t)scene < room->map.scenes.count) {
        const mano_play_scene_t *source = &room->map.scenes.items[scene];
        memcpy(position, source->position, sizeof(position));

        bool script_echo = room->script.active &&
                           voice->utterance == room->script.line.utterance &&
                           room->script.line.echo;

        indoor_echo = script_voice ? script_echo : source->indoor_echo;
    }

    mano_play_voice_context_t context = {
        .has_scene = has_scene,
        .scene = scene,
        .indoor_echo = indoor_echo,
    };

    mano_voice_pose_t source = {
        .position = {0.0F, 0.0F, 0.0F},
        .context = mano_play_pack_voice_context(&context),
    };

    memcpy(source.position, position, sizeof(source.position));

    (void)mano_audio_append_voice(audio, voice->speaker, voice->utterance,
                                  chunk, &source, true, owner);

    mano_clip_destroy(trimmed);
}

bool mano_playback_output_append_history_voice(const mano_audio_t *audio,
                                               const mano_clip_t *clip,
                                               const void *owner) {
    if (audio == NULL || clip == NULL || mano_clip_sample_count(clip) == 0U ||
        mano_clip_sample_rate(clip) <= 0) {
        return false;
    }

    return mano_audio_append_dry_voice(audio, clip, owner) == MANO_OK;
}

void mano_playback_output_stop_owner_voices(const mano_audio_t *audio,
                                            const void *owner) {
    if (audio != NULL) {
        mano_audio_stop_voices(audio, owner);
    }
}
