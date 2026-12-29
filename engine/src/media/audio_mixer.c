#include "manotete/engine/media/audio_mixer.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/log_types.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/media/audio_state.h"
#include "manotete/engine/media/audio_types.h"
#include "manotete/engine/media/audio_voice.h"
#include "manotete/engine/media/clip.h"
#include "manotete/engine/media/music_player.h"
#include "manotete/engine/media/state_guard.h"
#include "manotete/engine/media/voice_mixer.h"

#include "locales_embedded.h"

#define MANO_AUDIO_MIXER_FALLBACK_FRAMES 4096

// Bytes of silence queued when mixing a block fails partway.
#define MANO_AUDIO_MIXER_SILENCE_BYTES 1024U

struct mano_audio_mixer {
    SDL_AudioStream *stream;
    SDL_Mutex *lock;
    float *mix_buffer;
    size_t mix_capacity;
    mano_music_player_t *music;
    mano_voice_mixer_t *voices;
};

// Renders `reason` through the catalog template of `key`; the template takes
// one `%s`, so a NULL reason becomes an empty text instead of crashing.
static void audio_mixer_log_reason(mano_log_level_t level, const char *key,
                                   const char *reason) {
    mano_log_message_args(level, key, reason == NULL ? "" : reason);
}

static void audio_mixer_release_buffer(mano_audio_mixer_t *mixer) {
    free(mixer->mix_buffer);
    mixer->mix_buffer = NULL;
    mixer->mix_capacity = 0U;
}

static void audio_mixer_queue_silence(SDL_AudioStream *stream,
                                      size_t remaining) {
    const uint8_t silence[MANO_AUDIO_MIXER_SILENCE_BYTES] = {0};

    while (remaining > 0U) {
        const size_t take =
            remaining < sizeof(silence) ? remaining : sizeof(silence);

        SDL_PutAudioStreamData(stream, silence, (int)take);
        remaining -= take;
    }
}

static void audio_mixer_reserve_buffer(mano_audio_mixer_t *mixer) {
    int frames = MANO_AUDIO_MIXER_FALLBACK_FRAMES;
    SDL_AudioSpec format;
    bool have_format = false;

    if (mixer->stream != NULL) {
        const SDL_AudioDeviceID device =
            SDL_GetAudioStreamDevice(mixer->stream);

        have_format = SDL_GetAudioDeviceFormat(device, &format, &frames);
    }

    if (!have_format || frames <= 0) {
        frames = MANO_AUDIO_MIXER_FALLBACK_FRAMES;
    } else if (format.freq > 0 && format.freq != MANO_AUDIO_RATE) {
        frames = (int)(((long long)frames * MANO_AUDIO_RATE / format.freq) + 1);
    }

    if (frames <= 0) {
        audio_mixer_release_buffer(mixer);
        return;
    }

    const size_t sample_count = (size_t)frames * (size_t)MANO_AUDIO_CHANNELS;

    float *grown = (float *)calloc(sample_count, sizeof(float));

    if (grown == NULL) {
        // The C++ buffer cleared itself on a failed allocation, which leaves
        // the callback with nothing to mix into.
        audio_mixer_release_buffer(mixer);
        return;
    }

    free(mixer->mix_buffer);
    mixer->mix_buffer = grown;
    mixer->mix_capacity = sample_count;
}

static void audio_mixer_mix_block(SDL_AudioStream *stream, float *buffer,
                                  size_t frames, size_t frame_bytes,
                                  mano_audio_mixer_t *mixer) {
    mano_state_guard_t guard = mano_state_guard_enter(mixer->lock);

    mano_voice_mixer_mix(mixer->voices, buffer, frames);
    mano_music_player_mix(mixer->music, buffer, frames);

    mano_state_guard_leave(&guard);

    for (size_t index = 0U; index < frames * (size_t)MANO_AUDIO_CHANNELS;
         ++index) {
        buffer[index] = SDL_clamp(buffer[index], -1.0F, 1.0F);
    }

    SDL_PutAudioStreamData(stream, buffer, (int)(frames * frame_bytes));
}

mano_status_t mano_audio_mixer_create(mano_audio_mixer_t **out) {
    if (out == NULL) {
        return MANO_ERR_INVALID;
    }

    *out = NULL;

    mano_audio_mixer_t *mixer = calloc(1U, sizeof(*mixer));

    if (mixer == NULL) {
        return MANO_ERR_ALLOC;
    }

    mixer->lock = SDL_CreateMutex();

    if (mixer->lock == NULL) {
        free(mixer);
        return MANO_ERR_STATE;
    }

    const mano_status_t music_created =
        mano_music_player_create(mixer->lock, &mixer->music);

    if (music_created != MANO_OK) {
        SDL_DestroyMutex(mixer->lock);
        free(mixer);
        return music_created;
    }

    const mano_status_t voices_created =
        mano_voice_mixer_create(mixer->lock, &mixer->voices);

    if (voices_created != MANO_OK) {
        mano_music_player_destroy(mixer->music);
        SDL_DestroyMutex(mixer->lock);
        free(mixer);
        return voices_created;
    }

    *out = mixer;
    return MANO_OK;
}

