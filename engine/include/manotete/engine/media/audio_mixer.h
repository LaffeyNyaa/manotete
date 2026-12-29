#ifndef MANO_ENGINE_MEDIA_AUDIO_MIXER_H
#define MANO_ENGINE_MEDIA_AUDIO_MIXER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/audio_types.h"
#include "manotete/engine/media/audio_voice.h"
#include "manotete/engine/media/clip.h"

/// Owns the SDL audio device stream, the shared mixer lock, the callback
/// buffer and the music and voice sub-mixers. The handle is opaque.
typedef struct mano_audio_mixer mano_audio_mixer_t;

/// Creates a closed mixer with its lock and sub-mixers.
/// @param out Receives the new handle, set to NULL on failure.
/// @return OK, ERR_INVALID for a NULL `out`, ERR_ALLOC, or ERR_STATE when the
/// lock cannot be created.
mano_status_t mano_audio_mixer_create(mano_audio_mixer_t **out);

/// Closes the device and releases `mixer`; NULL is a no-op.
void mano_audio_mixer_destroy(mano_audio_mixer_t *mixer);

/// Opens the default audio device and starts the mix callback.
void mano_audio_mixer_open(mano_audio_mixer_t *mixer);

/// Fades the music out at once, stops every voice and joins the decode workers;
/// the device stream is destroyed. A second call is a no-op.
void mano_audio_mixer_close(mano_audio_mixer_t *mixer);

/// Installs the stream and sizes the callback's mix buffer once.
void mano_audio_mixer_set_stream(mano_audio_mixer_t *mixer,
                                 SDL_AudioStream *stream);

/// Sizes the callback's mix buffer from the stream's device format.
void mano_audio_mixer_reserve_mix_buffer(mano_audio_mixer_t *mixer);

/// Mixes into the device stream and queues the bytes.
void mano_audio_mixer_on_device_callback(mano_audio_mixer_t *mixer,
                                         SDL_AudioStream *stream,
                                         int additional_amount);

/// Acquires the mixer lock; pair with
/// `mano_audio_mixer_unlock`.
void mano_audio_mixer_lock(mano_audio_mixer_t *mixer);

/// Releases a lock taken by `mano_audio_mixer_lock`.
void mano_audio_mixer_unlock(mano_audio_mixer_t *mixer);

void mano_audio_mixer_set_music_volume(mano_audio_mixer_t *mixer, float volume);

/// Starts or resumes background music on the player.
/// @param path Borrowed file path.
/// @param path_size Byte count of `path`.
/// @return OK, or ERR_ALLOC when a new track cannot be prepared. A closed
/// mixer accepts the call without starting a track.
mano_status_t mano_audio_mixer_play_music(mano_audio_mixer_t *mixer,
                                          const char *path, size_t path_size,
                                          float gain, bool loop,
                                          float fade_seconds);

void mano_audio_mixer_stop_music(mano_audio_mixer_t *mixer, float fade_seconds);

mano_status_t mano_audio_mixer_set_music_loop(mano_audio_mixer_t *mixer,
                                              bool loop);

bool mano_audio_mixer_music_active(const mano_audio_mixer_t *mixer);

bool mano_audio_mixer_music_ended(mano_audio_mixer_t *mixer);

bool mano_audio_mixer_music_failed(mano_audio_mixer_t *mixer);

void mano_audio_mixer_set_voice_volume(mano_audio_mixer_t *mixer, float volume);

void mano_audio_mixer_set_rule(mano_audio_mixer_t *mixer,
                               mano_voice_rule_t rule);

void mano_audio_mixer_set_listener(mano_audio_mixer_t *mixer,
                                   const mano_voice_listener_t *listener);

mano_status_t mano_audio_mixer_append_voice(mano_audio_mixer_t *mixer,
                                            mano_voice_identity_t identity,
                                            const mano_clip_t *chunk,
                                            const mano_voice_pose_t *source,
                                            bool last, const void *owner);

mano_status_t mano_audio_mixer_append_dry_voice(mano_audio_mixer_t *mixer,
                                                const mano_clip_t *chunk,
                                                const void *owner);

void mano_audio_mixer_stop_voices(mano_audio_mixer_t *mixer, const void *owner);

/// The SDL audio stream callback registered on the device. Its signature is
/// pinned by SDL_AudioStreamCallback.
void SDLCALL mano_audio_mixer_mix_audio(void *userdata, SDL_AudioStream *stream,
                                        int additional_amount,
                                        int total_amount);

#endif // MANO_ENGINE_MEDIA_AUDIO_MIXER_H
