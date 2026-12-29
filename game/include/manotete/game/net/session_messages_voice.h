#ifndef MANO_GAME_NET_SESSION_MESSAGES_VOICE_H
#define MANO_GAME_NET_SESSION_MESSAGES_VOICE_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/game/net/session.h"

/// Applies one voice chunk packet, retaining decoded PCM for history replay.
void mano_session_apply_voice_chunk(mano_session_t *session, const void *data,
                                    size_t size);

/// Applies one voice status phase packet.
void mano_session_apply_voice_status(mano_session_t *session, const void *data,
                                     size_t size);

/// Queues a chat line's synthesized voice once its utterance is known.
void mano_session_apply_chat_voice(mano_session_t *session, const void *data,
                                   size_t size);

/// Applies `MANO_MSG_CHAT_REJECTED`.
void mano_session_apply_chat_rejected(mano_session_t *session, const void *data,
                                      size_t size);

#endif // MANO_GAME_NET_SESSION_MESSAGES_VOICE_H