void mano_audio_mixer_destroy(mano_audio_mixer_t *mixer) {
    if (mixer == NULL) {
        return;
    }

    mano_audio_mixer_close(mixer);
    mano_music_player_destroy(mixer->music);
    mano_voice_mixer_destroy(mixer->voices);
    audio_mixer_release_buffer(mixer);
    free(mixer);
}

void mano_audio_mixer_open(mano_audio_mixer_t *mixer) {
    if (mixer == NULL) {
        return;
    }

    if (mixer->lock == NULL) {
        // Every entry point locks this mutex, so stay silent instead of
        // crashing on a null lock.
        audio_mixer_log_reason(MANO_LOG_LEVEL_WARNING,
                               mano_i18n_embedded_key_logAudioInitFailed,
                               SDL_GetError());

        return;
    }

    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        audio_mixer_log_reason(MANO_LOG_LEVEL_WARNING,
                               mano_i18n_embedded_key_logAudioInitFailed,
                               SDL_GetError());

        return;
    }

    const SDL_AudioSpec spec = {
        SDL_AUDIO_F32,
        (int)MANO_AUDIO_CHANNELS,
        MANO_AUDIO_RATE,
    };

    SDL_AudioStream *device =
        SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec,
                                  mano_audio_mixer_mix_audio, mixer);

    if (device == NULL) {
        audio_mixer_log_reason(MANO_LOG_LEVEL_WARNING,
                               mano_i18n_embedded_key_logAudioNoDevice,
                               SDL_GetError());

        return;
    }

    mano_audio_mixer_set_stream(mixer, device);

    SDL_ResumeAudioStreamDevice(device);

    const SDL_AudioDeviceID id = SDL_GetAudioStreamDevice(device);
    const char *raw_name = SDL_GetAudioDeviceName(id);

    mano_log_message_args(MANO_LOG_LEVEL_INFO,
                          mano_i18n_embedded_key_logAudioDevice,
                          raw_name == NULL ? "" : raw_name, MANO_AUDIO_RATE,
                          (int)MANO_AUDIO_CHANNELS);
}

void mano_audio_mixer_close(mano_audio_mixer_t *mixer) {
    if (mixer == NULL || (mixer->stream == NULL && mixer->lock == NULL)) {
        return;
    }

    mano_audio_mixer_stop_music(mixer, 0.0F);
    mano_audio_mixer_stop_voices(mixer, NULL);

    // Stopping the music already cancelled those rings, so the decoders leave
    // within a poll tick; joining them here is what keeps a decoder from
    // writing a ring after the device, its stream and its lock are gone.
    mano_music_player_join_decoders(mixer->music);

    if (mixer->stream != NULL) {
        SDL_DestroyAudioStream(mixer->stream);
        mixer->stream = NULL;
    }

    if (mixer->lock != NULL) {
        SDL_DestroyMutex(mixer->lock);
        mixer->lock = NULL;
    }
}

void mano_audio_mixer_set_stream(mano_audio_mixer_t *mixer,
                                 SDL_AudioStream *stream) {
    if (mixer == NULL) {
        return;
    }

    mixer->stream = stream;
    audio_mixer_reserve_buffer(mixer);
}

void mano_audio_mixer_reserve_mix_buffer(mano_audio_mixer_t *mixer) {
    if (mixer != NULL) {
        audio_mixer_reserve_buffer(mixer);
    }
}

void mano_audio_mixer_on_device_callback(mano_audio_mixer_t *mixer,
                                         SDL_AudioStream *stream,
                                         int additional_amount) {
    if (mixer == NULL || stream == NULL || additional_amount <= 0) {
        return;
    }

    const size_t frame_bytes = sizeof(float) * (size_t)MANO_AUDIO_CHANNELS;
    const size_t frames = (size_t)additional_amount / frame_bytes;
    const size_t capacity = mixer->mix_capacity / (size_t)MANO_AUDIO_CHANNELS;

    if (frames == 0U || capacity == 0U || mixer->mix_buffer == NULL) {
        return;
    }

    size_t mixed = 0U;

    while (mixed < frames) {
        const size_t remaining = frames - mixed;
        const size_t chunk = remaining < capacity ? remaining : capacity;
        const size_t samples = chunk * (size_t)MANO_AUDIO_CHANNELS;

        for (size_t index = 0U; index < samples; ++index) {
            mixer->mix_buffer[index] = 0.0F;
        }

        audio_mixer_mix_block(stream, mixer->mix_buffer, chunk, frame_bytes,
                              mixer);

        mixed += chunk;
    }

    if (mixed < frames) {
        audio_mixer_queue_silence(stream, (frames - mixed) * frame_bytes);
    }
}

