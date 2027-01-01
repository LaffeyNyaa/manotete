#ifndef MANO_GAME_PLAY_MUSIC_ARBITRATOR_H
#define MANO_GAME_PLAY_MUSIC_ARBITRATOR_H

#include <stdbool.h>

#include "manotete/engine/media/audio.h"

/// Tracks which player owns the audible music for one game instance, so a
/// player torn down after another one took the output over never silences it.
typedef struct mano_play_music_arbitrator mano_play_music_arbitrator_t;

/// Creates an arbitrator with no owner; release it with
/// `mano_play_music_arbitrator_destroy`.
/// @return The new handle, or NULL when it cannot be allocated.
mano_play_music_arbitrator_t *mano_play_music_arbitrator_create(void);

/// Releases `arbitrator`; NULL is a no-op.
void mano_play_music_arbitrator_destroy(
    mano_play_music_arbitrator_t *arbitrator);

/// @return True when `candidate` is the token that started the audible track.
bool mano_play_music_arbitrator_owned_by(
    const mano_play_music_arbitrator_t *arbitrator, const void *candidate);

/// @return True when the output is free or already owned by `candidate`.
bool mano_play_music_arbitrator_free_or_owned_by(
    const mano_play_music_arbitrator_t *arbitrator, const void *candidate);

/// Makes `candidate` the owner without touching playback; passing NULL clears
/// the token.
void mano_play_music_arbitrator_claim(mano_play_music_arbitrator_t *arbitrator,
                                      const void *candidate);

/// Clears ownership when `candidate` is the current owner.
void mano_play_music_arbitrator_release(
    mano_play_music_arbitrator_t *arbitrator, const void *candidate);

/// Fades the audible track out when `candidate` owns it, then clears the token;
/// another owner's track keeps playing.
void mano_play_music_arbitrator_release_music(
    mano_play_music_arbitrator_t *arbitrator, const mano_audio_t *audio,
    const void *candidate);

#endif // MANO_GAME_PLAY_MUSIC_ARBITRATOR_H
