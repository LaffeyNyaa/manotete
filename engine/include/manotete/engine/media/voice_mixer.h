#ifndef MANO_ENGINE_MEDIA_VOICE_MIXER_H
#define MANO_ENGINE_MEDIA_VOICE_MIXER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/media/audio_types.h"
#include "manotete/engine/media/audio_voice.h"
#include "manotete/engine/media/clip.h"

/// Queues spatial and dry voices under owner-scoped channels and mixes them
/// with the installed voice rule and reverb. The handle is opaque.
typedef struct mano_voice_mixer mano_voice_mixer_t;

/// Creates an empty voice mixer that locks `mutex` around every queue change.
/// @param mutex Borrowed lock; NULL skips locking.
/// @param out Receives the new handle, set to NULL on failure.
/// @return OK, ERR_INVALID for a NULL `out`, ERR_ALLOC, or ERR_STATE.
mano_status_t mano_voice_mixer_create(SDL_Mutex *mutex,
                                      mano_voice_mixer_t **out);

/// Releases `mixer` and every queued voice; NULL is a no-op.
void mano_voice_mixer_destroy(mano_voice_mixer_t *mixer);

/// Queues one chunk of `identity` for `source` under `owner`; a chunk that
/// carries samples with a non-positive rate, or is empty and not `last`, is
/// ignored.
/// @return OK, ERR_INVALID for a NULL handle or chunk, ERR_ALLOC, or
/// ERR_RANGE.
mano_status_t mano_voice_mixer_append_voice(mano_voice_mixer_t *mixer,
                                            mano_voice_identity_t identity,
                                            const mano_clip_t *chunk,
                                            const mano_voice_pose_t *source,
                                            bool last, const void *owner);

/// Queues one centered, non-spatial clip under `owner`.
/// @return OK, ERR_INVALID for a NULL handle or chunk, ERR_ALLOC, or
/// ERR_RANGE.
mano_status_t mano_voice_mixer_append_dry_voice(mano_voice_mixer_t *mixer,
                                                const mano_clip_t *chunk,
                                                const void *owner);

/// Drops the channels queued under `owner`, or every channel and the reverb
/// state when `owner` is NULL.
void mano_voice_mixer_stop_voices(mano_voice_mixer_t *mixer, const void *owner);

/// Replaces the installed rule.
void mano_voice_mixer_set_rule(mano_voice_mixer_t *mixer,
                               mano_voice_rule_t rule);

/// Replaces the listener pose used for every following mix frame.
void mano_voice_mixer_set_listener(mano_voice_mixer_t *mixer,
                                   const mano_voice_listener_t *listener);

/// Sets the voice volume, clamped to 0..1.
void mano_voice_mixer_set_volume(mano_voice_mixer_t *mixer, float volume);

/// Mixes `frames` stereo frames into `buffer`, which must hold
/// `frames * 2` floats; the caller holds the audio lock.
void mano_voice_mixer_mix(mano_voice_mixer_t *mixer, float *buffer,
                          size_t frames);

/// @return Number of queued channels, or 0 for NULL.
size_t mano_voice_mixer_channel_count(const mano_voice_mixer_t *mixer);

#endif // MANO_ENGINE_MEDIA_VOICE_MIXER_H
