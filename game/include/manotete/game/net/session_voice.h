#ifndef MANO_GAME_NET_SESSION_VOICE_H
#define MANO_GAME_NET_SESSION_VOICE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/session.h"
#include "manotete/game/net/voice_prep_types.h"

/// @return Borrowed retained utterance clip for `utterance`, or NULL.
mano_retained_voice_t *mano_session_voice_find(const mano_session_t *session,
                                               uint32_t utterance);

/// Appends decoded float PCM to the retained clip of `utterance`, capping its
/// size and dropping the oldest clip when the retention limit is reached.
void mano_session_voice_retain(mano_session_t *session, uint32_t utterance,
                               int sample_rate, const int16_t *samples,
                               size_t frame_count, bool last);

/// @return True when a complete clip for `utterance` can be replayed.
bool mano_session_voice_available(const mano_session_t *session,
                                  uint32_t utterance);

/// Starts replaying a retained history utterance under its own playback token.
void mano_session_voice_play(mano_session_t *session, uint32_t utterance);

/// Stops the active history voice replay.
void mano_session_voice_stop(mano_session_t *session);

/// @return True while a history utterance replay is active.
bool mano_session_voice_playing(const mano_session_t *session);

/// Queues voice preparation for a player's sample and preset voices.
void mano_session_voice_prepare(mano_session_t *session, uint32_t player_id,
                                const char *sample_path, size_t sample_size);

/// @return How many queued clone samples have finished preparing.
mano_voice_prep_state_t
mano_session_voice_prep_progress(const mano_session_t *session);

/// Queues every sample the host should clone before the room opens: the
/// players already seated and the characters prepared on the new-game form.
void mano_session_voice_prep_queue(mano_session_t *session);

#endif // MANO_GAME_NET_SESSION_VOICE_H
