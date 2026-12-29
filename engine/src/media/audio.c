#include "manotete/engine/media/audio.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/audio_mixer.h"
#include "manotete/engine/media/audio_result_types.h"
#include "manotete/engine/media/clip.h"

struct mano_audio {
    mano_audio_mixer_t *mixer;
};

mano_status_t mano_audio_create(mano_audio_t **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    mano_audio_t *audio = calloc(1U, sizeof(*audio));

    if (audio == NULL) {
        return MANO_ERR_ALLOC;
    }

    const mano_status_t created = mano_audio_mixer_create(&audio->mixer);

    if (created != MANO_OK) {
        free(audio);
        return created;
    }

    mano_audio_mixer_open(audio->mixer);

    *out = audio;
    return MANO_OK;
}

void mano_audio_destroy(mano_audio_t *audio) {
    if (audio == NULL) {
        return;
    }

    mano_audio_mixer_close(audio->mixer);
    mano_audio_mixer_destroy(audio->mixer);
    free(audio);
}

void mano_audio_set_music_volume(mano_audio_t *audio, float volume) {
    if (audio != NULL) {
        mano_audio_mixer_set_music_volume(audio->mixer, volume);
    }
}

void mano_audio_set_voice_volume(mano_audio_t *audio, float volume) {
    if (audio != NULL) {
        mano_audio_mixer_set_voice_volume(audio->mixer, volume);
    }
}

void mano_audio_set_rule(mano_audio_t *audio, mano_voice_rule_t rule) {
    if (audio != NULL) {
        mano_audio_mixer_set_rule(audio->mixer, rule);
    }
}

void mano_audio_set_listener(mano_audio_t *audio,
                             const mano_voice_listener_t *listener) {
    if (audio != NULL) {
        mano_audio_mixer_set_listener(audio->mixer, listener);
    }
}

mano_status_t mano_audio_append_voice(mano_audio_t *audio, uint32_t speaker,
                                      uint32_t utterance,
                                      const mano_clip_t *chunk,
                                      const mano_voice_pose_t *source,
                                      bool last, const void *owner) {
    if (audio == NULL || chunk == NULL || source == NULL) {
        return MANO_ERR_INVALID;
    }

    const mano_voice_identity_t identity = {speaker, utterance};

    return mano_audio_mixer_append_voice(audio->mixer, identity, chunk, source,
                                         last, owner);
}

mano_status_t mano_audio_append_dry_voice(mano_audio_t *audio,
                                          const mano_clip_t *chunk,
                                          const void *owner) {
    if (audio == NULL || chunk == NULL) {
        return MANO_ERR_INVALID;
    }

    return mano_audio_mixer_append_dry_voice(audio->mixer, chunk, owner);
}

void mano_audio_stop_voices(mano_audio_t *audio, const void *owner) {
    if (audio != NULL) {
        mano_audio_mixer_stop_voices(audio->mixer, owner);
    }
}

mano_status_t mano_audio_play_music(mano_audio_t *audio, const char *path,
                                    size_t path_size, float gain, bool loop,
                                    float fade_seconds) {
    if (audio == NULL || path == NULL || path_size == 0U) {
        return MANO_ERR_INVALID;
    }

    return mano_audio_mixer_play_music(audio->mixer, path, path_size, gain,
                                       loop, fade_seconds);
}

void mano_audio_stop_music(mano_audio_t *audio, float fade_seconds) {
    if (audio != NULL) {
        mano_audio_mixer_stop_music(audio->mixer, fade_seconds);
    }
}

mano_status_t mano_audio_set_music_loop(mano_audio_t *audio, bool loop) {
    if (audio == NULL) {
        return MANO_ERR_INVALID;
    }

    return mano_audio_mixer_set_music_loop(audio->mixer, loop);
}

bool mano_audio_music_ended(mano_audio_t *audio) {
    return audio != NULL && mano_audio_mixer_music_ended(audio->mixer);
}

bool mano_audio_music_active(const mano_audio_t *audio) {
    return audio != NULL && mano_audio_mixer_music_active(audio->mixer);
}

bool mano_audio_music_failed(mano_audio_t *audio) {
    return audio != NULL && mano_audio_mixer_music_failed(audio->mixer);
}

mano_clip_result_t mano_audio_from_pcm16(const int16_t *samples,
                                         size_t frame_count, int sample_rate) {
    mano_clip_result_t result = {MANO_OK, NULL};

    if (samples == NULL || frame_count == 0U || sample_rate <= 0) {
        result.status = MANO_ERR_INVALID;
        return result;
    }

    if (frame_count > (SIZE_MAX / sizeof(float))) {
        result.status = MANO_ERR_RANGE;
        return result;
    }

    float *floats = malloc(frame_count * sizeof(float));

    if (floats == NULL) {
        result.status = MANO_ERR_ALLOC;
        return result;
    }

    for (size_t index = 0U; index < frame_count; ++index) {
        floats[index] = (float)samples[index] / 32768.0F;
    }

    const mano_status_t created =
        mano_clip_create_copy(floats, frame_count, sample_rate, &result.value);

    free(floats);

    if (created != MANO_OK) {
        result.status = created;
        result.value = NULL;
    }

    return result;
}

void mano_audio_to_pcm16(const float *samples, size_t count, int16_t *out) {
    if (samples == NULL || out == NULL) {
        return;
    }

    for (size_t index = 0U; index < count; ++index) {
        float value = samples[index];

        if (value > 1.0F) {
            value = 1.0F;
        } else if (value < -1.0F) {
            value = -1.0F;
        }

        out[index] = (int16_t)(value * 32767.0F);
    }
}