void mano_audio_mixer_lock(mano_audio_mixer_t *mixer) {
    if (mixer != NULL && mixer->lock != NULL) {
        SDL_LockMutex(mixer->lock);
    }
}

void mano_audio_mixer_unlock(mano_audio_mixer_t *mixer) {
    if (mixer != NULL && mixer->lock != NULL) {
        SDL_UnlockMutex(mixer->lock);
    }
}

void mano_audio_mixer_set_music_volume(mano_audio_mixer_t *mixer,
                                       float volume) {
    if (mixer != NULL) {
        mano_music_player_set_volume(mixer->music, volume);
    }
}

mano_status_t mano_audio_mixer_play_music(mano_audio_mixer_t *mixer,
                                          const char *path, size_t path_size,
                                          float gain, bool loop,
                                          float fade_seconds) {
    if (mixer == NULL) {
        return MANO_ERR_INVALID;
    }

    if (mixer->stream == NULL) {
        // Without a device the mixer never drains the ring, so a decode thread
        // would fill it and then poll forever; stay silent instead.
        return MANO_OK;
    }

    return mano_music_player_play(mixer->music, path, path_size, gain, loop,
                                  fade_seconds);
}

void mano_audio_mixer_stop_music(mano_audio_mixer_t *mixer,
                                 float fade_seconds) {
    if (mixer != NULL) {
        mano_music_player_stop(mixer->music, fade_seconds);
    }
}

mano_status_t mano_audio_mixer_set_music_loop(mano_audio_mixer_t *mixer,
                                              bool loop) {
    if (mixer == NULL) {
        return MANO_ERR_INVALID;
    }

    return mano_music_player_set_loop(mixer->music, loop);
}

bool mano_audio_mixer_music_active(const mano_audio_mixer_t *mixer) {
    return mixer != NULL && mano_music_player_active(mixer->music);
}

bool mano_audio_mixer_music_ended(mano_audio_mixer_t *mixer) {
    return mixer != NULL && mano_music_player_take_ended(mixer->music);
}

bool mano_audio_mixer_music_failed(mano_audio_mixer_t *mixer) {
    return mixer != NULL && mano_music_player_take_failed(mixer->music);
}

void mano_audio_mixer_set_voice_volume(mano_audio_mixer_t *mixer,
                                       float volume) {
    if (mixer != NULL) {
        mano_voice_mixer_set_volume(mixer->voices, volume);
    }
}

void mano_audio_mixer_set_rule(mano_audio_mixer_t *mixer,
                               mano_voice_rule_t rule) {
    if (mixer != NULL) {
        mano_voice_mixer_set_rule(mixer->voices, rule);
    }
}

void mano_audio_mixer_set_listener(mano_audio_mixer_t *mixer,
                                   const mano_voice_listener_t *listener) {
    if (mixer != NULL) {
        mano_voice_mixer_set_listener(mixer->voices, listener);
    }
}

mano_status_t mano_audio_mixer_append_voice(mano_audio_mixer_t *mixer,
                                            mano_voice_identity_t identity,
                                            const mano_clip_t *chunk,
                                            const mano_voice_pose_t *source,
                                            bool last, const void *owner) {
    if (mixer == NULL || chunk == NULL || source == NULL) {
        return MANO_ERR_INVALID;
    }

    if (mixer->stream == NULL) {
        return MANO_OK;
    }

    return mano_voice_mixer_append_voice(mixer->voices, identity, chunk, source,
                                         last, owner);
}

mano_status_t mano_audio_mixer_append_dry_voice(mano_audio_mixer_t *mixer,
                                                const mano_clip_t *chunk,
                                                const void *owner) {
    if (mixer == NULL || chunk == NULL) {
        return MANO_ERR_INVALID;
    }

    if (mixer->stream == NULL) {
        return MANO_OK;
    }

    return mano_voice_mixer_append_dry_voice(mixer->voices, chunk, owner);
}

void mano_audio_mixer_stop_voices(mano_audio_mixer_t *mixer,
                                  const void *owner) {
    if (mixer != NULL) {
        mano_voice_mixer_stop_voices(mixer->voices, owner);
    }
}

void SDLCALL mano_audio_mixer_mix_audio(void *userdata, SDL_AudioStream *stream,
                                        int additional_amount,
                                        int total_amount) {
    (void)total_amount;

    mano_audio_mixer_on_device_callback((mano_audio_mixer_t *)userdata, stream,
                                        additional_amount);
}
