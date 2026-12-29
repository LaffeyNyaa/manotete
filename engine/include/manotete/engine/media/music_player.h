#ifndef MANO_ENGINE_MEDIA_MUSIC_PLAYER_H
#define MANO_ENGINE_MEDIA_MUSIC_PLAYER_H

#include <stdbool.h>
#include <stddef.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/status.h"

/// Owns the current background track, its deferred switch or stop, its fade
/// envelope and its decode workers. The handle is opaque; the caller handles
/// the device stream and only calls play while that stream is open.
typedef struct mano_music_player mano_music_player_t;

/// Creates an idle player that locks `mutex` around its shared state.
/// @param mutex Borrowed lock; NULL skips locking.
/// @param out Receives the new handle, set to NULL on failure.
/// @return OK, ERR_INVALID for a NULL `out`, ERR_ALLOC, or ERR_STATE.
mano_status_t mano_music_player_create(SDL_Mutex *mutex,
                                       mano_music_player_t **out);

/// Joins the decode workers and releases `player`; NULL is a no-op.
void mano_music_player_destroy(mano_music_player_t *player);

/// Starts or resumes `path`, or keeps a track already matching it.
/// @return OK, ERR_INVALID for an empty path, ERR_ALLOC when the new track
/// cannot be prepared, or ERR_STATE when the decode worker cannot start.
mano_status_t mano_music_player_play(mano_music_player_t *player,
                                     const char *path, size_t path_size,
                                     float gain, bool loop, float fade_seconds);

/// Fades the current track out; a deliberate stop never reports ended.
void mano_music_player_stop(mano_music_player_t *player, float fade_seconds);

/// Changes looping of the current and pending tracks; turning looping on for
/// a track that already ended restarts it from the beginning.
/// @return OK, ERR_INVALID for a NULL player, ERR_ALLOC, or ERR_STATE when
/// the restarted decode worker cannot start.
mano_status_t mano_music_player_set_loop(mano_music_player_t *player,
                                         bool loop);

/// Sets the music volume, clamped to 0..1.
void mano_music_player_set_volume(mano_music_player_t *player, float volume);

/// Mixes at most one block into `buffer` (`frames` stereo frames) while the
/// caller holds the audio lock.
void mano_music_player_mix(mano_music_player_t *player, float *buffer,
                           size_t frames);

/// @return True while a track is audible or waiting to fade in.
bool mano_music_player_active(const mano_music_player_t *player);

/// @return True once a non-looping track ended; clears the flag.
bool mano_music_player_take_ended(mano_music_player_t *player);

/// @return True once a track could not be decoded; clears the flag.
bool mano_music_player_take_failed(mano_music_player_t *player);

/// Joins the decode workers before the stream and lock they read are freed.
void mano_music_player_join_decoders(mano_music_player_t *player);

#endif // MANO_ENGINE_MEDIA_MUSIC_PLAYER_H
